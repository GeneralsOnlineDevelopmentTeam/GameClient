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

// TheSuperHackers @refactor bobtista 08/10/2026 DX8 definition of the Renderer
// methods. Init and Shutdown own the DX8Wrapper lifecycle. The rendering methods
// are one-line trampolines to the existing DX8Wrapper static API.

#include "WW3D2/Renderer.h"
#include <Utility/algorithm_adapter.h>
#include "WW3D2/RenderBackend.h"

#include "WW3D2/dx8wrapper.h"
#include "WW3D2/formconv.h"
#include "WWMath/vector3.h"
#include "WW3D2/lightenvironment.h"
#include "WWDebug/wwdebug.h"
#include "Lib/BaseType.h"
#include "dx8fvf.h"
#include "texture.h"
#include "missingtexture.h"
#include "dx8texman.h"
#include "textureloader.h"
#include "WWLib/thread.h"
#include "WWMath/matrix4.h"
#include "WWMath/matrix3d.h"
#include "WW3D2/light.h"
#include "surfaceclass.h"
#include "WWMath/vector2i.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <d3dx8math.h>
#include <d3dx8tex.h>
#if defined(GENONLINE)
#include "GenOnlineD3D8To9.h"
#endif

void Convert_Pixel(Vector3 &rgb, const SurfaceClass::SurfaceDescription &sd, const unsigned char * pixel);

static unsigned To_D3D_Texcoord_Index(RenderTexcoordSource source)
{
    switch (source)
    {
    case RenderTexcoordSource_MeshUV:
        return D3DTSS_TCI_PASSTHRU;
    case RenderTexcoordSource_CameraSpaceNormal:
        return D3DTSS_TCI_CAMERASPACENORMAL;
    case RenderTexcoordSource_CameraSpacePosition:
        return D3DTSS_TCI_CAMERASPACEPOSITION;
    case RenderTexcoordSource_CameraSpaceReflection:
        return D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR;
    }
    WWASSERT(0);
    return D3DTSS_TCI_PASSTHRU;
}

static unsigned To_D3D_Texture_Transform_Flags(unsigned coord_count)
{
    switch (coord_count)
    {
    case 0:
        return D3DTTFF_DISABLE;
    case 1:
        return D3DTTFF_COUNT1;
    case 2:
        return D3DTTFF_COUNT2;
    case 3:
        return D3DTTFF_COUNT3;
    case 4:
        return D3DTTFF_COUNT4;
    }
    WWASSERT(0);
    return D3DTTFF_DISABLE;
}

static D3DCMPFUNC To_D3D_Compare(RenderCompare compare)
{
    switch (compare)
    {
    case RenderCompare_Never:
        return D3DCMP_NEVER;
    case RenderCompare_Less:
        return D3DCMP_LESS;
    case RenderCompare_Equal:
        return D3DCMP_EQUAL;
    case RenderCompare_LessEqual:
        return D3DCMP_LESSEQUAL;
    case RenderCompare_Greater:
        return D3DCMP_GREATER;
    case RenderCompare_NotEqual:
        return D3DCMP_NOTEQUAL;
    case RenderCompare_GreaterEqual:
        return D3DCMP_GREATEREQUAL;
    case RenderCompare_Always:
        return D3DCMP_ALWAYS;
    }
    WWASSERT(0);
    return D3DCMP_LESSEQUAL;
}

static D3DSTENCILOP To_D3D_Stencil_Op(RenderStencilOp op)
{
    switch (op)
    {
    case RenderStencilOp_Keep:
        return D3DSTENCILOP_KEEP;
    case RenderStencilOp_Zero:
        return D3DSTENCILOP_ZERO;
    case RenderStencilOp_Replace:
        return D3DSTENCILOP_REPLACE;
    case RenderStencilOp_IncrementSaturate:
        return D3DSTENCILOP_INCRSAT;
    case RenderStencilOp_DecrementSaturate:
        return D3DSTENCILOP_DECRSAT;
    case RenderStencilOp_Invert:
        return D3DSTENCILOP_INVERT;
    case RenderStencilOp_Increment:
        return D3DSTENCILOP_INCR;
    case RenderStencilOp_Decrement:
        return D3DSTENCILOP_DECR;
    }
    WWASSERT(0);
    return D3DSTENCILOP_KEEP;
}

static D3DTRANSFORMSTATETYPE To_D3D_Transform(RenderTransform transform)
{
    switch (transform)
    {
    case RenderTransform_World:
        return D3DTS_WORLD;
    case RenderTransform_View:
        return D3DTS_VIEW;
    case RenderTransform_Projection:
        return D3DTS_PROJECTION;
    }
    WWASSERT(0);
    return D3DTS_WORLD;
}

static D3DFILLMODE To_D3D_Fill_Mode(RenderFillMode mode)
{
    switch (mode)
    {
    case RenderFillMode_Point:
        return D3DFILL_POINT;
    case RenderFillMode_Wireframe:
        return D3DFILL_WIREFRAME;
    case RenderFillMode_Solid:
        return D3DFILL_SOLID;
    }
    WWASSERT(0);
    return D3DFILL_SOLID;
}

static unsigned int To_D3D_Color_Write_Mask(RenderColorWriteMask mask)
{
    WWASSERT((mask & ~(RenderColorWrite_RGB | RenderColorWrite_Alpha)) == 0);
    unsigned int d3dMask = 0;
    if (mask & RenderColorWrite_Red)
    {
        d3dMask |= D3DCOLORWRITEENABLE_RED;
    }
    if (mask & RenderColorWrite_Green)
    {
        d3dMask |= D3DCOLORWRITEENABLE_GREEN;
    }
    if (mask & RenderColorWrite_Blue)
    {
        d3dMask |= D3DCOLORWRITEENABLE_BLUE;
    }
    if (mask & RenderColorWrite_Alpha)
    {
        d3dMask |= D3DCOLORWRITEENABLE_ALPHA;
    }
    return d3dMask;
}

static D3DBLEND To_D3D_Blend(RenderBlend blend)
{
    switch (blend)
    {
    case RenderBlend_Zero:
        return D3DBLEND_ZERO;
    case RenderBlend_One:
        return D3DBLEND_ONE;
    case RenderBlend_SrcColor:
        return D3DBLEND_SRCCOLOR;
    case RenderBlend_InvSrcColor:
        return D3DBLEND_INVSRCCOLOR;
    case RenderBlend_SrcAlpha:
        return D3DBLEND_SRCALPHA;
    case RenderBlend_InvSrcAlpha:
        return D3DBLEND_INVSRCALPHA;
    case RenderBlend_DestAlpha:
        return D3DBLEND_DESTALPHA;
    case RenderBlend_InvDestAlpha:
        return D3DBLEND_INVDESTALPHA;
    case RenderBlend_DestColor:
        return D3DBLEND_DESTCOLOR;
    case RenderBlend_InvDestColor:
        return D3DBLEND_INVDESTCOLOR;
    case RenderBlend_SrcAlphaSat:
        return D3DBLEND_SRCALPHASAT;
    }
    WWASSERT(0);
    return D3DBLEND_ONE;
}

static D3DBLENDOP To_D3D_Blend_Op(RenderBlendOp op)
{
    switch (op)
    {
    case RenderBlendOp_Add:
        return D3DBLENDOP_ADD;
    case RenderBlendOp_Subtract:
        return D3DBLENDOP_SUBTRACT;
    case RenderBlendOp_RevSubtract:
        return D3DBLENDOP_REVSUBTRACT;
    case RenderBlendOp_Min:
        return D3DBLENDOP_MIN;
    case RenderBlendOp_Max:
        return D3DBLENDOP_MAX;
    }
    WWASSERT(0);
    return D3DBLENDOP_ADD;
}

static D3DSHADEMODE To_D3D_Shade_Mode(RenderShade mode)
{
    switch (mode)
    {
    case RenderShade_Flat:
        return D3DSHADE_FLAT;
    case RenderShade_Gouraud:
        return D3DSHADE_GOURAUD;
    case RenderShade_Phong:
        return D3DSHADE_PHONG;
    }
    WWASSERT(0);
    return D3DSHADE_GOURAUD;
}

static D3DMATERIALCOLORSOURCE To_D3D_Material_Color_Source(RenderMaterialColorSource source)
{
    switch (source)
    {
    case RenderMaterialColorSource_Material:
        return D3DMCS_MATERIAL;
    case RenderMaterialColorSource_Color1:
        return D3DMCS_COLOR1;
    case RenderMaterialColorSource_Color2:
        return D3DMCS_COLOR2;
    }
    WWASSERT(0);
    return D3DMCS_MATERIAL;
}

static D3DTEXTUREOP To_D3D_Texture_Op(RenderTextureOp op)
{
    switch (op)
    {
    case RenderTextureOp_Disable:
        return D3DTOP_DISABLE;
    case RenderTextureOp_SelectArg1:
        return D3DTOP_SELECTARG1;
    case RenderTextureOp_SelectArg2:
        return D3DTOP_SELECTARG2;
    case RenderTextureOp_Modulate:
        return D3DTOP_MODULATE;
    case RenderTextureOp_Modulate2X:
        return D3DTOP_MODULATE2X;
    case RenderTextureOp_Add:
        return D3DTOP_ADD;
    case RenderTextureOp_AddSigned:
        return D3DTOP_ADDSIGNED;
    case RenderTextureOp_AddSigned2X:
        return D3DTOP_ADDSIGNED2X;
    case RenderTextureOp_Subtract:
        return D3DTOP_SUBTRACT;
    case RenderTextureOp_AddSmooth:
        return D3DTOP_ADDSMOOTH;
    case RenderTextureOp_BlendTextureAlpha:
        return D3DTOP_BLENDTEXTUREALPHA;
    case RenderTextureOp_BlendCurrentAlpha:
        return D3DTOP_BLENDCURRENTALPHA;
    case RenderTextureOp_ModulateAlphaAddColor:
        return D3DTOP_MODULATEALPHA_ADDCOLOR;
    case RenderTextureOp_BumpEnvMap:
        return D3DTOP_BUMPENVMAP;
    case RenderTextureOp_BumpEnvMapLuminance:
        return D3DTOP_BUMPENVMAPLUMINANCE;
    case RenderTextureOp_DotProduct3:
        return D3DTOP_DOTPRODUCT3;
    case RenderTextureOp_MultiplyAdd:
        return D3DTOP_MULTIPLYADD;
    }
    WWASSERT(0);
    return D3DTOP_DISABLE;
}

static unsigned int To_D3D_Texture_Arg(RenderTextureArg arg)
{
    const unsigned int modifiers = RenderTextureArg_Complement | RenderTextureArg_AlphaReplicate;
    WWASSERT((arg & ~(modifiers | RenderTextureArg_TextureFactor)) == 0);
    unsigned int d3dArg = D3DTA_DIFFUSE;
    switch (arg & ~modifiers)
    {
    case RenderTextureArg_Diffuse:
        d3dArg = D3DTA_DIFFUSE;
        break;
    case RenderTextureArg_Current:
        d3dArg = D3DTA_CURRENT;
        break;
    case RenderTextureArg_Texture:
        d3dArg = D3DTA_TEXTURE;
        break;
    case RenderTextureArg_TextureFactor:
        d3dArg = D3DTA_TFACTOR;
        break;
    default:
        WWASSERT(0);
        break;
    }
    if (arg & RenderTextureArg_Complement)
    {
        d3dArg |= D3DTA_COMPLEMENT;
    }
    if (arg & RenderTextureArg_AlphaReplicate)
    {
        d3dArg |= D3DTA_ALPHAREPLICATE;
    }
    return d3dArg;
}

static D3DTEXTUREADDRESS To_D3D_Texture_Address(RenderTextureAddress address)
{
    switch (address)
    {
    case RenderTextureAddress_Wrap:
        return D3DTADDRESS_WRAP;
    case RenderTextureAddress_Clamp:
        return D3DTADDRESS_CLAMP;
    case RenderTextureAddress_Border:
        return D3DTADDRESS_BORDER;
    }
    WWASSERT(0);
    return D3DTADDRESS_WRAP;
}

static D3DTEXTUREFILTERTYPE To_D3D_Texture_Filter(RenderTextureFilter filter)
{
    switch (filter)
    {
    case RenderTextureFilter_None:
        return D3DTEXF_NONE;
    case RenderTextureFilter_Point:
        return D3DTEXF_POINT;
    case RenderTextureFilter_Linear:
        return D3DTEXF_LINEAR;
    case RenderTextureFilter_Anisotropic:
        return D3DTEXF_ANISOTROPIC;
    }
    WWASSERT(0);
    return D3DTEXF_LINEAR;
}

