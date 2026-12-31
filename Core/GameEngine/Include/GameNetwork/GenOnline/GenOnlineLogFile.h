#pragma once

// Self-contained helpers for the GenOnline client log: size rotation, UTC timestamps and the session header system info

#if defined(_WIN32)
#include <windows.h>
#include <intrin.h>
#else
#include <chrono>
#include <clocale>
#include <ctime>
#include <filesystem>
#include <stdlib.h>
#include <sys/utsname.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <sys/sysctl.h>
#endif
#endif
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

inline uint64_t GetLogFileSize(const std::string& strPath)
{
#if !defined(_WIN32)
	std::error_code error;
	const std::uintmax_t size = std::filesystem::file_size(strPath, error);
	return error ? 0 : static_cast<uint64_t>(size);
#else
	WIN32_FILE_ATTRIBUTE_DATA attributes = {};
	if (!GetFileAttributesExA(strPath.c_str(), GetFileExInfoStandard, &attributes))
	{
		return 0;
	}
	return (static_cast<uint64_t>(attributes.nFileSizeHigh) << 32) | attributes.nFileSizeLow;
#endif
}

// genonline_zerohour.log -> genonline_zerohour.1.log
inline std::string GetRotatedLogFileName(const std::string& strPath)
{
	const size_t dotPos = strPath.find_last_of('.');
	const size_t slashPos = strPath.find_last_of("\\/");
	if (dotPos == std::string::npos || (slashPos != std::string::npos && dotPos < slashPos))
	{
		return strPath + ".1";
	}
	return strPath.substr(0, dotPos) + ".1" + strPath.substr(dotPos);
}

// replaces the single backup with the current log, false leaves both files as they were
inline bool RotateLogFile(const std::string& strPath)
{
#if !defined(_WIN32)
	return rename(strPath.c_str(), GetRotatedLogFileName(strPath).c_str()) == 0;
#else
	return MoveFileExA(strPath.c_str(), GetRotatedLogFileName(strPath).c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
#endif
}

#if !defined(_WIN32)
// The same session header from the POSIX clock and system calls.
inline std::string GetUtcTimestampNow()
{
	const std::chrono::system_clock::time_point now = std::chrono::system_clock::now();
	const time_t seconds = std::chrono::system_clock::to_time_t(now);
	const long long milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
	tm utc = {};
	gmtime_r(&seconds, &utc);
	char buffer[32];
	snprintf(buffer, sizeof(buffer), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday, utc.tm_hour, utc.tm_min, utc.tm_sec, static_cast<int>(milliseconds));
	return buffer;
}

inline std::string GetLocalUtcOffsetString()
{
	const time_t seconds = time(nullptr);
	tm local = {};
	localtime_r(&seconds, &local);
	const long offsetMinutes = local.tm_gmtoff / 60;
	const long absMinutes = offsetMinutes < 0 ? -offsetMinutes : offsetMinutes;
	char buffer[16];
	snprintf(buffer, sizeof(buffer), "%c%02d:%02d", offsetMinutes < 0 ? '-' : '+', static_cast<int>(absMinutes / 60), static_cast<int>(absMinutes % 60));
	return buffer;
}

inline std::string GetOsVersionForLog()
{
	utsname name = {};
	if (uname(&name) != 0)
	{
		return "unknown";
	}
	return std::string(name.sysname) + " " + name.release + " " + name.machine;
}

inline std::string GetCpuBrandForLog()
{
	std::string brand = "unknown";
#if defined(__APPLE__)
	char buffer[128] = {};
	size_t size = sizeof(buffer);
	if (sysctlbyname("machdep.cpu.brand_string", buffer, &size, nullptr, 0) == 0)
	{
		brand = buffer;
	}
#endif
	return brand + " (" + std::to_string(sysconf(_SC_NPROCESSORS_ONLN)) + " logical processors)";
}

inline std::string GetPhysicalMemoryForLog()
{
	const long pages = sysconf(_SC_PHYS_PAGES);
	const long pageSize = sysconf(_SC_PAGE_SIZE);
	if (pages <= 0 || pageSize <= 0)
	{
		return "unknown";
	}
	return std::to_string(static_cast<unsigned long long>(pages) * static_cast<unsigned long long>(pageSize) / (1024ull * 1024ull)) + " MB";
}

inline std::vector<std::string> GetSystemInfoLogLines()
{
	std::vector<std::string> lines;
	const char* locale = getenv("LANG");
	const char* characterLocale = setlocale(LC_CTYPE, nullptr);
	lines.push_back("OS: " + GetOsVersionForLog());
	lines.push_back("CPU: " + GetCpuBrandForLog());
	lines.push_back("Physical RAM: " + GetPhysicalMemoryForLog());
	lines.push_back("Locale: " + std::string(locale != nullptr ? locale : "unknown") + ", character locale " + std::string(characterLocale != nullptr ? characterLocale : "unknown"));
	lines.push_back("Local UTC offset: " + GetLocalUtcOffsetString());
	return lines;
}
#else

// ISO 8601 UTC with milliseconds, e.g. 2026-11-07T08:15:02.123Z
inline std::string FormatUtcTimestamp(const FILETIME& fileTime)
{
	SYSTEMTIME st = {};
	if (!FileTimeToSystemTime(&fileTime, &st))
	{
		return "0000-00-00T00:00:00.000Z";
	}
	char buffer[32];
	snprintf(buffer, sizeof(buffer), "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
	return buffer;
}

inline std::string GetUtcTimestampNow()
{
	FILETIME now = {};
	GetSystemTimeAsFileTime(&now);
	return FormatUtcTimestamp(now);
}

inline std::string WideToUtf8ForLog(const wchar_t* text)
{
	const int len = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
	if (len <= 1)
	{
		return std::string();
	}
	std::string result(len - 1, '\0');
	WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), len, nullptr, nullptr);
	return result;
}

