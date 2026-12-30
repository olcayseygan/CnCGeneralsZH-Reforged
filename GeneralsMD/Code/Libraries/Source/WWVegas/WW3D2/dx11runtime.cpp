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

#include "dx11runtime.h"
#include "Platform/SunShadow.h"

#include <deque>
#include <map>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "dx11backend.h"
#include "dx11device.h"
#include "dx11dlss.h"
#include "dx11framegen.h"
#include "dx11latency.h"
#include "dx11post.h"
#include "dx11texture.h"
#include "dx11twin.h"

static bool Requested = false;
static bool PresentRequested = false;
// The first refused present of the session, handed out once so a frozen picture leaves one line.
static HRESULT PresentFailure = S_OK;
static bool PresentFailureReported = false;
static bool VSyncRequested = false;
static unsigned SamplesRequested = 1;
static unsigned RenderScaleRequested = DX11DeviceClass::FULL_RENDER_SCALE;
static bool RenderScaleRefused = false;		// the chain could not draw the world small at the last ask
static bool Active = false;
static DX11DeviceClass Device;
static DX11BackendClass Backend;
static DX11PostProcessClass Post;
static unsigned TwinBuffers = 0;
static unsigned long long TwinBytes = 0;
static std::string DumpDirectory;

// The user's compiled programs: in the directory Direct3D11_Set_Shader_Cache_Directory names (the
// game's user data folder), or else the working directory, which for the game is Run/, next to the exe.
static const char * const SHADER_CACHE_FILE = "dx11shaders.cache";
static std::string ShaderCacheDirectory;
// The programs that ship with the game (DX11BackendClass::Load_Shipped_Programs), next to the exe.
static const char * const SHIPPED_SHADER_FILE = "dx11shaders.shipped";

// What -dx11post asked for, kept as the effects rather than as the text so a name nobody knows is
// refused when the switch is read and not once a frame.
static DX11PostEffect PostChain[DX11_POST_CHAIN_LIMIT];
static unsigned PostChainLength = 0;

// Which shipped shader each created Direct3D 9 shader came from.  Registered at load, read at every
// bind.  It outlives the shaders themselves, which cost the map an entry each and nothing else: the
// engine loads ten of them once and releases them when the game ends.
struct EngineShaderRecord
{
	EngineShaderProgram Program;
	std::string FileName;
};
static std::map<const void *, EngineShaderRecord> EngineShaders;

static const EngineShaderRecord & engine_shader_record(const void * shader)
{
	static const EngineShaderRecord UNKNOWN = { ENGINE_SHADER_NONE, "an unregistered shader" };

	std::map<const void *, EngineShaderRecord>::const_iterator entry = EngineShaders.find(shader);
	return (entry != EngineShaders.end()) ? entry->second : UNKNOWN;
}

// The GPU's own clock over every presented frame, read back without ever waiting for it.  A ring of
// GPU_TIMING_SLOTS disjoint brackets, each around four timestamps: the frame's first Begin_Scene since
// the last flip (so the water's reflection pass, which comes before the shadow map, counts as
// shadow), the end of the sun's depth map, the entry to Finish_Scene (the world is drawn, the post
// chain and the interface are not) and the last thing before Present.  Once a frame the oldest closed
// bracket is asked for its answer with DONOTFLUSH; one still unanswered when its slot comes round
// again is dropped, and so is one the driver says the clock jumped in.  Five queries a frame, cheap
// enough for every build; Direct3D11_Take_GPU_Report sums them.
enum GpuStamp { GPU_FRAME_BEGIN, GPU_SHADOW_END, GPU_SCENE_END, GPU_FRAME_END, GPU_STAMPS };
enum { GPU_TIMING_SLOTS = 4 };

struct GpuTimingSlot
{
	ID3D11Query * Clock;					// D3D11_QUERY_TIMESTAMP_DISJOINT around the stamps
	ID3D11Query * Stamps[GPU_STAMPS];
	bool Issued[GPU_STAMPS];
	bool Pending;							// closed, not read back yet
	unsigned Frame;
};
static GpuTimingSlot GpuSlots[GPU_TIMING_SLOTS];
static bool GpuTiming = false;
static bool FrameOpen = false;				// a Begin_Scene since the last flip
// ZHR_MOTION_PROBE: the scene's motion vectors made every frame and read back once a second into the
// DX11 GPU line, for proving them in a running game.
static const bool MotionProbe = getenv("ZHR_MOTION_PROBE") != NULL;
static bool WorldFinished = false;			// this frame's world is drawn (Direct3D11_Finish_Scene), for the menu backdrop
// The Upscaler's DLSS: started the first frame it is wanted (one try a device), whether this frame
// runs through it, the jitter sign it reads, and the last thing said about it for the log.
static DX11DlssClass Dlss;
static bool DlssStartTried = false;
static bool DlssThisFrame = false;
static const bool JitterSwitch = getenv("ZHR_JITTER") != NULL;
static std::deque<std::string> DlssReports;	// said and not yet taken by the game's log
static std::string DlssReportTaken;
static bool DlssHanded = false;			// this frame's chain was given DLSS and its inputs
static bool DlssDrewLastFrame = false;	// the last finished world frame went through DLSS
// Frame Generation: wanted (the option), this frame's world kept with its motion vectors, the
// generated pictures shown since the last DX11 GPU line, and the real presents' spacing, which a
// generated picture without vsync waits half of.
static DX11FrameGenClass FrameGen;
static bool FrameGenWanted = false;
static ID3D11ShaderResourceView * FrameGenMotion = NULL;
static unsigned FramesGenerated = 0;
static LARGE_INTEGER LastRealPresent;
static bool FrameGenKeepPending = false;
// A generated picture waits at most this long for its real one: a frame slower than this is a hitch
// and the next one should not wait on it.
static const double FRAME_GEN_LONGEST_WAIT_MS = 25.0;
static const double FRAME_GEN_SLEEP_MARGIN_MS = 1.0;
static const unsigned FRAME_GEN_QUEUE_WAIT_MS = 100;
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
static void hand_dlss_its_inputs();
static void say_dlss(const std::string & line);
static unsigned FrameNumber = 0;			// flips so far; frame n writes slot n % GPU_TIMING_SLOTS

// What the frames read back since the last report add up to.
struct GpuTotals
{
	unsigned Frames;
	unsigned Samples;
	unsigned DroppedBusy;
	unsigned DroppedDisjoint;
	unsigned BubblePairs;
	unsigned WaitTimeouts;
	unsigned QueueSamples;
	unsigned QueuedFrames;
	unsigned long long ConstantWrites;
	unsigned long long ConstantRenames;
	double FrameMs;
	double FrameMaxMs;
	double ShadowMs;
	double SceneMs;
	double PostMs;
	double BubbleMs;
	double WaitMs;
	double ScreenMs;
};
static GpuTotals GpuWindow;
static LARGE_INTEGER GpuWindowStart;
// The last frame read back, for the gap between its end and the next one's start.
static bool HaveLastGpuFrame = false;
static unsigned LastGpuFrame = 0;
static UINT64 LastGpuFrameEnd = 0;

static const double GPU_REPORT_INTERVAL_MS = 1000.0;
// The longest the top of a frame waits for room in the swap chain's queue.  Two queued frames at
// 20 Hz fit in it; anything past it is a queue that will not drain (a window the compositor stopped
// taking frames from), and the frame goes ahead rather than holding the logic with it.
static const unsigned FRAME_WAIT_LIMIT_MS = 100;

static double elapsed_ms(const LARGE_INTEGER & from, const LARGE_INTEGER & to)
{
	static LARGE_INTEGER frequency = { 0 };
	if (frequency.QuadPart == 0) {
		QueryPerformanceFrequency(&frequency);
	}
	return (double)(to.QuadPart - from.QuadPart) * 1000.0 / (double)frequency.QuadPart;
}

static void release_query(ID3D11Query *& query)
{
	if (query != NULL) {
		query->Release();
		query = NULL;
	}
}

static void release_gpu_timing()
{
	for (unsigned slot = 0; slot < GPU_TIMING_SLOTS; ++slot) {
		release_query(GpuSlots[slot].Clock);
		for (unsigned stamp = 0; stamp < GPU_STAMPS; ++stamp) {
			release_query(GpuSlots[slot].Stamps[stamp]);
		}
		GpuSlots[slot].Pending = false;
	}
	GpuTiming = false;
	FrameOpen = false;
	HaveLastGpuFrame = false;
}

// A driver that refuses a timestamp query leaves the frame untimed and nothing else.
static void create_gpu_timing()
{
	ID3D11Device * device = Device.Get_Device();
	const D3D11_QUERY_DESC clock = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
	const D3D11_QUERY_DESC stamp = { D3D11_QUERY_TIMESTAMP, 0 };
	GpuTiming = true;
	for (unsigned slot = 0; slot < GPU_TIMING_SLOTS && GpuTiming; ++slot) {
		GpuTiming = SUCCEEDED(device->CreateQuery(&clock, &GpuSlots[slot].Clock));
		for (unsigned index = 0; index < GPU_STAMPS && GpuTiming; ++index) {
			GpuTiming = SUCCEEDED(device->CreateQuery(&stamp, &GpuSlots[slot].Stamps[index]));
		}
	}
	if (!GpuTiming) {
		release_gpu_timing();
	}
}