namespace
{
struct DX8ViewCaptureState
{
    IDirect3DSurface8 * oldRenderSurface;
    IDirect3DTexture8 * renderTexture;
    IDirect3DSurface8 * newRenderSurface;
    IDirect3DSurface8 * oldDepthSurface;
    bool active;
};

static DX8ViewCaptureState g_tacticalViewCapture = { nullptr, nullptr, nullptr, nullptr, false };

static DWORD FloatAsDword(float value)
{
    DWORD bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static DX8ViewCaptureState * GetViewCaptureState(RenderViewCapture kind)
{
    if (kind != RenderViewCapture_Tactical) {
        return nullptr;
    }
    return &g_tacticalViewCapture;
}

static void ReleaseViewCaptureState(DX8ViewCaptureState & state)
{
    if (state.newRenderSurface != nullptr) {
        state.newRenderSurface->Release();
    }
    if (state.renderTexture != nullptr) {
        state.renderTexture->Release();
    }
    if (state.oldRenderSurface != nullptr) {
        state.oldRenderSurface->Release();
    }
    if (state.oldDepthSurface != nullptr) {
        state.oldDepthSurface->Release();
    }
    state.oldRenderSurface = nullptr;
    state.renderTexture = nullptr;
    state.newRenderSurface = nullptr;
    state.oldDepthSurface = nullptr;
    state.active = false;
}

static DWORD GetScreenQuadFVF(bool use_second_uv)
{
    return D3DFVF_XYZRHW | D3DFVF_DIFFUSE | (use_second_uv ? D3DFVF_TEX2 : D3DFVF_TEX1);
}

}

static bool Initialized = false;
static bool Lite = false;

bool DX8_RENDERER::Init(void * window, bool lite)
{
    WWASSERT(!Initialized);
    if (Initialized)
    {
        return true;
    }

    Init_D3D_To_WW3_Conversion();
    WWDEBUG_SAY(("Init DX8Wrapper"));
    if (!DX8Wrapper::Init(window, lite))
    {
        return false;
    }

    Initialized = true;
    Lite = lite;
    return true;
}

void DX8_RENDERER::Shutdown()
{
    if (Initialized && !Lite)
    {
        DX8Wrapper::Shutdown();
    }
    Initialized = false;
}

bool DX8_RENDERER::Is_Initialized()
{
    return DX8Wrapper::Is_Initted();
}

int DX8_RENDERER::Get_Render_Device_Count()
{
    return DX8Wrapper::Get_Render_Device_Count();
}

int DX8_RENDERER::Get_Render_Device()
{
    return DX8Wrapper::Get_Render_Device();
}

const char * DX8_RENDERER::Get_Render_Device_Name(int device_index)
{
    return DX8Wrapper::Get_Render_Device_Name(device_index);
}

void DX8_RENDERER::Get_Device_Resolution(int & width, int & height, int & bits, bool & windowed)
{
    DX8Wrapper::Get_Device_Resolution(width, height, bits, windowed);
}

void DX8_RENDERER::Get_Render_Target_Resolution(int & width, int & height, int & bits, bool & windowed)
{
    DX8Wrapper::Get_Render_Target_Resolution(width, height, bits, windowed);
}

int DX8_RENDERER::Get_Device_Resolution_Width()
{
    return DX8Wrapper::Get_Device_Resolution_Width();
}

int DX8_RENDERER::Get_Device_Resolution_Height()
{
    return DX8Wrapper::Get_Device_Resolution_Height();
}

bool DX8_RENDERER::Is_Windowed()
{
    return DX8Wrapper::Is_Windowed();
}

int DX8_RENDERER::Get_Texture_Bitdepth()
{
    return DX8Wrapper::Get_Texture_Bitdepth();
}

int DX8_RENDERER::Get_Swap_Interval()
{
    return DX8Wrapper::Get_Swap_Interval();
}

bool DX8_RENDERER::Has_Stencil()
{
    return DX8Wrapper::Has_Stencil();
}

WW3DFormat DX8_RENDERER::Get_Back_Buffer_Format()
{
    return DX8Wrapper::getBackBufferFormat();
}

SurfaceClass * DX8_RENDERER::Get_Back_Buffer(unsigned int num)
{
    return DX8Wrapper::_Get_DX8_Back_Buffer(num);
}

bool DX8_RENDERER::Supports_Texture_Format(WW3DFormat format)
{
    return DX8Wrapper::Get_Current_Caps()->Support_Texture_Format(format);
}

bool DX8_RENDERER::Supports_DXTC()
{
    return DX8Wrapper::Get_Current_Caps()->Support_DXTC();
}

bool DX8_RENDERER::Supports_Cube_And_Volume_Textures()
{
    return true;
}

bool DX8_RENDERER::Supports_Dot3()
{
    return DX8Wrapper::Get_Current_Caps()->Support_Dot3();
}

bool DX8_RENDERER::Supports_Point_Sprites()
{
    return DX8Wrapper::Get_Current_Caps()->Support_PointSprites();
}

bool DX8_RENDERER::Supports_NPatches()
{
    return DX8Wrapper::Get_Current_Caps()->Support_NPatches();
}

bool DX8_RENDERER::Supports_Bump_Envmap()
{
    return DX8Wrapper::Get_Current_Caps()->Support_Bump_Envmap();
}

bool DX8_RENDERER::Supports_Bump_Envmap_Luminance()
{
    return DX8Wrapper::Get_Current_Caps()->Support_Bump_Envmap_Luminance();
}

bool DX8_RENDERER::Supports_ZBias()
{
    return DX8Wrapper::Get_Current_Caps()->Support_ZBias();
}

int DX8_RENDERER::Get_Max_Textures_Per_Pass()
{
    return DX8Wrapper::Get_Current_Caps()->Get_Max_Textures_Per_Pass();
}

void DX8_RENDERER::Set_Gamma(float gamma, float bright, float contrast, bool calibrate, bool uselimit)
{
    DX8Wrapper::Set_Gamma(gamma, bright, contrast, calibrate, uselimit);
}

void DX8_RENDERER::Begin_Scene()
{
    DX8Wrapper::Begin_Scene();
}

void DX8_RENDERER::End_Scene(bool flip_frame)
{
    DX8Wrapper::End_Scene(flip_frame);
}

void DX8_RENDERER::Flip_To_Primary()
{
    DX8Wrapper::Flip_To_Primary();
}

void DX8_RENDERER::Clear(bool clear_color, bool clear_z_stencil,
                     const Vector3 & color,
                     float dest_alpha, float z, unsigned int stencil)
{
    DX8Wrapper::Clear(clear_color, clear_z_stencil, color, dest_alpha, z, stencil);
}

void DX8_RENDERER::Set_Viewport(const RenderViewport & viewport)
{
    D3DVIEWPORT8 vp;
    vp.X      = viewport.x;
    vp.Y      = viewport.y;
    vp.Width  = viewport.width;
    vp.Height = viewport.height;
    vp.MinZ   = viewport.min_z;
    vp.MaxZ   = viewport.max_z;
    DX8Wrapper::Set_Viewport(&vp);
}

void DX8_RENDERER::Invalidate_Cached_Render_States()
{
    DX8Wrapper::Invalidate_Cached_Render_States();
}

void DX8_RENDERER::Set_Render_Target_With_Z(TextureClass * texture, ZTextureClass * ztexture)
{
    DX8Wrapper::Set_Render_Target_With_Z(texture, ztexture);
}

void DX8_RENDERER::Set_Default_Render_Target()
{
    DX8Wrapper::Set_Render_Target(static_cast<IDirect3DSurface8 *>(nullptr));
}

TextureClass * DX8_RENDERER::Create_Render_Target(int width, int height, WW3DFormat format)
{
    return DX8Wrapper::Create_Render_Target(width, height, format);
}

bool DX8_RENDERER::Is_Render_To_Texture()
{
    return DX8Wrapper::Is_Render_To_Texture();
}

void DX8_RENDERER::Set_Shader(const ShaderClass & shader)
{
    DX8Wrapper::Set_Shader(shader);
}

void DX8_RENDERER::Set_Material(const VertexMaterialClass * material)
{
    DX8Wrapper::Set_Material(material);
}

void DX8_RENDERER::Set_Texture(unsigned stage, TextureBaseClass * texture)
{
    DX8Wrapper::Set_Texture(stage, texture);
}

void DX8_RENDERER::Apply_Render_State_Changes()
{
    DX8Wrapper::Apply_Render_State_Changes();
}

void DX8_RENDERER::Set_Fill_Mode(RenderFillMode mode)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_FILLMODE, To_D3D_Fill_Mode(mode));
}

void DX8_RENDERER::Set_Color_Write_Mask(RenderColorWriteMask mask)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, To_D3D_Color_Write_Mask(mask));
}

void DX8_RENDERER::Set_Alpha_Blend_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, enable ? TRUE : FALSE);
}

void DX8_RENDERER::Set_Blend_Factors(RenderBlend src, RenderBlend dest)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, To_D3D_Blend(src));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, To_D3D_Blend(dest));
}

void DX8_RENDERER::Set_Blend_Op(RenderBlendOp op)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_BLENDOP, To_D3D_Blend_Op(op));
}

void DX8_RENDERER::Set_Depth_Compare(RenderCompare compare)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, To_D3D_Compare(compare));
}

void DX8_RENDERER::Set_Depth_Test_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, enable ? TRUE : FALSE);
}

void DX8_RENDERER::Set_Depth_Write_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, enable ? TRUE : FALSE);
}

void DX8_RENDERER::Set_Stencil_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, enable ? TRUE : FALSE);
}

void DX8_RENDERER::Set_Stencil_Compare(RenderCompare compare)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFUNC, To_D3D_Compare(compare));
}

void DX8_RENDERER::Set_Stencil_Ref(unsigned ref)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILREF, ref);
}

void DX8_RENDERER::Set_Stencil_Mask(unsigned mask)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILMASK, mask);
}

void DX8_RENDERER::Set_Stencil_Write_Mask(unsigned mask)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK, mask);
}

void DX8_RENDERER::Set_Stencil_Fail_Op(RenderStencilOp op)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFAIL, To_D3D_Stencil_Op(op));
}

void DX8_RENDERER::Set_Stencil_ZFail_Op(RenderStencilOp op)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILZFAIL, To_D3D_Stencil_Op(op));
}

void DX8_RENDERER::Set_Stencil_Pass_Op(RenderStencilOp op)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILPASS, To_D3D_Stencil_Op(op));
}

void DX8_RENDERER::Set_Alpha_Test_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, enable ? TRUE : FALSE);
}

void DX8_RENDERER::Set_Alpha_Test_Compare(RenderCompare compare)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHAFUNC, To_D3D_Compare(compare));
}

void DX8_RENDERER::Set_Alpha_Test_Reference(unsigned ref)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHAREF, ref);
}

void DX8_RENDERER::Set_Vertex_Buffer(const VertexBufferClass * vb, unsigned stream)
{
    DX8Wrapper::Set_Vertex_Buffer(vb, stream);
}

void DX8_RENDERER::Set_Vertex_Buffer(const DynamicVBAccessClass & vba)
{
    DX8Wrapper::Set_Vertex_Buffer(vba);
}

void DX8_RENDERER::Set_Index_Buffer(const IndexBufferClass * ib, unsigned int index_base_offset)
{
    DX8Wrapper::Set_Index_Buffer(ib, check_cast<unsigned short>(index_base_offset));
}

void DX8_RENDERER::Set_Index_Buffer(const DynamicIBAccessClass & iba, unsigned int index_base_offset)
{
    DX8Wrapper::Set_Index_Buffer(iba, check_cast<unsigned short>(index_base_offset));
}

void DX8_RENDERER::Set_Index_Buffer_Index_Offset(unsigned offset)
{
    DX8Wrapper::Set_Index_Buffer_Index_Offset(offset);
}

void DX8_RENDERER::Draw_Triangles(unsigned int buffer_type, unsigned int start_index, unsigned int polygon_count,
                              unsigned int min_vertex_index, unsigned int vertex_count)
{
    DX8Wrapper::Draw_Triangles(buffer_type, check_cast<unsigned short>(start_index), check_cast<unsigned short>(polygon_count),
                               check_cast<unsigned short>(min_vertex_index), check_cast<unsigned short>(vertex_count));
}

void DX8_RENDERER::Draw_Triangles(unsigned int start_index, unsigned int polygon_count,
                              unsigned int min_vertex_index, unsigned int vertex_count)
{
    DX8Wrapper::Draw_Triangles(check_cast<unsigned short>(start_index), check_cast<unsigned short>(polygon_count),
                               check_cast<unsigned short>(min_vertex_index), check_cast<unsigned short>(vertex_count));
}

void DX8_RENDERER::Draw_Strip(unsigned int start_index, unsigned int polygon_count,
                          unsigned int min_vertex_index, unsigned int vertex_count)
{
    DX8Wrapper::Draw_Strip(check_cast<unsigned short>(start_index), check_cast<unsigned short>(polygon_count),
                           check_cast<unsigned short>(min_vertex_index), check_cast<unsigned short>(vertex_count));
}

void DX8_RENDERER::Set_Transform(RenderTransform transform, const Matrix4x4 & m)
{
    DX8Wrapper::Set_Transform(To_D3D_Transform(transform), m);
}

void DX8_RENDERER::Set_Transform(RenderTransform transform, const Matrix3D & m)
{
    DX8Wrapper::Set_Transform(To_D3D_Transform(transform), m);
}

void DX8_RENDERER::Set_Texture_Transform(unsigned stage, const Matrix4x4 & m)
{
    WWASSERT(stage < MAX_TEXTURE_STAGES);
    DX8Wrapper::Set_Transform(static_cast<D3DTRANSFORMSTATETYPE>(D3DTS_TEXTURE0 + stage), m);
}

void DX8_RENDERER::Set_Texture_Coord_Source(unsigned stage, RenderTexcoordSource source, unsigned uv_array_index)
{
    WWASSERT(stage < MAX_TEXTURE_STAGES);
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXCOORDINDEX, To_D3D_Texcoord_Index(source) | uv_array_index);
}

void DX8_RENDERER::Set_Texture_Transform_Count(unsigned stage, unsigned coord_count)
{
    WWASSERT(stage < MAX_TEXTURE_STAGES);
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXTURETRANSFORMFLAGS, To_D3D_Texture_Transform_Flags(coord_count));
}

void DX8_RENDERER::Get_Transform(RenderTransform transform, Matrix4x4 & m)
{
    DX8Wrapper::Get_Transform(To_D3D_Transform(transform), m);
}

void DX8_RENDERER::Set_World_Identity()
{
    DX8Wrapper::Set_World_Identity();
}

void DX8_RENDERER::Set_View_Identity()
{
    DX8Wrapper::Set_View_Identity();
}

void DX8_RENDERER::Set_Projection_Transform_With_Z_Bias(const Matrix4x4 & matrix, float znear, float zfar)
{
    DX8Wrapper::Set_Projection_Transform_With_Z_Bias(matrix, znear, zfar);
}

void DX8_RENDERER::Set_Ambient(const Vector3 & color)
{
    DX8Wrapper::Set_Ambient(color);
}

void DX8_RENDERER::Set_Ambient_Render_State(const Vector3 & color)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_AMBIENT, DX8Wrapper::Convert_Color(color, 0.0f));
}

void DX8_RENDERER::Set_Light_Environment(LightEnvironmentClass * light_env)
{
    DX8Wrapper::Set_Light_Environment(light_env);
}

void DX8_RENDERER::Set_Light(unsigned index, const LightClass & light)
{
    DX8Wrapper::Set_Light(index, light);
}

void DX8_RENDERER::Clear_Light(unsigned index)
{
    DX8Wrapper::Set_Light(index, nullptr);
}

void DX8_RENDERER::Set_Fog(bool enable, const Vector3 & color, float start, float end)
{
    DX8Wrapper::Set_Fog(enable, color, start, end);
}


bool DX8_RENDERER::Set_Render_Device(const char * dev_name, int width, int height, int bits, int windowed, bool resize_window)
{
    return DX8Wrapper::Set_Render_Device(dev_name, width, height, bits, windowed, resize_window);
}

bool DX8_RENDERER::Set_Render_Device(int dev, int width, int height, int bits, int windowed, bool resize_window, bool reset_device, bool restore_assets)
{
    return DX8Wrapper::Set_Render_Device(dev, width, height, bits, windowed, resize_window, reset_device, restore_assets);
}

bool DX8_RENDERER::Set_Any_Render_Device()
{
    return DX8Wrapper::Set_Any_Render_Device();
}

bool DX8_RENDERER::Set_Next_Render_Device()
{
    return DX8Wrapper::Set_Next_Render_Device();
}

bool DX8_RENDERER::Toggle_Windowed()
{
    return DX8Wrapper::Toggle_Windowed();
}

const RenderDeviceDescClass & DX8_RENDERER::Get_Render_Device_Desc(int deviceidx)
{
    return DX8Wrapper::Get_Render_Device_Desc(deviceidx);
}

bool DX8_RENDERER::Set_Device_Resolution(int width, int height, int bits, int windowed, bool resize_window)
{
    return DX8Wrapper::Set_Device_Resolution(width, height, bits, windowed, resize_window);
}

bool DX8_RENDERER::Registry_Save_Render_Device(const char * sub_key)
{
    return DX8Wrapper::Registry_Save_Render_Device(sub_key);
}

bool DX8_RENDERER::Registry_Save_Render_Device(const char * sub_key, int device, int width, int height, int depth, bool windowed, int texture_depth)
{
    return DX8Wrapper::Registry_Save_Render_Device(sub_key, device, width, height, depth, windowed, texture_depth);
}

bool DX8_RENDERER::Registry_Load_Render_Device(const char * sub_key, bool resize_window)
{
    return DX8Wrapper::Registry_Load_Render_Device(sub_key, resize_window);
}

bool DX8_RENDERER::Registry_Load_Render_Device(const char * sub_key, char * device, int device_len, int & width, int & height, int & depth, int & windowed, int & texture_depth)
{
    return DX8Wrapper::Registry_Load_Render_Device(sub_key, device, device_len, width, height, depth, windowed, texture_depth);
}

void DX8_RENDERER::Set_Swap_Interval(int swap)
{
    DX8Wrapper::Set_Swap_Interval(swap);
}

RenderDeviceStatus DX8_RENDERER::Get_Device_Status()
{
    IDirect3DDevice8 * device = DX8Wrapper::_Get_D3D_Device8();
    if (device == nullptr) {
        return RenderDeviceStatus_Ok;
    }

    HRESULT hr = device->TestCooperativeLevel();
    if (hr == D3DERR_DEVICELOST) {
        return RenderDeviceStatus_Lost;
    }
    if (hr == D3DERR_DEVICENOTRESET) {
        return RenderDeviceStatus_NotReset;
    }
    return RenderDeviceStatus_Ok;
}

bool DX8_RENDERER::Has_Device()
{
    return DX8Wrapper::_Get_D3D_Device8() != nullptr;
}

bool DX8_RENDERER::Is_Device_Lost()
{
    IDirect3DDevice8 * device = DX8Wrapper::_Get_D3D_Device8();
    return device != nullptr && device->TestCooperativeLevel() != D3D_OK;
}

bool DX8_RENDERER::Is_Device_Ready()
{
    IDirect3DDevice8 * device = DX8Wrapper::_Get_D3D_Device8();
    return device != nullptr && device->TestCooperativeLevel() == D3D_OK;
}

void DX8_RENDERER::Reset_Device()
{
    DX8Wrapper::Reset_Device();
}

void DX8_RENDERER::Set_Device_Cleanup_Hook(DX8_CleanupHook * hook)
{
    DX8Wrapper::SetCleanupHook(hook);
}

void DX8_RENDERER::Set_MSAA_Mode(RenderMSAAMode mode)
{
    switch (mode) {
    default:
    case RenderMSAAMode_None:
        DX8Wrapper::Set_MSAA_Mode(D3DMULTISAMPLE_NONE);
        break;

    case RenderMSAAMode_2X:
        DX8Wrapper::Set_MSAA_Mode(D3DMULTISAMPLE_2_SAMPLES);
        break;

    case RenderMSAAMode_4X:
        DX8Wrapper::Set_MSAA_Mode(D3DMULTISAMPLE_4_SAMPLES);
        break;

    case RenderMSAAMode_8X:
        DX8Wrapper::Set_MSAA_Mode(D3DMULTISAMPLE_8_SAMPLES);
        break;
    }
}

