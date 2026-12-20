/*
** Command & Conquer Generals Zero Hour(tm) Reforged
**
** The game's side of DLSS Super Resolution: zhr_dlss.dll loaded by name, its calls through pointers.
** See dx11dlss.h.
*/

#include "dx11dlss.h"

#include <stdio.h>

static const char LIBRARY_NAME[] = "zhr_dlss.dll";

// Each quality's share of the display width, NVIDIA's own; a render size is given the nearest mode
// at or under its share, so Render Scale picks the mode and DLSS takes the size within its range.
struct QualityShare
{
	int Quality;
	float Share;
	const char * Name;
};

static const QualityShare QUALITY_SHARES[] = {
	{ ZHR_DLSS_DLAA, 0.99f, "DLAA" },
	{ ZHR_DLSS_QUALITY, 0.62f, "Quality" },
	{ ZHR_DLSS_BALANCED, 0.55f, "Balanced" },
	{ ZHR_DLSS_PERFORMANCE, 0.45f, "Performance" },
	{ ZHR_DLSS_ULTRA_PERFORMANCE, 0.0f, "Ultra Performance" },
};

DX11DlssClass::DX11DlssClass()
	: Library(NULL), StartCall(NULL), RangeCall(NULL), PrepareCall(NULL), EvaluateCall(NULL), StopCall(NULL),
	ErrorCall(NULL), Running(false), Fitted(false), FreshFeature(false), RenderWidth(0), RenderHeight(0),
	DisplayWidth(0), DisplayHeight(0), Quality(ZHR_DLSS_QUALITY), OutputTexture(NULL), OutputView(NULL)
{
}

int DX11DlssClass::Quality_For(unsigned render_width, unsigned display_width)
{
	const float share = static_cast<float>(render_width) / static_cast<float>(display_width);
	for (const QualityShare & entry : QUALITY_SHARES) {
		if (share >= entry.Share) {
			return entry.Quality;
		}
	}
	return ZHR_DLSS_ULTRA_PERFORMANCE;
}

const char * DX11DlssClass::Quality_Name() const
{
	for (const QualityShare & entry : QUALITY_SHARES) {
		if (entry.Quality == Quality) {
			return entry.Name;
		}
	}
	return "unknown";
}

bool DX11DlssClass::Start(ID3D11Device * device, const wchar_t * data_folder)
{
	if (Running) {
		return true;
	}
	if (Library == NULL) {
		Library = LoadLibraryA(LIBRARY_NAME);
		if (Library == NULL) {
			char why[160];
			snprintf(why, sizeof(why), "%s did not load (error %lu)", LIBRARY_NAME, GetLastError());
			Why = why;
			return false;
		}
		StartCall = reinterpret_cast<ZhrDlssStartFunction>(GetProcAddress(Library, "zhr_dlss_start"));
		RangeCall = reinterpret_cast<ZhrDlssRangeFunction>(GetProcAddress(Library, "zhr_dlss_range"));
		PrepareCall = reinterpret_cast<ZhrDlssPrepareFunction>(GetProcAddress(Library, "zhr_dlss_prepare"));
		EvaluateCall = reinterpret_cast<ZhrDlssEvaluateFunction>(GetProcAddress(Library, "zhr_dlss_evaluate"));
		StopCall = reinterpret_cast<ZhrDlssStopFunction>(GetProcAddress(Library, "zhr_dlss_stop"));
		ErrorCall = reinterpret_cast<ZhrDlssErrorFunction>(GetProcAddress(Library, "zhr_dlss_error"));
		if (StartCall == NULL || RangeCall == NULL || PrepareCall == NULL || EvaluateCall == NULL || StopCall == NULL
				|| ErrorCall == NULL) {
			FreeLibrary(Library);
			Library = NULL;
			Why = std::string(LIBRARY_NAME) + " lacks a call this build expects";
			return false;
		}
	}
	if (StartCall(device, data_folder) != 0) {
		Why = ErrorCall();
		return false;
	}
	Running = true;
	Fitted = false;
	Why.clear();
	return true;
}

void DX11DlssClass::Stop(ID3D11Device * device)
{
	Release_Output();
	if (Running) {
		StopCall(device);
		Running = false;
	}
	Fitted = false;
}

void DX11DlssClass::Release_Output()
{
	if (OutputView != NULL) {
		OutputView->Release();
		OutputView = NULL;
	}
	if (OutputTexture != NULL) {
		OutputTexture->Release();
		OutputTexture = NULL;
	}
}

bool DX11DlssClass::Fit(ID3D11Device * device, ID3D11DeviceContext * context, unsigned render_width,
	unsigned render_height, unsigned display_width, unsigned display_height)
{
	if (!Running) {
		return false;
	}
	if (Fitted && render_width == RenderWidth && render_height == RenderHeight && display_width == DisplayWidth
			&& display_height == DisplayHeight) {
		return true;
	}
	if (!Fitted && !Why.empty() && render_width == RenderWidth && render_height == RenderHeight
			&& display_width == DisplayWidth && display_height == DisplayHeight) {
		return false;	// refused for these sizes already; asking every frame would make a feature every frame
	}
	RenderWidth = render_width;
	RenderHeight = render_height;
	DisplayWidth = display_width;
	DisplayHeight = display_height;
	Fitted = false;
	Release_Output();
	Quality = Quality_For(render_width, display_width);

	unsigned min_width = 0;
	unsigned min_height = 0;
	unsigned max_width = 0;
	unsigned max_height = 0;
	if (RangeCall(display_width, display_height, Quality, &min_width, &min_height, &max_width, &max_height) != 0) {
		Why = ErrorCall();
		return false;
	}
	// A range of nought is a driver that does not say; the feature's own creation decides then.
	if (max_width > 0 && (render_width < min_width || render_width > max_width || render_height < min_height
			|| render_height > max_height)) {
		char why[200];
		snprintf(why, sizeof(why), "%ux%u is outside %s's range for %ux%u, %ux%u to %ux%u", render_width, render_height,
			Quality_Name(), display_width, display_height, min_width, min_height, max_width, max_height);
		Why = why;
		return false;
	}

	D3D11_TEXTURE2D_DESC description;
	memset(&description, 0, sizeof(description));
	description.Width = display_width;
	description.Height = display_height;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;	// an unordered access store every feature level 11 card takes
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
	if (FAILED(device->CreateTexture2D(&description, NULL, &OutputTexture))
			|| FAILED(device->CreateShaderResourceView(OutputTexture, NULL, &OutputView))) {
		Release_Output();
		Why = "the device refused DLSS's output texture";
		return false;
	}
	if (PrepareCall(context, render_width, render_height, display_width, display_height, Quality) != 0) {
		Release_Output();
		Why = ErrorCall();
		return false;
	}
	Fitted = true;
	FreshFeature = true;
	Why.clear();
	return true;
}

bool DX11DlssClass::Evaluate(ID3D11DeviceContext * context, ZhrDlssFrame & frame)
{
	if (!Fitted) {
		return false;
	}
	frame.Output = OutputTexture;
	frame.Reset = (frame.Reset != 0 || FreshFeature) ? 1 : 0;
	FreshFeature = false;
	if (EvaluateCall(context, &frame) != 0) {
		// Unfitted, so the next frame asks Fit, which refuses these sizes on this Why and the jitter
		// stays off rather than shaking an EASU picture.
		Why = ErrorCall();
		Fitted = false;
		return false;
	}
	return true;
}
