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

// TheSuperHackers @refactor bobtista 04/12/2026 Renderer definitions of the bgfx build. Each method maps
// the Renderer enums and structs to the legacy-valued types of the bgfx backend and calls it.

#include "WW3D2/Renderer.h"
#include "WW3D2/RenderBackend.h"

#include "Backend/BgfxBackend.h"
#include "Backend/BgfxBackendTypes.h"
#include "Backend/BgfxTextureData.h"
#include "FixedFunctionState.h"
#include "RenderStateDefs.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/formconv.h"
#include "WW3D2/surfaceclass.h"
#include "WW3D2/bitmaphandler.h"
#include "WW3D2/texture.h"
#include "WW3D2/textureloader.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/ww3d.h"
#include "WWLib/TARGA.h"
#include "WWLib/thread.h"
#include "WWMath/matrix3d.h"
#include "WWMath/matrix4.h"
#include "WWMath/vector2i.h"
#include "WWMath/vector3.h"
#include "WWMath/vector4.h"
#include "WWDebug/wwdebug.h"
#include <cstring>

#include <algorithm>
#include <optional>

extern "C" int GGC_GetBgfxSunShadowCullBox(float * center3, float * radius);
extern "C" int GGC_GetBgfxSunShadowReach(const float * center3, float radius, float * reachCenter3, float * reachRadius);
extern "C" void GGC_BgfxSetShadowCasterPass(int active);
extern "C" int GGC_BgfxShadowCasterOnlyEnabled();
extern "C" int GGC_BgfxShadowCasterPassActive();
extern "C" void GGC_BgfxSetShadowCasterOnly(int enable);
extern "C" int GGC_BgfxIsRotorBlurTexture(TextureBaseClass * texture);

void Convert_Pixel(Vector3 &rgb, const SurfaceClass::SurfaceDescription &sd, const unsigned char * pixel);

static bool Initialized = false;
static bool Lite = false;
static bool DynamicVertexWriteDirect = false;
static bool DynamicIndexWriteDirect = false;

static CompareFunc To_Bgfx_Compare(RenderCompare compare)
{
    switch (compare)
    {
        case RenderCompare_Never:
            return RB_CMP_NEVER;
        case RenderCompare_Less:
            return RB_CMP_LESS;
        case RenderCompare_Equal:
            return RB_CMP_EQUAL;
        case RenderCompare_LessEqual:
            return RB_CMP_LESS_EQUAL;
        case RenderCompare_Greater:
            return RB_CMP_GREATER;
        case RenderCompare_NotEqual:
            return RB_CMP_NOT_EQUAL;
        case RenderCompare_GreaterEqual:
            return RB_CMP_GREATER_EQUAL;
        case RenderCompare_Always:
        default:
            return RB_CMP_ALWAYS;
    }
}

static StencilOp To_Bgfx_Stencil_Op(RenderStencilOp op)
{
    switch (op)
    {
        case RenderStencilOp_Zero:
            return RB_STENCIL_OP_ZERO;
        case RenderStencilOp_Replace:
            return RB_STENCIL_OP_REPLACE;
        case RenderStencilOp_IncrementSaturate:
            return RB_STENCIL_OP_INCR_SAT;
        case RenderStencilOp_DecrementSaturate:
            return RB_STENCIL_OP_DECR_SAT;
        case RenderStencilOp_Invert:
            return RB_STENCIL_OP_INVERT;
        case RenderStencilOp_Increment:
            return RB_STENCIL_OP_INCR;
        case RenderStencilOp_Decrement:
            return RB_STENCIL_OP_DECR;
        case RenderStencilOp_Keep:
        default:
            return RB_STENCIL_OP_KEEP;
    }
}

static BlendFactor To_Bgfx_Blend(RenderBlend blend)
{
    switch (blend)
    {
        case RenderBlend_Zero:
            return RB_BLEND_ZERO;
        case RenderBlend_SrcColor:
            return RB_BLEND_SRC_COLOR;
        case RenderBlend_InvSrcColor:
            return RB_BLEND_INV_SRC_COLOR;
        case RenderBlend_SrcAlpha:
            return RB_BLEND_SRC_ALPHA;
        case RenderBlend_InvSrcAlpha:
            return RB_BLEND_INV_SRC_ALPHA;
        case RenderBlend_DestAlpha:
            return RB_BLEND_DEST_ALPHA;
        case RenderBlend_InvDestAlpha:
            return RB_BLEND_INV_DEST_ALPHA;
        case RenderBlend_DestColor:
            return RB_BLEND_DEST_COLOR;
        case RenderBlend_InvDestColor:
            return RB_BLEND_INV_DEST_COLOR;
        case RenderBlend_SrcAlphaSat:
            return RB_BLEND_SRC_ALPHA_SAT;
        case RenderBlend_One:
        default:
            return RB_BLEND_ONE;
    }
}

static BlendOp To_Bgfx_Blend_Op(RenderBlendOp op)
{
    switch (op)
    {
        case RenderBlendOp_Subtract:
            return RB_BLEND_OP_SUBTRACT;
        case RenderBlendOp_RevSubtract:
            return RB_BLEND_OP_REV_SUBTRACT;
        case RenderBlendOp_Min:
            return RB_BLEND_OP_MIN;
        case RenderBlendOp_Max:
            return RB_BLEND_OP_MAX;
        case RenderBlendOp_Add:
        default:
            return RB_BLEND_OP_ADD;
    }
}

static FillMode To_Bgfx_Fill_Mode(RenderFillMode mode)
{
    switch (mode)
    {
        case RenderFillMode_Point:
            return RB_FILL_POINT;
        case RenderFillMode_Wireframe:
            return RB_FILL_WIREFRAME;
        case RenderFillMode_Solid:
        default:
            return RB_FILL_SOLID;
    }
}

static ShadeMode To_Bgfx_Shade_Mode(RenderShade mode)
{
    switch (mode)
    {
        case RenderShade_Flat:
            return RB_SHADE_FLAT;
        case RenderShade_Phong:
            return RB_SHADE_PHONG;
        case RenderShade_Gouraud:
        default:
            return RB_SHADE_GOURAUD;
    }
}

static CullMode To_Bgfx_Cull_Mode(RenderCull mode)
{
    switch (mode)
    {
        case RenderCull_None:
            return RB_CULL_NONE;
        case RenderCull_CCW:
            return RB_CULL_CCW;
        case RenderCull_CW:
        default:
            return RB_CULL_CW;
    }
}

static TransformKind To_Bgfx_Transform(RenderTransform transform)
{
    switch (transform)
    {
        case RenderTransform_View:
            return RB_TRANSFORM_VIEW;
        case RenderTransform_Projection:
            return RB_TRANSFORM_PROJECTION;
        case RenderTransform_World:
        default:
            return RB_TRANSFORM_WORLD;
    }
}

static RenderBackendTexcoordSource To_Bgfx_Texcoord_Source(RenderTexcoordSource source)
{
    switch (source)
    {
        case RenderTexcoordSource_CameraSpaceNormal:
            return RB_TEXCOORD_CAMERA_SPACE_NORMAL;
        case RenderTexcoordSource_CameraSpacePosition:
            return RB_TEXCOORD_CAMERA_SPACE_POSITION;
        case RenderTexcoordSource_CameraSpaceReflection:
            return RB_TEXCOORD_CAMERA_SPACE_REFLECTION;
        case RenderTexcoordSource_MeshUV:
        default:
            return RB_TEXCOORD_MESH_UV;
    }
}

static RenderBackendTextureOperation To_Bgfx_Texture_Op(RenderTextureOp op)
{
    switch (op)
    {
        case RenderTextureOp_SelectArg1:
            return RB_TEXOP_SELECTARG1;
        case RenderTextureOp_SelectArg2:
            return RB_TEXOP_SELECTARG2;
        case RenderTextureOp_Modulate:
            return RB_TEXOP_MODULATE;
        case RenderTextureOp_Modulate2X:
            return RB_TEXOP_MODULATE2X;
        case RenderTextureOp_Add:
            return RB_TEXOP_ADD;
        case RenderTextureOp_AddSigned:
            return RB_TEXOP_ADDSIGNED;
        case RenderTextureOp_AddSigned2X:
            return RB_TEXOP_ADDSIGNED2X;
        case RenderTextureOp_Subtract:
            return RB_TEXOP_SUBTRACT;
        case RenderTextureOp_AddSmooth:
            return RB_TEXOP_ADDSMOOTH;
        case RenderTextureOp_BlendTextureAlpha:
            return RB_TEXOP_BLENDTEXTUREALPHA;
        case RenderTextureOp_BlendCurrentAlpha:
            return RB_TEXOP_BLENDCURRENTALPHA;
        case RenderTextureOp_ModulateAlphaAddColor:
            return RB_TEXOP_MODULATEALPHA_ADDCOLOR;
        case RenderTextureOp_BumpEnvMap:
            return RB_TEXOP_BUMPENVMAP;
        case RenderTextureOp_BumpEnvMapLuminance:
            return RB_TEXOP_BUMPENVMAPLUMINANCE;
        case RenderTextureOp_DotProduct3:
            return RB_TEXOP_DOTPRODUCT3;
        case RenderTextureOp_MultiplyAdd:
            return RB_TEXOP_MULTIPLYADD;
        case RenderTextureOp_Disable:
        default:
            return RB_TEXOP_DISABLE;
    }
}

static RenderBackendTextureArgument To_Bgfx_Texture_Arg(RenderTextureArg arg)
{
    return static_cast<RenderBackendTextureArgument>(static_cast<unsigned>(arg));
}

static RenderBackendTextureAddressMode To_Bgfx_Texture_Address(RenderTextureAddress address)
{
    switch (address)
    {
        case RenderTextureAddress_Clamp:
            return RB_TEXTURE_ADDRESS_CLAMP;
        case RenderTextureAddress_Border:
            return RB_TEXTURE_ADDRESS_BORDER;
        case RenderTextureAddress_Wrap:
        default:
            return RB_TEXTURE_ADDRESS_WRAP;
    }
}

static unsigned To_Legacy_Texture_Address(RenderTextureAddress address)
{
    switch (address)
    {
        case RenderTextureAddress_Clamp:
            return static_cast<unsigned>(D3DTADDRESS_CLAMP);
        case RenderTextureAddress_Border:
            return static_cast<unsigned>(D3DTADDRESS_BORDER);
        case RenderTextureAddress_Wrap:
        default:
            return static_cast<unsigned>(D3DTADDRESS_WRAP);
    }
}

static RenderBackendTextureSampleFilter To_Bgfx_Texture_Filter(RenderTextureFilter filter)
{
    switch (filter)
    {
        case RenderTextureFilter_None:
            return RB_TEXTURE_SAMPLE_NONE;
        case RenderTextureFilter_Point:
            return RB_TEXTURE_SAMPLE_POINT;
        case RenderTextureFilter_Anisotropic:
            return RB_TEXTURE_SAMPLE_ANISOTROPIC;
        case RenderTextureFilter_Linear:
        default:
            return RB_TEXTURE_SAMPLE_LINEAR;
    }
}

static RenderBackendTextureFilterCapability To_Bgfx_Texture_Filter_Capability(RenderTextureFilterCapability capability)
{
    switch (capability)
    {
        case RenderTextureFilterCapability_MagLinear:
            return RB_TEXTURE_FILTER_MAG_LINEAR;
        case RenderTextureFilterCapability_MipLinear:
            return RB_TEXTURE_FILTER_MIP_LINEAR;
        case RenderTextureFilterCapability_MinAnisotropic:
            return RB_TEXTURE_FILTER_MIN_ANISOTROPIC;
        case RenderTextureFilterCapability_MagAnisotropic:
            return RB_TEXTURE_FILTER_MAG_ANISOTROPIC;
        case RenderTextureFilterCapability_MinLinear:
        default:
            return RB_TEXTURE_FILTER_MIN_LINEAR;
    }
}

static RenderBackendMaterialColorSource To_Bgfx_Material_Color_Source(RenderMaterialColorSource source)
{
    switch (source)
    {
        case RenderMaterialColorSource_Color1:
            return RB_MATERIAL_COLOR_SOURCE_COLOR1;
        case RenderMaterialColorSource_Color2:
            return RB_MATERIAL_COLOR_SOURCE_COLOR2;
        case RenderMaterialColorSource_Material:
        default:
            return RB_MATERIAL_COLOR_SOURCE_MATERIAL;
    }
}

static RenderBackendViewCaptureKind To_Bgfx_View_Capture(RenderViewCapture kind)
{
    switch (kind)
    {
        case RenderViewCapture_Tactical:
        default:
            return RB_VIEW_CAPTURE_TACTICAL;
    }
}

static RenderBackendMSAAMode To_Bgfx_MSAA_Mode(RenderMSAAMode mode)
{
    switch (mode)
    {
        case RenderMSAAMode_2X:
            return RB_MSAA_2X;
        case RenderMSAAMode_4X:
            return RB_MSAA_4X;
        case RenderMSAAMode_8X:
            return RB_MSAA_8X;
        case RenderMSAAMode_None:
        default:
            return RB_MSAA_NONE;
    }
}

static RenderMSAAMode From_Bgfx_MSAA_Mode(RenderBackendMSAAMode mode)
{
    switch (mode)
    {
        case RB_MSAA_2X:
            return RenderMSAAMode_2X;
        case RB_MSAA_4X:
            return RenderMSAAMode_4X;
        case RB_MSAA_8X:
            return RenderMSAAMode_8X;
        case RB_MSAA_NONE:
        default:
            return RenderMSAAMode_None;
    }
}

static RenderBackendProjectedDecalMode To_Bgfx_Projected_Decal(RenderProjectedDecal mode)
{
    switch (mode)
    {
        case RenderProjectedDecal_BlobShadow:
            return RB_PROJECTED_DECAL_BLOB_SHADOW;
        case RenderProjectedDecal_Additive:
            return RB_PROJECTED_DECAL_ADDITIVE;
        case RenderProjectedDecal_Alpha:
            return RB_PROJECTED_DECAL_ALPHA;
        case RenderProjectedDecal_Multiply:
            return RB_PROJECTED_DECAL_MULTIPLY;
        case RenderProjectedDecal_None:
        default:
            return RB_PROJECTED_DECAL_NONE;
    }
}

static RenderBackendShaderKind To_Bgfx_Shader_Kind(RenderShaderKind kind)
{
    switch (kind)
    {
        case RenderShaderKind_Vertex:
            return RB_SHADER_VERTEX;
        case RenderShaderKind_Pixel:
        default:
            return RB_SHADER_PIXEL;
    }
}

static RenderBackendTerrainFiltering To_Bgfx_Terrain_Filtering(RenderTerrainFiltering filtering)
{
    switch (filtering)
    {
        case RenderTerrainFiltering_Point:
            return RB_TERRAIN_FILTER_POINT;
        case RenderTerrainFiltering_Trilinear:
            return RB_TERRAIN_FILTER_TRILINEAR;
        case RenderTerrainFiltering_Bilinear:
        default:
            return RB_TERRAIN_FILTER_BILINEAR;
    }
}

static RenderBackendViewport To_Bgfx_Viewport(const RenderViewport & viewport)
{
    RenderBackendViewport out;
    out.x = viewport.x;
    out.y = viewport.y;
    out.width = viewport.width;
    out.height = viewport.height;
    out.min_z = viewport.min_z;
    out.max_z = viewport.max_z;
    return out;
}

static RenderBackendWorldProjection To_Bgfx_World_Projection(const RenderWorldProjection & projection)
{
    RenderBackendWorldProjection out;
    out.offset_x = projection.offset_x;
    out.offset_y = projection.offset_y;
    out.scale_x = projection.scale_x;
    out.scale_y = projection.scale_y;
    out.bias_u = projection.bias_u;
    out.bias_v = projection.bias_v;
    return out;
}

static RenderBackendGroundMaps To_Bgfx_Ground_Maps(const RenderGroundMaps & maps)
{
    RenderBackendGroundMaps out;
    out.cloud_texture = maps.cloud_texture;
    out.cloud_projection = To_Bgfx_World_Projection(maps.cloud_projection);
    out.light_map_texture = maps.light_map_texture;
    out.light_map_projection = To_Bgfx_World_Projection(maps.light_map_projection);
    return out;
}

static RenderBackendMaterialState To_Bgfx_Material_State(const RenderMaterialState & material)
{
    RenderBackendMaterialState out;
    for (int i = 0; i < 4; ++i)
    {
        out.diffuse[i] = material.diffuse[i];
        out.ambient[i] = material.ambient[i];
        out.specular[i] = material.specular[i];
        out.emissive[i] = material.emissive[i];
    }
    out.power = material.power;
    return out;
}

static void To_Bgfx_Light(const RenderLight & light, RenderBackendLight & out)
{
    out.type = light.type;
    for (int i = 0; i < 3; ++i)
    {
        out.position[i] = light.position[i];
        out.direction[i] = light.direction[i];
        out.diffuse[i] = light.diffuse[i];
        out.ambient[i] = light.ambient[i];
        out.specular[i] = light.specular[i];
        out.attenuation[i] = light.attenuation[i];
    }
    out.range = light.range;
    out.falloff = light.falloff;
    out.theta = light.theta;
    out.phi = light.phi;
}

