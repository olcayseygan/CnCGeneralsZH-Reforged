/*
**	Copyright 2026 Jozef Tokarcik
**	Additional terms under GNU GPL section 7 apply: see LICENSE.md.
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

#include "SdlLatency.h"

#ifdef __APPLE__

void Sdl_Latency_Prepare_Device(SDL_PropertiesID) {}
void Sdl_Latency_Attach(SDL_GPUDevice *, SDL_Window *, bool) {}
void Sdl_Latency_Detach(SDL_GPUDevice *) {}
const char *Sdl_Latency_Set_Option(int) { return 0; }
void Sdl_Latency_Set_Vsync(bool) {}
bool Sdl_Latency_Has_Frame_Wait() { return false; }
void Sdl_Latency_Wait_For_Frame() {}
void Sdl_Latency_Sleep() {}
void Sdl_Latency_Begin_Render() {}
void Sdl_Latency_Take_Timing(double &sleep_ms, double &wait_ms) { sleep_ms = wait_ms = 0.0; }
void Sdl_Latency_Take_Reports(SdlLatencyTimes &) {}

#else

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu_vulkan_latency.h>
#include <SDL3/SDL_vulkan.h>

#include <stdlib.h>
#include <string>

namespace {

// VK_AMD_anti_lag, which the bundled headers predate.
const VkStructureType STRUCTURE_TYPE_ANTI_LAG_DATA = (VkStructureType)1000476001;
const VkStructureType STRUCTURE_TYPE_ANTI_LAG_PRESENTATION_INFO = (VkStructureType)1000476002;
const int ANTI_LAG_MODE_ON = 1;
const int ANTI_LAG_MODE_OFF = 2;
const int ANTI_LAG_STAGE_INPUT = 0;
const int ANTI_LAG_STAGE_PRESENT = 1;

struct AntiLagPresentationInfo
{
	VkStructureType sType;
	void *pNext;
	int stage;
	uint64_t frameIndex;
};

struct AntiLagData
{
	VkStructureType sType;
	const void *pNext;
	int mode;
	uint32_t maxFPS;
	const AntiLagPresentationInfo *pPresentationInfo;
};

typedef void (VKAPI_PTR *AntiLagUpdate)(VkDevice, const AntiLagData *);

const Uint64 PRESENT_WAIT_LIMIT_NS = 100 * 1000000ull;
const Uint64 SLEEP_WAIT_LIMIT_NS = 1000 * 1000000ull;

struct State : SdlLatencyDriver
{
	SDL_GPUDevice *Gpu = NULL;
	SDL_Window *Window = NULL;
	VkDevice Device = VK_NULL_HANDLE;
	SdlLatencyDevice Info;
	std::string Name, Driver, DriverInfo, DriverVersion, Report;
	SdlLatencyFrames Frames;
	VkSemaphore SleepSemaphore = VK_NULL_HANDLE;
	uint64_t SleepValue = 0;
	Uint64 SleepNs = 0;
	Uint64 WaitNs = 0;
	SdlLatencyReports Reports;

	PFN_vkSetLatencySleepModeNV SetSleepMode = NULL;
	PFN_vkLatencySleepNV LatencySleep = NULL;
	PFN_vkSetLatencyMarkerNV SetMarker = NULL;
	PFN_vkGetLatencyTimingsNV GetTimings = NULL;
	PFN_vkWaitForPresentKHR WaitForPresent = NULL;
	PFN_vkCreateSemaphore CreateSemaphore = NULL;
	PFN_vkDestroySemaphore DestroySemaphore = NULL;
	PFN_vkWaitSemaphoresKHR WaitSemaphores = NULL;
	AntiLagUpdate UpdateAntiLag = NULL;

	bool Hidden() const
	{
		return (SDL_GetWindowFlags(Window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED | SDL_WINDOW_MINIMIZED)) != 0;
	}

	VkSwapchainKHR Swapchain() const { return (VkSwapchainKHR)Frames.Swapchain(); }

	std::string Set_Frames_In_Flight(unsigned frames) override
	{
		return SDL_SetGPUAllowedFramesInFlight(Gpu, frames) ? std::string() : std::string(SDL_GetError());
	}

	int Set_Sleep_Mode(bool on, bool boost) override
	{
		if (SetSleepMode == NULL) {
			return VK_SUCCESS;
		}
		VkLatencySleepModeInfoNV mode = {};
		mode.sType = VK_STRUCTURE_TYPE_LATENCY_SLEEP_MODE_INFO_NV;
		mode.lowLatencyMode = on ? VK_TRUE : VK_FALSE;
		mode.lowLatencyBoost = boost ? VK_TRUE : VK_FALSE;
		return (int)SetSleepMode(Device, Swapchain(), &mode);
	}

	void Update_Anti_Lag(int mode, const AntiLagPresentationInfo *presentation)
	{
		if (UpdateAntiLag == NULL) {
			return;
		}
		AntiLagData data = {};
		data.sType = STRUCTURE_TYPE_ANTI_LAG_DATA;
		data.mode = mode;
		data.pPresentationInfo = presentation;
		UpdateAntiLag(Device, &data);
	}

	void Wait_Queue() override
	{
		const Uint64 start = SDL_GetTicksNS();
		SDL_WaitForGPUSwapchain(Gpu, Window);
		WaitNs += SDL_GetTicksNS() - start;
	}

	bool Wait_Present(uint64_t id, bool block) override
	{
		// A present to a window the compositor does not show may never complete.
		if (WaitForPresent == NULL || Hidden()) {
			return true;
		}
		const Uint64 start = SDL_GetTicksNS();
		const VkResult result = WaitForPresent(Device, Swapchain(), id, block ? PRESENT_WAIT_LIMIT_NS : 0);
		WaitNs += SDL_GetTicksNS() - start;
		return Sdl_Latency_Wait_Is_Over(result);
	}

	bool Wait_Sleep_Value(uint64_t value)
	{
		VkSemaphoreWaitInfo wait = {};
		wait.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
		wait.semaphoreCount = 1;
		wait.pSemaphores = &SleepSemaphore;
		wait.pValues = &value;
		return WaitSemaphores(Device, &wait, SLEEP_WAIT_LIMIT_NS) == VK_SUCCESS;
	}

	void Take_Reports(SdlLatencyTimes &times)
	{
		if (GetTimings == NULL || !Frames.Reflex_Ready()) {
			return;
		}
		VkGetLatencyMarkerInfoNV info = {};
		info.sType = VK_STRUCTURE_TYPE_GET_LATENCY_MARKER_INFO_NV;
		GetTimings(Device, Swapchain(), &info);
		if (info.timingCount == 0) {
			return;
		}
		VkLatencyTimingsFrameReportNV blank = {};
		blank.sType = VK_STRUCTURE_TYPE_LATENCY_TIMINGS_FRAME_REPORT_NV;
		std::vector<VkLatencyTimingsFrameReportNV> frames(info.timingCount, blank);
		info.pTimings = frames.data();
		GetTimings(Device, Swapchain(), &info);
		std::vector<SdlLatencyReport> reports;
		for (uint32_t index = 0; index < info.timingCount && index < frames.size(); ++index) {
			const VkLatencyTimingsFrameReportNV &frame = frames[index];
			SdlLatencyReport report;
			report.Frame = frame.presentID;
			report.SimStart = frame.simStartTimeUs;
			report.DriverStart = frame.driverStartTimeUs;
			report.DriverEnd = frame.driverEndTimeUs;
			report.PresentEnd = frame.presentEndTimeUs;
			report.GpuRenderEnd = frame.gpuRenderEndTimeUs;
			reports.push_back(report);
		}
		Reports.Take(reports, times);
	}

	bool Sleep(uint64_t) override
	{
		if (LatencySleep == NULL) {
			return true;
		}
		if (SleepSemaphore == VK_NULL_HANDLE) {
			VkSemaphoreTypeCreateInfo type = {};
			type.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
			type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
			VkSemaphoreCreateInfo create = {};
			create.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
			create.pNext = &type;
			if (CreateSemaphore(Device, &create, NULL, &SleepSemaphore) != VK_SUCCESS) {
				SleepSemaphore = VK_NULL_HANDLE;
				return false;
			}
		}
		const Uint64 start = SDL_GetTicksNS();
		VkLatencySleepInfoNV info = {};
		info.sType = VK_STRUCTURE_TYPE_LATENCY_SLEEP_INFO_NV;
		info.signalSemaphore = SleepSemaphore;
		info.value = SleepValue + 1;
		VkResult result = LatencySleep(Device, Swapchain(), &info);
		if (result == VK_SUCCESS) {
			SleepValue = info.value;
		}
		const bool slept = result == VK_SUCCESS && Wait_Sleep_Value(info.value);
		SleepNs += SDL_GetTicksNS() - start;
		return slept;
	}

	void Marker(uint64_t frame, SdlLatencyMarker marker) override
	{
		if (SetMarker == NULL) {
			return;
		}
		VkSetLatencyMarkerInfoNV info = {};
		info.sType = VK_STRUCTURE_TYPE_SET_LATENCY_MARKER_INFO_NV;
		info.presentID = frame;
		info.marker = (VkLatencyMarkerNV)marker;
		SetMarker(Device, Swapchain(), &info);
	}

	void Anti_Lag(uint64_t frame, bool present_stage) override
	{
		AntiLagPresentationInfo presentation = {};
		presentation.sType = STRUCTURE_TYPE_ANTI_LAG_PRESENTATION_INFO;
		presentation.stage = present_stage ? ANTI_LAG_STAGE_PRESENT : ANTI_LAG_STAGE_INPUT;
		presentation.frameIndex = frame;
		const Uint64 start = SDL_GetTicksNS();
		Update_Anti_Lag(ANTI_LAG_MODE_ON, &presentation);
		if (!present_stage) {
			SleepNs += SDL_GetTicksNS() - start;
		}
	}

	void Anti_Lag_Off() override { Update_Anti_Lag(ANTI_LAG_MODE_OFF, NULL); }
};

State Latency;

bool hook_low_latency(void *) { return Latency.Frames.Low_Latency_Swapchain(); }
void hook_swapchain(void *, Uint64 swapchain) { Latency.Frames.Set_Swapchain(Latency, swapchain); }
void hook_before_present(void *) { Latency.Frames.Before_Present(Latency); }
Uint64 hook_present_id(void *) { return Latency.Frames.Present_Id(); }

void hook_after_present(void *, int result)
{
	Latency.Frames.After_Present(Latency, Sdl_Latency_Presented(result));
}

std::string text_property(SDL_PropertiesID properties, const char *name)
{
	return SDL_GetStringProperty(properties, name, "");
}

void load_extensions(const std::string &enabled)
{
	PFN_vkGetInstanceProcAddr instance_proc = (PFN_vkGetInstanceProcAddr)SDL_Vulkan_GetVkGetInstanceProcAddr();
	const VkInstance instance = (VkInstance)SDL_GetPointerProperty(SDL_GetGPUDeviceProperties(Latency.Gpu),
		SDL_PROP_GPU_DEVICE_VULKAN_INSTANCE_POINTER, NULL);
	if (instance_proc == NULL || instance == VK_NULL_HANDLE || Latency.Device == VK_NULL_HANDLE) {
		return;
	}
	const PFN_vkGetDeviceProcAddr device_proc = (PFN_vkGetDeviceProcAddr)instance_proc(instance, "vkGetDeviceProcAddr");
	if (device_proc == NULL) {
		return;
	}
#define ZH_LOAD(member, type, name) Latency.member = (type)device_proc(Latency.Device, name)
	ZH_LOAD(SetSleepMode, PFN_vkSetLatencySleepModeNV, "vkSetLatencySleepModeNV");
	ZH_LOAD(LatencySleep, PFN_vkLatencySleepNV, "vkLatencySleepNV");
	ZH_LOAD(SetMarker, PFN_vkSetLatencyMarkerNV, "vkSetLatencyMarkerNV");
	ZH_LOAD(GetTimings, PFN_vkGetLatencyTimingsNV, "vkGetLatencyTimingsNV");
	ZH_LOAD(WaitForPresent, PFN_vkWaitForPresentKHR, "vkWaitForPresentKHR");
	ZH_LOAD(CreateSemaphore, PFN_vkCreateSemaphore, "vkCreateSemaphore");
	ZH_LOAD(DestroySemaphore, PFN_vkDestroySemaphore, "vkDestroySemaphore");
	ZH_LOAD(WaitSemaphores, PFN_vkWaitSemaphoresKHR, "vkWaitSemaphoresKHR");
	ZH_LOAD(UpdateAntiLag, AntiLagUpdate, "vkAntiLagUpdateAMD");
#undef ZH_LOAD
	SdlLatencyFunctions found;
	found.LowLatency2 = Latency.SetSleepMode && Latency.LatencySleep && Latency.SetMarker
		&& Latency.CreateSemaphore && Latency.WaitSemaphores;
	found.PresentWait = Latency.WaitForPresent != NULL;
	found.AntiLag = Latency.UpdateAntiLag != NULL;
	Latency.Info.Extensions = Sdl_Latency_Usable_Extensions(enabled, found);
}

}	// namespace

void Sdl_Latency_Prepare_Device(SDL_PropertiesID create_properties)
{
	static SDL_GPUVulkanLatencyHooks hooks = { NULL, hook_low_latency, hook_swapchain,
		hook_before_present, hook_present_id, hook_after_present };
	SDL_SetPointerProperty(create_properties, SDL_PROP_GPU_DEVICE_CREATE_VULKAN_LATENCY_HOOKS_POINTER, &hooks);
}

void Sdl_Latency_Attach(SDL_GPUDevice *device, SDL_Window *window, bool hooked)
{
	const SDL_PropertiesID properties = SDL_GetGPUDeviceProperties(device);
	Latency.Gpu = device;
	Latency.Window = window;
	Latency.Device = (VkDevice)SDL_GetPointerProperty(properties, SDL_PROP_GPU_DEVICE_VULKAN_DEVICE_POINTER, NULL);
	Latency.Info = SdlLatencyDevice();
	Latency.Info.Window = window != NULL;
	Latency.Info.Refused = !hooked;
	double delay = 0.0;
	unsigned int count = 0;
	Latency.Info.Measuring = Sdl_Latency_Timing_Asked(getenv("ZH_GPU_TIMING"), delay, count);
	Latency.Info.VendorId = (uint32_t)SDL_GetNumberProperty(properties, SDL_PROP_GPU_DEVICE_VULKAN_VENDOR_ID_NUMBER, 0);
	Latency.Name = text_property(properties, SDL_PROP_GPU_DEVICE_NAME_STRING);
	Latency.Driver = text_property(properties, SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING);
	Latency.DriverInfo = text_property(properties, SDL_PROP_GPU_DEVICE_DRIVER_INFO_STRING);
	Latency.DriverVersion = text_property(properties, SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING);
	load_extensions(text_property(properties, SDL_PROP_GPU_DEVICE_VULKAN_LATENCY_EXTENSIONS_STRING));
	Latency.Frames.Set_Device(Latency.Info);
}

void Sdl_Latency_Detach(SDL_GPUDevice *device)
{
	if (device == NULL || Latency.Gpu != device) {
		return;
	}
	if (Latency.SleepSemaphore != VK_NULL_HANDLE) {
		SDL_WaitForGPUIdle(Latency.Gpu);
		// A sleep that timed out leaves its signal pending, which the device's idle does not cover.
		if (Latency.Wait_Sleep_Value(Latency.SleepValue)) {
			Latency.DestroySemaphore(Latency.Device, Latency.SleepSemaphore, NULL);
		} else {
			SDL_Log("SdlLatency: the sleep semaphore was never signalled, leaving it");
		}
	}
	Latency = State();
}

const char *Sdl_Latency_Set_Option(int option)
{
	if (Latency.Gpu == NULL) {
		return NULL;
	}
	Latency.Frames.Set_Option(Latency, option);
	std::string status;
	if (!Latency.Frames.Take_Status(status)) {
		return NULL;
	}
	Latency.Report = Sdl_Latency_Log_Line(Latency.Name, Latency.Driver, Latency.DriverInfo, Latency.DriverVersion, status);
	return Latency.Report.c_str();
}

void Sdl_Latency_Set_Vsync(bool on)
{
	Latency.Frames.Set_Vsync(on);
}

bool Sdl_Latency_Has_Frame_Wait()
{
	return Latency.Frames.Has_Frame_Wait();
}

void Sdl_Latency_Wait_For_Frame()
{
	Latency.Frames.Wait_For_Frame(Latency);
}

void Sdl_Latency_Sleep()
{
	Latency.Frames.Sleep(Latency);
}

void Sdl_Latency_Begin_Render()
{
	Latency.Frames.Begin_Render(Latency);
}

void Sdl_Latency_Take_Timing(double &sleep_ms, double &wait_ms)
{
	sleep_ms = (double)Latency.SleepNs / 1.0e6;
	wait_ms = (double)Latency.WaitNs / 1.0e6;
	Latency.SleepNs = 0;
	Latency.WaitNs = 0;
}

void Sdl_Latency_Take_Reports(SdlLatencyTimes &times)
{
	Latency.Take_Reports(times);
}

#endif
