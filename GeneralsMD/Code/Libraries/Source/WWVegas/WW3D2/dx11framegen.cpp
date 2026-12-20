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

#include "dx11framegen.h"
#include "dx11device.h"

#include <d3dcommon.h>
#include <windows.h>
#include <string.h>

typedef HRESULT (WINAPI *D3DCompileFunction)(LPCVOID source_data, SIZE_T source_size,
	LPCSTR source_name, const D3D_SHADER_MACRO * defines, ID3DInclude * include,
	LPCSTR entry_point, LPCSTR target, UINT flags1, UINT flags2, ID3DBlob ** code,
	ID3DBlob ** error_messages);

static const char * const COMPILER_MODULE = "d3dcompiler_47.dll";
static const unsigned FULL_SCREEN_TRIANGLE = 3;
// The new frame's share of the way from the earlier one: the picture shown half way between.
static const float BETWEEN_SHARE = 0.5f;

// The vertex half makes a triangle over the screen out of SV_VertexID alone, as the post chain's.
// The pixel half: wherever the finished frame differs from its own world by more than half a level,
// that is the interface, taken as it is.  Everywhere else the world, this frame's moved back along
// its motion by the share, or the earlier frame's moved forward where this one's lands off the screen.
static const char * const PROGRAM_SOURCE =
	"struct VertexOutput\n"
	"{\n"
	"    float4 Position : SV_POSITION;\n"
	"    float2 Texture : TEXCOORD0;\n"
	"};\n"
	"\n"
	"VertexOutput vertex_main(uint id : SV_VertexID)\n"
	"{\n"
	"    VertexOutput output;\n"
	"    output.Texture = float2((id << 1) & 2, id & 2);\n"
	"    output.Position = float4(output.Texture * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n"
	"    return output;\n"
	"}\n"
	"\n"
	"Texture2D Newer : register(t0);\n"
	"Texture2D Earlier : register(t1);\n"
	"Texture2D Motion : register(t2);\n"
	"Texture2D Finished : register(t3);\n"
	"SamplerState Nearest : register(s0);\n"
	"SamplerState Bilinear : register(s1);\n"
	"\n"
	"cbuffer FrameGenConstants : register(b0)\n"
	"{\n"
	"    float4 MotionToCoordinates;\n"
	"};\n"
	"\n"
	"static const float INTERFACE_STEP = 0.5 / 255.0;\n"
	"\n"
	"float4 pixel_main(VertexOutput input) : SV_Target\n"
	"{\n"
	"    const float2 here = input.Texture;\n"
	"    const float4 finished = Finished.SampleLevel(Nearest, here, 0.0);\n"
	"    const float3 world = Newer.SampleLevel(Nearest, here, 0.0).rgb;\n"
	"    if (any(abs(finished.rgb - world) > INTERFACE_STEP)) {\n"
	"        return finished;\n"
	"    }\n"
	"    const float2 travel = Motion.SampleLevel(Nearest, here, 0.0).xy * MotionToCoordinates.xy;\n"
	"    const float2 from_newer = here - travel * MotionToCoordinates.z;\n"
	"    if (all(from_newer == saturate(from_newer))) {\n"
	"        return float4(Newer.SampleLevel(Bilinear, from_newer, 0.0).rgb, 1.0);\n"
	"    }\n"
	"    const float2 from_earlier = here + travel * (1.0 - MotionToCoordinates.z);\n"
	"    return float4(Earlier.SampleLevel(Bilinear, from_earlier, 0.0).rgb, 1.0);\n"
	"}\n";

template <class Interface>
static void release_interface(Interface *& object)
{
	if (object != NULL) {
		object->Release();
		object = NULL;
	}
}

static D3DCompileFunction compiler_function()
{
	static D3DCompileFunction compiler = NULL;
	static bool attempted = false;
	if (!attempted) {
		attempted = true;
		HMODULE module = LoadLibraryA(COMPILER_MODULE);
		if (module != NULL) {
			compiler = reinterpret_cast<D3DCompileFunction>(GetProcAddress(module, "D3DCompile"));
		}
	}
	return compiler;
}

static ID3DBlob * compile(const char * entry_point, const char * profile)
{
	D3DCompileFunction compiler = compiler_function();
	if (compiler == NULL) {
		return NULL;
	}
	ID3DBlob * code = NULL;
	ID3DBlob * errors = NULL;
	const HRESULT result = compiler(PROGRAM_SOURCE, strlen(PROGRAM_SOURCE), "dx11framegen",
		NULL, NULL, entry_point, profile, 0, 0, &code, &errors);
	release_interface(errors);
	if (FAILED(result)) {
		release_interface(code);
	}
	return code;
}

