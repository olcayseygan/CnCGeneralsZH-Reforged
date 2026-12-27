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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: ReplayMenu.cpp /////////////////////////////////////////////////////////////////////
// Author: Chris The masta Huybregts, December 2001
// Description: Replay Menus
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GameEngine.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Shell.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameText.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/Image.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/OnlineSelfLayout.h"
#include "GameClient/UIStyle.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "GameNetwork/WOLBrowser/WebBrowser.h"

// window ids -------------------------------------------------------------------------------------
static NameKeyType parentWindowID = NAMEKEY_INVALID;
static NameKeyType buttonBackID = NAMEKEY_INVALID;
static NameKeyType windowLadderID = NAMEKEY_INVALID;


// window pointers --------------------------------------------------------------------------------
static GameWindow *parentWindow = NULL;
static GameWindow *buttonBack = NULL;
static GameWindow *windowLadder = NULL;

/// the screen a tab asked for, pushed over the hub once this one is popped; NULL for Back and Home
static const char *nextScreen = NULL;

/** A push button made in code with model's look, or none to be drawn by its own draw function; name (the
	* layout's "WOLLadderScreen.wnd:..." form) lets a script find it (ui_walk.py, the -control socket's
	* uitree), NULL for none. */
static GameWindow *makeButton( GameWindow *parent, GameWindow *model, Int x, Int y, Int w, Int h, const char *label,
	const char *name )
{
	WinInstanceData inst;
	inst.init();
	BitSet( inst.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
	WinInstanceData *look = model ? model->winGetInstanceData() : NULL;
	if (look)
	{
		for (Int i = 0; i < MAX_DRAW_DATA; ++i)
		{
			inst.m_enabledDrawData[i] = look->m_enabledDrawData[i];
			inst.m_disabledDrawData[i] = look->m_disabledDrawData[i];
			inst.m_hiliteDrawData[i] = look->m_hiliteDrawData[i];
		}
		inst.m_enabledText = look->m_enabledText;
		inst.m_disabledText = look->m_disabledText;
		inst.m_hiliteText = look->m_hiliteText;
	}
	if (name)
	{
		inst.m_decoratedNameString = name;
		inst.m_id = (Int)TheNameKeyGenerator->nameToKey( inst.m_decoratedNameString );
	}
	GameWindow *button = TheWindowManager->gogoGadgetPushButton( parent,
		WIN_STATUS_ENABLED | (look ? WIN_STATUS_IMAGE : 0), x, y, w, h, &inst,
		model ? model->winGetFont() : NULL, look == NULL );
	if (button)
		GadgetButtonSetText( button, TheGameText->fetch( label ) );
	return button;
}

GameWindow *WOLMakeButtonLike( GameWindow *parent, GameWindow *model, Int x, Int y, Int w, Int h, const char *label )
{
	return makeButton( parent, model, x, y, w, h, label, NULL );
}

/// a master's window under the panel by its short name
static GameWindow *findChild( const char *name )
{
	AsciiString full( "WOLLadderScreen.wnd:" );
	full.concat( name );
	return TheWindowManager->winGetWindowFromId( parentWindow, TheNameKeyGenerator->nameToKey( full ) );
}

/// the board (README-online-self.md, every number at 1080), letterboxed as the online header is
static Int bx( Real at1080 ) { return UIStyle::boardX( at1080 ); }
static Int by( Real at1080 ) { return UIStyle::boardY( at1080 ); }
static Int bp( Real at1080 ) { return max( 1, UIStyle::px( at1080 ) ); }

static GameFont *body( Bool bold = FALSE ) { return UIStyle::menuFont( UIStyle::MENU_TEXT_BODY, bold ); }
static GameFont *figureFont( void ) { return UIStyle::menuFont( UIStyle::MENU_TEXT_ROW_FIGURE ); }
static GameFont *labelFont( void ) { return UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE ); }

static AsciiString localNick( void )
{
	return TheGameSpyInfo ? TheGameSpyInfo->getLocalName() : AsciiString::TheEmptyString;
}

static UnicodeString number( Int value )
{
	UnicodeString text;
	text.format( u"%d", value );
	return text;
}

/// a key's words; a key that is a format with no arguments ("Win %%") read as the words it prints
static UnicodeString words( const char *key )
{
	UnicodeString text;
	text.format( TheGameText->fetch( key ) );
	return text;
}

/// a label's capitals fitted to room as tracked 14 px capitals: the key's short form when the whole does not fit
static UnicodeString capsFit( const char *key, Int room )
{
	UnicodeString text = UIStyle::capitals( words( key ) );
	if (UIStyle::trackedWidth( text, labelFont(), UIStyle::MENU_LABEL_TRACKING ) <= room)
		return text;
	AsciiString shortKey = key;
	shortKey.concat( "_Short" );
	if (UIStyle::hasText( shortKey.str() ))
		return UIStyle::capitals( words( shortKey.str() ) );
	return text;
}

//-------------------------------------------------------------------------------------------------
// What the panel shows: the boxes, rows, pictures and words of the open page, laid out whenever its
// data changes and drawn every frame by drawPanel, the master's WindowLadder draw, after the head.
// The keys and the ladder's rows are buttons over it.
//-------------------------------------------------------------------------------------------------
enum PieceKind { PIECE_FILL, PIECE_LINE, PIECE_IMAGE, PIECE_WORDS, PIECE_CAPS, PIECE_BOX, PIECE_ROW, PIECE_LIT, PIECE_CARET, PIECE_NICK };
struct Piece
{
	PieceKind kind;
	Int x, y, width, height;
	Color color;
	const Image *image;
	DisplayString *words;
	Int state;								///< PIECE_ROW: a UIStyle::RowState
	Bool zebra;
	UnicodeString text;				///< PIECE_CAPS
	AsciiString nick;					///< PIECE_NICK, its state the size at 1080
};
static std::vector<Piece> s_pieces;

static void clearPieces( void )
{
	for (size_t i = 0; i < s_pieces.size(); ++i)
		if (s_pieces[i].words)
			TheDisplayStringManager->freeDisplayString( s_pieces[i].words );
	s_pieces.clear();
}

static Piece &addPiece( PieceKind kind, Int x, Int y, Int width, Int height, Color color = 0, const Image *image = NULL,
	DisplayString *words = NULL )
{
	Piece piece;
	piece.kind = kind;
	piece.x = x;
	piece.y = y;
	piece.width = width;
	piece.height = height;
	piece.color = color;
	piece.image = image;
	piece.words = words;
	piece.state = UIStyle::ROW_PLAIN;
	piece.zebra = FALSE;
	s_pieces.push_back( piece );
	return s_pieces.back();
}