RenderMSAAMode DX8_RENDERER::Get_MSAA_Mode()
{
    switch (DX8Wrapper::Get_MSAA_Mode()) {
    default:
    case D3DMULTISAMPLE_NONE:
        return RenderMSAAMode_None;

    case D3DMULTISAMPLE_2_SAMPLES:
        return RenderMSAAMode_2X;

    case D3DMULTISAMPLE_4_SAMPLES:
        return RenderMSAAMode_4X;

    case D3DMULTISAMPLE_8_SAMPLES:
        return RenderMSAAMode_8X;
    }
}

bool DX8_RENDERER::Get_Device_Identity(RenderDeviceIdentity & identity)
{
    const DX8Caps * caps = DX8Wrapper::Get_Current_Caps();
    if (caps == nullptr)
    {
        return false;
    }

    identity = {};
    identity.max_simultaneous_textures = caps->Get_Max_Simultaneous_Textures();
    identity.pixel_shader_major = caps->Get_Pixel_Shader_Major_Version();
    identity.pixel_shader_minor = caps->Get_Pixel_Shader_Minor_Version();

    IDirect3D8 * d3d = DX8Wrapper::_Get_D3D8();
    if (d3d != nullptr)
    {
        D3DADAPTER_IDENTIFIER8 adapter;
        ::ZeroMemory(&adapter, sizeof(adapter));
        if (SUCCEEDED(d3d->GetAdapterIdentifier(0, D3DENUM_NO_WHQL_LEVEL, &adapter)))
        {
            identity.vendor_id = adapter.VendorId;
            identity.device_id = adapter.DeviceId;
            identity.driver_version = static_cast<std::uint64_t>(adapter.DriverVersion.QuadPart);
        }
    }

    return true;
}

bool DX8_RENDERER::Capture_Back_Buffer_Image(unsigned int num, RenderImage & image)
{
    image = RenderImage();

    SurfaceClass * back_buffer = DX8Wrapper::_Get_DX8_Back_Buffer(num);
    if (back_buffer == nullptr)
    {
        return false;
    }

    SurfaceClass::SurfaceDescription desc;
    back_buffer->Get_Description(desc);

    SurfaceClass * copy = NEW_REF(SurfaceClass, (desc.Width, desc.Height, desc.Format));
    DX8Wrapper::_Copy_DX8_Rects(back_buffer->Peek_D3D_Surface(), nullptr, 0, copy->Peek_D3D_Surface(), nullptr);

    back_buffer->Release_Ref();

    int source_pitch = 0;
    unsigned char *source_bits = static_cast<unsigned char *>(copy->Lock(&source_pitch));
    if (source_bits == nullptr)
    {
        copy->Release_Ref();
        return false;
    }

    const unsigned row_bytes = desc.Width * 4;
    image.Width = desc.Width;
    image.Height = desc.Height;
    image.Format = desc.Format;
    image.Pitch = row_bytes;
    image.Bytes.resize(static_cast<size_t>(image.Pitch) * image.Height);

    for (unsigned row = 0; row < image.Height; ++row)
    {
        memcpy(image.Bytes.data() + static_cast<size_t>(row) * image.Pitch,
               source_bits + static_cast<size_t>(row) * source_pitch,
               row_bytes);
    }

    copy->Unlock();
    copy->Release_Ref();
    return true;
}

void DX8_RENDERER::Set_Texture_Bitdepth(int bitdepth)
{
    DX8Wrapper::Set_Texture_Bitdepth(bitdepth);
}

bool DX8_RENDERER::Supports_Texture_Filter(RenderTextureFilterCapability capability)
{
    const auto * caps = DX8Wrapper::Get_Current_Caps();
    if (caps == nullptr)
    {
        return false;
    }

    const DWORD filter_caps = caps->Get_DX8_Caps().TextureFilterCaps;
    switch (capability)
    {
        case RenderTextureFilterCapability_MinLinear:
            return (filter_caps & D3DPTFILTERCAPS_MINFLINEAR) != 0;
        case RenderTextureFilterCapability_MagLinear:
            return (filter_caps & D3DPTFILTERCAPS_MAGFLINEAR) != 0;
        case RenderTextureFilterCapability_MipLinear:
            return (filter_caps & D3DPTFILTERCAPS_MIPFLINEAR) != 0;
        case RenderTextureFilterCapability_MinAnisotropic:
            return (filter_caps & D3DPTFILTERCAPS_MINFANISOTROPIC) != 0;
        case RenderTextureFilterCapability_MagAnisotropic:
            return (filter_caps & D3DPTFILTERCAPS_MAGFANISOTROPIC) != 0;
        default:
            return false;
    }
}

bool DX8_RENDERER::Supports_Texture_Op(RenderTextureOpCapability capability)
{
    const auto * caps = DX8Wrapper::Get_Current_Caps();
    if (caps == nullptr)
    {
        return false;
    }

    const DWORD texture_op_caps = caps->Get_DX8_Caps().TextureOpCaps;
    switch (capability)
    {
        case RenderTextureOpCapability_Disable:
            return (texture_op_caps & D3DTEXOPCAPS_DISABLE) != 0;
        case RenderTextureOpCapability_SelectArg1:
            return (texture_op_caps & D3DTEXOPCAPS_SELECTARG1) != 0;
        case RenderTextureOpCapability_SelectArg2:
            return (texture_op_caps & D3DTEXOPCAPS_SELECTARG2) != 0;
        case RenderTextureOpCapability_Modulate:
            return (texture_op_caps & D3DTEXOPCAPS_MODULATE) != 0;
        case RenderTextureOpCapability_Modulate2X:
            return (texture_op_caps & D3DTEXOPCAPS_MODULATE2X) != 0;
        case RenderTextureOpCapability_Add:
            return (texture_op_caps & D3DTEXOPCAPS_ADD) != 0;
        case RenderTextureOpCapability_AddSigned:
            return (texture_op_caps & D3DTEXOPCAPS_ADDSIGNED) != 0;
        case RenderTextureOpCapability_AddSigned2X:
            return (texture_op_caps & D3DTEXOPCAPS_ADDSIGNED2X) != 0;
        case RenderTextureOpCapability_Subtract:
            return (texture_op_caps & D3DTEXOPCAPS_SUBTRACT) != 0;
        case RenderTextureOpCapability_AddSmooth:
            return (texture_op_caps & D3DTEXOPCAPS_ADDSMOOTH) != 0;
        case RenderTextureOpCapability_BlendTextureAlpha:
            return (texture_op_caps & D3DTEXOPCAPS_BLENDTEXTUREALPHA) != 0;
        case RenderTextureOpCapability_BlendCurrentAlpha:
            return (texture_op_caps & D3DTEXOPCAPS_BLENDCURRENTALPHA) != 0;
        case RenderTextureOpCapability_ModulateAlphaAddColor:
            return caps->Support_ModAlphaAddClr();
        case RenderTextureOpCapability_BumpEnvMap:
            return (texture_op_caps & D3DTEXOPCAPS_BUMPENVMAP) != 0;
        case RenderTextureOpCapability_BumpEnvMapLuminance:
            return (texture_op_caps & D3DTEXOPCAPS_BUMPENVMAPLUMINANCE) != 0;
        default:
            return false;
    }
}

bool DX8_RENDERER::Supports_Fog()
{
    const auto * caps = DX8Wrapper::Get_Current_Caps();
    return caps != nullptr && caps->Is_Fog_Allowed();
}

bool DX8_RENDERER::Is_Legacy_Voodoo3()
{
    const auto * caps = DX8Wrapper::Get_Current_Caps();
    return caps != nullptr
        && caps->Get_Vendor() == DX8Caps::VENDOR_3DFX
        && caps->Get_Device() == DX8Caps::DEVICE_3DFX_VOODOO_3;
}

int DX8_RENDERER::Get_Max_Texture_Size()
{
    const D3DCAPS8 & caps = DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps();
    return (int)std::min(caps.MaxTextureWidth, caps.MaxTextureHeight);
}

void DX8_RENDERER::Begin_Device_Statistics()
{
    DX8Wrapper::Begin_Statistics();
}

void DX8_RENDERER::End_Device_Statistics()
{
    DX8Wrapper::End_Statistics();
}

bool DX8_RENDERER::Initialize_View_Capture(RenderViewCapture kind)
{
    DX8ViewCaptureState * state = GetViewCaptureState(kind);
    if (state == nullptr) {
        return false;
    }

    ReleaseViewCaptureState(*state);

    IDirect3DDevice8 * device = DX8Wrapper::_Get_D3D_Device8();
    if (device == nullptr) {
        return false;
    }

    HRESULT hr = device->GetRenderTarget(&state->oldRenderSurface);
    if (hr != S_OK || state->oldRenderSurface == nullptr) {
        ReleaseViewCaptureState(*state);
        return false;
    }

    D3DSURFACE_DESC desc;
    state->oldRenderSurface->GetDesc(&desc);

    // TheSuperHackers @bugfix Redirecting rendering to a non-multisampled texture
    // while using a multisampled depth buffer is an API violation in DX8.
    if (desc.MultiSampleType != D3DMULTISAMPLE_NONE) {
        ReleaseViewCaptureState(*state);
        return false;
    }

    hr = device->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET,
                               desc.Format, D3DPOOL_DEFAULT, &state->renderTexture);
    if (hr != S_OK || state->renderTexture == nullptr) {
        ReleaseViewCaptureState(*state);
        return false;
    }

    hr = state->renderTexture->GetSurfaceLevel(0, &state->newRenderSurface);
    if (hr != S_OK || state->newRenderSurface == nullptr) {
        ReleaseViewCaptureState(*state);
        return false;
    }

    hr = device->GetDepthStencilSurface(&state->oldDepthSurface);
    if (hr != S_OK || state->oldDepthSurface == nullptr) {
        ReleaseViewCaptureState(*state);
        return false;
    }

    return true;
}

void DX8_RENDERER::Release_View_Capture(RenderViewCapture kind)
{
    DX8ViewCaptureState * state = GetViewCaptureState(kind);
    if (state != nullptr) {
        ReleaseViewCaptureState(*state);
    }
}

bool DX8_RENDERER::Supports_View_Capture(RenderViewCapture kind)
{
    const DX8ViewCaptureState * state = GetViewCaptureState(kind);
    return state != nullptr && state->newRenderSurface != nullptr && state->oldDepthSurface != nullptr;
}

bool DX8_RENDERER::Begin_View_Capture(RenderViewCapture kind)
{
    DX8ViewCaptureState * state = GetViewCaptureState(kind);
    if (state == nullptr || state->active || state->newRenderSurface == nullptr || state->oldDepthSurface == nullptr) {
        return false;
    }

    HRESULT hr = DX8Wrapper::_Get_D3D_Device8()->SetRenderTarget(state->newRenderSurface, state->oldDepthSurface);
    if (hr != S_OK) {
        ReleaseViewCaptureState(*state);
        return false;
    }

    state->active = true;
    return true;
}

bool DX8_RENDERER::End_View_Capture(RenderViewCapture kind)
{
    DX8ViewCaptureState * state = GetViewCaptureState(kind);
    if (state == nullptr || !state->active) {
        return false;
    }

    HRESULT hr = DX8Wrapper::_Get_D3D_Device8()->SetRenderTarget(state->oldRenderSurface, state->oldDepthSurface);
    if (hr != S_OK) {
        state->active = false;
        return false;
    }

    DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
    DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);

    state->active = false;
    return true;
}

bool DX8_RENDERER::Is_View_Capture_Active(RenderViewCapture kind)
{
    const DX8ViewCaptureState * state = GetViewCaptureState(kind);
    return state != nullptr && state->active;
}

bool DX8_RENDERER::Has_View_Capture(RenderViewCapture kind)
{
    const DX8ViewCaptureState * state = GetViewCaptureState(kind);
    return state != nullptr && state->renderTexture != nullptr;
}

bool DX8_RENDERER::Bind_View_Capture_Texture(RenderViewCapture kind, unsigned int stage)
{
    DX8ViewCaptureState * state = GetViewCaptureState(kind);
    if (state == nullptr || state->renderTexture == nullptr) {
        return false;
    }

    DX8Wrapper::_Get_D3D_Device8()->SetTexture(stage, state->renderTexture);
    return true;
}

bool DX8_RENDERER::Draw_View_Capture_Quad(RenderViewCapture kind,
                                        const RenderScreenVertex * vertices,
                                        unsigned int vertex_count,
                                        bool use_second_uv)
{
    if (vertex_count < 4 || vertices == nullptr || !Bind_View_Capture_Texture(kind, 0)) {
        return false;
    }

    return Draw_Screen_Quad(vertices, vertex_count, use_second_uv);
}

bool DX8_RENDERER::Draw_Screen_Quad(const RenderScreenVertex * vertices,
                                  unsigned int vertex_count,
                                  bool use_second_uv)
{
    if (vertex_count < 4 || vertices == nullptr) {
        return false;
    }

    IDirect3DDevice8 * device = DX8Wrapper::_Get_D3D_Device8();
    if (device == nullptr) {
        return false;
    }

    device->SetVertexShader(GetScreenQuadFVF(use_second_uv));
    HRESULT hr = device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices, sizeof(RenderScreenVertex));
    return hr == S_OK;
}

void DX8_RENDERER::Apply_Sorted_Batch_State(const RenderSortedBatchState & state)
{
    if (state.shader != nullptr)
    {
        Set_Shader(*state.shader);
    }
    Set_Material(state.material);
    const auto * caps = DX8Wrapper::Get_Current_Caps();
    unsigned max_stages = MAX_TEXTURE_STAGES;
    if (caps != nullptr && (unsigned)caps->Get_Max_Textures_Per_Pass() < max_stages)
    {
        max_stages = (unsigned)caps->Get_Max_Textures_Per_Pass();
    }
    for (unsigned i = 0; i < max_stages; ++i)
    {
        Set_Texture(i, state.textures[i]);
    }
    if (state.world != nullptr)
    {
        DX8Wrapper::_Set_DX8_Transform(
            D3DTS_WORLD,
            reinterpret_cast<const D3DMATRIX &>(*state.world));
    }
    if (state.view != nullptr)
    {
        DX8Wrapper::_Set_DX8_Transform(
            D3DTS_VIEW,
            reinterpret_cast<const D3DMATRIX &>(*state.view));
    }
    if (state.material == nullptr || !state.material->Get_Lighting())
    {
        return;
    }
    for (int i = 0; i < 4; ++i)
    {
        if (state.lights.enabled[i])
        {
            const RenderLight & src = state.lights.lights[i];
            D3DLIGHT8 light;
            memset(&light, 0, sizeof(light));
            light.Type = static_cast<D3DLIGHTTYPE>(src.type);
            light.Position.x = src.position[0];
            light.Position.y = src.position[1];
            light.Position.z = src.position[2];
            light.Direction.x = src.direction[0];
            light.Direction.y = src.direction[1];
            light.Direction.z = src.direction[2];
            light.Diffuse.r = src.diffuse[0];
            light.Diffuse.g = src.diffuse[1];
            light.Diffuse.b = src.diffuse[2];
            light.Diffuse.a = src.diffuse[3];
            light.Ambient.r = src.ambient[0];
            light.Ambient.g = src.ambient[1];
            light.Ambient.b = src.ambient[2];
            light.Ambient.a = src.ambient[3];
            light.Specular.r = src.specular[0];
            light.Specular.g = src.specular[1];
            light.Specular.b = src.specular[2];
            light.Specular.a = src.specular[3];
            light.Range = src.range;
            light.Falloff = src.falloff;
            light.Attenuation0 = src.attenuation[0];
            light.Attenuation1 = src.attenuation[1];
            light.Attenuation2 = src.attenuation[2];
            light.Theta = src.theta;
            light.Phi = src.phi;
            DX8Wrapper::Set_DX8_Light(i, &light);
        }
        else
        {
            DX8Wrapper::Set_DX8_Light(i, nullptr);
            break;
        }
    }
}

void DX8_RENDERER::Restore_Legacy_Render_State_For_Sorted_Draw(const RenderStateStruct & state)
{
    DX8Wrapper::Set_Render_State(state);
}

void DX8_RENDERER::Capture_Legacy_Render_State_For_Sorted_Draw(RenderStateStruct & state)
{
    DX8Wrapper::Get_Render_State(state);
}

void DX8_RENDERER::Release_Legacy_Render_State_For_Sorted_Draw()
{
    DX8Wrapper::Release_Render_State();
}

void DX8_RENDERER::Capture_Sorted_Batch_Snapshot(RenderSortedBatchState & state, const RenderStateStruct & render_state)
{
}

bool DX8_RENDERER::Sorted_Render_States_Match(const RenderStateStruct & a, const RenderStateStruct & b)
{
    return true;
}

