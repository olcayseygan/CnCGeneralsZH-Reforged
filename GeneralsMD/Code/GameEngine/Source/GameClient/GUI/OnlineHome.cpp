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

// FILE: OnlineHome.cpp ///////////////////////////////////////////////////////////////////////////
//
// The online home's board, words, panes and head.  See OnlineHome.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <limits.h>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/Image.h"
#include "GameClient/MapPicker.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/ScoreScreenLayout.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PersistentStorageThread.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "Lib/Clock.h"
#include "Lib/WideCharFns.h"

//-------------------------------------------------------------------------------------------------
// The board.
//-------------------------------------------------------------------------------------------------

/// the narrowest the home is laid out for, at 1080: a 4:3 screen
static const Int HOME_NARROWEST = 1440;

struct HomeBoard
{
	Real scale;
	Int left, right, top;		///< on the screen: the board's two sides and its top
};

static Bool s_onMenuBoard = FALSE;

static Real s_touchScale = HOME_TOUCH_SCALE;

void homeStandOn( Bool menuBoard, Real touchScale )
{
	s_onMenuBoard = menuBoard;
	s_touchScale = touchScale;
}

static HomeBoard homeBoard( void )
{
	const Int w = TheDisplay->getWidth(), h = TheDisplay->getHeight();
	HomeBoard board;
	if (TouchUI_enabled() || s_onMenuBoard)
	{
		// the phone's masters stand on the menu board, clear of the cutouts at its sides
		const UIStyle::BoardFit fit = UIStyle::boardFit( w, h );
		board.scale = fit.scale;
		board.left = fit.x;
		board.right = w - fit.x;
		board.top = fit.y;
		return board;
	}
	board.scale = min( h / (Real)UIStyle::BOARD_HEIGHT, w / (Real)HOME_NARROWEST );
	board.left = 0;
	board.right = w;
	board.top = ( h - REAL_TO_INT( UIStyle::BOARD_HEIGHT * board.scale + 0.5f ) ) / 2;
	return board;
}

static Real paneScale( void )
{
	return homeBoard().scale * ( TouchUI_enabled() ? s_touchScale : 1.0f );
}

static Int rounded( Real length )
{
	return REAL_TO_INT( length + 0.5f );
}

Int homePx( Real at1080 )
{
	return max( 1, rounded( at1080 * paneScale() ) );
}

Real homeUnits( Int pixels )
{
	return pixels / paneScale();
}

/// a length of the head's, which a phone draws at the board's size
static Int boardPx( Real at1080 )
{
	return max( 1, rounded( at1080 * homeBoard().scale ) );
}

static Int homeX( const HomeBoard &board, Int at1080 )
{
	if (at1080 <= HOME_LEFT_ANCHORED)
		return board.left + rounded( at1080 * board.scale );
	return board.right - rounded( ( UIStyle::BOARD_WIDTH - at1080 ) * board.scale );
}

IRegion2D homeRect( Int left, Int top, Int right, Int bottom )
{
	const HomeBoard board = homeBoard();
	IRegion2D r;
	r.lo.x = homeX( board, left );
	r.lo.y = board.top + rounded( top * board.scale );
	r.hi.x = homeX( board, right );
	r.hi.y = board.top + rounded( bottom * board.scale );
	return r;
}

enum { STAGE_LEFT = 440, STAGE_RIGHT = 1440, STAGE_FEET = 790, WORDS_TOP = 820, NARROW_LIFT = 120 };		///< the unit and its words

Bool homeNarrow( void )
{
	enum { FIGURES_ROOM = 780 };
	const IRegion2D stage = homeRect( STAGE_LEFT, 0, STAGE_RIGHT, 0 );
	return stage.hi.x - stage.lo.x < rounded( FIGURES_ROOM * homeBoard().scale );
}

static HomeStagePlace s_stagePlace = HOME_STAGE_HOME;

void homeSetStage( HomeStagePlace place )
{
	s_stagePlace = place;
}

IRegion2D homeStage( void )
{
	enum { PROFILE_STAGE_LEFT = 1254, PROFILE_STAGE_RIGHT = 1876, PROFILE_FEET = 655, PASS_STAGE_LEFT = 500, PASS_STAGE_RIGHT = 1370, PASS_FEET = 700,
		SIGN_IN_STAGE_RIGHT = 1380, SIGN_IN_FEET = 860 };
	if (s_stagePlace == HOME_STAGE_HOME)
		return homeRect( STAGE_LEFT, UIStyle::MENU_HEADER_RULE, STAGE_RIGHT, homeNarrow() ? STAGE_FEET - NARROW_LIFT : STAGE_FEET );
	if (s_stagePlace == HOME_STAGE_SIGN_IN)
		return homeRect( UIStyle::ONLINE_LEFT, UIStyle::MENU_HEADER_RULE, SIGN_IN_STAGE_RIGHT, SIGN_IN_FEET );
	homeStandOn( TRUE );
	const IRegion2D room = s_stagePlace == HOME_STAGE_PROFILE
		? homeRect( PROFILE_STAGE_LEFT, UIStyle::MENU_HEADER_RULE, PROFILE_STAGE_RIGHT, PROFILE_FEET )
		: homeRect( PASS_STAGE_LEFT, UIStyle::MENU_HEADER_RULE, PASS_STAGE_RIGHT, PASS_FEET );
	homeStandOn( FALSE );
	return room;
}

/// Arial at that em, never under the least the screen may show
static GameFont *arial( Int em, Bool bold )
{
	const Int least = TouchUI_enabled() ? TouchUI_textSmall() : (Int)UIStyle::MENU_TEXT_FLOOR;
	return TheFontLibrary->getFont( AsciiString( "Arial" ), UIStyle::menuFontPoints( max( least, em ) ), bold );
}

GameFont *homeFont( Int px1080, Bool bold )
{
	return arial( homePx( (Real)px1080 ), bold );
}

//-------------------------------------------------------------------------------------------------
// Words.  A display string is a texture of its own, so each is kept while it is drawn and freed once it
// has not been for a while: a clock's old seconds, a friend who left.
//-------------------------------------------------------------------------------------------------
enum { WORDS_KEPT_PASSES = 120, FITS_KEPT = 600, PARAGRAPHS_KEPT = 100 };

struct HomeWord
{
	DisplayString *string;
	UnsignedInt drawn;		///< the pass that last drew it
};
typedef std::pair< GameFont *, std::basic_string< WideChar > > HomeWordKey;
typedef std::pair< HomeWordKey, std::pair< Int, Bool > > HomeFitKey;		///< and the room, and whether it is a name
static std::map< HomeWordKey, HomeWord > s_words;
static std::map< HomeFitKey, UnicodeString > s_fits;
static UnsignedInt s_pass = 0;

static DisplayString *homeString( const UnicodeString &words, GameFont *font )
{
	const HomeWordKey key( font, std::basic_string< WideChar >( words.str() ) );
	std::map< HomeWordKey, HomeWord >::iterator it = s_words.find( key );
	if (it == s_words.end())
	{
		HomeWord made;
		made.string = TheDisplayStringManager->newDisplayString();
		made.string->setFont( font );
		made.string->setText( words );
		it = s_words.insert( std::make_pair( key, made ) ).first;
	}
	it->second.drawn = s_pass;
	return it->second.string;
}

static const UnicodeString &homeFitted( const UnicodeString &words, GameFont *font, Int widest, Bool name )
{
	const HomeFitKey key( HomeWordKey( font, std::basic_string< WideChar >( words.str() ) ), std::make_pair( widest, name ) );
	std::map< HomeFitKey, UnicodeString >::iterator it = s_fits.find( key );
	if (it == s_fits.end())
		it = s_fits.insert( std::make_pair( key, name ? UIStyle::fitName( words, font, widest )
			: UIStyle::fitText( words, font, widest ) ) ).first;
	return it->second;
}

Int homeWidth( const UnicodeString &words, GameFont *font )
{
	if (words.isEmpty())
		return 0;
	Int w, h;
	homeString( words, font )->getSize( &w, &h );
	return w;
}

Int homeWords( const UnicodeString &words, GameFont *font, Int x, Int middle, Color color, HomeAlign align, Int widest, Bool name )
{
	const UnicodeString shown = widest > 0 ? homeFitted( words, font, widest, name ) : words;
	if (shown.isEmpty())
		return 0;
	DisplayString *string = homeString( shown, font );
	Int w, h;
	string->getSize( &w, &h );
	const Int left = align == HOME_RIGHT ? x - w : align == HOME_CENTRE ? x - w / 2 : x;
	string->draw( left, middle - h / 2, color, UIStyle::SHADOW );
	return w;
}

//-------------------------------------------------------------------------------------------------
// A player's shown name.
//-------------------------------------------------------------------------------------------------
typedef std::basic_string< WideChar > HomeText;
static std::map< HomeText, std::map< HomeText, UnsignedInt > > s_tagsSeen;		///< each name with its clan: its tags, and the pass that last drew each
static GameWindow *s_drawnPane = NULL;		///< the pane homePaneBegin was last called for

/// the clan's and the tag's size beside a name of that size
static Int quietText( Int text1080 )
{
	return text1080 >= 28 ? text1080 * 5 / 7 : text1080 >= UIStyle::MENU_TEXT_ROW_FIGURE ? 18 : text1080 >= UIStyle::MENU_TEXT_BODY ? 15
		: UIStyle::MENU_TEXT_LABEL;
}

/// the name in font, which is size at 1080 on a board of that scale; cut to widest, 0 for all of it
static HomeNamePieces piecesOf( const OnlineNickParts &nick, Bool tagged, GameFont *font, Int size, Real scale, Int widest )
{
	static const Real CLAN_GAP = 0.26f, TAG_GAP = 2.0f, BASELINE = 0.3465f;		// shares of the size, but for the tag's pixels
	const Int quiet = quietText( size );
	HomeNamePieces shown;
	shown.font = font;
	shown.quiet = arial( rounded( quiet * scale ), FALSE );
	shown.clan = nick.clan;
	shown.name = nick.name;
	shown.tag = tagged ? nick.tag : UnicodeString::TheEmptyString;
	shown.afterClan = shown.clan.isEmpty() ? 0 : rounded( size * CLAN_GAP * scale );
	shown.beforeTag = shown.tag.isEmpty() ? 0 : max( 1, rounded( TAG_GAP * scale ) );
	shown.drop = rounded( BASELINE * ( size - quiet ) * scale );
	const Int rest = homeWidth( shown.clan, shown.quiet ) + shown.afterClan + shown.beforeTag + homeWidth( shown.tag, shown.quiet );
	if (widest > 0 && rest + homeWidth( shown.name, font ) > widest)
		shown.name = homeFitted( nick.name, font, max( 1, widest - rest ), TRUE );
	shown.width = rest + homeWidth( shown.name, font );
	return shown;
}

