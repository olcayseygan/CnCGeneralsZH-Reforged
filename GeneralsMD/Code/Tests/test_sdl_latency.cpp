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

// The Low Latency option's decisions on the SDL GPU device, without a GPU.

#include "SdlLatencyPolicy.h"
#include "test_harness.h"

#include <deque>
#include <stdio.h>

namespace {

const uint32_t NVIDIA = 0x10de;
const uint32_t AMD = 0x1002;
const uint32_t INTEL = 0x8086;

SdlLatencyDevice device(uint32_t vendor, std::vector<std::string> extensions, bool window = true)
{
	SdlLatencyDevice made;
	made.VendorId = vendor;
	made.Extensions = extensions;
	made.Window = window;
	return made;
}

SdlLatencyDevice geforce()
{
	return device(NVIDIA, {"VK_NV_low_latency2", "VK_KHR_present_id", "VK_KHR_present_wait"});
}

SdlLatencyDevice radeon()
{
	return device(AMD, {"VK_AMD_anti_lag", "VK_KHR_present_id", "VK_KHR_present_wait"});
}

struct Recorder : SdlLatencyDriver
{
	std::string Calls;
	SdlLatencyFrames *Frames = NULL;	///< the one a new swapchain is handed to
	std::string FramesError;
	int ModeResult = 0;
	bool SleepWorks = true;
	bool PresentsComplete = true;
	bool TryAgain = false;	///< a zero-size window: no error and no new swapchain
	uint64_t NextSwapchain = 100;

	void add(const char *what)
	{
		Calls += what;
		Calls += " ";
	}
	void add(const char *what, uint64_t value)
	{
		add((std::string(what) + ":" + std::to_string(value)).c_str());
	}
	std::string Set_Frames_In_Flight(unsigned frames) override
	{
		add("frames", frames);
		if (FramesError.empty() && Frames != NULL && !TryAgain) {
			const bool low_latency = Frames->Low_Latency_Swapchain();
			Frames->Set_Swapchain(*this, 0);
			add(low_latency ? "latency-swapchain" : "plain-swapchain");
			Frames->Set_Swapchain(*this, ++NextSwapchain);
		}
		return FramesError;
	}
	int Set_Sleep_Mode(bool on, bool boost) override
	{
		add(!on ? "mode-off" : boost ? "mode-boost" : "mode-on");
		return ModeResult;
	}
	bool Sleep(uint64_t frame) override
	{
		add("sleep", frame);
		return SleepWorks;
	}
	void Marker(uint64_t frame, SdlLatencyMarker marker) override
	{
		static const char *const NAMES[] = {"sim-start", "sim-end", "submit-start", "submit-end", "present-start",
			"present-end"};
		add(NAMES[marker], frame);
	}
	void Anti_Lag(uint64_t frame, bool present_stage) override { add(present_stage ? "al-present" : "al-input", frame); }
	void Anti_Lag_Off() override { add("al-off"); }
	void Wait_Queue() override { add("queue"); }
	bool Wait_Present(uint64_t id, bool block) override
	{
		add(block ? "wait" : "poll", id);
		return PresentsComplete;
	}
};

struct Rig
{
	SdlLatencyFrames Frames;
	Recorder Driver;

	Rig(const SdlLatencyDevice &gpu, int option)
	{
		Driver.Frames = &Frames;
		Frames.Set_Device(gpu);
		Frames.Set_Swapchain(Driver, 1);
		Frames.Set_Option(Driver, option);
		taken();
	}
	std::string taken()
	{
		std::string calls = Driver.Calls;
		Driver.Calls.clear();
		return calls;
	}
	std::string status()
	{
		std::string text;
		return Frames.Take_Status(text) ? text : std::string();
	}
	void frame(bool presented = true)
	{
		Frames.Wait_For_Frame(Driver);
		Frames.Sleep(Driver);
		Frames.Begin_Render(Driver);
		Frames.Begin_Render(Driver);
		Frames.Before_Present(Driver);
		Frames.Present_Id();
		Frames.After_Present(Driver, presented);
	}
};

/// A FIFO swapchain of Images images on a 60 Hz display, under a game that draws in a millisecond.
struct Fifo : Recorder
{
	unsigned Images = 3;
	double Now = 0.0;
	double Refresh = 1000.0 / 60.0;
	double StallFrom = 0.0;
	double StallTo = 0.0;
	std::deque<uint64_t> Queued;
	uint64_t Shown = 0;

