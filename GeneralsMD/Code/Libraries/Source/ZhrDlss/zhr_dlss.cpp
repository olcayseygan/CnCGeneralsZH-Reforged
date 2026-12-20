/*
** Command & Conquer Generals Zero Hour(tm) Reforged
**
** zhr_dlss.dll: NVIDIA's DLSS Super Resolution through the NGX SDK, behind the plain C calls of
** zhr_dlss.h.  Built against the DLL runtime because NVIDIA's NGX library is; see the header for why
** it is a library of its own.  nvngx_dlss.dll, the model itself, is found beside the exe by NGX.
*/

#define ZHR_DLSS_BUILDING
#include "zhr_dlss.h"

#include <nvsdk_ngx.h>
#include <nvsdk_ngx_helpers.h>
#include <nvsdk_ngx_helpers_d3d.h>
#include <stdio.h>
#include <stdlib.h>

// The fork's NGX project, an identifier NGX files its logs and settings under; no secret in it.
static const char PROJECT_ID[] = "5f0c6a2e-8b1d-4e7a-9d3c-2a6b0e4f7c18";
static const char ENGINE_VERSION[] = "1";

static NVSDK_NGX_Parameter * Capabilities = NULL;
static NVSDK_NGX_Handle * Feature = NULL;
static bool Started = false;
static char LastError[256] = "";

static int failed(NVSDK_NGX_Result result, const char * where)
{
	snprintf(LastError, sizeof(LastError), "%s returned 0x%08X", where, static_cast<unsigned>(result));
	return -1;
}

static int refused(const char * why)
{
	snprintf(LastError, sizeof(LastError), "%s", why);
	return -1;
}

static NVSDK_NGX_PerfQuality_Value ngx_quality(int quality)
{
	switch (quality) {
	case ZHR_DLSS_ULTRA_PERFORMANCE: return NVSDK_NGX_PerfQuality_Value_UltraPerformance;
	case ZHR_DLSS_PERFORMANCE: return NVSDK_NGX_PerfQuality_Value_MaxPerf;
	case ZHR_DLSS_BALANCED: return NVSDK_NGX_PerfQuality_Value_Balanced;
	case ZHR_DLSS_DLAA: return NVSDK_NGX_PerfQuality_Value_DLAA;
	default: return NVSDK_NGX_PerfQuality_Value_MaxQuality;
	}
}

ZHR_DLSS_EXPORT int zhr_dlss_start(ID3D11Device * device, const wchar_t * data_folder)
{
	if (Started) {
		return 0;
	}
	// ZHR_DLSS_LOG=1 or 2 turns NGX's own log on, written under the data folder.
	NVSDK_NGX_FeatureCommonInfo info;
	memset(&info, 0, sizeof(info));
	const char * log_level = getenv("ZHR_DLSS_LOG");
	info.LoggingInfo.MinimumLoggingLevel = (log_level == NULL) ? NVSDK_NGX_LOGGING_LEVEL_OFF
		: (atoi(log_level) >= 2) ? NVSDK_NGX_LOGGING_LEVEL_VERBOSE : NVSDK_NGX_LOGGING_LEVEL_ON;
	NVSDK_NGX_Result result = NVSDK_NGX_D3D11_Init_with_ProjectID(PROJECT_ID, NVSDK_NGX_ENGINE_TYPE_CUSTOM,
		ENGINE_VERSION, data_folder, device, &info);
	if (NVSDK_NGX_FAILED(result)) {
		return failed(result, "NVSDK_NGX_D3D11_Init_with_ProjectID");
	}
	Started = true;
	result = NVSDK_NGX_D3D11_GetCapabilityParameters(&Capabilities);
	if (NVSDK_NGX_FAILED(result)) {
		zhr_dlss_stop(device);
		return failed(result, "NVSDK_NGX_D3D11_GetCapabilityParameters");
	}
	int needs_driver = 0;
	unsigned major = 0;
	unsigned minor = 0;
	if (NVSDK_NGX_SUCCEED(Capabilities->Get(NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver, &needs_driver))
			&& needs_driver != 0) {
		Capabilities->Get(NVSDK_NGX_Parameter_SuperSampling_MinDriverVersionMajor, &major);
		Capabilities->Get(NVSDK_NGX_Parameter_SuperSampling_MinDriverVersionMinor, &minor);
		zhr_dlss_stop(device);
		snprintf(LastError, sizeof(LastError), "the driver is too old for DLSS, %u.%u or newer wanted", major, minor);
		return -1;
	}
	int available = 0;
	if (NVSDK_NGX_FAILED(Capabilities->Get(NVSDK_NGX_Parameter_SuperSampling_Available, &available)) || available == 0) {
		int feature_result = 0;
		Capabilities->Get(NVSDK_NGX_Parameter_SuperSampling_FeatureInitResult, &feature_result);
		zhr_dlss_stop(device);
		snprintf(LastError, sizeof(LastError), "DLSS Super Resolution not offered on this GPU (0x%08X)",
			static_cast<unsigned>(feature_result));
		return -1;
	}
	return 0;
}

