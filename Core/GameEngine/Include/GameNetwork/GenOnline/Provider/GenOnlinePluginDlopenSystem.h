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

#pragma once

#include <string>

// The parts of the dlopen plugin platform that POSIX leaves to each system.
namespace GenOnlinePluginDlopenSystem
{
// The file name suffix of a loadable module, with its dot.
const char* ModuleSuffix();

// The current path of the file that the descriptor holds open.
bool GetDescriptorPath(int descriptor, std::string& outPath);

// The path of the running executable with every link in it resolved.
bool GetExecutablePath(std::string& outPath);

// Folds a name so that names differing only in the case of letters fold to the same name.
std::string FoldName(const std::string& name);
} // namespace GenOnlinePluginDlopenSystem