// GenOnline @bugfix bobtista 13/12/2026 Shared materials are changed and restored around each draw, so the bgfx sorted flush uses the material state captured at insert time.
static RenderSortedMaterialSnapshot Make_Render_Backend_Sorted_Material_Snapshot(const RenderStateStruct& render_state)
{
    RenderSortedMaterialSnapshot snapshot;
    snapshot.valid = true;
    const VertexMaterialClass* material = render_state.material;
    if (material == nullptr)
    {
        return snapshot;
    }

    Vector3 diffuse(1.0f, 1.0f, 1.0f);
    Vector3 ambient(1.0f, 1.0f, 1.0f);
    const VertexMaterialClass::ColorSourceType diffuse_source =
        const_cast<VertexMaterialClass*>(material)->Get_Diffuse_Color_Source();
    const VertexMaterialClass::ColorSourceType ambient_source =
        const_cast<VertexMaterialClass*>(material)->Get_Ambient_Color_Source();
    const VertexMaterialClass::ColorSourceType emissive_source =
        const_cast<VertexMaterialClass*>(material)->Get_Emissive_Color_Source();
    if (diffuse_source == VertexMaterialClass::MATERIAL)
    {
        material->Get_Diffuse(&diffuse);
    }
    if (ambient_source == VertexMaterialClass::MATERIAL)
    {
        material->Get_Ambient(&ambient);
    }
    snapshot.diffuse[0] = diffuse.X;
    snapshot.diffuse[1] = diffuse.Y;
    snapshot.diffuse[2] = diffuse.Z;
    snapshot.diffuse[3] = material->Get_Opacity();
    snapshot.ambient[0] = ambient.X;
    snapshot.ambient[1] = ambient.Y;
    snapshot.ambient[2] = ambient.Z;
    snapshot.ambient[3] = 1.0f;
    snapshot.vertex_color_flags[1] = (diffuse_source == VertexMaterialClass::COLOR1) ? 1.0f : 0.0f;
    snapshot.vertex_color_flags[2] = (ambient_source == VertexMaterialClass::COLOR1) ? 1.0f : 0.0f;
    snapshot.vertex_color_flags[3] = (emissive_source == VertexMaterialClass::COLOR1) ? 1.0f : 0.0f;
    snapshot.lighting_enabled[0] =
        (material->Get_Lighting() && !WW3D::Is_Coloring_Enabled()) ? 1.0f : 0.0f;

    Vector3 emissive(0.0f, 0.0f, 0.0f);
    material->Get_Emissive(&emissive);
    snapshot.emissive[0] = emissive.X;
    snapshot.emissive[1] = emissive.Y;
    snapshot.emissive[2] = emissive.Z;
    snapshot.emissive[3] = 0.0f;

    Vector3 specular(0.0f, 0.0f, 0.0f);
    material->Get_Specular(&specular);
    snapshot.specular[0] = specular.X;
    snapshot.specular[1] = specular.Y;
    snapshot.specular[2] = specular.Z;
    snapshot.specular[3] = material->Get_Shininess();
    return snapshot;
}

// GenOnline @bugfix bobtista 13/12/2026 Nodes that share a material pointer can carry different captured material state.
static bool Sorted_Material_Snapshots_Match(const RenderSortedMaterialSnapshot& left, const RenderSortedMaterialSnapshot& right)
{
    if (left.valid != right.valid)
    {
        return false;
    }
    if (!left.valid)
    {
        return true;
    }
    for (int i = 0; i < 4; ++i)
    {
        if (left.diffuse[i] != right.diffuse[i]
            || left.ambient[i] != right.ambient[i]
            || left.specular[i] != right.specular[i]
            || left.emissive[i] != right.emissive[i]
            || left.vertex_color_flags[i] != right.vertex_color_flags[i]
            || left.lighting_enabled[i] != right.lighting_enabled[i])
        {
            return false;
        }
    }
    return true;
}

static RenderBackendSortedBatchState To_Bgfx_Sorted_Batch_State(const RenderSortedBatchState & state)
{
    RenderBackendSortedBatchState out;
    out.shader = state.shader;
    out.material = state.material;
    for (unsigned i = 0; i < RB_MAX_TEXTURE_STAGES; ++i)
    {
        out.textures[i] = state.textures[i];
    }
    out.world = state.world;
    out.view = state.view;
    for (unsigned i = 0; i < RB_MAX_LIGHTS; ++i)
    {
        To_Bgfx_Light(state.lights.lights[i], out.lights.lights[i]);
        out.lights.enabled[i] = state.lights.enabled[i];
    }
    for (int i = 0; i < 4; ++i)
    {
        out.material_snapshot.diffuse[i] = state.material_snapshot.diffuse[i];
        out.material_snapshot.ambient[i] = state.material_snapshot.ambient[i];
        out.material_snapshot.specular[i] = state.material_snapshot.specular[i];
        out.material_snapshot.emissive[i] = state.material_snapshot.emissive[i];
        out.material_snapshot.vertex_color_flags[i] = state.material_snapshot.vertex_color_flags[i];
        out.material_snapshot.lighting_enabled[i] = state.material_snapshot.lighting_enabled[i];
    }
    out.material_snapshot.valid = state.material_snapshot.valid;
    out.draw_flags = state.draw_flags;
    out.resolved_state = state.resolved_state;
    out.resolved_state_valid = state.resolved_state_valid;
    return out;
}

static_assert(MAX_TEXTURE_STAGES == RB_MAX_TEXTURE_STAGES, "Texture stage counts must match");
static_assert(sizeof(RenderScreenVertex) == sizeof(RenderBackendScreenVertex), "Screen vertex layouts must match");

static const RenderBackendScreenVertex * To_Bgfx_Screen_Vertices(const RenderScreenVertex * vertices)
{
    return reinterpret_cast<const RenderBackendScreenVertex *>(vertices);
}

static Matrix4x4 From_Legacy_Matrix(const LegacyTransformMatrix & matrix)
{
    Matrix4x4 out;
    for (int row = 0; row < 4; ++row)
    {
        for (int col = 0; col < 4; ++col)
        {
            out[row][col] = matrix.m[col][row];
        }
    }
    return out;
}

static Vector3 From_Legacy_Color(unsigned argb)
{
    const Vector4 color = DX8Wrapper::Convert_Color(argb);
    return Vector3(color.X, color.Y, color.Z);
}

void Bgfx_Set_Legacy_Render_State(unsigned state, unsigned value)
{
    FixedFunctionState::Set_Cached_Render_State(state, value);

    switch (state)
    {
        case RS::ZENABLE:
            BgfxBackend::Set_Depth_Test_Enable(value != 0);
            break;
        case RS::FILLMODE:
            BgfxBackend::Set_Fill_Mode(static_cast<FillMode>(value));
            break;
        case RS::SHADEMODE:
            BgfxBackend::Set_Shade_Mode(static_cast<ShadeMode>(value));
            break;
        case RS::ZWRITEENABLE:
            BgfxBackend::Set_Depth_Write_Enable(value != 0);
            break;
        case RS::ALPHATESTENABLE:
            BgfxBackend::Set_Alpha_Test_Enable(value != 0);
            break;
        case RS::SRCBLEND:
        case RS::DESTBLEND:
            BgfxBackend::Set_Blend_Factors(
                static_cast<BlendFactor>(FixedFunctionState::Cached_Render_State(RS::SRCBLEND)),
                static_cast<BlendFactor>(FixedFunctionState::Cached_Render_State(RS::DESTBLEND)));
            break;
        case RS::CULLMODE:
            BgfxBackend::Set_Cull_Mode(static_cast<CullMode>(value));
            break;
        case RS::ZFUNC:
            BgfxBackend::Set_Depth_Func(static_cast<CompareFunc>(value));
            break;
        case RS::ALPHAREF:
            BgfxBackend::Set_Alpha_Test_Reference(value);
            break;
        case RS::ALPHAFUNC:
            BgfxBackend::Set_Alpha_Test_Function(static_cast<CompareFunc>(value));
            break;
        case RS::ALPHABLENDENABLE:
            BgfxBackend::Set_Alpha_Blend_Enable(value != 0);
            break;
        case RS::FOGENABLE:
            BgfxBackend::Set_Fog_Enable(value != 0);
            break;
        case RS::SPECULARENABLE:
            BgfxBackend::Set_Specular_Enable(value != 0);
            break;
        case RS::FOGCOLOR:
            BgfxBackend::Set_Fog_Color(value);
            break;
        case RS::ZBIAS:
            BgfxBackend::Set_Z_Bias(static_cast<int>(value));
            break;
        case RS::STENCILENABLE:
            BgfxBackend::Set_Stencil_Enable(value != 0);
            break;
        case RS::STENCILFAIL:
            BgfxBackend::Set_Stencil_Fail_Op(static_cast<StencilOp>(value));
            break;
        case RS::STENCILZFAIL:
            BgfxBackend::Set_Stencil_ZFail_Op(static_cast<StencilOp>(value));
            break;
        case RS::STENCILPASS:
            BgfxBackend::Set_Stencil_Pass_Op(static_cast<StencilOp>(value));
            break;
        case RS::STENCILFUNC:
            BgfxBackend::Set_Stencil_Func(static_cast<CompareFunc>(value));
            break;
        case RS::STENCILREF:
            BgfxBackend::Set_Stencil_Ref(value);
            break;
        case RS::STENCILMASK:
            BgfxBackend::Set_Stencil_Mask(value);
            break;
        case RS::STENCILWRITEMASK:
            BgfxBackend::Set_Stencil_Write_Mask(value);
            break;
        case RS::TEXTUREFACTOR:
            BgfxBackend::Set_Texture_Factor(value);
            break;
        case RS::LIGHTING:
            BgfxBackend::Set_Lighting_Enable(value != 0);
            break;
        case RS::AMBIENT:
            BgfxBackend::Set_Ambient(From_Legacy_Color(value));
            break;
        case RS::NORMALIZENORMALS:
            BgfxBackend::Set_Normalize_Normals(value != 0);
            break;
        case RS::COLORWRITEENABLE:
            BgfxBackend::Set_Color_Write_Mask(value);
            break;
        case RS::BLENDOP:
            BgfxBackend::Set_Blend_Op(static_cast<BlendOp>(value));
            break;
        default:
            break;
    }
}

void Bgfx_Set_Legacy_Texture_Stage_State(unsigned stage, unsigned state, unsigned value)
{
    BgfxBackend::Set_Texture_Stage_State(stage, state, value);
}

void Bgfx_Set_Legacy_Transform(unsigned transform, const LegacyTransformMatrix & matrix)
{
    const unsigned texture0 = static_cast<unsigned>(D3DTS_TEXTURE0);
    const unsigned texture7 = static_cast<unsigned>(D3DTS_TEXTURE7);
    if (transform == static_cast<unsigned>(RB_TRANSFORM_WORLD) || transform == static_cast<unsigned>(RB_TRANSFORM_VIEW)
        || transform == static_cast<unsigned>(RB_TRANSFORM_PROJECTION))
    {
        BgfxBackend::Set_Transform(static_cast<TransformKind>(transform), From_Legacy_Matrix(matrix));
    }
    else if (transform >= texture0 && transform <= texture7)
    {
        BgfxBackend::Set_Texture_Transform(transform - texture0, From_Legacy_Matrix(matrix));
    }
    else
    {
        FixedFunctionState::Set_Cached_Transform(transform, matrix);
    }
}

bool BGFX_RENDERER::Init(void * window, bool lite)
{
    WWASSERT(!Initialized);
    if (Initialized)
    {
        return true;
    }

    Init_D3D_To_WW3_Conversion();
    BgfxBackend::Construct();
    if (!BgfxBackend::Init_Render_System(window, lite))
    {
        BgfxBackend::Destruct();
        return false;
    }

    Initialized = true;
    Lite = lite;
    return true;
}

void BGFX_RENDERER::Shutdown()
{
    if (Initialized)
    {
        if (!Lite)
        {
            BgfxBackend::Shutdown_Render_System();
        }
        BgfxBackend::Destruct();
    }
    Initialized = false;
}

bool BGFX_RENDERER::Is_Initialized()
{
    return Initialized;
}

bool BGFX_RENDERER::Set_Render_Device(const char * dev_name, int width, int height, int bits, int windowed, bool resize_window)
{
    return BgfxBackend::Set_Render_Device(dev_name, width, height, bits, windowed, resize_window);
}

bool BGFX_RENDERER::Set_Render_Device(int dev, int width, int height, int bits, int windowed, bool resize_window, bool reset_device, bool restore_assets)
{
    return BgfxBackend::Set_Render_Device(dev, width, height, bits, windowed, resize_window, reset_device, restore_assets);
}

bool BGFX_RENDERER::Set_Any_Render_Device()
{
    return BgfxBackend::Set_Any_Render_Device();
}

bool BGFX_RENDERER::Set_Next_Render_Device()
{
    return BgfxBackend::Set_Next_Render_Device();
}

bool BGFX_RENDERER::Toggle_Windowed()
{
    return BgfxBackend::Toggle_Windowed();
}

int BGFX_RENDERER::Get_Render_Device_Count()
{
    return BgfxBackend::Get_Render_Device_Count();
}

int BGFX_RENDERER::Get_Render_Device()
{
    return BgfxBackend::Get_Render_Device();
}

const RenderDeviceDescClass & BGFX_RENDERER::Get_Render_Device_Desc(int deviceidx)
{
    return BgfxBackend::Get_Render_Device_Desc(deviceidx);
}

const char * BGFX_RENDERER::Get_Render_Device_Name(int device_index)
{
    return BgfxBackend::Get_Render_Device_Name(device_index);
}

bool BGFX_RENDERER::Set_Device_Resolution(int width, int height, int bits, int windowed, bool resize_window)
{
    return BgfxBackend::Set_Device_Resolution(width, height, bits, windowed, resize_window);
}

void BGFX_RENDERER::Get_Device_Resolution(int & width, int & height, int & bits, bool & windowed)
{
    BgfxBackend::Get_Device_Resolution(width, height, bits, windowed);
}

void BGFX_RENDERER::Get_Render_Target_Resolution(int & width, int & height, int & bits, bool & windowed)
{
    BgfxBackend::Get_Render_Target_Resolution(width, height, bits, windowed);
}

int BGFX_RENDERER::Get_Device_Resolution_Width()
{
    return BgfxBackend::Get_Device_Resolution_Width();
}

int BGFX_RENDERER::Get_Device_Resolution_Height()
{
    return BgfxBackend::Get_Device_Resolution_Height();
}

bool BGFX_RENDERER::Registry_Save_Render_Device(const char * sub_key)
{
    return false;
}

bool BGFX_RENDERER::Registry_Save_Render_Device(const char * sub_key, int device, int width, int height, int depth, bool windowed, int texture_depth)
{
    return false;
}

bool BGFX_RENDERER::Registry_Load_Render_Device(const char * sub_key, bool resize_window)
{
    return false;
}

bool BGFX_RENDERER::Registry_Load_Render_Device(const char * sub_key, char * device, int device_len, int & width, int & height, int & depth, int & windowed, int & texture_depth)
{
    return false;
}

bool BGFX_RENDERER::Is_Windowed()
{
    return BgfxBackend::Is_Windowed();
}

void BGFX_RENDERER::Set_Texture_Bitdepth(int bitdepth)
{
    BgfxBackend::Set_Texture_Bitdepth(bitdepth);
}

int BGFX_RENDERER::Get_Texture_Bitdepth()
{
    return BgfxBackend::Get_Texture_Bitdepth();
}

void BGFX_RENDERER::Set_Swap_Interval(int swap)
{
    BgfxBackend::Set_Swap_Interval(swap);
}

int BGFX_RENDERER::Get_Swap_Interval()
{
    return BgfxBackend::Get_Swap_Interval();
}

RenderDeviceStatus BGFX_RENDERER::Get_Device_Status()
{
    return RenderDeviceStatus_Ok;
}

bool BGFX_RENDERER::Has_Device()
{
    return Initialized;
}

bool BGFX_RENDERER::Is_Device_Lost()
{
    return false;
}

bool BGFX_RENDERER::Is_Device_Ready()
{
    return Initialized;
}

void BGFX_RENDERER::Reset_Device()
{
}

void BGFX_RENDERER::Set_Device_Cleanup_Hook(DX8_CleanupHook * hook)
{
}

bool BGFX_RENDERER::Has_Stencil()
{
    return BgfxBackend::Has_Stencil();
}

WW3DFormat BGFX_RENDERER::Get_Back_Buffer_Format()
{
    return BgfxBackend::Get_Back_Buffer_Format();
}

SurfaceClass * BGFX_RENDERER::Get_Back_Buffer(unsigned int num)
{
    return nullptr;
}

bool BGFX_RENDERER::Capture_Back_Buffer_Image(unsigned int num, RenderImage & image)
{
    image = RenderImage();
    return false;
}

bool BGFX_RENDERER::Get_Device_Identity(RenderDeviceIdentity & identity)
{
    RenderBackendDeviceIdentity bgfx_identity;
    if (!BgfxBackend::Get_Device_Identity(bgfx_identity))
    {
        return false;
    }

    identity.vendor_id = bgfx_identity.vendor_id;
    identity.device_id = bgfx_identity.device_id;
    identity.driver_version = bgfx_identity.driver_version;
    identity.max_simultaneous_textures = bgfx_identity.max_simultaneous_textures;
    identity.pixel_shader_major = bgfx_identity.pixel_shader_major;
    identity.pixel_shader_minor = bgfx_identity.pixel_shader_minor;
    return true;
}

bool BGFX_RENDERER::Supports_Texture_Format(WW3DFormat format)
{
    return BgfxBackend::Supports_Texture_Format(format);
}

bool BGFX_RENDERER::Supports_DXTC()
{
    return BgfxBackend::Supports_Compressed_Textures();
}

bool BGFX_RENDERER::Supports_Cube_And_Volume_Textures()
{
    return false;
}

bool BGFX_RENDERER::Supports_Dot3()
{
    return BgfxBackend::Supports_Dot3();
}

bool BGFX_RENDERER::Supports_Point_Sprites()
{
    return BgfxBackend::Supports_Point_Sprites();
}

bool BGFX_RENDERER::Supports_NPatches()
{
    return BgfxBackend::Supports_NPatches();
}

bool BGFX_RENDERER::Supports_Bump_Envmap()
{
    return BgfxBackend::Supports_Bump_Envmap();
}

bool BGFX_RENDERER::Supports_Bump_Envmap_Luminance()
{
    return BgfxBackend::Supports_Bump_Envmap_Luminance();
}

bool BGFX_RENDERER::Supports_ZBias()
{
    return BgfxBackend::Supports_Z_Bias();
}

