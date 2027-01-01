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
 *                 Project Name : ww3d                                                         *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/sortingrenderer.cpp                    $*
 *                                                                                             *
 *              Original Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 06/27/02 1:27p                                              $*
 *                                                                                             *
 *                    $Revision:: 2                                                           $*
 *                                                                                             *
 * 06/26/02 KM Matrix name change to avoid MAX conflicts                                       *
 * 06/27/02 KM Changes to max texture stage caps																*
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "sortingrenderer.h"
#include "dx8vertexbuffer.h"
#include "dx8indexbuffer.h"
#include "dx8wrapper.h"
#include "Renderer.h"
#include "vertmaterial.h"
#include "texture.h"
#include "d3d8.h"
#include "statistics.h"
#include <WWDebug/wwprofile.h>
#if defined(GENONLINE)
// GenOnline @performance bobtista 22/12/2026 Sorted triangle batching helper.
#include "GenOnlineSortedBatch.h"
// GenOnline @performance Ronin 01/01/2027 Particle sprites and the sort of the pool.
#include "GenOnlineDepthSort.h"
#include "GenOnlineParticleSprites.h"
#include <vector>
#endif
#include <Utility/cmath_adapter.h>
#include <algorithm>
#include <list>


bool SortingRendererClass::_EnableTriangleDraw=true;
static unsigned DEFAULT_SORTING_POLY_COUNT = 16384;	// (count * 3) must be less than 65536
static unsigned DEFAULT_SORTING_VERTEX_COUNT = 32768;	// count must be less than 65536

void SortingRendererClass::SetMinVertexBufferSize( unsigned val )
{
	DEFAULT_SORTING_VERTEX_COUNT = val;
	DEFAULT_SORTING_POLY_COUNT = val/2;	//typically have 2:1 vertex:triangle ratio.
}

struct ShortVectorIStruct
{
	unsigned short i;
	unsigned short j;
	unsigned short k;
};

struct TempIndexStruct
{
	ShortVectorIStruct tri;
	unsigned short idx;
	float z;
};

static RenderSortedBatchState Make_Render_Backend_Sorted_State(const RenderStateStruct& render_state);

bool operator <(const TempIndexStruct &l, const TempIndexStruct &r) { return l.z < r.z; }
bool operator <=(const TempIndexStruct &l, const TempIndexStruct &r) { return l.z <= r.z; }
bool operator >(const TempIndexStruct &l, const TempIndexStruct &r) { return l.z > r.z; }
bool operator >=(const TempIndexStruct &l, const TempIndexStruct &r) { return l.z >= r.z; }
bool operator ==(const TempIndexStruct &l, const TempIndexStruct &r) { return l.z == r.z; }
#if !defined(GENONLINE)
// ----------------------------------------------------------------------------
static
void InsertionSort(TempIndexStruct *begin, TempIndexStruct *end)
{
	for (TempIndexStruct *iter = begin + 1; iter < end; ++iter) {
		TempIndexStruct val = iter[0];
		TempIndexStruct *insert = iter;
		while (insert != begin && insert[-1] > val) {
			insert[0] = insert[-1];
			insert -= 1;
		}
		insert[0] = val;
	}
}

// ----------------------------------------------------------------------------
static
void Sort(TempIndexStruct *begin, TempIndexStruct *end)
{
	const int diff = end - begin;
	if (diff <= 16) {
		// Insertion sort has less overhead for small arrays
		InsertionSort(begin, end);
	} else {
		// Choose the median of begin, mid, and (end - 1) as the partitioning element.
		// Rearrange so that *(begin + 1) <= *begin <= *(end - 1).  These will be guard
		// elements.
		TempIndexStruct *mid = begin + diff/2;
		std::swap(mid[0], begin[1]);
		if (begin[1] > end[-1]) {
			std::swap(begin[1], end[-1]);
		}
		if (begin[0] > end[-1]) {
			std::swap(begin[0], end[-1]);
		}
		if (begin[1] > begin[0]) {
			std::swap(begin[1], begin[0]);
		}

		// *begin is now the partitioning element
		TempIndexStruct *begin1 = begin + 1;	// TODO: Temp fix until I find out who is passing me NaN
		TempIndexStruct *end1 = end - 1;			// TODO: Temp fix until I find out who is passing me NaN
		TempIndexStruct *left = begin + 1;
		TempIndexStruct *right = end - 1;
		for (;;) {
#if 0		// TODO: Temp fix until I find out who is passing me NaN.
			do ++left; while (left[0] < begin[0]);		// Scan up to find element >= than partition
			do --right; while (right[0] > begin[0]);	// Scan down to find element <= than partition
#else
			do ++left; while (left < end1 && left[0] < begin[0]);		// Scan up to find element >= than partition
			do --right; while (right > begin1 && right[0] > begin[0]);	// Scan down to find element <= than partition
#endif
			if (right < left) break;									// Pointers crossed.  Partitioning completed.
			std::swap(left[0], right[0]);							// Exchange elements.
		}
		std::swap(begin[0], right[0]);							// Insert partition element

		// Sort the smaller subarray first then the larger
		if (right - begin > end - (right + 1)) {
			Sort(right + 1, end);
			Sort(begin, right);
		} else {
			Sort(begin, right);
			Sort(right + 1, end);
		}
	}
}

