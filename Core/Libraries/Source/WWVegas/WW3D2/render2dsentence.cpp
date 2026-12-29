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
 *                     $Archive:: /Commando/Code/ww3d2/render2dsentence.cpp                   $*
 *                                                                                             *
 *                       $Author:: Patrick                  $*
 *                                                                                             *
 *								$Modtime:: 8/29/01 11:16a                                             $*
 *                                                                                             *
 *                    $Revision:: 13                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "render2dsentence.h"
#include "surfaceclass.h"
#include "texture.h"
#include "WWDebug/wwprofile.h"
#include "WWDebug/wwmemlog.h"
#if defined(_WIN32)
#include "dx8wrapper.h"
#endif
#include "Renderer.h"
#if !defined(__APPLE__)
#include "WW3D2/ww3d.h"
#endif

#if defined(__APPLE__)
#if defined(interface)
#define GGC_RESTORE_INTERFACE_MACRO
#undef interface
#endif
// GenOnline @fix bobtista 28/09/2026 MacTypes.h declares its own Byte, which collides with the precompiled BaseTypes.h Byte.
#define Byte MacTypesByte
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#undef Byte
#if defined(GGC_RESTORE_INTERFACE_MACRO)
#define interface struct
#undef GGC_RESTORE_INTERFACE_MACRO
#endif
#include <cmath>
#include <vector>
#endif
#if defined(GENONLINE) && !defined(_WIN32)
#include <string>
#include <vector>
#endif

#if !defined(_WIN32) && !defined(__APPLE__)
#include <ft2build.h>
#include FT_FREETYPE_H
#if !defined(__EMSCRIPTEN__)
#include <fontconfig/fontconfig.h>
#endif
#endif

#include <Utility/algorithm_adapter.h>


////////////////////////////////////////////////////////////////////////////////////
//	Local constants
////////////////////////////////////////////////////////////////////////////////////
#define no_TEST_PLACEMENT 1	 // Shows alignment markers for text.

#define TEXTURE_OFFSET 2

#if !defined(_WIN32)
static TextureClass *Create_Writable_Sentence_Texture(unsigned width, unsigned height, WW3DFormat format)
{
	SurfaceClass *surface = NEW_REF(SurfaceClass, (width, height, format));
	TextureClass *texture = W3DNEW TextureClass(surface, MIP_LEVELS_1);
	REF_PTR_RELEASE(surface);
	return texture;
}
#endif

#if defined(__APPLE__)
namespace
{
int Apple_Font_Pixel_Size(int point_size)
{
	return std::max(1, MulDiv(point_size, 96, 72));
}

CFStringRef Create_Font_Name(const char *font_name)
{
	const char *resolved_name = (font_name != nullptr && strcmp(font_name, "Generals") == 0) ? "Arial" : font_name;
	if (resolved_name == nullptr || resolved_name[0] == '\0') {
		resolved_name = "Arial";
	}

	return CFStringCreateWithCString(kCFAllocatorDefault, resolved_name, kCFStringEncodingUTF8);
}

CTFontRef Create_Apple_Font(const char *font_name, int point_size, bool is_bold)
{
	CFStringRef name = Create_Font_Name(font_name);
	if (name == nullptr) {
		return nullptr;
	}

	CTFontRef base_font = CTFontCreateWithName(name, Apple_Font_Pixel_Size(point_size), nullptr);
	CFRelease(name);
	if (base_font == nullptr) {
		return nullptr;
	}

	if (!is_bold) {
		return base_font;
	}

	CTFontRef bold_font = CTFontCreateCopyWithSymbolicTraits(
		base_font,
		0.0,
		nullptr,
		kCTFontBoldTrait,
		kCTFontBoldTrait);
	// GenOnline @bugfix Okladnoj 22/12/2026 A family without a bold face, like Arial Unicode MS, keeps its regular face, which Store_GDI_Char emboldens as GDI does, so bold text still has its alternate Unicode font.
	if (bold_font == nullptr) {
		return base_font;
	}

	CFRelease(base_font);
	return bold_font;
}

// GenOnline @bugfix Okladnoj 22/12/2026 GDI draws a bold face it has to simulate with its stems a whole pixel thicker at UI sizes, and by a twenty-fourth of the em past them.
CGFloat Apple_Synthetic_Bold_Strength(CTFontRef font, bool is_bold)
{
	if (!is_bold) {
		return 0.0;
	}

	if ((CTFontGetSymbolicTraits(font) & kCTFontBoldTrait) != 0) {
		return 0.0;
	}

	return std::max<CGFloat>(1.0, CTFontGetSize(font) / 24.0);
}
}
#endif

#if defined(GENONLINE) && !defined(_WIN32)
// GenOnline @feature bobtista 07/12/2026 The registered GO UI font files, a fixed array so the bytes a FreeType face reads never move.
struct UIFontDataStruct
{
	std::string Face;
	int Weight = 0;
	std::vector<unsigned char> Data;
#if defined(__APPLE__)
	CTFontDescriptorRef Descriptor = nullptr;
#endif
};

static UIFontDataStruct UIFontData[8];
static int UIFontDataCount = 0;

#if defined(__APPLE__)
static CTFontRef Create_Apple_Chars_Font(const char *font_name, int point_size, bool is_bold, int ui_font_index)
{
	if (ui_font_index >= 0) {
		return CTFontCreateWithFontDescriptor(UIFontData[ui_font_index].Descriptor, Apple_Font_Pixel_Size(point_size), nullptr);
	}
	return Create_Apple_Font(font_name, point_size, is_bold);
}
#endif
#endif
////////////////////////////////////////////////////////////////////////////////////
//
//	Render2DSentenceClass
//
////////////////////////////////////////////////////////////////////////////////////
Render2DSentenceClass::Render2DSentenceClass () :
	Font (nullptr),
	Location (0.0F,0.0F),
	Cursor (0.0F,0.0F),
	TextureOffset (0, 0),
	TextureStartX (0),
	CurSurface (nullptr),
	CurrTextureSize (0),
	IsClippedEnabled (false),
	ClipRect (0, 0, 0, 0),
	BaseLocation (0, 0),
	LockedPtr (nullptr),
	LockedStride (0),
	TextureSizeHint (0),
	WrapWidth (0),
	Centered (false),
	DrawExtents (0, 0, 0, 0),
	ParseHotKey( false ),
	useHardWordWrap( false)
{
	Shader = Render2DClass::Get_Default_Shader ();
#if defined(GENONLINE)
	CurrentSpanColor = 0;
	CurrentSpanStyle = 0;
	SmallFont = nullptr;
	BoldFont = nullptr;
#endif
}

#if defined(GENONLINE)
static bool
Is_Span_Channel (WCHAR ch)
{
	return ch >= SENTENCE_SPAN_CHANNEL && ch <= SENTENCE_SPAN_CHANNEL + 0xFF;
}

int
Sentence_Span_Length (const WCHAR *text)
{
	if (text[0] == SENTENCE_SPAN_RESET) {
		return 1;
	}
	// A marker without its channels is skipped alone and resets the colour and style.
	if (text[0] == SENTENCE_SPAN_STYLE) {
		return Is_Span_Channel (text[1]) ? 2 : 1;
	}
	if (text[0] != SENTENCE_SPAN_COLOR) {
		return 0;
	}
	for (int i = 1; i <= 3; ++i) {
		if (!Is_Span_Channel (text[i])) {
			return 1;
		}
	}
	return 4;
}

void
Render2DSentenceClass::Set_Span_Fonts (FontCharsClass *small_font, FontCharsClass *bold_font)
{
	REF_PTR_SET (SmallFont, small_font);
	REF_PTR_SET (BoldFont, bold_font);
}

FontCharsClass *
Render2DSentenceClass::Span_Font () const
{
	if ((CurrentSpanStyle & SENTENCE_STYLE_SMALL) != 0 && SmallFont != nullptr) {
		return SmallFont;
	}
	if ((CurrentSpanStyle & SENTENCE_STYLE_BOLD) != 0 && BoldFont != nullptr) {
		return BoldFont;
	}
	return Font;
}
#endif


