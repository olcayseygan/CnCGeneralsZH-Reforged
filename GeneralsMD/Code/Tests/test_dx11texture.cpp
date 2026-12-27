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

// The Direct3D 11 copy of a Direct3D 9 texture, made and then read back.
//
// This needs both devices, because the whole point of the file under test is that it reads a
// texture out of one API and writes it into the other.  The D3D9 device is created the way
// test_dx9_smoke creates one; a machine with no D3D9 device at all reports the tests as skipped
// rather than failing, since there is nothing to check there.
//
// What has to hold is that the pixels arrive unchanged, that a second bind of the same texture
// finds the copy instead of making another, and that an X8R8G8B8 texture - whose unused byte the
// loaders leave at whatever it happens to be - comes out opaque rather than invisible.

#include "test_harness.h"

#include "dx11device.h"
#include "dx11texture.h"

#include <d3d9.h>
#include <d3d11.h>
#include <windows.h>
#include <string.h>
#include <vector>

static const unsigned TEXTURE_SIZE = 8;
static const unsigned ONE_LEVEL = 1;
static const unsigned char TRANSPARENT_UNUSED_BYTE = 0x00;

// The D3D9 device the copy is read from, plus the window it needs, torn down together.
class Direct3D9Fixture
{
public:
	Direct3D9Fixture() : Window(NULL), Direct3D(NULL), Device(NULL) {}

	~Direct3D9Fixture()
	{
		if (Device != NULL) {
			Device->Release();
		}
		if (Direct3D != NULL) {
			Direct3D->Release();
		}
		if (Window != NULL) {
			DestroyWindow(Window);
		}
	}

	bool Create()
	{
		Window = CreateWindowExA(0, "STATIC", "dx11texture", WS_OVERLAPPED, 0, 0, 64, 64, NULL,
			NULL, GetModuleHandle(NULL), NULL);
		if (Window == NULL) {
			return false;
		}

		Direct3D = Direct3DCreate9(D3D_SDK_VERSION);
		if (Direct3D == NULL) {
			return false;
		}

		D3DDISPLAYMODE display_mode;
		if (FAILED(Direct3D->GetAdapterDisplayMode(D3DADAPTER_DEFAULT, &display_mode))) {
			return false;
		}

		D3DPRESENT_PARAMETERS present;
		memset(&present, 0, sizeof(present));
		present.BackBufferWidth = 64;
		present.BackBufferHeight = 64;
		present.Windowed = TRUE;
		present.SwapEffect = D3DSWAPEFFECT_DISCARD;
		present.BackBufferFormat = display_mode.Format;
		present.hDeviceWindow = Window;

		return SUCCEEDED(Direct3D->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, Window,
			D3DCREATE_SOFTWARE_VERTEXPROCESSING, &present, &Device));
	}

	IDirect3DDevice9 * Get() { return Device; }

private:
	Direct3D9Fixture(const Direct3D9Fixture &);
	Direct3D9Fixture & operator=(const Direct3D9Fixture &);

	HWND Window;
	IDirect3D9 * Direct3D;
	IDirect3DDevice9 * Device;
};

// A managed texture with a known pattern in it, which is what every loader in the engine produces.
static IDirect3DTexture9 * filled_texture(IDirect3DDevice9 * device, D3DFORMAT format,
	unsigned char unused_byte)
{
	IDirect3DTexture9 * texture = NULL;
	if (FAILED(device->CreateTexture(TEXTURE_SIZE, TEXTURE_SIZE, ONE_LEVEL, 0, format,
			D3DPOOL_MANAGED, &texture, NULL))) {
		return NULL;
	}

	D3DLOCKED_RECT locked;
	if (FAILED(texture->LockRect(0, &locked, NULL, 0))) {
		texture->Release();
		return NULL;
	}

	for (unsigned row = 0; row < TEXTURE_SIZE; ++row) {
		unsigned char * out = (unsigned char *)locked.pBits + row * locked.Pitch;
		for (unsigned column = 0; column < TEXTURE_SIZE; ++column) {
			out[column * 4 + 0] = (unsigned char)column;			// blue
			out[column * 4 + 1] = (unsigned char)row;			// green
			out[column * 4 + 2] = (unsigned char)(row + column);	// red
			out[column * 4 + 3] = unused_byte;
		}
	}
	texture->UnlockRect(0);

	return texture;
}

