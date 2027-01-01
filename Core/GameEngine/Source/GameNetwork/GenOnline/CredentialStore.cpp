#include "GameNetwork/GenOnline/CredentialStore.h"
#include "GameNetwork/GenOnline/json.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#if defined(_WIN32)
#include <wincrypt.h>
#elif defined(__APPLE__)
// MacTypes.h declares its own Byte, which collides with the precompiled BaseTypes.h Byte.
#define Byte MacTypesByte
#include <Security/Security.h>
#undef Byte
#include <filesystem>
#endif
#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <chrono>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

#if defined(_WIN32)
#pragma comment(lib, "Crypt32.lib")
#endif

namespace ServiceConnection
{
namespace
{
using Json = nlohmann::json;

std::mutex storeMutex;
std::string (*pathProvider)() = nullptr;
constexpr int RenameAttempts = 5;
void (*logSink)(const std::string&) = nullptr;
// entries that could not be written, they win over the file and use the same layout, and a null entry is a delete that
// could not be written so the file's copy stays hidden
Json overlay = Json::object();
bool fileUnreadable = false;

void Log(const std::string& line)
{
	static std::string previous;
	if (previous == line)
		return;
	previous = line;
	if (logSink)
		logSink(line);
}

std::string Describe(const char* operation, unsigned long code)
{
	return std::string("[Connection] Credentials ") + operation + " failed (" + std::to_string(code) + "), kept for this session only";
}

#if defined(__APPLE__)
// The document lives in a generic password item of the login keychain, and the file only names that item.
const char KeychainService[] = "Generals Online";
const std::string KeychainMarker = "GenOnline keychain item ";

CFStringRef CreateCFString(const std::string& text)
{
	return CFStringCreateWithBytes(kCFAllocatorDefault, (const UInt8*)text.data(), (CFIndex)text.size(), kCFStringEncodingUTF8, false);
}

CFMutableDictionaryRef CreateKeychainQuery(const std::string& account)
{
	CFMutableDictionaryRef query = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	CFStringRef service = CreateCFString(KeychainService);
	CFStringRef accountName = CreateCFString(account);
	CFDictionarySetValue(query, kSecClass, kSecClassGenericPassword);
	CFDictionarySetValue(query, kSecAttrService, service);
	CFDictionarySetValue(query, kSecAttrAccount, accountName);
	CFRelease(service);
	CFRelease(accountName);
	return query;
}

bool Protect(const std::string& plain, std::string& blob, unsigned long& error)
{
	// one item per credentials file, so the instances of a multi-instance debug build keep their own logins
	const std::string account = pathProvider ? std::filesystem::path(pathProvider()).filename().string() : std::string();
	if (account.empty())
	{
		error = (unsigned long)errSecParam;
		return false;
	}

	CFDataRef data = CFDataCreate(kCFAllocatorDefault, (const UInt8*)plain.data(), (CFIndex)plain.size());
	CFMutableDictionaryRef query = CreateKeychainQuery(account);
	CFMutableDictionaryRef update = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	CFDictionarySetValue(update, kSecValueData, data);
	OSStatus status = SecItemUpdate(query, update);
	if (status == errSecItemNotFound)
	{
		CFDictionarySetValue(query, kSecValueData, data);
		status = SecItemAdd(query, nullptr);
	}
	CFRelease(update);
	CFRelease(query);
	CFRelease(data);

	if (status != errSecSuccess)
	{
		error = (unsigned long)status;
		return false;
	}
	blob = KeychainMarker + account;
	return true;
}

bool Unprotect(const std::string& blob, std::string& plain, unsigned long& error)
{
	if (blob.size() <= KeychainMarker.size() || blob.compare(0, KeychainMarker.size(), KeychainMarker) != 0)
	{
		error = ERROR_INVALID_DATA;
		return false;
	}

	CFMutableDictionaryRef query = CreateKeychainQuery(blob.substr(KeychainMarker.size()));
	CFDictionarySetValue(query, kSecReturnData, kCFBooleanTrue);
	CFDictionarySetValue(query, kSecMatchLimit, kSecMatchLimitOne);
	CFTypeRef result = nullptr;
	const OSStatus status = SecItemCopyMatching(query, &result);
	CFRelease(query);

	if (status != errSecSuccess || result == nullptr || CFGetTypeID(result) != CFDataGetTypeID())
	{
		if (result != nullptr)
			CFRelease(result);
		error = status != errSecSuccess ? (unsigned long)status : ERROR_INVALID_DATA;
		return false;
	}
	CFDataRef data = (CFDataRef)result;
	plain.assign((const char*)CFDataGetBytePtr(data), (size_t)CFDataGetLength(data));
	CFRelease(result);
	return true;
}
#elif !defined(_WIN32)
// Linux has no secret store every desktop and Steam game mode provide, so the document stays plain in a file only the user can read.
bool Protect(const std::string& plain, std::string& blob, unsigned long& error)
{
	blob = plain;
	error = 0;
	return true;
}

bool Unprotect(const std::string& blob, std::string& plain, unsigned long& error)
{
	(void)blob;
	(void)plain;
	error = 0;
	return false;
}
#else
bool Protect(const std::string& plain, std::string& blob, unsigned long& error)
{
	DATA_BLOB input{ (DWORD)plain.size(), (BYTE*)plain.data() };
	DATA_BLOB output{};
	if (!CryptProtectData(&input, L"GO Credentials", nullptr, nullptr, nullptr, 0, &output))
	{
		error = GetLastError();
		return false;
	}
	blob.assign((const char*)output.pbData, output.cbData);
	LocalFree(output.pbData);
	return true;
}

bool Unprotect(const std::string& blob, std::string& plain, unsigned long& error)
{
	DATA_BLOB input{ (DWORD)blob.size(), (BYTE*)blob.data() };
	DATA_BLOB output{};
	if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, 0, &output))
	{
		error = GetLastError();
		return false;
	}
	plain.assign((const char*)output.pbData, output.cbData);
	SecureZeroMemory(output.pbData, output.cbData);
	LocalFree(output.pbData);
	return true;
}
#endif