	void advance(double to)
	{
		for (; Refresh <= to; Refresh += 1000.0 / 60.0) {
			if (!Queued.empty() && (Refresh < StallFrom || Refresh >= StallTo)) {
				Shown = Queued.front();
				Queued.pop_front();
			}
		}
		Now = to;
	}
	bool Wait_Present(uint64_t id, bool block) override
	{
		add(block ? "wait" : "poll", id);
		const double limit = Now + 100.0;
		while (block && Shown < id && Refresh <= limit) {
			advance(Refresh);
		}
		if (block && Shown < id) {
			advance(limit);
		}
		return Shown >= id;
	}
	void frame(SdlLatencyFrames &frames)
	{
		frames.Wait_For_Frame(*this);
		frames.Sleep(*this);
		advance(Now + 1.0);
		// The acquire: one image is on the screen, the rest can be queued.
		while (Queued.size() >= Images - 1) {
			advance(Refresh);
		}
		frames.Before_Present(*this);
		Queued.push_back(frames.Present_Id());
		frames.After_Present(*this, true);
	}
};

SdlLatencyDevice intel()
{
	return device(INTEL, {"VK_KHR_present_id", "VK_KHR_present_wait"});
}

}	// namespace

TEST(latency_off_changes_nothing)
{
	const SdlLatencyPlan plan = Sdl_Latency_Plan(geforce(), 0);
	CHECK(plan.Path == SDL_LATENCY_OFF);
	CHECK_EQ(plan.FramesInFlight, 2u);
	CHECK(!plan.PresentId);
	CHECK(!plan.PresentWait);
}

TEST(latency_geforce_with_the_extension_takes_reflex_without_a_present_wait)
{
	const SdlLatencyPlan plan = Sdl_Latency_Plan(geforce(), 1);
	CHECK(plan.Path == SDL_LATENCY_REFLEX);
	CHECK(!plan.Boost);
	CHECK_EQ(plan.FramesInFlight, 2u);
	CHECK(!plan.PresentId);
	CHECK(!plan.PresentWait);
}

TEST(latency_value_two_boosts_reflex)
{
	CHECK(Sdl_Latency_Plan(geforce(), 2).Boost);
}

TEST(latency_radeon_takes_anti_lag_which_has_no_boost)
{
	const SdlLatencyPlan plan = Sdl_Latency_Plan(radeon(), 2);
	CHECK(plan.Path == SDL_LATENCY_ANTI_LAG);
	CHECK(!plan.Boost);
	CHECK_EQ(plan.FramesInFlight, 2u);
	CHECK(!plan.PresentId);
	CHECK(!plan.PresentWait);
}

TEST(latency_missing_vendor_extension_falls_back_to_the_queue_with_the_reason)
{
	const SdlLatencyPlan nvidia = Sdl_Latency_Plan(device(NVIDIA, {"VK_KHR_present_id"}), 1);
	CHECK(nvidia.Path == SDL_LATENCY_QUEUE);
	CHECK_EQ(nvidia.FramesInFlight, 2u);
	CHECK(nvidia.Status.find("VK_NV_low_latency2") != std::string::npos);
	CHECK(Sdl_Latency_Plan(device(NVIDIA, {"VK_NV_low_latency2"}), 1).Path == SDL_LATENCY_QUEUE);
	CHECK(Sdl_Latency_Plan(device(AMD, {}), 2).Path == SDL_LATENCY_QUEUE);
	CHECK(Sdl_Latency_Plan(device(INTEL, {"VK_NV_low_latency2", "VK_AMD_anti_lag", "VK_KHR_present_id"}), 1).Path
		== SDL_LATENCY_QUEUE);
}

