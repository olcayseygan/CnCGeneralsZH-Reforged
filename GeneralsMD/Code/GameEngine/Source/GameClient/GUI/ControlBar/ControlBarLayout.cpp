// ControlBar's layouts after layoutPanels' Classic pass: the phone's PC bar (layoutPhone), which seat
// gets it, its selection card, and what Key Grid shares with it (a pane fitted onto a cell, the power
// bar stood on end, the windows hidden and put back).  Nothing here is a pixel of its own, every
// rectangle comes from HudLayoutForPhone (GameClient/Display.h).  Client only.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/DeviceInsets.h"
#include "Common/FunctionLexicon.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OptionsCatalog.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/BodyModule.h"

extern WindowMsgHandledType ControlBar_portraitBarInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );	// ControlBarMultiSelect.cpp

/// the PowerWindow's draw before Key Grid stood it on end, W3DPowerDraw from ControlBar.wnd
static GameWinDrawFunc s_classicPowerDraw = NULL;
/// the right HUD's before the phone's card emptied it, W3DRightHUDDraw from ControlBar.wnd
static GameWinDrawFunc s_classicRightHUDDraw = NULL;
/// the portrait parent's before the phone gave it the card's readout (the .wnd's default draw)
static GameWinDrawFunc s_classicUnitSelectedDraw = NULL;
static GameWinInputFunc s_classicUnitSelectedInput = NULL;	///< and its input, GameWinBlockInput from ControlBar.wnd
static Bool s_unitSelectedImageCleared = FALSE;
static Bool s_queueImageCleared = FALSE;		///< the production queue's Classic well art, off in the card's row

//-------------------------------------------------------------------------------------------------
/** What the card says beside the portrait, copied from the selection in ControlBar::update (the client
	* pass, outside the render window, where the bar reads the logic for everything else) and drawn from
	* the copy, so the draw never touches an Object. */
//-------------------------------------------------------------------------------------------------
struct SelectionCardReadout
{
	Bool shown;
	UnicodeString name;
	Real health;					///< 0..1, below 0 for none (a multi-selection, a body without health)
	const Image *rank;		///< the veterancy chevron, NULL for a regular
};
static SelectionCardReadout s_card = { FALSE, UnicodeString(), -1.0f, NULL };
static DisplayString *s_cardName = NULL;

/// the head of a factory's queue, 0..1, below 0 while the tray holds no queue (updateBuildQueue)
static Real s_queueProgress = -1.0f;
void SelectionCard_setQueueProgress( Real progress )
{
	s_queueProgress = progress;
}

//-------------------------------------------------------------------------------------------------
/** WinUnitSelected's draw on the phone's card: the name on the label plate, the rank's chevrons under the
	* portrait, the health groove, and the queue head's progress bar at its tile's foot.  The portrait,
	* the upgrade cameos and the queue's buttons are windows and draw themselves; this one draws after
	* them (a newer child of the right HUD than the queue), so the bar stands on its tile. */
