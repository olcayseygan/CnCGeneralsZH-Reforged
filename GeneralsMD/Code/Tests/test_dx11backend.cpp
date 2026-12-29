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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

// The backend driven the way the engine drives a device: set a transform, set a stage state, set a
// stream, draw.  Nothing here builds a shader or a state object by hand, because the point is that
// the engine does not either.
//
// What it checks is the colour that lands in the render target, which is the only thing that tells
// the whole chain apart from a chain that merely runs: a transform applied on the wrong side, a
// vertex colour read as the wrong format, a combiner argument crossed, all of them draw something.

#include "test_harness.h"

#include "dx11backend.h"
#include "dx11motion.h"
#include "dx11post.h"
#include "dx11resource.h"
#include "dx11water.h"
#include "selflit.h"
#include "Platform/HazardCloudCore.h"
#include "Platform/HazardCloudSharedShader.h"
#include "Platform/WaterConstants.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <chrono>
#include <thread>
#include <vector>
#include <windows.h>

static const unsigned TARGET_SIZE = 64;
static const DWORD BACKEND_FVF = D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_TEX2|D3DFVF_DIFFUSE;

// All four bytes different, so a channel read in the wrong order is a wrong answer rather than a
// lucky one.  D3DCOLOR order is alpha, red, green, blue.
static const DWORD VERTEX_COLOUR = 0xff112233;
static const unsigned char EXPECTED_BLUE = 0x33;
static const unsigned char EXPECTED_GREEN = 0x22;
static const unsigned char EXPECTED_RED = 0x11;

struct BackendVertex
{
	float Position[3];
	float Normal[3];
	DWORD Diffuse;
	float TexCoord0[2];
	float TexCoord1[2];
};

static void set_identity(float matrix[16])
{
	memset(matrix, 0, sizeof(float) * 16);
	matrix[0] = 1.0f;
	matrix[5] = 1.0f;
	matrix[10] = 1.0f;
	matrix[15] = 1.0f;
}

// A quad already in clip space, drawn as two triangles the way every mesh in the engine is.
static const BackendVertex QUAD_VERTICES[4] = {
	{ { -1.0f, -1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
	{ { -1.0f,  1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
	{ {  1.0f,  1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
	{ {  1.0f, -1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } }
};

static const unsigned short QUAD_INDICES[6] = { 0, 1, 2, 0, 2, 3 };

// Sets the backend up the way an unlit textureless draw is set up, and leaves it ready to draw.
static void configure_unlit_pass_through(DX11BackendClass & backend)
{
	float identity[16];
	set_identity(identity);
	backend.Set_Transform(D3DTS_WORLD, identity);
	backend.Set_Transform(D3DTS_VIEW, identity);
	backend.Set_Transform(D3DTS_PROJECTION, identity);

	backend.Set_Render_State(D3DRS_LIGHTING, FALSE);
	backend.Set_Render_State(D3DRS_COLORVERTEX, TRUE);
	backend.Set_Render_State(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_COLOR1);
	backend.Set_Render_State(D3DRS_AMBIENTMATERIALSOURCE, D3DMCS_MATERIAL);
	backend.Set_Render_State(D3DRS_EMISSIVEMATERIALSOURCE, D3DMCS_MATERIAL);
	backend.Set_Render_State(D3DRS_SPECULARMATERIALSOURCE, D3DMCS_MATERIAL);
	backend.Set_Render_State(D3DRS_ZENABLE, D3DZB_FALSE);
	backend.Set_Render_State(D3DRS_ZWRITEENABLE, FALSE);
	backend.Set_Render_State(D3DRS_CULLMODE, D3DCULL_NONE);
	backend.Set_Render_State(D3DRS_ALPHABLENDENABLE, FALSE);

	// One stage, selecting the diffuse colour, with nothing bound: the combiner that hands the
	// vertex colour through untouched.
	backend.Set_Texture_Stage_State(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
	backend.Set_Texture_Stage_State(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
	backend.Set_Texture_Stage_State(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
	backend.Set_Texture_Stage_State(0, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU);
	backend.Set_Texture_Stage_State(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	backend.Set_Texture_Stage_State(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	backend.Set_Texture_Stage_State(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

	backend.Set_Vertex_Format(BACKEND_FVF);
}

TEST(dx11backend_a_draw_set_up_the_d3d9_way_lands_in_the_render_target)
{
	DX11DeviceClass device;
	device.Request_Debug_Layer();
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));

	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));

	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));

	const float clear_colour[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
	device.Get_Context()->ClearRenderTargetView(target_view, clear_colour);
	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);

	// The buffers, asked for the way the engine asks: a managed vertex buffer filled once and a
	// managed index buffer beside it.
	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));

	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

	device.Get_Context()->CopyResource(staging, target);

	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));

	const unsigned char * centre = static_cast<const unsigned char *>(mapped.pData)
		+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
	if (centre[0] != EXPECTED_BLUE) {
		printf("  centre pixel bgra %02x %02x %02x %02x\n",
			centre[0], centre[1], centre[2], centre[3]);
	}
	CHECK_EQ(centre[0], EXPECTED_BLUE);
	CHECK_EQ(centre[1], EXPECTED_GREEN);
	CHECK_EQ(centre[2], EXPECTED_RED);

	// The quad covers the target, so a corner says the same thing.  A transform applied on the
	// wrong side leaves the centre right and the corners green.
	const unsigned char * corner = static_cast<const unsigned char *>(mapped.pData);
	CHECK_EQ(corner[0], EXPECTED_BLUE);
	CHECK_EQ(corner[2], EXPECTED_RED);

	device.Get_Context()->Unmap(staging, 0);

	unsigned pipelines = 0;
	unsigned long long made = 0;
	unsigned long long refused = 0;
	backend.Statistics(pipelines, made, refused);
	CHECK_EQ(pipelines, 1u);
	CHECK_EQ(made, 1ull);
	CHECK_EQ(refused, 0ull);

	indices->Release();
	vertices->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

// Direct3D 9 takes a light in world space and lights in camera space, carrying the light through the
// view matrix itself.  The generated shader lights in camera space too, so the backend has to make
// the same product before the light goes up; without it a world space direction is dotted against a
// camera space normal and every model is shaded from the wrong angle.
//
// The view here is a quarter turn about x and the world is its inverse, so the quad and its normal
// come out exactly where they started and the only thing the view matrix touches is the light.  A
// world direction of (0,-1,0) becomes (0,0,-1) in camera space, which is straight at the quad: the
// fix lights it fully and the fault lights it not at all.
TEST(dx11backend_a_light_is_carried_into_camera_space)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));

	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));

	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));

	const float clear_colour[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
	device.Get_Context()->ClearRenderTargetView(target_view, clear_colour);
	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);

	// A quarter turn about x, and the world matrix that undoes it.
	float view[16];
	set_identity(view);
	view[5] = 0.0f;  view[6] = 1.0f;
	view[9] = -1.0f; view[10] = 0.0f;

	float world[16];
	set_identity(world);
	world[5] = 0.0f;  world[6] = -1.0f;
	world[9] = 1.0f;  world[10] = 0.0f;

	backend.Set_Transform(D3DTS_WORLD, world);
	backend.Set_Transform(D3DTS_VIEW, view);

	backend.Set_Render_State(D3DRS_LIGHTING, TRUE);
	backend.Set_Render_State(D3DRS_SPECULARENABLE, FALSE);
	backend.Set_Render_State(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_MATERIAL);
	backend.Set_Render_State(D3DRS_AMBIENT, 0);

	const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	const float black[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	backend.Set_Material(black, white, black, black, 1.0f);

	// Blue brightest, red dimmest, so a channel swap is a wrong answer rather than a lucky one.
	const float light_diffuse[4] = { 0.25f, 0.5f, 0.75f, 1.0f };
	const float direction[4] = { 0.0f, -1.0f, 0.0f, 0.0f };
	const float attenuation[4] = { 1.0f, 0.0f, 0.0f, 100000.0f };
	backend.Set_Light(0, D3DLIGHT_DIRECTIONAL, black, direction, light_diffuse, black,
		attenuation, black, black);

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));

	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

	device.Get_Context()->CopyResource(staging, target);

	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));

	const unsigned char * centre = static_cast<const unsigned char *>(mapped.pData)
		+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
	if (centre[0] < 189 || centre[0] > 193) {
		printf("  centre pixel bgra %02x %02x %02x %02x\n",
			centre[0], centre[1], centre[2], centre[3]);
	}
	CHECK(centre[0] >= 189 && centre[0] <= 193);
	CHECK(centre[1] >= 126 && centre[1] <= 130);
	CHECK(centre[2] >= 62 && centre[2] <= 66);

	device.Get_Context()->Unmap(staging, 0);

	indices->Release();
	vertices->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

// The Hemispheric Ambient option on a quad lit by the scene ambient alone, whose normal stays (0,0,1)
// in camera space.  A view with no turn has the world's up at (0,0,1), so the quad faces straight up
// and takes one plus the spread; turned half way round x, up is (0,0,-1) and the same quad faces
// straight down.  If the program read the wrong half of MaterialPower the two pixels would come out
// the same.  Tilted 45 degrees round x with no world, the quad still faces straight up; the view's
// third column in place of its third row would read it as a wall.  Off, the flat ambient comes back.
TEST(dx11backend_the_hemispheric_ambient_follows_the_view)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));

	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));

	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));

	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);

	backend.Set_Render_State(D3DRS_LIGHTING, TRUE);
	backend.Set_Render_State(D3DRS_SPECULARENABLE, FALSE);
	backend.Set_Render_State(D3DRS_AMBIENTMATERIALSOURCE, D3DMCS_MATERIAL);
	backend.Set_Render_State(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_MATERIAL);
	backend.Set_Render_State(D3DRS_EMISSIVEMATERIALSOURCE, D3DMCS_MATERIAL);
	backend.Set_Render_State(D3DRS_AMBIENT, 0x00808080);

	const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	const float black[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	backend.Set_Material(white, black, black, black, 1.0f);

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));

	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	float identity[16];
	set_identity(identity);
	float half_turn[16];		// as the view and as the world that undoes it, so the same quad is drawn
	set_identity(half_turn);
	half_turn[5] = -1.0f;
	half_turn[10] = -1.0f;

	float tilt[16];
	set_identity(tilt);
	tilt[5] = 0.70710678f;  tilt[6] = 0.70710678f;
	tilt[9] = -0.70710678f; tilt[10] = 0.70710678f;

	struct Shot { bool Hemi; const float * View; const float * World; unsigned char Bgr[3]; };
	Shot shots[4] = {
		{ false, identity, identity, { 0, 0, 0 } },
		{ true, identity, identity, { 0, 0, 0 } },
		{ true, half_turn, half_turn, { 0, 0, 0 } },
		{ true, tilt, identity, { 0, 0, 0 } }
	};
	for (unsigned index = 0; index < 4; ++index) {
		const float clear_colour[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
		device.Get_Context()->ClearRenderTargetView(target_view, clear_colour);
		backend.Set_Hemi_Ambient(shots[index].Hemi);
		backend.Set_Transform(D3DTS_VIEW, shots[index].View);
		backend.Set_Transform(D3DTS_WORLD, shots[index].World);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
		device.Get_Context()->CopyResource(staging, target);
		D3D11_MAPPED_SUBRESOURCE mapped;
		CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
		const unsigned char * centre = static_cast<const unsigned char *>(mapped.pData)
			+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
		memcpy(shots[index].Bgr, centre, 3);
		device.Get_Context()->Unmap(staging, 0);
	}

	// 0x80 flat; times 1.4, 1.3, 1.25 facing up and 0.6, 0.7, 0.75 facing down (blue, green, red).
	CHECK(shots[0].Bgr[0] >= 126 && shots[0].Bgr[0] <= 130);
	CHECK(shots[1].Bgr[0] >= 177 && shots[1].Bgr[0] <= 181);
	CHECK(shots[1].Bgr[1] >= 164 && shots[1].Bgr[1] <= 168);
	CHECK(shots[1].Bgr[2] >= 158 && shots[1].Bgr[2] <= 162);
	CHECK(shots[2].Bgr[0] >= 75 && shots[2].Bgr[0] <= 79);
	CHECK(shots[2].Bgr[1] >= 88 && shots[2].Bgr[1] <= 92);
	CHECK(shots[2].Bgr[2] >= 94 && shots[2].Bgr[2] <= 98);
	CHECK(shots[3].Bgr[0] >= 177 && shots[3].Bgr[0] <= 181);

	indices->Release();
	vertices->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

// The same state twice is one pipeline, and a changed stage program is a second.  The engine sets
// the same handful of combinations thousands of times a frame, so a cache that missed would compile
// a shader per draw and the frame time would be the symptom rather than the picture.
TEST(dx11backend_the_same_state_resolves_to_one_pipeline)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(device.Get_Device(), sizeof(QUAD_VERTICES),
		D3DPOOL_MANAGED, 0, QUAD_VERTICES, &vertices));

	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(device.Get_Device(), sizeof(QUAD_INDICES),
		D3DPOOL_MANAGED, 0, QUAD_INDICES, &indices));

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

	unsigned pipelines = 0;
	unsigned long long made = 0;
	unsigned long long refused = 0;
	backend.Statistics(pipelines, made, refused);
	CHECK_EQ(pipelines, 1u);
	CHECK_EQ(made, 2ull);

	// A different combiner program is a different pipeline.
	backend.Set_Texture_Stage_State(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

	backend.Statistics(pipelines, made, refused);
	CHECK_EQ(pipelines, 2u);
	CHECK_EQ(refused, 0ull);

	indices->Release();
	vertices->Release();
	backend.Shutdown();
}

// The pass-through state under a perspective projection, the only kind of scene draw that may wait
// for the worker: an identity projection is how Render2D draws the interface.
static void configure_perspective_pass_through(DX11BackendClass & backend)
{
	configure_unlit_pass_through(backend);
	float perspective[16];
	set_identity(perspective);
	perspective[11] = 1.0f;
	perspective[15] = 0.0f;
	backend.Set_Transform(D3DTS_PROJECTION, perspective);
}

// With the compile off the frame, a state neither cache holds leaves its draws out until the
// worker has its two programs: the second draw of the same state queues nothing more, and the
// draw after they land is made from them with no compile of its own.
TEST(dx11backend_a_missing_program_compiles_off_the_frame)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	backend.Set_Compile_Off_Frame(true);

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(device.Get_Device(), sizeof(QUAD_VERTICES),
		D3DPOOL_MANAGED, 0, QUAD_VERTICES, &vertices));

	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(device.Get_Device(), sizeof(QUAD_INDICES),
		D3DPOOL_MANAGED, 0, QUAD_INDICES, &indices));

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_perspective_pass_through(backend);
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	CHECK(!backend.Draw_Indexed_Triangles(6, 0, 0));
	CHECK(!backend.Draw_Indexed_Triangles(6, 0, 0));

	// FXC takes about a tenth of a second for these two; twenty seconds is a hung worker.
	const unsigned WAIT_STEPS = 2000;
	bool drawn = false;
	for (unsigned step = 0; step < WAIT_STEPS && !drawn; ++step) {
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
		drawn = backend.Draw_Indexed_Triangles(6, 0, 0);
	}
	CHECK(drawn);

	unsigned off_frame = 0;
	double longest = 0.0;
	unsigned long long waited = 0;
	backend.Compile_Statistics(off_frame, longest, waited);
	CHECK_EQ(off_frame, 2u);
	CHECK(waited >= 2ull);
	CHECK(longest > 0.0);

	unsigned pipelines = 0;
	unsigned long long made = 0;
	unsigned long long refused = 0;
	backend.Statistics(pipelines, made, refused);
	CHECK_EQ(pipelines, 1u);
	CHECK_EQ(made, 1ull);

	// Night falls: the window's own program is in no cache, and the draw goes on without its light.
	backend.Set_Additive_Gain(2.0f);
	backend.Set_Self_Lit(SELF_LIT_LAMP);
	backend.Set_Self_Lit_Gain(2.0f);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	unsigned long long waited_at_night = 0;
	backend.Compile_Statistics(off_frame, longest, waited_at_night);
	CHECK_EQ(waited_at_night, waited);

	indices->Release();
	vertices->Release();
	backend.Shutdown();
}

// A key still waiting on the worker is drawn at once by a draw that may not wait: the same state
// under Render2D's identity projection compiles on the spot rather than leaving the interface out.
TEST(dx11backend_a_draw_that_may_not_wait_compiles_a_pending_key_on_the_spot)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	backend.Set_Compile_Off_Frame(true);

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(device.Get_Device(), sizeof(QUAD_VERTICES),
		D3DPOOL_MANAGED, 0, QUAD_VERTICES, &vertices));

	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(device.Get_Device(), sizeof(QUAD_INDICES),
		D3DPOOL_MANAGED, 0, QUAD_INDICES, &indices));

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_perspective_pass_through(backend);
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	CHECK(!backend.Draw_Indexed_Triangles(6, 0, 0));
	float identity[16];
	set_identity(identity);
	backend.Set_Transform(D3DTS_PROJECTION, identity);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

	unsigned pipelines = 0;
	unsigned long long made = 0;
	unsigned long long refused = 0;
	backend.Statistics(pipelines, made, refused);
	CHECK_EQ(pipelines, 1u);
	CHECK_EQ(made, 1ull);

	indices->Release();
	vertices->Release();
	backend.Shutdown();
}

// The vertex block goes into a ring of 4096 one-kilobyte entries, so 5000 draws with a world matrix
// each wrap it once, and the draw after them reads an entry written NO_OVERWRITE past the discard.
// Every one of the 5000 puts the quad off the target; the last puts it back over the whole of it.
// A wrap that bound the wrong entry, or wrote into the allocation the discard threw away, draws
// that last quad off the target too and the centre stays the clear colour.  Then the bindings are
// forgotten and the same draw is made again with nothing changed: no block is written, and only a
// rebind at the entry the last write went to puts the quad back.
TEST(dx11backend_a_wrapped_constant_ring_draws_with_the_latest_block)
{
	const unsigned OFF_TARGET_DRAWS = 5000;

	DX11DeviceClass device;
	device.Request_Debug_Layer();
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));

	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));

	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));

	const float clear_colour[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));

	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	// Clip x from 2 up, a hair further each draw so every block differs from the one before.
	float world[16];
	for (unsigned draw = 0; draw < OFF_TARGET_DRAWS; ++draw) {
		set_identity(world);
		world[12] = 3.0f + 0.0001f * static_cast<float>(draw);
		backend.Set_Transform(D3DTS_WORLD, world);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	}

	for (unsigned pass = 0; pass < 2; ++pass) {
		device.Get_Context()->ClearRenderTargetView(target_view, clear_colour);
		if (pass == 0) {
			set_identity(world);
			backend.Set_Transform(D3DTS_WORLD, world);
		} else {
			backend.Forget_Bindings();
		}
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

		device.Get_Context()->CopyResource(staging, target);
		D3D11_MAPPED_SUBRESOURCE mapped;
		CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
		const unsigned char * centre = static_cast<const unsigned char *>(mapped.pData)
			+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
		if (centre[0] != EXPECTED_BLUE) {
			printf("  pass %u centre pixel bgra %02x %02x %02x %02x\n",
				pass, centre[0], centre[1], centre[2], centre[3]);
		}
		CHECK_EQ(centre[0], EXPECTED_BLUE);
		CHECK_EQ(centre[1], EXPECTED_GREEN);
		CHECK_EQ(centre[2], EXPECTED_RED);
		device.Get_Context()->Unmap(staging, 0);
	}

	// One vertex block a draw before the second pass, which writes none, and one pixel block.  A
	// ring renames on its first write and on each wrap: the vertex ring twice, the pixel ring once.
	// Without offsets every write is a rename.
	unsigned writes = 0;
	unsigned renames = 0;
	backend.Take_Frame_Constant_Writes(writes, renames);
	CHECK_EQ(writes, OFF_TARGET_DRAWS + 2);
	if (backend.Constant_Offsets()) {
		CHECK_EQ(renames, 3u);
	} else {
		CHECK_EQ(renames, writes);
	}

	indices->Release();
	vertices->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

// The sorted runs flip between a few pixel blocks, so a block still in the ring is bound again at
// the entry it was written to rather than written again (Rebind_Recent_Pixel_Constants).  Two texture
// factors alternate with two fresh ones after each pair, which takes both out of the four the
// backend remembers every other round, and the rounds go on until the ring has wrapped more than
// once.  A block bound again from before a wrap, where later writes have gone since, draws another
// colour.
TEST(dx11backend_a_pixel_block_bound_again_draws_its_own_colour_across_a_ring_wrap)
{
	const unsigned ROUNDS = 1500;
	const DWORD FACTORS[2] = { 0xff112233, 0xff445566 };
	const DWORD FRESH_FACTOR = 0xff800000;

	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));

	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));

	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));
	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLORARG1, D3DTA_TFACTOR);
	backend.Set_Texture_Stage_State(0, D3DTSS_ALPHAARG1, D3DTA_TFACTOR);

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	unsigned wrong = 0;
	for (unsigned round = 0; round < ROUNDS; ++round) {
		for (unsigned pick = 0; pick < 2; ++pick) {
			backend.Set_Render_State(D3DRS_TEXTUREFACTOR, FACTORS[pick]);
			CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

			device.Get_Context()->CopyResource(staging, target);
			D3D11_MAPPED_SUBRESOURCE mapped;
			CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
			const unsigned char * centre = static_cast<const unsigned char *>(mapped.pData)
				+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
			const DWORD drawn = (static_cast<DWORD>(centre[3]) << 24) | (centre[2] << 16)
				| (centre[1] << 8) | centre[0];
			if (drawn != FACTORS[pick]) {
				if (wrong == 0) {
					printf("  round %u factor %08x drew %08x\n", round, FACTORS[pick], drawn);
				}
				++wrong;
			}
			device.Get_Context()->Unmap(staging, 0);
		}
		for (unsigned fresh = 0; fresh < 2; ++fresh) {
			backend.Set_Render_State(D3DRS_TEXTUREFACTOR, FRESH_FACTOR | (round * 2 + fresh));
			CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
		}
	}
	CHECK_EQ(wrong, 0u);

	// Fewer pixel blocks written than drawn, so the two were bound again, and the vertex ring's
	// first write and the pixel ring's first write and two wraps at least.
	unsigned writes = 0;
	unsigned renames = 0;
	backend.Take_Frame_Constant_Writes(writes, renames);
	printf("  %u constant writes, %u renames over %u draws\n", writes, renames, ROUNDS * 4);
	if (backend.Constant_Offsets()) {
		CHECK(writes < ROUNDS * 4);
		CHECK(renames >= 4u);
	}

	indices->Release();
	vertices->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

