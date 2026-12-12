// The group panel (GroupPanel.h), as the owner picked it from the hud-artist's mockups on 2026-11-09
// (experiments/group-panel/mockups: list A2+, tray A2).
//
// On the left, the production tray's own body against the screen's left edge, one cell for every
// hotkey squad the local player has made, top to bottom in key order: the squad's most numerous unit
// as its picture in the build buttons' blue rim, a keycap with the squad's key over the picture's top
// left corner (pressed and lit while the squad is the one the tray is up for), "xN" in its bottom
// right, a soft "+N" in its top right for the units still being built for it or walking to it, and
// the squad's health in the power bar's colours along the cell's foot.  A squad whose units shot or
// were hit in the last few seconds has its picture blink red inside the rim, a translucent fill.  The
// Red Alert style layout and Classic have neither the list nor the tray; the squads' keys work there.
//
// On the right, while a squad picked by its number is still the selection and has no building in
// it, a tray between the superweapons and the general's powers: the powers tray's own stepped body
// at its own size, as the general's powers beside it (four buttons a row, flush right, a short last
// row stepping in at the foot) holding one build button for every unit any of the player's factories
// offers, whose units come out into that squad and into the selection while the squad is still it.
// Over it a ledge (<S>ProBuildLedge) as wide as the body, its point hanging off the body's left side
// with the fold button on it (<S>ProBuildFold, in <S>ProBuildUnfold); the ledge's right end carries
// the squad's keycap and "xN", and the run before it "+N in production" for the units still in the
// factories for that squad.  Ledge and body are a drawer that starts in, with the point and a stretch
// of the run left at the screen's edge as a notch, "+N" on it; a click anywhere on the notch slides
// the drawer out on the wall clock, a second one back in.  A piece the sheet does not have yet is
// drawn as a flat fill.
//
// Thread: LOGIC-THREAD.md.  Everything here that reads the logic runs at the render's sync point:
// GroupPanel_draw from InGameUI::postDraw, which W3DInGameUI::recordDraw runs before the overlap
// window opens with the drawing recorded for the render to replay, and the clicks on the input path,
// which runs at the sync point too.  The build buttons are windows whose state is set there and only
// drawn inside the window.  Squad members are read through Squad::getObjectIDs and findObjectByID,
// never getLiveObjects or getAllObjects: those prune the logic's list, and doing it on one machine
// only would make the squads differ between machines.  The combat blink is the one part worked out
// inside the window, from the wall clock alone, so a picture drawn again beside the tick keeps it
// moving.
//
// The stepped tray drawing, radarFrameTop and controlBarTop are copies of InGameUI.cpp's statics
// (drawHudTray and the rest).
// ponytail: copies, not shared; fold them into one header when InGameUI.cpp is free to change.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/GroupPanel.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GameCommon.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/OptionsCatalog.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Color.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarKeyGrid.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Squad.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "Lib/Clock.h"

#include <algorithm>
#include <string.h>
#include <vector>

namespace
{
	// Lengths in pixels at 1080 from experiments/group-panel/pieces.md, put through the screen's height
	// (and the list's shrink).  Where a piece of the sheet exists its own size wins over these.
	const Real LIST_CELL_W		= 77.0f;	///< a squad's cell: the tray's cell piece drawn 77 by 59
	const Real LIST_CELL_H		= 59.0f;
	const Real LIST_EDGE_W		= 8.0f;		///< the tray's edges, when the scheme has no tray
	const Real LIST_FOOT_H		= 7.0f;
	const Real LIST_CLEARANCE	= 6.0f;		///< kept clear over the production list's "+N" tab
	const Real PIC_X					= 3.0f;		///< the picture, cell-local 3,4 to 74,51
	const Real PIC_Y					= 4.0f;
	const Real PIC_W					= 71.0f;
	const Real PIC_H					= 47.0f;
	const Real KEYCAP_X				= 1.0f;		///< the key, picture-local
	const Real KEYCAP_Y				= 1.0f;
	const Real KEYCAP_W				= 20.0f;
	const Real KEYCAP_H				= 18.0f;
	const Real HEALTH_Y				= 52.0f;	///< the health bar, cell-local, as wide as the picture
	const Real HEALTH_H				= 4.0f;
	const Real KEY_POINTS			= 9.0f;		///< the key's digit, about 12 px
	const Real CHIP_POINTS		= 9.0f;		///< "xN" and "+N" on the pictures, and the ledge's "xN"
	const Real TRAINING_POINTS	= 10.0f;	///< the ledge's "+N in production", about 14 px
	const Real TRAINING_MARGIN	= 14.0f;	///< kept clear between it and R's well or the screen's edge

	const Real TRAY_SCALE			= 1.0f;		///< the powers tray's pieces at their own size: 80x70 cells (1.2 before 2026-11-18)
	const Real TRAY_MIN_SCALE	= 0.72f;	///< as far as a tray too tall for its room shrinks, the old 1.2 times 0.6
	const Real CELL_W					= 80.0f;	///< when the scheme has no tray
	const Real CELL_H					= 70.0f;
	const Real BUTTON_INSET_X	= 3.0f;		///< a 90x72 build button inside its cell
	const Real BUTTON_INSET_Y	= 6.0f;
	const Real LEDGE_LENGTH		= 292.0f;	///< L, the run, R: 1628..1920 in the mockup
	const Real LEDGE_H				= 44.0f;	///< the plate's 40 rows and its 4-row shadow
	const Real LEDGE_L_W			= 92.0f;
	const Real LEDGE_R_W			= 64.0f;
	const Real LEDGE_BODY_Y		= 36.0f;	///< the body's top edge starts here, under the ledge's foot
	const Real FOLD_X					= 6.0f;		///< the fold button's face, L-local, on the plate's 40 rows
	const Real FOLD_Y					= 2.0f;
	const Real FOLD_W					= 28.0f;	///< the face's art, drawn FOLD_SCALE times: 36 square
	const Real FOLD_SCALE			= 1.3f;
	const Real NOTCH_RUN			= 52.0f;	///< the run past the point that stays out with the drawer in and takes the fold click with it; room for "+NN" off the edge
	const Real LEDGE_KEY_X		= 7.0f;		///< the key in R's well, R-local
	const Real LEDGE_KEY_Y		= 11.0f;
	const Real LEDGE_COUNT_X	= 31.0f;	///< "xN" left-aligned from here, R-local, centred on LEDGE_COUNT_Y
	const Real LEDGE_COUNT_Y	= 20.0f;
	/// the tray's slide out from the edge or back, on the wall clock
	const UnsignedInt SLIDE_MS	= 220;

	const Real PRODUCTION_ROOM	= 39.0f;	///< the production list's row over the radar, at 800x600 (InGameUI.cpp)
	const Real PRODUCTION_LIFT	= 2.0f;
	const Real PRODUCTION_TAB_H	= 28.0f;	///< its "+N" tab, at 1080
	const Real FLOOR_GAP			= 8.0f;		///< kept clear over the general's powers, at 800x600

	enum
	{
		TRAY_COLUMNS			= 4,		///< the tray's width in buttons, widened only when its rows would not fit
		TRAY_MAX_COLUMNS	= 6,
		MAX_BUTTONS				= 40,		///< build buttons the tray holds
	};

	/// how long a squad picked by its key keeps the tray open before its selection is checked against
	/// it: a squad a key made a moment ago reaches the logic a frame, or a network delay, later
	const UnsignedInt CHOSEN_GRACE = LOGICFRAMES_PER_SECOND;

	/// a squad is fighting while one of its units fired or was hit this recently
	const UnsignedInt COMBAT_WINDOW = 3 * LOGICFRAMES_PER_SECOND;
	/// a fighting squad's cell is red this long, then plain this long, on the wall clock, so it keeps
	/// blinking while paused
	const UnsignedInt COMBAT_BLINK_MS = 400;

	/// the rows in key order, 1 to 9 and then 0
	const Int KEY_ORDER[ NUM_HOTKEY_SQUADS ] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 0 };

	// flat stand-ins until the sheet has the pieces, and what no piece draws
	const Color STEEL					= GameMakeColor( 44, 52, 60, 240 );
	const Color STEEL_LIT			= GameMakeColor( 140, 152, 166, 255 );
	const Color KEYLINE				= GameMakeColor( 5, 7, 9, 255 );
	const Color WELL					= GameMakeColor( 6, 8, 10, 255 );
	const Color KEY_FACE			= GameMakeColor( 20, 26, 32, 255 );
	const Color KEY_FACE_LIT	= GameMakeColor( 70, 92, 150, 255 );
	const Color FOLD_FACE			= GameMakeColor( 40, 120, 92, 255 );
	const Color FOLD_GLYPH		= GameMakeColor( 14, 40, 32, 255 );
	const Color KEY_DIGIT			= GameMakeColor( 255, 210, 60, 255 );	///< the bar's hotkey letters' yellow
	const Color KEY_DIGIT_LIT	= GameMakeColor( 8, 14, 30, 255 );		///< dark on the pressed, lit key
	const Color HEALTH_TRACK	= GameMakeColor( 4, 8, 10, 255 );
	const Color COMBAT_FILL		= GameMakeColor( 225, 20, 10, 120 );	///< over a fighting squad's picture, on its blink
	const Color CHIP_TEXT			= GameMakeColor( 255, 255, 255, 255 );
	const Color SOFT_TEXT			= GameMakeColor( 165, 172, 180, 255 );

	enum { STATE_UP, STATE_HOVER, STATE_PUSHED, STATE_COUNT };

	/// the side's pieces, looked up once a prefix
	struct Pieces
	{
		AsciiString prefix;
		const Image *edgeRight, *cornerTopRight, *cornerBottomRight;	///< the production tray's, <S>ProTray*
		const Image *key, *keyPressed;
		const Image *ledgeL, *ledgeT, *ledgeR;
		const Image *ledgeLFolded;	///< L with its chevrons pointing out, for the tray in; only a sheet whose L has them
		const Image *fold[ STATE_COUNT ], *unfold[ STATE_COUNT ];
		const Image *stepDown;	///< <S>ProTrayStepDown, the tray's short row
	};

	/// the powers tray's outline, as InGameUI.cpp's HudTray
	struct Tray
	{
		const Image *cell, *open, *foot, *uncovered, *cornerFoot, *cornerUncovered, *step;
		Int openW, footH, uncoveredH;
	};

	struct SquadRow
	{
		Int squad;
		const ThingTemplate *main;	///< the most numerous unit type, the squad's picture
		Int members;
		Real health, maxHealth;
		Int coming;									///< Player::countGroupReinforcements
		Int training;								///< of those, the ones still in a factory's queue (countTraining)
		Bool fighting;							///< a member fired or was hit inside COMBAT_WINDOW
		Bool structure;							///< a building is in it: no build tray for it
		IRegion2D box;							///< the row, set by the draw, taken by a click
	};

	typedef GroupPanelBuildable Buildable;

	Pieces s_pieces;
	SquadRow s_rows[ NUM_HOTKEY_SQUADS ];
	Int s_rowCount = 0;
	Int s_rowsBoxed = 0;					///< rows the last draw put a box on
	IRegion2D s_listBox;					///< the whole box, so a click between rows stays off the ground
	std::vector< Buildable > s_buildables;
	Bool s_gathered = FALSE;
	UnsignedInt s_gatherFrame = 0;
	Player *s_gatherPlayer = NULL;

	Int s_chosenSquad = -1;				///< the squad a number key picked, -1 once the selection left it
	UnsignedInt s_chosenFrame = 0;
	Int s_shownSquad = -1;				///< the squad the tray is up for
	Bool s_trayOpen = FALSE;			///< out or in, the notch's toggle; the match remembers it
	Real s_slide = 0.0f;					///< 0 in against the edge, 1 out, on its way between
	UnsignedInt s_slideMs = 0;		///< the wall clock at the last step of the slide
	Bool s_ledgeShown = FALSE;
	IRegion2D s_ledgeBox;					///< the whole ledge, point included
	IRegion2D s_foldBox;					///< the point, the notch left showing at the edge when the tray is in
	Int s_trayEdge = 0;						///< trayRightEdge at the last draw: the drawer is cut there

	Int s_seenSquad = -1;					///< the squad s_seenMembers belongs to
	std::vector< ObjectID > s_seenMembers;	///< its members at the last draw, so a newcomer stands out

	GameWindow *s_panel = NULL;
	GameWindow *s_buttons[ MAX_BUTTONS ];

	DisplayString *s_keyText[ NUM_HOTKEY_SQUADS ];
	DisplayString *s_sizeText[ NUM_HOTKEY_SQUADS ];
	DisplayString *s_comingText[ NUM_HOTKEY_SQUADS ];
	DisplayString *s_ledgeKeyText = NULL;
	DisplayString *s_ledgeSizeText = NULL;
	DisplayString *s_ledgeTrainingText = NULL;		///< "+N in production", GUI:GroupTrayTraining
	DisplayString *s_ledgeTrainingShort = NULL;		///< "+N", where the long one does not fit
}

