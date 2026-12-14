// ControlBar's layouts after layoutPanels' Classic pass: the phone's PC bar (layoutPhone), which seat
// gets it, its selection card, and what Key Grid shares with it (a pane fitted onto a cell, the power
// bar stood on end, the windows hidden and put back).  Nothing here is a pixel of its own, every
// rectangle comes from HudLayoutForPhone (GameClient/Display.h).  Client only.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <map>
#include <string>
#include <utility>

#include "Common/DeviceInsets.h"
#include "Common/File.h"
#include "Common/FileSystem.h"
#include "Common/FunctionLexicon.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OptionsCatalog.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/DirectStrikeHud.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/TouchControls.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ProductionUpdate.h"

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
/** What the strip's chips say under their pictures, copied from the selection in ControlBar::update (the
	* client pass, outside the render window, where the bar reads the logic for everything else) and drawn
	* from the copy, so the draw never touches an Object. */
//-------------------------------------------------------------------------------------------------
struct SelectionCardReadout
{
	Bool shown;
	Real health;					///< 0..1 the selection's health summed, below 0 for none (a body without health)
	Int count;						///< how many of the shown type, 0 for one alone
	Real groupHealth[ MAX_MULTI_SELECT_GROUPS ];	///< each type's own health summed, below 0 for none
};
static SelectionCardReadout s_card = { FALSE, -1.0f, 0, { 0.0f } };

/// the strip as layoutPhoneStrip last laid it, for W3DControlBar's draw and TouchControls' page key
static PhoneStripState s_strip;
const PhoneStripState &ControlBar_phoneStrip( void )
{
	return s_strip;
}

/// the command windows' own draws, put back by restoreClassicWindows; a glyph key's window draws nothing
static GameWinDrawFunc s_commandDraw[ MAX_COMMANDS_PER_SET ];
/// a type tile's own draw, while the strip draws its picture in the chip under the rim
static GameWinDrawFunc s_tileDraw = NULL;
/// the minimap folded away when layoutPhone last ran; layoutPhoneStrip lays the bar again when it changes
static Bool s_layoutFolded = FALSE;

/// a key's own draw, kept while its C piece stands under it and the window draws nothing
struct SavedKeyDraw { GameWindow *window; GameWinDrawFunc draw; };
static std::vector< SavedKeyDraw > s_keyDraws;

static GameWinDrawFunc noDrawFunc( void )
{
	return TheFunctionLexicon ? TheFunctionLexicon->gameWinDrawFunc( NAMEKEY( "W3DNoDraw" ) ) : NULL;
}