int BGFX_RENDERER::Get_Max_Textures_Per_Pass()
{
    return BgfxBackend::Get_Max_Texture_Stages();
}

bool BGFX_RENDERER::Supports_Texture_Filter(RenderTextureFilterCapability capability)
{
    return BgfxBackend::Supports_Texture_Filter(To_Bgfx_Texture_Filter_Capability(capability));
}

bool BGFX_RENDERER::Supports_Texture_Op(RenderTextureOpCapability capability)
{
    switch (capability)
    {
        case RenderTextureOpCapability_SelectArg1:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_SELECTARG1);
        case RenderTextureOpCapability_Modulate:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_MODULATE);
        case RenderTextureOpCapability_Modulate2X:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_MODULATE2X);
        case RenderTextureOpCapability_Add:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_ADD);
        case RenderTextureOpCapability_AddSigned:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_ADDSIGNED);
        case RenderTextureOpCapability_AddSigned2X:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_ADDSIGNED2X);
        case RenderTextureOpCapability_Subtract:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_SUBTRACT);
        case RenderTextureOpCapability_AddSmooth:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_ADDSMOOTH);
        case RenderTextureOpCapability_BlendTextureAlpha:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_BLENDTEXTUREALPHA);
        case RenderTextureOpCapability_BlendCurrentAlpha:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_BLENDCURRENTALPHA);
        case RenderTextureOpCapability_ModulateAlphaAddColor:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_MODULATEALPHA_ADDCOLOR);
        case RenderTextureOpCapability_BumpEnvMap:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_BUMPENVMAP);
        case RenderTextureOpCapability_BumpEnvMapLuminance:
            return BgfxBackend::Supports_Texture_Op(RB_TEXTURE_OP_BUMPENVMAPLUMINANCE);
        case RenderTextureOpCapability_Disable:
        case RenderTextureOpCapability_SelectArg2:
            return true;
        default:
            return false;
    }
}

bool BGFX_RENDERER::Supports_Fog()
{
    return BgfxBackend::Supports_Fog();
}

bool BGFX_RENDERER::Is_Legacy_Voodoo3()
{
    return BgfxBackend::Is_Legacy_Voodoo3();
}

bool BGFX_RENDERER::Supports_Color_Write_Mask()
{
    return BgfxBackend::Supports_Color_Write_Mask();
}

int BGFX_RENDERER::Get_Max_Texture_Size()
{
    return BgfxBackend::Get_Max_Texture_Size();
}

void BGFX_RENDERER::Set_MSAA_Mode(RenderMSAAMode mode)
{
    BgfxBackend::Set_MSAA_Mode(To_Bgfx_MSAA_Mode(mode));
}

RenderMSAAMode BGFX_RENDERER::Get_MSAA_Mode()
{
    return From_Bgfx_MSAA_Mode(BgfxBackend::Get_MSAA_Mode());
}

bool BGFX_RENDERER::Has_Shader_Pipeline()
{
    return BgfxBackend::Has_Shader_Pipeline();
}

bool BGFX_RENDERER::Supports_Hardware_Transform_And_Lighting()
{
    return BgfxBackend::Supports_Hardware_Transform_And_Lighting();
}

bool BGFX_RENDERER::Supports_Instancing()
{
    return BgfxBackend::Supports_Instancing();
}

bool BGFX_RENDERER::Requires_Delayed_Object_Shroud_Pass()
{
    return BgfxBackend::Requires_Delayed_Object_Shroud_Pass();
}

bool BGFX_RENDERER::Needs_Thin_Strip_UV_Fixup()
{
    return true;
}

unsigned int BGFX_RENDERER::Get_Default_Skin_Diffuse()
{
    // GenOnline @bugfix bobtista 13/12/2026 The bgfx shader multiplies by the vertex diffuse of a skin, so a skin without a color array needs opaque white.
    return 0xFFFFFFFF;
}

RenderTextureLimits BGFX_RENDERER::Get_Texture_Limits()
{
    const RenderBackendTextureLimits bgfx_limits = BgfxBackend::Get_Texture_Limits();
    RenderTextureLimits limits;
    limits.max_width = bgfx_limits.max_width;
    limits.max_height = bgfx_limits.max_height;
    limits.max_volume_extent = bgfx_limits.max_volume_extent;
    limits.max_aspect_ratio = bgfx_limits.max_aspect_ratio;
    return limits;
}

void BGFX_RENDERER::Set_Gamma(float gamma, float bright, float contrast, bool calibrate, bool uselimit)
{
    BgfxBackend::Set_Gamma(gamma, bright, contrast, uselimit);
}

void BGFX_RENDERER::Begin_Scene()
{
    BgfxBackend::Begin_Scene();
}

void BGFX_RENDERER::End_Scene(bool flip_frame)
{
    BgfxBackend::End_Scene(flip_frame);
}

void BGFX_RENDERER::Flip_To_Primary()
{
}

void BGFX_RENDERER::Begin_Device_Statistics()
{
}

void BGFX_RENDERER::End_Device_Statistics()
{
}

void BGFX_RENDERER::Clear(bool clear_color, bool clear_z_stencil, const Vector3 & color, float dest_alpha, float z, unsigned int stencil)
{
    BgfxBackend::Clear(clear_color, clear_z_stencil, color, dest_alpha, z, stencil);
}

void BGFX_RENDERER::Set_Viewport(const RenderViewport & viewport)
{
    BgfxBackend::Set_Viewport(To_Bgfx_Viewport(viewport));
}

void BGFX_RENDERER::Invalidate_Cached_Render_States()
{
    BgfxBackend::Invalidate_Cached_Render_States();
}

bool BGFX_RENDERER::Initialize_View_Capture(RenderViewCapture kind)
{
    return BgfxBackend::Initialize_View_Capture(To_Bgfx_View_Capture(kind));
}

void BGFX_RENDERER::Release_View_Capture(RenderViewCapture kind)
{
    BgfxBackend::Release_View_Capture(To_Bgfx_View_Capture(kind));
}

bool BGFX_RENDERER::Supports_View_Capture(RenderViewCapture kind)
{
    return BgfxBackend::Supports_View_Capture(To_Bgfx_View_Capture(kind));
}

bool BGFX_RENDERER::Begin_View_Capture(RenderViewCapture kind)
{
    return BgfxBackend::Begin_View_Capture(To_Bgfx_View_Capture(kind));
}

bool BGFX_RENDERER::End_View_Capture(RenderViewCapture kind)
{
    return BgfxBackend::End_View_Capture(To_Bgfx_View_Capture(kind));
}

bool BGFX_RENDERER::Is_View_Capture_Active(RenderViewCapture kind)
{
    return BgfxBackend::Is_View_Capture_Active(To_Bgfx_View_Capture(kind));
}

bool BGFX_RENDERER::Has_View_Capture(RenderViewCapture kind)
{
    return BgfxBackend::Has_View_Capture(To_Bgfx_View_Capture(kind));
}

bool BGFX_RENDERER::Bind_View_Capture_Texture(RenderViewCapture kind, unsigned int stage)
{
    return BgfxBackend::Bind_View_Capture_Texture(To_Bgfx_View_Capture(kind), stage);
}

bool BGFX_RENDERER::Draw_View_Capture_Quad(RenderViewCapture kind, const RenderScreenVertex * vertices, unsigned int vertex_count, bool use_second_uv)
{
    return BgfxBackend::Draw_View_Capture_Quad(To_Bgfx_View_Capture(kind), To_Bgfx_Screen_Vertices(vertices), vertex_count, use_second_uv);
}

bool BGFX_RENDERER::Draw_Screen_Quad(const RenderScreenVertex * vertices, unsigned int vertex_count, bool use_second_uv)
{
    return BgfxBackend::Draw_Screen_Quad(To_Bgfx_Screen_Vertices(vertices), vertex_count, use_second_uv);
}

void BGFX_RENDERER::Draw_Screen_Multiply_Quad(unsigned color, int x, int y, int width, int height)
{
    BgfxBackend::Draw_Screen_Multiply_Quad(color, x, y, width, height);
}

bool BGFX_RENDERER::Capture_Back_Buffer_RGBA(unsigned int display_width, unsigned int display_height, unsigned int image_size,
                                        unsigned char * output_pixels, unsigned int output_capacity,
                                        unsigned int * output_width, unsigned int * output_height)
{
    return BgfxBackend::Capture_Back_Buffer_RGBA(display_width, display_height, image_size, output_pixels, output_capacity,
                                                 output_width, output_height);
}

bool BGFX_RENDERER::Request_Native_Screen_Shot(const char * path)
{
    return BgfxBackend::Request_Native_Screen_Shot(path);
}

bool BGFX_RENDERER::Request_Screen_Shot_Pixels(ScreenShotPixelsCallback callback, void * context)
{
    return BgfxBackend::Request_Screen_Shot_Pixels(callback, context);
}

void BGFX_RENDERER::Begin_Effect_Overlay()
{
    BgfxBackend::Begin_Effect_Overlay();
}

void BGFX_RENDERER::End_Effect_Overlay()
{
    BgfxBackend::End_Effect_Overlay();
}

bool BGFX_RENDERER::Begin_Smudge_Distortion(float tactical_width_fraction, float tactical_height_fraction)
{
    return BgfxBackend::Begin_Smudge_Distortion(tactical_width_fraction, tactical_height_fraction);
}

void BGFX_RENDERER::End_Smudge_Distortion()
{
    BgfxBackend::End_Smudge_Distortion();
}

void BGFX_RENDERER::Begin_Water_Overlay()
{
    BgfxBackend::Begin_Water_Overlay();
}

void BGFX_RENDERER::End_Water_Overlay()
{
    BgfxBackend::End_Water_Overlay();
}

void BGFX_RENDERER::Set_Grayscale_Mode(bool enable)
{
    BgfxBackend::Set_Grayscale_Mode(enable);
}

bool BGFX_RENDERER::Supports_Asm_Pixel_Shaders()
{
    return false;
}

unsigned int BGFX_RENDERER::Road_Texture_Mip_Levels()
{
    return MIP_LEVELS_1;
}

bool BGFX_RENDERER::Supports_Water_Reflection()
{
    return false;
}

bool BGFX_RENDERER::Supports_Smudge_Distortion()
{
    return true;
}

bool BGFX_RENDERER::Supports_Native_Screen_Shot()
{
    return true;
}

void BGFX_RENDERER::Set_Present_Device_Options(bool d3d9ex, bool borderless)
{
}

void BGFX_RENDERER::Set_Present_Borderless(bool borderless)
{
}

bool BGFX_RENDERER::Is_Present_Borderless()
{
    return false;
}

void BGFX_RENDERER::Set_Present_VSync(bool vsync)
{
    Set_Swap_Interval(vsync ? 1 : 0);
}

bool BGFX_RENDERER::Is_Present_VSync()
{
    return Get_Swap_Interval() != 0;
}

void BGFX_RENDERER::Set_Present_MSAA_Level(unsigned int level)
{
    WW3D::Set_MSAA_Mode(static_cast<WW3D::MultiSampleModeEnum>(level));
}

bool BGFX_RENDERER::Is_Present_D3D8_Fallback()
{
    return false;
}

bool BGFX_RENDERER::Supports_Windowed_Gamma()
{
    return true;
}

void BGFX_RENDERER::Set_Render_Target_With_Z(TextureClass * texture, ZTextureClass * ztexture)
{
    BgfxBackend::Set_Render_Target_With_Z(texture, ztexture);
}

void BGFX_RENDERER::Set_Default_Render_Target()
{
    BgfxBackend::Set_Render_Target_With_Z(nullptr, nullptr);
}

bool BGFX_RENDERER::Is_Render_To_Texture()
{
    return false;
}

TextureClass * BGFX_RENDERER::Create_Render_Target(int width, int height, WW3DFormat format)
{
    return nullptr;
}

void BGFX_RENDERER::Copy_Render_Target_To_Texture(TextureClass * dst_texture, TextureClass * src_render_target)
{
    BgfxBackend::Copy_Render_Target_To_Texture(dst_texture, src_render_target);
}

void BGFX_RENDERER::Copy_Surface(SurfaceClass * dst_surface, SurfaceClass * src_surface, unsigned int width, unsigned int height)
{
    dst_surface->Copy(0, 0, 0, 0, width, height, src_surface);
}

void BGFX_RENDERER::Invalidate_Cached_Texture(TextureBaseClass * texture)
{
    BgfxBackend::Invalidate_Cached_Texture(texture);
}

void BGFX_RENDERER::Release_Cached_Texture(TextureBaseClass * texture)
{
    BgfxBackend::Release_Cached_Texture(texture);
}

RenderResource BGFX_RENDERER::Create_Texture(const TextureDesc & desc)
{
    return BgfxBackend::Create_Texture(desc);
}

void BGFX_RENDERER::Create_Vertex_Buffer(DX8VertexBufferClass * vb, unsigned int usage)
{
    if (Is_Initialized())
    {
        vb->Set_Backend_Resource(BgfxBackend::Register_Vertex_Buffer_Resource(vb, (usage & DX8VertexBufferClass::USAGE_DYNAMIC) == 0));
    }
}

void BGFX_RENDERER::Release_Vertex_Buffer(DX8VertexBufferClass * vb)
{
}

void BGFX_RENDERER::Create_Index_Buffer(DX8IndexBufferClass * ib, unsigned int usage)
{
    if (Is_Initialized())
    {
        ib->Set_Backend_Resource(BgfxBackend::Register_Index_Buffer_Resource(ib, (usage & DX8IndexBufferClass::USAGE_DYNAMIC) == 0));
    }
}

void BGFX_RENDERER::Release_Index_Buffer(DX8IndexBufferClass * ib)
{
}

void BGFX_RENDERER::Destroy_Resource(RenderResource resource)
{
    BgfxBackend::Destroy_Resource(resource);
}

bool BGFX_RENDERER::Requires_Legacy_Buffer_Resources()
{
    return BgfxBackend::Requires_Legacy_Buffer_Resources();
}

void BGFX_RENDERER::Release_Texture(TextureBaseClass * texture)
{
    if (Renderer::Is_Initialized())
    {
        Renderer::Release_Cached_Texture(texture);
    }
    if (texture->m_backendHandle != kInvalidRenderResource)
    {
        BgfxEraseTextureData(texture->m_backendHandle);
        Renderer::Destroy_Resource(texture->m_backendHandle);
        texture->m_backendHandle = kInvalidRenderResource;
    }
}

void BGFX_RENDERER::Invalidate_Texture(TextureBaseClass * texture)
{
    if (Renderer::Is_Initialized())
    {
        Renderer::Release_Cached_Texture(texture);
    }
    BgfxReleaseTextureMips(texture);
    BgfxSetTextureMissing(texture, false);
}

bool BGFX_RENDERER::Has_Texture_Data(TextureBaseClass * texture)
{
    return !BgfxGetTextureMips(texture).empty();
}

bool BGFX_RENDERER::Is_Missing_Texture(TextureBaseClass * texture)
{
    return BgfxIsTextureMissing(texture);
}

unsigned int BGFX_RENDERER::Get_Texture_Priority(TextureBaseClass * texture)
{
    return 0;
}

unsigned int BGFX_RENDERER::Set_Texture_Priority(TextureBaseClass * texture, unsigned int priority)
{
    return 0;
}

SurfaceClass * BGFX_RENDERER::Get_Texture_Surface_Level(const TextureClass * texture, unsigned int level)
{
    const std::vector<BgfxTextureMip> & mips = BgfxGetTextureMips(texture);
    if (level < mips.size())
    {
        const BgfxTextureMip & mip = mips[level];
        if (mip.Format != WW3D_FORMAT_UNKNOWN &&
            !BgfxIsBlockCompressedFormat(mip.Format) &&
            !mip.Data.empty() &&
            mip.Width != 0 &&
            mip.Height != 0 &&
            mip.Pitch >= mip.Width * ::Get_Bytes_Per_Pixel(mip.Format) &&
            mip.Data.size() >= size_t(mip.Pitch) * mip.Height)
        {
            SurfaceClass::SurfaceImageData image;
            image.Format = mip.Format;
            image.Width = mip.Width;
            image.Height = mip.Height;
            image.Pitch = mip.Pitch;
            image.Data = mip.Data;
            SurfaceClass * surface = new SurfaceClass(image);
            surface->Attach_Texture_Level_Owner(const_cast<TextureClass *>(texture), level);
            return surface;
        }
    }
    WWASSERT_PRINT(0, "Get_Surface_Level: bgfx texture has no CPU level");
    return nullptr;
}

bool BGFX_RENDERER::Get_Texture_Level_Description(const TextureClass * texture, unsigned int level, WW3DFormat & format, unsigned int & width, unsigned int & height)
{
    const std::vector<BgfxTextureMip> & mips = BgfxGetTextureMips(texture);
    if (level < mips.size())
    {
        format = mips[level].Format;
        width = mips[level].Width;
        height = mips[level].Height;
    }
    else
    {
        format = WW3D_FORMAT_UNKNOWN;
        width = 0;
        height = 0;
    }
    return true;
}

unsigned BGFX_RENDERER::Get_Texture_Memory_Usage(const TextureClass * texture)
{
    int size = 0;
    const std::vector<BgfxTextureMip> & mips = BgfxGetTextureMips(texture);
    for (unsigned i = 0; i < mips.size(); ++i)
    {
        size += mips[i].Data.size();
    }
    return size;
}

void BGFX_RENDERER::Create_Procedural_Texture(TextureClass * texture, bool render_target)
{
    if (!render_target)
    {
        std::vector<BgfxTextureMip> mips;
        if (BgfxBuildBlankTextureMips(texture->Get_Width(), texture->Get_Height(), texture->Get_Texture_Format(), texture->MipLevelCount, mips))
        {
            BgfxSetTextureMips(texture, std::move(mips));
        }
        else
        {
            WWASSERT_PRINT(false, "TextureClass(width,height): bgfx cannot create this procedural texture");
        }
    }
}