/// a box on the board: black at 70 in a 1 px FRAME edge (UIStyle::onlineBox)
static void addBox( Real left, Real top, Real right, Real bottom )
{
	addPiece( PIECE_BOX, bx( left ), by( top ), bx( right ) - bx( left ), by( bottom ) - by( top ) );
}

/// a row's state (UIStyle::menuRow) on the screen
static void addRow( Int x, Int y, Int width, Int height, UIStyle::RowState state, Bool zebra )
{
	Piece &row = addPiece( PIECE_ROW, x, y, width, height );
	row.state = state;
	row.zebra = zebra;
}

/// a picture, framed in FRAME when framed; nothing for a missing one
static void addPicture( const Image *image, Int x, Int y, Int width, Int height, Bool framed = TRUE )
{
	if (!image)
		return;
	addPiece( PIECE_IMAGE, x, y, width, height, 0, image );
	if (framed)
		addPiece( PIECE_LINE, x - 1, y - 1, width + 2, height + 2, UIStyle::withAlpha( UIStyle::FRAME, 220 ) );
}

/// a track: a faint white channel and its share filled, the fill a lit line
static void addTrack( Int x, Int y, Int width, Int height, Real fraction, Color fill = UIStyle::EDGE )
{
	addPiece( PIECE_FILL, x, y, width, height, GameMakeColor( 255, 255, 255, 24 ) );
	const Int filled = REAL_TO_INT( width * max( 0.0f, min( 1.0f, fraction ) ) + 0.5f );
	if (filled > 0)
		addPiece( PIECE_LIT, x, y, max( 2, filled ), height, fill );
}

static DisplayString *newWords( const UnicodeString &text, GameFont *font, Int wrap = 0 )
{
	DisplayString *words = TheDisplayStringManager->newDisplayString();
	words->setFont( font );
	if (wrap > 0)
		words->setWordWrap( wrap );
	words->setText( text );
	return words;
}

enum { ALIGN_LEFT, ALIGN_RIGHT };
/** Words on the panel from x, or ending at x (ALIGN_RIGHT), centred on the band y to y + band (their
	* top at y when band is 0).  Returns their width. */
static Int addWords( const UnicodeString &text, GameFont *font, Int x, Int y, Color color, Int align = ALIGN_LEFT, Int band = 0 )
{
	if (text.isEmpty())
		return 0;
	DisplayString *words = newWords( text, font );
	Int width, height;
	words->getSize( &width, &height );
	if (align == ALIGN_RIGHT)
		x -= width;
	if (band > 0)
		y += ( band - height ) / 2;
	addPiece( PIECE_WORDS, x, y, width, height, color, NULL, words );
	return width;
}

/// tracked 14 px capitals (the labels, the heads), centred on the band; returns their width
static Int addCaps( const UnicodeString &text, Int x, Int y, Int band, Color color, Int align = ALIGN_LEFT )
{
	if (text.isEmpty())
		return 0;
	GameFont *font = labelFont();
	const Int width = UIStyle::trackedWidth( text, font, UIStyle::MENU_LABEL_TRACKING );
	Piece &caps = addPiece( PIECE_CAPS, align == ALIGN_RIGHT ? x - width : x, y + ( band - font->height ) / 2, width, font->height, color );
	caps.text = text;
	return width;
}

/// a player's shown name centred on the band
static void addNick( const AsciiString &nick, Int text1080, Bool bold, Int x, Int y, Int widest, Int band )
{
	Piece &piece = addPiece( PIECE_NICK, x, y, widest, band, UIStyle::INK );
	piece.nick = nick;
	piece.state = text1080;
	piece.zebra = bold;
}

/// drawn at the page's own text sizes
static void drawNick( const Piece &piece )
{
	homeStandOn( TRUE );
	const Int em = UIStyle::menuTextPixels( piece.state, TheDisplay->getWidth(), TheDisplay->getHeight() );
	homeName( piece.nick, REAL_TO_INT( homeUnits( em ) + 0.5f ), piece.zebra, piece.x, piece.y + piece.height / 2, piece.color, HOME_LEFT, piece.width );
	homeStandOn( FALSE );
}

/// a section head in a box: ACTIVE capitals 16 in and 16 down
static void addSection( const char *key, Real left, Real top, Real right )
{
	addCaps( capsFit( key, bx( right ) - bx( left + 16.0f ) ), bx( left + 16.0f ), by( top + 16.0f ), bp( 18.0f ), UIStyle::ACTIVE );
}

static void drawPanel( GameWindow *window, WinInstanceData *instData )
{
	homeStandOn( TRUE );
	homeHead( FALSE );
	homeStandOn( FALSE );
	GameFont *label = labelFont();
	for (size_t i = 0; i < s_pieces.size(); ++i)
	{
		const Piece &p = s_pieces[i];
		IRegion2D r;
		r.lo.x = p.x;
		r.lo.y = p.y;
		r.hi.x = p.x + p.width;
		r.hi.y = p.y + p.height;
		switch (p.kind)
		{
			case PIECE_FILL:	TheDisplay->drawFillRect( p.x, p.y, p.width, p.height, p.color ); break;
			case PIECE_LINE:	TheDisplay->drawOpenRect( p.x, p.y, p.width, p.height, 1.0f, p.color ); break;
			case PIECE_IMAGE:	TheDisplay->drawImage( p.image, p.x, p.y, p.x + p.width, p.y + p.height ); break;
			case PIECE_CAPS:	UIStyle::drawTracked( p.text, label, p.x, p.y, p.color, UIStyle::MENU_LABEL_TRACKING ); break;
			case PIECE_BOX:		UIStyle::onlineBox( r ); break;
			case PIECE_ROW:		UIStyle::menuRow( r, (UIStyle::RowState)p.state, p.zebra ); break;
			case PIECE_LIT:		UIStyle::litLine( p.x, p.y, p.width, p.height, p.color ); break;
			case PIECE_NICK:	drawNick( p ); break;
			case PIECE_CARET:
				for (Int row = 0; row < p.height; ++row)
					TheDisplay->drawFillRect( p.x + row, p.y + row, p.width - 2 * row, 1, p.color );
				break;
			default:					p.words->draw( p.x, p.y, p.color, UIStyle::SHADOW ); break;
		}
	}
}