DX11FrameGenClass::DX11FrameGenClass() :
	NewestWorld(0),
	KeptWorlds(0),
	Width(0),
	Height(0),
	VertexShader(NULL),
	PixelShader(NULL),
	PointSampler(NULL),
	LinearSampler(NULL),
	Constants(NULL),
	Rasterizer(NULL),
	NoDepth(NULL),
	NoBlend(NULL),
	ProgramsTried(false)
{
	memset(Worlds, 0, sizeof(Worlds));
	memset(&Finished, 0, sizeof(Finished));
}

DX11FrameGenClass::~DX11FrameGenClass()
{
	Release();
}

void DX11FrameGenClass::Release_Surface(Surface & surface)
{
	release_interface(surface.View);
	release_interface(surface.Texture);
}

void DX11FrameGenClass::Release()
{
	for (unsigned index = 0; index < 2; ++index) {
		Release_Surface(Worlds[index]);
	}
	Release_Surface(Finished);
	release_interface(VertexShader);
	release_interface(PixelShader);
	release_interface(PointSampler);
	release_interface(LinearSampler);
	release_interface(Constants);
	release_interface(Rasterizer);
	release_interface(NoDepth);
	release_interface(NoBlend);
	ProgramsTried = false;
	Width = 0;
	Height = 0;
	KeptWorlds = 0;
}

bool DX11FrameGenClass::Create_Programs(ID3D11Device * device)
{
	if (ProgramsTried) {
		return PixelShader != NULL;
	}
	ProgramsTried = true;

	ID3DBlob * vertex = compile("vertex_main", "vs_4_0");
	ID3DBlob * pixel = compile("pixel_main", "ps_4_0");
	bool made = vertex != NULL && pixel != NULL
		&& SUCCEEDED(device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(),
			NULL, &VertexShader))
		&& SUCCEEDED(device->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(),
			NULL, &PixelShader));
	release_interface(vertex);
	release_interface(pixel);

	D3D11_SAMPLER_DESC sampler;
	ZeroMemory(&sampler, sizeof(sampler));
	sampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
	sampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
	sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
	sampler.MaxLOD = D3D11_FLOAT32_MAX;
	sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
	made = made && SUCCEEDED(device->CreateSamplerState(&sampler, &PointSampler));
	sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	made = made && SUCCEEDED(device->CreateSamplerState(&sampler, &LinearSampler));

	D3D11_BUFFER_DESC constants;
	ZeroMemory(&constants, sizeof(constants));
	constants.ByteWidth = 4 * sizeof(float);
	constants.Usage = D3D11_USAGE_DEFAULT;
	constants.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	made = made && SUCCEEDED(device->CreateBuffer(&constants, NULL, &Constants));

	D3D11_RASTERIZER_DESC rasterizer;
	ZeroMemory(&rasterizer, sizeof(rasterizer));
	rasterizer.FillMode = D3D11_FILL_SOLID;
	rasterizer.CullMode = D3D11_CULL_NONE;
	rasterizer.DepthClipEnable = TRUE;
	made = made && SUCCEEDED(device->CreateRasterizerState(&rasterizer, &Rasterizer));

	D3D11_DEPTH_STENCIL_DESC depth;
	ZeroMemory(&depth, sizeof(depth));
	made = made && SUCCEEDED(device->CreateDepthStencilState(&depth, &NoDepth));

	D3D11_BLEND_DESC blend;
	ZeroMemory(&blend, sizeof(blend));
	blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	made = made && SUCCEEDED(device->CreateBlendState(&blend, &NoBlend));

	if (!made) {
		release_interface(PixelShader);
	}
	return made;
}

