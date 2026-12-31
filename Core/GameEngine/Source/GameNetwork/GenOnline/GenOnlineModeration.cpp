#include "GameNetwork/GenOnline/GenOnlineModeration.h"

#include "GameNetwork/GenOnline/GenOnlineInclude.h"
#include "GameNetwork/GenOnline/GenOnlineInit.h"
#include "GameNetwork/GenOnline/GenOnlineLobbyInterface.h"
#include "GameNetwork/GenOnline/GenOnlineAuth.h"
#include "GameNetwork/GenOnline/GenOnlineRoomsInterface.h"
#include "GameNetwork/GenOnline/GenOnlineSocialInterface.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GameSpy/MainMenuUtils.h"
#include "GameNetwork/GenOnline/GenOnlineMainMenuUtils.h"
#include "GameClient/GameText.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GenOnlineMenus.h"
#include "GameClient/InGameUI.h"
#include "GameClient/MessageBox.h"
#include "GameClient/LanguageFilter.h"
#include "GameClient/GenOnlineChatWrap.h"
#include "GameNetwork/GenOnline/GenOnlineChatFilter.h"
#include "GameNetwork/GenOnline/GenOnlineChatFilterList.h"
#include "GameNetwork/GenOnline/GenOnlineClientFile.h"
#include "GameNetwork/GenOnline/HTTP/HTTPManager.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeModerationWarning.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeNoticeText.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeObserverChat.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeReportOutcome.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeChatTranslations.h"
#include "GameNetwork/GenOnline/GenOnlineRealtimeBridge.h"
#include "GameNetwork/GenOnline/GenOnlineGame.h"
#include "GameNetwork/LANAPICallbacks.h"

#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <windows.h>
#if defined(_WIN32)
#include <shellapi.h>
#endif

namespace
{
	enum class EModerationDialogContext
	{
		LOGIN,
		ACTIVE_SESSION
	};

	void LeaveLoginScreen()
	{
		TheShell->pop();
	}

	void OpenDiscord()
	{
		ShellExecuteA(nullptr, "open", "https://discord.generals.online", nullptr, nullptr, SW_SHOWNORMAL);
	}

	void OpenDiscordFromLogin()
	{
		OpenDiscord();
		LeaveLoginScreen();
	}

	std::wstring GetNormalizedReason(const std::string& reason)
	{
		try
		{
			return NormalizeSingleLineText(from_utf8(reason));
		}
		catch (const std::range_error&)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[MODERATION]: Ignoring an invalid UTF-8 reason");
			return std::wstring();
		}
	}

	void AppendReason(std::wstring& message, const std::string& reason)
	{
		const std::wstring normalizedReason = GetNormalizedReason(reason);
		if (!normalizedReason.empty())
		{
			message += L"\n\nReason: ";
			message += normalizedReason;
		}
	}

	void ShowModerationDialog(
		UnicodeString title,
		std::wstring message,
		const std::string& reason,
		EModerationDialogContext context)
	{
		AppendReason(message, reason);
		message += L"\n\nVisit Discord for more information or support.";

		GameWinMsgBoxFunc discordCallback = OpenDiscord;
		GameWinMsgBoxFunc closeCallback = nullptr;
		if (context == EModerationDialogContext::LOGIN)
		{
			discordCallback = OpenDiscordFromLogin;
			closeCallback = LeaveLoginScreen;
		}

		GSMessageBoxOkCancelWithLabels(
			title,
			UnicodeString(message.c_str()),
			UnicodeString(L"Discord"),
			UnicodeString(L"Close"),
			discordCallback,
			closeCallback);
	}

	void ShowBanDialog(const OnlineBanDetails& ban, EModerationDialogContext context)
	{
		ShowModerationDialog(
			UnicodeString(L"Banned"),
			from_utf8(GenOnlineRealtime::BanDialogText(ban.expiresAt, ban.bKnown, GenOnlineLocalTimeText)),
			ban.reason,
			context);
	}
}

void ShowLoginBanDialog(const OnlineBanDetails& ban)
{
	// GenOnline @feature arcticdolphin 09/11/2026 The ban notice ends a sign-in in the dialog, which closes first, so its buttons then have no screen to leave.
	if (GOSignInDialogIsOpen())
	{
		GenOnlineCancelPatchCheckCallbackAndReopenDropdown();
		ShowBanDialog(ban, EModerationDialogContext::ACTIVE_SESSION);
		return;
	}

	ShowBanDialog(ban, EModerationDialogContext::LOGIN);
}