#endif

// ----------------------------------------------------------------------------

class SortingNodeStruct
{
	W3DMPO_CODE(SortingNodeStruct)

public:
	RenderStateStruct sorting_state;

	Vector3 transformed_center;
	unsigned short start_index;			// First index used in the ib
	unsigned short polygon_count;			// Polygon count to process (3 indices = one polygon)
	unsigned short min_vertex_index;		// First index used in the vb
	unsigned short vertex_count;			// Number of vertices used in vb
	RenderSortedBatchState render_backend_state;
#if defined(GENONLINE)
	// GenOnline @performance Ronin 01/01/2027 A node holds either triangles of a sorting buffer or, with a sprite_count, particle sprites.
	unsigned sprite_group;
	unsigned first_sprite;
	unsigned sprite_count;
#endif
};

typedef std::list<SortingNodeStruct*> SortingNodeStructList;
static SortingNodeStructList sorted_list;
static SortingNodeStructList unsorted_list;
static SortingNodeStructList clean_list;
static unsigned total_sorting_vertices;

static SortingNodeStruct* Get_Sorting_Struct()
{
	if (!clean_list.empty()) {
		SortingNodeStruct* state = clean_list.front();
		clean_list.pop_front();
		return state;
	}
	return W3DNEW SortingNodeStruct();
}

// ----------------------------------------------------------------------------
//
// Temporary arrays for the sorting system
//
// ----------------------------------------------------------------------------

static TempIndexStruct* temp_index_array;
static unsigned temp_index_array_count;

static TempIndexStruct* Get_Temp_Index_Array(unsigned count)
{
	if (count < DEFAULT_SORTING_POLY_COUNT)
		count = DEFAULT_SORTING_POLY_COUNT;
	if (count>temp_index_array_count) {
		delete[] temp_index_array;
		temp_index_array=W3DNEWARRAY TempIndexStruct[count];
		temp_index_array_count=count;
	}
	return temp_index_array;
}

// ----------------------------------------------------------------------------
//
// Insert triangles to the sorting system.
//
// ----------------------------------------------------------------------------

