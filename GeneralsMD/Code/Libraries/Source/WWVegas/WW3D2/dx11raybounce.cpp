/*
** Light bounces at the Ray Traced shadow level, and DX11BackendClass's half of it
** (Trace_Ray_Bounces).
**
** Every half size pixel of the opaque scene sends one path a frame: a cosine weighted ray from its
** surface through the ray grid to the nearest caster or ground (ray_first_hit).  Where the surface it
** strikes is on the screen and is the surface the screen shows there, its colour is the light that
** comes back, sun, shadow, lamps and all, and the path ends.  Anywhere else (the far side of a
** building, ground under a tank, past the frame's edge) the surface is taken as a grey of
** BOUNCE_ALBEDO lit by the sun when a ray to the sun is clear, and the path goes on from there,
** up to the option's count of surfaces.  So one bounce is the screen's own light spilling onto what
** faces it, and each bounce past it adds light that went round a corner first.
**
** One path a pixel is a speck of light or none, so a second pass folds each frame into the ones
** before it as the ray traced occlusion's does: the pixel's world point back through the last
** camera, the history bilinear where its eye distance agrees, the frame weighing one over the frames
** held up to BOUNCE_FRAMES, and this frame's part the mean of the pixel's 3x3, so a frame brings
** nine paths.  No clamp to the neighbours' range as the occlusion's fold has: a path strikes so
** seldom that the range of nine is mostly nothing, and the history went with it.  The
** light then goes onto the scene as the scene times one plus the light, so a pixel's own colour
** stands for how much it takes back, which is what the ray traced point lights do.  ponytail: the
** history follows the camera only, so a unit that moves starts its own bounce light again, and the
** half size light is spread over a 3x3 and upsampled bilinear across edges; the denoiser is the
** upgrade for both, and for light that stays behind a unit for up to BOUNCE_FRAMES.
**
** It runs after the sun's trace and before the batched trees (RTS3DScene::Flush), so the screen's
** colours it reads hold their shadows, and before the occlusion, which darkens it with the rest.
**
** Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
*/

#include "dx11raybounce.h"
#include "dx11backend.h"
#include "dx11raygrid.h"
#include "dx11resource.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

// The triangles a ray tests in one cell, as the occlusion's 32: grass and pine needles put hundreds there.
static const char BOUNCE_LIST_CAP[] = "#define RG_LIST_CAP 32\n";

static const float BOUNCE_FRAMES = 20.0f;		///< the most frames a pixel's history folds
static const float BOUNCE_STRENGTH = 1.0f;		///< the light gathered, times this, is what the scene takes on
static const float BOUNCE_REACH = 80.0f;		///< world units a bounce ray looks

static const char BOUNCE_BLOCK[] =
	"cbuffer Bounce : register(b0)\n"
	"{\n"
	"    row_major float4x4 BnWorldFromClip;\n"
	"    row_major float4x4 BnClipFromWorld;\n"
	"    row_major float4x4 BnPreviousClipFromWorld;\n"
	"    float4 BnScreen;\n"
	"    float4 BnHalf;\n"				// half width, height; frame number; history held
	"    float4 BnSun;\n"				// the way to the sun; one when there is a sun
	"    float4 BnSunColour;\n"			// the sun's colour; bounces
	"    float4 BnTuning;\n"				// world units a pixel spans per unit of eye distance, most frames, strength, reach
	"};\n";

static const char BOUNCE_COMMON[] =
	"Texture2D<float> BnDepth : register(t0);\n"
	"float3 bn_world(int2 texel, float raw)\n"
	"{\n"
	"    float2 ndc = float2((texel.x + 0.5) * BnScreen.z * 2.0 - 1.0, 1.0 - (texel.y + 0.5) * BnScreen.w * 2.0);\n"
	"    float4 world = mul(float4(ndc, raw, 1.0), BnWorldFromClip);\n"
	"    return world.xyz / world.w;\n"
	"}\n"
	"float bn_eye_distance(float raw) { return 1.0 / (raw * BnWorldFromClip[2][3] + BnWorldFromClip[3][3]); }\n"
	// The light, then the eye distance to a quarter unit and the frames folded in the one float.
	"float bn_pack(float distance_along, float frames) { return floor(distance_along * 4.0 + 0.5) * 32.0 + frames; }\n"
	"void bn_unpack(float packed, out float distance_along, out float frames)\n"
	"{\n"
	"    frames = fmod(packed, 32.0);\n"
	"    distance_along = floor(packed / 32.0) * 0.25;\n"
	"}\n";

