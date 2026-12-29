#include "GameNetwork/GenOnline/GenOnlineInterfaces.h"
#include "GameNetwork/GenOnline/GenOnlineLogFile.h"
#include "GameNetwork/GenOnline/GenOnlineRealtimeBridge.h"
#include "GameNetwork/GenOnline/GenOnlineRegionPing.h"
#include "GameNetwork/GenOnline/NetworkMesh.h"
#include "GameNetwork/GenOnline/WifiLowLatency.h"
#include "GameNetwork/GenOnline/HTTP/HTTPManager.h"
#include "GameNetwork/GenOnline/GenOnlineMatchUploads.h"
#include "GameNetwork/GenOnline/GenOnlineModeration.h"
#include "../json.hpp"
#include "GameClient/MessageBox.h"
#include "Common/FileSystem.h"
#include "Common/file.h"
#include "Common/StatsExporter.h"
#if defined(_WIN32)
#include <ws2tcpip.h>
#endif
#include "GameClient/DisplayStringManager.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/ConnectionManager.h"
#include "Common/MultiplayerSettings.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameClient/Display.h"
#include "WW3D2/surfaceclass.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include <algorithm>
#include <climits>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <random>
#include <utility>
#include "GameNetwork/GenOnline/ServiceEndpointPolicy.h"
#include "GameNetwork/GenOnline/ProxyLogin.h"
#include "GameNetwork/GenOnline/GenOnlineModeration.h"
#include "GenOnlineCrashReportConfig.h"
#include "GameNetwork/GenOnline/GenOnlineClientFile.h"
#include "GameNetwork/GenOnline/GenOnlineCRuntimeFailureHandlers.h"
#include "GameNetwork/GenOnline/GenOnlineCrashReports.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeRest.h"
#include "gitinfo.h"

#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "GameNetwork/GenOnline/Vendor/stb_image/stb_image_write.h"
#include "GameNetwork/GenOnline/Vendor/stb_image/stb_image_resize.h"
#include "GameClient/GameText.h"
#include "GameLogic/GameLogic.h"
#include <unordered_set>
#include <random>
#include <algorithm>

// bgfx exports the same GPU selection symbols with the same values.
#if defined(_WIN32) && defined(GGC_HAS_D3D8) && !defined(GGC_HAS_BGFX)
extern "C"
{
	__declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
	__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

GenOnlineServicesManager* GenOnlineServicesManager::m_pOnlineServicesManager = nullptr;
std::recursive_mutex GenOnlineServicesManager::m_singletonMutex;

// The instance a logout detached, shut down by s_destroyThread and deleted on the main thread once s_destroyDone is set.
static GenOnlineServicesManager* s_pDestroying = nullptr;
static std::thread s_destroyThread;
static std::atomic<bool> s_destroyDone{ false };
// The exit waits this long for a hanging teardown, then leaves it to the process exit.
static constexpr int DESTROY_EXIT_WAIT_MS = 10000;

// Only the main thread changes s_pDestroying and s_destroyThread, so the wait reads them without the singleton mutex.
static void WaitForDetachedDestroy()
{
	if (s_pDestroying == nullptr)
		return;
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(DESTROY_EXIT_WAIT_MS);
	while (!s_destroyDone && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

static bool FinishDetachedDestroy(bool bGiveUp)
{
	if (s_pDestroying == nullptr)
		return false;
	if (bGiveUp)
	{
		if (!s_destroyDone)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] The online teardown did not finish before exit");
			s_destroyThread.detach();
			s_pDestroying = nullptr;
			return false;
		}
	}
	else if (!s_destroyDone)
	{
		return false;
	}
	if (s_destroyThread.joinable())
		s_destroyThread.join();
	delete s_pDestroying;
	s_pDestroying = nullptr;
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] OnlineServicesManager shutdown complete");
	return true;
}

void GenOnlineServicesManager::DestroyInstance()
{
	WaitForDetachedDestroy();
	std::scoped_lock<std::recursive_mutex> lock(m_singletonMutex);
	FinishDetachedDestroy(true);
	if (m_pOnlineServicesManager != nullptr)
	{
		m_pOnlineServicesManager->Shutdown();

		delete m_pOnlineServicesManager;
		m_pOnlineServicesManager = nullptr;
	}
}

void GenOnlineServicesManager::BeginDestroyInstance()
{
	WaitForDetachedDestroy();
	std::scoped_lock<std::recursive_mutex> lock(m_singletonMutex);
	FinishDetachedDestroy(true);
	if (m_pOnlineServicesManager == nullptr)
		return;

	NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] OnlineServicesManager shutdown initiated on a worker thread");
	// A kick or a failed sign in ends the session without ClearSession, so the queued notices must not reach the next account.
	ClearModerationWarnings();
	ClearReportOutcomes();
	s_pDestroying = m_pOnlineServicesManager;
	m_pOnlineServicesManager = nullptr;
	// Queued retries capture the interfaces of this instance and are ticked on the main thread.
	GenOnlineRealtimeBridge::ShutdownRest();
	GenOnlineRegionPing::Shutdown();
	s_destroyDone = false;
	GenOnlineServicesManager* manager = s_pDestroying;
	// The plugin runs on the main thread only, so the user signs out of it here and it keeps running for the next sign in.
	GenOnlinePluginHost::SignOut();
	s_destroyThread = std::thread([manager]()
	{
		manager->ShutdownBlocking();
		s_destroyDone = true;
	});
}

bool GenOnlineServicesManager::PollDestroyInstance()
{
	std::scoped_lock<std::recursive_mutex> lock(m_singletonMutex);
	return FinishDetachedDestroy(false);
}

bool GenOnlineServicesManager::IsDestroyPending()
{
	std::scoped_lock<std::recursive_mutex> lock(m_singletonMutex);
	return s_pDestroying != nullptr;
}

std::thread::id GenOnlineServicesManager::g_MainThreadID;
std::mutex GenOnlineServicesManager::m_ScreenshotMutex;
std::vector<S3ScreenshotEntry> GenOnlineServicesManager::m_vecGuardedSSData;


int GenOnlineServicesManager::g_networkOverlayMode;

NetworkMesh* GenOnlineServicesManager::GetNetworkMesh()
{
	if (m_pOnlineServicesManager != nullptr)
	{
		GenOnlineLobbyInterface* pLobbyInterface = GetInterface< GenOnlineLobbyInterface>();
		if (pLobbyInterface != nullptr)
		{
			return pLobbyInterface->GetNetworkMeshForLobby();
		}
	}

	return nullptr;
}


void GenOnlineServicesManager::GetAndParseServiceConfig(std::function<void(void)> cbOnDone)
{
	// SECURITY FIX: Capture manager instance through GetInstance() to ensure thread-safety
	// Lambda will check if manager still exists before accessing members
	GenOnlineRealtimeBridge::CallRest(GenOnlineRealtimeBridge::RestMethod::Get, GenOnlineRealtime::RestConfigPath(), std::string(), [cbOnDone](const GenOnlineRealtime::RestOutcome& outcome)
		{
			try
			{
				// SECURITY FIX: Re-acquire manager pointer inside lambda to check for shutdown
				GenOnlineServicesManager* pMgr = GenOnlineServicesManager::GetInstance();
				if (pMgr == nullptr)
				{
					NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] Manager destroyed during service config request");
					return;
				}
				
				GenOnlineRealtime::ConfigResponse config;
				if (outcome.Data(config))
				{
					pMgr->m_ServiceConfig = config.service_config.get<ServiceConfig>();
				}
				else
				{
					// keep the last good config (defaults if there never was one); resetting would turn off retry_signalling
					NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] Failed to get service config, keeping the current one. Status code: %d", outcome.status);
				}
				
			}
			catch (...)
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] Failed to parse service config, keeping the current one.");
			}

			if (cbOnDone != nullptr)
			{
				cbOnDone();
			}
		});
}

static bool IsWithinUploadLimit(size_t size, const char* what)
{
	constexpr size_t uploadMaxBytes = GenOnlineMatchUploads::UploadMaxBytes;
	if (size > uploadMaxBytes)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The %s is %zu bytes, over the %zu byte upload limit, so it is not uploaded", what, size, uploadMaxBytes);
		return false;
	}
	return true;
}

// The timeout of an upload: HTTP_UPLOAD_TIMEOUT without an expiry, else the time left until the signed URL stops working, or 0 when that is too short to start.
static int GetUploadTimeoutMS(std::chrono::system_clock::time_point expiresAt)
{
	if (expiresAt == std::chrono::system_clock::time_point())
	{
		return HTTP_UPLOAD_TIMEOUT;
	}
	constexpr int64_t marginMS = 3000;
	const int64_t leftMS = std::chrono::duration_cast<std::chrono::milliseconds>(expiresAt - std::chrono::system_clock::now()).count() - marginMS;
	return leftMS <= 0 ? 0 : static_cast<int>(std::min<int64_t>(leftMS, HTTP_UPLOAD_TIMEOUT));
}

static std::string NewFormBoundary()
{
	std::random_device random;
	char text[64];
	snprintf(text, sizeof(text), "----GenOnlineForm%08x%08x%08x", random(), random(), random());
	return text;
}

// The fields go first as text parts, the file goes last as the part named file.
static std::vector<uint8_t> BuildUploadForm(const UploadFormFields& fields, const std::string& boundary, const std::string& fileType, const std::vector<uint8_t>& bytes)
{
	std::string head;
	for (const auto& field : fields)
	{
		head += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"" + field.first + "\"\r\n\r\n" + field.second + "\r\n";
	}
	head += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"upload\"\r\nContent-Type: " + fileType + "\r\n\r\n";
	const std::string tail = "\r\n--" + boundary + "--\r\n";

	std::vector<uint8_t> body;
	body.reserve(head.size() + bytes.size() + tail.size());
	body.insert(body.end(), head.begin(), head.end());
	body.insert(body.end(), bytes.begin(), bytes.end());
	body.insert(body.end(), tail.begin(), tail.end());
	return body;
}

// The object key of an upload: the key form field, or the path of a PUT URL after the host without its query.
static std::string UploadObjectKey(const std::string& uri, const UploadFormFields& fields)
{
	const auto field = fields.find("key");
	if (field != fields.end())
	{
		return field->second;
	}
	const size_t hostStart = uri.find("://");
	const size_t pathStart = uri.find('/', hostStart == std::string::npos ? 0 : hostStart + 3);
	if (pathStart == std::string::npos)
	{
		return std::string();
	}
	const size_t pathEnd = uri.find_first_of("?#", pathStart);
	const std::string path = uri.substr(pathStart + 1, pathEnd == std::string::npos ? std::string::npos : pathEnd - pathStart - 1);
	std::string key;
	for (size_t i = 0; i < path.size(); ++i)
	{
		if (path[i] == '%' && i + 2 < path.size() && isxdigit((unsigned char)path[i + 1]) && isxdigit((unsigned char)path[i + 2]))
		{
			key += (char)strtol(path.substr(i + 1, 2).c_str(), nullptr, 16);
			i += 2;
		}
		else
		{
			key += path[i];
		}
	}
	return key;
}

// Tells the service how a file of a match ended. A failure after the URL expired is reported as expired.
static void ReportUploadEnd(uint64_t matchID, const std::string& key, int statusCode, std::chrono::system_clock::time_point expiresAt, std::chrono::steady_clock::time_point startedAt, int timeoutMS)
{
	GenOnlineStatsInterface* pStats = GenOnlineServicesManager::GetInterface<GenOnlineStatsInterface>();
	if (pStats == nullptr || key.empty())
	{
		return;
	}
	const char* reason = nullptr;
	if (statusCode / 100 != 2)
	{
		const auto elapsedMS = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startedAt).count();
		if (expiresAt != std::chrono::system_clock::time_point() && std::chrono::system_clock::now() >= expiresAt)
		{
			reason = "expired";
		}
		else if (statusCode <= 0)
		{
			reason = (timeoutMS > 0 && elapsedMS >= timeoutMS) ? "timeout" : "network";
		}
		else
		{
			reason = "http_error";
		}
	}
	pStats->ReportUpload(matchID, key, reason, statusCode);
}

// A PUT of the bytes to the URL, or a multipart POST form to it when the service sent form fields.
static void SendUploadBytesTo(HTTPManager* pHTTP, const std::string& uri, const UploadFormFields& fields, const char* contentType, std::vector<uint8_t> bytes, std::function<void(bool bSuccess, int statusCode, std::string strBody, HTTPRequest* pReq)> completion, int timeoutMS, int maxSendBytesPerSec, int connectTimeoutMS = 0)
{
	std::map<std::string, std::string> mapHeaders;
	if (fields.empty())
	{
		mapHeaders["Content-Type"] = contentType;
		pHTTP->SendS3PUTRequest(uri.c_str(), EIPProtocolVersion::DONT_CARE, mapHeaders, std::move(bytes), completion, nullptr, timeoutMS, maxSendBytesPerSec, connectTimeoutMS);
		return;
	}
	const std::string boundary = NewFormBoundary();
	const auto type = fields.find("Content-Type");
	mapHeaders["Content-Type"] = "multipart/form-data; boundary=" + boundary;
	pHTTP->SendS3POSTRequest(uri.c_str(), EIPProtocolVersion::DONT_CARE, mapHeaders, BuildUploadForm(fields, boundary, type != fields.end() ? type->second : contentType, bytes), completion, nullptr, timeoutMS, maxSendBytesPerSec, connectTimeoutMS);
}

