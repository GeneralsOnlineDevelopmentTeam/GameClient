/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

///////////////////////////////////////////////////////////////////////////////


#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/GenOnline/Provider/GenOnlinePluginPlatform.h"
#include "GameNetwork/GenOnline/Provider/GenOnlinePluginDlopenSystem.h"

#include <GenOnlinePluginApi.h>

#include <openssl/evp.h>
#include <openssl/sha.h>

#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <memory>

// POSIX has no share modes, so a locked file stays open but can still be renamed, and IsModuleBackedByFile refuses
// a module that is not the hashed file.
namespace GenOnlinePluginPlatform
{
namespace
{
constexpr size_t kHashBufferSize = 64 * 1024;

Handle HandleFromDescriptor(int descriptor)
{
	return reinterpret_cast<Handle>(static_cast<intptr_t>(descriptor) + 1);
}

int DescriptorFromHandle(Handle handle)
{
	return static_cast<int>(reinterpret_cast<intptr_t>(handle) - 1);
}

std::string DescribeErrno(const std::string& what)
{
	return what + " (" + std::strerror(errno) + ")";
}

FileIdentity IdentityOf(const struct stat& info)
{
	FileIdentity identity;
	identity.volume = static_cast<uint64_t>(info.st_dev);
	const uint64_t index = static_cast<uint64_t>(info.st_ino);
	std::memcpy(identity.id.data(), &index, sizeof(index));
	return identity;
}

Handle OpenEntry(const std::string& path, int flags, mode_t expectedType, const char* mismatch, std::string& outError)
{
	const int descriptor = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | flags);
	if (descriptor == -1)
	{
		outError = DescribeErrno("cannot open " + path);
		return nullptr;
	}

	struct stat info;
	if (fstat(descriptor, &info) != 0 || (info.st_mode & S_IFMT) != expectedType)
	{
		outError = path + mismatch;
		close(descriptor);
		return nullptr;
	}

	return HandleFromDescriptor(descriptor);
}

bool ReadAt(int descriptor, void* buffer, size_t size, off_t offset, ssize_t& outCount)
{
	do
	{
		outCount = pread(descriptor, buffer, size, offset);
	} while (outCount < 0 && errno == EINTR);

	return outCount >= 0;
}

EntryType EntryTypeOf(const struct stat& info)
{
	if (S_ISLNK(info.st_mode))
	{
		return EntryType::Link;
	}

	if (S_ISDIR(info.st_mode))
	{
		return EntryType::Folder;
	}

	return EntryType::File;
}

bool ReadFolderEntries(DIR* folder, const std::string& path, size_t maxEntries, std::vector<FolderEntry>& outEntries, std::string& outError)
{
	for (;;)
	{
		errno = 0;
		const dirent* entry = readdir(folder);
		if (entry == nullptr)
		{
			if (errno != 0)
			{
				outError = DescribeErrno("cannot list " + path);
				return false;
			}
			return true;
		}

		if (std::strcmp(entry->d_name, ".") == 0 || std::strcmp(entry->d_name, "..") == 0)
		{
			continue;
		}

		if (outEntries.size() >= maxEntries)
		{
			outError = path + " holds more than " + std::to_string(maxEntries) + " entries";
			return false;
		}

		struct stat info;
		if (fstatat(dirfd(folder), entry->d_name, &info, AT_SYMLINK_NOFOLLOW) != 0)
		{
			outError = DescribeErrno("cannot inspect " + JoinPath(path, entry->d_name));
			return false;
		}

		FolderEntry folderEntry;
		folderEntry.name = entry->d_name;
		folderEntry.type = EntryTypeOf(info);
		folderEntry.bHasIdentity = S_ISREG(info.st_mode);
		folderEntry.identity = IdentityOf(info);
		outEntries.push_back(folderEntry);
	}
}

// The path that the loader recorded for the image that defines the plugin entry point. An entry point that the module
// re-exports from another image yields the path of that image.
bool GetModulePath(Module module, std::string& outPath)
{
	void* entryPoint = dlsym(module, GENONLINE_PLUGIN_GET_API_EXPORT_NAME);
	if (entryPoint == nullptr)
	{
		return false;
	}

	Dl_info info = {};
	if (dladdr(entryPoint, &info) == 0 || info.dli_fname == nullptr)
	{
		return false;
	}

	outPath = info.dli_fname;
	return true;
}
} // namespace

bool IsSameFile(const FileIdentity& a, const FileIdentity& b)
{
	return a.volume == b.volume && a.id == b.id;
}

std::string JoinPath(const std::string& folder, const std::string& relativePath)
{
	std::string path = folder;
	path.push_back('/');
	for (char c : relativePath)
	{
		path.push_back(c == '\\' ? '/' : c);
	}
	return path;
}

std::string ModuleFileName(const std::string& pluginName)
{
	return pluginName + GenOnlinePluginDlopenSystem::ModuleSuffix();
}

bool GetExecutableFolder(std::string& outFolder)
{
	std::string executablePath;
	if (!GenOnlinePluginDlopenSystem::GetExecutablePath(executablePath))
	{
		return false;
	}

	const size_t separator = executablePath.find_last_of('/');
	if (separator == std::string::npos)
	{
		return false;
	}

	outFolder = executablePath.substr(0, separator);
	return true;
}

Handle OpenLockedFile(const std::string& path, std::string& outError)
{
	return OpenEntry(path, O_NONBLOCK, S_IFREG, " is a link or not a regular file", outError);
}