static const char BOUNCE_TRACE_PROGRAM[] =
	"#define BN_OFFSET 1.0\n"			// world units a ray starts off its surface
	"#define BN_ALBEDO 0.35\n"			// what a surface off the screen gives back of the light on it
	"#define BN_SUN_REACH 400.0\n"
	"Texture2D<float4> BnScene : register(t1);\n"
	"RWTexture2D<float4> BnOut : register(u0);\n"
	"\n"
	"float3 bn_world_of(int2 texel) { return bn_world(texel, BnDepth.Load(int3(texel, 0))); }\n"
	"float3 bn_shorter(float3 a, float3 b) { return dot(a, a) < dot(b, b) ? a : b; }\n"
	"uint bn_hash(uint x)\n"
	"{\n"
	"    x = x * 747796405u + 2891336453u;\n"
	"    uint w = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;\n"
	"    return (w >> 22u) ^ w;\n"
	"}\n"
	"float bn_random(inout uint state)\n"
	"{\n"
	"    state = bn_hash(state);\n"
	"    return (state & 0xffffffu) * (1.0 / 16777216.0);\n"
	"}\n"
	"float3 bn_cosine(float3 normal, float ring, float turn)\n"
	"{\n"
	"    float3 side = abs(normal.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);\n"
	"    float3 tangent = normalize(cross(side, normal));\n"
	"    float3 bitangent = cross(normal, tangent);\n"
	"    float r = sqrt(ring);\n"
	"    float angle = 6.2831853 * turn;\n"
	"    return normalize(tangent * (r * cos(angle)) + bitangent * (r * sin(angle)) + normal * sqrt(saturate(1.0 - ring)));\n"
	"}\n"
	// The screen's colour where a world point is the surface the screen shows.
	"bool bn_on_screen(float3 at, out float3 radiance)\n"
	"{\n"
	"    radiance = float3(0.0, 0.0, 0.0);\n"
	"    float4 clip = mul(float4(at, 1.0), BnClipFromWorld);\n"
	"    if (clip.w <= 0.0) return false;\n"
	"    float2 ndc = clip.xy / clip.w;\n"
	"    if (any(abs(ndc) >= 1.0)) return false;\n"
	"    int2 texel = min(int2(float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * BnScreen.xy), int2(BnScreen.xy) - 1);\n"
	"    float raw = BnDepth.Load(int3(texel, 0));\n"
	"    if (raw >= 0.99999) return false;\n"
	"    if (distance(bn_world(texel, raw), at) > max(3.0, 4.0 * BnTuning.x * clip.w)) return false;\n"
	"    radiance = BnScene.Load(int3(texel, 0)).rgb;\n"
	"    return true;\n"
	"}\n"
	"\n"
	"[numthreads(8, 8, 1)]\n"
	"void main(uint3 id : SV_DispatchThreadID)\n"
	"{\n"
	"    int2 half_pixel = int2(id.xy);\n"
	"    if (half_pixel.x >= (int)BnHalf.x || half_pixel.y >= (int)BnHalf.y) return;\n"
	"    int2 texel = min(half_pixel * 2 + 1, int2(BnScreen.xy) - 1);\n"
	"    float raw = BnDepth.Load(int3(texel, 0));\n"
	"    if (raw >= 0.99999) { BnOut[half_pixel] = float4(0.0, 0.0, 0.0, 1.0); return; }\n"
	"    float3 here = bn_world(texel, raw);\n"
	"    float3 across = bn_shorter(here - bn_world_of(texel - int2(1, 0)), bn_world_of(texel + int2(1, 0)) - here);\n"
	"    float3 down = bn_shorter(here - bn_world_of(texel - int2(0, 1)), bn_world_of(texel + int2(0, 1)) - here);\n"
	"    float3 normal = cross(across, down);\n"
	"    float size = length(normal);\n"
	"    normal = (size > 1e-6) ? normal / size : float3(0.0, 0.0, 1.0);\n"
	"    if (dot(normal, bn_world(texel, 0.0) - here) < 0.0) normal = -normal;\n"
	"    uint state = bn_hash(bn_hash(uint(half_pixel.y) * 4096u + uint(half_pixel.x)) ^ (uint(BnHalf.z) * 2654435769u));\n"
	"    float3 gathered = float3(0.0, 0.0, 0.0);\n"
	"    float3 carried = float3(1.0, 1.0, 1.0);\n"
	"    float3 from = here + normal * BN_OFFSET;\n"
	"    float3 facing = normal;\n"
	"    float3 tally = float3(0.0, 0.0, 0.0);\n"
	"    int bounces = (int)BnSunColour.w;\n"
	"    [loop] for (int bounce = 0; bounce < bounces; ++bounce) {\n"
	"        float ring = bn_random(state);\n"
	"        float3 way = bn_cosine(facing, ring, bn_random(state));\n"
	"        float hit;\n"
	"        float3 hit_normal;\n"
	"        if (!ray_first_hit(from, way, BnTuning.w, hit, hit_normal)) break;\n"
	"        if (bounce == 0) tally.r = 1.0;\n"
	"        float3 at = from + way * hit;\n"
	"        float3 radiance;\n"
	"        if (bn_on_screen(at, radiance)) { if (bounce == 0) tally.g = 1.0; gathered += carried * radiance; break; }\n"
	"        float3 lifted = at + hit_normal * BN_OFFSET;\n"
	"        float to_sun = dot(hit_normal, BnSun.xyz);\n"
	// An if: ray_occluded is a walk and a march, and && would run it for every hit.
	"        if (BnSun.w > 0.5 && to_sun > 0.0) {\n"
	"            if (!ray_occluded(lifted, BnSun.xyz, BN_SUN_REACH)) { if (bounce == 0) tally.b = 1.0; gathered += carried * (BN_ALBEDO * to_sun) * BnSunColour.rgb; }\n"
	"        }\n"
	"        carried *= BN_ALBEDO;\n"
	"        from = lifted;\n"
	"        facing = hit_normal;\n"
	"    }\n"
	"#ifdef BN_TALLY\n"
	"    gathered = tally / BnTuning.z;\n"
	"#endif\n"
	"    BnOut[half_pixel] = float4(gathered * BnTuning.z, 1.0);\n"
	"}\n";