// A pass multiplying what is under it goes up without the blast lights: the pass under it took
// them, and the multiply would light the surface twice.  A blend change raises no constant flag of
// its own, so the pixel block is built again only when Pixel_Blend_Key moves, and the multiply test
// is part of it.  Read through the block the draw went up with: the multiply passes that read the
// lights are the terrain's programs, and a generated multiply program samples none.
TEST(dx11backend_a_multiply_pass_goes_up_without_the_blast_lights)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));
	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));

	configure_unlit_pass_through(backend);
	CHECK(backend.Begin_Shadow_Map(64));
	backend.End_Shadow_Map();
	backend.Set_Shadow_Parameters(0.001f, 0.5f, 2.0f, 1.0f, 1.0f, 1.0f, 0.0f);
	const float blast[BLAST_LIGHT_FLOATS] = {
		0.0f, 0.0f, 0.5f, 10.0f,  1.0f, 0.5f, 0.25f, 1.0f,  0.1f, 0.1f, 0.1f, 0.0f };
	backend.Set_Blast_Lights(blast, 1);

	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);
	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	backend.Set_Render_State(D3DRS_ALPHABLENDENABLE, TRUE);
	for (unsigned pass = 0; pass < 3; ++pass) {
		const bool multiply = pass == 1;
		backend.Set_Render_State(D3DRS_SRCBLEND, multiply ? D3DBLEND_ZERO : D3DBLEND_SRCALPHA);
		backend.Set_Render_State(D3DRS_DESTBLEND, multiply ? D3DBLEND_SRCCOLOR : D3DBLEND_INVSRCALPHA);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
		CHECK_EQ(backend.Pixel_Block_Blast_Lights(), multiply ? 0u : 1u);
	}

	indices->Release();
	vertices->Release();
	target_view->Release();
	target->Release();
	backend.Shutdown();
}

// The interface is drawn by Render2D under an identity projection after the world, and the shadow
// parameters are still set then.  Such a draw must not build a receiving program: its pixels map to
// the world's origin, and the whole command bar went dark whenever the sun's box covered the map's
// corner.  Counted in pipelines: the identity draw with the sun's map set and the one without it
// share a program, and only the perspective draw between them builds a second.
TEST(dx11backend_the_interface_takes_no_sun_shadow)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));
	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));

	configure_unlit_pass_through(backend);
	CHECK(backend.Begin_Shadow_Map(64));
	backend.End_Shadow_Map();
	backend.Set_Shadow_Parameters(0.001f, 0.5f, 2.0f, 1.0f, 1.0f, 1.0f, 0.0f);

	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);
	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	unsigned pipelines = 0;
	unsigned long long made = 0;
	unsigned long long refused = 0;

	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));		// the interface, sun's map set
	backend.Statistics(pipelines, made, refused);
	CHECK_EQ(pipelines, 1u);

	static const float PERSPECTIVE[16] = {
		1.0f, 0.0f, 0.0f, 0.0f,  0.0f, 1.0f, 0.0f, 0.0f,  0.0f, 0.0f, 1.0f, 1.0f,  0.0f, 0.0f, -0.1f, 0.0f };
	backend.Set_Transform(D3DTS_PROJECTION, PERSPECTIVE);
	backend.Draw_Indexed_Triangles(6, 0, 0);			// the world: a receiving program of its own
	backend.Statistics(pipelines, made, refused);	CHECK_EQ(pipelines, 2u);

	float identity[16];
	set_identity(identity);
	backend.Set_Transform(D3DTS_PROJECTION, identity);
	backend.Clear_Shadow_Parameters();
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));		// the interface with no sun's map at all
	backend.Statistics(pipelines, made, refused);
	CHECK_EQ(pipelines, 2u);

	indices->Release();
	vertices->Release();
	target_view->Release();
	target->Release();
	backend.Shutdown();
}

// The sorted smoke billboards carry a fire's glow in their normals, and the backend adds it to what
// the stages made.  The quad's normal is (0, 0, 1), so with the glow on the blue channel goes to full
// and the other two keep the vertex colour; the glow is its own pipeline and turning it off goes
// back to the first one without building a third.
TEST(dx11backend_the_smoke_glow_is_read_from_the_normal)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));

	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));

	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));
	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	backend.Set_Smoke_Glow(true);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

	device.Get_Context()->CopyResource(staging, target);
	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const unsigned char * centre = static_cast<const unsigned char *>(mapped.pData)
		+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
	CHECK_EQ(centre[0], 0xff);
	CHECK_EQ(centre[1], EXPECTED_GREEN);
	CHECK_EQ(centre[2], EXPECTED_RED);
	device.Get_Context()->Unmap(staging, 0);

	unsigned pipelines = 0;
	unsigned long long made = 0;
	unsigned long long refused = 0;
	backend.Statistics(pipelines, made, refused);
	CHECK_EQ(pipelines, 2u);

	backend.Set_Smoke_Glow(false);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	backend.Statistics(pipelines, made, refused);
	CHECK_EQ(pipelines, 2u);
	CHECK_EQ(made, 3ull);
	CHECK_EQ(refused, 0ull);

	indices->Release();
	vertices->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

static float half_to_float(unsigned short half)
{
	const int exponent = (half >> 10) & 0x1f;
	const float mantissa = static_cast<float>(half & 0x3ff) / 1024.0f;
	const float value = (exponent == 0) ? mantissa / 16384.0f
		: (1.0f + mantissa) * static_cast<float>(1 << exponent) / 32768.0f;
	return (half & 0x8000) ? -value : value;
}

// The Glow option's gain: an additive draw into the half float scene lands at its colour times the
// gain, past white where the colour times the gain is, and every other blend lands as it was.  The
// blue channel is the one that tells: 0.2 times four on a 0.25 clear is 1.05, which a factor
// clamped to one (as an eight bit target would clamp it) cannot reach.
TEST(dx11backend_an_additive_draw_takes_the_glow_gain_past_white)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));
	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));
	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));
	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);
	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
	backend.Set_Render_State(D3DRS_ALPHABLENDENABLE, TRUE);

	// Blue of the centre pixel after one draw over a 0.25 clear, at this gain, this blend and with
	// or without the draw's opt-in (ShaderClass::GLOW_ENABLE).
	struct Case { float Gain; bool Glow; DWORD Source; DWORD Destination; float Blue; };
	const Case cases[] = {
		{ 4.0f, true, D3DBLEND_ONE, D3DBLEND_ONE, 0.25f + 0.2f * 4.0f },
		{ 1.0f, true, D3DBLEND_ONE, D3DBLEND_ONE, 0.25f + 0.2f },
		{ 4.0f, true, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, 0.2f },
		{ 4.0f, false, D3DBLEND_ONE, D3DBLEND_ONE, 0.25f + 0.2f },
	};
	for (unsigned index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
		const float clear_colour[4] = { 0.25f, 0.25f, 0.25f, 1.0f };
		device.Get_Context()->ClearRenderTargetView(target_view, clear_colour);
		backend.Set_Glow_Draw(cases[index].Glow);
		backend.Set_Additive_Gain(cases[index].Gain);
		backend.Set_Render_State(D3DRS_SRCBLEND, cases[index].Source);
		backend.Set_Render_State(D3DRS_DESTBLEND, cases[index].Destination);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

		device.Get_Context()->CopyResource(staging, target);
		D3D11_MAPPED_SUBRESOURCE mapped;
		CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
		const unsigned short * centre = reinterpret_cast<const unsigned short *>(
			static_cast<const unsigned char *>(mapped.pData) + mapped.RowPitch * (TARGET_SIZE / 2))
			+ (TARGET_SIZE / 2) * 4;
		const float blue = half_to_float(centre[2]);
		if (blue < cases[index].Blue - 0.01f || blue > cases[index].Blue + 0.01f) {
			printf("  case %u: blue %.4f, wanted %.4f\n", index, blue, cases[index].Blue);
		}
		CHECK_NEAR(blue, cases[index].Blue, 0.01f);
		device.Get_Context()->Unmap(staging, 0);
	}

	indices->Release();
	vertices->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

// A unit's contrast on an orange team's paint in full light: brighter and deeper, never past white,
// and still orange.  Cut back one channel at a time it came out as gold, red and green both full.  A
// draw that blends, and the plain draw after it, keep the paint as it was.
TEST(dx11backend_a_units_contrast_keeps_an_orange_team_orange)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));
	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));
	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));
	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);
	BackendVertex orange[4];
	memcpy(orange, QUAD_VERTICES, sizeof(orange));
	for (unsigned index = 0; index < 4; ++index) {
		orange[index].Diffuse = 0xffffa019;
	}
	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(orange), D3DPOOL_MANAGED, 0, orange, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
	backend.Set_Render_State(D3DRS_SRCBLEND, D3DBLEND_ONE);
	backend.Set_Render_State(D3DRS_DESTBLEND, D3DBLEND_ZERO);

	const float no_numbers[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	const float plain_green = 160.0f / 255.0f;
	const float plain_blue = 25.0f / 255.0f;
	struct Case { unsigned Effect; DWORD Blend; float LeastGreen; float MostGreen; float Blue; };
	const Case cases[] = {
		{ DRAW_EFFECT_UNIT, FALSE, 0.45f, 0.60f, 0.0f },
		{ DRAW_EFFECT_UNIT, TRUE, plain_green - 0.01f, plain_green + 0.01f, plain_blue },
		{ DRAW_EFFECT_NONE, FALSE, plain_green - 0.01f, plain_green + 0.01f, plain_blue },
	};
	for (unsigned index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
		backend.Set_Draw_Effect(cases[index].Effect, no_numbers);
		backend.Set_Render_State(D3DRS_ALPHABLENDENABLE, cases[index].Blend);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

		device.Get_Context()->CopyResource(staging, target);
		D3D11_MAPPED_SUBRESOURCE mapped;
		CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
		const unsigned short * centre = reinterpret_cast<const unsigned short *>(
			static_cast<const unsigned char *>(mapped.pData) + mapped.RowPitch * (TARGET_SIZE / 2))
			+ (TARGET_SIZE / 2) * 4;
		const float green = half_to_float(centre[1]);
		CHECK_NEAR(half_to_float(centre[0]), 1.0f, 0.01f);
		CHECK(green >= cases[index].LeastGreen && green <= cases[index].MostGreen);
		CHECK_NEAR(half_to_float(centre[2]), cases[index].Blue, 0.01f);
		device.Get_Context()->Unmap(staging, 0);
	}

	indices->Release();
	vertices->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

// Snow lies on white paint that looks at the sky and on nothing that looks away from it, with the
// Hemispheric Ambient option off, whose up it borrows.  Soot is on both, a blended draw takes neither,
// and the plain draw after them has the paint as it was.  Both are greyer than the white they lie on.
TEST(dx11backend_snow_lies_on_what_looks_up_and_soot_on_all_of_it)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;
	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));
	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));
	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));
	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);
	backend.Set_Render_State(D3DRS_SRCBLEND, D3DBLEND_ONE);
	backend.Set_Render_State(D3DRS_DESTBLEND, D3DBLEND_ZERO);

	// A yard forty units to a side, so the noise has room to turn on it.
	const float HALF_YARD = 20.0f;
	BackendVertex yard[4];
	memcpy(yard, QUAD_VERTICES, sizeof(yard));
	for (BackendVertex & vertex : yard) {
		vertex.Diffuse = 0xffffffff;
		vertex.Position[0] *= HALF_YARD;
		vertex.Position[1] *= HALF_YARD;
	}
	float looks_up[16];
	set_identity(looks_up);
	looks_up[0] = looks_up[5] = 1.0f / HALF_YARD;
	float looks_down[16];
	memcpy(looks_down, looks_up, sizeof(looks_down));
	looks_down[5] = -looks_down[5];
	looks_down[10] = -1.0f;
	looks_down[14] = 1.0f;

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(yard), D3DPOOL_MANAGED, 0, yard, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	const float no_numbers[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	struct Case { unsigned Tag; const float * World; DWORD Blend; bool IsCovered; };
	const Case cases[] = {
		{ DRAW_PAINT_SNOW, looks_up, FALSE, true },
		{ DRAW_PAINT_SNOW, looks_down, FALSE, false },
		{ DRAW_EFFECT_UNIT | DRAW_PAINT_SNOW_BUILDING, looks_up, FALSE, true },
		{ DRAW_PAINT_SOOT_RUIN, looks_down, FALSE, true },
		{ DRAW_PAINT_SOOT_RUIN | DRAW_PAINT_SNOW_BUILDING, looks_up, TRUE, false },
		{ DRAW_EFFECT_NONE, looks_up, FALSE, false },
	};
	for (const Case & drawn : cases) {
		backend.Set_Draw_Effect(drawn.Tag, no_numbers);
		backend.Set_Transform(D3DTS_WORLD, drawn.World);
		backend.Set_Render_State(D3DRS_ALPHABLENDENABLE, drawn.Blend);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

		device.Get_Context()->CopyResource(staging, target);
		D3D11_MAPPED_SUBRESOURCE mapped;
		CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
		unsigned covered = 0;
		for (unsigned row = 0; row < TARGET_SIZE; ++row) {
			const unsigned char * texels = static_cast<const unsigned char *>(mapped.pData) + mapped.RowPitch * row;
			for (unsigned column = 0; column < TARGET_SIZE; ++column) {
				covered += texels[column * 4 + 2] < 245;
			}
		}
		device.Get_Context()->Unmap(staging, 0);
		CHECK(drawn.IsCovered ? covered > TARGET_SIZE * TARGET_SIZE / 10 : covered == 0);
	}

	indices->Release();
	vertices->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

// A night sheet's lit window goes past white, which is what the bloom takes; its dark wall, the sheet as
// paint in the sun's light, a blended draw and every sheet by day keep the colour they had.
TEST(dx11backend_a_lit_window_gives_light_and_a_painted_wall_does_not)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;
	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));
	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));
	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));
	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
	backend.Set_Render_State(D3DRS_SRCBLEND, D3DBLEND_ONE);
	backend.Set_Render_State(D3DRS_DESTBLEND, D3DBLEND_ZERO);
	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
	backend.Set_Additive_Gain(4.0f);

	// Texels in R8G8B8A8 order: 0xAABBGGRR.
	const unsigned WINDOW = 0xff66e6ff;
	const unsigned WALL = 0xff303030;
	const float NIGHT_GAIN = 2.0f;
	const float LIT_RED = 1.0f + NIGHT_GAIN;
	// SELECTARG1 is a pass without the sun; MODULATE has the vertex colour's 0x11 of red on it.
	const float SUNLIT_RED = 17.0f / 255.0f;
	struct Case { unsigned Texel; unsigned Kind; DWORD Operation; float Gain; DWORD Blend; float Red; };
	const Case cases[] = {
		{ WINDOW, SELF_LIT_NIGHT_SHEET, D3DTOP_SELECTARG1, NIGHT_GAIN, FALSE, LIT_RED },
		{ WALL, SELF_LIT_NIGHT_SHEET, D3DTOP_SELECTARG1, NIGHT_GAIN, FALSE, 48.0f / 255.0f },
		{ WINDOW, SELF_LIT_NIGHT_SHEET, D3DTOP_MODULATE, NIGHT_GAIN, FALSE, SUNLIT_RED },
		{ WINDOW, SELF_LIT_LAMP, D3DTOP_MODULATE, NIGHT_GAIN, FALSE, SUNLIT_RED + NIGHT_GAIN },
		{ WINDOW, SELF_LIT_NIGHT_SHEET, D3DTOP_SELECTARG1, NIGHT_GAIN, TRUE, 1.0f },
		{ WINDOW, SELF_LIT_NONE, D3DTOP_SELECTARG1, NIGHT_GAIN, FALSE, 1.0f },
		{ WINDOW, SELF_LIT_NIGHT_SHEET, D3DTOP_SELECTARG1, 0.0f, FALSE, 1.0f },
	};
	for (const Case & expected : cases) {
		D3D11_TEXTURE2D_DESC texture_description = target_description;
		texture_description.Width = 1;
		texture_description.Height = 1;
		texture_description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		texture_description.Usage = D3D11_USAGE_IMMUTABLE;
		texture_description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		D3D11_SUBRESOURCE_DATA texel = { &expected.Texel, sizeof(expected.Texel), 0 };
		ID3D11Texture2D * texture = NULL;
		CHECK(SUCCEEDED(d3d->CreateTexture2D(&texture_description, &texel, &texture)));
		ID3D11ShaderResourceView * texture_view = NULL;
		CHECK(SUCCEEDED(d3d->CreateShaderResourceView(texture, NULL, &texture_view)));

		backend.Set_Texture(0, texture_view);
		backend.Set_Texture_Stage_State(0, D3DTSS_COLOROP, expected.Operation);
		backend.Set_Self_Lit(expected.Kind);
		backend.Set_Self_Lit_Gain(expected.Gain);
		backend.Set_Render_State(D3DRS_ALPHABLENDENABLE, expected.Blend);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

		device.Get_Context()->CopyResource(staging, target);
		D3D11_MAPPED_SUBRESOURCE mapped;
		CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
		const unsigned short * centre = reinterpret_cast<const unsigned short *>(
			static_cast<const unsigned char *>(mapped.pData) + mapped.RowPitch * (TARGET_SIZE / 2))
			+ (TARGET_SIZE / 2) * 4;
		CHECK_NEAR(half_to_float(centre[0]), expected.Red, 0.01f);
		device.Get_Context()->Unmap(staging, 0);
		backend.Set_Texture(0, NULL);
		texture_view->Release();
		texture->Release();
	}

	indices->Release();
	vertices->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

static const char * const CACHE_FILE_NAME = "dx11backend_test_shaders.cache";
static const long LAST_RECORD_CUT_BYTES = 4;

// A pipeline compiled in one run is not compiled again in the next: the backend writes what it
// compiled when it shuts down, and a second one reading the file holds both halves of the program
// before it has drawn anything.  A file cut short while it was written gives up its last record and
// keeps the rest, which is what a crash during the write leaves behind.
TEST(dx11backend_compiled_programs_are_kept_in_the_cache_file)
{
	char path[MAX_PATH];
	const DWORD directory_length = GetTempPathA(MAX_PATH, path);
	CHECK(directory_length > 0 && directory_length + strlen(CACHE_FILE_NAME) < MAX_PATH);
	strcat(path, CACHE_FILE_NAME);
	DeleteFileA(path);

	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());

	DX11BackendClass writer;
	CHECK(writer.Initialise(&device));
	writer.Set_Shader_Cache_Path(path);
	CHECK_EQ(writer.Compiled_Program_Count(), 0u);

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(device.Get_Device(), sizeof(QUAD_VERTICES),
		D3DPOOL_MANAGED, 0, QUAD_VERTICES, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(device.Get_Device(), sizeof(QUAD_INDICES),
		D3DPOOL_MANAGED, 0, QUAD_INDICES, &indices));

	writer.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(writer);
	writer.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	writer.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
	CHECK(writer.Draw_Indexed_Triangles(6, 0, 0));
	CHECK_EQ(writer.Compiled_Program_Count(), 2u);

	indices->Release();
	vertices->Release();
	writer.Shutdown();

	DX11BackendClass reader;
	CHECK(reader.Initialise(&device));
	reader.Set_Shader_Cache_Path(path);
	CHECK_EQ(reader.Compiled_Program_Count(), 2u);
	reader.Shutdown();

	std::vector<unsigned char> bytes;
	FILE * file = fopen(path, "rb");
	CHECK(file != NULL);
	if (file != NULL) {
		fseek(file, 0, SEEK_END);
		bytes.resize(static_cast<size_t>(ftell(file)));
		fseek(file, 0, SEEK_SET);
		CHECK(fread(&bytes[0], bytes.size(), 1, file) == 1);
		fclose(file);
	}
	CHECK(bytes.size() > static_cast<size_t>(LAST_RECORD_CUT_BYTES));

	file = fopen(path, "wb");
	CHECK(file != NULL);
	if (file != NULL) {
		fwrite(&bytes[0], bytes.size() - LAST_RECORD_CUT_BYTES, 1, file);
		fclose(file);
	}

	DX11BackendClass cut_short;
	CHECK(cut_short.Initialise(&device));
	cut_short.Set_Shader_Cache_Path(path);
	CHECK_EQ(cut_short.Compiled_Program_Count(), 1u);
	cut_short.Shutdown();

	DeleteFileA(path);
}

