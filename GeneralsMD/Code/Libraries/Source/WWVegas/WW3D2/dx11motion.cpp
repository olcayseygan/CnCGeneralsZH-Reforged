/*
** The scene's motion vectors and the camera jitter's sequence (dx11motion.h).
**
** Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
*/

#include "dx11motion.h"
#include "dx11backend.h"

#include <string.h>
#include <vector>

static const unsigned JITTER_FRAMES = 8;

// A pixel's depth back to the world through the camera it was drawn with, then into both cameras
// without the jitter: the difference is the camera's motion alone, so a still camera gives nought
// whatever the jitter did.
static const char MOTION_PROGRAM[] =
	"cbuffer Motion : register(b0)\n"
	"{\n"
	"    row_major float4x4 MoWorldFromClip;\n"
	"    row_major float4x4 MoClipFromWorld;\n"
	"    row_major float4x4 MoPreviousClipFromWorld;\n"
	"    float4 MoScreen;\n"
	"};\n"
	"Texture2D<float> MoDepth : register(t0);\n"
	"RWTexture2D<float2> MoVectors : register(u0);\n"
	"float2 mo_pixel(float4 clip)\n"
	"{\n"
	"    float2 ndc = clip.xy / clip.w;\n"
	"    return float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * MoScreen.xy;\n"
	"}\n"
	"[numthreads(8, 8, 1)]\n"
	"void main(uint3 id : SV_DispatchThreadID)\n"
	"{\n"
	"    if (id.x >= (uint)MoScreen.x || id.y >= (uint)MoScreen.y) return;\n"
	"    float raw = MoDepth.Load(int3(id.xy, 0));\n"
	"    float2 ndc = float2((id.x + 0.5) * MoScreen.z * 2.0 - 1.0, 1.0 - (id.y + 0.5) * MoScreen.w * 2.0);\n"
	"    float4 world = mul(float4(ndc, raw, 1.0), MoWorldFromClip);\n"
	"    world /= world.w;\n"
	"    float4 now = mul(world, MoClipFromWorld);\n"
	"    float4 before = mul(world, MoPreviousClipFromWorld);\n"
	// A point behind the last camera has no place on its screen.
	"    MoVectors[id.xy] = (before.w > 0.0 && now.w > 0.0) ? mo_pixel(before) - mo_pixel(now) : float2(0.0, 0.0);\n"
	"}\n";

DX11MotionClass::DX11MotionClass()
	: Refused(false), Width(0), Height(0), Shader(NULL), ConstantBuffer(NULL), Texture(NULL), Write(NULL), Read(NULL)
{
}

const char * DX11MotionClass::Program()
{
	return MOTION_PROGRAM;
}

void DX11MotionClass::Release()
{
	if (Read != NULL) { Read->Release(); Read = NULL; }
	if (Write != NULL) { Write->Release(); Write = NULL; }
	if (Texture != NULL) { Texture->Release(); Texture = NULL; }
	if (ConstantBuffer != NULL) { ConstantBuffer->Release(); ConstantBuffer = NULL; }
	if (Shader != NULL) { Shader->Release(); Shader = NULL; }
	Width = 0;
	Height = 0;
	Refused = false;
}

bool DX11MotionClass::Make(DX11BackendClass & backend, ID3D11Device * device, unsigned width, unsigned height)
{
	if (Refused) {
		return false;
	}
	bool made = true;
	if (Shader == NULL) {
		std::vector<unsigned char> code;
		made = backend.Compile_Program(MOTION_PROGRAM, "dx11motion", "cs_5_0", code)
			&& SUCCEEDED(device->CreateComputeShader(&code[0], code.size(), NULL, &Shader));
		D3D11_BUFFER_DESC constants;
		memset(&constants, 0, sizeof(constants));
		constants.ByteWidth = sizeof(Constants);
		constants.Usage = D3D11_USAGE_DEFAULT;
		constants.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		made = made && SUCCEEDED(device->CreateBuffer(&constants, NULL, &ConstantBuffer));
	}
	if (made && (Texture == NULL || Width != width || Height != height)) {
		if (Read != NULL) { Read->Release(); Read = NULL; }
		if (Write != NULL) { Write->Release(); Write = NULL; }
		if (Texture != NULL) { Texture->Release(); Texture = NULL; }
		D3D11_TEXTURE2D_DESC description;
		memset(&description, 0, sizeof(description));
		description.Width = width;
		description.Height = height;
		description.MipLevels = 1;
		description.ArraySize = 1;
		description.Format = DXGI_FORMAT_R16G16_FLOAT;
		description.SampleDesc.Count = 1;
		description.Usage = D3D11_USAGE_DEFAULT;
		description.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
		made = SUCCEEDED(device->CreateTexture2D(&description, NULL, &Texture))
			&& SUCCEEDED(device->CreateUnorderedAccessView(Texture, NULL, &Write))
			&& SUCCEEDED(device->CreateShaderResourceView(Texture, NULL, &Read));
		Width = width;
		Height = height;
	}
	if (!made) {
		Release();
		Refused = true;
	}
	return made;
}

ID3D11ShaderResourceView * DX11MotionClass::Compute(DX11BackendClass & backend, ID3D11Device * device,
	ID3D11DeviceContext * context, ID3D11ShaderResourceView * depth, unsigned width, unsigned height,
	const Constants & block)
{
	if (depth == NULL || width == 0 || height == 0 || !Make(backend, device, width, height)) {
		return NULL;
	}
	context->UpdateSubresource(ConstantBuffer, 0, NULL, &block, 0, 0);
	context->CSSetConstantBuffers(0, 1, &ConstantBuffer);
	context->CSSetShaderResources(0, 1, &depth);
	context->CSSetUnorderedAccessViews(0, 1, &Write, NULL);
	context->CSSetShader(Shader, NULL, 0);
	context->Dispatch((width + 7) / 8, (height + 7) / 8, 1);
	ID3D11UnorderedAccessView * no_write = NULL;
	ID3D11ShaderResourceView * no_read = NULL;
	ID3D11Buffer * no_buffer = NULL;
	context->CSSetUnorderedAccessViews(0, 1, &no_write, NULL);
	context->CSSetShaderResources(0, 1, &no_read);
	context->CSSetConstantBuffers(0, 1, &no_buffer);
	context->CSSetShader(NULL, NULL, 0);
	return Read;
}

static float halton(unsigned index, unsigned base)
{
	float fraction = 1.0f;
	float result = 0.0f;
	while (index > 0) {
		fraction /= static_cast<float>(base);
		result += fraction * static_cast<float>(index % base);
		index /= base;
	}
	return result;
}

void Direct3D11_Jitter_Offset(unsigned frame, float & x, float & y)
{
	// From one: index nought of either sequence is nought, a corner, not the cycle's centre.
	const unsigned index = frame % JITTER_FRAMES + 1;
	x = halton(index, 2) - 0.5f;
	y = halton(index, 3) - 0.5f;
}
