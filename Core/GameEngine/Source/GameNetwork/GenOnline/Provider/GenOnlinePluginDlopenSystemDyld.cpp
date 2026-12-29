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

#include <fcntl.h>
#include <mach-o/dyld.h>
#include <sys/param.h>
#include <unistd.h>

#include <cstdlib>
#include <vector>

namespace GenOnlinePluginDlopenSystem
{
const char* ModuleSuffix()
{
	return ".dylib";
}

bool GetDescriptorPath(int descriptor, std::string& outPath)
{
	char path[MAXPATHLEN] = {};
	if (fcntl(descriptor, F_GETPATH, path) == -1)
	{
		return false;
	}

	outPath = path;
	return true;
}

bool GetExecutablePath(std::string& outPath)
{
	std::vector<char> buffer(MAXPATHLEN);
	uint32_t size = static_cast<uint32_t>(buffer.size());
	if (_NSGetExecutablePath(buffer.data(), &size) != 0)
	{
		buffer.resize(size);
		if (_NSGetExecutablePath(buffer.data(), &size) != 0)
		{
			return false;
		}
	}

	char* resolvedPath = realpath(buffer.data(), nullptr);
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
