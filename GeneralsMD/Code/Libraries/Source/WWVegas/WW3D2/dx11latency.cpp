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

/*
** The Low Latency option on the Direct3D 11 device: NVIDIA Reflex on a GeForce, AMD Anti-Lag 2 on a
** Radeon, nothing anywhere else.  Both hold the CPU back at the top of the frame, before the input is
** read, by as long as the GPU is behind, so a click is drawn into the very next picture instead of
** waiting behind the queue.  Intel's XeLL is Direct3D 12 only.
**
** No SDK is linked.  Each vendor's entry point is the driver's own DLL, looked up at run time: the
** GeForce driver's nvapi64.dll answers nvapi_QueryInterface with a function for an id, and the Radeon
** driver's amdxx64.dll (loaded into any process that made a Direct3D 11 device on it) answers
** AmdDxExtCreate11.  The ids and the layouts of the few structures used are copied from NVIDIA's NVAPI
** headers (github.com/NVIDIA/nvapi) and AMD's Anti-Lag 2 SDK header ffx_antilag2_dx11.h
** (github.com/GPUOpen-LibrariesAndSDKs/AntiLag2-SDK), both MIT, Copyright (c) 2024 NVIDIA Corporation
** and Copyright (C) 2024 Advanced Micro Devices, Inc.; the sizes are asserted against those headers'
** own as measured on 2026-12-20 (NVAPI R590).
*/

#include "dx11latency.h"
#include "dx11runtime.h"

#include <d3d11.h>
#include <dxgi.h>
#include <stdio.h>
#include <string.h>