bool DX8_RENDERER::Sorted_Batch_Snapshots_Match(const RenderSortedBatchState & a, const RenderSortedBatchState & b)
{
    return true;
}

void DX8_RENDERER::Apply_Material_State(const RenderMaterialState & material)
{
    D3DMATERIAL8 dx_material;
    memcpy(&dx_material.Diffuse, material.diffuse, sizeof(dx_material.Diffuse));
    memcpy(&dx_material.Ambient, material.ambient, sizeof(dx_material.Ambient));
    memcpy(&dx_material.Specular, material.specular, sizeof(dx_material.Specular));
    memcpy(&dx_material.Emissive, material.emissive, sizeof(dx_material.Emissive));
    dx_material.Power = material.power;
    DX8Wrapper::Set_DX8_Material(&dx_material);
}

void DX8_RENDERER::Set_Material_Color_Source(RenderMaterialColorSource ambient_source,
                                           RenderMaterialColorSource diffuse_source,
                                           RenderMaterialColorSource emissive_source)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_AMBIENTMATERIALSOURCE, To_D3D_Material_Color_Source(ambient_source));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_DIFFUSEMATERIALSOURCE, To_D3D_Material_Color_Source(diffuse_source));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_EMISSIVEMATERIALSOURCE, To_D3D_Material_Color_Source(emissive_source));
}

void DX8_RENDERER::Bind_Texture_Immediate(unsigned int stage, TextureBaseClass * texture)
{
    IDirect3DBaseTexture8 * raw = (texture != nullptr) ? texture->Peek_D3D_Base_Texture() : nullptr;
    DX8Wrapper::Set_DX8_Texture(stage, raw);
}

void DX8_RENDERER::Bind_Texture_Raw(unsigned int stage, TextureBaseClass * texture)
{
    IDirect3DBaseTexture8 * raw = (texture != nullptr) ? texture->Peek_D3D_Base_Texture() : nullptr;
    DX8Wrapper::_Get_D3D_Device8()->SetTexture(stage, raw);
}

void DX8_RENDERER::Bind_Depth_Texture(unsigned int stage, ZTextureClass * texture)
{
    DX8Wrapper::Set_DX8_Texture(stage, texture->Peek_D3D_Base_Texture());
}

void DX8_RENDERER::Set_Normalize_Normals(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_NORMALIZENORMALS, enable ? TRUE : FALSE);
}

void DX8_RENDERER::Show_Hardware_Cursor(bool show)
{
    IDirect3DDevice8 * pDev = DX8Wrapper::_Get_D3D_Device8();
    if (pDev != nullptr)
    {
        pDev->ShowCursor(show ? TRUE : FALSE);
    }
}

void DX8_RENDERER::Set_Hardware_Cursor_Image(int hotspot_x, int hotspot_y, SurfaceClass * surface)
{
    IDirect3DDevice8 * pDev = DX8Wrapper::_Get_D3D_Device8();
    if (pDev != nullptr)
    {
        pDev->SetCursorProperties(hotspot_x, hotspot_y, surface->Peek_D3D_Surface());
    }
}

void DX8_RENDERER::Set_Hardware_Cursor_Position(int x, int y)
{
    IDirect3DDevice8 * pDev = DX8Wrapper::_Get_D3D_Device8();
    if (pDev != nullptr)
    {
        pDev->SetCursorPosition(x, y, D3DCURSOR_IMMEDIATE_UPDATE);
    }
}

void DX8_RENDERER::Create_Surface(SurfaceClass & surface, unsigned int width, unsigned int height, WW3DFormat format)
{
    surface.D3DSurface = DX8Wrapper::_Create_DX8_Surface(width, height, format);
}

void DX8_RENDERER::Load_Surface(SurfaceClass & surface, const char * filename)
{
    surface.D3DSurface = DX8Wrapper::_Create_DX8_Surface(filename);
    SurfaceClass::SurfaceDescription desc;
    surface.Get_Description(desc);
    surface.SurfaceFormat=desc.Format;
}

void DX8_RENDERER::Release_Surface(SurfaceClass & surface)
{
    if (surface.D3DSurface) {
        surface.D3DSurface->Release();
        surface.D3DSurface = nullptr;
    }
}

void DX8_RENDERER::Attach_Surface(SurfaceClass & surface, IDirect3DSurface8 * d3d_surface)
{
    surface.Detach ();
    surface.D3DSurface = d3d_surface;

    //
    //	Lock a reference onto the object
    //
    if (surface.D3DSurface != nullptr) {
        surface.D3DSurface->AddRef ();
    }
}

void DX8_RENDERER::Detach_Surface(SurfaceClass & surface)
{
    //
    //	Release the hold we have on the D3D object
    //
    if (surface.D3DSurface != nullptr) {
        surface.D3DSurface->Release ();
    }

    surface.D3DSurface = nullptr;
}

bool DX8_RENDERER::Is_Surface_Valid(const SurfaceClass & surface)
{
    return surface.D3DSurface != NULL;
}

void DX8_RENDERER::Get_Surface_Description(SurfaceClass & surface, WW3DFormat & format, unsigned int & width, unsigned int & height)
{
#if defined(GENONLINE)
    // Check if the D3D surface is valid before attempting to get description
    if (surface.D3DSurface == NULL) {
        format = WW3D_FORMAT_UNKNOWN;
        height = 0;
        width = 0;
        return;
    }

#endif
    D3DSURFACE_DESC d3d_desc;
    ::ZeroMemory(&d3d_desc, sizeof(D3DSURFACE_DESC));
    DX8_ErrorCode(surface.D3DSurface->GetDesc(&d3d_desc));
    format = D3DFormat_To_WW3DFormat(d3d_desc.Format);
    height = d3d_desc.Height;
    width = d3d_desc.Width;
}

void * DX8_RENDERER::Lock_Surface(SurfaceClass & surface, int * pitch)
{
    D3DLOCKED_RECT lock_rect;
    ::ZeroMemory(&lock_rect, sizeof(D3DLOCKED_RECT));
    DX8_ErrorCode(surface.D3DSurface->LockRect(&lock_rect, nullptr, 0));
    *pitch = lock_rect.Pitch;
    return static_cast<SurfaceClass::LockedSurfacePtr>(lock_rect.pBits);
}

void * DX8_RENDERER::Lock_Surface(SurfaceClass & surface, int * pitch, const Vector2i & min, const Vector2i & max)
{
    D3DLOCKED_RECT lock_rect;
    ::ZeroMemory(&lock_rect, sizeof(D3DLOCKED_RECT));

    RECT rect;
    rect.left = min.I;
    rect.top = min.J;
    rect.right = max.I;
    rect.bottom = max.J;
    DX8_ErrorCode(surface.D3DSurface->LockRect(&lock_rect, &rect, 0));

    *pitch = lock_rect.Pitch;
    return static_cast<SurfaceClass::LockedSurfacePtr>(lock_rect.pBits);
}

void DX8_RENDERER::Unlock_Surface(SurfaceClass & surface)
{
#if defined(GENONLINE)
    // Check if the D3D surface is valid before attempting to unlock
    if (surface.D3DSurface == NULL) {
        return;
    }
#endif
    DX8_ErrorCode(surface.D3DSurface->UnlockRect());
}

void DX8_RENDERER::Clear_Surface(SurfaceClass & surface)
{
#if defined(GENONLINE)
    // Check if the D3D surface is valid
    if (surface.D3DSurface == NULL) {
        return;
    }

#endif
    SurfaceClass::SurfaceDescription sd;
    surface.Get_Description(sd);

    // size of each pixel in bytes
    unsigned int size=::Get_Bytes_Per_Pixel(sd.Format);

    D3DLOCKED_RECT lock_rect;
    ::ZeroMemory(&lock_rect, sizeof(D3DLOCKED_RECT));
    DX8_ErrorCode(surface.D3DSurface->LockRect(&lock_rect,nullptr,0));
    unsigned int i;
    unsigned char *mem=(unsigned char *) lock_rect.pBits;

    for (i=0; i<sd.Height; i++)
    {
        memset(mem,0,size*sd.Width);
        mem+=lock_rect.Pitch;
    }

    DX8_ErrorCode(surface.D3DSurface->UnlockRect());
}

void DX8_RENDERER::Copy_Surface_Bytes(SurfaceClass & surface, const unsigned char * other)
{
#if defined(GENONLINE)
    // Check if the D3D surface is valid
    if (surface.D3DSurface == NULL) {
        return;
    }

#endif
    SurfaceClass::SurfaceDescription sd;
    surface.Get_Description(sd);

    // size of each pixel in bytes
    unsigned int size=::Get_Bytes_Per_Pixel(sd.Format);

    D3DLOCKED_RECT lock_rect;
    ::ZeroMemory(&lock_rect, sizeof(D3DLOCKED_RECT));
    DX8_ErrorCode(surface.D3DSurface->LockRect(&lock_rect,nullptr,0));
    unsigned int i;
    unsigned char *mem=(unsigned char *) lock_rect.pBits;

    for (i=0; i<sd.Height; i++)
    {
        memcpy(mem,&other[i*sd.Width*size],size*sd.Width);
        mem+=lock_rect.Pitch;
    }

    DX8_ErrorCode(surface.D3DSurface->UnlockRect());
}

void DX8_RENDERER::Copy_Surface_Bytes(SurfaceClass & surface, const Vector2i & min, const Vector2i & max, const unsigned char * other)
{
#if defined(GENONLINE)
    // Check if the D3D surface is valid
    if (surface.D3DSurface == NULL) {
        return;
    }

#endif
    SurfaceClass::SurfaceDescription sd;
    surface.Get_Description(sd);

    // size of each pixel in bytes
    unsigned int size=::Get_Bytes_Per_Pixel(sd.Format);

    D3DLOCKED_RECT lock_rect;
    ::ZeroMemory(&lock_rect, sizeof(D3DLOCKED_RECT));
    RECT rect;
    rect.left=min.I;
    rect.right=max.I;
    rect.top=min.J;
    rect.bottom=max.J;
    DX8_ErrorCode(surface.D3DSurface->LockRect(&lock_rect,&rect,0));
    int i;
    unsigned char *mem=(unsigned char *) lock_rect.pBits;
    int dx=max.I-min.I;

    for (i=min.J; i<max.J; i++)
    {
        memcpy(mem,&other[(i*sd.Width+min.I)*size],size*dx);
        mem+=lock_rect.Pitch;
    }

    DX8_ErrorCode(surface.D3DSurface->UnlockRect());
}

unsigned char * DX8_RENDERER::Create_Surface_Copy(SurfaceClass & surface, int * width, int * height, int * size, bool flip)
{
#if defined(GENONLINE)
    // Check if the D3D surface is valid
    if (surface.D3DSurface == NULL) {
        *width = 0;
        *height = 0;
        *size = 0;
        return NULL;
    }

#endif
    SurfaceClass::SurfaceDescription sd;
    surface.Get_Description(sd);

    // size of each pixel in bytes
    unsigned int mysize=::Get_Bytes_Per_Pixel(sd.Format);

    *width=sd.Width;
    *height=sd.Height;
    *size=mysize;

    unsigned char *other=W3DNEWARRAY unsigned char [sd.Height*sd.Width*mysize];

    D3DLOCKED_RECT lock_rect;
    ::ZeroMemory(&lock_rect, sizeof(D3DLOCKED_RECT));
    DX8_ErrorCode(surface.D3DSurface->LockRect(&lock_rect,nullptr,D3DLOCK_READONLY));
    unsigned int i;
    unsigned char *mem=(unsigned char *) lock_rect.pBits;

    for (i=0; i<sd.Height; i++)
    {
        if (flip)
        {
            memcpy(&other[(sd.Height-i-1)*sd.Width*mysize],mem,mysize*sd.Width);
        } else
        {
            memcpy(&other[i*sd.Width*mysize],mem,mysize*sd.Width);
        }
        mem+=lock_rect.Pitch;
    }

    DX8_ErrorCode(surface.D3DSurface->UnlockRect());

    return other;
}

void DX8_RENDERER::Copy_Surface_Rect(SurfaceClass & surface, unsigned int dstx, unsigned int dsty, unsigned int srcx, unsigned int srcy,
                                 unsigned int width, unsigned int height, const SurfaceClass * other)
{
#if defined(GENONLINE)
    // Check if either D3D surface is invalid
    if (surface.D3DSurface == NULL || other->D3DSurface == NULL) {
        return;
    }

#endif
    SurfaceClass::SurfaceDescription sd,osd;
    surface.Get_Description(sd);
    const_cast <SurfaceClass*>(other)->Get_Description(osd);

    RECT src;
    src.left=srcx;
    src.right=srcx+width;
    src.top=srcy;
    src.bottom=srcy+height;

    if (src.right>int(osd.Width)) src.right=int(osd.Width);
    if (src.bottom>int(osd.Height)) src.bottom=int(osd.Height);

    if (sd.Format==osd.Format && sd.Width==osd.Width && sd.Height==osd.Height)
    {
        POINT dst;
        dst.x=dstx;
        dst.y=dsty;
        DX8Wrapper::_Copy_DX8_Rects(other->D3DSurface,&src,1,surface.D3DSurface,&dst);
    }
    else
    {
        RECT dest;
        dest.left=dstx;
        dest.right=dstx+width;
        dest.top=dsty;
        dest.bottom=dsty+height;

        if (dest.right>int(sd.Width)) dest.right=int(sd.Width);
        if (dest.bottom>int(sd.Height)) dest.bottom=int(sd.Height);

        DX8_ErrorCode(D3DXLoadSurfaceFromSurface(surface.D3DSurface,nullptr,&dest,other->D3DSurface,nullptr,&src,D3DX_FILTER_NONE,0));
    }
}

void DX8_RENDERER::Stretch_Copy_Surface(SurfaceClass & surface, unsigned int dstx, unsigned int dsty, unsigned int dstwidth, unsigned int dstheight,
                                    unsigned int srcx, unsigned int srcy, unsigned int srcwidth, unsigned int srcheight, const SurfaceClass * other)
{
#if defined(GENONLINE)
    // Check if either D3D surface is invalid
    if (surface.D3DSurface == NULL || other->D3DSurface == NULL) {
        return;
    }

#endif
    SurfaceClass::SurfaceDescription sd,osd;
    surface.Get_Description(sd);
    const_cast <SurfaceClass*>(other)->Get_Description(osd);

    RECT src;
    src.left=srcx;
    src.right=srcx+srcwidth;
    src.top=srcy;
    src.bottom=srcy+srcheight;

    RECT dest;
    dest.left=dstx;
    dest.right=dstx+dstwidth;
    dest.top=dsty;
    dest.bottom=dsty+dstheight;

    DX8_ErrorCode(D3DXLoadSurfaceFromSurface(surface.D3DSurface,nullptr,&dest,other->D3DSurface,nullptr,&src,D3DX_FILTER_TRIANGLE ,0));
}

void DX8_RENDERER::Find_Surface_Bounding_Box(SurfaceClass & surface, Vector2i * min, Vector2i * max)
{
#if defined(GENONLINE)
    // Check if the D3D surface is valid
    if (surface.D3DSurface == NULL) {
        return;
    }

#endif
    SurfaceClass::SurfaceDescription sd;
    surface.Get_Description(sd);

    WWASSERT(Has_Alpha(sd.Format));

    int alphabits=Alpha_Bits(sd.Format);
    int mask=0;
    switch (alphabits)
    {
    case 1: mask=1;
        break;
    case 4: mask=0xf;
        break;
    case 8: mask=0xff;
        break;
    }

    D3DLOCKED_RECT lock_rect;
    ::ZeroMemory(&lock_rect, sizeof(D3DLOCKED_RECT));
    RECT rect;
    ::ZeroMemory(&rect, sizeof(RECT));

    rect.bottom=max->J;
    rect.top=min->J;
    rect.left=min->I;
    rect.right=max->I;

    DX8_ErrorCode(surface.D3DSurface->LockRect(&lock_rect,&rect,D3DLOCK_READONLY));

    int x,y;
    unsigned int size=::Get_Bytes_Per_Pixel(sd.Format);
    Vector2i realmin=*max;
    Vector2i realmax=*min;

    // the assumption here is that whenever a pixel has alpha it's in the MSB
    for (y = min->J; y < max->J; y++) {
        for (x = min->I; x < max->I; x++) {

            // HY - this is not endian safe
            unsigned char *alpha=(unsigned char*) ((uintptr_t)lock_rect.pBits+(y-min->J)*lock_rect.Pitch+(x-min->I)*size);
            unsigned char myalpha=alpha[size-1];
            myalpha=(myalpha>>(8-alphabits)) & mask;
            if (myalpha) {
                realmin.I = std::min(x, realmin.I);
                realmax.I = std::max(x, realmax.I);
                realmin.J = std::min(y, realmin.J);
                realmax.J = std::max(y, realmax.J);
            }
        }
    }

    DX8_ErrorCode(surface.D3DSurface->UnlockRect());

    *max=realmax;
    *min=realmin;
}

