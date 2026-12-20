/*
** Command & Conquer Generals Zero Hour(tm) Reforged
**
** The interface of zhr_dlss.dll, the small library that holds NVIDIA's DLSS Super Resolution for the
** Direct3D 11 frame.  NVIDIA's NGX library is built against the DLL runtime and the game against the
** static one, so the two cannot share an image: the library is its own DLL, built only where the NGX
** SDK sits in Libraries/Source/NGX (vendor.ps1), and the game loads it by name and does without when
** it is not there (dx11dlss.cpp).  Every call returns 0 on success; zhr_dlss_error says why one did not.
*/

#ifndef ZHR_DLSS_H
#define ZHR_DLSS_H

#include <d3d11.h>

#ifdef ZHR_DLSS_BUILDING
#define ZHR_DLSS_EXPORT extern "C" __declspec(dllexport)
#else
#define ZHR_DLSS_EXPORT extern "C" __declspec(dllimport)
#endif

// The quality modes, our own numbers so the game needs none of NVIDIA's headers.
enum ZhrDlssQuality
{
	ZHR_DLSS_ULTRA_PERFORMANCE = 0,
	ZHR_DLSS_PERFORMANCE = 1,
	ZHR_DLSS_BALANCED = 2,
	ZHR_DLSS_QUALITY = 3,
	ZHR_DLSS_DLAA = 4,
};

struct ZhrDlssFrame
{
	ID3D11Resource * Colour;	// the frame at the render size, tone mapped
	ID3D11Resource * Depth;		// the scene's depth at the render size, nought near
	ID3D11Resource * Motion;	// R16G16 float, the last frame's pixel minus this one's, render pixels
	ID3D11Resource * Output;	// the display size, an unordered access texture
	unsigned RenderWidth;
	unsigned RenderHeight;
	float JitterX;				// the sub-pixel jitter of the frame, render pixels
	float JitterY;
	int Reset;					// one when the history is no use: the first frame, a new feature
};

typedef int (*ZhrDlssStartFunction)(ID3D11Device * device, const wchar_t * data_folder);
typedef int (*ZhrDlssRangeFunction)(unsigned display_width, unsigned display_height, int quality,
	unsigned * min_width, unsigned * min_height, unsigned * max_width, unsigned * max_height);
typedef int (*ZhrDlssPrepareFunction)(ID3D11DeviceContext * context, unsigned render_width, unsigned render_height,
	unsigned display_width, unsigned display_height, int quality);
typedef int (*ZhrDlssEvaluateFunction)(ID3D11DeviceContext * context, const ZhrDlssFrame * frame);
typedef void (*ZhrDlssStopFunction)(ID3D11Device * device);
typedef const char * (*ZhrDlssErrorFunction)();

// NGX up on the device and DLSS Super Resolution offered by the driver; NGX keeps its logs and
// cache under data_folder.
ZHR_DLSS_EXPORT int zhr_dlss_start(ID3D11Device * device, const wchar_t * data_folder);
// The render sizes a feature of this quality takes for this display size.
ZHR_DLSS_EXPORT int zhr_dlss_range(unsigned display_width, unsigned display_height, int quality,
	unsigned * min_width, unsigned * min_height, unsigned * max_width, unsigned * max_height);
// A feature for these sizes and quality, the old one released.
ZHR_DLSS_EXPORT int zhr_dlss_prepare(ID3D11DeviceContext * context, unsigned render_width, unsigned render_height,
	unsigned display_width, unsigned display_height, int quality);
ZHR_DLSS_EXPORT int zhr_dlss_evaluate(ID3D11DeviceContext * context, const ZhrDlssFrame * frame);
ZHR_DLSS_EXPORT void zhr_dlss_stop(ID3D11Device * device);
ZHR_DLSS_EXPORT const char * zhr_dlss_error();

#endif