namespace
{

// ---- NVIDIA Reflex, through nvapi_QueryInterface ---------------------------------------------------

typedef unsigned char NvU8;
typedef unsigned int NvU32;
typedef unsigned long long NvU64;
typedef NvU8 NvBool;
typedef int NvStatus;

const NvStatus NVAPI_OK = 0;

const NvU32 NVAPI_INITIALIZE_ID = 0x0150e828;
const NvU32 NVAPI_SET_SLEEP_MODE_ID = 0xac1ca9e0;
const NvU32 NVAPI_SLEEP_ID = 0x852cd1d2;
const NvU32 NVAPI_GET_SLEEP_STATUS_ID = 0xaef96ca1;
const NvU32 NVAPI_SET_LATENCY_MARKER_ID = 0xd9984c05;
const NvU32 NVAPI_GET_LATENCY_ID = 0x1a587f9c;

struct NvSleepMode
{
	NvU32 version;
	NvBool lowLatencyMode;
	NvBool lowLatencyBoost;
	NvU32 minimumIntervalUs;
	NvBool useMarkersToOptimize;
	NvBool useMinQueueTime;
	NvU8 reserved[30];
};
static_assert(sizeof(NvSleepMode) == 44, "NV_SET_SLEEP_MODE_PARAMS_V1 is 44 bytes in nvapi.h");

struct NvSleepStatus
{
	NvU32 version;
	NvBool lowLatencyMode;
	NvBool fullscreenVrr;
	NvBool controlPanelVsyncOn;
	NvU32 sleepIntervalUs;
	NvBool useGameSleep;
	NvBool fullscreenIFlip;
	NvU8 frameGenerationMultiplier;
	NvBool dynamicFrameGenerationControl;
	NvU32 dynamicFrameGenerationTargetUs;
	NvU8 reserved[114];
};
static_assert(sizeof(NvSleepStatus) == 136, "NV_GET_SLEEP_STATUS_PARAMS_V1 is 136 bytes in nvapi.h");

enum NvLatencyMarker
{
	MARKER_SIMULATION_START = 0,
	MARKER_SIMULATION_END = 1,
	MARKER_RENDERSUBMIT_START = 2,
	MARKER_RENDERSUBMIT_END = 3,
	MARKER_PRESENT_START = 4,
	MARKER_PRESENT_END = 5,
};

struct NvLatencyMarkerParams
{
	NvU32 version;
	NvU64 frameID;
	NvU32 markerType;
	NvU64 reserved0;
	NvU8 reserved[56];
};
static_assert(sizeof(NvLatencyMarkerParams) == 88, "NV_LATENCY_MARKER_PARAMS_V1 is 88 bytes in nvapi.h");

const unsigned LATENCY_REPORTS = 64;

struct NvFrameReport
{
	NvU64 frameID;
	NvU64 inputSampleTime;
	NvU64 simStartTime;
	NvU64 simEndTime;
	NvU64 renderSubmitStartTime;
	NvU64 renderSubmitEndTime;
	NvU64 presentStartTime;
	NvU64 presentEndTime;
	NvU64 driverStartTime;
	NvU64 driverEndTime;
	NvU64 osRenderQueueStartTime;
	NvU64 osRenderQueueEndTime;
	NvU64 gpuRenderStartTime;
	NvU64 gpuRenderEndTime;
	NvU32 gpuActiveRenderTimeUs;
	NvU32 gpuFrameTimeUs;
	NvU64 cameraConstructedTime;
	NvU32 crossAdapterCopyTimeUs;
	NvU32 aiFrameTimeUs;
	NvU8 reserved[104];
};
static_assert(sizeof(NvFrameReport) == 240, "a frameReport entry is 240 bytes in nvapi.h");

struct NvLatencyResult
{
	NvU32 version;
	NvFrameReport frameReport[LATENCY_REPORTS];
	NvU8 reserved[32];
};
static_assert(sizeof(NvLatencyResult) == 15400, "NV_LATENCY_RESULT_PARAMS_V1 is 15400 bytes in nvapi.h");

template <typename T> NvU32 nvapi_version(NvU32 version)
{
	return (NvU32)sizeof(T) | (version << 16);
}

typedef void * (__cdecl * NvQueryInterface)(NvU32 id);
typedef NvStatus (__cdecl * NvInitialize)();
typedef NvStatus (__cdecl * NvSetSleepMode)(IUnknown * device, NvSleepMode * mode);
typedef NvStatus (__cdecl * NvSleep)(IUnknown * device);
typedef NvStatus (__cdecl * NvGetSleepStatus)(IUnknown * device, NvSleepStatus * status);
typedef NvStatus (__cdecl * NvSetLatencyMarker)(IUnknown * device, NvLatencyMarkerParams * marker);
typedef NvStatus (__cdecl * NvGetLatency)(IUnknown * device, NvLatencyResult * result);

// ---- AMD Anti-Lag 2, through AmdDxExtCreate11 ------------------------------------------------------

// The interface's shape is the SDK's, virtual destructor included: it takes a slot in the table
// between Release and UpdateAntiLagStateDx11.
class AmdDxExtInterface
{
public:
	virtual unsigned int AddRef() = 0;
	virtual unsigned int Release() = 0;
protected:
	virtual ~AmdDxExtInterface() {}
};

struct AmdAntiLagData
{
	unsigned int size;
	unsigned int version;
	unsigned int mode;
	const char * controlString;
	unsigned int controlStringLength;
	unsigned int maxFps;
};
static_assert(sizeof(AmdAntiLagData) == 32, "APIData_v1 is 32 bytes in ffx_antilag2_dx11.h");

class AmdAntiLagApi : public AmdDxExtInterface
{
public:
	virtual HRESULT UpdateAntiLagStateDx11(AmdAntiLagData * data) = 0;
};

typedef HRESULT (__cdecl * AmdDxExtCreate11)(ID3D11Device * device, AmdDxExtInterface ** api);

const unsigned long long AMD_ANTI_LAG_REQUEST = 0xbf380ebc5ab4d0a6ull;
const unsigned int AMD_ANTI_LAG_ON = 1;
const unsigned int AMD_ANTI_LAG_OFF = 2;

// ---- State --------------------------------------------------------------------------------------

enum LatencyVendor
{
	VENDOR_NONE,
	VENDOR_REFLEX,
	VENDOR_ANTI_LAG,
};

const int MODE_UNSET = -1;
const UINT PCI_VENDOR_NVIDIA = 0x10de;
const UINT PCI_VENDOR_AMD = 0x1002;
const double MICROSECONDS_PER_MILLISECOND = 1000.0;

ID3D11Device * Device = NULL;
LatencyVendor Vendor = VENDOR_NONE;
int Mode = MODE_UNSET;
NvU64 FrameId = 0;
bool FrameSlept = false;

NvSetSleepMode ReflexSetSleepMode = NULL;
NvSleep ReflexSleep = NULL;
NvGetSleepStatus ReflexGetSleepStatus = NULL;
NvSetLatencyMarker ReflexSetLatencyMarker = NULL;
NvGetLatency ReflexGetLatency = NULL;

AmdAntiLagApi * AntiLag = NULL;

char Report[160];

bool find_reflex()
{
	HMODULE nvapi = LoadLibraryA("nvapi64.dll");
	if (nvapi == NULL) {
		return false;
	}
	NvQueryInterface query = (NvQueryInterface)(void *)GetProcAddress(nvapi, "nvapi_QueryInterface");
	if (query == NULL) {
		return false;
	}
	NvInitialize initialize = (NvInitialize)query(NVAPI_INITIALIZE_ID);
	ReflexSetSleepMode = (NvSetSleepMode)query(NVAPI_SET_SLEEP_MODE_ID);
	ReflexSleep = (NvSleep)query(NVAPI_SLEEP_ID);
	ReflexGetSleepStatus = (NvGetSleepStatus)query(NVAPI_GET_SLEEP_STATUS_ID);
	ReflexSetLatencyMarker = (NvSetLatencyMarker)query(NVAPI_SET_LATENCY_MARKER_ID);
	ReflexGetLatency = (NvGetLatency)query(NVAPI_GET_LATENCY_ID);
	return initialize != NULL && initialize() == NVAPI_OK && ReflexSetSleepMode != NULL
		&& ReflexSleep != NULL && ReflexGetSleepStatus != NULL;
}

bool find_anti_lag()
{
	HMODULE driver = GetModuleHandleA("amdxx64.dll");
	if (driver == NULL) {
		return false;
	}
	AmdDxExtCreate11 create = (AmdDxExtCreate11)(void *)GetProcAddress(driver, "AmdDxExtCreate11");
	if (create == NULL) {
		return false;
	}
	*(unsigned long long *)&AntiLag = AMD_ANTI_LAG_REQUEST;
	AmdDxExtInterface * api = (AmdDxExtInterface *)AntiLag;
	if (create(NULL, &api) != S_OK) {
		AntiLag = NULL;
		return false;
	}
	AntiLag = (AmdAntiLagApi *)api;
	AmdAntiLagData data = {};
	data.size = sizeof(data);
	data.version = 1;
	data.mode = AMD_ANTI_LAG_OFF;
	if (AntiLag->UpdateAntiLagStateDx11(&data) != S_OK) {
		AntiLag->Release();
		AntiLag = NULL;
		return false;
	}
	return true;
}

void apply_mode(int mode)
{
	if (Vendor == VENDOR_REFLEX) {
		NvSleepMode sleep_mode = {};
		sleep_mode.version = nvapi_version<NvSleepMode>(1);
		sleep_mode.lowLatencyMode = mode != DIRECT3D11_LOW_LATENCY_OFF;
		sleep_mode.lowLatencyBoost = mode == DIRECT3D11_LOW_LATENCY_BOOST;
		// The driver reports the mode only once its sleep has run, so the GPU line says whether it took.
		const NvStatus set = ReflexSetSleepMode(Device, &sleep_mode);
		snprintf(Report, sizeof(Report), "NVIDIA Reflex, mode %d asked (status %d)", mode, set);
	} else if (Vendor == VENDOR_ANTI_LAG) {
		// Boost is Reflex's alone; Anti-Lag 2 is on or off.
		static const char CONTROL[] = "delag_next_osd_supported_in_dxxp = 1";
		AmdAntiLagData data = {};
		data.size = sizeof(data);
		data.version = 1;
		data.mode = (mode != DIRECT3D11_LOW_LATENCY_OFF) ? AMD_ANTI_LAG_ON : AMD_ANTI_LAG_OFF;
		data.controlString = CONTROL;
		data.controlStringLength = sizeof(CONTROL) - 1;
		const HRESULT result = AntiLag->UpdateAntiLagStateDx11(&data);
		snprintf(Report, sizeof(Report), "AMD Anti-Lag 2, mode %d asked (result 0x%08lx)", mode, (unsigned long)result);
	} else {
		snprintf(Report, sizeof(Report), "no Reflex or Anti-Lag 2 on this device, mode %d does nothing", mode);
	}
	Mode = mode;
}

// The maker of the card the device was made on.  A machine with a GeForce and a Radeon or Intel
// chip has nvapi64.dll whichever one the game runs on, and Reflex then fails on every call.
UINT device_vendor(ID3D11Device * device)
{
	IDXGIDevice * dxgi = NULL;
	if (FAILED(device->QueryInterface(__uuidof(IDXGIDevice), (void **)&dxgi))) {
		return 0;
	}
	IDXGIAdapter * adapter = NULL;
	DXGI_ADAPTER_DESC description = {};
	if (SUCCEEDED(dxgi->GetAdapter(&adapter))) {
		adapter->GetDesc(&description);
		adapter->Release();
	}
	dxgi->Release();
	return description.VendorId;
}

void mark(NvLatencyMarker marker)
{
	if (Vendor != VENDOR_REFLEX || ReflexSetLatencyMarker == NULL) {
		return;
	}
	NvLatencyMarkerParams params = {};
	params.version = nvapi_version<NvLatencyMarkerParams>(1);
	params.frameID = FrameId;
	params.markerType = marker;
	ReflexSetLatencyMarker(Device, &params);
}

}	// namespace