Handle OpenLockedFolder(const std::string& path, std::string& outError)
{
	Handle folder = OpenEntry(path, O_DIRECTORY, S_IFDIR, " is a link or not a folder", outError);
	if (folder == nullptr)
	{
		return nullptr;
	}

	return folder;
}

void CloseHandle(Handle handle)
{
	if (handle != nullptr)
	{
		close(DescriptorFromHandle(handle));
	}
}

bool ReadWholeFile(Handle file, uint64_t maxSize, std::string& outData, std::string& outError)
{
	uint64_t size = 0;
	if (!GetFileSize(file, size) || size == 0 || size > maxSize)
	{
		outError = "the file is empty or larger than " + std::to_string(maxSize) + " bytes";
		return false;
	}

	outData.resize(static_cast<size_t>(size));
	size_t done = 0;
	while (done < outData.size())
	{
		ssize_t count = 0;
		if (!ReadAt(DescriptorFromHandle(file), outData.data() + done, outData.size() - done, static_cast<off_t>(done), count))
		{
			outError = DescribeErrno("cannot read the file");
			return false;
		}

		if (count == 0)
		{
			outError = "the file ends before its size";
			return false;
		}

		done += static_cast<size_t>(count);
	}

	return true;
}

bool ComputeSha256(Handle file, std::array<uint8_t, 32>& outHash)
{
	std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
	if (context == nullptr || EVP_DigestInit_ex(context.get(), EVP_sha256(), nullptr) != 1)
	{
		return false;
	}

	std::vector<uint8_t> buffer(kHashBufferSize);
	off_t offset = 0;
	for (;;)
	{
		ssize_t count = 0;
		if (!ReadAt(DescriptorFromHandle(file), buffer.data(), buffer.size(), offset, count))
		{
			return false;
		}

		if (count == 0)
		{
			break;
		}

		if (EVP_DigestUpdate(context.get(), buffer.data(), static_cast<size_t>(count)) != 1)
		{
			return false;
		}

		offset += count;
	}

	unsigned int hashSize = 0;
	return EVP_DigestFinal_ex(context.get(), outHash.data(), &hashSize) == 1 && hashSize == outHash.size();
}

bool ComputeSha256OfData(const void* data, size_t size, std::array<uint8_t, 32>& outHash)
{
	SHA256(static_cast<const unsigned char*>(data), size, outHash.data());
	return true;
}

bool GetFileSize(Handle file, uint64_t& outSize)
{
	struct stat info;
	if (fstat(DescriptorFromHandle(file), &info) != 0)
	{
		return false;
	}

	outSize = static_cast<uint64_t>(info.st_size);
	return true;
}

bool GetFileIdentity(Handle handle, FileIdentity& outIdentity)
{
	struct stat info;
	if (fstat(DescriptorFromHandle(handle), &info) != 0)
	{
		return false;
	}

	outIdentity = IdentityOf(info);
	return true;
}

bool ListFolder(const std::string& folder, size_t maxEntries, std::vector<FolderEntry>& outEntries, std::string& outError)
{
	outEntries.clear();
	const int descriptor = open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
	if (descriptor == -1)
	{
		outError = DescribeErrno("cannot list " + folder);
		return false;
	}

	DIR* entries = fdopendir(descriptor);
	if (entries == nullptr)
	{
		outError = DescribeErrno("cannot list " + folder);
		close(descriptor);
		return false;
	}

	const bool bListed = ReadFolderEntries(entries, folder, maxEntries, outEntries, outError);
	closedir(entries);
	return bListed;
}

std::string FoldName(const std::string& name)
{
	return GenOnlinePluginDlopenSystem::FoldName(name);
}

bool GetFinalPath(Handle handle, std::string& outPath)
{
	return GenOnlinePluginDlopenSystem::GetDescriptorPath(DescriptorFromHandle(handle), outPath);
}

Module LoadModule(Handle lockedFile, std::string& outError)
{
	// The load path is the final path of the locked file, so the loader opens the file that was hashed.
	std::string finalPath;
	if (!GetFinalPath(lockedFile, finalPath))
	{
		outError = "cannot resolve the final path of the locked file";
		return nullptr;
	}

	// A module finds the libraries next to it through its own @loader_path or $ORIGIN run path.
	Module module = dlopen(finalPath.c_str(), RTLD_NOW | RTLD_LOCAL);
	if (module == nullptr)
	{
		const char* reason = dlerror();
		outError = std::string("dlopen failed: ") + (reason != nullptr ? reason : "unknown error");
	}

	return module;
}

void* GetSymbol(Module module, const char* name)
{
	return dlsym(module, name);
}

void UnloadModule(Module module)
{
	if (module != nullptr)
	{
		dlclose(module);
	}
}

// The check stats the path of the loaded module after dlopen, so a file that is swapped in and swapped back between
// the two passes, and only a swap that stays in place is refused. It is not the tamper protection of the loaded code.
// On macOS that comes from the EAC integrity catalog, which covers the plugins folder, and from library validation
// when the game is signed without com.apple.security.cs.disable-library-validation.
bool IsModuleBackedByFile(Module module, Handle lockedFile)
{
	if (module == nullptr || lockedFile == nullptr)
	{
		return false;
	}

	std::string modulePath;
	struct stat moduleInfo;
	FileIdentity lockedIdentity;
	return GetModulePath(module, modulePath)
		&& stat(modulePath.c_str(), &moduleInfo) == 0
		&& GetFileIdentity(lockedFile, lockedIdentity)
		&& IsSameFile(IdentityOf(moduleInfo), lockedIdentity);
}
} // namespace GenOnlinePluginPlatform