void BGFX_RENDERER::Create_Texture_From_Surface(TextureClass * texture, SurfaceClass * surface)
{
    const SurfaceClass::SurfaceImageData * surface_image = surface->Get_CPU_Surface_Image();
    std::vector<BgfxTextureMip> mips;
    if (surface_image != nullptr && BgfxBuildTextureMipsFromImage(*surface_image, texture->MipLevelCount, mips))
    {
        BgfxSetTextureMips(texture, std::move(mips));
    }
    else
    {
        WWASSERT_PRINT(false, "TextureClass(SurfaceClass): bgfx surface has no CPU image");
    }
}

void BGFX_RENDERER::Create_Depth_Texture(ZTextureClass * texture)
{
}

void BGFX_RENDERER::Create_Cube_Texture(CubeTextureClass * texture, bool render_target)
{
    WWASSERT_PRINT(false, "Procedural cube and volume textures are not supported on bgfx");
}

void BGFX_RENDERER::Create_Volume_Texture(VolumeTextureClass * texture, unsigned int depth, bool render_target)
{
    WWASSERT_PRINT(false, "Procedural cube and volume textures are not supported on bgfx");
}

void BGFX_RENDERER::Load_Texture_Thumbnail(TextureBaseClass * tc)
{
    if (tc->Get_Asset_Type() == TextureBaseClass::TEX_REGULAR)
    {
        std::vector<BgfxTextureMip> mips;
        const bool has_thumbnail = BgfxBuildTextureThumbnail(tc->Get_Full_Path(), tc->Get_HSV_Shift(), mips);
        if (!has_thumbnail)
        {
            BgfxBuildMissingTextureMips(mips);
        }
        BgfxSetTextureMips(tc, std::move(mips));
        BgfxSetTextureMissing(tc, !has_thumbnail);
        tc->LastAccessed = WW3D::Get_Sync_Time();
        if (Renderer::Is_Initialized())
        {
            Renderer::Invalidate_Cached_Texture(tc);
        }
    }
}

bool BGFX_RENDERER::Begin_Texture_Load(TextureLoadTaskClass * task, unsigned int mip_level_count)
{
    task->MipLevelCount = mip_level_count;
    if (task->Texture->As_TextureClass() != nullptr && BgfxIsTextureStagingFormat(task->Format))
    {
        if (task->Staging == nullptr)
        {
            task->Staging = new RenderTextureStaging;
        }
        return true;
    }
    Release_Texture_Load(task);
    return false;
}

bool BGFX_RENDERER::Has_Texture_Load_Target(TextureLoadTaskClass * task)
{
    return task->Staging != nullptr;
}

void BGFX_RENDERER::Lock_Texture_Load(TextureLoadTaskClass * task)
{
    task->MipLevelCount = BgfxGetTextureStagingLevelCount(task->Width, task->Height, task->MipLevelCount);

    WWASSERT(task->Staging != nullptr);
    WWASSERT(task->MipLevelCount > 0 && task->MipLevelCount <= MIP_LEVELS_MAX);

    std::vector<BgfxTextureMip> & staged_mips = task->Staging->Mips;
    staged_mips.clear();
    staged_mips.resize(task->MipLevelCount);

    unsigned int width = task->Width;
    unsigned int height = task->Height;

    for (unsigned int level = 0; level < task->MipLevelCount; ++level)
    {
        BgfxTextureMip & mip = staged_mips[level];
        unsigned int pitch = 0;
        unsigned int rows = 0;
        const bool valid_layout = BgfxGetTextureStagingLayout(task->Format, width, height, pitch, rows);
        WWASSERT(valid_layout);
        (void)valid_layout;

        mip.Width = width;
        mip.Height = height;
        mip.Pitch = pitch;
        mip.Format = task->Format;
        mip.Data.assign(size_t(mip.Pitch) * rows, 0);
        task->LockedSurfacePtr[level] = &mip.Data[0];
        task->LockedSurfacePitch[level] = mip.Pitch;

        width = std::max(1u, width >> 1);
        height = std::max(1u, height >> 1);
    }
}

void BGFX_RENDERER::Unlock_Texture_Load(TextureLoadTaskClass * task)
{
    for (unsigned int i = 0; i < task->MipLevelCount; ++i)
    {
        task->LockedSurfacePtr[i] = nullptr;
    }
}

void BGFX_RENDERER::Apply_Texture_Load(TextureLoadTaskClass * task, bool initialize)
{
    TextureBaseClass * target = task->Texture;
    if (task->Staging == nullptr)
    {
        WWASSERT(target != nullptr);

        std::vector<BgfxTextureMip> mips;
        BgfxBuildMissingTextureMips(mips);
        WWASSERT(!mips.empty());
        TextureClass * texture = target->As_TextureClass();
        if (initialize)
        {
            if (texture != nullptr)
            {
                texture->TextureFormat = mips[0].Format;
            }
            target->Width = mips[0].Width;
            target->Height = mips[0].Height;
            target->Initialized = true;
        }
        BgfxSetTextureMips(target, std::move(mips));
        BgfxSetTextureMissing(target, true);
        target->LastAccessed = WW3D::Get_Sync_Time();
        if (Renderer::Is_Initialized())
        {
            Renderer::Invalidate_Cached_Texture(target);
        }
        return;
    }

    WWASSERT(target != nullptr);

    std::vector<BgfxTextureMip> & staged_mips = task->Staging->Mips;
    TextureClass * texture = target->As_TextureClass();
    WWASSERT(texture != nullptr);
    texture->TextureFormat = task->Format;
    if (!staged_mips.empty())
    {
        target->Width = staged_mips[0].Width;
        target->Height = staged_mips[0].Height;
    }
    BgfxSetTextureMips(target, std::move(staged_mips));
    staged_mips.clear();
    BgfxSetTextureMissing(target, false);
    if (initialize)
    {
        target->Initialized = true;
    }
    target->LastAccessed = WW3D::Get_Sync_Time();
    if (Renderer::Is_Initialized())
    {
        Renderer::Invalidate_Cached_Texture(texture);
    }
    Release_Texture_Load(task);
}

void BGFX_RENDERER::Load_Missing_Texture(TextureLoadTaskClass * task)
{
    Release_Texture_Load(task);
}

void BGFX_RENDERER::Release_Texture_Load(TextureLoadTaskClass * task)
{
    delete task->Staging;
    task->Staging = nullptr;
}

static void Clear_Texture_Level(RenderTextureLevel & data)
{
    data.format = WW3D_FORMAT_UNKNOWN;
    data.width = 0;
    data.height = 0;
    data.pitch = 0;
    data.data = nullptr;
    data.surface = nullptr;
}

bool BGFX_RENDERER::Lock_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    Clear_Texture_Level(data);
    const WW3DFormat texture_format = texture->Get_Texture_Format();
    if (texture_format == WW3D_FORMAT_UNKNOWN ||
        BgfxIsBlockCompressedFormat(texture_format))
    {
        return false;
    }

    const unsigned bytes_per_pixel = ::Get_Bytes_Per_Pixel(texture_format);
    if (bytes_per_pixel == 0)
    {
        return false;
    }

    unsigned mip_width = 0;
    unsigned mip_height = 0;
    std::vector<BgfxTextureMip> & mips = BgfxGetMutableTextureMips(texture);
    if (level < mips.size() &&
        mips[level].Format != WW3D_FORMAT_UNKNOWN &&
        mips[level].Width != 0 &&
        mips[level].Height != 0)
    {
        mip_width = mips[level].Width;
        mip_height = mips[level].Height;
    }
    else
    {
        if (texture->Get_Width() <= 0 || texture->Get_Height() <= 0)
        {
            return false;
        }
        mip_width = std::max(1u, unsigned(texture->Get_Width()) >> level);
        mip_height = std::max(1u, unsigned(texture->Get_Height()) >> level);
    }

    const unsigned row_size = mip_width * bytes_per_pixel;
    if (mips.size() <= level)
    {
        mips.resize(level + 1);
    }
    BgfxTextureMip & mip = mips[level];
    if (mip.Format != texture_format ||
        mip.Width != mip_width ||
        mip.Height != mip_height ||
        mip.Pitch < row_size ||
        mip.Data.size() < size_t(mip.Pitch) * mip.Height)
    {
        mip.Format = texture_format;
        mip.Width = mip_width;
        mip.Height = mip_height;
        mip.Pitch = row_size;
        mip.Data.assign(size_t(row_size) * mip_height, 0);
    }

    data.format = mip.Format;
    data.width = mip.Width;
    data.height = mip.Height;
    data.pitch = mip.Pitch;
    data.data = &mip.Data[0];
    return true;
}

void BGFX_RENDERER::Unlock_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    Clear_Texture_Level(data);
    const std::vector<BgfxTextureMip> & mips = BgfxGetTextureMips(texture);
    if (level >= mips.size() ||
        mips[level].Format == WW3D_FORMAT_UNKNOWN ||
        mips[level].Data.empty())
    {
        return;
    }

    BgfxMarkTextureMipsChanged(texture);
    if (Renderer::Is_Initialized())
    {
        Renderer::Invalidate_Cached_Texture(texture);
    }
}

bool BGFX_RENDERER::Get_Texture_Level_Data(const TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    Clear_Texture_Level(data);
    const std::vector<BgfxTextureMip> & mips = BgfxGetTextureMips(texture);
    if (level >= mips.size())
    {
        return false;
    }
    const BgfxTextureMip & mip = mips[level];
    const unsigned bytes_per_pixel = ::Get_Bytes_Per_Pixel(mip.Format);
    if (mip.Format == WW3D_FORMAT_UNKNOWN ||
        mip.Width == 0 ||
        mip.Height == 0 ||
        bytes_per_pixel == 0 ||
        mip.Pitch < mip.Width * bytes_per_pixel ||
        mip.Data.size() < size_t(mip.Pitch) * mip.Height)
    {
        return false;
    }
    data.format = mip.Format;
    data.width = mip.Width;
    data.height = mip.Height;
    data.pitch = mip.Pitch;
    data.data = const_cast<unsigned char *>(mip.Data.data());
    return true;
}

unsigned int BGFX_RENDERER::Get_Texture_Level_Count(const TextureClass * texture)
{
    return unsigned(BgfxGetTextureMips(texture).size());
}

bool BGFX_RENDERER::Generate_Texture_Mip_Levels(TextureClass * texture)
{
    const std::vector<BgfxTextureMip> & mips = BgfxGetTextureMips(texture);
    if (mips.empty())
    {
        return false;
    }

    const BgfxTextureMip & base_mip = mips[0];
    SurfaceClass::SurfaceImageData base_image;
    base_image.Format = base_mip.Format;
    base_image.Width = base_mip.Width;
    base_image.Height = base_mip.Height;
    base_image.Pitch = base_mip.Pitch;
    base_image.Data = base_mip.Data;

    std::vector<BgfxTextureMip> rebuilt_mips;
    if (!BgfxBuildTextureMipsFromImage(base_image, texture->MipLevelCount, rebuilt_mips))
    {
        return false;
    }
    BgfxSetTextureMips(texture, std::move(rebuilt_mips));
    if (Renderer::Is_Initialized())
    {
        Renderer::Invalidate_Cached_Texture(texture);
    }
    return true;
}

void BGFX_RENDERER::Share_Texture_Data(TextureClass * texture, TextureClass * source)
{
    std::vector<BgfxTextureMip> mips = BgfxGetTextureMips(source);
    BgfxSetTextureMips(texture, std::move(mips));
}

bool BGFX_RENDERER::Supports_Texture_Level_Copy(const TextureClass * texture)
{
    const std::vector<BgfxTextureMip> & mips = BgfxGetTextureMips(texture);
    const WW3DFormat format = !mips.empty() ? mips[0].Format : WW3D_FORMAT_UNKNOWN;
    return format != WW3D_FORMAT_UNKNOWN && !BgfxIsBlockCompressedFormat(format);
}

void BGFX_RENDERER::Invalidate_Texture_Name(TextureBaseClass * texture)
{
    BgfxResetTextureNameFlags(texture);
}

bool BGFX_RENDERER::Describe_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    return Lock_Texture_Level(texture, level, data);
}

void BGFX_RENDERER::Lock_Described_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
}

void BGFX_RENDERER::Release_Described_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    Unlock_Texture_Level(texture, level, data);
}

void BGFX_RENDERER::Abandon_Described_Texture_Level(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    Unlock_Texture_Level(texture, level, data);
}

bool BGFX_RENDERER::Lock_Texture_Level_Then_Describe(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    return Lock_Texture_Level(texture, level, data);
}

void BGFX_RENDERER::Unlock_Texture_Level_Checked(TextureClass * texture, unsigned int level, RenderTextureLevel & data)
{
    Unlock_Texture_Level(texture, level, data);
}

void BGFX_RENDERER::Set_Texture_LOD(TextureClass * texture, unsigned int lod)
{
}

void BGFX_RENDERER::Set_Texture_LOD_Checked(TextureClass * texture, unsigned int lod)
{
}

void BGFX_RENDERER::Set_Shader(const ShaderClass & shader)
{
    BgfxBackend::Set_Shader(shader);
}

void BGFX_RENDERER::Set_Material(const VertexMaterialClass * material)
{
    BgfxBackend::Set_Material(material);
}

void BGFX_RENDERER::Apply_Material_State(const RenderMaterialState & material)
{
    BgfxBackend::Apply_Material_State(To_Bgfx_Material_State(material));
}

void BGFX_RENDERER::Set_Material_Color_Source(RenderMaterialColorSource ambient_source, RenderMaterialColorSource diffuse_source, RenderMaterialColorSource emissive_source)
{
    BgfxBackend::Set_Material_Color_Source(To_Bgfx_Material_Color_Source(ambient_source),
                                           To_Bgfx_Material_Color_Source(diffuse_source),
                                           To_Bgfx_Material_Color_Source(emissive_source));
}

void BGFX_RENDERER::Set_Texture(unsigned stage, TextureBaseClass * texture)
{
    BgfxBackend::Set_Texture(stage, texture);
}

void BGFX_RENDERER::Bind_Texture_Immediate(unsigned int stage, TextureBaseClass * texture)
{
    BgfxBackend::Bind_Texture_Immediate(stage, texture);
}

void BGFX_RENDERER::Bind_Texture_Raw(unsigned int stage, TextureBaseClass * texture)
{
    BgfxBackend::Bind_Texture_Immediate(stage, texture);
}

void BGFX_RENDERER::Bind_Depth_Texture(unsigned int stage, ZTextureClass * texture)
{
    BgfxBackend::Bind_Texture_Immediate(stage, nullptr);
}

void BGFX_RENDERER::Apply_Render_State_Changes()
{
}

void BGFX_RENDERER::Apply_Sorted_Batch_State(const RenderSortedBatchState & state)
{
    BgfxBackend::Apply_Sorted_Batch_State(To_Bgfx_Sorted_Batch_State(state));
}

void BGFX_RENDERER::Capture_Legacy_Render_State_For_Sorted_Draw(RenderStateStruct & state)
{
    BgfxBackend::Capture_Legacy_Render_State_For_Sorted_Draw(state);
}

void BGFX_RENDERER::Restore_Legacy_Render_State_For_Sorted_Draw(const RenderStateStruct & state)
{
    BgfxBackend::Restore_Legacy_Render_State_For_Sorted_Draw(state);
}

void BGFX_RENDERER::Release_Legacy_Render_State_For_Sorted_Draw()
{
    BgfxBackend::Release_Legacy_Render_State_For_Sorted_Draw();
}

void BGFX_RENDERER::Capture_Sorted_Batch_Snapshot(RenderSortedBatchState & state, const RenderStateStruct & render_state)
{
    // GenOnline @bugfix bobtista 13/12/2026 Pass the captured sorted draw flags on, so particles stop flickering between draw routes.
    state.material_snapshot = Make_Render_Backend_Sorted_Material_Snapshot(render_state);
    state.draw_flags = render_state.sorted_draw_flags;
    state.resolved_state = (static_cast<std::uint64_t>(render_state.resolved_state_hi) << 32) | render_state.resolved_state_lo;
    state.resolved_state_valid = render_state.resolved_state_valid;
}

bool BGFX_RENDERER::Sorted_Render_States_Match(const RenderStateStruct & a, const RenderStateStruct & b)
{
    return a.sorted_draw_flags == b.sorted_draw_flags;
}

bool BGFX_RENDERER::Sorted_Batch_Snapshots_Match(const RenderSortedBatchState & a, const RenderSortedBatchState & b)
{
    return Sorted_Material_Snapshots_Match(a.material_snapshot, b.material_snapshot);
}

void BGFX_RENDERER::Set_Sorted_Texture_Array_Page(int page)
{
    BgfxBackend::Set_Sorted_Texture_Array_Page(page);
}

bool BGFX_RENDERER::Submit_Sorted_Packet(const RenderSortedBatchState & packet, unsigned int start_index, unsigned int polygon_count,
                                    unsigned int vertex_count, int array_page)
{
    return BgfxBackend::Submit_Sorted_Packet(To_Bgfx_Sorted_Batch_State(packet), start_index, polygon_count, vertex_count, array_page);
}

void BGFX_RENDERER::Submit_Sorted_Draw(const DynamicVBAccessClass & dyn_vb, const DynamicIBAccessClass & dyn_ib,
                                  unsigned int polygon_count, unsigned int vertex_count)
{
    BgfxBackend::Submit_Sorted_Draw(dyn_vb, dyn_ib, static_cast<unsigned short>(polygon_count), static_cast<unsigned short>(vertex_count));
}

void BGFX_RENDERER::Begin_Sorted_Batch_Pass()
{
    BgfxBackend::Begin_Sorted_Batch_Pass();
}

void BGFX_RENDERER::End_Sorted_Batch_Pass()
{
    BgfxBackend::End_Sorted_Batch_Pass();
}

#if defined(GENONLINE)
// GenOnline @performance bobtista 22/12/2026 Sorted triangle batching queries.
bool BGFX_RENDERER::Get_Sorted_Reorder_Projection(Matrix4x4 & projection)
{
    return BgfxBackend::Get_Sorted_Reorder_Projection(projection);
}