typedef std::function<void(bool bSuccess, int statusCode, std::string strBody, HTTPRequest* pReq)> UploadCompletion;

// Set once the bucket could not be reached directly and a proxy carried an upload, so the later uploads of the session go to a
// proxy first instead of waiting for the direct connect to fail each time.
static std::atomic<bool> s_matchDataPreferProxy{ false };

// One upload on its way through its routes (GenOnlineMatchUploads::UploadRouteOrder).
struct RoutedUpload
{
	HTTPManager* pHTTP = nullptr;
	std::string uri;
	UploadFormFields fields;
	std::string contentType;
	std::vector<uint8_t> bytes;
	UploadCompletion completion;
	int timeoutMS = 0;
	int maxSendBytesPerSec = 0;
	std::vector<int> routes;
	size_t next = 0;
	std::chrono::steady_clock::time_point startedAt;
	bool directFailed = false;
	int directStatus = 0;
	std::string directBody;
};

// Without a route or time left the caller hears of the failure of the direct upload, so its own retries go on as before and the
// refusal of a proxy never costs a fresh URL.
static void SendUploadOnNextRoute(std::shared_ptr<RoutedUpload> upload)
{
	const std::vector<std::string> hosts = ServiceConnection::MatchDataProxyHosts();
	const auto elapsedMS = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - upload->startedAt).count();
	const int timeoutMS = GenOnlineMatchUploads::UploadRouteTimeoutMS(upload->timeoutMS, elapsedMS);
	if (upload->next >= upload->routes.size() || timeoutMS == 0)
	{
		upload->completion(false, upload->directStatus, upload->directBody, nullptr);
		return;
	}
	const int route = upload->routes[upload->next++];
	const bool direct = route < 0 || static_cast<size_t>(route) >= hosts.size();
	const std::string target = direct ? upload->uri : ServiceConnection::ThroughMatchDataProxy(upload->uri, hosts[route]);
	if (!direct)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] Sending the upload through %s", hosts[route].c_str());
	}
	const int connectTimeoutMS = upload->next < upload->routes.size() ? GenOnlineMatchUploads::UploadRouteConnectTimeoutMS : 0;
	const auto routeStartedAt = std::chrono::steady_clock::now();
	SendUploadBytesTo(upload->pHTTP, target, upload->fields, upload->contentType.c_str(), std::vector<uint8_t>(upload->bytes),
		[upload, direct, route, routeStartedAt, timeoutMS](bool bSuccess, int statusCode, std::string strBody, HTTPRequest* pReq)
		{
			const bool reachedServer = pReq != nullptr && pReq->ReachedServer();
			const auto routeElapsedMS = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - routeStartedAt).count();
			if (direct)
			{
				if (!GenOnlineMatchUploads::ShouldTryNextUploadRoute(statusCode, reachedServer, routeElapsedMS, timeoutMS))
				{
					if (statusCode > 0)
					{
						s_matchDataPreferProxy = false;
					}
					upload->completion(bSuccess, statusCode, std::move(strBody), pReq);
					return;
				}
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The bucket could not be reached (%s)", reachedServer ? "no answer" : "no connection");
				upload->directFailed = true;
				upload->directStatus = statusCode;
				upload->directBody = std::move(strBody);
				SendUploadOnNextRoute(upload);
				return;
			}
			const std::string host = ServiceConnection::MatchDataProxyHosts()[route];
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The upload through %s ended with %d", host.c_str(), statusCode);
			if (GenOnlineMatchUploads::IsProxyOwnAnswer(statusCode, strBody))
			{
				// a proxy that took the upload and then went silent may have passed it on, so it is not sent again
				if (statusCode > 0 || GenOnlineMatchUploads::ShouldTryNextUploadRoute(statusCode, reachedServer, routeElapsedMS, timeoutMS))
				{
					SendUploadOnNextRoute(upload);
					return;
				}
				upload->completion(false, upload->directStatus, upload->directBody, nullptr);
				return;
			}
			if (upload->directFailed)
			{
				s_matchDataPreferProxy = true;
			}
			upload->completion(bSuccess, statusCode, std::move(strBody), pReq);
		}, timeoutMS, upload->maxSendBytesPerSec, connectTimeoutMS);
}

// An upload the match data proxies carry tries the signed URL and then the proxies, which pass the signed request on unchanged,
// or the proxies first once the bucket could not be reached in this session, and any other upload goes to its URL alone.
static void SendUploadBytes(HTTPManager* pHTTP, const std::string& uri, const UploadFormFields& fields, const char* contentType, std::vector<uint8_t> bytes, UploadCompletion completion, int timeoutMS, int maxSendBytesPerSec)
{
	const std::vector<std::string> hosts = ServiceConnection::MatchDataProxyHosts();
	if (hosts.empty() || ServiceConnection::ThroughMatchDataProxy(uri, hosts.front()).empty())
	{
		SendUploadBytesTo(pHTTP, uri, fields, contentType, std::move(bytes), std::move(completion), timeoutMS, maxSendBytesPerSec);
		return;
	}
	auto upload = std::make_shared<RoutedUpload>();
	upload->pHTTP = pHTTP;
	upload->uri = uri;
	upload->fields = fields;
	upload->contentType = contentType != nullptr ? contentType : "";
	upload->bytes = std::move(bytes);
	upload->completion = std::move(completion);
	upload->timeoutMS = timeoutMS;
	upload->maxSendBytesPerSec = maxSendBytesPerSec;
	upload->routes = GenOnlineMatchUploads::UploadRouteOrder(hosts.size(), s_matchDataPreferProxy);
	upload->startedAt = std::chrono::steady_clock::now();
	SendUploadOnNextRoute(upload);
}

// Staggers the screenshot upload by match slot so players do not upload at once.
static std::chrono::steady_clock::time_point GetScreenshotUploadTime()
{
	int slotIndex = 0;

	GenOnlineAuthInterface* pAuthInterface = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pAuthInterface != nullptr && pLobbyInterface != nullptr)
	{
		const int64_t localUserID = pAuthInterface->GetUserID();
		for (const LobbyMemberEntry& lobbyMember : pLobbyInterface->GetMembersListForCurrentRoom())
		{
			if (lobbyMember.user_id == localUserID)
			{
				slotIndex = lobbyMember.HasValidSlot() ? lobbyMember.m_SlotIndex : 0;
				break;
			}
		}
	}

	const int slotOffsetMS = std::clamp(GenOnlineServicesManager::GetInstance()->GetServiceConfig().telemetry.screenshot_slot_offset_ms, 0, 10000);

	static std::mt19937 rng{ std::random_device{}() };
	const int jitterMS = std::uniform_int_distribution<int>(0, 500)(rng);

	return std::chrono::steady_clock::now() + std::chrono::milliseconds(slotIndex * slotOffsetMS + jitterMS);
}

void GenOnlineServicesManager::CaptureScreenshotForProbe(EScreenshotType screenshotType, std::string strURI, UploadFormFields formFields)
{
	GenOnlineServicesManager* pOnlineServicesMgr = GenOnlineServicesManager::GetInstance();
	if (pOnlineServicesMgr != nullptr)
	{
		ServiceConfig& serviceConf = pOnlineServicesMgr->GetServiceConfig();

		if (serviceConf.telemetry.screenshot_probes)
		{
			CHECK_MAIN_THREAD;

			// the capture stalls every client at the same time, the run ahead controller must not read that as the network
			if (TheNetwork != nullptr && TheNetwork->GetConnectionManager() != nullptr)
			{
				TheNetwork->GetConnectionManager()->noteScreenshotCapture(screenshotType == EScreenshotType::SCREENSHOT_TYPE_GAMEPLAY);
			}

			GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobbyInterface != nullptr)
			{
				const uint64_t matchID = pLobbyInterface->GetCurrentMatchID();
				const std::chrono::steady_clock::time_point uploadTime = GetScreenshotUploadTime();
				GenOnlineServicesManager::GetInstance()->CaptureScreenshot(true, [strURI = std::move(strURI), formFields = std::move(formFields), screenshotType, matchID, uploadTime](std::vector<uint8_t> vecData)
					{
						CHECK_WORKER_THREAD;

						if (vecData.empty())
						{
							NetworkLog(ELogVerbosity::LOG_RELEASE, "Screenshot capture failed, no data");
						}

						const char* failureReason = GenOnlineMatchUploads::CaptureFailureReason(vecData.size());
						if (!IsWithinUploadLimit(vecData.size(), "screenshot") || failureReason != nullptr)
						{
							GenOnlineServicesManager* manager = GenOnlineServicesManager::GetInstance();
							if (manager != nullptr)
							{
								manager->NoteCaptureFailed(screenshotType, matchID, failureReason, vecData.empty() ? "the capture returned no image" : nullptr);
							}
							return;
						}

                        // certain screenshots require caching for later upload when we have a valid match id, so we store them
						// A logout detaches the instance before it joins this thread.
						GenOnlineServicesManager* manager = GenOnlineServicesManager::GetInstance();
						if (manager == nullptr)
						{
							return;
						}
						if (screenshotType == EScreenshotType::SCREENSHOT_TYPE_LOADSCREEN)
						{
							manager->CacheScreenshotBytes_StartMatch(matchID, std::move(vecData));
						}
                        else if (screenshotType == EScreenshotType::SCREENSHOT_TYPE_SCORESCREEN)
                        {
							manager->CacheScreenshotBytes_EndMatch(matchID, std::move(vecData));
                        }
						else
						{
                            // send back to main thread for processing
							// NOTE: we don't lock in the above cases because the called functions lock
                            std::scoped_lock<std::mutex> ssLock(m_ScreenshotMutex);

                            S3ScreenshotEntry newEntry;
                            newEntry.vecBytes = std::move(vecData);
                            newEntry.strSignedURI = strURI;
                            newEntry.formFields = formFields;
                            newEntry.screenshotType = screenshotType;
                            newEntry.notBefore = uploadTime;
                            m_vecGuardedSSData.push_back(std::move(newEntry));
						}
					});
			}
		}
	}
}

bool GenOnlineServicesManager::UpdateScoreScreenCapture(bool pending, bool drawn, bool settled, bool closing)
{
	GenOnlineServicesManager* manager = GenOnlineServicesManager::GetInstance();
	if (manager == nullptr)
	{
		return false;
	}
	switch (GenOnlineMatchUploads::DecideScoreScreenCapture(pending, drawn, settled, closing))
	{
	case GenOnlineMatchUploads::ScoreScreenCapture::Capture:
		CaptureScreenshotForProbe(EScreenshotType::SCREENSHOT_TYPE_SCORESCREEN, std::string());
		return true;
	case GenOnlineMatchUploads::ScoreScreenCapture::Missed:
		if (manager->GetServiceConfig().telemetry.screenshot_probes)
		{
			GenOnlineLobbyInterface* pLobbyInterface = GetInterface<GenOnlineLobbyInterface>();
			manager->NoteCaptureFailed(EScreenshotType::SCREENSHOT_TYPE_SCORESCREEN, pLobbyInterface != nullptr ? pLobbyInterface->GetCurrentMatchID() : 0, "read_failed", "the score screen closed before it was drawn");
		}
		return true;
	default:
		return false;
	}
}

void GenOnlineServicesManager::NoteCaptureFailed(EScreenshotType screenshotType, uint64_t matchID, const char* reason, const char* detail)
{
	if (matchID == 0 || reason == nullptr)
	{
		return;
	}
	std::scoped_lock<std::mutex> ssLock(m_ScreenshotMutex);
	const CaptureFailure failure = { matchID, reason, detail };
	if (screenshotType == EScreenshotType::SCREENSHOT_TYPE_LOADSCREEN)
	{
		m_loadScreenFailure = failure;
	}
	else if (screenshotType == EScreenshotType::SCREENSHOT_TYPE_SCORESCREEN)
	{
		m_scoreScreenFailure = failure;
	}
}

GenOnlineSettings GenOnlineServicesManager::Settings;

GenOnlineServicesManager::GenOnlineServicesManager()
{
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] Init");
#if _DEBUG
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] WARNING: TLS verification is disabled in debug builds");
#endif

	m_pOnlineServicesManager = this;
}