void ShowChatRateLimitNotice(const std::string& reason, const std::string& scopeType)
{
	using namespace std::chrono;

	const std::wstring normalizedReason = GetNormalizedReason(reason);
	if (normalizedReason.empty())
	{
		return;
	}

	using NoticeKey = std::pair<std::string, std::wstring>;
	static std::map<NoticeKey, steady_clock::time_point> lastNotices;

	const auto now = steady_clock::now();
	const auto window = seconds(9);
	for (auto it = lastNotices.begin(); it != lastNotices.end();)
	{
		if (now - it->second >= window)
		{
			it = lastNotices.erase(it);
		}
		else
		{
			++it;
		}
	}

	const NoticeKey key(scopeType, normalizedReason);
	if (lastNotices.find(key) != lastNotices.end())
	{
		return;
	}
	lastNotices[key] = now;

	UnicodeString message(normalizedReason.c_str());
	const Color color = DetermineSystemNoticeColor(true, false);
	if (scopeType == "lobby")
	{
		GenOnlineLobbyInterface* lobbyInterface =
			GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
		if (lobbyInterface != nullptr && lobbyInterface->m_OnChatCallback != nullptr)
		{
			lobbyInterface->m_OnChatCallback(message, color);
		}
		return;
	}

	GenOnlineRoomsInterface* roomsInterface =
		GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
	if (roomsInterface != nullptr && roomsInterface->m_OnChatCallback != nullptr)
	{
		roomsInterface->m_OnChatCallback(message, color);
	}
}

void HandleModerationBan(const OnlineBanDetails& ban)
{
	GenOnlineServicesManager* manager = GenOnlineServicesManager::GetInstance();
	if (manager == nullptr || IsModerationTeardownReason(manager->GetTeardownReason()))
	{
		return;
	}
	manager->SetPendingFullTeardown(EGOTearDownReason::MODERATION_BAN);
	ShowBanDialog(ban, EModerationDialogContext::ACTIVE_SESSION);
}

void HandleModerationKick(const std::string& reason)
{
	GenOnlineServicesManager* manager = GenOnlineServicesManager::GetInstance();
	if (manager == nullptr || IsModerationTeardownReason(manager->GetTeardownReason()))
	{
		return;
	}
	manager->SetPendingFullTeardown(EGOTearDownReason::MODERATION_KICK);
	ShowModerationDialog(
		UnicodeString(L"Kicked"),
		from_utf8(GenOnlineRealtime::KickDialogText()),
		reason,
		EModerationDialogContext::ACTIVE_SESSION);
}

namespace
{
	GenOnlineRealtime::ModerationWarningQueue s_warnings;

	void AcknowledgeClosedWarning()
	{
		const int64_t sanctionID = s_warnings.Close();
		if (sanctionID <= 0)
		{
			return;
		}
		GenOnlineRealtime::AcknowledgeWarningRequest request;
		request.sanction_id = sanctionID;
		// A failed acknowledgement only means the warning shows again at the next sign-in.
		InvokeRealtimeHub(request, [sanctionID](const GenOnlineRealtime::InvokeOutcome& outcome)
			{
				if (!outcome.Succeeded())
				{
					NetworkLog(ELogVerbosity::LOG_RELEASE, "[MODERATION]: AcknowledgeWarning for sanction %lld failed", static_cast<long long>(sanctionID));
				}
			});
	}
}

void HandleModerationWarning(int64_t sanctionID, const std::string& reason)
{
	s_warnings.Add(sanctionID, reason);
}

void TickModerationWarnings()
{
	const bool bInMatch = TheGameLogic != nullptr && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	const GenOnlineRealtime::ModerationWarning* warning = s_warnings.Next(!bInMatch);
	if (warning == nullptr)
	{
		return;
	}
	std::wstring message = from_utf8(GenOnlineRealtime::WarningDialogText());
	AppendReason(message, warning->reason);
	// The plain message box survives the GameSpy message boxes, which replace each other without calling back.
	MessageBoxOk(UnicodeString(L"Warning"), UnicodeString(message.c_str()), AcknowledgeClosedWarning);
}

