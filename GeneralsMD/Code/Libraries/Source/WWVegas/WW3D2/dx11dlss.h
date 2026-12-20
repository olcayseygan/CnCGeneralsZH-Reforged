/*
** Command & Conquer Generals Zero Hour(tm) Reforged
**
** DLSS Super Resolution on the Direct3D 11 frame, through zhr_dlss.dll (zhr_dlss.h) loaded by name:
** a machine without the library, without an NVIDIA RTX card or with an old driver keeps EASU, and
** Reason says which.  The post chain hands it the tone mapped frame at the render size where EASU
** would have taken it, with the scene's depth and motion vectors (dx11motion.h), and gets back the
** display size in Output.
*/

#ifndef DX11DLSS_H
#define DX11DLSS_H

#include "zhr_dlss.h"

#include <windows.h>
#include <string>

class DX11DlssClass
{
public:
	DX11DlssClass();

	// zhr_dlss.dll loaded and NGX started on the device; false with a Reason when either fails.
	bool Start(ID3D11Device * device, const wchar_t * data_folder);
	void Stop(ID3D11Device * device);
	bool Started() const { return Running; }

	// A feature and an output for these sizes, made again only when they change; false when DLSS will
	// not take the render size for this display (outside the range of the quality the ratio picks).
	bool Fit(ID3D11Device * device, ID3D11DeviceContext * context, unsigned render_width, unsigned render_height,
		unsigned display_width, unsigned display_height);
	// The frame into Output; Reset is forced on the first frame of a feature.
	bool Evaluate(ID3D11DeviceContext * context, ZhrDlssFrame & frame);
	ID3D11Texture2D * Output() const { return OutputTexture; }
	// The feature was made since the last Evaluate: NGX bound its own state on the context.
	bool Fresh() const { return FreshFeature; }
	ID3D11ShaderResourceView * Output_View() const { return OutputView; }

	const std::string & Reason() const { return Why; }
	// The quality the last Fit picked, for the log: Ultra Performance, Performance, Balanced, Quality, DLAA.
	const char * Quality_Name() const;

	// The quality a render size over a display size calls for.
	static int Quality_For(unsigned render_width, unsigned display_width);

private:
	void Release_Output();

	HMODULE Library;
	ZhrDlssStartFunction StartCall;
	ZhrDlssRangeFunction RangeCall;
	ZhrDlssPrepareFunction PrepareCall;
	ZhrDlssEvaluateFunction EvaluateCall;
	ZhrDlssStopFunction StopCall;
	ZhrDlssErrorFunction ErrorCall;
	bool Running;
	bool Fitted;
	bool FreshFeature;
	unsigned RenderWidth;
	unsigned RenderHeight;
	unsigned DisplayWidth;
	unsigned DisplayHeight;
	int Quality;
	ID3D11Texture2D * OutputTexture;
	ID3D11ShaderResourceView * OutputView;
	std::string Why;
};

#endif