/// a key drawn in the menu language, lit when primary; shown or hidden
static void showKey( GameWindow *key, Bool shown, Bool primary = FALSE )
{
	if (!key)
		return;
	UIStyle::setMenuKey( key, primary );
	key->winHide( !shown );
}

//-------------------------------------------------------------------------------------------------
// -online: EA's ladder was a web page on its dead servers.  Here it is a table on the panel, 20 rows
// a page as the service pages them, the player's own row in the page or pinned under it, and a side
// column with his place and the ranks (README-online-self.md, "Ladder").  A row opens its player's card.
//-------------------------------------------------------------------------------------------------
enum { LADDER_PAGE = 20, LADDER_ROWS = LADDER_PAGE + 1 };		///< the page, and the pinned row last
static GameWindow *buttonPrev = NULL;
static GameWindow *buttonNext = NULL;
static GameWindow *buttonJump = NULL;
static GameWindow *s_rowButton[ LADDER_ROWS ];
static AsciiString s_rowNick[ LADDER_ROWS ];
static Bool s_rowMine[ LADDER_ROWS ];
static Int s_ladderOffset = 0;
static Int s_ladderShown = -1;			///< the OnlineLadderState last laid out, -1 to lay out again
static OnlineLadderRow s_me;				///< the player's own row, from the last page that carried it
static Bool s_hasMe = FALSE;

/// the table's box and the side column's, at 1080
static const Real TABLE_LEFT = 60.0f, TABLE_RIGHT = 1296.0f, SIDE_LEFT = 1320.0f, SIDE_RIGHT = 1860.0f;
static const Real BOX_TOP = ONLINE_BOXES_TOP, BOX_BOTTOM = 946.0f, PLACE_BOTTOM = 464.0f, RANKS_TOP = 480.0f;
/// the columns at 1080 (README-online-self.md): right edges of the figures, the left of the words
static const Real COL_RANK_RIGHT = 112.0f, COL_PLAYER = 128.0f, COL_PLAYER_END = 520.0f, COL_TIER = 540.0f,
	COL_TIER_END = 760.0f, COL_ELO = 970.0f, COL_WINS = 1080.0f, COL_LOSSES = 1190.0f, COL_PCT = 1280.0f;
static const Real HEAD_TOP = 176.0f, HEAD_RULE = 200.0f, ROWS_TOP = ONLINE_LADDER_ROWS_TOP;

static Int tx( Real at1080 )
{
	return bx( at1080 );
}

/// rated games: a ranked player has his five, whatever the record says
static Int ladderGames( const OnlineLadderRow &r )
{
	const Int games = r.wins + r.losses;
	return r.rank > 0 ? max( games, (Int)UIStyle::RANKED_GAMES ) : games;
}

/// a row's tier as the site sent it, by its rating where the row carries none (UIStyle::playerTier)
static UIStyle::RatingTier rowTier( const OnlineLadderRow &r )
{
	OnlinePlayerInfo info;
	info.tier = r.tier;
	info.hasRating = r.hasRating;
	info.exactRating = r.exactRating;
	info.hasElo = r.hasElo;
	info.elo = r.elo;
	info.games = ladderGames( r );
	return UIStyle::playerTier( info );
}

/// the player's own tier, the header's: what the server said of him, else his ladder row
static UIStyle::RatingTier myTier( void )
{
	OnlinePlayerInfo info;
	const AsciiString self = localNick();
	if (self.isNotEmpty() && OnlineGetPlayerInfo( self, info ))
		return UIStyle::playerTier( info );
	return s_hasMe ? rowTier( s_me ) : UIStyle::TIER_UNRANKED;
}

static UnicodeString tierName( UIStyle::RatingTier tier )
{
	return OnlineTierName( AsciiString( UIStyle::tierKey( tier ) ) );
}

/// the first offset of the page that holds the player
static Int myPage( void )
{
	return ( s_me.rank - 1 ) / LADDER_PAGE * LADDER_PAGE;
}

/// the side column's scale: the Elo once the server sent the player's, else the old two decimals
static Bool ladderOnElo( void )
{
	return s_hasMe && s_me.hasElo;
}

/** One row on the screen band top to top + height: place, nick (white bold for his own), the rank's
	* portrait and word, the ELO at 24 with its inline bar (gold on his own) toward the page's best, the
	* record.  best is the page's highest ELO, which fills the bar. */
static void addLadderRow( const OnlineLadderRow &r, Int top, Int height, Bool mine, Real best )
{
	GameFont *plain = body();
	const UnicodeString none( u"\x2013" );
	addWords( r.rank > 0 ? number( r.rank ) : none, plain, tx( COL_RANK_RIGHT ), top, UIStyle::MUTED, ALIGN_RIGHT, height );
	addNick( r.nick, mine ? UIStyle::MENU_TEXT_ROW_FIGURE - 2 : UIStyle::MENU_TEXT_BODY, mine, tx( COL_PLAYER ), top,
		tx( COL_PLAYER_END ) - tx( COL_PLAYER ), height );
	const Int picture = bp( 24.0f );
	const UIStyle::RatingTier tier = rowTier( r );
	addPicture( UIStyle::tierImage( tier, AsciiString::TheEmptyString ), tx( COL_TIER ), top + ( height - picture ) / 2, picture, picture, FALSE );
	const Int tierLeft = tx( COL_TIER + 34.0f );
	addWords( UIStyle::fitText( tierName( tier ), plain, tx( COL_TIER_END ) - tierLeft ), plain, tierLeft, top, UIStyle::MUTED, ALIGN_LEFT, height );
	const Int eloWidth = addWords( r.hasRating ? UIStyle::ladderText( r.shown(), r.hasElo ) : none, figureFont(), tx( COL_ELO ), top,
		UIStyle::INK, ALIGN_RIGHT, height );
	if (r.hasRating && r.hasElo && best > 1000.0f)
	{
		// the bar from the rank column's end to 14 short of the figure, filled from the figure's side
		const Int left = tx( COL_TIER_END + 10.0f );
		const Int right = tx( COL_ELO ) - eloWidth - bp( 14.0f );
		const Int middle = top + height / 2;
		if (right > left)
		{
			addPiece( PIECE_FILL, left, middle - 1, right - left, max( 2, bp( 3.0f ) ), GameMakeColor( 255, 255, 255, 18 ) );
			const Real share = max( 0.0f, min( 1.0f, ( r.elo - 1000.0f ) / ( best - 1000.0f ) ) );
			const Int filled = REAL_TO_INT( ( right - left ) * share + 0.5f );
			if (filled > 0)
				addPiece( PIECE_FILL, right - filled, middle - 1, filled, max( 2, bp( 3.0f ) ),
					UIStyle::withAlpha( mine ? UIStyle::GOLD : UIStyle::EDGE, 170 ) );
		}
	}
	addWords( number( r.wins ), plain, tx( COL_WINS ), top, UIStyle::INK, ALIGN_RIGHT, height );
	addWords( number( r.losses ), plain, tx( COL_LOSSES ), top, UIStyle::INK, ALIGN_RIGHT, height );
	const Int games = r.wins + r.losses;
	addWords( games > 0 ? UIStyle::percentText( UIStyle::percent( r.wins, games ) ) : none, plain, tx( COL_PCT ), top, UIStyle::MUTED,
		ALIGN_RIGHT, height );
}