void BGFX_RENDERER::Get_Sorted_Reorder_Node(const RenderSortedBatchState & state, bool & screen_box, bool & additive)
{
    BgfxBackend::Get_Sorted_Reorder_Node(state.draw_flags, state.textures[0], screen_box, additive);
}
#endif

void BGFX_RENDERER::Set_Mesh_Render_Active(bool active)
{
    BgfxBackend::Set_Mesh_Render_Active(active);
}

void BGFX_RENDERER::Set_Point_Group_Render_Active(bool active)
{
    BgfxBackend::Set_Point_Group_Render_Active(active);
}

void BGFX_RENDERER::Set_Streak_Render_Active(bool active)
{
    BgfxBackend::Set_Streak_Render_Active(active);
}

void BGFX_RENDERER::Set_Depth_Test_Enable(bool enable)
{
    BgfxBackend::Set_Depth_Test_Enable(enable);
}

void BGFX_RENDERER::Set_Depth_Write_Enable(bool enable)
{
    BgfxBackend::Set_Depth_Write_Enable(enable);
}

void BGFX_RENDERER::Set_Depth_Compare(RenderCompare compare)
{
    BgfxBackend::Set_Depth_Func(To_Bgfx_Compare(compare));
}

void BGFX_RENDERER::Set_Z_Bias(int bias)
{
    BgfxBackend::Set_Z_Bias(bias);
}

void BGFX_RENDERER::Set_Stencil_Enable(bool enable)
{
    BgfxBackend::Set_Stencil_Enable(enable);
}

void BGFX_RENDERER::Set_Stencil_Compare(RenderCompare compare)
{
    BgfxBackend::Set_Stencil_Func(To_Bgfx_Compare(compare));
}

void BGFX_RENDERER::Set_Stencil_Ref(unsigned ref)
{
    BgfxBackend::Set_Stencil_Ref(ref);
}

void BGFX_RENDERER::Set_Stencil_Mask(unsigned mask)
{
    BgfxBackend::Set_Stencil_Mask(mask);
}

void BGFX_RENDERER::Set_Stencil_Write_Mask(unsigned mask)
{
    BgfxBackend::Set_Stencil_Write_Mask(mask);
}

void BGFX_RENDERER::Set_Stencil_Fail_Op(RenderStencilOp op)
{
    BgfxBackend::Set_Stencil_Fail_Op(To_Bgfx_Stencil_Op(op));
}

void BGFX_RENDERER::Set_Stencil_ZFail_Op(RenderStencilOp op)
{
    BgfxBackend::Set_Stencil_ZFail_Op(To_Bgfx_Stencil_Op(op));
}

void BGFX_RENDERER::Set_Stencil_Pass_Op(RenderStencilOp op)
{
    BgfxBackend::Set_Stencil_Pass_Op(To_Bgfx_Stencil_Op(op));
}

void BGFX_RENDERER::Set_Alpha_Test_Enable(bool enable)
{
    BgfxBackend::Set_Alpha_Test_Enable(enable);
}

void BGFX_RENDERER::Set_Alpha_Test_Compare(RenderCompare compare)
{
    BgfxBackend::Set_Alpha_Test_Function(To_Bgfx_Compare(compare));
}

void BGFX_RENDERER::Set_Alpha_Test_Reference(unsigned ref)
{
    BgfxBackend::Set_Alpha_Test_Reference(ref);
}

void BGFX_RENDERER::Set_Fill_Mode(RenderFillMode mode)
{
    BgfxBackend::Set_Fill_Mode(To_Bgfx_Fill_Mode(mode));
}

void BGFX_RENDERER::Set_Shade_Mode(RenderShade mode)
{
    BgfxBackend::Set_Shade_Mode(To_Bgfx_Shade_Mode(mode));
}

void BGFX_RENDERER::Set_Cull_Mode(RenderCull mode)
{
    BgfxBackend::Set_Cull_Mode(To_Bgfx_Cull_Mode(mode));
}

RenderCull BGFX_RENDERER::Get_Cull_Mode()
{
    switch (BgfxBackend::Get_Cull_Mode())
    {
        case RB_CULL_NONE:
            return RenderCull_None;
        case RB_CULL_CCW:
            return RenderCull_CCW;
        case RB_CULL_CW:
        default:
            return RenderCull_CW;
    }
}

void BGFX_RENDERER::Set_Color_Write_Mask(RenderColorWriteMask mask)
{
    BgfxBackend::Set_Color_Write_Mask(mask);
}

RenderColorWriteMask BGFX_RENDERER::Get_Color_Write_Mask()
{
    return BgfxBackend::Get_Color_Write_Mask();
}

void BGFX_RENDERER::Set_Alpha_Blend_Enable(bool enable)
{
    BgfxBackend::Set_Alpha_Blend_Enable(enable);
}

void BGFX_RENDERER::Set_Blend_Factors(RenderBlend src, RenderBlend dest)
{
    BgfxBackend::Set_Blend_Factors(To_Bgfx_Blend(src), To_Bgfx_Blend(dest));
}

void BGFX_RENDERER::Set_Blend_Op(RenderBlendOp op)
{
    BgfxBackend::Set_Blend_Op(To_Bgfx_Blend_Op(op));
}

void BGFX_RENDERER::Set_Normalize_Normals(bool enable)
{
    BgfxBackend::Set_Normalize_Normals(enable);
}

void BGFX_RENDERER::Set_Lighting_Enable(bool enable)
{
    BgfxBackend::Set_Lighting_Enable(enable);
}

void BGFX_RENDERER::Set_Specular_Enable(bool enable)
{
    BgfxBackend::Set_Specular_Enable(enable);
}

void BGFX_RENDERER::Set_Patch_Segments(float level)
{
    BgfxBackend::Set_Patch_Segments(level);
}

void BGFX_RENDERER::Set_Texture_Factor(unsigned argb)
{
    BgfxBackend::Set_Texture_Factor(argb);
}

void BGFX_RENDERER::Show_Hardware_Cursor(bool show)
{
}

void BGFX_RENDERER::Set_Hardware_Cursor_Image(int hotspot_x, int hotspot_y, SurfaceClass * surface)
{
}

void BGFX_RENDERER::Set_Hardware_Cursor_Position(int x, int y)
{
}

namespace
{
    struct BgfxSurfaceState
    {
        SurfaceClass::SurfaceImageData ImageData;
        bool CPULockActive;
        TextureClass * TextureOwner;
        unsigned TextureOwnerLevel;
    };

    BgfxSurfaceState * New_Surface_State()
    {
        BgfxSurfaceState * state = new BgfxSurfaceState;
        state->ImageData.Format = WW3D_FORMAT_UNKNOWN;
        state->ImageData.Width = 0;
        state->ImageData.Height = 0;
        state->ImageData.Pitch = 0;
        state->CPULockActive = false;
        state->TextureOwner = nullptr;
        state->TextureOwnerLevel = 0;
        return state;
    }

    BgfxSurfaceState & Get_Surface_State(void * backend_surface)
    {
        WWASSERT(backend_surface != nullptr);
        return *static_cast<BgfxSurfaceState *>(backend_surface);
    }

    bool Is_Block_Compressed_Format(WW3DFormat format)
    {
        return format == WW3D_FORMAT_DXT1 ||
            format == WW3D_FORMAT_DXT2 ||
            format == WW3D_FORMAT_DXT3 ||
            format == WW3D_FORMAT_DXT4 ||
            format == WW3D_FORMAT_DXT5;
    }

    bool Can_Store_CPU_Surface_Data(unsigned width, unsigned height, WW3DFormat format)
    {
        return width != 0 &&
            height != 0 &&
            format != WW3D_FORMAT_UNKNOWN &&
            !Is_Block_Compressed_Format(format) &&
            ::Get_Bytes_Per_Pixel(format) != 0;
    }

    int Clamp_Coord(int value, unsigned limit)
    {
        if (value < 0)
        {
            return 0;
        }
        if (value > int(limit))
        {
            return int(limit);
        }
        return value;
    }

    void Allocate_CPU_Surface(SurfaceClass::SurfaceImageData & image_data, unsigned width, unsigned height, WW3DFormat format)
    {
        image_data.Format = format;
        image_data.Width = width;
        image_data.Height = height;
        image_data.Pitch = 0;
        image_data.Data.clear();
        if (!Can_Store_CPU_Surface_Data(width, height, format))
        {
            WWASSERT_PRINT(false, "SurfaceClass: bgfx CPU surfaces cannot store this format");
            return;
        }
        image_data.Pitch = width * ::Get_Bytes_Per_Pixel(format);
        image_data.Data.assign(size_t(image_data.Pitch) * height, 0);
    }
}

SurfaceClass::SurfaceClass(const SurfaceImageData &image):
    D3DSurface(nullptr),
    SurfaceFormat(image.Format),
    BackendSurface(nullptr)
{
    BgfxSurfaceState * state = New_Surface_State();
    BackendSurface = state;
    WWASSERT(Can_Store_CPU_Surface_Data(image.Width, image.Height, image.Format));
    const unsigned row_size = image.Width * ::Get_Bytes_Per_Pixel(image.Format);
    WWASSERT(image.Pitch >= row_size);
    WWASSERT(image.Data.size() >= size_t(image.Pitch) * image.Height);

    state->ImageData.Format = image.Format;
    state->ImageData.Width = image.Width;
    state->ImageData.Height = image.Height;
    state->ImageData.Pitch = row_size;
    state->ImageData.Data.resize(size_t(row_size) * image.Height);
    for (unsigned row = 0; row < image.Height; ++row)
    {
        memcpy(&state->ImageData.Data[row * row_size], &image.Data[row * image.Pitch], row_size);
    }
}

const SurfaceClass::SurfaceImageData * SurfaceClass::Get_CPU_Surface_Image() const
{
    const BgfxSurfaceState & state = Get_Surface_State(BackendSurface);
    return state.ImageData.Data.empty() ? nullptr : &state.ImageData;
}

void SurfaceClass::Attach_Texture_Level_Owner(TextureClass * texture, unsigned level)
{
    BgfxSurfaceState & state = Get_Surface_State(BackendSurface);
    if (state.TextureOwner != texture)
    {
        if (state.TextureOwner != nullptr)
        {
            state.TextureOwner->Release_Ref();
        }
        state.TextureOwner = texture;
        if (state.TextureOwner != nullptr)
        {
            state.TextureOwner->Add_Ref();
        }
    }
    state.TextureOwnerLevel = level;
}

void SurfaceClass::Copy(const unsigned char * other, unsigned pitch)
{
    const BgfxSurfaceState & state = Get_Surface_State(BackendSurface);
    if (state.ImageData.Data.empty() || other == nullptr)
    {
        return;
    }
    const unsigned row_size = state.ImageData.Width * ::Get_Bytes_Per_Pixel(state.ImageData.Format);
    int lock_pitch;
    unsigned char * mem = static_cast<unsigned char *>(Lock(&lock_pitch));
    for (unsigned i = 0; i < state.ImageData.Height; i++)
    {
        memcpy(mem, &other[i * pitch], row_size);
        mem += lock_pitch;
    }
    Unlock();
}

void BGFX_RENDERER::Create_Surface(SurfaceClass & surface, unsigned int width, unsigned int height, WW3DFormat format)
{
    BgfxSurfaceState * state = New_Surface_State();
    surface.BackendSurface = state;
    Allocate_CPU_Surface(state->ImageData, width, height, format);
}

static bool Load_Surface_Image_Immediate(
	const StringClass& filename,
	WW3DFormat texture_format,
	bool allow_compression,
	SurfaceClass::SurfaceImageData &image)
{
	(void)allow_compression;
	image.Data.clear();

	Targa targa;
	bool loaded = !TARGA_ERROR_HANDLER(targa.Open(filename, TGA_READMODE),filename);
	WW3DFormat src_format = WW3D_FORMAT_UNKNOWN;
	WW3DFormat dest_format = WW3D_FORMAT_UNKNOWN;
	unsigned src_bpp=0;
	char palette[256*4];
	if (loaded)
	{
		targa.Header.ImageDescriptor ^= TGAIDF_YORIGIN;
		Get_WW3D_Format(dest_format,src_format,src_bpp,targa);
		if (texture_format!=WW3D_FORMAT_UNKNOWN)
		{
			dest_format=texture_format;
		}
		targa.SetPalette(palette, sizeof(palette));
		loaded = !TARGA_ERROR_HANDLER(targa.Load(filename, TGAF_IMAGE, false),filename);
	}

	if (!loaded || src_format==WW3D_FORMAT_UNKNOWN)
	{
		std::vector<BgfxTextureMip> mips;
		BgfxBuildMissingTextureMips(mips);
		image.Format = mips[0].Format;
		image.Width = mips[0].Width;
		image.Height = mips[0].Height;
		image.Pitch = mips[0].Pitch;
		image.Data.swap(mips[0].Data);
		return true;
	}

	const unsigned width=targa.Header.Width;
	const unsigned height=targa.Header.Height;
	if (src_format==WW3D_FORMAT_A1R5G5B5 || src_format==WW3D_FORMAT_R5G6B5 || src_format==WW3D_FORMAT_A4R4G4B4 ||
		src_format==WW3D_FORMAT_P8 || src_format==WW3D_FORMAT_L8)
	{
		dest_format=WW3D_FORMAT_A8R8G8B8;
	}
	dest_format=Get_Valid_Texture_Format(dest_format,false);
	if (Get_Bytes_Per_Pixel(dest_format)==0 ||
		dest_format==WW3D_FORMAT_DXT1 || dest_format==WW3D_FORMAT_DXT2 || dest_format==WW3D_FORMAT_DXT3 ||
		dest_format==WW3D_FORMAT_DXT4 || dest_format==WW3D_FORMAT_DXT5)
	{
		dest_format=WW3D_FORMAT_A8R8G8B8;
	}

	image.Format = dest_format;
	image.Width = width;
	image.Height = height;
	image.Pitch = width * Get_Bytes_Per_Pixel(dest_format);
	image.Data.assign(size_t(image.Pitch) * height, 0);

	BitmapHandlerClass::Copy_Image(
		&image.Data[0],
		width,
		height,
		image.Pitch,
		dest_format,
		(unsigned char*)targa.GetImage(),
		width,
		height,
		width*src_bpp,
		src_format,
		(unsigned char*)targa.GetPalette(),
		targa.Header.CMapDepth>>3,
		false);

	return true;
}

void BGFX_RENDERER::Load_Surface(SurfaceClass & surface, const char * filename)
{
    BgfxSurfaceState * state = New_Surface_State();
    surface.BackendSurface = state;
    surface.SurfaceFormat = WW3D_FORMAT_UNKNOWN;
    const bool loaded = Load_Surface_Image_Immediate(filename, WW3D_FORMAT_UNKNOWN, false, state->ImageData);
    WWASSERT_PRINT(loaded, "SurfaceClass(filename): CPU surface image load failed");
    if (loaded)
    {
        surface.SurfaceFormat = state->ImageData.Format;
    }
}

void BGFX_RENDERER::Release_Surface(SurfaceClass & surface)
{
    BgfxSurfaceState * state = static_cast<BgfxSurfaceState *>(surface.BackendSurface);
    if (state == nullptr)
    {
        return;
    }
    if (state->TextureOwner != nullptr)
    {
        state->TextureOwner->Release_Ref();
        state->TextureOwner = nullptr;
    }
    delete state;
    surface.BackendSurface = nullptr;
}

void BGFX_RENDERER::Attach_Surface(SurfaceClass & surface, IDirect3DSurface8 * d3d_surface)
{
    WWASSERT_PRINT(d3d_surface == nullptr, "SurfaceClass::Attach: bgfx has no D3D surfaces");
    if (surface.BackendSurface == nullptr)
    {
        surface.BackendSurface = New_Surface_State();
    }
    surface.Detach();
}

void BGFX_RENDERER::Detach_Surface(SurfaceClass & surface)
{
    surface.D3DSurface = nullptr;
}

bool BGFX_RENDERER::Is_Surface_Valid(const SurfaceClass & surface)
{
    return !Get_Surface_State(surface.BackendSurface).ImageData.Data.empty();
}

void BGFX_RENDERER::Get_Surface_Description(SurfaceClass & surface, WW3DFormat & format, unsigned int & width, unsigned int & height)
{
    const BgfxSurfaceState & state = Get_Surface_State(surface.BackendSurface);
    format = state.ImageData.Format;
    width = state.ImageData.Width;
    height = state.ImageData.Height;
}

void * BGFX_RENDERER::Lock_Surface(SurfaceClass & surface, int * pitch)
{
    BgfxSurfaceState & state = Get_Surface_State(surface.BackendSurface);
    if (state.ImageData.Data.empty())
    {
        *pitch = 0;
        return nullptr;
    }
    *pitch = state.ImageData.Pitch;
    state.CPULockActive = true;
    return &state.ImageData.Data[0];
}

void * BGFX_RENDERER::Lock_Surface(SurfaceClass & surface, int * pitch, const Vector2i & min, const Vector2i & max)
{
    BgfxSurfaceState & state = Get_Surface_State(surface.BackendSurface);
    if (state.ImageData.Data.empty())
    {
        *pitch = 0;
        return nullptr;
    }
    *pitch = state.ImageData.Pitch;
    state.CPULockActive = true;
    return &state.ImageData.Data[0] + min.J * state.ImageData.Pitch + min.I * ::Get_Bytes_Per_Pixel(state.ImageData.Format);
}

void BGFX_RENDERER::Unlock_Surface(SurfaceClass & surface)
{
    BgfxSurfaceState & state = Get_Surface_State(surface.BackendSurface);
    if (!state.CPULockActive)
    {
        return;
    }
    state.CPULockActive = false;
    if (state.TextureOwner != nullptr)
    {
        state.TextureOwner->Update_Surface_Level_From_Surface(state.TextureOwnerLevel, state.ImageData);
    }
}