void ControlBar_forgetPhoneWindows( void )
{
	s_keyDraws.clear();
	for( Int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
		s_commandDraw[ i ] = NULL;
	s_strip.shown = FALSE;
}

static void keyDrawsNothing( GameWindow *window )
{
	GameWinDrawFunc noDraw = noDrawFunc();
	if( window == NULL || noDraw == NULL || window->winGetDrawFunc() == noDraw )
		return;
	const SavedKeyDraw saved = { window, window->winGetDrawFunc() };
	s_keyDraws.push_back( saved );
	window->winSetDrawFunc( noDraw );
}

//-------------------------------------------------------------------------------------------------
/** The phone's C pieces, each drawn with its body's top left on a layout corner.  The texel of that
	* corner in each picture is the "; origin x y" line hud_touch_pc.py writes over its MappedImage in
	* ReforgedHudTouchPc<Side>.ini, read once a side; a few differ by side (China's crested slices). */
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
		DEBUG_LOG(( "PHONE: no %s, the C pieces are not drawn\n", path.str() ));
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

Bool ControlBar_drawTouchPieceWedge( const char *piece, Int cx, Int cy, Real fromDegrees, Real sweepDegrees, Color color )
{
	Coord2D at;
	const Image *image = TheDisplay != NULL ? touchPcPiece( piece, &at ) : NULL;
	if( image == NULL )
		return FALSE;
	const Real k = touchPcPixelsPerTexel();
	const Int halfWidth = REAL_TO_INT_FLOOR( image->getImageWidth() * k / 2.0f + 0.5f );
	const Int halfHeight = REAL_TO_INT_FLOOR( image->getImageHeight() * k / 2.0f + 0.5f );
	TheDisplay->drawImageWedge( image, cx - halfWidth, cy - halfHeight, cx + halfWidth, cy + halfHeight, fromDegrees, sweepDegrees, color );
	return TRUE;
}

Bool ControlBar_drawTouchNine( const char *kind, const IRegion2D &box )
{
	static const char *const PARTS[ ControlBarScheme::FRAME_PIECE_COUNT ] = { "TL", "T", "TR", "L", "C", "R", "BL", "B", "BR" };
	const Image *images[ ControlBarScheme::FRAME_PIECE_COUNT ];
	Coord2D origins[ ControlBarScheme::FRAME_PIECE_COUNT ];
	for( Int part = 0; part < ControlBarScheme::FRAME_PIECE_COUNT; part++ )
	{
		AsciiString name( kind );
		name.concat( PARTS[ part ] );
		images[ part ] = TheDisplay != NULL ? touchPcPiece( name.str(), &origins[ part ] ) : NULL;
		if( images[ part ] == NULL )
			return FALSE;
	}
	// hud_touch_pc.py's nine_master: the top left slice carries the shadow's margin past the body (its origin) and
	// the corner; the far slices the corner and the margin past it
	const Real k = touchPcPixelsPerTexel();
	const Int margin = REAL_TO_INT_FLOOR( origins[ 0 ].x * k + 0.5f );
	const Int corner = MIN( REAL_TO_INT_FLOOR( images[ 0 ]->getImageWidth() * k + 0.5f ) - margin, MIN( box.width(), box.height() ) / 2 );
	const Int xs[ 4 ] = { box.lo.x - margin, box.lo.x + corner, box.hi.x - corner, box.hi.x + margin };
	const Int ys[ 4 ] = { box.lo.y - margin, box.lo.y + corner, box.hi.y - corner, box.hi.y + margin };
	for( Int part = 0; part < ControlBarScheme::FRAME_PIECE_COUNT; part++ )
		TheDisplay->drawImage( images[ part ], xs[ part % 3 ], ys[ part / 3 ], xs[ part % 3 + 1 ], ys[ part / 3 + 1 ] );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// a key's word: GDI points, so its em is 4/3 of this, the mockups' 12 dp caps; a word that does not fit a
/// point smaller takes its short form
static const Real PHONE_WORD_DP = 9.0f;
static const char *const PHONE_HUD_FACE = "Bahnschrift SemiBold Condensed";	///< the mockups' face, Windows' own
static const WideChar PHONE_CUT_MARK = 0x2026;		///< UIStyle::abbreviate's last resort, a word cut short

Bool ControlBar_touchKeyWordShown( const UnicodeString &fitted )
{
	const Int length = fitted.getLength();
	return length > 0 && fitted.getCharAt( length - 1 ) != PHONE_CUT_MARK;
}

UnicodeString ControlBar_touchKeyShortForm( const UnicodeString &word )
{
	const Int length = word.getLength();
	UnicodeString dropped;
	if( length < 4 )
		return dropped;
	dropped.concat( word.getCharAt( 0 ) );
	for( Int at = 1; at + 1 < length; at++ )
	{
		const WideChar letter = word.getCharAt( at );
		switch( letter )
		{
			case u'A': case u'E': case u'I': case u'O': case u'U':
			case u'a': case u'e': case u'i': case u'o': case u'u':
				break;
			default:
				dropped.concat( letter );
		}
	}
	dropped.concat( word.getCharAt( length - 1 ) );
	return dropped.getLength() < length ? dropped : UnicodeString();
}

UnicodeString ControlBar_fitTouchKeyWord( const UnicodeString &word, Int widest, UIStyle::TextMeasure measure, void *context, Int language )
{
	const UnicodeString dropped = ControlBar_touchKeyShortForm( word );
	UnicodeString fitted = UIStyle::abbreviate( word, dropped, widest, language, measure, context );
	// narrower still, the dropped form's head, down to three letters (CAPTURE to CPTR, CPT)
	for( Int keep = dropped.getLength() - 1; keep >= 3 && !ControlBar_touchKeyWordShown( fitted ); keep-- )
	{
		UnicodeString head;
		for( Int at = 0; at < keep; at++ )
			head.concat( dropped.getCharAt( at ) );
		fitted = UIStyle::abbreviate( word, head, widest, language, measure, context );
	}
	return fitted;
}

/// a key word's width in the font the context names, as UIStyle's own fit measures it
static Int touchKeyWordWidth( const UnicodeString &text, void *context )
{
	DisplayString *string = TheDisplayStringManager->newDisplayString();
	string->setFont( (GameFont *)context );
	string->setText( text );
	Int width = 0, height = 0;
	string->getSize( &width, &height );
	TheDisplayStringManager->freeDisplayString( string );
	return width;
}

/** Draws text into its slot's string, a size smaller at a time to the floor; past the floor a figure or a
	* name is abbreviated, a key's word (whole) takes its inner vowels out (GUARD to GRD: English cuts only a
	* word of six letters so) and is left off only when not even that fits. */
static void drawTouchFitted( Int slot, const UnicodeString &text, const IRegion2D &box, Color ink, Real sizeDp, Bool right, Bool whole )
{
	static DisplayString *strings[ PHONE_WORD_SLOTS ];
	if( slot < 0 || slot >= PHONE_WORD_SLOTS || text.isEmpty() || TheDisplay == NULL || box.width() <= 4 )
		return;
	if( strings[ slot ] == NULL )
		strings[ slot ] = TheDisplayStringManager->newDisplayString();
	DisplayString *string = strings[ slot ];
	const Real perDp = TouchUI_pixelsPerDpOn( TheDisplay->getWidth(), TheDisplay->getHeight() );
	string->setWordWrap( 0 );
	// a size smaller at a time to the floor before a letter goes, so a word is abbreviated only past it
	const Real floorDp = sizeDp < TOUCH_TEXT_SMALL_DP ? sizeDp - 1.0f : TOUCH_TEXT_SMALL_DP;
	const Int floor = MAX( 7, REAL_TO_INT( floorDp * perDp + 0.5f ) );
	Int points = MAX( floor, REAL_TO_INT( sizeDp * perDp + 0.5f ) );
	GameFont *font = NULL;
	UnicodeString fitted;
	for( ;; )
	{
		font = TheFontLibrary->getFont( PHONE_HUD_FACE, points, FALSE );
		if( font == NULL )
			return;
		fitted = whole ? ControlBar_fitTouchKeyWord( text, box.width() - 2, touchKeyWordWidth, font, TheGlobalData->m_textLanguage )
			: UIStyle::fitText( text, font, box.width() - 2 );
		if( points <= floor || fitted.compare( text ) == 0 )
			break;
		points--;
	}
	if( whole && !ControlBar_touchKeyWordShown( fitted ) )
		return;
	if( string->getFont() != font )
		string->setFont( font );
	if( string->getText().compare( fitted ) != 0 )
		string->setText( fitted );
	Int w, h;
	string->getSize( &w, &h );
	const Int x = right ? box.hi.x - w : box.lo.x + ( box.width() - w ) / 2;
	string->draw( x, box.lo.y + ( box.height() - h ) / 2, ink, GameMakeColor( 0, 0, 0, 255 ) );
}

void ControlBar_drawTouchText( Int slot, const UnicodeString &text, const IRegion2D &box, Color ink, Real sizeDp, Bool right )
{
	drawTouchFitted( slot, text, box, ink, sizeDp, right, FALSE );
}

void ControlBar_drawTouchWord( Int slot, const UnicodeString &text, const IRegion2D &box, Bool dim )
{
	const Color ink = dim ? GameMakeColor( 140, 140, 140, 255 ) : GameMakeColor( 240, 236, 220, 255 );
	drawTouchFitted( slot, text, box, ink, PHONE_WORD_DP, FALSE, TRUE );
}

/// the head of a factory's queue, 0..1, below 0 while the tray holds no queue (updateBuildQueue)
static Real s_queueProgress = -1.0f;
void SelectionCard_setQueueProgress( Real progress )
{
	s_queueProgress = progress;
}

/// the queue's entries past the tray's cells, the last cell standing for them (populateBuildQueue)
static Int s_queueMore = 0;
void SelectionCard_setQueueMore( Int more )
{
	s_queueMore = more;
}

static const Real QUEUE_BAR_DP = 5.0f;				///< the head's progress bar, in its chip's lower well
static const Real QUEUE_BAR_SIDE_DP = 7.0f;		///< and in from the chip's sides, inside the well
static const Real QUEUE_BADGE_DP = 20.0f;			///< the Pip piece, the "+N" badge
static const Real QUEUE_WELL_FOOT_DP = 4.0f;		///< a chip's lower well over its foot (hud_touch_pc.py's key frame)

//-------------------------------------------------------------------------------------------------
/** WinUnitSelected's draw on the phone: the queue head's progress bar at its chip's foot.  The portrait,
	* the type tiles and the queue's buttons are windows and draw themselves; this one draws after them (a
	* newer child of the right HUD than the queue), so the bar stands on its chip. */
//-------------------------------------------------------------------------------------------------
static void drawSelectionCard( GameWindow *window, WinInstanceData *instData )
{
	if( TheControlBar == NULL || TheDisplay == NULL )
		return;
	HudLayoutRects hud;
	TheControlBar->getHudLayoutRects( &hud );
	const Real perDp = TouchUI_pixelsPerDpOn( hud.screen.width(), hud.screen.height() );
	auto px = [ perDp ]( Real dp ) { return REAL_TO_INT_FLOOR( dp * perDp + 0.5f ); };
	const Real band = HudPhoneStripMetricsFor( hud.phoneCompact ).band;

	// the queue's head: a bar in its chip's lower well (the band under the picture), how far it has come
	if( s_queueProgress >= 0.0f && hud.trayCellCount > 0 )
	{
		const IRegion2D &cell = hud.trayCells[ 0 ];
		const Int barX = cell.lo.x + px( QUEUE_BAR_SIDE_DP ), barW = cell.width() - 2 * px( QUEUE_BAR_SIDE_DP );
		const Int barH = px( QUEUE_BAR_DP );
		const Int barY = cell.hi.y - px( QUEUE_WELL_FOOT_DP + band / 2.0f ) - barH / 2;
		TheDisplay->drawFillRect( barX, barY, barW, barH, GameMakeColor( 0, 0, 0, 220 ) );
		const Int filled = REAL_TO_INT( barW * MIN( 1.0f, s_queueProgress ) + 0.5f );
		if( filled > 0 )
			TheDisplay->drawFillRect( barX, barY, filled, barH, GameMakeColor( 255, 200, 40, 255 ) );
	}

	// the entries no cell shows: the side's count badge on the last cell's top right corner, "+N" in it
	static const NameKeyType queueID = NAMEKEY( "ControlBar.wnd:ProductionQueueWindow" );
	GameWindow *queue = TheWindowManager->winGetWindowFromId( NULL, queueID );
	if( s_queueMore > 0 && hud.trayCellCount > 0 && queue != NULL && !queue->winIsHidden() )
	{
		const IRegion2D &last = hud.trayCells[ hud.trayCellCount - 1 ];
		const Int badge = px( QUEUE_BADGE_DP );
		const IRegion2D at = { { last.hi.x - badge, last.lo.y - badge / 2 }, { last.hi.x, last.lo.y + badge - badge / 2 } };
		ControlBar_drawTouchPiece( "Pip", at.lo.x, at.lo.y );
		UnicodeString more;
		more.format( u"+%d", s_queueMore );
		ControlBar_drawTouchText( PHONE_WORD_SLOTS - 2, more, at, GameMakeColor( 240, 236, 220, 255 ), TOUCH_TEXT_SMALL_DP, FALSE );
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

	// a multi-selection: each type's chip has its count; the health is the whole selection's
	if( m_currContext == CB_CONTEXT_MULTI_SELECT )
	{
		if( m_multiSelectFocus < 0 || m_multiSelectFocus >= m_multiSelectGroupCount )
			return;
		s_card.count = m_multiSelectGroupSize[ m_multiSelectFocus ];
		// the whole selection's health and each type's: its units' health summed over their maximums summed
		Real health = 0.0f, most = 0.0f;
		Real groupHealth[ MAX_MULTI_SELECT_GROUPS ] = { 0.0f }, groupMost[ MAX_MULTI_SELECT_GROUPS ] = { 0.0f };
		const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
		for( DrawableListCIt it = selected->begin(); it != selected->end(); ++it )
		{
			const Object *member = *it ? ( *it )->getObject() : NULL;
			const BodyModuleInterface *body = member ? member->getBodyModule() : NULL;
			if( body == NULL || body->getMaxHealth() <= 0.0f )
				continue;
			health += body->getHealth();
			most += body->getMaxHealth();
			for( Int g = 0; g < m_multiSelectGroupCount; g++ )
				if( m_multiSelectGroupTemplate[ g ] == ( *it )->getTemplate() )
				{
					groupHealth[ g ] += body->getHealth();
					groupMost[ g ] += body->getMaxHealth();
				}
		}
		s_card.health = most > 0.0f ? health / most : -1.0f;
		for( Int g = 0; g < MAX_MULTI_SELECT_GROUPS; g++ )
			s_card.groupHealth[ g ] = groupMost[ g ] > 0.0f ? groupHealth[ g ] / groupMost[ g ] : -1.0f;
		s_card.shown = TRUE;
		return;
	}

	Drawable *draw = m_currentSelectedDrawable;
	const Object *obj = draw ? draw->getObject() : NULL;
	if( obj == NULL || TheInGameUI->getSelectCount() != 1 )
		return;

	const BodyModuleInterface *body = obj->getBodyModule();
	s_card.health = body && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : -1.0f;
	s_card.count = 0;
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

/// a chip's picture: its portrait window (4 dp in, over the band, hud_touch_pc.py's Chip) and the
/// art's 5:4 centred in it
static const Real CHIP_WINDOW_INSET_DP = 4.0f;
static IRegion2D chipCameo( const HudLayoutRects &hud, const IRegion2D &chip )
{
	const Real perDp = TouchUI_pixelsPerDpOn( hud.screen.width(), hud.screen.height() );
	const Int inset = REAL_TO_INT( CHIP_WINDOW_INSET_DP * perDp + 0.5f );
	const Int band = REAL_TO_INT( HudPhoneStripMetricsFor( hud.phoneCompact ).band * perDp + 0.5f );
	IRegion2D well = chip;
	well.lo.x += inset;
	well.lo.y += inset;
	well.hi.x -= inset;
	well.hi.y -= inset + band;
	return HudFitAspect( well, HUD_CAMEO_ART_W, HUD_CAMEO_ART_H );
}

IRegion2D ControlBar_phoneChipCameo( const HudLayoutRects &hud, const IRegion2D &chip )
{
	return chipCameo( hud, chip );
}

/// the windows whose clock the phone draws itself (a strip cameo being made, a power in the tray), so the button
/// draws no wipe, badge or seconds of its own; laid afresh every frame
static const GameWindow *s_phoneClockWindows[ HUD_PHONE_STRIP_ITEMS + HUD_PHONE_POWER_CELLS ];
static Int s_phoneClockWindowCount = 0;
/// the tray's power buttons in cell order, for their charge drawn over the windows
static GameWindow *s_phonePowerWindows[ HUD_PHONE_POWER_CELLS ];

//-------------------------------------------------------------------------------------------------
/** The rims over the strip's chips, drawn after the windows (TouchControls_draw) so every picture, the
	* type tiles' and the windows' own cameos alike, sits masked in its pocket: the lit rim on the focused
	* type, the plain one on the rest. */
//-------------------------------------------------------------------------------------------------

namespace
{
	/// a chip's band under its picture (hud_touch_pc.py's STRIP seg and stamp), the 16:9 set's second
	struct ChipBand { Real segW, segX, segY, stampX0, stampY0, stampX1, stampY1; };
	const ChipBand CHIP_BAND = { 5.0f, 6.0f, 58.5f, 43.0f, 55.0f, 63.0f, 67.0f };
	const ChipBand CHIP_BAND_COMPACT = { 4.0f, 5.0f, 50.5f, 30.0f, 48.0f, 49.0f, 58.0f };
	const Real CHIP_BAND_FOOT_DP = 4.0f;			///< the band over the chip's foot
	const Real CHIP_PRICE_DP = 9.0f;				///< the price, in points: a 12 dp em, the key words' size
	/// the count in points, 2 dp under its socket's height so the digits keep clear of its lip (12 and 10 dp)
	const Real CHIP_COUNT_DP = 8.0f;
	const Real CHIP_COUNT_COMPACT_DP = 7.0f;
	const Int CHIP_COUNT_MOST = 99;					///< two figures in the socket; past them "99+"
	const Color CHIP_INK = GameMakeColor( 240, 236, 220, 255 );
	const Color CHIP_GOLD = GameMakeColor( 242, 194, 48, 255 );
	const Color CHIP_SHORT = GameMakeColor( 238, 76, 60, 255 );
	const Color CHIP_DIM = GameMakeColor( 140, 140, 140, 255 );	///< a blocked key's price: no shortfall, just not now
	const Color CHIP_WHITE = GameMakeColor( 255, 255, 255, 255 );
	const Real DEGREES_A_PERCENT = 3.6f;
	const Real CHIP_PIP_DP = 20.0f;					///< the queued count's pip (Pip), hung off the chip's top right
	const Real CHIP_PIP_OUT_DP = 4.0f;				///< how far it stands past the chip's corner
	const Real POWER_EDGE_DEGREES = 6.0f;			///< the near white lead of a power's charge ring
}

/** A power in the tray still charging: its picture grey (the button), the share charged back in colour clockwise
	* from twelve, the side's ring along the lip as far and a near white lead at its end. */
static void drawPhonePowerCharges( const PhoneStripState &state )
{
	for( Int i = 0; i < state.powersShown && i < HUD_PHONE_POWER_CELLS; i++ )
	{
		GameWindow *button = s_phonePowerWindows[ i ];
		const PushButtonData *data = button != NULL ? (const PushButtonData *)button->winGetUserData() : NULL;
		if( data == NULL || state.powerReady[ i ] || data->drawClock == NO_CLOCK )
			continue;
		Int x, y, width, height;
		button->winGetScreenPosition( &x, &y );
		button->winGetSize( &width, &height );
		const Real done = MAX( 0, MIN( 100, data->percentClock ) ) * DEGREES_A_PERCENT;
		const Image *cameo = GadgetButtonGetEnabledImage( button );
		if( cameo != NULL && done > 0.0f )
			TheDisplay->drawImageWedge( cameo, x, y, x + width, y + height, 0.0f, done, CHIP_WHITE );
		const Int cx = x + width / 2, cy = y + height / 2;
		ControlBar_drawTouchPieceWedge( "PowerSweep", cx, cy, 0.0f, done, CHIP_WHITE );
		ControlBar_drawTouchPieceWedge( "PowerEdge", cx, cy, MAX( 0.0f, done - POWER_EDGE_DEGREES ), MIN( done, POWER_EDGE_DEGREES ), CHIP_WHITE );
	}
}

void ControlBar_drawPhoneStripRims( void )
{
	const PhoneStripState &state = s_strip;
	if( TheControlBar == NULL || !TheControlBar->isPhoneLayout() )
		return;
	drawPhonePowerCharges( state );
	if( !state.shown )
		return;
	HudLayoutRects hud;
	TheControlBar->getHudLayoutRects( &hud );
	const Bool compact = hud.phoneCompact;
	const ChipBand &b = compact ? CHIP_BAND_COMPACT : CHIP_BAND;
	const Real perDp = TouchUI_pixelsPerDpOn( hud.screen.width(), hud.screen.height() );
	auto px = [ perDp ]( Real dp ) { return REAL_TO_INT_FLOOR( dp * perDp + 0.5f ); };
	auto piece = [ compact ]( const char *name, Int x, Int y )
	{
		AsciiString full( name );
		if( compact )
			full.concat( "Compact" );
		ControlBar_drawTouchPiece( full.str(), x, y );
	};
	const Real band = HudPhoneStripMetricsFor( compact ).band;
	for( Int i = 0; i < state.strip.count; i++ )
	{
		const PhoneStripItem &item = state.items[ i ];
		if( item.kind != PHONE_ITEM_PORTRAIT && item.kind != PHONE_ITEM_TILE && item.kind != PHONE_ITEM_CAMEO )
			continue;
		const IRegion2D &slot = state.strip.items[ i ];
		piece( item.lit && item.kind != PHONE_ITEM_CAMEO ? "ChipRimL" : "ChipRim", slot.lo.x, slot.lo.y );

		// a cameo command's price in its band, gold or red when the money is short of it
		if( item.kind == PHONE_ITEM_CAMEO && item.price > 0 )
		{
			const IRegion2D priceBand = { { slot.lo.x, slot.hi.y - px( band + CHIP_BAND_FOOT_DP ) }, { slot.hi.x, slot.hi.y - px( CHIP_BAND_FOOT_DP ) } };
			UnicodeString price( u"$" );
			price.concat( UIStyle::grouped( item.price ) );		// the keel's grouping: $1,200
			ControlBar_drawTouchText( PHONE_WORD_BAND_FIRST + i, price, priceBand, item.short_ ? CHIP_SHORT : item.dim ? CHIP_DIM : CHIP_GOLD,
				CHIP_PRICE_DP, FALSE );
		}

		// the one being made: the side's dashed ring round its glass, clockwise from twelve as it builds, and how
		// many of it are queued on a pip at the chip's top right
		if( item.kind == PHONE_ITEM_CAMEO && item.building )
		{
			const IRegion2D glass = ControlBar_phoneChipCameo( hud, slot );
			ControlBar_drawTouchPieceWedge( compact ? "ChipSweepCompact" : "ChipSweep", ( glass.lo.x + glass.hi.x ) / 2, ( glass.lo.y + glass.hi.y ) / 2,
				0.0f, MAX( 0, MIN( 100, item.progress ) ) * DEGREES_A_PERCENT, CHIP_WHITE );
		}
		if( item.kind == PHONE_ITEM_CAMEO && item.queued > 0 )
		{
			const IRegion2D pip = { { slot.hi.x - px( CHIP_PIP_DP - CHIP_PIP_OUT_DP ), slot.lo.y - px( CHIP_PIP_OUT_DP ) },
				{ slot.hi.x + px( CHIP_PIP_OUT_DP ), slot.lo.y + px( CHIP_PIP_DP - CHIP_PIP_OUT_DP ) } };
			ControlBar_drawTouchPiece( "Pip", pip.lo.x, pip.lo.y );
			UnicodeString queued;
			queued.format( u"%d", item.queued );
			ControlBar_drawTouchText( PHONE_WORD_BAND_FIRST + HUD_PHONE_STRIP_ITEMS + i, queued, pip, CHIP_INK, CHIP_COUNT_DP, FALSE );
		}

		// the health in segments up to the count's socket, the count in it
		if( item.health >= 0.0f )
		{
			const Int segments = (Int)( ( b.stampX0 - b.segX + 1.0f ) / ( b.segW + 1.0f ) );
			const Int lit = REAL_TO_INT_FLOOR( MIN( 1.0f, item.health ) * segments + 0.5f );
			for( Int s = 0; s < segments; s++ )
				piece( s < lit ? "ChipSeg" : "ChipSegOff", slot.lo.x + px( b.segX + s * ( b.segW + 1.0f ) ), slot.lo.y + px( b.segY ) );
		}
		if( item.count > 1 )
		{
			const IRegion2D stamp = { { slot.lo.x + px( b.stampX0 ), slot.lo.y + px( b.stampY0 ) }, { slot.lo.x + px( b.stampX1 ), slot.lo.y + px( b.stampY1 ) } };
			piece( "Stamp", stamp.lo.x, stamp.lo.y );
			UnicodeString count;
			if( item.count > CHIP_COUNT_MOST )
				count.format( u"%d+", CHIP_COUNT_MOST );
			else
				count.format( u"%d", item.count );
			ControlBar_drawTouchText( PHONE_WORD_BAND_FIRST + HUD_PHONE_STRIP_ITEMS + i, count, stamp, CHIP_INK, compact ? CHIP_COUNT_COMPACT_DP : CHIP_COUNT_DP, FALSE );
		}
	}
}

/// a window the strip has no slot for this frame: one pixel off the screen's corner, where nothing
/// reaches it (hiding it would read as the bar's own hide the next frame)
static const IRegion2D PARKED = { { -2, -2 }, { -1, -1 } };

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
	// a Direct Strike seat plays on its lane HUD, which hides the bar: none of the phone's keys work there
	if( DirectStrikeHud_touchSeated() )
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
		// chat and the beacon only where there is someone to talk to and show the way: a LAN or online match
		const Bool commKeys = TheGameLogic != NULL && TheGameLogic->isInMultiplayerGame();
		HudLayoutForPhone( TheDisplay ? TheDisplay->getWidth() : 0, TheDisplay ? TheDisplay->getHeight() : 0,
			insets.left, insets.top, insets.right, insets.bottom, out, commKeys );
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

	for( Int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		if( s_commandDraw[ i ] != NULL && m_commandWindows[ i ] != NULL )
			m_commandWindows[ i ]->winSetDrawFunc( s_commandDraw[ i ] );
		s_commandDraw[ i ] = NULL;
	}
	for( size_t i = 0; i < s_keyDraws.size(); i++ )
		if( s_keyDraws[ i ].window->winGetDrawFunc() == noDrawFunc() )
			s_keyDraws[ i ].window->winSetDrawFunc( s_keyDraws[ i ].draw );
	s_keyDraws.clear();
	// the type tiles draw their own pictures again
	for( size_t t = 0; s_tileDraw != NULL && t < m_multiSelectTiles.size(); t++ )
		if( m_multiSelectTiles[ t ] != NULL && m_multiSelectTiles[ t ]->winGetDrawFunc() == noDrawFunc() )
			m_multiSelectTiles[ t ]->winSetDrawFunc( s_tileDraw );
	// the powers go back to the desktop's tray: laid out from scratch, plates and frame
	m_trayFramePlaced = FALSE;
	m_trayLaidOutFor = NULL;
	m_trayLaidOutMask = ~0u;
	s_strip.shown = FALSE;
	s_strip.strip.folded = FALSE;
	s_layoutFolded = FALSE;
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
/** The selection's half of the phone's strip: the right HUD spans the strip's chips (layoutPhoneStrip
	* moves it with them each frame), so a click on any chip reaches its tile (portraitBarInput), and draws
	* nothing there itself (the chips' frames are the layout background's).  A single selection's portrait
	* stands in the first chip, a multi-selection's type tiles one a chip; a factory's queue stands over
	* the strip in the tray (updateBuildQueue).  The strip has no room for a unit's upgrade cameos. */
//-------------------------------------------------------------------------------------------------
void ControlBar::layoutSelectionCard( const HudLayoutRects &hud )
{
	placeWindowAt( m_rightHUDWindow, hud.phoneStripSpace );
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
	placeWindowAt( m_rightHUDUnitSelectParent, hud.phoneStripSpace );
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
	for( Int i = 0; i < MAX_RIGHT_HUD_UPGRADE_CAMEOS; i++ )
		hideForLayout( m_rightHUDUpgradeCameos[ i ] );

	// a factory's queue in the tray, ButtonQueue01.. left to right, its Classic well art off.  The tray
	// holds six at most; a longer queue's tail stands on the last cell with its count (populateBuildQueue)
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
				placeWindowAt( button, chipCameo( hud, hud.trayCells[ i ] ) );
			else
				hideForLayout( button );
		}
	}
	if( !m_multiSelectTiles.empty() )
		layoutMultiSelectTiles( (Int)m_multiSelectTiles.size() );
}

//-------------------------------------------------------------------------------------------------
/** The strip's commands half when a Classic pane stands in for the commands (the construction timer, the
	* special power's timer, the beacon): PHONE_PANE_KEYS keys at the strip's right end, where
	* layoutPhoneStrip lays the pane's slots.  One rect for every frame, so the pane is fitted once. */
//-------------------------------------------------------------------------------------------------
static const Int PHONE_PANE_KEYS = 3;
static IRegion2D phonePaneRect( const HudLayoutRects &hud )
{
	const Bool chip[ PHONE_PANE_KEYS ] = { FALSE, FALSE, FALSE };
	HudPhoneStrip strip;
	HudPhoneStripLayout( hud, chip, PHONE_PANE_KEYS, 0, &strip );
	IRegion2D r = strip.items[ 0 ];
	r.hi = strip.items[ PHONE_PANE_KEYS - 1 ].hi;
	return r;
}

/// a pane that stands in for the commands, shown
static Bool paneShown( GameWindow *pane )
{
	return pane != NULL && !pane->winIsHidden();
}

//-------------------------------------------------------------------------------------------------
/** The glyph the strip strikes for a command (hud_touch_pc.py's Cmd<G>), NULL for a command drawn by its
	* cameo: the orders every army has get a glyph, what is bought or built keeps its picture. */
//-------------------------------------------------------------------------------------------------
static const char *phoneGlyphFor( const CommandButton *command )
{
	switch( command->getCommandType() )
	{
		case GUI_COMMAND_ATTACK_MOVE:							return "Attack";
		case GUI_COMMAND_GUARD:
		case GUI_COMMAND_GUARD_WITHOUT_PURSUIT:
		case GUI_COMMAND_GUARD_FLYING_UNITS_ONLY:	return "Guard";
		case GUI_COMMAND_STOP:										return "Stop";
		case GUI_COMMAND_SET_RALLY_POINT:					return "Rally";
		case GUI_COMMAND_EVACUATE:								return "Evac";
		default:																	break;
	}
	const AsciiString &name = command->getName();
	if( strstr( name.str(), "Capture" ) != NULL )
		return "Capture";
	if( strstr( name.str(), "FlashBang" ) != NULL )
		return "Flash";
	if( strstr( name.str(), "BoobyTrap" ) != NULL )
		return "Trap";
	return NULL;
}

/// where a glyph command stands in the commands half (RANK_ORDER in layoutPhoneStrip): attack-move (1), guard
/// (2) and stop (3) first, on every page; 0 the rest after them, paged
static Int phoneGlyphRank( const char *glyph )
{
	if( glyph == NULL )
		return 0;
	if( strcmp( glyph, "Attack" ) == 0 )
		return 1;
	if( strcmp( glyph, "Guard" ) == 0 )
		return 2;
	if( strcmp( glyph, "Stop" ) == 0 )
		return 3;
	return 0;
}

/// a glyph key's word, the touch HUD's own short capitals (GUI:Touch<Glyph>): ATTACK, GUARD, STOP, EVAC
static UnicodeString phoneGlyphWord( const char *glyph )
{
	AsciiString label( "GUI:Touch" );
	label.concat( glyph );
	return UIStyle::capitals( TheGameText->fetch( label ) );
}

/// what a cameo command costs the player, 0 for a command that costs nothing (its band stays empty)
static Int phoneCommandPrice( const CommandButton *command, Player *player )
{
	if( player == NULL )
		return 0;
	const ThingTemplate *thing = command->getThingTemplate();
	switch( command->getCommandType() )
	{
		case GUI_COMMAND_DOZER_CONSTRUCT:
		case GUI_COMMAND_UNIT_BUILD:
			return thing != NULL ? thing->calcCostToBuild( player ) : 0;
		case GUI_COMMAND_PLAYER_UPGRADE:
		case GUI_COMMAND_OBJECT_UPGRADE:
			return command->getUpgradeTemplate() ? command->getUpgradeTemplate()->calcCostToBuild( player ) : 0;
		default:
			return 0;
	}
}

//-------------------------------------------------------------------------------------------------
Bool ControlBar::phonePowersShown( void ) const
{
	return m_specialPowerShortcutParent != NULL && !m_specialPowerShortcutParent->winIsHidden();
}

//-------------------------------------------------------------------------------------------------
/** The infantry, vehicle and aircraft keys answer a right click with every one of their kind
	(ControlBarCallback); on the phone a held finger is that right click, not the key's card */
Bool ControlBar::holdTakesKind( GameWindow *window ) const
{
	static const char *const kindKeys[] = { "ControlBar.wnd:ButtonIdleInfantry", "ControlBar.wnd:ButtonIdleVehicle", "ControlBar.wnd:ButtonIdleAircraft" };
	if( window == NULL )
		return FALSE;
	for( Int k = 0; k < (Int)ARRAY_SIZE( kindKeys ); k++ )
		if( window->winGetWindowId() == (Int)TheNameKeyGenerator->nameToKey( kindKeys[ k ] ) )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void ControlBar::turnPhoneStripPage( void )
{
	m_phoneStripPage++;
	layoutPhoneStrip();
}

//-------------------------------------------------------------------------------------------------
/** The strip, every frame: the selection's chips (its portrait, or each type of a multi-selection) and
	* then its commands, sized to what it holds and right-aligned against BUILD so the bottom's middle stays
	* the world's.  The command windows the bar shows are moved onto the strip's slots, a glyph key's window
	* drawing nothing over the key W3DControlBar draws; what does not fit goes on a page the page key
	* turns.  Nothing selected, no strip. */
//-------------------------------------------------------------------------------------------------
Bool ControlBar_phoneTrayListsPower( const SpecialPowerTemplate *power )
{
	if( power == NULL || TheControlBar == NULL || !TheControlBar->isPhoneLayout() )
		return FALSE;
	for( Int i = 0; i < s_strip.powersShown && i < HUD_PHONE_POWER_CELLS; i++ )
	{
		const CommandButton *command = s_phonePowerWindows[ i ] != NULL ? (const CommandButton *)GadgetButtonGetData( s_phonePowerWindows[ i ] ) : NULL;
		if( command != NULL && command->getSpecialPowerTemplate() == power )
			return TRUE;
	}
	return FALSE;
}

static void ownPhoneClock( const GameWindow *window )
{
	if( s_phoneClockWindowCount < (Int)ARRAY_SIZE( s_phoneClockWindows ) )
		s_phoneClockWindows[ s_phoneClockWindowCount++ ] = window;
}

Bool ControlBar_phoneOwnsClock( const GameWindow *window )
{
	if( TheControlBar == NULL || !TheControlBar->isPhoneLayout() )
		return FALSE;
	for( Int i = 0; i < s_phoneClockWindowCount; i++ )
		if( s_phoneClockWindows[ i ] == window )
			return TRUE;
	return FALSE;
}

void ControlBar::layoutPhoneStrip( void )
{
	if( !m_phoneLayout || TheDisplay == NULL )
		return;
	HudLayoutRects hud;
	getHudLayoutRects( &hud );
	PhoneStripState &state = s_strip;
	s_phoneClockWindowCount = 0;

	// the powers key: the general's tray away while it is off, back with its powers when it is on.  The C tray
	// hangs under the right pod (HudPhonePowerTrayLayout): each shown power's slot on its cell drawing nothing,
	// the button in the cell's cameo window, the desktop's plates and its frame's place out of it
	state.powersOwned = state.powersReady = state.powersShown = 0;
	if( m_specialPowerShortcutParent != NULL )
	{
		Int shown[ HUD_PHONE_POWER_CELLS ];
		for( Int i = 0; i < m_currentlyUsedSpecialPowersButtons && i < MAX_SPECIAL_POWER_SHORTCUTS; i++ )
		{
			GameWindow *button = m_specialPowerShortcutButtons[ i ];
			if( button == NULL || button->winIsHidden() )
				continue;
			const Bool ready = button->winGetEnabled() && !BitTest( button->winGetStatus(), WIN_STATUS_NOT_READY );
			state.powersReady += ready ? 1 : 0;
			if( state.powersOwned < HUD_PHONE_POWER_CELLS )
			{
				state.powerReady[ state.powersOwned ] = ready;
				const PushButtonData *data = (const PushButtonData *)button->winGetUserData();
				state.powerSeconds[ state.powersOwned ] = ready || data == NULL ? -1 : data->clockSeconds;
				shown[ state.powersOwned ] = i;
			}
			state.powersOwned++;
		}
		const Bool wanted = !m_phonePowersHidden && state.powersOwned > 0;
		if( m_specialPowerShortcutParent->winIsHidden() == wanted )
			m_specialPowerShortcutParent->winHide( !wanted );
		if( wanted )
		{
			HudPhonePowerTray tray;
			HudPhonePowerTrayLayout( hud, state.powersOwned, &tray );
			IRegion2D frame = tray.row[ 0 ];
			for( Int r = 1; r < tray.rows; r++ )
			{
				frame.lo.x = MIN( frame.lo.x, tray.row[ r ].lo.x );
				frame.hi.y = MAX( frame.hi.y, tray.row[ r ].hi.y );
			}
			placeWindowAt( m_specialPowerShortcutParent, frame );
			GameWinDrawFunc noDraw = noDrawFunc();
			for( Int i = 0; i < tray.count; i++ )
			{
				GameWindow *slot = m_specialPowerShortcutButtonParents[ shown[ i ] ];
				placeWindowAt( slot, tray.cells[ i ] );
				if( slot != NULL && noDraw != NULL && slot->winGetDrawFunc() != noDraw )
					slot->winSetDrawFunc( noDraw );
				placeWindowAt( m_specialPowerShortcutButtons[ shown[ i ] ], tray.wells[ i ] );
				s_phonePowerWindows[ i ] = m_specialPowerShortcutButtons[ shown[ i ] ];
				ownPhoneClock( s_phonePowerWindows[ i ] );
			}
			state.powersShown = tray.count;
		}
	}

	PhoneStripItem chips[ HUD_PHONE_STRIP_CHIPS ];
	GameWindow *chipWindows[ HUD_PHONE_STRIP_CHIPS ];
	Int chipCount = 0;
	const Bool anything = TheInGameUI->getSelectCount() > 0 && m_currContext != CB_CONTEXT_NONE;
	for( Int i = 0; i < HUD_PHONE_STRIP_CHIPS; i++ )
	{
		chips[ i ] = PhoneStripItem();
		chips[ i ].health = -1.0f;
	}
	if( anything && m_currContext == CB_CONTEXT_MULTI_SELECT )
	{
		const Player *owner = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
		Int worth[ HUD_PHONE_STRIP_CHIPS ];
		for( Int g = 0; g < m_multiSelectGroupCount && g < (Int)m_multiSelectTiles.size() && chipCount < HUD_PHONE_STRIP_CHIPS; g++ )
		{
			GameWindow *tile = m_multiSelectTiles[ g ];
			if( tile == NULL || tile->winIsHidden() )
				continue;
			// every type in its colours with its own health; the focused one only lit (its rim and tick)
			const ThingTemplate *type = m_multiSelectGroupTemplate[ g ];
			chips[ chipCount ].kind = PHONE_ITEM_TILE;
			chips[ chipCount ].lit = g == m_multiSelectFocus;
			chips[ chipCount ].count = m_multiSelectGroupSize[ g ];
			chips[ chipCount ].health = s_card.shown ? s_card.groupHealth[ g ] : -1.0f;
			chips[ chipCount ].picture = type->getSelectedPortraitImage() ? type->getSelectedPortraitImage() : type->getButtonImage();
			worth[ chipCount ] = owner != NULL ? type->calcCostToBuild( owner ) : 0;
			chipWindows[ chipCount++ ] = tile;
		}
		// the dearest type first, the strongest by the price it was bought at; ties keep the desktop's order
		for( Int i = 1; i < chipCount; i++ )
		{
			for( Int j = i; j > 0 && worth[ j ] > worth[ j - 1 ]; j-- )
			{
				std::swap( worth[ j ], worth[ j - 1 ] );
				std::swap( chips[ j ], chips[ j - 1 ] );
				std::swap( chipWindows[ j ], chipWindows[ j - 1 ] );
			}
		}
	}
	else if( anything && m_rightHUDCameoWindow != NULL && !m_rightHUDCameoWindow->winIsHidden() )
	{
		chips[ 0 ].kind = PHONE_ITEM_PORTRAIT;
		chips[ 0 ].lit = TRUE;
		chips[ 0 ].health = s_card.shown ? s_card.health : -1.0f;
		chips[ 0 ].count = s_card.shown ? s_card.count : 0;
		chipWindows[ chipCount++ ] = m_rightHUDCameoWindow;
	}

	// the commands the bar shows, the rest first and the three every army has at the end
	PhoneStripItem commands[ MAX_COMMANDS_PER_SET ];
	GameWindow *commandWindows[ MAX_COMMANDS_PER_SET ];
	Int commandCount = 0;
	const Bool panes = paneShown( m_contextParent[ CP_UNDER_CONSTRUCTION ] ) || paneShown( m_contextParent[ CP_OCL_TIMER ] )
		|| paneShown( m_contextParent[ CP_BEACON ] );
	const Bool commandsShown = anything && !panes && m_contextParent[ CP_COMMAND ] != NULL && !m_contextParent[ CP_COMMAND ]->winIsHidden();
	// attack-move, guard and stop first, beside the pictures as the mockups have them, then the selection's
	// own commands (phoneGlyphRank)
	static const Int RANK_ORDER[] = { 1, 2, 3, 0 };
	Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	const Int money = local != NULL ? (Int)local->getMoney()->countMoney() : 0;
	// a full queue blocks every build: those keys go grey, and a price on one is no shortfall to show red
	Object *producer = m_currContext != CB_CONTEXT_MULTI_SELECT && m_currentSelectedDrawable != NULL
		? m_currentSelectedDrawable->getObject() : NULL;
	ProductionUpdateInterface *production = producer != NULL ? producer->getProductionUpdateInterface() : NULL;
	const Bool queueFull = production != NULL && (UnsignedInt)production->getProductionCount() >= getQueueCap( production );
	for( Int step = 0; commandsShown && step < (Int)ARRAY_SIZE( RANK_ORDER ); step++ )
	{
		const Int rank = RANK_ORDER[ step ];
		for( Int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
		{
			GameWindow *win = m_commandWindows[ i ];
			const CommandButton *command = win != NULL && !win->winIsHidden() ? (const CommandButton *)GadgetButtonGetData( win ) : NULL;
			if( command == NULL )
				continue;
			const char *glyph = phoneGlyphFor( command );
			if( phoneGlyphRank( glyph ) != rank )
				continue;
			PhoneStripItem &item = commands[ commandCount ];
			item = PhoneStripItem();
			item.kind = glyph != NULL ? PHONE_ITEM_GLYPH : PHONE_ITEM_CAMEO;
			item.glyph = glyph;
			item.word = glyph != NULL ? phoneGlyphWord( glyph ) : UnicodeString::TheEmptyString;
			item.dim = !win->winGetEnabled();
			item.lit = BitTest( win->winGetInstanceData()->getState(), WIN_STATE_HILITED | WIN_STATE_SELECTED );
			item.health = -1.0f;
			item.price = glyph == NULL ? phoneCommandPrice( command, local ) : 0;
			item.short_ = !queueFull && item.price > money;
			// the unit or upgrade being made draws the strip's own ring and queued count, not EA's wipe and badge
			const PushButtonData *data = (const PushButtonData *)win->winGetUserData();
			if( glyph == NULL && data != NULL && data->drawClock != NO_CLOCK )
			{
				item.building = TRUE;
				item.progress = data->percentClock;
				ownPhoneClock( win );
			}
			if( glyph == NULL && production != NULL && command->getCommandType() == GUI_COMMAND_UNIT_BUILD )
			{
				for( const ProductionEntry *entry = production->firstProduction(); entry != NULL; entry = production->nextProduction( entry ) )
					if( entry->getProductionType() == PRODUCTION_UNIT && entry->getProductionObject() == command->getThingTemplate() )
						item.queued++;
				// the unit at the queue's head wears the build ring, as far round as it is made
				const ProductionEntry *head = production->firstProduction();
				if( head != NULL && head->getProductionObject() == command->getThingTemplate() )
				{
					item.building = TRUE;
					item.progress = REAL_TO_INT( head->getPercentComplete() );
				}
			}
			commandWindows[ commandCount++ ] = win;
		}
	}

	// a new selection starts on the first page
	static const Drawable *lastSelected = NULL;
	if( lastSelected != m_currentSelectedDrawable )
		m_phoneStripPage = 0;
	lastSelected = m_currentSelectedDrawable;

	// the items: the chips, the three every army has (on every page), a page of the selection's own commands,
	// RELEASE letting the selection go and, when not every command fits, the page key at the right end with
	// the page count.  What does not fit beside the minimap's frame first folds the map away, then pages
	Bool chip[ HUD_PHONE_STRIP_ITEMS ];
	PhoneStripItem items[ HUD_PHONE_STRIP_ITEMS ];
	GameWindow *windows[ HUD_PHONE_STRIP_ITEMS ];
	Int fixed = 0;
	while( fixed < commandCount && commands[ fixed ].kind == PHONE_ITEM_GLYPH && phoneGlyphRank( commands[ fixed ].glyph ) > 0 )
		fixed++;
	const Int paged = commandCount - fixed;
	IRegion2D orderBoxes[ HUD_PHONE_ORDER_KEYS ];
	Bool orderShown[ HUD_PHONE_ORDER_KEYS ], orderOn[ HUD_PHONE_ORDER_KEYS ];
	TouchControls_pcOrderKeys( orderBoxes, orderShown, orderOn );
	Int count = 0, pageCount = 1, page = 0;
	HudPhoneStrip strip;
	auto add = [ & ]( Bool isChip, const PhoneStripItem &item, GameWindow *win )
	{
		chip[ count ] = isChip;
		items[ count ] = item;
		windows[ count++ ] = win;
	};
	auto key = []( PhoneStripItemKind kind, const char *glyph ) -> PhoneStripItem
	{
		PhoneStripItem item = PhoneStripItem();
		item.kind = kind;
		item.glyph = glyph;
		item.health = -1.0f;
		return item;
	};
	auto lay = [ & ]( Int perPage, Bool folded ) -> Bool
	{
		const Bool pages = perPage < paged;
		pageCount = pages && perPage > 0 ? ( paged + perPage - 1 ) / perPage : 1;
		page = m_phoneStripPage % pageCount;
		const Int first = page * perPage;
		count = 0;
		for( Int i = 0; i < chipCount; i++ )
			add( TRUE, chips[ i ], chipWindows[ i ] );
		for( Int i = 0; i < fixed; i++ )
			add( FALSE, commands[ i ], commandWindows[ i ] );
		// FIRE and PATH beside them in the same keys, the touch layer's own (TouchControls_pcOrderKeys): no window
		for( Int k = 0; anything && k < HUD_PHONE_ORDER_KEYS; k++ )
		{
			if( !orderShown[ k ] )
				continue;
			PhoneStripItem order = key( k == 0 ? PHONE_ITEM_FORCE : PHONE_ITEM_ROUTE, k == 0 ? "Force" : "Route" );
			order.word = phoneGlyphWord( k == 0 ? "Force_Short" : "Route_Short" );
			order.lit = orderOn[ k ];
			add( FALSE, order, NULL );
		}
		for( Int i = fixed + first; i < fixed + first + perPage && i < commandCount; i++ )
			add( commands[ i ].kind != PHONE_ITEM_GLYPH, commands[ i ], commandWindows[ i ] );
		for( Int i = 0; panes && anything && i < PHONE_PANE_KEYS; i++ )
			add( FALSE, key( PHONE_ITEM_PANE, NULL ), NULL );
		if( anything )
		{
			// ADD, the desktop's Shift, has its own socket on the select step (HudLayoutForPhone's shiftButton)
			PhoneStripItem release = key( PHONE_ITEM_RELEASE, "Release" );
			release.word = phoneGlyphWord( "Release" );
			add( FALSE, release, NULL );
		}
		if( pages )
		{
			PhoneStripItem pageKey = key( PHONE_ITEM_PAGE, "Page" );
			pageKey.count = pageCount;
			pageKey.word.format( u"%d/%d", page + 1, pageCount );
			add( FALSE, pageKey, NULL );
		}
		return HudPhoneStripLayout( hud, chip, count, chipCount, &strip, folded );
	};
	Int perPage = paged;
	if( !lay( perPage, FALSE ) )
	{
		const Bool folded = hud.phoneStripSpaceFolded.width() > 0;
		while( !lay( perPage, folded ) && perPage > 1 )
			perPage--;
	}
	state.page = page;
	state.pageCount = pageCount;

	// the windows onto their slots: a chip's picture in its window over the band, a glyph key's window over
	// the whole key and drawing nothing; every command window without a slot parked off the screen
	Bool placed[ MAX_COMMANDS_PER_SET ] = { FALSE };
	GameWinDrawFunc noDraw = TheFunctionLexicon ? TheFunctionLexicon->gameWinDrawFunc( NAMEKEY( "W3DNoDraw" ) ) : NULL;
	IRegion2D chipsBox = PARKED, commandsBox = PARKED;
	for( Int i = 0; i < strip.count; i++ )
	{
		GameWindow *win = windows[ i ];
		const IRegion2D &slot = strip.items[ i ];
		if( i < chipCount )
			chipsBox = i == 0 ? slot : IRegion2D{ chipsBox.lo, slot.hi };
		else
		{
			if( commandsBox.lo.x == PARKED.lo.x )
				commandsBox = slot;
			commandsBox.hi = slot.hi;
		}
		if( win == NULL )
			continue;
		const Bool glyph = items[ i ].kind == PHONE_ITEM_GLYPH;
		placeWindowAt( win, glyph ? slot : chipCameo( hud, slot ) );
		// a type tile keeps its click; its picture is the strip's, in colour under the chip's rim
		if( items[ i ].kind == PHONE_ITEM_TILE && noDraw != NULL && win->winGetDrawFunc() != noDraw )
		{
			s_tileDraw = win->winGetDrawFunc();
			win->winSetDrawFunc( noDraw );
		}
		for( Int c = 0; c < MAX_COMMANDS_PER_SET; c++ )
		{
			if( m_commandWindows[ c ] != win )
				continue;
			placed[ c ] = TRUE;
			if( s_commandDraw[ c ] == NULL )
				s_commandDraw[ c ] = win->winGetDrawFunc();
			GameWinDrawFunc draw = glyph && noDraw != NULL ? noDraw : s_commandDraw[ c ];
			if( win->winGetDrawFunc() != draw )
				win->winSetDrawFunc( draw );
		}
	}
	for( Int c = 0; c < MAX_COMMANDS_PER_SET; c++ )
		if( !placed[ c ] )
			placeWindowAt( m_commandWindows[ c ], PARKED );
	for( size_t t = 0; t < m_multiSelectTiles.size(); t++ )
	{
		Bool shown = FALSE;
		for( Int i = 0; i < chipCount && i < strip.count; i++ )
			shown = shown || windows[ i ] == m_multiSelectTiles[ t ];
		if( !shown )
			placeWindowAt( m_multiSelectTiles[ t ], PARKED );
	}
	for( Int i = 0; i < MAX_RIGHT_HUD_UPGRADE_CAMEOS; i++ )
		if( m_rightHUDUpgradeCameos[ i ] != NULL && !m_rightHUDUpgradeCameos[ i ]->winIsHidden() )
			m_rightHUDUpgradeCameos[ i ]->winHide( TRUE );

	// the right HUD spans the chips and the queue over the strip (portraitBarInput sorts a click between
	// them); the commands' parent spans the commands; the production blocker the plate
	IRegion2D hudBox = chipsBox;
	GameWindow *queue = m_contextParent[ CP_BUILD_QUEUE ];
	if( queue != NULL && !queue->winIsHidden() && hud.trayCellCount > 0 )
	{
		if( hudBox.lo.x == PARKED.lo.x )
			hudBox = hud.tray;
		hudBox.lo.x = MIN( hudBox.lo.x, hud.tray.lo.x );
		hudBox.lo.y = MIN( hudBox.lo.y, hud.tray.lo.y );
		hudBox.hi.x = MAX( hudBox.hi.x, hud.tray.hi.x );
		hudBox.hi.y = MAX( hudBox.hi.y, hud.tray.hi.y );
	}
	placeWindowAt( m_rightHUDWindow, hudBox );
	placeWindowAt( m_rightHUDUnitSelectParent, chipsBox );
	if( commandsShown )
		placeWindowAt( m_contextParent[ CP_COMMAND ], commandsBox );
	placeWindowAt( barWindow( "ControlBarProBlockInputProduction" ), strip.count > 0 ? strip.plate : PARKED );

	state.shown = strip.count > 0;
	state.strip = strip;
	for( Int i = 0; i < HUD_PHONE_STRIP_ITEMS; i++ )
		state.items[ i ] = i < strip.count ? items[ i ] : PhoneStripItem();

	// the minimap folded or back: the bar laid again round it
	if( strip.folded != s_layoutFolded )
	{
		s_layoutFolded = strip.folded;
		layoutPhone();
	}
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

	// the pods: menu at the left (the scope and alert beside it are TouchControls' keys), the general at
	// the right; the keel's money between with the power gauge in its foot; the idle builder leads the
	// type row on the tower's step.  With other players in the match chat ends the left pod and the beacon
	// starts the right one (the wide pods); alone, neither has anyone to reach
	placeWindowAt( barWindow( "ButtonOptions" ), hud.menuButton );
	static const char *const commNames[ 2 ] = { "PopupCommunicator", "ButtonPlaceBeacon" };
	const IRegion2D *commKeys[ 2 ] = { &hud.chatButton, &hud.beaconButton };
	for( Int i = 0; i < 2; i++ )
	{
		GameWindow *key = barWindow( commNames[ i ] );
		if( !hud.phoneCommKeys )
		{
			hideForLayout( key );
			continue;
		}
		placeWindowAt( key, *commKeys[ i ] );
		keyDrawsNothing( key );
	}
	placeWindowAt( barWindow( "ButtonGeneral" ), hud.generalButton );
	placeWindowAt( barWindow( "ButtonIdleWorker" ), hud.workerButton );
	GameWindow *money = barWindow( "MoneyDisplay" );
	placeWindowAt( money, hud.money );
	centreMoneyText( money, m_controlBarSchemeManager );
	keyDrawsNothing( money );		// the keel's figure is W3DControlBar's, a gold $ and white digits
	GameWindow *power = barWindow( "PowerWindow" );
	placeWindowAt( power, hud.powerRail );
	keyDrawsNothing( power );		// the keel's gauge is W3DControlBar's: a dark green track, the load, a notch at the output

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
		keyDrawsNothing( key );
	}
	// the keys W3DControlBar draws as C pieces under them keep only their clicks
	keyDrawsNothing( barWindow( "ButtonOptions" ) );
	keyDrawsNothing( barWindow( "ButtonGeneral" ) );
	keyDrawsNothing( barWindow( "ButtonIdleWorker" ) );

	// The blockers on the steel: the radar's over the minimap's frame, the step's and BUILD's over the
	// tower (its L leaves the strip's corner open), the general's over the keel.  The production plate's
	// stands under the strip while it shows (layoutPhoneStrip; it is disabled in ControlBar.wnd, where the
	// command grid blocks).  The pods' gaps and the bottom's middle are the world's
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
		placeWindowAt( bodyBlock, PARKED );
	}
	placeWindowAt( barWindow( "ControlBarProBlockInputUpgrades" ), hud.phoneSelectStep );
	placeWindowAt( barWindow( "ControlBarProBlockInputMoney" ), hud.buildButton );
	placeWindowAt( barWindow( "ControlBarProBlockInputGenPowerButton" ), hud.phoneTopMoney );

	// the selection's commands and the panes that stand in for them go into the strip every frame
	// (layoutPhoneStrip); until then they stand in its room
	placeWindowAt( m_contextParent[ CP_COMMAND ], hud.phoneStripSpace );
	ControlBar_fitWindowTree( this, m_contextParent[ CP_UNDER_CONSTRUCTION ], phonePaneRect( hud ) );
	ControlBar_fitWindowTree( this, m_contextParent[ CP_OCL_TIMER ], phonePaneRect( hud ) );
	ControlBar_fitWindowTree( this, m_contextParent[ CP_BEACON ], phonePaneRect( hud ) );

	layoutSelectionCard( hud );
	layoutPhoneStrip();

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

	// a long selection on 16:9 folds the minimap away (layoutPhoneStrip): its window, lamp and blocker off the
	// screen, its frame's corner the world's, until the strip fits beside it again
	s_layoutFolded = s_strip.strip.folded;
	if( s_layoutFolded )
	{
		placeWindowAt( barWindow( "LeftHUD" ), PARKED );
		placeWindowAt( m_radarAttackGlowWindow, PARKED );
		placeWindowAt( barWindow( "ControlBarProBlockInputRadar" ), PARKED );
		m_panelRect[ CB_PANEL_LEFT ] = PARKED;
	}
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