/// a tier's range as the Ranks box lists it: "1800 to 1999", or the old scale's "25.00 to 29.99"
static UnicodeString tierRange( UIStyle::RatingTier tier )
{
	const Bool elo = ladderOnElo();
	UnicodeString range;
	if (tier == UIStyle::TIER_UNRANKED)
		range = TheGameText->fetch( "GUI:OnlineLadderTierUnranked" );
	else if (tier == UIStyle::TIER_GENERAL)
		range.format( TheGameText->fetch( "GUI:OnlineLadderTierUp" ), UIStyle::ladderText( UIStyle::tierStart( tier, elo ), elo ).str() );
	else if (tier == UIStyle::TIER_PRIVATE)
		range.format( TheGameText->fetch( "GUI:OnlineLadderTierUnder" ),
			UIStyle::ladderText( UIStyle::tierStart( UIStyle::TIER_SERGEANT, elo ), elo ).str() );
	else
		range.format( TheGameText->fetch( "GUI:OnlineLadderTierRange" ), UIStyle::ladderText( UIStyle::tierStart( tier, elo ), elo ).str(),
			UIStyle::ladderText( UIStyle::tierStart( (UIStyle::RatingTier)( tier + 1 ), elo ) - ( elo ? 1.0f : 0.01f ), elo ).str() );
	return range;
}

/// a row button's place, or hidden
static void placeRow( Int index, Int x, Int y, Int width, Int height, const AsciiString &nick, Bool mine )
{
	GameWindow *row = s_rowButton[ index ];
	if (!row)
		return;
	s_rowNick[ index ] = nick;
	s_rowMine[ index ] = mine;
	row->winSetPosition( x, y );
	row->winSetSize( width, height );
	row->winHide( nick.isEmpty() );
}

/// the table: section head and page, the column heads, the page or the line that stands for it, the zebra,
/// and the player's row pinned under a dotted gap when the page does not hold him
static void layoutLadderTable( OnlineLadderState state, Int offset, const std::vector<OnlineLadderRow> &rows, Bool answerHasMe )
{
	addBox( TABLE_LEFT, BOX_TOP, TABLE_RIGHT, BOX_BOTTOM );
	addSection( "GUI:OnlineLadderButton", TABLE_LEFT, BOX_TOP, TABLE_LEFT + 300.0f );
	const Int shown = state == ONLINE_LADDER_READY ? min( (Int)rows.size(), (Int)LADDER_PAGE ) : 0;
	if (shown > 0)
	{
		UnicodeString page;
		page.format( TheGameText->fetch( "GUI:OnlineLadderPage" ), offset + 1, offset + shown );
		addWords( page, body(), tx( TABLE_RIGHT - 16.0f ), by( BOX_TOP + 13.0f ), UIStyle::MUTED, ALIGN_RIGHT, bp( 24.0f ) );
	}

	// the heads: words over their figures, ELO green with its caret, being the order the server pages by
	const Int headTop = by( HEAD_TOP );
	const Int headBand = bp( 18.0f );
	addCaps( capsFit( "GUI:OnlineLadderRank", bp( 52.0f ) ), tx( COL_RANK_RIGHT ), headTop, headBand, UIStyle::MUTED, ALIGN_RIGHT );
	addCaps( capsFit( "GUI:OnlineLadderPlayer", bp( 392.0f ) ), tx( COL_PLAYER ), headTop, headBand, UIStyle::MUTED );
	addCaps( capsFit( "GUI:OnlineLadderTier", bp( 220.0f ) ), tx( COL_TIER ), headTop, headBand, UIStyle::MUTED );
	const Int eloHead = addCaps( capsFit( "GUI:OnlineLadderRating", bp( 110.0f ) ), tx( COL_ELO ), headTop, headBand, UIStyle::ACTIVE, ALIGN_RIGHT );
	const Int caret = bp( 8.0f );
	addPiece( PIECE_CARET, tx( COL_ELO ) - eloHead - bp( 10.0f ) - caret, headTop + ( headBand - caret / 2 ) / 2, caret, caret / 2, UIStyle::ACTIVE );
	addCaps( capsFit( "GUI:OnlineLadderWins", bp( 92.0f ) ), tx( COL_WINS ), headTop, headBand, UIStyle::MUTED, ALIGN_RIGHT );
	addCaps( capsFit( "GUI:OnlineLadderLosses", bp( 102.0f ) ), tx( COL_LOSSES ), headTop, headBand, UIStyle::MUTED, ALIGN_RIGHT );
	addCaps( capsFit( "GUI:OnlineLadderWinPct", bp( 82.0f ) ), tx( COL_PCT ), headTop, headBand, UIStyle::MUTED, ALIGN_RIGHT );
	addPiece( PIECE_LIT, bx( TABLE_LEFT + 8.0f ), by( HEAD_RULE ), tx( TABLE_RIGHT - 8.0f ) - bx( TABLE_LEFT + 8.0f ), 1, UIStyle::FRAME );

	// the rows: 20 of 32, his row pinned under them when the page lacks him; zebra on every second, no hairlines
	const AsciiString self = localNick();
	Bool meInPage = FALSE;
	for (Int i = 0; i < shown; ++i)
		meInPage = meInPage || ( self.isNotEmpty() && OnlineIsSameNick( rows[ i ].nick, self ) );
	const Bool pinned = shown > 0 && answerHasMe && !meInPage && s_me.rank > 0;
	const Real rowHeight = ONLINE_LADDER_ROW_HEIGHT;
	Real best = 1001.0f;
	for (Int i = 0; i < shown; ++i)
		if (rows[ i ].hasElo)
			best = max( best, rows[ i ].elo );
	if (pinned && s_me.hasElo)
		best = max( best, s_me.elo );
	const Int rowLeft = bx( TABLE_LEFT + 8.0f );
	const Int rowWidth = tx( TABLE_RIGHT - 8.0f ) - rowLeft;
	for (Int i = 0; i < LADDER_PAGE; ++i)
	{
		const Int top = by( ROWS_TOP + i * rowHeight );
		const Int height = by( ROWS_TOP + ( i + 1 ) * rowHeight ) - top;
		const Bool mine = i < shown && self.isNotEmpty() && OnlineIsSameNick( rows[ i ].nick, self );
		addRow( rowLeft, top, rowWidth, height, mine ? UIStyle::ROW_LOCAL : UIStyle::ROW_PLAIN, i % 2 == 1 );
		if (i < shown)
			addLadderRow( rows[ i ], top, height, mine, best );
		placeRow( i, rowLeft, top, rowWidth, height, i < shown ? rows[ i ].nick : AsciiString::TheEmptyString, mine );
	}
	const char *line = NULL;
	if (state == ONLINE_LADDER_WAITING)
		line = "GUI:OnlineLadderLoading";
	else if (state == ONLINE_LADDER_FAILED)
		line = "GUI:OnlineLadderUnavailable";
	else if (shown == 0)
		line = "GUI:OnlineLadderEmpty";
	if (line)
		addWords( UIStyle::fitText( TheGameText->fetch( line ), body(), tx( TABLE_RIGHT - 26.0f ) - bx( TABLE_LEFT + 26.0f ) ), body(),
			bx( TABLE_LEFT + 26.0f ), by( ROWS_TOP ), UIStyle::MUTED, ALIGN_LEFT, bp( rowHeight ) );

	if (pinned)
	{
		// the ranks skipped between the page and his row, a dotted rule in the 8 gap; then his row
		const Real gap = ROWS_TOP + LADDER_PAGE * rowHeight;
		for (Real x = TABLE_LEFT + 28.0f; x < TABLE_RIGHT - 28.0f; x += 12.0f)
			addPiece( PIECE_FILL, bx( x ), by( gap + ONLINE_LADDER_PINNED_GAP / 2.0f ), bp( 4.0f ), 1, UIStyle::withAlpha( UIStyle::FRAME, 200 ) );
		const Int top = by( gap + ONLINE_LADDER_PINNED_GAP );
		const Int height = by( gap + ONLINE_LADDER_PINNED_GAP + ONLINE_LADDER_PINNED_HEIGHT ) - top;
		addRow( rowLeft, top, rowWidth, height, UIStyle::ROW_LOCAL, FALSE );
		addLadderRow( s_me, top, height, TRUE, best );
		placeRow( LADDER_PAGE, rowLeft, top, rowWidth, height, s_me.nick, TRUE );
	}
	else
		placeRow( LADDER_PAGE, 0, 0, 1, 1, AsciiString::TheEmptyString, FALSE );
}