// Three textures of the back buffer's size and format, made again when it changes.
bool DX11FrameGenClass::Fit(DX11DeviceClass & device, ID3D11Texture2D * back_buffer)
{
	D3D11_TEXTURE2D_DESC description;
	back_buffer->GetDesc(&description);
	if (description.Width == Width && description.Height == Height && Finished.View != NULL) {
		return true;
	}
	for (unsigned index = 0; index < 2; ++index) {
		Release_Surface(Worlds[index]);
	}
	Release_Surface(Finished);
	KeptWorlds = 0;
	Width = description.Width;
	Height = description.Height;

	description.MipLevels = 1;
	description.ArraySize = 1;
	description.SampleDesc.Count = 1;
	description.SampleDesc.Quality = 0;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	description.CPUAccessFlags = 0;
	description.MiscFlags = 0;
	Surface * surfaces[] = { &Worlds[0], &Worlds[1], &Finished };
	for (unsigned index = 0; index < sizeof(surfaces) / sizeof(surfaces[0]); ++index) {
		Surface & surface = *surfaces[index];
		if (FAILED(device.Get_Device()->CreateTexture2D(&description, NULL, &surface.Texture))
				|| FAILED(device.Get_Device()->CreateShaderResourceView(surface.Texture, NULL,
					&surface.View))) {
			Width = 0;
			Height = 0;
			return false;
		}
	}
	return true;
}

static ID3D11Texture2D * back_buffer_of(DX11DeviceClass & device)
{
	ID3D11RenderTargetView * view = device.Get_Back_Buffer_View();
	if (view == NULL) {
		return NULL;
	}
	ID3D11Resource * resource = NULL;
	view->GetResource(&resource);
	return static_cast<ID3D11Texture2D *>(resource);
}

bool DX11FrameGenClass::Keep_World(DX11DeviceClass & device)
{
	ID3D11Texture2D * back_buffer = back_buffer_of(device);
	if (back_buffer == NULL) {
		return false;
	}
	const bool fitted = Fit(device, back_buffer);
	if (fitted) {
		NewestWorld ^= 1;
		device.Get_Context()->CopyResource(Worlds[NewestWorld].Texture, back_buffer);
		KeptWorlds = (KeptWorlds < 2) ? KeptWorlds + 1 : 2;
	}
	back_buffer->Release();
	return fitted;
}

bool DX11FrameGenClass::Draw_Between(DX11DeviceClass & device, ID3D11ShaderResourceView * motion)
{
	if (!Has_Pair() || motion == NULL || !Create_Programs(device.Get_Device())) {
		return false;
	}
	ID3D11Texture2D * back_buffer = back_buffer_of(device);
	if (back_buffer == NULL) {
		return false;
	}
	ID3D11DeviceContext * context = device.Get_Context();
	context->CopyResource(Finished.Texture, back_buffer);
	back_buffer->Release();

	ID3D11Resource * motion_resource = NULL;
	motion->GetResource(&motion_resource);
	D3D11_TEXTURE2D_DESC motion_size;
	static_cast<ID3D11Texture2D *>(motion_resource)->GetDesc(&motion_size);
	motion_resource->Release();
	const float motion_to_coordinates[4] = { 1.0f / motion_size.Width, 1.0f / motion_size.Height,
		BETWEEN_SHARE, 0.0f };
	context->UpdateSubresource(Constants, 0, NULL, motion_to_coordinates, 0, 0);

	ID3D11RenderTargetView * target = device.Get_Back_Buffer_View();
	context->OMSetRenderTargets(1, &target, NULL);
	const float blend_factor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	context->OMSetBlendState(NoBlend, blend_factor, 0xffffffff);
	context->OMSetDepthStencilState(NoDepth, 0);
	D3D11_VIEWPORT viewport = { 0.0f, 0.0f, (float)Width, (float)Height, 0.0f, 1.0f };
	context->RSSetViewports(1, &viewport);
	context->RSSetState(Rasterizer);
	context->IASetInputLayout(NULL);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(VertexShader, NULL, 0);
	context->GSSetShader(NULL, NULL, 0);
	context->PSSetShader(PixelShader, NULL, 0);
	context->PSSetConstantBuffers(0, 1, &Constants);
	ID3D11SamplerState * samplers[2] = { PointSampler, LinearSampler };
	context->PSSetSamplers(0, 2, samplers);
	ID3D11ShaderResourceView * views[4] = { Worlds[NewestWorld].View, Worlds[NewestWorld ^ 1].View,
		motion, Finished.View };
	context->PSSetShaderResources(0, 4, views);
	context->Draw(FULL_SCREEN_TRIANGLE, 0);

	ID3D11ShaderResourceView * none[4] = { NULL, NULL, NULL, NULL };
	context->PSSetShaderResources(0, 4, none);
	return true;
}

void DX11FrameGenClass::Put_Back(DX11DeviceClass & device)
{
	ID3D11Texture2D * back_buffer = back_buffer_of(device);
	if (back_buffer != NULL) {
		device.Get_Context()->CopyResource(back_buffer, Finished.Texture);
		back_buffer->Release();
	}
}