// The alpha test, which on D3D11 is a clip inside the generated pixel shader rather than anything
// the pipeline does.  The vertices carry an alpha of 0xff, so a reference above it cuts the whole
// quad away and the target keeps the colour it was cleared to.  Get the comparison backwards and
// this passes at every reference, which is why the test is run at both ends.
TEST(dx11backend_the_alpha_test_cuts_the_pixels_the_comparison_rejects)
{
	DX11DeviceClass device;
	device.Request_Debug_Layer();
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));

	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));

	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));

	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	// The vertices carry an opaque alpha, so half is a reference it is above.  The two comparisons
	// below therefore disagree about every pixel in the quad, which is what makes this a pair
	// rather than one measurement: a clip written the wrong way round passes one of them.
	backend.Set_Render_State(D3DRS_ALPHATESTENABLE, TRUE);
	backend.Set_Render_State(D3DRS_ALPHAREF, 0x80);

	backend.Set_Render_State(D3DRS_ALPHAFUNC, D3DCMP_LESS);

	const float clear_colour[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
	device.Get_Context()->ClearRenderTargetView(target_view, clear_colour);
	device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

	device.Get_Context()->CopyResource(staging, target);
	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const unsigned char * cut = static_cast<const unsigned char *>(mapped.pData)
		+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
	CHECK_EQ(cut[1], 0xff);
	CHECK_EQ(cut[0], 0x00);
	device.Get_Context()->Unmap(staging, 0);

	// The same reference, the opposite comparison: now every pixel passes.
	device.Get_Context()->ClearRenderTargetView(target_view, clear_colour);
	backend.Set_Render_State(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

	device.Get_Context()->CopyResource(staging, target);
	CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const unsigned char * kept = static_cast<const unsigned char *>(mapped.pData)
		+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
	CHECK_EQ(kept[0], EXPECTED_BLUE);
	CHECK_EQ(kept[2], EXPECTED_RED);
	device.Get_Context()->Unmap(staging, 0);

	// Only the world moves now, the quad off the target to the right.  Nothing a pipeline is built
	// from changed, so this is the draw that skips the descriptions and the constants both unless
	// Set_Transform says otherwise, and skipped wrongly it paints the quad where it was.
	float moved[16];
	set_identity(moved);
	moved[12] = 4.0f;
	device.Get_Context()->ClearRenderTargetView(target_view, clear_colour);
	backend.Set_Transform(D3DTS_WORLD, moved);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

	device.Get_Context()->CopyResource(staging, target);
	CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const unsigned char * gone = static_cast<const unsigned char *>(mapped.pData)
		+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
	CHECK_EQ(gone[1], 0xff);
	CHECK_EQ(gone[0], 0x00);
	device.Get_Context()->Unmap(staging, 0);

	// The comparison is part of the program and the reference is not, so two comparisons are two
	// pipelines and the reference could have changed between them for free.
	unsigned pipelines = 0;
	unsigned long long made = 0;
	unsigned long long refused = 0;
	backend.Statistics(pipelines, made, refused);
	CHECK_EQ(pipelines, 2u);
	CHECK_EQ(made, 3ull);

	indices->Release();
	vertices->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

// Heat haze samples the scene while the scene is still being drawn into that texture.  The target is
// cleared white and the quad multiplies what it samples by the vertex colour, so reading the scene
// gives the vertex colour, the sample Direct3D 11 unbinds gives black, and a refused draw leaves white.
TEST(dx11backend_a_draw_that_samples_its_own_target_reads_what_was_drawn)
{
	DX11DeviceClass device;
	device.Request_Debug_Layer();
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));

	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));

	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));

	ID3D11ShaderResourceView * target_texture = NULL;
	CHECK(SUCCEEDED(d3d->CreateShaderResourceView(target, NULL, &target_texture)));

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));

	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	const float clear_colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	device.Get_Context()->ClearRenderTargetView(target_view, clear_colour);

	backend.Set_Render_Target(target_view);
	configure_unlit_pass_through(backend);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
	backend.Set_Texture(0, target_texture);
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

	device.Get_Context()->CopyResource(staging, target);
	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const unsigned char * centre = static_cast<const unsigned char *>(mapped.pData)
		+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
	if (centre[0] != EXPECTED_BLUE) {
		printf("  centre pixel bgra %02x %02x %02x %02x\n",
			centre[0], centre[1], centre[2], centre[3]);
	}
	CHECK_EQ(centre[0], EXPECTED_BLUE);
	CHECK_EQ(centre[1], EXPECTED_GREEN);
	CHECK_EQ(centre[2], EXPECTED_RED);
	device.Get_Context()->Unmap(staging, 0);

	indices->Release();
	vertices->Release();
	target_texture->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

// A flipbook card fades from the frame its first coordinate set shows into the one its second set's v
// names (FIRE_LOOK_FLIPBOOK_STEP).  Two frames a side, each one flat colour, so the colour drawn says
// which two were read and how far the card had turned: a step across, one that goes back and down as
// a row's last frame does, and a plain card, which has to leave the packed number alone.
TEST(dx11backend_a_flipbook_card_fades_into_the_frame_it_names)
{
	DX11DeviceClass device;
	device.Request_Debug_Layer();
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;
	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));
	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));

	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));

	static const unsigned FRAMES_A_SIDE_LOG2 = 1;
	static const unsigned FRAMES_A_SIDE = 1u << FRAMES_A_SIDE_LOG2;
	static const unsigned RED = 0xffc80000;
	static const unsigned GREEN = 0xff00c800;
	static const unsigned BLUE = 0xff0000c8;
	static const unsigned BLACK = 0xff000000;
	const unsigned frames[FRAMES_A_SIDE * FRAMES_A_SIDE] = { RED, GREEN, BLUE, BLACK };
	D3D11_TEXTURE2D_DESC texture_description = target_description;
	texture_description.Width = FRAMES_A_SIDE;
	texture_description.Height = FRAMES_A_SIDE;
	texture_description.Usage = D3D11_USAGE_IMMUTABLE;
	texture_description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	D3D11_SUBRESOURCE_DATA texture_data = { frames, FRAMES_A_SIDE * sizeof(unsigned), 0 };
	ID3D11Texture2D * texture = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&texture_description, &texture_data, &texture)));
	ID3D11ShaderResourceView * texture_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateShaderResourceView(texture, NULL, &texture_view)));

	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	backend.Set_Render_State(D3DRS_ALPHABLENDENABLE, TRUE);
	backend.Set_Render_State(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	backend.Set_Render_State(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	backend.Set_Texture(0, texture_view);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	struct Turn
	{
		RenderParticles::CardLook look;
		float u;
		int across;
		int down;
		float turned;
		int expected_blue;
		int expected_green;
		int expected_red;
		bool added = false;
	};
	static const float FIRST_COLUMN = 0.25f;
	static const float SECOND_COLUMN = 0.75f;
	static const float FIRST_ROW = 0.25f;
	static const Turn TURNS[] = {
		{ RenderParticles::CARD_FLIPBOOK, FIRST_COLUMN, 1, 0, 0.0f, 0, 0, 200 },
		{ RenderParticles::CARD_FLIPBOOK, FIRST_COLUMN, 1, 0, 0.25f, 0, 50, 150 },
		{ RenderParticles::CARD_FLIPBOOK, FIRST_COLUMN, 1, 0, 1.0f, 0, 200, 0 },
		{ RenderParticles::CARD_FLIPBOOK, SECOND_COLUMN, -1, 1, 0.5f, 100, 100, 0 },
		{ RenderParticles::CARD_PLAIN, FIRST_COLUMN, 1, 0, 0.5f, 0, 0, 200 },
		// An additive flame hides 0.45 of its own brightness of the white behind it with the glow off
		// (FIRE_LOOK_COVER); a plain additive card only adds.
		{ RenderParticles::CARD_FLIPBOOK, FIRST_COLUMN, 1, 0, 0.0f, 165, 165, 255, true },
		{ RenderParticles::CARD_PLAIN, FIRST_COLUMN, 1, 0, 0.0f, 255, 255, 255, true }
	};
	static const int ROUNDING = 2;
	for (const Turn & turn : TURNS) {
		// flipbookTurn's packing (W3DParticleSys.cpp).
		const float packed = (float)(((turn.down + 16) << 8) | ((turn.across + 16) << 3) | (int)FRAMES_A_SIDE_LOG2)
			+ 0.01f + 0.98f * turn.turned;
		BackendVertex quad[4];
		memcpy(quad, QUAD_VERTICES, sizeof(quad));
		for (BackendVertex & corner : quad) {
			corner.TexCoord0[0] = turn.u;
			corner.TexCoord0[1] = FIRST_ROW;
			corner.TexCoord1[1] = packed;
		}
		ID3D11Buffer * vertices = NULL;
		CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(quad), D3DPOOL_MANAGED, 0, quad, &vertices));

		const float clear_colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		device.Get_Context()->ClearRenderTargetView(target_view, clear_colour);
		device.Get_Context()->OMSetRenderTargets(1, &target_view, NULL);
		backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
		backend.Set_Card_Look(turn.look);
		backend.Set_Render_State(D3DRS_SRCBLEND, turn.added ? D3DBLEND_ONE : D3DBLEND_SRCALPHA);
		backend.Set_Render_State(D3DRS_DESTBLEND, turn.added ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

		device.Get_Context()->CopyResource(staging, target);
		D3D11_MAPPED_SUBRESOURCE mapped;
		CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
		const unsigned char * centre = static_cast<const unsigned char *>(mapped.pData)
			+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
		printf("  step %d,%d turned %.2f: bgr %d %d %d\n", turn.across, turn.down, turn.turned,
			centre[0], centre[1], centre[2]);
		CHECK(abs((int)centre[0] - turn.expected_blue) <= ROUNDING);
		CHECK(abs((int)centre[1] - turn.expected_green) <= ROUNDING);
		CHECK(abs((int)centre[2] - turn.expected_red) <= ROUNDING);
		device.Get_Context()->Unmap(staging, 0);
		vertices->Release();
	}

	indices->Release();
	texture_view->Release();
	texture->Release();
	target_view->Release();
	staging->Release();
	target->Release();
	backend.Shutdown();
}

// W3DShaderManager's render texture stands in for the scene: Direct3D 11 never draws into it, so a
// draw sampling it (the heat haze) has to read the scene, where the frame really is.  Without the
// stand-in it reads the texture's own black and the centre comes back 00 00 00.
TEST(dx11backend_a_draw_sampling_the_scene_stand_in_reads_the_scene)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC description;
	memset(&description, 0, sizeof(description));
	description.Width = TARGET_SIZE;
	description.Height = TARGET_SIZE;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

	ID3D11Texture2D * scene = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&description, NULL, &scene)));
	ID3D11Texture2D * stand_in = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&description, NULL, &stand_in)));
	D3D11_TEXTURE2D_DESC staging_description = description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));

	ID3D11RenderTargetView * scene_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(scene, NULL, &scene_view)));
	ID3D11RenderTargetView * stand_in_target = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(stand_in, NULL, &stand_in_target)));
	ID3D11ShaderResourceView * stand_in_texture = NULL;
	CHECK(SUCCEEDED(d3d->CreateShaderResourceView(stand_in, NULL, &stand_in_texture)));

	const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	device.Get_Context()->ClearRenderTargetView(scene_view, white);
	device.Get_Context()->ClearRenderTargetView(stand_in_target, black);

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	device.Set_Scene_View(scene_view);
	backend.Set_Scene_Stand_In(stand_in_texture);
	backend.Set_Render_Target(NULL);
	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);	// an offscreen device has no size of its own
	configure_unlit_pass_through(backend);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	backend.Set_Texture_Stage_State(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
	backend.Set_Texture(0, stand_in_texture);
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));

	device.Get_Context()->CopyResource(staging, scene);
	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const unsigned char * centre = static_cast<const unsigned char *>(mapped.pData)
		+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
	if (centre[0] != EXPECTED_BLUE) {
		printf("  centre pixel bgra %02x %02x %02x %02x\n",
			centre[0], centre[1], centre[2], centre[3]);
	}
	CHECK_EQ(centre[0], EXPECTED_BLUE);
	CHECK_EQ(centre[1], EXPECTED_GREEN);
	CHECK_EQ(centre[2], EXPECTED_RED);
	device.Get_Context()->Unmap(staging, 0);

	device.Set_Scene_View(NULL);
	indices->Release();
	vertices->Release();
	stand_in_texture->Release();
	stand_in_target->Release();
	scene_view->Release();
	staging->Release();
	stand_in->Release();
	scene->Release();
	backend.Shutdown();
}

// A draw with no stream bound is refused rather than attempted.  D3D9 would have drawn nothing and
// said nothing; a count that goes up is the difference between a missing pass and a silent one.
TEST(dx11backend_a_draw_with_nothing_bound_is_counted_as_refused)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	configure_unlit_pass_through(backend);

	CHECK(!backend.Draw_Indexed_Triangles(6, 0, 0));

	unsigned pipelines = 0;
	unsigned long long made = 0;
	unsigned long long refused = 0;
	backend.Statistics(pipelines, made, refused);
	CHECK_EQ(made, 0ull);
	CHECK_EQ(refused, 1ull);

	backend.Shutdown();
}

// The smoke's map holds three sums under each caster: its optical depth, that times its depth in the
// sun's clip space, and that times the depth squared plus its own spread squared.  The receivers
// rebuild the cloud along the ray out of exactly those, so a sum in the wrong channel, a depth
// through the wrong column of the sun's matrix or a disc off its centre is a shadow somewhere else.
//
// The sun here sees a hundred world units either side of the middle and puts depth z at
// z / 1000 + 0.5.  One caster at height 100, radius 50, optical depth 2 lands in the middle texel
// with depth 0.6 and a spread of half its radius, 0.025.  One outside the box draws nothing.
TEST(dx11backend_the_smoke_map_holds_each_casters_three_sums)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	float identity[16];
	set_identity(identity);
	float sun[16];
	set_identity(sun);
	sun[0] = 0.01f;
	sun[5] = 0.01f;
	sun[10] = 0.001f;
	sun[14] = 0.5f;
	backend.Set_Transform(D3DTS_VIEW, identity);
	backend.Set_Transform(D3DTS_PROJECTION, sun);
	CHECK(backend.Begin_Shadow_Map(64));
	backend.End_Shadow_Map();

	const float outside[5] = { 500.0f, 0.0f, 100.0f, 50.0f, 2.0f };
	CHECK(backend.Fill_Smoke_Map(outside, 1, 0.5f));
	CHECK(backend.Smoke_Map() == NULL);

	const float caster[5] = { 0.0f, 0.0f, 100.0f, 50.0f, 2.0f };
	CHECK(backend.Fill_Smoke_Map(caster, 1, 0.5f));
	ID3D11ShaderResourceView * map = backend.Smoke_Map();
	CHECK(map != NULL);
	if (map == NULL) {
		backend.Shutdown();
		return;
	}

	ID3D11Resource * resource = NULL;
	map->GetResource(&resource);
	ID3D11Texture2D * texture = static_cast<ID3D11Texture2D *>(resource);
	D3D11_TEXTURE2D_DESC description;
	texture->GetDesc(&description);
	description.Usage = D3D11_USAGE_STAGING;
	description.BindFlags = 0;
	description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&description, NULL, &staging)));
	device.Get_Context()->CopyResource(staging, texture);

	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const float * middle = reinterpret_cast<const float *>(static_cast<const unsigned char *>(mapped.pData)
		+ mapped.RowPitch * (description.Height / 2)) + (description.Width / 2) * 4;
	const float * corner = static_cast<const float *>(mapped.pData);
	printf("  middle texel %.5f %.5f %.5f %.5f\n", middle[0], middle[1], middle[2], middle[3]);
	CHECK_NEAR(middle[0], 2.0f, 0.05f);
	CHECK_NEAR(middle[1] / middle[0], 0.6f, 0.0001f);
	CHECK_NEAR(middle[2] / middle[0], 0.6f * 0.6f + 0.025f * 0.025f, 0.0001f);
	// the front, nearest the sun: the one caster's depth, and the far plane where nothing stands
	CHECK_NEAR(middle[3], 0.6f, 0.0001f);
	CHECK_EQ(corner[0], 0.0f);
	CHECK_EQ(corner[3], 1.0f);
	device.Get_Context()->Unmap(staging, 0);

	// Nothing handed over is a frame without smoke: the receivers stop reading the map.
	CHECK(backend.Fill_Smoke_Map(NULL, 0, 0.5f));
	CHECK(backend.Smoke_Map() == NULL);

	staging->Release();
	resource->Release();
	backend.Shutdown();
}

// The game's fork with no thread but this one, the last item first: no item may lean on another.
static void run_backward(int count, int, void (*work)(int index, void * context), void * context)
{
	for (int index = count - 1; index >= 0; --index) {
		work(index, context);
	}
}

// The sun's depth map read back as its 24-bit depths, one a texel.
static void read_shadow_depths(DX11DeviceClass & device, DX11BackendClass & backend,
	std::vector<unsigned> & depths)
{
	ID3D11Resource * resource = NULL;
	backend.Shadow_Map()->GetResource(&resource);
	ID3D11Texture2D * texture = static_cast<ID3D11Texture2D *>(resource);
	D3D11_TEXTURE2D_DESC description;
	texture->GetDesc(&description);
	description.Usage = D3D11_USAGE_STAGING;
	description.BindFlags = 0;
	description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(device.Get_Device()->CreateTexture2D(&description, NULL, &staging)));
	device.Get_Context()->CopyResource(staging, texture);
	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	depths.resize(description.Width * description.Height);
	for (unsigned y = 0; y < description.Height; ++y) {
		const unsigned * row = reinterpret_cast<const unsigned *>(
			static_cast<const unsigned char *>(mapped.pData) + mapped.RowPitch * y);
		for (unsigned x = 0; x < description.Width; ++x) {
			depths[y * description.Width + x] = row[x] & 0x00ffffff;
		}
	}
	device.Get_Context()->Unmap(staging, 0);
	staging->Release();
	resource->Release();
}

// The instanced depth-only casters (Draw_Shadow_Casters) have to leave the sun's map holding the
// depth the generated programs leave in it for the same mesh drawn once a copy, to the bit: a
// mesh drawn twice, turned and moved, and tilted in depth so every texel's value is its own.
TEST(dx11backend_instanced_shadow_casters_write_the_depth_the_old_draws_write)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	configure_unlit_pass_through(backend);

	// The sun's box: x and y across four units, depth over ten.
	float sun[16];
	set_identity(sun);
	sun[0] = 0.5f;
	sun[5] = 0.5f;
	sun[10] = 0.1f;
	backend.Set_Transform(D3DTS_PROJECTION, sun);

	// Two copies of the mesh, turned by different angles and moved, in Direct3D 9's layout.
	float worlds[2][16];
	const float angles[2] = { 0.5236f, -1.1f };
	const float moves[2][3] = { { 0.3f, -0.2f, 2.75f }, { -0.45f, 0.35f, 3.1f } };
	for (unsigned copy = 0; copy < 2; ++copy) {
		set_identity(worlds[copy]);
		worlds[copy][0] = cosf(angles[copy]);
		worlds[copy][1] = sinf(angles[copy]);
		worlds[copy][4] = -sinf(angles[copy]);
		worlds[copy][5] = cosf(angles[copy]);
		worlds[copy][12] = moves[copy][0];
		worlds[copy][13] = moves[copy][1];
		worlds[copy][14] = moves[copy][2];
	}

	// The quad, tilted from front to back.
	BackendVertex vertices_data[4];
	memcpy(vertices_data, QUAD_VERTICES, sizeof(vertices_data));
	const float depths_at[4] = { 0.37f, 1.91f, 4.13f, 2.59f };
	for (unsigned index = 0; index < 4; ++index) {
		vertices_data[index].Position[0] *= 1.3f;
		vertices_data[index].Position[1] *= 0.9f;
		vertices_data[index].Position[2] = depths_at[index];
	}
	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(vertices_data), D3DPOOL_MANAGED, 0,
		vertices_data, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	// What renderShadowMap sets for the pass, and an opaque mesh's shader: both faces, so the
	// cull cannot hide a difference.
	backend.Set_Render_State(D3DRS_COLORWRITEENABLE, 0);
	backend.Set_Render_State(D3DRS_ZENABLE, D3DZB_TRUE);
	backend.Set_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	backend.Set_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	backend.Set_Render_State(D3DRS_CULLMODE, D3DCULL_NONE);

	CHECK(backend.Begin_Shadow_Map(64));
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
	for (unsigned copy = 0; copy < 2; ++copy) {
		backend.Set_Transform(D3DTS_WORLD, worlds[copy]);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	}
	backend.End_Shadow_Map();
	std::vector<unsigned> old_depths;
	read_shadow_depths(device, backend, old_depths);

	// The pass before the instanced one has to have drawn something, or the comparison proves
	// nothing: some texels near, some still at the far plane.
	unsigned covered = 0;
	for (size_t texel = 0; texel < old_depths.size(); ++texel) {
		if (old_depths[texel] != 0x00ffffff) {
			++covered;
		}
	}
	printf("  %u of %u texels covered\n", covered, (unsigned)old_depths.size());
	CHECK(covered > 0);
	CHECK(covered < old_depths.size());

	// The instanced draw, with the cull and depth test left somewhere else first: the run's own
	// have to be the ones it draws with.
	backend.Set_Render_State(D3DRS_CULLMODE, D3DCULL_CW);
	backend.Set_Render_State(D3DRS_ZFUNC, D3DCMP_ALWAYS);
	CHECK(backend.Begin_Shadow_Map(64));
	DX11BackendClass::ShadowCasterRun run;
	run.Kind = DX11BackendClass::SHADOW_CASTER_RIGID;
	run.Vertices = vertices;
	run.Stride = sizeof(BackendVertex);
	run.TextureOffset = 0;
	run.Indices = indices;
	run.StartIndex = 0;
	run.IndexCount = 6;
	run.BaseVertex = 0;
	run.Strip = false;
	run.CullMode = D3DCULL_NONE;
	run.DepthFunction = D3DCMP_LESSEQUAL;
	run.FirstInstance = 0;
	run.InstanceCount = 2;
	// The same worlds as the rows of a Matrix3D, which is what the mesh renderer hands over.
	float rows[2][12];
	for (unsigned copy = 0; copy < 2; ++copy) {
		for (unsigned row = 0; row < 3; ++row) {
			for (unsigned column = 0; column < 4; ++column) {
				rows[copy][row * 4 + column] = worlds[copy][column * 4 + row];
			}
		}
	}
	const float * const instance_rows[2] = { rows[0], rows[1] };
	const unsigned first_bones[2] = { 0, 0 };
	CHECK(backend.Upload_Shadow_Casters(instance_rows, first_bones, 2, NULL, 0, run_backward));
	CHECK(backend.Draw_Shadow_Casters(&run, 1));
	backend.End_Shadow_Map();
	std::vector<unsigned> lean_depths;
	read_shadow_depths(device, backend, lean_depths);

	CHECK_EQ(lean_depths.size(), old_depths.size());
	unsigned differing = 0;
	for (size_t texel = 0; texel < old_depths.size() && texel < lean_depths.size(); ++texel) {
		if (old_depths[texel] != lean_depths[texel]) {
			++differing;
		}
	}
	if (differing != 0) {
		printf("  %u texels differ\n", differing);
	}
	CHECK_EQ(differing, 0u);

	indices->Release();
	vertices->Release();
	backend.Shutdown();
}