void Direct3D11_Latency_Start(ID3D11Device * device)
{
	Device = device;
	Mode = MODE_UNSET;
	FrameId = 0;
	FrameSlept = false;
	Report[0] = '\0';
	const UINT maker = device_vendor(device);
	if (maker == PCI_VENDOR_NVIDIA && find_reflex()) {
		Vendor = VENDOR_REFLEX;
	} else if (maker == PCI_VENDOR_AMD && find_anti_lag()) {
		Vendor = VENDOR_ANTI_LAG;
	} else {
		Vendor = VENDOR_NONE;
	}
}

void Direct3D11_Latency_Stop()
{
	if (Vendor == VENDOR_REFLEX && Mode != DIRECT3D11_LOW_LATENCY_OFF) {
		apply_mode(DIRECT3D11_LOW_LATENCY_OFF);
	}
	if (AntiLag != NULL) {
		AntiLag->Release();
		AntiLag = NULL;
	}
	Vendor = VENDOR_NONE;
	Device = NULL;
}

const char * Direct3D11_Low_Latency(int mode)
{
	if (Device == NULL || mode == Mode) {
		return NULL;
	}
	apply_mode(mode);
	return Report;
}

void Direct3D11_Latency_Sleep()
{
	if (Device == NULL || Mode == MODE_UNSET) {
		return;
	}
	++FrameId;
	FrameSlept = true;
	if (Vendor == VENDOR_REFLEX) {
		ReflexSleep(Device);
		mark(MARKER_SIMULATION_START);
	} else if (Vendor == VENDOR_ANTI_LAG && Mode != DIRECT3D11_LOW_LATENCY_OFF) {
		AntiLag->UpdateAntiLagStateDx11(NULL);
	}
}

