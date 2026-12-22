// Direct3D 11 backend for the volumetric hazard clouds: every visible cloud baked into
// one shared volume, the passes the SDL GPU backend records (SdlHazardCloudShared.cpp),
// drawn on the context between two of the backend's draws.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#include "Platform/HazardCloudBake.h"
#include "Platform/HazardCloudCore.h"
#include "Platform/HazardCloudShared.h"
#include "Platform/HazardCloudSharedModel.h"
#include "Platform/HazardCloudSharedShader.h"
#include "Common/Debug.h"
#include "dx11backend.h"
#include "dx11device.h"
#include "dx11runtime.h"
#include "dx11resource.h"

#include <d3d11.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace {

const DXGI_FORMAT VolumeFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
const DXGI_FORMAT DataFormat = DXGI_FORMAT_R32G32B32A32_FLOAT;
const DXGI_FORMAT TerrainFormat = DXGI_FORMAT_R32_FLOAT;
const unsigned DataWidth = 1024;
const unsigned DataComponents = 4;
const unsigned FloatsPerSource = 16;
const unsigned PassCount = 5;
// The texture and sampler slots the shared cloud text declares (t0-t9, s0-s9).
const unsigned Slots = 10;

template <class T> void drop(T *&object)
{
	if (object) {
		object->Release();
		object = nullptr;
	}
}

struct Surface {
	ID3D11Texture2D *texture = nullptr;
	ID3D11RenderTargetView *target = nullptr;
	ID3D11ShaderResourceView *view = nullptr;
	unsigned width = 0, height = 0;
};

void drop(Surface &surface)
{
	drop(surface.view);
	drop(surface.target);
	drop(surface.texture);
	surface.width = surface.height = 0;
}

bool make(ID3D11Device *device, Surface &surface, unsigned width, unsigned height, DXGI_FORMAT format,
	bool renderTarget)
{
	if (surface.texture && surface.width == width && surface.height == height) return true;
	drop(surface);
	D3D11_TEXTURE2D_DESC description = {};
	description.Width = width;
	description.Height = height;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = format;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE | (renderTarget ? D3D11_BIND_RENDER_TARGET : 0);
	if (FAILED(device->CreateTexture2D(&description, nullptr, &surface.texture))
		|| FAILED(device->CreateShaderResourceView(surface.texture, nullptr, &surface.view))
		|| (renderTarget && FAILED(device->CreateRenderTargetView(surface.texture, nullptr, &surface.target)))) {
		drop(surface);
		return false;
	}
	surface.width = width;
	surface.height = height;
	return true;
}