//-------------------------------------------------------------------------------------------------
/** An 800x600 length at the command bar's scale, InGameUI.cpp's stripPixels. */
//-------------------------------------------------------------------------------------------------
static Int stripPixels( Real nominal )
{
	return REAL_TO_INT_CEIL( nominal * ControlBarHudPageScale() );
}

/// a length at 1080 on this screen, times `scale`; never under `least`
static Int px( Real at1080, Real scale = 1.0f, Int least = 1 )
{
	return max( REAL_TO_INT( at1080 * scale * TheDisplay->getHeight() / 1080.0f + 0.5f ), least );
}

/// an image's own width or height at 1080 on this screen, times `scale`, or `standIn` without one
static Int pieceW( const Image *image, Real standIn, Real scale = 1.0f )
{
	return px( image != NULL ? (Real)image->getImageWidth() : standIn, scale );
}

static Int pieceH( const Image *image, Real standIn, Real scale = 1.0f )
{
	return px( image != NULL ? (Real)image->getImageHeight() : standIn, scale );
}

//-------------------------------------------------------------------------------------------------
/** The side's prefix for the "Pro" pieces, the one the scheme's power tray was found under
	* (ControlBarProReforged.ini's PowerTrayImage, "AmericaProTray"): the bar's own pick for this
	* player's template.  With no tray, the side's name as InGameUI.cpp's hudCellStyle reads it. */
//-------------------------------------------------------------------------------------------------
static AsciiString sidePrefix( void )
{
	const Image *const *tray = TheControlBar->getControlBarSchemeManager()->getPowerTray();
	if( tray != NULL && tray[ ControlBarScheme::TRAY_CELL ] != NULL )
	{
		const AsciiString name = tray[ ControlBarScheme::TRAY_CELL ]->getName();
		const char *at = strstr( name.str(), "ProTray" );
		if( at != NULL && at > name.str() )
		{
			char prefix[ 64 ];
			const size_t length = min( (size_t)( at - name.str() ), sizeof( prefix ) - 1 );
			memcpy( prefix, name.str(), length );
			prefix[ length ] = 0;
			return AsciiString( prefix );
		}
	}

	const AsciiString side = ThePlayerList->getLocalPlayer()->getSide();
	if( side.startsWith( "China" ) || side.startsWith( "Boss" ) )
		return AsciiString( "China" );
	if( side.startsWith( "GLA" ) )
		return AsciiString( "Gla" );
	return AsciiString( "America" );
}

static const Image *findPiece( const AsciiString &prefix, const char *piece )
{
	AsciiString name;
	name.format( "%s%s", prefix.str(), piece );
	return TheMappedImageCollection->findImageByName( name );
}

static const Pieces &pieces( void )
{
	const AsciiString prefix = sidePrefix();
	if( s_pieces.prefix == prefix && s_pieces.prefix.isNotEmpty() )
		return s_pieces;

	static const char *const STATES[ STATE_COUNT ] = { "", "H", "P" };
	s_pieces.prefix = prefix;
	AsciiString name;
	s_pieces.edgeRight = findPiece( prefix, "ProTrayEdgeRight" );
	s_pieces.cornerTopRight = findPiece( prefix, "ProTrayCornerTopRight" );
	s_pieces.cornerBottomRight = findPiece( prefix, "ProTrayCornerBottomRight" );
	s_pieces.key = findPiece( prefix, "ProSquadKey" );
	s_pieces.keyPressed = findPiece( prefix, "ProSquadKeyP" );
	s_pieces.ledgeL = findPiece( prefix, "ProBuildLedgeL" );
	s_pieces.ledgeT = findPiece( prefix, "ProBuildLedgeT" );
	s_pieces.ledgeR = findPiece( prefix, "ProBuildLedgeR" );
	s_pieces.ledgeLFolded = findPiece( prefix, "ProBuildLedgeLFolded" );
	for( Int i = 0; i < STATE_COUNT; i++ )
	{
		name.format( "ProBuildFold%s", STATES[ i ] );
		s_pieces.fold[ i ] = findPiece( prefix, name.str() );
		name.format( "ProBuildUnfold%s", STATES[ i ] );
		s_pieces.unfold[ i ] = findPiece( prefix, name.str() );
	}
	s_pieces.stepDown = findPiece( prefix, "ProTrayStepDown" );
	return s_pieces;
}

//-------------------------------------------------------------------------------------------------
// Drawing helpers.  A missing piece is a flat fill, so the panel runs before its art lands.
//-------------------------------------------------------------------------------------------------
static void drawPiece( const Image *image, Int lx, Int ly, Int hx, Int hy )
{
	if( image != NULL && hx > lx && hy > ly )
		TheDisplay->drawImage( image, lx, ly, hx, hy );
}

static void drawSteel( const IRegion2D &r )
{
	const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y;
	if( w <= 2 || h <= 2 )
		return;
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, w, h, STEEL );
	TheDisplay->drawFillRect( r.lo.x + 1, r.lo.y + 1, w - 2, 1, STEEL_LIT );
	TheDisplay->drawOpenRect( r.lo.x, r.lo.y, w, h, 1.0f, KEYLINE );
}

static void drawWell( const IRegion2D &r )
{
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, WELL );
}

/// `draw` run where the picture is drawn: recorded as one call while the sync point records, so what
/// it works out from the wall clock is worked out again by every replay
static void atDrawTime( const std::function<void()> &draw )
{
	if( TheDisplay->isRecording() )
		TheDisplay->record( draw );
	else
		draw();
}


//-------------------------------------------------------------------------------------------------
/** InGameUI.cpp's drawHudTray: cell i is row i / columns, place i % columns in from the screen edge;
	* `openSide` +1 puts the open side on the right, `footSide` +1 puts row 0's outer edge below. */