static HomeNamePieces nameAtSize( const OnlineNickParts &nick, Bool tagged, Int text1080, Bool bold, Int widest )
{
	return piecesOf( nick, tagged, homeFont( text1080, bold ), text1080, paneScale(), widest );
}

HomeNamePieces homeNamePieces( const UnicodeString &name, GameFont *font, Int widest )
{
	const OnlineNickParts nick = OnlineSplitNick( OnlineNickBytes( name ) );
	const Real scale = UIStyle::boardFit( TheDisplay->getWidth(), TheDisplay->getHeight() ).scale;
	const Int size = rounded( font->pointSize * 4 / ( 3 * scale ) );		// menuFontPoints' em, back at 1080
	const HomeNamePieces whole = piecesOf( nick, TRUE, font, size, scale, 0 );
	return whole.width <= widest ? whole : piecesOf( nick, FALSE, font, size, scale, widest );
}

/// two players this name with this clan stands for on the screen: without their tags they would read alike
static Bool isNameAmbiguous( const OnlineNickParts &nick )
{
	std::map< HomeText, UnsignedInt > &tags = s_tagsSeen[ HomeText( nick.clan.str() ) + nick.name.str() ];
	tags[ nick.tag.str() ] = s_pass;
	Int now = 0;
	for (std::map< HomeText, UnsignedInt >::const_iterator it = tags.begin(); it != tags.end(); ++it)
		now += s_pass - it->second <= 1;
	return now > 1;
}

static HomeNamePieces fitShownName( const OnlineNickParts &nick, Int text1080, Bool bold, Int widest, Int smallest )
{
	static const Int STEPS[] = { UIStyle::MENU_TEXT_ROW_FIGURE, UIStyle::MENU_TEXT_KEY, UIStyle::MENU_TEXT_BODY, UIStyle::MENU_TEXT_HINT };
	const Bool ambiguous = isNameAmbiguous( nick );
	HomeNamePieces shown = nameAtSize( nick, TRUE, text1080, bold, 0 );
	if (widest <= 0 || shown.width <= widest)
		return shown;
	Int size = text1080;
	shown = nameAtSize( nick, ambiguous, size, bold, 0 );
	for (Int i = 0; i < (Int)ARRAY_SIZE( STEPS ) && shown.width > widest; ++i)
	{
		if (STEPS[ i ] >= size || STEPS[ i ] < smallest || smallest == 0)
			continue;
		size = STEPS[ i ];
		shown = nameAtSize( nick, ambiguous, size, bold, 0 );
	}
	return shown.width <= widest ? shown : nameAtSize( nick, ambiguous, size, bold, widest );
}

Int homeNameWidth( const AsciiString &nick, Int text1080, Bool bold )
{
	return nameAtSize( OnlineSplitNick( nick ), TRUE, text1080, bold, 0 ).width;
}

HomeName homeName( const AsciiString &nick, Int text1080, Bool bold, Int x, Int middle, Color color, HomeAlign align, Int widest,
	Int smallest )
{
	const OnlineNickParts parts = OnlineSplitNick( nick );
	const HomeNamePieces shown = fitShownName( parts, text1080, bold, widest, smallest );
	const Int left = align == HOME_RIGHT ? x - shown.width : align == HOME_CENTRE ? x - shown.width / 2 : x;
	Int at = left;
	at += homeWords( shown.clan, shown.quiet, at, middle + shown.drop, UIStyle::MUTED ) + shown.afterClan;
	at += homeWords( shown.name, shown.font, at, middle, color ) + shown.beforeTag;
	homeWords( shown.tag, shown.quiet, at, middle + shown.drop, UIStyle::MUTED );

	HomeName drawn;
	drawn.width = shown.width;
	if (shown.tag.isEmpty())
		drawn.lostTag = parts.tag;
	const IRegion2D box = { { left, middle - shown.font->height / 2 }, { left + shown.width, middle + shown.font->height / 2 } };
	if (!drawn.lostTag.isEmpty() && homeHovered( s_drawnPane, box ))
		TheMouse->setCursorTooltip( OnlineNickText( nick ) );
	return drawn;
}

Int homeCapitals( const UnicodeString &words, Int x, Int middle, Color color, HomeAlign align, Int widest )
{
	GameFont *font = homeFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	UnicodeString shown = UIStyle::capitals( words );
	if (widest > 0 && UIStyle::trackedWidth( shown, font, UIStyle::MENU_LABEL_TRACKING ) > widest)
		shown = UIStyle::fitCapitals( words, font, widest, UIStyle::MENU_LABEL_TRACKING );
	const Int w = UIStyle::trackedWidth( shown, font, UIStyle::MENU_LABEL_TRACKING );
	const Int left = align == HOME_RIGHT ? x - w : align == HOME_CENTRE ? x - w / 2 : x;
	UIStyle::drawTracked( shown, font, left, middle - font->height / 2, color, UIStyle::MENU_LABEL_TRACKING );
	return w;
}

static Int measureHomeWords( const UnicodeString &text, void *context )
{
	return homeWidth( text, (GameFont *)context );
}

/// a paragraph broken once for its font and room (with the most lines as the fit's second part)
static std::map< std::pair< HomeWordKey, std::pair< Int, Int > >, std::vector<UnicodeString> > s_paragraphs;

const std::vector<UnicodeString> &homeLines( const UnicodeString &words, GameFont *font, Int widest, Int mostLines )
{
	std::vector<UnicodeString> &lines = s_paragraphs[ std::make_pair( HomeWordKey( font, std::basic_string< WideChar >( words.str() ) ),
		std::make_pair( widest, mostLines ) ) ];
	if (lines.empty() && !words.isEmpty())
		UIStyle::wrapFitted( words, widest, mostLines, TheGlobalData->m_textLanguage, measureHomeWords, font, lines );
	return lines;
}

//-------------------------------------------------------------------------------------------------
// Boxes, cells and keys.
//-------------------------------------------------------------------------------------------------

void homeFill( const IRegion2D &r, Color color )
{
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, color );
}

void homeEdge( const IRegion2D &r, Color color )
{
	TheDisplay->drawOpenRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, 1.0f, color );
}

void homeBox( const IRegion2D &box )
{
	// one blur of the scene serves every card: UIStyle::glass would blur the screen again for each
	TheDisplay->drawBackdropBlur( box.lo.x, box.lo.y, box.hi.x, box.hi.y );
	homeFill( box, GameMakeColor( 0, 0, 0, 170 ) );
	homeEdge( box, UIStyle::FRAME );
}

void homeWell( const IRegion2D &box )
{
	homeFill( box, GameMakeColor( 10, 12, 20, 230 ) );
	homeEdge( box, UIStyle::withAlpha( UIStyle::FRAME, 200 ) );
	const Int size = box.hi.y - box.lo.y;
	const Int text = size >= homePx( 80.0f ) ? UIStyle::MENU_TEXT_TEAM_FIGURE : size >= homePx( 40.0f ) ? UIStyle::MENU_TEXT_ROW_FIGURE
		: UIStyle::MENU_TEXT_HINT;
	homeWords( UnicodeString( u"?" ), homeFont( text ), ( box.lo.x + box.hi.x ) / 2, ( box.lo.y + box.hi.y ) / 2, UIStyle::MUTED,
		HOME_CENTRE );
}

void homePortrait( const Image *portrait, const IRegion2D &box )
{
	if (portrait)
		TheDisplay->drawImage( portrait, box.lo.x, box.lo.y, box.hi.x, box.hi.y );
	else
		homeWell( box );
}

void homeClanPlate( const IRegion2D &at )
{
	static const Real ARM = 0.16f, SMALL = 60.0f;
	const Int tall = at.hi.y - at.lo.y, stroke = homePx( tall > homePx( SMALL ) ? 3.0f : 2.0f );
	const Int arm = max( REAL_TO_INT( tall * ARM ), 3 * stroke );
	homeFill( at, GameMakeColor( 0, 0, 0, 150 ) );
	TheDisplay->drawFillRect( at.lo.x, at.lo.y, stroke, tall, UIStyle::EDGE_LIT );
	TheDisplay->drawFillRect( at.hi.x - stroke, at.lo.y, stroke, tall, UIStyle::EDGE_LIT );
	const Int rows[] = { at.lo.y, at.hi.y - stroke };
	for (size_t i = 0; i < ARRAY_SIZE( rows ); ++i)
	{
		TheDisplay->drawFillRect( at.lo.x, rows[ i ], arm, stroke, UIStyle::EDGE_LIT );
		TheDisplay->drawFillRect( at.hi.x - arm, rows[ i ], arm, stroke, UIStyle::EDGE_LIT );
	}
}

/// a tier's rank portrait in that side's uniform, a recruit's before the first rank
static const Image *tierPortrait( UIStyle::RatingTier tier, const AsciiString &side )
{
	return tier == UIStyle::TIER_UNRANKED ? UIStyle::rankImage( AsciiString::TheEmptyString, 0 ) : UIStyle::tierImage( tier, side );
}

const Image *homeMyPortrait( UIStyle::RatingTier tier )
{
	const PlayerTemplate *army = onlinePlayArmy() >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( onlinePlayArmy() ) : NULL;
	return tierPortrait( tier, army ? army->getBaseSide() : AsciiString( "Random" ) );
}

static std::set<Int> s_portraitsAsked;				///< the players this page asked the server about
static UnsignedInt s_portraitAskedAt = 0;

const Image *homePlayerPortrait( Int id, const AsciiString &nick )
{
	enum { ASK_PACE_MS = 250 };
	if (TheGameSpyInfo == NULL)		// the offline game knows no accounts
		return NULL;
	OnlinePlayerInfo info;
	OnlineGetPlayerInfo( nick, info );
	if (id == TheGameSpyInfo->getLocalProfileID())
		return homeMyPortrait( UIStyle::playerTier( info ) );
	if (info.hasStats)
		return tierPortrait( UIStyle::playerTier( info ), AsciiString( "Random" ) );
	const UnsignedInt now = Clock_Milliseconds();
	if (now - s_portraitAskedAt >= ASK_PACE_MS && s_portraitsAsked.insert( id ).second)
	{
		s_portraitAskedAt = now;
		PSRequest req;
		req.requestType = PSRequest::PSREQUEST_READPLAYERSTATS;		// by id: an offline player is found too
		req.player.id = id;
		TheGameSpyPSMessageQueue->addRequest( req );
	}
	return NULL;
}