// local UTC offset as +HH:MM
inline std::string GetLocalUtcOffsetString()
{
	FILETIME utcNow = {};
	FILETIME localNow = {};
	GetSystemTimeAsFileTime(&utcNow);
	if (!FileTimeToLocalFileTime(&utcNow, &localNow))
	{
		return "unknown";
	}
	const int64_t utcTicks = (static_cast<int64_t>(utcNow.dwHighDateTime) << 32) | utcNow.dwLowDateTime;
	const int64_t localTicks = (static_cast<int64_t>(localNow.dwHighDateTime) << 32) | localNow.dwLowDateTime;
	const int64_t offsetMinutes = (localTicks - utcTicks) / (10000000LL * 60);
	const int64_t absMinutes = offsetMinutes < 0 ? -offsetMinutes : offsetMinutes;
	char buffer[16];
	snprintf(buffer, sizeof(buffer), "%c%02d:%02d", offsetMinutes < 0 ? '-' : '+', static_cast<int>(absMinutes / 60), static_cast<int>(absMinutes % 60));
	return buffer;
}

inline std::string GetProcessStartUtcTimestamp()
{
	FILETIME creationTime = {};
	FILETIME exitTime = {};
	FILETIME kernelTime = {};
	FILETIME userTime = {};
	if (!GetProcessTimes(GetCurrentProcess(), &creationTime, &exitTime, &kernelTime, &userTime))
	{
		return GetUtcTimestampNow();
	}
	return FormatUtcTimestamp(creationTime);
}

inline std::string GetExecutableFileNameForLog()
{
	wchar_t path[MAX_PATH] = {};
	const DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
	if (len == 0 || len >= MAX_PATH)
	{
		return "unknown";
	}
	const wchar_t* fileName = path;
	for (const wchar_t* p = path; *p != L'\0'; ++p)
	{
		if (*p == L'\\' || *p == L'/')
		{
			fileName = p + 1;
		}
	}
	return WideToUtf8ForLog(fileName);
}

inline std::string GetWindowsVersionForLog()
{
	typedef LONG(WINAPI* RtlGetVersionFn)(PRTL_OSVERSIONINFOW);
	HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
	RtlGetVersionFn pRtlGetVersion = hNtdll != nullptr ? reinterpret_cast<RtlGetVersionFn>(GetProcAddress(hNtdll, "RtlGetVersion")) : nullptr;
	RTL_OSVERSIONINFOW versionInfo = {};
	versionInfo.dwOSVersionInfoSize = sizeof(versionInfo);
	if (pRtlGetVersion == nullptr || pRtlGetVersion(&versionInfo) != 0)
	{
		return "unknown";
	}

	DWORD ubr = 0;
	DWORD ubrSize = sizeof(ubr);
	if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"UBR", RRF_RT_REG_DWORD, nullptr, &ubr, &ubrSize) != ERROR_SUCCESS)
	{
		ubr = 0;
	}

	char buffer[64];
	snprintf(buffer, sizeof(buffer), "%lu.%lu build %lu.%lu", versionInfo.dwMajorVersion, versionInfo.dwMinorVersion, versionInfo.dwBuildNumber, ubr);
	return buffer;
}