// The copy, level zero, through a staging texture - the only way to see what UpdateSubresource put
// in a default-usage texture.
static bool read_back(DX11DeviceClass & device, ID3D11ShaderResourceView * view,
	unsigned char * out, unsigned out_pitch)
{
	ID3D11Resource * resource = NULL;
	view->GetResource(&resource);

	D3D11_TEXTURE2D_DESC description;
	((ID3D11Texture2D *)resource)->GetDesc(&description);
	description.Usage = D3D11_USAGE_STAGING;
	description.BindFlags = 0;
	description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

	ID3D11Texture2D * staging = NULL;
	if (FAILED(device.Get_Device()->CreateTexture2D(&description, NULL, &staging))) {
		resource->Release();
		return false;
	}

	device.Get_Context()->CopyResource(staging, resource);

	D3D11_MAPPED_SUBRESOURCE mapped;
	const bool mapped_ok =
		SUCCEEDED(device.Get_Context()->Map(staging, 0, D3D11_MAP_READ, 0, &mapped));
	if (mapped_ok) {
		for (unsigned row = 0; row < TEXTURE_SIZE; ++row) {
			memcpy(out + row * out_pitch, (const unsigned char *)mapped.pData + row * mapped.RowPitch,
				out_pitch);
		}
		device.Get_Context()->Unmap(staging, 0);
	}

	staging->Release();
	resource->Release();
	return mapped_ok;
}

TEST(dx11texture_a_managed_texture_arrives_pixel_for_pixel)
{
	Direct3D9Fixture d3d9;
	if (!d3d9.Create()) {
		printf("skip: no Direct3D 9 device on this machine\n");
		return;
	}

	DX11DeviceClass d3d11;
	CHECK(d3d11.Create_Offscreen());

	IDirect3DTexture9 * texture = filled_texture(d3d9.Get(), D3DFMT_A8R8G8B8, 0x80);
	CHECK(texture != NULL);

	ID3D11ShaderResourceView * view =
		DX11Texture_Mirror(d3d11.Get_Device(), d3d11.Get_Context(), texture);
	CHECK(view != NULL);

	unsigned char pixels[TEXTURE_SIZE * TEXTURE_SIZE * 4];
	CHECK(read_back(d3d11, view, pixels, TEXTURE_SIZE * 4));

	for (unsigned row = 0; row < TEXTURE_SIZE; ++row) {
		for (unsigned column = 0; column < TEXTURE_SIZE; ++column) {
			const unsigned char * pixel = pixels + row * TEXTURE_SIZE * 4 + column * 4;
			CHECK_EQ(pixel[0], (unsigned char)column);
			CHECK_EQ(pixel[1], (unsigned char)row);
			CHECK_EQ(pixel[2], (unsigned char)(row + column));
			CHECK_EQ(pixel[3], 0x80);
		}
	}

	texture->Release();
}

// The kind a night sheet was marked with comes back on the first bind and on one the cache answers, and
// no other texture has one.
TEST(dx11texture_a_self_lit_mark_comes_back_with_every_bind)
{
	Direct3D9Fixture d3d9;
	if (!d3d9.Create()) {
		printf("skip: no Direct3D 9 device on this machine\n");
		return;
	}
	DX11DeviceClass d3d11;
	CHECK(d3d11.Create_Offscreen());

	const unsigned LAMP = 2;
	const unsigned UNSET = 99;
	IDirect3DTexture9 * night = filled_texture(d3d9.Get(), D3DFMT_A8R8G8B8, 0x80);
	IDirect3DTexture9 * day = filled_texture(d3d9.Get(), D3DFMT_A8R8G8B8, 0x80);
	DX11Texture_Mark_Self_Lit(night, LAMP);
	for (unsigned bind = 0; bind < 2; ++bind) {
		unsigned night_kind = UNSET;
		unsigned day_kind = UNSET;
		CHECK(DX11Texture_Mirror(d3d11.Get_Device(), d3d11.Get_Context(), night, &night_kind) != NULL);
		CHECK(DX11Texture_Mirror(d3d11.Get_Device(), d3d11.Get_Context(), day, &day_kind) != NULL);
		CHECK_EQ(night_kind, LAMP);
		CHECK_EQ(day_kind, 0u);
	}

	day->Release();
	night->Release();
}

