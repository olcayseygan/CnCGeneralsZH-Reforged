/*
**	Copyright 2026 İlyas Akın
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

// Render2DClass's textures.  A picture drawn from a texture asked for by name samples it clamped:
// magnified, an edge pixel used to filter across the page's opposite edge, which put the white beside
// the title screen on its 1024x1024 page into the screen's first row and column at 2560x1600.  A
// texture handed over is somebody else's and keeps its own modes.  No device is made: the modes are
// the texture's, and what the device does with CLAMP is posix_gpu_draw_selfcheck's business.

#include "test_harness.h"

#include "assetmgr.h"
#include "render2d.h"
#include "texture.h"

#include <new>

/* W3DMPO_GLUE routes the asset manager's pooled objects to the game's memory pools, which this test
	 does not link; plain storage stands in, as in test_fontchars.cpp. */
void *createW3DMemPool( const char *, int ) { return (void *)1; }
void *allocateFromW3DMemPool( void *, int size ) { return ::operator new( (size_t)size ); }
void freeFromW3DMemPool( void *, void *p ) { ::operator delete( p ); }

TEST(render2d_clamps_a_texture_it_loads_by_name)
{
	WW3DAssetManager manager;
	Render2DClass renderer;

	renderer.Set_Texture( "render2dclamp.tga" );
	TextureClass *named = renderer.Peek_Texture();
	CHECK( named != NULL );
	if( named != NULL )
	{
		CHECK_EQ( (int)named->Get_Filter().Get_U_Addr_Mode(), (int)TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
		CHECK_EQ( (int)named->Get_Filter().Get_V_Addr_Mode(), (int)TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
	}
	renderer.Set_Texture( (TextureClass *)NULL );
}

TEST(render2d_leaves_a_handed_texture_its_modes)
{
	WW3DAssetManager manager;
	Render2DClass renderer;

	TextureClass *handed = manager.Get_Texture( "render2drepeat.tga", MIP_LEVELS_1 );
	CHECK( handed != NULL );
	if( handed == NULL )
		return;
	CHECK_EQ( (int)handed->Get_Filter().Get_U_Addr_Mode(), (int)TextureFilterClass::TEXTURE_ADDRESS_REPEAT );
	renderer.Set_Texture( handed );
	CHECK_EQ( (int)handed->Get_Filter().Get_U_Addr_Mode(), (int)TextureFilterClass::TEXTURE_ADDRESS_REPEAT );
	CHECK_EQ( (int)handed->Get_Filter().Get_V_Addr_Mode(), (int)TextureFilterClass::TEXTURE_ADDRESS_REPEAT );
	renderer.Set_Texture( (TextureClass *)NULL );
	handed->Release_Ref();
}