// This frame's paths into the history, a half size pixel a thread.
static const char BOUNCE_FOLD_PROGRAM[] =
	"Texture2D<float4> BnRaw : register(t2);\n"
	"Texture2D<float4> BnHistory : register(t3);\n"
	"RWTexture2D<float4> BnFolded : register(u0);\n"
	"[numthreads(8, 8, 1)]\n"
	"void main(uint3 id : SV_DispatchThreadID)\n"
	"{\n"
	"    int2 half_pixel = int2(id.xy);\n"
	"    int2 last = int2(BnHalf.xy) - 1;\n"
	"    if (any(half_pixel > last)) return;\n"
	"    int2 texel = min(half_pixel * 2 + 1, int2(BnScreen.xy) - 1);\n"
	"    float raw = BnDepth.Load(int3(texel, 0));\n"
	"    float distance_along = bn_eye_distance(raw);\n"
	"    if (raw >= 0.99999) { BnFolded[half_pixel] = float4(0.0, 0.0, 0.0, bn_pack(distance_along, 0.0)); return; }\n"
	"    float3 now = float3(0.0, 0.0, 0.0);\n"
	"    [unroll] for (int y = -1; y <= 1; ++y) {\n"
	"        [unroll] for (int x = -1; x <= 1; ++x) {\n"
	"            now += BnRaw.Load(int3(clamp(half_pixel + int2(x, y), int2(0, 0), last), 0)).rgb;\n"
	"        }\n"
	"    }\n"
	"    now /= 9.0;\n"
	"    float3 history = now;\n"
	"    float frames = 0.0;\n"
	"    float4 before = mul(float4(bn_world(texel, raw), 1.0), BnPreviousClipFromWorld);\n"
	"    if (BnHalf.w > 0.5 && before.w > 0.0) {\n"
	"        float2 ndc = before.xy / before.w;\n"
	// A half size pixel holds full size texel 2i+1, so its centre is at 2i+1.5.
	"        float2 at = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * BnScreen.xy * 0.5 - 0.75;\n"
	"        int2 corner = int2(floor(at));\n"
	"        float2 part = at - corner;\n"
	"        float allowed = 8.0 * BnTuning.x * before.w;\n"
	"        float3 folded = float3(0.0, 0.0, 0.0);\n"
	"        float counted = 0.0;\n"
	"        float total = 0.0;\n"
	"        [unroll] for (int ty = 0; ty < 2; ++ty) {\n"
	"            [unroll] for (int tx = 0; tx < 2; ++tx) {\n"
	"                int2 tap = corner + int2(tx, ty);\n"
	"                if (any(tap < 0) || any(tap > last)) continue;\n"
	"                float4 held = BnHistory.Load(int3(tap, 0));\n"
	"                float held_distance;\n"
	"                float held_frames;\n"
	"                bn_unpack(held.w, held_distance, held_frames);\n"
	"                if (held_frames <= 0.0 || abs(held_distance - before.w) > allowed) continue;\n"
	"                float weight = (tx == 1 ? part.x : 1.0 - part.x) * (ty == 1 ? part.y : 1.0 - part.y);\n"
	"                folded += held.rgb * weight;\n"
	"                counted += held_frames * weight;\n"
	"                total += weight;\n"
	"            }\n"
	"        }\n"
	"        if (total > 0.05) {\n"
	"            history = folded / total;\n"
	"            frames = counted / total;\n"
	"        }\n"
	"    }\n"
	"    frames = min(frames + 1.0, BnTuning.y);\n"
	"    float3 kept = lerp(history, now, 1.0 / frames);\n"
	"    BnFolded[half_pixel] = float4(kept, bn_pack(distance_along, frames));\n"
	"}\n";