// The second bind of a texture has to find the copy on it. Without that the whole texture is read
// and uploaded again on every bind, which is several hundred times a frame.
TEST(dx11texture_a_second_bind_finds_the_copy)
{
	Direct3D9Fixture d3d9;
	if (!d3d9.Create()) {
		printf("skip: no Direct3D 9 device on this machine\n");
		return;
	}

	DX11DeviceClass d3d11;
	CHECK(d3d11.Create_Offscreen());

	IDirect3DTexture9 * texture = filled_texture(d3d9.Get(), D3DFMT_A8R8G8B8, 0xff);
	CHECK(texture != NULL);

	unsigned mirrored_before = 0;
	unsigned reused_before = 0;
	unsigned refused_before = 0;
	DX11Texture_Statistics(mirrored_before, reused_before, refused_before);

	ID3D11ShaderResourceView * first =
		DX11Texture_Mirror(d3d11.Get_Device(), d3d11.Get_Context(), texture);
	ID3D11ShaderResourceView * second =
		DX11Texture_Mirror(d3d11.Get_Device(), d3d11.Get_Context(), texture);
	CHECK(first != NULL);
	CHECK(first == second);

	unsigned mirrored_after = 0;
	unsigned reused_after = 0;
	unsigned refused_after = 0;
	DX11Texture_Statistics(mirrored_after, reused_after, refused_after);
	CHECK_EQ(mirrored_after - mirrored_before, 1u);
	CHECK_EQ(reused_after - reused_before, 1u);

	texture->Release();
}

// A movie writes a new image into the same texture every frame.  Without a dirty mark the copy
// made on the first bind is what every later frame draws.
TEST(dx11texture_a_cpu_write_reaches_the_copy)
{
	Direct3D9Fixture d3d9;
	if (!d3d9.Create()) {
		printf("skip: no Direct3D 9 device on this machine\n");
		return;
	}

	DX11DeviceClass d3d11;
	CHECK(d3d11.Create_Offscreen());

	IDirect3DTexture9 * texture = filled_texture(d3d9.Get(), D3DFMT_A8R8G8B8, 0x80);
	CHECK(texture != NULL);

	ID3D11ShaderResourceView * view =
		DX11Texture_Mirror(d3d11.Get_Device(), d3d11.Get_Context(), texture);
	CHECK(view != NULL);

	D3DLOCKED_RECT locked;
	CHECK(SUCCEEDED(texture->LockRect(0, &locked, NULL, 0)));
	for (unsigned row = 0; row < TEXTURE_SIZE; ++row) {
		memset((unsigned char *)locked.pBits + row * locked.Pitch, 0x20, TEXTURE_SIZE * 4);
	}
	texture->UnlockRect(0);

	IDirect3DSurface9 * surface = NULL;
	CHECK(SUCCEEDED(texture->GetSurfaceLevel(0, &surface)));
	DX11Texture_Mark_Dirty(surface);
	surface->Release();

	view = DX11Texture_Mirror(d3d11.Get_Device(), d3d11.Get_Context(), texture);
	CHECK(view != NULL);

	unsigned char pixels[TEXTURE_SIZE * TEXTURE_SIZE * 4];
	CHECK(read_back(d3d11, view, pixels, TEXTURE_SIZE * 4));
	for (unsigned i = 0; i < TEXTURE_SIZE * TEXTURE_SIZE * 4; ++i) {
		CHECK_EQ(pixels[i], (unsigned char)0x20);
	}

	texture->Release();
}