GenOnlineServicesManager::~GenOnlineServicesManager()
{
	if (m_pAuthInterface != nullptr)
	{
		delete m_pAuthInterface;
		m_pAuthInterface = nullptr;
	}

	if (m_pStatsInterface != nullptr)
	{
		delete m_pStatsInterface;
		m_pStatsInterface = nullptr;
	}

	if (m_pLobbyInterface != nullptr)
	{
		delete m_pLobbyInterface;
		m_pLobbyInterface = nullptr;
	}

	if (m_pRoomInterface != nullptr)
	{
		delete m_pRoomInterface;
		m_pRoomInterface = nullptr;
	}

	if (m_pSocialInterface != nullptr)
	{
		delete m_pSocialInterface;
		m_pSocialInterface = nullptr;
	}

	if (m_pHTTPManager != nullptr)
	{
		delete m_pHTTPManager;
		m_pHTTPManager = nullptr;
	}

	// Reset shared_ptr, which will delete WebSocket only when all references are released
	m_pWebSocket.reset();
}

static const char* s_environmentReason = "";

GenOnlineServicesManager::EEnvironment GenOnlineServicesManager::GetEnvironment()
{
#if defined(_DEBUG) && !defined(GENONLINE_BUILD_ENVIRONMENT)
	s_environmentReason = "this debug build is fixed to the dev services";
	return EEnvironment::DEV;
#else
	static const EEnvironment environment = []()
	{
		const std::string tag = GitTag;
		const std::string requested = GenOnlineClientFile::ReadEnvironmentOverride(GenOnlineClientFile::DefaultPath());
		std::string chosen = GenOnlineClientFile::ChooseEnvironment(tag, requested);
		if (!requested.empty())
		{
			s_environmentReason = "network.environment of settings.client.json";
		}
#if defined(GENONLINE_BUILD_ENVIRONMENT)
		else
		{
			chosen = GENONLINE_BUILD_ENVIRONMENT;
			s_environmentReason = "the GENONLINE_ENVIRONMENT option of this build";
		}
#else
		else
		{
			s_environmentReason = GenOnlineClientFile::EnvironmentOfTag(tag) == "test" ? "the release candidate tag of this build" : "this build is not a release candidate";
		}
#endif
		return chosen == "test" ? EEnvironment::TEST : chosen == "dev" ? EEnvironment::DEV : EEnvironment::LIVE;
	}();
	return environment;
#endif
}

const char* GenOnlineServicesManager::EnvironmentReason()
{
	GetEnvironment();
	return s_environmentReason;
}

const char* GenOnlineServicesManager::EnvironmentName()
{
	switch (GetEnvironment())
	{
		case EEnvironment::DEV: return "dev";
		case EEnvironment::TEST: return "test";
		default: return "live";
	}
}

std::string GenOnlineServicesManager::GetAPIEndpoint(const char* szEndpoint)
{
	auto* manager = GetInstance();
	if (manager && !manager->m_serviceBase.empty())
	{
		return manager->m_serviceBase + szEndpoint;
	}
	const auto routes = ServiceConnection::BootstrapRoutes(EnvironmentName(), Settings.Network_GetConnectionSettings());
	return routes.empty() ? std::string() : routes.front() + szEndpoint;
}

bool GenOnlineServicesManager::IsServiceURLTrusted(const std::string& url)
{
	return ServiceConnection::IsTrustedServiceURL(url, GetAPIEndpoint(""), false);
}

void GenOnlineServicesManager::EnsureServiceRoute(std::function<void(bool)> callback)
{
	// never change the route of an authenticated session behind its caller
	if (m_pAuthInterface && m_pAuthInterface->IsLoggedIn())
	{
		callback(!m_serviceBase.empty());
		return;
	}
	const auto settings = Settings.Network_GetConnectionSettings();
	const std::string key = settings.serverMode + "|" + settings.serverAddress + "|" + settings.proxyMode + "|" + settings.proxyURL + (settings.windowsLogin ? "|1" : "|0");
	if (key == m_routeSettingsKey && !m_serviceBase.empty() && std::chrono::steady_clock::now() - m_routeValidatedAt < std::chrono::seconds(30))
	{
		callback(true);
		return;
	}
	m_routeCallbacks.push_back(std::move(callback));
	if (m_routeCallbacks.size() > 1)
	{
		return;
	}
	m_routeSettingsKey = key;
	m_routeProxyPrompted = false;
	m_routeProxyAuthFailed = false;
	m_bootstrapRoutes = ServiceConnection::BootstrapRoutes(EnvironmentName(), settings);
	m_bootstrapIndex = 0;
	ProbeServiceRoute();
}

void GenOnlineServicesManager::FinishServiceRoute(bool success)
{
	auto callbacks = std::move(m_routeCallbacks);
	m_routeCallbacks.clear();
	for (auto& callback : callbacks)
	{
		callback(success);
	}
}

void GenOnlineServicesManager::ProbeServiceRoute()
{
	if (m_bootstrapIndex >= m_bootstrapRoutes.size())
	{
		m_serviceBase.clear();
		FinishServiceRoute(false);
		return;
	}

	// anonymous request: no credentials are sent until a route is validated
	m_serviceBase = m_bootstrapRoutes[m_bootstrapIndex];
	const std::string url = m_serviceBase + ServiceConnection::CompatibilityProbePath();
	// A standby answer of the route probes the same route again.
	GenOnlineRealtimeBridge::SendWithStandbyRetry("GET /api/v1/compatibility route probe",
		[url](GenOnlineRealtimeBridge::HTTPDoneCallback fnAnswer)
		{
			auto* manager = GetInstance();
			if (manager == nullptr || manager->m_pHTTPManager == nullptr)
			{
				fnAnswer(false, 0, std::string(), nullptr);
				return;
			}
			std::map<std::string, std::string> headers;
			manager->m_pHTTPManager->SendGETRequest(url.c_str(), EIPProtocolVersion::DONT_CARE, headers, fnAnswer, nullptr, 6000);
		},
		[](bool success, int status, std::string body, HTTPRequest* request)
		{
			auto* manager = GetInstance();
			if (!manager)
			{
				return;
			}
			// the proxy wants a login: ask once per attempt, then probe the same route again
			const ServiceConnection::ProxyRoute route = status == 407 && request != nullptr ? request->GetProxyRoute() : ServiceConnection::ProxyRoute();
			if (!route.direct)
			{
				manager->m_routeProxyAuthFailed = true;
				if (!manager->m_routeProxyPrompted)
				{
					manager->m_routeProxyPrompted = true;
					ServiceConnection::RequestProxyLogin(route, [](bool loggedIn)
					{
						auto* manager = GetInstance();
						if (!manager)
						{
							return;
						}
						if (!loggedIn)
						{
							manager->m_bootstrapIndex = manager->m_bootstrapRoutes.size();
						}
						manager->ProbeServiceRoute();
					});
					return;
				}
			}
			if (success && status == 200 && GenOnlineRealtime::IsCompatibilityAnswer(body))
			{
				manager->m_routeProxyAuthFailed = false;
				manager->m_routeValidatedAt = std::chrono::steady_clock::now();
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[Connection] Trusted service route validated: %s", manager->m_serviceBase.c_str());
				manager->FinishServiceRoute(true);
				return;
			}
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[Connection] Route validation failed (HTTP %d); credentials were not sent", status);
			// an access or proxy rejection is not evidence that another route would work
			manager->m_bootstrapIndex = (status == 401 || status == 403 || status == 407) ? manager->m_bootstrapRoutes.size() : manager->m_bootstrapIndex + 1;
			manager->ProbeServiceRoute();
		});
}

void GenOnlineServicesManager::AttemptLoadSteam()
{
#if defined(RTS_ZEROHOUR)
    SetEnvironmentVariableA("SteamAppId", "2732960");
#else
    SetEnvironmentVariableA("SteamAppId", "2229870");
#endif

    // load steam 32bit dll from local dir if present
    HMODULE steamDll = LoadLibraryA("steam_api.dll");	
    if (!steamDll)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "steam_api.dll not found. Running without Steam.");
        return;
    }

	// Init func
    typedef bool (*SteamAPI_Init_t)();
    SteamAPI_Init_t SteamAPI_Init = (SteamAPI_Init_t)GetProcAddress(steamDll, "SteamAPI_InitSafe");

    if (!SteamAPI_Init)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "SteamAPI_Init not found in DLL.");
        FreeLibrary(steamDll);
        return;
    }

    // steam init
    if (SteamAPI_Init())
	{
        NetworkLog(ELogVerbosity::LOG_RELEASE, "SteamAPI_Init succeeded.");
    }
    else
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "SteamAPI_Init failed.");
    }
}

void GenOnlineServicesManager::CommitReplay(AsciiString absoluteReplayPath)
{
	GenOnlineServicesManager* pOnlineServicesMgr = GenOnlineServicesManager::GetInstance();
	if (pOnlineServicesMgr != nullptr)
	{
		ServiceConfig& serviceConf = pOnlineServicesMgr->GetServiceConfig();

		if (serviceConf.telemetry.replay_upload || serviceConf.telemetry.stats_upload)
		{
			GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			const uint64_t matchID = pLobbyInterface == nullptr ? 0 : pLobbyInterface->GetCurrentMatchID();
			if (matchID == 0)
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] No replay upload, this game has no match");
				return;
			}
			std::string replayPath;
			std::vector<uint8_t> uploadedStats;
			if (serviceConf.telemetry.replay_upload)
			{
				FILE* pFile = fopen(absoluteReplayPath.str(), "rb");

				std::vector<unsigned char> replayData;
				if (pFile)
				{
					fseek(pFile, 0, SEEK_END);
					long fileSize = ftell(pFile);
					fseek(pFile, 0, SEEK_SET);
					if (fileSize > 0 && IsWithinUploadLimit(static_cast<size_t>(fileSize), "replay file"))
					{
						replayData.resize(fileSize);
						fread(replayData.data(), 1, fileSize, pFile);
					}
					fclose(pFile);
				}

				// cache the data until we get an S3 URL from server
				if (!replayData.empty())
				{
					replayPath = absoluteReplayPath.str();
				}
				GenOnlineServicesManager::GetInstance()->CacheReplayBytes(matchID, std::move(replayData));
			}

			// The stats come from memory under their own flag, so the upload never depends on the player keeping stats files.
			if (serviceConf.telemetry.stats_upload)
			{
				uploadedStats = StatsExporterTakeLiveMatchBytes();
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The stats of match %llu are %zu bytes", matchID, uploadedStats.size());
				if (!IsWithinUploadLimit(uploadedStats.size(), "stats"))
				{
					uploadedStats.clear();
				}
				if (!uploadedStats.empty())
				{
					GenOnlineServicesManager::GetInstance()->CacheStatsBytes(matchID, uploadedStats);
				}
			}

			if (!replayPath.empty() || !uploadedStats.empty())
			{
				WritePendingUploadRecord(matchID, replayPath, uploadedStats);
			}
		}
	}
}

static std::wstring PendingUploadFolder()
{
	const std::wstring root = GenOnlineClientFile::RootFolder();
#if !defined(_WIN32)
	return root.empty() ? root : (std::filesystem::path(root) / "pending_uploads").wstring();
#else
	return root.empty() ? root : root + L"\\pending_uploads";
#endif
}

static std::wstring PendingUploadPath(uint64_t matchID)
{
	const std::wstring folder = PendingUploadFolder();
#if !defined(_WIN32)
	return folder.empty() ? folder : (std::filesystem::path(folder) / (std::to_string(matchID) + ".json")).wstring();
#else
	return folder.empty() ? folder : folder + L"\\" + std::to_wstring(matchID) + L".json";
#endif
}

// The size and write time of a file, empty when it cannot be read.
static std::string FileStamp(const std::string& path)
{
	std::error_code error;
	const std::filesystem::path filePath(path);
	const uintmax_t size = std::filesystem::file_size(filePath, error);
	if (error)
	{
		return std::string();
	}
	const auto writeTime = std::filesystem::last_write_time(filePath, error);
	if (error)
	{
		return std::string();
	}
#if !defined(_WIN32)
	// The libc++ file clock counts in a 128-bit integer, which std::to_string does not take.
	return std::to_string(size) + ":" + std::to_string(static_cast<long long>(writeTime.time_since_epoch().count()));
#else
	return std::to_string(size) + ":" + std::to_string(writeTime.time_since_epoch().count());
#endif
}

// The bytes of a file of a pending record, empty when it is gone, was overwritten by a later match or is over the upload limit.
static std::vector<uint8_t> ReadStampedFile(const std::string& path, const std::string& stamp)
{
	if (path.empty() || stamp.empty() || FileStamp(path) != stamp)
	{
		return std::vector<uint8_t>();
	}
	std::ifstream file(std::filesystem::path(path), std::ios::binary);
	std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	if (!file.good() && !file.eof())
	{
		return std::vector<uint8_t>();
	}
	return IsWithinUploadLimit(bytes.size(), "pending file") ? bytes : std::vector<uint8_t>();
}

static std::vector<uint8_t> ReadPendingStats(const std::filesystem::path& recordPath)
{
	std::ifstream file(GenOnlineMatchUploads::PendingStatsPath(recordPath), std::ios::binary);
	std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	return IsWithinUploadLimit(bytes.size(), "pending stats") ? bytes : std::vector<uint8_t>();
}

