/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2027 The Generals Online Team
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

// FILE: GenOnlineParticleSprites.h
// Author: Ronin, January 2027

#pragma once

#include "WWMath/rect.h"

class ShaderClass;
class TextureClass;
struct VertexFormatXYZNDUV2;

struct GenOnlineParticleSprite
{
	float x, y, z;		// center in view space
	float size;
	unsigned color;		// ARGB
	unsigned uvRect;		// index from Open
	unsigned char orientation;
};

// Camera facing particles on their way to the sorting pool.
//
// PointGroupClass writes a particle as four corners in float arrays, copies them to a sorting buffer and copies that to the
// vertex buffer. Here a particle stays one record until the pool writes its corners straight into the vertex buffer.
// All particles of one texture and shader in a frame form one group, which the pool draws with one state.
namespace GenOnlineParticleSprites
{

// False for the shaders and settings that PointGroupClass draws without the sorting pool.
bool Can_Sort(const ShaderClass &shader);

// Adds count sprites to the group of the texture and shader and returns the first. The caller fills all of them before the next call.
GenOnlineParticleSprite *Open(TextureClass *texture, const ShaderClass &shader, const RectClass &uvRect, unsigned count, unsigned &uvRectIndex);

// Inserts the sprites of every group into the sorting pool.
void Submit();

// Writes four vertices for each sprite and returns the first sprite.
const GenOnlineParticleSprite *Write_Vertices(unsigned group, unsigned first, unsigned count, VertexFormatXYZNDUV2 *vertices);

// Drops the sprites once the pool has drawn them.
void Clear();

}