////////////////////////////////////////////////////////////////////////////////////
//
//	~Render2DSentenceClass
//
////////////////////////////////////////////////////////////////////////////////////
Render2DSentenceClass::~Render2DSentenceClass ()
{
	REF_PTR_RELEASE (Font);
#if defined(GENONLINE)
	REF_PTR_RELEASE (SmallFont);
	REF_PTR_RELEASE (BoldFont);
#endif
	Reset ();
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Set_Font
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Set_Font (FontCharsClass *font)
{
	Reset ();
	REF_PTR_SET (Font, font);
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Reset_Polys
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Reset_Polys ()
{
	for (int index = 0; index < Renderers.Count (); index ++) {
		Renderers[index].Renderer->Reset ();
	}
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Reset
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Reset ()
{
	//
	//	Make sure we unlock the current surface (if necessary)
	//
	if (LockedPtr != nullptr) {
		CurSurface->Unlock ();
		LockedPtr = nullptr;
	}

	//
	//	Release our hold on the current surface
	//
	REF_PTR_RELEASE (CurSurface);

	//
	//	Free each renderer
	//
	while (Renderers.Count () > 0) {
		delete Renderers[0].Renderer;
		Renderers.Delete(0);
	}

	Cursor.Set (0, 0);

	Release_Pending_Surfaces ();
	Reset_Sentence_Data ();
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Make_Additive
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Make_Additive ()
{
	Shader.Set_Dst_Blend_Func (ShaderClass::DSTBLEND_ONE);
	Shader.Set_Src_Blend_Func (ShaderClass::SRCBLEND_ONE);
	Shader.Set_Primary_Gradient (ShaderClass::GRADIENT_MODULATE);
	Shader.Set_Secondary_Gradient (ShaderClass::SECONDARY_GRADIENT_DISABLE);

	Set_Shader (Shader);
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Make_Additive
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Set_Shader (ShaderClass shader)
{
	Shader = shader;

	//
	//	Change each renderer's shader
	//
	for (int i = 0; i < Renderers.Count (); i ++) {
		ShaderClass *curr_shader = Renderers[i].Renderer->Get_Shader ();
		(*curr_shader) = Shader;
	}
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Render
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Render ()
{
	//
	//	Build any textures that are pending
	//
	Build_Textures ();

	//
	//	Ask each renderer to draw its contents
	//
	for (int i = 0; i < Renderers.Count (); i ++) {
		Renderers[i].Renderer->Render ();
	}
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Set_Base_Location
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Set_Base_Location (const Vector2 &loc)
{
	Vector2 dif		= loc - BaseLocation;
	BaseLocation	= loc;
	for (int i = 0; i < Renderers.Count (); i ++) {
		Renderers[i].Renderer->Move (dif);
	}
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Set_Location
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Set_Location (const Vector2 &loc)
{
	Location	= loc;
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Get_Text_Extents
//
////////////////////////////////////////////////////////////////////////////////////
Vector2
Render2DSentenceClass::Get_Text_Extents (const WCHAR *text)
{
	Vector2 extent (0, Font->Get_Char_Height());

	while (*text) {
		WCHAR ch = *text++;

		if ( ch != (WCHAR)'\n' ) {
			extent.X += Font->Get_Char_Spacing( ch );
		}
	}

	return extent;
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Get_Formatted_Text_Extents
//
////////////////////////////////////////////////////////////////////////////////////
Vector2
Render2DSentenceClass::Get_Formatted_Text_Extents (const WCHAR *text)
{
	return Build_Sentence_Not_Centered(text, nullptr, nullptr, true);
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Reset_Sentence_Data
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Reset_Sentence_Data ()
{
	//
	//	Release our hold on each texture used in the sentence
	//
	for (int index = 0; index < SentenceData.Count (); index ++) {
		REF_PTR_RELEASE (SentenceData[index].Surface);
	}

	if (SentenceData.Count()>0) {
		SentenceData.Delete_All ();
	}
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Release_Pending_Surfaces
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Release_Pending_Surfaces ()
{
	//
	//	Release our hold on each pending surface
	//
	for (int index = 0; index < PendingSurfaces.Count (); index ++) {
		SurfaceClass *curr_surface = PendingSurfaces[index].Surface;
		REF_PTR_RELEASE (curr_surface);
	}

	if (PendingSurfaces.Count()>0) PendingSurfaces.Delete_All ();
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Build_Textures
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Build_Textures ()
{
	WWMEMLOG(MEM_TEXTURE);

	//
	//	Make sure we unlock the current surface
	//
	if (LockedPtr != nullptr) {
		CurSurface->Unlock ();
		LockedPtr = nullptr;
	}

	//
	//	Release our hold on the current surface
	//
	REF_PTR_RELEASE (CurSurface);
	TextureOffset.Set (0, 0);
	TextureStartX = 0;

	//
	//	Convert all pending surfaces to textures
	//
	for (int index = 0; index < PendingSurfaces.Count (); index ++) {
		PendingSurfaceStruct &surface_info = PendingSurfaces[index];
		SurfaceClass *curr_surface = surface_info.Surface;

		//
		//	Get the dimensions of the surface
		//
		SurfaceClass::SurfaceDescription desc;
		curr_surface->Get_Description (desc);

		//
		//	Create the new texture
		//
#if defined(_WIN32)
		TextureClass *new_texture = W3DNEW TextureClass (desc.Width, desc.Width, WW3D_FORMAT_A4R4G4B4, MIP_LEVELS_1);
		SurfaceClass *texture_surface = new_texture->Get_Surface_Level ();
#else
		TextureClass *new_texture = Create_Writable_Sentence_Texture (desc.Width, desc.Width, WW3D_FORMAT_A4R4G4B4);
#endif

		new_texture->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
		new_texture->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
		new_texture->Get_Filter().Set_Min_Filter(TextureFilterClass::FILTER_TYPE_NONE);
		new_texture->Get_Filter().Set_Mag_Filter(TextureFilterClass::FILTER_TYPE_NONE);
		new_texture->Get_Filter().Set_Mip_Mapping(TextureFilterClass::FILTER_TYPE_NONE);

		//
		//	Copy the contents of the texture from the surface
		//
#if defined(_WIN32)
		Renderer::Copy_Surface (texture_surface, curr_surface, desc.Width, desc.Height);
		REF_PTR_RELEASE (texture_surface);
#else
		RenderTextureLevel mip;
		const bool locked = Renderer::Lock_Texture_Level(new_texture, 0, mip);
		const unsigned bytes_per_pixel = ::Get_Bytes_Per_Pixel(desc.Format);
		if (locked && bytes_per_pixel != 0) {
			int source_pitch = 0;
			const unsigned char *source_bits = static_cast<const unsigned char *>(curr_surface->Lock(&source_pitch));
			if (source_bits != nullptr && source_pitch > 0) {
				unsigned copy_width = desc.Width;
				unsigned copy_height = desc.Height;
				if (copy_width > mip.width) {
					copy_width = mip.width;
				}
				if (copy_height > mip.height) {
					copy_height = mip.height;
				}

				const unsigned row_bytes = copy_width * bytes_per_pixel;
				unsigned char *dest_bits = mip.data;
				for (unsigned row = 0; row < copy_height; ++row) {
					::memcpy(dest_bits, source_bits, row_bytes);
					dest_bits += mip.pitch;
					source_bits += source_pitch;
				}
			}
			if (source_bits != nullptr) {
				curr_surface->Unlock();
			}
		}
		Renderer::Unlock_Texture_Level(new_texture, 0, mip);
#endif

		//
		//	Assign this texture to any renderers that need it
		//
		for (int renderer_index = 0; renderer_index < surface_info.Renderers.Count (); renderer_index ++) {
			Render2DClass *renderer = surface_info.Renderers[renderer_index];
			renderer->Set_Texture (new_texture);
		}

		//
		//	Release our hold on the objects
		//
		REF_PTR_RELEASE (new_texture);
		REF_PTR_RELEASE (curr_surface);
	}

	//
	//	Reset the list
	//
	if (PendingSurfaces.Count()>0) {
		PendingSurfaces.Delete_All ();
	}
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Draw_Sentence
//
////////////////////////////////////////////////////////////////////////////////////
void
#if defined(GENONLINE)
Render2DSentenceClass::Draw_Sentence (uint32 color, bool useSpanColors)
#else
Render2DSentenceClass::Draw_Sentence (uint32 color)
#endif
{
	Render2DClass *curr_renderer	= nullptr;
	SurfaceClass *curr_surface		= nullptr;

	DrawExtents.Set (0, 0, 0, 0);
#if defined(GENONLINE)
	if (useSpanColors) {
		Boxes.Delete_All ();
	}
#endif

	int offset = 0;
	//
	//	Loop over all the parts of the sentence
	//
	for (int index = 0; index < SentenceData.Count (); index ++) {
		SentenceDataStruct &data = SentenceData[index];

		//
		//	Has the surface changed?
		//
		if (data.Surface != curr_surface) {
			curr_surface = data.Surface;

			//
			//	Try to find a renderer that uses the same "texture"
			//
			bool found = false;
			for (int renderer_index = 0; renderer_index < Renderers.Count (); renderer_index ++) {
				if (Renderers[renderer_index].Surface == curr_surface) {
					found = true;
					curr_renderer = Renderers[renderer_index].Renderer;
					break;
				}
			}

			//
			//	Create a new renderer if we couldn't find an appropriate one
			//
			if (found == false) {

				//
				//	Allocate a new renderer
				//
				curr_renderer = W3DNEW Render2DClass;
				curr_renderer->Set_Coordinate_Range (Render2DClass::Get_Screen_Resolution ());
				ShaderClass *curr_shader = curr_renderer->Get_Shader ();
				(*curr_shader) = Shader;

				//
				//	Add it to our list
				//
				RendererDataStruct render_info;
				render_info.Renderer	= curr_renderer;
				render_info.Surface	= curr_surface;
				Renderers.Add (render_info);

				//
				//	Now, add this renderer to the surface pending list
				//
				for (int surface_index = 0; surface_index < PendingSurfaces.Count (); surface_index ++) {
					PendingSurfaceStruct &surface_info = PendingSurfaces[surface_index];
					if (surface_info.Surface == curr_surface) {
						surface_info.Renderers.Add (curr_renderer);
					}
				}
			}
		}

		//
		//	Get the dimensions of the surface
		//
		SurfaceClass::SurfaceDescription desc;
		curr_surface->Get_Description (desc);

		//
		//	Add a quad that contains this sentence chunk
		//
		RectClass screen_rect	= data.ScreenRect;
		screen_rect					+= Location;
		RectClass uv_rect			= data.UVRect;
#if defined(GENONLINE)
		// A span takes its red, green and blue from the marker and its alpha from the draw colour, so fading still applies.
		const uint32 quad_color = (useSpanColors && data.SpanColor != 0) ? ((color & 0xFF000000) | (data.SpanColor & 0x00FFFFFF)) : color;
		// Boxed chunks of one line join into one outline, which is left out when it does not fit the clip rect.
		RectClass box_rect = data.BoxRect;
		box_rect += Location;
		const bool box_fits = !IsClippedEnabled || (box_rect.Left >= ClipRect.Left && box_rect.Right <= ClipRect.Right
			&& box_rect.Top >= ClipRect.Top && box_rect.Bottom <= ClipRect.Bottom);
		if (useSpanColors && (data.SpanStyle & SENTENCE_STYLE_BOX) != 0 && box_fits) {
			const int last = Boxes.Count () - 1;
			if (last >= 0 && Boxes[last].Rect.Top == box_rect.Top && box_rect.Left <= Boxes[last].Rect.Right + 1) {
				Boxes[last].Rect += box_rect;
			} else {
				BoxStruct box;
				box.Rect = box_rect;
				box.Color = quad_color;
				Boxes.Add (box);
			}
		}
#endif

		//
		//	Clip the quad (as necessary)
		//
		bool add_quad = true;
		if (IsClippedEnabled) {

			//
			//	Check for completely clipped
			//
			if (	screen_rect.Right <= ClipRect.Left ||
					screen_rect.Bottom <= ClipRect.Top)
			{
				add_quad = false;
			} else {

				//
				//	Clip the polygons to the specified area
				//
				RectClass clipped_rect;
				clipped_rect.Left		= std::max (ClipRect.Left, screen_rect.Left);
				clipped_rect.Right	= std::min (ClipRect.Right, screen_rect.Right);
				clipped_rect.Top		= std::max (ClipRect.Top, screen_rect.Top);
				clipped_rect.Bottom	= std::min (ClipRect.Bottom, screen_rect.Bottom);

				//
				//	Clip the texture to the specified area
				//
				RectClass clipped_uv_rect;
				float percent				= ((clipped_rect.Left - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Left		= uv_rect.Left + (uv_rect.Width () * percent);

				percent						= ((clipped_rect.Right - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Right	= uv_rect.Left + (uv_rect.Width () * percent);

				percent						= ((clipped_rect.Top - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Top		= uv_rect.Top + (uv_rect.Height () * percent);

				percent						= ((clipped_rect.Bottom - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Bottom	= uv_rect.Top + (uv_rect.Height () * percent);

				//
				//	Use the clipped rectangles to render
				//
				screen_rect = clipped_rect;
				uv_rect		= clipped_uv_rect;

				if (screen_rect.Right <= screen_rect.Left ||
						screen_rect.Bottom <= screen_rect.Top)
				{
					add_quad = false;
				}
			}
		}

		if (add_quad) {
			//uv_rect.Bottom += 0.5f;
			uv_rect *=  1.0F / ((float)desc.Width);
#ifdef TEST_PLACEMENT
			screen_rect.Left += offset*3;
			screen_rect.Right += offset*3;
#endif
			offset++;
#if defined(GENONLINE)
			curr_renderer->Add_Quad (screen_rect, uv_rect, quad_color);
#else
			curr_renderer->Add_Quad (screen_rect, uv_rect, color);
#endif

			//
			//	Add this rectangle to the total draw extents
			//
			if (DrawExtents.Width () == 0) {
				DrawExtents = screen_rect;
			} else {
				DrawExtents += screen_rect;
			}
		}
	}
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Record_Sentence_Chunk
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Record_Sentence_Chunk ()
{
	//
	//	Do we have anything to store?
	//
	int width = TextureOffset.I - TextureStartX;
	if (width > 0) {
		float char_height = Font->Get_Char_Height ();

		//
		//	Build a structure that contains enough information
		// to hold this portion of the sentence
		//
		SentenceDataStruct sentence_data;
		sentence_data.Surface = CurSurface;
		sentence_data.Surface->Add_Ref ();
		sentence_data.ScreenRect.Left		= Cursor.X;
		sentence_data.ScreenRect.Right	= Cursor.X + width;
		sentence_data.ScreenRect.Top		= Cursor.Y;
		sentence_data.ScreenRect.Bottom	= Cursor.Y + char_height;
		sentence_data.UVRect.Left			= TextureStartX;
		sentence_data.UVRect.Top			= TextureOffset.J;
		sentence_data.UVRect.Right			= TextureOffset.I;
		sentence_data.UVRect.Bottom		= TextureOffset.J + char_height;
#if defined(GENONLINE)
		sentence_data.SpanColor				= CurrentSpanColor;
		sentence_data.SpanStyle				= CurrentSpanStyle;
		// A chunk of a span font sits on the baseline of the sentence font, and a boxed chunk centres its capitals on the capitals of the line.
		FontCharsClass *span_font = Span_Font ();
		if (span_font != Font) {
			const float span_height = span_font->Get_Char_Height ();
			if ((CurrentSpanStyle & SENTENCE_STYLE_BOX) != 0) {
				const float line_caps_middle = (Font->Get_Char_Internal_Leading () + Font->Get_Char_Ascent ()) * 0.5F;
				const float span_caps_middle = (span_font->Get_Char_Internal_Leading () + span_font->Get_Char_Ascent ()) * 0.5F;
				sentence_data.ScreenRect.Top	+= floorf (line_caps_middle - span_caps_middle + 0.5F);
			} else {
				sentence_data.ScreenRect.Top	+= Font->Get_Char_Ascent () - span_font->Get_Char_Ascent ();
			}
			sentence_data.ScreenRect.Bottom	= sentence_data.ScreenRect.Top + span_height;
			sentence_data.UVRect.Bottom		= TextureOffset.J + span_height;
		}
		// The outline keeps the height of the cell and splits the room outside the capitals evenly above and below them.
		sentence_data.BoxRect = sentence_data.ScreenRect;
		if ((CurrentSpanStyle & SENTENCE_STYLE_BOX) != 0) {
			const int caps_top = span_font->Get_Char_Internal_Leading ();
			const int caps_height = span_font->Get_Char_Ascent () - caps_top;
			const int pad = std::max (1, (span_font->Get_Char_Height () - caps_height) / 2);
			sentence_data.BoxRect.Top		= sentence_data.ScreenRect.Top + caps_top - pad;
			sentence_data.BoxRect.Bottom	= sentence_data.ScreenRect.Top + caps_top + caps_height + pad;
		}
#endif

		//
		//	Add this information to our list
		//
		SentenceData.Add (sentence_data);
	}
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Allocate_New_Surface
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Allocate_New_Surface (const WCHAR *text, bool justCalcExtents)
{
	if (!justCalcExtents)
	{
		//
		//	Unlock the last surface (if necessary)
		//
		if (LockedPtr != nullptr) {
			CurSurface->Unlock ();
			LockedPtr = nullptr;
		}
	}

	//
	// Calculate the width of the text and of its widest glyph
	//
	int text_width = 0;
	int max_char_width = 0;
	for (int index = 0; text[index] != 0; index ++) {
		text_width += Font->Get_Char_Spacing (text[index]);
		const int char_width = Font->Get_Char_Width (text[index]);
		max_char_width = std::max (char_width, max_char_width);
	}

	int char_height = Font->Get_Char_Height ();

	//
	//	TheSuperHackers @fix The texture must hold at least one row of glyphs and the widest glyph
	//	of this text, otherwise the blit runs off the surface. The widest glyph the font can produce
	//	is no use here, because fonts such as Arial report one several times wider than their text.
	//	Fonts that fit search 64 to 256 px, which bounds the texture that every display string
	//	allocates for itself. Larger fonts use the smallest texture that fits.
	//
	constexpr const int TextureSizeMinPow2 = 6; // 64 px, smallest texture
	constexpr const int TextureSizeSearchMaxPow2 = 8; // 256 px, largest texture searched for fonts that fit
	constexpr const int TextureSizeMaxPow2 = 11; // 2048 px, largest texture for any font

	const int min_extent = std::max (max_char_width + TEXTURE_OFFSET + 1, char_height + 1);
	int min_pow2 = TextureSizeMinPow2;
	while (min_pow2 < TextureSizeMaxPow2 && (1 << min_pow2) < min_extent) {
		min_pow2 ++;
	}

	int max_pow2 = std::max (min_pow2, TextureSizeSearchMaxPow2);
	if (max_pow2 > TextureSizeSearchMaxPow2) {
		//
		//	The font does not fit the search range, so use the smallest texture that fits, limited to
		//	the largest texture the device supports.
		//
		const int max_device_size = Renderer::Get_Max_Texture_Size ();
		while (max_pow2 > TextureSizeMinPow2 && (1 << max_pow2) > max_device_size) {
			max_pow2 --;
		}
		min_pow2 = std::min (max_pow2, min_pow2);
	}

	//
	//	Find the best texture size for the remaining text
	//
	CurrTextureSize = 1 << min_pow2;
	int best_tex_mem_usage = 999999999;
	for (int pow2 = min_pow2; pow2 <= max_pow2; pow2 ++) {

		int size					= 1 << pow2;
		int row_count			= (text_width / size) + 1;
		int rows_per_texture	= size / (char_height + 1);

		//
		//	Can we even fit one character on this texture?
		//
		if (rows_per_texture > 0) {

			//
			//	How many textures (at this size) would it take to render
			// the remaining text?
			//
			int texture_count	= row_count / rows_per_texture;
			texture_count		= std::max (1, texture_count);

			//
			//	Is this the best usage of texture memory we've found yet?
			//
			int texture_mem_usage = (texture_count * size * size);
			if (texture_mem_usage < best_tex_mem_usage) {
				CurrTextureSize		= size;
				best_tex_mem_usage	= texture_mem_usage;
			}
		}
	}

	//
	//	Use whichever is larger, the hint or the calculated size
	//
	CurrTextureSize = std::max (CurrTextureSize, TextureSizeHint);

	if (!justCalcExtents)
	{
		//
		//	Release our extra hold on the old surface
		//
		REF_PTR_RELEASE (CurSurface);

		//
		//	Create the new surface
		//
		CurSurface = NEW_REF (SurfaceClass, (CurrTextureSize, CurrTextureSize, WW3D_FORMAT_A4R4G4B4));
		WWASSERT (CurSurface != nullptr);
#if defined(GENONLINE)
		
		//
		//	Validate that the underlying D3D surface was successfully created
		//
		if (CurSurface != NULL && !CurSurface->Is_Valid()) {
			// Surface creation failed - clean up and return
			REF_PTR_RELEASE(CurSurface);
			CurSurface = NULL;
			return;
		}
		
#endif
		CurSurface->Add_Ref ();

		//
		//	Add this surface to our list
		//
		PendingSurfaceStruct surface_info;
		surface_info.Surface = CurSurface;
		PendingSurfaces.Add (surface_info);
	}

	//
	//	Reset to the upper left corner
	//
	TextureOffset.Set (0, 0);
	TextureStartX = 0;
}

float FindStartingXPos( const WCHAR *text )
{

	return 1;
}
////////////////////////////////////////////////////////////////////////////////////
//
//	Build_Sentence_Centered
//
////////////////////////////////////////////////////////////////////////////////////
void	Render2DSentenceClass::Build_Sentence_Centered (const WCHAR *text, int *hkX, int *hkY)
{
	float char_height = Font->Get_Char_Height ();
	int notCenteredHotkeyX = 0;
	int notCenteredHotkeyY = 0;
	Vector2 extent = Build_Sentence_Not_Centered(text,&notCenteredHotkeyX, &notCenteredHotkeyY, TRUE); //Get_Formatted_Text_Extents(text);

	//
	//	Start fresh
	//
	Reset_Sentence_Data ();
	Cursor.Set (0, 0);

	//
	//	Ensure we have a surface to start with
	//
	if (CurSurface == nullptr) {
		Allocate_New_Surface (text);
	}



	//
	//	Loop over all the characters in the string
	//
	bool end = false;
	const WCHAR *word;
	int word_width	= 0;
	int line_width	= 0;
	int charCount = 0;
	int wordCount = 0;
	int hotKeyPosX = 0;
	int hotKeyPosY = 0;
	bool calcHotKeyX = false;
	bool dontBlit = false;
	while (!end)
	{
		//
		// Re-init everything for the next line
		//
		word	= text;
		word_width	= 0;
		line_width	= 0;
		charCount = 0;
		wordCount = 0;
		//
		//first find the length of the line till we wrap
		//
		while ( 1 )
		{
			//
			// read a word
			//
			int word_spacing = 0;
			while ((*word != 0) && (*word > L' ') && (*word != L'\n')) {
				if( ParseHotKey && (*word == L'&') && (*word+1 != 0) && (*word+1 > L' ') && (*word+1 != L'\n'))
				{
					int offset = 0;
					if (word_width != 0 )
					{
						const WCHAR *word_back = word;
						*word_back--;
						if (*word_back == L' ')
						{
							line_width -= word_width;
							offset =-1;
						}
					}
					*word++;
					calcHotKeyX = true;
				}

				word_spacing = Font->Get_Char_Spacing (*word++);
				word_width += word_spacing;
				wordCount++;

				if (WrapWidth > 0 && word_width >= WrapWidth && useHardWordWrap)
					break;
			}
			//
			// If this word is unworthy to be on the current line, decrement the space and break
			//
			if(WrapWidth > 0 && (line_width + word_width >= WrapWidth))
			{
				//
				//Take care of the case that the word is too big for the allocated space...
				//If that's the case, drop out and process the word anyway
				//
				if(charCount == 0)
				{
					charCount +=wordCount - 1;
					line_width += word_width - word_spacing;
					if(*word == 0)
						end = true;
					break;
				}
				charCount--;
				break;
			}
			//
			// if we reached the end of the text, set the values and break, also set the end flag
			//
			if( *word == 0 )
			{
				charCount +=wordCount;
				line_width += word_width;
				end = true;
				break;
			}
			//
			// otherwise, increment the counts
			//
			charCount +=wordCount + 1;
			line_width += word_width;
			//
			// We were some a new line character break and process
			//
			if(*word != L' ')
				break;
			//
			// add the space to our width
			//
			word_width = Font->Get_Char_Spacing (*word++);
			wordCount = 0;
			line_width += word_width;
		}
		//
		// we now hold the length of the line and it's width lets set our cursor position to center it
		//
		Cursor.X = (int)((extent.X - line_width) / 2);
		if(Cursor.X < 0)
			Cursor.X = 0;
		if(calcHotKeyX)
		{
			calcHotKeyX = false;
			hotKeyPosX = Cursor.X + notCenteredHotkeyX;
		}

		for(int i = 0; i <= charCount; i++) {
			// TheSuperHackers @fix The text still to be placed, starting at ch, so a new surface is sized for ch as well.
			const WCHAR *remaining_text = text;
			WCHAR ch = *text++;
			dontBlit = false;
			//
			//	Determine how much horizontal space this character requires
			//
			if(ParseHotKey && (ch == L'&') && (*text != 0) && (*text > L' ') && (*text != L'\n'))
			{
				remaining_text = text;
				ch = *text++;
				dontBlit = true;
			}
			int char_spacing = Font->Get_Char_Spacing (ch);
			const int char_width = Font->Get_Char_Width (ch);

			bool exceeded_texture_width	= ((TextureOffset.I + char_width) >= CurrTextureSize);
			bool encountered_break_char	= (ch == L' ' || ch == L'\n' || ch == 0);

			//
			//	Do we need to record this portion of the sentence to its own chunk?
			//
			if (exceeded_texture_width || encountered_break_char) {
				Record_Sentence_Chunk ();

				//
				//	Adjust the positions
				//
				Cursor.X			+= (TextureOffset.I - TextureStartX);
				TextureStartX	= TextureOffset.I;

				//
				//	Adjust the output coordinates
				//
				if (ch == L' ') {
					Cursor.X += char_spacing;
				} else if ((ch == 0 )|| (ch == L'\n')) {
					break;
				}

				//
				//	Did the text extend past the edge of the texture?
				//
				if (exceeded_texture_width) {
					TextureStartX		= 0;
					TextureOffset.I	= TextureStartX;
					TextureOffset.J	+= char_height;

					//
					//	Did the text extent completely off the texture?
					//
					if ((TextureOffset.J + char_height) >= CurrTextureSize) {
						Allocate_New_Surface (remaining_text);
					}
				}
			}
			//
			//	Adjust the output coordinates
			//
			if (ch != L'\n' && ch != L' ') {

				//
				//	Ensure the surface is locked
				//
				if (LockedPtr == nullptr) {
					LockedPtr = (uint16 *)CurSurface->Lock (&LockedStride);
					WWASSERT (LockedPtr != nullptr);
				}

				//
				//	Check to ensure the text will fit on this texture
				//
				const bool fits_texture = ((TextureOffset.I + char_width) < CurrTextureSize) && ((TextureOffset.J + char_height) < CurrTextureSize);
				WWASSERT (fits_texture);

				//
				//	Blit the character to the surface
				//	TheSuperHackers @fix Skip a glyph that still does not fit.
				//
				if(!dontBlit && fits_texture)
					Font->Blit_Char (ch, LockedPtr, LockedStride, TextureOffset.I, TextureOffset.J);

				if (dontBlit) {
					// we don't blit for a hot key character.  So add extra spacing.
					char_spacing += Font->Get_Extra_Overlap();
					// Brutal hack #27 Gamma - Bolded M's are just a problem.	jba.
					if (ch=='M') {
						char_spacing++;
					}
				}

				TextureOffset.I += char_spacing;
			}
		}
		//
		// reset our cursor and add a line of text to the cursor position
		//
		Cursor.X = 0;
		Cursor.Y += char_height;
		line_width = 0;
		}

		if(hkX)
			*hkX = hotKeyPosX;
		if(hkX)
			*hkY = hotKeyPosY;
}
////////////////////////////////////////////////////////////////////////////////////
//
//	Build_Sentence_NotCentered
//
////////////////////////////////////////////////////////////////////////////////////
Vector2	Render2DSentenceClass::Build_Sentence_Not_Centered (const WCHAR *text, int *hkX, int *hkY, bool justCalcExtents)
{
	Vector2 cursor = Cursor;
	int textureStartX = TextureStartX;
	float maxX = 0;

	int hotKeyPosX = 0;
	int hotKeyPosY = 0;
	bool calcHotKeyX = false;
	bool dontBlit = false;
	Vector2i textureOffset = TextureOffset;
	int currTextureSize = CurrTextureSize;


	//
	//	Start fresh
	//
	if (!justCalcExtents)
	{
		Reset_Sentence_Data ();
	}
	Cursor.Set (0, 0);

	//
	//	Ensure we have a surface to start with
	//
	if (CurSurface == nullptr) {
		Allocate_New_Surface (text, justCalcExtents);
	}

	TextureOffset.Set (TEXTURE_OFFSET, 0);
	TextureStartX = TEXTURE_OFFSET;

	float char_height = Font->Get_Char_Height ();
#if defined(GENONLINE)
	CurrentSpanColor = 0;
	CurrentSpanStyle = 0;
#endif

	//
	//	Loop over all the characters in the string
	//
	while (text != nullptr) {
		// TheSuperHackers @fix The text still to be placed, starting at ch, so a new surface is sized for ch as well.
		const WCHAR *remaining_text = text;
		WCHAR ch = *text++;
		dontBlit = false;
#if defined(GENONLINE)
		// GenOnline @feature arcticdolphin 01/12/2026 A span marker ends the current chunk, takes no space and sets the colour of the chunks after it.
		const int span_length = Sentence_Span_Length (remaining_text);
		if (span_length > 0) {
			if (!justCalcExtents) {
				Record_Sentence_Chunk ();
			}
			Cursor.X			+= (TextureOffset.I - TextureStartX);
			maxX				= std::max(maxX, Cursor.X);
			TextureStartX	= TextureOffset.I;
			if (span_length == 4) {
				CurrentSpanColor = 0xFF000000 | ((remaining_text[1] - SENTENCE_SPAN_CHANNEL) << 16) | ((remaining_text[2] - SENTENCE_SPAN_CHANNEL) << 8) | (remaining_text[3] - SENTENCE_SPAN_CHANNEL);
			} else if (span_length == 2) {
				CurrentSpanStyle = remaining_text[1] - SENTENCE_SPAN_CHANNEL;
			} else {
				CurrentSpanColor = 0;
				CurrentSpanStyle = 0;
			}
			text = remaining_text + span_length;
			continue;
		}
		bool wrappedOnSpace = false;
		// The local shadows the member so the glyphs below are measured and drawn with the font of their span.
		FontCharsClass *Font = Span_Font ();
#endif
		//
		//	Determine how much horizontal space this character requires
		//
		if(ParseHotKey && (ch == L'&') && (*text != 0) && (*text > L' ') && (*text != L'\n'))
		{
				hotKeyPosY = Cursor.Y;
			if (calcHotKeyX)
				hotKeyPosX = 0;
			else
				hotKeyPosX = Cursor.X + TextureOffset.I -TextureStartX;//TextureOffset.I;

			remaining_text = text;
			ch = *text++;
			dontBlit = true;
		}
		int char_spacing = Font->Get_Char_Spacing (ch);
		const int char_width = Font->Get_Char_Width (ch);

		bool exceeded_texture_width	= ((TextureOffset.I + char_width) >= CurrTextureSize);
		bool encountered_break_char	= (ch == L' ' || ch == L'\n' || ch == 0);
		bool wordBiggerThenLine = ((useHardWordWrap) && ( WrapWidth != 0 ) &&((Cursor.X + TextureOffset.I -TextureStartX + char_spacing) >= WrapWidth));
		//
		//	Do we need to record this portion of the sentence to its own chunk?
		//
		if (exceeded_texture_width || encountered_break_char|| wordBiggerThenLine) {
			if (!justCalcExtents)
			{
				Record_Sentence_Chunk ();
			}

			//
			//	Adjust the positions
			//
			Cursor.X			+= (TextureOffset.I - TextureStartX);
			maxX = std::max(Cursor.X, maxX);
			TextureStartX	= TextureOffset.I;

			//
			//	Adjust the output coordinates
			//
			if (ch == L' ') {
				//Cursor.X += char_spacing;
				//maxX = std::max(Cursor.X, maxX);

				//
				// Check to see if we need to wrap on this word-break
				//
				if (WrapWidth > 0) {

					//
					//	Find the length of the next word
					//
					const WCHAR *word	= text;
					float word_width	= char_spacing;
					while ((*word != 0) && (*word > L' ')) {
#if defined(GENONLINE)
						const int word_span_length = Sentence_Span_Length (word);
						if (word_span_length > 0) {
							word += word_span_length;
							continue;
						}
#endif
						if(ParseHotKey && (*word == L'&') && (*word+1 != 0) && (*word+1 > L' ') && (*word+1 != L'\n'))
							*word++;
						word_width += Font->Get_Char_Spacing (*word++);
					}

					//
					//	Should we wrap the next word?
					//
					if ((Cursor.X + word_width) >= WrapWidth) {
						Cursor.X = 0;
						Cursor.Y += char_height;
						calcHotKeyX = true;
#if defined(GENONLINE)
						// GenOnline @bugfix arcticdolphin 08/11/2026 The space a line wraps at is not drawn at the start of the next line
						wrappedOnSpace = true;
#endif
					}
				}

			} else if (ch == L'\n') {
				Cursor.X = 0;
				Cursor.Y += char_height;
			} else if (ch == 0) {
				break;
			} else if (wordBiggerThenLine){
				// we've entered this loop because we're greater then the wordwrap so we need to force a wordwrap
				Cursor.X = 0;
				Cursor.Y += char_height;
			}


			//
			//	Did the text extend past the edge of the texture?
			//
			if (exceeded_texture_width) {
				TextureStartX		= TEXTURE_OFFSET;
				TextureOffset.I	= TextureStartX;
				TextureOffset.J	+= char_height;

				//
				//	Did the text extent completely off the texture?
				//
				if ((TextureOffset.J + char_height) >= CurrTextureSize) {
					Allocate_New_Surface (remaining_text, justCalcExtents);
				}
			}
		}

#if defined(GENONLINE)
		if (ch != L'\n' && !wrappedOnSpace) {
#else
		if (ch != L'\n' ) {
#endif

			//
			//	Ensure the surface is locked
			//
			if (!justCalcExtents)
			{
				if (LockedPtr == nullptr) {
					LockedPtr = (uint16 *)CurSurface->Lock (&LockedStride);
					WWASSERT (LockedPtr != nullptr);
				}
			}

			//
			//	Check to ensure the text will fit on this texture
			//
			const bool fits_texture = ((TextureOffset.I + char_width) < CurrTextureSize) && ((TextureOffset.J + char_height) < CurrTextureSize);
			WWASSERT (fits_texture);

			//
			//	Blit the character to the surface
			//	TheSuperHackers @fix Skip a glyph that still does not fit.
			//
			if (!justCalcExtents && !dontBlit && fits_texture)
			{
				Font->Blit_Char (ch, LockedPtr, LockedStride, TextureOffset.I, TextureOffset.J);
			}
			TextureOffset.I += char_spacing;
		}
	}

	Vector2 extent;
	extent.X = maxX + Font->Get_Extra_Overlap();
	extent.Y = Cursor.Y + char_height;

	Cursor = cursor;
	TextureOffset = textureOffset;
	TextureStartX = textureStartX;

	//
	//	TheSuperHackers @fix Measuring allocates no surface, so it must not leave behind the texture
	//	size of a surface it did not create. The next pass would otherwise check its glyphs against a
	//	size that differs from the surface it actually locks.
	//
	if (justCalcExtents) {
		CurrTextureSize = currTextureSize;
	}

	if(hkX)
		*hkX = hotKeyPosX;
	if(hkX)
		*hkY = hotKeyPosY;

	return extent;
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Build_Sentence
//
////////////////////////////////////////////////////////////////////////////////////
void
Render2DSentenceClass::Build_Sentence (const WCHAR *text, int *hkX, int *hkY)
{
	if (text == nullptr) {
		return ;
	}

	if (Font == nullptr)
		return;

#if defined(GENONLINE)
	CurrentSpanColor = 0;
	CurrentSpanStyle = 0;
#endif
	if(Centered && (WrapWidth > 0 || wcschr(text,L'\n')))
		Build_Sentence_Centered(text, hkX, hkY);
	else
		Build_Sentence_Not_Centered(text, hkX, hkY);

}


////////////////////////////////////////////////////////////////////////////////////
//
//	FontCharsClass
//
////////////////////////////////////////////////////////////////////////////////////
FontCharsClass::FontCharsClass () :
	OldGDIFont(	nullptr ),
	OldGDIBitmap( nullptr ),
	GDIFont( nullptr ),
	GDIBitmap( nullptr ),
	GDIBitmapBits ( nullptr ),
	MemDC( nullptr ),
#if !defined(_WIN32) && !defined(__APPLE__)
	FTLibrary( nullptr ),
	FTFace( nullptr ),
#endif
	CurrPixelOffset( 0 ),
	PointSize( 0 ),
	CharHeight( 0 ),
	GlyphBitmapWidth( 0 ),
	GlyphBitmapHeight( 0 ),
	GlyphCellBytes( 0 ),
	GlyphBlockBytes( 0 ),
	UnicodeCharArray( nullptr ),
	FirstUnicodeChar( 0xFFFF ),
	LastUnicodeChar( 0 ),
#if defined(GENONLINE)
	IsBold (false),
	IsUIFont (false),
	CharInternalLeading (0)
#else
	IsBold (false)
#endif
{
	AlternateUnicodeFont = nullptr;
	::memset( ASCIICharArray, 0, sizeof (ASCIICharArray) );
}


////////////////////////////////////////////////////////////////////////////////////
//
//	~FontCharsClass
//
////////////////////////////////////////////////////////////////////////////////////
FontCharsClass::~FontCharsClass ()
{
	Free_Glyph_Cache();
	Free_GDI_Font();
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Free_Glyph_Cache
//	Discards the cached glyphs but keeps the font itself, so that the pointers other
//	objects hold to this font stay valid and glyphs are rebuilt on demand.
//
////////////////////////////////////////////////////////////////////////////////////
void
FontCharsClass::Free_Glyph_Cache ()
{
	while ( BufferList.Count() ) {
		delete [] BufferList[0].Buffer;
		BufferList.Delete(0);
	}

	Free_Character_Arrays();

	//
	//	The character arrays are gone, so the unicode range has to start over as well.
	//	The GDI font and the derived metrics are deliberately kept, so Store_GDI_Char
	//	can rebuild any glyph that is asked for again without recreating this object.
	//
	CurrPixelOffset = 0;
	FirstUnicodeChar = 0xFFFF;
	LastUnicodeChar = 0;
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Get_Char_Data
//
////////////////////////////////////////////////////////////////////////////////////
const FontCharsClassCharDataStruct *
FontCharsClass::Get_Char_Data (WCHAR ch)
{
#if !defined(_WIN32)
	// a 32-bit wchar_t can hold a character past the 16-bit tables below
	if (ch < 0 || ch > 0xFFFF) {
		ch = '?';
	}
#endif
	const FontCharsClassCharDataStruct *retval = nullptr;

	if ( ch < 256 )
	{
		retval = ASCIICharArray[ch];
	}
 	else if ( Get_Char_Font( ch ) != this )
	{
		return AlternateUnicodeFont->Get_Char_Data( ch );
	}
	else
	{
		Grow_Unicode_Array( ch );
		retval = UnicodeCharArray[ch - FirstUnicodeChar];
	}

	//
	//	If the character wasn't found, then add it to our list
	//
	if ( retval == nullptr ) {
		retval = Store_GDI_Char( ch );
	}

	WWASSERT( retval->Value == ch );
	return retval;
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Get_Char_Font
//
////////////////////////////////////////////////////////////////////////////////////
const FontCharsClass *
FontCharsClass::Get_Char_Font (WCHAR ch) const
{
#if !defined(_WIN32)
	// same clamp as Get_Char_Data, so a substituted '?' is placed with the font that draws it
	if (ch < 0 || ch > 0xFFFF) {
		ch = '?';
	}
#endif
	//
	//	Characters outside the first 256 come from the alternate Unicode font, if there is one
	//
	if ( ch >= 256 && AlternateUnicodeFont && this != AlternateUnicodeFont ) {
		return AlternateUnicodeFont;
	}

	return this;
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Get_Char_Width
//
////////////////////////////////////////////////////////////////////////////////////
int
FontCharsClass::Get_Char_Width (WCHAR ch)
{
	const FontCharsClassCharDataStruct	* data = Get_Char_Data( ch );
	if ( data != nullptr ) {
		return data->Width;
	}

	return 0;
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Get_Char_Spacing
//
////////////////////////////////////////////////////////////////////////////////////
int
FontCharsClass::Get_Char_Spacing (WCHAR ch)
{
	const FontCharsClassCharDataStruct	* data = Get_Char_Data( ch );
	if ( data != nullptr ) {
		if ( data->Width != 0 ) {
#if defined(GENONLINE) && defined(_WIN32)
			return data->Width - data->LeftOffset - PixelOverlap - CharOverhang;
#elif defined(_WIN32)
			return data->Width - PixelOverlap - CharOverhang;
#else
			return data->Advance - PixelOverlap - CharOverhang;
#endif
		}
	}

	return 0;
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Blit_Char
//
////////////////////////////////////////////////////////////////////////////////////
void
FontCharsClass::Blit_Char (WCHAR ch, uint16 *dest_ptr, int dest_stride, int x, int y)
{
	const FontCharsClassCharDataStruct	* data = Get_Char_Data( ch );
	// GenOnline @fix bobtista 30/04/2026 Skip blit when Buffer is
	// null — the non-Win Store_GDI_Char stub returns width-only entries with
	// no rasterized glyph yet.
	if ( data != nullptr && data->Width != 0 && data->Buffer != nullptr ) {

		//
		//	Setup the src and destination pointers
		//
		int dest_inc		= (dest_stride >> 1);
#if defined(GENONLINE)

		// GenOnline @bugfix arcticdolphin 08/11/2026 The left overhang lands on the previous glyph and blends with it, but never left of the surface.
		const int left_offset = data->LeftOffset;
		const int first_col = std::max (left_offset - x, 0);
		const int blend_cols = left_offset + PixelOverlap;
		dest_ptr				+= (dest_inc * y) + x - left_offset + first_col;

		// GenOnline @bugfix arcticdolphin 08/11/2026 A glyph from the alternate Unicode font holds the rows of that font, so copy only those on the baseline of the font in use and clear the rest.
		const int src_shift = CharAscent - Get_Char_Font( ch )->CharAscent;
#else
		const uint8 *src_ptr = data->Buffer;
		dest_ptr				+= (dest_inc * y) + x;
#endif

		//
		//	TheSuperHackers @bugfix The glyph holds as many rows as the font that stored it, which is the
		//	alternate Unicode font for characters outside the first 256. That font can be shorter than
		//	this one, for example SimSun is 16 px where Arial is 18 px at 12 point. Read only the rows
		//	the glyph has and clear the remaining rows, instead of reading past the glyph.
		//
		const int glyph_rows = std::min( CharHeight, Get_Char_Font( ch )->CharHeight );

#if !defined(GENONLINE)
		int row;

#endif
		//
		//	Copy the data from the src buffer to the destination, rebuilding the A4R4G4B4 texel
		//	from the stored coverage value the same way Store_GDI_Char used to compose it.
		//
#if defined(GENONLINE)
		for ( int row = 0; row < CharHeight; row ++ ) {
			const int src_row = row - src_shift;
			const bool has_src = (src_row >= 0 && src_row < glyph_rows);
			const uint8 *src_line = data->Buffer + (has_src ? src_row * data->Width : 0);
			for ( int col = first_col; col < data->Width; col ++ ) {
				const uint8 coverage = has_src ? src_line[col] : 0;
#else
		for ( row = 0; row < glyph_rows; row ++ ) {
			for ( int col = 0; col < data->Width; col ++ ) {
				const uint8 coverage = *src_ptr;
#endif
				uint16 curData = (coverage != 0 ? 0x0FFF : 0) | ((uint16)(coverage >> 4) << 12);
#if defined(GENONLINE)
				if (col<blend_cols) {
					curData |= dest_ptr[col - first_col];
#else
				if (col<PixelOverlap) {
					curData |= dest_ptr[col];
#endif
				}
#if defined(GENONLINE)
				dest_ptr[col - first_col] = curData;
#else
				dest_ptr[col] = curData;
				src_ptr++;
#endif
			}
			dest_ptr	+= dest_inc;
		}
#if !defined(GENONLINE)

		//
		//	The remaining rows are empty.
		//
		for ( ; row < CharHeight; row ++ ) {
			::memset( dest_ptr, 0, data->Width * sizeof( uint16 ) );
			dest_ptr	+= dest_inc;
		}
#endif
	}
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Store_GDI_Char
//
////////////////////////////////////////////////////////////////////////////////////
const FontCharsClassCharDataStruct *
FontCharsClass::Store_GDI_Char (WCHAR ch)
{
#if defined(__APPLE__)
#if defined(GENONLINE)
	CTFontRef font = Create_Apple_Chars_Font(GDIFontName.Peek_Buffer(), PointSize, IsBold, UIFontDataIndex);
#else
	CTFontRef font = Create_Apple_Font(GDIFontName.Peek_Buffer(), PointSize, IsBold);
#endif
	if (font == nullptr) {
		return nullptr;
	}

	UniChar character = (ch >= 0 && ch <= 0xFFFF) ? static_cast<UniChar>(ch) : static_cast<UniChar>(0xFFFD);
	CGGlyph glyph = 0;
	if (!CTFontGetGlyphsForCharacters(font, &character, &glyph, 1) || glyph == 0) {
		character = static_cast<UniChar>('?');
		CTFontGetGlyphsForCharacters(font, &character, &glyph, 1);
	}

	CGSize advance = CGSizeZero;
	CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, &glyph, &advance, 1);
	CGRect bounds = CTFontGetBoundingRectsForGlyphs(font, kCTFontOrientationHorizontal, &glyph, nullptr, 1);
	// GenOnline @bugfix Okladnoj 22/12/2026 A simulated bold glyph grows by its stroke on both sides and is a pixel wider apart, as with GDI.
	const CGFloat bold_strength = Apple_Synthetic_Bold_Strength(font, IsBold);
	const int bold_advance = bold_strength > 0.0 ? 1 : 0;

	int left_pad = 0;
	const CGFloat glyph_left = bounds.origin.x - bold_strength / 2.0;
	if (glyph_left < 0.0) {
		left_pad = static_cast<int>(std::ceil(-glyph_left));
	}
	int glyph_width = static_cast<int>(std::ceil(bounds.size.width + bold_strength)) + left_pad + PixelOverlap + 1;
	// GenOnline @fix bobtista 07/12/2026 The advance is rounded to the nearest pixel, as GDI reports it, so text is as wide as on Windows.
	int advance_width = static_cast<int>(std::lround(advance.width)) + bold_advance + PixelOverlap;
	int char_width = std::max(1, std::max(glyph_width, advance_width));
	int bitmap_height = std::max(1, CharHeight);

	std::vector<uint8> glyph_bitmap(static_cast<size_t>(char_width) * static_cast<size_t>(bitmap_height), 0);
	CGColorSpaceRef color_space = CGColorSpaceCreateDeviceGray();
	CGContextRef context = CGBitmapContextCreate(
		glyph_bitmap.data(),
		char_width,
		bitmap_height,
		8,
		char_width,
		color_space,
		kCGImageAlphaNone);
	CGColorSpaceRelease(color_space);

	if (context != nullptr) {
		CGContextSetGrayFillColor(context, 0.0, 1.0);
		CGContextFillRect(context, CGRectMake(0, 0, char_width, bitmap_height));
		CGContextSetShouldAntialias(context, true);
		CGContextSetAllowsAntialiasing(context, true);
		CGContextSetGrayFillColor(context, 1.0, 1.0);
		CGContextSetTextMatrix(context, CGAffineTransformIdentity);
		if (bold_strength > 0.0) {
			CGContextSetGrayStrokeColor(context, 1.0, 1.0);
			CGContextSetLineWidth(context, bold_strength);
			CGContextSetLineJoin(context, kCGLineJoinRound);
			CGContextSetTextDrawingMode(context, kCGTextFillStroke);
		}
		CGPoint glyph_position = CGPointMake(left_pad, std::max(1, bitmap_height - CharAscent));
		CTFontDrawGlyphs(font, &glyph, &glyph_position, 1, context);
		CGContextRelease(context);
	}

	CFRelease(font);

	Update_Current_Buffer(char_width);
	uint8 *curr_buffer_p = BufferList[BufferList.Count() - 1].Buffer;
	curr_buffer_p += CurrPixelOffset;

	// GenOnline @bugfix bobtista 28/05/2026 Store one byte of coverage per pixel, like the
	// GDI path, and zero-fill the trailing rows between bitmap_height and CharHeight; the buffer
	// stride below advances by CharHeight, and leaving those rows uninitialised showed stale
	// pixels between glyphs on macOS.
	for (int row = 0; row < bitmap_height; ++row) {
		for (int col = 0; col < char_width; ++col) {
			*curr_buffer_p++ = glyph_bitmap[static_cast<size_t>(row) * static_cast<size_t>(char_width) + col];
		}
	}
	for (int row = bitmap_height; row < CharHeight; ++row) {
		for (int col = 0; col < char_width; ++col) {
			*curr_buffer_p++ = 0;
		}
	}

	FontCharsClassCharDataStruct *char_data = W3DNEW FontCharsClassCharDataStruct;
	char_data->Value = ch;
	char_data->Width = static_cast<short>(char_width);
	char_data->Advance = static_cast<short>(advance_width);
#if defined(GENONLINE)
	char_data->LeftOffset = 0;
#endif
	char_data->Buffer = BufferList[BufferList.Count() - 1].Buffer + CurrPixelOffset;

	if (ch < 256) {
		ASCIICharArray[ch] = char_data;
	} else {
		Grow_Unicode_Array(ch);
		UnicodeCharArray[ch - FirstUnicodeChar] = char_data;
	}

	CurrPixelOffset += char_width * CharHeight;
	return char_data;
#elif !defined(_WIN32)
	// GenOnline @fix bobtista 24/07/2026 Adapted from
	// fbraz3/GeneralsX's FreeType font backend.
	FT_ULong codepoint = static_cast<FT_ULong>(static_cast<uint16>(ch));
	FT_Error error = FT_Load_Char(FTFace, codepoint, FT_LOAD_RENDER);
	if (error != 0 && codepoint != static_cast<FT_ULong>('?')) {
		error = FT_Load_Char(FTFace, static_cast<FT_ULong>('?'), FT_LOAD_RENDER);
	}
	if (error != 0) {
		return nullptr;
	}

	FT_GlyphSlot glyph = FTFace->glyph;
	FT_Bitmap &bitmap = glyph->bitmap;
	int x_origin = ch == 'W' ? 1 : 0;
	int left_pad = glyph->bitmap_left < 0 ? -glyph->bitmap_left : 0;
	int glyph_x = x_origin + left_pad + glyph->bitmap_left;
	int glyph_right = glyph_x + static_cast<int>(bitmap.width);
	// GenOnline @fix bobtista 07/12/2026 The advance is rounded to the nearest pixel, as GDI reports it, so text is as wide as on Windows.
	int advance_width = static_cast<int>((glyph->advance.x + 32) >> 6);
	int char_width = std::max(1, std::max(x_origin + left_pad + advance_width, glyph_right) + PixelOverlap);

	Update_Current_Buffer(char_width);
	uint8 *char_buffer = BufferList[BufferList.Count() - 1].Buffer + CurrPixelOffset;
	::memset(char_buffer, 0, static_cast<size_t>(char_width) * static_cast<size_t>(CharHeight) * sizeof(*char_buffer));

	for (unsigned int row = 0; row < bitmap.rows; ++row) {
		int dest_y = CharAscent - glyph->bitmap_top + static_cast<int>(row);
		if (dest_y < 0 || dest_y >= CharHeight) {
			continue;
		}

		const unsigned char *source_row = bitmap.pitch >= 0
			? bitmap.buffer + static_cast<int>(row) * bitmap.pitch
			: bitmap.buffer + (static_cast<int>(bitmap.rows) - 1 - static_cast<int>(row)) * -bitmap.pitch;
		for (unsigned int col = 0; col < bitmap.width; ++col) {
			int dest_x = glyph_x + static_cast<int>(col);
			if (dest_x < 0 || dest_x >= char_width) {
				continue;
			}

			uint8 pixel_value = 0;
			if (bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
				pixel_value = source_row[col];
				if (bitmap.num_grays > 1 && bitmap.num_grays != 256) {
					pixel_value = static_cast<uint8>(
						(static_cast<unsigned int>(pixel_value) * 255U) / (bitmap.num_grays - 1));
				}
			} else if (bitmap.pixel_mode == FT_PIXEL_MODE_MONO) {
				pixel_value = (source_row[col >> 3] & (0x80U >> (col & 7))) != 0 ? 0xFF : 0;
			} else {
				continue;
			}

			// Match the CoreText and GDI paths: one byte of coverage per pixel.
			char_buffer[dest_y * char_width + dest_x] = pixel_value;
		}
	}

	FontCharsClassCharDataStruct *char_data = W3DNEW FontCharsClassCharDataStruct;
	char_data->Value = ch;
	char_data->Width = static_cast<short>(char_width);
	char_data->Advance = static_cast<short>(x_origin + advance_width + PixelOverlap);
#if defined(GENONLINE)
	char_data->LeftOffset = 0;
#endif
	char_data->Buffer = char_buffer;
	if (ch < 256) {
		ASCIICharArray[ch] = char_data;
	} else {
		Grow_Unicode_Array(ch);
		UnicodeCharArray[ch - FirstUnicodeChar] = char_data;
	}

	CurrPixelOffset += char_width * CharHeight;
	return char_data;
#else
	const int width = GlyphBitmapWidth;
	const int height = GlyphBitmapHeight;

	//
	//	Draw the character into the memory DC
	//
	RECT rect = { 0, 0, width, height };
#if defined(GENONLINE)

	// GenOnline @bugfix arcticdolphin 08/11/2026 Draw a glyph with a negative A width that far in so its left overhang is kept, its advance is unchanged.
	int left_offset = 0;
	ABC abc_width = { 0 };
	if (::GetCharABCWidthsW( MemDC, ch, ch, &abc_width ) && abc_width.abcA < 0) {
		left_offset = std::min ((int)-abc_width.abcA, PixelOverlap);
	}

#endif
	int xOrigin = 0;
#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 08/11/2026 The GO UI font needs no retail W shift, the left overhang above covers it.
	if (ch == 'W' && !IsUIFont) {
#else
	if (ch == 'W') {
#endif
		xOrigin = 1;
	}
#if defined(GENONLINE)
	::ExtTextOutW( MemDC, left_offset + xOrigin, 0, ETO_OPAQUE, &rect, &ch, 1, nullptr);
#else
	::ExtTextOutW( MemDC, xOrigin, 0, ETO_OPAQUE, &rect, &ch, 1, nullptr);
#endif

	//
	//	Get the size of the character we just drew
	//
	SIZE char_size = { 0 };
	::GetTextExtentPoint32W( MemDC, &ch, 1, &char_size );
#if defined(GENONLINE)
	char_size.cx += PixelOverlap + xOrigin + left_offset;
#else
	char_size.cx += PixelOverlap + xOrigin;
#endif

	//
	//	TheSuperHackers @fix ExtTextOutW clipped the glyph to the scratch bitmap, so the copy
	//	below must not read beyond it either, whatever extent GDI reports. A malformed font can
	//	report nothing at all, which leaves a character of zero width that everything skips.
	//
	char_size.cx = std::min (width, std::max (0, (int)char_size.cx));
	char_size.cy = std::min (height, std::max (0, (int)char_size.cy));

	//
	//	Get a pointer to the surface that this character should use
	//
	Update_Current_Buffer( char_size.cx );
	uint8* glyph_buffer_p = BufferList[BufferList.Count () - 1].Buffer + CurrPixelOffset;
	uint8* curr_buffer_p = glyph_buffer_p;

	//
	//	Copy the BMP contents to the buffer
	//
	int stride = (((width * 3) + 3) & ~3);
	for (int row = 0; row < char_size.cy; row ++) {

		//
		//	Compute the indices into the BMP and surface
		//
		int index = (row * stride);

		//
		//	Loop over each column
		//
		for (int col = 0; col < char_size.cx; col ++) {

			//
			//	Get the pixel color at this location
			//
			uint8 pixel_value = GDIBitmapBits[index];
			index += 3;
#ifdef TEST_PLACEMENT
 			if (row==CharHeight-1&&col==0) {
 				pixel_value = 0xff;
 			}
 			if (row==CharHeight-2&&col==1) {
 				pixel_value = 0xff;
 			}
 			if (row==0&&col==0) {
 				pixel_value = 0xff;
 			}
 			if (row==1&&col==1) {
 				pixel_value = 0xff;
 			}
 			if (row==CharHeight-1&&col==char_size.cx-1-PixelOverlap) {
 				pixel_value = 0xff;
 			}
 			if (row==CharHeight-2&&col==char_size.cx-2-PixelOverlap) {
 				pixel_value = 0xff;
 			}
 			if (row==0&&col==char_size.cx-1-PixelOverlap) {
 				pixel_value = 0xff;
 			}
 			if (row==1&&col==char_size.cx-2-PixelOverlap) {
 				pixel_value = 0xff;
 			}
 			if (pixel_value == 0x00) {
 				pixel_value = 0x40;
 			}
#endif

			//
			//	Store the raw intensity.
			//	TheSuperHackers @tweak The glyph is cached as one byte of GDI coverage per pixel.
			//	Blit_Char rebuilds the A4R4G4B4 texel from it, which is exact because the stored
			//	color only ever depends on whether the coverage is zero.
			//
			*curr_buffer_p++ = pixel_value;
		}
	}

	//
	//	TheSuperHackers @fix Blit_Char always reads CharHeight rows, so any row GDI did not
	//	report must not be left at whatever the freshly allocated block happened to contain.
	//
	if (char_size.cy < CharHeight) {
		::memset (curr_buffer_p, 0, (CharHeight - char_size.cy) * char_size.cx);
	}

	//
	//	Save information about this character in our list
	//
	FontCharsClassCharDataStruct *char_data	= W3DNEW FontCharsClassCharDataStruct;
	char_data->Value				= ch;
	char_data->Width				= char_size.cx;
#if defined(GENONLINE)
	char_data->LeftOffset		= (short)std::min (left_offset, (int)char_size.cx);
#endif
	char_data->Advance			= char_size.cx;
	char_data->Buffer				= glyph_buffer_p;

	//
	//	Insert this character into our array
	//
	if ( ch < 256 ) {
		ASCIICharArray[ch] = char_data;
	} else {
		UnicodeCharArray[ch - FirstUnicodeChar] = char_data;
	}

	//
	//	Advance the character position. This matches both what Update_Current_Buffer reserved and
	//	what Blit_Char reads back; char_size.cx already includes PixelOverlap.
	//
	CurrPixelOffset += (char_size.cx * CharHeight);

	//
	//	Return the index of the entry we just added
	//
	return char_data;
#endif // _WIN32
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Update_Current_Buffer
//
////////////////////////////////////////////////////////////////////////////////////
void
FontCharsClass::Update_Current_Buffer (int char_width)
{
	const int char_len = char_width * CharHeight;

	//
	//	Check to see if we need to allocate a new buffer
	//
	bool needs_new_buffer = (BufferList.Count () == 0);
	if (needs_new_buffer == false) {

		//
		//	Would we extend past this buffer?
		//
		if ( (CurrPixelOffset + char_len) > BufferList[BufferList.Count () - 1].Length ) {
			needs_new_buffer = true;
		}
	}

	//
	//	Do we need to create a new surface?
	//
	if (needs_new_buffer)
	{
		//
		//	TheSuperHackers @fix Ceil the block size to the char size to make it fit.
		//	TheSuperHackers @tweak Ramp the first blocks up to the full size, because a font whose
		//	working set is a handful of glyphs would otherwise pay for a whole block of them.
		//	Halving rather than one small first block is what keeps such a font from being pushed
		//	into a full sized second block.
		//
		const int shift = 2 - std::min( BufferList.Count(), 2 );
		// GenOnline @bugfix bobtista 29/10/2026 The CoreText and FreeType font paths do not size the
		// glyph cell from GDI metrics, so fall back to the minimum block and never allocate less than this glyph.
		const int blockBytes = GlyphBlockBytes > 0 ? GlyphBlockBytes : (int)GLYPH_BLOCK_MIN_BYTES;
		const int length = std::max( std::max( blockBytes >> shift, GlyphCellBytes ), char_len );
		WWASSERT( char_len <= length );

		BufferList.Add( FontCharsBuffer( length, W3DNEWARRAY uint8[length] ) );
		CurrPixelOffset = 0;
	}
}


#if defined(GENONLINE)
// GenOnline @feature arcticdolphin 08/11/2026 Retail UI faces and the GO UI faces they resolve to, GlobalLanguage.cpp registers the same faces.
struct UIFontSubstituteStruct
{
	const char *	RetailFace;
	const char *	Face;
	int				Weight;
};

static const UIFontSubstituteStruct UIFontSubstitutes[] =
{
	{ "Arial", "IBM Plex Sans", FW_NORMAL },
	{ "Times New Roman", "IBM Plex Sans", FW_NORMAL },
	// Retail draws Generals as Arial squeezed to nine tenths, whose stems and width the regular face matches.
	{ "Generals", "IBM Plex Sans", FW_NORMAL },
};

static const char * const UIFontBoldFace = "IBM Plex Sans";
static bool UIFontSubstitution = false;
static bool UIFontMismatchReported = false;

void
FontCharsClass::Set_UI_Font_Substitution (bool enable)
{
	UIFontSubstitution = enable;
}

static const UIFontSubstituteStruct *
Find_UI_Font_Substitute (const char *font_name)
{
	if (!UIFontSubstitution) {
		return nullptr;
	}

	for (int index = 0; index < (int)ARRAY_SIZE (UIFontSubstitutes); ++index) {
		if (stricmp (font_name, UIFontSubstitutes[index].RetailFace) == 0) {
			return &UIFontSubstitutes[index];
		}
	}

	return nullptr;
}

#if !defined(_WIN32)
bool
FontCharsClass::Register_UI_Font_Data (const char *face, int weight, const void *data, int size)
{
	if (UIFontDataCount >= (int)ARRAY_SIZE (UIFontData) || face == nullptr || data == nullptr || size <= 0) {
		return false;
	}

	UIFontDataStruct &entry = UIFontData[UIFontDataCount];
	entry.Face = face;
	entry.Weight = weight;
	const unsigned char *bytes = static_cast<const unsigned char *>(data);
	entry.Data.assign (bytes, bytes + size);
#if defined(__APPLE__)
	CFDataRef font_data = CFDataCreate (kCFAllocatorDefault, entry.Data.data (), (CFIndex)entry.Data.size ());
	entry.Descriptor = font_data != nullptr ? CTFontManagerCreateFontDescriptorFromData (font_data) : nullptr;
	if (font_data != nullptr) {
		CFRelease (font_data);
	}
	if (entry.Descriptor == nullptr) {
		entry.Data.clear ();
		return false;
	}
#endif
	++UIFontDataCount;
	return true;
}

// The registered file a retail face resolves to, the same face and weight the GDI path asks for, or -1.
static int
Find_UI_Font_Data (const char *font_name, bool is_bold)
{
	const UIFontSubstituteStruct *ui_font = Find_UI_Font_Substitute (font_name);
	if (ui_font == nullptr) {
		return -1;
	}

	const char *face = is_bold ? UIFontBoldFace : ui_font->Face;
	const int weight = is_bold ? FW_BOLD : ui_font->Weight;
	for (int index = 0; index < UIFontDataCount; ++index) {
		if (stricmp (UIFontData[index].Face.c_str (), face) == 0 && UIFontData[index].Weight == weight) {
			return index;
		}
	}

	return -1;
}
#endif


#endif
////////////////////////////////////////////////////////////////////////////////////
//
//	Create_GDI_Font
//
////////////////////////////////////////////////////////////////////////////////////
bool
FontCharsClass::Create_GDI_Font (const char *font_name)
{
#if defined(__APPLE__)
	bool doingGenerals = font_name != nullptr && strcmp(font_name, "Generals") == 0;
	int font_height = Apple_Font_Pixel_Size(PointSize);

	PixelOverlap = font_height / 8;
	if (PixelOverlap < 0) PixelOverlap = 0;
	if (PixelOverlap > 4) PixelOverlap = 4;

#if defined(GENONLINE)
	UIFontDataIndex = Find_UI_Font_Data(font_name, IsBold);
	IsUIFont = UIFontDataIndex >= 0;
	CTFontRef font = Create_Apple_Chars_Font(font_name, PointSize, IsBold, UIFontDataIndex);
#else
	CTFontRef font = Create_Apple_Font(font_name, PointSize, IsBold);
#endif
	if (font == nullptr) {
		return false;
	}

	CharAscent = std::max(1, static_cast<int>(std::ceil(CTFontGetAscent(font))));
	int descent = std::max(1, static_cast<int>(std::ceil(CTFontGetDescent(font))));
	int leading = std::max(0, static_cast<int>(std::ceil(CTFontGetLeading(font))));
	CharHeight = std::max(1, CharAscent + descent + leading);
	CharOverhang = doingGenerals ? 0 : 0;
#if defined(GENONLINE)
	// GenOnline @bugfix bobtista 13/12/2026 The internal leading of Windows, the cell above and below the em square, places the boxed chat tags on the capitals.
	CharInternalLeading = std::max(0, CharAscent + descent - font_height);
#endif

	CFRelease(font);
	return true;
#elif !defined(_WIN32)
	// GenOnline @fix bobtista 24/07/2026 Adapted from
	// fbraz3/GeneralsX's FreeType and Fontconfig font backend.
	if (FT_Init_FreeType(&FTLibrary) != 0) {
		return false;
	}

	bool doingGenerals = font_name != nullptr && strcmp(font_name, "Generals") == 0;
	const char *resolved_name = doingGenerals ? "Arial" : font_name;
	if (resolved_name == nullptr || resolved_name[0] == '\0') {
		resolved_name = "Arial";
	}

#if defined(GENONLINE)
	UIFontDataIndex = Find_UI_Font_Data(font_name, IsBold);
	if (UIFontDataIndex >= 0) {
		const std::vector<unsigned char> &ui_font_data = UIFontData[UIFontDataIndex].Data;
		if (FT_New_Memory_Face(FTLibrary, ui_font_data.data(), static_cast<FT_Long>(ui_font_data.size()), 0, &FTFace) != 0) {
			FTFace = nullptr;
			UIFontDataIndex = -1;
		}
	}
	IsUIFont = UIFontDataIndex >= 0;
	if (!IsUIFont) {
#endif
#if defined(GENONLINE) && defined(__EMSCRIPTEN__)
	// GenOnline @fix bobtista 17/12/2026 A browser has no system fonts, so only the embedded UI fonts load.
	const unsigned char *font_path = nullptr;
	int face_index = 0;
	bool found_font = false;
#else
	FcConfig *config = FcInitLoadConfigAndFonts();
	FcPattern *pattern = config != nullptr
		? FcNameParse(reinterpret_cast<const FcChar8 *>(resolved_name))
		: nullptr;
	FcPattern *match = nullptr;
	FcResult match_result = FcResultNoMatch;
	if (pattern != nullptr) {
		if (IsBold) {
			FcPatternAddInteger(pattern, FC_WEIGHT, FC_WEIGHT_BOLD);
		}
		FcPatternAddBool(pattern, FC_SCALABLE, FcTrue);
		FcConfigSubstitute(config, pattern, FcMatchPattern);
		FcDefaultSubstitute(pattern);
		match = FcFontMatch(config, pattern, &match_result);
	}

	FcChar8 *font_path = nullptr;
	int face_index = 0;
	bool found_font = match != nullptr
		&& match_result == FcResultMatch
		&& FcPatternGetString(match, FC_FILE, 0, &font_path) == FcResultMatch;
	if (found_font) {
		FcPatternGetInteger(match, FC_INDEX, 0, &face_index);
	}
#endif

	FT_Error face_error = found_font
		? FT_New_Face(FTLibrary, reinterpret_cast<const char *>(font_path), face_index, &FTFace)
		: FT_Err_Cannot_Open_Resource;

#if !defined(__EMSCRIPTEN__)
	if (match != nullptr) {
		FcPatternDestroy(match);
	}
	if (pattern != nullptr) {
		FcPatternDestroy(pattern);
	}
	if (config != nullptr) {
		FcConfigDestroy(config);
	}
#endif
	if (face_error != 0) {
		FT_Done_FreeType(FTLibrary);
		FTLibrary = nullptr;
		return false;
	}
#if defined(GENONLINE)
	}
#endif

	int font_height = std::max(1, static_cast<int>(FT_MulDiv(PointSize, 96, 72)));
	if (FT_Set_Pixel_Sizes(FTFace, 0, static_cast<FT_UInt>(font_height)) != 0) {
		FT_Done_Face(FTFace);
		FT_Done_FreeType(FTLibrary);
		FTFace = nullptr;
		FTLibrary = nullptr;
		return false;
	}

	PixelOverlap = font_height / 8;
	if (PixelOverlap < 0) PixelOverlap = 0;
	if (PixelOverlap > 4) PixelOverlap = 4;

	CharAscent = std::max(1, static_cast<int>((FTFace->size->metrics.ascender + 63) >> 6));
	int descent = std::max(0, static_cast<int>((-FTFace->size->metrics.descender + 63) >> 6));
	int metrics_height = std::max(1, static_cast<int>((FTFace->size->metrics.height + 63) >> 6));
	CharHeight = std::max(CharAscent + descent, metrics_height);
	CharOverhang = doingGenerals ? 0 : 0;
#if defined(GENONLINE)
	// GenOnline @bugfix bobtista 13/12/2026 The internal leading of Windows, the cell above and below the em square, places the boxed chat tags on the capitals.
	CharInternalLeading = std::max(0, CharAscent + descent - font_height);
#endif
	return true;
#else
	HDC screen_dc = ::GetDC ((HWND)WW3D::Get_Window());

#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 08/11/2026 Retail UI faces draw with the GO UI font, bold with its Bold face, and skip the narrow Generals width.
	const UIFontSubstituteStruct *ui_font = Find_UI_Font_Substitute (font_name);
	if (ui_font != nullptr) {
		font_name = IsBold ? UIFontBoldFace : ui_font->Face;
	}
	IsUIFont = (ui_font != nullptr);

#endif
	const char *fontToUseForGenerals = "Arial";
	bool doingGenerals = false;
	if (strcmp(font_name, "Generals")==0) {
		font_name = fontToUseForGenerals;
		doingGenerals = true;
	}

	//
	//	Calculate the height of the font in logical units
	//
	const int dotsPerInch = 96; // always use 96.	jba.
	int font_height = -MulDiv (PointSize, dotsPerInch, 72);

	int fontWidth = 0; // use font default.
	if (doingGenerals) {
		//fontWidth = -font_height*0.35f; //2 pixels tighter.
		fontWidth = -font_height*0.40f; // one pixel tighter
	}
	PixelOverlap = (-font_height)/8;

	// Sanity check in case of perversion. :)
	if (PixelOverlap<0) PixelOverlap = 0;
	if (PixelOverlap>4) PixelOverlap = 4;
	//
	//	Create the Windows font
	//
	DWORD bold		= IsBold ? FW_BOLD : FW_NORMAL;
#if defined(GENONLINE)
	if (ui_font != nullptr && !IsBold) {
		bold = ui_font->Weight;
	}
#endif
	DWORD italic	= 0;
	GDIFont			= ::CreateFont (font_height, fontWidth, 0, 0, bold, italic,
								FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
								CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
								VARIABLE_PITCH, font_name);

	//
	//	Create a device context we can select the font and bitmap into
	//
	MemDC = ::CreateCompatibleDC (screen_dc);

	//
	//	TheSuperHackers @fix Select the font and read its metrics before creating the scratch
	//	bitmap below, because that bitmap is sized from them. The point size alone cannot give a
	//	safe size: a font is free to report a tmHeight or a tmMaxCharWidth larger than any guess
	//	made from it, and Store_GDI_Char copies as many rows and columns as GDI reports.
	//
	OldGDIFont = (HFONT)::SelectObject (MemDC, GDIFont);

#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 08/11/2026 GDI silently substitutes a missing face, so report once when the GO UI face was not selected.
	if (ui_font != nullptr && !UIFontMismatchReported) {
		char selected_face[LF_FACESIZE] = { 0 };
		::GetTextFaceA (MemDC, LF_FACESIZE, selected_face);
		if (stricmp (selected_face, font_name) != 0) {
			WWDEBUG_WARNING (("FontCharsClass: GDI selected '%s' instead of the GO UI face '%s'", selected_face, font_name));
			UIFontMismatchReported = true;
		}
	}

#endif
	//
	//	Lookup the pixel height of the font
	//
	TEXTMETRIC text_metric = { 0 };
	::GetTextMetrics (MemDC, &text_metric);
	CharHeight = text_metric.tmHeight;
	CharAscent = text_metric.tmAscent;
#if defined(GENONLINE)
	CharInternalLeading = text_metric.tmInternalLeading;
#endif
	CharOverhang = text_metric.tmOverhang;
	if (doingGenerals) {
		CharOverhang = 0;
	}

	//
	//	The scratch bitmap must hold the widest glyph, the overlap column that Store_GDI_Char
	//	appends to it and the one pixel it shifts 'W' by.
	//
	GlyphBitmapWidth = (int)text_metric.tmMaxCharWidth + std::max (0, (int)text_metric.tmOverhang) + PixelOverlap + 1;
#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 08/11/2026 Room for the left overhang Store_GDI_Char keeps, at most PixelOverlap.
	GlyphBitmapWidth += PixelOverlap;
#endif

	// Sanity check. A font reporting absurd metrics renders clipped
	// rather than allocating an absurd bitmap and absurd glyph buffers.
	const int max_glyph_extent = PointSize * 4 + 8;
	// The width is never smaller than the PointSize*2 of the retail font bitmap, because tmMaxCharWidth
	// only covers the font's own glyphs. GDI substitutes glyphs from other fonts for characters the
	// font lacks, and those can be wider than anything a narrow font such as Batang reports.
	const int min_glypth_width = PointSize * 2;

	GlyphBitmapWidth = clamp (min_glypth_width, GlyphBitmapWidth, max_glyph_extent);
	GlyphBitmapHeight = CharHeight = clamp (1, CharHeight, max_glyph_extent);

	//
	//	TheSuperHackers @tweak Size the glyph cache blocks from the widest glyph this font can produce,
	//	so that a block always holds a whole number of glyphs and the space abandoned when one does not
	//	fit is at most one glyph. A block always fits at least one glyph, however large the font is.
	//
	GlyphCellBytes = GlyphBitmapWidth * GlyphBitmapHeight;
	GlyphBlockBytes = GlyphCellBytes * GLYPH_BLOCK_TARGET_CELLS;
	GlyphBlockBytes = clamp ((int)GLYPH_BLOCK_MIN_BYTES, GlyphBlockBytes, (int)GLYPH_BLOCK_MAX_BYTES);
	GlyphBlockBytes = std::max (GlyphCellBytes, GlyphBlockBytes);

	//
	// Set-up the fields of the BITMAPINFOHEADER
	//	Note: Top-down DIBs use negative height in Win32.
	//
	BITMAPINFOHEADER bitmap_info = { 0 };
	bitmap_info.biSize				= sizeof (BITMAPINFOHEADER);
	bitmap_info.biWidth				= GlyphBitmapWidth;
	bitmap_info.biHeight			= -GlyphBitmapHeight;
	bitmap_info.biPlanes				= 1;
	bitmap_info.biBitCount			= 24;
	bitmap_info.biCompression		= BI_RGB;
	bitmap_info.biSizeImage			= (((GlyphBitmapWidth * 3) + 3) & ~3) * GlyphBitmapHeight;
	bitmap_info.biXPelsPerMeter	= 0;
	bitmap_info.biYPelsPerMeter	= 0;
	bitmap_info.biClrUsed			= 0;
	bitmap_info.biClrImportant		= 0;

	//
	// Create a bitmap that we can access the bits directly of
	//
	GDIBitmap	= ::CreateDIBSection (	screen_dc,
													(const BITMAPINFO *)&bitmap_info,
													DIB_RGB_COLORS,
													(void **)&GDIBitmapBits,
													nullptr,
													0L);

	//
	// Release our temporary screen DC
	//
	::ReleaseDC ((HWND)WW3D::Get_Window(), screen_dc);

	//
	//	Now select the BMP into the DC
	//
	OldGDIBitmap	= (HBITMAP)::SelectObject (MemDC, GDIBitmap);
	::SetBkColor (MemDC, RGB (0, 0, 0));
	::SetTextColor (MemDC, RGB (255, 255, 255));

	return GDIFont != nullptr && GDIBitmap != nullptr;
#endif
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Free_GDI_Font
//
////////////////////////////////////////////////////////////////////////////////////
void
FontCharsClass::Free_GDI_Font ()
{
#if !defined(_WIN32) && !defined(__APPLE__)
	if (FTFace != nullptr) {
		FT_Done_Face(FTFace);
		FTFace = nullptr;
	}
	if (FTLibrary != nullptr) {
		FT_Done_FreeType(FTLibrary);
		FTLibrary = nullptr;
	}
#else
	//
	//	Select the old font back into the DC and delete
	// our font object
	//
	if ( GDIFont != nullptr ) {
		::SelectObject( MemDC, OldGDIFont );
		::DeleteObject( GDIFont );
		GDIFont = nullptr;
	}

	//
	//	Select the old bitmap back into the DC and delete
	// our bitmap object
	//
	if ( GDIBitmap != nullptr ) {
		::SelectObject( MemDC, OldGDIBitmap );
		::DeleteObject( GDIBitmap );
		GDIBitmap = nullptr;
	}

	//
	//	Delete our memory DC
	//
	if ( MemDC != nullptr ) {
		::DeleteDC( MemDC );
		MemDC = nullptr;
	}
#endif
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Initialize_GDI_Font
//
////////////////////////////////////////////////////////////////////////////////////
bool
FontCharsClass::Initialize_GDI_Font (const char *font_name, int point_size, bool is_bold)
{
	//
	//	Build a unique name from the font name and its size
	//
	Name.Format ("%s%d", font_name, point_size);

	//
	//	Remember these settings
	//
	GDIFontName	= font_name;
	PointSize	= point_size;
	IsBold		= is_bold;

	//
	//	Create the actual font object
	//
	return Create_GDI_Font (font_name);
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Is_Font
//
////////////////////////////////////////////////////////////////////////////////////
bool
FontCharsClass::Is_Font (const char *font_name, int point_size, bool is_bold)
{
	bool retval = false;

	//
	//	Check to see if both the name and height matches...
	//
	if (	(GDIFontName.Compare_No_Case (font_name) == 0) &&
			(point_size == PointSize) &&
			(is_bold == IsBold))
	{
		retval = true;
	}

	return retval;
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Grow_Unicode_Array
//
////////////////////////////////////////////////////////////////////////////////////
void
FontCharsClass::Grow_Unicode_Array (WCHAR ch)
{
	//
	//	Don't do anything if character is in the ASCII range
	//
	if ( ch < 256 ) {
		return ;
	}

	//
	//	Don't do anything if character is in the currently allocated range
	//
	if ( ch >= FirstUnicodeChar && ch <= LastUnicodeChar ) {
		return ;
	}

	uint16 first_index	= std::min( static_cast<uint16>(ch), FirstUnicodeChar );
	uint16 last_index		= std::max( static_cast<uint16>(ch), LastUnicodeChar );
	uint16 count			= (last_index - first_index) + 1;

	//
	//	Allocate enough memory to hold the new cells
	//
	FontCharsClassCharDataStruct **new_array = W3DNEWARRAY FontCharsClassCharDataStruct *[count];
	::memset (new_array, 0, sizeof (FontCharsClassCharDataStruct *) * count);

	//
	//	Copy the contents of the old array into the new array
	//
	if ( UnicodeCharArray != nullptr ) {
		int start_offset	= (FirstUnicodeChar - first_index);
		int old_count		= (LastUnicodeChar - FirstUnicodeChar) + 1;
		::memcpy (&new_array[start_offset], UnicodeCharArray, sizeof (FontCharsClassCharDataStruct *) * old_count);

		//
		//	Delete the old array
		//
		delete [] UnicodeCharArray;
		UnicodeCharArray = nullptr;
	}

	FirstUnicodeChar	= first_index;
	LastUnicodeChar	= last_index;
	UnicodeCharArray	= new_array;
}


////////////////////////////////////////////////////////////////////////////////////
//
//	Free_Character_Arrays
//
////////////////////////////////////////////////////////////////////////////////////
void
FontCharsClass::Free_Character_Arrays ()
{
	if ( UnicodeCharArray != nullptr ) {

		int count = (LastUnicodeChar - FirstUnicodeChar) + 1;

		//
		//	Delete each member of the unicode array
		//
		for (int index = 0; index < count; index ++) {
			delete UnicodeCharArray[index];
			UnicodeCharArray[index] = nullptr;
		}

		//
		//	Delete the array itself
		//
		delete [] UnicodeCharArray;
		UnicodeCharArray = nullptr;
	}

	//
	//	Delete each member of the ascii character array
	//
	for (int index = 0; index < 256; index ++) {
		delete ASCIICharArray[index];
		ASCIICharArray[index] = nullptr;
	}
}