static void RemovePendingFiles(const std::filesystem::path& recordPath)
{
	std::error_code error;
	std::filesystem::remove(GenOnlineMatchUploads::PendingStatsPath(recordPath), error);
	std::filesystem::remove(recordPath, error);
}

// The delete runs on a thread because the upload that ends the record can finish during the next match.
static void DeletePendingUploadRecord(uint64_t matchID)
{
	const std::wstring path = PendingUploadPath(matchID);
	if (!path.empty())
	{
		std::thread([path]() { RemovePendingFiles(path); }).detach();
	}
}

void GenOnlineServicesManager::WritePendingUploadRecord(uint64_t matchID, const std::string& replayPath, const std::vector<uint8_t>& stats)
{
	GenOnlineAuthInterface* pAuthInterface = GetInterface<GenOnlineAuthInterface>();
	GenOnlineStatsInterface* pStatsInterface = GetInterface<GenOnlineStatsInterface>();
	const std::wstring folder = PendingUploadFolder();
	if (pAuthInterface == nullptr || pStatsInterface == nullptr || folder.empty())
	{
		return;
	}

	GenOnlineMatchUploads::PendingUploadRecord record;
	record.matchID = matchID;
	record.userID = pAuthInterface->GetUserID();
	record.environment = EnvironmentName();
	record.createdAt = (int64_t)time(nullptr);
	record.resultBody = pStatsInterface->GetMatchResultBody(matchID);
	if (record.resultBody.empty())
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] Match %llu has no result to keep, so no pending upload record is written", matchID);
		return;
	}
	// A result answer without a URL for a file that came before the replay leaves nothing to upload for that file.
	if (m_noReplayURLMatchID != matchID)
	{
		record.replayPath = replayPath;
		record.replayStamp = replayPath.empty() ? std::string() : FileStamp(replayPath);
	}

	std::string text;
	try
	{
		text = GenOnlineMatchUploads::PendingRecordToText(record);
	}
	catch (const std::exception& e)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The pending upload record of match %llu could not be built: %s", matchID, e.what());
		return;
	}

#if !defined(_WIN32)
	std::error_code directoryError;
	std::filesystem::create_directories(folder, directoryError);
#else
	CreateDirectoryW(GenOnlineClientFile::RootFolder().c_str(), nullptr);
	CreateDirectoryW(folder.c_str(), nullptr);
#endif
	const std::filesystem::path recordPath(PendingUploadPath(matchID));
	bool bStatsKept = false;
	if (!stats.empty() && m_noStatsURLMatchID != matchID)
	{
		std::ofstream statsFile(GenOnlineMatchUploads::PendingStatsPath(recordPath), std::ios::binary | std::ios::trunc);
		statsFile.write(reinterpret_cast<const char*>(stats.data()), static_cast<std::streamsize>(stats.size()));
		statsFile.close();
		bStatsKept = !statsFile.fail();
	}
	std::ofstream file(recordPath, std::ios::binary | std::ios::trunc);
	file << text;
	file.close();
	if (file.fail())
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The pending upload record of match %llu could not be written", matchID);
		RemovePendingFiles(recordPath);
		return;
	}
	m_pendingRecordMatchID = matchID;
	m_pendingRecordReplay = !record.replayPath.empty();
	m_pendingRecordStats = bStatsKept;
}

void GenOnlineServicesManager::NotePendingUploadDone(uint64_t matchID, bool bReplay)
{
	if (matchID == 0 || matchID != m_pendingRecordMatchID)
	{
		return;
	}
	(bReplay ? m_pendingRecordReplay : m_pendingRecordStats) = false;
	if (!m_pendingRecordReplay && !m_pendingRecordStats)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The uploads of match %llu finished, so its pending upload record is deleted", matchID);
		m_pendingRecordMatchID = 0;
		DeletePendingUploadRecord(matchID);
	}
}

void GenOnlineServicesManager::NoteNoStatsURL(uint64_t matchID)
{
	m_noStatsURLMatchID = matchID;
	NotePendingUploadDone(matchID, false);
}

bool GenOnlineServicesManager::HasStatsFile(uint64_t matchID)
{
	if (!m_ServiceConfig.telemetry.stats_upload)
	{
		return false;
	}
	// The stats are finished when the replay closes, which comes before or after the result.
	if (StatsExporterIsActive())
	{
		return true;
	}
	std::scoped_lock<std::mutex> ssLock(m_ScreenshotMutex);
	return !m_cachedStatsUpload.bytes.empty() && m_cachedStatsUpload.dataMatchID == matchID;
}

void GenOnlineServicesManager::NoteNoReplayURL(uint64_t matchID)
{
	m_noReplayURLMatchID = matchID;
	NotePendingUploadDone(matchID, true);
}

void GenOnlineServicesManager::ResumePendingUploads()
{
	if (m_bResumedPendingUploads)
	{
		return;
	}
	m_bResumedPendingUploads = true;

	GenOnlineAuthInterface* pAuthInterface = GetInterface<GenOnlineAuthInterface>();
	GenOnlineStatsInterface* pStatsInterface = GetInterface<GenOnlineStatsInterface>();
	const std::wstring folder = PendingUploadFolder();
	if (pAuthInterface == nullptr || pStatsInterface == nullptr || folder.empty())
	{
		return;
	}

	const int64_t now = (int64_t)time(nullptr);
	std::vector<GenOnlineMatchUploads::PendingUploadRecord> records;
	std::vector<std::filesystem::path> paths;
	std::error_code error;
	for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(std::filesystem::path(folder), error))
	{
		if (!entry.is_regular_file(error) || entry.path().extension() != L".json")
		{
			continue;
		}
		std::ifstream file(entry.path(), std::ios::binary);
		const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		GenOnlineMatchUploads::PendingUploadRecord record;
		bool bRead = false;
		try
		{
			bRead = GenOnlineMatchUploads::PendingRecordFromText(text, record);
		}
		catch (const std::exception& e)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] A pending upload record could not be read: %s", e.what());
		}
		if (!bRead || GenOnlineMatchUploads::IsPendingRecordExpired(record, now))
		{
			file.close();
			RemovePendingFiles(entry.path());
			continue;
		}
		records.push_back(std::move(record));
		paths.push_back(entry.path());
	}

	// shortcut: one record is resumed per sign-in because the upload caches hold one match, queue them if players often have several
	const int index = GenOnlineMatchUploads::NewestResumableRecord(records, pAuthInterface->GetUserID(), EnvironmentName(), now);
	if (index < 0)
	{
		return;
	}
	const GenOnlineMatchUploads::PendingUploadRecord& record = records[index];
	std::vector<uint8_t> replay = ReadStampedFile(record.replayPath, record.replayStamp);
	std::vector<uint8_t> stats = ReadPendingStats(paths[index]);
	if (replay.empty() && stats.empty())
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The files of pending match %llu are gone or changed, so its record is deleted", record.matchID);
		RemovePendingFiles(paths[index]);
		return;
	}

	NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] Sending the result of match %llu again to upload its replay %d and stats %d", record.matchID, replay.empty() ? 0 : 1, stats.empty() ? 0 : 1);
	m_pendingRecordMatchID = record.matchID;
	m_pendingRecordReplay = !replay.empty();
	m_pendingRecordStats = !stats.empty();
	if (!replay.empty())
	{
		CacheReplayBytes(record.matchID, std::move(replay));
	}
	if (!stats.empty())
	{
		CacheStatsBytes(record.matchID, std::move(stats));
	}
	pStatsInterface->ResendStoredMatchResult(record.matchID, record.resultBody);
}

void GenOnlineServicesManager::CacheMatchUploadBytes(CachedMatchUpload& upload, uint64_t matchID, std::vector<uint8_t> data)
{
	if (matchID == 0)
	{
		return;
	}

	std::scoped_lock<std::mutex> ssLock(m_ScreenshotMutex);
	upload.dataMatchID = matchID;
	upload.bytes = std::move(data);
}

void GenOnlineServicesManager::CacheMatchUploadURI(CachedMatchUpload& upload, uint64_t matchID, std::string uri)
{
	if (matchID == 0)
	{
		return;
	}

	std::scoped_lock<std::mutex> ssLock(m_ScreenshotMutex);
	upload.uriMatchID = matchID;
	upload.signedURI = std::move(uri);
}

void GenOnlineServicesManager::CacheScreenshotBytes_EndMatch(uint64_t matchID, std::vector<uint8_t> data)
{
	CacheMatchUploadBytes(m_cachedMatchEndUpload, matchID, std::move(data));
}

void GenOnlineServicesManager::CacheReplayBytes(uint64_t matchID, std::vector<uint8_t> data)
{
	CacheMatchUploadBytes(m_cachedReplayUpload, matchID, std::move(data));
}

void GenOnlineServicesManager::CacheStatsBytes(uint64_t matchID, std::vector<uint8_t> data)
{
	CacheMatchUploadBytes(m_cachedStatsUpload, matchID, std::move(data));
}

void GenOnlineServicesManager::SetStatsS3URI(uint64_t matchID, std::string uri)
{
	CacheMatchUploadURI(m_cachedStatsUpload, matchID, std::move(uri));
}

void GenOnlineServicesManager::SetResultUploadExpiry(uint64_t matchID, std::chrono::system_clock::time_point expiresAt)
{
	std::scoped_lock<std::mutex> ssLock(m_ScreenshotMutex);
	for (CachedMatchUpload* upload : { &m_cachedMatchEndUpload, &m_cachedReplayUpload, &m_cachedStatsUpload })
	{
		if (upload->uriMatchID == matchID)
		{
			upload->expiresAt = expiresAt;
		}
	}
}

void GenOnlineServicesManager::SetLoadScreenUploadTarget(uint64_t matchID, std::string uri, UploadFormFields fields, std::chrono::system_clock::time_point expiresAt)
{
	CacheMatchUploadURI(m_cachedLoadScreenUpload, matchID, std::move(uri));
	std::scoped_lock<std::mutex> ssLock(m_ScreenshotMutex);
	if (m_cachedLoadScreenUpload.uriMatchID == matchID)
	{
		m_cachedLoadScreenUpload.formFields = std::move(fields);
		m_cachedLoadScreenUpload.expiresAt = expiresAt;
	}
}

void GenOnlineServicesManager::SetResultUploadForms(uint64_t matchID, UploadFormFields screenshot, UploadFormFields replay, UploadFormFields stats)
{
	std::scoped_lock<std::mutex> ssLock(m_ScreenshotMutex);
	if (m_cachedMatchEndUpload.uriMatchID == matchID)
	{
		m_cachedMatchEndUpload.formFields = std::move(screenshot);
	}
	if (m_cachedReplayUpload.uriMatchID == matchID)
	{
		m_cachedReplayUpload.formFields = std::move(replay);
	}
	if (m_cachedStatsUpload.uriMatchID == matchID)
	{
		m_cachedStatsUpload.formFields = std::move(stats);
	}
}

bool GenOnlineServicesManager::RequestFreshUploadURLs(uint64_t matchID, GenOnlineMatchUploads::RefreshBudget& budget)
{
	if (m_uploadRetryMatchID != matchID)
	{
		m_uploadRetryMatchID = matchID;
		m_uploadRetryInFlight = false;
	}
	GenOnlineStatsInterface* pStatsInterface = GetInterface<GenOnlineStatsInterface>();
	if (pStatsInterface == nullptr || !budget.TryUse(matchID, GenOnlineMatchUploads::MaxURLRefreshesPerFile))
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] A file of match %llu used its URL refreshes, so none is asked for again", matchID);
		return false;
	}
	// A load screen can fail during the match, and the first result answer of the match brings its fresh URL.
	if (pStatsInterface->GetMatchResultBody(matchID).empty())
	{
		return true;
	}
	// The answer already asked for brings fresh URLs for every file of the match.
	if (m_uploadRetryInFlight)
	{
		return true;
	}
	m_uploadRetryInFlight = true;
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] Asking for fresh upload URLs for match %llu, refresh %d of this file", matchID, budget.used);
	pStatsInterface->RetryMatchResult(matchID);
	return true;
}

// The time left until a signed URL stops working, the maximum when the expiry is unknown.
static int64_t MillisecondsLeft(std::chrono::system_clock::time_point expiresAt)
{
	if (expiresAt == std::chrono::system_clock::time_point())
	{
		return INT64_MAX;
	}
	return std::chrono::duration_cast<std::chrono::milliseconds>(expiresAt - std::chrono::system_clock::now()).count();
}

