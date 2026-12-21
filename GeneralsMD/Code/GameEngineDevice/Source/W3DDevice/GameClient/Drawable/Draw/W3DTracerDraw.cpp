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
// Modified 2026 by Olcay Seygan for Zero Hour Reforged; see the git history.
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: W3DTracerDraw.cpp ////////////////////////////////////////////////////////////////////////
// Author: Colin Day, December 2001
// Desc:   Tracer drawing
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include <stdlib.h>
#include <algorithm>
#include <vector>

#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/Module/W3DTracerDraw.h"
#include "WW3D2/line3d.h"
#include "WW3D2/segline.h"
#include "WW3D2/surfaceclass.h"
#include "WW3D2/texture.h"
#include "W3DDevice/GameClient/W3DScene.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

// GLOWING TRACERS ////////////////////////////////////////////////////////////////////////////////
// With the Glow option on, EA's tracer is drawn as it always was and a halo goes round it, the way
// C&C 3 draws its tracers: a strip turned to face the camera, a soft falloff across it and a fade
// along it, brightest at the head. The halo is added to what is behind it, in the tracer's INI
// colour run toward orange, and opted into the Direct3D 11 glow gain. Inside EA's box it adds
// nothing, since the box is opaque and nearer the eye than the strip through its axis.
// EA's streak is the floor. The try before this (2026-11-06) replaced the box with a blended core
// and a faint halo, both shaped by the texture: across, the falloff averages 0.43 of its peak, along,
// a fade to the power 1.5 averages 0.4, so the two together carried 0.17 of what the constants said,
// and a core two to four pixels wide sampled the shoulders of its profile, not its peak. Shot on a
// desert map the tracer was gone, the ground lifted by about 16 for two logic frames. Glow at Off,
// or Classic Graphics, draws EA's box alone. Draw side only: nothing here is read by GameLogic or
// parsed from INI.
static const Real TRACER_HALO_WIDTH_SCALE	= 6.0f;		// over the INI width, 0.7 on Reforged's guns
static const Real TRACER_HALO_INTENSITY		= 0.5f;		// the halo's peak, at the head
static const Real TRACER_HALO_TAIL				= 0.3f;		// share of that left at the tail, the fade linear between
static const Vector3 TRACER_HALO_TINT( 1.0f, 0.6f, 0.25f );	// times the INI colour, most of which are white or cream
static const Real TRACER_HEAD_CAP				= 0.06f;	// share of the length that rounds off the head
static const Int TRACER_TEXTURE_SIZE			= 64;

// SMOKE TRAILS ///////////////////////////////////////////////////////////////////////////////////
// Under the Reforged look a round is a small warm light with a faint smoke strand behind it (owner,
// 2026-12-20: "a very faint light at the tip, a very faint smoke-shaped trail behind, very subtle").
// EA's box shrinks to its head, tinted from the INI colour toward gold so a white tracer is no white
// core, and its halo shrinks with it. The trail is a long thin alpha blended strand, grey, from the
// muzzle all the way to the head (owner, 2026-12-21: the round goes and leaves a long thin smoke trail
// behind it, "fiiiuuuvv"; the first take's 48 unit wisp read as nothing); when the round lands the
// head goes and the strand hangs in the air for a second, widening, rising and drifting sideways as it
// fades. Its place is worked from the logic frame and the tick fraction, not stepped per draw.
// Classic keeps EA's streak.
static const Real TRACER_CORE_SHARE				= 0.25f;	// share of the INI length the head keeps: 8 of 32
static const Vector3 TRACER_CORE_TINT( 1.0f, 0.86f, 0.6f );	// times the INI colour: white becomes pale gold
// The first try (2026-12-20) drew a light grey (0.58) at 0.22 over three times the INI width and was
// nowhere on Twilight Flame's sand, the same brightness as the ground. A mid grey at 0.55 showed on open
// sand and went in smoke and fire; the owner asked for it white and plainer (2026-12-21), which sits
// above the sand's brightness instead of on it. At 0.75 he liked it and asked for it a little fainter,
// and at 0.6 fainter again.
static const Real TRACER_SMOKE_WIDTH_SCALE	= 2.0f;		// over the INI width: 1.4 on Reforged's guns
static const Real TRACER_SMOKE_SPREAD			= 1.5f;		// extra width by the end of the linger
static const Real TRACER_SMOKE_OPACITY		= 0.42f;		// the strand's peak alpha, the texture's lumps and edges under it
static const Vector3 TRACER_SMOKE_COLOR( 0.93f, 0.93f, 0.91f );	// white
static const Real TRACER_SMOKE_LINGER			= 1.0f;		// seconds the strand outlives the round
static const Real TRACER_SMOKE_RISE				= 3.0f;		// units it rises over the linger
static const Real TRACER_SMOKE_WOBBLE			= 1.0f;		// sideways drift at the muzzle end, units
static const Int TRACER_SMOKE_POINTS			= 16;			// spread evenly from the muzzle to the head