// X8R8G8B8 has no alpha channel and the byte where DXGI reads one holds whatever the loader left.
// Left alone, a texture whose unused byte is zero is a texture that draws nothing at all.
TEST(dx11texture_an_alphaless_format_comes_out_opaque)
{
	Direct3D9Fixture d3d9;
	if (!d3d9.Create()) {
		printf("skip: no Direct3D 9 device on this machine\n");
		return;
	}

	DX11DeviceClass d3d11;
	CHECK(d3d11.Create_Offscreen());

	IDirect3DTexture9 * texture =
		filled_texture(d3d9.Get(), D3DFMT_X8R8G8B8, TRANSPARENT_UNUSED_BYTE);
	CHECK(texture != NULL);

	ID3D11ShaderResourceView * view =
		DX11Texture_Mirror(d3d11.Get_Device(), d3d11.Get_Context(), texture);
	CHECK(view != NULL);

	unsigned char pixels[TEXTURE_SIZE * TEXTURE_SIZE * 4];
	CHECK(read_back(d3d11, view, pixels, TEXTURE_SIZE * 4));

	for (unsigned row = 0; row < TEXTURE_SIZE; ++row) {
		for (unsigned column = 0; column < TEXTURE_SIZE; ++column) {
			const unsigned char * pixel = pixels + row * TEXTURE_SIZE * 4 + column * 4;
			CHECK_EQ(pixel[0], (unsigned char)column);
			CHECK_EQ(pixel[3], 0xff);
		}
	}

	texture->Release();
}

// The shroud's way in: a sixteen bit system memory surface copied over a default pool texture every
// frame, most rows the same as the frame before.  Only the rows that changed are sent again, so a
// row wrongly taken for unchanged keeps the previous frame's value in the copy.
static unsigned short shroud_pixel(unsigned row, unsigned column, unsigned frame)
{
	return (unsigned short)(0xf000 | ((row + frame) & 0xf) << 8 | (column & 0xf) << 4 | (frame & 0xf));
}

TEST(dx11texture_a_repeated_sixteen_bit_copy_carries_only_what_changed)
{
	Direct3D9Fixture d3d9;
	if (!d3d9.Create()) {
		printf("skip: no Direct3D 9 device on this machine\n");
		return;
	}

	DX11DeviceClass d3d11;
	CHECK(d3d11.Create_Offscreen());

	IDirect3DTexture9 * texture = NULL;
	IDirect3DSurface9 * source = NULL;
	if (FAILED(d3d9.Get()->CreateTexture(TEXTURE_SIZE, TEXTURE_SIZE, ONE_LEVEL, 0, D3DFMT_A4R4G4B4,
			D3DPOOL_DEFAULT, &texture, NULL))
		|| FAILED(d3d9.Get()->CreateOffscreenPlainSurface(TEXTURE_SIZE, TEXTURE_SIZE,
			D3DFMT_A4R4G4B4, D3DPOOL_SYSTEMMEM, &source, NULL))) {
		printf("skip: no A4R4G4B4 default pool texture on this machine\n");
		if (texture != NULL) {
			texture->Release();
		}
		return;
	}
	IDirect3DSurface9 * destination = NULL;
	CHECK(SUCCEEDED(texture->GetSurfaceLevel(0, &destination)));

	// Frame 0 writes every row, frame 1 changes rows 2 and 5 only, frame 2 changes nothing.
	const unsigned frame_of_row[3][TEXTURE_SIZE] = {
		{ 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 1, 0, 0, 1, 0, 0 },
		{ 0, 0, 1, 0, 0, 1, 0, 0 } };
	const RECT whole = { 0, 0, (LONG)TEXTURE_SIZE, (LONG)TEXTURE_SIZE };
	const POINT origin = { 0, 0 };
	for (unsigned frame = 0; frame < 3; ++frame) {
		D3DLOCKED_RECT locked;
		CHECK(SUCCEEDED(source->LockRect(&locked, NULL, 0)));
		for (unsigned row = 0; row < TEXTURE_SIZE; ++row) {
			unsigned short * out = (unsigned short *)((unsigned char *)locked.pBits + row * locked.Pitch);
			for (unsigned column = 0; column < TEXTURE_SIZE; ++column) {
				out[column] = shroud_pixel(row, column, frame_of_row[frame][row]);
			}
		}
		source->UnlockRect();
		CHECK(DX11Texture_Update(d3d11.Get_Device(), d3d11.Get_Context(), destination, source,
			&whole, &origin));

		ID3D11ShaderResourceView * view =
			DX11Texture_Mirror(d3d11.Get_Device(), d3d11.Get_Context(), texture);
		CHECK(view != NULL);
		unsigned char pixels[TEXTURE_SIZE * TEXTURE_SIZE * 4];
		CHECK(read_back(d3d11, view, pixels, TEXTURE_SIZE * 4));
		for (unsigned row = 0; row < TEXTURE_SIZE; ++row) {
			for (unsigned column = 0; column < TEXTURE_SIZE; ++column) {
				const unsigned short expected = shroud_pixel(row, column, frame_of_row[frame][row]);
				const unsigned char * pixel = pixels + row * TEXTURE_SIZE * 4 + column * 4;
				CHECK_EQ(pixel[0], (unsigned char)((expected & 0xf) * 17));
				CHECK_EQ(pixel[1], (unsigned char)(((expected >> 4) & 0xf) * 17));
				CHECK_EQ(pixel[2], (unsigned char)(((expected >> 8) & 0xf) * 17));
				CHECK_EQ(pixel[3], 0xff);
			}
		}
	}

	destination->Release();
	source->Release();
	texture->Release();
}