// The scene's instanced meshes (Set_Instances) have to land as the same mesh drawn once a world does,
// colour and depth to the bit: a later pass of the same mesh tests depth for equality.  Two lit copies,
// turned, moved and tilted in depth under a view that moves them, so the world view, its normal
// transform and the projection all reach the picture.
TEST(dx11backend_instanced_scene_meshes_draw_what_one_draw_a_world_draws)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();
	ID3D11DeviceContext * context = device.Get_Context();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	D3D11_TEXTURE2D_DESC colour_description;
	memset(&colour_description, 0, sizeof(colour_description));
	colour_description.Width = TARGET_SIZE;
	colour_description.Height = TARGET_SIZE;
	colour_description.MipLevels = 1;
	colour_description.ArraySize = 1;
	colour_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	colour_description.SampleDesc.Count = 1;
	colour_description.Usage = D3D11_USAGE_DEFAULT;
	colour_description.BindFlags = D3D11_BIND_RENDER_TARGET;
	D3D11_TEXTURE2D_DESC depth_description = colour_description;
	depth_description.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	depth_description.BindFlags = D3D11_BIND_DEPTH_STENCIL;

	ID3D11Texture2D * colour = NULL;
	ID3D11Texture2D * depth = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&colour_description, NULL, &colour)));
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&depth_description, NULL, &depth)));
	ID3D11RenderTargetView * colour_view = NULL;
	ID3D11DepthStencilView * depth_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(colour, NULL, &colour_view)));
	CHECK(SUCCEEDED(d3d->CreateDepthStencilView(depth, NULL, &depth_view)));

	D3D11_TEXTURE2D_DESC colour_staging_description = colour_description;
	colour_staging_description.Usage = D3D11_USAGE_STAGING;
	colour_staging_description.BindFlags = 0;
	colour_staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	D3D11_TEXTURE2D_DESC depth_staging_description = depth_description;
	depth_staging_description.Usage = D3D11_USAGE_STAGING;
	depth_staging_description.BindFlags = 0;
	depth_staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D * colour_staging = NULL;
	ID3D11Texture2D * depth_staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&colour_staging_description, NULL, &colour_staging)));
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&depth_staging_description, NULL, &depth_staging)));

	backend.Set_Viewport(0, 0, TARGET_SIZE, TARGET_SIZE);
	configure_unlit_pass_through(backend);
	backend.Set_Render_State(D3DRS_ZENABLE, D3DZB_TRUE);
	backend.Set_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	backend.Set_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);

	// Lit by a light at a slant, so a wrong normal transform is a wrong colour.
	backend.Set_Render_State(D3DRS_LIGHTING, TRUE);
	backend.Set_Render_State(D3DRS_SPECULARENABLE, FALSE);
	backend.Set_Render_State(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_MATERIAL);
	backend.Set_Render_State(D3DRS_AMBIENT, 0xff202020);
	const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	const float black[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	backend.Set_Material(white, white, black, black, 1.0f);
	const float light_diffuse[4] = { 0.25f, 0.5f, 0.75f, 1.0f };
	const float direction[4] = { 0.4f, -0.3f, 0.866f, 0.0f };
	const float attenuation[4] = { 1.0f, 0.0f, 0.0f, 100000.0f };
	backend.Set_Light(0, D3DLIGHT_DIRECTIONAL, black, direction, light_diffuse, black,
		attenuation, black, black);

	float view[16];
	set_identity(view);
	view[12] = 0.05f;
	view[13] = -0.1f;
	view[14] = 0.5f;
	backend.Set_Transform(D3DTS_VIEW, view);
	float projection[16];
	set_identity(projection);
	projection[0] = 0.5f;
	projection[5] = 0.5f;
	projection[10] = 0.1f;
	backend.Set_Transform(D3DTS_PROJECTION, projection);

	float worlds[2][16];
	const float angles[2] = { 0.5236f, -1.1f };
	const float moves[2][3] = { { 0.3f, -0.2f, 2.75f }, { -0.45f, 0.35f, 3.1f } };
	for (unsigned copy = 0; copy < 2; ++copy) {
		set_identity(worlds[copy]);
		worlds[copy][0] = cosf(angles[copy]);
		worlds[copy][1] = sinf(angles[copy]);
		worlds[copy][4] = -sinf(angles[copy]);
		worlds[copy][5] = cosf(angles[copy]);
		worlds[copy][12] = moves[copy][0];
		worlds[copy][13] = moves[copy][1];
		worlds[copy][14] = moves[copy][2];
	}

	BackendVertex vertices_data[4];
	memcpy(vertices_data, QUAD_VERTICES, sizeof(vertices_data));
	const float depths_at[4] = { 0.37f, 1.91f, 4.13f, 2.59f };
	for (unsigned index = 0; index < 4; ++index) {
		vertices_data[index].Position[0] *= 1.3f;
		vertices_data[index].Position[1] *= 0.9f;
		vertices_data[index].Position[2] = depths_at[index];
	}
	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(vertices_data), D3DPOOL_MANAGED, 0,
		vertices_data, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	const float clear_colour[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
	std::vector<unsigned> pictures[2];
	for (unsigned pass = 0; pass < 2; ++pass) {
		context->ClearRenderTargetView(colour_view, clear_colour);
		context->ClearDepthStencilView(depth_view, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
		context->OMSetRenderTargets(1, &colour_view, depth_view);
		if (pass == 0) {
			for (unsigned copy = 0; copy < 2; ++copy) {
				backend.Set_Transform(D3DTS_WORLD, worlds[copy]);
				CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
			}
		} else {
			// The rows of a Matrix3D, what the mesh renderer hands over.
			float rows[2][12];
			for (unsigned copy = 0; copy < 2; ++copy) {
				for (unsigned row = 0; row < 3; ++row) {
					for (unsigned column = 0; column < 4; ++column) {
						rows[copy][row * 4 + column] = worlds[copy][column * 4 + row];
					}
				}
			}
			const float * const instance_rows[2] = { rows[0], rows[1] };
			CHECK(backend.Instancing_Ready());
			CHECK(backend.Set_Instances(instance_rows, 2));
			CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
			CHECK(backend.Instanced_Draw_Made());
			CHECK(backend.Set_Instances(NULL, 0));
		}
		context->CopyResource(colour_staging, colour);
		context->CopyResource(depth_staging, depth);
		D3D11_MAPPED_SUBRESOURCE colour_mapped;
		D3D11_MAPPED_SUBRESOURCE depth_mapped;
		CHECK(SUCCEEDED(context->Map(colour_staging, 0, D3D11_MAP_READ, 0, &colour_mapped)));
		CHECK(SUCCEEDED(context->Map(depth_staging, 0, D3D11_MAP_READ, 0, &depth_mapped)));
		for (unsigned y = 0; y < TARGET_SIZE; ++y) {
			const unsigned * colour_row = reinterpret_cast<const unsigned *>(
				static_cast<const unsigned char *>(colour_mapped.pData) + colour_mapped.RowPitch * y);
			const unsigned * depth_row = reinterpret_cast<const unsigned *>(
				static_cast<const unsigned char *>(depth_mapped.pData) + depth_mapped.RowPitch * y);
			for (unsigned x = 0; x < TARGET_SIZE; ++x) {
				pictures[pass].push_back(colour_row[x]);
				pictures[pass].push_back(depth_row[x] & 0x00ffffff);
			}
		}
		context->Unmap(depth_staging, 0);
		context->Unmap(colour_staging, 0);
	}

	// The plain pass has to have drawn something and left something, or the comparison proves nothing.
	unsigned covered = 0;
	for (size_t texel = 1; texel < pictures[0].size(); texel += 2) {
		if (pictures[0][texel] != 0x00ffffff) {
			++covered;
		}
	}
	printf("  %u of %u pixels covered\n", covered, TARGET_SIZE * TARGET_SIZE);
	CHECK(covered > 0);
	CHECK(covered < TARGET_SIZE * TARGET_SIZE);
	unsigned differing = 0;
	for (size_t value = 0; value < pictures[0].size() && value < pictures[1].size(); ++value) {
		if (pictures[0][value] != pictures[1][value]) {
			++differing;
		}
	}
	if (differing != 0) {
		printf("  %u colour or depth values differ\n", differing);
	}
	CHECK_EQ(pictures[1].size(), pictures[0].size());
	CHECK_EQ(differing, 0u);

	unsigned long long instanced_draws = 0;
	unsigned long long instances = 0;
	backend.Instancing_Statistics(instanced_draws, instances);
	CHECK_EQ(instanced_draws, 1ull);
	CHECK_EQ(instances, 2ull);

	indices->Release();
	vertices->Release();
	depth_staging->Release();
	colour_staging->Release();
	depth_view->Release();
	colour_view->Release();
	depth->Release();
	colour->Release();
	backend.Shutdown();
}

// A skin skinned in the depth pass's vertex program has to leave the depth the CPU fill leaves
// (Matrix3D::Transform_Vector per vertex, then drawn with an identity world), within a level or
// two of a 24-bit depth for the order the GPU adds the products in: two copies of a quad whose
// halves hang on two bones, each copy on its own pair of bones.
TEST(dx11backend_skinned_shadow_casters_write_the_depth_the_cpu_skinned_draws_write)
{
	static const unsigned BONES = 4;
	static const unsigned DEPTH_LEVELS_ALLOWED = 2;
	static const unsigned EDGE_TEXELS_ALLOWED = 4;

	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	configure_unlit_pass_through(backend);

	float sun[16];
	set_identity(sun);
	sun[0] = 0.5f;
	sun[5] = 0.5f;
	sun[10] = 0.1f;
	backend.Set_Transform(D3DTS_PROJECTION, sun);

	// Four bones, three rows of a Matrix3D each: turned about z, tipped about x, moved.
	float bone_rows[BONES][12];
	const float turns[BONES] = { 0.4f, -0.7f, 1.3f, 0.15f };
	const float tips[BONES] = { 0.2f, -0.35f, 0.1f, 0.45f };
	const float moves[BONES][3] = {
		{ 0.2f, -0.1f, 3.0f }, { -0.3f, 0.25f, 2.2f }, { 0.35f, 0.3f, 4.1f }, { -0.2f, -0.4f, 1.7f } };
	for (unsigned bone = 0; bone < BONES; ++bone) {
		const float c = cosf(turns[bone]);
		const float s = sinf(turns[bone]);
		const float ct = cosf(tips[bone]);
		const float st = sinf(tips[bone]);
		// The turn about z, then the tip about x: rows of tip * turn.
		const float rows[3][4] = {
			{ c, -s, 0.0f, moves[bone][0] },
			{ ct * s, ct * c, -st, moves[bone][1] },
			{ st * s, st * c, ct, moves[bone][2] } };
		memcpy(bone_rows[bone], rows, sizeof(rows));
	}

	// The bind pose: the quad, its first two corners on one bone and the other two on the next.
	DX11BackendClass::ShadowSkinVertex bind[4];
	for (unsigned index = 0; index < 4; ++index) {
		bind[index].Position[0] = QUAD_VERTICES[index].Position[0] * 0.8f;
		bind[index].Position[1] = QUAD_VERTICES[index].Position[1] * 0.6f;
		bind[index].Position[2] = 0.25f * (float)index - 0.3f;
		bind[index].Bone = (index < 2) ? 0 : 1;
	}

	// The CPU fill's result for each copy, drawn the old way with an identity world.
	BackendVertex deformed[2][4];
	for (unsigned copy = 0; copy < 2; ++copy) {
		for (unsigned index = 0; index < 4; ++index) {
			const float * row = bone_rows[copy * 2 + bind[index].Bone];
			const float * p = bind[index].Position;
			deformed[copy][index] = QUAD_VERTICES[index];
			for (unsigned axis = 0; axis < 3; ++axis) {
				const float * r = row + axis * 4;
				deformed[copy][index].Position[axis] = r[0] * p[0] + r[1] * p[1] + r[2] * p[2] + r[3];
			}
		}
	}
	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(deformed), D3DPOOL_MANAGED, 0, deformed, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	backend.Set_Render_State(D3DRS_COLORWRITEENABLE, 0);
	backend.Set_Render_State(D3DRS_ZENABLE, D3DZB_TRUE);
	backend.Set_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	backend.Set_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	backend.Set_Render_State(D3DRS_CULLMODE, D3DCULL_NONE);

	float identity[16];
	set_identity(identity);
	CHECK(backend.Begin_Shadow_Map(64));
	backend.Set_Transform(D3DTS_WORLD, identity);
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
	for (unsigned copy = 0; copy < 2; ++copy) {
		CHECK(backend.Draw_Indexed_Triangles(6, 0, copy * 4));
	}
	backend.End_Shadow_Map();
	std::vector<unsigned> old_depths;
	read_shadow_depths(device, backend, old_depths);

	unsigned covered = 0;
	for (size_t texel = 0; texel < old_depths.size(); ++texel) {
		if (old_depths[texel] != 0x00ffffff) {
			++covered;
		}
	}
	printf("  %u of %u texels covered\n", covered, (unsigned)old_depths.size());
	CHECK(covered > 0);
	CHECK(covered < old_depths.size());

	// Uploaded behind a few vertices of another model, so the base vertex is not nought.
	DX11BackendClass::ShadowSkinVertex padding[3];
	memset(padding, 0, sizeof(padding));
	unsigned padding_first = 0;
	CHECK(backend.Upload_Shadow_Skin(padding, 3, padding_first));
	unsigned first_vertex = 0;
	CHECK(backend.Upload_Shadow_Skin(bind, 4, first_vertex));
	CHECK_EQ(first_vertex, padding_first + 3);

	CHECK(backend.Begin_Shadow_Map(64));
	DX11BackendClass::ShadowCasterRun run;
	run.Kind = DX11BackendClass::SHADOW_CASTER_SKINNED;
	run.Vertices = NULL;
	run.Stride = 0;
	run.TextureOffset = 0;
	run.Indices = indices;
	run.StartIndex = 0;
	run.IndexCount = 6;
	run.BaseVertex = first_vertex;
	run.Strip = false;
	run.CullMode = D3DCULL_NONE;
	run.DepthFunction = D3DCMP_LESSEQUAL;
	run.FirstInstance = 0;
	run.InstanceCount = 2;
	// Identity worlds, as a skin's always is.
	const float * const worlds[2] = { NULL, NULL };
	const unsigned first_bones[2] = { 0, 2 };
	const float * const bones[BONES] = { bone_rows[0], bone_rows[1], bone_rows[2], bone_rows[3] };
	CHECK(backend.Upload_Shadow_Casters(worlds, first_bones, 2, bones, BONES, run_backward));
	CHECK(backend.Draw_Shadow_Casters(&run, 1));
	backend.End_Shadow_Map();
	std::vector<unsigned> lean_depths;
	read_shadow_depths(device, backend, lean_depths);

	CHECK_EQ(lean_depths.size(), old_depths.size());
	unsigned edge = 0;
	unsigned widest = 0;
	for (size_t texel = 0; texel < old_depths.size() && texel < lean_depths.size(); ++texel) {
		const bool old_covered = old_depths[texel] != 0x00ffffff;
		const bool lean_covered = lean_depths[texel] != 0x00ffffff;
		if (old_covered != lean_covered) {
			++edge;
		} else {
			const unsigned gap = (old_depths[texel] > lean_depths[texel])
				? old_depths[texel] - lean_depths[texel] : lean_depths[texel] - old_depths[texel];
			widest = (gap > widest) ? gap : widest;
		}
	}
	printf("  %u edge texels differ, widest depth gap %u\n", edge, widest);
	CHECK(edge <= EDGE_TEXELS_ALLOWED);
	CHECK(widest <= DEPTH_LEVELS_ALLOWED);

	indices->Release();
	vertices->Release();
	backend.Shutdown();
}

static unsigned covered_texels(const std::vector<unsigned> & depths)
{
	unsigned covered = 0;
	for (size_t texel = 0; texel < depths.size(); ++texel) {
		if (depths[texel] != 0x00ffffff) {
			++covered;
		}
	}
	return covered;
}

// An alpha tested caster (a tree's leaves, a fence) drawn instanced has to cut the same texels out
// of the sun's map as the generated program's alpha test does, to the bit: the tilted quad of the
// rigid test, twice, under a texture whose alphas sit either side of the material's 0x60 reference,
// 0x5f and 0x60 among them, so a reference off by a level or a comparison the wrong way round shows.
TEST(dx11backend_alpha_tested_shadow_casters_cut_the_texels_the_old_draws_cut)
{
	static const unsigned ALPHA_SIZE = 4;

	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	configure_unlit_pass_through(backend);

	float sun[16];
	set_identity(sun);
	sun[0] = 0.5f;
	sun[5] = 0.5f;
	sun[10] = 0.1f;
	backend.Set_Transform(D3DTS_PROJECTION, sun);

	float worlds[2][16];
	const float angles[2] = { 0.5236f, -1.1f };
	const float moves[2][3] = { { 0.3f, -0.2f, 2.75f }, { -0.45f, 0.35f, 3.1f } };
	for (unsigned copy = 0; copy < 2; ++copy) {
		set_identity(worlds[copy]);
		worlds[copy][0] = cosf(angles[copy]);
		worlds[copy][1] = sinf(angles[copy]);
		worlds[copy][4] = -sinf(angles[copy]);
		worlds[copy][5] = cosf(angles[copy]);
		worlds[copy][12] = moves[copy][0];
		worlds[copy][13] = moves[copy][1];
		worlds[copy][14] = moves[copy][2];
	}

	// The tilted quad, with the whole texture across it.
	BackendVertex vertices_data[4];
	memcpy(vertices_data, QUAD_VERTICES, sizeof(vertices_data));
	const float depths_at[4] = { 0.37f, 1.91f, 4.13f, 2.59f };
	const float corners[4][2] = { { 0.0f, 0.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f }, { 1.0f, 0.0f } };
	for (unsigned index = 0; index < 4; ++index) {
		vertices_data[index].Position[0] *= 1.3f;
		vertices_data[index].Position[1] *= 0.9f;
		vertices_data[index].Position[2] = depths_at[index];
		vertices_data[index].TexCoord0[0] = corners[index][0];
		vertices_data[index].TexCoord0[1] = corners[index][1];
	}
	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(vertices_data), D3DPOOL_MANAGED, 0,
		vertices_data, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	// Sixteen texels, white, each its own alpha: kept at and above 0x60, cut below it.
	static const unsigned char ALPHAS[ALPHA_SIZE * ALPHA_SIZE] = {
		0xff, 0x00, 0x60, 0x5f,
		0x5f, 0x60, 0x00, 0xff,
		0x80, 0x40, 0xff, 0x00,
		0x00, 0xff, 0x61, 0x5e };
	unsigned texels[ALPHA_SIZE * ALPHA_SIZE];
	for (unsigned texel = 0; texel < ALPHA_SIZE * ALPHA_SIZE; ++texel) {
		texels[texel] = ((unsigned)ALPHAS[texel] << 24) | 0x00ffffff;
	}
	D3D11_TEXTURE2D_DESC texture_description;
	memset(&texture_description, 0, sizeof(texture_description));
	texture_description.Width = ALPHA_SIZE;
	texture_description.Height = ALPHA_SIZE;
	texture_description.MipLevels = 1;
	texture_description.ArraySize = 1;
	texture_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	texture_description.SampleDesc.Count = 1;
	texture_description.Usage = D3D11_USAGE_IMMUTABLE;
	texture_description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	D3D11_SUBRESOURCE_DATA texture_data;
	texture_data.pSysMem = texels;
	texture_data.SysMemPitch = ALPHA_SIZE * sizeof(unsigned);
	texture_data.SysMemSlicePitch = 0;
	ID3D11Texture2D * texture = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&texture_description, &texture_data, &texture)));
	ID3D11ShaderResourceView * texture_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateShaderResourceView(texture, NULL, &texture_view)));

	// What renderShadowMap sets for the pass, and an alpha tested material's shader: stage 0's alpha
	// times the opaque diffuse, tested against 0x60, both faces drawn.
	backend.Set_Render_State(D3DRS_COLORWRITEENABLE, 0);
	backend.Set_Render_State(D3DRS_ZENABLE, D3DZB_TRUE);
	backend.Set_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	backend.Set_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	backend.Set_Render_State(D3DRS_CULLMODE, D3DCULL_NONE);
	backend.Set_Render_State(D3DRS_ALPHATESTENABLE, TRUE);
	backend.Set_Render_State(D3DRS_ALPHAREF, 0x60);
	backend.Set_Render_State(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
	backend.Set_Texture_Stage_State(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
	backend.Set_Texture_Stage_State(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
	backend.Set_Texture_Stage_State(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
	backend.Set_Sampler_State(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
	backend.Set_Sampler_State(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
	backend.Set_Sampler_State(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
	backend.Set_Sampler_State(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
	backend.Set_Sampler_State(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	backend.Set_Texture(0, texture_view);

	CHECK(backend.Begin_Shadow_Map(64));
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
	for (unsigned copy = 0; copy < 2; ++copy) {
		backend.Set_Transform(D3DTS_WORLD, worlds[copy]);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	}
	backend.End_Shadow_Map();
	std::vector<unsigned> old_depths;
	read_shadow_depths(device, backend, old_depths);

	float rows[2][12];
	for (unsigned copy = 0; copy < 2; ++copy) {
		for (unsigned row = 0; row < 3; ++row) {
			for (unsigned column = 0; column < 4; ++column) {
				rows[copy][row * 4 + column] = worlds[copy][column * 4 + row];
			}
		}
	}
	const float * const instance_rows[2] = { rows[0], rows[1] };
	const unsigned first_bones[2] = { 0, 0 };
	DX11BackendClass::ShadowCasterRun run;
	run.Kind = DX11BackendClass::SHADOW_CASTER_ALPHA_TESTED;
	run.Vertices = vertices;
	run.Stride = sizeof(BackendVertex);
	run.TextureOffset = (unsigned)offsetof(BackendVertex, TexCoord0);
	run.Indices = indices;
	run.StartIndex = 0;
	run.IndexCount = 6;
	run.BaseVertex = 0;
	run.Strip = false;
	run.CullMode = D3DCULL_NONE;
	run.DepthFunction = D3DCMP_LESSEQUAL;
	run.FirstInstance = 0;
	run.InstanceCount = 2;

	// The instanced draw, the cull and depth test left somewhere else first, as in the rigid test.
	backend.Set_Render_State(D3DRS_CULLMODE, D3DCULL_CW);
	backend.Set_Render_State(D3DRS_ZFUNC, D3DCMP_ALWAYS);
	CHECK(backend.Begin_Shadow_Map(64));
	CHECK(backend.Upload_Shadow_Casters(instance_rows, first_bones, 2, NULL, 0, run_backward));
	CHECK(backend.Draw_Shadow_Casters(&run, 1));
	backend.End_Shadow_Map();
	std::vector<unsigned> lean_depths;
	read_shadow_depths(device, backend, lean_depths);

	// The same quads opaque, which says the alpha test cut something rather than nothing or all.
	run.Kind = DX11BackendClass::SHADOW_CASTER_RIGID;
	run.TextureOffset = 0;
	CHECK(backend.Begin_Shadow_Map(64));
	CHECK(backend.Upload_Shadow_Casters(instance_rows, first_bones, 2, NULL, 0, run_backward));
	CHECK(backend.Draw_Shadow_Casters(&run, 1));
	backend.End_Shadow_Map();
	std::vector<unsigned> opaque_depths;
	read_shadow_depths(device, backend, opaque_depths);

	const unsigned covered = covered_texels(old_depths);
	const unsigned opaque = covered_texels(opaque_depths);
	printf("  %u of %u texels covered, %u opaque\n", covered, (unsigned)old_depths.size(), opaque);
	CHECK(covered > 0);
	CHECK(covered < opaque);

	CHECK_EQ(lean_depths.size(), old_depths.size());
	unsigned differing = 0;
	for (size_t texel = 0; texel < old_depths.size() && texel < lean_depths.size(); ++texel) {
		if (old_depths[texel] != lean_depths[texel]) {
			++differing;
		}
	}
	if (differing != 0) {
		printf("  %u texels differ\n", differing);
	}
	CHECK_EQ(differing, 0u);

	backend.Set_Texture(0, NULL);
	texture_view->Release();
	texture->Release();
	indices->Release();
	vertices->Release();
	backend.Shutdown();
}

// The volumetric hazard clouds' text is the SDL GPU backend's too, written for DXC.  Every pass of
// it has to go through the compiler this backend uses at shader model 5, and the device has to take
// what comes out, or the clouds go Classic on the first hazard of the match.
TEST(dx11backend_the_hazard_cloud_programs_compile_at_shader_model_5)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	struct Program { std::string source; bool vertex; };
	const Program programs[] = {
		{ HazardCloud::vertexShader(), true },
		{ HazardCloudShared::sharedPixelShader(HazardCloudShared::ShaderPass::Inject, false), false },
		{ HazardCloudShared::sharedPixelShader(HazardCloudShared::ShaderPass::Light, false), false },
		{ HazardCloudShared::sharedPixelShader(HazardCloudShared::ShaderPass::Volume, false), false },
		{ HazardCloudShared::sharedPixelShader(HazardCloudShared::ShaderPass::Composite, false), false },
		{ HazardCloudShared::sharedPixelShader(HazardCloudShared::ShaderPass::Heat, false), false },
		{ HazardCloud::emberVertexShader(false), true },
		{ HazardCloud::emberPixelShader(false), false },
	};
	for (const Program & program : programs) {
		std::vector<unsigned char> code;
		const bool compiled = backend.Compile_Program(program.source, "hazardcloud",
			program.vertex ? "vs_5_0" : "ps_5_0", code);
		if (!compiled) {
			printf("  %s\n", backend.First_Compiler_Error());
		}
		CHECK(compiled);
		if (!compiled) {
			continue;
		}
		ID3D11DeviceChild * made = NULL;
		const HRESULT result = program.vertex
			? device.Get_Device()->CreateVertexShader(&code[0], code.size(), NULL, (ID3D11VertexShader **)&made)
			: device.Get_Device()->CreatePixelShader(&code[0], code.size(), NULL, (ID3D11PixelShader **)&made);
		CHECK(SUCCEEDED(result));
		if (made != NULL) {
			made->Release();
		}
	}
	backend.Shutdown();
}

// The fixed-function vertex state the modern ocean patch draws with: an unlit XYZNDUV2 vertex,
// four stages (the base, the mirror's projection, the camera space noise and the shroud), fog.
static VertexPipelineDescription water_vertex_description()
{
	VertexPipelineDescription description;
	memset(&description, 0, sizeof(description));
	description.FVF = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX2;
	description.ColourVertexEnabled = true;
	description.DiffuseMaterialSource = D3DMCS_COLOR1;
	description.StageCount = 4;
	description.Stages[1].TextureCoordinateIndex = 1;
	description.Stages[2].TextureCoordinateIndex = D3DTSS_TCI_CAMERASPACEPOSITION;
	description.Stages[2].TextureTransformFlags = D3DTTFF_COUNT2;
	description.Stages[3].TextureCoordinateIndex = D3DTSS_TCI_CAMERASPACEPOSITION;
	description.Stages[3].TextureTransformFlags = D3DTTFF_COUNT2;
	description.FogEnabled = true;
	description.FogVertexMode = D3DFOG_LINEAR;
	return description;
}

// The Modern water's text is the SDL GPU backend's too.  Its two surfaces, the displaced ocean's
// vertex half and the FFT passes all have to come through the compiler at shader model 5 (the
// surfaces write a dynamically indexed array, which shader model 4 refuses) and be taken by the
// device, or the water draws nothing with Modern selected.
TEST(dx11backend_the_modern_water_programs_compile_at_shader_model_5)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	PixelPipelineDescription pipeline;
	memset(&pipeline, 0, sizeof(pipeline));
	pipeline.FogEnabled = true;
	struct Program { std::string source; const char * profile; const char * name; unsigned flags; };
	std::vector<Program> programs;
	for (const EngineShaderProgram water : { ENGINE_SHADER_WATER_TRAPEZOID, ENGINE_SHADER_WATER_RIVER }) {
		Program program = { std::string(), "ps_5_0", EngineShader_Name(water), DX11_MODERN_WATER_COMPILE_FLAGS };
		CHECK(EngineShader_Pixel_Program(water, pipeline, program.source));
		programs.push_back(program);
	}
	Program clean_sea = { std::string(), "ps_5_0", "clean water pixel", DX11_MODERN_WATER_COMPILE_FLAGS };
	CHECK(EngineShader_Pixel_Program(ENGINE_SHADER_WATER_TRAPEZOID, pipeline, clean_sea.source,
		COMBINER_SHADER_TARGET_D3D11, false, true));
	programs.push_back(clean_sea);
	for (const bool clean : { false, true }) {
		Program ocean = { std::string(), "vs_5_0", clean ? "clean water vertex" : "water vertex", 0 };
		CHECK(DX11Water_Ocean_Vertex_Program(water_vertex_description(), clean, ocean.source));
		programs.push_back(ocean);
	}
	const unsigned butterfly_pass = 1;
	for (const unsigned resolution : { 128u, 256u }) {
		for (unsigned pass = 0; pass < DX11_WATER_OCEAN_PASSES; ++pass) {
			const Program fft = { DX11Water_Ocean_Pass_Program(pass, resolution), "ps_5_0", "ocean pass", 0 };
			programs.push_back(fft);
		}
		// Read as if it had eight stages, the small ocean's table of seven gives blocks for waves.
		const char * const stages = resolution == 128 ? "/7.0," : "/8.0,";
		CHECK(DX11Water_Ocean_Pass_Program(butterfly_pass, resolution).find(stages) != std::string::npos);
	}
	const Program fullscreen = { DX11Water_Ocean_Pass_Vertex_Program(), "vs_5_0", "ocean vertex", 0 };
	programs.push_back(fullscreen);

	for (const Program & program : programs) {
		std::vector<unsigned char> code;
		const bool vertex = program.profile[0] == 'v';
		const unsigned started = GetTickCount();
		const bool compiled = backend.Compile_Program(program.source, program.name, program.profile, code,
			program.flags);
		printf("  %s: %s in %u ms\n", program.name, compiled ? "compiled" : "refused",
			GetTickCount() - started);
		if (!compiled) {
			printf("  %s\n", backend.First_Compiler_Error());
		}
		CHECK(compiled);
		if (!compiled) {
			continue;
		}
		ID3D11DeviceChild * made = NULL;
		const HRESULT result = vertex
			? device.Get_Device()->CreateVertexShader(&code[0], code.size(), NULL, (ID3D11VertexShader **)&made)
			: device.Get_Device()->CreatePixelShader(&code[0], code.size(), NULL, (ID3D11PixelShader **)&made);
		CHECK(SUCCEEDED(result));
		if (made != NULL) {
			made->Release();
		}
	}
	backend.Shutdown();
}

// The ground's sun per pixel (TERRAIN_RELIGHT_SAMPLING): the three transcribed terrain programs and a
// fixed-function 3-way tile program with it on put the sun into the vertex colour before anything
// reads it, carry ",T" in the key, compile at the profile the backend uses and are taken by the
// device; the same descriptions with it off are the programs they were.  SDL3 never takes it.
TEST(dx11backend_the_terrain_sun_per_pixel_programs_compile)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	PixelPipelineDescription pipeline;
	memset(&pipeline, 0, sizeof(pipeline));
	pipeline.FogEnabled = true;
	const std::string plain_key = CombinerShader_Pipeline_Key(pipeline);
	PixelPipelineDescription relit = pipeline;
	relit.TerrainRelight = true;
	CHECK(CombinerShader_Pipeline_Key(relit) == plain_key + ",T");

	std::vector<std::string> sources;
	for (const EngineShaderProgram ground : { ENGINE_SHADER_TERRAIN, ENGINE_SHADER_TERRAIN_NOISE,
			ENGINE_SHADER_TERRAIN_NOISE_2, ENGINE_SHADER_ROAD_NOISE_2 }) {
		std::string before;
		std::string after;
		CHECK(EngineShader_Pixel_Program(ground, pipeline, before));
		CHECK(EngineShader_Pixel_Program(ground, relit, after));
		CHECK(before.find("terrain_relight") == std::string::npos);
		const size_t applied = after.find("input.Diffuse.rgb = terrain_relight(");
		CHECK(applied != std::string::npos);
		CHECK(applied < after.find("float4 current"));
		sources.push_back(after);
	}

	CombinerDescription tile;
	memset(&tile, 0, sizeof(tile));
	tile.StageCount = 1;
	tile.Stages[0].ColourOperation = D3DTOP_MODULATE;
	tile.Stages[0].ColourArgument1 = D3DTA_TEXTURE;
	tile.Stages[0].ColourArgument2 = D3DTA_DIFFUSE;
	tile.Stages[0].AlphaOperation = D3DTOP_MODULATE;
	tile.Stages[0].AlphaArgument1 = D3DTA_TEXTURE;
	tile.Stages[0].AlphaArgument2 = D3DTA_DIFFUSE;
	tile.Stages[0].TextureBound = true;
	tile.ShadowReceiving = true;
	tile.PixelPipeline = relit;
	std::string fixed;
	CHECK(CombinerShader_Generate(tile, COMBINER_SHADER_TARGET_D3D11, fixed));
	const size_t applied = fixed.find("input.Diffuse.rgb = terrain_relight(");
	CHECK(applied != std::string::npos);
	CHECK(applied < fixed.find("float4 current = input.Diffuse;"));
	sources.push_back(fixed);
	std::string sdl;
	CHECK(CombinerShader_Generate(tile, COMBINER_SHADER_TARGET_SDL3_GPU, sdl));
	CHECK(sdl.find("terrain_relight") == std::string::npos);
	tile.ShadowReceiving = false;	// no sun's map: the sun per pixel still declares what it reads
	CHECK(CombinerShader_Generate(tile, COMBINER_SHADER_TARGET_D3D11, fixed));
	sources.push_back(fixed);

	// The Snow Cover option over each of them, with Ground Relief and without: its own key, the snow over
	// the ground's texel, and never a word of it in a program that does not take it.
	for (const bool relief : { false, true }) {
		PixelPipelineDescription bare = relit;
		bare.TerrainRelief = relief;
		PixelPipelineDescription snowed = bare;
		snowed.TerrainSnow = true;
		CHECK(CombinerShader_Pipeline_Key(snowed) == CombinerShader_Pipeline_Key(bare) + ",S");
		for (const EngineShaderProgram ground : { ENGINE_SHADER_TERRAIN, ENGINE_SHADER_TERRAIN_NOISE,
				ENGINE_SHADER_TERRAIN_NOISE_2, ENGINE_SHADER_ROAD_NOISE_2 }) {
			std::string before;
			std::string after;
			CHECK(EngineShader_Pixel_Program(ground, bare, before));
			CHECK(EngineShader_Pixel_Program(ground, snowed, after));
			CHECK(before.find("terrain_snow") == std::string::npos);
			CHECK(after.find("float4 current = saturate(terrain_snow(") != std::string::npos);
			sources.push_back(after);
		}
		tile.PixelPipeline = snowed;
		CHECK(CombinerShader_Generate(tile, COMBINER_SHADER_TARGET_D3D11, fixed));
		CHECK(fixed.find("texel = terrain_snow(texel);") != std::string::npos);
		sources.push_back(fixed);
		CHECK(CombinerShader_Generate(tile, COMBINER_SHADER_TARGET_SDL3_GPU, sdl));
		CHECK(sdl.find("terrain_snow") == std::string::npos);
	}

	// A road over the snow takes the tracks and keeps its own paint, in both programs roads draw with.
	PixelPipelineDescription road = relit;
	road.TerrainSnow = true;
	road.TerrainSnowRoad = true;
	CHECK(CombinerShader_Pipeline_Key(road) == CombinerShader_Pipeline_Key(relit) + ",SR");
	std::string crossed;
	CHECK(EngineShader_Pixel_Program(ENGINE_SHADER_ROAD_NOISE_2, road, crossed));
	CHECK(crossed.find("float4 current = saturate(terrain_snow_road(texel0) * texel1);") != std::string::npos);
	sources.push_back(crossed);
	tile.PixelPipeline = road;
	CHECK(CombinerShader_Generate(tile, COMBINER_SHADER_TARGET_D3D11, fixed));
	CHECK(fixed.find("texel = terrain_snow_road(texel);") != std::string::npos);
	sources.push_back(fixed);

	// A road under Ground Relief takes the drawn ground's grain and never the atlas's relief or the ledges,
	// with the snow over it and without.
	for (const bool snow : { false, true }) {
		PixelPipelineDescription paved = relit;
		paved.TerrainRelief = true;
		paved.TerrainReliefRoad = true;
		paved.TerrainSnow = snow;
		paved.TerrainSnowRoad = snow;
		CHECK(CombinerShader_Pipeline_Key(paved) == CombinerShader_Pipeline_Key(relit) + (snow ? ",NR,SR" : ",NR"));
		std::string transcribed;
		CHECK(EngineShader_Pixel_Program(ENGINE_SHADER_ROAD_NOISE_2, paved, transcribed));
		CHECK(transcribed.find("terrain_close_road(texel0)") != std::string::npos);
		CHECK(transcribed.find("terrain_ledge(") == std::string::npos);
		sources.push_back(transcribed);
		tile.PixelPipeline = paved;
		CHECK(CombinerShader_Generate(tile, COMBINER_SHADER_TARGET_D3D11, fixed));
		CHECK(fixed.find("texel = terrain_close_road(texel);") != std::string::npos);
		CHECK(fixed.find("terrain_ledge(") == std::string::npos);
		sources.push_back(fixed);
	}

	for (const std::string & source : sources) {
		std::vector<unsigned char> code;
		const bool compiled = backend.Compile_Program(source, "terrain sun", "ps_4_0", code);
		if (!compiled) {
			printf("  %s\n", backend.First_Compiler_Error());
		}
		CHECK(compiled);
		if (!compiled) {
			continue;
		}
		ID3D11PixelShader * made = NULL;
		CHECK(SUCCEEDED(device.Get_Device()->CreatePixelShader(&code[0], code.size(), NULL, &made)));
		if (made != NULL) {
			made->Release();
		}
	}

	// The heights go up as one byte a sample and are written in place at the same size.
	const unsigned char heights[12] = { 0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110 };
	CHECK(!backend.Holds_Terrain_Heights());
	CHECK(backend.Set_Terrain_Heights(heights, 4, 3));
	CHECK(backend.Holds_Terrain_Heights());
	CHECK(backend.Set_Terrain_Heights(heights, 4, 3));

	// the snow's two textures, a rectangle of the tracks written over, and gone with the device
	const std::vector<unsigned char> drifts(8 * 6 * 4, 128);
	const std::vector<unsigned char> tracks(32 * 24, 128);
	CHECK(!backend.Holds_Terrain_Snow());
	CHECK(backend.Set_Terrain_Snow_Maps(drifts.data(), 8, 6, tracks.data(), 32, 24));
	CHECK(backend.Holds_Terrain_Snow());
	backend.Update_Terrain_Tracks(tracks.data(), 32, 16, 8, 16, 16);
	backend.Shutdown();
	CHECK(!backend.Holds_Terrain_Heights());
	CHECK(!backend.Holds_Terrain_Snow());
}

// The block the Modern water's two stages read, built from W3DWater's registers and the draw's
// camera.  A camera standing at (10, 20, 30) has to come back out of the inverted view, the
// registers land in their fields, a river draw drops the hulls, and the foam atlas is read only
// when stage 14 holds one.
TEST(dx11backend_the_modern_water_constants_are_built_from_the_registers)
{
	static float registers[DX11_WATER_REGISTERS][4];
	memset(registers, 0, sizeof(registers));
	const float time = 12.5f;
	const float hulls = 3.0f;
	registers[1][0] = time;
	registers[6][2] = 1.0f;
	registers[7][0] = hulls;
	registers[88][0] = 100.0f;
	registers[88][2] = 0.01f;
	registers[88][3] = 0.01f;
	registers[89][0] = 1.0f;
	registers[89][2] = 4.0f;
	const float clarity = 0.9f;
	const float wind_resistance = 0.25f;
	registers[WaterUnderwaterClarity::Register][0] = clarity;
	registers[ModernWaterMaterial::RegisterSurface][3] = wind_resistance;
	registers[WaterHullVisualLayout::MetadataRegister][3] = 1.0f;

	const float x = 10.0f, y = 20.0f, z = 30.0f;
	const float view[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -x, -y, -z, 1 };
	const float projection[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, -1, 0 };
	const WaterConstants::Camera camera = { view, projection, 0.0f, 0.0f, 800.0f, 600.0f, 0.0f, 1.0f };

	CHECK(WaterConstants::FoamHistoryRegisters(registers));
	CHECK(WaterConstants::FoamHistoryAtlas(registers, 64, 64));
	WaterConstants::Block block;
	WaterConstants::Fill(registers, camera, true, block);
	CHECK(fabsf(block.CameraPosition[0] - x) < 0.001f);
	CHECK(fabsf(block.CameraPosition[1] - y) < 0.001f);
	CHECK(fabsf(block.CameraPosition[2] - z) < 0.001f);
	CHECK(block.WaterParameters[0] == time);
	CHECK(block.OpticalParameters[2] == 1.0f);
	CHECK(block.HullParameters[0] == hulls);
	CHECK(block.FoamHistoryArea[0] == 100.0f);
	CHECK(block.Viewport[0] == 0.5f && block.Viewport[2] == 800.0f);
	CHECK(block.MaterialOptics[0] == clarity);
	CHECK(block.MaterialSurface[3] == wind_resistance);
	// A world point through ClipFromWorld lands where the camera's own matrices put it.
	const float straight_ahead_w = 7.0f;
	const float ahead[4] = { x, y, z + straight_ahead_w, 1.0f };
	float w = 0.0f;
	for (unsigned row = 0; row < 4; ++row) {
		w += ahead[row] * block.ClipFromWorld[row * 4 + 3];
	}
	CHECK(fabsf(w - straight_ahead_w) < 0.001f);
	WaterConstants::VisualBlock visual;
	WaterConstants::FillVisual(block, registers, visual);
	CHECK(visual.VisualHullMeta[0][3] == 1.0f);

	WaterConstants::Fill(registers, camera, false, block);
	CHECK(block.FoamHistoryArea[0] == 0.0f);

	registers[1][1] = 1.0f;
	CHECK(!WaterConstants::FoamHistoryRegisters(registers));
	WaterConstants::Fill(registers, camera, false, block);
	CHECK(block.HullParameters[0] == 0.0f);
	WaterConstants::FillVisual(block, registers, visual);
	CHECK(visual.VisualHullMeta[0][3] == 0.0f);
}

// A multisampled scene the way the game draws one: four samples asked of the device, the post
// chain's target and the scene's depth made at four, the backend drawing into them, the chain
// resolving the colour onto the swap chain and Resolve_Scene_Depth the depth into the buffer every
// depth reader samples.  The left half is an opaque quad at depth 0.5 and has to come back as the
// vertex colour and as 0.5.  The right half is an alpha tested white quad whose alpha climbs across
// it and a little up it (0.75 of the width, 0.25 of the height), tested GREATER than a half, so the
// cut is a slanted line.  A plain clip cuts it with no grey at all; the alpha itself taken as
// coverage greys every pixel past the cut, which is what thinned the willows; the sharpened alpha
// greys the pixel or two each row's cut passes through and covers the rest.
TEST(dx11backend_a_multisampled_scene_resolves_its_colour_and_depth_and_covers_by_alpha)
{
	HWND window = CreateWindowExA(0, "STATIC", "dx11msaa", WS_OVERLAPPED, 0, 0, TARGET_SIZE,
		TARGET_SIZE, NULL, NULL, GetModuleHandle(NULL), NULL);
	CHECK(window != NULL);
	DX11DeviceClass device;
	device.Request_Debug_Layer();
	device.Request_Sample_Count(4);
	CHECK(device.Create(window, TARGET_SIZE, TARGET_SIZE));
	CHECK_EQ(device.Get_Sample_Count(), 4u);
	ID3D11Device * d3d = device.Get_Device();
	ID3D11DeviceContext * context = device.Get_Context();

	// No chain at all: a multisampled scene still goes into the post target and out through a copy.
	DX11PostProcessClass post;
	CHECK(post.Initialise(&device));
	post.Begin_Frame();
	device.Set_Scene_View(post.Scene_View());
	CHECK(device.Scene_Is_Multisampled());

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	backend.Begin_Scene();
	const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	backend.Clear(true, true, black);

	// White at alpha 0, 0.25, 1 and 0.75: bottom left, top left, top right, bottom right, one plane.
	const BackendVertex halves[8] = {
		{ { -1.0f, -1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ { -1.0f,  1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ {  0.0f,  1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ {  0.0f, -1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ {  0.0f, -1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, 0x00ffffff, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ {  0.0f,  1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, 0x40ffffff, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ {  1.0f,  1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, 0xffffffff, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ {  1.0f, -1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, 0xbfffffff, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
	};
	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(halves), D3DPOOL_MANAGED, 0, halves, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));

	configure_unlit_pass_through(backend);
	backend.Set_Render_State(D3DRS_ZENABLE, D3DZB_TRUE);
	backend.Set_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	backend.Set_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	backend.Set_Render_State(D3DRS_ALPHATESTENABLE, TRUE);
	backend.Set_Render_State(D3DRS_ALPHAREF, 0x80);
	backend.Set_Render_State(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 4));

	backend.Resolve_Scene_Depth();
	CHECK(post.Run_Chain());

	// The colour, off the swap chain.
	ID3D11Resource * back_buffer = NULL;
	device.Get_Back_Buffer_View()->GetResource(&back_buffer);
	D3D11_TEXTURE2D_DESC staging_description;
	static_cast<ID3D11Texture2D *>(back_buffer)->GetDesc(&staging_description);
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	staging_description.MiscFlags = 0;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));
	context->CopyResource(staging, back_buffer);
	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const unsigned char * pixels = static_cast<const unsigned char *>(mapped.pData);
	const unsigned char * opaque = pixels + mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 4) * 4;
	CHECK_EQ(opaque[0], EXPECTED_BLUE);
	CHECK_EQ(opaque[1], EXPECTED_GREEN);
	CHECK_EQ(opaque[2], EXPECTED_RED);
	// Row by row across the right half: black before the cut, white past it, grey only where it
	// passes.  Under a tenth of the way across every row is short of the reference, and past nine
	// tenths every row is well over it.
	unsigned grey = 0;
	unsigned widest = 0;
	unsigned lit_early = 0;
	unsigned dark_late = 0;
	for (unsigned y = TARGET_SIZE / 8; y < TARGET_SIZE * 7 / 8; ++y) {
		unsigned row_grey = 0;
		for (unsigned x = TARGET_SIZE / 2; x < TARGET_SIZE; ++x) {
			const unsigned value = pixels[mapped.RowPitch * y + x * 4];
			row_grey += (value > 8 && value < 247) ? 1u : 0u;
		}
		grey += row_grey;
		widest = (row_grey > widest) ? row_grey : widest;
		lit_early += (pixels[mapped.RowPitch * y + (TARGET_SIZE * 21 / 40) * 4] > 8) ? 1u : 0u;
		dark_late += (pixels[mapped.RowPitch * y + (TARGET_SIZE * 39 / 40) * 4] < 247) ? 1u : 0u;
	}
	if (grey < 8 || widest > 2 || lit_early != 0 || dark_late != 0) {
		printf("  alpha tested half: %u grey pixels, at most %u a row, %u lit early, %u dark late\n",
			grey, widest, lit_early, dark_late);
	}
	CHECK(grey >= 8);
	CHECK(widest <= 2);
	CHECK_EQ(lit_early, 0u);
	CHECK_EQ(dark_late, 0u);
	context->Unmap(staging, 0);

	// The depth, off the single-sample buffer the resolve wrote.  D24: the low 24 bits.
	ID3D11Resource * depth = NULL;
	device.Get_Depth_Texture()->GetResource(&depth);
	D3D11_TEXTURE2D_DESC depth_description;
	static_cast<ID3D11Texture2D *>(depth)->GetDesc(&depth_description);
	depth_description.Usage = D3D11_USAGE_STAGING;
	depth_description.BindFlags = 0;
	depth_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	depth_description.MiscFlags = 0;
	ID3D11Texture2D * depth_staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&depth_description, NULL, &depth_staging)));
	context->CopyResource(depth_staging, depth);
	CHECK(SUCCEEDED(context->Map(depth_staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const unsigned texel = *reinterpret_cast<const unsigned *>(static_cast<const unsigned char *>(mapped.pData)
		+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 4) * 4);
	const float resolved = static_cast<float>(texel & 0xffffff) / 16777215.0f;
	if (fabsf(resolved - 0.5f) > 0.001f) {
		printf("  resolved depth %f, wanted 0.5\n", resolved);
	}
	CHECK(fabsf(resolved - 0.5f) <= 0.001f);
	context->Unmap(depth_staging, 0);

	depth_staging->Release();
	depth->Release();
	staging->Release();
	back_buffer->Release();
	indices->Release();
	vertices->Release();
	backend.Shutdown();
	post.Shutdown();
	device.Release();
	DestroyWindow(window);
}

// The black and white view, the motion blur and the cross fade bind a texture the size of the screen
// right after the frame's clear and draw the scene into it over the single-sample depth (Depth_For).
// With multisampling the scene's clear lands on the multisampled depth, so the frame's clear has to
// take the single-sample one too: here it holds the last frame's resolve at 0.2, and a quad at 0.5
// drawn into the filter's texture fails the depth test and leaves the texture black without it.
TEST(dx11backend_a_screen_filter_after_a_multisampled_clear_draws_over_a_cleared_depth)
{
	HWND window = CreateWindowExA(0, "STATIC", "dx11msaafilter", WS_OVERLAPPED, 0, 0, TARGET_SIZE,
		TARGET_SIZE, NULL, NULL, GetModuleHandle(NULL), NULL);
	CHECK(window != NULL);
	DX11DeviceClass device;
	device.Request_Debug_Layer();
	device.Request_Sample_Count(4);
	CHECK(device.Create(window, TARGET_SIZE, TARGET_SIZE));
	CHECK_EQ(device.Get_Sample_Count(), 4u);
	ID3D11Device * d3d = device.Get_Device();
	ID3D11DeviceContext * context = device.Get_Context();

	DX11PostProcessClass post;
	CHECK(post.Initialise(&device));
	post.Begin_Frame();
	device.Set_Scene_View(post.Scene_View());
	CHECK(device.Scene_Is_Multisampled());

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	backend.Begin_Scene();

	const BackendVertex near_then_middle[8] = {
		{ { -1.0f, -1.0f, 0.2f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ { -1.0f,  1.0f, 0.2f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ {  1.0f,  1.0f, 0.2f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ {  1.0f, -1.0f, 0.2f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ { -1.0f, -1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ { -1.0f,  1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ {  1.0f,  1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ {  1.0f, -1.0f, 0.5f }, { 0.0f, 0.0f, 1.0f }, VERTEX_COLOUR, { 0.0f, 0.0f }, { 0.0f, 0.0f } },
	};
	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(near_then_middle), D3DPOOL_MANAGED, 0,
		near_then_middle, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	configure_unlit_pass_through(backend);
	backend.Set_Render_State(D3DRS_ZENABLE, D3DZB_TRUE);
	backend.Set_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	backend.Set_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);

	// Last frame: the near quad, resolved into the single-sample depth.
	const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	backend.Clear(true, true, black);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	backend.Resolve_Scene_Depth();

	// This frame: the clear, then the filter's texture and the quad behind last frame's depth.
	backend.Clear(true, true, black);
	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = TARGET_SIZE;
	target_description.Height = TARGET_SIZE;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;
	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));
	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));
	backend.Set_Render_Target(target_view);
	backend.Clear(true, false, black);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 4));
	backend.Set_Render_Target(NULL);

	D3D11_TEXTURE2D_DESC staging_description = target_description;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.BindFlags = 0;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));
	context->CopyResource(staging, target);
	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const unsigned char * centre = static_cast<const unsigned char *>(mapped.pData)
		+ mapped.RowPitch * (TARGET_SIZE / 2) + (TARGET_SIZE / 2) * 4;
	if (centre[0] != EXPECTED_BLUE) {
		printf("  filter texture centre bgra %02x %02x %02x %02x\n", centre[0], centre[1], centre[2],
			centre[3]);
	}
	CHECK_EQ(centre[0], EXPECTED_BLUE);
	CHECK_EQ(centre[1], EXPECTED_GREEN);
	CHECK_EQ(centre[2], EXPECTED_RED);
	context->Unmap(staging, 0);

	staging->Release();
	target_view->Release();
	target->Release();
	indices->Release();
	vertices->Release();
	backend.Shutdown();
	post.Shutdown();
	device.Release();
	DestroyWindow(window);
}

static void check_texture_centre_and_corner(DX11DeviceClass & device, ID3D11Resource * resource,
	const char * what)
{
	ID3D11Texture2D * texture = static_cast<ID3D11Texture2D *>(resource);
	D3D11_TEXTURE2D_DESC description;
	texture->GetDesc(&description);
	description.Usage = D3D11_USAGE_STAGING;
	description.BindFlags = 0;
	description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	description.MiscFlags = 0;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(device.Get_Device()->CreateTexture2D(&description, NULL, &staging)));
	ID3D11DeviceContext * context = device.Get_Context();
	context->CopyResource(staging, texture);
	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const unsigned char * pixels = static_cast<const unsigned char *>(mapped.pData);
	const unsigned char * centre = pixels + mapped.RowPitch * (description.Height / 2) + (description.Width / 2) * 4;
	const unsigned char * corner = pixels + mapped.RowPitch * (description.Height - 2) + (description.Width - 2) * 4;
	if (centre[0] != EXPECTED_BLUE || corner[0] != EXPECTED_BLUE) {
		printf("  %s: centre bgra %02x %02x %02x, corner %02x %02x %02x\n", what, centre[0], centre[1],
			centre[2], corner[0], corner[1], corner[2]);
	}
	CHECK_EQ(centre[0], EXPECTED_BLUE);
	CHECK_EQ(centre[2], EXPECTED_RED);
	CHECK_EQ(corner[0], EXPECTED_BLUE);
	CHECK_EQ(corner[2], EXPECTED_RED);
	context->Unmap(staging, 0);
	staging->Release();
}

// A render scale of 50: the world goes into a scene and depth half the screen's size and the chain's
// copy fills the whole back buffer from it; a screen filter's full size texture is drawn over a
// depth of its own size; and once the frame is on the screen the interface draws over a full size
// depth.  Any of the three bound against the wrong depth is refused by D3D11 and draws nothing.
TEST(dx11backend_a_half_scale_scene_fills_the_screen_and_the_full_size_passes_still_draw)
{
	const unsigned screen = TARGET_SIZE * 2;
	HWND window = CreateWindowExA(0, "STATIC", "dx11renderscale", WS_OVERLAPPED, 0, 0, screen, screen,
		NULL, NULL, GetModuleHandle(NULL), NULL);
	CHECK(window != NULL);
	DX11DeviceClass device;
	device.Request_Debug_Layer();
	CHECK(device.Create(window, screen, screen));
	CHECK(device.Set_Render_Scale(50));
	CHECK_EQ(device.Get_Scene_Width(), screen / 2);
	CHECK_EQ(device.Get_Scene_Height(), screen / 2);
	CHECK(device.Get_Screen_Depth_View() != device.Get_Depth_Stencil_View());
	ID3D11Device * d3d = device.Get_Device();

	DX11PostProcessClass post;
	CHECK(post.Initialise(&device));
	post.Begin_Frame();
	device.Set_Scene_View(post.Scene_View());
	CHECK(device.Get_Scene_View() != device.Get_Back_Buffer_View());
	CHECK_EQ(device.Get_Bound_Width(), screen / 2);

	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	backend.Begin_Scene();

	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(QUAD_VERTICES), D3DPOOL_MANAGED, 0,
		QUAD_VERTICES, &vertices));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	configure_unlit_pass_through(backend);
	backend.Set_Render_State(D3DRS_ZENABLE, D3DZB_TRUE);
	backend.Set_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	backend.Set_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
	backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
	const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

	// The world, small, and the chain's copy up to the screen.
	backend.Clear(true, true, black);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	CHECK(post.Run_Chain());
	ID3D11Resource * back_buffer = NULL;
	device.Get_Back_Buffer_View()->GetResource(&back_buffer);
	check_texture_centre_and_corner(device, back_buffer, "scaled up scene");

	// A screen filter's texture, the back buffer's size.
	D3D11_TEXTURE2D_DESC target_description;
	memset(&target_description, 0, sizeof(target_description));
	target_description.Width = screen;
	target_description.Height = screen;
	target_description.MipLevels = 1;
	target_description.ArraySize = 1;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags = D3D11_BIND_RENDER_TARGET;
	ID3D11Texture2D * target = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&target_description, NULL, &target)));
	ID3D11RenderTargetView * target_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateRenderTargetView(target, NULL, &target_view)));
	backend.Clear(true, true, black);
	backend.Set_Render_Target(target_view);
	backend.Clear(true, false, black);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	backend.Set_Render_Target(NULL);
	check_texture_centre_and_corner(device, target, "filter texture");

	// The interface, after the frame went to the screen.
	device.Set_Scene_View(NULL);
	backend.Begin_Scene();
	device.Get_Context()->ClearRenderTargetView(device.Get_Back_Buffer_View(), black);
	backend.Clear(false, true, black);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	check_texture_centre_and_corner(device, back_buffer, "interface");

	// A pre-transformed draw into the small scene is placed in the screen's pixels, as Direct3D 9
	// holds them: the left half of the screen, and nothing on the right.
	struct PlacedVertex
	{
		float Position[4];
		DWORD Diffuse;
	};
	const float half = static_cast<float>(screen / 2);
	const float whole = static_cast<float>(screen);
	const PlacedVertex left_half[4] = {
		{ { 0.0f, 0.0f, 0.5f, 1.0f }, VERTEX_COLOUR },
		{ { half, 0.0f, 0.5f, 1.0f }, VERTEX_COLOUR },
		{ { half, whole, 0.5f, 1.0f }, VERTEX_COLOUR },
		{ { 0.0f, whole, 0.5f, 1.0f }, VERTEX_COLOUR },
	};
	ID3D11Buffer * placed = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(left_half), D3DPOOL_MANAGED, 0, left_half, &placed));
	post.Begin_Frame();
	device.Set_Scene_View(post.Scene_View());
	backend.Begin_Scene();
	backend.Clear(true, true, black);
	backend.Set_Render_State(D3DRS_ZENABLE, D3DZB_FALSE);
	backend.Set_Vertex_Format(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
	backend.Set_Stream_Source(placed, sizeof(PlacedVertex), 0);
	CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
	CHECK(post.Run_Chain());
	{
		ID3D11Texture2D * texture = static_cast<ID3D11Texture2D *>(back_buffer);
		D3D11_TEXTURE2D_DESC description;
		texture->GetDesc(&description);
		description.Usage = D3D11_USAGE_STAGING;
		description.BindFlags = 0;
		description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		description.MiscFlags = 0;
		ID3D11Texture2D * staging = NULL;
		CHECK(SUCCEEDED(d3d->CreateTexture2D(&description, NULL, &staging)));
		device.Get_Context()->CopyResource(staging, texture);
		D3D11_MAPPED_SUBRESOURCE mapped;
		CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
		const unsigned char * row = static_cast<const unsigned char *>(mapped.pData) + mapped.RowPitch * (screen / 2);
		const unsigned char * inside = row + (screen / 4) * 4;
		const unsigned char * outside = row + (screen * 3 / 4) * 4;
		if (inside[0] != EXPECTED_BLUE || outside[0] != 0) {
			printf("  placed draw: left bgra %02x %02x %02x, right %02x %02x %02x\n", inside[0], inside[1],
				inside[2], outside[0], outside[1], outside[2]);
		}
		CHECK_EQ(inside[0], EXPECTED_BLUE);
		CHECK_EQ(inside[2], EXPECTED_RED);
		CHECK_EQ(outside[0], 0);
		CHECK_EQ(outside[2], 0);
		device.Get_Context()->Unmap(staging, 0);
		staging->Release();
	}
	placed->Release();

	back_buffer->Release();
	target_view->Release();
	target->Release();
	indices->Release();
	vertices->Release();
	backend.Shutdown();
	post.Shutdown();
	device.Release();
	DestroyWindow(window);
}

