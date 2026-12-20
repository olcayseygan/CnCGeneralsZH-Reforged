/*
** The Direct3D 11 scene's motion vectors and its camera jitter, the input a temporal upscaler, a
** generated frame and a denoiser read.  Every pixel's vector is where its surface stood on the
** screen the frame before, minus where it stands now, in pixels of the scene target, both without
** the jitter: the camera's own motion, taken from the depth through this frame's camera and the
** last one's.  A unit's own motion is not in it yet.  DX11BackendClass::Scene_Motion makes it on
** demand, once a frame; nothing asks for it while no reader is on.
**
** Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
*/

#ifndef DX11MOTION_H
#define DX11MOTION_H

#include <d3d11.h>

class DX11BackendClass;

class DX11MotionClass
{
public:
	// What the program reads at b0: the scene's clip space back into the world as the depth was
	// drawn (jittered), the world into this frame's and the last frame's clip space without the
	// jitter, and the target's width, height and their reciprocals.
	struct Constants
	{
		float WorldFromClip[16];
		float ClipFromWorld[16];
		float PreviousClipFromWorld[16];
		float Screen[4];
	};

	DX11MotionClass();
	~DX11MotionClass() { Release(); }

	// The program's text, the depth at t0 and the vectors at u0, for the backend and its test.
	static const char * Program();

	// The vectors of a width by height scene into an R16G16 float texture; NULL when the device
	// refused any of it.
	ID3D11ShaderResourceView * Compute(DX11BackendClass & backend, ID3D11Device * device, ID3D11DeviceContext * context,
		ID3D11ShaderResourceView * depth, unsigned width, unsigned height, const Constants & block);

	void Release();

	// The texture Compute last wrote, NULL before the first.
	ID3D11Texture2D * Last_Texture() const { return Texture; }

private:
	bool Make(DX11BackendClass & backend, ID3D11Device * device, unsigned width, unsigned height);

	bool Refused;
	unsigned Width;
	unsigned Height;
	ID3D11ComputeShader * Shader;
	ID3D11Buffer * ConstantBuffer;
	ID3D11Texture2D * Texture;
	ID3D11UnorderedAccessView * Write;
	ID3D11ShaderResourceView * Read;
};

// The sub-pixel offset of the n-th frame of an eight frame Halton (2, 3) cycle, each axis in
// pixels between -0.5 and 0.5.
void Direct3D11_Jitter_Offset(unsigned frame, float & x, float & y);

#endif // DX11MOTION_H