bool DX8_RENDERER::Is_Surface_Transparent_Column(SurfaceClass & surface, unsigned int column)
{
#if defined(GENONLINE)
    // Check if the D3D surface is valid
    if (surface.D3DSurface == NULL) {
        return true;
    }

#endif
    SurfaceClass::SurfaceDescription sd;
    surface.Get_Description(sd);

    WWASSERT(column<sd.Width);
    WWASSERT(Has_Alpha(sd.Format));

    int alphabits=Alpha_Bits(sd.Format);
    int mask=0;
    switch (alphabits)
    {
    case 1: mask=1;
        break;
    case 4: mask=0xf;
        break;
    case 8: mask=0xff;
        break;
    }

    unsigned int size=::Get_Bytes_Per_Pixel(sd.Format);

    D3DLOCKED_RECT lock_rect;
    ::ZeroMemory(&lock_rect, sizeof(D3DLOCKED_RECT));
    RECT rect;
    ::ZeroMemory(&rect, sizeof(RECT));

    rect.bottom=sd.Height;
    rect.top=0;
    rect.left=column;
    rect.right=column+1;

    DX8_ErrorCode(surface.D3DSurface->LockRect(&lock_rect,&rect,D3DLOCK_READONLY));

    int y;

    // the assumption here is that whenever a pixel has alpha it's in the MSB
    for (y = 0; y < (int) sd.Height; y++)
    {
        // HY - this is not endian safe
        unsigned char *alpha=(unsigned char*) ((uintptr_t)lock_rect.pBits+y*lock_rect.Pitch);
        unsigned char myalpha=alpha[size-1];
        myalpha=(myalpha>>(8-alphabits)) & mask;
        if (myalpha) {
            DX8_ErrorCode(surface.D3DSurface->UnlockRect());
            return false;
        }
    }

    DX8_ErrorCode(surface.D3DSurface->UnlockRect());
    return true;
}

bool DX8_RENDERER::Is_Surface_Monochrome(SurfaceClass & surface)
{
#if defined(GENONLINE)
    // Check if the D3D surface is valid
    if (surface.D3DSurface == NULL) {
        return false;
    }

#endif
    unsigned int x,y;
    SurfaceClass::SurfaceDescription sd;
    surface.Get_Description(sd);
    bool is_compressed = false;

    switch (sd.Format)
    {
        // these formats are always monochrome
        case WW3D_FORMAT_A8L8:
        case WW3D_FORMAT_A8:
        case WW3D_FORMAT_L8:
        case WW3D_FORMAT_A4L4:
            return true;
        break;
        // these formats cannot be determined to be monochrome or not
        case WW3D_FORMAT_UNKNOWN:
        case WW3D_FORMAT_A8P8:
        case WW3D_FORMAT_P8:
        case WW3D_FORMAT_U8V8:		// Bumpmap
        case WW3D_FORMAT_L6V5U5:	// Bumpmap
        case WW3D_FORMAT_X8L8V8U8:	// Bumpmap
            return false;
        break;
        // these formats need decompression first
        case WW3D_FORMAT_DXT1:
        case WW3D_FORMAT_DXT2:
        case WW3D_FORMAT_DXT3:
        case WW3D_FORMAT_DXT4:
        case WW3D_FORMAT_DXT5:
            is_compressed = true;
        break;
    }

    // if it's in some compressed texture format, be sure to decompress first
    if (is_compressed) {
        WW3DFormat new_format = Get_Valid_Texture_Format(sd.Format, false);
        SurfaceClass *new_surf = NEW_REF( SurfaceClass, (sd.Width, sd.Height, new_format) );
        new_surf->Copy(0, 0, 0, 0, sd.Width, sd.Height, &surface);
        bool result = new_surf->Is_Monochrome();
        REF_PTR_RELEASE(new_surf);
        return result;
    }

    int pitch,size;

    size=::Get_Bytes_Per_Pixel(sd.Format);
    unsigned char *bits=(unsigned char*) surface.Lock(&pitch);

    Vector3 rgb;
    bool mono=true;

    for (y=0; y<sd.Height; y++)
    {
        for (x=0; x<sd.Width; x++)
        {
            Convert_Pixel(rgb,sd,&bits[x*size]);
            mono&=(rgb.X==rgb.Y);
            mono&=(rgb.X==rgb.Z);
            mono&=(rgb.Z==rgb.Y);
            if (!mono)
            {
                surface.Unlock();
                return false;
            }
        }
        bits+=pitch;
    }

    surface.Unlock();

    return true;
}

void DX8_RENDERER::Set_Z_Bias(int bias)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ZBIAS, static_cast<unsigned>(bias));
}

void DX8_RENDERER::Set_Shade_Mode(RenderShade mode)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_SHADEMODE, To_D3D_Shade_Mode(mode));
}

RenderColorWriteMask DX8_RENDERER::Get_Color_Write_Mask()
{
    IDirect3DDevice8 * device = DX8Wrapper::_Get_D3D_Device8();
    if (device != nullptr)
    {
        DWORD value = 0;
        if (SUCCEEDED(device->GetRenderState(D3DRS_COLORWRITEENABLE, &value)))
        {
            return value;
        }
    }
    return DX8Wrapper::Get_DX8_Render_State(D3DRS_COLORWRITEENABLE);
}

bool DX8_RENDERER::Supports_Color_Write_Mask()
{
    if (!DX8Wrapper::Get_Current_Caps()) {
        return false;
    }
    return (DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps().PrimitiveMiscCaps & D3DPMISCCAPS_COLORWRITEENABLE) != 0;
}

void DX8_RENDERER::Set_Lighting_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_LIGHTING, enable ? TRUE : FALSE);
}

void DX8_RENDERER::Set_Texture_Factor(unsigned argb)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_TEXTUREFACTOR, argb);
}

void DX8_RENDERER::Set_Projected_Texture_Transform_Count(unsigned stage, unsigned coord_count)
{
    const unsigned flags = coord_count == 0 ? D3DTTFF_DISABLE : coord_count;
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXTURETRANSFORMFLAGS, flags | D3DTTFF_PROJECTED);
}

void DX8_RENDERER::Set_Texture_Address_U(unsigned stage, RenderTextureAddress u)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, To_D3D_Texture_Address(u));
}

void DX8_RENDERER::Set_Texture_Address_V(unsigned stage, RenderTextureAddress v)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, To_D3D_Texture_Address(v));
}

void DX8_RENDERER::Set_Texture_Address_Mode(unsigned stage, RenderTextureAddress u, RenderTextureAddress v)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, To_D3D_Texture_Address(u));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, To_D3D_Texture_Address(v));
}

void DX8_RENDERER::Set_Texture_Address_Mode(unsigned stage, RenderTextureAddress u, RenderTextureAddress v, RenderTextureAddress w)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, To_D3D_Texture_Address(u));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, To_D3D_Texture_Address(v));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSW, To_D3D_Texture_Address(w));
}

void DX8_RENDERER::Set_Texture_Border_Color(unsigned stage, unsigned argb)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_BORDERCOLOR, argb);
}

void DX8_RENDERER::Set_Texture_Sample_Filter(unsigned stage,
                                           RenderTextureFilter min_filter,
                                           RenderTextureFilter mag_filter,
                                           RenderTextureFilter mip_filter)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MINFILTER, To_D3D_Texture_Filter(min_filter));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAGFILTER, To_D3D_Texture_Filter(mag_filter));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MIPFILTER, To_D3D_Texture_Filter(mip_filter));
}

void DX8_RENDERER::Set_Texture_Min_Mag_Filter(unsigned stage,
                                            RenderTextureFilter min_filter,
                                            RenderTextureFilter mag_filter)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MINFILTER, To_D3D_Texture_Filter(min_filter));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAGFILTER, To_D3D_Texture_Filter(mag_filter));
}

void DX8_RENDERER::Set_Texture_Mip_Filter(unsigned stage, RenderTextureFilter mip_filter)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MIPFILTER, To_D3D_Texture_Filter(mip_filter));
}

void DX8_RENDERER::Set_Texture_Max_Anisotropy(unsigned stage, unsigned max_anisotropy)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAXANISOTROPY, max_anisotropy);
}

void DX8_RENDERER::Set_Texture_Bump_Env_Matrix(unsigned stage,
                                             float m00,
                                             float m01,
                                             float m10,
                                             float m11)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_BUMPENVMAT00, FloatAsDword(m00));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_BUMPENVMAT01, FloatAsDword(m01));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_BUMPENVMAT10, FloatAsDword(m10));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_BUMPENVMAT11, FloatAsDword(m11));
}

void DX8_RENDERER::Set_Texture_Color_Operation(unsigned stage, RenderTextureOp op)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_COLOROP, To_D3D_Texture_Op(op));
}

void DX8_RENDERER::Set_Texture_Alpha_Operation(unsigned stage, RenderTextureOp op)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ALPHAOP, To_D3D_Texture_Op(op));
}

void DX8_RENDERER::Set_Texture_Color_Argument(unsigned stage,
                                            unsigned argument_index,
                                            RenderTextureArg arg)
{
    static const D3DTEXTURESTAGESTATETYPE states[] = {
        D3DTSS_COLORARG0,
        D3DTSS_COLORARG1,
        D3DTSS_COLORARG2,
    };
    if (argument_index >= sizeof(states) / sizeof(states[0]))
    {
        return;
    }

    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, states[argument_index], To_D3D_Texture_Arg(arg));
}

void DX8_RENDERER::Set_Texture_Alpha_Argument(unsigned stage,
                                            unsigned argument_index,
                                            RenderTextureArg arg)
{
    static const D3DTEXTURESTAGESTATETYPE states[] = {
        D3DTSS_ALPHAARG0,
        D3DTSS_ALPHAARG1,
        D3DTSS_ALPHAARG2,
    };
    if (argument_index >= sizeof(states) / sizeof(states[0]))
    {
        return;
    }

    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, states[argument_index], To_D3D_Texture_Arg(arg));
}

void DX8_RENDERER::Set_Cull_Mode(RenderCull mode)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_CULLMODE, static_cast<unsigned>(mode));
}

RenderCull DX8_RENDERER::Get_Cull_Mode()
{
    return static_cast<RenderCull>(DX8Wrapper::Get_DX8_Render_State(D3DRS_CULLMODE));
}

void DX8_RENDERER::Set_Point_Sprite_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSPRITEENABLE, enable ? TRUE : FALSE);
}

void DX8_RENDERER::Set_Point_Scale_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSCALEENABLE, enable ? TRUE : FALSE);
}

void DX8_RENDERER::Set_Point_Size(float size, float min_size, float max_size)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSIZE, FloatAsDword(size));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSIZE_MIN, FloatAsDword(min_size));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSIZE_MAX, FloatAsDword(max_size));
}

void DX8_RENDERER::Set_Point_Scale(float a, float b, float c)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSCALE_A, FloatAsDword(a));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSCALE_B, FloatAsDword(b));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSCALE_C, FloatAsDword(c));
}

void DX8_RENDERER::Set_Fog_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, enable ? TRUE : FALSE);
}

bool DX8_RENDERER::Get_Fog_Enable()
{
    return DX8Wrapper::Get_Fog_Enable();
}

void DX8_RENDERER::Set_Fog_Color(unsigned argb)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGCOLOR, argb);
}

unsigned DX8_RENDERER::Get_Fog_Color()
{
    return DX8Wrapper::Get_Fog_Color();
}

void DX8_RENDERER::Set_Specular_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_SPECULARENABLE, enable ? TRUE : FALSE);
}

void DX8_RENDERER::Set_Patch_Segments(float level)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_PATCHSEGMENTS, FloatAsDword(level));
}

bool DX8_RENDERER::Is_Triangle_Draw_Enabled()
{
    return DX8Wrapper::_Is_Triangle_Draw_Enabled();
}

void DX8_RENDERER::Set_Triangle_Draw_Enabled(bool enable)
{
    DX8Wrapper::_Enable_Triangle_Draw(enable);
}

bool DX8_RENDERER::Create_Vertex_Shader(const unsigned int * declaration,
                                      const unsigned int * shader,
                                      unsigned int usage,
                                      DWORD * handle)
{
    if (handle == nullptr) {
        return false;
    }

    DWORD dx_handle = 0;
    HRESULT hr = DX8Wrapper::_Get_D3D_Device8()->CreateVertexShader(
        reinterpret_cast<const DWORD *>(declaration),
        reinterpret_cast<const DWORD *>(shader),
        &dx_handle,
        static_cast<DWORD>(usage));
    if (FAILED(hr)) {
        return false;
    }

    *handle = static_cast<DWORD>(dx_handle);
    return true;
}

bool DX8_RENDERER::Create_Pixel_Shader(const unsigned int * shader,
                                     DWORD * handle)
{
    if (handle == nullptr) {
        return false;
    }

    DWORD dx_handle = 0;
    HRESULT hr = DX8Wrapper::_Get_D3D_Device8()->CreatePixelShader(
        reinterpret_cast<const DWORD *>(shader),
        &dx_handle);
    if (FAILED(hr)) {
        return false;
    }

    *handle = static_cast<DWORD>(dx_handle);
    return true;
}

void DX8_RENDERER::Delete_Vertex_Shader(DWORD vertex_shader)
{
    DX8Wrapper::_Get_D3D_Device8()->DeleteVertexShader(static_cast<DWORD>(vertex_shader));
}

void DX8_RENDERER::Delete_Pixel_Shader(DWORD pixel_shader)
{
    DX8Wrapper::_Get_D3D_Device8()->DeletePixelShader(static_cast<DWORD>(pixel_shader));
}

void DX8_RENDERER::Set_Vertex_Shader(DWORD vertex_shader)
{
    DX8Wrapper::Set_Vertex_Shader(static_cast<DWORD>(vertex_shader));
}

void DX8_RENDERER::Set_Pixel_Shader(DWORD pixel_shader)
{
    DX8Wrapper::Set_Pixel_Shader(static_cast<DWORD>(pixel_shader));
}

void DX8_RENDERER::Set_Pixel_Shader_Raw(DWORD pixel_shader)
{
    DX8Wrapper::_Get_D3D_Device8()->SetPixelShader(static_cast<DWORD>(pixel_shader));
}

void DX8_RENDERER::Set_Vertex_Shader_Constant(int reg, const void * data, int count)
{
    DX8Wrapper::_Get_D3D_Device8()->SetVertexShaderConstant(reg, data, count);
}

void DX8_RENDERER::Set_Pixel_Shader_Constant(int reg, const void * data, int count)
{
    DX8Wrapper::_Get_D3D_Device8()->SetPixelShaderConstant(reg, data, count);
}

void DX8_RENDERER::Set_Legacy_Render_State(unsigned state, unsigned value)
{
    DX8Wrapper::Set_DX8_Render_State(static_cast<D3DRENDERSTATETYPE>(state), value);
}

void DX8_RENDERER::Set_Legacy_Texture_Stage_State(unsigned stage, unsigned state, unsigned value)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(state), value);
}

void DX8_RENDERER::Set_Legacy_Transform(unsigned transform, const _D3DMATRIX & m)
{
    DX8Wrapper::_Set_DX8_Transform(static_cast<D3DTRANSFORMSTATETYPE>(transform), m);
}

void DX8_RENDERER::Get_Legacy_Transform(unsigned transform, _D3DMATRIX & m)
{
    DX8Wrapper::_Get_DX8_Transform(static_cast<D3DTRANSFORMSTATETYPE>(transform), m);
}

void DX8_RENDERER::Set_Render_State_Raw(unsigned state, unsigned value)
{
    DX8Wrapper::_Get_D3D_Device8()->SetRenderState(static_cast<D3DRENDERSTATETYPE>(state), value);
}

void DX8_RENDERER::Record_Main_Thread()
{
}

unsigned DX8_RENDERER::Get_Main_Thread_ID()
{
    return DX8Wrapper::_Get_Main_Thread_ID();
}

unsigned DX8_RENDERER::Get_Render_State_Raw(unsigned state)
{
    DWORD value;
    DX8Wrapper::_Get_D3D_Device8()->GetRenderState(static_cast<D3DRENDERSTATETYPE>(state), &value);
    return value;
}

void DX8_RENDERER::Set_Texture_Stage_State_Raw(unsigned stage, unsigned state, unsigned value)
{
    DX8Wrapper::_Get_D3D_Device8()->SetTextureStageState(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(state), value);
}

