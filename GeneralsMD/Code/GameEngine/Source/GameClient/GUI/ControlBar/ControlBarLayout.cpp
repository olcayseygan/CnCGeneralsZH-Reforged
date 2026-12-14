// ControlBar's layouts after layoutPanels' Classic pass: what Key Grid shares (a pane fitted onto a
// cell, the power bar stood on end, the windows hidden and put back), the touch HUD's drawn pieces and
// the bar's HudLayoutRects (GameClient/Display.h).  Client only.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <map>
#include <string>

#include "Common/File.h"
#include "Common/FileSystem.h"
#include "Common/FunctionLexicon.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OptionsCatalog.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/TouchUI.h"

/// the PowerWindow's draw before Key Grid stood it on end, W3DPowerDraw from ControlBar.wnd
static GameWinDrawFunc s_classicPowerDraw = NULL;

//-------------------------------------------------------------------------------------------------
/** The touch pieces, each drawn with its body's top left on a layout corner: the sheets
	* Tools/hud_touch_pc.py paints (ReforgedHudTouchPc<Side>), whose Clock marks Android's mode chip
	* draws.  The texel of that corner in each picture is the "; origin x y" line the script writes over
	* its MappedImage in ReforgedHudTouchPc<Side>.ini, read once a side. */
//-------------------------------------------------------------------------------------------------
static const Real TOUCH_PC_TEXELS_PER_DP = 3.125f;		///< hud_touch_pc.py's K
static std::map< std::string, Coord2D > s_touchPcOrigins;
static AsciiString s_touchPcOriginSide;

static const char *touchPcSide( void )
{
	const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	const AsciiString side = local ? local->getBaseSide() : AsciiString::TheEmptyString;
	if( side.compareNoCase( "GLA" ) == 0 )
		return "Gla";
	return side.compareNoCase( "China" ) == 0 ? "China" : "America";
}

static void loadTouchPcOrigins( const char *side )
{
	s_touchPcOrigins.clear();
	s_touchPcOriginSide = side;
	AsciiString path;
	path.format( "Data\\INI\\MappedImages\\HandCreated\\ReforgedHudTouchPc%s.ini", side );
	File *file = TheFileSystem->openFile( path.str(), File::READ );
	if( file == NULL )
	{
		DEBUG_LOG(( "TOUCH: no %s, the touch pieces are not drawn\n", path.str() ));
		return;
	}
	const Int size = file->size();
	char *text = file->readEntireAndClose();
	if( text == NULL )
		return;
	Coord2D origin = { 0.0f, 0.0f };
	for( Int at = 0; at < size; )
	{
		Int end = at;
		while( end < size && text[ end ] != '\n' )
			end++;
		const std::string line( text + at, end - at );
		Real x, y;
		char name[ 128 ];
		if( sscanf( line.c_str(), "; origin %f %f", &x, &y ) == 2 )
		{
			origin.x = x;
			origin.y = y;
		}
		else if( sscanf( line.c_str(), "MappedImage %127s", name ) == 1 )
			s_touchPcOrigins[ name ] = origin;
		at = end + 1;
	}
	delete [] text;
}

/// the piece's image and its body's origin texel, NULL when missing
static const Image *touchPcPiece( const char *piece, Coord2D *origin )
{
	if( TheMappedImageCollection == NULL || TheFileSystem == NULL )
		return NULL;
	const char *side = touchPcSide();
	if( s_touchPcOriginSide.compare( side ) != 0 )
		loadTouchPcOrigins( side );
	AsciiString name;
	name.format( "TouchP%s%s", piece, side );
	std::map< std::string, Coord2D >::const_iterator found = s_touchPcOrigins.find( name.str() );
	if( found == s_touchPcOrigins.end() )
		return NULL;
	*origin = found->second;
	return TheMappedImageCollection->findImageByName( name );
}

static Real touchPcPixelsPerTexel( void )
{
	return TouchUI_pixelsPerDpOn( TheDisplay->getWidth(), TheDisplay->getHeight() ) / TOUCH_PC_TEXELS_PER_DP;
}

