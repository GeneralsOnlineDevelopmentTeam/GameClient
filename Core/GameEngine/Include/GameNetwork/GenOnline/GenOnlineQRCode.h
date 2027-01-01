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

#include <cstdint>
#include <string>
#include <vector>

namespace GenOnlineQRCode
{
// ISO/IEC 18004 asks for four light modules around the code, which phone cameras need to find it.
constexpr int QUIET_ZONE_MODULES = 4;

struct Matrix
{
	// Modules per side, 0 when the text does not fit a QR code.
	int size = 0;
	// Row by row, 1 for a dark module.
	std::vector<uint8_t> dark;

	bool IsDark(int x, int y) const
	{
		return x >= 0 && y >= 0 && x < size && y < size && dark[static_cast<size_t>(y) * size + x] != 0;
	}
};

// Medium error correction, raised when the text still fits the same size, so a phone reads the code off a monitor.
Matrix Encode(const std::string& text);
}