ZHR_DLSS_EXPORT int zhr_dlss_range(unsigned display_width, unsigned display_height, int quality,
	unsigned * min_width, unsigned * min_height, unsigned * max_width, unsigned * max_height)
{
	if (!Started) {
		return refused("NGX not started");
	}
	unsigned optimal_width = 0;
	unsigned optimal_height = 0;
	float sharpness = 0.0f;
	const NVSDK_NGX_Result result = NGX_DLSS_GET_OPTIMAL_SETTINGS(Capabilities, display_width, display_height,
		ngx_quality(quality), &optimal_width, &optimal_height, max_width, max_height, min_width, min_height, &sharpness);
	return NVSDK_NGX_FAILED(result) ? failed(result, "NGX_DLSS_GET_OPTIMAL_SETTINGS") : 0;
}

ZHR_DLSS_EXPORT int zhr_dlss_prepare(ID3D11DeviceContext * context, unsigned render_width, unsigned render_height,
	unsigned display_width, unsigned display_height, int quality)
{
	if (!Started) {
		return refused("NGX not started");
	}
	if (Feature != NULL) {
		NVSDK_NGX_D3D11_ReleaseFeature(Feature);
		Feature = NULL;
	}
	NVSDK_NGX_DLSS_Create_Params create;
	memset(&create, 0, sizeof(create));
	create.Feature.InWidth = render_width;
	create.Feature.InHeight = render_height;
	create.Feature.InTargetWidth = display_width;
	create.Feature.InTargetHeight = display_height;
	create.Feature.InPerfQualityValue = ngx_quality(quality);
	// The vectors are at the render size and carry no jitter; the colour is tone mapped eight bits.
	create.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
	const NVSDK_NGX_Result result = NGX_D3D11_CREATE_DLSS_EXT(context, &Feature, Capabilities, &create);
	if (NVSDK_NGX_FAILED(result)) {
		Feature = NULL;
		return failed(result, "NGX_D3D11_CREATE_DLSS_EXT");
	}
	return 0;
}

ZHR_DLSS_EXPORT int zhr_dlss_evaluate(ID3D11DeviceContext * context, const ZhrDlssFrame * frame)
{
	if (Feature == NULL) {
		return refused("no DLSS feature made");
	}
	NVSDK_NGX_D3D11_DLSS_Eval_Params evaluate;
	memset(&evaluate, 0, sizeof(evaluate));
	evaluate.Feature.pInColor = frame->Colour;
	evaluate.Feature.pInOutput = frame->Output;
	evaluate.pInDepth = frame->Depth;
	evaluate.pInMotionVectors = frame->Motion;
	evaluate.InJitterOffsetX = frame->JitterX;
	evaluate.InJitterOffsetY = frame->JitterY;
	evaluate.InRenderSubrectDimensions.Width = frame->RenderWidth;
	evaluate.InRenderSubrectDimensions.Height = frame->RenderHeight;
	evaluate.InReset = frame->Reset;
	evaluate.InMVScaleX = 1.0f;
	evaluate.InMVScaleY = 1.0f;
	const NVSDK_NGX_Result result = NGX_D3D11_EVALUATE_DLSS_EXT(context, Feature, Capabilities, &evaluate);
	return NVSDK_NGX_FAILED(result) ? failed(result, "NGX_D3D11_EVALUATE_DLSS_EXT") : 0;
}

ZHR_DLSS_EXPORT void zhr_dlss_stop(ID3D11Device * device)
{
	if (Feature != NULL) {
		NVSDK_NGX_D3D11_ReleaseFeature(Feature);
		Feature = NULL;
	}
	if (Capabilities != NULL) {
		NVSDK_NGX_D3D11_DestroyParameters(Capabilities);
		Capabilities = NULL;
	}
	if (Started) {
		NVSDK_NGX_D3D11_Shutdown1(device);
		Started = false;
	}
}

ZHR_DLSS_EXPORT const char * zhr_dlss_error()
{
	return LastError;
}