// The folded light onto the scene, bilinear from the half size texture: the blend takes the scene
// times one plus it.
static const char BOUNCE_APPLY_PROGRAM[] =
	"Texture2D<float4> BnLight : register(t0);\n"
	"SamplerState BnSampler : register(s0);\n"
	"float4 main(float4 position : SV_Position) : SV_Target\n"
	"{\n"
	"    float2 at = (position.xy * 0.5 - 0.25) / BnHalf.xy;\n"
	"    return float4(BnLight.SampleLevel(BnSampler, at, 0.0).rgb, 1.0);\n"
	"}\n";

// a times b, row vectors as the backend's matrices are.
static void bounce_multiply(const float a[16], const float b[16], float out[16])
{
	for (unsigned row = 0; row < 4; ++row) {
		for (unsigned column = 0; column < 4; ++column) {
			float sum = 0.0f;
			for (unsigned index = 0; index < 4; ++index) {
				sum += a[row * 4 + index] * b[index * 4 + column];
			}
			out[row * 4 + column] = sum;
		}
	}
}

static void release_all(IUnknown ** const held[], unsigned count)
{
	for (unsigned index = 0; index < count; ++index) {
		if (*held[index] != NULL) {
			(*held[index])->Release();
			*held[index] = NULL;
		}
	}
}

DX11RayBounceClass::DX11RayBounceClass()
	: Refused(false), BounceCount(0), Width(0), Height(0), Program(NULL), Accumulate(NULL), Apply(NULL), ApplyBlend(NULL),
	  ConstantBuffer(NULL), Sampler(NULL), Texture(NULL), Write(NULL), Read(NULL), HistoryIndex(0), HistoryHeld(false),
	  TracedThisFrame(false), TracedLastFrame(false), FrameNumber(0)
{
	memset(History, 0, sizeof(History));
	memset(HistoryWrite, 0, sizeof(HistoryWrite));
	memset(HistoryRead, 0, sizeof(HistoryRead));
	memset(HistoryClipFromWorld, 0, sizeof(HistoryClipFromWorld));
}

void DX11RayBounceClass::Set_Bounces(unsigned bounces)
{
	const unsigned clamped = (bounces > MOST_BOUNCES) ? static_cast<unsigned>(MOST_BOUNCES) : bounces;
	if (clamped != BounceCount) {
		BounceCount = clamped;
		HistoryHeld = false;
	}
}

void DX11RayBounceClass::Release()
{
	IUnknown ** const held[] = { (IUnknown **)&Program, (IUnknown **)&Accumulate, (IUnknown **)&Apply, (IUnknown **)&ApplyBlend,
		(IUnknown **)&ConstantBuffer, (IUnknown **)&Sampler, (IUnknown **)&Write, (IUnknown **)&Read, (IUnknown **)&Texture,
		(IUnknown **)&HistoryWrite[0], (IUnknown **)&HistoryRead[0], (IUnknown **)&History[0],
		(IUnknown **)&HistoryWrite[1], (IUnknown **)&HistoryRead[1], (IUnknown **)&History[1] };
	release_all(held, sizeof(held) / sizeof(held[0]));
	HistoryHeld = false;
	Width = Height = 0;
}