TEST(latency_a_device_made_without_the_extensions_says_so)
{
	SdlLatencyDevice refused = device(NVIDIA, {});
	refused.Refused = true;
	const SdlLatencyPlan plan = Sdl_Latency_Plan(refused, 1);
	CHECK(plan.Path == SDL_LATENCY_QUEUE);
	CHECK(plan.Status.find("could not be made") != std::string::npos);
}

TEST(latency_without_a_window_there_is_nothing_to_hold)
{
	CHECK(Sdl_Latency_Plan(device(NVIDIA, {"VK_NV_low_latency2"}, false), 1).Path == SDL_LATENCY_OFF);
}

TEST(latency_reflex_frame_order)
{
	Rig rig(geforce(), 1);
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("sleep:1 sim-start:1 sim-end:1 submit-start:1 submit-end:1 present-start:1 present-end:1 "));
	rig.frame();
	CHECK_EQ(rig.taken().substr(0, 8), std::string("sleep:2 "));
	CHECK(!rig.Frames.Has_Frame_Wait());
}

TEST(latency_anti_lag_frame_order_uses_one_index_for_both_stages)
{
	Rig rig(radeon(), 1);
	rig.frame();
	rig.frame();
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("al-input:1 al-present:1 al-input:2 al-present:2 al-input:3 al-present:3 "));
}

TEST(latency_queue_only_waits_for_the_frame_before_the_last)
{
	Rig rig(intel(), 1);
	rig.frame();
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("queue queue "));
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("queue wait:1 "));
}

TEST(latency_queue_only_without_vsync_waits_for_nothing)
{
	Rig rig(intel(), 1);
	rig.Frames.Set_Vsync(false);
	rig.frame();
	rig.frame();
	rig.frame();
	CHECK_EQ(rig.taken(), std::string());
	CHECK(!rig.Frames.Has_Frame_Wait());
}

TEST(latency_waits_once_a_presented_frame)
{
	Rig rig(intel(), 1);
	rig.Frames.Wait_For_Frame(rig.Driver);
	rig.Frames.Sleep(rig.Driver);
	rig.Frames.Wait_For_Frame(rig.Driver);
	CHECK_EQ(rig.taken(), std::string("queue "));
}

TEST(latency_a_refused_device_waits_every_frame_though_no_present_is_reported)
{
	SdlLatencyDevice gpu = geforce();
	gpu.Refused = true;
	Rig rig(gpu, 1);
	rig.Frames.Wait_For_Frame(rig.Driver);
	rig.Frames.Sleep(rig.Driver);
	rig.Frames.Wait_For_Frame(rig.Driver);
	rig.Frames.Sleep(rig.Driver);
	CHECK_EQ(rig.taken(), std::string("queue queue "));
}

TEST(latency_a_frame_that_never_presented_is_not_slept_again)
{
	Rig reflex(geforce(), 1);
	reflex.Frames.Sleep(reflex.Driver);
	reflex.Frames.Sleep(reflex.Driver);
	CHECK_EQ(reflex.taken(), std::string("sleep:1 sim-start:1 "));
	Rig anti_lag(radeon(), 1);
	anti_lag.Frames.Sleep(anti_lag.Driver);
	anti_lag.Frames.Sleep(anti_lag.Driver);
	CHECK_EQ(anti_lag.taken(), std::string("al-input:1 "));
}

TEST(latency_only_the_queue_numbers_its_presents)
{
	Rig reflex(geforce(), 1);
	reflex.Frames.Sleep(reflex.Driver);
	CHECK_EQ(reflex.Frames.Present_Id(), 0ull);
	Rig anti_lag(radeon(), 1);
	anti_lag.Frames.Sleep(anti_lag.Driver);
	CHECK_EQ(anti_lag.Frames.Present_Id(), 0ull);
}