// The caller holds m_ScreenshotMutex. The bytes go back into the cache when the upload fails, so fresh URLs can pick them up.
void GenOnlineServicesManager::StartResultUpload(CachedMatchUpload& upload, GenOnlineMatchUploads::RefreshBudget& budget, const char* label, const char* contentType)
{
	const uint64_t matchID = upload.dataMatchID;
	const int timeoutMS = GetUploadTimeoutMS(upload.expiresAt);
	// The bytes of a replay are ready long after the URLs arrived, so a URL close to its expiry is renewed first.
	if (GenOnlineMatchUploads::ShouldRefreshBeforeUpload(MillisecondsLeft(upload.expiresAt), upload.bytes.size()))
	{
		if (RequestFreshUploadURLs(matchID, budget))
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The %s upload URL expires too soon, so fresh URLs are asked for", label);
			upload.uriMatchID = 0;
			upload.signedURI.clear();
			upload.formFields.clear();
			upload.expiresAt = std::chrono::system_clock::time_point();
			upload.attempts = 0;
			upload.notBefore = std::chrono::steady_clock::time_point();
			return;
		}
		if (timeoutMS == 0)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The %s upload URL has expired, so it is not started", label);
			upload = {};
			return;
		}
	}

	CachedMatchUpload* pUpload = &upload;
	auto data = std::make_shared<std::vector<uint8_t>>(std::move(upload.bytes));
	const bool isForm = !upload.formFields.empty();
	const std::string key = UploadObjectKey(upload.signedURI, upload.formFields);
	const auto expiresAt = upload.expiresAt;
	const auto startedAt = std::chrono::steady_clock::now();
	const std::string uri = upload.signedURI;
	const UploadFormFields fields = upload.formFields;
	const int attempts = upload.attempts;
	GenOnlineMatchUploads::RefreshBudget* pBudget = &budget;
	++m_uploadsInFlight;
	SendUploadBytes(GetHTTPManager(), upload.signedURI, upload.formFields, contentType, std::vector<uint8_t>(*data), [this, pUpload, pBudget, data, matchID, label, isForm, key, expiresAt, startedAt, timeoutMS, uri, fields, attempts](bool bSuccess, int statusCode, std::string strBody, HTTPRequest* pReq)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] %s upload of match %llu, result: %d", label, matchID, statusCode);
			--m_uploadsInFlight;
			ReportUploadEnd(matchID, key, statusCode, expiresAt, startedAt, timeoutMS);
			if (statusCode / 100 == 2)
			{
				NotePendingUploadDone(matchID, pUpload == &m_cachedReplayUpload);
			}
			const GenOnlineMatchUploads::UploadRetry retry = GenOnlineMatchUploads::ClassifyUploadStatus(statusCode, isForm);
			if (retry == GenOnlineMatchUploads::UploadRetry::Backoff && attempts < GenOnlineMatchUploads::MaxBackoffAttempts)
			{
				RequeueResultUpload(*pUpload, matchID, std::move(*data), uri, fields, expiresAt, attempts + 1);
			}
			else if (retry != GenOnlineMatchUploads::UploadRetry::None && RequestFreshUploadURLs(matchID, *pBudget))
			{
				CacheMatchUploadBytes(*pUpload, matchID, std::move(*data));
			}
		}, timeoutMS, 0);
	upload = {};
}

bool GenOnlineServicesManager::HasPendingMatchUploads()
{
	std::scoped_lock<std::mutex> ssLock(m_ScreenshotMutex);
	if (m_uploadsInFlight > 0 || m_resultAnswerPending || m_uploadRetryInFlight)
	{
		return true;
	}
	for (const CachedMatchUpload* upload : { &m_cachedMatchEndUpload, &m_cachedReplayUpload, &m_cachedStatsUpload })
	{
		if (!upload->bytes.empty() && upload->dataMatchID == upload->uriMatchID && !upload->signedURI.empty())
		{
			return true;
		}
	}
	for (const S3ScreenshotEntry& entry : m_vecGuardedSSData)
	{
		if (entry.screenshotType == EScreenshotType::SCREENSHOT_TYPE_SCORESCREEN)
		{
			return true;
		}
	}
	return false;
}

void GenOnlineServicesManager::RequeueResultUpload(CachedMatchUpload& upload, uint64_t matchID, std::vector<uint8_t> bytes, std::string uri, UploadFormFields fields, std::chrono::system_clock::time_point expiresAt, int attempts)
{
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] Retrying an upload of match %llu, attempt %d", matchID, attempts);
	std::scoped_lock<std::mutex> ssLock(m_ScreenshotMutex);
	upload.dataMatchID = matchID;
	upload.uriMatchID = matchID;
	upload.bytes = std::move(bytes);
	upload.signedURI = std::move(uri);
	upload.formFields = std::move(fields);
	upload.expiresAt = expiresAt;
	upload.attempts = attempts;
	upload.notBefore = std::chrono::steady_clock::now() + std::chrono::milliseconds(GenOnlineMatchUploads::BackoffDelayMS(attempts));
}

void GenOnlineServicesManager::SetScreenshotS3URI_EndMatch(uint64_t matchID, std::string uri)
{
	CacheMatchUploadURI(m_cachedMatchEndUpload, matchID, std::move(uri));
}

void GenOnlineServicesManager::SetScreenshotS3URI_Replay(uint64_t matchID, std::string uri)
{
	CacheMatchUploadURI(m_cachedReplayUpload, matchID, std::move(uri));
}

void GenOnlineServicesManager::WaitForScreenshotThreads()
{
	std::scoped_lock<std::mutex> lock(m_mutexScreenshotThreads);
	
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] Waiting for %d screenshot threads to complete...", (int)m_vecScreenshotThreads.size());
	
	for (std::thread* pThread : m_vecScreenshotThreads)
	{
		if (pThread != nullptr && pThread->joinable())
		{
			pThread->join();
			delete pThread;
		}
	}
	
	m_vecScreenshotThreads.clear();
	
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] All screenshot threads completed");
}

void GenOnlineServicesManager::Shutdown()
{
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] OnlineServicesManager shutdown initiated");
	ClearModerationWarnings();
	ClearReportOutcomes();

	// Queued retries capture the interfaces of this instance, so none of them may run on the next one.
	GenOnlineRealtimeBridge::ShutdownRest();
	GenOnlineRegionPing::Shutdown();

	GenOnlinePluginHost::SignOut();

	ShutdownBlocking();

	NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] OnlineServicesManager shutdown complete");
}

void GenOnlineServicesManager::ShutdownBlocking()
{
	// First, wait for all screenshot threads to complete
	// This prevents race conditions where threads might still be using resources
	WaitForScreenshotThreads();

	WifiLowLatency::End();

	NetworkMeshLibrary::Shutdown();

	// Shutdown and completely destroy WebSocket BEFORE cleaning up HTTPManager
	// This is critical because WebSocket has curl handles that must be freed
	if (m_pWebSocket)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] Shutting down WebSocket...");
		m_pWebSocket->Shutdown();
		
		// Reset shared_ptr to fully destroy WebSocket and free all its curl resources
		// This must happen before HTTPManager shutdown to avoid accessing freed curl state
		m_pWebSocket.reset();
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] WebSocket shutdown complete");
	}

	if (m_pHTTPManager != nullptr)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] Shutting down HTTPManager...");
		m_pHTTPManager->Shutdown();
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] HTTPManager shutdown complete");
	}
}

void GenOnlineServicesManager::StartVersionCheck(std::function<void(bool bSuccess, bool bNeedsUpdate)> fnCallback)
{
    EnsureServiceRoute([fnCallback](bool success)
    {
        auto* manager = GetInstance();
        if (!manager)
            return;
        if (!success)
        {
            fnCallback(false, false);
            return;
        }
        manager->StartVersionCheckOnSelectedRoute(fnCallback);
    });
}

void GenOnlineServicesManager::StartVersionCheckOnSelectedRoute(std::function<void(bool, bool)> fnCallback)
{
	// The check is anonymous, the session registration checks the executable.
	const std::string strURI = GetAPIEndpoint("") + ServiceConnection::CompatibilityProbePath();
	GenOnlineRealtimeBridge::SendWithStandbyRetry("GET /api/v1/compatibility version check",
		[strURI](GenOnlineRealtimeBridge::HTTPDoneCallback fnAnswer)
		{
			auto* manager = GetInstance();
			if (manager == nullptr || manager->m_pHTTPManager == nullptr)
			{
				fnAnswer(false, 0, std::string(), nullptr);
				return;
			}
			std::map<std::string, std::string> mapHeaders;
			manager->m_pHTTPManager->SendGETRequest(strURI.c_str(), EIPProtocolVersion::DONT_CARE, mapHeaders, fnAnswer, nullptr, -1);
		},
		[=](bool bSuccess, int statusCode, std::string strBody, HTTPRequest* pReq)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "Version Check: Response code was %d and body was %s", statusCode, strBody.c_str());
			GenOnlineRealtime::CompatibilityResponse answer;
			switch (GenOnlineRealtime::CompatibilityVerdictOf(GenOnlineRealtime::MakeRestOutcome(bSuccess, statusCode, strBody), answer))
			{
			case GenOnlineRealtime::CompatibilityVerdict::UpToDate:
				NetworkLog(ELogVerbosity::LOG_RELEASE, "VERSION CHECK: Up To Date");
				fnCallback(true, false);
				break;
			case GenOnlineRealtime::CompatibilityVerdict::NeedsUpdate:
				NetworkLog(ELogVerbosity::LOG_RELEASE, "VERSION CHECK: Needs Update");
				fnCallback(true, true);
				break;
			default:
				NetworkLog(ELogVerbosity::LOG_RELEASE, "VERSION CHECK: Failed");
				fnCallback(false, false);
				break;
			}
		},
		[this]()
		{
			return GetInstance() == this;
		});
}

void GenOnlineServicesManager::StartScreenshotWorker(bool bResizeForTransmit, std::function<void(std::vector<unsigned char>)> cbOnDataAvailable,
	int width, int height, int pitch, GenOnlineMatchUploads::SurfacePixelFormat pixelFormat, std::vector<uint8_t> pixelData)
{
	// process on thread - track the thread so we can join it during shutdown
	std::thread* pNewThread = new std::thread([cbOnDataAvailable, width, height, rawData = std::move(pixelData), pitch, pixelFormat, bResizeForTransmit]() mutable
		{
			CHECK_WORKER_THREAD;

			const int channels = 3;
			int finalWidth = width;
			int finalHeight = height;

			std::vector<uint8_t> pixelData = GenOnlineMatchUploads::SurfaceToRGB(rawData.data(), rawData.size(), width, height, pitch, pixelFormat);
			std::vector<uint8_t>().swap(rawData);
			if (pixelData.empty())
			{
				cbOnDataAvailable(std::vector<unsigned char>());
				return;
			}
			uint8_t* pixels = pixelData.data();

			// resize
			std::vector<uint8_t> resized;
			if (bResizeForTransmit)
			{
				// A logout detaches the instance before it joins this thread.
				GenOnlineServicesManager* manager = GenOnlineServicesManager::GetInstance();
				if (manager == nullptr)
				{
					return;
				}
				ServiceConfig& serviceConf = manager->GetServiceConfig();
				finalWidth = serviceConf.telemetry.screenshot_width;
				finalHeight = serviceConf.telemetry.screenshot_height;
				resized.resize(finalWidth * finalHeight * channels);

				stbir_resize_uint8(pixels, width, height, 0,
					resized.data(), finalWidth, finalHeight, 0,
					channels
				);

				// Frees the full size capture before the encode.
				std::vector<uint8_t>().swap(pixelData);
			}
			// end resize

			// room for a typical JPEG, so the write callback rarely has to grow it
			std::vector<unsigned char> vecData;
			vecData.reserve(64 * 1024);

			stbi_write_jpg_to_func([](void* context, void* data, int size)
				{
					std::vector<unsigned char>* buffer = static_cast<std::vector<unsigned char>*>(context);
					buffer->insert(buffer->end(), (unsigned char*)data, (unsigned char*)data + size);
				}, &vecData, finalWidth, finalHeight, channels, bResizeForTransmit ? resized.data() : pixelData.data(), bResizeForTransmit ? 0 : 90);

			// invoke cb
			if (cbOnDataAvailable != nullptr)
			{
				cbOnDataAvailable(std::move(vecData));
			}
		}
	);

	// Store the thread so we can join it during shutdown
	// SECURITY FIX: Capture manager pointer before spawning thread to avoid TOCTOU race
	GenOnlineServicesManager* pMgr = GenOnlineServicesManager::GetInstance();
	if (pMgr != nullptr)
	{
		std::scoped_lock<std::mutex> lock(pMgr->m_mutexScreenshotThreads);
		pMgr->m_vecScreenshotThreads.push_back(pNewThread);
	}
	else
	{
		// Manager was destroyed, cannot store thread. Thread will leak but won't crash.
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[Screenshot] Manager destroyed before thread could be registered");
	}
}

