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

#include "GameNetwork/GenOnline/GenOnlineQRCode.h"

#include "Vendor/qrcodegen/qrcodegen.hpp"

namespace GenOnlineQRCode
{
Matrix Encode(const std::string& text)
{
	Matrix matrix;
	try
	{
		const qrcodegen::QrCode code = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
		matrix.size = code.getSize();
		matrix.dark.resize(static_cast<size_t>(matrix.size) * matrix.size);
		for (int y = 0; y < matrix.size; ++y)
		{
			for (int x = 0; x < matrix.size; ++x)
			{
				matrix.dark[static_cast<size_t>(y) * matrix.size + x] = code.getModule(x, y) ? 1 : 0;
			}
		}
	}
	catch (const std::exception&)
	{
		matrix = Matrix();
	}
	return matrix;
}
}