const Image *homeArmyPortrait( Int playerTemplate )
{
	return UIStyle::factionPortrait( playerTemplate >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( playerTemplate ) : NULL );
}

static const PlayerTemplate *armyTemplate( const AsciiString &army )
{
	return army.isEmpty() ? NULL : ThePlayerTemplateStore->findPlayerTemplate( TheNameKeyGenerator->nameToKey( army ) );
}

const Image *homeArmyPicture( const AsciiString &army )
{
	return UIStyle::factionPortrait( armyTemplate( army ) );
}

UnicodeString homeArmyName( const AsciiString &army )
{
	if (const char *shortKey = ScoreScreen_armyShortKey( army.str() ))
		return TheGameText->fetch( shortKey );
	const PlayerTemplate *found = armyTemplate( army );
	return found ? found->getDisplayName() : TheGameText->fetch( "GUI:Random" );
}

UnicodeString homeJoined( const UnicodeString &first, const UnicodeString &second )
{
	UnicodeString text;
	text.format( u"%s \x00B7 %s", first.str(), second.str() );
	return text;
}

UnicodeString homeAge( Int seconds )
{
	enum { MINUTE = 60, HOUR = 60 * MINUTE, DAY = 24 * HOUR };
	UnicodeString text;
	if (seconds < HOUR)
		text.format( OnlineWords::say( "GUI:OnlineHubAgoMinutes" ), max( 1, seconds / MINUTE ) );
	else if (seconds < DAY)
		text.format( OnlineWords::say( "GUI:OnlineHubAgoHours" ), seconds / HOUR );
	else if (seconds < 2 * DAY)
		text = OnlineWords::say( "GUI:OnlineHubYday" );
	else
		text.format( OnlineWords::say( "GUI:OnlineHubAgoDays" ), seconds / DAY );
	return text;
}

UnicodeString homePercent( Int part, Int whole )
{
	return whole > 0 ? UIStyle::percentText( UIStyle::percent( part, whole ) ) : UnicodeString( u"-" );
}

void homeResultChip( const IRegion2D &at, Bool won )
{
	homeFill( at, won ? GameMakeColor( 30, 92, 44, 255 ) : GameMakeColor( 120, 36, 30, 255 ) );
	homeWords( UIStyle::capitals( TheGameText->fetch( won ? "GUI:OnlineWinLetter" : "GUI:OnlineLossLetter" ) ),
		homeFont( UIStyle::MENU_TEXT_LABEL, TRUE ), ( at.lo.x + at.hi.x ) / 2, ( at.lo.y + at.hi.y ) / 2, UIStyle::INK, HOME_CENTRE );
}

UnicodeString homeColorName( Int color )
{
	MultiplayerColorDefinition *def = color >= 0 ? TheMultiplayerSettings->getColor( color ) : NULL;
	return TheGameText->fetch( def ? def->getTooltipName() : AsciiString( "GUI:Random" ) );
}

Color homeSeatColor( Int color )
{
	MultiplayerColorDefinition *def = color >= 0 ? TheMultiplayerSettings->getColor( color ) : NULL;
	return def ? def->getColor() : GameMakeColor( 128, 128, 128, 255 );
}

void homeSwatch( const IRegion2D &at, Int color )
{
	homeFill( at, homeSeatColor( color ) );
	homeEdge( at, UIStyle::FRAME );
	if (color < 0)
		homeWords( UnicodeString( u"?" ), homeFont( UIStyle::MENU_TEXT_LABEL, TRUE ), ( at.lo.x + at.hi.x ) / 2, ( at.lo.y + at.hi.y ) / 2,
			UIStyle::INK, HOME_CENTRE );
}

void homeDisc( Int centre, Int middle, Int radius, Color color )
{
	for (Int row = -radius; row <= radius; ++row)
	{
		const Int half = REAL_TO_INT( sqrtf( (Real)( radius * radius - row * row ) ) );
		TheDisplay->drawFillRect( centre - half, middle + row, 2 * half + 1, 1, color );
	}
}

void homeDot( Int left, Int middle, Color color )
{
	const Int radius = homePx( 5.0f );
	homeDisc( left + radius, middle, radius, color );
}

void homeStroke( const std::vector<ICoord2D> &points, Real stroke, Color color )
{
	const Real wide = max( 1.0f, stroke * paneScale() );
	for (size_t i = 1; i < points.size(); ++i)
		TheDisplay->drawLine( points[ i - 1 ].x, points[ i - 1 ].y, points[ i ].x, points[ i ].y, wide, color );
}

void homeArea( const std::vector<ICoord2D> &points, Color color )
{
	const size_t count = points.size();
	Int top = INT_MAX, foot = INT_MIN;
	for (size_t i = 0; i < count; ++i)
	{
		top = min( top, points[ i ].y );
		foot = max( foot, points[ i ].y );
	}
	for (Int row = top; row < foot; ++row)
	{
		std::vector<Int> crossed;		// where the outline passes the row; it is inside between each two
		for (size_t i = 0; i < count; ++i)
		{
			const ICoord2D &from = points[ i ], &to = points[ ( i + 1 ) % count ];
			if (( from.y <= row ) != ( to.y <= row ))
				crossed.push_back( from.x + ( row - from.y ) * ( to.x - from.x ) / ( to.y - from.y ) );
		}
		std::sort( crossed.begin(), crossed.end() );
		for (size_t i = 0; i + 1 < crossed.size(); i += 2)
			TheDisplay->drawFillRect( crossed[ i ], row, crossed[ i + 1 ] - crossed[ i ], 1, color );
	}
}

void homeRing( Int centre, Int middle, Int radius, Color color )
{
	enum { SIDES = 24 };
	const Real line = max( 1.0f, 1.6f * paneScale() );
	Int fromX = centre + radius, fromY = middle;
	for (Int side = 1; side <= SIDES; ++side)
	{
		const Real angle = 2.0f * PI * side / SIDES;
		const Int toX = centre + rounded( radius * cosf( angle ) ), toY = middle + rounded( radius * sinf( angle ) );
		TheDisplay->drawLine( fromX, fromY, toX, toY, line, color );
		fromX = toX;
		fromY = toY;
	}
}

void homeMark( const IRegion2D &box, HomeMark mark, Color color, Real larger )
{
	enum { STROKES = 2 };
	static const Real FROM_TO[][ STROKES ][ 4 ] = {		// from the middle, at 1080
		{ { -6, 0, -2, 4 }, { -2, 4, 6, -5 } },
		{ { -4, -4, 4, 4 }, { -4, 4, 4, -4 } },
		{ { -2, -5, 3, 0 }, { 3, 0, -2, 5 } },
		{ { -5, -2, 0, 3 }, { 0, 3, 5, -2 } },
		{ { 2, -5, -3, 0 }, { -3, 0, 2, 5 } },
		{ { -5, 0, 5, 0 }, { 0, -5, 0, 5 } },
	};
	const Int x = ( box.lo.x + box.hi.x ) / 2, y = ( box.lo.y + box.hi.y ) / 2;
	static const Real TOUCH_KEY_LARGER = 1.6f;		// a finger's keys outgrow the pane's own scale, and their marks with them
	const Real scale = paneScale() * ( TouchUI_enabled() ? TOUCH_KEY_LARGER : 1.0f ), reach = scale * larger;
	for (Int i = 0; i < STROKES; ++i)
	{
		const Real *at = FROM_TO[ mark ][ i ];
		TheDisplay->drawLine( x + REAL_TO_INT( at[ 0 ] * reach ), y + REAL_TO_INT( at[ 1 ] * reach ), x + REAL_TO_INT( at[ 2 ] * reach ),
			y + REAL_TO_INT( at[ 3 ] * reach ), max( 1.0f, 1.6f * scale ), color );
	}
}

void homePingBars( Int left, Int middle, Int ms )
{
	enum { BARS = 4, PITCH = 6, WIDE = 4, SHORTEST = 5, RISE = 4, FOOT = 9 };
	enum { FAST_MS = 60, GOOD_MS = 100 };
	const Int lit = ms < 0 ? 0 : ms < FAST_MS ? BARS : ms < GOOD_MS ? 3 : ms < LOBBY_PING_SLOW_MS ? 2 : 1;
	const Color color = lit > 2 ? GameMakeColor( 62, 209, 46, 255 ) : lit == 2 ? GameMakeColor( 255, 214, 0, 255 ) : GameMakeColor( 255, 90, 60, 255 );
	for (Int bar = 0; bar < BARS; ++bar)
	{
		IRegion2D at;
		at.lo.x = left + homePx( (Real)( bar * PITCH ) );
		at.hi.x = at.lo.x + homePx( (Real)WIDE );
		at.hi.y = middle + homePx( (Real)FOOT );
		at.lo.y = at.hi.y - homePx( (Real)( SHORTEST + bar * RISE ) );
		homeFill( at, bar < lit ? color : UIStyle::withAlpha( UIStyle::FRAME, 200 ) );
	}
}

void homeLock( Int left, Int middle )
{
	static const Real SIDE = 15.0f;
	const Int side = homePx( SIDE );
	if (const Image *lock = TheMappedImageCollection->findImageByName( "Password" ))
		TheDisplay->drawImage( lock, left, middle - side / 2, left + side, middle - side / 2 + side );
}

struct HomeCell
{
	GameWindow *pane;
	IRegion2D at;
	HomePress press, menu;
	Int index;
};
/// a scroll bar that answers the mouse (homeTrack), lying down where it is wider than tall
struct HomeTrack
{
	GameWindow *pane;
	IRegion2D at;
	Int shown, all;
	Bool liesDown( void ) const { return at.hi.x - at.lo.x > at.hi.y - at.lo.y; }
	HomePress toLine;		///< what tells a pane's tracks apart, from one draw to the next
};
static std::vector<HomeTrack> s_tracks;
static HomePress s_slidTrack = NULL;		///< the track the button went down on
static std::vector<HomeCell> s_cells;
static std::map< GameWindow *, HomePress > s_wheels;
static HomeCell s_down;			///< the cell the left button went down on, pane NULL for none
static ICoord2D s_dragFrom;	///< where the finger went down, then where the list last followed it to