// A white left half over black, drawn at half scale, comes up to the screen with its edge held: the
// two screen pixels either side of it read 191 and 64 stretched bilinear, about 220 and 35 through
// the edge adaptive upscale, and nothing anywhere past white or black.
TEST(dx11backend_a_half_scale_edge_comes_up_sharper_than_a_bilinear_stretch)
{
	const unsigned screen = TARGET_SIZE * 2;
	HWND window = CreateWindowExA(0, "STATIC", "dx11easu", WS_OVERLAPPED, 0, 0, screen, screen,
		NULL, NULL, GetModuleHandle(NULL), NULL);
	CHECK(window != NULL);
	DX11DeviceClass device;
	device.Request_Debug_Layer();
	CHECK(device.Create(window, screen, screen));
	CHECK(device.Set_Render_Scale(50));
	ID3D11Device * d3d = device.Get_Device();
	DX11PostProcessClass post;
	CHECK(post.Initialise(&device));
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	struct PlacedVertex
	{
		float Position[4];
		DWORD Diffuse;
	};
	const DWORD white = 0xffffffff;
	const float half = static_cast<float>(screen / 2);
	const float whole = static_cast<float>(screen);
	const PlacedVertex left_half[4] = {
		{ { 0.0f, 0.0f, 0.5f, 1.0f }, white },
		{ { half, 0.0f, 0.5f, 1.0f }, white },
		{ { half, whole, 0.5f, 1.0f }, white },
		{ { 0.0f, whole, 0.5f, 1.0f }, white },
	};
	ID3D11Buffer * placed = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(left_half), D3DPOOL_MANAGED, 0, left_half, &placed));
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, sizeof(QUAD_INDICES), D3DPOOL_MANAGED, 0,
		QUAD_INDICES, &indices));
	configure_unlit_pass_through(backend);
	const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

	// One frame of the left half through a chain; the screen's middle row read back, green only.
	std::vector<unsigned char> row(screen);
	auto draw_through = [&](const DX11PostEffect * chain, unsigned length) {
		post.Set_Chain(chain, length);
		post.Begin_Frame();
		device.Set_Scene_View(post.Scene_View());
		backend.Begin_Scene();
		backend.Clear(true, true, black);
		backend.Set_Render_State(D3DRS_ZENABLE, D3DZB_FALSE);
		backend.Set_Vertex_Format(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
		backend.Set_Stream_Source(placed, sizeof(PlacedVertex), 0);
		backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, 0));
		CHECK(post.Run_Chain());
		ID3D11Resource * back_buffer = NULL;
		device.Get_Back_Buffer_View()->GetResource(&back_buffer);
		ID3D11Texture2D * texture = static_cast<ID3D11Texture2D *>(back_buffer);
		D3D11_TEXTURE2D_DESC description;
		texture->GetDesc(&description);
		description.Usage = D3D11_USAGE_STAGING;
		description.BindFlags = 0;
		description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		description.MiscFlags = 0;
		ID3D11Texture2D * staging = NULL;
		CHECK(SUCCEEDED(d3d->CreateTexture2D(&description, NULL, &staging)));
		device.Get_Context()->CopyResource(staging, texture);
		D3D11_MAPPED_SUBRESOURCE mapped;
		CHECK(SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
		const unsigned char * middle = static_cast<const unsigned char *>(mapped.pData) + mapped.RowPitch * (screen / 2);
		for (unsigned x = 0; x < screen; ++x) {
			row[x] = middle[x * 4 + 1];
		}
		device.Get_Context()->Unmap(staging, 0);
		staging->Release();
		back_buffer->Release();
	};
	const unsigned inside = screen / 2 - 1;
	const unsigned outside = screen / 2;

	// A chain ending in the sharpen runs it after the upscale, on the screen's pixels, so it takes
	// the soft pair of pixels the upscale left further apart; before the upscale it would find a hard
	// edge it cannot move and leave 220 and 35 standing.
	const DX11PostEffect sharpen_only[] = { DX11_POST_SHARPEN };
	draw_through(sharpen_only, 1);
	printf("  edge sharpened on the screen: %u then %u (green)\n", row[inside], row[outside]);
	CHECK(row[inside] >= 228);
	CHECK(row[outside] <= 27);

	// The Sharpening option at nought leaves what the upscale drew.
	DX11Post_Set_Sharpen(0.0f);
	draw_through(sharpen_only, 1);
	printf("  edge with the sharpen at nought: %u then %u (green)\n", row[inside], row[outside]);
	CHECK(row[inside] >= 205 && row[inside] < 228);
	CHECK(row[outside] <= 50 && row[outside] > 27);
	DX11Post_Set_Sharpen(0.35f);

	draw_through(NULL, 0);
	printf("  edge: %u then %u (green)\n", row[inside], row[outside]);
	CHECK(row[inside] >= 205);
	CHECK(row[outside] <= 50);
	CHECK_EQ(row[screen / 4], 255);
	CHECK_EQ(row[screen * 3 / 4], 0);

	// The Upscaler option's Bilinear: the plain stretch's 191 and 64.
	DX11Post_Set_Upscaler(false);
	draw_through(NULL, 0);
	printf("  edge stretched bilinear: %u then %u (green)\n", row[inside], row[outside]);
	CHECK(row[inside] < 205);
	CHECK(row[outside] > 50);
	DX11Post_Set_Upscaler(true);

	placed->Release();
	indices->Release();
	backend.Shutdown();
	post.Shutdown();
	device.Release();
	DestroyWindow(window);
}