bool DX11RayBounceClass::Make(DX11BackendClass & backend, ID3D11Device * device, unsigned width, unsigned height)
{
	if (Refused) {
		return false;
	}
	bool made = true;
	if (Program == NULL) {
		std::vector<unsigned char> code;
		const std::string block = BOUNCE_BLOCK;
		const char * show = getenv("ZHR_RT_BOUNCE_SHOW");
		const std::string tally = (show != NULL && strcmp(show, "2") == 0) ? "#define BN_TALLY 1\n" : "";
		made = backend.Compile_Program(tally + BOUNCE_LIST_CAP + DX11RayGridClass::First_Hit_Program() + block + BOUNCE_COMMON
				+ BOUNCE_TRACE_PROGRAM, "raybounce", "cs_5_0", code)
			&& SUCCEEDED(device->CreateComputeShader(&code[0], code.size(), NULL, &Program));
		made = made && backend.Compile_Program(block + BOUNCE_COMMON + BOUNCE_FOLD_PROGRAM, "raybouncefold", "cs_5_0", code)
			&& SUCCEEDED(device->CreateComputeShader(&code[0], code.size(), NULL, &Accumulate));
		made = made && backend.Compile_Program(block + BOUNCE_APPLY_PROGRAM, "raybounceapply", "ps_5_0", code)
			&& SUCCEEDED(device->CreatePixelShader(&code[0], code.size(), NULL, &Apply));
		D3D11_BUFFER_DESC constants;
		memset(&constants, 0, sizeof(constants));
		constants.ByteWidth = sizeof(Constants);
		constants.Usage = D3D11_USAGE_DEFAULT;
		constants.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		made = made && SUCCEEDED(device->CreateBuffer(&constants, NULL, &ConstantBuffer));
		D3D11_SAMPLER_DESC sampler;
		memset(&sampler, 0, sizeof(sampler));
		sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
		sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
		sampler.MaxLOD = D3D11_FLOAT32_MAX;
		made = made && SUCCEEDED(device->CreateSamplerState(&sampler, &Sampler));
		// The scene times the light plus the scene: source times destination colour, plus the destination.
		// ZHR_RT_BOUNCE_SHOW (any value) writes the light itself over the scene instead, for a developer.
		D3D11_BLEND_DESC blend;
		memset(&blend, 0, sizeof(blend));
		blend.RenderTarget[0].BlendEnable = (getenv("ZHR_RT_BOUNCE_SHOW") == NULL) ? TRUE : FALSE;
		blend.RenderTarget[0].SrcBlend = D3D11_BLEND_DEST_COLOR;
		blend.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
		blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
		blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
		blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
		blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
		blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		made = made && SUCCEEDED(device->CreateBlendState(&blend, &ApplyBlend));
	}
	if (made && (Texture == NULL || Width != width || Height != height)) {
		IUnknown ** const old[] = { (IUnknown **)&Write, (IUnknown **)&Read, (IUnknown **)&Texture,
			(IUnknown **)&HistoryWrite[0], (IUnknown **)&HistoryRead[0], (IUnknown **)&History[0],
			(IUnknown **)&HistoryWrite[1], (IUnknown **)&HistoryRead[1], (IUnknown **)&History[1] };
		release_all(old, sizeof(old) / sizeof(old[0]));
		D3D11_TEXTURE2D_DESC description;
		memset(&description, 0, sizeof(description));
		description.Width = (width + 1) / 2;
		description.Height = (height + 1) / 2;
		description.MipLevels = 1;
		description.ArraySize = 1;
		description.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
		description.SampleDesc.Count = 1;
		description.Usage = D3D11_USAGE_DEFAULT;
		description.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
		made = SUCCEEDED(device->CreateTexture2D(&description, NULL, &Texture))
			&& SUCCEEDED(device->CreateUnorderedAccessView(Texture, NULL, &Write))
			&& SUCCEEDED(device->CreateShaderResourceView(Texture, NULL, &Read));
		// The packed eye distance and frames need a float's 24 bits.
		description.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
		for (unsigned index = 0; index < 2 && made; ++index) {
			made = SUCCEEDED(device->CreateTexture2D(&description, NULL, &History[index]))
				&& SUCCEEDED(device->CreateUnorderedAccessView(History[index], NULL, &HistoryWrite[index]))
				&& SUCCEEDED(device->CreateShaderResourceView(History[index], NULL, &HistoryRead[index]));
		}
		HistoryHeld = false;
		Width = width;
		Height = height;
	}
	if (!made) {
		Release();
		Refused = true;
	}
	return made;
}