void SortingRendererClass::Insert_Triangles(
	const SphereClass& bounding_sphere,
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count)
{
	if (!WW3D::Is_Sorting_Enabled()) {
		Renderer::Draw_Triangles(start_index,polygon_count,min_vertex_index,vertex_count);
		return;
	}

	SNAPSHOT_SAY(("SortingRenderer::Insert(start_i: %d, polygons : %d, min_vi: %d, vertex_count: %d)",
		start_index,polygon_count,min_vertex_index,vertex_count));


	DX8_RECORD_SORTING_RENDER(polygon_count,vertex_count);

	SortingNodeStruct* state=Get_Sorting_Struct();

	Renderer::Capture_Legacy_Render_State_For_Sorted_Draw(state->sorting_state);

 	WWASSERT(
		((state->sorting_state.index_buffer_type==BUFFER_TYPE_SORTING || state->sorting_state.index_buffer_type==BUFFER_TYPE_DYNAMIC_SORTING) &&
		(state->sorting_state.vertex_buffer_types[0]==BUFFER_TYPE_SORTING || state->sorting_state.vertex_buffer_types[0]==BUFFER_TYPE_DYNAMIC_SORTING)));


	state->start_index=start_index;
	state->polygon_count=polygon_count;
	state->min_vertex_index=min_vertex_index;
	state->vertex_count=vertex_count;
#if defined(GENONLINE)
	// GenOnline @performance Ronin 01/01/2027 A reused node may have held sprites.
	state->sprite_count=0;
#endif
	state->render_backend_state = Make_Render_Backend_Sorted_State(state->sorting_state);

	if (bounding_sphere.Is_Valid())
	{
		const Matrix4x4 mtx=To_Matrix4x4(state->sorting_state.view)*To_Matrix4x4(state->sorting_state.world);
		Matrix4x4::Transform_Vector(mtx,bounding_sphere.Center,&state->transformed_center);

		Insert_To_Sorted_List(state);
	}
	else
	{
		// TheSuperHackers @perf stephanmeesters 04/07/2026 Nodes without bounding information do not require sorting.
		state->transformed_center = Vector3(0.0f, 0.0f, 0.0f);
		unsorted_list.push_back(state);
	}

#ifdef DEBUG_CRASHING
	SortingVertexBufferClass* vertex_buffer=static_cast<SortingVertexBufferClass*>(state->sorting_state.vertex_buffers[0]);
	WWASSERT(vertex_buffer);
	WWASSERT(state->vertex_count<=vertex_buffer->Get_Vertex_Count());

	unsigned short* indices=nullptr;
	SortingIndexBufferClass* index_buffer=static_cast<SortingIndexBufferClass*>(state->sorting_state.index_buffer);
	WWASSERT(index_buffer);
	indices=index_buffer->index_buffer;
	WWASSERT(indices);
	indices+=state->start_index;
	indices+=state->sorting_state.iba_offset;

	for (int i=0;i<state->polygon_count;++i) {
		unsigned short idx1=indices[i*3]-state->min_vertex_index;
		unsigned short idx2=indices[i*3+1]-state->min_vertex_index;
		unsigned short idx3=indices[i*3+2]-state->min_vertex_index;
		WWASSERT(idx1<state->vertex_count);
		WWASSERT(idx2<state->vertex_count);
		WWASSERT(idx3<state->vertex_count);
	}
#endif // DEBUG_CRASHING
}

// ----------------------------------------------------------------------------
//
// Insert triangles to the sorting system, with no bounding information.
//
// ----------------------------------------------------------------------------

void SortingRendererClass::Insert_Triangles(
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count)
{
	Insert_Triangles(SphereClass(),start_index,polygon_count,min_vertex_index,vertex_count);
}

#if defined(GENONLINE)
// GenOnline @performance Ronin 01/01/2027 The node takes the current render state, and Flush_Sorting_Pool writes the vertices.
void SortingRendererClass::Insert_Sprites(unsigned group, unsigned first, unsigned count)
{
	DX8_RECORD_SORTING_RENDER(count*2,count*4);

	SortingNodeStruct* state=Get_Sorting_Struct();

	Renderer::Capture_Legacy_Render_State_For_Sorted_Draw(state->sorting_state);
	state->sorting_state.index_buffer_type=BUFFER_TYPE_DYNAMIC_SORTING;
	state->sorting_state.vertex_buffer_types[0]=BUFFER_TYPE_DYNAMIC_SORTING;

	state->start_index=0;
	state->polygon_count=count*2;
	state->min_vertex_index=0;
	state->vertex_count=count*4;
	state->sprite_group=group;
	state->first_sprite=first;
	state->sprite_count=count;
	state->render_backend_state = Make_Render_Backend_Sorted_State(state->sorting_state);
	state->transformed_center = Vector3(0.0f, 0.0f, 0.0f);
	unsorted_list.push_back(state);
}
#endif

// ----------------------------------------------------------------------------
//
// Flush all sorting polygons.
//
// ----------------------------------------------------------------------------

void Release_Refs(SortingNodeStruct* state)
{
	int i;
	for (i=0;i<MAX_VERTEX_STREAMS;++i) {
		REF_PTR_RELEASE(state->sorting_state.vertex_buffers[i]);
	}
	REF_PTR_RELEASE(state->sorting_state.index_buffer);
	REF_PTR_RELEASE(state->sorting_state.material);
	for (i=0;i<Renderer::Get_Max_Textures_Per_Pass();++i)
	{
		REF_PTR_RELEASE(state->sorting_state.Textures[i]);
	}
}

static unsigned overlapping_node_count;
static unsigned overlapping_polygon_count;
static unsigned overlapping_vertex_count;
static const unsigned MAX_OVERLAPPING_NODES=4096;
static SortingNodeStruct* overlapping_nodes[MAX_OVERLAPPING_NODES];

// ----------------------------------------------------------------------------

