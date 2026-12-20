/*
** The Light Bounces option at the Ray Traced shadow level: sunlight that strikes one surface and
** lands on another, traced through the ray grid (dx11raygrid.h).  The pass is
** DX11BackendClass::Trace_Ray_Bounces, whose half of the class is in dx11raybounce.cpp; this holds
** its programs and textures.
**
** Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
*/

#ifndef DX11RAYBOUNCE_H
#define DX11RAYBOUNCE_H

#include <d3d11.h>

class DX11BackendClass;

class DX11RayBounceClass
{
public:
	enum { MOST_BOUNCES = 8 };

	DX11RayBounceClass();
	~DX11RayBounceClass() { Release(); }

	// 0 is off; 1 to MOST_BOUNCES the surfaces a path may strike.
	void Set_Bounces(unsigned bounces);
	unsigned Bounces() const { return BounceCount; }
	// The denoiser: the fold's 3x3 and three edge filter passes weigh a neighbour by whether the
	// depth puts it on the pixel's own surface, and the apply spreads the light by depth.
	void Set_Denoise(bool on) { Denoise = on; }

	// The next trace starts its history afresh.
	void Forget() { HistoryHeld = false; }
	// A frame begins: a trace after one that did not trace the frame before starts afresh, so a
	// new map, the shell or a filter's frames between two traces leave nothing behind.
	void Open_Frame() { TracedLastFrame = TracedThisFrame; TracedThisFrame = false; }
	void Release();
	// The programs, the states and the half size textures for a scene this size; false for good once refused.
	bool Make(DX11BackendClass & backend, ID3D11Device * device, unsigned width, unsigned height);

private:
	friend class DX11BackendClass;
	DX11RayBounceClass(const DX11RayBounceClass &);
	DX11RayBounceClass & operator=(const DX11RayBounceClass &);

	struct Constants
	{
		float WorldFromClip[16];
		float ClipFromWorld[16];
		float PreviousClipFromWorld[16];	///< the camera the history was traced under
		float Screen[4];				///< full width, height and their reciprocals
		float Half[4];					///< half width, height; frame number; history held
		float Sun[4];					///< the way to the sun, one when there is a sun
		float SunColour[4];				///< the sun's colour; bounces
		float Tuning[4];				///< world units a pixel spans per unit of eye distance, most frames folded, strength, reach
		float Filter[4];				///< the edge filter's step in half size pixels; one when denoising
	};

	bool Refused;
	unsigned BounceCount;
	bool Denoise;
	unsigned Width;
	unsigned Height;
	ID3D11ComputeShader * Program;
	ID3D11ComputeShader * Accumulate;
	ID3D11ComputeShader * EdgeFilter;
	ID3D11PixelShader * Apply;
	ID3D11BlendState * ApplyBlend;
	ID3D11Buffer * ConstantBuffer;
	ID3D11SamplerState * Sampler;
	ID3D11Texture2D * Texture;			///< this frame's paths: the light gathered, -1 in alpha where none was traced
	ID3D11UnorderedAccessView * Write;
	ID3D11ShaderResourceView * Read;
	ID3D11Texture2D * Spare;			///< the edge filter's other target; the raw paths' texture is the first
	ID3D11UnorderedAccessView * SpareWrite;
	ID3D11ShaderResourceView * SpareRead;
	// Two in turn: the light folded and, in alpha, the eye distance and the frames folded together.
	ID3D11Texture2D * History[2];
	ID3D11UnorderedAccessView * HistoryWrite[2];
	ID3D11ShaderResourceView * HistoryRead[2];
	unsigned HistoryIndex;
	bool HistoryHeld;
	bool TracedThisFrame;
	bool TracedLastFrame;
	float HistoryClipFromWorld[16];
	unsigned FrameNumber;
};

#endif // DX11RAYBOUNCE_H