static TextureClass *s_smokeTexture = NULL;	// as s_tracerTexture, 16 KB for the process

// Every tracer with a smoke trail, flown once a picture by flyAll: doDrawModule reaches only drawables
// in view and only on a picture after a logic frame, so a round whose muzzle scrolled off screen froze.
// A burst keeps a few dozen alive, so the removal's linear search costs nothing.
static std::vector<W3DTracerDraw *> s_flying;

// ponytail: made by the first glowing tracer and kept for the process (64x64, 16 KB), since bursts
// come and go several times a second; a release at display shutdown if a leak report ever names it
static TextureClass *s_tracerTexture = NULL;

// one at the middle (0), zero at the edge (1)
static Real tracerFalloff( Real distance )
{
	const Real edge = expf( -4.0f );
	return MAX( ( expf( -4.0f * distance * distance ) - edge ) / ( 1.0f - edge ), 0.0f );
}

// across runs -1..1 over the strip's width, along 0 at the tail to 1 at the head
static Real tracerTexel( Real across, Real along )
{
	Real cap = ( along - ( 1.0f - TRACER_HEAD_CAP ) ) / TRACER_HEAD_CAP;	// 0 where the head's cap starts, 1 at its tip
	Real fade = TRACER_HALO_TAIL + ( 1.0f - TRACER_HALO_TAIL ) * along;
	return tracerFalloff( across ) * fade * tracerFalloff( MAX( cap, 0.0f ) );
}