void SortingRendererClass::Insert_To_Sorted_List(SortingNodeStruct *state)
{
	/// @todo lorenzen sez use a bucket sort here... and stop copying so much data so many times

	for (SortingNodeStructList::iterator node = sorted_list.begin(); node != sorted_list.end(); ++node)
	{
		if (state->transformed_center.Z > (*node)->transformed_center.Z) {
			sorted_list.insert(node, state);
			return;
		}
	}

	sorted_list.push_back(state);
}

// ----------------------------------------------------------------------------

void SortingRendererClass::Insert_To_Sorting_Pool(SortingNodeStruct* state)
{
	if (overlapping_node_count>=MAX_OVERLAPPING_NODES) {
		Release_Refs(state);
		delete state;
		WWASSERT(0);
		return;
	}

	overlapping_nodes[overlapping_node_count]=state;
	overlapping_vertex_count+=state->vertex_count;
	overlapping_polygon_count+=state->polygon_count;
	overlapping_node_count++;
}

// ----------------------------------------------------------------------------
//static unsigned prevLight = 0xffffffff;

static RenderLight Make_Render_Backend_Light(const RenderStateStruct & render_state, int index)
{
	const auto & light = render_state.Lights[index];
	RenderLight rb_light;
	rb_light.type = light.Type;
	rb_light.position[0] = light.Position.x;
	rb_light.position[1] = light.Position.y;
	rb_light.position[2] = light.Position.z;
	rb_light.direction[0] = light.Direction.x;
	rb_light.direction[1] = light.Direction.y;
	rb_light.direction[2] = light.Direction.z;
	rb_light.diffuse[0] = light.Diffuse.r;
	rb_light.diffuse[1] = light.Diffuse.g;
	rb_light.diffuse[2] = light.Diffuse.b;
	rb_light.diffuse[3] = light.Diffuse.a;
	rb_light.ambient[0] = light.Ambient.r;
	rb_light.ambient[1] = light.Ambient.g;
	rb_light.ambient[2] = light.Ambient.b;
	rb_light.ambient[3] = light.Ambient.a;
	rb_light.specular[0] = light.Specular.r;
	rb_light.specular[1] = light.Specular.g;
	rb_light.specular[2] = light.Specular.b;
	rb_light.specular[3] = light.Specular.a;
	rb_light.range = light.Range;
	rb_light.falloff = light.Falloff;
	rb_light.attenuation[0] = light.Attenuation0;
	rb_light.attenuation[1] = light.Attenuation1;
	rb_light.attenuation[2] = light.Attenuation2;
	rb_light.theta = light.Theta;
	rb_light.phi = light.Phi;
	return rb_light;
}

static RenderSortedBatchState Make_Render_Backend_Sorted_State(const RenderStateStruct& render_state)
{
	static_assert(sizeof(render_state.world) == sizeof(Matrix4x4), "sorted matrix snapshot must match Matrix4x4 for reinterpret_cast");
	RenderSortedBatchState rb_state{};
	rb_state.shader = &render_state.shader;
	rb_state.material = render_state.material;
	for (unsigned i = 0; i < MAX_TEXTURE_STAGES; ++i)
	{
		rb_state.textures[i] = render_state.Textures[i];
	}
	rb_state.world = &reinterpret_cast<const Matrix4x4&>(render_state.world);
	rb_state.view = &reinterpret_cast<const Matrix4x4&>(render_state.view);
	const bool use_lights = (render_state.material != nullptr && render_state.material->Get_Lighting());
	for (int i = 0; i < 4; ++i)
	{
		rb_state.lights.lights[i] = Make_Render_Backend_Light(render_state, i);
		rb_state.lights.enabled[i] = use_lights && render_state.LightEnable[i];
	}
	Renderer::Capture_Sorted_Batch_Snapshot(rb_state, render_state);
	return rb_state;
}

static bool Same_Render_State(const RenderStateStruct& a, const RenderStateStruct& b)
{
	if (a.shader.Get_Bits() != b.shader.Get_Bits() || a.material != b.material)
	{
		return false;
	}

	if (!Renderer::Sorted_Render_States_Match(a, b))
	{
		return false;
	}

	for (int i = 0; i < Renderer::Get_Max_Textures_Per_Pass(); ++i)
	{
		if (a.Textures[i] != b.Textures[i])
		{
			return false;
		}
	}

	if (memcmp(&a.world, &b.world, sizeof(a.world)) != 0 ||
	    memcmp(&a.view, &b.view, sizeof(a.view)) != 0)
	{
		return false;
	}

	if (a.material->Get_Lighting() &&
	    (memcmp(a.LightEnable, b.LightEnable, sizeof(a.LightEnable)) != 0 ||
	     memcmp(a.Lights, b.Lights, sizeof(a.Lights)) != 0))
	{
		return false;
	}

	return true;
}

