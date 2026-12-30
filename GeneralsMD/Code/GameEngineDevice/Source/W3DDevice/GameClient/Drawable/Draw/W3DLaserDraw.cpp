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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: W3DLaserDraw.cpp /////////////////////////////////////////////////////////////////////////
// Author: Colin Day, May 2001
// Desc:   W3DLaserDraw 
// Updated: Kris Morness July 2002 -- made it data driven and added new features to make it flexible.
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include <stdlib.h>

#include "Common/GlobalData.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Color.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/TankSkin.h"
#include "GameClient/RayEffect.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/LaserUpdate.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "W3DDevice/GameClient/Module/W3DLaserDraw.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DView.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/camera.h"
#include "WW3D2/segline.h"
#include "WWMath/vector3.h"
#include "WW3D2/assetmgr.h"
#include "WW3D2/ww3d.h"


#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

// BEAM GLOW //////////////////////////////////////////////////////////////////////////////////////
// Weapon lasers get three more additive lines per segment over EA's beams, whose texture leaves a
// line three percent of each layer's width: a faint halo in the beam's own hue, a tight glow in
// the same hue, and a thin core run nearly to white. A small flare sits at each end, a glow and a
// hot heart: a point at the muzzle and a burn point where the beam lands. All of it draws through
// one texture made here, a falloff across the width that reaches zero at the edge, so nothing has
// a visible border. A new beam streaks out from the muzzle in a few hundredths of a second with
// the impact flares riding its head as a small bright edge, and burns in where it lands; a beam
// that carries on from one just drawn between the same two (the Avenger's, fired again before the
// last one is gone) starts whole. The damage is the logic's and landed already: the travel is
// picture only. The beam dies away over the last third of its life, and every layer flickers a
// little. The owner judged the first look, a wide red band, a whitened body with knots and white
// balls at both ends, as glaring (2026-10-19): the widths and lights below are the realistic one,
// a hot thin line in a narrow glow, kept under the Direct3D 11 bloom rather than feeding it. All
// of it follows the Glow option (glowStrength), and Off draws EA's beam alone. Draw side only:
// nothing here is read by GameLogic or parsed from INI.
static const Real GLOW_HALO_WIDTH_SCALE	= 1.4f;		// halo width over the beam's widest layer
static const Real GLOW_HALO_MIN_WIDTH		= 10.0f;
static const Real GLOW_HALO_INTENSITY		= 0.12f;
static const Real GLOW_HALO_SPREAD			= 0.3f;		// halo width gained per unit of strength past Medium
static const Real GLOW_BODY_WIDTH_SCALE	= 0.45f;
static const Real GLOW_BODY_MIN_WIDTH		= 5.0f;
static const Real GLOW_BODY_INTENSITY		= 0.55f;
static const Real GLOW_BODY_WHITEN			= 0.15f;
static const Real GLOW_CORE_WIDTH_SCALE	= 0.12f;
static const Real GLOW_CORE_MIN_WIDTH		= 1.5f;
static const Real GLOW_CORE_WHITEN			= 0.7f;		// how far the core's hue is run toward white
static const Int GLOW_LAYERS						= 3;			// [0] halo, [1] body, [2] core
static const Int GLOW_TEXTURE_SIZE			= 64;
static const Int GLOW_LINE_POINTS				= 4;			// cap tip, start, end, cap tip

// [0] muzzle glow, [1] muzzle heart, [2] impact glow, [3] impact heart: width over the beam's widest
// layer, the least width, and how far toward white
static const Int FLARE_COUNT						= 4;
static const Real FLARE_WIDTH_SCALE[ FLARE_COUNT ]	= { 0.5f, 0.2f, 0.9f, 0.35f };
static const Real FLARE_MIN_WIDTH[ FLARE_COUNT ]		= { 6.0f, 2.5f, 10.0f, 4.0f };
static const Real FLARE_WHITEN[ FLARE_COUNT ]				= { 0.3f, 0.85f, 0.3f, 0.85f };
static const Real FLARE_FLICKER									= 0.2f;		// share of a flare's light and width that flickers
static const Real BEAM_FLICKER									= 0.06f;	// the same for the three beam lines' light
static const UnsignedInt FLICKER_STEP_MS				= 40;			// one new flicker value this often, blended between

static const UnsignedInt FADE_IN_FRAMES					= 2;			// a beam that carries on, without travel
static const Real FADE_OUT_SHARE								= 0.34f;	// of the beam's lifetime

// The travel, on the picture's clock (WW3D sync time) so a slow-motion recording slows it too. Live
// at 60 pictures a second it is a picture or two, a short streak and then the whole beam; a
// -recordfps picture between two logic frames places it again (smoothMotionApply), where the
// drawables are otherwise drawn on the first picture only, so footage moves on every picture.
static const Real TRAVEL_SPEED									= 8000.0f;	// world units a second
static const Real TRAVEL_MIN_MS									= 12.0f;
static const Real TRAVEL_MAX_MS									= 30.0f;
static const Real HEAD_WIDTH_SCALE							= 0.6f;			// the impact flares while they ride the head
static const Real HEAD_GLOW_WHITEN							= 0.6f;
static const Real ARRIVAL_KICK									= 0.3f;			// the impact flares' extra width as the head lands
static const Real ARRIVAL_KICK_MS								= 60.0f;		// and how long that takes to settle
static const UnsignedInt CONTINUE_MS						= 150;			// a beam between the same two this recent: no travel
// An orbital beam, the Particle Cannon's 3500 units out of the sky and the uplink's beam up to it,
// travels where it can be seen: the sky far above any camera in a flash, the last stretch over the
// ground slowly enough to watch, and for the uplink's beam the same the other way up. The logic's
// damage, its blast and its burn start the moment the beam is made, so the head lands 0.38 s after,
// the most the blast going off first could hide (0.67 s showed the blast plainly before the beam).
// While it comes down and as it lands, its flares are drawn this much of their full width at least,
// since the beam itself is still a thread.
static const Real ORBITAL_LENGTH								= 1500.0f;	// world units: no unit's laser is half as long
static const Real ORBITAL_NEAR_GROUND						= 300.0f;		// world units of the slow stretch: what a camera over the hit sees of the sky
static const Real ORBITAL_NEAR_MS								= 300.0f;	// the hit's own blast goes off as the beam is made, so it lands soon after
static const Real ORBITAL_SKY_MS								= 80.0f;		// the rest of the beam
static const Real ORBITAL_LEAST_REACH						= 10.0f;		// world units out of the muzzle on the first picture
static const char *const ORBITAL_SHOCKWAVE			= "ReforgedParticleCannonShockwave";	// a ring across the ground as it lands
static const Real ORBITAL_LEAST_SCALE						= 0.6f;
static const Real ORBITAL_ARRIVAL_KICK					= 1.2f;
static const Real ORBITAL_ARRIVAL_KICK_MS				= 400.0f;
// Once it has landed, an orbital beam pours bolts of lightning along its sides for as long as it
// burns: down out of the sky into the hit, or up out of the uplink. Anything inside the beam is lost
// in its white middle and its halo (wide soft knots read as the glow breathing, 2026-12-21), so these
// are thin, hot and stand off the middle, each at its own angle round the beam, picked again every
// pass; straight streaks were too tidy for the owner, so each bolt is a zigzag that jumps to a new
// one every FLOW_JAG_MS. They run over the stretch nearest the ground, where a camera sees it, fading
// in where they enter it and into the impact flare or the sky where they leave, and thin out with
// the beam. On the picture's clock, so they pour on across the uplink's rebuild and a -video
// recording gets the same bolts every run.
static const Int FLOW_COUNT											= 12;
static const Real FLOW_WINDOW										= 480.0f;		// world units of beam they run over
static const Real FLOW_SPEED										= 900.0f;		// world units a second, give or take FLOW_SPEED_SPREAD
static const Real FLOW_SPEED_SPREAD							= 0.3f;
static const Real FLOW_LENGTH										= 110.0f;		// a bolt's middle, between its round caps
static const Int FLOW_KINKS											= 6;				// straight runs in a bolt's middle
static const Int FLOW_POINTS										= 3 * FLOW_KINKS + 1;	// each cap as many points as the middle: glowTexel's thirds
static const Real FLOW_JAG											= 0.45f;			// how far a kink stands off the bolt's line, over the beam's widest layer
static const UnsignedInt FLOW_JAG_MS						= 45;
static const Real FLOW_WIDTH_SCALE							= 0.15f;		// over the beam's widest layer
static const Real FLOW_MIN_WIDTH								= 3.0f;
static const Real FLOW_NEAREST									= 0.35f;		// off the middle, over the beam's widest layer: hugging it,
static const Real FLOW_FURTHEST									= 0.65f;		// where a whole width out they looked unrelated to it (owner)
static const Real FLOW_WHITEN										= 0.6f;
static const Real FLOW_ENTER_SHARE							= 0.35f;		// of the stretch, fading in at the sky's end
static const Real FLOW_LEAVE_SHARE							= 0.1f;			// and out into the hit
static const Real FLOW_RAMP_MS									= 250.0f;		// after the head lands

