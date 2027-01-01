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

// FILE: GenOnlineParticleSprites.cpp
// Author: Ronin, January 2027

#if defined(GENONLINE)

#include "GenOnlineParticleSprites.h"

#include "GenOnlineSortedBatch.h"
#include "Renderer.h"
#include "dx8fvf.h"
#include "pointgr.h"
#include "shader.h"
#include "sortingrenderer.h"
#include "texture.h"
#include "vertmaterial.h"
#include "ww3d.h"

#include <algorithm>
#include <vector>

namespace
{

// A pool node counts its vertices in 16 bits.
const unsigned kMaxSpritesPerNode = 0xffff / 4;

struct Group
{
	RefCountPtr<TextureClass> texture;
	ShaderClass shader;
	std::vector<GenOnlineParticleSprite> sprites;
};

// The first s_groupCount groups belong to this frame. The others only keep their memory.
std::vector<Group> s_groups;
unsigned s_groupCount = 0;
std::vector<RectClass> s_uvRects;

}

namespace GenOnlineParticleSprites
{

bool Can_Sort(const ShaderClass &shader)
{
	// The opt in batching reads its vertices from the sorting buffers.
	return WW3D::Is_Sorting_Enabled() &&
		shader.Get_Dst_Blend_Func() != ShaderClass::DSTBLEND_ZERO &&
		shader.Get_Alpha_Test() == ShaderClass::ALPHATEST_DISABLE &&
		!GenOnlineSortedBatch::Is_Enabled();
}

GenOnlineParticleSprite *Open(TextureClass *texture, const ShaderClass &shader, const RectClass &uvRect, unsigned count, unsigned &uvRectIndex)
{
	unsigned index = 0;
	while (index < s_groupCount &&
		(s_groups[index].texture.Peek() != texture || s_groups[index].shader.Get_Bits() != shader.Get_Bits()))
	{
		++index;
	}
	if (index == s_groupCount)
	{
		if (s_groupCount == s_groups.size())
		{
			s_groups.emplace_back();
		}
		s_groups[index].texture = RefCountPtr<TextureClass>::Create_Add_Ref(texture);
		s_groups[index].shader = shader;
		++s_groupCount;
	}

	uvRectIndex = static_cast<unsigned>(s_uvRects.size());
	s_uvRects.push_back(uvRect);

	std::vector<GenOnlineParticleSprite> &sprites = s_groups[index].sprites;
	const size_t first = sprites.size();
	sprites.resize(first + count);
	return sprites.data() + first;
}

void Submit()
{
	if (s_groupCount == 0)
	{
		return;
	}

	// The sprites are in view space, so the pool draws them with the state PointGroupClass::Render uses for a billboard.
	Matrix4x4 view;
	const Matrix4x4 identity(true);
	Renderer::Get_Transform(RenderTransform_View, view);
	Renderer::Set_Transform(RenderTransform_World, identity);
	Renderer::Set_Transform(RenderTransform_View, identity);
	VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Renderer::Set_Material(material);
	REF_PTR_RELEASE(material);

	for (unsigned index = 0; index < s_groupCount; ++index)
	{
		const Group &group = s_groups[index];
		ShaderClass shader = group.shader;
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		shader.Set_Primary_Gradient(ShaderClass::GRADIENT_MODULATE);
		shader.Set_Texturing(group.texture.Peek() != nullptr ? ShaderClass::TEXTURING_ENABLE : ShaderClass::TEXTURING_DISABLE);
		Renderer::Set_Shader(shader);
		Renderer::Set_Texture(0, group.texture.Peek());

		const unsigned count = static_cast<unsigned>(group.sprites.size());
		for (unsigned first = 0; first < count; first += kMaxSpritesPerNode)
		{
			SortingRendererClass::Insert_Sprites(index, first, std::min(count - first, kMaxSpritesPerNode));
		}
	}

	Renderer::Set_Transform(RenderTransform_View, view);
}

const GenOnlineParticleSprite *Write_Vertices(unsigned group, unsigned first, unsigned count, VertexFormatXYZNDUV2 *vertices)
{
	const GenOnlineParticleSprite *sprites = s_groups[group].sprites.data() + first;
	for (unsigned i = 0; i < count; ++i)
	{
		const GenOnlineParticleSprite &sprite = sprites[i];
		const RectClass &uvRect = s_uvRects[sprite.uvRect];
		const Vector3 *corners = PointGroupClass::Get_Quad_Corners(sprite.orientation);
		const float right = uvRect.Left + uvRect.Width();
		const float bottom = uvRect.Top + uvRect.Height();
		const float u[4] = { uvRect.Left, uvRect.Left, right, right };
		const float v[4] = { uvRect.Top, bottom, bottom, uvRect.Top };
		for (unsigned k = 0; k < 4; ++k)
		{
			// The buffer is write combined memory, so each vertex goes out whole and in order.
			const VertexFormatXYZNDUV2 vertex = {
				sprite.x + corners[k].X * sprite.size, sprite.y + corners[k].Y * sprite.size, sprite.z,
				0.0f, 0.0f, 0.0f, sprite.color, u[k], v[k], 0.0f, 0.0f };
			*vertices++ = vertex;
		}
	}
	return sprites;
}

void Clear()
{
	for (unsigned index = 0; index < s_groupCount; ++index)
	{
		s_groups[index].texture.Clear();
		s_groups[index].sprites.clear();
	}
	s_groupCount = 0;
	s_uvRects.clear();
}

}

#endif