TEST(latency_present_ids_only_grow_even_without_a_sleep)
{
	Rig rig(intel(), 1);
	rig.Frames.Sleep(rig.Driver);
	CHECK_EQ(rig.Frames.Present_Id(), 1ull);
	CHECK_EQ(rig.Frames.Present_Id(), 2ull);
	rig.Frames.After_Present(rig.Driver, true);
	rig.Frames.Sleep(rig.Driver);
	CHECK_EQ(rig.Frames.Present_Id(), 3ull);
}

TEST(latency_a_present_without_a_sleep_has_no_markers)
{
	Rig rig(geforce(), 1);
	rig.Frames.Before_Present(rig.Driver);
	rig.Frames.After_Present(rig.Driver, true);
	CHECK_EQ(rig.taken(), std::string());
}

TEST(latency_a_failed_present_is_not_waited_for)
{
	Rig rig(intel(), 1);
	rig.frame();
	rig.frame(false);
	rig.frame();
	rig.taken();
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("queue wait:1 "));
}

TEST(latency_a_present_wait_that_timed_out_only_asks_for_that_one_until_it_completes)
{
	Rig rig(intel(), 1);
	rig.frame();
	rig.frame();
	rig.Driver.PresentsComplete = false;
	rig.taken();
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("queue wait:1 "));
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("queue poll:1 "));
	rig.Driver.PresentsComplete = true;
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("queue poll:1 wait:3 "));
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("queue wait:4 "));
}

TEST(latency_the_present_wait_blocks_again_after_a_display_stall)
{
	for (unsigned images = 2; images <= 4; ++images) {
		SdlLatencyFrames frames;
		Fifo display;
		display.Images = images;
		frames.Set_Device(intel());
		frames.Set_Swapchain(display, 1);
		frames.Set_Option(display, 1);
		for (int i = 0; i < 20; ++i) {
			display.frame(frames);
		}
		display.StallFrom = display.Now;
		display.StallTo = display.Now + 250.0;
		for (int i = 0; i < 100; ++i) {
			display.frame(frames);
		}
		display.Calls.clear();
		for (int i = 0; i < 10; ++i) {
			display.frame(frames);
		}
		std::string expected;
		for (uint64_t id = 119; id < 129; ++id) {
			expected += "queue wait:" + std::to_string(id) + " ";
		}
		CHECK_EQ(display.Calls, expected);
	}
}

TEST(latency_a_sleep_that_times_out_falls_back_to_the_queue_and_says_so_once)
{
	Rig rig(geforce(), 1);
	rig.status();
	rig.Driver.SleepWorks = false;
	rig.Frames.Sleep(rig.Driver);
	CHECK_EQ(rig.taken(), std::string("sleep:1 mode-off "));
	CHECK(rig.status().find("frame queue only (the Reflex sleep") == 0);
	CHECK(!rig.Frames.Low_Latency_Swapchain());
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("queue "));
	CHECK_EQ(rig.status(), std::string());
}

TEST(latency_a_refused_sleep_mode_falls_back_to_the_queue)
{
	Rig rig(geforce(), 0);
	rig.status();
	rig.Driver.ModeResult = -13;
	rig.Frames.Set_Option(rig.Driver, 1);
	CHECK_EQ(rig.taken(), std::string("frames:2 latency-swapchain mode-on "));
	CHECK(rig.status().find("refused the Reflex sleep mode: -13") != std::string::npos);
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("queue "));
}

TEST(latency_a_sleep_mode_refused_on_a_new_swapchain_falls_back_too)
{
	Rig rig(geforce(), 1);
	rig.status();
	rig.Driver.ModeResult = -13;
	rig.Frames.Set_Swapchain(rig.Driver, 2);
	CHECK(rig.status().find("refused") != std::string::npos);
	CHECK(!rig.Frames.Low_Latency_Swapchain());
}