void Direct3D11_Latency_Mark_Frame_Start()
{
	if (FrameSlept) {
		mark(MARKER_SIMULATION_END);
		mark(MARKER_RENDERSUBMIT_START);
	}
}

void Direct3D11_Latency_Mark_Frame_End()
{
	if (FrameSlept) {
		mark(MARKER_RENDERSUBMIT_END);
	}
}

void Direct3D11_Latency_Mark_Present(bool after)
{
	if (FrameSlept) {
		mark(after ? MARKER_PRESENT_END : MARKER_PRESENT_START);
		FrameSlept = !after;
	}
}

const char * Direct3D11_Latency_Report()
{
	if (Vendor != VENDOR_REFLEX) {
		return NULL;
	}
	NvSleepStatus status = {};
	status.version = nvapi_version<NvSleepStatus>(1);
	const NvStatus read = ReflexGetSleepStatus(Device, &status);
	static NvLatencyResult result;
	memset(&result, 0, sizeof(result));
	result.version = nvapi_version<NvLatencyResult>(1);
	double total_us = 0.0;
	unsigned frames = 0;
	if (ReflexGetLatency != NULL && ReflexGetLatency(Device, &result) == NVAPI_OK) {
		for (unsigned index = 0; index < LATENCY_REPORTS; ++index) {
			const NvFrameReport & report = result.frameReport[index];
			if (report.simStartTime != 0 && report.gpuRenderEndTime > report.simStartTime) {
				total_us += (double)(report.gpuRenderEndTime - report.simStartTime);
				++frames;
			}
		}
	}
	static char line[160];
	snprintf(line, sizeof(line), "reflex low latency %d (status %d, game sleep %d), pass start to gpu end %.2f ms (%u frames)",
		(int)status.lowLatencyMode, read, (int)status.useGameSleep,
		(frames > 0) ? total_us / frames / MICROSECONDS_PER_MILLISECOND : 0.0, frames);
	return line;
}
