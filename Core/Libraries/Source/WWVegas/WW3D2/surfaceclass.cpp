/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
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

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : WW3D                                                         *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/surfaceclass.cpp                       $*
 *                                                                                             *
 *              Original Author:: Nathaniel Hoffman                                            *
 *                                                                                             *
 *                      $Author:: Greg_h2                                                     $*
 *                                                                                             *
 *                     $Modtime:: 8/30/01 2:01p                                               $*
 *                                                                                             *
 *                    $Revision:: 25                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "surfaceclass.h"
#include <Utility/algorithm_adapter.h>
#include "formconv.h"
#include "dx8wrapper.h"
#include "WWMath/vector2i.h"
#include "colorspace.h"
#include "Renderer.h"

void Convert_Pixel(Vector3 &rgb, const SurfaceClass::SurfaceDescription &sd, const unsigned char * pixel)
{
	const float scale=1/255.0f;
	switch (sd.Format)
	{
	case WW3D_FORMAT_A8R8G8B8:
	case WW3D_FORMAT_X8R8G8B8:
	case WW3D_FORMAT_R8G8B8:
		{
			rgb.X=pixel[2]; // R
			rgb.Y=pixel[1]; // G
			rgb.Z=pixel[0]; // B
		}
		break;
	case WW3D_FORMAT_A4R4G4B4:
		{
			unsigned short tmp;
			tmp=*(unsigned short*)&pixel[0];
			rgb.X=((tmp&0x0f00)>>4);   // R
			rgb.Y=((tmp&0x00f0));		// G
			rgb.Z=((tmp&0x000f)<<4);	// B
		}
		break;
	case WW3D_FORMAT_A1R5G5B5:
		{
			unsigned short tmp;
			tmp=*(unsigned short*)&pixel[0];
			rgb.X=(tmp>>7)&0xf8; // R
			rgb.Y=(tmp>>2)&0xf8; // G
			rgb.Z=(tmp<<3)&0xf8; // B
		}
		break;
	case WW3D_FORMAT_R5G6B5:
		{
			unsigned short tmp;
			tmp=*(unsigned short*)&pixel[0];
			rgb.X=(tmp>>8)&0xf8;
			rgb.Y=(tmp>>3)&0xfc;
			rgb.Z=(tmp<<3)&0xf8;
		}
		break;

	default:
		// TODO: Implement other pixel formats
		WWASSERT(0);
	}
	rgb*=scale;
}

// Note: This function must never overwrite the original alpha
void Convert_Pixel(unsigned char * pixel,const SurfaceClass::SurfaceDescription &sd, const Vector3 &rgb)
{
	unsigned char r,g,b;
	r=(unsigned char) (rgb.X*255.0f);
	g=(unsigned char) (rgb.Y*255.0f);
	b=(unsigned char) (rgb.Z*255.0f);
	switch (sd.Format)
	{
	case WW3D_FORMAT_A8R8G8B8:
	case WW3D_FORMAT_X8R8G8B8:
	case WW3D_FORMAT_R8G8B8:
		pixel[0]=b;
		pixel[1]=g;
		pixel[2]=r;
		break;
	case WW3D_FORMAT_A4R4G4B4:
		{
			unsigned short tmp;
			tmp=*(unsigned short*)&pixel[0];
			tmp&=0xF000;
			tmp|=(r&0xF0) << 4;
			tmp|=(g&0xF0);
			tmp|=(b&0xF0) >> 4;
			*(unsigned short*)&pixel[0]=tmp;
		}
		break;
	case WW3D_FORMAT_A1R5G5B5:
		{
			unsigned short tmp;
			tmp=*(unsigned short*)&pixel[0];
			tmp&=0x8000;
			tmp|=(r&0xF8) << 7;
			tmp|=(g&0xF8) << 2;
			tmp|=(b&0xF8) >> 3;
			*(unsigned short*)&pixel[0]=tmp;
		}
		break;
	case WW3D_FORMAT_R5G6B5:
		{
			unsigned short tmp;
			tmp=(r&0xf8) << 8;
			tmp|=(g&0xfc) << 3;
			tmp|=(b&0xf8) >> 3;
			*(unsigned short*)&pixel[0]=tmp;
		}
		break;
	default:
		// TODO: Implement other pixel formats
		WWASSERT(0);
	}
}

/*************************************************************************
**                             SurfaceClass
*************************************************************************/
SurfaceClass::SurfaceClass(unsigned width, unsigned height, WW3DFormat format):
	D3DSurface(nullptr),
	SurfaceFormat(format),
	BackendSurface(nullptr)
{
	WWASSERT(width);
	WWASSERT(height);
	Renderer::Create_Surface(*this, width, height, format);
}

SurfaceClass::SurfaceClass(const char *filename):
	D3DSurface(nullptr),
	BackendSurface(nullptr)
{
	Renderer::Load_Surface(*this, filename);
}

SurfaceClass::SurfaceClass(IDirect3DSurface8 *d3d_surface)	:
	D3DSurface (nullptr),
	BackendSurface(nullptr)
{
	Attach (d3d_surface);
	SurfaceDescription desc;
	Get_Description(desc);
	SurfaceFormat=desc.Format;
}

SurfaceClass::~SurfaceClass()
{
	Renderer::Release_Surface(*this);
}

#if defined(GENONLINE)
bool SurfaceClass::Is_Valid() const
{
	return Renderer::Is_Surface_Valid(*this);
}

#endif
void SurfaceClass::Get_Description(SurfaceDescription &surface_desc)
{
	Renderer::Get_Surface_Description(*this, surface_desc.Format, surface_desc.Width, surface_desc.Height);
}

