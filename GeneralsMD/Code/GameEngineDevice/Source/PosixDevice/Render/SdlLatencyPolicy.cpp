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

#include "SdlLatencyPolicy.h"

#include <algorithm>
#include <stdio.h>

namespace {

const uint32_t PCI_NVIDIA = 0x10de;
const uint32_t PCI_AMD = 0x1002;

const int RESULT_SUCCESS = 0;					// VK_SUCCESS
const int RESULT_TIMEOUT = 2;					// VK_TIMEOUT
const int RESULT_SUBOPTIMAL = 1000001003;		// VK_SUBOPTIMAL_KHR

bool has(const SdlLatencyDevice &device, const char *extension)
{
	return std::find(device.Extensions.begin(), device.Extensions.end(), extension) != device.Extensions.end();
}

SdlLatencyPlan queue_plan(const SdlLatencyDevice &device, const std::string &reason)
{
	SdlLatencyPlan plan;
	plan.Path = SDL_LATENCY_QUEUE;
	plan.PresentId = has(device, "VK_KHR_present_id");
	plan.PresentWait = plan.PresentId && has(device, "VK_KHR_present_wait");
	plan.Status = "frame queue only (" + reason + ")";
	return plan;
}

}	// namespace

bool Sdl_Latency_Timing_Asked(const char *value, double &delay, unsigned int &count)
{
	return value != NULL && sscanf(value, "%lf,%u", &delay, &count) == 2 && count > 0;
}

SdlLatencyPlan Sdl_Latency_Plan(const SdlLatencyDevice &device, int option)
{
	SdlLatencyPlan plan;
	if (option <= 0) {
		if (device.Measuring && device.Window && !device.Refused && device.VendorId == PCI_NVIDIA
				&& has(device, "VK_NV_low_latency2") && has(device, "VK_KHR_present_id")) {
			plan.Path = SDL_LATENCY_REFLEX;
			plan.Baseline = true;
			plan.Status = "off (Reflex markers only, for ZH_GPU_TIMING)";
		}
		return plan;
	}
	if (!device.Window) {
		plan.Status = "off (no window)";
		return plan;
	}
	if (device.Refused) {
		return queue_plan(device, "the GPU device could not be made with the latency extensions");
	}
	const char *missing = "no Reflex or Anti-Lag 2 on this GPU";
	if (device.VendorId == PCI_NVIDIA) {
		if (!has(device, "VK_NV_low_latency2")) {
			missing = "no VK_NV_low_latency2 on this driver";
		} else if (!has(device, "VK_KHR_present_id")) {
			missing = "no VK_KHR_present_id on this driver";
		} else {
			plan.Path = SDL_LATENCY_REFLEX;
			plan.Boost = option >= 2;
			plan.Status = plan.Boost ? "Reflex + boost" : "Reflex";
			return plan;
		}
	} else if (device.VendorId == PCI_AMD) {
		if (!has(device, "VK_AMD_anti_lag")) {
			missing = "no VK_AMD_anti_lag on this driver";
		} else {
			plan.Path = SDL_LATENCY_ANTI_LAG;
			plan.Status = "Anti-Lag 2";
			return plan;
		}
	}
	return queue_plan(device, missing);
}

std::string Sdl_Latency_Log_Line(const std::string &gpu, const std::string &driver, const std::string &driver_info,
	const std::string &driver_version, const std::string &status)
{
	return status + "; GPU " + gpu + ", driver " + driver + " " + driver_info + " (" + driver_version + ")";
}

std::vector<std::string> Sdl_Latency_Usable_Extensions(const std::string &enabled, const SdlLatencyFunctions &found)
{
	std::vector<std::string> usable;
	size_t at = 0;
	while (at < enabled.size()) {
		size_t end = enabled.find(' ', at);
		if (end == std::string::npos) {
			end = enabled.size();
		}
		const std::string name = enabled.substr(at, end - at);
		at = end + 1;
		if (name.empty()
				|| (name == "VK_NV_low_latency2" && !found.LowLatency2)
				|| (name == "VK_KHR_present_wait" && !found.PresentWait)
				|| (name == "VK_AMD_anti_lag" && !found.AntiLag)) {
			continue;
		}
		usable.push_back(name);
	}
	return usable;
}

bool Sdl_Latency_Presented(int result)
{
	return result == RESULT_SUCCESS || result == RESULT_SUBOPTIMAL;
}

bool Sdl_Latency_Wait_Is_Over(int result)
{
	return result != RESULT_TIMEOUT;
}

void SdlLatencyReports::Take(const std::vector<SdlLatencyReport> &reports, SdlLatencyTimes &times)
{
	for (const SdlLatencyReport &report : reports) {
		if (report.SimStart == 0 || report.GpuRenderEnd <= report.SimStart || !Seen.insert(report.Frame).second) {
			continue;
		}
		times.ToGpuEnd.push_back((double)(report.GpuRenderEnd - report.SimStart) / 1000.0);
		if (report.PresentEnd > report.SimStart) {
			times.ToPresentEnd.push_back((double)(report.PresentEnd - report.SimStart) / 1000.0);
		}
		if (report.DriverStart != 0 && report.DriverEnd > report.DriverStart) {
			times.Driver.push_back((double)(report.DriverEnd - report.DriverStart) / 1000.0);
		}
	}
}