void BGFX_RENDERER::Clear_Surface(SurfaceClass & surface)
{
    BgfxSurfaceState & state = Get_Surface_State(surface.BackendSurface);
    if (state.ImageData.Data.empty())
    {
        return;
    }
    int pitch;
    surface.Lock(&pitch);
    memset(&state.ImageData.Data[0], 0, state.ImageData.Data.size());
    surface.Unlock();
}

void BGFX_RENDERER::Copy_Surface_Bytes(SurfaceClass & surface, const unsigned char * other)
{
    const BgfxSurfaceState & state = Get_Surface_State(surface.BackendSurface);
    if (state.ImageData.Data.empty())
    {
        return;
    }
    surface.Copy(other, state.ImageData.Width * ::Get_Bytes_Per_Pixel(state.ImageData.Format));
}

void BGFX_RENDERER::Copy_Surface_Bytes(SurfaceClass & surface, const Vector2i & min, const Vector2i & max, const unsigned char * other)
{
    const BgfxSurfaceState & state = Get_Surface_State(surface.BackendSurface);
    if (state.ImageData.Data.empty())
    {
        return;
    }
    const unsigned size = ::Get_Bytes_Per_Pixel(state.ImageData.Format);
    int pitch;
    unsigned char * mem = static_cast<unsigned char *>(surface.Lock(&pitch, min, max));
    const int dx = max.I - min.I;
    for (int i = min.J; i < max.J; i++)
    {
        memcpy(mem, &other[(i * state.ImageData.Width + min.I) * size], size * dx);
        mem += pitch;
    }
    surface.Unlock();
}

unsigned char * BGFX_RENDERER::Create_Surface_Copy(SurfaceClass & surface, int * width, int * height, int * size, bool flip)
{
    const BgfxSurfaceState & state = Get_Surface_State(surface.BackendSurface);
    const SurfaceClass::SurfaceImageData & image = state.ImageData;
    if (image.Data.empty())
    {
        *width = 0;
        *height = 0;
        *size = 0;
        return nullptr;
    }
    const unsigned mysize = ::Get_Bytes_Per_Pixel(image.Format);
    *width = image.Width;
    *height = image.Height;
    *size = mysize;

    unsigned char * other = W3DNEWARRAY unsigned char [image.Height * image.Width * mysize];
    const unsigned char * mem = &image.Data[0];
    for (unsigned i = 0; i < image.Height; i++)
    {
        if (flip)
        {
            memcpy(&other[(image.Height - i - 1) * image.Width * mysize], mem, mysize * image.Width);
        }
        else
        {
            memcpy(&other[i * image.Width * mysize], mem, mysize * image.Width);
        }
        mem += image.Pitch;
    }
    return other;
}

void BGFX_RENDERER::Copy_Surface_Rect(SurfaceClass & surface, unsigned int dstx, unsigned int dsty, unsigned int srcx, unsigned int srcy,
                                 unsigned int width, unsigned int height, const SurfaceClass * other)
{
    const SurfaceClass::SurfaceImageData & dst = Get_Surface_State(surface.BackendSurface).ImageData;
    const SurfaceClass::SurfaceImageData & src = Get_Surface_State(other->BackendSurface).ImageData;
    if (dst.Data.empty() || src.Data.empty())
    {
        return;
    }

    const int src_right = Clamp_Coord(int(srcx + width), src.Width);
    const int src_bottom = Clamp_Coord(int(srcy + height), src.Height);
    const int dst_right = Clamp_Coord(int(dstx + width), dst.Width);
    const int dst_bottom = Clamp_Coord(int(dsty + height), dst.Height);
    int copy_width = src_right - int(srcx);
    int copy_height = src_bottom - int(srcy);
    if (dst_right - int(dstx) < copy_width)
    {
        copy_width = dst_right - int(dstx);
    }
    if (dst_bottom - int(dsty) < copy_height)
    {
        copy_height = dst_bottom - int(dsty);
    }
    if (copy_width <= 0 || copy_height <= 0)
    {
        return;
    }

    const unsigned dst_bpp = ::Get_Bytes_Per_Pixel(dst.Format);
    const unsigned src_bpp = ::Get_Bytes_Per_Pixel(src.Format);
    int pitch;
    unsigned char * dst_bits = static_cast<unsigned char *>(surface.Lock(&pitch));
    unsigned char * dst_ptr = dst_bits + dsty * pitch + dstx * dst_bpp;
    const unsigned char * src_ptr = &src.Data[0] + srcy * src.Pitch + srcx * src_bpp;
    if (dst.Format == src.Format)
    {
        for (int row = 0; row < copy_height; ++row)
        {
            memmove(dst_ptr + row * pitch, src_ptr + row * src.Pitch, copy_width * dst_bpp);
        }
    }
    else
    {
        BitmapHandlerClass::Copy_Image(
            dst_ptr,
            copy_width,
            copy_height,
            pitch,
            dst.Format,
            const_cast<unsigned char *>(src_ptr),
            copy_width,
            copy_height,
            src.Pitch,
            src.Format,
            nullptr,
            0,
            false);
    }
    surface.Unlock();
}

void BGFX_RENDERER::Stretch_Copy_Surface(SurfaceClass & surface, unsigned int dstx, unsigned int dsty, unsigned int dstwidth, unsigned int dstheight,
                                    unsigned int srcx, unsigned int srcy, unsigned int srcwidth, unsigned int srcheight, const SurfaceClass * other)
{
    const SurfaceClass::SurfaceImageData & dst = Get_Surface_State(surface.BackendSurface).ImageData;
    const SurfaceClass::SurfaceImageData & src = Get_Surface_State(other->BackendSurface).ImageData;
    if (dst.Data.empty() || src.Data.empty())
    {
        return;
    }
    if (dstx + dstwidth > dst.Width || dsty + dstheight > dst.Height ||
        srcx + srcwidth > src.Width || srcy + srcheight > src.Height ||
        dstwidth == 0 || dstheight == 0 || srcwidth == 0 || srcheight == 0)
    {
        return;
    }

    const unsigned dst_bpp = ::Get_Bytes_Per_Pixel(dst.Format);
    const unsigned src_bpp = ::Get_Bytes_Per_Pixel(src.Format);
    int pitch;
    unsigned char * dst_bits = static_cast<unsigned char *>(surface.Lock(&pitch));
    BitmapHandlerClass::Copy_Image(
        dst_bits + dsty * pitch + dstx * dst_bpp,
        dstwidth,
        dstheight,
        pitch,
        dst.Format,
        const_cast<unsigned char *>(&src.Data[0] + srcy * src.Pitch + srcx * src_bpp),
        srcwidth,
        srcheight,
        src.Pitch,
        src.Format,
        nullptr,
        0,
        false);
    surface.Unlock();
}

void BGFX_RENDERER::Find_Surface_Bounding_Box(SurfaceClass & surface, Vector2i * min, Vector2i * max)
{
    const SurfaceClass::SurfaceImageData & image = Get_Surface_State(surface.BackendSurface).ImageData;
    if (image.Data.empty())
    {
        return;
    }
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

    int x,y;
    unsigned int size=::Get_Bytes_Per_Pixel(sd.Format);
    Vector2i realmin=*max;
    Vector2i realmax=*min;

    for (y = min->J; y < max->J; y++)
    {
        for (x = min->I; x < max->I; x++)
        {
            const unsigned char *alpha=&image.Data[0]+y*image.Pitch+x*size;
            unsigned char myalpha=alpha[size-1];
            myalpha=(myalpha>>(8-alphabits)) & mask;
            if (myalpha)
            {
                realmin.I = std::min(x, realmin.I);
                realmax.I = std::max(x, realmax.I);
                realmin.J = std::min(y, realmin.J);
                realmax.J = std::max(y, realmax.J);
            }
        }
    }

    *max=realmax;
    *min=realmin;
}

bool BGFX_RENDERER::Is_Surface_Transparent_Column(SurfaceClass & surface, unsigned int column)
{
    const SurfaceClass::SurfaceImageData & image = Get_Surface_State(surface.BackendSurface).ImageData;
    if (image.Data.empty())
    {
        return true;
    }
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

    for (int y = 0; y < (int) sd.Height; y++)
    {
        const unsigned char *alpha=&image.Data[0]+y*image.Pitch+column*size;
        unsigned char myalpha=alpha[size-1];
        myalpha=(myalpha>>(8-alphabits)) & mask;
        if (myalpha)
        {
            return false;
        }
    }

    return true;
}

bool BGFX_RENDERER::Is_Surface_Monochrome(SurfaceClass & surface)
{
    const SurfaceClass::SurfaceImageData & image = Get_Surface_State(surface.BackendSurface).ImageData;
    if (image.Data.empty())
    {
        return false;
    }
    unsigned int x,y;
    SurfaceClass::SurfaceDescription sd;
    surface.Get_Description(sd);

    switch (sd.Format)
    {
        case WW3D_FORMAT_A8L8:
        case WW3D_FORMAT_A8:
        case WW3D_FORMAT_L8:
        case WW3D_FORMAT_A4L4:
            return true;
        case WW3D_FORMAT_UNKNOWN:
        case WW3D_FORMAT_A8P8:
        case WW3D_FORMAT_P8:
        case WW3D_FORMAT_U8V8:
        case WW3D_FORMAT_L6V5U5:
        case WW3D_FORMAT_X8L8V8U8:
            return false;
        default:
            break;
    }

    int size=::Get_Bytes_Per_Pixel(sd.Format);
    const unsigned char *bits=&image.Data[0];

    Vector3 rgb;
    for (y=0; y<sd.Height; y++)
    {
        for (x=0; x<sd.Width; x++)
        {
            Convert_Pixel(rgb,sd,&bits[x*size]);
            if (rgb.X!=rgb.Y || rgb.X!=rgb.Z)
            {
                return false;
            }
        }
        bits+=image.Pitch;
    }

    return true;
}

void BGFX_RENDERER::Set_Vertex_Buffer(const VertexBufferClass * vb, unsigned stream)
{
    BgfxBackend::Set_Vertex_Buffer(vb, stream);
}

void BGFX_RENDERER::Set_Vertex_Buffer(const DynamicVBAccessClass & vba)
{
    BgfxBackend::Set_Vertex_Buffer(vba);
}

void BGFX_RENDERER::Set_Index_Buffer(const IndexBufferClass * ib, unsigned int index_base_offset)
{
    BgfxBackend::Set_Index_Buffer(ib, static_cast<unsigned short>(index_base_offset));
}

void BGFX_RENDERER::Set_Index_Buffer(const DynamicIBAccessClass & iba, unsigned int index_base_offset)
{
    BgfxBackend::Set_Index_Buffer(iba, static_cast<unsigned short>(index_base_offset));
}

void BGFX_RENDERER::Set_Index_Buffer_Index_Offset(unsigned offset)
{
    BgfxBackend::Set_Index_Buffer_Index_Offset(offset);
}

void * BGFX_RENDERER::Lock_Vertex_Buffer(VertexBufferClass * vb, unsigned int flags)
{
    return BgfxBackend::Lock_Vertex_Buffer_CPU_Copy(vb, 0, vb->Get_Vertex_Count() * vb->FVF_Info().Get_FVF_Size());
}

void * BGFX_RENDERER::Lock_Vertex_Buffer_Range(VertexBufferClass * vb, unsigned int start_vertex, unsigned int vertex_count, unsigned int flags)
{
    return BgfxBackend::Lock_Vertex_Buffer_CPU_Copy(
        vb,
        start_vertex * vb->FVF_Info().Get_FVF_Size(),
        vertex_count * vb->FVF_Info().Get_FVF_Size());
}

void * BGFX_RENDERER::Try_Lock_Vertex_Buffer_Range(VertexBufferClass * vb, unsigned int start_vertex, unsigned int vertex_count, unsigned int flags)
{
    return Lock_Vertex_Buffer_Range(vb, start_vertex, vertex_count, flags);
}

void BGFX_RENDERER::Unlock_Vertex_Buffer(VertexBufferClass * vb, void * vertices)
{
    if (vertices == nullptr)
    {
        return;
    }
    const unsigned int total_bytes = vb->Get_Vertex_Count() * vb->FVF_Info().Get_FVF_Size();
    BgfxBackend::Update_Vertex_Buffer_CPU_Copy(vb, 0, vertices, total_bytes);
    if (Is_Initialized())
    {
        BgfxBackend::Upload_Vertex_Buffer_Data(vb, vertices, total_bytes);
    }
}

void BGFX_RENDERER::Unlock_Vertex_Buffer_Range(VertexBufferClass * vb, void * vertices, unsigned int start_vertex, unsigned int vertex_count)
{
    if (vertices == nullptr)
    {
        return;
    }
    const unsigned int fvf_size = vb->FVF_Info().Get_FVF_Size();
    const unsigned int size_bytes = vertex_count * fvf_size;
    BgfxBackend::Update_Vertex_Buffer_CPU_Copy(vb, start_vertex * fvf_size, vertices, size_bytes);
    if (Is_Initialized())
    {
        BgfxBackend::Upload_Vertex_Buffer_Sub_Range(vb, vertices, start_vertex, size_bytes);
    }
}

void * BGFX_RENDERER::Lock_Index_Buffer(IndexBufferClass * ib, unsigned int flags)
{
    return BgfxBackend::Lock_Index_Buffer_CPU_Copy(ib, 0, ib->Get_Index_Count() * sizeof(unsigned short));
}

void * BGFX_RENDERER::Lock_Index_Buffer_Range(IndexBufferClass * ib, unsigned int start_index, unsigned int index_count, unsigned int flags)
{
    return BgfxBackend::Lock_Index_Buffer_CPU_Copy(ib, start_index * sizeof(unsigned short), index_count * sizeof(unsigned short));
}

void BGFX_RENDERER::Unlock_Index_Buffer(IndexBufferClass * ib, void * indices)
{
    if (indices == nullptr)
    {
        return;
    }
    const unsigned int total_bytes = ib->Get_Index_Count() * sizeof(unsigned short);
    BgfxBackend::Update_Index_Buffer_CPU_Copy(ib, 0, indices, total_bytes);
    if (Is_Initialized())
    {
        BgfxBackend::Upload_Index_Buffer_Data(ib, indices, total_bytes);
    }
}

void BGFX_RENDERER::Unlock_Index_Buffer_Range(IndexBufferClass * ib, void * indices, unsigned int start_index, unsigned int index_count)
{
    if (indices == nullptr)
    {
        return;
    }
    const unsigned int size_bytes = index_count * sizeof(unsigned short);
    BgfxBackend::Update_Index_Buffer_CPU_Copy(ib, start_index * sizeof(unsigned short), indices, size_bytes);
    if (Is_Initialized())
    {
        BgfxBackend::Upload_Index_Buffer_Sub_Range(ib, indices, start_index, size_bytes);
    }
}

void * BGFX_RENDERER::Lock_Dynamic_Vertex_Buffer(const DynamicVBAccessClass * vba)
{
    VertexBufferClass * vb = vba->Get_Vertex_Buffer();
    const unsigned int vb_bytes = vba->Get_Vertex_Count() * vb->FVF_Info().Get_FVF_Size();
    void * vertices = nullptr;
    DynamicVertexWriteDirect = false;
    if (Is_Initialized())
    {
        vertices = BgfxBackend::Begin_Dynamic_Vertex_Write(vba, vb_bytes);
    }
    if (vertices != nullptr)
    {
        DynamicVertexWriteDirect = true;
    }
    else
    {
        vertices = BgfxBackend::Lock_Vertex_Buffer_CPU_Copy(vb, vba->Get_Vertex_Buffer_Offset() * vb->FVF_Info().Get_FVF_Size(), vb_bytes);
    }
    return vertices;
}

void BGFX_RENDERER::Unlock_Dynamic_Vertex_Buffer(const DynamicVBAccessClass * vba, void * vertices)
{
    if (Is_Initialized() && vertices != nullptr)
    {
        const unsigned int total_bytes = vba->Get_Vertex_Count() * vba->Get_Vertex_Buffer()->FVF_Info().Get_FVF_Size();
        if (DynamicVertexWriteDirect)
        {
            BgfxBackend::End_Dynamic_Vertex_Write(vba, vertices, total_bytes);
        }
        else
        {
            BgfxBackend::Capture_Dynamic_Vertex_Data(vba, vertices, total_bytes);
        }
    }
}

void * BGFX_RENDERER::Lock_Dynamic_Index_Buffer(const DynamicIBAccessClass * iba)
{
    IndexBufferClass * ib = iba->Get_Index_Buffer();
    const unsigned int ib_bytes = iba->Get_Index_Count() * sizeof(unsigned short);
    void * indices = nullptr;
    DynamicIndexWriteDirect = false;
    if (Is_Initialized())
    {
        indices = BgfxBackend::Begin_Dynamic_Index_Write(iba, ib_bytes);
    }
    if (indices != nullptr)
    {
        DynamicIndexWriteDirect = true;
    }
    else
    {
        indices = BgfxBackend::Lock_Index_Buffer_CPU_Copy(ib, iba->Get_Index_Buffer_Offset() * sizeof(unsigned short), ib_bytes);
    }
    return indices;
}

void BGFX_RENDERER::Unlock_Dynamic_Index_Buffer(const DynamicIBAccessClass * iba, void * indices)
{
    if (Is_Initialized() && indices != nullptr)
    {
        const unsigned int total_bytes = iba->Get_Index_Count() * sizeof(unsigned short);
        if (DynamicIndexWriteDirect)
        {
            BgfxBackend::End_Dynamic_Index_Write(iba, indices, total_bytes);
        }
        else
        {
            BgfxBackend::Capture_Dynamic_Index_Data(iba, indices, total_bytes);
        }
    }
}

void BGFX_RENDERER::Upload_Vertex_Buffer_Sub_Range(const VertexBufferClass * vb, const void * data, unsigned int start_vertex, unsigned int size_bytes)
{
    BgfxBackend::Upload_Vertex_Buffer_Sub_Range(vb, data, start_vertex, size_bytes);
}