TEST(latency_a_swapchain_that_could_not_be_made_again_gets_no_sleep_mode)
{
	Rig rig(geforce(), 0);
	rig.status();
	rig.Driver.FramesError = "lost";
	rig.Frames.Set_Option(rig.Driver, 1);
	CHECK_EQ(rig.taken(), std::string("frames:2 "));
	CHECK(rig.status().find("could not be made again: lost") != std::string::npos);
	CHECK(!rig.Frames.Low_Latency_Swapchain());
}

TEST(latency_a_lost_swapchain_is_not_used)
{
	Rig rig(geforce(), 1);
	rig.Frames.Set_Swapchain(rig.Driver, 0);
	rig.frame();
	CHECK_EQ(rig.taken(), std::string());
	rig.Frames.Set_Swapchain(rig.Driver, 2);
	CHECK_EQ(rig.taken(), std::string("mode-on "));
	rig.frame();
	CHECK_EQ(rig.taken().substr(0, 6), std::string("sleep:"));
}

TEST(latency_a_new_swapchain_forgets_the_old_presents)
{
	Rig rig(intel(), 1);
	rig.frame();
	rig.frame();
	rig.Frames.Set_Swapchain(rig.Driver, 2);
	rig.taken();
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("queue "));
}

TEST(latency_switching_off_on_boost_off)
{
	Rig rig(geforce(), 0);
	rig.Frames.Set_Option(rig.Driver, 1);
	CHECK_EQ(rig.taken(), std::string("frames:2 latency-swapchain mode-on "));
	rig.Frames.Set_Option(rig.Driver, 2);
	CHECK_EQ(rig.taken(), std::string("mode-boost "));
	rig.Frames.Set_Option(rig.Driver, 0);
	CHECK_EQ(rig.taken(), std::string("mode-off frames:2 plain-swapchain "));
	CHECK_EQ(rig.status(), std::string("off"));
	rig.frame();
	CHECK_EQ(rig.taken(), std::string());
}

TEST(latency_switching_anti_lag_off_tells_the_driver)
{
	Rig rig(radeon(), 1);
	rig.Frames.Set_Option(rig.Driver, 0);
	CHECK_EQ(rig.taken(), std::string("al-off "));
}

TEST(latency_off_calls_nothing)
{
	Rig rig(geforce(), 0);
	rig.frame();
	CHECK_EQ(rig.taken(), std::string());
	CHECK_EQ(rig.Frames.Present_Id(), 0ull);
}

TEST(latency_a_reflex_swapchain_that_is_not_there_yet_gets_the_sleep_mode_when_it_arrives)
{
	Rig rig(geforce(), 0);
	rig.Driver.TryAgain = true;
	rig.Frames.Set_Option(rig.Driver, 1);
	CHECK_EQ(rig.taken(), std::string("frames:2 "));
	rig.frame();
	CHECK_EQ(rig.taken(), std::string());
	rig.Frames.Set_Option(rig.Driver, 2);
	CHECK_EQ(rig.taken(), std::string());
	rig.Frames.Set_Swapchain(rig.Driver, 2);
	CHECK_EQ(rig.taken(), std::string("mode-boost "));
	rig.frame();
	CHECK_EQ(rig.taken().substr(0, 6), std::string("sleep:"));
}

SdlLatencyDevice measuring(SdlLatencyDevice gpu)
{
	gpu.Measuring = true;
	return gpu;
}

TEST(latency_option_off_under_timing_marks_frames_with_low_latency_mode_off)
{
	Rig rig(measuring(geforce()), 0);
	CHECK(rig.Frames.Low_Latency_Swapchain());
	CHECK(!rig.Frames.Has_Frame_Wait());
	rig.frame();
	CHECK_EQ(rig.taken(), std::string("sleep:1 sim-start:1 sim-end:1 submit-start:1 submit-end:1 present-start:1 present-end:1 "));
	rig.Frames.Set_Option(rig.Driver, 1);
	CHECK_EQ(rig.taken(), std::string("mode-on "));
	rig.Frames.Set_Option(rig.Driver, 0);
	CHECK_EQ(rig.taken(), std::string("mode-off "));
}