const char* const Sections[] = { "tokens", "proxies", "tickets", "accounts" };

void Normalize(Json& doc)
{
	if (!doc.is_object())
		doc = Json::object();
	for (const char* section : Sections)
	{
		if (!doc.contains(section) || !doc[section].is_object())
			doc[section] = Json::object();
	}
}

// One lock file next to the credentials file keeps the two games and every instance from interleaving a read and a write of it.
class InterprocessLock
{
public:
	explicit InterprocessLock(const std::string& path)
	{
		if (path.empty())
			return;
		const std::string lockPath = path + ".lock";
#if defined(_WIN32)
		m_handle = CreateFileA(lockPath.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
			OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (m_handle == INVALID_HANDLE_VALUE)
			return;
		for (int attempt = 0; attempt < LockAttempts && !m_locked; ++attempt)
		{
			if (attempt > 0)
				std::this_thread::sleep_for(RetryPause);
			OVERLAPPED overlapped{};
			m_locked = LockFileEx(m_handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &overlapped) != 0;
		}
#else
		m_descriptor = open(lockPath.c_str(), O_RDWR | O_CREAT, S_IRUSR | S_IWUSR);
		if (m_descriptor < 0)
			return;
		for (int attempt = 0; attempt < LockAttempts && !m_locked; ++attempt)
		{
			if (attempt > 0)
				std::this_thread::sleep_for(RetryPause);
			m_locked = flock(m_descriptor, LOCK_EX | LOCK_NB) == 0;
		}
#endif
	}

	~InterprocessLock()
	{
#if defined(_WIN32)
		if (m_handle != INVALID_HANDLE_VALUE)
			CloseHandle(m_handle);
#else
		if (m_descriptor >= 0)
			close(m_descriptor);
#endif
	}

	InterprocessLock(const InterprocessLock&) = delete;
	InterprocessLock& operator=(const InterprocessLock&) = delete;

	bool Locked() const { return m_locked; }

	// a process that holds the lock longer than this is stuck, and the write then goes ahead without the lock rather than block the game
	static constexpr int LockAttempts = 50;
	static constexpr std::chrono::milliseconds RetryPause{ 10 };

private:
#if defined(_WIN32)
	HANDLE m_handle = INVALID_HANDLE_VALUE;
#else
	int m_descriptor = -1;
#endif
	bool m_locked = false;
};

// the stored document, a file that cannot be read counts as empty and is never overwritten
Json ReadFile()
{
	fileUnreadable = false;
	Json doc = Json::object();
	if (!pathProvider)
		return doc;
	const std::string path = pathProvider();
	std::string bytes;
	if (FILE* file = fopen(path.c_str(), "rb"))
	{
		fseek(file, 0, SEEK_END);
		const long size = ftell(file);
		fseek(file, 0, SEEK_SET);
		if (size > 0)
		{
			bytes.resize(size);
			if (fread(bytes.data(), 1, size, file) != (size_t)size)
				bytes.clear();
		}
		fclose(file);
	}
	if (bytes.empty())
		return doc;
	// a file that was never encrypted still loads
	Json parsed = Json::parse(bytes, nullptr, false);
	if (!parsed.is_discarded() && parsed.is_object())
		return parsed;
	std::string plain;
	unsigned long error = 0;
	if (Unprotect(bytes, plain, error))
	{
		parsed = Json::parse(plain, nullptr, false);
		if (!plain.empty())
			SecureZeroMemory(plain.data(), plain.size());
		if (!parsed.is_discarded() && parsed.is_object())
			return parsed;
		error = ERROR_INVALID_DATA;
	}
	fileUnreadable = true;
	Log(Describe("read", error));
	return doc;
}

Json Merged()
{
	Json doc = ReadFile();
	Normalize(doc);
	Json over = overlay;
	Normalize(over);
	for (const char* section : Sections)
	{
		for (auto it = over[section].begin(); it != over[section].end(); ++it)
		{
			if (it.value().is_null())
				doc[section].erase(it.key());
			else
				doc[section][it.key()] = it.value();
		}
	}
	return doc;
}

#if !defined(_WIN32)
FILE* OpenPrivateFile(const std::string& path)
{
	const int descriptor = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
	if (descriptor < 0)
	{
		return nullptr;
	}
	fchmod(descriptor, S_IRUSR | S_IWUSR);
	FILE* file = fdopen(descriptor, "wb");
	if (file == nullptr)
	{
		close(descriptor);
	}
	return file;
}
#endif

bool WriteFile(const Json& doc)
{
	if (!pathProvider || fileUnreadable)
		return false;
	std::string plain;
	try
	{
		plain = doc.dump();
	}
	catch (...)
	{
		Log(Describe("write", ERROR_INVALID_DATA));
		return false;
	}
	std::string blob;
	unsigned long error = 0;
	const bool encrypted = Protect(plain, blob, error);
	if (!plain.empty())
		SecureZeroMemory(plain.data(), plain.size());
	if (!encrypted)
	{
		Log(Describe("encrypt", error));
		return false;
	}
	const std::string path = pathProvider();
	if (path.empty())
		return false;
	const std::string temp = path + ".tmp";
	bool saved = false;
#if !defined(_WIN32)
	if (FILE* file = OpenPrivateFile(temp))
#else
	if (FILE* file = fopen(temp.c_str(), "wb"))
#endif
	{
		saved = fwrite(blob.data(), 1, blob.size(), file) == blob.size();
		if (fclose(file) != 0)
			saved = false;
	}
	unsigned long writeError = 0;
	if (saved)
	{
		// a virus scanner or the other game that has the file open refuses the replace for a moment
		saved = false;
		for (int attempt = 0; attempt < RenameAttempts && !saved; ++attempt)
		{
			if (attempt > 0)
				std::this_thread::sleep_for(InterprocessLock::RetryPause);
			saved = MoveFileExA(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
			if (!saved)
				writeError = GetLastError();
		}
	}
	else
	{
		writeError = GetLastError();
	}
	if (!saved)
	{
		Log(Describe("write", writeError));
		DeleteFileA(temp.c_str());
	}
	return saved;
}

struct CredentialEdit
{
	const char* section;
	std::string key;
	// null removes the entry
	const Json* value;
};

// applies every edit in one write under the caller's locks, and when that write fails the edits stay in the overlay for this session
bool ApplyLocked(Json& doc, const std::vector<CredentialEdit>& edits)
{
	for (const CredentialEdit& edit : edits)
	{
		if (edit.value)
			doc[edit.section][edit.key] = *edit.value;
		else
			doc[edit.section].erase(edit.key);
	}
	if (WriteFile(doc))
	{
		overlay = Json::object();
		return true;
	}
	Normalize(overlay);
	for (const CredentialEdit& edit : edits)
		overlay[edit.section][edit.key] = edit.value ? *edit.value : Json(nullptr);
	return false;
}

std::string LockPath()
{
	return pathProvider ? pathProvider() : std::string();
}

void NoteLock(const InterprocessLock& fileLock)
{
	if (pathProvider && !fileLock.Locked())
		Log("[Connection] Credentials lock not taken, writing without it");
}

bool Change(const char* section, const std::string& key, const Json* value)
{
	std::lock_guard<std::mutex> lock(storeMutex);
	const InterprocessLock fileLock(LockPath());
	NoteLock(fileLock);
	Json doc = Merged();
	return ApplyLocked(doc, { { section, key, value } });
}

bool Find(const char* section, const std::string& key, Json& value)
{
	std::lock_guard<std::mutex> lock(storeMutex);
	const Json doc = Merged();
	const auto it = doc[section].find(key);
	if (it == doc[section].end())
		return false;
	value = *it;
	return true;
}

// a delete that could not be written is retried even though the merged view already hides the entry
bool Remove(const char* section, const std::string& key)
{
	Json value;
	bool pending;
	{
		std::lock_guard<std::mutex> lock(storeMutex);
		pending = overlay.is_object() && overlay.contains(section) && overlay[section].is_object() && overlay[section].contains(key)
			&& overlay[section][key].is_null();
	}
	if (!pending && !Find(section, key, value))
		return true;
	return Change(section, key, nullptr);
}
}

void ConfigureCredentialStore(std::string (*provider)())
{
	std::lock_guard<std::mutex> lock(storeMutex);
	pathProvider = provider;
}

void SetCredentialLogSink(void (*sink)(const std::string&))
{
	std::lock_guard<std::mutex> lock(storeMutex);
	logSink = sink;
}

bool SaveProxyLogin(const std::string& proxyKey, const std::string& user, const std::string& password)
{
	if (proxyKey.empty())
		return false;
	const Json value = { { "user", user }, { "password", password } };
	return Change("proxies", proxyKey, &value);
}

bool LoadProxyLogin(const std::string& proxyKey, std::string& user, std::string& password)
{
	Json value;
	if (proxyKey.empty() || !Find("proxies", proxyKey, value) || !value.is_object() || !value.contains("user") || !value["user"].is_string())
		return false;
	user = value["user"].get<std::string>();
	password = value.contains("password") && value["password"].is_string() ? value["password"].get<std::string>() : std::string();
	return !user.empty();
}

bool DeleteProxyLogin(const std::string& proxyKey)
{
	return proxyKey.empty() || Remove("proxies", proxyKey);
}

bool SaveRefreshToken(const std::string& serverKey, const std::string& token)
{
	if (serverKey.empty() || token.empty())
		return false;
	const Json value = token;
	return Change("tokens", serverKey, &value);
}

bool LoadRefreshToken(const std::string& serverKey, std::string& token)
{
	Json value;
	if (serverKey.empty() || !Find("tokens", serverKey, value) || !value.is_string())
		return false;
	token = value.get<std::string>();
	return !token.empty();
}

bool DeleteRefreshToken(const std::string& serverKey)
{
	return serverKey.empty() || Remove("tokens", serverKey);
}

bool SavePermissionTicket(const std::string& serverKey, const std::string& ticket)
{
	if (serverKey.empty() || ticket.empty())
		return false;
	const Json value = ticket;
	return Change("tickets", serverKey, &value);
}

bool LoadPermissionTicket(const std::string& serverKey, std::string& ticket)
{
	Json value;
	if (serverKey.empty() || !Find("tickets", serverKey, value) || !value.is_string())
		return false;
	ticket = value.get<std::string>();
	return !ticket.empty();
}

bool DeletePermissionTicket(const std::string& serverKey)
{
	return serverKey.empty() || Remove("tickets", serverKey);
}

bool LoadAccounts(const std::string& clientId, std::string& document)
{
	Json value;
	if (clientId.empty() || !Find("accounts", clientId, value) || !value.is_object())
		return false;
	document = value.dump();
	return true;
}

bool SaveAccounts(const std::string& clientId, const std::string& document)
{
	const Json value = Json::parse(document, nullptr, false);
	if (clientId.empty() || value.is_discarded() || !value.is_object())
		return false;
	return Change("accounts", clientId, &value);
}

std::string MoveLegacyLoginToAccounts(const std::string& clientId, const std::vector<std::string>& legacyKeys,
	const std::function<std::string(const std::string& token, const std::string& ticket)>& makeDocument)
{
	if (clientId.empty() || !makeDocument)
		return std::string();
	std::lock_guard<std::mutex> lock(storeMutex);
	const InterprocessLock fileLock(LockPath());
	NoteLock(fileLock);
	Json doc = Merged();
	if (doc["accounts"].contains(clientId))
		return std::string();
	for (const std::string& key : legacyKeys)
	{
		const auto token = key.empty() ? doc["tokens"].end() : doc["tokens"].find(key);
		if (token == doc["tokens"].end() || !token->is_string() || token->get<std::string>().empty())
			continue;
		const auto ticket = doc["tickets"].find(key);
		const std::string document = makeDocument(token->get<std::string>(), ticket != doc["tickets"].end() && ticket->is_string() ? ticket->get<std::string>() : std::string());
		const Json accounts = Json::parse(document, nullptr, false);
		if (accounts.is_discarded() || !accounts.is_object())
			return std::string();
		// The other game may still claim a later legacy key, so only the key taken goes.
		ApplyLocked(doc, { { "accounts", clientId, &accounts }, { "tokens", key, nullptr }, { "tickets", key, nullptr } });
		return document;
	}
	return std::string();
}
}