static TextureClass *makeTracerTexture( void )
{
	TextureClass *texture = MSGNEW("TextureClass") TextureClass( TRACER_TEXTURE_SIZE, TRACER_TEXTURE_SIZE, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1 );
	SurfaceClass *surf = texture->Get_Surface_Level();
	Int pitch;
	UnsignedByte *pData = (UnsignedByte*)surf->Lock( &pitch );
	for( Int y = 0; y < TRACER_TEXTURE_SIZE; y++ )
	{
		Real along = ( y + 0.5f ) / TRACER_TEXTURE_SIZE;
		UnsignedInt *row = (UnsignedInt*)( pData + y * pitch );
		for( Int x = 0; x < TRACER_TEXTURE_SIZE; x++ )
		{
			Real across = ( x + 0.5f ) / TRACER_TEXTURE_SIZE * 2.0f - 1.0f;
			UnsignedInt c = (UnsignedInt)( tracerTexel( across, along ) * 255.0f + 0.5f );
			row[ x ] = ( c << 24 ) | ( c << 16 ) | ( c << 8 ) | c;
		}
	}
	surf->Unlock();
	REF_PTR_RELEASE( surf );
	texture->Get_Filter().Set_U_Addr_Mode( TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
	texture->Get_Filter().Set_V_Addr_Mode( TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
	return texture;
}

// white, the density in alpha: a soft falloff across, and along (0 the muzzle, 1 the head) a short rise
// from nothing, a few slow lumps, and an ease under the head so the smoke does not sit on the light
static TextureClass *makeSmokeTexture( void )
{
	TextureClass *texture = MSGNEW("TextureClass") TextureClass( TRACER_TEXTURE_SIZE, TRACER_TEXTURE_SIZE, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1 );
	SurfaceClass *surf = texture->Get_Surface_Level();
	Int pitch;
	UnsignedByte *pData = (UnsignedByte*)surf->Lock( &pitch );
	for( Int y = 0; y < TRACER_TEXTURE_SIZE; y++ )
	{
		Real along = ( y + 0.5f ) / TRACER_TEXTURE_SIZE;
		Real rise = WWMath::Clamp( along / 0.08f, 0.0f, 1.0f );
		Real head = WWMath::Clamp( ( 1.0f - along ) / 0.06f, 0.0f, 1.0f );
		Real lumps = 0.8f + 0.12f * sinf( along * 23.0f ) + 0.08f * sinf( along * 41.0f + 1.3f );
		Real lengthwise = rise * rise * ( 3.0f - 2.0f * rise ) * ( 0.5f + 0.5f * head ) * lumps;
		UnsignedInt *row = (UnsignedInt*)( pData + y * pitch );
		for( Int x = 0; x < TRACER_TEXTURE_SIZE; x++ )
		{
			Real across = ( x + 0.5f ) / TRACER_TEXTURE_SIZE * 2.0f - 1.0f;
			Real a = WWMath::Clamp( lengthwise * MAX( ( expf( -3.0f * across * across ) - expf( -3.0f ) ) / ( 1.0f - expf( -3.0f ) ), 0.0f ), 0.0f, 1.0f );
			row[ x ] = ( (UnsignedInt)( a * 255.0f + 0.5f ) << 24 ) | 0x00FFFFFF;
		}
	}
	surf->Unlock();
	REF_PTR_RELEASE( surf );
	texture->Get_Filter().Set_U_Addr_Mode( TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
	texture->Get_Filter().Set_V_Addr_Mode( TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
	return texture;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DTracerDraw::W3DTracerDraw( Thing *thing, const ModuleData* moduleData ) : DrawModule( thing, moduleData )
{

	// set opacity
	m_opacity = 1.0f;
	m_length = 20.0f;
	m_width = 0.5f;
	m_color.red = 0.9f;
	m_color.green = 0.8f;
	m_color.blue = 0.7f;
	m_speedInDistPerFrame = 1.0f;
	m_theTracer = NULL;
	m_glow = NULL;
	m_smoke = NULL;
	m_reach = 0.0f;
	m_bornFrame = 0;
	m_flightFrames = 0.0f;
	m_wobblePhase = 0.0f;

}  // end W3DTracerDraw

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTracerDraw::setTracerParms(Real speed, Real length, Real width, const RGBColor& color, Real initialOpacity)
{ 
	m_speedInDistPerFrame = speed; 
	m_length = length;
	m_width = width;
	m_color = color;
	m_opacity = initialOpacity;
	if( m_theTracer )
	{
		shapeTracer();
		// these calls nuke the internal transform, so re-set it here
		placeTracer( *getDrawable()->getTransformMatrix() );
	}
}

//-------------------------------------------------------------------------------------------------
// The FX list's expiry is the flight rounded up to whole frames, up to a tick past the target, so the
// round stops at this distance instead. Nothing saves it: a tracer loaded from a save never comes here.
// It is called inside tick N and the first picture that can show the round reads N + 1, so the round
// is born there; stamped N, every round first showed a tick out and a rifle shot only as smoke. A shot
// shorter than the streak shortens the streak, so a point-blank round is still the Reforged one.
//-------------------------------------------------------------------------------------------------
void W3DTracerDraw::setTracerReach( Real distance )
{
	m_reach = distance;
	m_length = MIN( m_length, distance );
	m_bornFrame = TheGameLogic->getFrame() + 1;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DTracerDraw::~W3DTracerDraw( void )
{
	// remove tracer from the scene and delete
	if( m_theTracer )
	{
		W3DDisplay::m_3DScene->Remove_Render_Object( m_theTracer );
		REF_PTR_RELEASE( m_theTracer );
	}
	if( m_glow )
	{
		W3DDisplay::m_3DScene->Remove_Render_Object( m_glow );
		REF_PTR_RELEASE( m_glow );
	}
	if( m_smoke )
	{
		W3DDisplay::m_3DScene->Remove_Render_Object( m_smoke );
		REF_PTR_RELEASE( m_smoke );
		std::vector<W3DTracerDraw *>::iterator it = std::find( s_flying.begin(), s_flying.end(), this );
		*it = s_flying.back();
		s_flying.pop_back();
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTracerDraw::flyAll( void )
{
	for( size_t i = 0; i < s_flying.size(); ++i )
		s_flying[ i ]->flyReforged();
}

//-------------------------------------------------------------------------------------------------
void W3DTracerDraw::reactToTransformChange( const Matrix3D *oldMtx,
																							 const Coord3D *oldPos,
																							 Real oldAngle )
{
	placeTracer( *getDrawable()->getTransformMatrix() );
}

//-------------------------------------------------------------------------------------------------
// The Glow option is read once a tracer, since one lives a few frames.
//-------------------------------------------------------------------------------------------------
void W3DTracerDraw::createTracer( const Matrix3D &mtx )
{
	Vector3 start( 0.0f, 0.0f, 0.0f );
	Vector3 stop( m_length, 0.0f, 0.0f );

	// create tracer render object for us to manipulate
	// poolify
	m_theTracer = NEW Line3DClass( start,
																 stop,
																 m_width,  // width
																 m_color.red,  // red
																 m_color.green,  // green
																 m_color.blue,  // blue
																 m_opacity );  // transparency
	W3DDisplay::m_3DScene->Add_Render_Object( m_theTracer );

	if( !TheGlobalData->m_classicGraphics && TheGlobalData->m_bloomIntensity > 0 )
	{
		if( !s_tracerTexture )
			s_tracerTexture = makeTracerTexture();
		ShaderClass halo = ShaderClass::_PresetAdditiveShader;
		halo.Set_Glow( ShaderClass::GLOW_ENABLE );
		m_glow = NEW SegmentedLineClass;
		m_glow->Set_Shader( halo );
		m_glow->Set_Texture( s_tracerTexture );
		m_glow->Set_Texture_Mapping_Mode( SegLineRendererClass::TILED_TEXTURE_MAP );
		m_glow->Set_Texture_Tile_Factor( 1.0f );	// v 0 at the first point, the tail, and 1 at the head
		W3DDisplay::m_3DScene->Add_Render_Object( m_glow );
		shapeTracer();
	}

	// the smoke trail needs the reach the FX list gave at fire time, a forward speed and an expiry
	const UnsignedInt expires = getDrawable()->getExpirationDate();
	if( !TheGlobalData->m_classicGraphics && m_reach > 0.0f && m_speedInDistPerFrame > 0.0f && expires >= m_bornFrame )
	{
		if( !s_smokeTexture )
			s_smokeTexture = makeSmokeTexture();
		m_smoke = NEW SegmentedLineClass;
		m_smoke->Set_Shader( ShaderClass::_PresetAlphaShader );
		m_smoke->Set_Texture( s_smokeTexture );
		m_smoke->Set_Texture_Mapping_Mode( SegLineRendererClass::TILED_TEXTURE_MAP );
		m_smoke->Set_Texture_Tile_Factor( 1.0f / ( TRACER_SMOKE_POINTS - 1 ) );	// v 0 at the old end, 1 at the front
		m_smoke->Set_Color( TRACER_SMOKE_COLOR );
		// the point count is fixed here and only the places move: Set_Points empties and regrows the list
		Vector3 points[ TRACER_SMOKE_POINTS ];
		for( Int i = 0; i < TRACER_SMOKE_POINTS; i++ )
			points[ i ].Set( (Real)i, 0.0f, 0.0f );
		m_smoke->Set_Points( TRACER_SMOKE_POINTS, points );
		W3DDisplay::m_3DScene->Add_Render_Object( m_smoke );
		s_flying.push_back( this );
		m_flightFrames = MAX( ( m_reach - m_length ) / m_speedInDistPerFrame, 1.0f );	// a point-blank head still shows a tick
		m_wobblePhase = (Real)( getDrawable()->getID() % 97 ) * 0.37f;
		// the strand outlives the round; the FX list's expiry is the flight rounded up, so never short of it
		getDrawable()->setExpirationDate( expires + (UnsignedInt)( TRACER_SMOKE_LINGER * LOGICFRAMES_PER_SECOND + 0.5f ) + 1 );
		m_theTracer->Re_Color( m_color.red * TRACER_CORE_TINT.X, m_color.green * TRACER_CORE_TINT.Y, m_color.blue * TRACER_CORE_TINT.Z );
	}

	// set the transform for the tracer to that of the drawable
	placeTracer( mtx );
}

//-------------------------------------------------------------------------------------------------
// Everything in the drawable's own frame, +x from the muzzle toward the target.
//-------------------------------------------------------------------------------------------------
void W3DTracerDraw::flyReforged( void )
{
	const Real age = MAX( (Real)TheGameLogic->getFrame() - (Real)m_bornFrame + WWMath::Clamp( GameEngine_logicTickFraction(), 0.0f, 1.0f ), 0.0f );
	const Real head = MIN( m_length + m_speedInDistPerFrame * age, m_reach );
	const Real core = m_length * TRACER_CORE_SHARE;

	// the head: EA's box and its halo, cut to the front of the streak, gone when the round lands
	const Bool flying = age < m_flightFrames;
	m_theTracer->Set_Hidden( !flying );
	if( m_glow )
		m_glow->Set_Hidden( !flying );
	if( flying )
	{
		m_theTracer->Reset( Vector3( head - core, 0.0f, 0.0f ), Vector3( head, 0.0f, 0.0f ), m_width );
		if( m_glow )
		{
			m_glow->Set_Point_Location( 0, Vector3( head - core, 0.0f, 0.0f ) );
			m_glow->Set_Point_Location( 1, Vector3( head, 0.0f, 0.0f ) );
		}
	}

	// the strand: from the muzzle to the head's middle
	const Real linger = WWMath::Clamp( ( age - m_flightFrames ) / ( TRACER_SMOKE_LINGER * LOGICFRAMES_PER_SECOND ), 0.0f, 1.0f );
	const Real front = head - core * 0.5f;
	if( linger >= 1.0f || front < 1.0f )
	{
		m_smoke->Set_Hidden( TRUE );
		return;
	}
	m_smoke->Set_Hidden( FALSE );
	for( Int i = 0; i < TRACER_SMOKE_POINTS; i++ )
	{
		const Real x = front * i / ( TRACER_SMOKE_POINTS - 1 );
		// older smoke, nearer the muzzle or later in the linger, has drifted further; the waves are long
		// enough (125 and 210 units) for the points to follow them on a 300 unit shot
		const Real drift = TRACER_SMOKE_WOBBLE * MIN( ( front - x ) / front + linger * 1.5f, 2.0f );
		m_smoke->Set_Point_Location( i, Vector3( x, drift * sinf( x * 0.05f + m_wobblePhase ), drift * 0.5f * sinf( x * 0.03f + m_wobblePhase * 1.7f ) + TRACER_SMOKE_RISE * linger ) );
	}
	m_smoke->Set_Width( m_width * TRACER_SMOKE_WIDTH_SCALE * ( 1.0f + TRACER_SMOKE_SPREAD * linger ) );
	const Real fade = 1.0f - linger;
	m_smoke->Set_Opacity( TRACER_SMOKE_OPACITY * fade * fade );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTracerDraw::shapeTracer( void )
{
	Vector3 start( 0.0f, 0.0f, 0.0f );
	Vector3 stop( m_length, 0.0f, 0.0f );
	m_theTracer->Reset( start, stop, m_width );
	m_theTracer->Re_Color( m_color.red, m_color.green, m_color.blue );
	if( m_glow )
	{
		Vector3 points[ 2 ] = { start, stop };	// the tail, then the head
		m_glow->Set_Points( 2, points );
		m_glow->Set_Width( m_width * TRACER_HALO_WIDTH_SCALE );
	}
	lightTracer();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTracerDraw::lightTracer( void )
{
	m_theTracer->Set_Opacity( m_opacity );
	if( m_glow )
	{
		// an additive draw has no alpha, so the halo fades by its colour
		const Real halo = TRACER_HALO_INTENSITY * MAX( m_opacity, 0.0f );
		m_glow->Set_Color( Vector3( m_color.red * TRACER_HALO_TINT.X * halo, m_color.green * TRACER_HALO_TINT.Y * halo, m_color.blue * TRACER_HALO_TINT.Z * halo ) );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTracerDraw::placeTracer( const Matrix3D &mtx )
{
	if( m_theTracer )
		m_theTracer->Set_Transform( mtx );
	if( m_glow )
		m_glow->Set_Transform( mtx );
	if( m_smoke )
		m_smoke->Set_Transform( mtx );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTracerDraw::doDrawModule(const Matrix3D* transformMtx)
{

	// create tracer
	if( m_theTracer == NULL )
		createTracer( *transformMtx );

	if( m_smoke )
	{
		flyReforged();
		return;
	}

	UnsignedInt expDate = getDrawable()->getExpirationDate();
	if (expDate != 0)
	{
		Real decay = m_opacity / (expDate - TheGameLogic->getFrame());
		m_opacity -= decay;
		lightTracer();
	}

	// set the position for the tracer
	if (m_speedInDistPerFrame != 0.0f)
	{
		Matrix3D pos = m_theTracer->Get_Transform();
		pos.Translate( Vector3( m_speedInDistPerFrame, 0.0f, 0.0 ) );
		placeTracer( pos );
	}

}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void W3DTracerDraw::crc( Xfer *xfer )
{

	// extend base class
	DrawModule::crc( xfer );

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void W3DTracerDraw::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	DrawModule::xfer( xfer );

	// no data to save here, nobody will ever notice

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void W3DTracerDraw::loadPostProcess( void )
{

	// extend base class
	DrawModule::loadPostProcess();

}  // end loadPostProcess