void GenOnlineServicesManager::CaptureScreenshotPixels(bool bResizeForTransmit, std::function<void(std::vector<unsigned char>)> cbOnDataAvailable)
{
	// GenOnline @bugfix bobtista 13/12/2026 bgfx reads the back buffer back a frame or two later, and the pixels go to the same worker as the D3D capture.
	struct PendingCapture
	{
		bool bResizeForTransmit;
		std::function<void(std::vector<unsigned char>)> cbOnDataAvailable;
		GenOnlineServicesManager* pRequestingManager;
	};
	PendingCapture* pPending = new PendingCapture{ bResizeForTransmit, cbOnDataAvailable, GenOnlineServicesManager::GetInstance() };
	const auto onPixels = [](void* context, unsigned int width, unsigned int height, const unsigned char* bgra)
	{
		std::unique_ptr<PendingCapture> pending(static_cast<PendingCapture*>(context));
		if (GenOnlineServicesManager::GetInstance() != pending->pRequestingManager)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[Screenshot] The bgfx capture arrived after its session ended, so it is discarded");
			return;
		}
		std::vector<uint8_t> pixelData;
		if (bgra == nullptr)
		{
			// The worker turns no pixels into an empty capture, so the probe reports the failure as the D3D path does.
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[Screenshot] The bgfx capture was dropped, so the probe reports a failed capture");
		}
		else
		{
			pixelData.assign(bgra, bgra + (size_t)width * height * 4);
		}
		StartScreenshotWorker(pending->bResizeForTransmit, std::move(pending->cbOnDataAvailable), (int)width, (int)height, (int)width * 4,
			GenOnlineMatchUploads::SurfacePixelFormat::BGRX8888, std::move(pixelData));
	};
	if (Renderer::Request_Screen_Shot_Pixels(onPixels, pPending))
	{
		return;
	}
	delete pPending;
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[Screenshot] The bgfx renderer refused the capture, so the probe reports a failed capture");
	StartScreenshotWorker(bResizeForTransmit, cbOnDataAvailable, 0, 0, 0, GenOnlineMatchUploads::SurfacePixelFormat::BGRX8888, std::vector<uint8_t>());
}

void GenOnlineServicesManager::CaptureScreenshot(bool bResizeForTransmit, std::function<void(std::vector<unsigned char>)> cbOnDataAvailable)
{
	CHECK_MAIN_THREAD;

	bool bSucceeded = false;

	// no callback, nothing to do, early out
	if (cbOnDataAvailable == nullptr)
	{
		return;
	}

	if (Renderer::Supports_Screen_Shot_Pixels())
	{
		CaptureScreenshotPixels(bResizeForTransmit, cbOnDataAvailable);
		return;
	}

	IDirect3DDevice8* device = DX8Wrapper::_Get_D3D_Device8();
	IDirect3DSurface8* backBuffer = nullptr;
	IDirect3DSurface8* copy = nullptr;
	D3DSURFACE_DESC surfaceDesc = {};
	GenOnlineMatchUploads::SurfacePixelFormat pixelFormat = GenOnlineMatchUploads::SurfacePixelFormat::Unsupported;
	D3DLOCKED_RECT locked = {};
	bool bLocked = false;

	// Every step can fail on a lost device or a driver without the format, and a failed step skips the capture.
	if (device != nullptr && SUCCEEDED(device->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &backBuffer)) && backBuffer != nullptr
		&& SUCCEEDED(backBuffer->GetDesc(&surfaceDesc)))
	{
		switch (surfaceDesc.Format)
		{
		case D3DFMT_A8R8G8B8:
		case D3DFMT_X8R8G8B8: pixelFormat = GenOnlineMatchUploads::SurfacePixelFormat::BGRX8888; break;
		case D3DFMT_R8G8B8: pixelFormat = GenOnlineMatchUploads::SurfacePixelFormat::BGR888; break;
		case D3DFMT_R5G6B5: pixelFormat = GenOnlineMatchUploads::SurfacePixelFormat::RGB565; break;
		case D3DFMT_X1R5G5B5:
		case D3DFMT_A1R5G5B5: pixelFormat = GenOnlineMatchUploads::SurfacePixelFormat::XRGB1555; break;
		default: break;
		}

		if (pixelFormat == GenOnlineMatchUploads::SurfacePixelFormat::Unsupported)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[Screenshot] The back buffer format %d is not supported, so no screenshot is taken", (int)surfaceDesc.Format);
		}
		else if (SUCCEEDED(device->CreateImageSurface(surfaceDesc.Width, surfaceDesc.Height, surfaceDesc.Format, &copy)) && copy != nullptr
			&& SUCCEEDED(device->CopyRects(backBuffer, nullptr, 0, copy, nullptr))
			&& SUCCEEDED(copy->LockRect(&locked, nullptr, D3DLOCK_READONLY)) && locked.pBits != nullptr)
		{
			bLocked = true;
		}
	}

	if (bLocked)
	{
		const int width = (int)surfaceDesc.Width;
		const int height = (int)surfaceDesc.Height;
		const int pitch = locked.Pitch;

		// Copy pixel data into an owned buffer before spawning the thread so
		// the surface can be safely unlocked on the main thread immediately after.
		const uint8_t* pSurfaceBytes = static_cast<const uint8_t*>(locked.pBits);
		std::vector<uint8_t> pixelData(pSurfaceBytes, pSurfaceBytes + (size_t)(height - 1) * pitch + (size_t)width * GenOnlineMatchUploads::SurfaceBytesPerPixel(pixelFormat));

		StartScreenshotWorker(bResizeForTransmit, cbOnDataAvailable, width, height, pitch, pixelFormat, std::move(pixelData));

		bSucceeded = true;
	}

	// clean everything up, whether we succeeded or not
	if (bLocked)
	{
		copy->UnlockRect();
	}
	if (copy != nullptr)
	{
		copy->Release();
	}
	if (backBuffer != nullptr)
	{
		backBuffer->Release();
	}

	// callback if failed
	if (!bSucceeded)
	{
		cbOnDataAvailable(std::vector<unsigned char>());
	}
}

void GenOnlineServicesManager::OnLogin(ELoginResult loginResult, const char* szWSAddr, std::function<void(void)> fnWebsocketConnectedCallback)
{
	if (loginResult == ELoginResult::Success)
	{
		GenOnlineAuthInterface* pAuthInterface = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
		if (pAuthInterface != nullptr)
		{
			NetworkMeshLibrary::EnsureInitialized(pAuthInterface->GetUserID());
		}

		// Tear down any previous session's websocket before replacing it.
		if (m_pWebSocket != nullptr)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] OnLogin: shutting down previous websocket before re-login");
			m_pWebSocket->Shutdown();
			m_pWebSocket->m_fnWebsocketConnectedCallback = nullptr;
			m_pWebSocket.reset();
		}

		// connect to WS
		m_pWebSocket = std::make_shared<WebSocket>();

        // the websocket address comes from the route used to log in, not from the service
        const std::string strServiceAddr = szWSAddr ? szWSAddr : "";
        std::string strWebsocketAddr = ServiceConnection::RealtimeHubURLForBase(GetAPIEndpoint(""));
        // the session registration names the hub, which is used only on the origin of the route
        const std::string strAccepted = GenOnlineRealtime::AcceptRealtimeUrl(strServiceAddr, GetAPIEndpoint(""));
        if (!strAccepted.empty())
        {
            strWebsocketAddr = strAccepted;
        }
        else if (!strServiceAddr.empty())
        {
            NetworkLog(ELogVerbosity::LOG_RELEASE, "[Connection] Ignoring a realtime address that is not the hub on the service origin, using %s", strWebsocketAddr.c_str());
        }

        m_pWebSocket->Connect(strWebsocketAddr.c_str(), [=]()
            {
                // Get friends list and blocked list
                // we need to wait until the websocket is connected so we have a session
                GenOnlineSocialInterface* pSocialInterface = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
                if (pSocialInterface == nullptr)
                {
                    return;
                }

                pSocialInterface->GetFriendsList(false, nullptr);
                pSocialInterface->GetBlockList(nullptr);

                if (GenOnlineServicesManager::GetInstance() != nullptr)
                {
                    GenOnlineServicesManager::GetInstance()->ResumePendingUploads();
                    // The service settings load at sign-in, so their switches, feedback among them, hold before the first lobby
                    // refreshes them.
                    GenOnlineServicesManager::GetInstance()->GetAndParseServiceConfig([]() {});
                }

                // and invoke callback
                fnWebsocketConnectedCallback();
            });
	}
}

void GenOnlineServicesManager::Init()
{
	g_MainThreadID = std::this_thread::get_id();

	// initialize child classes, these need the platform handle
	m_pAuthInterface = new GenOnlineAuthInterface();
	m_pLobbyInterface = new GenOnlineLobbyInterface();
	m_pRoomInterface = new GenOnlineRoomsInterface();
	m_pStatsInterface = new GenOnlineStatsInterface();
	m_pMatchmakingInterface = new GenOnlineMatchmakingInterface();
	m_pSocialInterface = new GenOnlineSocialInterface();

	m_pHTTPManager = new HTTPManager();
	m_pHTTPManager->Initialize();

	GenOnlinePluginHost::LoadPlugin(GenOnlineServicesManager::Settings.GetPlugins());

}