/// the side column: his place, rating and tier, the next rank, his record, Jump to my page; then the ranks
static void layoutLadderSide( OnlineLadderState state )
{
	const UnicodeString none( u"\x2013" );
	const UIStyle::RatingTier tier = myTier();
	const Int games = s_hasMe ? s_me.wins + s_me.losses : 0;
	const Bool ranked = s_hasMe && s_me.rank > 0;
	const Bool elo = ladderOnElo();
	const Real sideLeft = SIDE_LEFT, left = sideLeft + 24.0f, right = SIDE_RIGHT - 24.0f;

	addBox( sideLeft, BOX_TOP, SIDE_RIGHT, PLACE_BOTTOM );
	addSection( "GUI:OnlineLadderYourPlace", sideLeft + 8.0f, BOX_TOP, SIDE_RIGHT - 24.0f );
	const Int portrait = bp( 104.0f );
	addPicture( UIStyle::tierImage( tier, AsciiString::TheEmptyString ), bx( left ), by( 178.0f ), portrait, portrait );

	// the place at 40, an unranked player's games toward his five in its stead; the ELO at 24, its label, the tier
	const Real figureX = left + 104.0f + 22.0f;
	const Int figureRoom = bx( right ) - bx( figureX );
	if (ranked)
	{
		UnicodeString place;
		place.format( TheGameText->fetch( "GUI:OnlinePlaceValue" ), s_me.rank );
		GameFont *big = UIStyle::menuFont( UIStyle::MENU_TEXT_TITLE, TRUE );
		addWords( UIStyle::fitText( place, big, figureRoom ), big, bx( figureX ), by( 174.0f ), UIStyle::INK, ALIGN_LEFT, bp( 52.0f ) );
	}
	else
	{
		UnicodeString count;
		count.format( TheGameText->fetch( "GUI:OnlineLadderGamesOf" ), min( games, (Int)UIStyle::RANKED_GAMES ), (Int)UIStyle::RANKED_GAMES );
		GameFont *big = UIStyle::menuFont( UIStyle::MENU_TEXT_ROW_FIGURE + 4 );
		addWords( UIStyle::fitText( count, big, figureRoom ), big, bx( figureX ), by( 182.0f ), UIStyle::INK, ALIGN_LEFT, bp( 38.0f ) );
	}
	const Int eloTop = by( 232.0f ), eloBand = bp( 32.0f );
	Int x = bx( figureX );
	x += addWords( ranked && s_me.hasRating ? UIStyle::ladderText( s_me.shown(), elo ) : none, figureFont(), x, eloTop, UIStyle::INK,
		ALIGN_LEFT, eloBand ) + bp( 8.0f );
	x += addCaps( UIStyle::capitals( TheGameText->fetch( "GUI:OnlineLadderShort" ) ), x, eloTop, eloBand, UIStyle::MUTED ) + bp( 14.0f );
	addWords( UIStyle::fitText( tierName( tier ), body(), bx( right ) - x ), body(), x, eloTop, UIStyle::MUTED, ALIGN_LEFT, eloBand );

	// the next rank and how far, or the games still owed before the first; its track
	const Int nextTop = by( 298.0f ), nextBand = bp( 26.0f );
	Real progress = 1.0f;
	if (!ranked || tier == UIStyle::TIER_UNRANKED)
	{
		addCaps( capsFit( "GUI:OnlineLadderPlacement", bp( 200.0f ) ), bx( left ), nextTop, nextBand, UIStyle::MUTED );
		UnicodeString owed;
		owed.format( TheGameText->fetch( "GUI:OnlineLadderGamesToGo" ), max( 0, (Int)UIStyle::RANKED_GAMES - games ) );
		addWords( owed, body(), bx( right ), nextTop, UIStyle::INK, ALIGN_RIGHT, nextBand );
		progress = (Real)min( games, (Int)UIStyle::RANKED_GAMES ) / UIStyle::RANKED_GAMES;
	}
	else if (tier < UIStyle::TIER_GENERAL)
	{
		const UIStyle::RatingTier up = (UIStyle::RatingTier)( tier + 1 );
		const Real from = UIStyle::tierStart( tier, elo );
		const Real to = UIStyle::tierStart( up, elo );
		addCaps( capsFit( "GUI:OnlineLadderNextRank", bp( 140.0f ) ), bx( left ), nextTop, nextBand, UIStyle::MUTED );
		UnicodeString togo;
		togo.format( TheGameText->fetch( "GUI:OnlineLadderToGo" ), UIStyle::ladderText( max( 0.0f, to - s_me.shown() ), elo ).str() );
		const Int togoWidth = addWords( togo, body(), bx( right ), nextTop, UIStyle::MUTED, ALIGN_RIGHT, nextBand );
		UnicodeString at;
		at.format( TheGameText->fetch( "GUI:OnlineLadderNextAt" ), tierName( up ).str(), UIStyle::ladderText( to, elo ).str() );
		const Int atLeft = bx( left + 150.0f );
		addWords( UIStyle::fitText( at, body(), bx( right ) - togoWidth - bp( 12.0f ) - atLeft ), body(), atLeft, nextTop, UIStyle::INK,
			ALIGN_LEFT, nextBand );
		// private's Elo track starts where sergeant does (the site's meter): empty, never a divide by nothing
		progress = to > from ? ( s_me.shown() - from ) / ( to - from ) : 0.0f;
	}
	addTrack( bx( left ), by( 332.0f ), bx( right ) - bx( left ), bp( 6.0f ), progress );

	// the record: wins, losses and win rate, a figure and its label in each third
	const Int cell = ( bx( right ) - bx( left ) ) / 3;
	const Int recordTop = by( 352.0f ), recordBand = bp( 32.0f );
	const Int wins = s_hasMe ? s_me.wins : 0, losses = s_hasMe ? s_me.losses : 0;
	const UnicodeString figures[ 3 ] = { number( wins ), number( losses ),
		wins + losses > 0 ? UIStyle::percentText( UIStyle::percent( wins, wins + losses ) ) : none };
	static const char *const RECORD[ 3 ] = { "GUI:OnlineLadderWins", "GUI:OnlineLadderLosses", "GUI:OnlineWinRateLabel" };
	for (Int c = 0; c < 3; ++c)
	{
		const Int cellLeft = bx( left ) + c * cell;
		const Int figure = addWords( figures[ c ], figureFont(), cellLeft, recordTop, UIStyle::INK, ALIGN_LEFT, recordBand );
		const Int labelLeft = cellLeft + figure + bp( 10.0f );
		addCaps( capsFit( RECORD[ c ], cellLeft + cell - bp( 6.0f ) - labelLeft ), labelLeft, recordTop, recordBand, UIStyle::MUTED );
	}

	// the ranks with their portraits and ranges, his own on the gold edge; closer together while the search line stands
	// under them, and gone where there is no room left for them
	static const Real BAND = 45.0f, LEAST_BAND = 26.0f;
	const Real foot = (Real)onlinePlayColumnFoot(), ranksTop = RANKS_TOP + 44.0f;
	const Real band = min( BAND, ( foot - ranksTop ) / UIStyle::TIER_COUNT );
	if (band < LEAST_BAND)
		return;
	addBox( sideLeft, RANKS_TOP, SIDE_RIGHT, foot );
	addSection( "GUI:OnlineLadderTiers", sideLeft + 8.0f, RANKS_TOP, SIDE_RIGHT - 220.0f );
	addCaps( UIStyle::capitals( TheGameText->fetch( "GUI:OnlineLadderShort" ) ), bx( right ), by( RANKS_TOP + 16.0f ), bp( 18.0f ), UIStyle::MUTED,
		ALIGN_RIGHT );
	Real rowTop = ranksTop;
	for (Int t = UIStyle::TIER_GENERAL; t >= UIStyle::TIER_UNRANKED; --t, rowTop += band)
	{
		const UIStyle::RatingTier each = (UIStyle::RatingTier)t;
		const Int top = by( rowTop );
		const Int height = by( rowTop + band ) - top;
		if (s_hasMe && each == tier)
			addRow( bx( sideLeft + 10.0f ), top, bx( SIDE_RIGHT - 10.0f ) - bx( sideLeft + 10.0f ), height, UIStyle::ROW_LOCAL, FALSE );
		const Int picture = bp( band - 12.0f );
		addPicture( UIStyle::tierImage( each, AsciiString::TheEmptyString ), bx( left ), top + bp( 6.0f ), picture, picture, FALSE );
		const Int middle = bx( right - 200.0f );
		addWords( tierRange( each ), body(), bx( right ), top, UIStyle::MUTED, ALIGN_RIGHT, height );
		const Int nameLeft = bx( left ) + picture + bp( 16.0f );
		addWords( UIStyle::fitText( tierName( each ), body(), middle - bp( 8.0f ) - nameLeft ), body(), nameLeft, top, UIStyle::INK,
			ALIGN_LEFT, height );
	}
}