//-------------------------------------------------------------------------------------------------
static void drawStepTray( const Tray &tray, const IRegion2D *cells, Int count, Int columns, Int openSide, Int footSide )
{
	if( tray.cell == NULL || count == 0 )
		return;

	const Int rows = ( count + columns - 1 ) / columns;
	auto rowLength = [ & ]( Int row ) { return row >= 0 && row < rows ? min( columns, count - row * columns ) : 0; };

	for( Int each = 0; each < count; each++ )
	{
		const IRegion2D &c = cells[ each ];
		const Int row = each / columns, place = each % columns;
		const Bool innermost = place == rowLength( row ) - 1;
		const Bool covered = place < rowLength( row + 1 );
		const Bool stepHere = innermost && row > 0 && place + 1 < rowLength( row - 1 );
		const Bool stepBeside = !covered && place > 0 && place - 1 < rowLength( row + 1 );

		const Int openLo = openSide > 0 ? c.hi.x : c.lo.x - tray.openW;
		const Int openHi = openLo + tray.openW;
		const Int footLo = footSide > 0 ? c.hi.y : c.lo.y - tray.footH;
		const Int footHi = footLo + tray.footH;
		const Int farLo = footSide > 0 ? c.lo.y - tray.uncoveredH : c.hi.y;
		const Int farHi = farLo + tray.uncoveredH;
		const Int stepLo = footSide > 0 ? c.hi.y - tray.uncoveredH : c.lo.y;
		const Int stepHi = stepLo + tray.uncoveredH;
		const Int notch = stepHere ? tray.uncoveredH : 0;
		const Int shorten = stepBeside ? tray.openW : 0;

		drawPiece( tray.cell, c.lo.x, c.lo.y, c.hi.x, c.hi.y );
		if( !covered )
			drawPiece( tray.uncovered, c.lo.x + ( openSide > 0 ? shorten : 0 ), farLo, c.hi.x - ( openSide > 0 ? 0 : shorten ), farHi );
		if( innermost )
		{
			drawPiece( tray.open, openLo, c.lo.y + ( footSide > 0 ? 0 : notch ), openHi, c.hi.y - ( footSide > 0 ? notch : 0 ) );
			if( stepHere )
				drawPiece( tray.step, openLo, stepLo, openHi, stepHi );
			if( !covered )
				drawPiece( tray.cornerUncovered, openLo, farLo, openHi, farHi );
		}
		if( row == 0 )
		{
			drawPiece( tray.foot, c.lo.x, footLo, c.hi.x, footHi );
			if( innermost )
				drawPiece( tray.cornerFoot, openLo, footLo, openHi, footHi );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Where one of the command bar's pieces starts on screen, or the screen's foot while the bar is
	* hidden (InGameUI.cpp's controlBarTop, for any piece). */
//-------------------------------------------------------------------------------------------------
static Int controlBarTop( Int panel )
{
	static NameKeyType controlBarKey = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ControlBarParent" );
	GameWindow *bar = TheWindowManager->winGetWindowFromId( NULL, controlBarKey );
	if( bar == NULL || bar->winIsHidden() )
		return (Int)TheDisplay->getHeight();

	ICoord2D barPos;
	bar->winGetScreenPosition( &barPos.x, &barPos.y );
	return TheControlBar->getPanelRect( panel )->lo.y + barPos.y - TheControlBar->getPanelOrigin()->y;
}

/// the top of the radar's frame, InGameUI.cpp's radarFrameTop (the Classic bar's; the sidebar layout's
/// list stands on the world's right instead, drawList)
static Int radarFrameTop( void )
{
	static NameKeyType radarKey = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:LeftHUD" );
	const Int barTop = controlBarTop( ControlBar::CB_PANEL_LEFT );
	const Image *const *frame = TheControlBar->getControlBarSchemeManager()->getRadarFrame();
	GameWindow *radar = TheWindowManager->winGetWindowFromId( NULL, radarKey );
	if( radar == NULL || radar->winIsHidden() || barTop >= (Int)TheDisplay->getHeight() )
		return barTop;
	if( frame == NULL )
		return TheControlBar->getControlBarSchemeManager()->radarArtTop( barTop );

	IRegion2D inner, outer;
	radar->winGetScreenPosition( &inner.lo.x, &inner.lo.y );
	radar->winGetSize( &inner.hi.x, &inner.hi.y );
	inner.hi.x += inner.lo.x;
	inner.hi.y += inner.lo.y;
	ControlBarSchemeManager::radarFrameRect( frame, inner, &outer );
	return outer.lo.y;
}

//-------------------------------------------------------------------------------------------------
/** `each` for every general's power slot window showing, its tray's frame included. */
//-------------------------------------------------------------------------------------------------
static void forEachPowerSlot( const std::function<void( GameWindow * )> &each )
{
	// the shortcut layout is the player template's; its slot windows are found by name once a layout
	static AsciiString keyedLayout;
	static NameKeyType barKey = NAMEKEY_INVALID;
	static NameKeyType slotKeys[ MAX_SPECIAL_POWER_SHORTCUTS ];
	static Int slotCount = 0;
	const PlayerTemplate *pt = ThePlayerList->getLocalPlayer()->getPlayerTemplate();
	if( pt == NULL || pt->getSpecialPowerShortcutWinName().isEmpty() )
		return;
	if( keyedLayout != pt->getSpecialPowerShortcutWinName() )
	{
		keyedLayout = pt->getSpecialPowerShortcutWinName();
		AsciiString name;
		name.format( "%s:GenPowersShortcutBarParent", keyedLayout.str() );
		barKey = TheNameKeyGenerator->nameToKey( name );
		slotCount = min( pt->getSpecialPowerShortcutButtonCount(), (Int)MAX_SPECIAL_POWER_SHORTCUTS );
		for( Int i = 0; i < slotCount; i++ )
		{
			name.format( "%s:ButtonParent%d", keyedLayout.str(), i + 1 );
			slotKeys[ i ] = TheNameKeyGenerator->nameToKey( name );
		}
	}
	GameWindow *bar = TheWindowManager->winGetWindowFromId( NULL, barKey );
	if( bar == NULL || bar->winIsHidden() )
		return;
	for( Int i = 0; i < slotCount; i++ )
	{
		GameWindow *slot = TheWindowManager->winGetWindowFromId( bar, slotKeys[ i ] );
		if( slot != NULL && !slot->winIsHidden() )
			each( slot );
	}
}

//-------------------------------------------------------------------------------------------------
/** How far down the right edge the tray may reach: the highest of the general's powers showing
	* (their stepped tray's frame stands a little above the buttons), the general's tab, and the
	* bar's right hand piece. */
//-------------------------------------------------------------------------------------------------
static Int rightTrayFloor( void )
{
	Int floor = controlBarTop( ControlBar::CB_PANEL_RIGHT );
	auto standOn = [ &floor ]( GameWindow *win )
	{
		if( win == NULL || win->winIsHidden() )
			return;
		ICoord2D at;
		win->winGetScreenPosition( &at.x, &at.y );
		floor = min( floor, at.y - stripPixels( FLOOR_GAP ) );
	};

	static NameKeyType generalKey = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ButtonGeneral" );
	standOn( TheWindowManager->winGetWindowFromId( NULL, generalKey ) );
	forEachPowerSlot( standOn );
	return floor;
}

//-------------------------------------------------------------------------------------------------
/** The edge the build tray stands on: the HUD area's right (HudWidth).  Nothing of the drawer shows
	* past it.  The Red Alert style sidebar has no panel (GroupPanel_draw). */
//-------------------------------------------------------------------------------------------------
static void hudRects( HudLayoutRects *r )
{
	HudLayoutForScreen( (Int)TheDisplay->getWidth(), (Int)TheDisplay->getHeight(),
		HUD_LAYOUT_CLASSIC, TheGlobalData->m_hudWidth, r );
}

static Int trayRightEdge( void )
{
	HudLayoutRects r;
	hudRects( &r );
	return r.play.hi.x;
}

//-------------------------------------------------------------------------------------------------
/** A kept string set to `text` in Arial bold at `points`, laid out again only when either changed. */
//-------------------------------------------------------------------------------------------------
static DisplayString *keptString( DisplayString *&string, const UnicodeString &text, Int points )
{
	if( string == NULL )
		string = TheDisplayStringManager->newDisplayString();
	GameFont *font = TheFontLibrary->getFont( "Arial", max( points, 6 ), TRUE );
	if( string->getFont() != font )
		string->setFont( font );
	if( string->getText().compare( text ) != 0 )
		string->setText( text );
	return string;
}

static const Image *pictureOf( const ThingTemplate *thing )
{
	if( thing == NULL )
		return NULL;
	return thing->getButtonImage() ? thing->getButtonImage() : thing->getSelectedPortraitImage();
}

/// a keycap with the squad's key on it at `r`, pressed and lit for the squad the tray is up for
static void drawKeycap( const IRegion2D &r, DisplayString *digit, Bool pressed )
{
	const Pieces &p = pieces();
	const Image *cap = pressed && p.keyPressed != NULL ? p.keyPressed : p.key;
	if( cap != NULL )
		drawPiece( cap, r.lo.x, r.lo.y, r.hi.x, r.hi.y );
	else
	{
		TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, pressed ? KEY_FACE_LIT : KEY_FACE );
		TheDisplay->drawOpenRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, 1.0f, STEEL_LIT );
	}
	TheDisplay->flushBatch2D();

	// yellow with a black shadow at rest, as the bar's build-button letters; dark, no shadow and a pixel
	// right and down on the pressed key
	Int width = 0, height = 0;
	digit->getSize( &width, &height );
	const Int x = ( r.lo.x + r.hi.x - width ) / 2 + ( pressed ? 1 : 0 );
	const Int y = ( r.lo.y + r.hi.y - height ) / 2 + ( pressed ? 1 : 0 );
	if( pressed )
		digit->draw( x, y, KEY_DIGIT_LIT, KEY_DIGIT_LIT, 0, 0 );
	else
		digit->draw( x, y, KEY_DIGIT, GameMakeColor( 0, 0, 0, 255 ) );
}

//-------------------------------------------------------------------------------------------------
/** The units in `obj`'s queue that MSG_QUEUE_UNIT_FOR_GROUP sent to a squad, added to that squad's
	* count: the queued half of Player::countGroupReinforcements, without the ones walking.
	* ponytail: a copy of Player.cpp's countQueuedForSquad, kept here so no logic file changes for a
	* readout; fold the two together when Player.cpp is touched anyway. */
//-------------------------------------------------------------------------------------------------
static void countTraining( Object *obj, void *userData )
{
	Int *training = (Int *)userData;
	const ProductionUpdateInterface *pu = obj->getProductionUpdateInterface();
	if( pu == NULL )
		return;
	// this seat's squads only: a shared Player's other seats tag theirs past it (Player::squadTag)
	const Int firstTag = Player::squadTag( ThePlayerList->getLocalSeat(), 0 );
	for( const ProductionEntry *p = pu->firstProduction(); p; p = pu->nextProduction( p ) )
	{
		const Int hotkey = p->getReinforcementSquad() - firstTag;
		if( p->getProductionType() == PRODUCTION_UNIT && isValidHotkeySquadIndex( hotkey ) )
			training[ hotkey ] += p->getProductionQuantityRemaining();
	}
}

//-------------------------------------------------------------------------------------------------
/** Each squad's live members, its main type and health, read from the logic's own list. */
//-------------------------------------------------------------------------------------------------
static void gatherSquads( Player *player )
{
	s_rowCount = 0;
	std::vector< std::pair< const ThingTemplate *, Int > > types;
	Int training[ NUM_HOTKEY_SQUADS ] = { 0 };
	player->iterateObjects( countTraining, training );

	// a frame inside the combat window; a weapon that never fired says 0, a body never hit the future
	const UnsignedInt now = TheGameLogic->getFrame();
	auto recent = [ now ]( UnsignedInt at ) { return at != 0 && at <= now && now - at < COMBAT_WINDOW; };
	for( Int k = 0; k < NUM_HOTKEY_SQUADS; k++ )
	{
		const Int squad = KEY_ORDER[ k ];
		const Squad *members = player->getHotkeySquad( squad, ThePlayerList->getLocalSeat() );
		if( members == NULL )
			continue;

		SquadRow row;
		row.squad = squad;
		row.main = NULL;
		row.members = 0;
		row.health = 0.0f;
		row.maxHealth = 0.0f;
		row.coming = 0;
		row.training = training[ squad ];
		row.fighting = FALSE;
		row.structure = FALSE;
		row.box.lo.x = row.box.lo.y = row.box.hi.x = row.box.hi.y = 0;

		types.clear();
		const VecObjectID &ids = members->getObjectIDs();
		for( VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it )
		{
			const Object *obj = TheGameLogic->findObjectByID( *it );
			if( obj == NULL || obj->isEffectivelyDead() )
				continue;
			if( obj->isKindOf( KINDOF_STRUCTURE ) )
				row.structure = TRUE;
			// one on its way from the factory is the row's "+N", not one of its members yet
			if( obj->getReinforcementSquad() >= 0 )
				continue;

			row.members++;
			const ThingTemplate *thing = obj->getTemplate();
			size_t at = 0;
			while( at < types.size() && types[ at ].first != thing )
				at++;
			if( at == types.size() )
				types.push_back( std::make_pair( thing, 0 ) );
			types[ at ].second++;

			const BodyModuleInterface *body = obj->getBodyModule();
			if( body != NULL )
			{
				row.health += body->getHealth();
				row.maxHealth += body->getMaxHealth();
			}
			if( !row.fighting )
				row.fighting = recent( obj->getLastShotFiredFrame() ) || ( body != NULL && recent( body->getLastDamageTimestamp() ) );
		}
		// a squad with nobody left standing is not listed
		if( row.members == 0 )
			continue;

		// the most numerous type, the one that joined first on a tie
		Int best = 0;
		for( size_t t = 0; t < types.size(); t++ )
			if( types[ t ].second > best )
			{
				best = types[ t ].second;
				row.main = types[ t ].first;
			}
		row.coming = player->countGroupReinforcements( Player::squadTag( ThePlayerList->getLocalSeat(), squad ) );
		s_rows[ s_rowCount++ ] = row;
	}
}

//-------------------------------------------------------------------------------------------------
Bool GroupPanel_isPlayerBuildButton( Int commandType, UnsignedInt options, Bool onBar )
{
	return commandType == GUI_COMMAND_UNIT_BUILD && onBar && !BitTest( options, SCRIPT_ONLY );
}

/// slot i of a factory's set as its bar has it: a unit build button the player can see there
static Bool GroupPanel_isPlayerBuildSlot( const CommandButton *button, Int i )
{
	return button != NULL && GroupPanel_isPlayerBuildButton( button->getCommandType(), button->getOptions(),
		TheControlBar->hasCommandWindow( i ) );
}

//-------------------------------------------------------------------------------------------------
/** One unit type per entry for every unit build button any of the player's finished factories
	* carries, with the best availability the command bar would give it on any of them. */
//-------------------------------------------------------------------------------------------------
Bool GroupPanel_isSameBuild( const CommandButton *a, const CommandButton *b )
{
	const ThingTemplate *ta = a ? a->getThingTemplate() : NULL;
	const ThingTemplate *tb = b ? b->getThingTemplate() : NULL;
	if( ta == NULL || tb == NULL )
		return FALSE;
	if( ta->isEquivalentTo( tb ) )
		return TRUE;
	// the generals' copies are whole objects of their own (Lazr_AmericaVehicleHumvee) that keep the
	// original's name and picture (OBJECT:Humvee, SAHummer); a unit of their own has its own name
	// (OBJECT:Lazr_Tank), and another side's namesake its own picture (SACWeaponsfact, SNWarFact)
	return !ta->getDisplayName().isEmpty() && ta->getDisplayName() == tb->getDisplayName()
		&& a->getButtonImage() != NULL && a->getButtonImage() == b->getButtonImage();
}

Bool GroupPanel_isOwnSide( const ThingTemplate *thing, const Player *player )
{
	return thing != NULL && player != NULL && thing->getDefaultOwningSide() == player->getSide();
}

static Bool isWorkingFactory( Object *obj )
{
	return !obj->isEffectivelyDead() && !obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION )
		&& !obj->testStatus( OBJECT_STATUS_SOLD ) && obj->getProductionUpdateInterface() != NULL;
}

/// `obj`'s slot `button` into the list: the best availability where the type is already listed
static void addBuildable( std::vector< Buildable > *list, Object *obj, const CommandButton *button )
{
	const ThingTemplate *thing = button->getThingTemplate();
	if( thing == NULL )
		return;
	const CommandAvailability now = TheControlBar->getButtonAvailability( button, obj );
	if( now == COMMAND_HIDDEN )
		return;

	size_t at = 0;
	while( at < list->size() && (*list)[ at ].thing != thing )
		at++;
	if( at < list->size() )
	{
		if( ControlBar::commandAvailabilityRank( now ) > ControlBar::commandAvailabilityRank( (*list)[ at ].best ) )
			(*list)[ at ].best = now;
		return;
	}

	// another side's copy of a unit already listed (a captured factory, a general's twin): one
	// entry, the player's own side's when either is.  A click queues the entry's template, so the
	// logic only ever picks a factory that builds that one.
	at = 0;
	while( at < list->size() && !GroupPanel_isSameBuild( (*list)[ at ].button, button ) )
		at++;
	const Buildable added = { thing, button, now };
	if( at == list->size() )
		list->push_back( added );
	else if( GroupPanel_isOwnSide( thing, obj->getControllingPlayer() )
			&& !GroupPanel_isOwnSide( (*list)[ at ].thing, obj->getControllingPlayer() ) )
		(*list)[ at ] = added;
}

static void gatherBuildable( Object *obj, void *userData )
{
	std::vector< Buildable > *list = (std::vector< Buildable > *)userData;
	if( !isWorkingFactory( obj ) )
		return;
	const CommandSet *set = TheControlBar->findCommandSet( obj->getCommandSetString() );
	if( set == NULL )
		return;

	for( Int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		const CommandButton *button = set->getCommandButton( i );
		if( GroupPanel_isPlayerBuildSlot( button, i ) )
			addBuildable( list, obj, button );
	}
}

void GroupPanel_gatherBuildable( Player *player, std::vector< GroupPanelBuildable > &out )
{
	out.clear();
	if( player != NULL )
		player->iterateObjects( gatherBuildable, &out );
}

/// a live builder's structure buttons, as populateCommand shows them on its bar
static void gatherConstructible( Object *obj, void *userData )
{
	std::vector< Buildable > *list = (std::vector< Buildable > *)userData;
	if( obj->isEffectivelyDead() || !obj->isKindOf( KINDOF_DOZER )
			|| obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || obj->testStatus( OBJECT_STATUS_SOLD ) )
		return;
	const CommandSet *set = TheControlBar->findCommandSet( obj->getCommandSetString() );
	if( set == NULL )
		return;

	for( Int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		const CommandButton *button = set->getCommandButton( i );
		if( button != NULL && button->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT
				&& !BitTest( button->getOptions(), SCRIPT_ONLY ) && TheControlBar->hasCommandWindow( i ) )
			addBuildable( list, obj, button );
	}
}

void GroupPanel_gatherConstructible( Player *player, std::vector< GroupPanelBuildable > &out )
{
	out.clear();
	if( player != NULL )
		player->iterateObjects( gatherConstructible, &out );
}

/// the command bar's own reading of an availability (ControlBar::updateContextCommand)
void GroupPanel_showAvailability( GameWindow *button, CommandAvailability availability )
{
	button->winClearStatus( WIN_STATUS_NOT_READY );
	button->winClearStatus( WIN_STATUS_ALWAYS_COLOR );
	switch( availability )
	{
		case COMMAND_AVAILABLE:
		case COMMAND_ACTIVE:
			button->winEnable( TRUE );
			break;
		case COMMAND_NOT_READY:
			button->winEnable( FALSE );
			button->winSetStatus( WIN_STATUS_NOT_READY );
			break;
		case COMMAND_CANT_AFFORD:
			button->winEnable( FALSE );
			button->winSetStatus( WIN_STATUS_ALWAYS_COLOR );
			break;
		default:
			button->winEnable( FALSE );
			break;
	}
}

struct FreeSlots
{
	const ThingTemplate *thing;
	UnsignedInt free;
	ObjectID factory;		///< only this one's queue, or every factory's when INVALID_ID
};

/// the room left in the queues of the factories that can take `thing` now
static void countFreeSlots( Object *obj, void *userData )
{
	FreeSlots *slots = (FreeSlots *)userData;
	if( slots->factory != INVALID_ID && obj->getID() != slots->factory )
		return;
	if( !isWorkingFactory( obj ) )
		return;
	const CommandSet *set = TheControlBar->findCommandSet( obj->getCommandSetString() );
	if( set == NULL )
		return;

	for( Int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		const CommandButton *button = set->getCommandButton( i );
		if( !GroupPanel_isPlayerBuildSlot( button, i ) )
			continue;
		const ThingTemplate *thing = button->getThingTemplate();
		if( thing != slots->thing )
			continue;
		if( TheControlBar->getButtonAvailability( button, obj ) != COMMAND_AVAILABLE )
			return;
		const ProductionUpdateInterface *pu = obj->getProductionUpdateInterface();
		const UnsignedInt cap = getQueueCap( pu );
		if( pu->getProductionCount() < cap )
			slots->free += cap - pu->getProductionCount();
		return;
	}
}

//-------------------------------------------------------------------------------------------------
/** A click on a build button: as many MSG_QUEUE_UNIT_FOR_GROUP as the factory buttons' shift and
	* ctrl ask for, cut to what the bank pays for and the queues hold, so a ctrl+shift click does not
	* send a hundred orders the logic would refuse.  The logic picks the factory for each, unless the
	* sidebar's picker named one. */
//-------------------------------------------------------------------------------------------------
Int GroupPanel_queueUnit( const ThingTemplate *thing, Int squad, ObjectID factory )
{
	Player *player = ThePlayerList->getLocalPlayer();
	FreeSlots slots = { thing, 0, factory };
	player->iterateObjects( countFreeSlots, &slots );

	Int wanted = min( getBuildBatchCount(), (Int)slots.free );
	const Int cost = thing->calcCostToBuild( player );
	if( cost > 0 )
		wanted = min( wanted, (Int)( player->getMoney()->countMoney() / (UnsignedInt)cost ) );

	// building into a squad is an option, off by default: then every unit comes out into none
	const Int intoSquad = TheGlobalData->m_groupProduction ? squad : -1;
	for( Int each = 0; each < wanted; each++ )
	{
		GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_QUEUE_UNIT_FOR_GROUP );
		msg->appendIntegerArgument( thing->getTemplateID() );
		msg->appendIntegerArgument( intoSquad );
		if( factory != INVALID_ID )
			msg->appendObjectIDArgument( factory );
	}
	return max( wanted, 0 );
}