void DX8_RENDERER::Set_Transform_Raw(RenderTransform transform, const Matrix4x4 & m)
{
    D3DMATRIX dxm = To_D3DMATRIX(m);
    DX8Wrapper::_Get_D3D_Device8()->SetTransform(To_D3D_Transform(transform), &dxm);
}

void DX8_RENDERER::Set_Transform_Raw(RenderTransform transform, const Matrix3D & m)
{
    D3DMATRIX dxm = To_D3DMATRIX(m);
    DX8Wrapper::_Get_D3D_Device8()->SetTransform(To_D3D_Transform(transform), &dxm);
}

bool DX8_RENDERER::Has_Shader_Pipeline()
{
    return false;
}

bool DX8_RENDERER::Supports_Hardware_Transform_And_Lighting()
{
    return DX8Wrapper::Get_Current_Caps()->Support_TnL();
}

bool DX8_RENDERER::Supports_Instancing()
{
    return false;
}

bool DX8_RENDERER::Requires_Delayed_Object_Shroud_Pass()
{
    return false;
}

bool DX8_RENDERER::Needs_Thin_Strip_UV_Fixup()
{
    return false;
}

unsigned int DX8_RENDERER::Get_Default_Skin_Diffuse()
{
    return 0;
}

RenderTextureLimits DX8_RENDERER::Get_Texture_Limits()
{
    const D3DCAPS8 & caps = DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps();
    RenderTextureLimits limits;
    limits.max_width = caps.MaxTextureWidth;
    limits.max_height = caps.MaxTextureHeight;
    limits.max_volume_extent = caps.MaxVolumeExtent;
    limits.max_aspect_ratio = caps.MaxTextureAspectRatio;
    return limits;
}

void DX8_RENDERER::Draw_Screen_Multiply_Quad(unsigned color, int x, int y, int width, int height)
{
}

bool DX8_RENDERER::Capture_Back_Buffer_RGBA(unsigned int display_width, unsigned int display_height, unsigned int image_size,
                                        unsigned char * output_pixels, unsigned int output_capacity,
                                        unsigned int * output_width, unsigned int * output_height)
{
    return false;
}

bool DX8_RENDERER::Request_Native_Screen_Shot(const char * path)
{
    return false;
}

bool DX8_RENDERER::Request_Screen_Shot_Pixels(ScreenShotPixelsCallback callback, void * context)
{
    return false;
}

void DX8_RENDERER::Begin_Effect_Overlay()
{
}

void DX8_RENDERER::End_Effect_Overlay()
{
}

bool DX8_RENDERER::Begin_Smudge_Distortion(float tactical_width_fraction, float tactical_height_fraction)
{
    return false;
}

void DX8_RENDERER::End_Smudge_Distortion()
{
}

void DX8_RENDERER::Begin_Water_Overlay()
{
}

void DX8_RENDERER::End_Water_Overlay()
{
}

void DX8_RENDERER::Set_Grayscale_Mode(bool enable)
{
}

bool DX8_RENDERER::Supports_Asm_Pixel_Shaders()
{
    return true;
}

unsigned int DX8_RENDERER::Road_Texture_Mip_Levels()
{
    return MIP_LEVELS_3;
}

bool DX8_RENDERER::Supports_Water_Reflection()
{
    return true;
}

bool DX8_RENDERER::Supports_Smudge_Distortion()
{
    return false;
}

bool DX8_RENDERER::Supports_Native_Screen_Shot()
{
    return false;
}

void DX8_RENDERER::Set_Present_Device_Options(bool d3d9ex, bool borderless)
{
#if defined(GENONLINE)
    DX8Wrapper::Set_GenOnline_Render_Backend(d3d9ex, borderless);
#endif
}

void DX8_RENDERER::Set_Present_Borderless(bool borderless)
{
#if defined(GENONLINE)
    DX8Wrapper::Set_GenOnline_Borderless(borderless);
#endif
}

bool DX8_RENDERER::Is_Present_Borderless()
{
#if defined(GENONLINE)
    return DX8Wrapper::Is_GenOnline_Borderless();
#else
    return false;
#endif
}

void DX8_RENDERER::Set_Present_VSync(bool vsync)
{
#if defined(GENONLINE)
    DX8Wrapper::Set_GenOnline_VSync(vsync);
#endif
}

bool DX8_RENDERER::Is_Present_VSync()
{
    return static_cast<long>(DX8Wrapper::Get_Swap_Interval()) != (long)D3DPRESENT_INTERVAL_IMMEDIATE;
}

void DX8_RENDERER::Set_Present_MSAA_Level(unsigned int level)
{
#if defined(GENONLINE)
    DX8Wrapper::Set_GenOnline_MSAA(static_cast<D3DMULTISAMPLE_TYPE>(level));
#endif
}

bool DX8_RENDERER::Is_Present_D3D8_Fallback()
{
#if defined(GENONLINE)
    return DX8Wrapper::Is_GenOnline_D3D8_Fallback();
#else
    return false;
#endif
}

bool DX8_RENDERER::Supports_Windowed_Gamma()
{
#if defined(GENONLINE)
    return DX8Wrapper::Is_GenOnline_Shader_Gamma();
#else
    return false;
#endif
}

void DX8_RENDERER::Copy_Render_Target_To_Texture(TextureClass * dst_texture, TextureClass * src_render_target)
{
}

void DX8_RENDERER::Copy_Surface(SurfaceClass * dst_surface, SurfaceClass * src_surface, unsigned int width, unsigned int height)
{
    DX8Wrapper::_Copy_DX8_Rects(src_surface->Peek_D3D_Surface(), nullptr, 0, dst_surface->Peek_D3D_Surface(), nullptr);
}

void DX8_RENDERER::Begin_Sorted_Batch_Pass()
{
}

void DX8_RENDERER::End_Sorted_Batch_Pass()
{
}

#if defined(GENONLINE)
// GenOnline @performance bobtista 22/12/2026 D3D draws every sorted node with its captured view and world and the current projection.
bool DX8_RENDERER::Get_Sorted_Reorder_Projection(Matrix4x4 & projection)
{
    Get_Transform(RenderTransform_Projection, projection);
    return true;
}

void DX8_RENDERER::Get_Sorted_Reorder_Node(const RenderSortedBatchState & state, bool & screen_box, bool & additive)
{
    screen_box = true;
    additive = true;
}
#endif

void DX8_RENDERER::Set_Mesh_Render_Active(bool active)
{
}

void DX8_RENDERER::Set_Point_Group_Render_Active(bool active)
{
}

void DX8_RENDERER::Set_Streak_Render_Active(bool active)
{
}

bool DX8_RENDERER::Submit_Rigid_Packet(int index_base_offset, unsigned int start_index, unsigned int primitive_count,
                                   unsigned int min_vertex_index, unsigned int vertex_count, bool triangle_strip)
{
    return false;
}

bool DX8_RENDERER::Begin_Instanced_Batch(unsigned int max_instances)
{
    return false;
}

void DX8_RENDERER::Add_Instance(const Matrix3D & world)
{
}

void DX8_RENDERER::Submit_Instanced_Batch(unsigned int start_index, unsigned int polygon_count,
                                      unsigned int min_vertex_index, unsigned int vertex_count)
{
}

void DX8_RENDERER::Draw_Terrain(const RenderTerrainDraw & terrain, VertexBufferClass * const * vertex_buffers, unsigned int vertex_buffer_count,
                            unsigned int polygon_count, unsigned int vertex_count)
{
}

void DX8_RENDERER::Draw_Road(const RenderRoadDraw & road, unsigned int start_index, unsigned int polygon_count,
                         unsigned int min_vertex_index, unsigned int vertex_count)
{
}

void DX8_RENDERER::Create_Effect_Resources(bool allow_pixel_shaders)
{
}

void DX8_RENDERER::Release_Effect_Resources()
{
}

bool DX8_RENDERER::Draw_Water(const RenderWaterDraw & water, unsigned int start_index, unsigned int polygon_count,
                          unsigned int min_vertex_index, unsigned int vertex_count)
{
    return false;
}

void DX8_RENDERER::Set_Projected_Decal_Mode(RenderProjectedDecal mode)
{
}

void DX8_RENDERER::Set_Shadow_Volume_Shader_Active(bool active)
{
}

void DX8_RENDERER::Apply_Stencil_Shadow_Darken(unsigned shadow_color, unsigned stencil_read_mask, unsigned stencil_ref,
                                           int x, int y, int width, int height)
{
}

void DX8_RENDERER::Set_Texture_Clamp_Mode(unsigned stage, bool clamp_u, bool clamp_v)
{
}

void DX8_RENDERER::Clear_Texture_Transform(unsigned stage)
{
}

void DX8_RENDERER::Set_World_Texture_Projection(unsigned stage, const RenderWorldProjection & projection)
{
}

void DX8_RENDERER::Clear_Texture_Projection(unsigned stage)
{
}

void DX8_RENDERER::Override_Terrain_Blend(bool enable)
{
}

void DX8_RENDERER::Override_Alpha_Blend_Enable(bool enable)
{
}

void DX8_RENDERER::Override_Blend(RenderBlend src, RenderBlend dest)
{
}

void DX8_RENDERER::Override_Alpha_Test(bool enable, unsigned ref, RenderCompare compare)
{
}

void DX8_RENDERER::Override_Texcoord_Index(unsigned stage, unsigned uv_index)
{
}

void DX8_RENDERER::Set_Shroud_Texture_Pass_Active(bool active, unsigned stage)
{
}

void DX8_RENDERER::Set_Shroud_Texture_Params(float offset_x, float offset_y, float scale_x, float scale_y)
{
}

void DX8_RENDERER::Set_Object_Shroud_Texture_Pass_Active(bool active)
{
}

void DX8_RENDERER::Set_Object_Shroud_Alpha_Mask_Texture(TextureBaseClass * texture)
{
}

void DX8_RENDERER::Capture_Shroud_Texture(TextureClass * dst_texture, const void * pixel_data, unsigned dst_width, unsigned dst_height,
                                      unsigned src_width, unsigned src_height, unsigned src_x, unsigned src_y,
                                      unsigned dst_x, unsigned dst_y, unsigned pitch, WW3DFormat format, unsigned border_pixel)
{
}

void DX8_RENDERER::Set_Cloud_Shadow_Params(bool enable, float scroll_x, float scroll_y, float stretch, TextureClass * cloud_texture)
{
}

void DX8_RENDERER::Set_Tree_Vertex_Shader_Active(bool active)
{
}

void DX8_RENDERER::Set_Tree_Texture_Coords()
{
    DX8Wrapper::_Get_D3D_Device8()->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    DX8Wrapper::_Get_D3D_Device8()->SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
    DX8Wrapper::_Get_D3D_Device8()->SetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
}

void DX8_RENDERER::Set_Tree_Shader_Constants(const float sway_table[11][4], const float shroud_offset[4], const float shroud_scale[4])
{
}

bool DX8_RENDERER::Load_Legacy_Shader(const char * path, const unsigned int * declaration, unsigned int usage, RenderShaderKind kind, DWORD * handle)
{
    return false;
}

void DX8_RENDERER::Invalidate_Cached_Texture(TextureBaseClass * texture)
{
}

void DX8_RENDERER::Release_Cached_Texture(TextureBaseClass * texture)
{
}

RenderResource DX8_RENDERER::Create_Texture(const TextureDesc & desc)
{
    return kInvalidRenderResource;
}

void DX8_RENDERER::Create_Vertex_Buffer(DX8VertexBufferClass * vb, unsigned int usage)
{
    unsigned usage_flags=
        D3DUSAGE_WRITEONLY|
        ((usage&DX8VertexBufferClass::USAGE_DYNAMIC) ? D3DUSAGE_DYNAMIC : 0)|
        ((usage&DX8VertexBufferClass::USAGE_NPATCHES) ? D3DUSAGE_NPATCHES : 0)|
        ((usage&DX8VertexBufferClass::USAGE_SOFTWAREPROCESSING) ? D3DUSAGE_SOFTWAREPROCESSING : 0);
    // New Code
    if (!Supports_Hardware_Transform_And_Lighting())
    {
        usage_flags|=D3DUSAGE_SOFTWAREPROCESSING;
    }

    IDirect3DVertexBuffer8 * vertex_buffer = nullptr;
    HRESULT ret=DX8Wrapper::_Get_D3D_Device8()->CreateVertexBuffer(
        vb->FVF_Info().Get_FVF_Size()*vb->Get_Vertex_Count(),
        usage_flags,
        vb->FVF_Info().Get_FVF(),
        (usage&DX8VertexBufferClass::USAGE_DYNAMIC) ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED,
        &vertex_buffer);
    if (SUCCEEDED(ret))
    {
        vb->Set_DX8_Vertex_Buffer(vertex_buffer);
        return;
    }

    WWDEBUG_SAY(("Vertex buffer creation failed, trying to release assets..."));

    // Vertex buffer creation failed, so try releasing least used textures and flushing the mesh cache.

    // Free all textures that haven't been used in the last 5 seconds
    TextureClass::Invalidate_Old_Unused_Textures(5000);

    // Invalidate the mesh cache
    WW3D::_Invalidate_Mesh_Cache();

    //@todo: Find some way to invalidate the textures too
    ret = DX8Wrapper::_Get_D3D_Device8()->ResourceManagerDiscardBytes(0);

    // Try again...
    ret=DX8Wrapper::_Get_D3D_Device8()->CreateVertexBuffer(
        vb->FVF_Info().Get_FVF_Size()*vb->Get_Vertex_Count(),
        usage_flags,
        vb->FVF_Info().Get_FVF(),
        (usage&DX8VertexBufferClass::USAGE_DYNAMIC) ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED,
        &vertex_buffer);
    vb->Set_DX8_Vertex_Buffer(vertex_buffer);

    if (SUCCEEDED(ret))
    {
        WWDEBUG_SAY(("...Vertex buffer creation successful"));
    }

    // If it still fails it is fatal
    DX8_ErrorCode(ret);

    /* Old Code
    DX8CALL(CreateVertexBuffer(
        FVF_Info().Get_FVF_Size()*VertexCount,
        usage_flags,
        FVF_Info().Get_FVF(),
        (usage&USAGE_DYNAMIC) ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED,
        &VertexBuffer));
    */
}

void DX8_RENDERER::Release_Vertex_Buffer(DX8VertexBufferClass * vb)
{
    vb->Get_DX8_Vertex_Buffer()->Release();
}

void DX8_RENDERER::Create_Index_Buffer(DX8IndexBufferClass * ib, unsigned int usage)
{
    unsigned usage_flags=
        D3DUSAGE_WRITEONLY|
        ((usage&DX8IndexBufferClass::USAGE_DYNAMIC) ? D3DUSAGE_DYNAMIC : 0)|
        ((usage&DX8IndexBufferClass::USAGE_NPATCHES) ? D3DUSAGE_NPATCHES : 0)|
        ((usage&DX8IndexBufferClass::USAGE_SOFTWAREPROCESSING) ? D3DUSAGE_SOFTWAREPROCESSING : 0);
    if (!Supports_Hardware_Transform_And_Lighting())
    {
        usage_flags|=D3DUSAGE_SOFTWAREPROCESSING;
    }

    IDirect3DIndexBuffer8 * index_buffer = nullptr;
    HRESULT ret=DX8Wrapper::_Get_D3D_Device8()->CreateIndexBuffer(
        sizeof(WORD)*ib->Get_Index_Count(),
        usage_flags,
        D3DFMT_INDEX16,
        (usage&DX8IndexBufferClass::USAGE_DYNAMIC) ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED,
        &index_buffer);

    if (SUCCEEDED(ret))
    {
        ib->Set_DX8_Index_Buffer(index_buffer);
        return;
    }

    WWDEBUG_SAY(("Index buffer creation failed, trying to release assets..."));

    // Index buffer creation failed, so try releasing least used textures and flushing the mesh cache.

    // Free all textures that haven't been used in the last 5 seconds
    TextureClass::Invalidate_Old_Unused_Textures(5000);

    // Invalidate the mesh cache
    WW3D::_Invalidate_Mesh_Cache();

    // Try again...
    ret=DX8Wrapper::_Get_D3D_Device8()->CreateIndexBuffer(
        sizeof(WORD)*ib->Get_Index_Count(),
        usage_flags,
        D3DFMT_INDEX16,
        (usage&DX8IndexBufferClass::USAGE_DYNAMIC) ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED,
        &index_buffer);
    ib->Set_DX8_Index_Buffer(index_buffer);

    if (SUCCEEDED(ret))
    {
        WWDEBUG_SAY(("...Index buffer creation successful"));
    }

    // If it still fails it is fatal
    DX8_ErrorCode(ret);
}

