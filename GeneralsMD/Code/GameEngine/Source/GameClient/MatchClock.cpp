// The match clock (MatchClock.h).  Apocalypse's gauge plate, the owner's pick 1 of
// experiments/apoc-hud-designs (2026-11-30): a plate standing on the command bar's rail right of the money
// tab, built the way the local player's side builds its bar.  Its top well holds the day or night under way
// beside the sun or the moon, the match's running time and the time left in the phase; a channel under it
// the cycle, day amber, dusk orange, night dark red (a Blood Moon's brighter) and dawn pale, with the mark
// riding it at the hour; a lamp a seat beside the channel, a fallen seat's dark and struck; and the foot well
// the next wave: its number and when, or the gate it gathers at with an arrow to it, or while a Blood Moon's
// boss is announced the boss, lit red.  Under Key Grid it stands on the deck's top row.  Its pieces are ReforgedMatchClock.tga
// (Tools/hud_match_clock.py); a missing piece is left out.  On the phone's PC layout the clock is its own plate in the
// ribbon instead, drawn for that place by Tools/hud_touch_pc.py (drawPhone).
//
// Thread: LOGIC-THREAD.md.  MatchClock_gather and MatchClock_draw run from InGameUI::drawHudOverlay at
// the render's sync point, MatchClock_press on the input path, which runs there too.  The clock and the
// cycle are pure functions of the logic frame; the next wave comes from ApocalypseDirector::getOutlook and
// the seats from the player list, read there as the other HUDs read them.  Nothing is written back.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/MatchClock.h"

#include "Common/GameCommon.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/UnicodeString.h"
#include "GameClient/Color.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarKeyGrid.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/PlayerColorScheme.h"
#include "GameClient/TouchUI.h"
#include "GameLogic/ApocalypseDirector.h"
#include "GameLogic/DayNightCycle.h"
#include "GameLogic/GameLogic.h"

namespace
{
	// the gauge at 1080, hud_match_clock.py's GAUGE, PLATE and WELLS: the canvas stands at 1088,774 on the
	// Reforged bar, so the plate is 1100..1312 x 786..884 on the rail
	const Real GAUGE_X = 1088.0f, GAUGE_Y = 774.0f, GAUGE_W = 236.0f, GAUGE_H = 126.0f;
	const Real PLATE_X0 = 12.0f, PLATE_Y0 = 12.0f, PLATE_X1 = 224.0f, PLATE_Y1 = 110.0f;
	const Real TOP_Y = 33.0f;																	///< the top well's middle, 22..214 x 21..45
	const Real CHANNEL_X0 = 24.0f, CHANNEL_Y0 = 52.0f, CHANNEL_X1 = 148.0f, CHANNEL_Y1 = 60.0f;
	const Real SEATS_X0 = 164.0f, SEATS_X1 = 206.0f, SEATS_Y = 56.0f;	///< the outer lamps' middles in the 156..214 well
	const Real FOOT_X0 = 22.0f, FOOT_Y0 = 68.0f, FOOT_X1 = 214.0f, FOOT_Y1 = 98.0f;
	const Real MARK_TOP = 20.0f, MARK_CHANNEL = 18.0f, SMALL = 18.0f, LAMP = 14.0f;
	const Real DECK_GAP = 6.0f;																///< Key Grid: over the deck's top row
	const Real DESIGN_W = 800.0f, DESIGN_H = 600.0f;					///< the bar's design units, which the schemes' 1920x1080 map onto

	const Color WHITE = GameMakeColor( 236, 238, 242, 255 );
	const Color GREY = GameMakeColor( 170, 178, 190, 255 );
	const Color BLOOD_TEXT = GameMakeColor( 255, 190, 180, 255 );
	const Color BOSS_TEXT = GameMakeColor( 255, 214, 200, 255 );
	const Color GATE_TEXT = GameMakeColor( 255, 150, 140, 255 );
	const Color DROP = GameMakeColor( 0, 0, 0, 255 );
	const Color PAST = GameMakeColor( 0, 0, 0, 120 );		///< laid over the part of the channel the cycle has gone by

	enum Text { TEXT_LABEL, TEXT_NUMBER, TEXT_CLOCK, TEXT_LEFT, TEXT_FOOT, TEXT_WHEN, TEXT_GATE, TEXT_COUNT };
	DisplayString *s_text[ TEXT_COUNT ] = { NULL };

	IRegion2D s_plate = { { 0, 0 }, { 0, 0 } };				///< where the last draw put the plate, for MatchClock_press
	UnsignedInt s_drawnFrame = 0;											///< the logic frame of that draw: a plate not drawn since takes no press
}