static Bool contains( const IRegion2D &r, Int x, Int y )
{
	return x >= r.lo.x && x < r.hi.x && y >= r.lo.y && y < r.hi.y;
}

void homeCell( GameWindow *pane, const IRegion2D &at, HomePress press, Int index, HomePress menu )
{
	HomeCell cell;
	cell.pane = pane;
	cell.at = at;
	cell.press = press;
	cell.menu = menu;
	cell.index = index;
	s_cells.push_back( cell );
}

Bool homePressedTwice( Int index )
{
	enum { DOUBLE_CLICK_MS = 400 };
	static Int s_pressed = 0;
	static UnsignedInt s_pressedAt = 0;
	const UnsignedInt now = Clock_Milliseconds();
	const Bool twice = index == s_pressed && now - s_pressedAt < DOUBLE_CLICK_MS;
	s_pressed = index;
	s_pressedAt = twice ? 0 : now;		// a third click begins anew
	return twice;
}

/// the topmost cell there: the last one drawn
static const HomeCell *cellAt( GameWindow *pane, Int x, Int y )
{
	for (size_t i = s_cells.size(); i-- > 0; )
		if (s_cells[ i ].pane == pane && contains( s_cells[ i ].at, x, y ))
			return &s_cells[ i ];
	return NULL;
}

Bool homeHovered( GameWindow *pane, const IRegion2D &at )
{
	if (TouchUI_enabled() || TheMouse == NULL)
		return FALSE;
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	return contains( at, mouse.x, mouse.y ) && TheWindowManager->getWindowUnderCursor( mouse.x, mouse.y ) == pane;
}

/// the lines in sight stand round the pointer, while the button that went down on their track is held
static Bool slideTrack( GameWindow *pane, Int x, Int y )
{
	for (size_t i = 0; s_slidTrack != NULL && i < s_tracks.size(); ++i)
	{
		const HomeTrack track = s_tracks[ i ];
		if (track.pane != pane || track.toLine != s_slidTrack)
			continue;
		const Int along = track.liesDown() ? x - track.at.lo.x : y - track.at.lo.y;
		const Int run = track.liesDown() ? track.at.hi.x - track.at.lo.x : track.at.hi.y - track.at.lo.y;
		const Int first = track.all * along / max( 1, run ) - track.shown / 2;
		track.toLine( min( max( 0, first ), max( 0, track.all - track.shown ) ) );
		return TRUE;
	}
	return FALSE;
}

static HomePress trackAt( GameWindow *pane, Int x, Int y )
{
	static const Real REACH = 10.0f;		// a line 4 wide is no target by itself
	for (size_t i = 0; i < s_tracks.size(); ++i)
	{
		IRegion2D target = s_tracks[ i ].at;
		Int &before = s_tracks[ i ].liesDown() ? target.lo.y : target.lo.x, &after = s_tracks[ i ].liesDown() ? target.hi.y : target.hi.x;
		before -= homePx( REACH );
		after += homePx( REACH );
		if (s_tracks[ i ].pane == pane && contains( target, x, y ))
			return s_tracks[ i ].toLine;
	}
	return NULL;
}

static WindowMsgHandledType homePaneInput( GameWindow *pane, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	const Int x = (Int)( mData1 & 0xFFFF ), y = (Int)( ( mData1 >> 16 ) & 0xFFFF );
	switch (msg)
	{
		case GWM_LEFT_DOWN:
		{
			s_down.pane = NULL;
			s_slidTrack = trackAt( pane, x, y );
			if (slideTrack( pane, x, y ))
				return MSG_HANDLED;
			const HomeCell *cell = cellAt( pane, x, y );
			s_down.pane = cell && cell->press ? pane : NULL;
			if (s_down.pane)
				s_down = *cell;
			s_dragFrom.x = x;
			s_dragFrom.y = y;
			return MSG_HANDLED;
		}
		case GWM_LEFT_DRAG:
		{
			if (slideTrack( pane, x, y ))
				return MSG_HANDLED;
			static const Real DRAG_STEP = 36.0f;		// a list's line, at 1080
			const std::map< GameWindow *, HomePress >::const_iterator it = s_wheels.find( pane );
			const Int sideways = x - s_dragFrom.x, down = y - s_dragFrom.y;
			const Int dragged = abs( sideways ) > abs( down ) ? sideways : down;
			if (!TouchUI_enabled() || it == s_wheels.end() || abs( dragged ) < homePx( DRAG_STEP ))
				return MSG_HANDLED;
			it->second( dragged < 0 ? 1 : -1 );
			s_dragFrom.x = x;
			s_dragFrom.y = y;
			s_down.pane = NULL;		// a drag is no press
			return MSG_HANDLED;
		}
		case GWM_LEFT_UP:
		{
			// by the press and its index: a list that moved under the finger answers with the same row or not at all
			const HomeCell *cell = cellAt( pane, x, y );
			const Bool same = s_down.pane == pane && cell && cell->press == s_down.press && cell->index == s_down.index;
			s_down.pane = NULL;
			s_slidTrack = NULL;
			if (same)
			{
				const HomeCell pressed = *cell;		// the press may draw the pane anew
				AudioEventRTS click( "GUIClick" );
				if (TheAudio)
					TheAudio->addAudioEvent( &click );
				pressed.press( pressed.index );
			}
			return MSG_HANDLED;
		}
		case GWM_RIGHT_UP:
		{
			const HomeCell *cell = cellAt( pane, x, y );
			if (cell && cell->menu)
			{
				const HomeCell asked = *cell;
				asked.menu( asked.index );
			}
			return MSG_HANDLED;
		}
		case GWM_WHEEL_UP:
		case GWM_WHEEL_DOWN:
		{
			std::map< GameWindow *, HomePress >::const_iterator it = s_wheels.find( pane );
			if (it != s_wheels.end())
				it->second( msg == GWM_WHEEL_UP ? -1 : 1 );
			return MSG_HANDLED;
		}
	}
	return MSG_IGNORED;
}

static UIStyle::KeyState cellState( GameWindow *pane, const IRegion2D &at, HomePress press, Int index, Bool enabled )
{
	if (!enabled)
		return UIStyle::KEY_DISABLED;
	if (s_down.pane == pane && s_down.press == press && s_down.index == index && contains( at, TheMouse->getMouseStatus()->pos.x,
		TheMouse->getMouseStatus()->pos.y ))
		return UIStyle::KEY_PRESSED;
	return homeHovered( pane, at ) ? UIStyle::KEY_HOVER : UIStyle::KEY_NORMAL;
}

/// a key's box, its words, and a second line under them for PLAY
static void drawKeyFace( const IRegion2D &box, UIStyle::KeyState state, Bool primary, Int text1080, const UnicodeString &words,
	const UnicodeString &line )
{
	UIStyle::menuKey( box, NULL, state, primary );
	const Color color = state == UIStyle::KEY_DISABLED ? UIStyle::MUTED : UIStyle::INK;
	const Int centre = ( box.lo.x + box.hi.x ) / 2, height = box.hi.y - box.lo.y, room = box.hi.x - box.lo.x - 2 * homePx( 10.0f );
	const Bool twoLines = !line.isEmpty();
	const Int middle = twoLines ? box.lo.y + height * 28 / 80 : ( box.lo.y + box.hi.y ) / 2;
	homeWords( words, homeFont( text1080, TRUE ), centre, middle, color, HOME_CENTRE, room );
	if (twoLines)
		homeWords( line, homeFont( UIStyle::MENU_TEXT_HINT ), centre, box.lo.y + height * 59 / 80, color, HOME_CENTRE, room );
}

void homeMainKey( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, const UnicodeString &line, HomePress press,
	Bool enabled, Bool primary, Int text1080 )
{
	drawKeyFace( at, cellState( pane, at, press, 0, enabled ), primary, text1080, words, line );
	homeCell( pane, at, enabled ? press : NULL );
}

void homeKey( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, HomePress press, Int index, Bool enabled, Int text1080 )
{
	UIStyle::menuKey( at, NULL, cellState( pane, at, press, index, enabled ), FALSE );
	homeWords( words, homeFont( text1080, TRUE ), ( at.lo.x + at.hi.x ) / 2, ( at.lo.y + at.hi.y ) / 2,
		enabled ? UIStyle::INK : UIStyle::MUTED, HOME_CENTRE, at.hi.x - at.lo.x - 2 * homePx( 8.0f ) );
	if (enabled)
		homeCell( pane, at, press, index );
}

const Color HOME_RED = GameMakeColor( 255, 104, 72, 255 );

void homeRedKey( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, const UnicodeString &line, Bool crossed, HomePress press,
	Int index, Int text1080 )
{
	enum { WORDS_UP = 9, LINE_DOWN = 12, CROSS = 13, SIDE = 24, WORDS_SIDE = 8 };
	const Bool hovered = homeHovered( pane, at );
	homeFill( at, hovered ? GameMakeColor( 92, 24, 20, 240 ) : GameMakeColor( 58, 14, 12, 240 ) );
	homeEdge( at, hovered ? HOME_RED : GameMakeColor( 150, 50, 40, 255 ) );
	homeCell( pane, at, press, index );
	const Real side = crossed || !line.isEmpty() ? (Real)SIDE : (Real)WORDS_SIDE;
	const Int centre = ( at.lo.x + at.hi.x ) / 2, middle = ( at.lo.y + at.hi.y ) / 2, room = at.hi.x - at.lo.x - 2 * homePx( side );
	const Int cross = crossed ? homePx( (Real)CROSS ) : 0, wordsMiddle = line.isEmpty() ? middle : middle - homePx( (Real)WORDS_UP );
	const Int wide = homeWords( words, homeFont( text1080, TRUE ), centre - cross, wordsMiddle, UIStyle::INK, HOME_CENTRE, room - 2 * cross );
	if (crossed)
	{
		IRegion2D mark;
		mark.lo.x = centre + wide / 2;
		mark.lo.y = wordsMiddle - cross / 2;
		mark.hi.x = mark.lo.x + cross;
		mark.hi.y = mark.lo.y + cross;
		homeMark( mark, HOME_MARK_NO, HOME_RED );
	}
	homeWords( line, homeFont( UIStyle::MENU_TEXT_HINT ), centre, middle + homePx( (Real)LINE_DOWN ), UIStyle::INK, HOME_CENTRE, room );
}