unsigned int SurfaceClass::Get_Bytes_Per_Pixel()
{
	SurfaceDescription surfaceDesc;
	Get_Description(surfaceDesc);
	return ::Get_Bytes_Per_Pixel(surfaceDesc.Format);
}

SurfaceClass::LockedSurfacePtr SurfaceClass::Lock(int *pitch)
{
	return Renderer::Lock_Surface(*this, pitch);
}

SurfaceClass::LockedSurfacePtr SurfaceClass::Lock(int *pitch, const Vector2i &min, const Vector2i &max)
{
	return Renderer::Lock_Surface(*this, pitch, min, max);
}

void SurfaceClass::Unlock()
{
	Renderer::Unlock_Surface(*this);
}

void SurfaceClass::Clear()
{
	Renderer::Clear_Surface(*this);
}


void SurfaceClass::Copy(const unsigned char *other)
{
	Renderer::Copy_Surface_Bytes(*this, other);
}


void SurfaceClass::Copy(const Vector2i &min, const Vector2i &max, const unsigned char *other)
{
	Renderer::Copy_Surface_Bytes(*this, min, max, other);
}


unsigned char *SurfaceClass::CreateCopy(int *width,int *height,int*size,bool flip)
{
	return Renderer::Create_Surface_Copy(*this, width, height, size, flip);
}


void SurfaceClass::Copy(
	unsigned int dstx, unsigned int dsty,
	unsigned int srcx, unsigned int srcy,
	unsigned int width, unsigned int height,
	const SurfaceClass *other)
{
	WWASSERT(other);
	WWASSERT(width);
	WWASSERT(height);

	Renderer::Copy_Surface_Rect(*this, dstx, dsty, srcx, srcy, width, height, other);
}

void SurfaceClass::Stretch_Copy(
	unsigned int dstx, unsigned int dsty, unsigned int dstwidth, unsigned int dstheight,
	unsigned int srcx, unsigned int srcy, unsigned int srcwidth, unsigned int srcheight,
	const SurfaceClass *other)
{
	WWASSERT(other);

	Renderer::Stretch_Copy_Surface(*this, dstx, dsty, dstwidth, dstheight, srcx, srcy, srcwidth, srcheight, other);
}

// Finds the bounding box of non zero pixels in the region.
void SurfaceClass::FindBB(Vector2i *min,Vector2i*max)
{
	Renderer::Find_Surface_Bounding_Box(*this, min, max);
}


bool SurfaceClass::Is_Transparent_Column(unsigned int column)
{
	return Renderer::Is_Surface_Transparent_Column(*this, column);
}

// TheSuperHackers @performance Added bits and pitch to the argument list.
void SurfaceClass::Get_Pixel(Vector3 &rgb, int x, int y, LockedSurfacePtr pBits, int pitch)
{
#if defined(GENONLINE)
	// Check if the D3D surface is valid
	if (!Is_Valid()) {
		rgb.Set(0, 0, 0);
		return;
	}

#endif
	SurfaceDescription sd;
	Get_Description(sd);

	unsigned int bytesPerPixel = ::Get_Bytes_Per_Pixel(sd.Format);
	unsigned char* dst = static_cast<unsigned char *>(pBits) + y * pitch + x * bytesPerPixel;
	Convert_Pixel(rgb,sd,dst);
}

void SurfaceClass::Attach (IDirect3DSurface8 *surface)
{
	Renderer::Attach_Surface(*this, surface);
}


// Releases the reference on the internal surface ptr, and NULLs it.
void SurfaceClass::Detach ()
{
	Renderer::Detach_Surface(*this);
}


// TheSuperHackers @performance Added bits and pitch to the argument list.
void SurfaceClass::Draw_Pixel(const unsigned int x, const unsigned int y, unsigned int color,
	unsigned int bytesPerPixel, LockedSurfacePtr pBits, int pitch)
{
	unsigned char* dst = static_cast<unsigned char*>(pBits) + y * pitch + x * bytesPerPixel;
	memcpy(dst, &color, bytesPerPixel);
}



// TheSuperHackers @performance Added bits and pitch to the argument list.
void SurfaceClass::Draw_H_Line(const unsigned int y, const unsigned int x1, const unsigned int x2,
	unsigned int color, unsigned int bytesPerPixel, LockedSurfacePtr pBits, int pitch)
{
	unsigned char* row = static_cast<unsigned char*>(pBits) + y * pitch;

	for (unsigned int x = x1; x <= x2; ++x)
	{
		unsigned char* dst = row + x * bytesPerPixel;
		memcpy(dst, &color, bytesPerPixel);
	}
}


bool SurfaceClass::Is_Monochrome()
{
	return Renderer::Is_Surface_Monochrome(*this);
}

void SurfaceClass::Hue_Shift(const Vector3 &hsv_shift)
{
#if defined(GENONLINE)
	// Check if the D3D surface is valid
	if (!Is_Valid()) {
		return;
	}

#endif
	unsigned int x,y;
	SurfaceDescription sd;
	Get_Description(sd);
	int pitch,size;

	size=::Get_Bytes_Per_Pixel(sd.Format);
	unsigned char *bits=(unsigned char*) Lock(&pitch);

	Vector3 rgb;

	for (y=0; y<sd.Height; y++)
	{
		for (x=0; x<sd.Width; x++)
		{
			Convert_Pixel(rgb,sd,&bits[x*size]);
			Recolor(rgb,hsv_shift);
			rgb.X=std::clamp(rgb.X,0.0f,1.0f);
			rgb.Y=std::clamp(rgb.Y,0.0f,1.0f);
			rgb.Z=std::clamp(rgb.Z,0.0f,1.0f);
			Convert_Pixel(&bits[x*size],sd,rgb);
		}
		bits+=pitch;
	}

	Unlock();
}