static void Apply_Render_State(SortingNodeStruct* state)
{
	Renderer::Apply_Sorted_Batch_State(state->render_backend_state);
}

#if defined(GENONLINE)
// GenOnline @performance bobtista 22/12/2026 Two nodes share a batch class only when the draw loop below would merge them.
static bool Same_Sorting_Node_State(unsigned node_a, unsigned node_b)
{
	const SortingNodeStruct* a = overlapping_nodes[node_a];
	const SortingNodeStruct* b = overlapping_nodes[node_b];
	if (a->sorting_state.material == nullptr || b->sorting_state.material == nullptr)
	{
		return false;
	}
	if (!Same_Render_State(a->sorting_state, b->sorting_state))
	{
		return false;
	}
	if (!Renderer::Sorted_Batch_Snapshots_Match(a->render_backend_state, b->render_backend_state))
	{
		return false;
	}
	return true;
}
#endif

// ----------------------------------------------------------------------------

void SortingRendererClass::Flush_Sorting_Pool()
{
	if (!overlapping_node_count) return;

	SNAPSHOT_SAY(("SortingSystem - Flush"));

	// Fill dynamic index buffer with sorting index buffer vertices
	TempIndexStruct* tis=Get_Temp_Index_Array(overlapping_polygon_count);

	unsigned vertexAllocCount = overlapping_vertex_count;
	if (DynamicVBAccessClass::Get_Default_Vertex_Count() < DEFAULT_SORTING_VERTEX_COUNT)
		vertexAllocCount = DEFAULT_SORTING_VERTEX_COUNT;	//make sure that we force the DX8 dynamic vertex buffer to maximum size
	if (overlapping_vertex_count > vertexAllocCount)
		vertexAllocCount = overlapping_vertex_count;
	WWASSERT(DEFAULT_SORTING_VERTEX_COUNT == 1 || vertexAllocCount <= DEFAULT_SORTING_VERTEX_COUNT);
	DynamicVBAccessClass dyn_vb_access(BUFFER_TYPE_DYNAMIC_DX8,dynamic_fvf_type,vertexAllocCount/*overlapping_vertex_count*/);
#if defined(GENONLINE)
	// GenOnline @performance bobtista 22/12/2026 Batching projects every pool vertex to the screen to find the triangles that can move.
	bool genonline_batch = GenOnlineSortedBatch::Is_Enabled();
	if (genonline_batch)
	{
		Matrix4x4 projection;
		genonline_batch = Renderer::Get_Sorted_Reorder_Projection(projection);
		if (genonline_batch)
		{
			GenOnlineSortedBatch::Begin(projection,overlapping_node_count,overlapping_vertex_count);
		}
	}
#endif
	{
		DynamicVBAccessClass::WriteLockClass lock(&dyn_vb_access);
		VertexFormatXYZNDUV2* dest_verts=(VertexFormatXYZNDUV2 *)lock.Get_Formatted_Vertex_Array();

		unsigned polygon_array_offset=0;
		unsigned vertex_array_offset=0;
		for (unsigned node_id=0;node_id<overlapping_node_count;++node_id) {
			SortingNodeStruct* state=overlapping_nodes[node_id];
#if defined(GENONLINE)
			// GenOnline @performance Ronin 01/01/2027 Both triangles of a sprite have the same depth, so they stay together in the sort.
			if (state->sprite_count != 0)
			{
				const GenOnlineParticleSprite* sprites=GenOnlineParticleSprites::Write_Vertices(state->sprite_group,state->first_sprite,state->sprite_count,dest_verts);
				for (unsigned i=0;i<state->sprite_count;++i)
				{
					const unsigned short corner=(unsigned short)(vertex_array_offset + i*4);
					TempIndexStruct* pair=tis + polygon_array_offset + i*2;
					pair[0].tri.i=corner;
					pair[0].tri.j=corner + 1;
					pair[0].tri.k=corner + 2;
					pair[1].tri.i=corner + 2;
					pair[1].tri.j=corner + 3;
					pair[1].tri.k=corner;
					pair[0].idx=pair[1].idx=(unsigned short)node_id;
					pair[0].z=pair[1].z=sprites[i].z;
				}
				dest_verts+=state->vertex_count;
				polygon_array_offset+=state->polygon_count;
				vertex_array_offset+=state->vertex_count;
				continue;
			}
#endif
			VertexFormatXYZNDUV2* src_verts=nullptr;
			SortingVertexBufferClass* vertex_buffer=static_cast<SortingVertexBufferClass*>(state->sorting_state.vertex_buffers[0]);
			WWASSERT(vertex_buffer);
			src_verts=vertex_buffer->VertexBuffer;
			WWASSERT(src_verts);
			src_verts+=state->sorting_state.vba_offset;
			src_verts+=state->sorting_state.index_base_offset;
			src_verts+=state->min_vertex_index;

			// If you have a crash in here and "dest_verts" points to illegal memory area,
			// it is because D3D is in illegal state, and the only known cure is rebooting.
			// This illegal state is usually caused by Quake3-engine powered games such as MOHAA.
			memcpy(dest_verts, src_verts, sizeof(VertexFormatXYZNDUV2)*state->vertex_count);
			dest_verts += state->vertex_count;

			const Matrix4x4 mtx=To_Matrix4x4(state->sorting_state.view)*To_Matrix4x4(state->sorting_state.world);
#if defined(GENONLINE)
			if (genonline_batch)
			{
				bool screen_box;
				bool additive;
				Renderer::Get_Sorted_Reorder_Node(state->render_backend_state,screen_box,additive);
				GenOnlineSortedBatch::Add_Node(node_id,src_verts,state->vertex_count,vertex_array_offset,mtx,state->sorting_state.shader,screen_box,additive);
			}
#endif

			unsigned short* indices=nullptr;
			SortingIndexBufferClass* index_buffer=static_cast<SortingIndexBufferClass*>(state->sorting_state.index_buffer);
			WWASSERT(index_buffer);
			indices=index_buffer->index_buffer;
			WWASSERT(indices);
			indices+=state->start_index;
			indices+=state->sorting_state.iba_offset;

			if (mtx[2][0] == 0.0f && mtx[2][1] == 0.0f && mtx[2][3] == 0.0f && mtx[2][2] == 1.0f) {
				// The common case for particle systems.
				for (int i=0;i<state->polygon_count;++i) {
					unsigned short idx1=indices[i*3]-state->min_vertex_index;
					unsigned short idx2=indices[i*3+1]-state->min_vertex_index;
					unsigned short idx3=indices[i*3+2]-state->min_vertex_index;
					WWASSERT(idx1<state->vertex_count);
					WWASSERT(idx2<state->vertex_count);
					WWASSERT(idx3<state->vertex_count);
					const VertexFormatXYZNDUV2 *v1 = src_verts + idx1;
					const VertexFormatXYZNDUV2 *v2 = src_verts + idx2;
					const VertexFormatXYZNDUV2 *v3 = src_verts + idx3;
					unsigned array_index=i+polygon_array_offset;
					WWASSERT(array_index<overlapping_polygon_count);
					TempIndexStruct *tis_ptr = tis + array_index;
					tis_ptr->tri.i = idx1 + vertex_array_offset;
					tis_ptr->tri.j = idx2 + vertex_array_offset;
					tis_ptr->tri.k = idx3 + vertex_array_offset;
					tis_ptr->idx = node_id;
					tis_ptr->z = (v1->z + v2->z + v3->z)/3.0f;
					DEBUG_ASSERTCRASH((! std::isnan(tis_ptr->z) && std::isfinite(tis_ptr->z)), ("Triangle has invalid center"));
				}
			} else {
				for (int i=0;i<state->polygon_count;++i) {
					unsigned short idx1=indices[i*3]-state->min_vertex_index;
					unsigned short idx2=indices[i*3+1]-state->min_vertex_index;
					unsigned short idx3=indices[i*3+2]-state->min_vertex_index;
					WWASSERT(idx1<state->vertex_count);
					WWASSERT(idx2<state->vertex_count);
					WWASSERT(idx3<state->vertex_count);
					const VertexFormatXYZNDUV2 *v1 = src_verts + idx1;
					const VertexFormatXYZNDUV2 *v2 = src_verts + idx2;
					const VertexFormatXYZNDUV2 *v3 = src_verts + idx3;
					unsigned array_index=i+polygon_array_offset;
					WWASSERT(array_index<overlapping_polygon_count);
					TempIndexStruct *tis_ptr = tis + array_index;
					tis_ptr->tri.i = idx1 + vertex_array_offset;
					tis_ptr->tri.j = idx2 + vertex_array_offset;
					tis_ptr->tri.k = idx3 + vertex_array_offset;
					tis_ptr->idx = node_id;
					tis_ptr->z = (mtx[2][0]*(v1->x + v2->x + v3->x) +
												mtx[2][1]*(v1->y + v2->y + v3->y) +
												mtx[2][2]*(v1->z + v2->z + v3->z))/3.0f + mtx[2][3];
					DEBUG_ASSERTCRASH((! std::isnan(tis_ptr->z) && std::isfinite(tis_ptr->z)), ("Triangle has invalid center"));
				}
			}

			polygon_array_offset+=state->polygon_count;
			vertex_array_offset+=state->vertex_count;
		}
	}

#if defined(GENONLINE)
	// GenOnline @performance Ronin 01/01/2027 Sorts by 11 bits of the depth at a time, which takes a fraction of the time of a comparison sort.
	tis=GenOnlineDepthSort(tis, overlapping_polygon_count);
#else
	Sort(tis, tis + overlapping_polygon_count);
#endif
#if defined(GENONLINE)
	if (genonline_batch)
	{
		GenOnlineSortedBatch::Classify_Nodes(Same_Sorting_Node_State);
	}
#endif

	// TheSuperHackers @fix stephanmeesters 10/06/2026
	// Split rendering into chunks to prevent a crash when exceeding the 16-bit index buffer limit.
	constexpr const unsigned MAX_INDEX_CHUNK = 65535;
	Renderer::Begin_Sorted_Batch_Pass();
	unsigned chunkOffset = 0;
	while (chunkOffset < overlapping_polygon_count)
	{
		unsigned chunkCount = overlapping_polygon_count - chunkOffset;
		if (chunkCount * 3 > MAX_INDEX_CHUNK) {
			chunkCount = MAX_INDEX_CHUNK / 3;
		}
		const unsigned chunkEnd = chunkOffset + chunkCount;
#if defined(GENONLINE)
		// GenOnline @performance bobtista 22/12/2026 Reorders the chunk so the draw loop below finds longer runs of one render state.
		if (genonline_batch)
		{
			static std::vector<TempIndexStruct> genonline_chunk;
			genonline_chunk.assign(tis + chunkOffset, tis + chunkEnd);
			for (unsigned a=0;a<chunkCount;++a)
			{
				const TempIndexStruct& t=genonline_chunk[a];
				GenOnlineSortedBatch::Add_Triangle(t.tri.i,t.tri.j,t.tri.k,t.idx);
			}
			const unsigned* order=GenOnlineSortedBatch::Build_Order();
			for (unsigned a=0;a<chunkCount;++a)
			{
				tis[chunkOffset + a]=genonline_chunk[order[a]];
			}
		}
#endif

		DynamicIBAccessClass dyn_ib_access(BUFFER_TYPE_DYNAMIC_DX8,chunkCount*3);
		{
			DynamicIBAccessClass::WriteLockClass lock(&dyn_ib_access);
			ShortVectorIStruct* sorted_polygon_index_array=(ShortVectorIStruct*)lock.Get_Index_Array();

			for (unsigned a=0;a<chunkCount;++a) {
				sorted_polygon_index_array[a]=tis[chunkOffset + a].tri;
			}
		}

		// Set index buffer and render!

		Renderer::Set_Index_Buffer(dyn_ib_access,0); // Override with this buffer (do something to prevent need for this!)
		Renderer::Set_Vertex_Buffer(dyn_vb_access); // Override with this buffer (do something to prevent need for this!)

		Renderer::Apply_Render_State_Changes();

		// TheSuperHackers @performance stephanmeesters 21/11/2026 Batch consecutive triangles of different nodes when they share the same render state.
		unsigned start = chunkOffset;
		while (start < chunkEnd)
		{
			SortingNodeStruct* start_node = overlapping_nodes[tis[start].idx];

			unsigned end;
			for (end = start + 1; end < chunkEnd; ++end)
			{
				SortingNodeStruct* node = overlapping_nodes[tis[end].idx];
				if (node != start_node && !Same_Render_State(start_node->sorting_state, node->sorting_state))
				{
					break;
				}
				if (node != start_node && !Renderer::Sorted_Batch_Snapshots_Match(start_node->render_backend_state, node->render_backend_state))
				{
					break;
				}
			}

			Apply_Render_State(start_node);
			Renderer::Draw_Triangles((start - chunkOffset) * 3, end - start, 0, overlapping_vertex_count);
			start = end;
		}

		chunkOffset += chunkCount;
	}
	Renderer::End_Sorted_Batch_Pass();

	// Release all references and return nodes back to the clean list for the frame...
	for (unsigned node_id=0;node_id<overlapping_node_count;++node_id) {
		SortingNodeStruct* state=overlapping_nodes[node_id];
		Release_Refs(state);
		clean_list.push_front(state);
	}
	overlapping_node_count=0;
	overlapping_polygon_count=0;
	overlapping_vertex_count=0;

	SNAPSHOT_SAY(("SortingSystem - Done flushing"));

}