//-------------------------------------------------------------------------------------------------
// The tray's windows: a parent over the tray's body that takes the clicks between the buttons and
// hears the buttons' presses, and MAX_BUTTONS push buttons in it drawn as the command bar draws its
// own (the cameo, the build border, greyed when the bar would grey it) with the bar's build tooltip.
// They are made on first use and again whenever the window manager has destroyed them.
//-------------------------------------------------------------------------------------------------
static Int panelId( void )
{
	static const Int id = (Int)TheNameKeyGenerator->nameToKey( "GroupPanel:BuildTray" );
	return id;
}

static Bool panelAlive( void )
{
	return s_panel != NULL && TheWindowManager->winGetWindowFromId( NULL, panelId() ) == s_panel;
}

static void drawNothing( GameWindow *window, WinInstanceData *instData )
{
}

/// the bar's build card; ControlBar::populateBuildTooltipLayout puts it beside the tray
/// (GroupPanel_buildTooltipPosition) every time it fills it, so a refill does not take it back over the radar
static void buildTooltip( GameWindow *window, WinInstanceData *instData, UnsignedInt mouse )
{
	TheControlBar->showBuildTooltipLayout( window );
}

Bool GroupPanel_buildTooltipPosition( GameWindow *anchor, const ICoord2D *cardSize, ICoord2D *at )
{
	if( anchor == NULL || !panelAlive() || anchor->winGetParent() != s_panel )
		return FALSE;
	ICoord2D tray, button;
	s_panel->winGetScreenPosition( &tray.x, &tray.y );
	anchor->winGetScreenPosition( &button.x, &button.y );
	at->x = max( tray.x - px( 6.0f ) - cardSize->x, 0 );
	at->y = max( min( button.y, (Int)TheDisplay->getHeight() - cardSize->y ), 0 );
	return TRUE;
}