// An effect skin's Strands: lines wound round the beam or standing beside it, or with Dashes short
// runs of light that move along it.
static const Real STRAND_TAPER									= 10.0f;		// world units from an end in which they come together
static const Real STRAND_WHITEN									= 0.3f;
static const Int STRAND_POINTS_A_TURN						= 14;
static const Int STRAND_MAX_POINTS							= 512;			// the orbital beam is 3500 long
static const Real STRAND_TURNS_LENGTH						= 100.0f;		// the world units TankSkinBeam::turns counts in

// The beams drawn lately, by who fired at whom, so a beam fired again before the last one is gone
// carries on rather than travelling out once more.
struct BeamSeen
{
	DrawableID parent;
	DrawableID target;
	UnsignedInt ms;
};
static const Int BEAMS_SEEN = 64;
static BeamSeen s_beamsSeen[ BEAMS_SEEN ];

// A shot at the ground has no target to tell one beam from the next, so it always travels.
static Bool continuesBeam( DrawableID parent, DrawableID target, UnsignedInt now )
{
	if( parent == INVALID_DRAWABLE_ID || target == INVALID_DRAWABLE_ID )
		return FALSE;
	for( Int i = 0; i < BEAMS_SEEN; i++ )
	{
		const BeamSeen &seen = s_beamsSeen[ i ];
		if( seen.parent == parent && seen.target == target && now - seen.ms <= CONTINUE_MS )
			return TRUE;
	}
	return FALSE;
}

// ponytail: a linear walk over 64 slots each draw of each glowing beam; a map by parent if a fight
// ever holds hundreds of beams at once
static void markBeamSeen( DrawableID parent, DrawableID target, UnsignedInt now )
{
	if( parent == INVALID_DRAWABLE_ID || target == INVALID_DRAWABLE_ID )
		return;
	Int slot = 0;
	for( Int i = 0; i < BEAMS_SEEN; i++ )
	{
		BeamSeen &seen = s_beamsSeen[ i ];
		if( seen.parent == parent && seen.target == target )
		{
			slot = i;
			break;
		}
		if( now - seen.ms > now - s_beamsSeen[ slot ].ms )
			slot = i;	// the stalest so far
	}
	s_beamsSeen[ slot ].parent = parent;
	s_beamsSeen[ slot ].target = target;
	s_beamsSeen[ slot ].ms = now;
}

// The uplink's rising beam has no parent, and the cannon builds it again as it stops firing, so it
// is known by the ground it stands on: one built again where a rising beam stood this recently
// starts whole instead of climbing out of the dish a second time. Only across the ground, since
// the beam stands on the dish until the raised antenna's bones take it a little higher.
struct OrbitalSeen
{
	Coord3D foot;
	UnsignedInt ms;
};
static const Int ORBITALS_SEEN = 8;
static OrbitalSeen s_orbitalsSeen[ ORBITALS_SEEN ];
static const Real ORBITAL_SAME_FOOT = 60.0f;	// world units across the ground

static Bool continuesOrbital( const Coord3D &foot, UnsignedInt now )
{
	for( Int i = 0; i < ORBITALS_SEEN; i++ )
	{
		const OrbitalSeen &seen = s_orbitalsSeen[ i ];
		const Real dx = seen.foot.x - foot.x;
		const Real dy = seen.foot.y - foot.y;
		if( now - seen.ms <= CONTINUE_MS && dx * dx + dy * dy <= ORBITAL_SAME_FOOT * ORBITAL_SAME_FOOT )
			return TRUE;
	}
	return FALSE;
}

static void markOrbitalSeen( const Coord3D &foot, UnsignedInt now )
{
	Int slot = 0;
	for( Int i = 0; i < ORBITALS_SEEN; i++ )
	{
		OrbitalSeen &seen = s_orbitalsSeen[ i ];
		const Real dx = seen.foot.x - foot.x;
		const Real dy = seen.foot.y - foot.y;
		if( dx * dx + dy * dy <= ORBITAL_SAME_FOOT * ORBITAL_SAME_FOOT )
		{
			slot = i;
			break;
		}
		if( now - seen.ms > now - s_orbitalsSeen[ slot ].ms )
			slot = i;	// the stalest so far
	}
	s_orbitalsSeen[ slot ].foot = foot;
	s_orbitalsSeen[ slot ].ms = now;
}

// ponytail: chosen by template name so no INI field and no checksum change; a "Glow" field in
// W3DLaserDraw is the upgrade if a beam ever needs it on its own. Every weapon laser in ZH ends in
// LaserBeam, and the Particle Cannon's beam between the uplink, orbit and its target is
// OrbitalLaser; the data streams, the waypoint line and the cannon's connectors are neither. The
// Avenger's target designator is a marker, not a weapon, and keeps EA's thin blue line.
static Bool beamGlows( const Thing *thing )
{
	if( !thing || !thing->getTemplate() )
		return FALSE;
	const AsciiString &name = thing->getTemplate()->getName();
	return ( name.endsWith( "LaserBeam" ) && name != "AvengerTargetingLaserBeam" ) || name.endsWith( "OrbitalLaser" );
}

// The falloff from one at the middle (0) to zero at the edge (1), across the width and over a cap.
static Real glowFalloff( Real distance )
{
	const Real edge = expf( -4.0f );
	return MAX( ( expf( -4.0f * distance * distance ) - edge ) / ( 1.0f - edge ), 0.0f );
}

// u runs across the beam. v runs along a glow line of four points (glowLinePoints): the first third
// is the cap behind the start, fading in, the middle third the beam at full, the last third the cap
// past the end, fading out. A cap as long as half the width with the width's own falloff rounds the
// end, where a line stopping at its last point left a straight cut through the halo. A flare is the
// same line with no middle, a round glow.
static Real glowTexel( Real across, Real along )
{
	const Real third = 1.0f / 3.0f;
	Real cap = MAX( third - along, along - 2.0f * third ) * 3.0f;	// 0 at a beam end, 1 at a cap's tip
	return glowFalloff( across ) * glowFalloff( MAX( cap, 0.0f ) );
}

// The texture belongs to the asset manager, under a name no file has, which lets it go with the
// unused textures between maps and with the rest at shutdown. Made and freed with the beams, as it
// was, a lone turret's beam was gone before its next shot and every shot built a Direct3D 9 texture
// and its Direct3D 11 copy again: 134 of them in a minute of two Laser Defense turrets firing.
static const char *GLOW_TEXTURE_NAME = "zhr_laserglow";