//-------------------------------------------------------------------------------------------------
static void drawSelectionCard( GameWindow *window, WinInstanceData *instData )
{
	if( !s_card.shown || TheControlBar == NULL || TheDisplay == NULL )
		return;
	HudLayoutRects hud;
	TheControlBar->getHudLayoutRects( &hud );
	const Real k = hud.scale;

	// the name: one bold line, left-aligned, shortened to fit (never cut mid-letter), over the rank's
	// place too when there is no rank
	IRegion2D text = hud.nameText;
	if( s_card.rank == NULL )
		text.hi.x = hud.rankRect.hi.x;
	if( s_cardName == NULL )
		s_cardName = TheDisplayStringManager->newDisplayString();
	if( s_cardName != NULL && text.width() > 4 )
	{
		GameFont *font = TheFontLibrary->getFont( "Arial", MAX( 7, REAL_TO_INT( 11 * k + 0.5f ) ), TRUE );
		if( s_cardName->getFont() != font )
			s_cardName->setFont( font );
		s_cardName->setWordWrap( 0 );
		const UnicodeString fitted = UIStyle::fitText( s_card.name, font, text.width() );
		if( s_cardName->getText().compare( fitted ) != 0 )
			s_cardName->setText( fitted );
		IRegion2D clip = text;
		s_cardName->setClipRegion( &clip );
		Int w, h;
		s_cardName->getSize( &w, &h );
		s_cardName->draw( text.lo.x, text.lo.y + ( text.height() - h ) / 2, GameMakeColor( 245, 245, 245, 255 ), GameMakeColor( 0, 0, 0, 255 ) );
	}

	// the rank's chevrons, their own shape, centred in their rect
	const IRegion2D &rank = hud.rankRect;
	if( s_card.rank != NULL && s_card.rank->getImageHeight() > 0 && rank.height() > 0 )
	{
		Int h = rank.height();
		Int w = h * s_card.rank->getImageWidth() / s_card.rank->getImageHeight();
		if( w > rank.width() )
		{
			w = rank.width();
			h = w * s_card.rank->getImageHeight() / s_card.rank->getImageWidth();
		}
		const Int x = rank.lo.x + ( rank.width() - w ) / 2, y = rank.lo.y + ( rank.height() - h ) / 2;
		TheDisplay->drawImage( s_card.rank, x, y, x + w, y + h );
	}

	// the health groove, its fill a pixel inside, green to yellow to red as the stock health bars go
	const IRegion2D &bar = hud.healthBar;
	if( s_card.health >= 0.0f && bar.width() > 2 && bar.height() > 2 )
	{
		const Real health = MIN( 1.0f, s_card.health );
		const Color fill = health > 0.5f ? GameMakeColor( 40, 210, 70, 255 )
			: ( health > 0.25f ? GameMakeColor( 230, 220, 0, 255 ) : GameMakeColor( 230, 0, 0, 255 ) );
		TheDisplay->drawFillRect( bar.lo.x, bar.lo.y, bar.width(), bar.height(), GameMakeColor( 0, 0, 0, 200 ) );
		const Int filled = REAL_TO_INT( ( bar.width() - 2 ) * health + 0.5f );
		if( filled > 0 )
			TheDisplay->drawFillRect( bar.lo.x + 1, bar.lo.y + 1, filled, bar.height() - 2, fill );
	}

	// the queue's head: a 3 high bar along its tile's foot, how far it has come
	if( s_queueProgress >= 0.0f )
	{
		const IRegion2D &cell = hud.trayCells[ 0 ];
		const Int barH = MAX( 2, REAL_TO_INT( 3 * k + 0.5f ) );
		TheDisplay->drawFillRect( cell.lo.x, cell.hi.y - barH, cell.width(), barH, GameMakeColor( 0, 0, 0, 220 ) );
		const Int filled = REAL_TO_INT( cell.width() * MIN( 1.0f, s_queueProgress ) + 0.5f );
		if( filled > 0 )
			TheDisplay->drawFillRect( cell.lo.x, cell.hi.y - barH, filled, barH, GameMakeColor( 255, 200, 40, 255 ) );
	}
}

/// WinUnitSelected spans the phone's card: a click on a type tile it does not cover with a
/// child goes on to the right HUD (portraitBarInput), not into the .wnd's GameWinBlockInput
static WindowMsgHandledType passToParent( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	return MSG_IGNORED;
}