void homeBoxGround( GameWindow *pane, const IRegion2D &box, const UnicodeString &title, Real keysTall, HomePress close )
{
	enum { DARK = 168, TITLE_MIDDLE = 41, HEAD = 82, SIDE = 32 };
	const IRegion2D screen = homeWindowBox( pane );
	TheDisplay->staleBackdrop();		// frost the page with its panels, not the stage they were frosted from
	TheDisplay->drawBackdropBlur( screen.lo.x, screen.lo.y, screen.hi.x, screen.hi.y );
	homeFill( screen, GameMakeColor( 0, 0, 0, DARK ) );
	homeCell( pane, screen, close );
	homeCell( pane, box, NULL );
	homeFill( box, GameMakeColor( 8, 12, 18, 236 ) );
	UIStyle::litEdge( box, UIStyle::EDGE );
	const Int wide = box.hi.x - box.lo.x;
	homeWords( UIStyle::capitals( title ), homeFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ), ( box.lo.x + box.hi.x ) / 2,
		homeIn( box, 0, TITLE_MIDDLE, 0, 0 ).lo.y, UIStyle::INK, HOME_CENTRE, wide - 2 * homePx( (Real)SIDE ) );
	UIStyle::litLine( box.lo.x, homeIn( box, 0, HEAD, 0, 0 ).lo.y, wide, 1, UIStyle::FRAME );
	UIStyle::litLine( box.lo.x, box.hi.y - homePx( keysTall ), wide, 1, UIStyle::FRAME );
}

void homeTab( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, Bool open, HomePress press, Int index, Int text1080 )
{
	UIStyle::menuTab( at, NULL, open, !open && homeHovered( pane, at ) );
	homeWords( words, homeFont( text1080, TRUE ), ( at.lo.x + at.hi.x ) / 2, ( at.lo.y + at.hi.y ) / 2,
		open ? UIStyle::ACTIVE : UIStyle::INK, HOME_CENTRE, at.hi.x - at.lo.x - 2 * homePx( 8.0f ) );
	homeCell( pane, at, press, index );
}

void homeScrollBar( const IRegion2D &track, Int first, Int end, Int all, GameWindow *pane, HomePress toLine )
{
	const Int run = track.hi.y - track.lo.y;
	IRegion2D shown = track;
	shown.lo.y = track.lo.y + run * first / all;
	shown.hi.y = track.lo.y + run * end / all;
	homeFill( track, UIStyle::FRAME );
	homeFill( shown, UIStyle::EDGE_LIT );
	if (pane)
		homeTrack( track, end - first, all, pane, toLine );
}

void homeTrack( const IRegion2D &track, Int shown, Int all, GameWindow *pane, HomePress toLine )
{
	HomeTrack answers;
	answers.pane = pane;
	answers.at = track;
	answers.shown = shown;
	answers.all = all;
	answers.toLine = toLine;
	s_tracks.push_back( answers );
}

GameModeCard homeToday( void )
{
	enum { SECONDS_PER_DAY = 86400 };
	return GameModeOfDay( (Int)( time( NULL ) / SECONDS_PER_DAY ) );
}

void homeTodayCard( GameWindow *pane, const IRegion2D &at, const LobbyKindCount &count, HomePress play, Bool enabled )
{
	enum { SIDE = 16, HEAD = 20, HEAD_SHADE = 48, WORDS_SHADE = 125, FOOT = 52, FACT_LINES = 2, FACT_LINE = 20, NAME_OVER_FACT = 28 };
	const GameModeCard game = homeToday();
	const Real width = homeUnits( at.hi.x - at.lo.x ), height = homeUnits( at.hi.y - at.lo.y ), picture = height - FOOT;
	DrawGameModePicture( game.mode, homeIn( at, 0, 0, width, picture ) );
	homeFade( homeIn( at, 0, 0, width, HEAD_SHADE ), 170, 0, FALSE );
	homeFade( homeIn( at, 0, picture - WORDS_SHADE, width, picture ), 0, 220, FALSE );
	homeEdge( at, UIStyle::FRAME );

	const IRegion2D text = homeIn( at, SIDE, 0, width - SIDE, 0 );
	const Int room = text.hi.x - text.lo.x;
	homeCapitals( TheGameText->fetch( "GUI:OnlineHubToday" ), text.lo.x, homeIn( at, 0, HEAD, 0, 0 ).lo.y, UIStyle::INK, HOME_LEFT, room );
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	const std::vector<UnicodeString> &fact = homeLines( TheGameText->fetch( game.lineKey ), hint, room, FACT_LINES );
	const Real first = picture - FACT_LINE * (Int)fact.size();
	for (size_t i = 0; i < fact.size(); ++i)
		homeWords( fact[ i ], hint, text.lo.x, homeIn( at, 0, first + FACT_LINE * (Int)i, 0, 0 ).lo.y, UIStyle::INK );
	homeWords( UIStyle::capitals( TheGameText->fetch( game.nameKey ) ), homeFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ), text.lo.x,
		homeIn( at, 0, first - NAME_OVER_FACT, 0, 0 ).lo.y, UIStyle::INK, HOME_LEFT, room );

	UnicodeString counts;
	counts.format( TheGameText->fetch( "GUI:OnlineHubTodayCounts" ), count.players, count.open );
	const IRegion2D key = TouchUI_enabled() ? homeIn( at, width - 136, height - 48, width - 4, height - 4 )
		: homeIn( at, width - 116, height - 42, width - 12, height - 10 );
	homeWords( counts, hint, text.lo.x, ( key.lo.y + key.hi.y ) / 2, UIStyle::INK, HOME_LEFT, key.lo.x - text.lo.x - homePx( 12.0f ) );
	homeKey( pane, key, UIStyle::capitals( TheGameText->fetch( "GUI:OnlineHubPlay" ) ), play, game.mode, enabled );
}

enum { NOTICE_SIDE = 16, NOTICE_HEAD = 22, NOTICE_WORDS = 56, NOTICE_FOOT = 8, NOTICE_LINES = 8, NOTICE_LINE = 24 };

/// the server's notice broken to a card's width, empty while it has none
static const std::vector<UnicodeString> &noticeLines( const OnlineNotice &notice, Int width )
{
	WideChar words[ 1024 ];
	WideCharFromUtf8( OnlineNoticeWords( notice, TheGlobalData->m_textLanguage ).str(), words, ARRAY_SIZE( words ) );
	return homeLines( words[ 0 ] ? UnicodeString( words ) : TheGameText->fetch( "GUI:OnlineNoticeMaintenanceWords" ),
		homeFont( UIStyle::MENU_TEXT_BODY ), width - homePx( (Real)( 2 * NOTICE_SIDE ) ), NOTICE_LINES );
}

Int homeNoticeTall( Int width )
{
	OnlineNotice notice;
	return OnlineGetNotice( notice ) ? NOTICE_WORDS + NOTICE_FOOT + NOTICE_LINE * (Int)noticeLines( notice, width ).size() : 0;
}

void homeNoticeCard( const IRegion2D &at )
{
	OnlineNotice notice;
	if (!OnlineGetNotice( notice ))
		return;
	const Int width = at.hi.x - at.lo.x;
	const IRegion2D text = homeIn( at, NOTICE_SIDE, NOTICE_HEAD, homeUnits( width ) - NOTICE_SIDE, NOTICE_HEAD );
	const Int head = homeCapitals( TheGameText->fetch( notice.maintenance ? "GUI:OnlineNoticeMaintenance" : "GUI:OnlineNoticeInfo" ), text.lo.x,
		text.lo.y, UIStyle::ACTIVE );
	const UnicodeString when = OnlineUntilText( notice.until );
	UnicodeString until;
	if (!when.isEmpty())
		until.format( TheGameText->fetch( notice.maintenance ? "GUI:OnlineNoticeBack" : "GUI:OnlineNoticeUntil" ), when.str() );
	homeWords( until, homeFont( UIStyle::MENU_TEXT_HINT ), text.hi.x, text.lo.y, UIStyle::MUTED, HOME_RIGHT,
		text.hi.x - text.lo.x - head - homePx( 12.0f ) );
	const std::vector<UnicodeString> &lines = noticeLines( notice, width );
	for (size_t i = 0; i < lines.size(); ++i)
		homeWords( lines[ i ], homeFont( UIStyle::MENU_TEXT_BODY ), text.lo.x,
			homeIn( at, 0, (Real)( NOTICE_WORDS + NOTICE_LINE * (Int)i ), 0, 0 ).lo.y, UIStyle::INK );
}

const Image *homeMapPicture( const AsciiString &map )
{
	static std::map< AsciiString, const Image * > s_pictures;
	static UnsignedInt s_readAt = 0;
	enum { READ_PACE_MS = 15 };
	const std::map< AsciiString, const Image * >::const_iterator known = s_pictures.find( map );
	if (known != s_pictures.end())
		return known->second;
	const UnsignedInt now = Clock_Milliseconds();
	if (now - s_readAt < READ_PACE_MS)
		return NULL;
	s_readAt = now;
	const MapMetaData *data = TheMapCache ? TheMapCache->findMap( map ) : NULL;
	return s_pictures[ map ] = data ? getMapPreviewImage( data->m_fileName ) : NULL;
}

UnicodeString homeMapName( const AsciiString &path )
{
	AsciiString stem = path;
	const char *slash = strrchr( stem.str(), '\\' );
	stem = slash ? AsciiString( slash + 1 ) : stem;
	if (stem.isEmpty() || stem.startsWithNoCase( "rmg_" ))
		return TheGameText->fetch( "GUI:Random" );
	// a co-op match's: the map itself is named "-"
	const UnicodeString mission = missionTitleOfMap( path );
	if (!mission.isEmpty())
		return mission;
	if (const MapMetaData *md = TheMapCache ? TheMapCache->findMap( path ) : NULL)
		return MapPickerWithoutSeatCount( md->m_displayName );
	if (stem.endsWithNoCase( ".map" ))
		for (Int i = 0; i < 4; ++i)
			stem.removeLastChar();
	UnicodeString name;
	name.translate( stem );
	return name;
}