// empty when not running under Wine
inline std::string GetWineVersionForLog()
{
	typedef const char*(CDECL* WineGetVersionFn)();
	HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
	WineGetVersionFn pWineGetVersion = hNtdll != nullptr ? reinterpret_cast<WineGetVersionFn>(GetProcAddress(hNtdll, "wine_get_version")) : nullptr;
	if (pWineGetVersion == nullptr)
	{
		return std::string();
	}
	const char* version = pWineGetVersion();
	return version != nullptr ? std::string(version) : std::string("unknown");
}

inline std::string GetProcessBitnessForLog()
{
#if defined(_WIN64)
	return "64-bit process";
#else
	BOOL isWow64 = FALSE;
	if (IsWow64Process(GetCurrentProcess(), &isWow64) && isWow64)
	{
		return "32-bit process on 64-bit Windows";
	}
	return "32-bit process on 32-bit Windows";
#endif
}

inline std::string GetCpuBrandForLog()
{
#if defined(_M_ARM64)
	// ARM64 has no cpuid instruction, so Windows publishes the processor name in the registry.
	char brand[128] = {};
	DWORD brandSize = sizeof(brand);
	if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString", RRF_RT_REG_SZ, nullptr, brand, &brandSize) != ERROR_SUCCESS)
	{
		return "unknown";
	}
#else
	int cpuInfo[4] = {};
	__cpuid(cpuInfo, 0x80000000);
	if (static_cast<unsigned int>(cpuInfo[0]) < 0x80000004)
	{
		return "unknown";
	}

	char brand[49] = {};
	for (int i = 0; i < 3; ++i)
	{
		__cpuid(cpuInfo, 0x80000002 + i);
		memcpy(brand + i * 16, cpuInfo, sizeof(cpuInfo));
	}
#endif

	std::string result(brand);
	const size_t first = result.find_first_not_of(' ');
	const size_t last = result.find_last_not_of(' ');
	if (first == std::string::npos)
	{
		return "unknown";
	}
	result = result.substr(first, last - first + 1);

	SYSTEM_INFO systemInfo = {};
	GetNativeSystemInfo(&systemInfo);
	return result + " (" + std::to_string(systemInfo.dwNumberOfProcessors) + " logical processors)";
}

inline std::string GetPhysicalMemoryForLog()
{
	MEMORYSTATUSEX memoryStatus = {};
	memoryStatus.dwLength = sizeof(memoryStatus);
	if (!GlobalMemoryStatusEx(&memoryStatus))
	{
		return "unknown";
	}
	return std::to_string(memoryStatus.ullTotalPhys / (1024ull * 1024ull)) + " MB";
}

inline std::string GetLocaleForLog()
{
	wchar_t localeName[LOCALE_NAME_MAX_LENGTH] = {};
	std::string strLocale = GetUserDefaultLocaleName(localeName, LOCALE_NAME_MAX_LENGTH) > 0 ? WideToUtf8ForLog(localeName) : std::string("unknown");
	return strLocale + ", ANSI code page " + std::to_string(GetACP());
}

// The log and the crash reports hold these because Easy Anti-Cheat crashes cluster on systems that turn them off.
struct MemoryProtections
{
	const char* dep = "unknown";
	const char* bottomUpAslr = "unknown";
	const char* controlFlowGuard = "unknown";
};