//-------------------------------------------------------------------------------------------------
void ControlBar::updateSelectionCardReadout( void )
{
	s_card.shown = FALSE;
	if( !hasSelectionCard() )
		return;

	// the queue's bar only while the queue stands in the tray (updateBuildQueue sets it while it does)
	if( m_contextParent[ CP_BUILD_QUEUE ] == NULL || m_contextParent[ CP_BUILD_QUEUE ]->winIsHidden() )
		s_queueProgress = -1.0f;

	// a multi-selection: the focused type's name over its portrait, no rank or health of one unit
	if( m_currContext == CB_CONTEXT_MULTI_SELECT )
	{
		if( m_multiSelectFocus < 0 || m_multiSelectFocus >= m_multiSelectGroupCount )
			return;
		// the focused type and how many of it the selection holds, "Crusader x4"
		s_card.name.format( u"%ls  x%d", m_multiSelectGroupTemplate[ m_multiSelectFocus ]->getDisplayName().str(),
			m_multiSelectGroupSize[ m_multiSelectFocus ] );
		// the whole selection's health: its units' health summed over their maximums summed
		Real health = 0.0f, most = 0.0f;
		const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
		for( DrawableListCIt it = selected->begin(); it != selected->end(); ++it )
		{
			const Object *member = *it ? ( *it )->getObject() : NULL;
			const BodyModuleInterface *body = member ? member->getBodyModule() : NULL;
			if( body == NULL || body->getMaxHealth() <= 0.0f )
				continue;
			health += body->getHealth();
			most += body->getMaxHealth();
		}
		s_card.health = most > 0.0f ? health / most : -1.0f;
		s_card.rank = NULL;
		s_card.shown = TRUE;
		return;
	}

	Drawable *draw = m_currentSelectedDrawable;
	const Object *obj = draw ? draw->getObject() : NULL;
	if( obj == NULL || TheInGameUI->getSelectCount() != 1 )
		return;

	// the drawable's template: a disguised enemy reads as what it wears, as its portrait does
	s_card.name = draw->getTemplate()->getDisplayName();
	const BodyModuleInterface *body = obj->getBodyModule();
	s_card.health = body && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : -1.0f;
	s_card.rank = calculateVeterancyOverlayForObject( obj );
	s_card.shown = TRUE;
}

//-------------------------------------------------------------------------------------------------
static GameWindow *barWindow( const char *name )
{
	AsciiString full;
	full.format( "ControlBar.wnd:%s", name );
	return TheWindowManager->winGetWindowFromId( NULL, TheNameKeyGenerator->nameToKey( full ) );
}

//-------------------------------------------------------------------------------------------------
/** A cell's button inside the card art's well: `side` design pixels in on the left, top and right, and
	* `foot` on the bottom (0 leaves it standing on the cell's foot). */
//-------------------------------------------------------------------------------------------------
IRegion2D ControlBar_wellInset( const IRegion2D &cell, Real k, Int side, Int foot )
{
	const Int s = MAX( 1, REAL_TO_INT( side * k + 0.5f ) );
	const Int f = foot > 0 ? MAX( 1, REAL_TO_INT( foot * k + 0.5f ) ) : 0;
	IRegion2D r = cell;
	r.lo.x += s;
	r.lo.y += s;
	r.hi.x -= s;
	r.hi.y -= f;
	return r;
}