void DX8_RENDERER::Release_Index_Buffer(DX8IndexBufferClass * ib)
{
    ib->Get_DX8_Index_Buffer()->Release();
}

void DX8_RENDERER::Destroy_Resource(RenderResource resource)
{
}

bool DX8_RENDERER::Requires_Legacy_Buffer_Resources()
{
    return true;
}

void DX8_RENDERER::Release_Texture(TextureBaseClass * texture)
{
}

void DX8_RENDERER::Invalidate_Texture(TextureBaseClass * texture)
{
}

bool DX8_RENDERER::Has_Texture_Data(TextureBaseClass * texture)
{
    return texture->Peek_D3D_Base_Texture() != nullptr;
}

bool DX8_RENDERER::Is_Missing_Texture(TextureBaseClass * texture)
{
    bool flag = false;
    IDirect3DBaseTexture8 *missing_texture = MissingTexture::_Get_Missing_Texture();

    if (texture->D3DTexture == missing_texture)
    {
        flag = true;
    }

    if (missing_texture)
    {
        missing_texture->Release();
    }

    return flag;
}

unsigned int DX8_RENDERER::Get_Texture_Priority(TextureBaseClass * texture)
{
    if (!texture->D3DTexture)
    {
        WWASSERT_PRINT(0, "Get_Priority: D3DTexture is null!");
        return 0;
    }

    return texture->D3DTexture->GetPriority();
}

unsigned int DX8_RENDERER::Set_Texture_Priority(TextureBaseClass * texture, unsigned int priority)
{
    if (!texture->D3DTexture)
    {
        WWASSERT_PRINT(0, "Set_Priority: D3DTexture is null!");
        return 0;
    }

    return texture->D3DTexture->SetPriority(priority);
}

SurfaceClass * DX8_RENDERER::Get_Texture_Surface_Level(const TextureClass * texture, unsigned int level)
{
    if (!texture->Peek_D3D_Texture())
    {
        WWASSERT_PRINT(0, "Get_Surface_Level: D3DTexture is null!");
        return nullptr;
    }

    IDirect3DSurface8 *d3d_surface = nullptr;
    DX8_ErrorCode(texture->Peek_D3D_Texture()->GetSurfaceLevel(level, &d3d_surface));
    SurfaceClass *surface = new SurfaceClass(d3d_surface);
    d3d_surface->Release();

    return surface;
}

bool DX8_RENDERER::Get_Texture_Level_Description(const TextureClass * texture, unsigned int level, WW3DFormat & format, unsigned int & width, unsigned int & height)
{
    return false;
}

unsigned DX8_RENDERER::Get_Texture_Memory_Usage(const TextureClass * texture)
{
    int size=0;
    if (!texture->Peek_D3D_Texture())
    {
        return 0;
    }
    for (unsigned i=0;i<texture->Peek_D3D_Texture()->GetLevelCount();++i)
    {
        D3DSURFACE_DESC desc;
        DX8_ErrorCode(texture->Peek_D3D_Texture()->GetLevelDesc(i,&desc));
        size+=desc.Size;
    }
    return size;
}

void DX8_RENDERER::Create_Procedural_Texture(TextureClass * texture, bool rendertarget)
{
    unsigned width=texture->Get_Width();
    unsigned height=texture->Get_Height();
    WW3DFormat format=texture->Get_Texture_Format();
    MipCountType mip_level_count=texture->MipLevelCount;
    TextureBaseClass::PoolType pool=texture->Get_Pool();

    D3DPOOL d3dpool=(D3DPOOL)0;
    switch(pool)
    {
    case TextureBaseClass::POOL_DEFAULT: d3dpool=D3DPOOL_DEFAULT; break;
    case TextureBaseClass::POOL_MANAGED: d3dpool=D3DPOOL_MANAGED; break;
    case TextureBaseClass::POOL_SYSTEMMEM: d3dpool=D3DPOOL_SYSTEMMEM; break;
    default: WWASSERT(0);
    }

    texture->Poke_Texture
    (
        DX8Wrapper::_Create_DX8_Texture
        (
            width,
            height,
            format,
            mip_level_count,
            d3dpool,
            rendertarget
        )
    );

    if (pool==TextureBaseClass::POOL_DEFAULT)
    {
        texture->Set_Dirty();
        DX8TextureTrackerClass *track=new DX8TextureTrackerClass
        (
            width,
            height,
            format,
            mip_level_count,
            texture,
            rendertarget
        );
        DX8TextureManagerClass::Add(track);
    }
}

void DX8_RENDERER::Create_Texture_From_Surface(TextureClass * texture, SurfaceClass * surface)
{
    MipCountType mip_level_count=texture->MipLevelCount;

    texture->Poke_Texture
    (
        DX8Wrapper::_Create_DX8_Texture
        (
            surface->Peek_D3D_Surface(),
            mip_level_count
        )
    );
}

void DX8_RENDERER::Create_Depth_Texture(ZTextureClass * texture)
{
    unsigned width=texture->Get_Width();
    unsigned height=texture->Get_Height();
    WW3DZFormat zformat=texture->Get_Texture_Format();
    MipCountType mip_level_count=texture->MipLevelCount;
    TextureBaseClass::PoolType pool=texture->Get_Pool();

    D3DPOOL d3dpool=(D3DPOOL)0;
    switch (pool)
    {
    case TextureBaseClass::POOL_DEFAULT: d3dpool=D3DPOOL_DEFAULT; break;
    case TextureBaseClass::POOL_MANAGED: d3dpool=D3DPOOL_MANAGED; break;
    case TextureBaseClass::POOL_SYSTEMMEM: d3dpool=D3DPOOL_SYSTEMMEM; break;
    default: WWASSERT(0);
    }

    texture->Poke_Texture
    (
        DX8Wrapper::_Create_DX8_ZTexture
        (
            width,
            height,
            zformat,
            mip_level_count,
            d3dpool
        )
    );

    if (pool==TextureBaseClass::POOL_DEFAULT)
    {
        texture->Set_Dirty();
        DX8ZTextureTrackerClass *track=new DX8ZTextureTrackerClass
        (
            width,
            height,
            zformat,
            mip_level_count,
            texture
        );
        DX8TextureManagerClass::Add(track);
    }
}

void DX8_RENDERER::Create_Cube_Texture(CubeTextureClass * texture, bool rendertarget)
{
    unsigned width=texture->Get_Width();
    unsigned height=texture->Get_Height();
    WW3DFormat format=texture->Get_Texture_Format();
    MipCountType mip_level_count=texture->MipLevelCount;
    TextureBaseClass::PoolType pool=texture->Get_Pool();

    D3DPOOL d3dpool=(D3DPOOL)0;
    switch(pool)
    {
    case TextureBaseClass::POOL_DEFAULT: d3dpool=D3DPOOL_DEFAULT; break;
    case TextureBaseClass::POOL_MANAGED: d3dpool=D3DPOOL_MANAGED; break;
    case TextureBaseClass::POOL_SYSTEMMEM: d3dpool=D3DPOOL_SYSTEMMEM; break;
    default: WWASSERT(0);
    }

    texture->Poke_Texture
    (
        DX8Wrapper::_Create_DX8_Cube_Texture
        (
            width,
            height,
            format,
            mip_level_count,
            d3dpool,
            rendertarget
        )
    );

    if (pool==TextureBaseClass::POOL_DEFAULT)
    {
        texture->Set_Dirty();
        DX8TextureTrackerClass *track=new DX8TextureTrackerClass
        (
            width,
            height,
            format,
            mip_level_count,
            texture,
            rendertarget
        );
        DX8TextureManagerClass::Add(track);
    }
}

void DX8_RENDERER::Create_Volume_Texture(VolumeTextureClass * texture, unsigned int depth, bool rendertarget)
{
    unsigned width=texture->Get_Width();
    unsigned height=texture->Get_Height();
    WW3DFormat format=texture->Get_Texture_Format();
    MipCountType mip_level_count=texture->MipLevelCount;
    TextureBaseClass::PoolType pool=texture->Get_Pool();

    D3DPOOL d3dpool=(D3DPOOL)0;
    switch(pool)
    {
    case TextureBaseClass::POOL_DEFAULT: d3dpool=D3DPOOL_DEFAULT; break;
    case TextureBaseClass::POOL_MANAGED: d3dpool=D3DPOOL_MANAGED; break;
    case TextureBaseClass::POOL_SYSTEMMEM: d3dpool=D3DPOOL_SYSTEMMEM; break;
    default: WWASSERT(0);
    }

    texture->Poke_Texture
    (
        DX8Wrapper::_Create_DX8_Volume_Texture
        (
            width,
            height,
            depth,
            format,
            mip_level_count,
            d3dpool
        )
    );

    if (pool==TextureBaseClass::POOL_DEFAULT)
    {
        texture->Set_Dirty();
        DX8TextureTrackerClass *track=new DX8TextureTrackerClass
        (
            width,
            height,
            format,
            mip_level_count,
            texture,
            rendertarget
        );
        DX8TextureManagerClass::Add(track);
    }
}

void DX8_RENDERER::Load_Texture_Thumbnail(TextureBaseClass * tc)
{
    // load thumbnail texture
    IDirect3DTexture8 *d3d_texture = TextureLoader::Load_Thumbnail(tc->Get_Full_Path(),tc->Get_HSV_Shift());

    // apply thumbnail to texture
    if (tc->Get_Asset_Type()==TextureBaseClass::TEX_REGULAR)
    {
        tc->Apply_New_Surface(d3d_texture, false);
    }

    // release our reference to thumbnail texture
    d3d_texture->Release();
    d3d_texture = nullptr;
}

bool DX8_RENDERER::Begin_Texture_Load(TextureLoadTaskClass * task, unsigned int mip_level_count)
{
    task->D3DTexture = DX8Wrapper::_Create_DX8_Texture
    (
        task->Width,
        task->Height,
        task->Format,
        (MipCountType)mip_level_count,
        D3DPOOL_MANAGED
    );

    // Texture creation can fail, e.g. when out of memory
    return task->D3DTexture != nullptr;
}

bool DX8_RENDERER::Has_Texture_Load_Target(TextureLoadTaskClass * task)
{
    return task->Peek_D3D_Texture() != nullptr;
}

void DX8_RENDERER::Lock_Texture_Load(TextureLoadTaskClass * task)
{
    task->MipLevelCount = task->D3DTexture->GetLevelCount();

    for (unsigned int i = 0; i < task->MipLevelCount; ++i)
    {
        D3DLOCKED_RECT locked_rect;
        DX8_ErrorCode
        (
            task->Peek_D3D_Texture()->LockRect
            (
                i,
                &locked_rect,
                nullptr,
                0
            )
        );
        task->LockedSurfacePtr[i] = (unsigned char *)locked_rect.pBits;
        task->LockedSurfacePitch[i] = locked_rect.Pitch;
    }
}

void DX8_RENDERER::Unlock_Texture_Load(TextureLoadTaskClass * task)
{
    for (unsigned int i = 0; i < task->MipLevelCount; ++i)
    {
        if (task->LockedSurfacePtr[i])
        {
            WWASSERT(ThreadClass::_Get_Current_Thread_ID() == DX8Wrapper::_Get_Main_Thread_ID());
            DX8_ErrorCode(task->Peek_D3D_Texture()->UnlockRect(i));
        }
        task->LockedSurfacePtr[i] = nullptr;
    }
}

void DX8_RENDERER::Apply_Texture_Load(TextureLoadTaskClass * task, bool initialize)
{
    WWASSERT(task->D3DTexture);

    // Verify that none of the mip levels are locked
    for (unsigned i=0;i<task->MipLevelCount;++i)
    {
        WWASSERT(task->LockedSurfacePtr[i]==nullptr);
    }

    task->Texture->Apply_New_Surface(task->D3DTexture, initialize);

    task->D3DTexture->Release();
    task->D3DTexture = nullptr;
}

void DX8_RENDERER::Load_Missing_Texture(TextureLoadTaskClass * task)
{
#if defined(GENONLINE)
    // GenOnline @feature arcticdolphin 02/12/2026 The release log names the textures that show the missing texture instead.
    static unsigned failures = 0;
    if (GenOnlineD3D8To9ShouldLogFailure(++failures))
    {
        DX8Wrapper::GenOnline_Log("[RENDER] texture %s shows the missing texture (failure %u)", task->Texture != nullptr ? task->Texture->Get_Full_Path().str() : "?", failures);
    }
#endif

    task->D3DTexture = MissingTexture::_Get_Missing_Texture();
}

void DX8_RENDERER::Release_Texture_Load(TextureLoadTaskClass * task)
{
}

bool DX8_RENDERER::Lock_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    IDirect3DSurface8 * surface_level = nullptr;
    D3DSURFACE_DESC surface_desc;
    D3DLOCKED_RECT locked_rect;
    DX8_ErrorCode(texture->Peek_D3D_Texture()->GetSurfaceLevel(level, &surface_level));
    DX8_ErrorCode(surface_level->GetDesc(&surface_desc));
    DX8_ErrorCode(surface_level->LockRect(&locked_rect, nullptr, 0));
    data.format = D3DFormat_To_WW3DFormat(surface_desc.Format);
    data.width = surface_desc.Width;
    data.height = surface_desc.Height;
    data.pitch = locked_rect.Pitch;
    data.data = static_cast<unsigned char *>(locked_rect.pBits);
    data.surface = surface_level;
    return true;
}

void DX8_RENDERER::Unlock_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    IDirect3DSurface8 * surface_level = static_cast<IDirect3DSurface8 *>(data.surface);
    surface_level->UnlockRect();
    surface_level->Release();
    data.data = nullptr;
    data.surface = nullptr;
}

bool DX8_RENDERER::Get_Texture_Level_Data(const TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    return false;
}

unsigned int DX8_RENDERER::Get_Texture_Level_Count(const TextureClass * texture)
{
    if (texture->Peek_D3D_Texture() == nullptr)
    {
        return 0;
    }
    return texture->Peek_D3D_Texture()->GetLevelCount();
}

bool DX8_RENDERER::Generate_Texture_Mip_Levels(TextureClass * texture)
{
    DX8_ErrorCode(D3DXFilterTexture(texture->Peek_D3D_Texture(), nullptr, 0, D3DX_FILTER_BOX));
    return true;
}

void DX8_RENDERER::Share_Texture_Data(TextureClass * texture, TextureClass * source)
{
    IDirect3DTexture8 * d3d_tex = source->Peek_D3D_Texture();
    texture->Set_D3D_Base_Texture(d3d_tex);
}

bool DX8_RENDERER::Supports_Texture_Level_Copy(const TextureClass * texture)
{
    return texture->Peek_D3D_Texture() != nullptr;
}

void DX8_RENDERER::Invalidate_Texture_Name(TextureBaseClass * texture)
{
}

bool DX8_RENDERER::Describe_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    IDirect3DSurface8 * surface_level = nullptr;
    D3DSURFACE_DESC surface_desc;
    DX8_ErrorCode(texture->Peek_D3D_Texture()->GetSurfaceLevel(level, &surface_level));
    DX8_ErrorCode(surface_level->GetDesc(&surface_desc));
    data.format = D3DFormat_To_WW3DFormat(surface_desc.Format);
    data.width = surface_desc.Width;
    data.height = surface_desc.Height;
    data.pitch = 0;
    data.data = nullptr;
    data.surface = surface_level;
    return true;
}

void DX8_RENDERER::Lock_Described_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    IDirect3DSurface8 * surface_level = static_cast<IDirect3DSurface8 *>(data.surface);
    D3DLOCKED_RECT locked_rect;
    DX8_ErrorCode(surface_level->LockRect(&locked_rect, nullptr, 0));
    data.pitch = locked_rect.Pitch;
    data.data = static_cast<unsigned char *>(locked_rect.pBits);
}

void DX8_RENDERER::Release_Described_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    IDirect3DSurface8 * surface_level = static_cast<IDirect3DSurface8 *>(data.surface);
    surface_level->Release();
    data.data = nullptr;
    data.surface = nullptr;
}

void DX8_RENDERER::Abandon_Described_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    // GenOnline @tweak bobtista 22/12/2026 The original updateFlat keeps the surface reference on its size mismatch return.
    data.surface = nullptr;
}