/* After the sun's trace and before the batched trees, at the Ray Traced level on a frame that built
	 the grid with the option above nought.  True when it bound targets of its own; the caller binds the
	 scene again. */
bool DX11BackendClass::Trace_Ray_Bounces()
{
	if (!RayShadowsWanted || RayBounces.Bounces() == 0 || !RayGrid.Built() || Device == NULL
			|| DepthResolveVertexShader == NULL || RayApplyDepth == NULL || RayApplyRasterizer == NULL) {
		RayBounces.Forget();
		return false;
	}
	const unsigned width = Device->Get_Scene_Width();
	const unsigned height = Device->Get_Scene_Height();
	float world_from_clip[16];
	if (width == 0 || height == 0 || SceneProjection[5] == 0.0f || !Scene_World_From_Clip(world_from_clip)
			|| !RayBounces.Make(*this, Device->Get_Device(), width, height) || !Make_Scene_Colour()) {
		return false;
	}
	Resolve_Scene_Depth();
	ID3D11ShaderResourceView * depth = Device->Get_Depth_Texture();
	if (depth == NULL) {
		return false;
	}
	ID3D11DeviceContext * context = Device->Get_Context();
	// The screen's colours as the paths read them: the opaque world with its sun shadows.
	ID3D11Resource * scene_colour = NULL;
	Device->Get_Scene_View()->GetResource(&scene_colour);
	DX11Resource_Copy_Readable(context, SceneColourCopy, scene_colour);
	++FrameDepthCopies;
	scene_colour->Release();
	SceneColourStale = true;

	DX11RayBounceClass & bounces = RayBounces;
	if (!bounces.TracedLastFrame) {
		bounces.Forget();
	}
	bounces.TracedThisFrame = true;
	DX11RayBounceClass::Constants block;
	memset(&block, 0, sizeof(block));
	memcpy(block.WorldFromClip, world_from_clip, sizeof(block.WorldFromClip));
	float clip_from_world[16];
	bounce_multiply(SceneView, SceneProjection, clip_from_world);
	memcpy(block.ClipFromWorld, clip_from_world, sizeof(block.ClipFromWorld));
	memcpy(block.PreviousClipFromWorld, bounces.HistoryClipFromWorld, sizeof(block.PreviousClipFromWorld));
	block.Screen[0] = static_cast<float>(width);
	block.Screen[1] = static_cast<float>(height);
	block.Screen[2] = 1.0f / static_cast<float>(width);
	block.Screen[3] = 1.0f / static_cast<float>(height);
	block.Half[0] = static_cast<float>((width + 1) / 2);
	block.Half[1] = static_cast<float>((height + 1) / 2);
	const unsigned FRAME_NUMBER_WRAP = 1u << 16;
	bounces.FrameNumber = (bounces.FrameNumber + 1) % FRAME_NUMBER_WRAP;
	block.Half[2] = static_cast<float>(bounces.FrameNumber);
	block.Half[3] = bounces.HistoryHeld ? 1.0f : 0.0f;
	// The map's first light is its sun: the way to it and its colour, as the ground's relight takes them.
	const float sun_length = sqrtf(TerrainLight[0] * TerrainLight[0] + TerrainLight[1] * TerrainLight[1]
		+ TerrainLight[2] * TerrainLight[2]);
	if (TerrainLight[32] >= 1.0f && sun_length > 0.0f) {
		block.Sun[0] = TerrainLight[0] / sun_length;
		block.Sun[1] = TerrainLight[1] / sun_length;
		block.Sun[2] = TerrainLight[2] / sun_length;
		block.Sun[3] = 1.0f;
		block.SunColour[0] = TerrainLight[16];
		block.SunColour[1] = TerrainLight[17];
		block.SunColour[2] = TerrainLight[18];
	}
	block.SunColour[3] = static_cast<float>(bounces.Bounces());
	block.Tuning[0] = 2.0f / (fabsf(SceneProjection[5]) * static_cast<float>(height));
	block.Tuning[1] = BOUNCE_FRAMES;
	block.Tuning[2] = BOUNCE_STRENGTH;
	block.Tuning[3] = BOUNCE_REACH;
	context->UpdateSubresource(bounces.ConstantBuffer, 0, NULL, &block, 0, 0);

	// The depth is read, so it cannot stay bound as the depth the frame tests against.
	context->OMSetRenderTargets(0, NULL, NULL);
	const bool ground = TerrainHeightsView != NULL && TerrainLight[33] > 0.0f;
	const float ground_numbers[4] = { TerrainLight[33], TerrainLight[34], TerrainLight[35],
		static_cast<float>(TerrainHeightsHighest) * TerrainLight[35] };
	RayGrid.Bind(context, ground ? TerrainHeightsView : NULL, ground_numbers);
	ID3D11ShaderResourceView * trace_reads[2] = { depth, SceneColourCopyView };
	context->CSSetConstantBuffers(0, 1, &bounces.ConstantBuffer);
	context->CSSetShaderResources(0, 2, trace_reads);
	context->CSSetUnorderedAccessViews(0, 1, &bounces.Write, NULL);
	context->CSSetShader(bounces.Program, NULL, 0);
	const UINT groups_x = (static_cast<UINT>(block.Half[0]) + 7) / 8;
	const UINT groups_y = (static_cast<UINT>(block.Half[1]) + 7) / 8;
	context->Dispatch(groups_x, groups_y, 1);
	ID3D11UnorderedAccessView * no_write = NULL;
	context->CSSetUnorderedAccessViews(0, 1, &no_write, NULL);
	RayGrid.Unbind(context);

	// The fold: this frame's paths and last frame's history in, the other history out.
	const unsigned written = bounces.HistoryIndex ^ 1u;
	ID3D11ShaderResourceView * folding[4] = { depth, NULL, bounces.Read, bounces.HistoryRead[bounces.HistoryIndex] };
	context->CSSetShaderResources(0, 4, folding);
	context->CSSetUnorderedAccessViews(0, 1, &bounces.HistoryWrite[written], NULL);
	context->CSSetShader(bounces.Accumulate, NULL, 0);
	context->Dispatch(groups_x, groups_y, 1);
	bounces.HistoryIndex = written;
	bounces.HistoryHeld = true;
	memcpy(bounces.HistoryClipFromWorld, clip_from_world, sizeof(bounces.HistoryClipFromWorld));
	ID3D11ShaderResourceView * no_reads[4] = { NULL, NULL, NULL, NULL };
	ID3D11Buffer * no_buffer = NULL;
	context->CSSetUnorderedAccessViews(0, 1, &no_write, NULL);
	context->CSSetShaderResources(0, 4, no_reads);
	context->CSSetConstantBuffers(0, 1, &no_buffer);
	context->CSSetShader(NULL, NULL, 0);

	ID3D11RenderTargetView * scene = Device->Get_Scene_View();
	context->OMSetRenderTargets(1, &scene, NULL);
	D3D11_VIEWPORT viewport;
	viewport.TopLeftX = 0.0f;
	viewport.TopLeftY = 0.0f;
	viewport.Width = static_cast<float>(width);
	viewport.Height = static_cast<float>(height);
	viewport.MinDepth = 0.0f;
	viewport.MaxDepth = 1.0f;
	context->RSSetViewports(1, &viewport);
	context->OMSetDepthStencilState(RayApplyDepth, 0);
	context->RSSetState(RayApplyRasterizer);
	context->IASetInputLayout(NULL);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(DepthResolveVertexShader, NULL, 0);
	context->PSSetConstantBuffers(0, 1, &bounces.ConstantBuffer);
	context->PSSetShaderResources(0, 1, &bounces.HistoryRead[bounces.HistoryIndex]);
	context->PSSetSamplers(0, 1, &bounces.Sampler);
	context->OMSetBlendState(bounces.ApplyBlend, NULL, 0xffffffff);
	context->PSSetShader(bounces.Apply, NULL, 0);
	context->Draw(3, 0);
	ID3D11SamplerState * no_sampler = NULL;
	context->PSSetShaderResources(0, 1, no_reads);
	context->PSSetConstantBuffers(0, 1, &no_buffer);
	context->PSSetSamplers(0, 1, &no_sampler);
	Forget_Bindings();
	return true;
}