IRegion2D homeWindowBox( GameWindow *window )
{
	IRegion2D r;
	Int w, h;
	window->winGetScreenPosition( &r.lo.x, &r.lo.y );
	window->winGetSize( &w, &h );
	r.hi.x = r.lo.x + w;
	r.hi.y = r.lo.y + h;
	return r;
}

struct HomeButton
{
	Bool primary, menuBoard;
	Int text1080;
	UnicodeString line;
};
static std::map< GameWindow *, HomeButton > s_buttons;

static void drawHomeButton( GameWindow *window, WinInstanceData *instData )
{
	const HomeButton &look = s_buttons[ window ];
	homeStandOn( look.menuBoard );
	drawKeyFace( homeWindowBox( window ), UIStyle::keyStateOf( window, instData ), look.primary, look.text1080, window->winGetText(), look.line );
	homeStandOn( FALSE );
}

void homeButton( GameWindow *button, Bool primary, Int text1080, const UnicodeString &line )
{
	if (button == NULL)
		return;
	HomeButton look;
	look.primary = primary;
	look.menuBoard = s_onMenuBoard;
	look.text1080 = text1080;
	look.line = line;
	s_buttons[ button ] = look;
	button->winSetDrawFunc( drawHomeButton );
}

static std::map< GameWindow *, UnicodeString > s_hints;

static void drawHomeEntry( GameWindow *window, WinInstanceData *instData )
{
	TheWindowManager->getTextEntryDrawFunc()( window, instData );
	if (TheWindowManager->winGetFocus() == window || !GadgetTextEntryGetText( window ).isEmpty())
		return;
	enum { TEXT_AT = 7 };		// pixels, where W3DTextEntry.cpp starts the text at every size
	const IRegion2D box = homeWindowBox( window );
	homeWords( s_hints[ window ], homeFont( UIStyle::MENU_TEXT_BODY ), box.lo.x + TEXT_AT, ( box.lo.y + box.hi.y ) / 2, UIStyle::MUTED,
		HOME_LEFT, box.hi.x - box.lo.x - 2 * TEXT_AT, TRUE );		// what somebody said is cut, its words are not shortened
}

void homeEntry( GameWindow *entry, const IRegion2D &at, const UnicodeString &hint, Int mostCharacters )
{
	LobbyPlaceOnScreen( entry, at );
	LobbyMenuEntry( entry, UIStyle::MENU_TEXT_BODY, UIStyle::INK );
	entry->winSetHiliteTextColors( UIStyle::INK, entry->winGetEnabledTextBorderColor() );		// the field he types in is lit
	entry->winSetFont( homeFont( UIStyle::MENU_TEXT_BODY ) );
	( (EntryData *)entry->winGetUserData() )->maxTextLen = mostCharacters + 1;		// it counts the end of the text too
	s_hints[ entry ] = hint;
	entry->winSetDrawFunc( drawHomeEntry );
}

GameWindow *homeMakeEntry( GameWindow *parent, const char *name, GameWindow *owner )
{
	WinInstanceData inst;
	inst.init();
	BitSet( inst.m_style, GWS_ENTRY_FIELD | GWS_MOUSE_TRACK );
	inst.m_decoratedNameString = name;
	inst.m_id = (Int)TheNameKeyGenerator->nameToKey( inst.m_decoratedNameString );
	EntryData data;
	memset( &data, 0, sizeof( data ) );
	GameWindow *entry = TheWindowManager->gogoGadgetTextEntry( parent, WIN_STATUS_ENABLED, 0, 0, 1, 1, &inst, &data,
		homeFont( UIStyle::MENU_TEXT_BODY ), FALSE );
	entry->winSetOwner( owner );
	return entry;
}

void homeSearchField( const IRegion2D &field, const GameWindow *entry )
{
	enum { LENS = 20, RADIUS = 5, HANDLE = 4, DARK = 200 };
	homeFill( field, GameMakeColor( 0, 0, 0, DARK ) );
	homeEdge( field, TheWindowManager->winGetFocus() == entry ? UIStyle::EDGE_LIT : UIStyle::EDGE );
	const Int x = field.lo.x + homePx( (Real)LENS ) - 1, y = ( field.lo.y + field.hi.y ) / 2 - 1;
	const Int radius = homePx( (Real)RADIUS ), reach = homePx( (Real)HANDLE );
	const Int rim = REAL_TO_INT( radius * 0.7f );
	homeRing( x, y, radius, UIStyle::MUTED );
	TheDisplay->drawLine( x + rim, y + rim, x + rim + reach, y + rim + reach, max( 1.0f, homePx( 16.0f ) / 10.0f ), UIStyle::MUTED );
}

IRegion2D homeSearchWords( const IRegion2D &field )
{
	enum { PAST_LENS = 32 };
	IRegion2D words = field;
	words.lo.x += homePx( (Real)PAST_LENS );
	return words;
}