/// a tray tile's cameo: 2 in from its well's edges at 1080 and the art's 5:4 centred in what is left
static IRegion2D trayCameo( const IRegion2D &cell, Real k )
{
	return HudFitAspect( ControlBar_wellInset( cell, k, 2, 2 ), HUD_CAMEO_ART_W, HUD_CAMEO_ART_H );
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
Bool ControlBar::wantsPhoneLayout( void ) const
{
	if( TheGlobalData == NULL || !TouchUI_enabled() || TheGlobalData->m_touchLayout != TOUCH_LAYOUT_PC )
		return FALSE;
	return seatTakesOwnLayout();
}

//-------------------------------------------------------------------------------------------------
Bool ControlBar::seatTakesOwnLayout( void ) const
{
	if( TheGameLogic == NULL || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame()
			|| TheGameLogic->isInReplayGame() )
		return FALSE;

	// initWindows lays the bar out before it has looked the windows up (and the old tree may still
	// stand, queued for destruction): the Classic pass only, and update() lays the bar out after
	if( m_rightHUDWindow == NULL || m_rightHUDUnitSelectParent == NULL || m_contextParent[ CP_COMMAND ] == NULL )
		return FALSE;

	// observers and a defeated player keep the Classic bar
	if( m_isObserverCommandBar )
		return FALSE;
	if( m_controlBarSchemeManager != NULL && m_controlBarSchemeManager->getCurrentSide().compareNoCase( "Observer" ) == 0 )
		return FALSE;
	const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	return local != NULL && local->isPlayerActive() && !local->isPlayerObserver();
}

//-------------------------------------------------------------------------------------------------
void ControlBar::getHudLayoutRects( HudLayoutRects *out ) const
{
	if( out == NULL )
		return;
	if( m_phoneLayout )
	{
		const DeviceInsets &insets = TheDeviceInsets();
		HudLayoutForPhone( TheDisplay ? TheDisplay->getWidth() : 0, TheDisplay ? TheDisplay->getHeight() : 0,
			insets.left, insets.top, insets.right, insets.bottom, out );
		return;
	}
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
// The money readout centred in the phone's glass.  The scheme's alignment comes back for the Classic
// bar unless a scheme set since gave its own: the saved one is kept with the side it was read under.
//-------------------------------------------------------------------------------------------------
static Bool s_moneySaved = FALSE;
static Bool s_moneyCentered = FALSE;
static Int s_moneyLeftMargin = 0;
static AsciiString s_moneySide;

static TextData *moneyText( GameWindow *money )
{
	if( money == NULL || !BitTest( money->winGetStyle(), GWS_STATIC_TEXT ) )
		return NULL;
	return (TextData *)money->winGetUserData();
}

/// the money readout centred, the scheme's alignment saved the first time for restoreClassicWindows
static void centreMoneyText( GameWindow *money, ControlBarSchemeManager *schemes )
{
	TextData *text = moneyText( money );
	if( text == NULL )
		return;
	if( !s_moneySaved )
	{
		s_moneyCentered = text->centered;
		s_moneyLeftMargin = text->leftMargin;
		s_moneySide = schemes ? schemes->getCurrentSide() : AsciiString::TheEmptyString;
		s_moneySaved = TRUE;
	}
	text->centered = TRUE;
	text->leftMargin = 0;
}

//-------------------------------------------------------------------------------------------------
void ControlBar::restoreClassicWindows( void )
{
	for( size_t i = 0; i < m_layoutHidden.size(); i++ )
		m_layoutHidden[ i ]->winHide( FALSE );
	m_layoutHidden.clear();

	ControlBar_restoreKeyGridKeys();
	if( s_moneySaved )
	{
		TextData *text = moneyText( barWindow( "MoneyDisplay" ) );
		if( text != NULL && m_controlBarSchemeManager != NULL
				&& m_controlBarSchemeManager->getCurrentSide().compare( s_moneySide.str() ) == 0 )
		{
			text->centered = s_moneyCentered;
			text->leftMargin = s_moneyLeftMargin;
		}
		s_moneySaved = FALSE;
	}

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

	GameWinDrawFunc noDraw = TheFunctionLexicon ? TheFunctionLexicon->gameWinDrawFunc( NAMEKEY( "W3DNoDraw" ) ) : NULL;
	if( m_rightHUDWindow != NULL && noDraw != NULL && s_classicRightHUDDraw != NULL && m_rightHUDWindow->winGetDrawFunc() == noDraw )
		m_rightHUDWindow->winSetDrawFunc( s_classicRightHUDDraw );

	if( m_rightHUDUnitSelectParent != NULL )
	{
		if( s_classicUnitSelectedDraw != NULL && m_rightHUDUnitSelectParent->winGetDrawFunc() == drawSelectionCard )
			m_rightHUDUnitSelectParent->winSetDrawFunc( s_classicUnitSelectedDraw );
		if( s_classicUnitSelectedInput != NULL && m_rightHUDUnitSelectParent->winGetInputFunc() == passToParent )
			m_rightHUDUnitSelectParent->winSetInputFunc( s_classicUnitSelectedInput );
		if( s_unitSelectedImageCleared )
			m_rightHUDUnitSelectParent->winSetStatus( WIN_STATUS_IMAGE );
	}
	s_unitSelectedImageCleared = FALSE;
	if( s_queueImageCleared && m_contextParent[ CP_BUILD_QUEUE ] != NULL )
		m_contextParent[ CP_BUILD_QUEUE ]->winSetStatus( WIN_STATUS_IMAGE );
	s_queueImageCleared = FALSE;
	s_card.shown = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** The frame covers the screen: the window manager hands the pointer to a top-level window by its
	* rectangle first, and the phone's plates run along the top.  It is SEE_THRU and
	* passes what it is given (ControlBarInput), so only the blockers stop a click.  Its children are moved
	* the other way so they stand where they stood on screen. */
//-------------------------------------------------------------------------------------------------
void ControlBar::standFrameOverScreen( const HudLayoutRects &hud )
{
	GameWindow *parent = m_contextParent[ CP_MASTER ];
	ICoord2D at;
	parent->winGetScreenPosition( &at.x, &at.y );
	for( GameWindow *child = parent->winGetChild(); child; child = child->winGetNext() )
	{
		Int x, y;
		child->winGetPosition( &x, &y );
		child->winSetPosition( x + at.x - hud.screen.lo.x, y + at.y - hud.screen.lo.y );
	}
	parent->winSetPosition( hud.screen.lo.x, hud.screen.lo.y );
	parent->winSetSize( hud.screen.width(), hud.screen.height() );
	m_panelOrigin = hud.screen.lo;
	// neither minimises (switchControlBarStage); a bar a script hid stays hidden
	if( m_currentControlBarStage != CONTROL_BAR_STAGE_HIDDEN )
		m_currentControlBarStage = CONTROL_BAR_STAGE_DEFAULT;
}

//-------------------------------------------------------------------------------------------------
/** The phone's selection card, between the radar and the grid: the right HUD covers the card, so a click on any of it reaches its tiles (portraitBarInput),
	* and draws nothing there itself (the card's plate is the layout background's).  The portrait, name,
	* rank and health stand in `portrait`; beside or under them the tray holds a multi-selection's type
	* tiles (layoutMultiSelectTiles) or a factory's queue (updateBuildQueue), never both, or a single
	* unit's upgrade cameos.  A tray cell the layout has no room for hides what would stand in it. */
//-------------------------------------------------------------------------------------------------
void ControlBar::layoutSelectionCard( const HudLayoutRects &hud )
{
	placeWindowAt( m_rightHUDWindow, hud.card );
	// its input passes clicks off the medallion and the plate to the world (Classic keeps it once a
	// multi-selection has set it, as before)
	m_rightHUDWindow->winSetInputFunc( ControlBar_portraitBarInput );
	GameWinDrawFunc noDraw =TheFunctionLexicon ? TheFunctionLexicon->gameWinDrawFunc( NAMEKEY( "W3DNoDraw" ) ) : NULL;
	if( noDraw != NULL && m_rightHUDWindow->winGetDrawFunc() != noDraw )
	{
		s_classicRightHUDDraw = m_rightHUDWindow->winGetDrawFunc();
		m_rightHUDWindow->winSetDrawFunc( noDraw );
	}
	// The portrait's parent spans the card: the picture in the medallion and the upgrade cameos in the
	// tray are its children, so both stay inside it (tooltips).  A click it does not give a child goes on
	// to the right HUD (passToParent: a type tile's, portraitBarInput).  Its painted well (the Classic
	// 3x3) goes, and it draws the name, rank, health and the queue's progress instead
	placeWindowAt( m_rightHUDUnitSelectParent, hud.card );
	if( BitTest( m_rightHUDUnitSelectParent->winGetStatus(), WIN_STATUS_IMAGE ) )
	{
		m_rightHUDUnitSelectParent->winClearStatus( WIN_STATUS_IMAGE );
		s_unitSelectedImageCleared = TRUE;
	}
	if( m_rightHUDUnitSelectParent->winGetDrawFunc() != drawSelectionCard )
	{
		s_classicUnitSelectedDraw = m_rightHUDUnitSelectParent->winGetDrawFunc();
		m_rightHUDUnitSelectParent->winSetDrawFunc( drawSelectionCard );
	}
	if( m_rightHUDUnitSelectParent->winGetInputFunc() != passToParent )
	{
		s_classicUnitSelectedInput = m_rightHUDUnitSelectParent->winGetInputFunc();
		m_rightHUDUnitSelectParent->winSetInputFunc( passToParent );
	}
	// the portrait at the art's own shape (120x96) in the medallion's well, which is a little wider
	placeWindowAt( m_rightHUDCameoWindow, HudFitAspect( hud.portrait, HUD_CAMEO_ART_W, HUD_CAMEO_ART_H ) );

	// a single unit's upgrades: the small strip under the name
	for( Int i = 0; i < MAX_RIGHT_HUD_UPGRADE_CAMEOS; i++ )
	{
		if( i < HUD_UPGRADE_ICONS )
			placeWindowAt( m_rightHUDUpgradeCameos[ i ], HudFitAspect( hud.upgradeIcons[ i ], HUD_CAMEO_ART_W, HUD_CAMEO_ART_H ) );
		else
			hideForLayout( m_rightHUDUpgradeCameos[ i ] );
	}

	// a factory's queue in the tray, ButtonQueue01.. left to right, its Classic well art off.
	// ponytail: the tray holds six at most, so the queue's later entries do not show (and cannot be
	// cancelled from here); a "+3" if the owner wants them (todo #1181)
	GameWindow *queue = m_contextParent[ CP_BUILD_QUEUE ];
	if( queue != NULL )
	{
		IRegion2D trayBox = hud.tray;
		if( hud.trayCellCount > 0 )
		{
			trayBox = hud.trayCells[ 0 ];
			trayBox.hi = hud.trayCells[ hud.trayCellCount - 1 ].hi;
		}
		placeWindowAt( queue, trayBox );
		if( BitTest( queue->winGetStatus(), WIN_STATUS_IMAGE ) )
		{
			queue->winClearStatus( WIN_STATUS_IMAGE );
			s_queueImageCleared = TRUE;
		}
		for( Int i = 0; i < MAX_BUILD_QUEUE_BUTTONS; i++ )
		{
			AsciiString name;
			name.format( "ButtonQueue%02d", i + 1 );
			GameWindow *button = barWindow( name.str() );
			if( i < hud.trayCellCount )
				placeWindowAt( button, trayCameo( hud.trayCells[ i ], hud.scale ) );
			else
				hideForLayout( button );
		}
	}
	if( !m_multiSelectTiles.empty() )
		layoutMultiSelectTiles( (Int)m_multiSelectTiles.size() );
}

//-------------------------------------------------------------------------------------------------
/** layoutPanels' second half on the phone's PC layout (HudLayoutForPhone): the Classic pass has put
	* every window where the Classic bar has it, and this moves ControlBar.wnd's windows onto the phone's
	* cells through placeWindowAt only, so a later Classic pass finds the record
	* true.  The steel under them is W3DControlBar's drawPhoneBackground, from the same rectangles. */
//-------------------------------------------------------------------------------------------------
void ControlBar::layoutPhone( void )
{
	GameWindow *parent = m_contextParent[ CP_MASTER ];
	if( parent == NULL || TheDisplay == NULL )
		return;
	HudLayoutRects hud;
	getHudLayoutRects( &hud );
	standFrameOverScreen( hud );

	// what the world must not take a click through, for the group panel and InGameUI
	m_panelRect[ CB_PANEL_LEFT ] = hud.phoneRadarTower;
	m_panelRect[ CB_PANEL_CENTER ] = hud.phoneBody;
	m_panelRect[ CB_PANEL_RIGHT ] = hud.phoneGridTower;

	// the top: menu, chat and beacon at the left, the general at the right, the money's glass with the
	// power rail in its foot between; the idle worker leads the select row on the grid tower's step
	placeWindowAt( barWindow( "ButtonOptions" ), hud.menuButton );
	placeWindowAt( barWindow( "PopupCommunicator" ), hud.diplomacyButton );
	placeWindowAt( barWindow( "ButtonPlaceBeacon" ), hud.beaconButton );
	placeWindowAt( barWindow( "ButtonGeneral" ), hud.generalButton );
	placeWindowAt( barWindow( "ButtonIdleWorker" ), hud.workerButton );
	GameWindow *money = barWindow( "MoneyDisplay" );
	placeWindowAt( money, hud.money );
	centreMoneyText( money, m_controlBarSchemeManager );
	placeWindowAt( barWindow( "PowerWindow" ), hud.powerRail );

	// the radar in the left tower, EA's under-attack lamp on its top right corner at its own size
	placeWindowAt( barWindow( "LeftHUD" ), hud.radar );
	if( m_radarAttackGlowWindow != NULL )
	{
		ICoord2D size;
		m_radarAttackGlowWindow->winGetSize( &size.x, &size.y );
		IRegion2D lamp;
		lamp.lo.x = hud.radar.hi.x - size.x;
		lamp.lo.y = hud.radar.lo.y;
		lamp.hi.x = hud.radar.hi.x;
		lamp.hi.y = hud.radar.lo.y + size.y;
		placeWindowAt( m_radarAttackGlowWindow, lamp );
	}

	// the four selection keys in the select row after the worker, shown whatever Classic hides
	// (showIdleButtons)
	static const char *const selectNames[ HUD_PHONE_SELECT_KEYS ] =
	{
		"ButtonSelectArmy", "ButtonIdleInfantry", "ButtonIdleVehicle", "ButtonIdleAircraft"
	};
	for( Int i = 0; i < HUD_PHONE_SELECT_KEYS; i++ )
	{
		GameWindow *key = barWindow( selectNames[ i ] );
		placeWindowAt( key, hud.selectKeys[ i ] );
		if( key != NULL )
			key->winHide( FALSE );
	}

	// The blockers on the steel: the radar's over its tower, the production plate's over the bar (it is
	// disabled in ControlBar.wnd, where the command grid blocks, but the bar blocks with nothing selected
	// too), the upgrades' over the grid's tower, the money's (which the phone's money needs not) over the
	// tower's step and the general's over the money's glass.  The gaps between the top keys are the world's
	placeWindowAt( barWindow( "ControlBarProBlockInputRadar" ), hud.phoneRadarTower );
	GameWindow *bodyBlock = barWindow( "ControlBarProBlockInputProduction" );
	if( bodyBlock != NULL )
	{
		if( !m_blockerSaved )
		{
			m_blockerEnabled = BitTest( bodyBlock->winGetStatus(), WIN_STATUS_ENABLED ) ? TRUE : FALSE;
			m_blockerSaved = TRUE;
		}
		bodyBlock->winEnable( TRUE );
		placeWindowAt( bodyBlock, hud.phoneBody );
	}
	placeWindowAt( barWindow( "ControlBarProBlockInputUpgrades" ), hud.phoneGridTower );
	placeWindowAt( barWindow( "ControlBarProBlockInputMoney" ), hud.phoneSelectStep );
	placeWindowAt( barWindow( "ControlBarProBlockInputGenPowerButton" ), hud.phoneTopMoney );

	// the selection's commands, ButtonCommand01..07 over 08..14 in the right tower, and the panes that
	// stand in for them
	placeWindowAt( m_contextParent[ CP_COMMAND ], hud.phoneGridTower );
	IRegion2D grid = hud.stripButtons[ 0 ];
	grid.hi = hud.stripButtons[ HUD_STRIP_BUTTONS - 1 ].hi;
	// each key at the cameo's 5:4 in its well, never squeezed to the well's shape
	for( Int i = 0; i < HUD_STRIP_BUTTONS && i < MAX_COMMANDS_PER_SET; i++ )
		placeWindowAt( m_commandWindows[ i ], HudFitAspect( hud.stripButtons[ i ], HUD_CAMEO_ART_W, HUD_CAMEO_ART_H ) );
	ControlBar_fitWindowTree( this, m_contextParent[ CP_UNDER_CONSTRUCTION ], grid );
	ControlBar_fitWindowTree( this, m_contextParent[ CP_OCL_TIMER ], grid );
	ControlBar_fitWindowTree( this, m_contextParent[ CP_BEACON ], grid );

	layoutSelectionCard( hud );

	// what the phone's bar has no place for: the bar's size keys (it does not minimise), the general's
	// rank bar (the General key flashes for a point to spend), the general's portrait and flag the
	// Classic right panel shows with nothing selected
	static const char *const hiddenNames[] =
	{
		"ButtonLarge", "ButtonSmall", "ButtonMedium", "GeneralsExp", "ExpBarForeground", "WinGeneralPortrait", "WinFlag",
		"ObserverPlayerInfoWindow", "ObserverPlayerListWindow",
	};
	for( Int i = 0; i < (Int)( sizeof( hiddenNames ) / sizeof( hiddenNames[ 0 ] ) ); i++ )
		hideForLayout( barWindow( hiddenNames[ i ] ) );

	fitRadarToMap( TRUE );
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