// The Ray Traced level's grid for rays in any direction: a tilted triangle and one aside binned, one
// left by an older pass ignored, and rays along the sun's depth and across it, short and long, from
// inside the grid and from outside it.  The sun's matrix is the identity, so the world is clip space.
// A program that fails to compile refuses the whole pass, so Light Bounces would draw nothing with the
// Denoiser off as well.
TEST(dx11backend_the_light_bounce_programs_compile)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	DX11RayBounceClass bounces;
	CHECK(bounces.Make(backend, device.Get_Device(), 64, 48));
	bounces.Release();
}

// A refused depth of field program leaves the option silently doing nothing.
TEST(dx11backend_the_depth_of_field_program_compiles)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	DX11PostProcessClass post;
	CHECK(post.Initialise(&device));
	std::vector<unsigned char> bytecode;
	CHECK(backend.Compile_Pixel_Program(post.Depth_Of_Field_Program_Source(), "dx11dof", bytecode));
	CHECK(!bytecode.empty());
}

TEST(dx11backend_the_ray_grid_finds_a_triangle_from_any_side)
{
	DX11DeviceClass device;
	device.Request_Debug_Layer();
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();
	ID3D11DeviceContext * context = device.Get_Context();
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	// Stream out fills from slot nought, so this pass is slots 0 to 69 (the tilted triangle again and
	// again, then the one aside) and the rest an older pass's: a length search that stops short of
	// the second group of 64 drops the triangle aside.  That one is a cut caster, its stamp negated,
	// its coordinates running 0 to 1 across from its first corner to its second, on a slice whose
	// left half is clear: a ray through it counts only past the middle.
	const unsigned slots = 200;
	const float stamp = 5.0f;
	std::vector<float> corners(slots * 12, 0.0f);
	std::vector<float> cut_coordinates(slots * 12, 0.0f);
	const float tilted[12] = { -0.3f, -0.3f, 0.3f, stamp, 0.3f, -0.3f, 0.5f, stamp, 0.0f, 0.3f, 0.7f, stamp };
	const float stale[12] = { 0.5f, 0.5f, 0.2f, 4.0f, 0.7f, 0.5f, 0.2f, 4.0f, 0.6f, 0.7f, 0.2f, 4.0f };
	const float aside[12] = { 0.7f, -0.8f, 0.1f, -stamp, 0.9f, -0.8f, 0.1f, -stamp, 0.8f, -0.6f, 0.9f, -stamp };
	const float aside_cut[12] = { 0.0f, 0.5f, 0.0f, 0.5f, 1.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f };
	for (unsigned slot = 0; slot < 69; ++slot) {
		memcpy(&corners[12 * slot], tilted, sizeof(tilted));
	}
	memcpy(&corners[12 * 69], aside, sizeof(aside));
	memcpy(&cut_coordinates[12 * 69], aside_cut, sizeof(aside_cut));
	memcpy(&corners[12 * 70], stale, sizeof(stale));
	D3D11_BUFFER_DESC description;
	memset(&description, 0, sizeof(description));
	description.ByteWidth = static_cast<UINT>(corners.size() * sizeof(float));
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	D3D11_SUBRESOURCE_DATA data;
	memset(&data, 0, sizeof(data));
	data.pSysMem = &corners[0];
	ID3D11Buffer * corner_buffer = NULL;
	CHECK(SUCCEEDED(d3d->CreateBuffer(&description, &data, &corner_buffer)));
	D3D11_SHADER_RESOURCE_VIEW_DESC read;
	memset(&read, 0, sizeof(read));
	read.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
	read.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
	read.Buffer.NumElements = slots * 3;
	ID3D11ShaderResourceView * corner_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateShaderResourceView(corner_buffer, &read, &corner_view)));
	data.pSysMem = &cut_coordinates[0];
	ID3D11Buffer * cut_buffer = NULL;
	CHECK(SUCCEEDED(d3d->CreateBuffer(&description, &data, &cut_buffer)));
	ID3D11ShaderResourceView * cut_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateShaderResourceView(cut_buffer, &read, &cut_view)));
	D3D11_TEXTURE2D_DESC alpha_description;
	memset(&alpha_description, 0, sizeof(alpha_description));
	alpha_description.Width = 4;
	alpha_description.Height = 1;
	alpha_description.MipLevels = 1;
	alpha_description.ArraySize = 1;
	alpha_description.Format = DXGI_FORMAT_R8_UNORM;
	alpha_description.SampleDesc.Count = 1;
	alpha_description.Usage = D3D11_USAGE_DEFAULT;
	alpha_description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	const unsigned char alpha_texels[4] = { 0, 0, 255, 255 };
	D3D11_SUBRESOURCE_DATA alpha_data;
	memset(&alpha_data, 0, sizeof(alpha_data));
	alpha_data.pSysMem = alpha_texels;
	alpha_data.SysMemPitch = sizeof(alpha_texels);
	ID3D11Texture2D * alpha_texture = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&alpha_description, &alpha_data, &alpha_texture)));
	ID3D11ShaderResourceView * alpha_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateShaderResourceView(alpha_texture, NULL, &alpha_view)));

	float identity[16];
	set_identity(identity);
	DX11RayGridClass grid;
	grid.Set_Cut(cut_view, alpha_view);
	grid.Build(backend, d3d, context, corner_view, 5, slots, identity);
	CHECK(grid.Built());

	// Origin and reach, then the way, and the answer expected.
	struct GridRay { float From[4]; float Way[4]; unsigned Hit; };
	const GridRay rays[] = {
		{ { 0.0f, -0.05f, 0.0f, 2.0f }, { 0.0f, 0.0f, 1.0f, 0.0f }, 1 },		// up through the tilted one
		{ { 0.0f, -0.05f, 0.0f, 0.4f }, { 0.0f, 0.0f, 1.0f, 0.0f }, 0 },		// stops short of it
		{ { -0.9f, 0.0f, 0.55f, 2.0f }, { 1.0f, 0.0f, 0.0f, 0.0f }, 1 },		// across the sun's depth
		{ { -0.9f, 0.0f, 0.55f, 0.5f }, { 1.0f, 0.0f, 0.0f, 0.0f }, 0 },
		{ { 0.0f, 0.0f, 0.95f, 1.0f }, { 0.0f, 0.0f, -1.0f, 0.0f }, 1 },		// down from above the grid
		{ { 0.6f, 0.6f, 0.0f, 2.0f }, { 0.0f, 0.0f, 1.0f, 0.0f }, 0 },		// the stale triangle only
		{ { -5.0f, 0.0f, 0.55f, 10.0f }, { 1.0f, 0.0f, 0.0f, 0.0f }, 1 },		// from far outside the grid
		{ { -0.6f, -0.6f, 0.0f, 3.0f }, { 0.6f, 0.6f, 0.8f, 0.0f }, 0 },		// crosses the plane outside the triangle
		{ { 0.0f, -0.2f, 0.0f, 3.0f }, { 0.1f, 0.3f, 1.0f, 0.0f }, 1 },		// slanted, inside it
		{ { 0.8f, -0.7f, 0.0f, 2.0f }, { 0.0f, 0.0f, 1.0f, 0.0f }, 0 },		// the one aside, a quarter across: clear
		{ { 0.86f, -0.78f, 0.0f, 2.0f }, { 0.0f, 0.0f, 1.0f, 0.0f }, 1 },		// three quarters across: solid
	};
	const unsigned ray_count = sizeof(rays) / sizeof(rays[0]);
	std::vector<float> packed;
	for (unsigned index = 0; index < ray_count; ++index) {
		packed.insert(packed.end(), rays[index].From, rays[index].From + 4);
		packed.insert(packed.end(), rays[index].Way, rays[index].Way + 4);
	}
	description.ByteWidth = static_cast<UINT>(packed.size() * sizeof(float));
	data.pSysMem = &packed[0];
	ID3D11Buffer * ray_buffer = NULL;
	CHECK(SUCCEEDED(d3d->CreateBuffer(&description, &data, &ray_buffer)));
	read.Buffer.NumElements = ray_count * 2;
	ID3D11ShaderResourceView * ray_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateShaderResourceView(ray_buffer, &read, &ray_view)));

	description.ByteWidth = ray_count * sizeof(unsigned);
	description.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
	ID3D11Buffer * result_buffer = NULL;
	CHECK(SUCCEEDED(d3d->CreateBuffer(&description, NULL, &result_buffer)));
	D3D11_UNORDERED_ACCESS_VIEW_DESC write;
	memset(&write, 0, sizeof(write));
	write.Format = DXGI_FORMAT_R32_UINT;
	write.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
	write.Buffer.NumElements = ray_count;
	ID3D11UnorderedAccessView * result_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateUnorderedAccessView(result_buffer, &write, &result_view)));

	const std::string source = DX11RayGridClass::Trace_Program()
		+ "Buffer<float4> Rays : register(t0);\n"
		  "RWBuffer<uint> Results : register(u0);\n"
		  "[numthreads(16, 1, 1)]\n"
		  "void main(uint3 id : SV_DispatchThreadID)\n"
		  "{\n"
		  "    uint count;\n"
		  "    Rays.GetDimensions(count);\n"
		  "    if (id.x * 2 >= count) return;\n"
		  "    float4 from = Rays[id.x * 2];\n"
		  "    float3 way = normalize(Rays[id.x * 2 + 1].xyz);\n"
		  "    Results[id.x] = ray_occluded(from.xyz, way, from.w) ? 1 : 0;\n"
		  "}\n";
	std::vector<unsigned char> code;
	CHECK(backend.Compile_Program(source, "raygrid test", "cs_5_0", code));
	ID3D11ComputeShader * program = NULL;
	CHECK(!code.empty() && SUCCEEDED(d3d->CreateComputeShader(&code[0], code.size(), NULL, &program)));

	const float no_ground[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	grid.Bind(context, NULL, no_ground);
	context->CSSetShaderResources(0, 1, &ray_view);
	context->CSSetUnorderedAccessViews(0, 1, &result_view, NULL);
	context->CSSetShader(program, NULL, 0);
	context->Dispatch(1, 1, 1);
	ID3D11ShaderResourceView * no_read = NULL;
	ID3D11UnorderedAccessView * no_write = NULL;
	context->CSSetShaderResources(0, 1, &no_read);
	context->CSSetUnorderedAccessViews(0, 1, &no_write, NULL);
	grid.Unbind(context);

	description.Usage = D3D11_USAGE_STAGING;
	description.BindFlags = 0;
	description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Buffer * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateBuffer(&description, NULL, &staging)));
	context->CopyResource(staging, result_buffer);
	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const unsigned * hits = static_cast<const unsigned *>(mapped.pData);
	for (unsigned index = 0; index < ray_count; ++index) {
		if (hits[index] != rays[index].Hit) {
			printf("  ray %u: hit %u, expected %u\n", index, hits[index], rays[index].Hit);
		}
		CHECK_EQ(hits[index], rays[index].Hit);
	}
	context->Unmap(staging, 0);

	// The nearest hit the bounce light walks: the same rays, its distance (-1 for none, 0 where only
	// a hit is asked for) and its normal against the ray, which has to face back along it.
	const float first_at[] = { 0.525f, -1.0f, 0.9f, -1.0f, 0.4f, -1.0f, 5.0f, -1.0f, 0.0f, -1.0f, 0.0f };
	CHECK_EQ(sizeof(first_at) / sizeof(first_at[0]), ray_count);
	description.ByteWidth = ray_count * 2 * sizeof(float);
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
	description.CPUAccessFlags = 0;
	ID3D11Buffer * first_buffer = NULL;
	CHECK(SUCCEEDED(d3d->CreateBuffer(&description, NULL, &first_buffer)));
	write.Format = DXGI_FORMAT_R32G32_FLOAT;
	ID3D11UnorderedAccessView * first_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateUnorderedAccessView(first_buffer, &write, &first_view)));
	const std::string first_source = DX11RayGridClass::First_Hit_Program()
		+ "Buffer<float4> Rays : register(t0);\n"
		  "RWBuffer<float2> Results : register(u0);\n"
		  "[numthreads(16, 1, 1)]\n"
		  "void main(uint3 id : SV_DispatchThreadID)\n"
		  "{\n"
		  "    uint count;\n"
		  "    Rays.GetDimensions(count);\n"
		  "    if (id.x * 2 >= count) return;\n"
		  "    float4 from = Rays[id.x * 2];\n"
		  "    float3 way = normalize(Rays[id.x * 2 + 1].xyz);\n"
		  "    float hit;\n"
		  "    float3 normal;\n"
		  "    bool found = ray_first_hit(from.xyz, way, from.w, hit, normal);\n"
		  "    Results[id.x] = found ? float2(hit, dot(normal, way)) : float2(-1.0, 0.0);\n"
		  "}\n";
	ID3D11ComputeShader * first_program = NULL;
	CHECK(backend.Compile_Program(first_source, "raygrid first hit test", "cs_5_0", code)
		&& SUCCEEDED(d3d->CreateComputeShader(&code[0], code.size(), NULL, &first_program)));
	grid.Bind(context, NULL, no_ground);
	context->CSSetShaderResources(0, 1, &ray_view);
	context->CSSetUnorderedAccessViews(0, 1, &first_view, NULL);
	context->CSSetShader(first_program, NULL, 0);
	context->Dispatch(1, 1, 1);
	context->CSSetShaderResources(0, 1, &no_read);
	context->CSSetUnorderedAccessViews(0, 1, &no_write, NULL);
	grid.Unbind(context);
	description.Usage = D3D11_USAGE_STAGING;
	description.BindFlags = 0;
	description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Buffer * first_staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateBuffer(&description, NULL, &first_staging)));
	context->CopyResource(first_staging, first_buffer);
	CHECK(SUCCEEDED(context->Map(first_staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const float * firsts = static_cast<const float *>(mapped.pData);
	for (unsigned index = 0; index < ray_count; ++index) {
		const float at = firsts[index * 2];
		const float facing = firsts[index * 2 + 1];
		if ((at >= 0.0f) != (rays[index].Hit == 1) || (first_at[index] > 0.0f && fabsf(at - first_at[index]) > 0.002f)) {
			printf("  first hit %u: at %.4f facing %.3f, expected %.4f\n", index, at, facing, first_at[index]);
		}
		CHECK_EQ(at >= 0.0f, rays[index].Hit == 1);
		if (first_at[index] > 0.0f) {
			CHECK_NEAR(at, first_at[index], 0.002f);
		}
		if (at >= 0.0f) {
			CHECK(facing < 0.0f);
		}
	}
	context->Unmap(first_staging, 0);
	first_staging->Release();
	first_program->Release();
	first_view->Release();
	first_buffer->Release();

	staging->Release();
	program->Release();
	result_view->Release();
	result_buffer->Release();
	ray_view->Release();
	ray_buffer->Release();
	grid.Release();
	alpha_view->Release();
	alpha_texture->Release();
	cut_view->Release();
	cut_buffer->Release();
	corner_view->Release();
	corner_buffer->Release();
	backend.Shutdown();
	device.Release();
}

// A number of Ray_Shadow_Report's: the one in front of the label.
static unsigned reported_number(const std::string & report, const char * label)
{
	const size_t at = report.find(label);
	CHECK(at != std::string::npos);
	const size_t digits = report.find_last_not_of("0123456789", at - 1) + 1;
	return (unsigned)strtoul(report.c_str() + digits, NULL, 10);
}

// Leaves and foliage are drawn ahead of the solid casters and once took every slot the Ray Traced
// level's triangles have, so no tank or building cast a shadow and nothing noticed the overflow.  One
// building over open ground, behind more cut triangles than there are slots: in the camera's reach
// the building's shadow has to come from the map, out of it the triangles must not take a slot.
TEST(dx11backend_a_flood_of_cut_casters_leaves_a_building_its_traced_shadow)
{
	static const unsigned TRIANGLE_SLOTS = 1u << 19;		// RAY_TRIANGLE_SLOTS
	static const unsigned FLOOD_QUADS = TRIANGLE_SLOTS / 2 + 1;
	static const unsigned SUN_MAP_SIZE = 256;
	static const unsigned LONGEST_WAIT_MS = 5000;
	static const float SUN_HALF_WIDTH = 2000.0f;
	static const float SUN_DEPTH = 4000.0f;
	static const float SUN_X = 0.6f;						// the way to the sun, in the world's x and z
	static const float SUN_Z = 0.8f;
	static const float CAMERA_HEIGHT = 300.0f;
	static const float CAMERA_NEAR = 1.0f;
	static const float CAMERA_FAR = 1000.0f;

	HWND window = CreateWindowExA(0, "STATIC", "dx11rays", WS_OVERLAPPED, 0, 0, TARGET_SIZE,
		TARGET_SIZE, NULL, NULL, GetModuleHandle(NULL), NULL);
	CHECK(window != NULL);
	DX11DeviceClass device;
	CHECK(device.Create(window, TARGET_SIZE, TARGET_SIZE));
	ID3D11Device * d3d = device.Get_Device();
	DX11PostProcessClass post;
	CHECK(post.Initialise(&device));
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	backend.Set_Ray_Traced_Shadows(true);

	// Flat quads by their middle, height and half width: the ground, the building's roof, a leaf in
	// the camera's reach and one far out of it.
	enum { GROUND, ROOF, LEAF_NEAR, LEAF_FAR, QUADS };
	const float quads[QUADS][3] = { { 0.0f, 0.0f, 300.0f }, { 100.0f, 100.0f, 100.0f }, { -200.0f, 10.0f, 1.0f },
		{ 1500.0f, 10.0f, 1.0f } };
	BackendVertex corners[QUADS * 4];
	for (unsigned index = 0; index < QUADS * 4; ++index) {
		const float * const quad = quads[index / 4];
		corners[index] = QUAD_VERTICES[index % 4];
		corners[index].Position[0] = quad[0] + corners[index].Position[0] * quad[2];
		corners[index].Position[1] *= quad[2];
		corners[index].Position[2] = quad[1];
	}
	ID3D11Buffer * vertices = NULL;
	CHECK(DX11Resource_Create_Vertex_Buffer(d3d, sizeof(corners), D3DPOOL_MANAGED, 0, corners, &vertices));
	std::vector<unsigned short> flood;
	flood.reserve(FLOOD_QUADS * 6);
	for (unsigned quad = 0; quad < FLOOD_QUADS; ++quad) {
		flood.insert(flood.end(), QUAD_INDICES, QUAD_INDICES + 6);
	}
	ID3D11Buffer * indices = NULL;
	CHECK(DX11Resource_Create_Index_Buffer(d3d, (unsigned)(flood.size() * sizeof(unsigned short)), D3DPOOL_MANAGED, 0,
		&flood[0], &indices));

	const unsigned white = 0xffffffff;
	D3D11_TEXTURE2D_DESC texture_description;
	memset(&texture_description, 0, sizeof(texture_description));
	texture_description.Width = 1;
	texture_description.Height = 1;
	texture_description.MipLevels = 1;
	texture_description.ArraySize = 1;
	texture_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	texture_description.SampleDesc.Count = 1;
	texture_description.Usage = D3D11_USAGE_IMMUTABLE;
	texture_description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	D3D11_SUBRESOURCE_DATA texture_data = { &white, sizeof(white), 0 };
	ID3D11Texture2D * texture = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&texture_description, &texture_data, &texture)));
	ID3D11ShaderResourceView * texture_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateShaderResourceView(texture, NULL, &texture_view)));

	float identity[16];
	set_identity(identity);
	float sun[16];
	set_identity(sun);
	sun[0] = SUN_Z / SUN_HALF_WIDTH;
	sun[8] = -SUN_X / SUN_HALF_WIDTH;
	sun[5] = 1.0f / SUN_HALF_WIDTH;
	sun[2] = -SUN_X / SUN_DEPTH;
	sun[10] = -SUN_Z / SUN_DEPTH;
	sun[14] = 0.5f;
	float camera[16];
	set_identity(camera);
	camera[14] = -CAMERA_HEIGHT;
	float lens[16];
	set_identity(lens);
	lens[10] = CAMERA_FAR / (CAMERA_NEAR - CAMERA_FAR);
	lens[11] = -1.0f;
	lens[14] = CAMERA_NEAR * lens[10];
	lens[15] = 0.0f;

	configure_unlit_pass_through(backend);
	const unsigned leaves[2] = { LEAF_NEAR, LEAF_FAR };
	const unsigned expected_triangles[2] = { TRIANGLE_SLOTS, 4 };	// out of reach: the ground's two and the roof's
	for (unsigned pass = 0; pass < 2; ++pass) {
		post.Begin_Frame();
		device.Set_Scene_View(post.Scene_View());
		backend.Begin_Scene();
		const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
		backend.Clear(true, true, black);
		backend.Set_Transform(D3DTS_VIEW, camera);
		backend.Set_Transform(D3DTS_PROJECTION, lens);
		backend.Set_Scene_View(camera);

		CHECK(backend.Begin_Shadow_Map(SUN_MAP_SIZE));
		backend.Set_Transform(D3DTS_VIEW, identity);
		backend.Set_Transform(D3DTS_PROJECTION, sun);
		backend.Set_Render_State(D3DRS_ZENABLE, D3DZB_TRUE);
		backend.Set_Render_State(D3DRS_ZWRITEENABLE, TRUE);
		backend.Set_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		backend.Set_Render_State(D3DRS_ALPHAREF, 0x60);
		backend.Set_Render_State(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
		backend.Set_Stream_Source(vertices, sizeof(BackendVertex), 0);
		backend.Set_Indices(indices, DXGI_FORMAT_R16_UINT);
		backend.Set_Texture(0, texture_view);
		backend.Set_Render_State(D3DRS_ALPHATESTENABLE, TRUE);
		// The ground first: with nothing but a leaf in it the 3D grid shrinks to the leaf, and binning
		// half a million triangles over all its cells takes the card seconds.
		CHECK(backend.Draw_Indexed_Triangles(6, 0, GROUND * 4));
		CHECK(backend.Draw_Indexed_Triangles((unsigned)flood.size(), 0, leaves[pass] * 4));
		backend.Set_Render_State(D3DRS_ALPHATESTENABLE, FALSE);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, ROOF * 4));
		backend.End_Shadow_Map();

		backend.Set_Transform(D3DTS_VIEW, camera);
		backend.Set_Transform(D3DTS_PROJECTION, lens);
		CHECK(backend.Draw_Indexed_Triangles(6, 0, GROUND * 4));
		CHECK(backend.Draw_Indexed_Triangles(6, 0, ROOF * 4));
		CHECK(backend.Trace_Ray_Shadows());

		// The counts come back a few frames late and nothing waits for them, so the test does.
		std::string report;
		for (unsigned waited = 0; waited < LONGEST_WAIT_MS; ++waited) {
			device.Get_Context()->Flush();
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
			report = backend.Ray_Shadow_Report();
			if (reported_number(report, " triangles streamed") == expected_triangles[pass]) {
				break;
			}
		}
		printf("  %s\n", report.c_str());
		CHECK_EQ(reported_number(report, " triangles streamed"), expected_triangles[pass]);
		CHECK(reported_number(report, " stopped by solid casters") > 0);
	}

	backend.Set_Texture(0, NULL);
	texture_view->Release();
	texture->Release();
	indices->Release();
	vertices->Release();
	backend.Shutdown();
	post.Shutdown();
	device.Release();
	DestroyWindow(window);
}