void homeSearchEntry( GameWindow *entry, const IRegion2D &field, const UnicodeString &hint, Int mostCharacters )
{
	homeEntry( entry, homeSearchWords( field ), hint, mostCharacters );
	// the field's ground and edge go round the lens as well
	GadgetTextEntrySetEnabledColor( entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetEnabledBorderColor( entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetHiliteColor( entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetHiliteBorderColor( entry, WIN_COLOR_UNDEFINED );
}

Bool homeSearchFinds( const UnicodeString &name, const UnicodeString &typed )
{
	const std::u16string whole( (const char16_t *)UIStyle::capitals( name ).str() );
	return whole.find( (const char16_t *)UIStyle::capitals( typed ).str() ) != std::u16string::npos;
}

//-------------------------------------------------------------------------------------------------
// Panes.
//-------------------------------------------------------------------------------------------------

void homePane( GameWindow *pane, GameWinDrawFunc draw, HomePress wheel )
{
	if (pane == NULL)
		return;
	pane->winClearStatus( WIN_STATUS_NO_INPUT );
	pane->winSetDrawFunc( draw );
	pane->winSetInputFunc( homePaneInput );
	if (wheel)
		s_wheels[ pane ] = wheel;
}

GameWindow *homeMakePane( GameWindow *parent, const char *name, GameWinSystemFunc system, GameWinDrawFunc draw, HomePress wheel )
{
	WinInstanceData inst;
	inst.init();
	inst.m_decoratedNameString = name;
	inst.m_id = (Int)TheNameKeyGenerator->nameToKey( inst.m_decoratedNameString );
	GameWindow *pane = TheWindowManager->winCreate( parent, WIN_STATUS_ENABLED, 0, 0, 1, 1, system, &inst );
	homePane( pane, draw, wheel );
	return pane;
}

void homePanelGround( GameWindow *pane, const IRegion2D &box )
{
	enum { DARKER = 90, OVER_PANES = 225 };
	homeBox( box );
	homeFill( box, GameMakeColor( 0, 0, 0, TouchUI_enabled() ? OVER_PANES : DARKER ) );
	homeCell( pane, box, NULL );
}

IRegion2D homePaneBegin( GameWindow *pane )
{
	size_t kept = 0;
	for (size_t i = 0; i < s_cells.size(); ++i)
		if (s_cells[ i ].pane != pane)
			s_cells[ kept++ ] = s_cells[ i ];
	s_cells.resize( kept );
	kept = 0;
	for (size_t i = 0; i < s_tracks.size(); ++i)
		if (s_tracks[ i ].pane != pane)
			s_tracks[ kept++ ] = s_tracks[ i ];
	s_tracks.resize( kept );
	s_drawnPane = pane;
	return homeWindowBox( pane );
}

IRegion2D homeIn( const IRegion2D &pane, Real left, Real top, Real right, Real bottom )
{
	const Real scale = paneScale();
	IRegion2D r;
	r.lo.x = pane.lo.x + rounded( left * scale );
	r.lo.y = pane.lo.y + rounded( top * scale );
	r.hi.x = pane.lo.x + rounded( right * scale );
	r.hi.y = pane.lo.y + rounded( bottom * scale );
	return r;
}

static HomeFriendGroup friendGroup( const OnlineFriend &row )
{
	if (row.status != ONLINE_FRIEND_ACCEPTED)
		return HOME_REQUESTS;
	switch (row.presence)
	{
		case ONLINE_PRESENCE_MATCH:		return HOME_IN_MATCH;
		case ONLINE_PRESENCE_ROOM:		return HOME_IN_ROOM;
		case ONLINE_PRESENCE_OFFLINE:	return HOME_OFFLINE;
		default:											return HOME_ONLINE;
	}
}

void homeFriendLines( const std::vector<OnlineFriend> &rows, const std::vector<OnlineClanInvitation> &clans, Bool offlineOpen,
	std::vector<HomeFriendLine> &lines )
{
	lines.clear();
	for (Int g = 0; g < HOME_FRIEND_GROUPS; ++g)
	{
		HomeFriendLine line = HomeFriendLine();
		line.group = (HomeFriendGroup)g;
		const size_t head = lines.size();
		lines.push_back( line );
		for (size_t i = 0; i < rows.size(); ++i)
		{
			if (rows[ i ].status == ONLINE_FRIEND_BLOCKED || friendGroup( rows[ i ] ) != line.group)
				continue;
			++lines[ head ].count;
			line.row = rows[ i ];
			if (line.group != HOME_OFFLINE || offlineOpen)
				lines.push_back( line );
		}
		for (size_t i = 0; i < clans.size() && g == HOME_REQUESTS; ++i)
		{
			HomeFriendLine clan = HomeFriendLine();
			clan.group = HOME_REQUESTS;
			clan.asked = clans[ i ];
			++lines[ head ].count;
			lines.push_back( clan );
		}
		if (lines[ head ].count == 0)
			lines.pop_back();
	}
}

/// the tabs, on the title row between the title and the server's words, which end 20 before the MAIN MENU key (a
/// phone has that key at its foot)
enum { TABS_LEFT = 440, TAB_WIDEST = 184, TOUCH_TAB_WIDEST = 236, TAB_GAP = 8, TABS_TOP = 50, TABS_BOTTOM = 88, MAIN_MENU_LEFT = 1690 };
static Int s_tabsRight = 0;
static Int s_keysLeft = 0;								///< where OnlineHead.cpp's keys begin, 0 without them
static Bool s_tabsOnMenuBoard = FALSE;		///< the board they were stood on, for their own draws

static IRegion2D titleRow( void )
{
	IRegion2D row = homeRect( TABS_LEFT, TABS_TOP, TouchUI_enabled() ? UIStyle::ONLINE_RIGHT : (Int)MAIN_MENU_LEFT, TABS_BOTTOM );
	if (s_keysLeft)
		row.hi.x = s_keysLeft;
	return row;
}

void homeHeadRoom( Int tabsRight, Int keysLeft )
{
	s_tabsRight = tabsRight;
	s_keysLeft = keysLeft;
}

Int homeHeadPx( Real at1080 )
{
	return boardPx( at1080 );
}

GameFont *homeHeadFont( Int px1080, Bool bold )
{
	return arial( boardPx( (Real)px1080 ), bold );
}

void homeIcon( const char *icon, Int centre, Int middle, Int size1080, Color color )
{
	AsciiString name;
	name.format( "ReforgedOptionsIcon%s", icon );
	const Int size = homePx( (Real)size1080 ), left = centre - size / 2, top = middle - size / 2;
	if (const Image *image = TheMappedImageCollection->findImageByName( name ))
		TheDisplay->drawImage( image, left, top, left + size, top + size, color );
}

static void drawHomeTab( GameWindow *window, WinInstanceData *instData )
{
	const Bool open = window == UIStyle::onlineTabWindow( UIStyle::onlineTabOpen() );
	const Bool hovered = !open && UIStyle::keyStateOf( window, instData ) == UIStyle::KEY_HOVER;
	const IRegion2D box = homeWindowBox( window );
	UIStyle::menuTab( box, NULL, open, hovered );
	homeStandOn( s_tabsOnMenuBoard );
	homeWords( window->winGetText(), arial( boardPx( (Real)HOME_TAB_TEXT ), TRUE ), ( box.lo.x + box.hi.x ) / 2, ( box.lo.y + box.hi.y ) / 2,
		open ? UIStyle::ACTIVE : BitTest( window->winGetStatus(), WIN_STATUS_ENABLED ) ? UIStyle::INK : UIStyle::MUTED, HOME_CENTRE,
		box.hi.x - box.lo.x - 2 * boardPx( 8.0f ) );
	homeStandOn( FALSE );
}

static GameFont *titleFont( void )
{
	return arial( boardPx( (Real)UIStyle::MENU_TEXT_TITLE ), TRUE );
}

static Bool s_isOffline = FALSE;

void homeHeadOffline( Bool isOffline )
{
	s_isOffline = isOffline;
}

static UnicodeString homeTitle( void )
{
	return s_isOffline ? UnicodeString( u"ZERO HOUR" ) : UIStyle::capitals( TheGameText->fetch( "GUI:OnlineLabel" ) );
}

static const Real TITLE_TRACKING = 4.8f;		///< 12 percent of its 40

Int homeTitleRight( void )
{
	return homeRect( UIStyle::ONLINE_LEFT, 0, UIStyle::ONLINE_LEFT, 0 ).lo.x + UIStyle::trackedWidth( homeTitle(), titleFont(), TITLE_TRACKING );
}

static void standTabs( const IRegion2D &panel )
{
	std::vector<GameWindow *> tabs;
	for (Int each = 0; each < UIStyle::ONLINE_TAB_COUNT; ++each)
	{
		GameWindow *tab = UIStyle::onlineTabWindow( (UIStyle::OnlineTab)each );
		if (tab && !tab->winIsHidden())
			tabs.push_back( tab );
	}
	if (tabs.empty())
		return;
	s_tabsOnMenuBoard = s_onMenuBoard;
	// 4:3 has no room for full tabs: they start nearer the title and end nearer the menu key, the server's
	// words leaving first the city and then the count
	static const Int SERVER_ROOM = 250, SERVER_LEAST = 100;
	const Int count = (Int)tabs.size(), gap = boardPx( (Real)TAB_GAP );
	const Int widest = boardPx( (Real)( TouchUI_enabled() ? TOUCH_TAB_WIDEST : TAB_WIDEST ) );
	const IRegion2D row = titleRow();
	Int left = row.lo.x, right = row.hi.x - boardPx( (Real)SERVER_ROOM );
	if (left + count * ( widest + gap ) > right)
	{
		left = min( homeTitleRight() + boardPx( 32.0f ), row.lo.x );
		right = row.hi.x - boardPx( (Real)SERVER_LEAST );
	}
	const Int width = min( widest, ( right - left + gap ) / count - gap );
	for (Int i = 0; i < count; ++i)
	{
		tabs[ i ]->winSetPosition( left + i * ( width + gap ) - panel.lo.x, row.lo.y - panel.lo.y );
		tabs[ i ]->winSetSize( width, row.hi.y - row.lo.y );
		tabs[ i ]->winSetDrawFunc( drawHomeTab );
	}
	s_tabsRight = left + count * ( width + gap ) - gap;
}

void homePlace( GameWindow *panel )
{
	if (panel == NULL)
		return;
	const UIStyle::BoardFit fit = UIStyle::boardFit( TheDisplay->getWidth(), TheDisplay->getHeight() );
	const IRegion2D was = homeWindowBox( panel );
	const IRegion2D now = homeRect( UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_PANEL_TOP, UIStyle::MENU_PANEL_RIGHT, UIStyle::MENU_PANEL_BOTTOM );
	// once a layout: the hub's init runs again on the same windows each time the page over it goes
	if (panel->winGetUserData() == NULL)
	{
		panel->winSetUserData( panel );
		for (GameWindow *child = panel->winGetChild(); child; child = child->winGetNext())
		{
			const IRegion2D box = homeWindowBox( child );
			const IRegion2D at = homeRect( REAL_TO_INT( ( box.lo.x - fit.x ) / fit.scale + 0.5f ), REAL_TO_INT( ( box.lo.y - fit.y ) / fit.scale + 0.5f ),
				REAL_TO_INT( ( box.hi.x - fit.x ) / fit.scale + 0.5f ), REAL_TO_INT( ( box.hi.y - fit.y ) / fit.scale + 0.5f ) );
			// a combo's button keeps the size it was made at: only its place follows the combo (GGM_RESIZED)
			if (BitTest( child->winGetStyle(), GWS_COMBO_BOX ))
				if (GameWindow *button = GadgetComboBoxGetDropDownButton( child ))
				{
					Int w, h;
					button->winGetSize( &w, &h );
					button->winSetSize( w * ( at.hi.x - at.lo.x ) / max( 1, box.hi.x - box.lo.x ), at.hi.y - at.lo.y );
				}
			child->winSetPosition( at.lo.x - now.lo.x, at.lo.y - now.lo.y );
			child->winSetSize( at.hi.x - at.lo.x, at.hi.y - at.lo.y );
		}
		Int parentX = 0, parentY = 0;
		if (panel->winGetParent())
			panel->winGetParent()->winGetScreenPosition( &parentX, &parentY );
		panel->winSetPosition( now.lo.x - parentX, now.lo.y - parentY );
		panel->winSetSize( now.hi.x - now.lo.x, now.hi.y - now.lo.y );
	}
	standTabs( homeWindowBox( panel ) );
}

//-------------------------------------------------------------------------------------------------
// The head.
//-------------------------------------------------------------------------------------------------

void homeFade( const IRegion2D &r, Int first, Int last, Bool sideways, Color color )
{
	enum { BANDS = 32 };
	const Int size = sideways ? r.hi.x - r.lo.x : r.hi.y - r.lo.y;
	for (Int i = 0; i < BANDS; ++i)
	{
		const Int from = size * i / BANDS, to = size * ( i + 1 ) / BANDS;
		const Color band = UIStyle::withAlpha( color, first + ( last - first ) * i / ( BANDS - 1 ) );
		if (sideways)
			TheDisplay->drawFillRect( r.lo.x + from, r.lo.y, to - from, r.hi.y - r.lo.y, band );
		else
			TheDisplay->drawFillRect( r.lo.x, r.lo.y + from, r.hi.x - r.lo.x, to - from, band );
	}
}

//-------------------------------------------------------------------------------------------------
// The side bar.
//-------------------------------------------------------------------------------------------------
static const Color BAR_GROUND = GameMakeColor( 8, 12, 18, 255 );

IRegion2D homePlayBox( void )
{
	return TouchUI_enabled() ? homeRect( TOUCH_PLAY_LEFT, TOUCH_PLAY_TOP, PLAY_RIGHT, PLAY_BOTTOM )
		: homeRect( PLAY_LEFT, PLAY_TOP, PLAY_RIGHT, PLAY_BOTTOM );
}

IRegion2D homeBarPane( void )
{
	IRegion2D bar;
	bar.lo.x = 0;
	bar.lo.y = TouchUI_enabled() ? 0 : homeRect( 0, HOME_BAR_TOP, 0, 0 ).lo.y;
	bar.hi.x = TheDisplay->getWidth();
	bar.hi.y = TheDisplay->getHeight();
	return bar;
}

IRegion2D homeBarGround( GameWindow *pane, Int hostMode, UnsignedInt since, HomePress close, Int &slide )
{
	enum { SLIDE_MS = 180, DARK = 150, EDGE_FADE = 60, PAINTING_BOTTOM = 402, PAINTING_FADE = 202 };
	const Bool touch = TouchUI_enabled();
	const IRegion2D page = homePaneBegin( pane );
	TheDisplay->drawBackdropBlur( page.lo.x, page.lo.y, page.hi.x, page.hi.y );
	homeFill( page, GameMakeColor( 0, 0, 0, DARK ) );
	homeCell( pane, page, close );

	IRegion2D bar = page;
	if (!touch)
		bar.lo.x = homeRect( HOME_BAR_LEFT, 0, HOME_BAR_LEFT, 0 ).lo.x;
	const Real gone = min( 1.0f, ( Clock_Milliseconds() - since ) / (Real)SLIDE_MS );
	slide = REAL_TO_INT( ( bar.hi.x - bar.lo.x ) * ( 1.0f - gone ) * ( 1.0f - gone ) );
	bar.lo.x += slide;
	bar.hi.x += slide;
	homeFill( bar, BAR_GROUND );
	homeCell( pane, bar, NULL );

	// the painting: over the column's head, or down the side the phone has free
	IRegion2D painting = bar;
	if (touch)
		painting.hi.x = homeRect( TOUCH_ASIDE_LEFT, 0, TOUCH_ASIDE_LEFT, 0 ).lo.x;
	else
		painting.hi.y = homeRect( 0, PAINTING_BOTTOM, 0, PAINTING_BOTTOM ).lo.y;
	DrawGameModePicture( hostMode, painting );
	IRegion2D fade = painting;
	if (touch)
		fade.lo.x = ( painting.lo.x + painting.hi.x ) / 2;
	else
		fade.lo.y = homeRect( 0, PAINTING_FADE, 0, PAINTING_FADE ).lo.y;
	homeFade( fade, 0, 255, touch, BAR_GROUND );
	if (!touch)
	{
		IRegion2D shade = bar;
		shade.lo.x = bar.lo.x - homePx( (Real)EDGE_FADE );
		shade.hi.x = bar.lo.x;
		homeFade( shade, 0, DARK, TRUE );
		UIStyle::litLine( bar.lo.x, bar.lo.y, homePx( 2.0f ), bar.hi.y - bar.lo.y, UIStyle::EDGE );
	}
	return bar;
}

void homeStandingBar( GameWindow *pane, const IRegion2D &head, Int fadeTop, Int fadeFoot, const Image *art, Int hostMode )
{
	enum { HEAD_DARK = 220, HEAD_FADE = 48 };
	static const Color GROUND = GameMakeColor( 5, 7, 16, 255 );
	IRegion2D ground = head, fade = head, shade = head;
	ground.hi.y = TheDisplay->getHeight();
	homeFill( ground, GROUND );
	homeCell( pane, ground, NULL );
	if (art)
		UIStyle::coverImage( art, head.lo.x, head.lo.y, head.hi.x - head.lo.x, head.hi.y - head.lo.y );
	else
		DrawGameModePicture( hostMode, head );
	fade.lo.y = fadeTop;
	fade.hi.y = fadeFoot;
	homeFade( fade, 0, 255, FALSE, GROUND );
	fade.lo.y = fadeFoot;
	fade.hi.y = head.hi.y;
	homeFill( fade, GROUND );
	shade.hi.y = shade.lo.y + homePx( (Real)HEAD_FADE );
	homeFade( shade, HEAD_DARK, 0, FALSE );
	UIStyle::litLine( head.lo.x, head.lo.y, homePx( 2.0f ), ground.hi.y - head.lo.y, UIStyle::EDGE );
}

void homeStandingBar( GameWindow *pane, const Image *art, Int hostMode )
{
	enum { PICTURE = 290, FADE_FROM = 60, FADE_TO = 200 };
	IRegion2D head = homeRect( HOME_BAR_LEFT, HOME_BAR_TOP, PLAY_RIGHT, HOME_BAR_TOP + PICTURE );
	head.hi.x = homeWindowBox( pane ).hi.x;
	homeStandingBar( pane, head, homeIn( head, 0, FADE_FROM, 0, 0 ).lo.y, homeIn( head, 0, FADE_TO, 0, 0 ).lo.y, art, hostMode );
}

void homeBarFold( GameWindow *pane, const IRegion2D &bar, HomePress close )
{
	if (TouchUI_enabled())
	{
		const IRegion2D key = homeRect( UIStyle::ONLINE_LEFT, TOUCH_BAR_TOP, UIStyle::ONLINE_LEFT + TOUCH_KEY, TOUCH_BAR_TOP + TOUCH_KEY );
		homeKey( pane, key, UnicodeString::TheEmptyString, close );
		homeMark( key, HOME_MARK_NO, UIStyle::INK );
		return;
	}
	IRegion2D key = bar;
	key.lo.x = bar.hi.x - homePx( 44.0f );
	key.lo.y = homeRect( 0, 560, 0, 0 ).lo.y;
	key.hi.y = homeRect( 0, 0, 0, 620 ).hi.y;
	homeMark( key, HOME_MARK_CLOSED, homeHovered( pane, key ) ? UIStyle::INK : UIStyle::MUTED );
	homeCell( pane, key, close );
}

/// players online, the city, the round trip, ending before the MAIN MENU key; the city and then the count give
/// way to the tabs
static void drawServerWords( void )
{
	const IRegion2D row = titleRow();
	const Int middle = ( row.lo.y + row.hi.y ) / 2, limit = s_tabsRight + boardPx( 20.0f );
	GameFont *font = arial( boardPx( (Real)UIStyle::MENU_TEXT_HINT ), FALSE );
	Int x = TouchUI_enabled() && s_keysLeft == 0 ? row.hi.x : row.hi.x - boardPx( 20.0f );

	AsciiString name, city;
	Int ms = -1;
	if (!OnlineGetServerInfo( name, city, ms ))
		name = city = AsciiString::TheEmptyString;
	if (ms >= 0)
	{
		UnicodeString ping;
		ping.format( u"%d ms", ms );
		x -= homeWords( ping, font, x, middle, UIStyle::INK, HOME_RIGHT ) + boardPx( 10.0f );
		if (const Image *light = UIStyle::pingImage( ms ))
		{
			const Int size = boardPx( 22.0f );
			TheDisplay->drawImage( light, x - size, middle - size / 2, x, middle - size / 2 + size );
			x -= size + boardPx( 12.0f );
		}
	}
	WideChar place[ 128 ];
	WideCharFromUtf8( city.isNotEmpty() ? city.str() : name.str(), place, ARRAY_SIZE( place ) );
	UnicodeString words( place );
	if (!words.isEmpty() && x - homeWidth( words, font ) > limit)
		x -= homeWords( words, font, x, middle, UIStyle::INK, HOME_RIGHT ) + boardPx( 22.0f );
	Int players, games, queue;
	if (OnlineGetCounts( players, games, queue ) && players > 0)
	{
		words.format( TheGameText->fetch( "GUI:FriendsOnline" ), players );
		if (x - homeWidth( words, font ) > limit)
			homeWords( words, font, x, middle, UIStyle::MUTED, HOME_RIGHT );
	}
}

void homeHead( Bool stage )
{
	const IRegion2D panel = homeRect( UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_PANEL_TOP, UIStyle::MENU_PANEL_RIGHT, UIStyle::MENU_PANEL_BOTTOM );
	if (stage)
	{
		// the scene stays open in the middle: dark only where words stand, and enough of it for the muted ones over
		// snow at noon (WORDS_GROUND leaves them 5 to 1 on white)
		enum { HEAD_GROUND = 215, COLUMN_GROUND = 170, WORDS_GROUND = 200, WORDS_FADE = 100 };
		const Int wordsTop = homeNarrow() ? WORDS_TOP - NARROW_LIFT : WORDS_TOP;
		homeFade( homeRect( UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_PANEL_TOP, UIStyle::MENU_PANEL_RIGHT, 260 ), HEAD_GROUND, 0, FALSE );
		homeFade( homeRect( UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_HEADER_RULE + 2, 560, UIStyle::MENU_PANEL_BOTTOM ), COLUMN_GROUND, 0, TRUE );
		homeFade( homeRect( 1380, UIStyle::MENU_HEADER_RULE + 2, UIStyle::MENU_PANEL_RIGHT, UIStyle::MENU_PANEL_BOTTOM ), 0, COLUMN_GROUND, TRUE );
		if (!s_isOffline)		// the offline home says nothing over the battle
		{
			homeFade( homeRect( UIStyle::MENU_PANEL_LEFT, wordsTop - WORDS_FADE, UIStyle::MENU_PANEL_RIGHT, wordsTop ), 0, WORDS_GROUND, FALSE );
			homeFill( homeRect( UIStyle::MENU_PANEL_LEFT, wordsTop, UIStyle::MENU_PANEL_RIGHT, UIStyle::MENU_PANEL_BOTTOM ),
				GameMakeColor( 0, 0, 0, WORDS_GROUND ) );
		}
	}
	else
	{
		// the other pages' glass and the veil their masters lay under it (Tools/online_layout.py, "stage")
		static const Int GLASS_AND_VEIL = 210;
		UIStyle::glass( panel, GLASS_AND_VEIL );
	}
	homeHeadFrame();
}

void homeHeadFrame( void )
{
	const IRegion2D panel = homeRect( UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_PANEL_TOP, UIStyle::MENU_PANEL_RIGHT, UIStyle::MENU_PANEL_BOTTOM );
	if (TouchUI_enabled())
		UIStyle::frameTouch( panel, 120 );
	else
		UIStyle::frameA( panel );
	const IRegion2D rule = homeRect( UIStyle::MENU_PANEL_LEFT + 2, UIStyle::MENU_HEADER_RULE, UIStyle::MENU_PANEL_RIGHT - 2, UIStyle::MENU_HEADER_RULE + 2 );
	UIStyle::litLine( rule.lo.x, rule.lo.y, rule.hi.x - rule.lo.x, max( 1, rule.hi.y - rule.lo.y ), UIStyle::FRAME );
	homeHeadWords();
}

void homeHeadWords( void )
{
	const IRegion2D title = homeRect( UIStyle::ONLINE_LEFT, UIStyle::MENU_TITLE_TOP, UIStyle::ONLINE_LEFT, UIStyle::MENU_TITLE_BOTTOM );
	GameFont *face = titleFont();
	UIStyle::drawTracked( homeTitle(), face, title.lo.x, ( title.lo.y + title.hi.y - face->height ) / 2, UIStyle::INK, TITLE_TRACKING );
	if (!s_isOffline)
		drawServerWords();
}

void homeTick( void )
{
	++s_pass;
	for (std::map< HomeWordKey, HomeWord >::iterator it = s_words.begin(); it != s_words.end(); )
	{
		if (s_pass - it->second.drawn > WORDS_KEPT_PASSES)
		{
			TheDisplayStringManager->freeDisplayString( it->second.string );
			s_words.erase( it++ );
		}
		else
			++it;
	}
	if (s_fits.size() > FITS_KEPT)
		s_fits.clear();
	if (s_tagsSeen.size() > FITS_KEPT)
		s_tagsSeen.clear();
	if (s_paragraphs.size() > PARAGRAPHS_KEPT)
		s_paragraphs.clear();
}

void homeShutdown( void )
{
	for (std::map< HomeWordKey, HomeWord >::iterator it = s_words.begin(); it != s_words.end(); ++it)
		TheDisplayStringManager->freeDisplayString( it->second.string );
	s_words.clear();
	s_fits.clear();
	s_paragraphs.clear();
	s_cells.clear();
	s_tracks.clear();
	s_wheels.clear();
	s_buttons.clear();
	s_hints.clear();
	s_portraitsAsked.clear();
	s_down.pane = NULL;
	s_slidTrack = NULL;
}