void SdlLatencyFrames::Set_Option(SdlLatencyDriver &driver, int option)
{
	if (option == Option) {
		return;
	}
	Option = option;
	const SdlLatencyPlan old = Plan;
	const SdlLatencyPlan plan = Sdl_Latency_Plan(Device, option);
	if (old.Path == SDL_LATENCY_REFLEX && plan.Path != SDL_LATENCY_REFLEX) {
		if (ChainLatency) {
			driver.Set_Sleep_Mode(false, false);
		}
	} else if (old.Path == SDL_LATENCY_ANTI_LAG && plan.Path != SDL_LATENCY_ANTI_LAG) {
		driver.Anti_Lag_Off();
	}
	Adopt(plan);
	Report_Status(plan.Status);
	ModeApplied = false;
	// A swapchain gets or loses its latency mode only by being made again.
	if ((old.Path == SDL_LATENCY_REFLEX) != (plan.Path == SDL_LATENCY_REFLEX)
			|| old.FramesInFlight != plan.FramesInFlight) {
		const std::string error = driver.Set_Frames_In_Flight(plan.FramesInFlight);
		if (!error.empty()) {
			const std::string reason = "the swapchain could not be made again: " + error;
			if (Plan.Path == SDL_LATENCY_REFLEX) {
				Fall_Back(reason);
			} else {
				Report_Status(Plan.Status + ", " + reason);
			}
			return;
		}
	}
	if (Plan.Path == SDL_LATENCY_REFLEX && !ModeApplied) {
		Apply_Sleep_Mode(driver);
	}
}

void SdlLatencyFrames::Set_Swapchain(SdlLatencyDriver &driver, uint64_t swapchain)
{
	Chain = swapchain;
	ChainLatency = swapchain != 0 && Low_Latency_Swapchain();
	Pending = Latest = Earlier = Stuck = 0;
	if (Plan.Path == SDL_LATENCY_REFLEX) {
		Apply_Sleep_Mode(driver);
	}
}

bool SdlLatencyFrames::Take_Status(std::string &status)
{
	if (Reported) {
		return false;
	}
	Reported = true;
	status = Report;
	return true;
}

void SdlLatencyFrames::Wait_For_Frame(SdlLatencyDriver &driver)
{
	if (!Has_Frame_Wait() || Waited) {
		return;
	}
	Waited = !Device.Refused;
	driver.Wait_Queue();
	// The frame before the last one, which leaves two queued as on Windows.
	if (!Plan.PresentWait || Chain == 0 || Earlier == 0) {
		return;
	}
	// Under FIFO the current target is still queued, so only the one that timed out can tell.
	if (Stuck != 0 && !driver.Wait_Present(Stuck, false)) {
		return;
	}
	Stuck = driver.Wait_Present(Earlier, true) ? 0 : Earlier;
}

void SdlLatencyFrames::Sleep(SdlLatencyDriver &driver)
{
	// vkLatencySleepNV and Anti-Lag's input stage come exactly once between presents.
	if (Plan.Path == SDL_LATENCY_OFF || Slept) {
		return;
	}
	++Frame;
	Slept = true;
	Rendering = false;
	if (Reflex_Ready()) {
		if (!driver.Sleep(Frame)) {
			driver.Set_Sleep_Mode(false, false);
			Fall_Back("the Reflex sleep failed or timed out");
			return;
		}
		driver.Marker(Frame, SDL_LATENCY_SIMULATION_START);
	} else if (Plan.Path == SDL_LATENCY_ANTI_LAG) {
		driver.Anti_Lag(Frame, false);
	}
}

void SdlLatencyFrames::Begin_Render(SdlLatencyDriver &driver)
{
	if (Reflex_Ready() && Slept && !Rendering) {
		Rendering = true;
		driver.Marker(Frame, SDL_LATENCY_SIMULATION_END);
		driver.Marker(Frame, SDL_LATENCY_RENDERSUBMIT_START);
	}
}

void SdlLatencyFrames::Before_Present(SdlLatencyDriver &driver)
{
	if (!Slept) {
		return;
	}
	if (Reflex_Ready()) {
		driver.Marker(Frame, SDL_LATENCY_RENDERSUBMIT_END);
		driver.Marker(Frame, SDL_LATENCY_PRESENT_START);
	} else if (Plan.Path == SDL_LATENCY_ANTI_LAG) {
		driver.Anti_Lag(Frame, true);
	}
}

uint64_t SdlLatencyFrames::Present_Id()
{
	if (!Plan.PresentId) {
		return 0;
	}
	Issued = Frame > Issued ? Frame : Issued + 1;
	Frame = std::max(Frame, Issued);
	Pending = Issued;
	return Issued;
}

void SdlLatencyFrames::After_Present(SdlLatencyDriver &driver, bool presented)
{
	if (Slept && Reflex_Ready()) {
		driver.Marker(Frame, SDL_LATENCY_PRESENT_END);
	}
	if (presented && Pending != 0) {
		Earlier = Latest;
		Latest = Pending;
	}
	Pending = 0;
	Slept = false;
	Rendering = false;
	Waited = false;
}

void SdlLatencyFrames::Adopt(const SdlLatencyPlan &plan)
{
	if (plan.Path != Plan.Path) {
		Slept = false;
		Rendering = false;
		Waited = false;
	}
	Plan = plan;
}

void SdlLatencyFrames::Apply_Sleep_Mode(SdlLatencyDriver &driver)
{
	if (!ChainLatency) {
		return;
	}
	ModeApplied = true;
	const int result = driver.Set_Sleep_Mode(!Plan.Baseline, Plan.Boost);
	if (result != 0) {
		Fall_Back("the driver refused the Reflex sleep mode: " + std::to_string(result));
	}
}

void SdlLatencyFrames::Fall_Back(const std::string &reason)
{
	if (Plan.Baseline) {
		SdlLatencyPlan off;
		off.Status = "off (" + reason + ")";
		Adopt(off);
	} else {
		Adopt(queue_plan(Device, reason));
	}
	Report_Status(Plan.Status);
}

void SdlLatencyFrames::Report_Status(const std::string &status)
{
	Report = status;
	Reported = false;
}