void ClearModerationWarnings()
{
	s_warnings.Clear();
}

namespace
{
	GenOnlineRealtime::ReportOutcomeQueue s_reportOutcomes;

	void CloseReportOutcome()
	{
		s_reportOutcomes.Close();
	}
}

void HandleReportOutcome(const GenOnlineRealtime::ReportOutcomeEvent& outcome)
{
	const GenOnlineRealtime::ReportOutcomeKind kind = GenOnlineRealtime::ReportOutcomeKindOf(outcome.outcome);
	if (kind != GenOnlineRealtime::ReportOutcomeKind::ActionTaken && kind != GenOnlineRealtime::ReportOutcomeKind::NoAction)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[MODERATION]: ReportOutcome for report %lld has the unknown outcome %s", static_cast<long long>(outcome.report_id), outcome.outcome.c_str());
		return;
	}
	const std::wstring date = from_utf8(GenOnlineRealtime::ReportDateText(outcome.reported_at, GenOnlineLocalTimeText));
	const std::wstring category = from_utf8(GenOnlineRealtime::ReportCategoryLabel(outcome.category));
	const UnicodeString text = kind == GenOnlineRealtime::ReportOutcomeKind::ActionTaken
		? TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:GenOnlineReportOutcomeActionTaken", L"A report you made on %ls about %ls: action was taken.", date.c_str(), category.c_str())
		: TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:GenOnlineReportOutcomeNoAction", L"A report you made on %ls about %ls: no action was taken.", date.c_str(), category.c_str());
	s_reportOutcomes.Add(outcome.report_id, to_utf8(text.str()));
}

void TickReportOutcomes()
{
	const bool bInMatch = TheGameLogic != nullptr && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	const GenOnlineRealtime::ModerationWarning* notice = s_reportOutcomes.Next(!bInMatch);
	if (notice == nullptr)
	{
		return;
	}
	MessageBoxOk(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineReportOutcomeTitle", L"Report update"), UnicodeString(from_utf8(notice->reason).c_str()), CloseReportOutcome);
}

void ClearReportOutcomes()
{
	s_reportOutcomes.Clear();
}

namespace
{
	GenOnlineRealtime::ChatMute s_ownChatMute;
	GenOnlineRealtime::ChatMuteList s_memberChatMutes;
	std::set<int64_t> s_observerChatEveryone;
	GenOnlineRealtime::MatchReportLedger s_matchReports;
	GenOnlineRealtime::MatchChatMirrorLimit s_mirrorLimit;

	int64_t UtcNowMs()
	{
		using namespace std::chrono;
		return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
	}
}

void RefreshOwnChatMute()
{
	GenOnlineAuthInterface* pAuth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	const int64_t requestedUserID = pAuth != nullptr ? pAuth->GetUserID() : -1;
	GenOnlineRealtimeBridge::CallRest(GenOnlineRealtimeBridge::RestMethod::Get, GenOnlineRealtime::RestMePath(), std::string(), [requestedUserID](const GenOnlineRealtime::RestOutcome& outcome)
		{
			// A sign-out or another sign-in while the call ran must not leave the mute of the earlier user behind.
			GenOnlineAuthInterface* pCurrentAuth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
			if (requestedUserID <= 0 || pCurrentAuth == nullptr || pCurrentAuth->GetUserID() != requestedUserID)
			{
				return;
			}
			GenOnlineRealtime::MeChatMuteResponse me;
			if (!outcome.Data(me))
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[MODERATION]: The chat mute could not be read, status %d", outcome.status);
				return;
			}
			s_ownChatMute = GenOnlineRealtime::ChatMuteFromField(me.muted_until);
		});
}

void ApplyModerationNoticeToChatMute(const GenOnlineRealtime::ModerationNoticeEvent& notice)
{
	s_ownChatMute = GenOnlineRealtime::OwnChatMuteAfterNotice(s_ownChatMute, notice);
}

void SetMemberChatMute(int64_t userID, const std::optional<std::string>& mutedUntil)
{
	s_memberChatMutes.Set(userID, GenOnlineRealtime::ChatMuteFromField(mutedUntil));
}

bool IsMemberChatMuted(int64_t userID)
{
	return s_memberChatMutes.IsMuted(userID, UtcNowMs());
}

