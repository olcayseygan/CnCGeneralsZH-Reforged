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

// The Low Latency option's decisions on the SDL GPU device, apart from the Vulkan calls (SdlLatency.cpp).

#pragma once

#include <stdint.h>
#include <set>
#include <string>
#include <vector>

enum SdlLatencyPath
{
	SDL_LATENCY_OFF,
	SDL_LATENCY_QUEUE,
	SDL_LATENCY_REFLEX,
	SDL_LATENCY_ANTI_LAG,
};

// The values are VkLatencyMarkerNV's.
enum SdlLatencyMarker
{
	SDL_LATENCY_SIMULATION_START,
	SDL_LATENCY_SIMULATION_END,
	SDL_LATENCY_RENDERSUBMIT_START,
	SDL_LATENCY_RENDERSUBMIT_END,
	SDL_LATENCY_PRESENT_START,
	SDL_LATENCY_PRESENT_END,
};

struct SdlLatencyDevice
{
	uint32_t VendorId = 0;
	std::vector<std::string> Extensions;
	bool Window = false;
	bool Refused = false;
	bool Measuring = false;					///< ZH_GPU_TIMING: with the option off Reflex still takes markers
};

struct SdlLatencyPlan
{
	SdlLatencyPath Path = SDL_LATENCY_OFF;
	bool Boost = false;
	bool Baseline = false;	///< Reflex with low latency mode off, for the timing report
	bool PresentId = false;
	bool PresentWait = false;
	unsigned FramesInFlight = 2;
	std::string Status = "off";
};

/// ZH_GPU_TIMING's "delay,count".
bool Sdl_Latency_Timing_Asked(const char *value, double &delay, unsigned int &count);

SdlLatencyPlan Sdl_Latency_Plan(const SdlLatencyDevice &device, int option);

std::string Sdl_Latency_Log_Line(const std::string &gpu, const std::string &driver, const std::string &driver_info,
	const std::string &driver_version, const std::string &status);

struct SdlLatencyFunctions
{
	bool LowLatency2 = false;
	bool PresentWait = false;
	bool AntiLag = false;
};

std::vector<std::string> Sdl_Latency_Usable_Extensions(const std::string &enabled, const SdlLatencyFunctions &found);

bool Sdl_Latency_Presented(int result);
/// vkWaitForPresentKHR's result: anything but a timeout ends the wait.
bool Sdl_Latency_Wait_Is_Over(int result);

/// One frame of vkGetLatencyTimingsNV, in microseconds; 0 where the driver has nothing yet.
struct SdlLatencyReport
{
	uint64_t Frame = 0;
	uint64_t SimStart = 0;
	uint64_t DriverStart = 0;
	uint64_t DriverEnd = 0;
	uint64_t PresentEnd = 0;
	uint64_t GpuRenderEnd = 0;
};

/// Milliseconds; the first two run from the pass start.
struct SdlLatencyTimes
{
	std::vector<double> ToGpuEnd;
	std::vector<double> ToPresentEnd;
	std::vector<double> Driver;
};

/// The driver hands the same frames out again, so each is taken once, when the GPU has finished it.
class SdlLatencyReports
{
public:
	void Take(const std::vector<SdlLatencyReport> &reports, SdlLatencyTimes &times);

private:
	std::set<uint64_t> Seen;
};

struct SdlLatencyDriver
{
	virtual ~SdlLatencyDriver() {}
	/// Recreates the swapchain; an empty string, or why it failed.
	virtual std::string Set_Frames_In_Flight(unsigned frames) = 0;
	/// A VkResult.
	virtual int Set_Sleep_Mode(bool on, bool boost) = 0;
	virtual bool Sleep(uint64_t frame) = 0;
	virtual void Marker(uint64_t frame, SdlLatencyMarker marker) = 0;
	virtual void Anti_Lag(uint64_t frame, bool present_stage) = 0;
	virtual void Anti_Lag_Off() = 0;
	virtual void Wait_Queue() = 0;
	virtual bool Wait_Present(uint64_t id, bool block) = 0;
};

// Order: Wait_For_Frame, Sleep, input, Begin_Render, Before_Present, Present_Id, After_Present.
class SdlLatencyFrames
{
public:
	void Set_Device(const SdlLatencyDevice &device) { Device = device; }
	void Set_Vsync(bool on) { Vsync = on; }
	void Set_Option(SdlLatencyDriver &driver, int option);
	/// 0 when the current swapchain goes.
	void Set_Swapchain(SdlLatencyDriver &driver, uint64_t swapchain);
	uint64_t Swapchain() const { return Chain; }
	bool Low_Latency_Swapchain() const { return Plan.Path == SDL_LATENCY_REFLEX; }
	bool Reflex_Ready() const { return Plan.Path == SDL_LATENCY_REFLEX && ChainLatency; }
	bool Has_Frame_Wait() const { return Plan.Path == SDL_LATENCY_QUEUE && Vsync; }
	bool Take_Status(std::string &status);

	void Wait_For_Frame(SdlLatencyDriver &driver);
	void Sleep(SdlLatencyDriver &driver);
	void Begin_Render(SdlLatencyDriver &driver);
	void Before_Present(SdlLatencyDriver &driver);
	/// The id this present carries, never one already used; 0 for none.
	uint64_t Present_Id();
	void After_Present(SdlLatencyDriver &driver, bool presented);

private:
	void Adopt(const SdlLatencyPlan &plan);
	void Apply_Sleep_Mode(SdlLatencyDriver &driver);
	void Fall_Back(const std::string &reason);
	void Report_Status(const std::string &status);

	SdlLatencyDevice Device;
	SdlLatencyPlan Plan;
	std::string Report;
	int Option = -1;
	uint64_t Chain = 0;
	uint64_t Frame = 0;
	uint64_t Issued = 0;
	uint64_t Pending = 0;
	uint64_t Latest = 0;
	uint64_t Earlier = 0;
	uint64_t Stuck = 0;
	bool Vsync = true;
	bool Reported = true;
	bool ModeApplied = false;
	bool ChainLatency = false;
	bool Waited = false;
	bool Slept = false;
	bool Rendering = false;
};