// u is -1..1 across the beam, v 0..1 along it; each line takes its own reference
static TextureClass *peekGlowTexture()
{
	HashTemplateClass<StringClass,TextureClass*> &textures = WW3DAssetManager::Get_Instance()->Texture_Hash();
	TextureClass *texture = textures.Get( GLOW_TEXTURE_NAME );
	if( texture )
		return texture;

	// the one reference it is made with is the asset manager's
	texture = MSGNEW("TextureClass") TextureClass( GLOW_TEXTURE_SIZE, GLOW_TEXTURE_SIZE, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1 );
	SurfaceClass *surf = texture->Get_Surface_Level();
	Int pitch;
	UnsignedByte *pData = (UnsignedByte*)surf->Lock( &pitch );
	for( Int y = 0; y < GLOW_TEXTURE_SIZE; y++ )
	{
		Real along = ( y + 0.5f ) / GLOW_TEXTURE_SIZE;
		UnsignedInt *row = (UnsignedInt*)( pData + y * pitch );
		for( Int x = 0; x < GLOW_TEXTURE_SIZE; x++ )
		{
			Real across = ( x + 0.5f ) / GLOW_TEXTURE_SIZE * 2.0f - 1.0f;
			UnsignedInt c = (UnsignedInt)( glowTexel( across, along ) * 255.0f + 0.5f );
			row[ x ] = ( c << 24 ) | ( c << 16 ) | ( c << 8 ) | c;
		}
	}
	surf->Unlock();
	REF_PTR_RELEASE( surf );
	texture->Get_Filter().Set_U_Addr_Mode( TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
	texture->Get_Filter().Set_V_Addr_Mode( TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
	texture->Set_Texture_Name( GLOW_TEXTURE_NAME );
	textures.Insert( texture->Get_Texture_Name(), texture );
	return texture;
}

// -heathaze: the beams gatherHeat reports, added when their glow is built and taken out with it
// ponytail: a linear erase per beam destroyed; fine for the tens of beams a fight holds
static std::vector<W3DLaserDraw *> s_glowingBeams;

// A flicker of one on average, varying by up to depth: a value per FLICKER_STEP_MS for each seed,
// blended into the next, so it shimmers rather than strobes. On the picture's clock, so a -video
// recording gets the same flicker every run.
static Real flicker( UnsignedInt seed, Real depth )
{
	UnsignedInt now = WW3D::Get_Sync_Time();
	UnsignedInt step = now / FLICKER_STEP_MS;
	Real blend = (Real)( now % FLICKER_STEP_MS ) / FLICKER_STEP_MS;
	Real value[ 2 ];
	for( Int i = 0; i < 2; i++ )
	{
		UnsignedInt h = ( seed * 2654435761u ) ^ ( ( step + i ) * 2246822519u );
		h ^= h >> 15;
		h *= 2654435761u;
		h ^= h >> 13;
		value[ i ] = ( h & 0xFFFF ) / 65535.0f;
	}
	Real noise = value[ 0 ] + ( value[ 1 ] - value[ 0 ] ) * blend;
	return 1.0f + depth * ( noise - 0.5f ) * 2.0f;
}

// The beam's hue at full brightness: whichever of the two INI colours is more saturated, so a
// white-cored red laser glows red and a grey-edged orange one glows orange.
static Vector3 glowHue( Color inner, Color outer )
{
	Real c[ 2 ][ 4 ];
	GameGetColorComponentsReal( inner, &c[0][0], &c[0][1], &c[0][2], &c[0][3] );
	GameGetColorComponentsReal( outer, &c[1][0], &c[1][1], &c[1][2], &c[1][3] );
	Int best = 0;
	Real bestSat = -1.0f;
	for( Int i = 0; i < 2; i++ )
	{
		Real hi = MAX( c[i][0], MAX( c[i][1], c[i][2] ) );
		Real lo = MIN( c[i][0], MIN( c[i][1], c[i][2] ) );
		Real sat = ( hi > 0.0f ) ? ( hi - lo ) / hi : -1.0f;
		if( sat > bestSat )
		{
			bestSat = sat;
			best = i;
		}
	}
	Real hi = MAX( c[best][0], MAX( c[best][1], c[best][2] ) );
	if( hi <= 0.0f )
		return Vector3( 1.0f, 1.0f, 1.0f );
	return Vector3( c[best][0] / hi, c[best][1] / hi, c[best][2] / hi );
}

// What the Glow option makes of the two glow lines: nothing at Off, which leaves EA's beams alone,
// and the look they were tuned at for Medium, twice it at Ultra.  A line's colour goes to the device
// as eight bits a channel and wraps past one, so the brightness stops at Medium's; past it the halo
// widens instead, and the Direct3D 11 gain takes the lines over white (GLOW_ENABLE below).
static Real glowStrength()
{
	return TheGlobalData->m_classicGraphics ? 0.0f : TheGlobalData->m_bloomIntensity / 50.0f;
}

// The plain additive preset, opted into the Glow option's gain: EA's beam layers and the glow
// lines alike are light.
static ShaderClass glowingAdditiveShader()
{
	ShaderClass shader = ShaderClass::_PresetAdditiveShader;
	shader.Set_Glow( ShaderClass::GLOW_ENABLE );
	return shader;
}

// A Tile = Yes beam with a TilingScalar of zero or less (every EA laser: -3) asks for a negative tile
// factor, which the line clamps to zero, so the whole beam samples one row of its texture and the
// ScrollRate only picks which row. At -2500 a 33 ms frame moves it 82.5 rows' worth, half a texture,
// and EXLaser4's rows alternate between the lit band and the dark border: at a steady 30 pictures a
// second, retail's clock included, the beam was there on every other frame. Such a beam holds the
// texture's middle row instead; a beam that does tile still scrolls.
static const Real BEAM_TEXTURE_ROW = 0.5f;
static const double MILLISECONDS_PER_SECOND = 1000.0;

static Bool holdsOneTextureRow( const W3DLaserDrawModuleData *data )
{
	return data->m_tile && data->m_tilingScalar <= 0.0f && !data->m_textureName.isEmpty();
}

// a colour as the skin the cannon's owner wears has it (TankSkin.h), itself without one
static Vector3 worn( Int skin, const Vector3 &color )
{
	const RGBColor own = { color.X, color.Y, color.Z };
	const RGBColor tinted = TankSkin_tinted( skin, own );
	return Vector3( tinted.red, tinted.green, tinted.blue );
}

// EA's colour for beam layer i of numBeams, inner to outer
static Vector3 beamLayerColor( const W3DLaserDrawModuleData *data, Int i )
{
	Real innerRed, innerGreen, innerBlue, innerAlpha, outerRed, outerGreen, outerBlue, outerAlpha;
	GameGetColorComponentsReal( data->m_innerColor, &innerRed, &innerGreen, &innerBlue, &innerAlpha );
	GameGetColorComponentsReal( data->m_outerColor, &outerRed, &outerGreen, &outerBlue, &outerAlpha );
	if( data->m_numBeams == 1 )
		return Vector3( innerRed * innerAlpha, innerGreen * innerAlpha, innerBlue * innerAlpha );

	//Calculate the scale between min and max values
	//0 means use min value, 1 means use max value
	//0.2 means min value + 20% of the diff between min and max
	Real scale = i / ( data->m_numBeams - 1.0f );
	return Vector3( innerRed		+ scale * ( outerRed - innerRed ) * innerAlpha,
									innerGreen	+ scale * ( outerGreen - innerGreen ) * innerAlpha,
									innerBlue		+ scale * ( outerBlue - innerBlue ) * innerAlpha );
}

// How long the beam lives, from its template's LifetimeUpdate: template data, not the object's.
static UnsignedInt beamLifetimeFrames( const Thing *thing )
{
	const ModuleInfo &info = thing->getTemplate()->getBehaviorModuleInfo();
	for( Int i = 0; i < info.getCount(); i++ )
	{
		if( info.getNthName( i ) == "LifetimeUpdate" )
			return ( (const LifetimeUpdateModuleData *)info.getNthData( i ) )->m_maxFrames;
	}
	return 0;
}

// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DLaserDrawModuleData::W3DLaserDrawModuleData()
{
	m_innerBeamWidth = 0.0f;         //The total width of beam
	m_outerBeamWidth = 1.0f;         //The total width of beam
  m_numBeams = 1;                 //Number of overlapping cylinders that make the beam. 1 beam will just use inner data.
  m_maxIntensityFrames.setRaw( 0 );				//Laser stays at max intensity for specified time in ms.
  m_fadeFrames.setRaw( 0 );               //Laser will fade and delete.
	m_scrollRate = 0.0f;
	m_tile = false;
	m_segments = 1;
	m_arcHeight = 0.0f;
	m_segmentOverlapRatio = 0.0f;
	m_tilingScalar = 1.0f;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DLaserDrawModuleData::~W3DLaserDrawModuleData()
{
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DLaserDrawModuleData::buildFieldParse(MultiIniFieldParse& p) 
{
  ModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] = 
	{
		{ "NumBeams",							INI::parseUnsignedInt,					NULL, offsetof( W3DLaserDrawModuleData, m_numBeams ) },
		{ "InnerBeamWidth",				INI::parseReal,									NULL, offsetof( W3DLaserDrawModuleData, m_innerBeamWidth ) },
		{ "OuterBeamWidth",				INI::parseReal,									NULL, offsetof( W3DLaserDrawModuleData, m_outerBeamWidth ) },
		{ "InnerColor",						INI::parseColorInt,							NULL, offsetof( W3DLaserDrawModuleData, m_innerColor ) },
		{ "OuterColor",						INI::parseColorInt,							NULL, offsetof( W3DLaserDrawModuleData, m_outerColor ) },
		{ "MaxIntensityLifetime",	SPEED_FIELD( W3DLaserDrawModuleData, m_maxIntensityFrames ) },
		{ "FadeLifetime",					SPEED_FIELD( W3DLaserDrawModuleData, m_fadeFrames ) },
		{ "Texture",							INI::parseAsciiString,					NULL, offsetof( W3DLaserDrawModuleData, m_textureName ) },
		{ "ScrollRate",						INI::parseReal,									NULL, offsetof( W3DLaserDrawModuleData, m_scrollRate ) },
		{ "Tile",									INI::parseBool,									NULL, offsetof( W3DLaserDrawModuleData, m_tile ) },
		{ "Segments",							INI::parseUnsignedInt,					NULL, offsetof( W3DLaserDrawModuleData, m_segments ) },
    { "ArcHeight",						INI::parseReal,									NULL, offsetof( W3DLaserDrawModuleData, m_arcHeight ) },
		{ "SegmentOverlapRatio",	INI::parseReal,									NULL, offsetof( W3DLaserDrawModuleData, m_segmentOverlapRatio ) },
		{ "TilingScalar",					INI::parseReal,									NULL, offsetof( W3DLaserDrawModuleData, m_tilingScalar ) },
		{ 0, 0, 0, 0 }
	};
  p.add(dataFieldParse);
}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DLaserDraw::W3DLaserDraw( Thing *thing, const ModuleData* moduleData ) : 
	DrawModule( thing, moduleData ),
	m_line3D(NULL),
	m_glow3D(NULL),
	m_beamStart(0.0f, 0.0f, 0.0f),
	m_beamEnd(0.0f, 0.0f, 0.0f),
	m_glowWidth(0.0f),
	m_bodyWidth(0.0f),
	m_light(0.0f),
	m_birthFrame(0),
	m_lifetimeFrames(0),
	m_birthMs(0),
	m_started(FALSE),
	m_travels(FALSE),
	m_travelDrawn(FALSE),
	m_orbital(FALSE),
	m_shockwaveSent(FALSE),
	m_sinceArrivalMs(0.0f),
	m_hue(1.0f, 1.0f, 1.0f),
	m_texture(NULL),
	m_textureAspectRatio(1.0f),
	m_selfDirty(TRUE)
{
	for( Int f = 0; f < FLOW_COUNT; f++ )
		m_flow3D[ f ] = NULL;
}

//-------------------------------------------------------------------------------------------------
void W3DLaserDraw::buildRenderObjects( Bool madeInTick )
{
	Vector3 dummyPos1( 0.0f, 0.0f, 0.0f );
	Vector3 dummyPos2( 1.0f, 1.0f, 1.0f );
	Int i;

	const W3DLaserDrawModuleData *data = getW3DLaserDrawModuleData();

	m_texture = WW3DAssetManager::Get_Instance()->Get_Texture( data->m_textureName.str() );
	if (m_texture)
	{
		if (!m_texture->Is_Initialized())
			m_texture->Init();	//make sure texture is actually loaded before accessing surface.

		SurfaceClass::SurfaceDescription surfaceDesc; 
		m_texture->Get_Level_Description(surfaceDesc);
		m_textureAspectRatio = (Real)surfaceDesc.Width/(Real)surfaceDesc.Height;
	}

	//Make sure our beams range between 1 and the maximum cap.
#ifdef I_WANT_TO_BE_FIRED
// srj sez: this data is const for a reason. casting away the constness because we don't like the values
// isn't an acceptable solution. if you need to constrain the values, do so at parsing time, when
// it's still legal to modify these values. (In point of fact, there's not even really any reason to limit
// the numBeams or segments anymore.)
	data->m_numBeams =		 __min( __max( 1, data->m_numBeams ), MAX_LASER_LINES );
	data->m_segments =		 __min( __max( 1, data->m_segments ), MAX_SEGMENTS );
	data->m_tilingScalar = __max( 0.01f, data->m_tilingScalar );
#endif

	//Allocate an array of lines equal to the number of beams * segments
	m_line3D = NEW SegmentedLineClass *[ data->m_numBeams * data->m_segments ];

	for( int segment = 0; segment < data->m_segments; segment++ )
	{
		//We don't care about segment positioning yet until we actually set the position
		
		// create all the lines we need at the right transparency level
		for( i = data->m_numBeams - 1; i >= 0; i-- )
		{
			int index = segment * data->m_numBeams + i;

			Real width = data->m_innerBeamWidth;
			if( data->m_numBeams > 1 )
				width += i / ( data->m_numBeams - 1.0f ) * ( data->m_outerBeamWidth - data->m_innerBeamWidth );

			m_line3D[ index ] = NEW SegmentedLineClass;

			SegmentedLineClass *line = m_line3D[ index ];
			if( line )
			{
				line->Set_Texture( m_texture );
				line->Set_Shader( glowingAdditiveShader() );	//pick the alpha blending mode you want - see shader.h for others.
				line->Set_Width( width );
				line->Set_Color( beamLayerColor( data, i ) );
				line->Set_UV_Offset_Rate( Vector2(0.0f, data->m_scrollRate) );	//amount to scroll texture on each draw
				if( m_texture )
				{
					line->Set_Texture_Mapping_Mode(SegLineRendererClass::TILED_TEXTURE_MAP);	//this tiles the texture across the line
				}
				if( holdsOneTextureRow( data ) )
				{
					line->Set_UV_Offset_Rate( Vector2( 0.0f, 0.0f ) );
					line->Set_Current_UV_Offset( Vector2( 0.0f, BEAM_TEXTURE_ROW ) );
				}

				// add to scene
				W3DDisplay::m_3DScene->Add_Render_Object( line );	//add it to our scene so it gets rendered with other objects.

				// hide the render object until the first time we come to draw it and
				// set the correct position
				line->Set_Visible( 0 );
			}


		}  // end for i

	} //end segment loop

	// Off (and Classic) is EA's beam alone, so a beam fired then makes none of the glow's lines
	if( beamGlows( getDrawable() ) && glowStrength() > 0.0f && !(TheGlobalData && TheGlobalData->m_noRenderDevice) )
	{
		TextureClass *glowTexture = peekGlowTexture();

		const Int glowCount = (Int)data->m_segments * GLOW_LAYERS;
		m_glow3D = NEW SegmentedLineClass *[ glowCount ];
		for( Int g = 0; g < glowCount + FLARE_COUNT; g++ )
		{
			SegmentedLineClass *line = NEW SegmentedLineClass;
			if( g < glowCount )
				m_glow3D[ g ] = line;
			else
				m_flare3D[ g - glowCount ] = line;
			line->Set_Shader( glowingAdditiveShader() );
			// u across the width, v a third further at each of the four points (glowTexel)
			line->Set_Texture( glowTexture );
			line->Set_Texture_Mapping_Mode( SegLineRendererClass::TILED_TEXTURE_MAP );
			line->Set_Texture_Tile_Factor( 1.0f / ( GLOW_LINE_POINTS - 1 ) );
			W3DDisplay::m_3DScene->Add_Render_Object( line );
			line->Set_Visible( 0 );
		}
		s_glowingBeams.push_back( this );
		m_lifetimeFrames = beamLifetimeFrames( getDrawable() );
		// the beam's birth, so one the camera only reaches mid-life still fades out on time
		m_birthFrame = TheGameLogic->getFrame();
	}

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DLaserDraw::~W3DLaserDraw( void )
{
	const W3DLaserDrawModuleData *data = getW3DLaserDrawModuleData();

	// a beam logic made and destroyed in one tick never built its lines
	for( int i = 0; m_line3D && i < data->m_numBeams * data->m_segments; i++ )
	{

		// remove line from scene
		W3DDisplay::m_3DScene->Remove_Render_Object( m_line3D[ i ] );

		// delete line
		REF_PTR_RELEASE( m_line3D[ i ] );

	}  // end for i

	delete [] m_line3D;

	if( m_glow3D )
	{
		for( Int g = 0; g < (Int)data->m_segments * GLOW_LAYERS; g++ )
		{
			W3DDisplay::m_3DScene->Remove_Render_Object( m_glow3D[ g ] );
			REF_PTR_RELEASE( m_glow3D[ g ] );
		}
		delete [] m_glow3D;
		for( Int f = 0; f < FLARE_COUNT; f++ )
		{
			W3DDisplay::m_3DScene->Remove_Render_Object( m_flare3D[ f ] );
			REF_PTR_RELEASE( m_flare3D[ f ] );
		}
		for( Int f = 0; f < FLOW_COUNT && m_flow3D[ f ]; f++ )
		{
			W3DDisplay::m_3DScene->Remove_Render_Object( m_flow3D[ f ] );
			REF_PTR_RELEASE( m_flow3D[ f ] );
		}
		m_strand3D.insert( m_strand3D.end(), m_dark3D.begin(), m_dark3D.end() );
		for( SegmentedLineClass *added : m_strand3D )
		{
			W3DDisplay::m_3DScene->Remove_Render_Object( added );
			added->Release_Ref();
		}
		for( size_t b = 0; b < s_glowingBeams.size(); b++ )
		{
			if( s_glowingBeams[ b ] == this )
			{
				s_glowingBeams[ b ] = s_glowingBeams.back();
				s_glowingBeams.pop_back();
				break;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real W3DLaserDraw::getLaserTemplateWidth() const
{
	Real width = 0.0f;
	getW3DLaserDrawModuleData()->getLaserTemplateWidth( width );
	return width;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DLaserDraw::doDrawModule(const Matrix3D* transformMtx)
{
	//UnsignedInt currentFrame = TheGameClient->getFrame();
	const W3DLaserDrawModuleData *data = getW3DLaserDrawModuleData();

	//Get the updatemodule that drives it...
	Drawable *draw = getDrawable();
	static NameKeyType key_LaserUpdate = NAMEKEY( "LaserUpdate" );
	LaserUpdate *update = (LaserUpdate*)draw->findClientUpdateModule( key_LaserUpdate );
	if( !update )
	{
		DEBUG_ASSERTCRASH( 0, ("W3DLaserDraw::doDrawModule() expects its owner drawable %s to have a ClientUpdate = LaserUpdate module.", draw->getTemplate()->getName().str() ));
		return;
	}

	// the travel: how far out the head is (1 once it has arrived, or for a beam that starts whole)
	// and how long ago it arrived, negative while it is still on its way
	Real reach = 1.0f;
	Real sinceArrivalMs = ORBITAL_ARRIVAL_KICK_MS;	// settled, for either kick
	if( m_glow3D && data->m_segments == 1 )
	{
		const UnsignedInt now = WW3D::Get_Sync_Time();
		Coord3D full = *update->getEndPos();
		full.sub( update->getStartPos() );
		m_orbital = full.length() >= ORBITAL_LENGTH;
		const Bool rising = m_orbital && full.z > 0.0f && update->getParentID() == INVALID_DRAWABLE_ID;
		if( !m_started )
		{
			m_started = TRUE;
			m_birthMs = now;
			// Off in the Glow option is EA's beam, which never travelled. Nor does one first drawn
			// after its first frame: the camera only now reached it, and it is long out.
			m_travels = glowStrength() > 0.0f && TheGameLogic->getFrame() - m_birthFrame <= 1
				&& !continuesBeam( update->getParentID(), update->getFiredAtID(), now )
				&& !( rising && continuesOrbital( *update->getStartPos(), now ) );
		}
		markBeamSeen( update->getParentID(), update->getFiredAtID(), now );
		if( rising )
			markOrbitalSeen( *update->getStartPos(), now );
		const Real sinceBirthMs = (Real)( now - m_birthMs );
		if( m_travels && m_orbital )
		{
			sinceArrivalMs = sinceBirthMs - ( ORBITAL_SKY_MS + ORBITAL_NEAR_MS );
			const Real length = full.length();
			const Real sky = length - ORBITAL_NEAR_GROUND;
			Real out;
			if( full.z < 0.0f )
				out = ( sinceBirthMs < ORBITAL_SKY_MS ) ? sky * sinceBirthMs / ORBITAL_SKY_MS
					: sky + ORBITAL_NEAR_GROUND * ( sinceBirthMs - ORBITAL_SKY_MS ) / ORBITAL_NEAR_MS;
			else
				out = ( sinceBirthMs < ORBITAL_NEAR_MS ) ? ORBITAL_NEAR_GROUND * sinceBirthMs / ORBITAL_NEAR_MS
					: ORBITAL_NEAR_GROUND + sky * ( sinceBirthMs - ORBITAL_NEAR_MS ) / ORBITAL_SKY_MS;
			reach = MIN( MAX( out, ORBITAL_LEAST_REACH ) / length, 1.0f );
		}
		else if( m_travels )
		{
			const Real travelMs = MIN( MAX( full.length() / TRAVEL_SPEED * 1000.0f, TRAVEL_MIN_MS ), TRAVEL_MAX_MS );
			sinceArrivalMs = sinceBirthMs - travelMs;
			// a head a hair out of the muzzle on the first picture, so it has a direction to draw along
			reach = MIN( MAX( sinceBirthMs / travelMs, 0.05f ), 1.0f );
		}
	}
	const Bool travelling = reach < 1.0f;

	//If the update has moved the laser, it requires a reset of the laser. So does a head on its way
	//out, and the picture after it arrives.
	if (update->isDirty() || m_selfDirty || travelling || m_travelDrawn)
	{
		m_travelDrawn = travelling;
		update->setDirty(false);
		m_selfDirty = false;

		Vector3 laserPoints[ 2 ];
		const TankSkinBeam *skinBeam = TankSkin_beam( update->getSkin() );
		const Real widthScale = update->getWidthScale() * ( skinBeam ? skinBeam->width : 1.0f );
		const Real light = skinBeam ? MIN( skinBeam->light, 1.0f ) : 1.0f;

		for( int segment = 0; segment < data->m_segments; segment++ )
		{
			// a laser drawn before LaserUpdate has placed it has both ends at the origin, and the arc
			// below divides by half its length: NaN points into the segmented line
			const Coord3D *start = update->getStartPos();
			const Coord3D *end = update->getEndPos();
			const Bool hasLength = start->x != end->x || start->y != end->y || start->z != end->z;
			if( data->m_arcHeight > 0.0f && data->m_segments > 1 && hasLength )
			{
				//CALCULATE A CURVED LINE BASED ON TOTAL LENGTH AND DESIRED HEIGHT INCREASE
				//To do this we will use a portion of the cos wave ranging between -0.25PI
				//and +0.25PI. 0PI is 1.0 and 0.25PI is 0.70 -- resulting in a somewhat
				//gentle curve depending on the line height and length. We also have to make
				//the line *level* for this phase of the calculations.

				//Get the desired direct line
				Coord3D lineStart, lineEnd, lineVector;
				lineStart.set( update->getStartPos() );
				lineEnd.set( update->getEndPos() );
				//This is critical -- in the case we have sloped lines (at the end, we'll fix it)
//				lineEnd.z = lineStart.z;

				//Get the length of the line
				lineVector.set( &lineEnd );
				lineVector.sub( &lineStart );
				Real lineLength = lineVector.length();

				//Get the middle point (we'll use this to determine how far we are from
				//that to calculate our height -- middle point is the highest).
				Coord3D lineMiddle;
				lineMiddle.set( &lineStart );
				lineMiddle.add( &lineEnd );
				lineMiddle.scale( 0.5 );

				//The half length is used to scale with the distance from middle to 
				//get our cos( 0 to 0.25 PI) cos value
				Real halfLength = lineLength * 0.5f;

				//Now calculate which segment we will use.
				Real startSegmentRatio = segment / ((Real)data->m_segments);
				Real endSegmentRatio = (segment + 1.0f) / ((Real)data->m_segments);

				//Offset the segment ever-so-slightly to minimize overlap -- only apply
				//to segments that are not the start/end point
				if( segment > 0 ) 
				{
					startSegmentRatio -= data->m_segmentOverlapRatio;
				}
				if( segment < data->m_segments - 1 )
				{
					endSegmentRatio += data->m_segmentOverlapRatio;
				}

				//Calculate our start segment position on the *ground*.
				Coord3D segmentStart, segmentEnd, vector;
				vector.set( &lineVector );
				vector.scale( startSegmentRatio );
				segmentStart.set( &lineStart );
				segmentStart.add( &vector );

				//Calculate our end segment position on the *ground*.
				vector.set( &lineVector );
				vector.scale( endSegmentRatio );
				segmentEnd.set( &lineStart );
				segmentEnd.add( &vector );

				//--------------------------------------------------------------------------------
				//Now at this point, we have our segment line in the level positions that we want.
				//Calculate the raised height for the start/end segment positions using cosine.
				//--------------------------------------------------------------------------------

				//Calculate the distance from midpoint for the start positions.
				vector.set( &lineMiddle );
				vector.sub( &segmentStart );
				Real dist = vector.length();
				Real scaledRadians = dist / halfLength * PI * 0.5f; 
				Real height = cos( scaledRadians );
				height *= data->m_arcHeight;
				segmentStart.z += height;

				//Now do the same thing for the end position.
				vector.set( &lineMiddle );
				vector.sub( &segmentEnd );
				dist = vector.length();
				scaledRadians = dist / halfLength * PI * 0.5f; 
				height = cos( scaledRadians );
				height *= data->m_arcHeight;
				segmentEnd.z += height;
				
				//This makes the laser skim the ground rather than penetrate it!
				laserPoints[ 0 ].Set( segmentStart.x, segmentStart.y, 
					MAX( segmentStart.z, 2.0f + TheTerrainLogic->getGroundHeight(segmentStart.x, segmentStart.y) ) );
				laserPoints[ 1 ].Set( segmentEnd.x, segmentEnd.y, 
					MAX( segmentEnd.z, 2.0f + TheTerrainLogic->getGroundHeight(segmentEnd.x, segmentEnd.y) ) );
				
			}
			else
			{
				//No arc -- way simpler!
				laserPoints[ 0 ].Set( update->getStartPos()->x, update->getStartPos()->y, update->getStartPos()->z );
				laserPoints[ 1 ].Set( update->getEndPos()->x, update->getEndPos()->y, update->getEndPos()->z );
			}

			// only a single segment travels (reach is 1 otherwise): every layer stops at the head
			laserPoints[ 1 ] = laserPoints[ 0 ] + ( laserPoints[ 1 ] - laserPoints[ 0 ] ) * reach;

			//Get the color components for calculation purposes.
			Real innerRed, innerGreen, innerBlue, innerAlpha, outerRed, outerGreen, outerBlue, outerAlpha;
			GameGetColorComponentsReal( data->m_innerColor, &innerRed, &innerGreen, &innerBlue, &innerAlpha );
			GameGetColorComponentsReal( data->m_outerColor, &outerRed, &outerGreen, &outerBlue, &outerAlpha );

			for( Int i = data->m_numBeams - 1; i >= 0; i-- )
			{

				Real alpha, width;
				int index = segment * data->m_numBeams + i;

				if( data->m_numBeams == 1 )
				{	
					width = data->m_innerBeamWidth * widthScale;
					alpha = innerAlpha;
				}
				else
				{
					//Calculate the scale between min and max values
					//0 means use min value, 1 means use max value
					//0.2 means min value + 20% of the diff between min and max
					Real scale = i / ( data->m_numBeams - 1.0f);
					width		= (data->m_innerBeamWidth	+ scale * (data->m_outerBeamWidth - data->m_innerBeamWidth));
					width *= widthScale;
					alpha		= innerAlpha							+ scale * (outerAlpha - innerAlpha);
				}


				//Calculate the number of times to tile the line based on the height of the texture used.
				if( m_texture && data->m_tile )
				{
					//Calculate the length of the line.
					Vector3 lineVector;
					Vector3::Subtract( laserPoints[1], laserPoints[0], &lineVector );
					Real length = lineVector.Length();

					//Adjust tile factor so texture is NOT stretched but tiled equally in both width and length.
					Real tileFactor = length/width*m_textureAspectRatio*data->m_tilingScalar;

					//Set the tile factor
					m_line3D[ index ]->Set_Texture_Tile_Factor( tileFactor );	//number of times to tile texture across each segment
				}

				m_line3D[ index ]->Set_Width( width );
				m_line3D[ index ]->Set_Points( 2, &laserPoints[0] );
				// the lines were built before anybody said whose skin this beam burns in
				m_line3D[ index ]->Set_Color( worn( update->getSkin(), beamLayerColor( data, i ) ) * light );
			}

			if( m_glow3D )
			{
				// set with the points rather than once, so a change of the Glow option reaches the
				// next beam drawn; the colours are set on every draw, below
				const Real spread = 1.0f + GLOW_HALO_SPREAD * MAX( glowStrength() - 1.0f, 0.0f );
				Real widest = MAX( data->m_innerBeamWidth, data->m_outerBeamWidth );
				Real widths[ GLOW_LAYERS ] =
				{
					MAX( widest * GLOW_HALO_WIDTH_SCALE, GLOW_HALO_MIN_WIDTH ) * widthScale * spread,
					MAX( widest * GLOW_BODY_WIDTH_SCALE, GLOW_BODY_MIN_WIDTH ) * widthScale,
					MAX( widest * GLOW_CORE_WIDTH_SCALE, GLOW_CORE_MIN_WIDTH ) * widthScale
				};
				// ponytail: every segment gets its own caps, so an arc of several segments would double
				// up at its joints; no glowing laser in the data has more than one
				Vector3 direction = laserPoints[ 1 ] - laserPoints[ 0 ];
				const Real length = direction.Length();
				for( Int g = 0; g < GLOW_LAYERS; g++ )
				{
					SegmentedLineClass *line = m_glow3D[ segment * GLOW_LAYERS + g ];
					line->Set_Width( widths[ g ] );
					if( length > 0.0f )
					{
						Vector3 cap = direction * ( widths[ g ] * 0.5f / length );
						Vector3 glowPoints[ GLOW_LINE_POINTS ] =
						{
							laserPoints[ 0 ] - cap, laserPoints[ 0 ], laserPoints[ 1 ], laserPoints[ 1 ] + cap
						};
						line->Set_Points( GLOW_LINE_POINTS, glowPoints );
					}
					else
					{
						line->Set_Points( 2, &laserPoints[0] );
					}
				}
				m_glowWidth = widths[ 0 ];
				m_bodyWidth = widths[ 1 ];
				if( segment == 0 )
					m_beamStart = laserPoints[ 0 ];
				m_beamEnd = laserPoints[ 1 ];
			}
		}
	}

	if( m_travels )
	{
		// the target effect from the data holds off until the head lands; it is a continuous
		// emitter, so it is stopped rather than moved, which would leave a trail of it on the way
		ParticleSystem *system = TheParticleSystemManager->findParticleSystem( update->getTargetParticleSystemID() );
		if( system && travelling )
			system->stop();
		else if( system )
			system->start();
	}

	if( m_glow3D && m_orbital && m_travels && !m_shockwaveSent && sinceArrivalMs >= 0.0f
			&& update->getEndPos()->z < update->getStartPos()->z )
	{
		m_shockwaveSent = TRUE;
		const ParticleSystemTemplate *ring = TheParticleSystemManager->findTemplate( ORBITAL_SHOCKWAVE );
		ParticleSystem *system = ring ? TheParticleSystemManager->createWornParticleSystem( ring, update->getSkin() ) : NULL;
		if( system )
			system->setPosition( update->getEndPos() );
	}

	if( m_glow3D )
		drawGlow( update->getWidthScale(), sinceArrivalMs, update->getSkin() );
}

//-------------------------------------------------------------------------------------------------
/** Drawables are only drawn on a logic frame's first -recordfps picture, while W3D's clock moves on
	* every one; drawing the beam again here keeps the head and the flicker on that clock, where
	* otherwise they would step once per logic frame in the footage. Every drawable comes through here,
	* so the test Drawable::draw makes is made again: a beam in the fog given points here would show. */
//-------------------------------------------------------------------------------------------------
void W3DLaserDraw::smoothMotionApply( Real alpha )
{
	Drawable *draw = getDrawable();
	if( m_glow3D && !draw->isDrawableEffectivelyHidden() && !draw->getFullyObscuredByShroud() )
		doDrawModule( NULL );
}

//-------------------------------------------------------------------------------------------------
/** The glow's light on this draw: the fade in and out, the flicker and the flares,
	* which sit at the beam's ends and are re-placed every draw because their size flickers. The
	* impact flares are the head while sinceArrivalMs is negative, and swell as it lands. updateScale
	* is LaserUpdate's own width scale, before an effect skin's Beam. */
//-------------------------------------------------------------------------------------------------
void W3DLaserDraw::drawGlow( Real updateScale, Real sinceArrivalMs, Int skin )
{
	const W3DLaserDrawModuleData *data = getW3DLaserDrawModuleData();
	const TankSkinBeam *skinBeam = TankSkin_beam( skin );
	const Real widthScale = updateScale * ( skinBeam ? skinBeam->width : 1.0f );
	const Real brightness = MIN( glowStrength(), 1.0f );
	if( brightness <= 0.0f )
	{
		// Off since this beam was made: EA's beam alone, as it was
		for( Int g = 0; g < (Int)data->m_segments * GLOW_LAYERS; g++ )
			m_glow3D[ g ]->Set_Color( Vector3( 0.0f, 0.0f, 0.0f ) );
		for( Int f = 0; f < FLARE_COUNT; f++ )
			m_flare3D[ f ]->Set_Color( Vector3( 0.0f, 0.0f, 0.0f ) );
		for( Int f = 0; f < FLOW_COUNT && m_flow3D[ f ]; f++ )
			m_flow3D[ f ]->Set_Color( Vector3( 0.0f, 0.0f, 0.0f ) );
		for( SegmentedLineClass *strand : m_strand3D )
			strand->Set_Color( Vector3( 0.0f, 0.0f, 0.0f ) );
		for( SegmentedLineClass *dark : m_dark3D )
			dark->Set_Opacity( 0.0f );
		m_light = 0.0f;
		return;
	}

	// down over the last FADE_OUT_SHARE of the template's lifetime; a beam that carries on from the
	// last one also comes up over FADE_IN_FRAMES, so the two overlapping do not flash, where a
	// travelling one comes up with its head
	const Real age = (Real)( TheGameLogic->getFrame() - m_birthFrame );
	Real fade = m_travels ? 1.0f : MIN( ( age + 1.0f ) / FADE_IN_FRAMES, 1.0f );
	if( m_lifetimeFrames > 0 )
	{
		const Real fadeOutFrames = MAX( m_lifetimeFrames * FADE_OUT_SHARE, 1.0f );
		fade = MIN( fade, MAX( ( m_lifetimeFrames - age ) / fadeOutFrames, 0.0f ) );
	}

	const UnsignedInt seed = (UnsignedInt)getDrawable()->getID() * 8;
	const Real strandLight = brightness * fade;
	if( skinBeam )
		fade *= MIN( MAX( skinBeam->light * flicker( seed + 2, skinBeam->flicker ), 0.0f ), 1.0f )
			* TankSkin_beatAt( *skinBeam, WW3D::Get_Sync_Time() / MILLISECONDS_PER_SECOND );
	const Vector3 hue = worn( skin, glowHue( data->m_innerColor, data->m_outerColor ) );
	const Vector3 white( 1.0f, 1.0f, 1.0f );
	const Real light = brightness * fade;
	m_light = light;
	m_hue = hue;
	m_sinceArrivalMs = sinceArrivalMs;

	// glowHue's brightest channel is one, so no colour passes one before the flicker
	const Vector3 colors[ GLOW_LAYERS ] =
	{
		hue * ( GLOW_HALO_INTENSITY * light * flicker( seed, BEAM_FLICKER ) ),
		( hue * ( 1.0f - GLOW_BODY_WHITEN ) + white * GLOW_BODY_WHITEN ) * ( GLOW_BODY_INTENSITY * light * flicker( seed + 1, BEAM_FLICKER ) ),
		( hue * ( 1.0f - GLOW_CORE_WHITEN ) + white * GLOW_CORE_WHITEN ) * light
	};
	const Real widest = MAX( data->m_innerBeamWidth, data->m_outerBeamWidth );
	for( Int segment = 0; segment < (Int)data->m_segments; segment++ )
	{
		for( Int g = 0; g < GLOW_LAYERS; g++ )
			m_glow3D[ segment * GLOW_LAYERS + g ]->Set_Color( colors[ g ] );
		// EA's layers come up and go down with the rest
		for( Int i = 0; i < (Int)data->m_numBeams; i++ )
			m_line3D[ segment * data->m_numBeams + i ]->Set_Color( worn( skin, beamLayerColor( data, i ) ) * fade );
	}

	// a beam LaserUpdate has not placed yet has both ends at the origin: no flares in the map's corner
	Vector3 direction = m_beamEnd - m_beamStart;
	const Real length = direction.Length();
	for( Int f = 0; f < FLARE_COUNT; f++ )
	{
		if( length <= 0.0f )
		{
			m_flare3D[ f ]->Set_Color( Vector3( 0.0f, 0.0f, 0.0f ) );
			continue;
		}
		if( f == 0 )
			direction /= length;
		const Real shimmer = flicker( seed + 3 + f, FLARE_FLICKER );
		const Real scale = ( m_orbital && f >= 2 && sinceArrivalMs < ORBITAL_ARRIVAL_KICK_MS )
			? MAX( widthScale, ORBITAL_LEAST_SCALE ) : widthScale;
		Real width = MAX( widest * FLARE_WIDTH_SCALE[ f ], FLARE_MIN_WIDTH[ f ] ) * scale * shimmer * ( 0.6f + 0.4f * fade );
		Real whiten = FLARE_WHITEN[ f ];
		if( f >= 2 && sinceArrivalMs < 0.0f )
		{
			// the head: smaller than the impact and white hot
			width *= HEAD_WIDTH_SCALE;
			whiten = MAX( whiten, HEAD_GLOW_WHITEN );
		}
		else if( f >= 2 )
		{
			const Real kick = m_orbital ? ORBITAL_ARRIVAL_KICK : ARRIVAL_KICK;
			const Real kickMs = m_orbital ? ORBITAL_ARRIVAL_KICK_MS : ARRIVAL_KICK_MS;
			width *= 1.0f + kick * MAX( 1.0f - sinceArrivalMs / kickMs, 0.0f );
		}
		const Vector3 &at = ( f < 2 ) ? m_beamStart : m_beamEnd;
		// a glow line with no middle is a round glow (glowTexel); its middle is kept a hair long so
		// the line has a direction to turn its width across
		Vector3 cap = direction * ( width * 0.5f );
		Vector3 hair = direction * ( width * 0.01f );
		Vector3 flarePoints[ GLOW_LINE_POINTS ] = { at - cap, at - hair, at + hair, at + cap };
		SegmentedLineClass *line = m_flare3D[ f ];
		line->Set_Width( width );
		line->Set_Points( GLOW_LINE_POINTS, flarePoints );
		line->Set_Color( ( hue * ( 1.0f - whiten ) + white * whiten ) * MIN( light * shimmer, 1.0f ) );
	}

	if( m_orbital )
		drawFlow( widest, MIN( widthScale, 1.0f ), hue, light, sinceArrivalMs );
	if( skinBeam && skinBeam->strands > 0 )
		drawStrands( *skinBeam, updateScale, hue, strandLight );
	if( skinBeam && skinBeam->core.strength + skinBeam->round.strength > 0.0f )
		drawDark( *skinBeam, strandLight );
}

// two directions square to the beam's, for what stands off its middle
static void squareToBeam( const Vector3 &direction, Vector3 &across, Vector3 &around )
{
	Vector3::Cross_Product( direction, fabsf( direction.Z ) < 0.9f ? Vector3( 0.0f, 0.0f, 1.0f ) : Vector3( 1.0f, 0.0f, 0.0f ), &across );
	across.Normalize();
	Vector3::Cross_Product( direction, across, &around );
}

// a line an effect skin adds to a beam, in the glow's texture from that row on
static SegmentedLineClass *newWornLine( const ShaderClass &shader, Real textureRow )
{
	SegmentedLineClass *line = NEW SegmentedLineClass;
	line->Set_Shader( shader );
	line->Set_Texture( peekGlowTexture() );
	line->Set_Texture_Mapping_Mode( SegLineRendererClass::TILED_TEXTURE_MAP );
	line->Set_UV_Offset_Rate( Vector2( 0.0f, 0.0f ) );
	line->Set_Current_UV_Offset( Vector2( 0.0f, textureRow ) );
	W3DDisplay::m_3DScene->Add_Render_Object( line );
	return line;
}

//-------------------------------------------------------------------------------------------------
/** An effect skin's black (TankSkinBeam): round the beam and down its middle. The light is added in lines
	* sorted by how far off they are, so the first stands a little behind the beam and the second before it. */
//-------------------------------------------------------------------------------------------------
void W3DLaserDraw::drawDark( const TankSkinBeam &beam, Real light )
{
	const Int LINES = 2;
	const TankSkinBeamDark *const shades[ LINES ] = { &beam.round, &beam.core };
	const Real NEARER[ LINES ] = { -6.0f, 6.0f };		// world units toward the camera
	while( m_dark3D.size() < LINES )
	{
		SegmentedLineClass *line = newWornLine( ShaderClass::_PresetAlphaShader, 0.0f );
		line->Set_Color( Vector3( 0.0f, 0.0f, 0.0f ) );
		line->Set_Texture_Tile_Factor( 1.0f / ( GLOW_LINE_POINTS - 1 ) );
		m_dark3D.push_back( line );
	}

	const Vector3 along = m_beamEnd - m_beamStart;
	const Real length = along.Length();
	// along the view, which is what they are sorted by: an orbital beam's middle is up behind the camera
	const Vector3 toCamera = ( (W3DView *)TheTacticalView )->get3DCamera()->Get_Transform().Get_Z_Vector();
	for( Int i = 0; i < LINES; i++ )
	{
		SegmentedLineClass *line = m_dark3D[ i ];
		line->Set_Opacity( length > 0.0f ? shades[ i ]->strength * light : 0.0f );
		if( length <= 0.0f )
			continue;
		const Real width = m_bodyWidth * shades[ i ]->width;
		const Vector3 cap = along * ( width * 0.5f / length );
		const Vector3 start = m_beamStart + toCamera * NEARER[ i ], end = m_beamEnd + toCamera * NEARER[ i ];
		Vector3 points[ GLOW_LINE_POINTS ] = { start - cap, start, end, end + cap };
		line->Set_Width( width );
		line->Set_Points( GLOW_LINE_POINTS, points );
	}
}

//-------------------------------------------------------------------------------------------------
/** The lines an effect skin draws round the beam (TankSkinBeam), on the picture's clock as the bolts
	* are: whole threads from end to end, or dashes that run along the same threads. */
//-------------------------------------------------------------------------------------------------
void W3DLaserDraw::drawStrands( const TankSkinBeam &beam, Real updateScale, const Vector3 &hue, Real light )
{
	const Bool isDashed = beam.dash > 0.0f;
	while( (Int)m_strand3D.size() < beam.strands )
		m_strand3D.push_back( newWornLine( glowingAdditiveShader(), isDashed ? 0.0f : BEAM_TEXTURE_ROW ) );

	Vector3 direction = m_beamEnd - m_beamStart;
	const Real length = direction.Length();
	const Vector3 white( 1.0f, 1.0f, 1.0f );
	for( size_t s = 0; s < m_strand3D.size(); s++ )
	{
		Vector3 own = hue;
		if( !beam.strandColors.empty() )
		{
			const RGBColor &color = beam.strandColors[ s % beam.strandColors.size() ];
			own.Set( color.red, color.green, color.blue );
		}
		m_strand3D[ s ]->Set_Color( ( own * ( 1.0f - STRAND_WHITEN ) + white * STRAND_WHITEN ) * ( length > 0.0f ? light : 0.0f ) );
	}
	if( length <= 0.0f )
		return;
	direction /= length;
	Vector3 across, around;
	squareToBeam( direction, across, around );

	const double seconds = WW3D::Get_Sync_Time() / MILLISECONDS_PER_SECOND;
	const Real turned = (Real)fmod( seconds * beam.spin, 1.0 );
	Vector3 points[ STRAND_MAX_POINTS ];
	for( Int s = 0; s < beam.strands; s++ )
	{
		const Real share = (Real)s / beam.strands;
		Real from = 0.0f, run = length;
		if( isDashed )
		{
			from = (Real)fmod( share * length + seconds * beam.pour, (double)length );
			if( from < 0.0f )
				from += length;
			run = MIN( beam.dash, length - from );
		}
		const Real turns = beam.turns * run / STRAND_TURNS_LENGTH;
		const Int count = MIN( MAX( (Int)( fabsf( turns ) * STRAND_POINTS_A_TURN ) + 1, GLOW_LINE_POINTS ), STRAND_MAX_POINTS );
		for( Int p = 0; p < count; p++ )
		{
			const Real along = from + run * p / ( count - 1 );
			const Real taper = MIN( MIN( along, length - along ) / STRAND_TAPER, 1.0f );
			const Real angle = 2.0f * PI * ( share + turned + beam.turns * along / STRAND_TURNS_LENGTH );
			points[ p ] = m_beamStart + direction * along
				+ ( across * cosf( angle ) + around * sinf( angle ) ) * ( beam.distance * updateScale * taper );
		}
		SegmentedLineClass *line = m_strand3D[ s ];
		// a dash runs through the whole texture, its caps' fading ends included; a thread stays on its middle row
		line->Set_Texture_Tile_Factor( isDashed ? 1.0f / ( count - 1 ) : 0.0f );
		line->Set_Width( beam.strandWidth * updateScale );
		line->Set_Points( count, points );
	}
}

// one in 0..1 for a seed, the same on every run
static Real flowHash( UnsignedInt seed )
{
	UnsignedInt h = seed * 2654435761u;
	h ^= h >> 15;
	h *= 2246822519u;
	h ^= h >> 13;
	return ( h & 0xFFFF ) / 65535.0f;
}

//-------------------------------------------------------------------------------------------------
/** The bolts an orbital beam pours along its sides once it has landed (FLOW_COUNT above), each on
	* its own clock over the stretch nearest the ground, from start to end; widest is the beam's widest
	* layer before widthScale, which takes the bolts in, thins them and dims them as the beam goes. */
//-------------------------------------------------------------------------------------------------
void W3DLaserDraw::drawFlow( Real widest, Real widthScale, const Vector3 &hue, Real light, Real sinceArrivalMs )
{
	if( m_flow3D[ 0 ] == NULL )
	{
		TextureClass *glowTexture = peekGlowTexture();
		for( Int f = 0; f < FLOW_COUNT; f++ )
		{
			SegmentedLineClass *line = NEW SegmentedLineClass;
			line->Set_Shader( glowingAdditiveShader() );
			line->Set_Texture( glowTexture );
			line->Set_Texture_Mapping_Mode( SegLineRendererClass::TILED_TEXTURE_MAP );
			line->Set_Texture_Tile_Factor( 1.0f / ( FLOW_POINTS - 1 ) );
			W3DDisplay::m_3DScene->Add_Render_Object( line );
			m_flow3D[ f ] = line;
		}
	}

	Vector3 direction = m_beamEnd - m_beamStart;
	const Real length = direction.Length();
	const Real ramp = MIN( MAX( sinceArrivalMs / FLOW_RAMP_MS, 0.0f ), 1.0f ) * widthScale;
	if( length <= 0.0f || ramp <= 0.0f )
	{
		for( Int f = 0; f < FLOW_COUNT; f++ )
			m_flow3D[ f ]->Set_Color( Vector3( 0.0f, 0.0f, 0.0f ) );
		return;
	}
	direction /= length;

	// coming down, the stretch is the beam's last and the bolts fade in at its sky end; going up, it
	// is the first and they come out of the uplink bright and fade into the sky
	const Bool down = m_beamEnd.Z < m_beamStart.Z;
	const Real stretch = MIN( FLOW_WINDOW, length );
	const Real stretchStart = down ? length - stretch : 0.0f;
	const Real enterShare = down ? FLOW_ENTER_SHARE : FLOW_LEAVE_SHARE;
	const Real leaveShare = down ? FLOW_LEAVE_SHARE : FLOW_ENTER_SHARE;
	// to stand each bolt off its middle and bend its kinks
	Vector3 across, around;
	squareToBeam( direction, across, around );
	const UnsignedInt now = WW3D::Get_Sync_Time();
	const UnsignedInt jagStep = now / FLOW_JAG_MS;
	const UnsignedInt seed = (UnsignedInt)getDrawable()->getID() * 131;
	const Real width = MAX( widest * FLOW_WIDTH_SCALE, FLOW_MIN_WIDTH ) * widthScale;
	const Real jag = widest * FLOW_JAG * widthScale;
	const Vector3 white( 1.0f, 1.0f, 1.0f );
	const Vector3 color = hue * ( 1.0f - FLOW_WHITEN ) + white * FLOW_WHITEN;
	const Vector3 kinkStep = direction * ( FLOW_LENGTH / FLOW_KINKS );
	const Vector3 capStep = direction * ( width * 0.5f / FLOW_KINKS );
	for( Int f = 0; f < FLOW_COUNT; f++ )
	{
		// its own speed and its own start on the clock, both for good; its own angle and distance
		// off the middle for each pass down the stretch
		const Real speed = FLOW_SPEED * ( 1.0f + FLOW_SPEED_SPREAD * ( flowHash( seed + f ) * 2.0f - 1.0f ) );
		const UnsignedInt periodMs = (UnsignedInt)( stretch / speed * 1000.0f ) + 1;
		const UnsignedInt clock = now + (UnsignedInt)( flowHash( seed + 37 + f ) * periodMs );
		const UnsignedInt pass = clock / periodMs;
		const Real progress = (Real)( clock % periodMs ) / periodMs;
		const Real angle = flowHash( seed * 7 + pass * 61 + f ) * 2.0f * PI;
		const Real distance = widest * widthScale * ( FLOW_NEAREST + ( FLOW_FURTHEST - FLOW_NEAREST ) * flowHash( seed * 11 + pass * 89 + f ) );
		const Real envelope = MIN( progress / enterShare, 1.0f ) * MIN( ( 1.0f - progress ) / leaveShare, 1.0f );
		const Vector3 at = m_beamStart + direction * ( stretchStart + progress * stretch )
			+ ( across * cosf( angle ) + around * sinf( angle ) ) * distance;

		// a straight cap behind, the zigzag, a straight cap past; the middle's two ends stay on the
		// bolt's line, every kink between them stands off it its own way
		Vector3 flowPoints[ FLOW_POINTS ];
		const Vector3 first = at - direction * ( FLOW_LENGTH * 0.5f );
		for( Int k = 0; k <= FLOW_KINKS; k++ )
		{
			flowPoints[ k ] = first - capStep * (Real)( FLOW_KINKS - k );
			Vector3 kink = first + kinkStep * (Real)k;
			if( k > 0 && k < FLOW_KINKS )
			{
				const UnsignedInt kinkSeed = seed * 13 + jagStep * 97 + f * 17 + k;
				const Real turn = flowHash( kinkSeed ) * 2.0f * PI;
				const Real reach = jag * ( 0.4f + 0.6f * flowHash( kinkSeed + 5 ) );
				kink += ( across * cosf( turn ) + around * sinf( turn ) ) * reach;
			}
			flowPoints[ FLOW_KINKS + k ] = kink;
			flowPoints[ 2 * FLOW_KINKS + k ] = first + kinkStep * (Real)FLOW_KINKS + capStep * (Real)k;
		}
		SegmentedLineClass *line = m_flow3D[ f ];
		line->Set_Width( width );
		line->Set_Points( FLOW_POINTS, flowPoints );
		line->Set_Color( color * MIN( light * ramp * envelope, 1.0f ) );
	}
}

//-------------------------------------------------------------------------------------------------
/** -heathaze, and the light an orbital beam's foot throws (W3DScene): every glowing beam the viewer
	* can see, as last placed. Read from the beams themselves
	* rather than a list filled while drawing, because a render pass draws the drawables only when the
	* logic clock moved and the haze is gathered on every one. The test is smoothMotionApply's. */
//-------------------------------------------------------------------------------------------------
void W3DLaserDraw::gatherHeat( std::vector<LaserHeat> &beams )
{
	for( size_t b = 0; b < s_glowingBeams.size(); b++ )
	{
		W3DLaserDraw *laser = s_glowingBeams[ b ];
		Drawable *draw = laser->getDrawable();
		if( laser->m_light <= 0.0f || ( laser->m_beamEnd - laser->m_beamStart ).Length2() <= 0.0f
				|| draw->isDrawableEffectivelyHidden() || draw->getFullyObscuredByShroud() )
			continue;
		LaserHeat heat;
		heat.start = laser->m_beamStart;
		heat.end = laser->m_beamEnd;
		heat.glowWidth = laser->m_glowWidth;
		// an orbital beam's halo is as wide as a building: bent, the whole column snakes like lightning,
		// so all of it stands still and only the air round it shimmers. Over its foot only the body
		// stays still, or the halo-wide band leaves the column's shimmer a fifth of its strength.
		heat.coreRadius = ( laser->m_orbital ? laser->m_glowWidth : laser->m_bodyWidth ) * 0.5f;
		heat.bodyRadius = laser->m_bodyWidth * 0.5f;
		heat.light = laser->m_light;
		heat.hue = laser->m_hue;
		heat.landed = laser->m_orbital && laser->m_sinceArrivalMs >= 0.0f && laser->m_beamEnd.Z < laser->m_beamStart.Z;
		beams.push_back( heat );
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void W3DLaserDraw::crc( Xfer *xfer )
{

	// extend base class
	DrawModule::crc( xfer );

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void W3DLaserDraw::xfer( Xfer *xfer )
{

	// version
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	DrawModule::xfer( xfer );

	// Kris says there is no data to save for these, go ask him.
	// m_selfDirty is not saved, is runtime only

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void W3DLaserDraw::loadPostProcess( void )
{

	// extend base class
	DrawModule::loadPostProcess();

	m_selfDirty = true;	// so we update the first time after reload
	// a beam saved mid-shot is out already: it neither travels nor lands again
	m_started = TRUE;
	m_travels = FALSE;
	m_shockwaveSent = TRUE;

}  // end loadPostProcess