// The oldest closed bracket, if the GPU has answered it.  Never waits and never flushes: an answer
// that is not there yet is asked for again next frame.
static void read_oldest_gpu_frame()
{
	ID3D11DeviceContext * context = Device.Get_Context();
	for (unsigned age = GPU_TIMING_SLOTS; age > 0; --age) {
		GpuTimingSlot & slot = GpuSlots[(FrameNumber - age) % GPU_TIMING_SLOTS];
		if (!slot.Pending) {
			continue;
		}
		D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock;
		if (context->GetData(slot.Clock, &clock, sizeof(clock), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) {
			return;
		}
		UINT64 stamps[GPU_STAMPS];
		for (unsigned index = 0; index < GPU_STAMPS; ++index) {
			if (slot.Issued[index] && context->GetData(slot.Stamps[index], &stamps[index],
					sizeof(stamps[index]), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) {
				return;
			}
		}
		slot.Pending = false;
		if (clock.Disjoint) {
			GpuWindow.DroppedDisjoint++;
			HaveLastGpuFrame = false;
			return;
		}
		// A frame with no shadow map spent nothing on one, and a frame that never reached
		// Finish_Scene (a menu, a loading screen) was scene to the end.
		if (!slot.Issued[GPU_SHADOW_END]) {
			stamps[GPU_SHADOW_END] = stamps[GPU_FRAME_BEGIN];
		}
		if (!slot.Issued[GPU_SCENE_END]) {
			stamps[GPU_SCENE_END] = stamps[GPU_FRAME_END];
		}
		const double ms_per_tick = 1000.0 / (double)clock.Frequency;
		const double frame_ms = (double)(stamps[GPU_FRAME_END] - stamps[GPU_FRAME_BEGIN]) * ms_per_tick;
		GpuWindow.Samples++;
		GpuWindow.FrameMs += frame_ms;
		if (frame_ms > GpuWindow.FrameMaxMs) {
			GpuWindow.FrameMaxMs = frame_ms;
		}
		GpuWindow.ShadowMs += (double)(stamps[GPU_SHADOW_END] - stamps[GPU_FRAME_BEGIN]) * ms_per_tick;
		GpuWindow.SceneMs += (double)(stamps[GPU_SCENE_END] - stamps[GPU_SHADOW_END]) * ms_per_tick;
		GpuWindow.PostMs += (double)(stamps[GPU_FRAME_END] - stamps[GPU_SCENE_END]) * ms_per_tick;
		// The GPU sat idle from the last frame's end to this one's start: the frame it had to wait for.
		if (HaveLastGpuFrame && slot.Frame == LastGpuFrame + 1 && stamps[GPU_FRAME_BEGIN] >= LastGpuFrameEnd) {
			GpuWindow.BubbleMs += (double)(stamps[GPU_FRAME_BEGIN] - LastGpuFrameEnd) * ms_per_tick;
			GpuWindow.BubblePairs++;
		}
		HaveLastGpuFrame = true;
		LastGpuFrame = slot.Frame;
		LastGpuFrameEnd = stamps[GPU_FRAME_END];
		return;
	}
}

static void stamp_gpu_frame(GpuStamp stamp)
{
	if (!GpuTiming || !FrameOpen) {
		return;
	}
	GpuTimingSlot & slot = GpuSlots[FrameNumber % GPU_TIMING_SLOTS];
	// The first of each per frame: a second view (the observer's split) draws its own shadow map and
	// finishes its own scene, and those count with what follows them.
	if (!slot.Issued[stamp]) {
		Device.Get_Context()->End(slot.Stamps[stamp]);
		slot.Issued[stamp] = true;
	}
}

// The swap chain's queue, waited on once a presented frame: by the engine at the top of its pass,
// before the input is read (Direct3D11_Wait_For_Frame), or failing that by the frame's first
// Begin_Scene.  The queue's depth and its age on the screen are read here too, once a frame.
static void wait_for_frame()
{
	if (!PresentRequested) {
		return;
	}
	LARGE_INTEGER before;
	LARGE_INTEGER after;
	QueryPerformanceCounter(&before);
	if (!Device.Wait_For_Frame(FRAME_WAIT_LIMIT_MS)) {
		GpuWindow.WaitTimeouts++;
	}
	QueryPerformanceCounter(&after);
	GpuWindow.WaitMs += elapsed_ms(before, after);
}

// Only with the vsync on, where the queue fills and the wait is most of a refresh (4.1 ms a frame at
// 164 Hz, Twilight Flame, 8 AIs).  With it off the wait was 0.36 ms uncapped and 0.03 under a cap,
// nothing to gain, and a wait ahead of the client update keeps that update from running beside the
// GPU's last frame, so the free frame rate keeps the scene's own wait.
void Direct3D11_Wait_For_Frame()
{
	if (Active && !FrameOpen && VSyncRequested) {
		wait_for_frame();
	}
}

// The top of a presented frame, its first Begin_Scene since the last flip, and the GPU's clock starts.
static void begin_frame()
{
	wait_for_frame();
	Direct3D11_Latency_Mark_Frame_Start();
	unsigned queued = 0;
	double present_to_screen_ms = 0.0;
	if (PresentRequested && Device.Queue_Statistics(queued, present_to_screen_ms)) {
		GpuWindow.QueueSamples++;
		GpuWindow.QueuedFrames += queued;
		GpuWindow.ScreenMs += present_to_screen_ms;
	}
	FrameOpen = true;
	WorldFinished = false;
	if (!GpuTiming) {
		return;
	}
	read_oldest_gpu_frame();
	GpuTimingSlot & slot = GpuSlots[FrameNumber % GPU_TIMING_SLOTS];
	if (slot.Pending) {
		slot.Pending = false;
		GpuWindow.DroppedBusy++;
	}
	ID3D11DeviceContext * context = Device.Get_Context();
	context->Begin(slot.Clock);
	context->End(slot.Stamps[GPU_FRAME_BEGIN]);
	for (unsigned index = 0; index < GPU_STAMPS; ++index) {
		slot.Issued[index] = (index == GPU_FRAME_BEGIN);
	}
	slot.Frame = FrameNumber;
}

// The flip: the last stamp and the bracket close, and the next Begin_Scene opens a new frame.
static void end_frame()
{
	if (GpuTiming && FrameOpen) {
		stamp_gpu_frame(GPU_FRAME_END);
		GpuTimingSlot & slot = GpuSlots[FrameNumber % GPU_TIMING_SLOTS];
		Device.Get_Context()->End(slot.Clock);
		slot.Pending = true;
	}
	FrameOpen = false;
	FrameNumber++;
	GpuWindow.Frames++;
}

const char * Direct3D11_Take_GPU_Report()
{
	if (!Active) {
		return NULL;
	}
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	if (GpuWindowStart.QuadPart == 0) {
		GpuWindowStart = now;
		return NULL;
	}
	const double wall_ms = elapsed_ms(GpuWindowStart, now);
	if (wall_ms < GPU_REPORT_INTERVAL_MS) {
		return NULL;
	}

	const GpuTotals & window = GpuWindow;
	const double samples = (window.Samples > 0) ? (double)window.Samples : 1.0;
	const double frames = (window.Frames > 0) ? (double)window.Frames : 1.0;
	const double seconds = wall_ms / 1000.0;
	const double queue_samples = (window.QueueSamples > 0) ? (double)window.QueueSamples : 1.0;
	static char line[1024];
	const int written = snprintf(line, sizeof(line),
		"%.1f fps | gpu frame avg %.2f max %.2f ms | shadow %.2f scene %.2f post+ui %.2f ms | bubble %.2f ms"
		" | busy %.0f%% | %u samples, dropped %u busy %u disjoint | latency wait %.2f ms a frame, %u timed out"
		" | queued %.2f frames, present to screen %.2f ms (%u samples)"
		" | %.0f constant writes/s, %.0f renames/s",
		window.Frames / seconds, window.FrameMs / samples, window.FrameMaxMs,
		window.ShadowMs / samples, window.SceneMs / samples, window.PostMs / samples,
		(window.BubblePairs > 0) ? window.BubbleMs / window.BubblePairs : 0.0,
		100.0 * window.FrameMs / wall_ms, window.Samples, window.DroppedBusy, window.DroppedDisjoint,
		window.WaitMs / frames, window.WaitTimeouts,
		window.QueuedFrames / queue_samples, window.ScreenMs / queue_samples, window.QueueSamples,
		(double)window.ConstantWrites / seconds, (double)window.ConstantRenames / seconds);
	const char * latency = Direct3D11_Latency_Report();
	int length = written;
	if (latency != NULL && length > 0 && (size_t)length < sizeof(line)) {
		length += snprintf(line + length, sizeof(line) - length, " | %s", latency);
	}
	if (FrameGenWanted && length > 0 && (size_t)length < sizeof(line)) {
		length += snprintf(line + length, sizeof(line) - length, " | generated %.1f/s",
			FramesGenerated / seconds);
	}
	FramesGenerated = 0;
	if (MotionProbe && length > 0 && (size_t)length < sizeof(line)) {
		snprintf(line + length, sizeof(line) - length, " | %s", Backend.Motion_Report().c_str());
	}
	memset(&GpuWindow, 0, sizeof(GpuWindow));
	GpuWindowStart = now;
	return line;
}

bool Direct3D11_Has_Frame_Wait()
{
	return Active && Device.Has_Frame_Wait();
}

const char * Direct3D11_Constant_Path()
{
	return Active ? Backend.Constant_Path() : "";
}

void Direct3D11_Enable(bool enabled)
{
	Requested = enabled;
}

bool Direct3D11_Is_Enabled()
{
	return Requested;
}

bool Direct3D11_Create(HWND window, unsigned width, unsigned height)
{
	if (!Requested || Active) {
		return Active;
	}

	Device.Request_Sample_Count(SamplesRequested);
	if (!Device.Create(window, width, height)) {
		return false;
	}
	if (!Backend.Initialise(&Device)) {
		Device.Release();
		return false;
	}
	// A developer's switch beside DLSS, the one reader that resolves the jitter: on its own it shakes
	// the picture by up to half a pixel.
	Backend.Set_Camera_Jitter(JitterSwitch);

	Backend.Set_Dump_Directory(DumpDirectory.c_str());
	std::string cache_path = ShaderCacheDirectory;
	if (!cache_path.empty() && cache_path[cache_path.size() - 1] != '\\' && cache_path[cache_path.size() - 1] != '/') {
		cache_path += '\\';
	}
	cache_path += SHADER_CACHE_FILE;
	Backend.Set_Shader_Cache_Path(cache_path.c_str());
	Backend.Load_Shipped_Programs(SHIPPED_SHADER_FILE);
	Backend.Set_Compile_Off_Frame(true);
	if (Device.Get_Sample_Count() > 1 && !Backend.Make_Depth_Resolve()) {
		Device.Drop_Multisampling();
	}

	// The chain is the one thing here that is allowed to fail without taking the backend with it:
	// a machine whose compiler refuses the passes still gets the frame, just not the effect.
	if (Post.Initialise(&Device)) {
		Post.Set_Chain(PostChain, PostChainLength);
	}

	create_gpu_timing();
	Direct3D11_Latency_Start(Device.Get_Device());
	Active = true;
	return true;
}

void Direct3D11_Release()
{
	if (!Active) {
		return;
	}
	Direct3D11_Latency_Stop();
	Dlss.Stop(Device.Get_Device());
	DlssStartTried = false;
	DlssThisFrame = false;
	FrameGen.Release();
	FrameGenMotion = NULL;
	release_gpu_timing();
	Post.Shutdown();
	Device.Set_Scene_View(NULL);
	Backend.Shutdown();
	Direct3D11_Release_Frame_Copies();
	Device.Release();
	Active = false;
}

void Direct3D11_Set_Sample_Count(unsigned samples)
{
	SamplesRequested = samples;
}

void Direct3D11_Set_Render_Scale(unsigned percent)
{
	RenderScaleRefused = RenderScaleRefused && percent == RenderScaleRequested;
	RenderScaleRequested = percent;
}

unsigned Direct3D11_Render_Scale()
{
	return Active ? Device.Get_Render_Scale() : DX11DeviceClass::FULL_RENDER_SCALE;
}

// Right after a present, where nothing but the swap chain is bound: a change rebuilds the depth
// views and the chain's targets, and a frame already open could hold the old ones (the water's
// reflection opens it with a target of its own bound).
static void follow_render_scale()
{
	const unsigned wanted = RenderScaleRefused ? DX11DeviceClass::FULL_RENDER_SCALE : RenderScaleRequested;
	if (wanted == Device.Get_Render_Scale()) {
		return;
	}
	// A refused depth puts the device back on 100; asking again every frame would rebuild the views
	// twice a frame for nothing.
	if (!Device.Set_Render_Scale(wanted) || Device.Get_Render_Scale() != wanted) {
		RenderScaleRefused = true;
	}
	Backend.Forget_Bindings();
}

unsigned Direct3D11_Sample_Count()
{
	return (Active && Device.Get_Sample_Count() > 1) ? Device.Get_Sample_Count() : 0;
}

bool Direct3D11_Resize(unsigned width, unsigned height)
{
	if (!Active) {
		return false;
	}
	if (Device.Get_Width() == width && Device.Get_Height() == height) {
		return true;
	}
	return Device.Resize(width, height);
}

bool Direct3D11_Is_Active()
{
	return Active;
}

DX11DeviceClass * Direct3D11_Device()
{
	return Active ? &Device : NULL;
}

DX11BackendClass * Direct3D11_Backend()
{
	return Active ? &Backend : NULL;
}

void Direct3D11_Mirror_Render_State(unsigned state, unsigned value)
{
	if (Active) {
		Backend.Set_Render_State(static_cast<D3DRENDERSTATETYPE>(state), value);
	}
}

void Direct3D11_Mirror_Texture_Stage_State(unsigned stage, unsigned state, unsigned value)
{
	if (Active) {
		Backend.Set_Texture_Stage_State(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(state), value);
	}
}

void Direct3D11_Mirror_Sampler_State(unsigned sampler, unsigned state, unsigned value)
{
	if (Active) {
		Backend.Set_Sampler_State(sampler, static_cast<D3DSAMPLERSTATETYPE>(state), value);
	}
}

void Direct3D11_Mirror_Transform(unsigned transform, const float matrix[16])
{
	if (Active) {
		Backend.Set_Transform(static_cast<D3DTRANSFORMSTATETYPE>(transform), matrix);
	}
}

void Direct3D11_Mirror_Material(const float ambient[4], const float diffuse[4],
	const float specular[4], const float emissive[4], float power)
{
	if (Active) {
		Backend.Set_Material(ambient, diffuse, specular, emissive, power);
	}
}

void Direct3D11_Mirror_Light(unsigned index, unsigned type, const float position[4],
	const float direction[4], const float diffuse[4], const float specular[4],
	const float attenuation[4], const float spot[4], const float ambient[4])
{
	if (Active) {
		Backend.Set_Light(index, type, position, direction, diffuse, specular, attenuation, spot, ambient);
	}
}

void Direct3D11_Mirror_Light_Disabled(unsigned index)
{
	if (Active) {
		Backend.Disable_Light(index);
	}
}

static DX11BufferTwinClass * count_twin(DX11BufferTwinClass * twin, unsigned byte_count)
{
	if (twin != NULL) {
		TwinBuffers++;
		TwinBytes += byte_count;
	}
	return twin;
}

DX11BufferTwinClass * Direct3D11_Twin_Vertex_Buffer(unsigned byte_count, bool dynamic)
{
	if (!Active) {
		return NULL;
	}
	return count_twin(
		DX11Twin_Create_Vertex_Buffer(Device.Get_Device(), Device.Get_Context(), byte_count,
			dynamic),
		byte_count);
}

DX11BufferTwinClass * Direct3D11_Twin_Index_Buffer(unsigned byte_count, bool dynamic)
{
	if (!Active) {
		return NULL;
	}
	return count_twin(
		DX11Twin_Create_Index_Buffer(Device.Get_Device(), Device.Get_Context(), byte_count,
			dynamic),
		byte_count);
}

void Direct3D11_Mark_Surface_Dirty(struct IDirect3DSurface9 * surface)
{
	if (!Active || surface == NULL) {
		return;
	}
	DX11Texture_Mark_Dirty(surface);
}

// Direct3D11_Set_Scene_Stand_In's texture and surface.
static struct IDirect3DBaseTexture9 * SceneStandInTexture = NULL;
static struct IDirect3DSurface9 * SceneStandInSurface = NULL;

// Direct3D11_Set_Shroud's texture while its soft picture stands: every bind of it, a stage's or the
// haze's, takes the picture instead of the copy a texel a cell.
static struct IDirect3DBaseTexture9 * ShroudTexture = NULL;

// The copy of the texture, or the soft shroud for the shroud's texture.
static ID3D11ShaderResourceView * mirror_or_soft_shroud(struct IDirect3DBaseTexture9 * texture,
	unsigned * self_lit = NULL)
{
	if (texture == NULL) {
		return NULL;
	}
	ID3D11ShaderResourceView * const soft = (texture == ShroudTexture) ? Post.Soft_Shroud() : NULL;
	return (soft != NULL) ? soft
		: DX11Texture_Mirror(Device.Get_Device(), Device.Get_Context(), texture, self_lit);
}

void Direct3D11_Mirror_Texture(unsigned stage, struct IDirect3DBaseTexture9 * texture)
{
	if (!Active) {
		return;
	}
	unsigned self_lit = 0;
	ID3D11ShaderResourceView * view = mirror_or_soft_shroud(texture, &self_lit);
	if (texture != NULL && texture == SceneStandInTexture) {
		Backend.Set_Scene_Stand_In(view);
	}
	Backend.Set_Texture(stage, view);
	if (stage == 0) {
		Backend.Set_Self_Lit(self_lit);
	}
	Backend.Set_Texture_Missing(stage, texture != NULL && view == NULL);
}

void Direct3D11_Set_Haze_Shroud(struct IDirect3DBaseTexture9 * texture, const float rect[4])
{
	if (!Active) {
		return;
	}
	DX11Post_Set_Haze_Shroud(mirror_or_soft_shroud(texture), rect);
}

// The shroud's three programs out of the backend's cache, or compiled into it.  Nothing once loaded or
// refused.
static void load_shroud_programs()
{
	if (!Post.Wants_Shroud_Programs()) {
		return;
	}
	for (unsigned index = 0; index < DX11PostProcessClass::SHROUD_PROGRAMS; ++index) {
		std::vector<unsigned char> code;
		if (Backend.Compile_Pixel_Program(Post.Shroud_Program_Source(index), "dx11shroud", code) && !code.empty()) {
			Post.Load_Shroud_Program(index, &code[0], code.size());
		} else {
			Post.Load_Shroud_Program(index, NULL, 0);
		}
	}
}

void Direct3D11_Prepare_Shroud()
{
	if (Active) {
		load_shroud_programs();
	}
}

void Direct3D11_Set_Shroud(struct IDirect3DBaseTexture9 * texture, float seconds, bool written, float fog_light,
	bool fogged)
{
	ShroudTexture = NULL;
	if (!Active) {
		return;
	}
	if (texture == NULL) {
		Post.Soften_Shroud(NULL, 0.0f, false, -1.0f, true);
		return;
	}
	// Built at the map's load (Direct3D11_Prepare_Shroud); here only when the Classic setting went
	// off in a match.
	load_shroud_programs();
	ID3D11ShaderResourceView * const cells = DX11Texture_Mirror(Device.Get_Device(), Device.Get_Context(), texture);
	if (Post.Soften_Shroud(cells, seconds, written, fog_light, fogged) != NULL) {
		ShroudTexture = texture;
	}
	// The passes bound their own targets, programs and states on the context, and the picture the
	// stages may still hold was a target a moment ago.
	Backend.Forget_Bindings();
}

void Direct3D11_Set_Atmosphere(const float horizon[3], const float tint[3], float start, float scale,
	float strength, float ground, float map_width, float map_height, struct IDirect3DBaseTexture9 * sky)
{
	if (!Active) {
		return;
	}
	DX11Post_Set_Atmosphere(horizon, tint, start, scale, strength, ground, map_width, map_height, sky == NULL
		? NULL
		: DX11Texture_Mirror(Device.Get_Device(), Device.Get_Context(), sky));
}

void Direct3D11_Set_Headlights(const float * lights, unsigned count, const float gain[3])
{
	if (Active) {
		Backend.Set_Headlights(lights, count, gain);
	}
}

void Direct3D11_Set_Blast_Lights(const float * lights, unsigned count)
{
	if (Active) {
		Backend.Set_Blast_Lights(lights, count);
	}
}

bool Direct3D11_Lights_Per_Pixel()
{
	return Active && Backend.Lights_Per_Pixel();
}

static_assert(DIRECT3D11_TERRAIN_LIGHT_FLOATS == TERRAIN_LIGHT_FLOATS, "the terrain's light and the backend's differ in size");

void Direct3D11_Set_Terrain_Relight(bool on)
{
	if (Active) {
		Backend.Set_Terrain_Relight(on);
	}
}

void Direct3D11_Set_Terrain_Light(const float * light)
{
	if (Active) {
		Backend.Set_Terrain_Light(light);
	}
}

bool Direct3D11_Set_Terrain_Heights(const unsigned char * heights, unsigned width, unsigned height)
{
	return Active && Backend.Set_Terrain_Heights(heights, width, height);
}

bool Direct3D11_Holds_Terrain_Heights()
{
	return Active && Backend.Holds_Terrain_Heights();
}

void Direct3D11_Set_Terrain_Relief(bool on, bool road)
{
	if (Active) {
		Backend.Set_Terrain_Relief(on, road);
	}
}

bool Direct3D11_Set_Terrain_Close_Sheets(const unsigned char * colour, const unsigned char * surface,
	unsigned side, unsigned levels, unsigned grounds)
{
	return Active && Backend.Set_Terrain_Close_Sheets(colour, surface, side, levels, grounds);
}

bool Direct3D11_Holds_Terrain_Close_Sheets()
{
	return Active && Backend.Holds_Terrain_Close_Sheets();
}

bool Direct3D11_Set_Terrain_Calm_Map(const unsigned char * rgba, unsigned width, unsigned height)
{
	return Active && Backend.Set_Terrain_Calm_Map(rgba, width, height);
}

void Direct3D11_Set_Terrain_Road_Ground(unsigned ground)
{
	if (Active) {
		Backend.Set_Terrain_Road_Ground(ground);
	}
}

bool Direct3D11_Set_Terrain_Relief_Map(const unsigned char * rgba, unsigned width, unsigned height)
{
	return Active && Backend.Set_Terrain_Relief_Map(rgba, width, height);
}

bool Direct3D11_Holds_Terrain_Relief()
{
	return Active && Backend.Holds_Terrain_Relief();
}

bool Direct3D11_Set_Terrain_Ledges_Map(const unsigned int * texels, unsigned width, unsigned height)
{
	return Active && Backend.Set_Terrain_Ledges_Map(texels, width, height);
}

void Direct3D11_Set_Terrain_Snow(bool on, bool road)
{
	if (Active) {
		Backend.Set_Terrain_Snow(on, road);
	}
}

bool Direct3D11_Set_Terrain_Snow_Maps(const unsigned char * drifts, unsigned drifts_width, unsigned drifts_height,
	const unsigned char * tracks, unsigned tracks_width, unsigned tracks_height)
{
	return Active && Backend.Set_Terrain_Snow_Maps(drifts, drifts_width, drifts_height, tracks, tracks_width,
		tracks_height);
}

void Direct3D11_Update_Terrain_Tracks(const unsigned char * texels, unsigned pitch, unsigned x, unsigned y,
	unsigned width, unsigned height)
{
	if (Active) {
		Backend.Update_Terrain_Tracks(texels, pitch, x, y, width, height);
	}
}

bool Direct3D11_Holds_Terrain_Snow()
{
	return Active && Backend.Holds_Terrain_Snow();
}

bool Direct3D11_Set_Trodden_Grass_Map(const unsigned char * texels, unsigned width, unsigned height)
{
	return Active && Backend.Set_Trodden_Grass_Map(texels, width, height);
}

void Direct3D11_Update_Trodden_Grass(const unsigned char * texels, unsigned pitch, unsigned x, unsigned y,
	unsigned width, unsigned height)
{
	if (Active) {
		Backend.Update_Trodden_Grass(texels, pitch, x, y, width, height);
	}
}

bool Direct3D11_Holds_Trodden_Grass()
{
	return Active && Backend.Holds_Trodden_Grass();
}

void Direct3D11_Set_Soft_Particles(bool soft)
{
	if (Active) {
		Backend.Set_Soft_Particles(soft);
	}
}

void Direct3D11_Take_Scene_Depth()
{
	if (Active) {
		Backend.Take_Scene_Depth();
	}
}

void Direct3D11_Allow_Soft_Particles(bool allowed)
{
	Backend.Allow_Soft_Particles(allowed);
}

bool Direct3D11_Begin_Shadow_Map(unsigned size)
{
	return Active ? Backend.Begin_Shadow_Map(size) : false;
}

void Direct3D11_End_Shadow_Map()
{
	if (Active) {
		Backend.End_Shadow_Map();
		stamp_gpu_frame(GPU_SHADOW_END);
	}
}

bool Direct3D11_Shadow_Map_Bound()
{
	return Active ? Backend.Shadow_Map_Bound() : false;
}

void Direct3D11_Set_Shadow_Parameters(float bias, float strength, float widest_radius_in_texels,
	float narrowest_radius_in_texels, float texels_per_unit_of_gap, float units_per_unit_of_depth,
	float sky_fill)
{
	if (Active) {
		Backend.Set_Shadow_Parameters(bias, strength, widest_radius_in_texels,
			narrowest_radius_in_texels, texels_per_unit_of_gap, units_per_unit_of_depth, sky_fill);
	}
}

bool Direct3D11_Fill_Smoke_Map(const float * casters, unsigned count, float strength)
{
	return Active ? Backend.Fill_Smoke_Map(casters, count, strength) : false;
}

bool Direct3D11_Upload_Shadow_Casters(const float * const * worlds, const unsigned * first_bones,
	unsigned instance_count, const float * const * bones, unsigned bone_count,
	void (*parallel_for)(int count, int granularity, void (*work)(int index, void * context), void * context))
{
	return Active && Backend.Upload_Shadow_Casters(worlds, first_bones, instance_count, bones, bone_count, parallel_for);
}

bool Direct3D11_Upload_Shadow_Skin(const DX11ShadowSkinVertex * vertices, unsigned count,
	unsigned & first_vertex)
{
	return Active && Backend.Upload_Shadow_Skin(
		reinterpret_cast<const DX11BackendClass::ShadowSkinVertex *>(vertices), count, first_vertex);
}

unsigned Direct3D11_Shadow_Skin_Generation()
{
	return Backend.Shadow_Skin_Generation();
}

bool Direct3D11_Draw_Shadow_Casters(const DX11ShadowCasterRun * runs, unsigned run_count)
{
	if (!Active) {
		return false;
	}
	static std::vector<DX11BackendClass::ShadowCasterRun> backend_runs;
	backend_runs.resize(run_count);
	for (unsigned index = 0; index < run_count; ++index) {
		const DX11ShadowCasterRun & run = runs[index];
		DX11BackendClass::ShadowCasterRun & backend_run = backend_runs[index];
		backend_run.Kind = static_cast<DX11BackendClass::ShadowCasterKind>(run.Kind);
		backend_run.Vertices = (run.Vertices != NULL) ? run.Vertices->Buffer() : NULL;
		backend_run.Stride = run.Stride;
		backend_run.TextureOffset = run.TextureOffset;
		backend_run.Indices = run.Indices->Buffer();
		backend_run.StartIndex = run.StartIndex;
		backend_run.IndexCount = run.IndexCount;
		backend_run.BaseVertex = run.BaseVertex;
		backend_run.Strip = run.Strip;
		backend_run.CullMode = run.CullMode;
		backend_run.DepthFunction = run.DepthFunction;
		backend_run.FirstInstance = run.FirstInstance;
		backend_run.InstanceCount = run.InstanceCount;
	}
	return Backend.Draw_Shadow_Casters(run_count ? &backend_runs[0] : NULL, run_count);
}

void Direct3D11_Set_Scene_View(const float view[16])
{
	if (Active) {
		Backend.Set_Scene_View(view);
	}
}

void Direct3D11_Set_Motion_View(const float view[16])
{
	if (Active) {
		Backend.Set_Motion_View(view);
	}
}

void Direct3D11_Jitter_Projection(float projection[16])
{
	if (Active) {
		Backend.Apply_Camera_Jitter(projection);
	}
}

void Direct3D11_Set_Smoke_Glow(bool glow)
{
	if (Active) {
		Backend.Set_Smoke_Glow(glow);
	}
}

void Direct3D11_Set_Card_Look(RenderParticles::CardLook look)
{
	if (Active) {
		Backend.Set_Card_Look(look);
	}
}

bool Direct3D11_Instancing_Ready()
{
	static const bool turned_off = getenv("ZHR_NO_INSTANCING") != NULL;
	return !turned_off && Direct3D11_Present_Is_Enabled() && Backend.Instancing_Ready();
}

bool Direct3D11_Set_Instances(const float * const * worlds, unsigned count)
{
	return Active && Backend.Set_Instances(worlds, count);
}

bool Direct3D11_Instanced_Draw_Made()
{
	return Active && Backend.Instanced_Draw_Made();
}

void Direct3D11_Instancing_Statistics(unsigned long long & draws, unsigned long long & instances)
{
	Backend.Instancing_Statistics(draws, instances);
}

void Direct3D11_Set_Heat_Splats(const float * splats, unsigned count)
{
	if (!Active) {
		return;
	}
	// Called every particle pass while the switch is on, fires or none, so the programs are made on
	// the first one (the shell map, a match's first frame) and through the cache.
	if (Post.Wants_Heat_Haze_Programs()) {
		for (unsigned index = 0; index < DX11PostProcessClass::HEAT_HAZE_PROGRAMS; ++index) {
			std::vector<unsigned char> code;
			if (Backend.Compile_Program(Post.Heat_Haze_Program_Source(index), "dx11heat",
					Post.Heat_Haze_Program_Profile(index), code) && !code.empty()) {
				Post.Load_Heat_Haze_Program(index, &code[0], code.size());
			} else {
				Post.Load_Heat_Haze_Program(index, NULL, 0);
			}
		}
	}
	Post.Set_Heat_Splats(splats, count);
}

void Direct3D11_Set_Emissive(bool emissive)
{
	if (Active) {
		Backend.Set_Emissive(emissive);
	}
}

void Direct3D11_Set_Team_Glow(bool glow)
{
	if (Active) {
		Backend.Set_Team_Glow(glow);
	}
}

void Direct3D11_Mark_Texture_Self_Lit(struct IDirect3DBaseTexture9 * texture, unsigned kind)
{
	if (Active) {
		DX11Texture_Mark_Self_Lit(texture, kind);
	}
}

void Direct3D11_Set_Self_Lit_Gain(float gain)
{
	if (Active) {
		Backend.Set_Self_Lit_Gain(gain);
	}
}

void Direct3D11_Set_Hemi_Ambient(bool hemi)
{
	if (Active) {
		Backend.Set_Hemi_Ambient(hemi);
	}
}

static bool DrawEffectsAllowed = true;

void Direct3D11_Set_Draw_Effect(unsigned effect, const float parameters[4])
{
	if (Active && DrawEffectsAllowed) {
		Backend.Set_Draw_Effect(effect, parameters);
	}
}

bool Direct3D11_Draw_Effects()
{
	return Active && DrawEffectsAllowed;
}

bool Direct3D11_Takes_Draw_Effect(unsigned effect)
{
	return Active && DrawEffectsAllowed && Backend.Takes_Draw_Effect(effect);
}

unsigned Direct3D11_Requested_Draw_Effect(float parameters[4])
{
	if (Active && DrawEffectsAllowed) {
		return Backend.Requested_Draw_Effect(parameters);
	}
	parameters[0] = parameters[1] = parameters[2] = parameters[3] = 0.0f;
	return 0;
}

// The Ambient Occlusion option's three programs out of the backend's cache, or compiled into it, the
// first time the option or the sun shafts (which finish on its blur and upsample) ask.
static void load_world_ao_programs()
{
	if (!Post.Wants_World_Ao_Programs()) {
		return;
	}
	for (unsigned index = 0; index < DX11PostProcessClass::WORLD_AO_PROGRAMS; ++index) {
		std::vector<unsigned char> code;
		if (Backend.Compile_Pixel_Program(Post.World_Ao_Program_Source(index), "dx11worldao", code) && !code.empty()) {
			Post.Load_World_Ao_Program(index, &code[0], code.size());
		} else {
			Post.Load_World_Ao_Program(index, NULL, 0);
		}
	}
}

// The SunShafts option over the scene, between the haze and the atmosphere, only on a frame whose sun
// map the shadow pass filled (SunShadow::ReceivesView: renderShadowMap clears it first and sets it last),
// so a frame the pass bailed on never marches last frame's map.  Strength zero wants no program and
// draws nothing, which is the frame as it was.
static bool sun_shafts_scene(const float world_from_clip[16])
{
	if (!DrawEffectsAllowed || !SunShadow::ReceivesView(NULL) || Backend.Shadow_Map() == NULL) {
		return false;
	}
	if (Post.Wants_Sun_Shaft_Programs()) {
		for (unsigned index = 0; index < DX11PostProcessClass::SUN_SHAFT_PROGRAMS; ++index) {
			std::vector<unsigned char> code;
			if (Backend.Compile_Pixel_Program(Post.Sun_Shaft_Program_Source(index), "dx11sunshafts", code) && !code.empty()) {
				Post.Load_Sun_Shaft_Program(index, &code[0], code.size());
			} else {
				Post.Load_Sun_Shaft_Program(index, NULL, 0);
			}
		}
	}
	float projection_x = 0.0f;
	float projection_y = 0.0f;
	Backend.Scene_Projection_Scale(projection_x, projection_y);
	// The terrain's heights, held while the ground's sun is per pixel, tell casters from rising ground
	// and keep the lift on the ground; without them the shafts go by the surface's tilt alone.
	float heights_mapping[3] = { 0.0f, 0.0f, 0.0f };
	Backend.Terrain_Heights_Mapping(heights_mapping);
	return Post.Sun_Shafts_Scene(Device.Get_Depth_Texture(), world_from_clip, Backend.Shadow_Map(),
		Backend.Sun_View_Projection(), Backend.Shadow_Bias(), Backend.Shadow_Strength(), projection_x, projection_y,
		Backend.Holds_Terrain_Heights() ? Backend.Terrain_Heights_View() : NULL, heights_mapping);
}

void Direct3D11_Occlude_Scene()
{
	if (!Active || !Backend.Draws_Into_Scene()) {
		return;
	}
	Backend.Resolve_Scene_Depth();
	bool drew = Post.Occlude_Scene(Device.Get_Depth_Texture());
	// The prototype ground haze goes on at the same moment, over the occlusion and under the fire.
	if (Post.Wants_Haze_Program()) {
		std::vector<unsigned char> code;
		if (Backend.Compile_Pixel_Program(Post.Haze_Program_Source(), "dx11haze", code) && !code.empty()) {
			Post.Load_Haze_Program(&code[0], code.size());
		} else {
			Post.Load_Haze_Program(NULL, 0);
		}
	}
	float world_from_clip[16];
	if (Backend.Scene_World_From_Clip(world_from_clip)) {
		// The fog's memory look first, so the haze lies over ground already drained of its colour.
		drew = Post.Shroud_Memory_Scene(Device.Get_Depth_Texture(), world_from_clip) || drew;
		drew = Post.Haze_Scene(Device.Get_Depth_Texture(), world_from_clip) || drew;
		drew = sun_shafts_scene(world_from_clip) || drew;
		drew = Post.Atmosphere_Scene(Device.Get_Depth_Texture(), world_from_clip) || drew;
	}
	if (drew) {
		Backend.Resume_Scene();
	}
}

void Direct3D11_Atmosphere_Sky()
{
	if (!Active || !DrawEffectsAllowed || !Backend.Draws_Into_Scene()) {
		return;
	}
	if (Post.Wants_Atmosphere_Programs()) {
		for (unsigned index = 0; index < DX11PostProcessClass::ATMOSPHERE_PROGRAMS; ++index) {
			std::vector<unsigned char> code;
			if (Backend.Compile_Pixel_Program(Post.Atmosphere_Program_Source(index), "dx11atmosphere", code) && !code.empty()) {
				Post.Load_Atmosphere_Program(index, &code[0], code.size());
			} else {
				Post.Load_Atmosphere_Program(index, NULL, 0);
			}
		}
	}
	float world_from_clip[16];
	if (Backend.Scene_World_From_Clip(world_from_clip) && Post.Sky_Scene(world_from_clip)) {
		Backend.Resume_Scene();
	}
}

void Direct3D11_Ambient_Occlusion()
{
	if (!Active || !DrawEffectsAllowed || !Backend.Draws_Into_Scene()) {
		return;
	}
	load_world_ao_programs();
	float world_from_clip[16];
	if (!Backend.Scene_World_From_Clip(world_from_clip)) {
		return;
	}
	Backend.Resolve_Scene_Depth();
	float projection_x = 0.0f;
	float projection_y = 0.0f;
	Backend.Scene_Projection_Scale(projection_x, projection_y);
	// At the Ray Traced level the half size term comes from rays when the grid was built this frame;
	// at every other level this is NULL and timing does nothing.
	float shroud_rect[4];
	ID3D11ShaderResourceView * shroud = Post.World_Ao_Shroud(shroud_rect);
	Backend.Time_Ray_Occlusion(true, false);
	ID3D11ShaderResourceView * traced = Post.World_Occlusion_Ready()
		? Backend.Trace_Ray_Occlusion(world_from_clip, shroud, shroud_rect) : NULL;
	bool took_traced = false;
	const bool occluded = Post.World_Occlude_Scene(Device.Get_Depth_Texture(), world_from_clip, projection_x,
		projection_y, traced, &took_traced);
	Backend.Time_Ray_Occlusion(false, took_traced);
	if (occluded) {
		Backend.Resume_Scene();
	}
}

void Direct3D11_Set_Ray_Traced_Shadows(bool wanted)
{
	Backend.Set_Ray_Traced_Shadows(wanted);
}

void Direct3D11_Ray_Traced_Lights()
{
	if (Active && Backend.Trace_Ray_Lights()) {
		Backend.Resume_Scene();
	}
}

void Direct3D11_Ray_Traced_Bounces()
{
	if (Active && Backend.Trace_Ray_Bounces()) {
		Backend.Resume_Scene();
	}
}

void Direct3D11_Set_Light_Bounces(int bounces)
{
	Backend.Set_Light_Bounces(bounces > 0 ? static_cast<unsigned>(bounces) : 0u);
}

void Direct3D11_Set_Ray_Denoiser(bool on)
{
	Backend.Set_Ray_Denoiser(on);
}

void Direct3D11_Ray_Traced_Shadows()
{
	if (Active && Backend.Trace_Ray_Shadows()) {
		Backend.Resume_Scene();
	}
}

bool Direct3D11_Ray_Shade_Waiting()
{
	return Active && Backend.Ray_Shade_Waiting();
}

std::string Direct3D11_Ray_Shadow_Report()
{
	return Active ? Backend.Ray_Shadow_Report() : std::string("no Direct3D 11 backend");
}

bool Direct3D11_Ray_Lights_Probing()
{
	return Active && Backend.Ray_Lights_Probing();
}

std::string Direct3D11_Ray_Light_Probe_Report()
{
	return Active ? Backend.Ray_Light_Probe_Report() : std::string();
}

void Direct3D11_Shroud_Memory()
{
	if (!Active || !Backend.Draws_Into_Scene()) {
		return;
	}
	float world_from_clip[16];
	if (!Backend.Scene_World_From_Clip(world_from_clip)) {
		return;
	}
	Backend.Resolve_Scene_Depth();
	if (Post.Shroud_Memory_Scene(Device.Get_Depth_Texture(), world_from_clip)) {
		Backend.Resume_Scene();
	}
}

void Direct3D11_Allow_Draw_Effects(bool allowed)
{
	DrawEffectsAllowed = allowed;
}

void Direct3D11_Set_Glow_Draw(bool glow)
{
	if (Active) {
		Backend.Set_Glow_Draw(glow);
	}
}

void Direct3D11_Set_Scene_Stand_In(struct IDirect3DBaseTexture9 * texture,
	struct IDirect3DSurface9 * surface)
{
	SceneStandInTexture = texture;
	SceneStandInSurface = surface;
	if (Active && texture == NULL) {
		Backend.Set_Scene_Stand_In(NULL);
	}
}

void Direct3D11_Clear_Shadow_Parameters()
{
	if (Active) {
		Backend.Clear_Shadow_Parameters();
	}
}

std::string Direct3D11_Shadow_Map_Report()
{
	return Active ? Backend.Shadow_Map_Report() : std::string("no Direct3D 11 backend");
}

void Direct3D11_Mirror_Render_Target(struct IDirect3DSurface9 * surface)
{
	if (!Active) {
		return;
	}
	// The scene's stand-in is not drawn into here: the scene stays where the gain and the bloom are.
	Backend.Set_Render_Target((surface != NULL && surface == SceneStandInSurface)
		? NULL
		: DX11Texture_Target(Device.Get_Device(), Device.Get_Context(), surface));
}

void Direct3D11_Mirror_Surface_Copy(struct IDirect3DSurface9 * destination,
	struct IDirect3DSurface9 * source, const struct tagRECT * source_rectangle,
	const struct tagPOINT * destination_point)
{
	if (!Active) {
		return;
	}
	DX11Texture_Update(Device.Get_Device(), Device.Get_Context(), destination, source,
		source_rectangle, destination_point);
}

void Direct3D11_Texture_Statistics(unsigned & textures_made, unsigned & textures_reused,
	unsigned & textures_refused)
{
	DX11Texture_Statistics(textures_made, textures_reused, textures_refused);
}

const char * Direct3D11_Texture_First_Refusal()
{
	return DX11Texture_First_Refusal();
}

unsigned Direct3D11_Texture_Note_Count()
{
	return DX11Texture_Note_Count();
}

const char * Direct3D11_Texture_Note(unsigned index)
{
	return DX11Texture_Note(index);
}

unsigned Direct3D11_Texture_Copy_Shape_Count()
{
	return DX11Texture_Copy_Shape_Count();
}

const char * Direct3D11_Texture_Copy_Shape(unsigned index)
{
	return DX11Texture_Copy_Shape(index);
}

void Direct3D11_Set_Shader_Cache_Directory(const char * directory)
{
	ShaderCacheDirectory = (directory == NULL) ? "" : directory;
}

void Direct3D11_Dump_Programs_To(const char * directory)
{
	DumpDirectory = directory == NULL ? "" : directory;
	if (Active) {
		Backend.Set_Dump_Directory(DumpDirectory.c_str());
	}
}

void Direct3D11_Present_Enable(bool enabled)
{
	PresentRequested = enabled;
}

void Direct3D11_Set_VSync(bool enabled)
{
	VSyncRequested = enabled;
}

bool Direct3D11_Present_Is_Enabled()
{
	return PresentRequested && Active;
}

bool Direct3D11_Can_Tear()
{
	return Active && Device.Can_Tear();
}

bool Direct3D11_Post_Chain(const char * chain)
{
	const bool understood = DX11Post_Parse_Chain(chain, PostChain, PostChainLength);
	if (Active) {
		Post.Set_Chain(PostChain, PostChainLength);
	}
	return understood;
}

const char * Direct3D11_Post_Diagnostic()
{
	return Active ? Post.Diagnostic_Line() : "post-process off";
}

// Whatever put the frame in front of the player, the swap chain is where everything after it has to
// be drawn.  Rebinding through the backend rather than by hand is what gets the depth buffer and the
// scene's own viewport offset back at the same time.
static void take_the_frame_to_the_screen()
{
	Device.Set_Scene_View(NULL);
	Backend.Set_Additive_Gain(1.0f);	// eight bits from here on: a boosted interface draw would only clip
	Backend.Begin_Scene();
}

// Keeps the target and the viewport the interface draws to, and binds them again when a pass that
// binds its own is done.
class KeptTarget
{
public:
	KeptTarget() : Context(Device.Get_Context()), Target(NULL), Depth(NULL), Viewports(1)
	{
		Context->OMGetRenderTargets(1, &Target, &Depth);
		Context->RSGetViewports(&Viewports, &Viewport);
	}

	~KeptTarget()
	{
		Context->OMSetRenderTargets(1, &Target, Depth);
		if (Viewports > 0) {
			Context->RSSetViewports(1, &Viewport);
		}
		if (Target != NULL) {
			Target->Release();
		}
		if (Depth != NULL) {
			Depth->Release();
		}
	}

private:
	KeptTarget(const KeptTarget &);
	KeptTarget & operator=(const KeptTarget &);

	ID3D11DeviceContext * Context;
	ID3D11RenderTargetView * Target;
	ID3D11DepthStencilView * Depth;
	D3D11_VIEWPORT Viewport;
	UINT Viewports;
};

// The photo mode's look over the finished world, chain or no chain: Classic Graphics runs none and has
// the world on the back buffer already.
static void take_the_photo_look()
{
	if (Post.Wants_Photo_Program()) {
		std::vector<unsigned char> code;
		if (Backend.Compile_Pixel_Program(Post.Photo_Program_Source(), "dx11photo", code) && !code.empty()) {
			Post.Load_Photo_Program(&code[0], code.size());
		} else {
			Post.Load_Photo_Program(NULL, 0);
		}
	}
	const KeptTarget kept;
	Post.Photo_Scene();
}

// The chain binds its own shaders, states and views on the context the backend's draws use.
void Direct3D11_Finish_Scene(bool world)
{
	if (Active) {
		WorldFinished = WorldFinished || world;
		stamp_gpu_frame(GPU_SCENE_END);
		// The chain's occlusion and whatever tests against the depth over the interface read it
		// single-sampled.
		Backend.Resolve_Scene_Depth();
		if (MotionProbe) {
			Backend.Scene_Motion();
		}
		// The depth of field's way from depth to eye distance, or none on a frame with no world.
		float world_from_clip[16];
		const bool eye_known = world && Backend.Scene_World_From_Clip(world_from_clip);
		DX11Post_Set_Eye_From_Depth(eye_known ? world_from_clip[11] : 0.0f, eye_known ? world_from_clip[15] : 0.0f);
		if (eye_known && Post.Wants_Depth_Of_Field_Program()) {
			std::vector<unsigned char> code;
			if (Backend.Compile_Pixel_Program(Post.Depth_Of_Field_Program_Source(), "dx11dof", code) && !code.empty()) {
				Post.Load_Depth_Of_Field_Program(&code[0], code.size());
			} else {
				Post.Load_Depth_Of_Field_Program(NULL, 0);
			}
		}
		hand_dlss_its_inputs();
		if (world && FrameGenWanted) {
			FrameGenMotion = Backend.Scene_Motion();
		}
		// -heathaze bends the finished world in its own target before the chain reads it.  With no
		// splats set (the switch off) it returns before touching anything.
		Post.Heat_Haze_Scene(Device.Get_Depth_Texture());
	}
	const bool chained = Active && Post.Run_Chain();
	if (Active && world) {
		take_the_photo_look();
	}
	if (chained) {
		// A camera cut or a frame with no camera before it has nothing to go half way from.  The
		// world itself is kept once the health bars are on it (Direct3D11_World_Overlays_Drawn).
		if (FrameGenMotion != NULL && (!Backend.Motion_Has_History() || Backend.Motion_Is_Cut())) {
			FrameGen.Forget();
		}
		FrameGenKeepPending = FrameGenMotion != NULL;
		take_the_frame_to_the_screen();
	} else if (world) {
		FrameGenMotion = NULL;
	}
	if (DlssHanded && !Post.Drew_With_Dlss()) {
		say_dlss("off this frame: " + Dlss.Reason() + ", EASU instead");
	}
	DlssDrewLastFrame = DlssHanded && Post.Drew_With_Dlss();
	Backend.Forget_Bindings();
}

void Direct3D11_Finish_Frame()
{
	if (Active && Post.Copy_Through()) {
		take_the_frame_to_the_screen();
	}
	Backend.Forget_Bindings();
}

bool Direct3D11_Draw_Backdrop(int x0, int y0, int x1, int y1, float radius)
{
	// A world, finished and on the screen: with the chain off the interface goes to the swap chain
	// all frame, and a load screen's or a bare menu's own art is no world to blur.
	if (!Active || !PresentRequested || !WorldFinished || !Backend.Draws_Into_Scene()
			|| Device.Get_Scene_View() != Device.Get_Back_Buffer_View()) {
		return false;
	}
	x0 = (x0 > 0) ? x0 : 0;
	y0 = (y0 > 0) ? y0 : 0;
	if (x1 <= x0 || y1 <= y0) {
		// only asked: the chain's answer, its program and the targets it would blur into
		return Post.Backdrop_Ready();
	}

	// The passes bind their own target and viewport; the interface goes on where it was.
	bool drew;
	{
		const KeptTarget kept;
		drew = Post.Draw_Backdrop((unsigned)x0, (unsigned)y0, (unsigned)x1, (unsigned)y1, radius);
	}
	Backend.Forget_Bindings();
	return drew;
}

void Direct3D11_Stale_Backdrop()
{
	if (Active) {
		Post.Stale_Backdrop();
	}
}

// Each thing said once a session: a frame that refuses DLSS between two that take it would otherwise
// alternate two lines into the log every frame.
static void say_dlss(const std::string & line)
{
	static std::set<std::string> said;
	if (said.insert(line).second) {
		DlssReports.push_back(line);
	}
}

// At the top of a frame, before the jitter moves on: whether DLSS takes this frame, so the jitter is
// on exactly for the frames it resolves.  A multisampled scene keeps EASU.
static void choose_dlss()
{
	bool running = false;
	if (DX11Post_Upscaler() == DX11_UPSCALE_DLSS) {
		if (!DlssStartTried) {
			DlssStartTried = true;
			// The folder in the system's code page, as the game made it: a profile named in Turkish
			// letters widened byte by byte would name a folder that is not there.
			std::wstring folder(L".");
			const int length = MultiByteToWideChar(CP_ACP, 0, ShaderCacheDirectory.c_str(), -1, NULL, 0);
			if (!ShaderCacheDirectory.empty() && length > 1) {
				folder.resize(length);
				MultiByteToWideChar(CP_ACP, 0, ShaderCacheDirectory.c_str(), -1, &folder[0], length);
				folder.resize(length - 1);
			}
			Dlss.Start(Device.Get_Device(), folder.c_str());
		}
		const unsigned render_width = Device.Get_Scene_Width();
		const unsigned render_height = Device.Get_Scene_Height();
		const unsigned display_width = Device.Get_Width();
		const unsigned display_height = Device.Get_Height();
		if (Device.Get_Sample_Count() > 1) {
			say_dlss("off: the scene is multisampled, EASU instead");
		} else if (Dlss.Fit(Device.Get_Device(), Device.Get_Context(), render_width, render_height, display_width,
				display_height)) {
			running = true;
			if (Dlss.Fresh()) {
				Backend.Forget_Bindings();	// NGX made its feature on the context
			}
			char line[160];
			snprintf(line, sizeof(line), "on, %s, %ux%u to %ux%u", Dlss.Quality_Name(), render_width, render_height,
				display_width, display_height);
			say_dlss(line);
		} else {
			say_dlss("off: " + Dlss.Reason() + ", EASU instead");
		}
	} else if (DlssThisFrame) {
		say_dlss("off: the Upscaler is not DLSS");
	}
	DlssThisFrame = running;
	Backend.Set_Camera_Jitter(running || JitterSwitch);
}

const char * Direct3D11_Take_Dlss_Report()
{
	if (DlssReports.empty()) {
		return NULL;
	}
	DlssReportTaken = DlssReports.front();
	DlssReports.pop_front();
	return DlssReportTaken.c_str();
}

// This frame's inputs beside the frame, made before the chain since the vectors pass rebinds the
// scene target; none when DLSS is off or there is no camera to take the vectors from.
static void hand_dlss_its_inputs()
{
	ZhrDlssFrame inputs;
	memset(&inputs, 0, sizeof(inputs));
	ID3D11ShaderResourceView * motion = DlssThisFrame ? Backend.Scene_Motion() : NULL;
	DlssHanded = motion != NULL && Device.Get_Depth_Texture() != NULL;
	if (!DlssHanded) {
		if (DlssThisFrame) {
			say_dlss("off this frame: no scene camera for the motion vectors, EASU instead");
		}
		Post.Set_Temporal(NULL, inputs);
		return;
	}
	ID3D11Resource * depth = NULL;
	ID3D11Resource * vectors = NULL;
	Device.Get_Depth_Texture()->GetResource(&depth);
	motion->GetResource(&vectors);
	inputs.Depth = depth;
	inputs.Motion = vectors;
	float jitter[2] = { 0.0f, 0.0f };
	Backend.Camera_Jitter(jitter);
	// DLSS takes the jitter as Camera_Jitter reports it.  The other sign, tried on Golden Oasis at 67
	// (2026-12-20), laid a fine grid over the ground and stood 10.0 levels from the 100 frame against
	// 7.4; ZHR_DLSS_JITTER_SIGN=-1 brings that back for a test.
	static const char * sign_override = getenv("ZHR_DLSS_JITTER_SIGN");
	static const float sign = (sign_override != NULL) ? static_cast<float>(atof(sign_override)) : 1.0f;
	inputs.JitterX = sign * jitter[0];
	inputs.JitterY = sign * jitter[1];
	// No history to blend: the first frame, a frame after one DLSS did not draw (the Upscaler was
	// something else a while, or MSAA was on), or a jump of the camera.
	inputs.Reset = (Backend.Motion_Has_History() && DlssDrewLastFrame && !Backend.Motion_Is_Cut()) ? 0 : 1;
	// The device keeps both alive; the chain reads them this frame.
	depth->Release();
	vectors->Release();
	Post.Set_Temporal(&Dlss, inputs);
}

void Direct3D11_Begin_Scene()
{
	if (Active) {
		// A frame draws the water's reflection and then itself, a Begin_Scene each, and only the
		// first of them is the top of the frame.
		if (!FrameOpen) {
			begin_frame();
			Post.Open_Frame();
			choose_dlss();
			Backend.Open_Frame();
		}
		// Before the backend binds anything: the scene goes wherever this says it goes, and a frame
		// that asked for a chain and could not have one falls back to the swap chain here rather
		// than half way through.
		Post.Begin_Frame();
		ID3D11RenderTargetView * scene = Post.Scene_View();
		if (scene == NULL && Device.Get_Render_Scale() != DX11DeviceClass::FULL_RENDER_SCALE) {
			// A world drawn small needs the chain to bring it up; without one it goes full size from
			// the next frame on, and this one draws at full size into the swap chain.
			RenderScaleRefused = true;
		}
		Device.Set_Scene_View(scene);
		// The Glow option's boost needs the half float scene: in eight bits it would only clip.
		Backend.Set_Additive_Gain((scene != NULL && Post.Scene_Is_Float())
			? DX11Post_Additive_Gain() : 1.0f);
		Backend.Begin_Scene();
	}
}

void Direct3D11_Mirror_Clear(bool colour, bool depth, float red, float green, float blue,
	float alpha)
{
	if (Active) {
		const float value[4] = { red, green, blue, alpha };
		Backend.Clear(colour, depth, value);
	}
}

// A texture the CPU can read that the back buffer copies into whole.
static D3D11_TEXTURE2D_DESC staging_description_of(ID3D11Resource * back_buffer)
{
	D3D11_TEXTURE2D_DESC description;
	((ID3D11Texture2D *)back_buffer)->GetDesc(&description);
	description.Usage = D3D11_USAGE_STAGING;
	description.BindFlags = 0;
	description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	description.MiscFlags = 0;
	// A multisampled back buffer cannot be copied into a single-sample staging texture, and this
	// swap chain never asks for one, so the copy is the whole of it.
	description.SampleDesc.Count = 1;
	description.SampleDesc.Quality = 0;
	return description;
}

unsigned char * Direct3D11_Capture_Back_Buffer(unsigned & width, unsigned & height,
	unsigned & pitch)
{
	width = 0;
	height = 0;
	pitch = 0;
	if (!Active || Device.Get_Back_Buffer_View() == NULL) {
		return NULL;
	}

	// A screenshot is of what the player sees, so the chain runs first.  The present path asks for
	// the same thing a moment later and gets it for nothing, because the second Resolve of a frame
	// does not run.
	Direct3D11_Finish_Frame();

	ID3D11Resource * back_buffer = NULL;
	Device.Get_Back_Buffer_View()->GetResource(&back_buffer);

	const D3D11_TEXTURE2D_DESC description = staging_description_of(back_buffer);
	ID3D11Texture2D * staging = NULL;
	if (FAILED(Device.Get_Device()->CreateTexture2D(&description, NULL, &staging))) {
		back_buffer->Release();
		return NULL;
	}

	Device.Get_Context()->CopyResource(staging, back_buffer);

	D3D11_MAPPED_SUBRESOURCE mapped;
	unsigned char * pixels = NULL;
	if (SUCCEEDED(Device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
		width = description.Width;
		height = description.Height;
		pitch = description.Width * 4;
		pixels = new unsigned char[pitch * height];
		for (unsigned row = 0; row < height; ++row) {
			memcpy(pixels + row * pitch,
				(const unsigned char *)mapped.pData + row * mapped.RowPitch, pitch);
		}
		Device.Get_Context()->Unmap(staging, 0);
	}

	// ZHR_FRAMEGEN_PROBE: Frame Generation's picture of this moment goes on top of the finished frame
	// in one screenshot twice as tall, for proving it in a running game.
	static const bool frame_gen_probe = getenv("ZHR_FRAMEGEN_PROBE") != NULL;
	if (pixels != NULL && frame_gen_probe && FrameGenMotion != NULL
			&& FrameGen.Draw_Between(Device, FrameGenMotion)) {
		Device.Get_Context()->CopyResource(staging, back_buffer);
		FrameGen.Put_Back(Device);
		Backend.Forget_Bindings();
		if (SUCCEEDED(Device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
			unsigned char * both = new unsigned char[pitch * height * 2];
			for (unsigned row = 0; row < height; ++row) {
				memcpy(both + row * pitch, (const unsigned char *)mapped.pData + row * mapped.RowPitch,
					pitch);
			}
			memcpy(both + pitch * height, pixels, pitch * height);
			Device.Get_Context()->Unmap(staging, 0);
			delete [] pixels;
			pixels = both;
			height *= 2;
		}
	}

	staging->Release();
	back_buffer->Release();
	return pixels;
}

void Direct3D11_Release_Capture(unsigned char * pixels)
{
	delete [] pixels;
}

static ID3D11Texture2D * FrameCopies[DX11_FRAME_COPY_SLOTS];

bool Direct3D11_Queue_Frame_Copy(unsigned slot)
{
	if (!Active || Device.Get_Back_Buffer_View() == NULL) {
		return false;
	}

	// what the player sees, the way a screenshot takes it
	Direct3D11_Finish_Frame();

	ID3D11Resource * back_buffer = NULL;
	Device.Get_Back_Buffer_View()->GetResource(&back_buffer);
	const D3D11_TEXTURE2D_DESC description = staging_description_of(back_buffer);

	ID3D11Texture2D *& copy = FrameCopies[slot];
	if (copy != NULL) {
		D3D11_TEXTURE2D_DESC held;
		copy->GetDesc(&held);
		if (held.Width != description.Width || held.Height != description.Height
				|| held.Format != description.Format) {
			copy->Release();
			copy = NULL;
		}
	}
	if (copy == NULL && FAILED(Device.Get_Device()->CreateTexture2D(&description, NULL, &copy))) {
		copy = NULL;
		back_buffer->Release();
		return false;
	}

	Device.Get_Context()->CopyResource(copy, back_buffer);
	back_buffer->Release();
	return true;
}

const unsigned char * Direct3D11_Map_Frame_Copy(unsigned slot, unsigned & width, unsigned & height,
	unsigned & pitch)
{
	width = 0;
	height = 0;
	pitch = 0;
	ID3D11Texture2D * copy = FrameCopies[slot];
	D3D11_MAPPED_SUBRESOURCE mapped;
	if (!Active || copy == NULL || FAILED(Device.Get_Context()->Map(copy, 0, D3D11_MAP_READ, 0, &mapped))) {
		return NULL;
	}

	D3D11_TEXTURE2D_DESC description;
	copy->GetDesc(&description);
	width = description.Width;
	height = description.Height;
	pitch = mapped.RowPitch;
	return (const unsigned char *)mapped.pData;
}

void Direct3D11_Unmap_Frame_Copy(unsigned slot)
{
	Device.Get_Context()->Unmap(FrameCopies[slot], 0);
}

void Direct3D11_Release_Frame_Copies()
{
	for (unsigned slot = 0; slot < DX11_FRAME_COPY_SLOTS; ++slot) {
		if (FrameCopies[slot] != NULL) {
			FrameCopies[slot]->Release();
			FrameCopies[slot] = NULL;
		}
	}
}

// The generated picture goes to the screen and the finished frame back on the back buffer.  With
// vsync each present takes its own refresh; without it the finished frame waits half of what this
// frame took since the last real present.  Not half the spacing between real presents: that holds
// the wait itself, which then grows until it equals the frame and the real rate halves for nothing.
// The wait sleeps until the last millisecond and spins it.  Each present takes its own count of the
// frame-latency waitable, or the queue fills past its two frames.
static void show_generated_frame()
{
	LARGE_INTEGER shown;
	QueryPerformanceCounter(&shown);
	if (!Device.Present(VSyncRequested ? 1 : 0) && PresentFailure == S_OK) {
		PresentFailure = Device.Last_Present_Result();
	}
	FrameGen.Put_Back(Device);
	++FramesGenerated;
	Device.Wait_For_Frame(FRAME_GEN_QUEUE_WAIT_MS);
	if (VSyncRequested || LastRealPresent.QuadPart == 0) {
		return;
	}
	const double half = elapsed_ms(LastRealPresent, shown) * 0.5;
	const double wait_ms = (half < FRAME_GEN_LONGEST_WAIT_MS) ? half : FRAME_GEN_LONGEST_WAIT_MS;
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	const double sleep_ms = wait_ms - elapsed_ms(shown, now) - FRAME_GEN_SLEEP_MARGIN_MS;
	if (sleep_ms > 0.0) {
		// Sleep(1) ends up to 2 ms late; a high resolution timer does not (GameEngine's render cap).
		static HANDLE timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
			TIMER_ALL_ACCESS);
		LARGE_INTEGER due;
		due.QuadPart = -(LONGLONG)(sleep_ms * 10000.0);	// relative, in 100 ns
		if (timer != NULL && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) {
			WaitForSingleObject(timer, INFINITE);
		}
	}
	for (;;) {
		QueryPerformanceCounter(&now);
		if (elapsed_ms(shown, now) >= wait_ms) {
			break;
		}
		YieldProcessor();
	}
}

// The world with the health bars, names and chevrons that stand on it, before the interface:
// Frame Generation's newer half.  Those overlays move with the ground on the picture between.
void Direct3D11_World_Overlays_Drawn()
{
	if (!FrameGenKeepPending) {
		return;
	}
	FrameGenKeepPending = false;
	if (!FrameGen.Keep_World(Device)) {
		FrameGenMotion = NULL;
	}
}

static void note_real_present()
{
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	LastRealPresent = now;
}

const char * Direct3D11_Frame_Generation(bool on)
{
	if (on == FrameGenWanted) {
		return NULL;
	}
	FrameGenWanted = on;
	FrameGen.Forget();
	FrameGenKeepPending = false;
	if (!on) {
		FrameGen.Release();	// three display size copies
	} else if (Active) {
		FrameGen.Create_Programs(Device.Get_Device());
	}
	return on ? "on: a picture between every two the scene draws, the interface from the newer"
		: "off";
}

void Direct3D11_End_Scene(bool flip_frames)
{
	if (!Active || !flip_frames) {
		return;
	}
	if (PresentRequested) {
		Direct3D11_Finish_Frame();
	}
	const bool generated = PresentRequested && FrameGenMotion != NULL
		&& FrameGen.Draw_Between(Device, FrameGenMotion);
	if (FrameGenMotion == NULL) {
		FrameGen.Forget();	// the pair has to be two frames running
	}
	FrameGenMotion = NULL;
	end_frame();
	Direct3D11_Latency_Mark_Frame_End();
	if (generated) {
		Backend.Forget_Bindings();
		show_generated_frame();
	}
	if (PresentRequested) {
		note_real_present();
		Direct3D11_Latency_Mark_Present(false);
		if (!Device.Present(VSyncRequested ? 1 : 0) && PresentFailure == S_OK) {
			PresentFailure = Device.Last_Present_Result();
		}
		Direct3D11_Latency_Mark_Present(true);
	}
	follow_render_scale();
	Backend.Save_Shader_Cache_If_Due();
}

bool Direct3D11_Take_Present_Failure(long & result)
{
	if (PresentFailure == S_OK || PresentFailureReported) {
		return false;
	}
	PresentFailureReported = true;
	result = PresentFailure;
	return true;
}

long Direct3D11_Device_Removed_Reason()
{
	if (!Active || SUCCEEDED(Device.Last_Present_Result())) {
		return S_OK;
	}
	return Device.Device_Removed_Reason();
}

void Direct3D11_Mirror_Stream_Source(DX11BufferTwinClass * twin, unsigned stride, unsigned offset)
{
	if (Active) {
		Backend.Set_Stream_Source(twin ? twin->Buffer() : NULL, stride, offset);
	}
}

void Direct3D11_Mirror_Indices(DX11BufferTwinClass * twin)
{
	if (Active) {
		Backend.Set_Indices(twin ? twin->Buffer() : NULL, DXGI_FORMAT_R16_UINT);
	}
}

void Direct3D11_Mirror_Vertex_Format(unsigned fvf)
{
	if (Active) {
		Backend.Set_Vertex_Format(fvf);
	}
}

void Direct3D11_Mirror_Pixel_Shader(const void * shader)
{
	if (Active) {
		const EngineShaderRecord & record = engine_shader_record(shader);
		Backend.Set_Pixel_Program(record.Program, shader != NULL, record.FileName.c_str());
	}
}

void Direct3D11_Register_Engine_Shader(const void * shader, const char * file_path)
{
	if (shader == NULL || file_path == NULL) {
		return;
	}

	// The whole path, not the file name alone, so a report line reads the way the loader's own
	// argument does and can be grepped for as it stands.
	EngineShaderRecord record;
	record.Program = EngineShader_From_File(file_path);
	record.FileName = file_path;
	EngineShaders[shader] = record;
}

void Direct3D11_Mirror_Vertex_Shader(const void * shader)
{
	if (Active) {
		const EngineShaderRecord & record = engine_shader_record(shader);
		Backend.Set_Vertex_Program(record.Program, shader != NULL, record.FileName.c_str());
	}
}

void Direct3D11_Mirror_Vertex_Shader_Constant(unsigned first_register, const float * values,
	unsigned count)
{
	if (Active) {
		Backend.Set_Vertex_Program_Constant(first_register, values, count);
	}
}

void Direct3D11_Set_Water_Constants(unsigned first_register, const float * values, unsigned count)
{
	if (Active) {
		Backend.Set_Water_Constants(first_register, values, count);
	}
}

void Direct3D11_Set_Clean_Water(const WaterCleanPrecompute::Atlas * atlas)
{
	if (Active) {
		Backend.Set_Clean_Water(atlas);
	}
}

bool Direct3D11_Clean_Water_Draws()
{
	return Active && Backend.Clean_Water_Draws();
}

void Direct3D11_Clear_Clean_Water()
{
	if (Active) {
		Backend.Clear_Clean_Water();
	}
}

std::string Direct3D11_Water_Report()
{
	return Active ? Backend.Water_Report() : std::string("no Direct3D 11 backend");
}

bool Direct3D11_Draw_Indexed_Triangles(unsigned index_count, unsigned start_index,
	unsigned base_vertex)
{
	if (!Active) {
		return false;
	}
	return Backend.Draw_Indexed_Triangles(index_count, start_index, base_vertex);
}

bool Direct3D11_Draw_Indexed_Strip(unsigned index_count, unsigned start_index,
	unsigned base_vertex)
{
	if (!Active) {
		return false;
	}
	return Backend.Draw_Indexed_Strip(index_count, start_index, base_vertex);
}

bool Direct3D11_Draw_User_Strip(const void * vertices, unsigned primitive_count, unsigned stride)
{
	if (!Active) {
		return false;
	}
	return Backend.Draw_User_Strip(vertices, primitive_count, stride);
}

void Direct3D11_Twin_Statistics(unsigned & buffers_made, unsigned long long & bytes_made)
{
	buffers_made = TwinBuffers;
	bytes_made = TwinBytes;
}

void Direct3D11_Refusals(unsigned long long & no_buffer, unsigned long long & no_stage,
	unsigned long long & no_layout, unsigned long long & no_program,
	unsigned long long & no_object, unsigned long long & foreign_shader,
	unsigned long long & no_texture)
{
	no_buffer = 0;
	no_stage = 0;
	no_layout = 0;
	no_program = 0;
	no_object = 0;
	foreign_shader = 0;
	no_texture = 0;
	if (Active) {
		Backend.Refusals(no_buffer, no_stage, no_layout, no_program, no_object, foreign_shader,
			no_texture);
	}
}

unsigned Direct3D11_Refused_Description_Count()
{
	return Active ? Backend.Refused_Description_Count() : 0;
}

const char * Direct3D11_Refused_Description(unsigned index)
{
	return Active ? Backend.Refused_Description(index) : "";
}

void Direct3D11_Target_Statistics(unsigned long long & bound, unsigned long long & restored,
	unsigned long long & draws)
{
	bound = 0;
	restored = 0;
	draws = 0;
	if (Active) {
		Backend.Target_Statistics(bound, restored, draws);
	}
}

const char * Direct3D11_Diagnostic()
{
	return Active ? Backend.Diagnostic_Line() : "";
}

unsigned Direct3D11_Target_Trace_Count()
{
	return Active ? Backend.Target_Trace_Count() : 0;
}

const char * Direct3D11_Target_Trace(unsigned index)
{
	return Active ? Backend.Target_Trace(index) : "";
}

unsigned Direct3D11_Pipeline_Report_Count()
{
	return Active ? Backend.Pipeline_Report_Count() : 0;
}

const char * Direct3D11_Pipeline_Report(unsigned index)
{
	return Active ? Backend.Pipeline_Report(index) : "";
}

unsigned Direct3D11_Foreign_Report_Count()
{
	return Active ? Backend.Foreign_Report_Count() : 0;
}

const char * Direct3D11_Foreign_Report(unsigned index)
{
	return Active ? Backend.Foreign_Report(index) : "";
}

const char * Direct3D11_First_Compiler_Error()
{
	return Active ? Backend.First_Compiler_Error() : "";
}

void Direct3D11_Statistics(unsigned & pipelines_built, unsigned long long & draws_made,
	unsigned long long & draws_refused)
{
	pipelines_built = 0;
	draws_made = 0;
	draws_refused = 0;
	if (Active) {
		Backend.Statistics(pipelines_built, draws_made, draws_refused);
	}
}

void Direct3D11_Program_Statistics(unsigned & shipped, unsigned & held, unsigned & off_frame,
	double & longest_milliseconds, unsigned long long & draws_waited)
{
	shipped = Active ? Backend.Shipped_Program_Count() : 0;
	held = Active ? Backend.Compiled_Program_Count() : 0;
	Backend.Compile_Statistics(off_frame, longest_milliseconds, draws_waited);
}

void Direct3D11_Compile_Off_Frame(bool enabled)
{
	Backend.Set_Compile_Off_Frame(enabled);
}

void Direct3D11_Take_Frame_Cost(double & pipeline_milliseconds, unsigned & pipelines,
	double & texture_milliseconds, unsigned & textures, unsigned & depth_copies,
	unsigned & constant_writes, unsigned & constant_renames)
{
	pipeline_milliseconds = 0.0;
	pipelines = 0;
	depth_copies = 0;
	constant_writes = 0;
	constant_renames = 0;
	if (Active) {
		Backend.Take_Frame_Build_Cost(pipeline_milliseconds, pipelines);
		depth_copies = Backend.Take_Frame_Depth_Copies();
		Backend.Take_Frame_Constant_Writes(constant_writes, constant_renames);
		// the frame cost line prints only past its threshold; the once a second line takes every frame
		GpuWindow.ConstantWrites += constant_writes;
		GpuWindow.ConstantRenames += constant_renames;
	}
	DX11Texture_Take_Frame_Cost(texture_milliseconds, textures);
}

// Shadow-only dispatch; does not change per-pixel lighting capability.
namespace SunShadow {
bool FillSmoke(IDirect3DDevice9 *,const float *c,unsigned n,float s) { return Direct3D11_Fill_Smoke_Map(c,n,s); }
bool CasterEffects(IDirect3DDevice9 *) { return Direct3D11_Draw_Effects(); }
void SetCasterEffect(IDirect3DDevice9 *,unsigned e,const float p[4]) { Direct3D11_Set_Draw_Effect(e,p); }
CasterEffect GetCasterEffect(IDirect3DDevice9 *) {
    CasterEffect effect;
    // Queued caster coverage is Linux-only; preserve Windows sorting behavior.
    return effect;
}
void SetSmokeGlow(IDirect3DDevice9 *,bool g) { Direct3D11_Set_Smoke_Glow(g); }
static bool receiving = false;
bool Begin(IDirect3DDevice9 *, unsigned size) { return Direct3D11_Begin_Shadow_Map(size); }
bool End(IDirect3DDevice9 *) {
    const bool bound = Direct3D11_Shadow_Map_Bound();
    Direct3D11_End_Shadow_Map();
    return bound;
}
// The pass's start only hands the frame back to the volumes, as theShadowMapHoldsTheFrame did.
void Clear(IDirect3DDevice9 *) { receiving = false; }
bool Parameters(IDirect3DDevice9 *, float bias, float strength, float widest, float narrowest,
    float texelsPerGap, float unitsPerDepth, float skyFill) {
    if (!Direct3D11_Is_Active()) return false;
    Direct3D11_Set_Shadow_Parameters(bias,strength,widest,narrowest,texelsPerGap,unitsPerDepth,skyFill);
    receiving = true;
    return true;
}
bool ReceivesView(IDirect3DDevice9 *) { return receiving && Direct3D11_Is_Active(); }
bool OwnsSceneShadows(IDirect3DDevice9 *d) { return ReceivesView(d); }
bool EnterScene(IDirect3DDevice9 *,bool eligible) { return eligible; }
void LeaveScene(IDirect3DDevice9 *,bool) {}
void ExcludeReceivers(IDirect3DDevice9 *, bool) {} // SDL phase-one exclusions; existing D3D11 behavior unchanged.
bool ReceiversExcluded(IDirect3DDevice9 *) { return false; }
std::string Report(IDirect3DDevice9 *) { return Direct3D11_Shadow_Map_Report(); }
}