void BGFX_RENDERER::Draw_Triangles(unsigned int buffer_type, unsigned int start_index, unsigned int polygon_count,
                              unsigned int min_vertex_index, unsigned int vertex_count)
{
    BgfxBackend::Draw_Triangles(buffer_type, static_cast<unsigned short>(start_index), static_cast<unsigned short>(polygon_count),
                                static_cast<unsigned short>(min_vertex_index), static_cast<unsigned short>(vertex_count));
}

void BGFX_RENDERER::Draw_Triangles(unsigned int start_index, unsigned int polygon_count,
                              unsigned int min_vertex_index, unsigned int vertex_count)
{
    BgfxBackend::Draw_Triangles(static_cast<unsigned short>(start_index), static_cast<unsigned short>(polygon_count),
                                static_cast<unsigned short>(min_vertex_index), static_cast<unsigned short>(vertex_count));
}

void BGFX_RENDERER::Draw_Strip(unsigned int start_index, unsigned int polygon_count,
                          unsigned int min_vertex_index, unsigned int vertex_count)
{
    BgfxBackend::Draw_Strip(static_cast<unsigned short>(start_index), static_cast<unsigned short>(polygon_count),
                            static_cast<unsigned short>(min_vertex_index), static_cast<unsigned short>(vertex_count));
}

bool BGFX_RENDERER::Is_Triangle_Draw_Enabled()
{
    return BgfxBackend::Is_Triangle_Draw_Enabled();
}

void BGFX_RENDERER::Set_Triangle_Draw_Enabled(bool enable)
{
    BgfxBackend::Set_Triangle_Draw_Enabled(enable);
}

bool BGFX_RENDERER::Submit_Rigid_Packet(int index_base_offset, unsigned int start_index, unsigned int primitive_count,
                                   unsigned int min_vertex_index, unsigned int vertex_count, bool triangle_strip)
{
    return BgfxBackend::Submit_Rigid_Packet(index_base_offset, start_index, primitive_count, min_vertex_index, vertex_count, triangle_strip);
}

bool BGFX_RENDERER::Begin_Instanced_Batch(unsigned int max_instances)
{
    return BgfxBackend::Begin_Instanced_Batch(max_instances);
}

void BGFX_RENDERER::Add_Instance(const Matrix3D & world)
{
    BgfxBackend::Add_Instance(reinterpret_cast<const float *>(&world));
}

void BGFX_RENDERER::Submit_Instanced_Batch(unsigned int start_index, unsigned int polygon_count,
                                      unsigned int min_vertex_index, unsigned int vertex_count)
{
    BgfxBackend::Submit_Instanced_Batch(start_index, polygon_count, min_vertex_index, vertex_count);
}

void BGFX_RENDERER::Draw_Terrain(const RenderTerrainDraw & terrain, VertexBufferClass * const * vertex_buffers, unsigned int vertex_buffer_count,
                            unsigned int polygon_count, unsigned int vertex_count)
{
    RenderBackendTerrainDraw bgfx_terrain;
    bgfx_terrain.atlas_texture = terrain.atlas_texture;
    bgfx_terrain.maps = To_Bgfx_Ground_Maps(terrain.maps);
    bgfx_terrain.filtering = To_Bgfx_Terrain_Filtering(terrain.filtering);
    BgfxBackend::Draw_Terrain(bgfx_terrain, vertex_buffers, vertex_buffer_count,
                              static_cast<unsigned short>(polygon_count), static_cast<unsigned short>(vertex_count));
}

void BGFX_RENDERER::Draw_Road(const RenderRoadDraw & road, unsigned int start_index, unsigned int polygon_count,
                         unsigned int min_vertex_index, unsigned int vertex_count)
{
    RenderBackendRoadDraw bgfx_road;
    bgfx_road.maps = To_Bgfx_Ground_Maps(road.maps);
    bgfx_road.trilinear_filtering = road.trilinear_filtering;
    BgfxBackend::Draw_Road(bgfx_road, static_cast<unsigned short>(start_index), static_cast<unsigned short>(polygon_count),
                           static_cast<unsigned short>(min_vertex_index), static_cast<unsigned short>(vertex_count));
}

void BGFX_RENDERER::Create_Effect_Resources(bool allow_pixel_shaders)
{
    BgfxBackend::Create_Effect_Resources(allow_pixel_shaders);
}

void BGFX_RENDERER::Release_Effect_Resources()
{
    BgfxBackend::Release_Effect_Resources();
}

static RenderBackendWaterSurface To_Bgfx_Water_Surface(RenderWaterSurface surface)
{
    switch (surface)
    {
        case RenderWaterSurface_River:
            return RB_WATER_RIVER;
        case RenderWaterSurface_Grid:
            return RB_WATER_GRID;
        case RenderWaterSurface_Standing:
        default:
            return RB_WATER_STANDING;
    }
}

bool BGFX_RENDERER::Draw_Water(const RenderWaterDraw & water, unsigned int start_index, unsigned int polygon_count,
                          unsigned int min_vertex_index, unsigned int vertex_count)
{
    RenderBackendWaterDraw bgfx_water;
    bgfx_water.surface = To_Bgfx_Water_Surface(water.surface);
    bgfx_water.water_texture = water.water_texture;
    bgfx_water.sparkle_texture = water.sparkle_texture;
    bgfx_water.noise_texture = water.noise_texture;
    bgfx_water.noise_projection = To_Bgfx_World_Projection(water.noise_projection);
    bgfx_water.edge_texture = water.edge_texture;
    bgfx_water.shroud.texture = water.shroud.texture;
    bgfx_water.shroud.projection = To_Bgfx_World_Projection(water.shroud.projection);
    bgfx_water.additive = water.additive;
    bgfx_water.soft_edge = water.soft_edge;
    BgfxBackend::Draw_Water(bgfx_water, static_cast<unsigned short>(start_index), static_cast<unsigned short>(polygon_count),
                            static_cast<unsigned short>(min_vertex_index), static_cast<unsigned short>(vertex_count));
    return true;
}

void BGFX_RENDERER::Set_Projected_Decal_Mode(RenderProjectedDecal mode)
{
    BgfxBackend::Set_Projected_Decal_Mode(To_Bgfx_Projected_Decal(mode));
}

void BGFX_RENDERER::Set_Shadow_Volume_Shader_Active(bool active)
{
    BgfxBackend::Set_Shadow_Volume_Shader_Active(active);
}

void BGFX_RENDERER::Apply_Stencil_Shadow_Darken(unsigned shadow_color, unsigned stencil_read_mask, unsigned stencil_ref,
                                           int x, int y, int width, int height)
{
    BgfxBackend::Apply_Stencil_Shadow_Darken(shadow_color, stencil_read_mask, stencil_ref, x, y, width, height);
}

bool BGFX_RENDERER::Needs_Closed_Shadow_Volumes()
{
    return BgfxBackend::Needs_Closed_Shadow_Volumes();
}

bool BGFX_RENDERER::Is_Shadow_Caster_Pass_Active()
{
    return GGC_BgfxShadowCasterPassActive() != 0;
}

bool BGFX_RENDERER::Is_Shadow_Caster_Only_Enabled()
{
    return GGC_BgfxShadowCasterOnlyEnabled() != 0;
}

void BGFX_RENDERER::Set_Shadow_Caster_Only(bool enable)
{
    GGC_BgfxSetShadowCasterOnly(enable ? 1 : 0);
}

bool BGFX_RENDERER::Is_Rotor_Blur_Texture(TextureBaseClass * texture)
{
    return GGC_BgfxIsRotorBlurTexture(texture) != 0;
}

bool BGFX_RENDERER::Get_Sun_Shadow_Cull_Sphere(float * center3, float * radius)
{
    return GGC_GetBgfxSunShadowCullBox(center3, radius) != 0;
}

bool BGFX_RENDERER::Get_Sun_Shadow_Reach(const float * center3, float radius, float * reach_center3, float * reach_radius)
{
    return GGC_GetBgfxSunShadowReach(center3, radius, reach_center3, reach_radius) != 0;
}

void BGFX_RENDERER::Set_Shadow_Caster_Pass_Active(bool active)
{
    GGC_BgfxSetShadowCasterPass(active ? 1 : 0);
}

namespace
{
RenderPointShadowLightQuery PointShadowLightQuery = nullptr;

bool Query_Point_Shadow_Light(unsigned int slot, float * outPosRange, float * outDiffuseBias, float * outShadowStrength,
                              int * outIsTrackingLight)
{
    RenderPointShadowLight light;
    if (PointShadowLightQuery == nullptr || !PointShadowLightQuery(slot, light))
    {
        return false;
    }
    if (outIsTrackingLight != nullptr)
    {
        *outIsTrackingLight = light.is_tracking_light ? 1 : 0;
    }
    if (outPosRange != nullptr)
    {
        std::memcpy(outPosRange, light.position_range, sizeof(light.position_range));
    }
    if (outDiffuseBias != nullptr)
    {
        std::memcpy(outDiffuseBias, light.diffuse_bias, sizeof(light.diffuse_bias));
    }
    if (outShadowStrength != nullptr)
    {
        *outShadowStrength = light.shadow_strength;
    }
    return true;
}
}

void BGFX_RENDERER::Set_Point_Shadow_Light_Query(RenderPointShadowLightQuery query)
{
    PointShadowLightQuery = query;
}

// GenOnline @tweak bobtista 22/12/2026 BgfxBackend reads the point shadow lights through these hooks, which ask the query of the scene.
extern "C" int GGC_GetBgfxPointShadowLight(float * outPosRange, float * outDiffuseBias, float * outShadowStrength,
                                           int * outIsTrackingLight)
{
    if (outIsTrackingLight != nullptr)
    {
        *outIsTrackingLight = 0;
    }
    return Query_Point_Shadow_Light(0, outPosRange, outDiffuseBias, outShadowStrength, outIsTrackingLight) ? 1 : 0;
}

extern "C" int GGC_GetBgfxPointShadowLight2(float * outPosRange, float * outDiffuseBias, float * outShadowStrength)
{
    return Query_Point_Shadow_Light(1, outPosRange, outDiffuseBias, outShadowStrength, nullptr) ? 1 : 0;
}

namespace
{
struct BgfxShadowRing
{
    DX8VertexBufferClass * vertex_buffers[RenderShadowDecalSet_Count];
    DX8IndexBufferClass * index_buffers[RenderShadowDecalSet_Count];
};

BgfxShadowRing ShadowRings[RenderShadowRing_Count];
int ActiveShadowDecalSet = RenderShadowDecalSet_Shadow;
std::optional<VertexBufferClass::AppendLockClass> ShadowRingVertexLock;
std::optional<IndexBufferClass::AppendLockClass> ShadowRingIndexLock;

int Shadow_Ring_Set_Count(RenderShadowRing ring)
{
    return ring == RenderShadowRing_Decal ? RenderShadowDecalSet_Count : 1;
}

int Active_Shadow_Ring_Set(RenderShadowRing ring)
{
    return ring == RenderShadowRing_Decal ? ActiveShadowDecalSet : 0;
}

DX8VertexBufferClass * Shadow_Ring_Vertex_Buffer(RenderShadowRing ring)
{
    return ShadowRings[ring].vertex_buffers[Active_Shadow_Ring_Set(ring)];
}

DX8IndexBufferClass * Shadow_Ring_Index_Buffer(RenderShadowRing ring)
{
    return ShadowRings[ring].index_buffers[Active_Shadow_Ring_Set(ring)];
}
}

void BGFX_RENDERER::Get_Shadow_Ring_Capacity(RenderShadowRing ring, int & vertex_count, int & index_count)
{
    // TheSuperHackers @tweak bobtista 04/12/2026 bgfx applies buffer updates before the frame's draws,
    // so the dynamic shadow ring must hold a whole frame of volumes without wrapping.
    vertex_count = 32768;
    index_count = 65535;
}

bool BGFX_RENDERER::Create_Shadow_Ring(RenderShadowRing ring, unsigned fvf, unsigned vertex_size, unsigned vertex_count, unsigned index_count)
{
    for (int i = 0; i < Shadow_Ring_Set_Count(ring); i++)
    {
        if (ShadowRings[ring].index_buffers[i] == nullptr)
        {
            ShadowRings[ring].index_buffers[i] = NEW_REF(DX8IndexBufferClass, (static_cast<unsigned short>(index_count), DX8IndexBufferClass::USAGE_DYNAMIC));
            if (ShadowRings[ring].index_buffers[i] == nullptr)
            {
                return false;
            }
        }

        if (ShadowRings[ring].vertex_buffers[i] == nullptr)
        {
            ShadowRings[ring].vertex_buffers[i] = NEW_REF(DX8VertexBufferClass, (fvf, static_cast<unsigned short>(vertex_count), DX8VertexBufferClass::USAGE_DYNAMIC));
            if (ShadowRings[ring].vertex_buffers[i] == nullptr)
            {
                return false;
            }
        }
    }

    return true;
}

void BGFX_RENDERER::Release_Shadow_Ring(RenderShadowRing ring)
{
    for (int i = 0; i < Shadow_Ring_Set_Count(ring); i++)
    {
        REF_PTR_RELEASE(ShadowRings[ring].index_buffers[i]);
        REF_PTR_RELEASE(ShadowRings[ring].vertex_buffers[i]);
    }
}

bool BGFX_RENDERER::Has_Shadow_Ring(RenderShadowRing ring)
{
    return Shadow_Ring_Vertex_Buffer(ring) != nullptr && Shadow_Ring_Index_Buffer(ring) != nullptr;
}

bool BGFX_RENDERER::Shadow_Ring_Fits(RenderShadowRing ring, int vertex_count, int index_count)
{
    int max_vertices = 0;
    int max_indices = 0;
    Get_Shadow_Ring_Capacity(ring, max_vertices, max_indices);
    return vertex_count <= max_vertices && index_count <= max_indices;
}

bool BGFX_RENDERER::Needs_Shadow_Decal_Sets()
{
    return true;
}

void BGFX_RENDERER::Select_Shadow_Decal_Set(RenderShadowDecalSet set)
{
    ActiveShadowDecalSet = set;
}

bool BGFX_RENDERER::Lock_Shadow_Ring_Vertices(RenderShadowRing ring, unsigned first, unsigned count, unsigned vertex_size, bool discard, void ** vertices)
{
    ShadowRingVertexLock.emplace(Shadow_Ring_Vertex_Buffer(ring), first, count);
    *vertices = ShadowRingVertexLock->Get_Vertex_Array();
    return true;
}

void BGFX_RENDERER::Unlock_Shadow_Ring_Vertices(RenderShadowRing ring)
{
    ShadowRingVertexLock.reset();
}

bool BGFX_RENDERER::Lock_Shadow_Ring_Indices(RenderShadowRing ring, unsigned first, unsigned count, bool discard, unsigned short ** indices)
{
    ShadowRingIndexLock.emplace(Shadow_Ring_Index_Buffer(ring), first, count);
    *indices = ShadowRingIndexLock->Get_Index_Array();
    return true;
}

void BGFX_RENDERER::Unlock_Shadow_Ring_Indices(RenderShadowRing ring)
{
    ShadowRingIndexLock.reset();
}

void BGFX_RENDERER::Set_Shadow_Ring_Indices(RenderShadowRing ring, unsigned base_vertex)
{
    Renderer::Set_Index_Buffer(Shadow_Ring_Index_Buffer(ring), base_vertex);
}

void BGFX_RENDERER::Set_Shadow_Ring_Stream(RenderShadowRing ring, unsigned vertex_size)
{
    Renderer::Set_Vertex_Buffer(Shadow_Ring_Vertex_Buffer(ring), 0);
}

void BGFX_RENDERER::Set_Shadow_Ring_Stream_Cached(RenderShadowRing ring, unsigned vertex_size)
{
    Renderer::Set_Vertex_Buffer(Shadow_Ring_Vertex_Buffer(ring), 0);
}

void BGFX_RENDERER::Reset_Shadow_Volume_Stream()
{
}

void BGFX_RENDERER::Set_Shadow_Volume_Stream(DX8VertexBufferClass * vb)
{
}

void BGFX_RENDERER::Set_Shadow_Volume_Buffers(DX8VertexBufferClass * vb, DX8IndexBufferClass * ib, unsigned base_vertex)
{
    Renderer::Set_Vertex_Buffer(vb, 0);
    Renderer::Set_Index_Buffer(ib, base_vertex);
}

void BGFX_RENDERER::Draw_Triangles_Raw(unsigned start_index, unsigned polygon_count, unsigned min_vertex_index, unsigned vertex_count)
{
    Renderer::Draw_Triangles(start_index, polygon_count, min_vertex_index, vertex_count);
}

void BGFX_RENDERER::Unbind_Shadow_Buffers()
{
    Renderer::Set_Vertex_Buffer(nullptr, 0);
    Renderer::Set_Index_Buffer(nullptr, 0);
}

bool BGFX_RENDERER::Supports_Draped_Blob_Shadows()
{
    return true;
}

void BGFX_RENDERER::Set_Transform(RenderTransform transform, const Matrix4x4 & m)
{
    BgfxBackend::Set_Transform(To_Bgfx_Transform(transform), m);
}

void BGFX_RENDERER::Set_Transform(RenderTransform transform, const Matrix3D & m)
{
    BgfxBackend::Set_Transform(To_Bgfx_Transform(transform), m);
}

void BGFX_RENDERER::Get_Transform(RenderTransform transform, Matrix4x4 & m)
{
    BgfxBackend::Get_Transform(To_Bgfx_Transform(transform), m);
}

void BGFX_RENDERER::Set_Texture_Transform(unsigned stage, const Matrix4x4 & m)
{
    BgfxBackend::Set_Texture_Transform(stage, m);
}

void BGFX_RENDERER::Set_Texture_Coord_Source(unsigned stage, RenderTexcoordSource source, unsigned uv_array_index)
{
    BgfxBackend::Set_Texture_Coord_Source(stage, To_Bgfx_Texcoord_Source(source), uv_array_index);
}