void SetMemberObserverChatEveryone(int64_t userID, bool bAllowed)
{
	if (bAllowed)
	{
		s_observerChatEveryone.insert(userID);
	}
	else
	{
		s_observerChatEveryone.erase(userID);
	}
}

namespace
{
	struct ShownMatchChatLine
	{
		UnicodeString shown;
		int64_t authorID = 0;
		std::string text;
	};

	GenOnlineRealtime::ChatTranslationStore s_chatTranslations;
	// The in-game message area shows six lines, so a few more are always enough.
	std::deque<ShownMatchChatLine> s_shownMatchChatLines;
	constexpr size_t MAX_SHOWN_MATCH_CHAT_LINES = 16;

	UnicodeString Unicode(const std::string* utf8)
	{
		return utf8 != nullptr ? UnicodeString(from_utf8(*utf8).c_str()) : UnicodeString::TheEmptyString;
	}
}

void ClearChatMutes()
{
	s_ownChatMute = GenOnlineRealtime::ChatMute();
	s_memberChatMutes.Clear();
	s_observerChatEveryone.clear();
	s_chatTranslations.Clear();
	s_shownMatchChatLines.clear();
}

void AddChatTranslation(const GenOnlineRealtime::MessageTranslationEvent& event)
{
	s_chatTranslations.Add(event);
}

UnicodeString ChatTranslationOfMessage(const std::string& messageID)
{
	return Unicode(s_chatTranslations.ForMessage(messageID));
}

// "Original (FR): text", or "Original: text" when the service named no language.
static UnicodeString OriginalTooltip(const std::string& language, const UnicodeString& original)
{
	UnicodeString tooltip = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOChatOriginal", L"Original");
	if (!language.empty())
	{
		tooltip.concat(L" (");
		tooltip.concat(UnicodeString(from_utf8(language).c_str()));
		tooltip.concat(L")");
	}
	tooltip.concat(L": ");
	tooltip.concat(original);
	return tooltip;
}

UnicodeString ChatTranslationTooltipOfMessage(const std::string& messageID)
{
	const std::string* translation = s_chatTranslations.ForMessage(messageID);
	if (GenOnlineServicesManager::Settings.Chat_ReplaceWithTranslation() && translation != nullptr)
	{
		const std::string language = GenOnlineRealtime::ChatTranslationStore::LanguageTag(*translation, s_chatTranslations.LanguageOfMessage(messageID));
		return OriginalTooltip(language, Unicode(s_chatTranslations.OriginalOfMessage(messageID)));
	}
	return ChatTranslationOfMessage(messageID);
}

// The shown in-game line that matches, nullptr when none does or when different originals look the same.
static const ShownMatchChatLine* FindShownMatchLine(const UnicodeString& shownLine)
{
	const ShownMatchChatLine* found = nullptr;
	for (auto it = s_shownMatchChatLines.rbegin(); it != s_shownMatchChatLines.rend(); ++it)
	{
		if (it->shown.compare(shownLine) != 0)
		{
			continue;
		}
		if (found != nullptr && (found->authorID != it->authorID || found->text != it->text))
		{
			return nullptr;
		}
		found = &*it;
	}
	return found;
}

UnicodeString MatchChatOriginalTooltip(const UnicodeString& shownLine)
{
	const ShownMatchChatLine* found = FindShownMatchLine(shownLine);
	const std::string* translation = found != nullptr ? s_chatTranslations.ForMatchLine(found->authorID, found->text) : nullptr;
	const std::string language = translation != nullptr
		? GenOnlineRealtime::ChatTranslationStore::LanguageTag(*translation, s_chatTranslations.LanguageOfMatchLine(found->authorID, found->text)) : std::string();
	return OriginalTooltip(language, shownLine);
}