TEST(latency_option_off_under_timing_applies_the_mode_off)
{
	Rig rig(measuring(geforce()), -1);
	rig.Frames.Set_Option(rig.Driver, 0);
	CHECK_EQ(rig.taken(), std::string("frames:2 latency-swapchain mode-off "));
	CHECK(rig.status().find("off (") == 0);
}

TEST(latency_only_a_geforce_sends_markers_with_the_option_off)
{
	CHECK(Sdl_Latency_Plan(geforce(), 0).Path == SDL_LATENCY_OFF);
	CHECK(Sdl_Latency_Plan(measuring(radeon()), 0).Path == SDL_LATENCY_OFF);
	CHECK(Sdl_Latency_Plan(measuring(intel()), 0).Path == SDL_LATENCY_OFF);
	CHECK(Sdl_Latency_Plan(measuring(device(NVIDIA, {"VK_KHR_present_id"})), 0).Path == SDL_LATENCY_OFF);
}

TEST(latency_a_failure_while_only_measuring_leaves_the_option_off)
{
	Rig rig(measuring(geforce()), 0);
	rig.Driver.SleepWorks = false;
	rig.Frames.Sleep(rig.Driver);
	CHECK_EQ(rig.taken(), std::string("sleep:1 mode-off "));
	CHECK(!rig.Frames.Has_Frame_Wait());
	CHECK(rig.status().find("off (") == 0);
	rig.frame();
	CHECK_EQ(rig.taken(), std::string());
}

TEST(latency_an_option_change_after_a_fallback_tries_reflex_again)
{
	Rig rig(geforce(), 1);
	rig.Driver.SleepWorks = false;
	rig.Frames.Sleep(rig.Driver);
	rig.taken();
	rig.Driver.SleepWorks = true;
	rig.Frames.Set_Option(rig.Driver, 2);
	CHECK_EQ(rig.taken(), std::string("frames:2 latency-swapchain mode-boost "));
	CHECK_EQ(rig.status(), std::string("Reflex + boost"));
}

TEST(latency_an_option_change_between_sleep_and_present)
{
	Rig rig(geforce(), 1);
	rig.Frames.Sleep(rig.Driver);
	rig.Frames.Set_Option(rig.Driver, 2);
	rig.Frames.Sleep(rig.Driver);
	rig.Frames.Before_Present(rig.Driver);
	CHECK_EQ(rig.taken(), std::string("sleep:1 sim-start:1 mode-boost submit-end:1 present-start:1 "));
	rig.Frames.Set_Option(rig.Driver, 0);
	rig.taken();
	rig.Frames.Before_Present(rig.Driver);
	rig.Frames.After_Present(rig.Driver, true);
	CHECK_EQ(rig.taken(), std::string());
}

TEST(latency_a_new_swapchain_between_sleep_and_present)
{
	Rig rig(geforce(), 1);
	rig.Frames.Sleep(rig.Driver);
	rig.Frames.Set_Swapchain(rig.Driver, 2);
	rig.Frames.Sleep(rig.Driver);
	rig.Frames.Before_Present(rig.Driver);
	rig.Frames.After_Present(rig.Driver, true);
	CHECK_EQ(rig.taken(), std::string("sleep:1 sim-start:1 mode-on submit-end:1 present-start:1 present-end:1 "));
}

TEST(latency_a_failed_recreate_when_turning_reflex_off)
{
	Rig rig(geforce(), 1);
	rig.status();
	rig.Driver.FramesError = "lost";
	rig.Frames.Set_Option(rig.Driver, 0);
	CHECK_EQ(rig.taken(), std::string("mode-off frames:2 "));
	CHECK_EQ(rig.status(), std::string("off, the swapchain could not be made again: lost"));
	rig.frame();
	CHECK_EQ(rig.taken(), std::string());
}