void GenOnlineServicesManager::Tick()
{
	struct FailedFileReport
	{
		uint64_t matchID;
		std::string key;
		CaptureFailure failure;
	};
	std::vector<FailedFileReport> failedReports;

	// screenshots
	{
		// send screenshot
		std::scoped_lock<std::mutex> ssLock(m_ScreenshotMutex);


		const int uploadBytesPerSec = std::clamp(m_ServiceConfig.telemetry.screenshot_upload_bytes_per_sec, 16384, 10485760);
		const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
		const bool bMatchOver = TheGameLogic == nullptr || !TheGameLogic->isInMultiplayerGame(); // uploads no longer compete with game traffic

		// screenshot types that already have a presigned URL
		for (auto it = m_vecGuardedSSData.begin(); it != m_vecGuardedSSData.end();)
		{
			S3ScreenshotEntry& screenshotEntry = *it;
			const bool bUnthrottled = bMatchOver || screenshotEntry.screenshotType == EScreenshotType::SCREENSHOT_TYPE_SCORESCREEN;

			if (screenshotEntry.notBefore > now || (!bUnthrottled && m_nextThrottledUploadTime > now))
			{
				++it;
				continue;
			}

			// NOTE: Screenshot types start and end of match are captures and cached in memory until the server tells us where to upload them, so we need to wait for the upload URI

			if ((screenshotEntry.screenshotType == EScreenshotType::SCREENSHOT_TYPE_LOADSCREEN || screenshotEntry.screenshotType == EScreenshotType::SCREENSHOT_TYPE_SCORESCREEN) && screenshotEntry.strSignedURI.empty())
			{
				it = m_vecGuardedSSData.erase(it);
				continue;
			}
			else // we have the data we need, send away
			{
				const int uploadTimeoutMS = GetUploadTimeoutMS(screenshotEntry.expiresAt);
				const bool bScoreScreen = screenshotEntry.screenshotType == EScreenshotType::SCREENSHOT_TYPE_SCORESCREEN;
				const bool bLoadScreen = screenshotEntry.screenshotType == EScreenshotType::SCREENSHOT_TYPE_LOADSCREEN;
				CachedMatchUpload* pRefreshCache = bScoreScreen ? &m_cachedMatchEndUpload : (bLoadScreen ? &m_cachedLoadScreenUpload : nullptr);
				GenOnlineMatchUploads::RefreshBudget* pRefreshBudget = bScoreScreen ? &m_screenshotRefresh : &m_loadScreenRefresh;
				if (uploadTimeoutMS == 0 || (pRefreshCache != nullptr && GenOnlineMatchUploads::ShouldRefreshBeforeUpload(MillisecondsLeft(screenshotEntry.expiresAt), screenshotEntry.vecBytes.size())))
				{
					if (pRefreshCache != nullptr && RequestFreshUploadURLs(screenshotEntry.matchID, *pRefreshBudget))
					{
						NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The screenshot upload URL expires too soon, so fresh URLs are asked for");
						*pRefreshCache = {};
						pRefreshCache->dataMatchID = screenshotEntry.matchID;
						pRefreshCache->bytes = std::move(screenshotEntry.vecBytes);
						it = m_vecGuardedSSData.erase(it);
						continue;
					}
					if (uploadTimeoutMS == 0)
					{
						NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] The screenshot upload URL has expired, so it is not started");
						it = m_vecGuardedSSData.erase(it);
						continue;
					}
				}

				if (!bUnthrottled)
				{
					const int64_t sendMS = (int64_t)screenshotEntry.vecBytes.size() * 1000 / uploadBytesPerSec;
					m_nextThrottledUploadTime = now + std::chrono::milliseconds(sendMS);
				}

                // the delayed upload starts long after the capture, hold the controller from here
                const bool bHoldsController = screenshotEntry.screenshotType == EScreenshotType::SCREENSHOT_TYPE_GAMEPLAY || screenshotEntry.screenshotType == EScreenshotType::SCREENSHOT_TYPE_LOADSCREEN;
                if (bHoldsController && TheNetwork != nullptr && TheNetwork->GetConnectionManager() != nullptr)
                {
                    TheNetwork->GetConnectionManager()->noteScreenshotCapture(true);
                }
                const std::shared_ptr<std::vector<uint8_t>> sentBytes = std::make_shared<std::vector<uint8_t>>(std::move(screenshotEntry.vecBytes));
                const auto startedAt = std::chrono::steady_clock::now();
                if (bScoreScreen)
                {
                    ++m_uploadsInFlight;
                }
                SendUploadBytes(GenOnlineServicesManager::GetInstance()->GetHTTPManager(), screenshotEntry.strSignedURI, screenshotEntry.formFields, "image/jpeg", std::vector<uint8_t>(*sentBytes), [=](bool bSuccess, int statusCode, std::string strBody, HTTPRequest* pReq)
                    {
                        NetworkLog(ELogVerbosity::LOG_RELEASE, "Screenshot upload, result: %d", statusCode);
                        if (bScoreScreen)
                        {
                            --m_uploadsInFlight;
                        }
                        if (screenshotEntry.screenshotType == EScreenshotType::SCREENSHOT_TYPE_SCORESCREEN || screenshotEntry.screenshotType == EScreenshotType::SCREENSHOT_TYPE_LOADSCREEN)
                        {
                            ReportUploadEnd(screenshotEntry.matchID, UploadObjectKey(screenshotEntry.strSignedURI, screenshotEntry.formFields), statusCode, screenshotEntry.expiresAt, startedAt, uploadTimeoutMS);
                        }
                        if (pRefreshCache != nullptr)
                        {
                            const GenOnlineMatchUploads::UploadRetry retry = GenOnlineMatchUploads::ClassifyUploadStatus(statusCode, !screenshotEntry.formFields.empty());
                            if (retry == GenOnlineMatchUploads::UploadRetry::Backoff && screenshotEntry.attempts < GenOnlineMatchUploads::MaxBackoffAttempts)
                            {
                                S3ScreenshotEntry again = screenshotEntry;
                                again.vecBytes = *sentBytes;
                                again.attempts = screenshotEntry.attempts + 1;
                                again.notBefore = std::chrono::steady_clock::now() + std::chrono::milliseconds(GenOnlineMatchUploads::BackoffDelayMS(again.attempts));
                                std::scoped_lock<std::mutex> retryLock(m_ScreenshotMutex);
                                m_vecGuardedSSData.push_back(std::move(again));
                            }
                            else if (retry != GenOnlineMatchUploads::UploadRetry::None && RequestFreshUploadURLs(screenshotEntry.matchID, *pRefreshBudget))
                            {
                                CacheMatchUploadBytes(*pRefreshCache, screenshotEntry.matchID, *sentBytes);
                            }
                        }
                        if (bHoldsController && TheNetwork != nullptr && TheNetwork->GetConnectionManager() != nullptr)
                        {
                            TheNetwork->GetConnectionManager()->noteScreenshotDone();
                        }
                    }, uploadTimeoutMS, bUnthrottled ? 0 : uploadBytesPerSec);
			}

			it = m_vecGuardedSSData.erase(it);
		}

		// screenshots and replays that are cached and awaiting S3 url, and now have said URL
		// The load screen upload waits for the end of the load so it never competes with the synced start of the match.
		if (!m_vecCachedScreenshotBytes_MatchStart.empty() && TheGameLogic != nullptr && !TheGameLogic->isLoadingMap()) // we have data waiting
		{
			if (!m_strCachedScreenshot_MatchStart_S3URI.empty()) // and we have a URL
			{
				// queue it
				S3ScreenshotEntry newEntry;
				newEntry.screenshotType = EScreenshotType::SCREENSHOT_TYPE_LOADSCREEN;
				newEntry.vecBytes = std::move(m_vecCachedScreenshotBytes_MatchStart);
				newEntry.strSignedURI = std::move(m_strCachedScreenshot_MatchStart_S3URI);
				newEntry.matchID = m_loadScreenMatchID;
				newEntry.notBefore = GetScreenshotUploadTime();
				m_vecGuardedSSData.push_back(std::move(newEntry));

				// clear data
                m_vecCachedScreenshotBytes_MatchStart = std::vector<uint8_t>();
				m_strCachedScreenshot_MatchStart_S3URI = std::string();
			}
		}

		// A capture that cannot upload needs the key of its URL before the service can mark the file failed.
		if (m_loadScreenFailure.reason != nullptr && !m_strCachedScreenshot_MatchStart_S3URI.empty())
		{
			failedReports.push_back({ m_loadScreenFailure.matchID, UploadObjectKey(m_strCachedScreenshot_MatchStart_S3URI, UploadFormFields()), m_loadScreenFailure });
			m_strCachedScreenshot_MatchStart_S3URI.clear();
			m_loadScreenFailure = {};
		}
		if (m_scoreScreenFailure.reason != nullptr && m_cachedMatchEndUpload.bytes.empty() && m_cachedMatchEndUpload.uriMatchID == m_scoreScreenFailure.matchID && !m_cachedMatchEndUpload.signedURI.empty())
		{
			failedReports.push_back({ m_scoreScreenFailure.matchID, UploadObjectKey(m_cachedMatchEndUpload.signedURI, m_cachedMatchEndUpload.formFields), m_scoreScreenFailure });
			m_cachedMatchEndUpload = {};
			m_scoreScreenFailure = {};
		}

		if (!m_cachedLoadScreenUpload.bytes.empty() && m_cachedLoadScreenUpload.dataMatchID == m_cachedLoadScreenUpload.uriMatchID && !m_cachedLoadScreenUpload.signedURI.empty())
		{
			S3ScreenshotEntry newEntry;
			newEntry.screenshotType = EScreenshotType::SCREENSHOT_TYPE_LOADSCREEN;
			newEntry.vecBytes = std::move(m_cachedLoadScreenUpload.bytes);
			newEntry.strSignedURI = std::move(m_cachedLoadScreenUpload.signedURI);
			newEntry.expiresAt = m_cachedLoadScreenUpload.expiresAt;
			newEntry.formFields = std::move(m_cachedLoadScreenUpload.formFields);
			newEntry.matchID = m_cachedLoadScreenUpload.dataMatchID;
			m_vecGuardedSSData.push_back(std::move(newEntry));
			m_cachedLoadScreenUpload = {};
		}

        if (!m_cachedMatchEndUpload.bytes.empty()) // we have data waiting
        {
            if (m_cachedMatchEndUpload.dataMatchID == m_cachedMatchEndUpload.uriMatchID && !m_cachedMatchEndUpload.signedURI.empty()) // and we have a matching URL
            {
                // queue it
                S3ScreenshotEntry newEntry;
                newEntry.screenshotType = EScreenshotType::SCREENSHOT_TYPE_SCORESCREEN;
                newEntry.vecBytes = std::move(m_cachedMatchEndUpload.bytes);
                newEntry.strSignedURI = std::move(m_cachedMatchEndUpload.signedURI);
                newEntry.expiresAt = m_cachedMatchEndUpload.expiresAt;
                newEntry.formFields = std::move(m_cachedMatchEndUpload.formFields);
                newEntry.matchID = m_cachedMatchEndUpload.dataMatchID;
                m_vecGuardedSSData.push_back(std::move(newEntry));

                // clear data
                m_cachedMatchEndUpload = {};
            }
        }

        if (!m_cachedReplayUpload.bytes.empty()) // we have data waiting
        {
            if (m_cachedReplayUpload.dataMatchID == m_cachedReplayUpload.uriMatchID && !m_cachedReplayUpload.signedURI.empty() && m_cachedReplayUpload.notBefore <= now) // and we have a matching URL
            {
				StartResultUpload(m_cachedReplayUpload, m_replayRefresh, "Replay", "application/octet-stream");
            }
        }

        // Stats file upload, same pairing rule as the replay
        if (!m_cachedStatsUpload.bytes.empty())
        {
            if (m_cachedStatsUpload.dataMatchID == m_cachedStatsUpload.uriMatchID && !m_cachedStatsUpload.signedURI.empty() && m_cachedStatsUpload.notBefore <= now)
            {
                StartResultUpload(m_cachedStatsUpload, m_statsRefresh, "Stats", "application/gzip");
            }
        }
	}

	GenOnlineStatsInterface* pStats = GetInterface<GenOnlineStatsInterface>();
	for (const FailedFileReport& report : failedReports)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[MediaUpload] A screenshot of match %llu was not captured, so the service is told it failed: %s", report.matchID, report.failure.reason);
		if (pStats != nullptr && !report.key.empty())
		{
			pStats->ReportUpload(report.matchID, report.key, report.failure.reason, 0, report.failure.detail);
		}
	}

	if (m_pWebSocket != nullptr)
	{
		m_pWebSocket->Tick();
	}

	if (m_pHTTPManager != nullptr)
	{
		m_pHTTPManager->Tick();
	}

	GenOnlineRealtimeBridge::TickRest();
	GenOnlineRegionPing::Tick();

	if (m_pAuthInterface != nullptr)
	{
		m_pAuthInterface->Tick();
	}

	if (m_pRoomInterface != nullptr)
	{
		m_pRoomInterface->Tick();
	}

	if (m_pLobbyInterface != nullptr)
	{
		m_pLobbyInterface->Tick();
	}

	if (m_pSocialInterface != nullptr)
	{
		m_pSocialInterface->TickAutoAway();
	}

	TickModerationWarnings();
	TickReportOutcomes();

	if (m_matchLoadedPendingID != 0 && TheGameLogic != nullptr && TheGameLogic->isInInternetGame() && !TheGameLogic->isLoadingMap())
	{
		const uint64_t matchID = m_matchLoadedPendingID;
		m_matchLoadedPendingID = 0;
		GenOnlineRealtime::MatchLoadedRequest request;
		request.match_id = std::to_string(matchID);
		InvokeRealtimeHub(request, [matchID](const GenOnlineRealtime::InvokeOutcome& outcome)
			{
				if (!outcome.Succeeded())
				{
					NetworkLog(ELogVerbosity::LOG_RELEASE, "[LOBBY] MatchLoaded for match %llu failed", matchID);
				}
			});
	}

	NetworkMeshLibrary::Tick();
}

// INT_MIN until InitSentry ran, then the sentry_init result
static int s_sentryInitResult = INT_MIN;
static Bool s_bSentryActive = FALSE;
static const char* s_sentryOffReason = nullptr;

void GenOnlineServicesManager::InitSentry()
{
	GenOnlineCRuntimeFailureHandlers::Install();

	// Initialize libcurl global state here, before any plugins (e.g. EasyAntiCheat) are loaded.
	// This ensures libcurl's internal mutexes are fully initialized before the EAC plugin
	// attempts to use them, preventing an access violation in mtx_do_lock on null mutex state.
	static const CURLcode curlInitialization = curl_global_init(CURL_GLOBAL_DEFAULT);
	if (curlInitialization != CURLE_OK)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[Connection] curl initialization failed (%d)", curlInitialization);
		return;
	}

	const char* unsupportedReason = GenOnlineCrashReports::UnsupportedReason();
	if (unsupportedReason != nullptr)
	{
		s_sentryOffReason = unsupportedReason;
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[Sentry] Off, %s", s_sentryOffReason);
		return;
	}

#if !_DEBUG
	if (GENONLINE_SENTRY_DSN[0] == '\0')
	{
		s_sentryOffReason = "this build has no crash report DSN";
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[Sentry] Off, %s", s_sentryOffReason);
		return;
	}

	// The launcher writes the choice of the user into settings.client.json and the client only reads it.
	if (!GenOnlineClientFile::ReadSendCrashReports(GenOnlineClientFile::DefaultPath()))
	{
		s_sentryOffReason = "send_crash_reports is off in settings.client.json";
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[Sentry] Off, %s", s_sentryOffReason);
		return;
	}

	GenOnlineCrashReports::Settings settings;
	settings.dsn = GENONLINE_SENTRY_DSN;
	settings.release = GetSentryRelease();
	settings.environment = EnvironmentName();

	const int sentryInitResult = GenOnlineCrashReports::Start(settings);
	s_sentryInitResult = sentryInitResult;
	s_bSentryActive = sentryInitResult == 0;
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[Sentry] Init %s (%d)", sentryInitResult == 0 ? "succeeded" : "FAILED", sentryInitResult);

	if (s_bSentryActive)
	{
#if defined(RTS_ZEROHOUR)
		GenOnlineCrashReports::SetTag("game", "generalsmd");
#else
		GenOnlineCrashReports::SetTag("game", "generals");
#endif
	}
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[Sentry] Crash handling: %s", GenOnlineCrashReports::CrashHandlingForLog());

	// scope data set before sentry_init is dropped
	UpdateSentryUser();
#endif
}

void GenOnlineServicesManager::UpdateSentryUser()
{
	if (!IsSentryActive())
	{
		return;
	}

	// The numeric account id is the only player detail a crash report holds.
	int64_t userID = -1;
	GenOnlineAuthInterface* pAuthInterface = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	if (pAuthInterface != nullptr)
	{
		userID = pAuthInterface->GetUserID();
	}
	std::string strUserID = std::format("{}", userID);
	GenOnlineCrashReports::SetTag("user_id", strUserID.c_str());
}