bool MatchChatTranslatedLine(const UnicodeString& shownLine, UnicodeString& translatedLine)
{
	if (!GenOnlineServicesManager::Settings.Chat_ReplaceWithTranslation())
	{
		return false;
	}
	const ShownMatchChatLine* found = FindShownMatchLine(shownLine);
	const std::string* translation = found != nullptr ? s_chatTranslations.ForMatchLine(found->authorID, found->text) : nullptr;
	if (translation == nullptr)
	{
		return false;
	}
	// The shown line ends with the text its author wrote, and everything before it stays.
	const std::wstring shown = shownLine.str();
	const std::wstring written = from_utf8(found->text);
	if (written.empty() || shown.size() < written.size() || shown.compare(shown.size() - written.size(), written.size(), written) != 0)
	{
		return false;
	}
	const std::wstring line = shown.substr(0, shown.size() - written.size()) + from_utf8(GenOnlineRealtime::ChatTranslationStore::Plain(*translation));
	translatedLine = UnicodeString(line.c_str());
	translatedLine.concat(GenOnlineTranslatedLineMark());
	return true;
}

void NoteMatchChatLine(const UnicodeString& shownLine, int slot, const UnicodeString& text)
{
	if (!IsOnlineMatch())
	{
		return;
	}
	ShownMatchChatLine line;
	line.shown = shownLine;
	line.authorID = TheGenOnlineGame->getUserOfSlot(slot);
	line.text = to_utf8(text.str());
	s_shownMatchChatLines.push_back(line);
	if (s_shownMatchChatLines.size() > MAX_SHOWN_MATCH_CHAT_LINES)
	{
		s_shownMatchChatLines.pop_front();
	}
}

UnicodeString MatchChatTranslationOfLine(const UnicodeString& shownLine)
{
	const ShownMatchChatLine* found = nullptr;
	for (auto it = s_shownMatchChatLines.rbegin(); it != s_shownMatchChatLines.rend(); ++it)
	{
		if (it->shown.compare(shownLine) != 0)
		{
			continue;
		}
		// Filtered lines of different originals can look the same, and then no line is the right one to translate.
		if (found != nullptr && (found->authorID != it->authorID || found->text != it->text))
		{
			return UnicodeString::TheEmptyString;
		}
		found = &*it;
	}
	return found != nullptr ? Unicode(s_chatTranslations.ForMatchLine(found->authorID, found->text)) : UnicodeString::TheEmptyString;
}

bool IsOnlineMatch()
{
	return TheGameLogic != nullptr && TheGameLogic->getGameMode() == GAME_INTERNET && TheGenOnlineGame != nullptr;
}

std::wstring OwnMatchChatBlockedText()
{
	if (!GenOnlineRealtime::BlocksOwnMatchChat(IsOnlineMatch(), s_ownChatMute, UtcNowMs()))
	{
		return std::wstring();
	}
	return from_utf8(GenOnlineRealtime::MutedSendText(s_ownChatMute, GenOnlineLocalTimeText));
}

bool ShowsMatchChatLineFromSlot(int slot, bool bLocalObserver, bool bFromObserver)
{
	const bool bMarked = IsOnlineMatch() && s_observerChatEveryone.count(TheGenOnlineGame->getUserOfSlot(slot)) > 0;
	return GenOnlineRealtime::ShowsMatchChatLine(bLocalObserver, bFromObserver, bMarked);
}

bool LocalObserverChatsToEveryone()
{
	return IsOnlineMatch() && GenOnlineRealtimeBridge::HasPermission(GenOnlineRealtime::PERMISSION_OBSERVER_CHAT_EVERYONE);
}

bool DropsIncomingMatchChatFromSlot(int slot, bool bFromLocalPlayer)
{
	const bool bOnline = IsOnlineMatch();
	const int64_t senderUserID = bOnline ? TheGenOnlineGame->getUserOfSlot(slot) : -1;
	return GenOnlineRealtime::DropsIncomingMatchChat(bOnline, bFromLocalPlayer, senderUserID, s_memberChatMutes, UtcNowMs());
}

namespace
{
	GenOnlineChatFilterList::List s_chatFilterList;
	bool s_bChatFilterListLoaded = false;
	bool s_bChatFilterCacheRead = false;
	GenOnlineChatFilterList::FetchState s_chatFilterFetch;
	std::string s_announcedChatFilterRevision;

	// The test and the live services keep their lists in separate files, like the logins.
	std::wstring ChatFilterCachePath()
	{
		const std::wstring root = GenOnlineClientFile::RootFolder();
		if (root.empty())
		{
			return std::wstring();
		}
#if !defined(_WIN32)
		return (std::filesystem::path(root) / (GenOnlineServicesManager::GetEnvironment() == GenOnlineServicesManager::EEnvironment::TEST ? "chat_filter_env_test.json" : "chat_filter.json")).wstring();
#else
		return root + (GenOnlineServicesManager::GetEnvironment() == GenOnlineServicesManager::EEnvironment::TEST ? L"\\chat_filter_env_test.json" : L"\\chat_filter.json");
#endif
	}