TEST(latency_the_log_line)
{
	CHECK_EQ(Sdl_Latency_Log_Line("GPU X", "NVIDIA", "610.1", "1.2", "Reflex"),
		std::string("Reflex; GPU GPU X, driver NVIDIA 610.1 (1.2)"));
}

TEST(latency_timing_is_asked_only_by_a_delay_and_a_count)
{
	double delay = 0.0;
	unsigned int count = 0;
	CHECK(Sdl_Latency_Timing_Asked("2.5,100", delay, count));
	CHECK_NEAR(delay, 2.5, 1e-9);
	CHECK_EQ(count, 100u);
	CHECK(!Sdl_Latency_Timing_Asked(NULL, delay, count));
	CHECK(!Sdl_Latency_Timing_Asked("", delay, count));
	CHECK(!Sdl_Latency_Timing_Asked("1", delay, count));
	CHECK(!Sdl_Latency_Timing_Asked("yes", delay, count));
	CHECK(!Sdl_Latency_Timing_Asked("5,0", delay, count));
}

TEST(latency_present_results)
{
	// VK_SUCCESS, VK_SUBOPTIMAL_KHR, VK_ERROR_OUT_OF_DATE_KHR, VK_TIMEOUT
	CHECK(Sdl_Latency_Presented(0));
	CHECK(Sdl_Latency_Presented(1000001003));
	CHECK(!Sdl_Latency_Presented(-1000001004));
	CHECK(Sdl_Latency_Wait_Is_Over(0));
	CHECK(Sdl_Latency_Wait_Is_Over(-1000001004));
	CHECK(!Sdl_Latency_Wait_Is_Over(2));
}

TEST(latency_an_extension_without_its_functions_is_not_used)
{
	const std::string enabled = "VK_KHR_present_id VK_KHR_present_wait VK_AMD_anti_lag VK_NV_low_latency2";
	SdlLatencyFunctions all;
	all.LowLatency2 = all.PresentWait = all.AntiLag = true;
	CHECK_EQ(Sdl_Latency_Usable_Extensions(enabled, all).size(), 4u);
	const std::vector<std::string> none = Sdl_Latency_Usable_Extensions(enabled, SdlLatencyFunctions());
	CHECK_EQ(none.size(), 1u);
	CHECK_EQ(none[0], std::string("VK_KHR_present_id"));
	CHECK(Sdl_Latency_Usable_Extensions("", all).empty());
}

TEST(latency_each_complete_report_is_taken_once)
{
	SdlLatencyReports reports;
	SdlLatencyTimes times;
	SdlLatencyReport first;
	first.Frame = 7;
	first.SimStart = 1000;
	first.DriverStart = 4000;
	first.DriverEnd = 4500;
	first.PresentEnd = 6000;
	first.GpuRenderEnd = 9000;
	SdlLatencyReport unfinished;
	unfinished.Frame = 8;
	unfinished.SimStart = 2000;
	reports.Take({first, unfinished, SdlLatencyReport()}, times);
	CHECK_EQ(times.ToGpuEnd.size(), 1u);
	CHECK_NEAR(times.ToGpuEnd[0], 8.0, 1e-9);
	CHECK_NEAR(times.ToPresentEnd[0], 5.0, 1e-9);
	CHECK_NEAR(times.Driver[0], 0.5, 1e-9);
	unfinished.GpuRenderEnd = 12000;
	times = SdlLatencyTimes();
	reports.Take({first, unfinished}, times);
	CHECK_EQ(times.ToGpuEnd.size(), 1u);
	CHECK_NEAR(times.ToGpuEnd[0], 10.0, 1e-9);
	CHECK(times.ToPresentEnd.empty());
	CHECK(times.Driver.empty());
}