inline MemoryProtections GetMemoryProtections()
{
	MemoryProtections protections;
	// Windows 7 does not export the function.
	typedef BOOL(WINAPI* GetPolicyFunction)(HANDLE, PROCESS_MITIGATION_POLICY, PVOID, SIZE_T);
	const GetPolicyFunction getPolicy = reinterpret_cast<GetPolicyFunction>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetProcessMitigationPolicy"));
	if (getPolicy == nullptr)
	{
		return protections;
	}
	PROCESS_MITIGATION_DEP_POLICY dep = {};
	if (getPolicy(GetCurrentProcess(), ProcessDEPPolicy, &dep, sizeof(dep)))
	{
		protections.dep = dep.Enable ? "on" : "off";
	}
	PROCESS_MITIGATION_ASLR_POLICY aslr = {};
	if (getPolicy(GetCurrentProcess(), ProcessASLRPolicy, &aslr, sizeof(aslr)))
	{
		protections.bottomUpAslr = aslr.EnableBottomUpRandomization ? "on" : "off";
	}
	PROCESS_MITIGATION_CONTROL_FLOW_GUARD_POLICY guard = {};
	if (getPolicy(GetCurrentProcess(), ProcessControlFlowGuardPolicy, &guard, sizeof(guard)))
	{
		protections.controlFlowGuard = guard.EnableControlFlowGuard ? "on" : "off";
	}
	return protections;
}

// Only turns the mitigation on, a policy that cannot be read or is already on needs no change.
inline bool ShouldEnableBottomUpAslr(bool policyRead, bool alreadyOn)
{
	return policyRead && !alreadyOn;
}

inline std::string& BottomUpAslrEnforcementForLog()
{
	static std::string strResult = "not attempted";
	return strResult;
}

// Windows Security lets users turn bottom-up ASLR off for every program, the game turns it back on for its own process.
inline void EnforceBottomUpAslr()
{
	typedef BOOL(WINAPI* GetPolicyFunction)(HANDLE, PROCESS_MITIGATION_POLICY, PVOID, SIZE_T);
	typedef BOOL(WINAPI* SetPolicyFunction)(PROCESS_MITIGATION_POLICY, PVOID, SIZE_T);
	const HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
	// Windows 7 does not export these functions.
	const GetPolicyFunction getPolicy = reinterpret_cast<GetPolicyFunction>(GetProcAddress(kernel, "GetProcessMitigationPolicy"));
	const SetPolicyFunction setPolicy = reinterpret_cast<SetPolicyFunction>(GetProcAddress(kernel, "SetProcessMitigationPolicy"));
	PROCESS_MITIGATION_ASLR_POLICY aslr = {};
	if (getPolicy == nullptr || setPolicy == nullptr)
	{
		BottomUpAslrEnforcementForLog() = "not available on this Windows version";
		return;
	}
	const bool bRead = getPolicy(GetCurrentProcess(), ProcessASLRPolicy, &aslr, sizeof(aslr)) != FALSE;
	if (!ShouldEnableBottomUpAslr(bRead, aslr.EnableBottomUpRandomization != 0))
	{
		BottomUpAslrEnforcementForLog() = bRead ? "bottom-up ASLR was already on" : "policy could not be read";
		return;
	}
	aslr.EnableBottomUpRandomization = 1;
	if (setPolicy(ProcessASLRPolicy, &aslr, sizeof(aslr)))
	{
		BottomUpAslrEnforcementForLog() = "bottom-up ASLR was off and is now on";
	}
	else
	{
		BottomUpAslrEnforcementForLog() = "bottom-up ASLR is off and could not be turned on, error " + std::to_string(GetLastError());
	}
}

inline std::string GetMemoryProtectionsForLog()
{
	const MemoryProtections protections = GetMemoryProtections();
	return std::string("DEP ") + protections.dep + ", bottom-up ASLR " + protections.bottomUpAslr + ", CFG " + protections.controlFlowGuard;
}

// system part of the session header, one "Label: value" entry per line
inline std::vector<std::string> GetSystemInfoLogLines()
{
	std::vector<std::string> lines;
	const std::string strWine = GetWineVersionForLog();
	lines.push_back("Executable: " + GetExecutableFileNameForLog());
	lines.push_back("Windows: " + GetWindowsVersionForLog());
	lines.push_back("Wine: " + (strWine.empty() ? std::string("no") : strWine));
	lines.push_back("Process: " + GetProcessBitnessForLog());
	lines.push_back("CPU: " + GetCpuBrandForLog());
	lines.push_back("Physical RAM: " + GetPhysicalMemoryForLog());
	lines.push_back("Memory protection: " + GetMemoryProtectionsForLog());
	lines.push_back("ASLR enforcement: " + BottomUpAslrEnforcementForLog());
	lines.push_back("Locale: " + GetLocaleForLog());
	lines.push_back("Process start (UTC): " + GetProcessStartUtcTimestamp());
	lines.push_back("Local UTC offset: " + GetLocalUtcOffsetString());
	return lines;
}
#endif