	// The last good list on disk lets the filter work offline and before the first download.
	void ReadChatFilterCache()
	{
		if (s_bChatFilterCacheRead)
		{
			return;
		}
		s_bChatFilterCacheRead = true;
		const std::wstring path = ChatFilterCachePath();
		if (path.empty())
		{
			return;
		}
#if !defined(_WIN32)
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
#else
		std::ifstream file(path, std::ios::binary);
#endif
		const std::string body((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		if (!body.empty() && GenOnlineChatFilterList::Parse(body, s_chatFilterList))
		{
			s_bChatFilterListLoaded = true;
		}
	}

	void WriteChatFilterCache(const std::string& body)
	{
		const std::wstring path = ChatFilterCachePath();
		if (path.empty())
		{
			return;
		}
		std::error_code ec;
		std::filesystem::create_directories(GenOnlineClientFile::RootFolder(), ec);
		const std::wstring tempPath = path + L".tmp";
		{
#if !defined(_WIN32)
			std::ofstream file(std::filesystem::path(tempPath), std::ios::binary | std::ios::trunc);
#else
			std::ofstream file(tempPath, std::ios::binary | std::ios::trunc);
#endif
			file.write(body.data(), static_cast<std::streamsize>(body.size()));
			if (!file.good())
			{
				return;
			}
		}
#if !defined(_WIN32)
		std::filesystem::rename(tempPath, path, ec);
		if (ec)
		{
			std::filesystem::remove(tempPath, ec);
		}
#else
		if (MoveFileExW(tempPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0)
		{
			DeleteFileW(tempPath.c_str());
		}
#endif
	}

	void FetchChatFilterList(bool bBypassCache)
	{
		const std::string strOrigin = GenOnlineAuthInterface::ServiceOrigin();
		if (strOrigin.empty())
		{
			return;
		}
		unsigned generation = 0;
		if (!s_chatFilterFetch.Begin(generation))
		{
			return;
		}
		ReadChatFilterCache();
		const std::string strURI = strOrigin + "/api/v1/chat/filter";
		const std::string strIfNoneMatch = s_bChatFilterListLoaded ? GenOnlineChatFilterList::IfNoneMatch(s_chatFilterList.revision) : std::string();
		GenOnlineRealtimeBridge::SendWithStandbyRetry("GET /api/v1/chat/filter",
			[strURI, strIfNoneMatch, bBypassCache](GenOnlineRealtimeBridge::HTTPDoneCallback fnAnswer)
			{
				GenOnlineServicesManager* pServices = GenOnlineServicesManager::GetInstance();
				if (pServices == nullptr || pServices->GetHTTPManager() == nullptr)
				{
					fnAnswer(false, 0, std::string(), nullptr);
					return;
				}
				// The list is anonymous, so the request carries no session.
				std::map<std::string, std::string> mapHeaders;
				if (!strIfNoneMatch.empty())
				{
					mapHeaders["If-None-Match"] = strIfNoneMatch;
				}
				if (bBypassCache)
				{
					// A cache on the way may hold the old list for its max-age of 300 seconds.
					mapHeaders["Cache-Control"] = "no-cache";
					mapHeaders["Pragma"] = "no-cache";
				}
				pServices->GetHTTPManager()->SendGETRequest(strURI.c_str(), EIPProtocolVersion::DONT_CARE, mapHeaders, fnAnswer);
			},
			[generation](bool bSuccess, int statusCode, std::string strBody, HTTPRequest* pReq)
			{
				bool bAgain = false;
				if (!s_chatFilterFetch.Finish(generation, bAgain))
				{
					return;
				}
				GenOnlineChatFilterList::List list;
				if (bSuccess && statusCode == 200 && GenOnlineChatFilterList::Parse(strBody, list))
				{
					s_chatFilterList = std::move(list);
					s_bChatFilterListLoaded = true;
					WriteChatFilterCache(strBody);
					NetworkLog(ELogVerbosity::LOG_RELEASE, "[MODERATION]: Chat filter list %s loaded", s_chatFilterList.revision.c_str());
				}
				else if (!(bSuccess && statusCode == 304))
				{
					NetworkLog(ELogVerbosity::LOG_RELEASE, "[MODERATION]: The chat filter list could not be read, status %d, the last good list stays", statusCode);
				}
				if (bAgain)
				{
					if (GenOnlineChatFilterList::ShouldFetch(s_bChatFilterListLoaded ? s_chatFilterList.revision : std::string(), s_announcedChatFilterRevision, false))
					{
						FetchChatFilterList(true);
					}
				}
			});
	}
}

void OnChatFilterRevision(const std::string& revision, bool bSessionStart, bool bBypassCache)
{
	ReadChatFilterCache();
	s_announcedChatFilterRevision = revision;
	if (GenOnlineChatFilterList::ShouldFetch(s_bChatFilterListLoaded ? s_chatFilterList.revision : std::string(), revision, bSessionStart))
	{
		FetchChatFilterList(bBypassCache);
	}
}

void ResetChatFilterFetch()
{
	s_chatFilterFetch.Reset();
}

void FilterInboundChat(UnicodeString& text, bool bFromLocalPlayer)
{
	const GenOnlineChatFilterList::Level level = GenOnlineServicesManager::Settings.Chat_FilterLevel();
	if (!GenOnlineChatFilter::FiltersLine(level, bFromLocalPlayer))
	{
		return;
	}
	ReadChatFilterCache();
	if (s_bChatFilterListLoaded)
	{
		std::wstring line(text.str());
		if (GenOnlineChatFilterList::Mask(s_chatFilterList, line, level))
		{
			text = UnicodeString(line.c_str());
		}
	}
	else if (GenOnlineChatFilter::UsesRetailWords(level, s_bChatFilterListLoaded) && TheLanguageFilter != nullptr)
	{
		TheLanguageFilter->filterLine(text);
	}
}

std::string FilterInboundText(const std::string& utf8Text, int64_t authorUserID)
{
	if (GenOnlineServicesManager::Settings.Chat_FilterLevel() == GenOnlineChatFilterList::Level::Off || utf8Text.empty())
	{
		return utf8Text;
	}
	GenOnlineAuthInterface* pAuth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	UnicodeString text(from_utf8(utf8Text).c_str());
	FilterInboundChat(text, pAuth != nullptr && pAuth->GetUserID() == authorUserID);
	return to_utf8(text.str());
}

void MirrorMatchChatLine(const std::wstring& text, GenOnlineRealtime::MatchChatScope scope, int playerMask)
{
	if (!IsOnlineMatch())
	{
		return;
	}
	GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	const uint64_t matchID = pLobby != nullptr ? pLobby->GetCurrentMatchID() : 0;
	if (matchID == 0)
	{
		return;
	}
	std::vector<int64_t> slotUserIDs;
	for (Int slot = 0; slot < MAX_SLOTS; ++slot)
	{
		slotUserIDs.push_back(TheGenOnlineGame->getUserOfSlot(slot));
	}
	GenOnlineRealtime::MatchChatBody body;
	if (!GenOnlineRealtime::BuildMatchChatBody(scope, to_utf8(text), playerMask, slotUserIDs, TheGenOnlineGame->getLocalSlotNum(), body))
	{
		return;
	}
	const GenOnlineRealtime::MirrorAdmission admission = s_mirrorLimit.Admit(UtcNowMs());
	if (admission != GenOnlineRealtime::MirrorAdmission::Allowed)
	{
		if (admission == GenOnlineRealtime::MirrorAdmission::StartsDropping)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[MODERATION]: In-game chat mirror over 20 lines per 10 seconds, dropping lines until it recovers");
		}
		return;
	}
	GenOnlineRealtimeBridge::CallRestBestEffort(GenOnlineRealtimeBridge::RestMethod::Post, GenOnlineRealtime::RestMatchChatPath((int64_t)matchID), nlohmann::json(body).dump(), [](const GenOnlineRealtime::RestOutcome& outcome)
		{
			if (!outcome.Succeeded())
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[MODERATION]: In-game chat mirror dropped: %s", GenOnlineRealtime::MatchChatFailureText(outcome).c_str());
			}
		});
}

namespace
{
	int64_t CurrentMatchID()
	{
		GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
		return pLobby != nullptr ? (int64_t)pLobby->GetCurrentMatchID() : 0;
	}