bool DX8_RENDERER::Lock_Texture_Level_Then_Describe(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    IDirect3DSurface8 * surface_level = nullptr;
    D3DSURFACE_DESC surface_desc;
    D3DLOCKED_RECT locked_rect;
    DX8_ErrorCode(texture->Peek_D3D_Texture()->GetSurfaceLevel(level, &surface_level));
    DX8_ErrorCode(surface_level->LockRect(&locked_rect, nullptr, 0));
    DX8_ErrorCode(surface_level->GetDesc(&surface_desc));
    data.format = D3DFormat_To_WW3DFormat(surface_desc.Format);
    data.width = surface_desc.Width;
    data.height = surface_desc.Height;
    data.pitch = locked_rect.Pitch;
    data.data = static_cast<unsigned char *>(locked_rect.pBits);
    data.surface = surface_level;
    return true;
}

void DX8_RENDERER::Unlock_Texture_Level_Checked(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    IDirect3DSurface8 * surface_level = static_cast<IDirect3DSurface8 *>(data.surface);
    DX8_ErrorCode(surface_level->UnlockRect());
    surface_level->Release();
    data.data = nullptr;
    data.surface = nullptr;
}

void DX8_RENDERER::Set_Texture_LOD(TextureClass * texture, unsigned int lod)
{
    if (texture->Peek_D3D_Texture())
    {
        texture->Peek_D3D_Texture()->SetLOD(lod);
    }
}

void DX8_RENDERER::Set_Texture_LOD_Checked(TextureClass * texture, unsigned int lod)
{
    if (texture->Peek_D3D_Texture())
    {
        DX8_ErrorCode(texture->Peek_D3D_Texture()->SetLOD(lod));
    }
}

void DX8_RENDERER::Set_Sorted_Texture_Array_Page(int page)
{
}

bool DX8_RENDERER::Submit_Sorted_Packet(const RenderSortedBatchState & packet, unsigned int start_index, unsigned int polygon_count,
                                    unsigned int vertex_count, int array_page)
{
    return false;
}

void DX8_RENDERER::Submit_Sorted_Draw(const DynamicVBAccessClass & dyn_vb, const DynamicIBAccessClass & dyn_ib,
                                  unsigned int polygon_count, unsigned int vertex_count)
{
}

void * DX8_RENDERER::Lock_Vertex_Buffer(VertexBufferClass * vb, unsigned int flags)
{
    unsigned char * vertices = nullptr;
    DX8_Assert();
    DX8_ErrorCode(static_cast<DX8VertexBufferClass*>(vb)->Get_DX8_Vertex_Buffer()->Lock(
        0,
        0,
        &vertices,
        flags));	//flags
    return vertices;
}

void * DX8_RENDERER::Lock_Vertex_Buffer_Range(VertexBufferClass * vb, unsigned int start_vertex, unsigned int vertex_count, unsigned int flags)
{
    unsigned char * vertices = nullptr;
    DX8_Assert();
    DX8_ErrorCode(static_cast<DX8VertexBufferClass*>(vb)->Get_DX8_Vertex_Buffer()->Lock(
        start_vertex*vb->FVF_Info().Get_FVF_Size(),
        vertex_count*vb->FVF_Info().Get_FVF_Size(),
        &vertices,
        flags));
    return vertices;
}

// GenOnline @fix bobtista 23/12/2026 Water tracks skip a strip when the lock fails, so a failed lock returns null without the error assert.
void * DX8_RENDERER::Try_Lock_Vertex_Buffer_Range(VertexBufferClass * vb, unsigned int start_vertex, unsigned int vertex_count, unsigned int flags)
{
    unsigned char * vertices = nullptr;
    if (static_cast<DX8VertexBufferClass*>(vb)->Get_DX8_Vertex_Buffer()->Lock(
        start_vertex*vb->FVF_Info().Get_FVF_Size(),
        vertex_count*vb->FVF_Info().Get_FVF_Size(),
        &vertices,
        flags) != D3D_OK)
    {
        return nullptr;
    }
    return vertices;
}

void DX8_RENDERER::Unlock_Vertex_Buffer(VertexBufferClass * vb, void * vertices)
{
    if (vb->Type() == BUFFER_TYPE_DX8)
    {
        DX8_Assert();
        DX8_ErrorCode(static_cast<DX8VertexBufferClass*>(vb)->Get_DX8_Vertex_Buffer()->Unlock());
    }
}

void DX8_RENDERER::Unlock_Vertex_Buffer_Range(VertexBufferClass * vb, void * vertices, unsigned int start_vertex, unsigned int vertex_count)
{
    Unlock_Vertex_Buffer(vb, vertices);
}

void * DX8_RENDERER::Lock_Index_Buffer(IndexBufferClass * ib, unsigned int flags)
{
    unsigned char * indices = nullptr;
    DX8_Assert();
    DX8_ErrorCode(static_cast<DX8IndexBufferClass*>(ib)->Get_DX8_Index_Buffer()->Lock(
        0,
        ib->Get_Index_Count()*sizeof(WORD),
        &indices,
        flags));
    return indices;
}

void * DX8_RENDERER::Lock_Index_Buffer_Range(IndexBufferClass * ib, unsigned int start_index, unsigned int index_count, unsigned int flags)
{
    unsigned char * indices = nullptr;
    DX8_Assert();
    DX8_ErrorCode(static_cast<DX8IndexBufferClass*>(ib)->Get_DX8_Index_Buffer()->Lock(
        start_index*sizeof(unsigned short),
        index_count*sizeof(unsigned short),
        &indices,
        flags));
    return indices;
}

void DX8_RENDERER::Unlock_Index_Buffer(IndexBufferClass * ib, void * indices)
{
    if (ib->Type() == BUFFER_TYPE_DX8)
    {
        DX8_Assert();
        DX8_ErrorCode(static_cast<DX8IndexBufferClass*>(ib)->Get_DX8_Index_Buffer()->Unlock());
    }
}

void DX8_RENDERER::Unlock_Index_Buffer_Range(IndexBufferClass * ib, void * indices, unsigned int start_index, unsigned int index_count)
{
    Unlock_Index_Buffer(ib, indices);
}

void * DX8_RENDERER::Lock_Dynamic_Vertex_Buffer(const DynamicVBAccessClass * vba)
{
    unsigned char * vertices = nullptr;
    DX8_Assert();
    // Lock with discard contents if the buffer offset is zero
    DX8_ErrorCode(static_cast<DX8VertexBufferClass*>(vba->Get_Vertex_Buffer())->Get_DX8_Vertex_Buffer()->Lock(
        vba->Get_Vertex_Buffer_Offset()*vba->Get_Vertex_Buffer()->FVF_Info().Get_FVF_Size(),
        vba->Get_Vertex_Count()*vba->Get_Vertex_Buffer()->FVF_Info().Get_FVF_Size(),
        &vertices,
        D3DLOCK_NOSYSLOCK | (!vba->Get_Vertex_Buffer_Offset() ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE)));
    return vertices;
}

void DX8_RENDERER::Unlock_Dynamic_Vertex_Buffer(const DynamicVBAccessClass * vba, void * vertices)
{
    DX8_Assert();
    DX8_ErrorCode(static_cast<DX8VertexBufferClass*>(vba->Get_Vertex_Buffer())->Get_DX8_Vertex_Buffer()->Unlock());
}

void * DX8_RENDERER::Lock_Dynamic_Index_Buffer(const DynamicIBAccessClass * iba)
{
    unsigned char * indices = nullptr;
    DX8_Assert();
    DX8_ErrorCode(
        static_cast<DX8IndexBufferClass*>(iba->Get_Index_Buffer())->Get_DX8_Index_Buffer()->Lock(
        iba->Get_Index_Buffer_Offset()*sizeof(WORD),
        iba->Get_Index_Count()*sizeof(WORD),
        &indices,
        !iba->Get_Index_Buffer_Offset() ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE));
    return indices;
}

void DX8_RENDERER::Unlock_Dynamic_Index_Buffer(const DynamicIBAccessClass * iba, void * indices)
{
    DX8_Assert();
    DX8_ErrorCode(static_cast<DX8IndexBufferClass*>(iba->Get_Index_Buffer())->Get_DX8_Index_Buffer()->Unlock());
}

void DX8_RENDERER::Upload_Vertex_Buffer_Sub_Range(const VertexBufferClass * vb, const void * data, unsigned int start_vertex, unsigned int size_bytes)
{
}

bool DX8_RENDERER::Needs_Closed_Shadow_Volumes()
{
    return false;
}

bool DX8_RENDERER::Is_Shadow_Caster_Pass_Active()
{
    return false;
}

bool DX8_RENDERER::Is_Shadow_Caster_Only_Enabled()
{
    return false;
}

void DX8_RENDERER::Set_Shadow_Caster_Only(bool enable)
{
}

bool DX8_RENDERER::Is_Rotor_Blur_Texture(TextureBaseClass * texture)
{
    return false;
}

bool DX8_RENDERER::Get_Sun_Shadow_Cull_Sphere(float * center3, float * radius)
{
    return false;
}

bool DX8_RENDERER::Get_Sun_Shadow_Reach(const float * center3, float radius, float * reach_center3, float * reach_radius)
{
    return false;
}

void DX8_RENDERER::Set_Shadow_Caster_Pass_Active(bool active)
{
}

void DX8_RENDERER::Set_Point_Shadow_Light_Query(RenderPointShadowLightQuery query)
{
}

static IDirect3DVertexBuffer8 * ShadowRingVertexBuffers[RenderShadowRing_Count];
static IDirect3DIndexBuffer8 * ShadowRingIndexBuffers[RenderShadowRing_Count];
static IDirect3DVertexBuffer8 * ShadowVolumeStream;

void DX8_RENDERER::Get_Shadow_Ring_Capacity(RenderShadowRing ring, int & vertex_count, int & index_count)
{
    if (ring == RenderShadowRing_Volume)
    {
        vertex_count = 4096;
        index_count = 8192;
    }
    else
    {
        vertex_count = 32768;
        index_count = 65536;
    }
}

bool DX8_RENDERER::Create_Shadow_Ring(RenderShadowRing ring, unsigned fvf, unsigned vertex_size, unsigned vertex_count, unsigned index_count)
{
    IDirect3DDevice8 * device = DX8Wrapper::_Get_D3D_Device8();

    if (FAILED(device->CreateIndexBuffer
    (
        index_count*sizeof(WORD),
        D3DUSAGE_WRITEONLY|D3DUSAGE_DYNAMIC,
        D3DFMT_INDEX16,
        D3DPOOL_DEFAULT,
        &ShadowRingIndexBuffers[ring]
    )))
    {
        return false;
    }

    if (ShadowRingVertexBuffers[ring] == nullptr)
    {
        if (FAILED(device->CreateVertexBuffer
        (
            vertex_count*vertex_size,
            D3DUSAGE_WRITEONLY|D3DUSAGE_DYNAMIC,
            0,
            D3DPOOL_DEFAULT,
            &ShadowRingVertexBuffers[ring]
        )))
        {
            return false;
        }
    }

    return true;
}

void DX8_RENDERER::Release_Shadow_Ring(RenderShadowRing ring)
{
    if (ShadowRingIndexBuffers[ring])
    {
        ShadowRingIndexBuffers[ring]->Release();
    }
    if (ShadowRingVertexBuffers[ring])
    {
        ShadowRingVertexBuffers[ring]->Release();
    }
    ShadowRingIndexBuffers[ring] = nullptr;
    ShadowRingVertexBuffers[ring] = nullptr;
}

bool DX8_RENDERER::Has_Shadow_Ring(RenderShadowRing ring)
{
    return ShadowRingVertexBuffers[ring] != nullptr && ShadowRingIndexBuffers[ring] != nullptr;
}

bool DX8_RENDERER::Shadow_Ring_Fits(RenderShadowRing ring, int vertex_count, int index_count)
{
    return true;
}

bool DX8_RENDERER::Needs_Shadow_Decal_Sets()
{
    return false;
}

void DX8_RENDERER::Select_Shadow_Decal_Set(RenderShadowDecalSet set)
{
}

bool DX8_RENDERER::Lock_Shadow_Ring_Vertices(RenderShadowRing ring, unsigned first, unsigned count, unsigned vertex_size, bool discard, void ** vertices)
{
    return ShadowRingVertexBuffers[ring]->Lock(first*vertex_size, count*vertex_size, reinterpret_cast<unsigned char **>(vertices),
        discard ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE) == D3D_OK;
}

void DX8_RENDERER::Unlock_Shadow_Ring_Vertices(RenderShadowRing ring)
{
    ShadowRingVertexBuffers[ring]->Unlock();
}

bool DX8_RENDERER::Lock_Shadow_Ring_Indices(RenderShadowRing ring, unsigned first, unsigned count, bool discard, unsigned short ** indices)
{
    return ShadowRingIndexBuffers[ring]->Lock(first*sizeof(short), count*sizeof(short), reinterpret_cast<unsigned char **>(indices),
        discard ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE) == D3D_OK;
}

void DX8_RENDERER::Unlock_Shadow_Ring_Indices(RenderShadowRing ring)
{
    ShadowRingIndexBuffers[ring]->Unlock();
}

void DX8_RENDERER::Set_Shadow_Ring_Indices(RenderShadowRing ring, unsigned base_vertex)
{
    DX8Wrapper::_Get_D3D_Device8()->SetIndices(ShadowRingIndexBuffers[ring], base_vertex);
}

void DX8_RENDERER::Set_Shadow_Ring_Stream(RenderShadowRing ring, unsigned vertex_size)
{
    DX8Wrapper::_Get_D3D_Device8()->SetStreamSource(0, ShadowRingVertexBuffers[ring], vertex_size);
}

void DX8_RENDERER::Set_Shadow_Ring_Stream_Cached(RenderShadowRing ring, unsigned vertex_size)
{
    if (ShadowRingVertexBuffers[ring] != ShadowVolumeStream)
    {
        DX8Wrapper::_Get_D3D_Device8()->SetStreamSource(0, ShadowRingVertexBuffers[ring], vertex_size);
        ShadowVolumeStream = ShadowRingVertexBuffers[ring];
    }
}

void DX8_RENDERER::Reset_Shadow_Volume_Stream()
{
    ShadowVolumeStream = nullptr;
}

void DX8_RENDERER::Set_Shadow_Volume_Stream(DX8VertexBufferClass * vb)
{
    if (vb->Get_DX8_Vertex_Buffer() != ShadowVolumeStream)
    {
        ShadowVolumeStream = vb->Get_DX8_Vertex_Buffer();
        DX8Wrapper::_Get_D3D_Device8()->SetStreamSource(0, ShadowVolumeStream, vb->FVF_Info().Get_FVF_Size());
    }
}

void DX8_RENDERER::Set_Shadow_Volume_Buffers(DX8VertexBufferClass * vb, DX8IndexBufferClass * ib, unsigned base_vertex)
{
    DX8Wrapper::_Get_D3D_Device8()->SetIndices(ib->Get_DX8_Index_Buffer(), base_vertex);
}

void DX8_RENDERER::Draw_Triangles_Raw(unsigned start_index, unsigned polygon_count, unsigned min_vertex_index, unsigned vertex_count)
{
    DX8Wrapper::_Get_D3D_Device8()->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, min_vertex_index, vertex_count, start_index, polygon_count);
}

void DX8_RENDERER::Unbind_Shadow_Buffers()
{
}

bool DX8_RENDERER::Supports_Draped_Blob_Shadows()
{
    return false;
}

bool DX8_RENDERER::Supports_Superweapon_Lighting()
{
    return false;
}

bool DX8_RENDERER::Supports_Sun_Shadow_Map()
{
    return false;
}

bool DX8_RENDERER::Supports_Scene_Post_Process()
{
    return false;
}

bool DX8_RENDERER::Supports_Anisotropy_Level()
{
    return true;
}

bool DX8_RENDERER::Supports_Screen_Shot_Pixels()
{
    return false;
}

bool DX8_RENDERER::Needs_Planar_Particles_On_Water_Surface()
{
    return false;
}

bool DX8_RENDERER::Get_Adapter_Identifier(RenderAdapterIdentifier & adapter)
{
    const D3DADAPTER_IDENTIFIER8 & identifier = DX8Wrapper::Get_Current_Adapter_Identifier();
    static_assert(sizeof(adapter.description) == sizeof(identifier.Description), "The adapter description sizes differ.");
    static_assert(sizeof(adapter.driver) == sizeof(identifier.Driver), "The adapter driver sizes differ.");
    memcpy(adapter.description, identifier.Description, sizeof(adapter.description));
    memcpy(adapter.driver, identifier.Driver, sizeof(adapter.driver));
    adapter.vendor_id = identifier.VendorId;
    adapter.device_id = identifier.DeviceId;
    adapter.driver_version = static_cast<std::uint64_t>(identifier.DriverVersion.QuadPart);
    return true;
}