void BGFX_RENDERER::Set_Texture_Transform_Count(unsigned stage, unsigned coord_count)
{
    BgfxBackend::Set_Texture_Transform_Mode(stage, coord_count, false);
}

void BGFX_RENDERER::Set_Projected_Texture_Transform_Count(unsigned stage, unsigned coord_count)
{
    BgfxBackend::Set_Texture_Transform_Mode(stage, coord_count, true);
}

void BGFX_RENDERER::Set_Texture_Bump_Env_Matrix(unsigned stage, float m00, float m01, float m10, float m11)
{
    BgfxBackend::Set_Texture_Bump_Env_Matrix(stage, m00, m01, m10, m11);
}

void BGFX_RENDERER::Set_Texture_Color_Operation(unsigned stage, RenderTextureOp op)
{
    BgfxBackend::Set_Texture_Color_Operation(stage, To_Bgfx_Texture_Op(op));
}

void BGFX_RENDERER::Set_Texture_Alpha_Operation(unsigned stage, RenderTextureOp op)
{
    BgfxBackend::Set_Texture_Alpha_Operation(stage, To_Bgfx_Texture_Op(op));
}

void BGFX_RENDERER::Set_Texture_Color_Argument(unsigned stage, unsigned argument_index, RenderTextureArg arg)
{
    BgfxBackend::Set_Texture_Color_Argument(stage, argument_index, To_Bgfx_Texture_Arg(arg));
}

void BGFX_RENDERER::Set_Texture_Alpha_Argument(unsigned stage, unsigned argument_index, RenderTextureArg arg)
{
    BgfxBackend::Set_Texture_Alpha_Argument(stage, argument_index, To_Bgfx_Texture_Arg(arg));
}

void BGFX_RENDERER::Set_Texture_Address_U(unsigned stage, RenderTextureAddress u)
{
    BgfxBackend::Set_Texture_Stage_State(stage, TSS::ADDRESSU, To_Legacy_Texture_Address(u));
}

void BGFX_RENDERER::Set_Texture_Address_V(unsigned stage, RenderTextureAddress v)
{
    BgfxBackend::Set_Texture_Stage_State(stage, TSS::ADDRESSV, To_Legacy_Texture_Address(v));
}

void BGFX_RENDERER::Set_Texture_Address_Mode(unsigned stage, RenderTextureAddress u, RenderTextureAddress v)
{
    BgfxBackend::Set_Texture_Stage_State(stage, TSS::ADDRESSU, To_Legacy_Texture_Address(u));
    BgfxBackend::Set_Texture_Stage_State(stage, TSS::ADDRESSV, To_Legacy_Texture_Address(v));
}

void BGFX_RENDERER::Set_Texture_Address_Mode(unsigned stage, RenderTextureAddress u, RenderTextureAddress v, RenderTextureAddress w)
{
    BgfxBackend::Set_Texture_Address_Mode(stage, To_Bgfx_Texture_Address(u), To_Bgfx_Texture_Address(v), To_Bgfx_Texture_Address(w));
}

void BGFX_RENDERER::Set_Texture_Border_Color(unsigned stage, unsigned argb)
{
    BgfxBackend::Set_Texture_Stage_State(stage, static_cast<unsigned>(D3DTSS_BORDERCOLOR), argb);
}

void BGFX_RENDERER::Set_Texture_Sample_Filter(unsigned stage, RenderTextureFilter min_filter, RenderTextureFilter mag_filter, RenderTextureFilter mip_filter)
{
    BgfxBackend::Set_Texture_Sample_Filter(stage, To_Bgfx_Texture_Filter(min_filter), To_Bgfx_Texture_Filter(mag_filter),
                                           To_Bgfx_Texture_Filter(mip_filter));
}

void BGFX_RENDERER::Set_Texture_Min_Mag_Filter(unsigned stage, RenderTextureFilter min_filter, RenderTextureFilter mag_filter)
{
    BgfxBackend::Set_Texture_Min_Mag_Filter(stage, To_Bgfx_Texture_Filter(min_filter), To_Bgfx_Texture_Filter(mag_filter));
}

void BGFX_RENDERER::Set_Texture_Mip_Filter(unsigned stage, RenderTextureFilter mip_filter)
{
    BgfxBackend::Set_Texture_Mip_Filter(stage, To_Bgfx_Texture_Filter(mip_filter));
}

void BGFX_RENDERER::Set_Texture_Max_Anisotropy(unsigned stage, unsigned max_anisotropy)
{
    BgfxBackend::Set_Texture_Max_Anisotropy(stage, max_anisotropy);
}

void BGFX_RENDERER::Set_Texture_Clamp_Mode(unsigned stage, bool clamp_u, bool clamp_v)
{
    BgfxBackend::Set_Texture_Clamp_Mode(stage, clamp_u, clamp_v);
}

void BGFX_RENDERER::Clear_Texture_Transform(unsigned stage)
{
    BgfxBackend::Clear_Texture_Transform(stage);
}

void BGFX_RENDERER::Set_World_Texture_Projection(unsigned stage, const RenderWorldProjection & projection)
{
    BgfxBackend::Set_World_Texture_Projection(stage, To_Bgfx_World_Projection(projection));
}

void BGFX_RENDERER::Clear_Texture_Projection(unsigned stage)
{
    BgfxBackend::Clear_Texture_Projection(stage);
}

void BGFX_RENDERER::Set_World_Identity()
{
    BgfxBackend::Set_World_Identity();
}

void BGFX_RENDERER::Set_View_Identity()
{
    BgfxBackend::Set_View_Identity();
}

void BGFX_RENDERER::Set_Projection_Transform_With_Z_Bias(const Matrix4x4 & matrix, float znear, float zfar)
{
    BgfxBackend::Set_Projection_Transform_With_Z_Bias(matrix, znear, zfar);
}

void BGFX_RENDERER::Set_Ambient(const Vector3 & color)
{
    BgfxBackend::Set_Ambient(color);
}

void BGFX_RENDERER::Set_Ambient_Render_State(const Vector3 & color)
{
    // GenOnline @bugfix bobtista 13/12/2026 The legacy render state cache is never written on bgfx and would drop a black ambient.
    BgfxBackend::Set_Ambient(color);
}

void BGFX_RENDERER::Set_Light_Environment(LightEnvironmentClass * light_env)
{
    BgfxBackend::Set_Light_Environment(light_env);
}

void BGFX_RENDERER::Set_Light(unsigned index, const LightClass & light)
{
    BgfxBackend::Set_Light(index, light);
}

void BGFX_RENDERER::Clear_Light(unsigned index)
{
    BgfxBackend::Clear_Light(index);
}

void BGFX_RENDERER::Set_Fog(bool enable, const Vector3 & color, float start, float end)
{
    BgfxBackend::Set_Fog(enable, color, start, end);
}

void BGFX_RENDERER::Set_Point_Sprite_Enable(bool enable)
{
    BgfxBackend::Set_Point_Sprite_Enable(enable);
}

void BGFX_RENDERER::Set_Point_Scale_Enable(bool enable)
{
    BgfxBackend::Set_Point_Scale_Enable(enable);
}

void BGFX_RENDERER::Set_Point_Size(float size, float min_size, float max_size)
{
    BgfxBackend::Set_Point_Size(size, min_size, max_size);
}

void BGFX_RENDERER::Set_Point_Scale(float a, float b, float c)
{
    BgfxBackend::Set_Point_Scale(a, b, c);
}

void BGFX_RENDERER::Set_Fog_Enable(bool enable)
{
    BgfxBackend::Set_Fog_Enable(enable);
}

bool BGFX_RENDERER::Get_Fog_Enable()
{
    return false;
}

void BGFX_RENDERER::Set_Fog_Color(unsigned argb)
{
    BgfxBackend::Set_Fog_Color(argb);
}

unsigned BGFX_RENDERER::Get_Fog_Color()
{
    return BgfxBackend::Get_Fog_Color();
}

void BGFX_RENDERER::Override_Terrain_Blend(bool enable)
{
    BgfxBackend::Override_Terrain_Blend(enable);
}

void BGFX_RENDERER::Override_Alpha_Blend_Enable(bool enable)
{
    BgfxBackend::Override_Alpha_Blend_Enable(enable);
}

void BGFX_RENDERER::Override_Blend(RenderBlend src, RenderBlend dest)
{
    BgfxBackend::Override_Blend(To_Bgfx_Blend(src), To_Bgfx_Blend(dest));
}

void BGFX_RENDERER::Override_Alpha_Test(bool enable, unsigned ref, RenderCompare compare)
{
    BgfxBackend::Override_Alpha_Test(enable, ref, To_Bgfx_Compare(compare));
}

void BGFX_RENDERER::Override_Texcoord_Index(unsigned stage, unsigned uv_index)
{
    BgfxBackend::Override_Texcoord_Index(stage, uv_index);
}

void BGFX_RENDERER::Set_Shroud_Texture_Pass_Active(bool active, unsigned stage)
{
    BgfxBackend::Set_Shroud_Texture_Pass_Active(active, stage);
}

void BGFX_RENDERER::Set_Shroud_Texture_Params(float offset_x, float offset_y, float scale_x, float scale_y)
{
    BgfxBackend::Set_Shroud_Texture_Params(offset_x, offset_y, scale_x, scale_y);
}

void BGFX_RENDERER::Set_Object_Shroud_Texture_Pass_Active(bool active)
{
    BgfxBackend::Set_Object_Shroud_Texture_Pass_Active(active);
}

void BGFX_RENDERER::Set_Object_Shroud_Alpha_Mask_Texture(TextureBaseClass * texture)
{
    BgfxBackend::Set_Object_Shroud_Alpha_Mask_Texture(texture);
}

void BGFX_RENDERER::Capture_Shroud_Texture(TextureClass * dst_texture, const void * pixel_data, unsigned dst_width, unsigned dst_height,
                                      unsigned src_width, unsigned src_height, unsigned src_x, unsigned src_y,
                                      unsigned dst_x, unsigned dst_y, unsigned pitch, WW3DFormat format, unsigned border_pixel)
{
    BgfxBackend::Capture_Shroud_Texture(dst_texture, pixel_data, dst_width, dst_height, src_width, src_height, src_x, src_y,
                                        dst_x, dst_y, pitch, format, border_pixel);
}

void BGFX_RENDERER::Set_Cloud_Shadow_Params(bool enable, float scroll_x, float scroll_y, float stretch, TextureClass * cloud_texture)
{
    BgfxBackend::Set_Cloud_Shadow_Params(enable, scroll_x, scroll_y, stretch, cloud_texture);
}

void BGFX_RENDERER::Set_Tree_Vertex_Shader_Active(bool active)
{
    BgfxBackend::Set_Tree_Vertex_Shader_Active(active);
}

void BGFX_RENDERER::Set_Tree_Texture_Coords()
{
    Renderer::Set_Texture_Coord_Source(0, RenderTexcoordSource_MeshUV, 0);
    Renderer::Set_Texture_Coord_Source(1, RenderTexcoordSource_MeshUV, 1);
    Renderer::Set_Texture_Transform_Count(1, 0);
}

void BGFX_RENDERER::Set_Tree_Shader_Constants(const float sway_table[11][4], const float shroud_offset[4], const float shroud_scale[4])
{
    BgfxBackend::Set_Tree_Shader_Constants(sway_table, shroud_offset, shroud_scale);
}

bool BGFX_RENDERER::Create_Vertex_Shader(const unsigned int * declaration, const unsigned int * shader, unsigned int usage, DWORD * handle)
{
    return BgfxBackend::Create_Vertex_Shader(declaration, shader, usage, handle);
}

bool BGFX_RENDERER::Create_Pixel_Shader(const unsigned int * shader, DWORD * handle)
{
    return BgfxBackend::Create_Pixel_Shader(shader, handle);
}

bool BGFX_RENDERER::Load_Legacy_Shader(const char * path, const unsigned int * declaration, unsigned int usage, RenderShaderKind kind, DWORD * handle)
{
    return BgfxBackend::Load_Legacy_Shader(path, declaration, usage, To_Bgfx_Shader_Kind(kind), handle);
}

void BGFX_RENDERER::Delete_Vertex_Shader(DWORD vertex_shader)
{
    BgfxBackend::Delete_Vertex_Shader(vertex_shader);
}

void BGFX_RENDERER::Delete_Pixel_Shader(DWORD pixel_shader)
{
    BgfxBackend::Delete_Pixel_Shader(pixel_shader);
}

void BGFX_RENDERER::Set_Vertex_Shader(DWORD vertex_shader)
{
    BgfxBackend::Set_Vertex_Shader(vertex_shader);
}

void BGFX_RENDERER::Set_Pixel_Shader(DWORD pixel_shader)
{
    BgfxBackend::Set_Pixel_Shader(pixel_shader);
}

void BGFX_RENDERER::Set_Pixel_Shader_Raw(DWORD pixel_shader)
{
    BgfxBackend::Set_Pixel_Shader(pixel_shader);
}

void BGFX_RENDERER::Set_Vertex_Shader_Constant(int reg, const void * data, int count)
{
}

void BGFX_RENDERER::Set_Pixel_Shader_Constant(int reg, const void * data, int count)
{
}

void BGFX_RENDERER::Set_Legacy_Render_State(unsigned state, unsigned value)
{
    if (FixedFunctionState::Cached_Render_State(state) == value)
    {
        return;
    }

#ifdef DEBUG_LOGGING
    if (WW3D::Is_Snapshot_Activated())
    {
        StringClass value_name(0, true);
        DX8Wrapper::Get_DX8_Render_State_Value_Name(value_name, static_cast<D3DRENDERSTATETYPE>(state), value);
        SNAPSHOT_SAY(("DX8 - SetRenderState(state: %s, value: %s)",
            DX8Wrapper::Get_DX8_Render_State_Name(static_cast<D3DRENDERSTATETYPE>(state)),
            value_name.str()));
    }
#endif

    Bgfx_Set_Legacy_Render_State(state, value);
    DX8Wrapper::FrameStatistics.render_state_changes++;
}

void BGFX_RENDERER::Set_Legacy_Texture_Stage_State(unsigned stage, unsigned state, unsigned value)
{
    if (stage >= MAX_TEXTURE_STAGES)
    {
        DX8Wrapper::Increment_DX8_CallCount();
        return;
    }

    if (FixedFunctionState::Cached_Texture_Stage_State(stage, state) == value)
    {
        return;
    }

#ifdef DEBUG_LOGGING
    if (WW3D::Is_Snapshot_Activated())
    {
        StringClass value_name(0, true);
        DX8Wrapper::Get_DX8_Texture_Stage_State_Value_Name(value_name, static_cast<D3DTEXTURESTAGESTATETYPE>(state), value);
        SNAPSHOT_SAY(("DX8 - SetTextureStageState(stage: %d, state: %s, value: %s)",
            stage,
            DX8Wrapper::Get_DX8_Texture_Stage_State_Name(static_cast<D3DTEXTURESTAGESTATETYPE>(state)),
            value_name.str()));
    }
#endif

    Bgfx_Set_Legacy_Texture_Stage_State(stage, state, value);
    DX8Wrapper::FrameStatistics.texture_stage_state_changes++;
}

void BGFX_RENDERER::Set_Legacy_Transform(unsigned transform, const _D3DMATRIX & m)
{
    WWASSERT(transform <= D3DTS_WORLD);
    FixedFunctionState::Set_Cached_Transform(transform, m);
    SNAPSHOT_SAY(("DX8 - SetTransform %d [%f,%f,%f,%f][%f,%f,%f,%f][%f,%f,%f,%f]",
        transform,
        m.m[0][0], m.m[0][1], m.m[0][2], m.m[0][3],
        m.m[1][0], m.m[1][1], m.m[1][2], m.m[1][3],
        m.m[2][0], m.m[2][1], m.m[2][2], m.m[2][3]));
    DX8Wrapper::FrameStatistics.matrix_changes++;
    Bgfx_Set_Legacy_Transform(transform, m);
}

void BGFX_RENDERER::Get_Legacy_Transform(unsigned transform, _D3DMATRIX & m)
{
    FixedFunctionState::Cached_Transform(transform, m);
}

bool BGFX_RENDERER::Supports_Superweapon_Lighting()
{
    return true;
}

bool BGFX_RENDERER::Supports_Sun_Shadow_Map()
{
    return true;
}

bool BGFX_RENDERER::Supports_Scene_Post_Process()
{
    return true;
}

bool BGFX_RENDERER::Supports_Anisotropy_Level()
{
    return false;
}

bool BGFX_RENDERER::Supports_Screen_Shot_Pixels()
{
    return true;
}

bool BGFX_RENDERER::Needs_Planar_Particles_On_Water_Surface()
{
    return true;
}

bool BGFX_RENDERER::Get_Adapter_Identifier(RenderAdapterIdentifier & adapter)
{
    return false;
}

void BGFX_RENDERER::Set_Render_State_Raw(unsigned state, unsigned value)
{
    Bgfx_Set_Legacy_Render_State(state, value);
}

static unsigned MainThreadId = 0;

void BGFX_RENDERER::Record_Main_Thread()
{
    MainThreadId = ThreadClass::_Get_Current_Thread_ID();
}

unsigned BGFX_RENDERER::Get_Main_Thread_ID()
{
    return MainThreadId;
}

unsigned BGFX_RENDERER::Get_Render_State_Raw(unsigned state)
{
    if (state == RS::CULLMODE)
    {
        return static_cast<unsigned>(BgfxBackend::Get_Cull_Mode());
    }
    return FixedFunctionState::Cached_Render_State(state);
}

void BGFX_RENDERER::Set_Texture_Stage_State_Raw(unsigned stage, unsigned state, unsigned value)
{
    Bgfx_Set_Legacy_Texture_Stage_State(stage, state, value);
}

void BGFX_RENDERER::Set_Transform_Raw(RenderTransform transform, const Matrix4x4 & m)
{
    Renderer::Set_Transform(transform, m);
}

void BGFX_RENDERER::Set_Transform_Raw(RenderTransform transform, const Matrix3D & m)
{
    Renderer::Set_Transform(transform, m);
}
