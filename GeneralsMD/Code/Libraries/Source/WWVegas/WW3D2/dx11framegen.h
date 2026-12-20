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

// Frame Generation: a picture shown between two drawn ones.
//
// The world on the back buffer is kept each frame, before the interface goes over it.  At the
// present, the frame half way between the last world and this one is drawn from this world moved
// back by half its motion vectors (the last world where that lands off the screen), and wherever
// the finished frame differs from its own world, which is the interface, the finished frame is
// taken as it is.  That picture is presented first and the finished frame after it.
//
// The motion vectors carry the camera alone, so a unit that moves shows where it is in the newer
// frame on both pictures: no trail, half a frame early.  The newer world is read bilinearly at a
// fraction of a pixel under a pan, so a generated picture is a little softer than the two around it.

#ifndef DX11FRAMEGEN_H
#define DX11FRAMEGEN_H

#include <d3d11.h>

class DX11DeviceClass;

class DX11FrameGenClass
{
public:
	DX11FrameGenClass();
	~DX11FrameGenClass();

	// Copies the world now on the back buffer in as this frame's; the one before becomes the
	// earlier.  False when the copies could not be made.
	bool Keep_World(DX11DeviceClass & device);
	// Both worlds kept, the earlier one from the frame just before.
	bool Has_Pair() const { return KeptWorlds >= 2; }
	// The worlds are of no use past a camera cut, a resize or the option going off.
	void Forget() { KeptWorlds = 0; }

	// Saves the finished frame and draws the one between over the back buffer.  motion is the
	// scene's motion vectors in its own pixels, earlier position minus this one.
	bool Draw_Between(DX11DeviceClass & device, ID3D11ShaderResourceView * motion);
	// The finished frame back on the back buffer, for its own present.
	void Put_Back(DX11DeviceClass & device);

	// Compiles the two programs, so the first frame with a pair does not pay for it.
	bool Create_Programs(ID3D11Device * device);

	void Release();

private:
	DX11FrameGenClass(const DX11FrameGenClass &);
	DX11FrameGenClass & operator=(const DX11FrameGenClass &);

	struct Surface
	{
		ID3D11Texture2D * Texture;
		ID3D11ShaderResourceView * View;
	};

	bool Fit(DX11DeviceClass & device, ID3D11Texture2D * back_buffer);
	static void Release_Surface(Surface & surface);

	Surface Worlds[2];
	unsigned NewestWorld;
	unsigned KeptWorlds;
	Surface Finished;
	unsigned Width;
	unsigned Height;

	ID3D11VertexShader * VertexShader;
	ID3D11PixelShader * PixelShader;
	ID3D11SamplerState * PointSampler;
	ID3D11SamplerState * LinearSampler;
	ID3D11Buffer * Constants;
	ID3D11RasterizerState * Rasterizer;
	ID3D11DepthStencilState * NoDepth;
	ID3D11BlendState * NoBlend;
	bool ProgramsTried;
};

#endif
