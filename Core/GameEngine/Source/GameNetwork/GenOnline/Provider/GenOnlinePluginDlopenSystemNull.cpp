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

// The adapter of a system that the dlopen plugin platform does not know yet, where no file path resolves and every
// plugin load fails.
namespace GenOnlinePluginDlopenSystem
{
const char* ModuleSuffix()
{
	return ".so";
}

bool GetDescriptorPath(int descriptor, std::string& outPath)
{
	(void)descriptor;
	outPath.clear();
	return false;
}

bool GetExecutablePath(std::string& outPath)
{
	outPath.clear();
	return false;
}

std::string FoldName(const std::string& name)
{
	return name;
}
} // namespace GenOnlinePluginDlopenSystem