	void ShowMatchLine(const std::wstring& text)
	{
		if (TheInGameUI != nullptr)
		{
			TheInGameUI->message(L"%ls", text.c_str());
		}
	}
}

bool ShowsMatchReportForSlot(int slot)
{
	const bool bOnline = IsOnlineMatch();
	const GameSlot* pSlot = bOnline ? TheGenOnlineGame->getConstSlot(slot) : nullptr;
	if (pSlot == nullptr)
	{
		return false;
	}
	const int64_t userID = TheGenOnlineGame->getUserOfSlot(slot);
	const bool bReplay = TheGameLogic != nullptr && TheGameLogic->isInReplayGame();
	return GenOnlineRealtime::ShowsMatchReport(bOnline, bReplay, pSlot->isHuman(), slot == TheGenOnlineGame->getLocalSlotNum(), userID, s_matchReports.Has(CurrentMatchID(), userID));
}

bool ShowsMatchBlockForSlot(int slot)
{
	const bool bOnline = IsOnlineMatch();
	const GameSlot* pSlot = bOnline ? TheGenOnlineGame->getConstSlot(slot) : nullptr;
	if (pSlot == nullptr)
	{
		return false;
	}
	const bool bReplay = TheGameLogic != nullptr && TheGameLogic->isInReplayGame();
	return GenOnlineRealtime::ShowsMatchBlock(bOnline, bReplay, pSlot->isHuman(), slot == TheGenOnlineGame->getLocalSlotNum(), TheGenOnlineGame->getUserOfSlot(slot));
}

bool IsUserBlocked(int64_t userID)
{
	GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
	return pSocial != nullptr && userID > 0 && pSocial->IsUserIgnored(userID);
}

bool IsMatchSlotBlocked(int slot)
{
	return IsUserBlocked(UserOfMatchSlot(slot));
}

void ToggleMatchSlotBlock(int slot)
{
	if (ShowsMatchBlockForSlot(slot))
	{
		ToggleUserBlock(UserOfMatchSlot(slot));
	}
}

void ToggleUserBlock(int64_t userID)
{
	GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
	if (pSocial == nullptr || userID <= 0)
	{
		return;
	}
	if (pSocial->IsUserIgnored(userID))
	{
		pSocial->UnignoreUser(userID);
	}
	else
	{
		pSocial->IgnoreUser(userID);
	}
}

int64_t UserOfMatchSlot(int slot)
{
	return IsOnlineMatch() && TheGenOnlineGame->getConstSlot(slot) != nullptr ? TheGenOnlineGame->getUserOfSlot(slot) : 0;
}

void ReportMatchPlayer(int slot, int categoryIndex)
{
	if (!ShowsMatchReportForSlot(slot))
	{
		return;
	}
	ReportMatchUser(TheGenOnlineGame->getUserOfSlot(slot), categoryIndex, ShowMatchLine);
}

bool CanReportMatchUser(int64_t userID)
{
	return userID > 0 && !s_matchReports.Has(CurrentMatchID(), userID);
}

void ReportMatchUser(int64_t userID, int categoryIndex, std::function<void(const std::wstring&)> notify)
{
	const int64_t matchID = CurrentMatchID();
	GenOnlineRealtime::ReportBody body;
	if (!GenOnlineRealtime::BuildMatchReportBody(userID, categoryIndex, matchID, body) || !s_matchReports.Claim(matchID, userID))
	{
		return;
	}
	GenOnlineRealtimeBridge::CallRest(GenOnlineRealtimeBridge::RestMethod::Post, GenOnlineRealtime::RestReportsPath(), nlohmann::json(body).dump(), [matchID, userID, notify](const GenOnlineRealtime::RestOutcome& outcome)
		{
			if (!GenOnlineRealtime::KeepsMatchReportClaim(outcome))
			{
				s_matchReports.Release(matchID, userID);
			}
			if (notify)
			{
				notify(outcome.Succeeded() ? from_utf8(GenOnlineRealtime::MatchReportSentText()) : GenOnlineRealtimeBridge::FailureText(outcome));
			}
			// The Report control hides for a reported player and comes back after a failure.
			GenOnlineRefreshDiplomacyReport();
		});
}