bool upload(ID3D11DeviceContext *context, ID3D11Buffer *buffer, const void *data, size_t bytes)
{
	D3D11_MAPPED_SUBRESOURCE mapped;
	if (FAILED(context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return false;
	std::memcpy(mapped.pData, data, bytes);
	context->Unmap(buffer, 0);
	return true;
}

bool compile(DX11BackendClass *backend, ID3D11Device *device, const std::string &source,
	const char *name, bool vertex, void **program)
{
	std::vector<unsigned char> code;
	if (!backend->Compile_Program(source, name, vertex ? "vs_5_0" : "ps_5_0", code)) {
		DEBUG_LOG(("HAZARDCLOUD: %s did not compile: %s\n", name, backend->First_Compiler_Error()));
		return false;
	}
	return vertex
		? SUCCEEDED(device->CreateVertexShader(code.data(), code.size(), nullptr, (ID3D11VertexShader **)program))
		: SUCCEEDED(device->CreatePixelShader(code.data(), code.size(), nullptr, (ID3D11PixelShader **)program));
}

bool supports(ID3D11Device *device, DXGI_FORMAT format, UINT wanted)
{
	UINT support = 0;
	return SUCCEEDED(device->CheckFormatSupport(format, &support)) && (support & wanted) == wanted;
}

} // namespace

namespace HazardCloud {

bool Supported()
{
	DX11DeviceClass *device = Direct3D11_Device();
	if (!Direct3D11_Present_Is_Enabled() || !Direct3D11_Backend() || !device || !device->Get_Device()
		|| !device->Get_Depth_Texture() || device->Get_Device()->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0)
		return false;
	ID3D11Device *d3d = device->Get_Device();
	const UINT sampled = D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_SHADER_SAMPLE;
	return supports(d3d, VolumeFormat, sampled | D3D11_FORMAT_SUPPORT_RENDER_TARGET)
		&& supports(d3d, DataFormat, sampled) && supports(d3d, TerrainFormat, sampled);
}

// One layer per cloud cost a full-screen march and a full-screen composite each; the shared
// volume below draws them all in one, so this backend has no layers.
std::unique_ptr<Layer> CreateLayer() { return nullptr; }
void ReleaseDevice() {}

} // namespace HazardCloud

namespace HazardCloudShared {
namespace {

// Matches the shared cloud shaders' b0: the production constants, then the volume's own.
struct Constants {
	HazardCloud::Uniforms common;
	float minimum[4], maximum[4], grid[4], bins[4], data[4];
};
static_assert(sizeof(Constants) == 560, "shared cloud shader constants");

class CameraCore final : public HazardCloud::LayerCore {
public:
	bool initialize() override { initialized = true; return true; }
	bool render(const HazardCloud::Camera &) override { return false; }
	std::uint64_t estimatedCacheBytes() const override { return 0; }
	void shutdown() override {}
	using LayerCore::buildUniforms;
};

// One immutable picture of the sources: what the visible light volume was baked from.
struct Snapshot {
	Surface lighting, sources, bins, indices, flow, terrain;
	std::vector<Source> fields;
	Bounds bounds;
	Grid grid;
	float seconds = 0;
	unsigned activeSources = 0, terrainSide = 0;
	bool nuclear = false;
};

struct SourceTables {
	std::vector<float> sources, bins, indices;
	unsigned active = 0, maximumBin = 0;
	bool nuclear = false;
};

SourceTables packSources(const Model &model, const Grid &grid)
{
	SourceTables tables;
	tables.sources.reserve(model.sources().size() * FloatsPerSource);
	for (const Source &source : model.sources()) {
		const HazardCloud::FieldState &field = source.field;
		if (source.active) {
			++tables.active;
			tables.nuclear |= field.palette >= 0.5f && field.palette < 1.5f;
		}
		const float values[FloatsPerSource] = {
			field.ground.x, field.ground.y, field.ground.z, field.radius,
			field.height, source.active ? field.density : 0, field.palette, field.formation,
			field.release, source.sourceTravel, source.dissipation, source.sourceAge,
			field.fringe, source.seed, source.terrain ? 1.0f : 0.0f, 0 };
		tables.sources.insert(tables.sources.end(), values, values + FloatsPerSource);
	}
	for (std::size_t bin = 0; bin + 1 < grid.offsets.size(); ++bin) {
		const unsigned count = grid.offsets[bin + 1] - grid.offsets[bin];
		tables.maximumBin = (std::max)(tables.maximumBin, count);
		tables.bins.insert(tables.bins.end(), { float(grid.offsets[bin]), float(count), 0, 0 });
	}
	for (unsigned id : grid.indices) tables.indices.push_back(float(id));
	return tables;
}

// Whether a source appeared, went, moved or changed shape, rather than only aged.
bool supportDiffers(const std::vector<float> &sources, const std::vector<float> &previous)
{
	if (sources.size() != previous.size()) return true;
	for (std::size_t at = 0; at < sources.size(); at += FloatsPerSource)
		for (unsigned slot : { 0u, 1u, 2u, 3u, 4u, 6u, 12u, 13u, 14u })
			if (sources[at + slot] != previous[at + slot]) return true;
	return false;
}

class DX11Renderer final : public Renderer {
public:
	~DX11Renderer() override { shutdown(); }
	bool initialize(std::string &error) override;
	bool render(const HazardCloud::Camera &camera, const Model &model, float seconds, std::string &error) override;
	void setTerrain(const float *heights, unsigned side) override;
	void setHeatEnabled(bool enabled) override { config.heat = enabled; }
	void setBodies(const HazardCloud::Body *values, unsigned count) override { bodies.assign(values, values + count); }
	void reset() override;
	void shutdown() override;
	const RendererStats &stats() const override { return statistics; }

private:
	bool makePrograms(DX11BackendClass *backend);
	bool makeStates();
	bool makeHeatCopy(ID3D11RenderTargetView *scene, ID3D11Resource *resource);
	bool uploadTable(Surface &surface, std::vector<float> values, unsigned width);
	bool beginBake(const Model &model, const Bounds &bounds, const Grid &grid, const SourceTables &tables,
		float seconds, long long tick, std::string &error);
	void continueBake(Constants &constants, ID3D11ShaderResourceView *depth);
	void constantsFor(Constants &constants, const Snapshot &snapshot) const;
	void draw(ShaderPass pass, const Snapshot &snapshot, ID3D11ShaderResourceView *depth, ID3D11RenderTargetView *target);
	void coverSurface(const Surface &surface);
	void drawEmbers(const Snapshot &snapshot, const Constants &constants, const float viewProjection[16],
		const HazardCloud::Camera &camera, ID3D11ShaderResourceView *depth, unsigned width, unsigned height, float seconds);
	void forgetSnapshots();

	RendererConfig config;
	RendererStats statistics;
	CameraCore cameraCore;
	ID3D11Device *device = nullptr;
	ID3D11DeviceContext *context = nullptr;
	ID3D11VertexShader *fullscreen = nullptr, *emberVertex = nullptr;
	ID3D11PixelShader *pixel[PassCount] = {}, *emberPixel = nullptr;
	ID3D11SamplerState *point = nullptr, *linear = nullptr;
	ID3D11BlendState *premultiplied = nullptr, *additive = nullptr;
	ID3D11RasterizerState *rasterizer = nullptr;
	ID3D11Buffer *constantBuffer = nullptr, *emberConstants = nullptr, *emberPixelConstants = nullptr;
	Surface material, low;
	// A copy of the scene for the heat haze to bend, at the scene's size and format.
	ID3D11Texture2D *heatCopy = nullptr;
	ID3D11ShaderResourceView *heatView = nullptr;

	Snapshot snapshots[2];
	unsigned front = 0;
	bool frontValid = false, baking = false, rebakeRequested = true;
	BakeSlices progress;
	unsigned slicesPerFrame = 0;
	long long pendingTick = -1, lastBakeTick = -1;
	std::vector<float> terrainValues, previousSources;
	unsigned terrainSide = 0;
	std::vector<HazardCloud::Body> bodies;
	HazardCloudFlow::Flow wake;
	Bounds previousBounds;
	bool boundsValid = false;
	float lastSeconds = -1;
};

bool DX11Renderer::makePrograms(DX11BackendClass *backend)
{
	static const char *const names[PassCount] = {
		"hazardcloud shared inject", "hazardcloud shared light", "hazardcloud shared volume",
		"hazardcloud shared composite", "hazardcloud shared heat" };
	if (!compile(backend, device, HazardCloud::vertexShader(), "hazardcloud fullscreen", true, (void **)&fullscreen)
		|| !compile(backend, device, HazardCloud::emberVertexShader(false), "hazardcloud embers", true, (void **)&emberVertex)
		|| !compile(backend, device, HazardCloud::emberPixelShader(false), "hazardcloud embers", false, (void **)&emberPixel))
		return false;
	for (unsigned pass = 0; pass < PassCount; ++pass)
		if (!compile(backend, device, sharedPixelShader(static_cast<ShaderPass>(pass), false), names[pass], false,
			(void **)&pixel[pass])) return false;
	return true;
}

bool DX11Renderer::makeStates()
{
	D3D11_SAMPLER_DESC sampler = {};
	sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
	sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
	sampler.MaxLOD = D3D11_FLOAT32_MAX;
	if (FAILED(device->CreateSamplerState(&sampler, &point))) return false;
	sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	if (FAILED(device->CreateSamplerState(&sampler, &linear))) return false;

	// Premultiplied radiance over the scene, for the composite and the heat; the
	// embers add light and leave the scene's alpha alone.
	D3D11_BLEND_DESC blend = {};
	D3D11_RENDER_TARGET_BLEND_DESC &target = blend.RenderTarget[0];
	target.BlendEnable = TRUE;
	target.SrcBlend = target.SrcBlendAlpha = D3D11_BLEND_ONE;
	target.DestBlend = target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
	target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
	target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	if (FAILED(device->CreateBlendState(&blend, &premultiplied))) return false;
	target.DestBlend = D3D11_BLEND_ONE;
	target.SrcBlendAlpha = D3D11_BLEND_ZERO;
	target.DestBlendAlpha = D3D11_BLEND_ONE;
	if (FAILED(device->CreateBlendState(&blend, &additive))) return false;

	D3D11_RASTERIZER_DESC raster = {};
	raster.FillMode = D3D11_FILL_SOLID;
	raster.CullMode = D3D11_CULL_NONE;
	raster.DepthClipEnable = TRUE;
	raster.ScissorEnable = TRUE;
	if (FAILED(device->CreateRasterizerState(&raster, &rasterizer))) return false;

	D3D11_BUFFER_DESC buffer = {};
	buffer.Usage = D3D11_USAGE_DYNAMIC;
	buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	buffer.ByteWidth = sizeof(Constants);
	if (FAILED(device->CreateBuffer(&buffer, nullptr, &constantBuffer))) return false;
	buffer.ByteWidth = sizeof(HazardCloud::EmberConstants);
	if (FAILED(device->CreateBuffer(&buffer, nullptr, &emberConstants))) return false;
	buffer.ByteWidth = 4 * sizeof(float);
	return SUCCEEDED(device->CreateBuffer(&buffer, nullptr, &emberPixelConstants));
}

bool DX11Renderer::initialize(std::string &error)
{
	DX11DeviceClass *owner = Direct3D11_Device();
	DX11BackendClass *backend = Direct3D11_Backend();
	if (!owner || !backend) {
		error = "the shared clouds need the Direct3D 11 device";
		return false;
	}
	shutdown();
	const double started = DX11Resource_Milliseconds_Now();
	device = owner->Get_Device();
	context = owner->Get_Context();
	cameraCore.setFlowDomain(-1, -1, 1, 1);
	cameraCore.initialize();
	const unsigned width = config.volumeSide * HazardCloud::CacheColumns;
	const unsigned height = config.volumeSide * (config.slices / HazardCloud::CacheColumns);
	if (!makePrograms(backend) || !makeStates()
		|| !make(device, material, width, height, VolumeFormat, true)
		|| !make(device, snapshots[0].lighting, width, height, VolumeFormat, true)
		|| !make(device, snapshots[1].lighting, width, height, VolumeFormat, true)) {
		error = "the Direct3D 11 device refused the shared cloud programs";
		DEBUG_LOG(("HAZARDCLOUD: %s; Classic clouds stay\n", error.c_str()));
		shutdown();
		return false;
	}
	const unsigned volumes = 3, bytesPerVoxel = 8;
	statistics.volumeBytes = std::uint64_t(width) * height * volumes * bytesPerVoxel;
	// A program the shader cache lacks costs seconds of FXC here; the field tracking asks for
	// this at the first frame with Volumetric clouds, never on the frame a hazard opens.
	DEBUG_LOG(("HAZARDCLOUD: Direct3D 11 cloud programs made in %.1f ms\n", DX11Resource_Milliseconds_Now() - started));
	return true;
}

void DX11Renderer::shutdown()
{
	drop(fullscreen);
	for (ID3D11PixelShader *&program : pixel) drop(program);
	drop(emberVertex);
	drop(emberPixel);
	drop(point);
	drop(linear);
	drop(premultiplied);
	drop(additive);
	drop(rasterizer);
	drop(constantBuffer);
	drop(emberConstants);
	drop(emberPixelConstants);
	drop(material);
	drop(low);
	drop(heatView);
	drop(heatCopy);
	for (Snapshot &snapshot : snapshots)
		for (Surface *surface : { &snapshot.lighting, &snapshot.sources, &snapshot.bins, &snapshot.indices,
			&snapshot.flow, &snapshot.terrain }) drop(*surface);
	forgetSnapshots();
	device = nullptr;
	context = nullptr;
}

void DX11Renderer::setTerrain(const float *heights, unsigned side)
{
	if (heights) terrainValues.assign(heights, heights + std::size_t(side) * side);
	else terrainValues.clear();
	terrainSide = heights ? side : 0;
	rebakeRequested = true;
}

void DX11Renderer::forgetSnapshots()
{
	frontValid = baking = false;
	rebakeRequested = true;
	progress.cancel();
	lastBakeTick = -1;
	statistics.bakedSources = statistics.pendingSlices = 0;
	statistics.publicationAgeSeconds = 0;
}

void DX11Renderer::reset()
{
	wake.reset();
	forgetSnapshots();
	previousSources.clear();
	lastSeconds = -1;
	statistics.activeBodies = 0;
	statistics.maxDisturbance = 0;
}

// The heat's copy of the scene, remade when the scene's size or format changes.
bool DX11Renderer::makeHeatCopy(ID3D11RenderTargetView *scene, ID3D11Resource *resource)
{
	D3D11_TEXTURE2D_DESC description;
	static_cast<ID3D11Texture2D *>(resource)->GetDesc(&description);
	if (heatCopy) {
		D3D11_TEXTURE2D_DESC held;
		heatCopy->GetDesc(&held);
		if (held.Width == description.Width && held.Height == description.Height && held.Format == description.Format)
			return true;
		drop(heatView);
		drop(heatCopy);
	}
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	description.MiscFlags = 0;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.CPUAccessFlags = 0;
	description.SampleDesc.Count = 1;	// a multisampled scene is resolved into it
	description.SampleDesc.Quality = 0;
	D3D11_RENDER_TARGET_VIEW_DESC written;
	scene->GetDesc(&written);
	D3D11_SHADER_RESOURCE_VIEW_DESC view = {};
	view.Format = written.Format;
	view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	view.Texture2D.MipLevels = 1;
	return SUCCEEDED(device->CreateTexture2D(&description, nullptr, &heatCopy))
		&& SUCCEEDED(device->CreateShaderResourceView(heatCopy, &view, &heatView));
}

bool DX11Renderer::uploadTable(Surface &surface, std::vector<float> values, unsigned width)
{
	const std::size_t rowFloats = std::size_t(width) * DataComponents;
	const unsigned height = (std::max)(1u, unsigned((values.size() + rowFloats - 1) / rowFloats));
	if (!make(device, surface, width, height, DataFormat, false)) return false;
	values.resize(rowFloats * height);
	context->UpdateSubresource(surface.texture, 0, nullptr, values.data(), UINT(rowFloats * sizeof(float)), 0);
	return true;
}

// Moving supports, births, terrain and domain changes coalesce into the next snapshot; a bake
// under way is never restarted, so continuous motion still publishes.
bool DX11Renderer::beginBake(const Model &model, const Bounds &bounds, const Grid &grid, const SourceTables &tables,
	float seconds, long long tick, std::string &error)
{
	Snapshot &snapshot = snapshots[1 - front];
	const std::vector<float> wakes(wake.data(), wake.data() + std::size_t(wake.width()) * wake.height() * DataComponents);
	if (!uploadTable(snapshot.sources, tables.sources, DataWidth) || !uploadTable(snapshot.bins, tables.bins, DataWidth)
		|| !uploadTable(snapshot.indices, tables.indices, DataWidth) || !uploadTable(snapshot.flow, wakes, wake.width())
		|| (terrainSide && !make(device, snapshot.terrain, terrainSide, terrainSide, TerrainFormat, false))) {
		error = "the shared cloud tables were refused";
		return false;
	}
	if (terrainSide)
		context->UpdateSubresource(snapshot.terrain.texture, 0, nullptr, terrainValues.data(),
			UINT(terrainSide * sizeof(float)), 0);
	++statistics.interactionUploads;
	snapshot.fields = model.sources();
	snapshot.bounds = bounds;
	snapshot.grid = grid;
	snapshot.seconds = seconds;
	snapshot.activeSources = tables.active;
	snapshot.nuclear = tables.nuclear;
	snapshot.terrainSide = terrainSide;
	pendingTick = tick;
	rebakeRequested = false;
	// The first volume is baked whole: spread out, it left the clouds missing for two frames.
	slicesPerFrame = frontValid ? config.bakeSlicesPerFrame : config.slices;
	progress.begin(config.slices, slicesPerFrame);
	baking = true;
	return true;
}

void DX11Renderer::constantsFor(Constants &constants, const Snapshot &snapshot) const
{
	const Bounds &bounds = snapshot.bounds;
	const Grid &grid = snapshot.grid;
	HazardCloud::Uniforms &common = constants.common;
	common.Scene[3] = snapshot.seconds;
	common.Settings[0] = 1;
	common.Interaction[0] = bounds.minX;
	common.Interaction[1] = bounds.minY;
	common.Interaction[2] = 1.0f / (bounds.maxX - bounds.minX);
	common.Interaction[3] = 1.0f / (bounds.maxY - bounds.minY);
	common.FlowSettings[0] = 1;
	common.FlowSettings[1] = HazardCloud::MaximumDisplacement;
	const float columns = float(HazardCloud::CacheColumns);
	const float minimum[4] = { bounds.minX, bounds.minY, bounds.minZ, bounds.bottom };
	const float maximum[4] = { bounds.maxX, bounds.maxY, bounds.maxZ, bounds.top };
	const float volume[4] = { float(config.volumeSide), float(config.slices), columns, config.slices / columns };
	const float bins[4] = { grid.minX, grid.minY, grid.cellSize, float(grid.width) };
	const float data[4] = { float(grid.height), float(snapshot.fields.size()), float(snapshot.terrainSide), 0 };
	std::copy(minimum, minimum + 4, constants.minimum);
	std::copy(maximum, maximum + 4, constants.maximum);
	std::copy(volume, volume + 4, constants.grid);
	std::copy(bins, bins + 4, constants.bins);
	std::copy(data, data + 4, constants.data);
}

void DX11Renderer::coverSurface(const Surface &surface)
{
	const D3D11_VIEWPORT viewport = { 0, 0, float(surface.width), float(surface.height), 0, 1 };
	const D3D11_RECT all = { 0, 0, LONG(surface.width), LONG(surface.height) };
	context->RSSetViewports(1, &viewport);
	context->RSSetScissorRects(1, &all);
}

void DX11Renderer::draw(ShaderPass pass, const Snapshot &snapshot, ID3D11ShaderResourceView *depth,
	ID3D11RenderTargetView *target)
{
	// Unbound first: this pass may read what the one before it drew into, or the reverse.
	ID3D11ShaderResourceView *const none[Slots] = {};
	context->PSSetShaderResources(0, Slots, none);
	context->OMSetRenderTargets(1, &target, nullptr);
	ID3D11ShaderResourceView *const views[Slots] = {
		depth, snapshot.flow.view,
		pass >= ShaderPass::Composite ? low.view : nullptr,
		pass >= ShaderPass::Light ? material.view : nullptr,
		pass >= ShaderPass::Volume ? snapshot.lighting.view : nullptr,
		pass == ShaderPass::Heat ? heatView : nullptr,
		snapshot.terrainSide ? snapshot.terrain.view : nullptr,
		snapshot.sources.view, snapshot.bins.view, snapshot.indices.view };
	context->PSSetShaderResources(0, Slots, views);
	context->PSSetShader(pixel[unsigned(pass)], nullptr, 0);
	context->Draw(3, 0);
}

// A bounded number of slices each display frame. Lighting reads neighbouring slices, so it waits
// for the last one, and only a lit volume becomes the visible one.
void DX11Renderer::continueBake(Constants &constants, ID3D11ShaderResourceView *depth)
{
	Snapshot &snapshot = snapshots[1 - front];
	constantsFor(constants, snapshot);
	upload(context, constantBuffer, &constants, sizeof(constants));
	coverSurface(material);
	const LONG side = LONG(config.volumeSide), columns = LONG(HazardCloud::CacheColumns);
	unsigned written = 0;
	for (; !progress.complete() && written < slicesPerFrame; ++written) {
		const LONG slice = LONG(progress.next());
		const LONG left = slice % columns * side, top = slice / columns * side;
		const D3D11_RECT tile = { left, top, left + side, top + side };
		context->RSSetScissorRects(1, &tile);
		draw(ShaderPass::Inject, snapshot, depth, material.target);
	}
	statistics.maxSlicesPerFrame = (std::max)(statistics.maxSlicesPerFrame, written);
	if (!progress.complete()) return;
	coverSurface(snapshot.lighting);
	draw(ShaderPass::Light, snapshot, depth, snapshot.lighting.target);
	front = 1 - front;
	frontValid = true;
	baking = false;
	lastBakeTick = pendingTick;
	if (statistics.bakes++ == 0)
		DEBUG_LOG(("HAZARDCLOUD: Direct3D 11 shared volume lit, %u of %u clouds active\n",
			snapshot.activeSources, unsigned(snapshot.fields.size())));
}

// The embers, projected the way the scene is: half a pixel over, as the
// backend's own viewport sits for Direct3D 9's pixel centres.
void DX11Renderer::drawEmbers(const Snapshot &snapshot, const Constants &constants, const float viewProjection[16],
	const HazardCloud::Camera &camera, ID3D11ShaderResourceView *depth, unsigned width, unsigned height, float seconds)
{
	const float pixelConstants[4] = { 1.0f / width, 1.0f / height, 0, 0 };
	upload(context, emberPixelConstants, pixelConstants, sizeof(pixelConstants));
	const D3D11_VIEWPORT viewport = { float(camera.x) + 0.5f, float(camera.y) + 0.5f, float(camera.width),
		float(camera.height), camera.minZ, camera.maxZ };
	context->RSSetViewports(1, &viewport);
	context->VSSetShader(emberVertex, nullptr, 0);
	context->VSSetConstantBuffers(0, 1, &emberConstants);
	context->VSSetShaderResources(0, 1, &snapshot.terrain.view);
	context->VSSetSamplers(0, 1, &point);
	context->PSSetShaderResources(0, 1, &depth);
	context->PSSetShader(emberPixel, nullptr, 0);
	context->PSSetConstantBuffers(0, 1, &emberPixelConstants);
	context->OMSetBlendState(additive, nullptr, 0xffffffff);
	const float domain[4] = { snapshot.bounds.minX, snapshot.bounds.minY, snapshot.bounds.maxX, snapshot.bounds.maxY };
	const float sinceBake = (std::max)(0.0f, seconds - snapshot.seconds);
	for (const Source &source : snapshot.fields) {
		if (!source.active || !HazardCloud::emberField(source.field)) continue;
		HazardCloud::EmberConstants values;
		const unsigned count = HazardCloud::emberConstants(source.field, 0, source.terrain && snapshot.terrainSide,
			viewProjection, constants.common.Viewport, source.sourceAge + sinceBake, values);
		HazardCloud::setEmberTerrainDomain(domain, values);
		upload(context, emberConstants, &values, sizeof(values));
		context->Draw(count * 6, 0);
	}
	ID3D11ShaderResourceView *const none = nullptr;
	context->VSSetShaderResources(0, 1, &none);
	context->VSSetShader(fullscreen, nullptr, 0);
	context->PSSetConstantBuffers(0, 1, &constantBuffer);
	context->OMSetBlendState(premultiplied, nullptr, 0xffffffff);
}

bool DX11Renderer::render(const HazardCloud::Camera &camera, const Model &model, float seconds, std::string &error)
{
	DX11BackendClass *backend = Direct3D11_Backend();
	DX11DeviceClass *owner = Direct3D11_Device();
	if (!device || !backend || !owner || owner->Get_Device() != device) {
		error = "the Direct3D 11 device was replaced";
		return false;
	}
	// A mirror or the sun's map: Classic draws there. A screen filter's texture
	// carries the scene's depth, so the clouds go into it.
	ID3D11RenderTargetView *scene = backend->Scene_Target();
	if (!scene) {
		error = "the clouds are drawn over the scene alone";
		return false;
	}
	ID3D11DepthStencilView *sceneDepth = backend->Scene_Depth_Target();
	backend->Resolve_Scene_Depth();
	ID3D11ShaderResourceView *depth = owner->Get_Depth_Texture();
	ID3D11Resource *sceneResource = nullptr;
	scene->GetResource(&sceneResource);
	D3D11_TEXTURE2D_DESC sceneDescription;
	static_cast<ID3D11Texture2D *>(sceneResource)->GetDesc(&sceneDescription);
	sceneResource->Release();	// the device's own view keeps it alive
	const unsigned width = sceneDescription.Width, height = sceneDescription.Height;

	const Bounds bounds = model.slab(terrainValues);
	const Grid grid = model.buildBins(config.binCellSize);
	Constants constants = {};
	float viewProjection[16];
	if (!depth || !grid.valid()
		|| !cameraCore.buildUniforms(camera, width, height, constants.common, viewProjection)
		|| !make(device, low, (width + 1) / 2, (height + 1) / 2, VolumeFormat, true)) {
		error = "the shared clouds have no readable depth, source bins, camera or half resolution target";
		return false;
	}

	const bool domainChanged = !boundsValid || std::memcmp(&bounds, &previousBounds, sizeof(bounds)) != 0;
	if (domainChanged) {
		wake.moveDomain(bounds.minX, bounds.minY, bounds.maxX, bounds.maxY);
		previousBounds = bounds;
		boundsValid = true;
	}
	if (seconds < lastSeconds) {	// a replay jumped back
		wake.reset();
		forgetSnapshots();
	}
	const bool advanced = lastSeconds >= 0 && seconds > lastSeconds;
	if (advanced) wake.step(seconds - lastSeconds, bodies.data(), unsigned(bodies.size()));
	lastSeconds = seconds;
	if (!wake.valid()) {
		error = "the shared wake simulation is invalid";
		return false;
	}
	statistics.activeBodies = wake.activeBodies();
	statistics.maxDisturbance = wake.maxDisturbance();

	const SourceTables tables = packSources(model, grid);
	statistics.sources = unsigned(model.sources().size());
	statistics.activeSources = tables.active;
	statistics.maximumBinSources = tables.maximumBin;
	rebakeRequested = rebakeRequested || domainChanged || supportDiffers(tables.sources, previousSources)
		|| (!advanced && tables.sources != previousSources);
	previousSources = tables.sources;
	const long long tick = static_cast<long long>(std::floor(double(seconds) * config.bakesPerSecond + 0.0001));
	if (!baking && (!frontValid || tick != lastBakeTick || rebakeRequested)
		&& !beginBake(model, bounds, grid, tables, seconds, tick, error)) return false;
	const bool heat = config.heat && tables.nuclear;
	if (heat && !makeHeatCopy(scene, sceneResource)) {
		drop(heatView);
		drop(heatCopy);
		error = "the heat haze's copy of the scene was refused";
		return false;
	}

	// Everything below binds on the context behind the backend's back. What it
	// expects to find again is put back at the end, and it forgets the rest.
	// The backend never turns the scissor on, so only the viewport needs keeping.
	D3D11_VIEWPORT savedViewport;
	UINT viewportCount = 1;
	context->RSGetViewports(&viewportCount, &savedViewport);
	ID3D11SamplerState *const samplers[Slots] = {
		point, point, point, linear, linear, linear, point, point, point, point };
	context->IASetInputLayout(nullptr);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(fullscreen, nullptr, 0);
	context->RSSetState(rasterizer);
	context->OMSetDepthStencilState(nullptr, 0);
	context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
	context->PSSetSamplers(0, Slots, samplers);
	context->PSSetConstantBuffers(0, 1, &constantBuffer);
	if (baking) continueBake(constants, depth);
	statistics.pendingSlices = baking ? progress.remaining() : 0;

	const Snapshot &visible = snapshots[front];
	if (frontValid && tables.active) {
		statistics.bakedSources = visible.activeSources;
		statistics.publicationAgeSeconds = (std::max)(0.0f, seconds - visible.seconds);
		constantsFor(constants, visible);
		upload(context, constantBuffer, &constants, sizeof(constants));
		coverSurface(low);
		draw(ShaderPass::Volume, visible, depth, low.target);

		// Up into the scene over the camera's viewport. The depth is read as a
		// texture, so no depth buffer is bound and nothing tests against it.
		const D3D11_VIEWPORT viewport = { float(camera.x), float(camera.y), float(camera.width),
			float(camera.height), camera.minZ, camera.maxZ };
		const D3D11_RECT scissor = { LONG(camera.x), LONG(camera.y),
			LONG((std::min)(camera.x + camera.width, width)), LONG((std::min)(camera.y + camera.height, height)) };
		context->RSSetViewports(1, &viewport);
		context->RSSetScissorRects(1, &scissor);
		context->OMSetBlendState(premultiplied, nullptr, 0xffffffff);
		draw(ShaderPass::Composite, visible, depth, scene);
		if (visible.nuclear && config.embers) {
			drawEmbers(visible, constants, viewProjection, camera, depth, width, height, seconds);
			context->RSSetViewports(1, &viewport);
		}
		// The nuclear heat bends the scene as it stands now, smoke and embers in it.
		if (visible.nuclear && heat) {
			DX11Resource_Copy_Readable(context, heatCopy, sceneResource);
			draw(ShaderPass::Heat, visible, depth, scene);
		}
	}

	ID3D11ShaderResourceView *const none[Slots] = {};
	context->PSSetShaderResources(0, Slots, none);
	context->OMSetRenderTargets(1, &scene, sceneDepth);
	context->RSSetViewports(viewportCount, &savedViewport);
	backend->Forget_Bindings();
	++statistics.frames;
	return true;
}

} // namespace

// Asked for every cloud drawn, and only once HazardCloud::Supported has checked the formats.
bool Supported() { return Direct3D11_Backend() != nullptr; }

std::unique_ptr<Renderer> CreateRenderer() { return std::make_unique<DX11Renderer>(); }

} // namespace HazardCloudShared