// The Ray Traced shadows' multiply under a multisampled scene.  A near triangle (depth 0.2) over far
// ground (0.9) with its edge across the pixels, the near side lit (1) and the far shadowed (0.25)
// in a one sample shade worked out from sample 0's depth, as the trace's is: every sample has to
// come out with its own surface's shade, the edge pixels' other samples included.
TEST(dx11backend_the_ray_traced_multiply_gives_each_msaa_sample_its_own_surfaces_shade)
{
	DX11DeviceClass device;
	device.Request_Debug_Layer();
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();
	ID3D11DeviceContext * context = device.Get_Context();
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	const unsigned size = 8;
	const unsigned sample_count = 4;
	const float near_depth = 0.2f;
	const float far_depth = 0.9f;
	const float lit = 1.0f;
	const float shadowed = 0.25f;
	UINT quality = 0;
	CHECK(SUCCEEDED(d3d->CheckMultisampleQualityLevels(DXGI_FORMAT_R32_FLOAT, sample_count, &quality)) && quality > 0);

	D3D11_TEXTURE2D_DESC description;
	memset(&description, 0, sizeof(description));
	description.Width = size;
	description.Height = size;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = DXGI_FORMAT_R32_FLOAT;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	// Each sample's depth, sample 0's, the shade, the multiply's samples.
	enum { SAMPLES, FIRST, SHADE, RESULT, TEXTURES };
	ID3D11Texture2D * textures[TEXTURES] = { NULL, NULL, NULL, NULL };
	ID3D11RenderTargetView * targets[TEXTURES] = { NULL, NULL, NULL, NULL };
	ID3D11ShaderResourceView * reads[TEXTURES] = { NULL, NULL, NULL, NULL };
	for (unsigned index = 0; index < TEXTURES; ++index) {
		D3D11_TEXTURE2D_DESC texture = description;
		texture.SampleDesc.Count = (index == SAMPLES || index == RESULT) ? sample_count : 1;
		CHECK(SUCCEEDED(d3d->CreateTexture2D(&texture, NULL, &textures[index]))
			&& SUCCEEDED(d3d->CreateRenderTargetView(textures[index], NULL, &targets[index]))
			&& SUCCEEDED(d3d->CreateShaderResourceView(textures[index], NULL, &reads[index])));
	}

	// A full screen triangle, and the near one: its long edge from the top right to below the
	// bottom left, through no pixel centre.
	const char * const vertex_source =
		"float4 main(uint id : SV_VertexID) : SV_Position\n"
		"{\n"
		"#ifdef NEAR\n"
		"    const float2 corners[3] = { float2(-1.0, 1.0), float2(1.1, 1.0), float2(-1.0, -1.3) };\n"
		"    return float4(corners[id], 0.0, 1.0);\n"
		"#else\n"
		"    float2 at = float2((id << 1) & 2, id & 2);\n"
		"    return float4(at * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n"
		"#endif\n"
		"}\n";
	const std::string near_source = std::string("#define NEAR\n") + vertex_source;
	char near_pixel[96];
	snprintf(near_pixel, sizeof(near_pixel), "float main() : SV_Target { return %.2f; }\n", near_depth);
	char shade_pixel[256];
	snprintf(shade_pixel, sizeof(shade_pixel),
		"Texture2D<float> First : register(t0);\n"
		"float main(float4 position : SV_Position) : SV_Target\n"
		"{ return First.Load(int3(position.xy, 0)) < 0.5 ? %.2f : %.2f; }\n", lit, shadowed);
	const char * const first_pixel =
		"Texture2DMS<float> Samples : register(t0);\n"
		"float main(float4 position : SV_Position) : SV_Target { return Samples.Load(int2(position.xy), 0); }\n";
	const char * const read_back =
		"Texture2DMS<float> Samples : register(t0);\n"
		"Texture2DMS<float> Result : register(t1);\n"
		"RWBuffer<float2> Out : register(u0);\n"
		"[numthreads(8, 8, 1)]\n"
		"void main(uint3 id : SV_DispatchThreadID)\n"
		"{\n"
		"    for (uint s = 0; s < 4; ++s)\n"
		"        Out[(id.y * 8 + id.x) * 4 + s] = float2(Samples.Load(id.xy, s), Result.Load(id.xy, s));\n"
		"}\n";
	std::vector<unsigned char> code;
	ID3D11VertexShader * full_screen = NULL;
	ID3D11VertexShader * near_corners = NULL;
	ID3D11PixelShader * near_program = NULL;
	ID3D11PixelShader * first_program = NULL;
	ID3D11PixelShader * shade_program = NULL;
	ID3D11PixelShader * multiply = NULL;
	ID3D11ComputeShader * reader = NULL;
	CHECK(backend.Compile_Program(vertex_source, "msaa test", "vs_5_0", code)
		&& SUCCEEDED(d3d->CreateVertexShader(&code[0], code.size(), NULL, &full_screen)));
	CHECK(backend.Compile_Program(near_source, "msaa test", "vs_5_0", code)
		&& SUCCEEDED(d3d->CreateVertexShader(&code[0], code.size(), NULL, &near_corners)));
	CHECK(backend.Compile_Program(near_pixel, "msaa test", "ps_5_0", code)
		&& SUCCEEDED(d3d->CreatePixelShader(&code[0], code.size(), NULL, &near_program)));
	CHECK(backend.Compile_Program(first_pixel, "msaa test", "ps_5_0", code)
		&& SUCCEEDED(d3d->CreatePixelShader(&code[0], code.size(), NULL, &first_program)));
	CHECK(backend.Compile_Program(shade_pixel, "msaa test", "ps_5_0", code)
		&& SUCCEEDED(d3d->CreatePixelShader(&code[0], code.size(), NULL, &shade_program)));
	CHECK(backend.Compile_Program(DX11BackendClass::Ray_Samples_Program(), "msaa test", "ps_5_0", code)
		&& SUCCEEDED(d3d->CreatePixelShader(&code[0], code.size(), NULL, &multiply)));
	CHECK(backend.Compile_Program(read_back, "msaa test", "cs_5_0", code)
		&& SUCCEEDED(d3d->CreateComputeShader(&code[0], code.size(), NULL, &reader)));

	D3D11_RASTERIZER_DESC rasterizer_description;
	memset(&rasterizer_description, 0, sizeof(rasterizer_description));
	rasterizer_description.FillMode = D3D11_FILL_SOLID;
	rasterizer_description.CullMode = D3D11_CULL_NONE;
	rasterizer_description.MultisampleEnable = TRUE;
	ID3D11RasterizerState * rasterizer = NULL;
	CHECK(SUCCEEDED(d3d->CreateRasterizerState(&rasterizer_description, &rasterizer)));
	D3D11_VIEWPORT viewport = { 0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f };
	context->RSSetViewports(1, &viewport);
	context->RSSetState(rasterizer);
	context->IASetInputLayout(NULL);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->OMSetBlendState(NULL, NULL, 0xffffffff);
	context->OMSetDepthStencilState(NULL, 0);
	ID3D11ShaderResourceView * const no_reads[3] = { NULL, NULL, NULL };

	const float far_colour[4] = { far_depth, far_depth, far_depth, far_depth };
	context->ClearRenderTargetView(targets[SAMPLES], far_colour);
	context->OMSetRenderTargets(1, &targets[SAMPLES], NULL);
	context->VSSetShader(near_corners, NULL, 0);
	context->PSSetShader(near_program, NULL, 0);
	context->Draw(3, 0);

	context->VSSetShader(full_screen, NULL, 0);
	context->OMSetRenderTargets(1, &targets[FIRST], NULL);
	context->PSSetShader(first_program, NULL, 0);
	context->PSSetShaderResources(0, 1, &reads[SAMPLES]);
	context->Draw(3, 0);
	context->PSSetShaderResources(0, 1, no_reads);

	context->OMSetRenderTargets(1, &targets[SHADE], NULL);
	context->PSSetShader(shade_program, NULL, 0);
	context->PSSetShaderResources(0, 1, &reads[FIRST]);
	context->Draw(3, 0);
	context->PSSetShaderResources(0, 1, no_reads);

	context->OMSetRenderTargets(1, &targets[RESULT], NULL);
	context->PSSetShader(multiply, NULL, 0);
	ID3D11ShaderResourceView * const multiply_reads[3] = { reads[SHADE], reads[FIRST], reads[SAMPLES] };
	context->PSSetShaderResources(0, 3, multiply_reads);
	context->Draw(3, 0);
	context->PSSetShaderResources(0, 3, no_reads);
	ID3D11RenderTargetView * const no_target = NULL;
	context->OMSetRenderTargets(1, &no_target, NULL);

	const unsigned values = size * size * sample_count;
	D3D11_BUFFER_DESC buffer;
	memset(&buffer, 0, sizeof(buffer));
	buffer.ByteWidth = values * 2 * sizeof(float);
	buffer.Usage = D3D11_USAGE_DEFAULT;
	buffer.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
	ID3D11Buffer * out_buffer = NULL;
	CHECK(SUCCEEDED(d3d->CreateBuffer(&buffer, NULL, &out_buffer)));
	D3D11_UNORDERED_ACCESS_VIEW_DESC write;
	memset(&write, 0, sizeof(write));
	write.Format = DXGI_FORMAT_R32G32_FLOAT;
	write.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
	write.Buffer.NumElements = values;
	ID3D11UnorderedAccessView * out_view = NULL;
	CHECK(SUCCEEDED(d3d->CreateUnorderedAccessView(out_buffer, &write, &out_view)));
	ID3D11ShaderResourceView * const read_back_reads[2] = { reads[SAMPLES], reads[RESULT] };
	context->CSSetShaderResources(0, 2, read_back_reads);
	context->CSSetUnorderedAccessViews(0, 1, &out_view, NULL);
	context->CSSetShader(reader, NULL, 0);
	context->Dispatch(1, 1, 1);
	ID3D11UnorderedAccessView * const no_write = NULL;
	context->CSSetUnorderedAccessViews(0, 1, &no_write, NULL);
	context->CSSetShaderResources(0, 2, no_reads);

	buffer.Usage = D3D11_USAGE_STAGING;
	buffer.BindFlags = 0;
	buffer.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Buffer * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateBuffer(&buffer, NULL, &staging)));
	context->CopyResource(staging, out_buffer);
	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));
	const float * read = static_cast<const float *>(mapped.pData);
	unsigned wrong = 0;
	unsigned against_their_pixel = 0;	// samples on the other surface from their pixel's sample 0
	for (unsigned pixel = 0; pixel < size * size; ++pixel) {
		const bool pixel_near = read[pixel * sample_count * 2] < 0.5f;
		for (unsigned sample = 0; sample < sample_count; ++sample) {
			const float own = read[(pixel * sample_count + sample) * 2];
			const float shade = read[(pixel * sample_count + sample) * 2 + 1];
			const bool sample_near = own < 0.5f;
			const float wanted = sample_near ? lit : shadowed;
			if (fabsf(shade - wanted) > 0.001f) {
				printf("  pixel %u,%u sample %u: depth %.2f shade %.2f, wanted %.2f\n",
					pixel % size, pixel / size, sample, own, shade, wanted);
				++wrong;
			}
			if (sample_near != pixel_near) {
				++against_their_pixel;
			}
		}
	}
	context->Unmap(staging, 0);
	CHECK_EQ(wrong, 0u);
	CHECK(against_their_pixel > 0);

	staging->Release();
	out_view->Release();
	out_buffer->Release();
	rasterizer->Release();
	reader->Release();
	multiply->Release();
	shade_program->Release();
	first_program->Release();
	near_program->Release();
	near_corners->Release();
	full_screen->Release();
	for (unsigned index = 0; index < TEXTURES; ++index) {
		reads[index]->Release();
		targets[index]->Release();
		textures[index]->Release();
	}
	backend.Shutdown();
	device.Release();
}