// The sixty-four pixels of an eight by eight texture, between them holding every value of every
// channel of the format.
static unsigned short every_channel_value(D3DFORMAT format, unsigned index)
{
	switch (format) {
	case D3DFMT_A1R5G5B5:
		return (unsigned short)((index >> 5) << 15 | ((index * 3) & 0x1f) << 10
			| ((index + 7) & 0x1f) << 5 | (index & 0x1f));
	case D3DFMT_R5G6B5:
		return (unsigned short)(((index * 3) & 0x1f) << 11 | index << 5 | ((index + 7) & 0x1f));
	default:
		return (unsigned short)(((index * 5) & 0xf) << 12 | ((index * 3) & 0xf) << 8
			| ((index + 7) & 0xf) << 4 | (index & 0xf));
	}
}

// The widening as it was written before it became lookup tables: a divide per channel.
static void widen_by_divide(D3DFORMAT format, unsigned pixel, unsigned char out[4])
{
	switch (format) {
	case D3DFMT_A1R5G5B5:
		out[0] = (unsigned char)((pixel & 0x1f) * 255 / 31);
		out[1] = (unsigned char)(((pixel >> 5) & 0x1f) * 255 / 31);
		out[2] = (unsigned char)(((pixel >> 10) & 0x1f) * 255 / 31);
		out[3] = (unsigned char)(((pixel >> 15) & 0x01) * 255);
		break;
	case D3DFMT_R5G6B5:
		out[0] = (unsigned char)((pixel & 0x1f) * 255 / 31);
		out[1] = (unsigned char)(((pixel >> 5) & 0x3f) * 255 / 63);
		out[2] = (unsigned char)(((pixel >> 11) & 0x1f) * 255 / 31);
		out[3] = 0xff;
		break;
	default:
		out[0] = (unsigned char)((pixel & 0x0f) * 255 / 15);
		out[1] = (unsigned char)(((pixel >> 4) & 0x0f) * 255 / 15);
		out[2] = (unsigned char)(((pixel >> 8) & 0x0f) * 255 / 15);
		out[3] = (unsigned char)(((pixel >> 12) & 0x0f) * 255 / 15);
		break;
	}
}