void GenOnlineServicesManager::ShutdownSentry()
{
	s_bSentryActive = FALSE;
	GenOnlineCrashReports::Stop();
}

Bool GenOnlineServicesManager::IsSentryActive()
{
	return s_bSentryActive;
}

Bool GenOnlineServicesManager::ForwardCrashToSentry(struct _EXCEPTION_POINTERS* exceptionInfo, LONG* result)
{
	return GenOnlineCrashReports::ForwardException(exceptionInfo, result) ? TRUE : FALSE;
}

void GenOnlineServicesManager::ReportReleaseCrashToSentry(const char* reason)
{
	if (!s_bSentryActive)
	{
		return;
	}
	GenOnlineCrashReports::ReportReleaseCrash(reason);
}

std::string GenOnlineServicesManager::GetSentryRelease()
{
	// The release is the client version the services see, so a crash and a version check name the same build.
	return "genonline-client@" + GenOnlineRealtime::CompatibilityVersion(GitReleaseTag, GitCommitDate);
}

std::string GenOnlineServicesManager::GetSentryStatus()
{
#if _DEBUG
	return "off in debug builds";
#else
	if (s_sentryOffReason != nullptr)
	{
		return std::format("off, {}", s_sentryOffReason);
	}
	if (s_sentryInitResult == INT_MIN)
	{
		return "not started yet";
	}
	if (s_sentryInitResult != 0)
	{
		return std::format("init FAILED ({})", s_sentryInitResult);
	}
	return "initialized";
#endif
}

void GenOnlineServicesManager::TagRenderBackend()
{
	GenOnlineRenderBackend running = Settings.Render_RunningBackend();
	const bool bgfxFallback = Settings.Render_Backend() == GenOnlineRenderBackend::Bgfx && Settings.Render_Backend_Available(GenOnlineRenderBackend::Bgfx) && running != GenOnlineRenderBackend::Bgfx;
	const bool d3d8Fallback = running == GenOnlineRenderBackend::D3D9Ex && Renderer::Is_Present_D3D8_Fallback();
	if (d3d8Fallback)
	{
		running = GenOnlineRenderBackend::D3D8;
	}
	const char* fallback = "none";
	if (bgfxFallback)
	{
		fallback = d3d8Fallback ? "bgfx_d3d9ex_d3d8" : "bgfx_d3d9ex";
	}
	else if (d3d8Fallback)
	{
		fallback = "d3d9ex_d3d8";
	}
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[Session] Render backend: %s, fallback: %s", GenOnlineRenderBackends::Name(running), fallback);

	if (!IsSentryActive())
	{
		return;
	}
#if !defined(__EMSCRIPTEN__)
	sentry_set_tag("render_backend", GenOnlineRenderBackends::Name(running));
	sentry_set_tag("render_fallback", fallback);
#endif
}

void GenOnlineServicesManager::LogDisplayAdapter()
{
	RenderAdapterIdentifier adapter;
	if (!Renderer::Get_Adapter_Identifier(adapter))
	{
		// TODO: Log the bgfx renderer, vendor and device ids from bgfx::getCaps.
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[Session] GPU: bgfx renderer");
		return;
	}
	if (adapter.description[0] == '\0')
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[Session] GPU: no D3D8 adapter (headless or no device)");
		return;
	}

	const DWORD driverHigh = static_cast<DWORD>(adapter.driver_version >> 32);
	const DWORD driverLow = static_cast<DWORD>(adapter.driver_version);
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[Session] GPU: %.512s (vendor 0x%04lX, device 0x%04lX)", adapter.description, static_cast<unsigned long>(adapter.vendor_id), static_cast<unsigned long>(adapter.device_id));
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[Session] GPU driver: %.512s version %u.%u.%u.%u", adapter.driver,
		static_cast<unsigned int>(HIWORD(driverHigh)), static_cast<unsigned int>(LOWORD(driverHigh)), static_cast<unsigned int>(HIWORD(driverLow)), static_cast<unsigned int>(LOWORD(driverLow)));
}


void WebSocket::Shutdown()
{
	// Return immediately if already shut down to prevent double-shutdown
	// (e.g., GenOnlineServicesManager::Shutdown() calls this before releasing the shared_ptr,
	// and then the shared_ptr destructor also calls Shutdown() via ~WebSocket())
	if (m_bShuttingDown)
	{
		return;
	}

	NetworkLog(ELogVerbosity::LOG_RELEASE, "[WebSocket] Shutdown initiated");
	
	// Signal that we're shutting down
	m_bShuttingDown = true;
	// Parked hub calls capture the interfaces of this instance, so none of them runs after the shutdown.
	m_standbyHubCalls.Clear();
	m_proxyResolution.reset();
	
	// Disconnect from the websocket (handles the connected case)
	Disconnect();

	// Clean up curl easy handle if still active (e.g., mid-connection, not yet fully connected)
	// Disconnect() returns early when m_bConnected is false, so m_pCurlWS may still be alive here
	if (m_pCurlWS != nullptr)
	{
		if (m_pMulti != nullptr)
		{
			curl_multi_remove_handle(m_pMulti, m_pCurlWS);
		}
		curl_easy_cleanup(m_pCurlWS);
		m_pCurlWS = nullptr;
	}

	// Clean up multi handle
	if (m_pMulti != nullptr)
	{
		curl_multi_cleanup(m_pMulti);
		m_pMulti = nullptr;
	}

	// Free headers (may already be freed by Disconnect, but check anyway)
	if (m_pHeaders != nullptr)
	{
		curl_slist_free_all(m_pHeaders);
		m_pHeaders = nullptr;
	}
	
	// Give CURL time to process the disconnect and cease operations
	// This ensures any background I/O threads have completed before we return
	std::this_thread::sleep_for(std::chrono::milliseconds(100));
	
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[WebSocket] Shutdown complete");
}

void WebSocket::SendData_ChangeLobbyPassword(UnicodeString& strNewPassword)
{
	GenOnlineRealtime::SetLobbyPasswordRequest request;
	const std::string password = GenOnlineLobbyPasswordWire(strNewPassword.str());
	request.password = password;
	InvokeHub(request, [password](const GenOnlineRealtime::InvokeOutcome& outcome)
		{
			GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobbyInterface == nullptr)
			{
				return;
			}
			if (outcome.Succeeded())
			{
				pLobbyInterface->GetCurrentLobby().passworded = true;
				pLobbyInterface->GetCurrentLobby().password = password;
			}
			else
			{
				pLobbyInterface->ShowRealtimeLobbyFailure(outcome);
			}
		});
}


void WebSocket::SendData_RemoveLobbyPassword()
{
	// A null password removes it.
	GenOnlineRealtime::SetLobbyPasswordRequest request;
	InvokeHub(request, [](const GenOnlineRealtime::InvokeOutcome& outcome)
		{
			GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobbyInterface == nullptr)
			{
				return;
			}
			if (outcome.Succeeded())
			{
				pLobbyInterface->GetCurrentLobby().passworded = false;
				pLobbyInterface->GetCurrentLobby().password.clear();
			}
			else
			{
				pLobbyInterface->ShowRealtimeLobbyFailure(outcome);
			}
		});
}

void WebSocket::SendData_ChangeName(UnicodeString& strNewName, std::function<void(std::wstring)> onFailure)
{
	GenOnlineRealtime::ProfileUpdateBody body;
	body.name = to_utf8(strNewName.str());
	GenOnlineRealtimeBridge::CallRest(GenOnlineRealtimeBridge::RestMethod::Patch, GenOnlineRealtime::RestMePath(), nlohmann::json(body).dump(), [onFailure](const GenOnlineRealtime::RestOutcome& outcome)
		{
			if (outcome.Succeeded())
			{
				return;
			}
			if (onFailure)
			{
				onFailure(GenOnlineRealtimeBridge::FailureText(outcome));
				return;
			}
			GenOnlineRealtimeBridge::ShowRoomNotice(GenOnlineRealtimeBridge::FailureText(outcome), true);
		});
}


void WebSocket::SendData_FriendMessage(UnicodeString& msg, int64_t target_user_id)
{
	GenOnlineRealtime::SendMessageRequest request;
	request.channel_id = "dm:" + std::to_string(target_user_id);
	request.type = "chat";
	request.content = to_utf8(msg.str());
	InvokeHub(request, [target_user_id](const GenOnlineRealtime::InvokeOutcome& outcome)
		{
			if (outcome.Succeeded())
			{
				return;
			}
			// The failure shows in the conversation with that friend.
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			GenOnlineAuthInterface* pAuth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
			if (pSocial != nullptr && pAuth != nullptr)
			{
				const std::wstring text = L"Not delivered: " + GenOnlineRealtimeBridge::FailureText(outcome);
				pSocial->OnChatMessage(pAuth->GetUserID(), target_user_id, UnicodeString(text.c_str()));
			}
		});
}

void WebSocket::SendData_GroupMessage(UnicodeString& msg, int64_t group_id)
{
	GenOnlineRealtime::SendMessageRequest request;
	request.channel_id = GenOnlineRealtime::GroupMessageChannel(group_id);
	request.type = "chat";
	request.content = to_utf8(msg.str());
	InvokeHub(request, [group_id](const GenOnlineRealtime::InvokeOutcome& outcome)
		{
			if (outcome.Succeeded())
			{
				return;
			}
			// The failure shows in the conversation of that group.
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				const std::wstring reason = outcome.Code() == GenOnlineRealtime::REASON_CHAT_SAME_MATCH ? std::wstring(GenOnlineRealtime::MATCH_GROUP_MESSAGE_TEXT) : GenOnlineRealtimeBridge::FailureText(outcome);
				const std::wstring text = L"Not delivered: " + reason;
				pSocial->OnConversationNote(GenOnlineRealtime::GroupConversationKey(group_id), UnicodeString(text.c_str()));
			}
		});
}

void WebSocket::SendData_LobbyChatMessage(UnicodeString& msg, bool bIsAction, bool bIsAnnouncement, bool bShowAnnouncementToHost)
{
	GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobby == nullptr || !pLobby->IsInLobby())
	{
		return;
	}
	GenOnlineRealtime::SendMessageRequest request;
	request.channel_id = "lobby:" + std::to_string(pLobby->GetCurrentLobby().lobbyID);
	request.type = bIsAnnouncement ? "announcement" : (bIsAction ? "action" : "chat");
	request.content = to_utf8(msg.str());
	InvokeHub(request, [](const GenOnlineRealtime::InvokeOutcome& outcome)
		{
			GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (!outcome.Succeeded() && pLobbyInterface != nullptr)
			{
				pLobbyInterface->ShowRealtimeLobbyFailure(outcome);
			}
		});
}

void WebSocket::SendData_LeaveNetworkRoom()
{
	SendData_JoinNetworkRoom(-1);
}


void WebSocket::SendData_RequestSignalling(int64_t targetUserID)
{
	FireRequestSignalling(targetUserID, std::nullopt);
}

void WebSocket::SendData_RequestSignalling(int64_t targetUserID, int failedAttempt)
{
	FireRequestSignalling(targetUserID, failedAttempt);
}

void WebSocket::FireRequestSignalling(int64_t targetUserID, std::optional<int> failedAttempt)
{
	GenOnlineRealtime::RequestSignallingRequest request;
	request.target_user_id = targetUserID;
	request.failed_attempt = failedAttempt;
	if (!FireHub(request))
	{
		m_pendingSignallingRequests.Put(targetUserID, failedAttempt);
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[SIGNAL] RequestSignalling for %lld with failed attempt %d queued, the hub is not ready", targetUserID, failedAttempt.value_or(0));
	}
}

void WebSocket::SendData_ReportPeerTransport(int64_t targetUserID, const std::string& transport)
{
	GenOnlineRealtime::ReportPeerTransportRequest request;
	request.target_user_id = targetUserID;
	request.transport = transport;
	if (!FireHub(request))
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[SIGNAL] ReportPeerTransport for %lld dropped, the hub is not ready", targetUserID);
	}
}

void WebSocket::SendData_ReportLinkHealth(const std::vector<GenOnlineRealtime::LinkReport>& links)
{
	GenOnlineRealtime::ReportLinkHealthRequest request;
	request.links = links;
	FireHub(request);
}

void WebSocket::SendData_Signalling(int64_t targetUserID, std::vector<uint8_t> vecPayload)
{
	GenOnlineRealtime::SignalRequest request;
	request.to = targetUserID;
	request.payload = GenOnlineRealtime::EncodePeerPayload(vecPayload);
	if (!FireHub(request))
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[SIGNAL] Signal for %lld dropped, the hub is not ready", targetUserID);
	}
}

void WebSocket::SendData_StartGame()
{
	GenOnlineRealtime::StartGameRequest request;
	InvokeHub(request, [](const GenOnlineRealtime::InvokeOutcome& outcome)
		{
			GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobbyInterface != nullptr)
			{
				pLobbyInterface->OnRealtimeStartGameOutcome(outcome);
			}
		});
}