static WindowMsgHandledType panelSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if( msg != GBM_SELECTED )
		return GameWinDefaultSystem( window, msg, mData1, mData2 );

	const CommandButton *command = (const CommandButton *)GadgetButtonGetData( (GameWindow *)mData1 );
	if( command != NULL && command->getThingTemplate() != NULL && isValidHotkeySquadIndex( s_shownSquad ) )
		GroupPanel_queueUnit( command->getThingTemplate(), s_shownSquad );
	return MSG_HANDLED;
}

static GameWindow *panelWindow( void )
{
	if( panelAlive() )
		return s_panel;

	// ABOVE, as the bar's command tab row: the sidebar layout's ControlBarParent covers the whole
	// screen, and a bar made again after the tray (Options' Accept, a resize) would otherwise stand in
	// front of it and take its clicks
	s_panel = TheWindowManager->winCreate( NULL, WIN_STATUS_ENABLED | WIN_STATUS_HIDDEN | WIN_STATUS_ABOVE, 0, 0, 1, 1, panelSystem );
	if( s_panel == NULL )
		return NULL;
	s_panel->winSetWindowId( panelId() );
	s_panel->winSetDrawFunc( drawNothing );
	s_panel->winSetInputFunc( GameWinBlockInput );

	for( Int i = 0; i < MAX_BUTTONS; i++ )
	{
		WinInstanceData inst;
		inst.init();
		BitSet( inst.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
		GameWindow *button = TheWindowManager->gogoGadgetPushButton( s_panel,
			WIN_STATUS_ENABLED | WIN_STATUS_IMAGE | WIN_STATUS_USE_OVERLAY_STATES | WIN_STATUS_HIDDEN,
			0, 0, 1, 1, &inst, NULL, TRUE );
		s_buttons[ i ] = button;
		if( button == NULL )
			continue;
		button->winSetTooltipFunc( buildTooltip );
		GadgetButtonSetData( button, NULL );
		GadgetButtonSetBorder( button, TheControlBar->getBuildBorderColor() );
		GadgetButtonSetAltSound( button, "GUICommandBarClick" );
	}
	return s_panel;
}

static void hideTrayWindows( void )
{
	if( panelAlive() )
		s_panel->winHide( TRUE );
}

/// the tray gone from the screen: the next one slides out from the edge, if it is to be out
static void trayGone( void )
{
	s_ledgeShown = FALSE;
	s_slide = 0.0f;
	s_slideMs = Clock_Milliseconds();
	hideTrayWindows();
}

//-------------------------------------------------------------------------------------------------
// Key Grid's deck (ControlBar::keyGridTrayView): the tray's buttons on the deck's eighteen cells in
// reading order, each wearing its place's letter under Key Grid's keys, the panel painting the cells
// dark under them so the commands beneath do not show through an empty one
//-------------------------------------------------------------------------------------------------
static IRegion2D s_deckCells[ COMMAND_PLACE_COUNT ];
static Int s_deckFilled = 0;					///< the tray's entries on the deck, from Q in reading order
static Bool s_deckLettered = FALSE;		///< the buttons wear the places' letters, the panel the deck's wells

static void drawDeckWells( GameWindow *window, WinInstanceData *instData )
{
	// an entry's cell under its button, with a gold line round it that says the key builds into the
	// squad now (no art for it: the owner's "draw it in code", 2026-11-27); a place past the tray's end
	// is the deck's own empty key, its letter dim, as in the commands' view
	const Color gold = GameMakeColor( 255, 196, 64, 255 );
	for( Int place = 0; place < COMMAND_PLACE_COUNT; place++ )
	{
		const IRegion2D &c = s_deckCells[ place ];
		if( place >= s_deckFilled )
		{
			TheControlBar->drawKeyGridEmptyKey( place, c, FALSE );
			continue;
		}
		const Int w = c.hi.x - c.lo.x, h = c.hi.y - c.lo.y;
		TheDisplay->drawFillRect( c.lo.x, c.lo.y, w, h, GameMakeColor( 8, 22, 30, 255 ) );
		TheDisplay->drawFillRect( c.lo.x - 2, c.lo.y - 2, w + 4, 2, gold );
		TheDisplay->drawFillRect( c.lo.x - 2, c.hi.y, w + 4, 2, gold );
		TheDisplay->drawFillRect( c.lo.x - 2, c.lo.y, 2, h, gold );
		TheDisplay->drawFillRect( c.hi.x, c.lo.y, 2, h, gold );
	}
}

/// back to the drawer's look: no letters, the panel drawing nothing
static void leaveDeck( GameWindow *panel )
{
	if( !s_deckLettered )
		return;
	s_deckLettered = FALSE;
	panel->winSetDrawFunc( drawNothing );
	for( Int i = 0; i < MAX_BUTTONS; i++ )
	{
		if( s_buttons[ i ] == NULL )
			continue;
		GadgetButtonSetText( s_buttons[ i ], UnicodeString( u"" ) );
		s_buttons[ i ]->winClearStatus( WIN_STATUS_SHORTCUT_BUTTON );
	}
}

static void layDeckTray( GameWindow *panel )
{
	if( !TheControlBar->keyGridTrayView() || !TheControlBar->getKeyGridCells( s_deckCells ) )
	{
		hideTrayWindows();
		return;
	}
	IRegion2D box = s_deckCells[ 0 ];
	for( Int place = 1; place < COMMAND_PLACE_COUNT; place++ )
	{
		box.lo.x = min( box.lo.x, s_deckCells[ place ].lo.x );
		box.lo.y = min( box.lo.y, s_deckCells[ place ].lo.y );
		box.hi.x = max( box.hi.x, s_deckCells[ place ].hi.x );
		box.hi.y = max( box.hi.y, s_deckCells[ place ].hi.y );
	}
	panel->winSetPosition( box.lo.x, box.lo.y );
	panel->winSetSize( box.hi.x - box.lo.x, box.hi.y - box.lo.y );
	panel->winSetDrawFunc( drawDeckWells );
	s_deckLettered = TRUE;

	const Bool lettered = TheGlobalData->m_hotkeyScheme == HOTKEY_SCHEME_GRID;
	const Int shown = min( (Int)s_buildables.size(), (Int)MAX_BUTTONS );
	s_deckFilled = min( shown, (Int)COMMAND_PLACE_COUNT );
	// the letter in the bar's own badge: the command buttons' font and colours (ControlBar.wnd)
	static NameKeyType barButtonKey = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ButtonCommand01" );
	GameWindow *barButton = TheWindowManager->winGetWindowFromId( NULL, barButtonKey );
	for( Int i = 0; i < MAX_BUTTONS; i++ )
	{
		GameWindow *button = s_buttons[ i ];
		if( button == NULL )
			continue;
		const Int place = KeyGrid_trayPlace( i );
		if( i >= shown || place < 0 )
		{
			button->winHide( TRUE );
			continue;
		}
		if( barButton != NULL && button->winGetFont() != barButton->winGetFont() )
		{
			button->winSetFont( barButton->winGetFont() );
			button->winSetEnabledTextColors( barButton->winGetEnabledTextColor(), barButton->winGetEnabledTextBorderColor() );
			button->winSetDisabledTextColors( barButton->winGetDisabledTextColor(), barButton->winGetEnabledTextBorderColor() );
		}
		const IRegion2D &cell = s_deckCells[ place ];
		button->winSetPosition( cell.lo.x - box.lo.x, cell.lo.y - box.lo.y );
		button->winSetSize( cell.hi.x - cell.lo.x, cell.hi.y - cell.lo.y );
		const Buildable &entry = s_buildables[ i ];
		if( GadgetButtonGetData( button ) != (void *)entry.button )
		{
			GadgetButtonSetEnabledImage( button, entry.button->getButtonImage() );
			GadgetButtonSetData( button, (void *)entry.button );
		}
		const WideChar letter[ 2 ] = { lettered ? ControlBar_commandPlaceKey( place ) : (WideChar)0, 0 };
		if( button->winGetText().compare( UnicodeString( letter ) ) != 0 )
			GadgetButtonSetText( button, UnicodeString( letter ) );
		if( letter[ 0 ] != 0 )
			button->winSetStatus( WIN_STATUS_SHORTCUT_BUTTON );
		else
			button->winClearStatus( WIN_STATUS_SHORTCUT_BUTTON );
		GroupPanel_showAvailability( button, entry.best );
		button->winHide( FALSE );
	}
	panel->winHide( FALSE );
}

static void hidePanel( void )
{
	s_shownSquad = -1;
	trayGone();
}

//-------------------------------------------------------------------------------------------------
/** Whether the selection is still the squad a key picked: nothing selected that is not in it. */
//-------------------------------------------------------------------------------------------------
static Bool chosenSquadSelected( Player *player )
{
	if( !isValidHotkeySquadIndex( s_chosenSquad ) )
		return FALSE;
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if( selected == NULL || selected->empty() )
		return FALSE;
	// ponytail: a fixed second of grace for a squad still on its way to the logic; the pending list
	// SelectionTranslator keeps would be exact if a longer network delay ever closes the tray early
	if( TheGameLogic->getFrame() - s_chosenFrame < CHOSEN_GRACE )
		return TRUE;

	const Squad *squad = player->getHotkeySquad( s_chosenSquad, ThePlayerList->getLocalSeat() );
	if( squad == NULL )
		return FALSE;
	for( DrawableListCIt it = selected->begin(); it != selected->end(); ++it )
	{
		const Object *obj = (*it)->getObject();
		if( obj == NULL || !squad->isOnSquad( obj ) )
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** A building in the chosen squad, or in the selection: a squad a key made a moment ago is not in
	* the logic yet, and its units are the selection.  Such a squad gets no tray. */
//-------------------------------------------------------------------------------------------------
static Bool chosenHasStructure( void )
{
	for( Int r = 0; r < s_rowCount; r++ )
		if( s_rows[ r ].squad == s_chosenSquad && s_rows[ r ].structure )
			return TRUE;

	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	for( DrawableListCIt it = selected->begin(); it != selected->end(); ++it )
	{
		const Object *obj = (*it)->getObject();
		if( obj != NULL && obj->isKindOf( KINDOF_STRUCTURE ) )
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** A unit from the tray joins its squad as it leaves the factory.  While that squad is the selection
	* (the tray is up for it), the newcomer is added to the selection the way a shift-click adds one,
	* the drawable selected here and the logic told by a group message.  A squad the player has left
	* is not touched.  Only a member the last draw did not have counts, so one the player took out of
	* the selection stays out. */
//-------------------------------------------------------------------------------------------------
static void selectArrivals( Player *player )
{
	const Squad *squad = isValidHotkeySquadIndex( s_shownSquad ) ? player->getHotkeySquad( s_shownSquad, ThePlayerList->getLocalSeat() ) : NULL;
	if( squad == NULL )
	{
		s_seenSquad = -1;
		s_seenMembers.clear();
		return;
	}

	const Bool fresh = s_seenSquad != s_shownSquad;
	std::vector< ObjectID > members;
	GameMessage *add = NULL;
	const VecObjectID &ids = squad->getObjectIDs();
	for( VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it )
	{
		const Bool seen = fresh || std::find( s_seenMembers.begin(), s_seenMembers.end(), *it ) != s_seenMembers.end();
		Object *obj = seen ? NULL : TheGameLogic->findObjectByID( *it );
		if( obj != NULL && obj->getReinforcementSquad() == Player::squadTag( ThePlayerList->getLocalSeat(), s_shownSquad )
				&& !obj->isEffectivelyDead() )
		{
			// no drawable yet, or still in the tunnel: looked at again on the next draw.  marking a
			// contained one as seen here is how it came out of the tunnel and never joined the selection.
			Drawable *draw = obj->getDrawable();
			if( draw == NULL || obj->isContained() )
				continue;
			const Int most = TheInGameUI->getMaxSelectCount();
			if( !draw->isSelected() && obj->isSelectable() && !obj->isContained()
					&& ( most <= 0 || TheInGameUI->getSelectCount() < most ) )
			{
				TheInGameUI->selectDrawable( draw );
				if( add == NULL )
				{
					add = TheMessageStream->appendMessage( GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND );
					add->appendBooleanArgument( FALSE );	// added to the group, not a new one
				}
				add->appendObjectIDArgument( obj->getID() );
			}
		}
		members.push_back( *it );
	}
	s_seenMembers.swap( members );
	s_seenSquad = s_shownSquad;
}

//-------------------------------------------------------------------------------------------------
/** The squad list (mockup A2+): the production tray's body against the left edge, one cell a squad
	* going down, centred in the room between the message lines and the production list over the
	* radar; ten cells that do not fit shrink together.
	*
	*   +-----+--------------------+-+
	*   | key |              "+N"  | |
	*   +-----+     picture        | |   the tray's open edge on the right
	*   |                    "xN"  | |
	*   +--------------------------+ |
	*   |========= health =========| |
	*   +--------------------------+-+
	*
	* A fighting squad's picture takes a translucent red fill inside its rim, on for COMBAT_BLINK_MS and
	* off for as long, timed by the wall clock where the picture is drawn (atDrawTime). */
//-------------------------------------------------------------------------------------------------
static void drawList( void )
{
	s_listBox.lo.x = s_listBox.lo.y = s_listBox.hi.x = s_listBox.hi.y = 0;
	if( s_rowCount == 0 )
		return;

	const Pieces &p = pieces();
	const Int screenH = (Int)TheDisplay->getHeight();
	Int top = TheInGameUI->getMessageLinesBottom() + px( LIST_CLEARANCE );
	Int bottom = 0;

	// against the screen's left edge, down to over the production list (the Red Alert style sidebar has
	// no list, GroupPanel_draw)
	const Int edge = 0;
	bottom = radarFrameTop() - stripPixels( PRODUCTION_LIFT ) - stripPixels( PRODUCTION_ROOM )
		- px( PRODUCTION_TAB_H ) - px( LIST_CLEARANCE );
	const Int room = max( bottom - top, 1 );

	// the production tray's pieces (InGameUI.cpp hudCellStyle) laid going down, as the superweapons'
	// are: the powers tray's top edge over the first cell, its foot under the last, the open side right
	const Image *const *tray = TheControlBar->getControlBarSchemeManager()->getPowerTray();
	Tray body = { NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0, 0, 0 };
	if( tray != NULL && tray[ ControlBarScheme::TRAY_CELL ] != NULL )
	{
		const Tray pieced =
		{
			tray[ ControlBarScheme::TRAY_CELL ],
			p.edgeRight != NULL ? p.edgeRight : tray[ ControlBarScheme::TRAY_EDGE_LEFT ],
			tray[ ControlBarScheme::TRAY_EDGE_TOP ],
			tray[ ControlBarScheme::TRAY_EDGE_BOTTOM ],
			p.cornerTopRight != NULL ? p.cornerTopRight : tray[ ControlBarScheme::TRAY_CORNER_TL ],
			p.cornerBottomRight != NULL ? p.cornerBottomRight : tray[ ControlBarScheme::TRAY_CORNER_BL ],
			NULL,	// one column: no row steps in
			0, 0, 0
		};
		body = pieced;
	}

	// the cell at `s`, and the edges as thick against it as the tray's are against its cell piece
	Int cellW = 0, cellH = 0;
	auto measure = [ & ]( Real s )
	{
		cellW = px( LIST_CELL_W, s );
		cellH = px( LIST_CELL_H, s );
		if( body.cell != NULL )
		{
			const Real kx = (Real)cellW / body.cell->getImageWidth(), ky = (Real)cellH / body.cell->getImageHeight();
			body.openW = body.open != NULL ? REAL_TO_INT_CEIL( body.open->getImageWidth() * kx ) : 0;
			body.footH = body.foot != NULL ? REAL_TO_INT_CEIL( body.foot->getImageHeight() * ky ) : 0;
			body.uncoveredH = body.uncovered != NULL ? REAL_TO_INT_CEIL( body.uncovered->getImageHeight() * ky ) : 0;
		}
		else
		{
			body.openW = px( LIST_EDGE_W, s );
			body.footH = body.uncoveredH = px( LIST_FOOT_H, s );
		}
		return body.footH + s_rowCount * cellH + body.uncoveredH;
	};
	Real s = 1.0f;
	while( measure( s ) > room && s > 0.41f )
		s = max( s * 0.95f, 0.4f );

	const Int height = measure( s );
	s_listBox.lo.x = edge;
	s_listBox.hi.x = s_listBox.lo.x + cellW + body.openW;
	s_listBox.lo.y = top + max( ( room - height ) / 2, 0 );
	s_listBox.hi.y = s_listBox.lo.y + height;

	IRegion2D cells[ NUM_HOTKEY_SQUADS ];
	for( Int r = 0; r < s_rowCount; r++ )
	{
		IRegion2D &c = cells[ r ];
		c.lo.x = edge;
		c.hi.x = c.lo.x + cellW;
		c.lo.y = s_listBox.lo.y + body.footH + r * cellH;
		c.hi.y = c.lo.y + cellH;
		s_rows[ r ].box.lo.x = s_listBox.lo.x;
		s_rows[ r ].box.hi.x = s_listBox.hi.x;
		s_rows[ r ].box.lo.y = c.lo.y;
		s_rows[ r ].box.hi.y = c.hi.y;
	}

	TheDisplay->beginBatch2D();
	if( body.cell != NULL )
		drawStepTray( body, cells, s_rowCount, 1, 1, -1 );
	else
		drawSteel( s_listBox );
	TheDisplay->endBatch2D();

	const Int keyPoints = max( REAL_TO_INT( KEY_POINTS * s * screenH / 1080.0f ), 7 );
	const Int chipPoints = max( REAL_TO_INT( CHIP_POINTS * s * screenH / 1080.0f ), 7 );
	const Int keyW = pieceW( p.key, KEYCAP_W, s ), keyH = pieceH( p.key, KEYCAP_H, s );
	const Color rim = TheControlBar->getBuildBorderColor();

	for( Int r = 0; r < s_rowCount; r++ )
	{
		const SquadRow &row = s_rows[ r ];
		const IRegion2D &c = cells[ r ];
		IRegion2D picture;
		picture.lo.x = c.lo.x + px( PIC_X, s );
		picture.lo.y = c.lo.y + px( PIC_Y, s );
		picture.hi.x = picture.lo.x + px( PIC_W, s );
		picture.hi.y = picture.lo.y + px( PIC_H, s );
		IRegion2D health;
		health.lo.x = picture.lo.x;
		health.hi.x = picture.hi.x;
		health.lo.y = c.lo.y + px( HEALTH_Y, s );
		health.hi.y = min( health.lo.y + px( HEALTH_H, s, 3 ), c.hi.y );
		IRegion2D key;
		key.lo.x = picture.lo.x + px( KEYCAP_X, s );
		key.lo.y = picture.lo.y + px( KEYCAP_Y, s );
		key.hi.x = key.lo.x + keyW;
		key.hi.y = key.lo.y + keyH;

		TheDisplay->beginBatch2D();
		const Image *image = pictureOf( row.main );
		if( image != NULL )
			drawPiece( image, picture.lo.x, picture.lo.y, picture.hi.x, picture.hi.y );
		else
			TheDisplay->drawFillRect( picture.lo.x, picture.lo.y, picture.hi.x - picture.lo.x, picture.hi.y - picture.lo.y, HEALTH_TRACK );
		TheDisplay->endBatch2D();

		// a fighting squad's picture blinks red inside its blue rim, under the key and the counts; the
		// steel round it and the health bar stay as they are
		if( row.fighting )
		{
			IRegion2D at = picture;
			at.lo.x++;
			at.lo.y++;
			at.hi.x--;
			at.hi.y--;
			atDrawTime( [ at ]()
			{
				if( ( Clock_Milliseconds() / COMBAT_BLINK_MS ) % 2 == 0 )
					TheDisplay->drawFillRect( at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y, COMBAT_FILL );
			} );
		}

		TheDisplay->beginBatch2D();
		TheDisplay->drawOpenRect( picture.lo.x, picture.lo.y, picture.hi.x - picture.lo.x, picture.hi.y - picture.lo.y, 1.0f, rim );

		// the health bar: the power bar's colours on a black track, its top row lit
		TheDisplay->drawFillRect( health.lo.x, health.lo.y, health.hi.x - health.lo.x, health.hi.y - health.lo.y, HEALTH_TRACK );
		if( row.maxHealth > 0.0f )
		{
			const Real share = max( min( row.health / row.maxHealth, 1.0f ), 0.0f );
			const Int innerW = health.hi.x - health.lo.x - 2, innerH = health.hi.y - health.lo.y - 2;
			const Int filled = REAL_TO_INT_CEIL( innerW * share );
			const Bool high = share > 0.5f, middle = share > 0.25f;
			const Color fill = high ? GameMakeColor( 16, 228, 2, 255 ) : ( middle ? GameMakeColor( 235, 200, 30, 255 ) : GameMakeColor( 230, 40, 30, 255 ) );
			const Color lit = high ? GameMakeColor( 152, 255, 104, 255 ) : ( middle ? GameMakeColor( 255, 240, 120, 255 ) : GameMakeColor( 255, 120, 100, 255 ) );
			if( filled > 0 && innerH > 0 )
			{
				TheDisplay->drawFillRect( health.lo.x + 1, health.lo.y + 1, filled, innerH, fill );
				if( innerH > 1 )
					TheDisplay->drawFillRect( health.lo.x + 1, health.lo.y + 1, filled, 1, lit );
			}
		}
		TheDisplay->endBatch2D();

		UnicodeString text;
		text.format( u"%d", row.squad );
		drawKeycap( key, keptString( s_keyText[ row.squad ], text, keyPoints ), row.squad == s_shownSquad );
		text.format( u"x%d", row.members );
		HudReadout_draw( keptString( s_sizeText[ row.squad ], text, chipPoints ), picture, HUD_READOUT_BOTTOM_RIGHT, CHIP_TEXT );
		if( row.coming > 0 )
		{
			text.format( u"+%d", row.coming );
			HudReadout_draw( keptString( s_comingText[ row.squad ], text, chipPoints ), picture, HUD_READOUT_TOP_RIGHT, SOFT_TEXT );
		}
	}
	s_rowsBoxed = s_rowCount;
}

//-------------------------------------------------------------------------------------------------
/** The ledge over the tray (mockup A2, tray C's ledge), a 3-slice from `left` to `right`: L holds the
	* point, where the fold button's face sits, the run stretches, and R's well carries the squad's
	* keycap and "xN".  L and the run's first NOTCH_RUN are the notch: the whole of it toggles the tray,
	* and it is what stays at the screen's edge when the tray is in. */
//-------------------------------------------------------------------------------------------------
static void drawLedge( Int top, Int left, Int right, const SquadRow *row )
{
	const Pieces &p = pieces();
	const Int height = pieceH( p.ledgeT, LEDGE_H );
	const Int leftW = pieceW( p.ledgeL, LEDGE_L_W );
	const Int rightW = pieceW( p.ledgeR, LEDGE_R_W );
	const Int foldSize = pieceW( s_trayOpen ? p.fold[ STATE_UP ] : p.unfold[ STATE_UP ], FOLD_W, FOLD_SCALE );

	s_ledgeBox.lo.x = left;
	s_ledgeBox.hi.x = min( right, s_trayEdge );
	s_ledgeBox.lo.y = top;
	s_ledgeBox.hi.y = top + height;
	s_foldBox = s_ledgeBox;
	s_foldBox.hi.x = min( left + leftW + px( NOTCH_RUN ), s_ledgeBox.hi.x );
	s_ledgeShown = TRUE;
	IRegion2D face;
	face.lo.x = left + px( FOLD_X );
	face.lo.y = top + px( FOLD_Y );
	face.hi.x = face.lo.x + foldSize;
	face.hi.y = face.lo.y + foldSize;

	// the point's state: lit under the pointer anywhere on the notch, pushed while the left button holds it
	const MouseIO *mouse = TheMouse->getMouseStatus();
	const Bool over = mouse->pos.x >= s_foldBox.lo.x && mouse->pos.x < s_foldBox.hi.x
		&& mouse->pos.y >= s_foldBox.lo.y && mouse->pos.y < s_foldBox.hi.y;
	const Int state = over ? ( mouse->leftState != MBS_Up ? STATE_PUSHED : STATE_HOVER ) : STATE_UP;
	const Image *const *point = s_trayOpen ? p.fold : p.unfold;
	const Image *button = point[ state ] != NULL ? point[ state ] : point[ STATE_UP ];

	TheDisplay->beginBatch2D();
	const Int runLo = s_ledgeBox.lo.x + leftW, runHi = right - rightW;
	if( p.ledgeL != NULL && p.ledgeT != NULL && p.ledgeR != NULL )
	{
		const Image *pointPiece = !s_trayOpen && p.ledgeLFolded != NULL ? p.ledgeLFolded : p.ledgeL;
		drawPiece( pointPiece, s_ledgeBox.lo.x, top, runLo, top + height );
		drawPiece( p.ledgeT, runLo, top, runHi, top + height );
		drawPiece( p.ledgeR, runHi, top, right, top + height );
	}
	else
	{
		IRegion2D plate = s_ledgeBox;
		plate.hi.y = top + px( LEDGE_BODY_Y + 4.0f );	// the plate's 40 rows, no shadow
		drawSteel( plate );
		IRegion2D well = { { runHi + px( 4.0f ), top + px( 6.0f ) }, { runHi + px( 58.0f ), top + px( 34.0f ) } };
		drawWell( well );
	}
	if( button != NULL )
		drawPiece( button, face.lo.x, face.lo.y, face.hi.x, face.hi.y );
	else
	{
		// a chevron on the point: right to fold the tray toward the edge, left to bring it out
		TheDisplay->drawFillRect( face.lo.x, face.lo.y, foldSize, foldSize, FOLD_FACE );
		TheDisplay->drawOpenRect( face.lo.x, face.lo.y, foldSize, foldSize, 1.0f, KEYLINE );
		const Int cx = ( face.lo.x + face.hi.x ) / 2, cy = ( face.lo.y + face.hi.y ) / 2;
		const Int half = max( foldSize / 6, 2 );
		const Int tip = s_trayOpen ? cx + half : cx - half, back = s_trayOpen ? cx - half : cx + half;
		TheDisplay->drawLine( back, cy - 2 * half, tip, cy, 2.0f, FOLD_GLYPH );
		TheDisplay->drawLine( tip, cy, back, cy + 2 * half, 2.0f, FOLD_GLYPH );
	}
	TheDisplay->endBatch2D();

	// the units still in the factories for the squad, right-aligned at the end of what shows of the run:
	// "+N in production" against R's well with the tray out, "+N" alone on the notch with it in, white on
	// a black shadow as the counts are, so it reads on the blue steel in a fight.  Kept inside the edge by
	// hand, since the clip does not reach the strings
	if( row != NULL && row->training > 0 )
	{
		const Int points = max( REAL_TO_INT( TRAINING_POINTS * TheDisplay->getHeight() / 1080.0f ), 7 );
		const Int lo = runLo + px( 4.0f ), hi = min( runHi, s_trayEdge ) - px( TRAINING_MARGIN );
		UnicodeString text;
		text.format( TheGameText->fetch( "GUI:GroupTrayTraining" ), row->training );
		DisplayString *training = keptString( s_ledgeTrainingText, text, points );
		Int trainingW = 0, trainingH = 0;
		training->getSize( &trainingW, &trainingH );
		if( trainingW > hi - lo )
		{
			text.format( u"+%d", row->training );
			training = keptString( s_ledgeTrainingShort, text, points );
			training->getSize( &trainingW, &trainingH );
		}
		if( trainingW <= hi - lo )
			training->draw( hi - trainingW, top + px( LEDGE_COUNT_Y ) - trainingH / 2, CHIP_TEXT, GameMakeColor( 0, 0, 0, 255 ) );
	}

	// R's well: the squad's key, pressed (the tray is always the chosen squad's), and its size; not
	// while the well is past the edge, where the clip does not reach the strings
	if( row == NULL || right > s_trayEdge )
		return;
	IRegion2D key;
	key.lo.x = runHi + px( LEDGE_KEY_X );
	key.lo.y = top + px( LEDGE_KEY_Y );
	key.hi.x = key.lo.x + pieceW( p.key, KEYCAP_W );
	key.hi.y = key.lo.y + pieceH( p.key, KEYCAP_H );
	UnicodeString text;
	text.format( u"%d", row->squad );
	drawKeycap( key, keptString( s_ledgeKeyText, text, max( REAL_TO_INT( KEY_POINTS * TheDisplay->getHeight() / 1080.0f ), 7 ) ), TRUE );

	text.format( u"x%d", row->members );
	// the list's "xN" size, unshrunk: the ledge has its room whatever the list's count
	DisplayString *size = keptString( s_ledgeSizeText, text, max( REAL_TO_INT( CHIP_POINTS * TheDisplay->getHeight() / 1080.0f ), 7 ) );
	Int sizeW = 0, sizeH = 0;
	size->getSize( &sizeW, &sizeH );
	size->draw( runHi + px( LEDGE_COUNT_X ), top + px( LEDGE_COUNT_Y ) - sizeH / 2, CHIP_TEXT, GameMakeColor( 0, 0, 0, 255 ) );
}

//-------------------------------------------------------------------------------------------------
/** The tray (mockup A2): the powers tray's stepped body at its own size under the ledge, four buttons
	* a row flush right, a short last row stepping in at the foot.  The ledge runs the body's width with
	* its point hanging off the body's left side, and the two slide as one drawer: in, the point and
	* NOTCH_RUN of the run are left at the screen's edge, the notch; a click on it slides the drawer
	* out over SLIDE_MS, and a second click slides it back.
	* ponytail: the slide steps where the sync point runs, so a picture drawn again beside the tick
	* holds the last step; move the windows inside the window too if a fast screen shows it stepping. */
//-------------------------------------------------------------------------------------------------
static void drawTray( Int top )
{
	s_ledgeShown = FALSE;
	if( !isValidHotkeySquadIndex( s_shownSquad ) || s_buildables.empty() )
	{
		trayGone();
		return;
	}

	const SquadRow *row = NULL;
	for( Int r = 0; r < s_rowCount; r++ )
		if( s_rows[ r ].squad == s_shownSquad )
			row = &s_rows[ r ];

	GameWindow *panel = panelWindow();
	if( panel == NULL )
		return;

	// Key Grid: no drawer at the top right.  The deck shows the tray on its keys while its switch is on,
	// and nothing of it while the deck shows the commands
	if( TheControlBar->isKeyGridLayout() )
	{
		layDeckTray( panel );
		return;
	}
	leaveDeck( panel );

	// the body: the scheme's powers tray, laid as the superweapons' (foot on top, open side left) with
	// the side's StepDown where the short last row steps in
	const Pieces &p = pieces();
	const Image *const *tray = TheControlBar->getControlBarSchemeManager()->getPowerTray();
	Tray body = { NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0, 0, 0 };
	if( tray != NULL && tray[ ControlBarScheme::TRAY_CELL ] != NULL )
	{
		const Tray pieced =
		{
			tray[ ControlBarScheme::TRAY_CELL ],
			tray[ ControlBarScheme::TRAY_EDGE_LEFT ],
			tray[ ControlBarScheme::TRAY_EDGE_TOP ],
			tray[ ControlBarScheme::TRAY_EDGE_BOTTOM ],
			tray[ ControlBarScheme::TRAY_CORNER_TL ],
			tray[ ControlBarScheme::TRAY_CORNER_BL ],
			p.stepDown != NULL ? p.stepDown : tray[ ControlBarScheme::TRAY_STEP ],
			0, 0, 0
		};
		body = pieced;
	}

	const Int shown = min( (Int)s_buildables.size(), (Int)MAX_BUTTONS );
	const Int floor = rightTrayFloor();
	const Int bodyTop = top + px( LEDGE_BODY_Y );	// the body's top edge, under the ledge's foot

	Int barW = 0, barH = 0;
	static NameKeyType barButtonKey = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ButtonCommand01" );
	GameWindow *barButton = TheWindowManager->winGetWindowFromId( NULL, barButtonKey );
	if( barButton != NULL )
		barButton->winGetSize( &barW, &barH );

	// rows of four; wider when they would reach the powers, then smaller
	Int columns = min( (Int)TRAY_COLUMNS, shown );
	Real scale = TRAY_SCALE;
	Int cellW = 0, cellH = 0;
	auto measure = [ & ]()
	{
		cellW = pieceW( body.cell, CELL_W / TRAY_SCALE, scale );
		cellH = pieceH( body.cell, CELL_H / TRAY_SCALE, scale );
		body.openW = body.open ? pieceW( body.open, 0, scale ) : 0;
		body.footH = body.foot ? pieceH( body.foot, 0, scale ) : 0;
		body.uncoveredH = body.uncovered ? pieceH( body.uncovered, 0, scale ) : 0;
		const Int rows = ( shown + columns - 1 ) / columns;
		return bodyTop + body.footH + rows * cellH + body.uncoveredH;
	};
	while( measure() > floor && columns < min( (Int)TRAY_MAX_COLUMNS, shown ) )
		columns++;
	while( measure() > floor && scale > TRAY_MIN_SCALE )
		scale *= 0.92f;
	const Int bodyBottom = measure();

	// the slide, eased at both ends; in, the drawer stands off the screen but for its point
	const UnsignedInt now = Clock_Milliseconds();
	const Real step = (Real)( now - s_slideMs ) / SLIDE_MS;
	s_slideMs = now;
	s_slide = s_trayOpen ? min( s_slide + step, 1.0f ) : max( s_slide - step, 0.0f );
	const Real eased = s_slide * s_slide * ( 3.0f - 2.0f * s_slide );
	const Int pointW = pieceW( p.ledgeL, LEDGE_L_W );
	const Int notchW = pointW + px( NOTCH_RUN );	// what stays out with the drawer in: drawLedge's s_foldBox
	const Int ledgeLength = max( px( LEDGE_LENGTH ), pointW + columns * cellW + body.openW );
	s_trayEdge = trayRightEdge();
	const Int right = s_trayEdge + REAL_TO_INT( ( ledgeLength - notchW ) * ( 1.0f - eased ) + 0.5f );

	// what stands past the edge is cut: off the screen in the full-width Classic bar, but over the
	// sidebar or the world beside a narrowed HUD area otherwise
	IRegion2D clip = { { 0, 0 }, { s_trayEdge, (Int)TheDisplay->getHeight() } };

	// cell i is button i, its place counted in from the edge (drawStepTray's order): a row starts at the
	// edge and runs inward, the mockup's order (experiments/group-panel/mockups/A2.png), the short last
	// row stepping in at the foot
	IRegion2D cells[ MAX_BUTTONS ];
	for( Int i = 0; i < shown; i++ )
	{
		const Int rowIndex = i / columns, place = i % columns;
		cells[ i ].hi.x = right - place * cellW;
		cells[ i ].lo.x = cells[ i ].hi.x - cellW;
		cells[ i ].lo.y = bodyTop + body.footH + rowIndex * cellH;
		cells[ i ].hi.y = cells[ i ].lo.y + cellH;
	}

	// all the way in, the body is past the edge: only the notch is drawn and nothing takes a click
	if( s_slide <= 0.0f )
	{
		hideTrayWindows();
		TheDisplay->setClipRegion( &clip );
		TheDisplay->enableClipping( TRUE );
		drawLedge( top, right - ledgeLength, right, row );
		TheDisplay->enableClipping( FALSE );
		return;
	}

	TheDisplay->setClipRegion( &clip );
	TheDisplay->enableClipping( TRUE );
	TheDisplay->beginBatch2D();
	if( body.cell != NULL )
		drawStepTray( body, cells, shown, columns, -1, -1 );
	else
	{
		IRegion2D plate = { { right - columns * cellW, bodyTop }, { right, bodyBottom } };
		drawSteel( plate );
	}
	TheDisplay->endBatch2D();
	// the ledge over the body's top edge
	drawLedge( top, right - ledgeLength, right, row );
	TheDisplay->enableClipping( FALSE );

	// the parent covers the body, so a click between the buttons stays off the ground; cut at the edge
	// with the drawing, so a sliding drawer takes no click meant for the sidebar
	// ponytail: the notch the short row leaves blocks the ground too; a second parent if anyone clicks there
	const Int bodyLeft = right - columns * cellW - body.openW;
	const Int bodyRight = min( right, s_trayEdge );
	if( bodyRight <= bodyLeft )
	{
		hideTrayWindows();
		return;
	}
	panel->winSetPosition( bodyLeft, bodyTop );
	panel->winSetSize( bodyRight - bodyLeft, bodyBottom - bodyTop );

	// a button inside its cell as the mockup has it, no bigger than the bar's own
	Int buttonW = cellW - 2 * px( BUTTON_INSET_X, scale / TRAY_SCALE );
	Int buttonH = cellH - 2 * px( BUTTON_INSET_Y, scale / TRAY_SCALE );
	if( barW > 0 && barH > 0 )
	{
		buttonW = min( buttonW, barW );
		buttonH = min( buttonH, barH );
	}
	for( Int i = 0; i < MAX_BUTTONS; i++ )
	{
		GameWindow *button = s_buttons[ i ];
		if( button == NULL )
			continue;
		// a button is a window the clip does not cut: one crossing an edge inside the screen waits until
		// the slide brings it clear; off the screen's own edge it slides out as before
		const IRegion2D &cell = cells[ i < shown ? i : 0 ];
		if( i >= shown || ( cell.hi.x > s_trayEdge && s_trayEdge < (Int)TheDisplay->getWidth() ) )
		{
			button->winHide( TRUE );
			continue;
		}

		const Buildable &entry = s_buildables[ i ];
		button->winSetPosition( ( cell.lo.x + cell.hi.x - buttonW ) / 2 - bodyLeft, ( cell.lo.y + cell.hi.y - buttonH ) / 2 - bodyTop );
		button->winSetSize( buttonW, buttonH );
		if( GadgetButtonGetData( button ) != (void *)entry.button )
		{
			GadgetButtonSetEnabledImage( button, entry.button->getButtonImage() );
			GadgetButtonSetData( button, (void *)entry.button );
		}

		GroupPanel_showAvailability( button, entry.best );
		button->winHide( FALSE );
	}
	panel->winHide( FALSE );
}

//-------------------------------------------------------------------------------------------------
void GroupPanel_draw( Int rightTop )
{
	s_rowsBoxed = 0;
	s_listBox.lo.x = s_listBox.lo.y = s_listBox.hi.x = s_listBox.hi.y = 0;
	if( !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() )
	{
		s_chosenSquad = -1;
		s_gathered = FALSE;
		s_trayOpen = FALSE;		// a new match starts with the tray in, its notch alone at the edge
		hidePanel();
		return;
	}

	// a watcher, a replay, a hidden command bar (cinematics), the Classic layout and the Red Alert style
	// sidebar get neither half; the squads' keys are the command map's and work without it. Under touch
	// the TEAM key and the message lines stand where both halves would
	Player *player = ThePlayerList->getLocalPlayer();
	if( TheGlobalData->m_touchControls
			|| player == NULL || !player->isPlayerActive() || TheGameLogic->isInReplayGame() || TheInGameUI->isQuitMenuVisible()
			|| TheGlobalData->m_hudLayout == HUD_LAYOUT_RETAIL || TheControlBar->isSidebarLayout()
			|| controlBarTop( ControlBar::CB_PANEL_LEFT ) >= (Int)TheDisplay->getHeight() )
	{
		hidePanel();
		return;
	}

	// once a logic frame: nothing read here changes in between
	const UnsignedInt frame = TheGameLogic->getFrame();
	if( !s_gathered || s_gatherFrame != frame || s_gatherPlayer != player )
	{
		gatherSquads( player );
		s_buildables.clear();
		player->iterateObjects( gatherBuildable, &s_buildables );
		s_gathered = TRUE;
		s_gatherFrame = frame;
		s_gatherPlayer = player;
	}

	// the tray closes for good once the selection leaves the squad, so a box round the same units
	// does not open it again; a squad with a building in it keeps its pick but gets no tray, and no squad
	// gets one while building into a squad is off in Options
	if( !chosenSquadSelected( player ) || !TheGlobalData->m_groupProduction )
		s_chosenSquad = -1;
	s_shownSquad = isValidHotkeySquadIndex( s_chosenSquad ) && !chosenHasStructure() ? s_chosenSquad : -1;
	selectArrivals( player );

	drawList();
	drawTray( rightTop );
}

//-------------------------------------------------------------------------------------------------
Bool GroupPanel_click( const ICoord2D *mouse, Bool cancel )
{
	auto inside = [ mouse ]( const IRegion2D &box )
	{
		return mouse->x >= box.lo.x && mouse->x < box.hi.x && mouse->y >= box.lo.y && mouse->y < box.hi.y;
	};

	// the ledge's point, the notch, slides the tray out or back in; the rest of the ledge is only steel
	if( s_ledgeShown && inside( s_ledgeBox ) )
	{
		if( inside( s_foldBox ) && ( !cancel || TheKeyboard->isCtrl() ) )
			s_trayOpen = !s_trayOpen;
		return TRUE;
	}

	for( Int r = 0; r < s_rowsBoxed; r++ )
	{
		if( !inside( s_rows[ r ].box ) )
			continue;

		// a right press is the list's and does nothing, so no order lands on the ground under it; while
		// the promotion screen is up the number keys are its columns, and a row must not buy a science
		if( ( cancel && !TheKeyboard->isCtrl() ) || TheControlBar->isPurchaseScienceVisible() )
			return TRUE;

		// the number key's own message: SelectionTranslator selects the squad, and a second press inside
		// its double-tap time takes the camera there, exactly as the key does
		TheMessageStream->appendMessage( (GameMessage::Type)( GameMessage::MSG_META_SELECT_TEAM0 + s_rows[ r ].squad ) );
		return TRUE;
	}

	// between the rows, the box is still the list's
	return s_rowsBoxed > 0 && inside( s_listBox );
}

//-------------------------------------------------------------------------------------------------
Bool GroupPanel_trayAvailable( void )
{
	return isValidHotkeySquadIndex( s_shownSquad ) && !s_buildables.empty();
}

//-------------------------------------------------------------------------------------------------
void GroupPanel_pressTrayEntry( Int index )
{
	if( !panelAlive() || index < 0 || index >= (Int)MAX_BUTTONS || s_buttons[ index ] == NULL
			|| s_buttons[ index ]->winIsHidden() )
		return;
	GameWindow *button = s_buttons[ index ];
	if( BitTest( button->winGetStatus(), WIN_STATUS_ENABLED ) )
	{
		// the press a click sends, which panelSystem turns into the squad's build order
		TheWindowManager->winSendSystemMsg( s_panel, GBM_SELECTED, (WindowMsgData)button, button->winGetWindowId() );
		AudioEventRTS click( "GUIClick" );
		if( TheAudio )
			TheAudio->addAudioEvent( &click );
	}
	else
	{
		AudioEventRTS refused( "GUIClickDisabled" );
		if( TheAudio )
			TheAudio->addAudioEvent( &refused );
	}
}

//-------------------------------------------------------------------------------------------------
void GroupPanel_squadChosen( Int squad )
{
	if( TheGlobalData->m_touchControls )
		return;		// no tray under touch: the TEAM key builds for the squad
	s_chosenSquad = isValidHotkeySquadIndex( squad ) ? squad : -1;
	s_chosenFrame = TheGameLogic->getFrame();
}