static void layoutLadder( OnlineLadderState state, Int offset, const std::vector<OnlineLadderRow> &rows, Bool answerHasMe )
{
	clearPieces();
	layoutLadderTable( state, offset, rows, answerHasMe );
	layoutLadderSide( state );
	const Bool nextLive = state == ONLINE_LADDER_READY && (Int)rows.size() >= LADDER_PAGE;
	if (buttonPrev)
		buttonPrev->winEnable( state != ONLINE_LADDER_WAITING && s_ladderOffset > 0 );
	if (buttonNext)
	{
		buttonNext->winEnable( nextLive );
		UIStyle::setMenuKey( buttonNext, nextLive );		// the lit key while there is a next page
	}
	if (buttonJump)
		buttonJump->winEnable( state != ONLINE_LADDER_WAITING && s_hasMe && s_me.rank > 0 && myPage() != s_ladderOffset );
}

/// a ladder row's button: the white lift and cyan edge under the mouse (his own keeps its gold)
static void drawLadderRow( GameWindow *window, WinInstanceData *instData )
{
	Int index = 0;
	while (index < LADDER_ROWS && s_rowButton[ index ] != window)
		++index;
	if (index == LADDER_ROWS || s_rowMine[ index ] || !BitTest( instData->getState(), WIN_STATE_HILITED ))
		return;
	Int x, y, width, height;
	window->winGetScreenPosition( &x, &y );
	window->winGetSize( &width, &height );
	IRegion2D r;
	r.lo.x = x;
	r.lo.y = y;
	r.hi.x = x + width;
	r.hi.y = y + height;
	UIStyle::menuRow( r, UIStyle::ROW_HOVER );
}