TEST(dx11texture_sixteen_bit_formats_widen_as_the_divide_did)
{
	Direct3D9Fixture d3d9;
	if (!d3d9.Create()) {
		printf("skip: no Direct3D 9 device on this machine\n");
		return;
	}

	DX11DeviceClass d3d11;
	CHECK(d3d11.Create_Offscreen());

	const D3DFORMAT formats[] = { D3DFMT_A1R5G5B5, D3DFMT_R5G6B5, D3DFMT_A4R4G4B4 };
	for (unsigned f = 0; f < sizeof(formats) / sizeof(formats[0]); ++f) {
		IDirect3DTexture9 * texture = NULL;
		if (FAILED(d3d9.Get()->CreateTexture(TEXTURE_SIZE, TEXTURE_SIZE, ONE_LEVEL, 0, formats[f],
				D3DPOOL_MANAGED, &texture, NULL))) {
			printf("skip: no managed texture in format %u on this machine\n", (unsigned)formats[f]);
			continue;
		}

		D3DLOCKED_RECT locked;
		CHECK(SUCCEEDED(texture->LockRect(0, &locked, NULL, 0)));
		for (unsigned row = 0; row < TEXTURE_SIZE; ++row) {
			unsigned short * out = (unsigned short *)((unsigned char *)locked.pBits + row * locked.Pitch);
			for (unsigned column = 0; column < TEXTURE_SIZE; ++column) {
				out[column] = every_channel_value(formats[f], row * TEXTURE_SIZE + column);
			}
		}
		texture->UnlockRect(0);

		ID3D11ShaderResourceView * view =
			DX11Texture_Mirror(d3d11.Get_Device(), d3d11.Get_Context(), texture);
		CHECK(view != NULL);
		unsigned char pixels[TEXTURE_SIZE * TEXTURE_SIZE * 4];
		CHECK(read_back(d3d11, view, pixels, TEXTURE_SIZE * 4));
		for (unsigned index = 0; index < TEXTURE_SIZE * TEXTURE_SIZE; ++index) {
			unsigned char expected[4];
			widen_by_divide(formats[f], every_channel_value(formats[f], index), expected);
			CHECK_MEM(pixels + index * 4, expected, 4);
		}

		texture->Release();
	}
}

// Report 3866: an Intel UHD 730 locked the 1024x512 X8R8G8B8 movie texture at a pitch of 16.  The
// copy has to refuse that lock and touch nothing, and still read a padded pitch row by row.  The
// source is exactly sixteen bytes a row of rows, so a read past it lands in the guard bytes.
TEST(dx11texture_a_lock_shorter_than_its_row_is_refused_untouched)
{
	const unsigned WIDTH = 1024, HEIGHT = 4, BOGUS_PITCH = 16;
	std::vector<unsigned char> source(BOGUS_PITCH * HEIGHT, 0x11);
	std::vector<unsigned char> destination(WIDTH * 4 * HEIGHT, 0xcd);
	const std::vector<unsigned char> untouched = destination;

	CHECK(!DX11Texture_Copy_Locked_Rows(&destination[0], WIDTH * 4, &source[0], BOGUS_PITCH,
		WIDTH, HEIGHT, D3DFMT_X8R8G8B8));
	CHECK(!DX11Texture_Copy_Locked_Rows(&destination[0], WIDTH * 4, &source[0], BOGUS_PITCH,
		WIDTH, HEIGHT, D3DFMT_R5G6B5));
	CHECK(!DX11Texture_Copy_Locked_Rows(&destination[0], WIDTH * 4, &source[0], 0,
		WIDTH, HEIGHT, D3DFMT_A8R8G8B8));
	CHECK(!DX11Texture_Copy_Locked_Rows(&destination[0], WIDTH * 4, &source[0], -4096,
		WIDTH, HEIGHT, D3DFMT_A8R8G8B8));
	// A destination too narrow for the row is refused the same way.
	CHECK(!DX11Texture_Copy_Locked_Rows(&destination[0], BOGUS_PITCH, &source[0], WIDTH * 4,
		WIDTH, HEIGHT, D3DFMT_X8R8G8B8));
	CHECK(destination == untouched);
}

TEST(dx11texture_a_padded_lock_copies_row_by_row_and_opaque)
{
	const unsigned WIDTH = 3, HEIGHT = 2, PADDED_PITCH = WIDTH * 4 + 4;
	unsigned char source[PADDED_PITCH * HEIGHT];
	for (unsigned index = 0; index < sizeof(source); ++index) {
		source[index] = (unsigned char)index;
	}
	unsigned char destination[WIDTH * 4 * HEIGHT];
	memset(destination, 0, sizeof(destination));

	CHECK(DX11Texture_Copy_Locked_Rows(destination, WIDTH * 4, source, PADDED_PITCH, WIDTH, HEIGHT,
		D3DFMT_X8R8G8B8));
	for (unsigned row = 0; row < HEIGHT; ++row) {
		for (unsigned column = 0; column < WIDTH; ++column) {
			const unsigned char * in = source + row * PADDED_PITCH + column * 4;
			const unsigned char expected[4] = { in[0], in[1], in[2], 0xff };
			CHECK_MEM(destination + (row * WIDTH + column) * 4, expected, 4);
		}
	}
}