static const Image *piece( const char *name )
{
	AsciiString full( "ReforgedMatchClock" );
	full.concat( name );
	return TheMappedImageCollection != NULL ? TheMappedImageCollection->findImageByName( full ) : NULL;
}

/// a line of text in Arial Bold whose em is `size` pixels at 1080, scaled with the gauge, never under 9
static DisplayString *keptString( Text which, const UnicodeString &text, Real size, Real k )
{
	const Int em = max( REAL_TO_INT( size * k + 0.5f ), 9 );
	GameFont *font = TheFontLibrary->getFont( "Arial", max( ( em * 3 + 2 ) / 4, 1 ), TRUE );
	DisplayString *&string = s_text[ which ];
	if( string == NULL )
		string = TheDisplayStringManager->newDisplayString();
	if( string->getFont() != font )
		string->setFont( font );
	if( string->getText().compare( text ) != 0 )
		string->setText( text );
	return string;
}

/// m:ss, or h:mm:ss past an hour
static UnicodeString clockText( UnsignedInt frames, UnsignedInt framesPerSecond )
{
	const UnsignedInt seconds = frames / ( framesPerSecond > 0 ? framesPerSecond : 1 );
	UnicodeString text;
	if( seconds >= 3600 )
		text.format( u"%u:%02u:%02u", seconds / 3600, seconds / 60 % 60, seconds % 60 );
	else
		text.format( u"%u:%02u", seconds / 60, seconds % 60 );
	return text;
}

/// a string from the text file with one number put in
static UnicodeString counted( const char *label, Int n )
{
	UnicodeString text;
	text.format( TheGameText->fetch( label ).str(), n );
	return text;
}

/// the channel's colour for a phase
static Color phaseColor( Int phase, Bool apocalypse, Bool bloodMoon )
{
	switch( phase )
	{
		case 1:		return GameMakeColor( 214, 120, 40, 255 );
		case 2:		return !apocalypse ? GameMakeColor( 28, 44, 96, 255 ) : bloodMoon ? GameMakeColor( 170, 30, 24, 255 ) : GameMakeColor( 110, 18, 16, 255 );
		case 3:		return GameMakeColor( 190, 150, 150, 255 );
		default:	return GameMakeColor( 196, 160, 64, 255 );
	}
}

/// the side whose gauge the local player's bar wears: its scheme's side, a general's by the front of its name
static const char *gaugeSide( void )
{
	ControlBarSchemeManager *schemes = TheControlBar != NULL ? TheControlBar->getControlBarSchemeManager() : NULL;
	const AsciiString side = schemes != NULL ? schemes->getCurrentSide() : AsciiString::TheEmptyString;
	if( side.startsWithNoCase( "China" ) || side.startsWithNoCase( "Boss" ) )
		return "China";
	if( side.startsWithNoCase( "GLA" ) )
		return "Gla";
	return "America";
}

/** Where the gauge's canvas stands on the screen and its scale, 1080 pixels to screen pixels: on the
	* Reforged and Classic bars' rail as the centre piece is placed, moved with the bar as it drops or slides
	* in; on Key Grid's deck.  FALSE while the bar is hidden. */