static void createLadderGadgets( void )
{
	if (!parentWindow || !windowLadder)
		return;
	buttonPrev = findChild( "ButtonPrev" );
	buttonNext = findChild( "ButtonNext" );
	buttonJump = findChild( "ButtonJump" );
	showKey( buttonPrev, TRUE );
	showKey( buttonNext, TRUE, TRUE );
	showKey( buttonJump, TRUE );
	for (Int i = 0; i < LADDER_ROWS; ++i)
	{
		char name[ 64 ];
		if (i < LADDER_PAGE)
			sprintf( name, "WOLLadderScreen.wnd:LadderRow%d", i );
		else
			strcpy( name, "WOLLadderScreen.wnd:LadderRowMine" );
		s_rowButton[ i ] = makeButton( parentWindow, NULL, 0, 0, 1, 1, "GUI:OnlineLadderPlayer", name );
		if (s_rowButton[ i ])
		{
			GadgetButtonSetText( s_rowButton[ i ], UnicodeString::TheEmptyString );
			s_rowButton[ i ]->winSetDrawFunc( drawLadderRow );
			s_rowButton[ i ]->winHide( TRUE );
		}
		s_rowNick[ i ].clear();
		s_rowMine[ i ] = FALSE;
	}

	// his row until a page carries it: what the server said of him at sign-in
	s_me = OnlineLadderRow();
	s_hasMe = FALSE;
	const AsciiString self = localNick();
	OnlinePlayerInfo info;
	if (self.isNotEmpty() && OnlineGetPlayerInfo( self, info ))
	{
		s_me.nick = self;
		s_me.rank = max( 0, info.rank );
		s_me.hasRating = info.hasRating;
		s_me.exactRating = info.exactRating;
		s_me.hasElo = info.hasElo;
		s_me.elo = info.elo;
		s_me.rating = info.rating;
		s_me.tier = info.tier;
		s_me.wins = max( 0, info.wins );
		s_me.losses = max( 0, info.losses );
		s_hasMe = TRUE;
	}
}

static void destroyLadderGadgets( void )
{
	for (Int i = 0; i < LADDER_ROWS; ++i)
	{
		if (s_rowButton[ i ])
			TheWindowManager->winDestroy( s_rowButton[ i ] );
		s_rowButton[ i ] = NULL;
		s_rowNick[ i ].clear();
	}
	buttonPrev = buttonNext = buttonJump = NULL;		// the master's
}

static void drawLadder( void )
{
	Int offset = 0;
	std::vector<OnlineLadderRow> rows;
	OnlineLadderRow me;
	Bool hasMe = FALSE;
	const OnlineLadderState state = OnlineGetLadder( offset, rows, me, hasMe );
	if ((Int)state == s_ladderShown)
		return;
	s_ladderShown = (Int)state;
	if (hasMe)
	{
		s_me = me;
		s_hasMe = TRUE;
	}
	layoutLadder( state, offset, rows, hasMe );
	DEBUG_LOG(( "LADDER PAGE state=%d offset=%d rows=%d me=%d rank=%d\n", (Int)state, offset, (Int)rows.size(), (Int)hasMe,
		s_hasMe ? s_me.rank : 0 ));
}

static void requestLadderPage( Int offset )
{
	s_ladderOffset = max( 0, offset );
	s_ladderShown = -1;
	OnlineRequestLadder( s_ladderOffset );
	drawLadder();
}

/** A row clicked: its player's card over the ladder.  The ladder carries no account ids, so another
	* player's card shows his ratings and record (stats{nick}) and no match history; his own has both. */
static void openRowCard( GameWindow *control )
{
	for (Int i = 0; i < LADDER_ROWS; ++i)
	{
		if (control != s_rowButton[ i ] || s_rowNick[ i ].isEmpty())
			continue;
		Int id = -1;
		if (s_rowMine[ i ] && TheGameSpyInfo)
			id = TheGameSpyInfo->getLocalProfileID();
		else if (TheGameSpyInfo && TheGameSpyInfo->getPlayerInfoMap())
		{
			PlayerInfoMap::iterator found = TheGameSpyInfo->getPlayerInfoMap()->find( s_rowNick[ i ] );
			if (found != TheGameSpyInfo->getPlayerInfoMap()->end() && found->second.m_profileID > 0)
				id = found->second.m_profileID;
		}
		DEBUG_LOG(( "LADDER CARD nick=%s id=%d\n", s_rowNick[ i ].str(), id ));
		GameSpyCloseOverlay( GSOVERLAY_PLAYERINFO );
		SetLookAtPlayer( id, s_rowNick[ i ] );
		GameSpyOpenOverlay( GSOVERLAY_PLAYERINFO );
		return;
	}
}

/* Back, or a tab (UIStyle::onlineTabClicked): Back's body, which holds nothing to ask about here, then
	 the tab's screen as the next one, pushed over the hub once this one is popped; Home only pops. */
static void leaveTo( UIStyle::OnlineTab to )
{
	nextScreen = UIStyle::onlineTabScreen( to );
	TheShell->pop();
}