// ----------------------------------------------------------------------------

void SortingRendererClass::Flush()
{
	WWPROFILE("SortingRenderer::Flush");
	Matrix4x4 old_view;
	Matrix4x4 old_world;
	Renderer::Get_Transform(RenderTransform_View,old_view);
	Renderer::Get_Transform(RenderTransform_World,old_world);

	// TheSuperHackers @perf stephanmeesters 04/07/2026
	// Splice nodes that have no bounding information (Z=0.0) at the correct location into the sorted list.
	SortingNodeStructList::iterator node = sorted_list.begin();
	while (node != sorted_list.end() && (*node)->transformed_center.Z > 0.0f) {
		++node;
	}
	sorted_list.splice(node, unsorted_list);

	while (!sorted_list.empty()) {
		SortingNodeStruct* state = sorted_list.front();
		sorted_list.pop_front();

		if ((state->sorting_state.index_buffer_type==BUFFER_TYPE_SORTING || state->sorting_state.index_buffer_type==BUFFER_TYPE_DYNAMIC_SORTING) &&
			(state->sorting_state.vertex_buffer_types[0]==BUFFER_TYPE_SORTING || state->sorting_state.vertex_buffer_types[0]==BUFFER_TYPE_DYNAMIC_SORTING)) {
#if defined(GENONLINE)
			// GenOnline @performance Ronin 01/01/2027 Indices have 16 bits, so a full pool draws before it takes another node.
			if (overlapping_vertex_count + state->vertex_count > DynamicVBAccessClass::MAX_VERTEX_COUNT)
			{
				Flush_Sorting_Pool();
			}
#endif
			Insert_To_Sorting_Pool(state);
		}
		else {
			Renderer::Restore_Legacy_Render_State_For_Sorted_Draw(state->sorting_state);
			Renderer::Begin_Sorted_Batch_Pass();
			Renderer::Draw_Triangles(state->start_index,state->polygon_count,state->min_vertex_index,state->vertex_count);
			Renderer::End_Sorted_Batch_Pass();
			Renderer::Release_Legacy_Render_State_For_Sorted_Draw();
			Release_Refs(state);
			clean_list.push_front(state);
		}
	}

	bool old_enable=Renderer::Is_Triangle_Draw_Enabled();
	Renderer::Set_Triangle_Draw_Enabled(_EnableTriangleDraw);
	Flush_Sorting_Pool();
	Renderer::Set_Triangle_Draw_Enabled(old_enable);

#if defined(GENONLINE)
	// GenOnline @performance Ronin 01/01/2027 The pool has drawn every sprite.
	GenOnlineParticleSprites::Clear();
#endif

	Renderer::Set_Index_Buffer(nullptr,0);
	Renderer::Set_Vertex_Buffer(nullptr);
	total_sorting_vertices=0;

	DynamicIBAccessClass::_Reset(false);
	DynamicVBAccessClass::_Reset(false);


	Renderer::Set_Transform(RenderTransform_View,old_view);
	Renderer::Set_Transform(RenderTransform_World,old_world);

}

// ----------------------------------------------------------------------------

void SortingRendererClass::Deinit()
{
	//
	//	Flush the sorted list
	//
	while (!sorted_list.empty()) {
		delete sorted_list.front();
		sorted_list.pop_front();
	}

	//
	//	Flush the unsorted list
	//
	while (!unsorted_list.empty()) {
		delete unsorted_list.front();
		unsorted_list.pop_front();
	}

	//
	//	Flush the clean list
	//
	while (!clean_list.empty()) {
		delete clean_list.front();
		clean_list.pop_front();
	}

#if defined(GENONLINE)
	// GenOnline @performance Ronin 01/01/2027 Releases the textures of sprites that were never drawn.
	GenOnlineParticleSprites::Clear();
#endif

	delete[] temp_index_array;
	temp_index_array=nullptr;
	temp_index_array_count=0;
}