static Bool gaugePlace( Real *x, Real *y, Real *k )
{
	if( TheControlBar == NULL || TheDisplay == NULL )
		return FALSE;
	static NameKeyType barKey = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ControlBarParent" );
	GameWindow *bar = TheWindowManager->winGetWindowFromId( NULL, barKey );
	if( bar == NULL || bar->winIsHidden() )
		return FALSE;
	if( TheControlBar->isKeyGridLayout() )
	{
		KeyGridRects g;
		TheControlBar->getKeyGridRects( &g );
		*k = g.scale;
		*x = g.cells[ 5 ].hi.x - PLATE_X1 * *k;
		*y = g.cells[ 0 ].lo.y - ( DECK_GAP + PLATE_Y1 ) * *k;
		return g.scale > 0.0f;
	}
	const Real w = (Real)TheDisplay->getWidth(), h = (Real)TheDisplay->getHeight();
	Real sx, sy, originX;
	ControlBarHudPieceTransform( ControlBar::CB_PANEL_CENTER, w, h, &sx, &sy, &originX );
	*k = sy * DESIGN_H / 1080.0f;
	ICoord2D at;
	bar->winGetScreenPosition( &at.x, &at.y );
	*x = originX + GAUGE_X * DESIGN_W / 1920.0f * sx + ( at.x - TheControlBar->getPanelOrigin()->x );
	*y = h - ( 1080.0f - GAUGE_Y ) * *k + ( at.y - TheControlBar->getPanelOrigin()->y );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool MatchClock_wanted( void )
{
	// ponytail: Apocalypse only in this release (the owner, 2026-11-22); return TRUE here to show it in every match
	return TheApocalypseDirector != NULL && TheApocalypseDirector->isActive();
}

//-------------------------------------------------------------------------------------------------
void MatchClock_gather( UnsignedInt frame, MatchClockState &state )
{
	state.matchFrames = frame;
	state.framesPerSecond = (UnsignedInt)LOGICFRAMES_PER_SECOND;
	state.hasCycle = FALSE;
	state.phase = 0;
	state.night = 0.0f;
	state.intoPhase = 0;
	state.nightCount = -1;
	state.bloodMoon = FALSE;
	for( Int p = 0; p < MATCHCLOCK_PHASES; ++p )
		state.phaseFrames[ p ] = 0;
	state.wave = -1;
	state.waveFrames = 0;
	state.gate = -1;
	state.moreGates = 0;
	state.gateStep = 0;
	state.bosses = 0;
	state.bossName.clear();
	state.seats = 0;

	// a lamp a seat: a playable side that is not watching, as the director counts them
	for( Int i = 0; i < ThePlayerList->getPlayerCount() && state.seats < MATCHCLOCK_SEATS; ++i )
	{
		const Player *player = ThePlayerList->getNthPlayer( i );
		if( player == NULL || !player->isPlayableSide() || player->isPlayerObserver() )
			continue;
		state.seatColor[ state.seats ] = clientPlayerColor( player );
		state.seatAlive[ state.seats ] = player->hasAnyObjects();
		++state.seats;
	}

	if( DayNight_isOn() )
	{
		/* The box's cycle: its four lengths out of the header's seconds over the cycle's frames, and
			how far into the phase from the frame the phase last changed, found by halving, which holds
			wherever the cycle starts.  ponytail: once DayNight_sky is committed, the mark's height and
			the night count can come from it instead of this search. */
		static const UnsignedInt SECONDS[ MATCHCLOCK_PHASES ] = { DAYNIGHT_DAY_SECONDS, DAYNIGHT_DUSK_SECONDS, DAYNIGHT_NIGHT_SECONDS, DAYNIGHT_DAWN_SECONDS };
		const UnsignedInt cycle = DayNight_cycleFrames();
		for( Int p = 0; p < MATCHCLOCK_PHASES; ++p )
			state.phaseFrames[ p ] = (UnsignedInt)( (UnsignedInt64)SECONDS[ p ] * cycle / DAYNIGHT_CYCLE_SECONDS );
		state.hasCycle = TRUE;
		state.phase = DayNight_phase( frame );
		state.night = DayNight_amount( frame );
		UnsignedInt same = 0, differs = state.phaseFrames[ state.phase ] + 1;
		while( differs - same > 1 )
		{
			const UnsignedInt mid = ( same + differs ) / 2;
			if( mid <= frame && DayNight_phase( frame - mid ) == state.phase )
				same = mid;
			else
				differs = mid;
		}
		state.intoPhase = same;
		return;
	}

	if( TheApocalypseDirector != NULL && TheApocalypseDirector->isActive() )
	{
		UnsignedInt cycle = 0, phaseFrames = 0;
		Apocalypse_phaseAt( frame, &state.phase, &state.intoPhase, &phaseFrames, &cycle );
		for( Int p = 0; p < MATCHCLOCK_PHASES; ++p )
			state.phaseFrames[ p ] = (UnsignedInt)Apocalypse_phaseRules( p ).seconds * (UnsignedInt)LOGICFRAMES_PER_GAME_SECOND;
		state.hasCycle = TRUE;
		state.night = Apocalypse_nightAmount( state.phase, state.intoPhase, state.phaseFrames[ state.phase ] );
		state.nightCount = (Int)cycle + 1;		// the day of a cycle and the night after it share a number
		state.bloodMoon = Apocalypse_isBloodMoon( state.phase, cycle );

		ApocalypseDirector::Outlook next;
		TheApocalypseDirector->getOutlook( &next );
		state.wave = (Int)next.wave + 1;
		state.waveFrames = next.dueFrame > frame ? next.dueFrame - frame : 0;
		for( Int g = 0; g < 32; ++g )
			if( next.gates & ( 1u << g ) )
			{
				if( state.gate < 0 )
					state.gate = g;
				else
					++state.moreGates;
			}
		if( state.gate >= 0 && ( next.gateX != 0.0f || next.gateY != 0.0f ) )
		{
			// the radar's up is the map's +y: 0 north, clockwise in eighths (client only, so the CRT's atan2 is fine)
			const Real degrees = atan2f( next.gateX, next.gateY ) * 180.0f / PI;
			state.gateStep = ( REAL_TO_INT_FLOOR( degrees / 45.0f + 0.5f ) % 8 + 8 ) % 8;
		}
		state.bosses = next.bosses;
		if( next.boss != NULL )
			state.bossName = next.boss->getDisplayName();
	}
}

namespace
{
	/// hud_touch_pc.py's MATCH_CLOCK and MATCH_CLOCK_COMPACT, body dp: the phase's disc and the wave's mark (centres),
	/// the night's badge (centre and radius) at the phase well's top right, the boxes the figures go in right after their
	/// marks, the cycle's channel and the seats' well
	struct PhoneClockRects { Real disc[ 2 ], badge[ 3 ], time[ 4 ], arrow[ 2 ], when[ 4 ], channel[ 4 ], seats[ 4 ]; };
	const PhoneClockRects PHONE_CLOCK = { { 15, 22 }, { 61, 13, 7 }, { 25, 6, 52, 38 }, { 84, 22 }, { 94, 6, 122, 38 },
		{ 7, 43, 77, 56 }, { 81, 42, 121, 57 } };
	const PhoneClockRects PHONE_CLOCK_COMPACT = { { 20, 17 }, { 63, 18, 7 }, { 30, 5, 56, 27 }, { 20, 43 }, { 30, 32, 56, 54 },
		{ 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
	const Real PHONE_GLYPH_DP = 18.0f;				///< CLOCK_GLYPH
	const Real PHONE_BADGE_FACE = 0.74f;			///< BADGE_FACE: the badge's dark face, where its figure goes
	const Real PHONE_RIDE_DP = 15.0f;					///< CLOCK_RIDE
	const Real PHONE_SEAT_DP = 9.0f, PHONE_SEAT_SMALL_DP = 6.0f, PHONE_SEAT_PITCH_DP = 10.0f;	///< CLOCK_SEAT, CLOCK_SEAT_SMALL
	const Color PHONE_INK = GameMakeColor( 8, 8, 10, 255 );
	const Real PHONE_TIME_DP = 13.0f, PHONE_WHEN_DP = 15.0f, PHONE_BADGE_DP = 10.0f, PHONE_TEXT_FLOOR_DP = 10.0f;
	const char *const PHONE_FACE = "Bahnschrift SemiBold Condensed";	///< the phone bar's face (ControlBarLayout.cpp)
	const Color PHONE_GOLD = GameMakeColor( 255, 200, 70, 255 );
	const Color PHONE_BOSS = GameMakeColor( 255, 112, 92, 255 );
	const Color PHONE_FALLEN = GameMakeColor( 52, 50, 50, 255 );
}

/// a figure centred in box in the phone's face, `sizeDp` points a dp, a point smaller at a time to the floor until it fits
static void phoneText( Text which, const UnicodeString &text, const IRegion2D &box, Color ink, Real sizeDp, Real perDp )
{
	DisplayString *&string = s_text[ which ];
	if( string == NULL )
		string = TheDisplayStringManager->newDisplayString();
	const Int floor = max( REAL_TO_INT( PHONE_TEXT_FLOOR_DP * perDp + 0.5f ), 7 );
	Int w = 0, h = 0;
	for( Int points = max( REAL_TO_INT( sizeDp * perDp + 0.5f ), floor ); points >= floor; --points )
	{
		GameFont *font = TheFontLibrary->getFont( PHONE_FACE, points, FALSE );
		if( font == NULL )
			return;
		if( string->getFont() != font )
			string->setFont( font );
		if( string->getText().compare( text ) != 0 )
			string->setText( text );
		string->getSize( &w, &h );
		if( w <= box.width() - 2 )
			break;
	}
	string->draw( box.lo.x + ( box.width() - w ) / 2, box.lo.y + ( box.height() - h ) / 2, ink, DROP );
}

/** The phone's PC layout: the side's own plate hung in the ribbon (HudPhoneRibbonSlot), drawn for its place
	* (hud_touch_pc.py's MatchClock): the sun, moon or Blood Moon with the night's number pinned to it and the time
	* left in the phase; the gate's arrow (the wave's chevrons with no gate, a skull for a boss) and the countdown in
	* gold; on the wide plate the cycle's channel and a lamp a seat under them.  No word: the desktop's plate shrunk to
	* the ribbon wrote its figures 5 dp tall. */
static void drawPhone( const MatchClockState &state )
{
	HudLayoutRects hud;
	TheControlBar->getHudLayoutRects( &hud );
	IRegion2D slot;
	Bool compact = FALSE;
	if( !HudPhoneRibbonSlot( hud, &slot, &compact ) )
		return;
	if( !ControlBar_drawTouchPiece( compact ? "MatchClockCompact" : "MatchClock", slot.lo.x, slot.lo.y ) )
		return;
	s_plate = slot;
	s_drawnFrame = state.matchFrames;
	const PhoneClockRects &L = compact ? PHONE_CLOCK_COMPACT : PHONE_CLOCK;
	const Real perDp = TouchUI_pixelsPerDpOn( TheDisplay->getWidth(), TheDisplay->getHeight() );
	auto X = [ & ]( Real dp ) { return slot.lo.x + REAL_TO_INT_FLOOR( dp * perDp + 0.5f ); };
	auto Y = [ & ]( Real dp ) { return slot.lo.y + REAL_TO_INT_FLOOR( dp * perDp + 0.5f ); };
	auto rect = [ & ]( const Real *r ) { IRegion2D box = { { X( r[ 0 ] ), Y( r[ 1 ] ) }, { X( r[ 2 ] ), Y( r[ 3 ] ) } }; return box; };
	const Int half = REAL_TO_INT_FLOOR( PHONE_GLYPH_DP * perDp / 2.0f + 0.5f );
	auto mark = [ & ]( const char *name, const Real *at ) { ControlBar_drawTouchPiece( name, X( at[ 0 ] ) - half, Y( at[ 1 ] ) - half ); };

	// the phase: its disc, the night's number on the badge, the time left in it
	if( state.hasCycle )
	{
		mark( state.phase == 0 ? "ClockSun" : state.bloodMoon ? "ClockBlood" : "ClockMoon", L.disc );
		if( state.nightCount > 0 )
		{
			const Real *b = L.badge;
			const Real face = b[ 2 ] * PHONE_BADGE_FACE;
			const Real badgeBox[ 4 ] = { b[ 0 ] - face, b[ 1 ] - face, b[ 0 ] + face, b[ 1 ] + face };
			UnicodeString number;
			number.format( u"%d", state.nightCount );
			phoneText( TEXT_NUMBER, number, rect( badgeBox ), state.bloodMoon ? BLOOD_TEXT : WHITE, PHONE_BADGE_DP, perDp );
		}
		const UnsignedInt left = state.phaseFrames[ state.phase ] > state.intoPhase ? state.phaseFrames[ state.phase ] - state.intoPhase : 0;
		phoneText( TEXT_LEFT, clockText( left, state.framesPerSecond ), rect( L.time ), WHITE, PHONE_TIME_DP, perDp );
	}

	// the next wave: where it gathers (or a boss) and when
	if( state.wave > 0 )
	{
		AsciiString arrow;
		arrow.format( "ClockArrow%d", state.gateStep );
		mark( state.bosses > 0 ? "ClockSkull" : state.gate >= 0 ? arrow.str() : "ClockWave", L.arrow );
		phoneText( TEXT_WHEN, clockText( state.waveFrames, state.framesPerSecond ), rect( L.when ), state.bosses > 0 ? PHONE_BOSS : PHONE_GOLD,
			PHONE_WHEN_DP, perDp );
	}
	if( compact )
		return;

	// the cycle: each phase its colour over its share, inked apart, the part gone by darkened, and the phase's own mark
	// in its dark disc riding it at the hour (the mockup's moon on the bar; a bare white tick and edgeless colours read
	// as a fault, review 23-2)
	UnsignedInt cycle = 0, before = 0;
	for( Int p = 0; p < MATCHCLOCK_PHASES; ++p )
	{
		cycle += state.phaseFrames[ p ];
		if( p < state.phase )
			before += state.phaseFrames[ p ];
	}
	const IRegion2D channel = rect( L.channel );
	const Int inset = max( REAL_TO_INT( 2.0f * perDp + 0.5f ), 1 );
	const Int barX = channel.lo.x + inset, barY = channel.lo.y + inset, barW = channel.width() - 2 * inset, barH = channel.height() - 2 * inset;
	if( state.hasCycle && cycle > 0 && barW > 0 && barH > 0 )
	{
		const Int ink = max( REAL_TO_INT( 0.75f * perDp + 0.5f ), 1 );
		Int segmentX = barX;
		UnsignedInt sum = 0;
		for( Int p = 0; p < MATCHCLOCK_PHASES; ++p )
		{
			sum += state.phaseFrames[ p ];
			const Int segmentEnd = barX + (Int)( (UnsignedInt64)barW * sum / cycle );
			if( segmentEnd > segmentX )
				TheDisplay->drawFillRect( segmentX, barY, segmentEnd - segmentX, barH, phaseColor( p, !DayNight_isOn(), state.bloodMoon ) );
			segmentX = segmentEnd;
		}
		const UnsignedInt at = before + min( state.intoPhase, state.phaseFrames[ state.phase ] );
		const Int markX = barX + (Int)( (UnsignedInt64)barW * at / cycle );
		if( markX > barX )
			TheDisplay->drawFillRect( barX, barY, markX - barX, barH, PAST );
		sum = 0;
		for( Int p = 0; p + 1 < MATCHCLOCK_PHASES; ++p )
		{
			sum += state.phaseFrames[ p ];
			TheDisplay->drawFillRect( barX + (Int)( (UnsignedInt64)barW * sum / cycle ) - ink / 2, barY, ink, barH, PHONE_INK );
		}
		TheDisplay->drawOpenRect( barX - ink, barY - ink, barW + 2 * ink, barH + 2 * ink, (Real)ink, PHONE_INK );
		const Int rideHalf = REAL_TO_INT_FLOOR( PHONE_RIDE_DP * perDp / 2.0f + 0.5f );
		const Int rideX = MIN( MAX( markX, channel.lo.x + rideHalf ), channel.hi.x - rideHalf );
		ControlBar_drawTouchPiece( state.phase == 0 ? "ClockRideSun" : state.bloodMoon ? "ClockRideBlood" : "ClockRideMoon",
			rideX - rideHalf, ( channel.lo.y + channel.hi.y ) / 2 - rideHalf );
	}

	// the seats: a lamp each in the player's colour in its dark rim, a fallen seat's dark; past four, two rows of smaller
	// lamps, so eight still stand apart
	if( state.seats > 0 )
	{
		const Real *s = L.seats;
		const Bool rows = state.seats > 4;
		const Int perRow = rows ? ( state.seats + 1 ) / 2 : state.seats;
		const Real pitch = PHONE_SEAT_PITCH_DP, middle = ( s[ 0 ] + s[ 2 ] ) / 2.0f;
		const Real lampDp = rows ? PHONE_SEAT_SMALL_DP : PHONE_SEAT_DP;
		for( Int i = 0; i < state.seats; ++i )
		{
			const Int row = rows ? i / perRow : 0, place = rows ? i % perRow : i;
			const Int inRow = rows ? ( row == 0 ? perRow : state.seats - perRow ) : state.seats;
			const Real cx = middle + pitch * ( place - ( inRow - 1 ) / 2.0f );
			const Real cy = rows ? ( row == 0 ? s[ 1 ] + 0.5f + lampDp / 2.0f : s[ 3 ] - 0.5f - lampDp / 2.0f ) : ( s[ 1 ] + s[ 3 ] ) / 2.0f;
			ControlBar_drawTouchPieceWedge( rows ? "ClockSeatSmall" : "ClockSeat", X( cx ), Y( cy ), 0.0f, 360.0f,
				state.seatAlive[ i ] ? ( state.seatColor[ i ] | 0xFF000000 ) : PHONE_FALLEN );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void MatchClock_draw( const MatchClockState &state, Int /*top*/ )
{
	s_plate.lo.x = s_plate.lo.y = s_plate.hi.x = s_plate.hi.y = 0;
	if( TheControlBar != NULL && TheDisplay != NULL && TheControlBar->isPhoneLayout() )
	{
		drawPhone( state );
		return;
	}
	Real ox, oy, k;
	if( !gaugePlace( &ox, &oy, &k ) )
		return;
	// a length at 1080 in the gauge to the screen, along x and along y
	struct At
	{
		Real o, k;
		Int operator()( Real v ) const { return REAL_TO_INT_FLOOR( o + v * k + 0.5f ); }
	};
	const At X = { ox, k }, Y = { oy, k };
	const Int screenW = (Int)TheDisplay->getWidth(), screenH = (Int)TheDisplay->getHeight();
	if( X( GAUGE_W ) <= 0 || X( 0 ) >= screenW || Y( 0 ) >= screenH )
		return;

	AsciiString gaugeName( "Gauge" );
	gaugeName.concat( gaugeSide() );
	const Image *plate = piece( gaugeName.str() );
	if( plate == NULL )
		return;
	TheDisplay->drawImage( plate, X( 0 ), Y( 0 ), X( GAUGE_W ), Y( GAUGE_H ) );
	s_plate.lo.x = X( PLATE_X0 );
	s_plate.lo.y = Y( PLATE_Y0 );
	s_plate.hi.x = X( PLATE_X1 );
	s_plate.hi.y = Y( PLATE_Y1 );
	s_drawnFrame = state.matchFrames;

	// a mark of that size centred on a point of the gauge
	struct Mark
	{
		static void at( const Image *image, Int cx, Int cy, Int size, Color color = 0xFFFFFFFF )
		{
			if( image != NULL )
				TheDisplay->drawImage( image, cx - size / 2, cy - size / 2, cx - size / 2 + size, cy - size / 2 + size, color );
		}
	};
	// a string with its left edge (align -1), its right edge (1) or its middle (0) on x, its middle on cy
	struct Write
	{
		static Int at( DisplayString *s, Int x, Int cy, Int align, Color color )
		{
			Int w = 0, h = 0;
			s->getSize( &w, &h );
			const Int left = align < 0 ? x : align > 0 ? x - w : x - w / 2;
			s->draw( left, cy - h / 2, color, DROP );
			return w;
		}
	};
	const Int px = max( REAL_TO_INT( k + 0.5f ), 1 );

	// the top well: the day or night with its mark on the left, the time left in the phase on the right in
	// white, the match's time grey before it; the word goes when the three do not fit
	const Int topY = Y( TOP_Y );
	const UnsignedInt left = state.phaseFrames[ state.phase ] > state.intoPhase ? state.phaseFrames[ state.phase ] - state.intoPhase : 0;
	const Int leftW = state.hasCycle ? Write::at( keptString( TEXT_LEFT, clockText( left, state.framesPerSecond ), 16.0f, k ),
		X( 208 ), topY, 1, WHITE ) : 0;
	DisplayString *clock = keptString( TEXT_CLOCK, clockText( state.matchFrames, state.framesPerSecond ), 15.0f, k );
	Int clockW = 0, clockH = 0;
	clock->getSize( &clockW, &clockH );
	const Int clockRight = state.hasCycle ? X( 208 ) - leftW - X( 10 ) + X( 0 ) : X( 208 );
	Write::at( clock, clockRight, topY, 1, GREY );
	if( state.nightCount > 0 )
	{
		const Bool day = state.phase == 0;
		Mark::at( piece( day ? "Sun" : state.bloodMoon ? "BloodMoon" : "Moon" ), X( 33 ), topY, Y( MARK_TOP ) - Y( 0 ) );
		const Int labelX = X( 45 ), room = clockRight - clockW - X( 6 ) + X( 0 ) - labelX;
		DisplayString *label = keptString( TEXT_LABEL, counted( day ? "GUI:ApocalypseHudDay" : "GUI:ApocalypseHudNight", state.nightCount ), 15.0f, k );
		Int w = 0, h = 0;
		label->getSize( &w, &h );
		if( w > room )
		{
			UnicodeString number;
			number.format( u"%d", state.nightCount );
			label = keptString( TEXT_NUMBER, number, 15.0f, k );		// its own string, so neither is set again every frame
		}
		Write::at( label, labelX, topY, -1, state.bloodMoon ? BLOOD_TEXT : WHITE );
	}

	// the channel: each phase its colour over its share of the cycle, the part gone by darkened, the mark at the hour
	UnsignedInt cycle = 0, before = 0;
	for( Int p = 0; p < MATCHCLOCK_PHASES; ++p )
	{
		cycle += state.phaseFrames[ p ];
		if( p < state.phase )
			before += state.phaseFrames[ p ];
	}
	if( state.hasCycle && cycle > 0 )
	{
		const Bool apocalypse = !DayNight_isOn();
		const Int barX = X( CHANNEL_X0 ), barY = Y( CHANNEL_Y0 ), barW = X( CHANNEL_X1 ) - barX, barH = Y( CHANNEL_Y1 ) - barY;
		Int segmentX = barX;
		UnsignedInt sum = 0;
		for( Int p = 0; p < MATCHCLOCK_PHASES; ++p )
		{
			sum += state.phaseFrames[ p ];
			const Int segmentEnd = barX + (Int)( (UnsignedInt64)barW * sum / cycle );
			if( segmentEnd > segmentX )
				TheDisplay->drawFillRect( segmentX, barY, segmentEnd - segmentX, barH, phaseColor( p, apocalypse, state.bloodMoon ) );
			segmentX = segmentEnd;
		}
		const UnsignedInt at = before + min( state.intoPhase, state.phaseFrames[ state.phase ] );
		const Int markX = barX + (Int)( (UnsignedInt64)barW * at / cycle );
		if( markX > barX )
			TheDisplay->drawFillRect( barX, barY, markX - barX, barH, PAST );
		Mark::at( piece( state.bloodMoon ? "BloodMoon" : state.night >= 0.5f ? "Moon" : "Sun" ), markX, barY + barH / 2, Y( MARK_CHANNEL ) - Y( 0 ) );
	}

	// the seats: a lamp each in the player's colour with its glint, a fallen seat's dark and struck
	if( state.seats > 0 )
	{
		const Real pitch = state.seats > 1 ? min( LAMP, ( SEATS_X1 - SEATS_X0 ) / ( state.seats - 1 ) ) : 0.0f;
		const Real first = ( SEATS_X0 + SEATS_X1 ) / 2.0f - pitch * ( state.seats - 1 ) / 2.0f;
		const Int size = max( Y( min( LAMP, max( pitch, 8.0f ) ) ) - Y( 0 ), 4 );
		for( Int s = 0; s < state.seats; ++s )
		{
			const Int cx = X( first + pitch * s ), cy = Y( SEATS_Y );
			if( state.seatAlive[ s ] )
			{
				Mark::at( piece( "Lamp" ), cx, cy, size, state.seatColor[ s ] | 0xFF000000 );
				Mark::at( piece( "LampGlint" ), cx, cy, size );
			}
			else
				Mark::at( piece( "LampOut" ), cx, cy, size );
		}
	}

	// the foot well: the boss lit red, or the gate the next wave gathers at, or the next wave and when
	if( state.wave > 0 )
	{
		const Int footY = Y( ( FOOT_Y0 + FOOT_Y1 ) / 2.0f );
		const Int markSize = Y( SMALL ) - Y( 0 );
		const UnicodeString when = clockText( state.waveFrames, state.framesPerSecond );
		AsciiString arrow;
		arrow.format( "Arrow%d", state.gateStep );
		if( state.bosses > 0 )
		{
			// the skull and the boss's name on the left; on the right the seconds before he comes and, left of
			// them, the gate he comes before, which is the wave's lowest (ApocalypseDirector::sendBosses)
			const Image *alarm = piece( "Alarm" );
			if( alarm != NULL )
				TheDisplay->drawImage( alarm, X( FOOT_X0 ), Y( FOOT_Y0 ), X( FOOT_X1 ), Y( FOOT_Y1 ) );
			Mark::at( piece( "Skull" ), X( 37 ), footY, markSize );
			const UnicodeString name = state.bossName.isEmpty() ? counted( "GUI:ApocalypseHudBosses", state.bosses ) : state.bossName;
			const Int nameRight = X( 50 ) + Write::at( keptString( TEXT_FOOT, name, 14.0f, k ), X( 50 ), footY, -1, BOSS_TEXT );
			Int x = X( 206 ) - Write::at( keptString( TEXT_WHEN, when, 14.0f, k ), X( 206 ), footY, 1, WHITE ) - 8 * px;
			if( state.gate >= 0 )
			{
				UnicodeString gate;
				gate.format( u"%d", state.gate + 1 );
				DisplayString *number = keptString( TEXT_GATE, gate, 14.0f, k );
				Int w = 0, h = 0;
				number->getSize( &w, &h );
				if( x - w - 3 * px - markSize >= nameRight + 4 * px )
				{
					Write::at( number, x, footY, 1, GATE_TEXT );
					Mark::at( piece( arrow.str() ), x - w - 3 * px - markSize / 2, footY, markSize );
				}
			}
		}
		else if( state.gate >= 0 )
		{
			Mark::at( piece( arrow.str() ), X( 37 ), footY, markSize );
			UnicodeString word = counted( "GUI:ApocalypseHudGate", state.gate + 1 );
			if( state.moreGates > 0 )
			{
				UnicodeString more;
				more.format( u" +%d", state.moreGates );
				word.concat( more );
			}
			Write::at( keptString( TEXT_FOOT, word, 15.0f, k ), X( 50 ), footY, -1, GATE_TEXT );
			Write::at( keptString( TEXT_WHEN, when, 15.0f, k ), X( 206 ), footY, 1, WHITE );
		}
		else
		{
			Write::at( keptString( TEXT_FOOT, counted( "GUI:ApocalypseHudWave", state.wave ), 15.0f, k ), X( 30 ), footY, -1, GREY );
			Write::at( keptString( TEXT_WHEN, when, 15.0f, k ), X( 206 ), footY, 1, GREY );
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool MatchClock_press( const ICoord2D *mouse )
{
	if( mouse == NULL || !MatchClock_wanted() || s_plate.hi.x <= s_plate.lo.x || TheGameLogic->getFrame() > s_drawnFrame + 1 )
		return FALSE;
	return mouse->x >= s_plate.lo.x && mouse->x < s_plate.hi.x && mouse->y >= s_plate.lo.y && mouse->y < s_plate.hi.y;
}