Bool ControlBar_touchPieceSize( const char *piece, ICoord2D *size, ICoord2D *origin )
{
	Coord2D at;
	const Image *image = TheDisplay != NULL ? touchPcPiece( piece, &at ) : NULL;
	if( image == NULL )
		return FALSE;
	const Real k = touchPcPixelsPerTexel();
	size->x = REAL_TO_INT_FLOOR( image->getImageWidth() * k + 0.5f );
	size->y = REAL_TO_INT_FLOOR( image->getImageHeight() * k + 0.5f );
	origin->x = REAL_TO_INT_FLOOR( at.x * k + 0.5f );
	origin->y = REAL_TO_INT_FLOOR( at.y * k + 0.5f );
	return TRUE;
}

Bool ControlBar_drawTouchPiece( const char *piece, Int x, Int y )
{
	Coord2D at;
	const Image *image = TheDisplay != NULL ? touchPcPiece( piece, &at ) : NULL;
	if( image == NULL )
		return FALSE;
	const Real k = touchPcPixelsPerTexel();
	const Int x0 = REAL_TO_INT_FLOOR( x - at.x * k + 0.5f ), y0 = REAL_TO_INT_FLOOR( y - at.y * k + 0.5f );
	TheDisplay->drawImage( image, x0, y0, x0 + REAL_TO_INT_FLOOR( image->getImageWidth() * k + 0.5f ),
		y0 + REAL_TO_INT_FLOOR( image->getImageHeight() * k + 0.5f ) );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
static GameWindow *barWindow( const char *name )
{
	AsciiString full;
	full.format( "ControlBar.wnd:%s", name );
	return TheWindowManager->winGetWindowFromId( NULL, TheNameKeyGenerator->nameToKey( full ) );
}

//-------------------------------------------------------------------------------------------------
static IRegion2D screenRect( GameWindow *window )
{
	IRegion2D r;
	window->winGetScreenPosition( &r.lo.x, &r.lo.y );
	window->winGetSize( &r.hi.x, &r.hi.y );
	r.hi.x += r.lo.x;
	r.hi.y += r.lo.y;
	return r;
}

//-------------------------------------------------------------------------------------------------
/** Everything under `window` moved from `from` (the window's rectangle before) to `origin` at scale
	* `s`, through placeWindowAt so the placement record follows.  placeWindowAt leaves the children
	* standing on screen, so each child's rectangle read here is still the one it had before. */
//-------------------------------------------------------------------------------------------------
static void fitChildren( ControlBar *bar, GameWindow *window, const IRegion2D &from, const ICoord2D &origin, Real s )
{
	for( GameWindow *child = window->winGetChild(); child; child = child->winGetNext() )
	{
		const IRegion2D was = screenRect( child );
		IRegion2D now;
		now.lo.x = origin.x + REAL_TO_INT_FLOOR( ( was.lo.x - from.lo.x ) * s );
		now.lo.y = origin.y + REAL_TO_INT_FLOOR( ( was.lo.y - from.lo.y ) * s );
		now.hi.x = origin.x + REAL_TO_INT_CEIL( ( was.hi.x - from.lo.x ) * s );
		now.hi.y = origin.y + REAL_TO_INT_CEIL( ( was.hi.y - from.lo.y ) * s );
		bar->placeWindowAt( child, now );
		fitChildren( bar, child, from, origin, s );
	}
}

//-------------------------------------------------------------------------------------------------
/** `window` onto `to`, and what it holds scaled with it at one scale, the smaller of the two, from
	* `to`'s top left: a Classic pane (the construction timer, the beacon, the portrait) on a cell of
	* another shape keeps its own shape. */
//-------------------------------------------------------------------------------------------------
void ControlBar_fitWindowTree( ControlBar *bar, GameWindow *window, const IRegion2D &to )
{
	if( window == NULL )
		return;
	const IRegion2D from = screenRect( window );
	bar->placeWindowAt( window, to );
	if( from.width() <= 0 || from.height() <= 0 )
		return;
	const Real s = MIN( (Real)to.width() / from.width(), (Real)to.height() / from.height() );
	fitChildren( bar, window, from, to.lo, s );
}

//-------------------------------------------------------------------------------------------------
void ControlBar_standPowerOnEnd( GameWindow *power )
{
	GameWinDrawFunc vertical = TheFunctionLexicon ? TheFunctionLexicon->gameWinDrawFunc( NAMEKEY( "W3DPowerDrawV" ) ) : NULL;
	if( power != NULL && vertical != NULL && power->winGetDrawFunc() != vertical )
	{
		s_classicPowerDraw = power->winGetDrawFunc();
		power->winSetDrawFunc( vertical );
	}
}

//-------------------------------------------------------------------------------------------------
Int PowerRail_state( Int production, Int consumption, Int yellowRange )
{
	if( consumption <= 0 )
		return POWER_RAIL_GREEN;
	if( consumption > production )
		return POWER_RAIL_RED;
	return consumption > production - yellowRange ? POWER_RAIL_YELLOW : POWER_RAIL_GREEN;
}

//-------------------------------------------------------------------------------------------------
Int PowerRail_blocks( Int amount, Int production, Int consumption, Int blocks )
{
	const Int larger = MAX( production, consumption );
	if( amount <= 0 || larger <= 0 || blocks <= 0 )
		return 0;
	// amount / ( larger * 5 / 4 ) of the rail, to the nearest block
	const Int lit = (Int)( ( (Int64)amount * blocks * 8 + larger * 5 ) / ( (Int64)larger * 10 ) );
	return MIN( MAX( lit, 1 ), blocks );
}

//-------------------------------------------------------------------------------------------------
void ControlBar::getHudLayoutRects( HudLayoutRects *out ) const
{
	if( out == NULL )
		return;
	HudLayoutForScreen( TheDisplay ? TheDisplay->getWidth() : 0, TheDisplay ? TheDisplay->getHeight() : 0,
		TheGlobalData ? TheGlobalData->m_hudWidth : (Int)HUD_WIDTH_FULL, out );
}

//-------------------------------------------------------------------------------------------------
void ControlBar::hideForLayout( GameWindow *window )
{
	if( window == NULL || window->winIsHidden() )
		return;
	window->winHide( TRUE );
	m_layoutHidden.push_back( window );
}

//-------------------------------------------------------------------------------------------------
void ControlBar::restoreClassicWindows( void )
{
	for( size_t i = 0; i < m_layoutHidden.size(); i++ )
		m_layoutHidden[ i ]->winHide( FALSE );
	m_layoutHidden.clear();

	ControlBar_restoreKeyGridKeys();

	if( m_blockerSaved )
	{
		GameWindow *block = barWindow( "ControlBarProBlockInputProduction" );
		if( block != NULL )
			block->winEnable( m_blockerEnabled );
		m_blockerSaved = FALSE;
	}

	GameWindow *power = barWindow( "PowerWindow" );
	GameWinDrawFunc vertical = TheFunctionLexicon ? TheFunctionLexicon->gameWinDrawFunc( NAMEKEY( "W3DPowerDrawV" ) ) : NULL;
	if( power != NULL && vertical != NULL && s_classicPowerDraw != NULL && power->winGetDrawFunc() == vertical )
		power->winSetDrawFunc( s_classicPowerDraw );

	// the powers' tray laid out from scratch, plates and frame
	m_trayFramePlaced = FALSE;
	m_trayLaidOutFor = NULL;
	m_trayLaidOutMask = ~0u;
}

//-------------------------------------------------------------------------------------------------
GameWindow *ControlBar::getShownPowerShortcut( Int i ) const
{
	if( m_specialPowerShortcutButtons == NULL || i < 0 || i >= m_currentlyUsedSpecialPowersButtons || i >= MAX_SPECIAL_POWER_SHORTCUTS )
		return NULL;
	GameWindow *win = m_specialPowerShortcutButtons[ i ];
	return win != NULL && !win->winIsHidden() && GadgetButtonGetData( win ) != NULL ? win : NULL;
}

//-------------------------------------------------------------------------------------------------
void ControlBar::firePowerCell( GameWindow *cell )
{
	processCommandUI( cell, GBM_SELECTED );
}
