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

#include "GameNetwork/GenOnline/Provider/GenOnlinePluginDlopenSystem.h"

#include <unistd.h>

#include <climits>
#include <cstdlib>
#include <vector>

// The adapter of Linux, which reports the paths of open files and of the executable through /proc.
namespace GenOnlinePluginDlopenSystem
{
namespace
{
bool ReadLink(const std::string& link, std::string& outTarget)
{
	std::vector<char> buffer(PATH_MAX);
	for (;;)
	{
		const ssize_t length = readlink(link.c_str(), buffer.data(), buffer.size());
		if (length < 0)
		{
			return false;
		}

		if (static_cast<size_t>(length) < buffer.size())
		{
			outTarget.assign(buffer.data(), static_cast<size_t>(length));
			return true;
		}

		buffer.resize(buffer.size() * 2);
	}
}
} // namespace

const char* ModuleSuffix()
{
	return ".so";
}

bool GetDescriptorPath(int descriptor, std::string& outPath)
{
	std::string path;
	if (!ReadLink("/proc/self/fd/" + std::to_string(descriptor), path) || path.empty() || path[0] != '/')
	{
		return false;
	}

	// The link of a deleted file names its old path, where another file may stand now.
	static const std::string kDeletedSuffix = " (deleted)";
	if (path.size() > kDeletedSuffix.size() && path.compare(path.size() - kDeletedSuffix.size(), kDeletedSuffix.size(), kDeletedSuffix) == 0)
	{
		return false;
	}

	outPath = path;
	return true;
}

bool GetExecutablePath(std::string& outPath)
{
	char* resolvedPath = realpath("/proc/self/exe", nullptr);
	if (resolvedPath == nullptr)
	{
		return false;
	}

	outPath = resolvedPath;
	free(resolvedPath);
	return true;
}

// A manifest path holds no letters other than ASCII letters, so folding those finds every pair of names that differ
// only in case.
std::string FoldName(const std::string& name)
{
	std::string folded = name;
	for (char& c : folded)
	{
		if (c >= 'a' && c <= 'z')
		{
			c = static_cast<char>(c - 'a' + 'A');
		}
	}
	return folded;
}
} // namespace GenOnlinePluginDlopenSystem