// Row vector times a row-major matrix, as the programs' mul(float4, row_major) reads it.
static void motion_transform(const double in[4], const double matrix[16], double out[4])
{
	for (int column = 0; column < 4; ++column) {
		out[column] = in[0] * matrix[column] + in[1] * matrix[4 + column] + in[2] * matrix[8 + column] + in[3] * matrix[12 + column];
	}
}

static void motion_multiply(const double a[16], const double b[16], double out[16])
{
	for (int row = 0; row < 4; ++row) {
		motion_transform(&a[row * 4], b, &out[row * 4]);
	}
}

// Gauss-Jordan with partial pivoting; the test's matrices are all well conditioned.
static void motion_invert(const double matrix[16], double out[16])
{
	double work[4][8];
	for (int row = 0; row < 4; ++row) {
		for (int column = 0; column < 4; ++column) {
			work[row][column] = matrix[row * 4 + column];
			work[row][column + 4] = (row == column) ? 1.0 : 0.0;
		}
	}
	for (int pivot = 0; pivot < 4; ++pivot) {
		int best = pivot;
		for (int row = pivot + 1; row < 4; ++row) {
			if (fabs(work[row][pivot]) > fabs(work[best][pivot])) {
				best = row;
			}
		}
		for (int column = 0; column < 8; ++column) {
			const double held = work[pivot][column];
			work[pivot][column] = work[best][column];
			work[best][column] = held;
		}
		const double scale = 1.0 / work[pivot][pivot];
		for (int column = 0; column < 8; ++column) {
			work[pivot][column] *= scale;
		}
		for (int row = 0; row < 4; ++row) {
			if (row != pivot) {
				const double factor = work[row][pivot];
				for (int column = 0; column < 8; ++column) {
					work[row][column] -= factor * work[pivot][column];
				}
			}
		}
	}
	for (int row = 0; row < 4; ++row) {
		for (int column = 0; column < 4; ++column) {
			out[row * 4 + column] = work[row][column + 4];
		}
	}
}

// A camera at (x, y, z) looking down +z, under a left-handed perspective projection.
static void motion_camera(double x, double y, double z, const double projection[16], double clip_from_world[16])
{
	const double view[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -x, -y, -z, 1 };
	motion_multiply(view, projection, clip_from_world);
}

static void motion_pixel(const double clip[4], double width, double height, double pixel[2])
{
	pixel[0] = (clip[0] / clip[3] * 0.5 + 0.5) * width;
	pixel[1] = (0.5 - clip[1] / clip[3] * 0.5) * height;
}

TEST(dx11backend_the_motion_vectors_are_where_a_pixels_surface_stood_a_frame_ago)
{
	DX11DeviceClass device;
	device.Request_Debug_Layer();
	CHECK(device.Create_Offscreen());
	ID3D11Device * d3d = device.Get_Device();
	ID3D11DeviceContext * context = device.Get_Context();
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));

	const unsigned width = 16;
	const unsigned height = 8;
	const double near_plane = 10.0;
	const double far_plane = 1000.0;
	const double depth_scale = far_plane / (far_plane - near_plane);
	const double projection[16] = {
		1.2, 0, 0, 0, 0, 2.4, 0, 0, 0, 0, depth_scale, 1, 0, 0, -near_plane * depth_scale, 0 };
	// A slope going away up the screen, so the vectors differ pixel by pixel: the eye distance runs
	// from 80 at the bottom row to 290 at the top.
	std::vector<float> depth(width * height);
	for (unsigned y = 0; y < height; ++y) {
		const double eye_distance = 80.0 + 30.0 * (height - 1 - y);
		for (unsigned x = 0; x < width; ++x) {
			depth[y * width + x] = static_cast<float>(depth_scale - near_plane * depth_scale / eye_distance);
		}
	}
	D3D11_TEXTURE2D_DESC description;
	memset(&description, 0, sizeof(description));
	description.Width = width;
	description.Height = height;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = DXGI_FORMAT_R32_FLOAT;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	D3D11_SUBRESOURCE_DATA initial = { &depth[0], width * sizeof(float), 0 };
	ID3D11Texture2D * depth_texture = NULL;
	ID3D11ShaderResourceView * depth_read = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&description, &initial, &depth_texture))
		&& SUCCEEDED(d3d->CreateShaderResourceView(depth_texture, NULL, &depth_read)));

	// The camera panned right and up and came forward since the last frame; this frame's depth was
	// drawn with a jitter of a third of a pixel right and a quarter down.
	const double jitter_x = 2.0 * (1.0 / 3.0) / width;
	const double jitter_y = -2.0 * 0.25 / height;
	double jittered_projection[16];
	memcpy(jittered_projection, projection, sizeof(jittered_projection));
	jittered_projection[8] += jitter_x;
	jittered_projection[9] += jitter_y;
	double now[16], now_jittered[16], before[16], world_from_clip[16];
	motion_camera(6.0, 4.0, 0.0, projection, now);
	motion_camera(6.0, 4.0, 0.0, jittered_projection, now_jittered);
	motion_camera(0.0, 0.0, -15.0, projection, before);
	motion_invert(now_jittered, world_from_clip);
	DX11MotionClass::Constants block;
	memset(&block, 0, sizeof(block));
	for (int index = 0; index < 16; ++index) {
		block.WorldFromClip[index] = static_cast<float>(world_from_clip[index]);
		block.ClipFromWorld[index] = static_cast<float>(now[index]);
		block.PreviousClipFromWorld[index] = static_cast<float>(before[index]);
	}
	block.Screen[0] = static_cast<float>(width);
	block.Screen[1] = static_cast<float>(height);
	block.Screen[2] = 1.0f / width;
	block.Screen[3] = 1.0f / height;

	DX11MotionClass motion;
	ID3D11ShaderResourceView * vectors = motion.Compute(backend, d3d, context, depth_read, width, height, block);
	CHECK(vectors != NULL);
	ID3D11Resource * vector_texture = NULL;
	vectors->GetResource(&vector_texture);
	D3D11_TEXTURE2D_DESC staging_description;
	memset(&staging_description, 0, sizeof(staging_description));
	staging_description.Width = width;
	staging_description.Height = height;
	staging_description.MipLevels = 1;
	staging_description.ArraySize = 1;
	staging_description.Format = DXGI_FORMAT_R16G16_FLOAT;
	staging_description.SampleDesc.Count = 1;
	staging_description.Usage = D3D11_USAGE_STAGING;
	staging_description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D * staging = NULL;
	CHECK(SUCCEEDED(d3d->CreateTexture2D(&staging_description, NULL, &staging)));
	context->CopyResource(staging, vector_texture);
	D3D11_MAPPED_SUBRESOURCE mapped;
	CHECK(SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)));

	// Each pixel's surface found the same way on the CPU: through the jittered camera to the world,
	// then into both cameras without it.  Half floats keep about a thousandth of a pixel here.
	double widest_error = 0.0;
	double shortest = 1e9;
	double longest = 0.0;
	for (unsigned y = 0; y < height; ++y) {
		const unsigned short * row = reinterpret_cast<const unsigned short *>(
			static_cast<const unsigned char *>(mapped.pData) + y * mapped.RowPitch);
		for (unsigned x = 0; x < width; ++x) {
			const double ndc[4] = { (x + 0.5) / width * 2.0 - 1.0, 1.0 - (y + 0.5) / height * 2.0, depth[y * width + x], 1.0 };
			double world[4];
			motion_transform(ndc, world_from_clip, world);
			for (int axis = 0; axis < 4; ++axis) {
				world[axis] /= world[3];
			}
			double clip_now[4], clip_before[4], pixel_now[2], pixel_before[2];
			motion_transform(world, now, clip_now);
			motion_transform(world, before, clip_before);
			motion_pixel(clip_now, width, height, pixel_now);
			motion_pixel(clip_before, width, height, pixel_before);
			const double expected[2] = { pixel_before[0] - pixel_now[0], pixel_before[1] - pixel_now[1] };
			const double read[2] = { half_to_float(row[x * 2]), half_to_float(row[x * 2 + 1]) };
			widest_error = fmax(widest_error, fmax(fabs(read[0] - expected[0]), fabs(read[1] - expected[1])));
			const double length = sqrt(expected[0] * expected[0] + expected[1] * expected[1]);
			shortest = fmin(shortest, length);
			longest = fmax(longest, length);
		}
	}
	context->Unmap(staging, 0);
	printf("    motion vectors %.2f to %.2f pixels long, widest error %.4f\n", shortest, longest, widest_error);
	CHECK(longest > shortest + 1.0);
	CHECK(widest_error < 0.01);

	staging->Release();
	vector_texture->Release();
	depth_read->Release();
	depth_texture->Release();
	motion.Release();
	backend.Shutdown();
	device.Release();
}

TEST(dx11backend_the_camera_jitter_fills_the_pixel_round_its_centre)
{
	double sum[2] = { 0.0, 0.0 };
	for (unsigned frame = 0; frame < 8; ++frame) {
		float x = 0.0f;
		float y = 0.0f;
		Direct3D11_Jitter_Offset(frame, x, y);
		CHECK(x > -0.5f && x < 0.5f && y > -0.5f && y < 0.5f);
		for (unsigned other = 0; other < frame; ++other) {
			float other_x = 0.0f;
			float other_y = 0.0f;
			Direct3D11_Jitter_Offset(other, other_x, other_y);
			CHECK(other_x != x || other_y != y);
		}
		sum[0] += x;
		sum[1] += y;
	}
	// The eight steps of the cycle centre on the pixel within a sixteenth of it.
	CHECK(fabs(sum[0] / 8.0) < 0.0625 && fabs(sum[1] / 8.0) < 0.0625);
	float again_x = 0.0f, again_y = 0.0f, first_x = 0.0f, first_y = 0.0f;
	Direct3D11_Jitter_Offset(0, first_x, first_y);
	Direct3D11_Jitter_Offset(8, again_x, again_y);
	CHECK(first_x == again_x && first_y == again_y);
}

TEST(dx11backend_the_jitter_moves_a_right_handed_scene_the_way_it_says)
{
	DX11DeviceClass device;
	CHECK(device.Create_Offscreen());
	DX11BackendClass backend;
	CHECK(backend.Initialise(&device));
	backend.Set_Camera_Jitter(true);
	backend.Open_Frame();
	float pixels[2] = { 0.0f, 0.0f };
	CHECK(backend.Camera_Jitter(pixels));
	CHECK(pixels[0] != 0.0f || pixels[1] != 0.0f);

	// W3D's projection: right handed, the camera looking down -z, so [11] is -1.
	const float near_plane = 10.0f;
	const float far_plane = 1000.0f;
	const float projection[16] = { 1.2f, 0, 0, 0, 0, 2.4f, 0, 0, 0, 0, far_plane / (near_plane - far_plane), -1,
		0, 0, near_plane * far_plane / (near_plane - far_plane), 0 };
	float view[16];
	set_identity(view);
	backend.Set_Transform(D3DTS_PROJECTION, projection);
	backend.Set_Scene_View(view);
	float world_from_clip[16];
	CHECK(backend.Scene_World_From_Clip(world_from_clip));

	// The point on the camera's axis 100 out must sit where the jitter says it was drawn: the pixel
	// centre moved by the reported pixels, right and down.
	const double width = static_cast<double>(device.Get_Scene_Width());
	const double height = static_cast<double>(device.Get_Scene_Height());
	const double depth = (-100.0 * projection[10] + projection[14]) / 100.0;
	const double drawn[4] = { 2.0 * pixels[0] / width, -2.0 * pixels[1] / height, depth, 1.0 };
	double inverse[16];
	for (int index = 0; index < 16; ++index) {
		inverse[index] = world_from_clip[index];
	}
	double world[4];
	motion_transform(drawn, inverse, world);
	CHECK(fabs(world[0] / world[3]) < 0.01 && fabs(world[1] / world[3]) < 0.01);
	CHECK(fabs(world[2] / world[3] + 100.0) < 0.5);

	backend.Shutdown();
	device.Release();
}