//-------------------------------------------------------------------------------------------------
/** Initialize the single player menu */
//-------------------------------------------------------------------------------------------------
void WOLLadderScreenInit( WindowLayout *layout, void *userData )
{
	TheShell->showShellMap(TRUE);
	nextScreen = NULL;

	// get ids for our children controls
	parentWindowID = TheNameKeyGenerator->nameToKey( AsciiString("WOLLadderScreen.wnd:LadderParent") );
	buttonBackID = TheNameKeyGenerator->nameToKey( AsciiString("WOLLadderScreen.wnd:ButtonBack") );
	windowLadderID = TheNameKeyGenerator->nameToKey( AsciiString("WOLLadderScreen.wnd:WindowLadder") );

	parentWindow = TheWindowManager->winGetWindowFromId( NULL, parentWindowID );
	buttonBack = TheWindowManager->winGetWindowFromId( parentWindow, buttonBackID );
	windowLadder = TheWindowManager->winGetWindowFromId( parentWindow, windowLadderID );

	if (OnlineIsEnabled())
	{
		UIStyle::onlinePageInit( parentWindow, "WOLLadderScreen.wnd", UIStyle::ONLINE_TAB_LADDER );
		if (windowLadder)
			windowLadder->winSetDrawFunc( drawPanel );
		showKey( buttonBack, TRUE );
		createLadderGadgets();
		requestLadderPage( 0 );
	}
	else
	{
		// EA's ladder was a web page; the keys the online ladder uses stay hidden
		static const char *const ONLINE_ONLY[] = { "ButtonPrev", "ButtonNext", "ButtonJump" };
		for (Int i = 0; i < (Int)ARRAY_SIZE( ONLINE_ONLY ); ++i)
			if (GameWindow *key = findChild( ONLINE_ONLY[i] ))
				key->winHide( TRUE );
		if (TheWebBrowser != NULL)
			TheWebBrowser->createBrowserWindow("MessageBoard", windowLadder);
	}

	OnlinePlayPage page;
	page.parent = parentWindow;
	page.tab = UIStyle::ONLINE_TAB_LADDER;
	page.menuBoard = TRUE;
	page.leave = leaveTo;
	// from BACK to the page's own keys, Prev and Next
	page.chatAt( 376, 976, 812, 1028 );
	onlinePlayAttach( page );

	// show menu
	layout->hide( FALSE );

	// set keyboard focus to main parent
	TheWindowManager->winSetFocus( parentWindow );

}  // end ReplayMenuInit

//-------------------------------------------------------------------------------------------------
/** single player menu shutdown method */
//-------------------------------------------------------------------------------------------------
void WOLLadderScreenShutdown( WindowLayout *layout, void *userData )
{

	if (OnlineIsEnabled() && GameSpyIsOverlayOpen( GSOVERLAY_PLAYERINFO ))
		GameSpyCloseOverlay( GSOVERLAY_PLAYERINFO );		// a card a row opened goes with the ladder
	destroyLadderGadgets();
	clearPieces();
	onlinePlayDetach();
	UIStyle::onlinePageShutdown( parentWindow );
	if (TheWebBrowser != NULL && !OnlineIsEnabled())
	{
		TheWebBrowser->closeBrowserWindow(windowLadder);
	}

	// hide menu
	layout->hide( TRUE );

	// our shutdown is complete; a tab's screen goes over the hub this uncovers
	TheShell->shutdownComplete( layout, nextScreen != NULL );
	if (nextScreen != NULL)
		TheShell->push( AsciiString( nextScreen ) );
	nextScreen = NULL;

}  // end ReplayMenuShutdown

//-------------------------------------------------------------------------------------------------
/** single player menu update method */
//-------------------------------------------------------------------------------------------------
void WOLLadderScreenUpdate( WindowLayout *layout, void *userData )
{
	if (OnlineIsEnabled())
		OnlineUpdate();		// the lines this screen waits on, whatever lies under it on the shell stack
	// the shell updates the page during a match that began on it too
	if (OnlineIsEnabled() && TheShell->top() == layout && !layout->isHidden())
	{
		onlinePlayTick();
		if (TheShell->isAnimFinished())
			onlinePlayPump();
		// the side column ends higher while the search line stands under it
		static Int foot = 0;
		if (foot != onlinePlayColumnFoot())
		{
			foot = onlinePlayColumnFoot();
			s_ladderShown = -1;
		}
		drawLadder();
		// an invite's toast, as the pages that read the buddy queue have it
		if (TheShell->isAnimFinished())
			FriendsCornerUpdate();
	}
}  // end ReplayMenuUpdate

//-------------------------------------------------------------------------------------------------
/** Replay menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType WOLLadderScreenInput( GameWindow *window, UnsignedInt msg,
																						WindowMsgData mData1, WindowMsgData mData2 )
{

	switch( msg )
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;

			switch( key )
			{

				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{

					//
					// send a simulated selected event to the parent window of the
					// back/exit button
					//
					if( BitTest( state, KEY_STATE_UP ) && !onlinePlayEscape() && !onlinePlayWaiting() )
					{

						TheWindowManager->winSendSystemMsg( window, GBM_SELECTED,
																								(WindowMsgData)buttonBack, buttonBackID );

					}  // end if

					// don't let key fall through anywhere else
					return MSG_HANDLED;

				}  // end escape

			}  // end switch( key )

		}  // end char

	}  // end switch( msg )

	return MSG_IGNORED;

}  // end ReplayMenuInput

//-------------------------------------------------------------------------------------------------
/** single player menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType WOLLadderScreenSystem( GameWindow *window, UnsignedInt msg,
														 WindowMsgData mData1, WindowMsgData mData2 )
{

	switch( msg )
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CREATE:
		{


			break;

		}  // end create

		//---------------------------------------------------------------------------------------------
		case GWM_DESTROY:
		{

			break;

		}  // end case

		// --------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{

			// if we're givin the opportunity to take the keyboard focus we must say we want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = TRUE;

			return MSG_HANDLED;

		}  // end input
		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{
			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();

			if (onlinePlayWaiting() || UIStyle::onlineTabClicked( control, leaveTo ))
				break;

			if( controlID == buttonBackID )
			{

				// thou art directed to return to thy known solar system immediately!
				leaveTo( UIStyle::ONLINE_TAB_HOME );

			}  // end else if
			else if( control == buttonPrev && buttonPrev )
			{
				requestLadderPage( s_ladderOffset - LADDER_PAGE );
			}
			else if( control == buttonNext && buttonNext )
			{
				requestLadderPage( s_ladderOffset + LADDER_PAGE );
			}
			else if( control == buttonJump && buttonJump )
			{
				requestLadderPage( myPage() );
			}
			else
			{
				openRowCard( control );
			}

			break;

		}  // end selected

		default:
			return MSG_IGNORED;
	}  // end switch

	return MSG_HANDLED;
}  // end ReplayMenuSystem

