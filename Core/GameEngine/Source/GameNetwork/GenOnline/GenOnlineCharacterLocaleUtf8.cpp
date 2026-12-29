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

#include "GameNetwork/GenOnline/GenOnlineCharacterLocale.h"

#include <clocale>
#include <cstdio>

// The adapter of a C runtime whose vswprintf fails with EILSEQ on any character its C locale cannot encode, such as the span
// markers of a chat line or Cyrillic, so the line is dropped. Only the character type moves to UTF-8: numbers keep the C format.
namespace GenOnlineCharacterLocale
{
void Apply()
{
	if (std::setlocale(LC_CTYPE, "C.UTF-8") != nullptr || std::setlocale(LC_CTYPE, "UTF-8") != nullptr)
	{
		return;
	}

	// The network log is not open this early. Its session header names the character locale that stayed in use.
	std::fprintf(stderr, "[GenOnline] No UTF-8 character locale, chat lines may not be drawn\n");
}
}
