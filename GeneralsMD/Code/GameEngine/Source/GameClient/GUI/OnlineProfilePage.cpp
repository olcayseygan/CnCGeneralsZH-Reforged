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

// FILE: OnlineProfilePage.cpp ////////////////////////////////////////////////////////////////////
//
// A player's page (OnlineProfilePage.h): who he is, his last games, his armies, his pass, what his last twenty games say
// of him, his trophies, the statistics and the teammates.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <map>
#include <vector>

#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Image.h"
#include "GameClient/MapPicker.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineClanPage.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlinePass.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/OnlineRoom.h"
#include "GameClient/TouchUI.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/GameSpyOverlay.h"

using namespace OnlineWords;

static const Int BADGE_KINDS = 3;

//-------------------------------------------------------------------------------------------------
// The pieces.
//-------------------------------------------------------------------------------------------------

UnicodeString OnlineWords::say( const char *label )
{
	static std::map< const char *, AsciiString > s_labels;		// every pass asks, and hasText reads the whole table
	if (!TouchUI_enabled())
		return TheGameText->fetch( label );
	AsciiString &known = s_labels[ label ];
	if (known.isEmpty())
	{
		known = label;
		known.concat( "_Phone" );
		if (!UIStyle::hasText( known.str() ))
			known = label;
	}
	return TheGameText->fetch( known );
}

UnicodeString OnlineWords::sayNumber( const char *label, Int number )
{
	UnicodeString words;
	words.format( say( label ), number );
	return words;
}

UnicodeString OnlineWords::sayCount( const char *label, Int count )
{
	AsciiString one( label );
	one.concat( "One" );
	return count == 1 ? TheGameText->fetch( one ) : sayNumber( label, count );
}

UnicodeString OnlineWords::sayPair( const char *label, Int first, Int second )
{
	UnicodeString words;
	words.format( say( label ), first, second );
	return words;
}

UnicodeString OnlineWords::number( Int value )
{
	UnicodeString words;
	words.format( u"%d", value );
	return words;
}

UnicodeString OnlineWords::gain( Int value )
{
	UnicodeString words;
	words.format( u"+%d", value );
	return words;
}

static UnicodeString outOf( Int have, Int goal )
{
	UnicodeString words;
	words.format( u"%d / %d", have, goal );
	return words;
}

Bool OnlineBoard::shows( Real left, Real top, Real right, Real bottom ) const
{
	const IRegion2D box = at( left, top, right, bottom );
	return box.lo.x >= sight.lo.x && box.lo.y >= sight.lo.y && box.hi.x <= sight.hi.x && box.hi.y <= sight.hi.y;
}

Bool OnlineBoard::block( Real left, Real top, Real right, Real bottom ) const
{
	if (!shows( left, top, right, bottom ))
		return FALSE;
	homeBox( at( left, top, right, bottom ) );
	return TRUE;
}

Real OnlineBoard::words( Real x, Real middle, const UnicodeString &text, Int size, Color color, Bool bold, HomeAlign align, Real room ) const
{
	const ICoord2D from = at( x, middle, x, middle ).lo;
	return homeUnits( homeWords( text, homeFont( size, bold ), from.x, from.y, color, align, room > 0.0f ? homePx( room ) : 0 ) );
}

Real OnlineBoard::name( Real x, Real middle, const AsciiString &nick, Int size, Bool bold, HomeAlign align, Real room, Int smallest,
	UnicodeString *lostTag ) const
{
	const ICoord2D from = at( x, middle, x, middle ).lo;
	const HomeName drawn = homeName( nick, size, bold, from.x, from.y, UIStyle::INK, align, homePx( room ), smallest );
	if (lostTag)
		*lostTag = drawn.lostTag;
	return homeUnits( drawn.width );
}

Real OnlineBoard::title( Real x, Real middle, const UnicodeString &text, Real room, Int largest, Color color ) const
{
	static const Int SIZES[] = { TEXT_TITLE, 32, TEXT_NAME, TEXT_FIGURE, 18 };
	const Int most = homePx( room );
	size_t size = 0;
	while (size + 1 < ARRAY_SIZE( SIZES ) && ( SIZES[ size ] > largest || homeWidth( text, homeFont( SIZES[ size ], TRUE ) ) > most ))
		++size;
	const ICoord2D from = at( x, middle, x, middle ).lo;
	return homeUnits( homeWords( text, homeFont( SIZES[ size ], TRUE ), from.x, from.y, color, HOME_LEFT, most, TRUE ) );
}

Real OnlineBoard::capitals( Real x, Real middle, const UnicodeString &text, Color color, HomeAlign align, Real room ) const
{
	const ICoord2D from = at( x, middle, x, middle ).lo;
	return homeUnits( homeCapitals( text, from.x, from.y, color, align, room > 0.0f ? homePx( room ) : 0 ) );
}

Real OnlineBoard::head( Real x, Real middle, const char *label, Real room ) const
{
	return capitals( x, middle, say( label ), UIStyle::ACTIVE, HOME_LEFT, room );
}

void OnlineBoard::across( Real left, Real top, Real right, Color color ) const
{
	IRegion2D line = at( left, top, right, top );
	line.hi.y += homePx( 1.0f );
	homeFill( line, color );
}

void OnlineBoard::down( Real x, Real top, Real bottom ) const
{
	IRegion2D line = at( x, top, x, bottom );
	line.hi.x += homePx( 1.0f );
	homeFill( line, UIStyle::FRAME );
}

void OnlineBoard::picture( const Image *image, Real left, Real top, Real right, Real bottom, Real light, Color edge, Bool isThick ) const
{
	const IRegion2D box = at( left, top, right, bottom );
	if (image)
		UIStyle::coverImage( image, box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y );
	else
		homeWell( box );
	if (light < 1.0f)
		homeFill( box, UIStyle::withAlpha( BLACK, REAL_TO_INT( 255.0f * ( 1.0f - light ) ) ) );
	homeEdge( box, edge );
	if (isThick)
		homeEdge( at( left + 1, top + 1, right - 1, bottom - 1 ), edge );
}

void OnlineBoard::bar( Real left, Real right, Real top, Int part, Int whole, Real tall ) const
{
	IRegion2D track = at( left, top, right, top + tall );
	homeFill( track, UIStyle::FRAME );
	if (whole <= 0)
		return;
	track.hi.x = track.lo.x + ( track.hi.x - track.lo.x ) * min( max( part, 0 ), whole ) / whole;
	homeFill( track, UIStyle::EDGE_LIT );
}

void OnlineBoard::chevron( Real right, Real middle ) const
{
	homeMark( at( right - 8, middle - 8, right + 8, middle + 8 ), HOME_MARK_CLOSED, UIStyle::MUTED );
}

void OnlineBoard::tick( Real right, Real top ) const
{
	enum { SIDE = 20 };
	const IRegion2D box = at( right - SIDE, top, right, top + SIDE );
	homeFill( box, UIStyle::withAlpha( BLACK, 220 ) );
	homeEdge( box, UIStyle::withAlpha( UIStyle::ACTIVE, 160 ) );
	homeMark( box, HOME_MARK_YES, UIStyle::ACTIVE );
}

void OnlineBoard::medal( const AsciiString &name, Real centre, Real top, Real size, Bool isHeld ) const
{
	static const Color NOT_HELD = GameMakeColor( 84, 84, 84, 255 );
	AsciiString image;
	image.format( "ReforgedMedal%s", name.str() );
	const IRegion2D box = at( centre - size / 2, top, centre + size / 2, top + size );
	if (const Image *disc = TheMappedImageCollection->findImageByName( image ))
		TheDisplay->drawImage( disc, box.lo.x, box.lo.y, box.hi.x, box.hi.y, isHeld ? 0xFFFFFFFF : NOT_HELD );
}

/// an army's picture names itself under the pointer
static void drawArmy( const OnlineBoard &board, const AsciiString &army, Real left, Real top, Real right, Real bottom, Real light = 1.0f,
	Color edge = UIStyle::FRAME, Bool isThick = FALSE )
{
	board.picture( homeArmyPicture( army ), left, top, right, bottom, light, edge, isThick );
	if (homeHovered( board.pane, board.at( left, top, right, bottom ) ))
		TheMouse->setCursorTooltip( homeArmyName( army ) );
}

/// dark at the foot of a picture, for the words on it
static void darkFoot( const OnlineBoard &board, Real left, Real top, Real right, Real bottom )
{
	homeFade( board.at( left, top, right, bottom ), 0, 235, FALSE );
}

static void drawLevel( const OnlineBoard &board, Real right, Real foot, Int level, Real wide, Real tall )
{
	if (level > 0)
		onlineLevelPlate( board.at( right - wide, foot - tall, right, foot ), level, tall > 28.0f ? TEXT_FIGURE : TEXT_KEY );
}

/// a rating's move, up in green and down in red
static void drawMove( const OnlineBoard &board, Real centre, Real middle, Bool isUp )
{
	static const Real REACH = 5.5f;
	const Real tip = isUp ? -REACH : REACH;
	std::vector<ICoord2D> corners;
	corners.push_back( board.at( centre, middle + tip, 0, 0 ).lo );
	corners.push_back( board.at( centre + REACH, middle - tip, 0, 0 ).lo );
	corners.push_back( board.at( centre - REACH, middle - tip, 0, 0 ).lo );
	homeArea( corners, isUp ? UIStyle::ACTIVE : HOME_RED );
}

/// the ratings from the oldest to today's as a line between two edges, a disc on the last
static void drawCurve( const OnlineBoard &board, const std::vector<Real> &ratings, Real left, Real right, Real top, Real bottom )
{
	const Real low = *std::min_element( ratings.begin(), ratings.end() ), high = *std::max_element( ratings.begin(), ratings.end() );
	std::vector<ICoord2D> points;
	for (size_t i = 0; i < ratings.size(); ++i)
	{
		const Real rise = high > low ? ( ratings[ i ] - low ) / ( high - low ) : 0.5f;
		points.push_back( board.at( left + i * ( right - left ) / ( ratings.size() - 1 ), bottom - rise * ( bottom - top ), 0, 0 ).lo );
	}
	homeStroke( points, 2.0f, UIStyle::EDGE_LIT );
	homeDisc( points.back().x, points.back().y, homePx( 5.0f ), UIStyle::EDGE_LIT );
}

static UnicodeString signedElo( Real change )
{
	return UIStyle::eloText( change, TRUE );
}

static Color changeInk( Real change )
{
	return change < 0.0f ? HOME_RED : UIStyle::EDGE_LIT;
}

static UnicodeString modeName( const AsciiString &mode )
{
	if (mode == "qm")
		return say( "GUI:OnlineHubQuickMatchLead" );
	const UnicodeString kind = LobbyKindName( mode );
	return kind.isEmpty() ? say( "GUI:OnlineRejoinCustom" ) : kind;
}

static Bool isAgainstComputer( const AsciiString &mode )
{
	return mode == "ai" || mode == "teamai";
}

/// a map by the name the site shows, from the map cache; NULL for a generated one
static const Image *mapPicture( const AsciiString &shown )
{
	static std::map<AsciiString, AsciiString> paths;
	const std::map<AsciiString, AsciiString>::const_iterator known = paths.find( shown );
	if (known != paths.end())
		return known->second.isEmpty() ? NULL : homeMapPicture( known->second );
	AsciiString &path = paths[ shown ];
	const UnicodeString name = homeMapName( shown );
	for (MapCache::const_iterator it = TheMapCache->begin(); it != TheMapCache->end() && path.isEmpty(); ++it)
		if (MapPickerWithoutSeatCount( it->second.m_displayName ).compareNoCase( name ) == 0)
			path = it->first;
	return NULL;
}

/// what stands in a block no game of his has filled
static void drawEmpty( const OnlineProfileView &view, Real x, Real middle, Real room )
{
	if (view.asked == ONLINE_ASK_READY)
		view.board.words( x, middle, say( view.isMine ? "GUI:OnlineHubUnitFresh" : "GUI:OnlineProfileNoGames" ), TEXT_HINT, UIStyle::MUTED, FALSE,
			HOME_LEFT, room );
}

/// a block that opens a section answers on all of it
static void drawOpener( const OnlineProfileView &view, Real left, Real top, Real right, Real bottom, Real headMiddle, OnlineProfileSection section )
{
	view.board.chevron( right - 18, headMiddle );
	homeCell( view.board.pane, view.board.at( left, top, right, bottom ), onlineProfileOpenSection, section );
}

//-------------------------------------------------------------------------------------------------
// The first section.
//-------------------------------------------------------------------------------------------------

/// "Online", or nothing where nobody has said
static UnicodeString presenceOf( const OnlineProfileView &view, Bool &isHere )
{
	isHere = view.isMine;
	if (view.isMine)
	{
		const UnicodeString search = onlinePlaySearch();
		return search.isEmpty() ? say( "Buddy:Online" ) : search;
	}
	std::vector<OnlineFriend> friends;
	OnlineGetFriends( friends );
	for (size_t i = 0; i < friends.size(); ++i)
	{
		if (friends[ i ].id != view.id || friends[ i ].status != ONLINE_FRIEND_ACCEPTED)
			continue;
		isHere = friends[ i ].presence != ONLINE_PRESENCE_OFFLINE;
		return say( friends[ i ].presence == ONLINE_PRESENCE_MATCH ? "GUI:InAMatch" : friends[ i ].presence == ONLINE_PRESENCE_ROOM
			? "GUI:OnlineHubInRoom" : isHere ? "Buddy:Online" : "Buddy:Offline" );
	}
	return UnicodeString::TheEmptyString;
}

/// lamp, the tag the name had no room for, how he stands, and the pencil on my own
static void drawStatusLine( const OnlineProfileView &view, Real x, Real middle, Real end, const UnicodeString &lostTag )
{
	enum { PENCIL_KEY = 28, PENCIL = 16 };
	const OnlineBoard &board = view.board;
	Bool isHere;
	const UnicodeString presence = presenceOf( view, isHere );
	if (!presence.isEmpty())
	{
		const ICoord2D lamp = board.at( x + 1, middle, 0, 0 ).lo;
		homeDot( lamp.x, lamp.y, isHere ? UIStyle::ACTIVE : UIStyle::MUTED );
		x += 18;
	}
	if (!lostTag.isEmpty())
		x += board.words( x, middle, lostTag, TEXT_HINT, UIStyle::MUTED ) + 10;
	const Real room = end - x - ( view.isMine ? PENCIL_KEY + 6 : 0 );
	board.words( x, middle, presence, TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, room );
	if (!view.isMine || !OnlineNamesAvailable())
		return;
	const Real reach = TouchUI_enabled() ? 6.0f : 0.0f;
	const IRegion2D key = board.at( end - PENCIL_KEY - reach, middle - PENCIL_KEY / 2 - reach, end + reach, middle + PENCIL_KEY / 2 + reach );
	const Bool mayRename = onlineProfileMayRename(), isPointed = homeHovered( board.pane, key );
	homeEdge( key, mayRename && isPointed ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	if (mayRename)
		homeCell( board.pane, key, onlineProfileRename );
	else if (isPointed)
		TheMouse->setCursorTooltip( say( "GUI:OnlineNameLater" ) );
	const ICoord2D centre = board.at( end - PENCIL_KEY / 2, middle, 0, 0 ).lo;
	homeIcon( "Pencil", centre.x, centre.y, PENCIL, !mayRename ? UIStyle::withAlpha( UIStyle::MUTED, 110 ) : isPointed ? UIStyle::EDGE_LIT : UIStyle::INK );
}

static void drawWho( const OnlineProfileView &view )
{
	enum { LEFT = 60, TOP = 176, RIGHT = 440, FOOT = 396, TEXT = 206, END = 424 };
	const OnlineBoard &board = view.board;
	const OnlinePlayerInfo &card = view.card;
	if (!board.block( LEFT, TOP, RIGHT, FOOT ))
		return;
	if (view.isMine)
		UIStyle::menuRow( board.at( LEFT, TOP, RIGHT, FOOT ), UIStyle::ROW_LOCAL );
	board.picture( homePlayerPortrait( view.id, view.nick ), 76, 192, 184, 300 );
	drawLevel( board, 192, 308, card.level, 48, 30 );

	UnicodeString lostTag;
	board.name( TEXT, 206, view.nick, TEXT_NAME, TRUE, HOME_LEFT, END - TEXT, TEXT_BODY, &lostTag );
	drawStatusLine( view, TEXT, 235, END, lostTag );
	if (card.level > 0)
	{
		const Real xpWide = board.words( END, 264, sayPair( "GUI:OnlineXpOf", card.levelInto, card.levelNeed ), TEXT_LABEL, UIStyle::INK, FALSE, HOME_RIGHT );
		if (!TouchUI_enabled())		// a phone's type leaves the word no room, and the plate on his face says the level
			board.capitals( TEXT, 264, sayNumber( "GUI:OnlineLevelValue", card.level ), UIStyle::MUTED, HOME_LEFT, END - TEXT - xpWide - 8 );
		board.bar( TEXT, END, 278, card.levelInto, card.levelNeed );
	}
	const UIStyle::RatingTier tier = UIStyle::playerTier( card );
	const Bool isRanked = tier != UIStyle::TIER_UNRANKED;
	Real placeWide = 0.0f;
	if (isRanked && card.rank > 0)
		placeWide = board.words( END, 302, sayNumber( "GUI:OnlineCardPlace", card.rank ), TEXT_HINT, UIStyle::INK, FALSE, HOME_RIGHT ) + 8;
	board.words( TEXT, 302, OnlineTierName( UIStyle::tierKey( tier ) ), TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, END - TEXT - placeWide );

	board.across( 76, 320, END );
	const Bool isCounted = card.hasStats;
	const struct { Real x; const char *label; UnicodeString value; } figures[] = {
		{ 76, "GUI:OnlineLadderRatingLabel", isRanked ? UIStyle::ladderText( card.shown(), card.hasElo ) : UnicodeString( u"-" ) },
		{ 146, "GUI:OnlineLadderWins", isCounted ? number( card.wins ) : UnicodeString( u"-" ) },
		{ 246, "GUI:OnlineGamesLabel", isCounted ? number( card.games ) : UnicodeString( u"-" ) },
		{ 332, "GUI:OnlineWinRateLabel", homePercent( card.wins, isCounted ? card.games : 0 ) },
	};
	for (size_t i = 0; i < ARRAY_SIZE( figures ); ++i)
	{
		const Real room = ( i + 1 < ARRAY_SIZE( figures ) ? figures[ i + 1 ].x : END + 6 ) - figures[ i ].x - 6;
		board.capitals( figures[ i ].x, 342, say( figures[ i ].label ), UIStyle::MUTED, HOME_LEFT, room );
		board.words( figures[ i ].x, 371, figures[ i ].value, TEXT_FIGURE, UIStyle::INK, TRUE, HOME_LEFT, room );
	}
}

/// the newest game: its map with the result on it, and what there is to say of it
static void drawLastGame( const OnlineProfileView &view, const OnlineProfileGame &game )
{
	enum { LEFT = 468, END = 888, TEXT = 644, ROWS_TOP = 260, ROW = 27 };
	const OnlineBoard &board = view.board;
	const Bool won = game.result == "win";
	board.words( END, 198, homeAge( game.age ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_RIGHT );
	board.picture( mapPicture( game.map ), LEFT, 216, 628, 380 );
	darkFoot( board, LEFT + 1, 324, 627, 379 );
	const Real result = board.words( 478, 364, say( won ? "GUI:Victory" : "GUI:Defeat" ), TEXT_BODY, UIStyle::INK, TRUE, HOME_LEFT, 100 );
	if (game.eloChange != 0.0f)
		board.words( 478 + result + 8, 364, signedElo( game.eloChange ), TEXT_BODY, changeInk( game.eloChange ), TRUE );

	board.words( TEXT, 227, homeMapName( game.map ), TEXT_BODY, UIStyle::INK, TRUE, HOME_LEFT, END - TEXT );
	UnicodeString armies = homeArmyName( game.army );
	if (game.opponentArmy.isNotEmpty())
	{
		armies.concat( u" - " );
		armies.concat( homeArmyName( game.opponentArmy ) );
	}
	UnicodeString length, units( u"-" );
	length.format( u"%d:%02d", game.seconds / 60, game.seconds % 60 );
	if (game.unitsBuilt >= 0)
		units = sayPair( "GUI:OnlineHubBuiltLost", game.unitsBuilt, game.unitsLost );
	const Bool isNamed = game.opponent.isNotEmpty();
	const struct { const char *label; UnicodeString value; } rows[] = {
		{ "GUI:OnlineModeLabel", modeName( game.mode ) },
		{ "GUI:OnlineArmiesLabel", armies },
		{ "GUI:OnlineOpponentLabel", isAgainstComputer( game.mode ) ? say( "GUI:OnlineComputerLabel" ) : UnicodeString( u"-" ) },
		{ "GUI:ScoreLength", length },
		{ "GUI:SummaryUnits", units },
	};
	enum { ROW_OPPONENT = 2 };
	for (size_t i = 0; i < ARRAY_SIZE( rows ); ++i)
	{
		const Real middle = (Real)( ROWS_TOP + i * ROW );
		const Real room = END - TEXT - board.capitals( TEXT, middle, say( rows[ i ].label ), UIStyle::MUTED, HOME_LEFT, 110 ) - 10;
		if (i == ROW_OPPONENT && isNamed)
			board.name( END, middle, game.opponent, TEXT_HINT, FALSE, HOME_RIGHT, room );
		else
			board.words( END, middle, rows[ i ].value, TEXT_HINT, UIStyle::INK, FALSE, HOME_RIGHT, room );
	}
}

/// the rated games of a list that has its newest first, as the ratings they went through
static void ratingsOf( const std::vector<OnlineProfileGame> &games, std::vector<Real> &ratings )
{
	for (size_t i = games.size(); i-- > 0; )
	{
		if (games[ i ].mode != "qm")		// against the computer another rating moves
			continue;
		if (ratings.empty())
			ratings.push_back( games[ i ].eloAfter - games[ i ].eloChange );
		ratings.push_back( games[ i ].eloAfter );
	}
}

static void drawGames( const OnlineProfileView &view )
{
	enum { LEFT = 452, TOP = 176, RIGHT = 1240, FOOT = 396, BEFORE = 916, PITCH = 39, SIDE = 35, MOST = 8, CURVE_LEFT = BEFORE + 44, CURVE_RIGHT = BEFORE + 256 };
	const OnlineBoard &board = view.board;
	const OnlineProfile &page = view.page;
	if (!board.block( LEFT, TOP, RIGHT, FOOT ))
		return;
	board.head( 468, 198, "GUI:OnlineHubLastMatch" );
	if (page.last.empty())
	{
		drawEmpty( view, 468, 236, 750 );
		return;
	}
	drawLastGame( view, page.last[ 0 ] );
	board.down( 902, 192, 380 );
	board.head( BEFORE, 198, "GUI:OnlineProfileMatches", 280 );
	for (size_t i = 0; i < page.recent.size() && i < MOST; ++i)
	{
		const OnlineProfileGame &game = page.recent[ i ];
		const Real left = (Real)( BEFORE + i * PITCH ), centre = left + SIDE / 2.0f;
		drawArmy( board, game.army, left, 216, left + SIDE, 251 );
		homeResultChip( board.at( left, 255, left + SIDE, 275 ), game.result == "win" );
		if (game.eloChange == 0.0f)
			continue;
		drawMove( board, centre, 285, game.eloChange > 0.0f );
		board.words( centre, 301, signedElo( game.eloChange ), TEXT_LABEL, UIStyle::INK, FALSE, HOME_CENTRE );
	}
	std::vector<Real> ratings;
	ratingsOf( page.recent, ratings );
	if (ratings.size() > 1)
	{
		board.across( CURVE_LEFT, 378, CURVE_RIGHT );
		drawCurve( board, ratings, CURVE_LEFT, CURVE_RIGHT, 326, 372 );
		board.words( BEFORE, 350, UIStyle::eloText( ratings.front() ), TEXT_LABEL, UIStyle::MUTED );
		board.words( 1224, 350, UIStyle::eloText( ratings.back() ), TEXT_LABEL, UIStyle::INK, TRUE, HOME_RIGHT );
	}
	drawOpener( view, LEFT, TOP, RIGHT, FOOT, 198, PROFILE_SECTION_STATS );
}

static void drawBestArmies( const OnlineProfileView &view )
{
	enum { LEFT = 60, TOP = 408, RIGHT = 440, FOOT = 600, PITCH = 119, WIDE = 110 };
	const OnlineBoard &board = view.board;
	const std::vector<OnlineProfileArmy> &armies = view.page.armies;
	if (!board.block( LEFT, TOP, RIGHT, FOOT ))
		return;
	board.head( 76, 429, "GUI:OnlineProfileArmies", 324 );
	if (armies.empty())
		drawEmpty( view, 76, 470, 348 );
	for (size_t i = 0; i < armies.size(); ++i)
	{
		const OnlineProfileArmy &army = armies[ i ];
		const Real x = (Real)( 76 + i * PITCH ), right = x + WIDE;
		board.picture( homeArmyPicture( army.army ), x, 444, right, 528 );
		darkFoot( board, x + 1, 484, right - 1, 527 );
		board.words( x + 8, 513, homePercent( army.wins, army.games ), TEXT_FIGURE, UIStyle::INK, TRUE );
		board.words( x, 543, homeArmyName( army.army ), TEXT_HINT, UIStyle::INK, TRUE, HOME_LEFT, WIDE + 2 );
		board.words( x, 563, sayNumber( "GUI:OnlineProfileGames", army.games ), TEXT_LABEL, UIStyle::INK, FALSE, HOME_LEFT, WIDE + 2 );
		board.words( x, 583, sayNumber( "GUI:OnlineProfileStreak", max( 0, army.streak ) ), TEXT_LABEL, UIStyle::MUTED, FALSE, HOME_LEFT, WIDE + 2 );
	}
	drawOpener( view, LEFT, TOP, RIGHT, FOOT, 429, PROFILE_SECTION_STATS );
}

static void drawNextSkin( const OnlineBoard &board, const OnlineProfile &page )
{
	enum { TEXT = 984, ROOM = 122 };
	if (page.passNextSkin <= 0)
		return;
	board.down( 968, 446, 586 );
	board.capitals( TEXT, 462, say( "GUI:OnlinePassNextSkin" ), UIStyle::MUTED, HOME_LEFT, ROOM );
	if (const OnlinePassSkin *skin = onlinePassSkin( page.passNextSkin ))
	{
		board.words( TEXT, 490, say( skin->unitLabel ), TEXT_KEY, UIStyle::INK, TRUE, HOME_LEFT, ROOM );
		board.words( TEXT, 515, say( skin->label ), TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, ROOM );
	}
	board.words( TEXT, 552, sayNumber( "GUI:OnlineLevelValue", page.passNextSkinLevel ), TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, ROOM );
	if (page.passNextSkinLevel > page.passLevel)
		board.words( TEXT, 574, sayCount( "GUI:OnlinePassToGo", page.passNextSkinLevel - page.passLevel ), TEXT_LABEL, UIStyle::MUTED, FALSE, HOME_LEFT, ROOM );
	const IRegion2D picture = board.at( 1116, 460, 1224, 586 );
	onlinePassPicture( picture, page.passNextSkin );
	homeEdge( picture, UIStyle::FRAME );
}

static void openPass( Int )
{
	onlineHeadPress( UIStyle::ONLINE_TAB_PASS );
}

static void drawPass( const OnlineProfileView &view )
{
	enum { LEFT = 452, TOP = 408, RIGHT = 1240, FOOT = 600, TEXT = 616, END = 956, SKINS = 3, SKIN_PITCH = 64, SKIN_WIDE = 58 };
	const OnlineBoard &board = view.board;
	const OnlineProfile &page = view.page;
	if (!board.block( LEFT, TOP, RIGHT, FOOT ))
		return;
	board.head( 468, 429, "GUI:OnlineTabPass" );
	if (view.isMine)
	{
		board.chevron( RIGHT - 18, 429 );
		homeCell( board.pane, board.at( LEFT, TOP, RIGHT, FOOT ), openPass );
	}
	if (page.passSeason <= 0)
		return;
	const ICoord2D centre = board.at( 532, 516, 0, 0 ).lo;
	onlineDiamond( centre.x, centre.y, homePx( 62.0f ), UIStyle::withAlpha( BLACK, 215 ), UIStyle::EDGE_LIT, (Real)homePx( 2.2f ) );
	board.words( 532, 517, number( page.passLevel ), TEXT_TITLE, UIStyle::INK, TRUE, HOME_CENTRE );

	const OnlineBoard &at = board;
	OnlinePass pass;
	Real left = 0.0f;
	if (OnlineGetPass( pass ) == ONLINE_ASK_READY && pass.season == page.passSeason && pass.running)
		left = at.words( END, 468, sayCount( "GUI:OnlinePassDaysLeft", pass.endsInSeconds / ( 24 * 60 * 60 ) ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_RIGHT ) + 14;
	const UnicodeString season = TouchUI_enabled() && page.passRunning ? UnicodeString::TheEmptyString		// the name whole instead
		: sayNumber( page.passRunning ? "GUI:OnlinePassSeason" : "GUI:OnlinePassSeasonOver", page.passSeason );
	const UnicodeString title = onlinePassSeasonName( page.passName );
	const Real seasonWide = homeUnits( homeWidth( season, homeFont( TEXT_BODY ) ) );
	const Real wide = at.words( TEXT, 466, title, TEXT_FIGURE, UIStyle::INK, TRUE, HOME_LEFT, max( 60.0f, END - TEXT - left - seasonWide - 14 ) );
	at.words( TEXT + ( wide > 0.0f ? wide + 14 : 0.0f ), 468, season, TEXT_BODY, UIStyle::MUTED );
	at.bar( TEXT, END, 487, page.passNeed > 0 ? page.passInto : 1, max( 1, page.passNeed ), 8 );
	if (page.passNeed > 0)
		at.words( TEXT, 512, sayPair( "GUI:OnlineXpOf", page.passInto, page.passNeed ), TEXT_HINT );
	if (!page.passSkins.empty())
		at.capitals( TEXT, 562, say( "GUI:OnlinePassSkinsTaken" ), UIStyle::MUTED, HOME_LEFT, 146 );
	const size_t taken = page.passSkins.size(), first = taken > SKINS ? taken - SKINS : 0;
	for (size_t i = first; i < taken; ++i)
	{
		const Real x = (Real)( 770 + ( i - first ) * SKIN_PITCH );
		const IRegion2D picture = at.at( x, 538, x + SKIN_WIDE, 584 );
		onlinePassPicture( picture, page.passSkins[ i ] );
		homeEdge( picture, UIStyle::FRAME );
	}
	drawNextSkin( board, page );
}

enum CornerKind { CORNER_MONEY, CORNER_RATE, CORNER_PERCENT };

static UnicodeString cornerFigure( CornerKind kind, Real value )
{
	enum { THOUSAND = 1000 };
	const Int whole = REAL_TO_INT( value + 0.5f );
	if (kind == CORNER_PERCENT)
		return UIStyle::percentText( whole );
	UnicodeString figure;
	if (kind == CORNER_RATE)
		figure.format( u"%.1f", value );
	else if (whole >= THOUSAND)
		figure.format( u"%d,%03d", whole / THOUSAND, whole % THOUSAND );
	else
		figure.format( u"%d", whole );
	return figure;
}

/// what the last twenty games say of him against everybody else, a corner a trade, clockwise from the top
static void drawCorners( const OnlineProfileView &view )
{
	enum { LEFT = 60, TOP = 612, RIGHT = 440, FOOT = 1028, CENTRE = 250, MIDDLE = 873, REACH = 120, RINGS = 3 };		// clear of the words over and under it, whose type a small screen keeps
	static const struct { Int index; CornerKind kind; const char *label, *value; Real x, y; HomeAlign align; } CORNERS[ ONLINE_CORNERS ] = {
		{ 0, CORNER_MONEY, "GUI:OnlineCornerEconomy", "GUI:OnlineCornerEconomyOf", CENTRE, 670, HOME_CENTRE },
		{ 1, CORNER_RATE, "GUI:OnlineCornerArmy", "GUI:OnlineCornerArmyOf", 424, 718, HOME_RIGHT },
		{ 3, CORNER_RATE, "GUI:OnlineCornerSiege", "GUI:OnlineCornerSiegeOf", 424, 986, HOME_RIGHT },
		{ 4, CORNER_PERCENT, "GUI:OnlineCornerDefence", "GUI:OnlineCornerDefenceOf", 76, 986, HOME_LEFT },
		{ 2, CORNER_RATE, "GUI:OnlineCornerFighting", "GUI:OnlineCornerFightingOf", 76, 718, HOME_LEFT },
	};
	const OnlineBoard &board = view.board;
	const OnlineProfile &page = view.page;
	if (!board.block( LEFT, TOP, RIGHT, FOOT ))
		return;
	const Real headWide = board.head( 76, 633, "GUI:OnlineProfileLastTwenty", 200 );
	board.words( 424, 633, say( "GUI:OnlineCornersAgainst" ), TEXT_LABEL, UIStyle::MUTED, FALSE, HOME_RIGHT, 348 - headWide - 12 );

	const Bool isCounted = page.corners.size() == ONLINE_CORNERS && page.cornerValues.size() == ONLINE_CORNERS;
	std::vector<ICoord2D> rings[ RINGS ], shape;
	for (Int i = 0; i <= ONLINE_CORNERS; ++i)
	{
		const Real angle = 2.0f * PI * i / ONLINE_CORNERS, across = sinf( angle ) * REACH, down = -cosf( angle ) * REACH;
		for (Int ring = 0; ring < RINGS; ++ring)
			rings[ ring ].push_back( board.at( CENTRE + across * ( ring + 1 ) / RINGS, MIDDLE + down * ( ring + 1 ) / RINGS, 0, 0 ).lo );
		if (isCounted)
		{
			const Real share = page.corners[ CORNERS[ i % ONLINE_CORNERS ].index ] / 100.0f;
			shape.push_back( board.at( CENTRE + across * share, MIDDLE + down * share, 0, 0 ).lo );
		}
	}
	homeArea( rings[ RINGS - 1 ], UIStyle::withAlpha( UIStyle::EDGE, 34 ) );
	for (Int ring = 0; ring < RINGS; ++ring)
		homeStroke( rings[ ring ], ring + 1 < RINGS ? 1.4f : 2.0f, UIStyle::FRAME );
	for (Int i = 0; i < ONLINE_CORNERS; ++i)
	{
		std::vector<ICoord2D> spoke( 1, board.at( CENTRE, MIDDLE, 0, 0 ).lo );
		spoke.push_back( rings[ RINGS - 1 ][ i ] );
		homeStroke( spoke, 1.0f, UIStyle::FRAME );
		board.capitals( CORNERS[ i ].x, CORNERS[ i ].y, say( CORNERS[ i ].label ), UIStyle::MUTED, CORNERS[ i ].align, 170 );
	}
	if (!isCounted)
	{
		if (view.asked == ONLINE_ASK_READY && page.cornerGamesMin > page.cornerGames)
			board.words( CENTRE, MIDDLE, sayNumber( "GUI:OnlineLadderGamesToGo", page.cornerGamesMin - page.cornerGames ), TEXT_HINT, UIStyle::INK, TRUE, HOME_CENTRE );
		return;
	}
	homeArea( shape, UIStyle::withAlpha( UIStyle::EDGE_LIT, 62 ) );
	homeStroke( shape, 2.4f, UIStyle::EDGE_LIT );
	for (Int i = 0; i < ONLINE_CORNERS; ++i)
	{
		homeDisc( shape[ i ].x, shape[ i ].y, homePx( 5.0f ), UIStyle::EDGE_LIT );
		UnicodeString words;
		words.format( say( CORNERS[ i ].value ), cornerFigure( CORNERS[ i ].kind, page.cornerValues[ CORNERS[ i ].index ] ).str() );
		board.words( CORNERS[ i ].x, CORNERS[ i ].y + 20, words, TEXT_HINT, UIStyle::INK, TRUE, CORNERS[ i ].align, 170 );
	}
}

//-------------------------------------------------------------------------------------------------
// Trophies.
//-------------------------------------------------------------------------------------------------
static const Int WIN_GOALS[] = { 10, 50, 100, 250, 500, 1000 };
static const Int STREAK_GOALS[] = { 3, 5, 10, 15 };

struct Badge
{
	AsciiString medal;
	const char *label;
};

static Int badgesOf( const OnlinePlayerInfo &card, Badge ( &badges )[ BADGE_KINDS ] )
{
	static const char *const SUPPORTERS[] = { "GUI:OnlineSupporterIron", "GUI:OnlineSupporterBronze", "GUI:OnlineSupporterSilver", "GUI:OnlineSupporterGold",
		"GUI:OnlineSupporterEmerald", "GUI:OnlineSupporterReforged" };
	const OnlineBadges has = OnlineParseBadges( card.badges );
	Int count = 0;
	if (has.supporter > 0 && has.supporter <= (Int)ARRAY_SIZE( SUPPORTERS ))
	{
		badges[ count ].medal.format( "Supporter%d", has.supporter );
		badges[ count++ ].label = SUPPORTERS[ has.supporter - 1 ];
	}
	if (has.hunter)
	{
		badges[ count ].medal = "Hunter";
		badges[ count++ ].label = "GUI:OnlineBadgeHunter";
	}
	if (has.thanks)
	{
		badges[ count ].medal = "Thanks";
		badges[ count++ ].label = "GUI:OnlineBadgeThanks";
	}
	return count;
}

/// how far he has come on the goals of that kind
static Int milestoneHave( const OnlineProfile &page, const char *kind )
{
	Int have = 0;
	for (size_t i = 0; i < page.milestones.size(); ++i)
		if (page.milestones[ i ].kind == kind)
			have = max( have, page.milestones[ i ].have );
	return have;
}

static Int goalsHeld( const Int *goals, Int count, Int have )
{
	Int held = 0;
	while (held < count && goals[ held ] <= have)
		++held;
	return held;
}

static AsciiString medalName( const char *family, Int goal )
{
	AsciiString name;
	name.format( "%s%d", family, goal );
	return name;
}

static void drawTrophies( const OnlineProfileView &view )
{
	enum { LEFT = 452, TOP = 612, RIGHT = 1240, FOOT = 808, FIRST = 531, PITCH = 126, DISC = 84 };
	const OnlineBoard &board = view.board;
	if (!board.block( LEFT, TOP, RIGHT, FOOT ))
		return;
	struct { AsciiString medal; UnicodeString words; } discs[ BADGE_KINDS + 3 ];
	Badge badges[ BADGE_KINDS ];
	Int count = badgesOf( view.card, badges );
	for (Int i = 0; i < count; ++i)
	{
		discs[ i ].medal = badges[ i ].medal;
		discs[ i ].words = say( badges[ i ].label );
	}
	// the highest of a kind stands for those under it
	const Int streaks = goalsHeld( STREAK_GOALS, ARRAY_SIZE( STREAK_GOALS ), milestoneHave( view.page, "streak" ) );
	if (streaks > 0)
	{
		discs[ count ].medal = medalName( "Streak", STREAK_GOALS[ streaks - 1 ] );
		discs[ count++ ].words = sayNumber( "GUI:OnlineTrophyStreak", STREAK_GOALS[ streaks - 1 ] );
	}
	const Int wins = milestoneHave( view.page, "wins" ), reached = goalsHeld( WIN_GOALS, ARRAY_SIZE( WIN_GOALS ), wins );
	if (reached > 0)
	{
		discs[ count ].medal = medalName( "Wins", WIN_GOALS[ reached - 1 ] );
		discs[ count++ ].words = sayNumber( "GUI:OnlineTrophyWins", WIN_GOALS[ reached - 1 ] );
	}
	const Int held = count;
	if (reached < (Int)ARRAY_SIZE( WIN_GOALS ) && view.asked == ONLINE_ASK_READY)
	{
		discs[ count ].medal = medalName( "Wins", WIN_GOALS[ reached ] );
		discs[ count++ ].words = sayNumber( "GUI:OnlineTrophyWins", WIN_GOALS[ reached ] );
	}
	const Real wide = board.head( 468, 633, "GUI:OnlineSectionTrophies" );
	board.words( 468 + wide + 10, 633, number( held ), TEXT_HINT, UIStyle::INK, TRUE );
	for (Int i = 0; i < count; ++i)
	{
		const Real centre = (Real)( FIRST + i * PITCH );
		board.medal( discs[ i ].medal, centre, 654, DISC, i < held );
		board.words( centre, 757, discs[ i ].words, TEXT_HINT, i < held ? UIStyle::INK : UIStyle::MUTED, FALSE, HOME_CENTRE, PITCH - 4 );
		if (i < held)
			continue;
		board.bar( centre - DISC / 2, centre + DISC / 2, 773, wins, WIN_GOALS[ reached ], 4 );
		board.words( centre, 790, outOf( wins, WIN_GOALS[ reached ] ), TEXT_LABEL, UIStyle::INK, FALSE, HOME_CENTRE );
	}
	drawOpener( view, LEFT, TOP, RIGHT, FOOT, 633, PROFILE_SECTION_TROPHIES );
}

/// the twelve he may win with, a country's four after another
enum { COUNTRIES = 3, COUNTRY_ARMIES = 4, EVERY_ARMY = COUNTRIES * COUNTRY_ARMIES };
static const char *const ARMIES[ EVERY_ARMY ] = {
	"FactionAmerica", "FactionAmericaSuperWeaponGeneral", "FactionAmericaLaserGeneral", "FactionAmericaAirForceGeneral",
	"FactionChina", "FactionChinaTankGeneral", "FactionChinaInfantryGeneral", "FactionChinaNukeGeneral",
	"FactionGLA", "FactionGLAToxinGeneral", "FactionGLADemolitionGeneral", "FactionGLAStealthGeneral",
};

static Bool hasWonWith( const OnlineProfile &page, const AsciiString &army )
{
	return std::find( page.wonWith.begin(), page.wonWith.end(), army ) != page.wonWith.end();
}

static UnicodeString triesWords( Int games )
{
	return games > 0 ? sayCount( "GUI:OnlineProfileTries", games ) : say( "GUI:OnlineProfileNotTried" );
}

static void drawChallenge( const OnlineProfileView &view )
{
	enum { LEFT = 452, TOP = 820, RIGHT = 1240, FOOT = 1028, TEXT = 628, ROOM = 190 };
	const OnlineBoard &board = view.board;
	const OnlineProfile &page = view.page;
	if (!board.block( LEFT, TOP, RIGHT, FOOT ))
		return;
	board.head( 468, 841, "GUI:OnlineProfileEveryArmy" );
	if (page.nextArmy.isNotEmpty())
	{
		board.picture( homeArmyPicture( page.nextArmy ), 468, 862, 612, 1006, 1.0f, UIStyle::withAlpha( UIStyle::ACTIVE, 200 ), TRUE );
		board.capitals( TEXT, 874, say( "GUI:OnlineProfileNext" ), UIStyle::MUTED, HOME_LEFT, ROOM );
		board.words( TEXT, 902, homeArmyName( page.nextArmy ), TEXT_FIGURE, UIStyle::INK, TRUE, HOME_LEFT, ROOM );
		board.words( TEXT, 932, triesWords( page.nextArmyGames ), TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, ROOM );
	}
	else if (page.wonWith.size() == EVERY_ARMY)
		board.medal( "Armies", 540, 862, 144, TRUE );
	board.words( TEXT, 978, sayNumber( "GUI:OnlineProfileArmiesWon", (Int)page.wonWith.size() ), TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, ROOM );
	board.bar( TEXT, TEXT + 180, 996, (Int)page.wonWith.size(), EVERY_ARMY );
	for (Int i = 0; i < EVERY_ARMY; ++i)
	{
		const Int country = i / COUNTRY_ARMIES, own = i % COUNTRY_ARMIES;
		const Real left = (Real)( 836 + country * 134 + own % 2 * 62 ), top = (Real)( 862 + own / 2 * 74 );
		const Bool isWon = hasWonWith( page, ARMIES[ i ] ), isNext = page.nextArmy == ARMIES[ i ];
		drawArmy( board, ARMIES[ i ], left, top, left + 58, top + 70, isWon ? 1.0f : 0.36f, isNext ? UIStyle::ACTIVE : UIStyle::FRAME, isNext );
		if (isWon)
			board.tick( left + 57, top + 49 );
	}
}

/// the discs of one kind on a line that is lit as far as he has come
static void drawRoad( const OnlineBoard &board, Real first, Real pitch, Real top, const char *family, const char *label, const Int *goals, Int count, Int have )
{
	enum { DISC = 104, THICK = 2 };
	const Int held = goalsHeld( goals, count, have );
	const Real line = top + DISC / 2;
	homeFill( board.at( first, line - THICK, first + ( count - 1 ) * pitch, line + THICK ), UIStyle::FRAME );
	if (held > 0)
	{
		// the discs cover their own part of the line, so the way between two of them goes from rim to rim
		Real reached = first + ( held - 1 ) * pitch;
		if (held < count)
			reached += DISC / 2 + ( pitch - DISC ) * ( have - goals[ held - 1 ] ) / ( goals[ held ] - goals[ held - 1 ] );
		homeFill( board.at( first, line - THICK, reached, line + THICK ), UIStyle::EDGE_LIT );
	}
	for (Int i = 0; i < count; ++i)
	{
		const Real centre = first + i * pitch;
		board.medal( medalName( family, goals[ i ] ), centre, top, DISC, i < held );
		board.words( centre, top + DISC + 21, sayNumber( label, goals[ i ] ), TEXT_HINT, i < held ? UIStyle::INK : UIStyle::MUTED, FALSE, HOME_CENTRE, pitch - 8 );
		if (i == held)
			board.words( centre, top + DISC + 43, outOf( have, goals[ i ] ), TEXT_LABEL, UIStyle::INK, TRUE, HOME_CENTRE );
	}
}

static const OnlineHistoryArmy *armyRecord( const std::vector<OnlineHistoryArmy> &armies, const char *army )
{
	for (size_t i = 0; i < armies.size(); ++i)
		if (armies[ i ].army == army)
			return &armies[ i ];
	return NULL;
}

/// the army played most first; those as often played keep the order of the army pictures
struct PlayedMore
{
	const std::vector<OnlineHistoryArmy> &armies;
	explicit PlayedMore( const std::vector<OnlineHistoryArmy> &played ) : armies( played ) {}
	Int games( const char *army ) const
	{
		const OnlineHistoryArmy *record = armyRecord( armies, army );
		return record ? record->games : 0;
	}
	Bool operator()( const char *left, const char *right ) const { return games( left ) > games( right ); }
};

/// the answer for one table, asked for once as it comes into sight
static void readHistory( OnlineProfileView &view, OnlineHistoryMode mode, OnlineHistory &history )
{
	enum { MOST_ROWS = 20 };
	if (!view.historyAsked[ mode ])
	{
		view.historyAsked[ mode ] = TRUE;
		OnlineRequestHistory( view.id, mode, MOST_ROWS );
	}
	OnlineGetHistory( view.id, mode, history );
}

static void drawArmyWall( const OnlineProfileView &view, const std::vector<OnlineHistoryArmy> &record )
{
	enum { COLUMNS = 6, WIDE = 152, TALL = 162 };
	static const Real PITCH = 160.5f;
	const OnlineBoard &board = view.board;
	const OnlineProfile &page = view.page;
	for (Int i = 0; i < EVERY_ARMY; ++i)
	{
		const Real left = 268 + i % COLUMNS * PITCH, top = (Real)( 684 + i / COLUMNS * ( TALL + 8 ) ), right = left + WIDE, foot = top + TALL;
		const Bool isWon = hasWonWith( page, ARMIES[ i ] ), isNext = page.nextArmy == ARMIES[ i ];
		board.picture( homeArmyPicture( ARMIES[ i ] ), left, top, right, foot, isWon ? 1.0f : 0.42f, isNext ? UIStyle::EDGE_LIT : UIStyle::FRAME, isNext );
		darkFoot( board, left + 2, top + 84, right - 2, foot - 2 );
		board.words( left + 10, foot - 37, homeArmyName( ARMIES[ i ] ), TEXT_HINT, UIStyle::INK, TRUE, HOME_LEFT, WIDE - 16 );
		const OnlineHistoryArmy *played = armyRecord( record, ARMIES[ i ] );
		board.words( left + 10, foot - 16, isWon ? sayCount( "GUI:OnlineTrophyWins", played ? max( 1, played->wins ) : 1 ) : triesWords( played ? played->games : 0 ),
			TEXT_LABEL, isWon ? UIStyle::INK : UIStyle::MUTED, FALSE, HOME_LEFT, WIDE - 16 );
		if (isWon)
			board.tick( right - 6, top + 6 );
	}
}

static void drawTrophySection( OnlineProfileView &view )
{
	const OnlineBoard &board = view.board;
	const Int streak = milestoneHave( view.page, "streak" ), wins = milestoneHave( view.page, "wins" ), won = (Int)view.page.wonWith.size();
	if (board.block( 60, 176, 500, 396 ))
	{
		board.head( 76, 198, "GUI:OnlineProfileBadges" );
		Badge badges[ BADGE_KINDS ];
		const Int count = badgesOf( view.card, badges );
		for (Int i = 0; i < count; ++i)
		{
			const Real centre = (Real)( 138 + i * 142 );
			board.medal( badges[ i ].medal, centre, 222, 104, TRUE );
			board.words( centre, 347, say( badges[ i ].label ), TEXT_HINT, UIStyle::INK, FALSE, HOME_CENTRE, 146 );
		}
	}
	if (board.block( 512, 176, 1240, 396 ))
	{
		const Real wide = board.head( 528, 198, "GUI:OnlineProfileWinStreak" );
		board.words( 528 + wide + 12, 198, sayNumber( "GUI:OnlineProfileBest", streak ), TEXT_HINT, UIStyle::INK, TRUE );
		drawRoad( board, 600, 184, 222, "Streak", "GUI:OnlineTrophyStreak", STREAK_GOALS, ARRAY_SIZE( STREAK_GOALS ), streak );
	}
	if (board.block( 60, 408, 1240, 628 ))
	{
		const Real wide = board.head( 76, 430, "GUI:OnlineLadderWins" );
		board.words( 76 + wide + 12, 430, number( wins ), TEXT_HINT, UIStyle::INK, TRUE );
		drawRoad( board, 142, 203, 454, "Wins", "GUI:OnlineTrophyWins", WIN_GOALS, ARRAY_SIZE( WIN_GOALS ), wins );
	}
	if (board.block( 60, 640, 1240, 1028 ))
	{
		OnlineHistory history;
		readHistory( view, ONLINE_HISTORY_ALL, history );
		board.head( 76, 662, "GUI:OnlineProfileEveryArmy" );
		board.medal( "Armies", 160, 716, 104, won == EVERY_ARMY );
		board.words( 160, 856, sayNumber( "GUI:OnlineProfileArmiesWon", won ), TEXT_BODY, UIStyle::INK, TRUE, HOME_CENTRE, 184 );
		board.bar( 76, 244, 876, won, EVERY_ARMY );
		drawArmyWall( view, history.byArmy );
	}
}

//-------------------------------------------------------------------------------------------------
// Statistics.
//-------------------------------------------------------------------------------------------------
enum { TABLES_TOP = 358, TABLES_HEAD = 60, ARMY_ROW = 50, GAME_ROW = 30, MATE_ROW = 80, MATES_TOP = 226 };

static Int rowsFit( Real top, Real foot, Int row )
{
	return max( 1, REAL_TO_INT( ( foot - top ) / row ) );
}

static void drawStripe( const OnlineBoard &board, Real left, Real top, Real right, Real bottom, Int index )
{
	if (index % 2)
		homeFill( board.at( left, top, right, bottom ), GameMakeColor( 255, 255, 255, 9 ) );
}

/// a column's head; the one the rows go by is green and points down
static void drawColumn( const OnlineBoard &board, Real x, Real middle, const char *label, HomeAlign align = HOME_LEFT, Bool isSorted = FALSE, Real room = 0.0f )
{
	enum { MARK = 14, MARK_GAP = 4 };
	if (!isSorted)
	{
		board.capitals( x, middle, say( label ), UIStyle::MUTED, align, room );
		return;
	}
	const Real kept = MARK + MARK_GAP;
	const Real wide = board.capitals( align == HOME_RIGHT ? x - kept : x, middle, say( label ), UIStyle::ACTIVE, align, max( room - kept, 0.0f ) );
	const Real left = align == HOME_RIGHT ? x - MARK : x + wide + MARK_GAP;
	homeMark( board.at( left, middle - MARK / 2, left + MARK, middle + MARK / 2 ), HOME_MARK_OPEN, UIStyle::ACTIVE, 0.7f );
}

struct Rating
{
	const char *title, *unit;
	UnicodeString value;
	Int games, wins;
};

static void drawRating( const OnlineBoard &board, Real left, Real right, const Rating &rating )
{
	if (!board.block( left, 176, right, 304 ))
		return;
	const Real room = right - left - 32;
	board.head( left + 16, 198, rating.title, room );
	const Real wide = board.words( left + 16, 238, rating.value, TEXT_TITLE, UIStyle::INK, TRUE );
	board.capitals( left + 16 + wide + 10, 244, say( rating.unit ) );
	board.words( right - 16, 238, homePercent( rating.wins, rating.games ), TEXT_FIGURE, UIStyle::INK, TRUE, HOME_RIGHT );
	board.words( left + 16, 280, sayPair( "GUI:OnlineLadderRecord", rating.wins, rating.games - rating.wins ), TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, room );
}

static void drawRatings( OnlineProfileView &view )
{
	const OnlineBoard &board = view.board;
	const OnlinePlayerInfo &card = view.card;
	const UIStyle::RatingTier tier = UIStyle::playerTier( card );
	const Bool isRanked = tier != UIStyle::TIER_UNRANKED;
	const Rating ranked = { "GUI:OnlineHubQuickMatchLead", "GUI:OnlineLadderRatingLabel",
		isRanked ? UIStyle::ladderText( card.shown(), card.hasElo ) : UnicodeString( u"-" ), card.hasStats ? card.games : 0, card.wins };
	drawRating( board, 60, 560, ranked );
	if (board.shows( 60, 176, 560, 304 ))
	{
		const UnicodeString words = OnlineTierName( UIStyle::tierKey( tier ) );
		board.words( 544, 280, isRanked && card.rank > 0 ? homeJoined( words, sayNumber( "GUI:OnlineCardPlace", card.rank ) ) : words, TEXT_HINT, UIStyle::MUTED,
			FALSE, HOME_RIGHT, 220 );
		OnlineHistory history;
		readHistory( view, ONLINE_HISTORY_QM, history );
		std::vector<Real> ratings( 1, card.shown() );		// back from today's through every game the answer has
		for (size_t i = 0; i < history.rows.size() && history.rows[ i ].hasElo; ++i)
			ratings.insert( ratings.begin(), ratings.front() - history.rows[ i ].change );
		if (isRanked && ratings.size() > 1)
		{
			board.across( 264, 262, 464 );
			drawCurve( board, ratings, 264, 464, 200, 258 );
		}
	}
	const Rating computer = { "GUI:OnlineHubVsAITitle", "GUI:OnlineAIRatingLabel",
		card.hasAIRating && card.aiGames > 0 ? UIStyle::eloText( card.aiRating ) : UnicodeString( u"-" ), card.hasAIRating ? card.aiGames : 0, card.aiWins };
	drawRating( board, 572, 1240, computer );
}

static OnlineProfileView *s_view = NULL;		///< whose table the tabs turn, while a section is up

static void pressTable( Int mode )
{
	if (s_view == NULL)
		return;
	s_view->table = (OnlineHistoryMode)mode;
	s_view->first = 0;
}

static void drawByArmy( const OnlineProfileView &view, const OnlineHistory &history )
{
	enum { LEFT = 60, RIGHT = 560, NAME = 130, NAME_ROOM = 136 };
	const struct { Real games, rate; const char *label; const std::vector<OnlineHistoryArmy> *record; } pairs[] = {
		{ 324, 392, "GUI:OnlineStatsPlayedAs", &history.byArmy }, { 480, 544, "GUI:OnlineStatsAgainst", &history.byOpponentArmy } };
	const OnlineBoard &board = view.board;
	if (!board.block( LEFT, TABLES_TOP, RIGHT, view.foot ))
		return;
	board.head( 76, TABLES_TOP + 34, "GUI:OnlineArmiesLabel", 160 );
	for (size_t i = 0; i < ARRAY_SIZE( pairs ); ++i)
	{
		board.capitals( pairs[ i ].rate, TABLES_TOP + 16, say( pairs[ i ].label ), UIStyle::INK, HOME_RIGHT, 130 );
		drawColumn( board, pairs[ i ].games, TABLES_TOP + 38, "GUI:OnlineGamesLabel", HOME_RIGHT, i == 0, i == 0 ? 110.0f : 82.0f );
		board.capitals( pairs[ i ].rate, TABLES_TOP + 38, UnicodeString( u"%" ), UIStyle::MUTED, HOME_RIGHT );
	}
	board.across( LEFT, TABLES_TOP + 54, RIGHT );
	std::vector<const char *> armies( ARMIES, ARMIES + EVERY_ARMY );
	std::stable_sort( armies.begin(), armies.end(), PlayedMore( history.byArmy ) );
	const Int fit = rowsFit( TABLES_TOP + TABLES_HEAD, view.foot, ARMY_ROW ), first = min( view.first, max( 0, EVERY_ARMY - fit ) );
	for (Int i = first; i < EVERY_ARMY && i < first + fit; ++i)
	{
		const Real top = (Real)( TABLES_TOP + TABLES_HEAD + ( i - first ) * ARMY_ROW ), middle = top + ARMY_ROW / 2;
		const OnlineHistoryArmy *own = armyRecord( history.byArmy, armies[ i ] );
		const Bool isPlayed = own != NULL && own->games > 0;
		drawStripe( board, LEFT + 1, top, RIGHT - 1, top + ARMY_ROW, i );
		board.picture( homeArmyPicture( armies[ i ] ), 76, middle - 21, 118, middle + 21, isPlayed ? 1.0f : 0.5f );
		board.words( NAME, middle - 8, homeArmyName( armies[ i ] ), TEXT_HINT, isPlayed ? UIStyle::INK : UIStyle::MUTED, TRUE, HOME_LEFT, NAME_ROOM );
		board.bar( NAME, NAME + 130, middle + 10, isPlayed ? own->wins : 0, isPlayed ? own->games : 1, 4 );
		for (size_t pair = 0; pair < ARRAY_SIZE( pairs ); ++pair)
		{
			const OnlineHistoryArmy *record = armyRecord( *pairs[ pair ].record, armies[ i ] );
			const Int games = record ? record->games : 0;
			const Color ink = games > 0 ? UIStyle::INK : UIStyle::MUTED;
			board.words( pairs[ pair ].games, middle - 2, number( games ), pair == 0 ? (Int)TEXT_KEY : (Int)TEXT_HINT, ink, pair == 0, HOME_RIGHT );
			board.words( pairs[ pair ].rate, middle - 2, homePercent( record ? record->wins : 0, games ), TEXT_HINT, ink, FALSE, HOME_RIGHT );
		}
	}
}

static void drawOneByOne( const OnlineProfileView &view, const OnlineHistory &history )
{
	enum { LEFT = 572, RIGHT = 1240 };
	const OnlineBoard &board = view.board;
	if (!board.block( LEFT, TABLES_TOP, RIGHT, view.foot ))
		return;
	board.head( 588, TABLES_TOP + 16, "GUI:OnlineProfileLastTwenty" );
	drawColumn( board, 694, TABLES_TOP + 38, "GUI:OnlineMapLabel", HOME_LEFT, FALSE, 146 );
	drawColumn( board, 846, TABLES_TOP + 38, "GUI:OnlineOpponentLabel", HOME_LEFT, FALSE, 150 );
	drawColumn( board, 1080, TABLES_TOP + 38, "GUI:ScoreLength", HOME_RIGHT, FALSE, 84 );
	drawColumn( board, 1130, TABLES_TOP + 38, "GUI:OnlineLadderRatingLabel", HOME_RIGHT );
	drawColumn( board, 1224, TABLES_TOP + 38, "GUI:OnlineStatsWhen", HOME_RIGHT, TRUE, 88 );
	board.across( LEFT, TABLES_TOP + 54, RIGHT );
	const Int all = (Int)history.rows.size(), fit = rowsFit( TABLES_TOP + TABLES_HEAD, view.foot, GAME_ROW ), first = min( view.first, max( 0, all - fit ) );
	if (history.arrived && all == 0)
		drawEmpty( view, 588, TABLES_TOP + TABLES_HEAD + 20, 620 );
	for (Int i = first; i < all && i < first + fit; ++i)
	{
		const OnlineHistoryRow &game = history.rows[ i ];
		const Real top = (Real)( TABLES_TOP + TABLES_HEAD + ( i - first ) * GAME_ROW ), middle = top + GAME_ROW / 2;
		drawStripe( board, LEFT + 1, top, RIGHT - 1, top + GAME_ROW, i );
		homeResultChip( board.at( 588, middle - 10, 612, middle + 10 ), game.won );
		drawArmy( board, game.playerArmy, 622, middle - 13, 648, middle + 13 );
		drawArmy( board, game.opponentArmy, 654, middle - 13, 680, middle + 13 );
		board.words( 694, middle, homeMapName( game.map ), TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, 146 );
		UnicodeString length;
		length.format( u"%d:%02d", game.seconds / 60, game.seconds % 60 );
		const Real nameRoom = 1080 - board.words( 1080, middle, length, TEXT_HINT, UIStyle::INK, FALSE, HOME_RIGHT ) - 8 - 846;
		if (game.ai || game.opponent.isEmpty())
			board.words( 846, middle, game.ai ? say( "GUI:OnlineComputerLabel" ) : UnicodeString( u"-" ), TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, nameRoom );
		else
			board.name( 846, middle, game.opponent, TEXT_HINT, FALSE, HOME_LEFT, nameRoom );
		if (game.hasElo || game.ai)
			board.words( 1130, middle, signedElo( game.change ), TEXT_HINT, game.change < 0.0f ? HOME_RED : UIStyle::INK, TRUE, HOME_RIGHT );
		board.words( 1224, middle, homeAge( game.age ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_RIGHT, 88 );
	}
}

static void drawStatistics( OnlineProfileView &view )
{
	enum { PITCH = 168, WIDE = 160 };
	static const struct { OnlineHistoryMode mode; const char *label; } TABLES[] = { { ONLINE_HISTORY_ALL, "GUI:OnlineStatsAll" },
		{ ONLINE_HISTORY_QM, "GUI:OnlineStatsRanked" }, { ONLINE_HISTORY_AI, "GUI:OnlineHubVsAITitle" } };
	const OnlineBoard &board = view.board;
	drawRatings( view );
	const Real reach = TouchUI_enabled() ? 5.0f : 0.0f;		// a finger's tab takes the room between the blocks
	for (size_t i = 0; i < ARRAY_SIZE( TABLES ); ++i)
	{
		const Real left = (Real)( 60 + i * PITCH );
		homeTab( board.pane, board.at( left, 316 - reach, left + WIDE, 346 + reach ), UIStyle::capitals( say( TABLES[ i ].label ) ), TABLES[ i ].mode == view.table,
			pressTable, TABLES[ i ].mode, TEXT_LABEL );
	}
	OnlineHistory history;
	readHistory( view, view.table, history );
	drawByArmy( view, history );
	drawOneByOne( view, history );
}

//-------------------------------------------------------------------------------------------------
// Teammates.
//-------------------------------------------------------------------------------------------------

/// what can be done from a row: INVITE for a friend who is free, ADD FRIEND for a stranger, else why neither can
static void pressMateInvite( Int id )
{
	OnlineInviteFriend( id );
}

static void pressMateAdd( Int index )
{
	if (s_view && index < (Int)s_view->page.mates.size())
		OnlineAddFriend( s_view->page.mates[ index ].nick );
}

static void drawMateKey( const OnlineBoard &board, const std::vector<OnlineFriend> &friends, const OnlineProfileMate &mate, Int index, Real middle )
{
	enum { LEFT = 1088, RIGHT = 1224, REACH = 18 };
	const OnlineFriend *known = NULL;
	for (size_t i = 0; i < friends.size() && known == NULL; ++i)
		if (friends[ i ].id == mate.id)
			known = &friends[ i ];
	const char *why = NULL;
	if (known && known->status == ONLINE_FRIEND_BLOCKED)
		return;
	if (known && known->status == ONLINE_FRIEND_PENDING_OUT)
		why = "GUI:FriendRequestSent";
	else if (known && known->status == ONLINE_FRIEND_ACCEPTED && known->presence != ONLINE_PRESENCE_ONLINE && known->presence != ONLINE_PRESENCE_LOBBY)
		why = known->presence == ONLINE_PRESENCE_MATCH ? "GUI:InAMatch" : known->presence == ONLINE_PRESENCE_ROOM ? "GUI:OnlineHubInRoom" : "Buddy:Offline";
	if (why)
	{
		board.words( ( LEFT + RIGHT ) / 2, middle, say( why ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_CENTRE, RIGHT - LEFT );
		return;
	}
	const IRegion2D key = board.at( LEFT, middle - REACH, RIGHT, middle + REACH );
	if (known && known->status == ONLINE_FRIEND_ACCEPTED)
		homeKey( board.pane, key, say( "GUI:FriendInvite" ), pressMateInvite, mate.id );
	else
		homeKey( board.pane, key, say( "GUI:AddFriend" ), pressMateAdd, index );
}

static void pressMate( Int index )
{
	if (s_view == NULL || index >= (Int)s_view->page.mates.size())
		return;
	const OnlineProfileMate mate = s_view->page.mates[ index ];
	SetLookAtPlayer( mate.id, mate.nick );
	GameSpyToggleOverlay( GSOVERLAY_PLAYERINFO );
}

static void drawTeammates( const OnlineProfileView &view )
{
	enum { LEFT = 60, RIGHT = 1240 };
	const OnlineBoard &board = view.board;
	const std::vector<OnlineProfileMate> &mates = view.page.mates;
	if (!board.block( LEFT, 176, RIGHT, view.foot ))
		return;
	board.head( 76, 198, "GUI:OnlineTeammates", 380 );
	drawColumn( board, 470, 198, "GUI:OnlineMatesTogether", HOME_LEFT, TRUE, 260 );
	drawColumn( board, 750, 198, "GUI:OnlineLadderWins", HOME_LEFT, FALSE, 108 );
	drawColumn( board, 866, 198, "GUI:OnlineWinRateLabel", HOME_LEFT, FALSE, 102 );
	drawColumn( board, 972, 198, TouchUI_enabled() ? "GUI:OnlineStatsWhen" : "GUI:OnlineHubLastMatch", HOME_LEFT, FALSE, 110 );
	board.across( LEFT, 218, RIGHT );
	if (mates.empty())
	{
		if (view.asked == ONLINE_ASK_READY)
			board.words( 76, 252, say( "GUI:OnlineProfileNoGames" ), TEXT_HINT, UIStyle::MUTED );
		return;
	}
	std::vector<OnlineFriend> friends;
	OnlineGetFriends( friends );
	const Int all = (Int)mates.size(), fit = rowsFit( MATES_TOP, view.foot, MATE_ROW ), first = min( view.first, max( 0, all - fit ) );
	for (Int i = first; i < all && i < first + fit; ++i)
	{
		const OnlineProfileMate &mate = mates[ i ];
		const Real top = (Real)( MATES_TOP + ( i - first ) * MATE_ROW ), middle = top + MATE_ROW / 2;
		drawStripe( board, LEFT + 1, top, RIGHT - 1, top + MATE_ROW, i );
		const IRegion2D row = board.at( LEFT + 1, top, 1080, top + MATE_ROW );
		if (homeHovered( board.pane, row ))
			homeFill( row, GameMakeColor( 255, 255, 255, 12 ) );
		homeCell( board.pane, row, pressMate, i );

		OnlinePlayerInfo card;
		const Bool isKnown = OnlineGetPlayerInfo( mate.nick, card ) && card.hasStats;
		board.picture( homePlayerPortrait( mate.id, mate.nick ), 76, middle - 32, 140, middle + 32 );
		drawLevel( board, 148, middle + 34, card.level, 32, 22 );
		board.name( 164, middle - 12, mate.nick, TEXT_KEY, TRUE, HOME_LEFT, 290, TEXT_BODY );
		if (isKnown)
		{
			const UIStyle::RatingTier tier = UIStyle::playerTier( card );
			UnicodeString words = OnlineTierName( UIStyle::tierKey( tier ) );
			if (tier != UIStyle::TIER_UNRANKED)
			{
				UnicodeString elo = UIStyle::ladderText( card.shown(), card.hasElo );
				elo.concat( u" " );
				elo.concat( say( "GUI:OnlineLadderRatingLabel" ) );
				words = homeJoined( words, elo );
			}
			board.words( 164, middle + 15, words, TEXT_HINT, UIStyle::MUTED, FALSE, HOME_LEFT, 290 );
		}
		board.words( 516, middle, number( mate.games ), TEXT_FIGURE, UIStyle::INK, TRUE, HOME_RIGHT );
		board.bar( 530, 710, middle - 3, mate.games, mates[ 0 ].games );
		board.words( 750, middle, number( mate.wins ), TEXT_KEY, UIStyle::INK, TRUE );
		board.words( 866, middle, homePercent( mate.wins, mate.games ), TEXT_KEY, UIStyle::INK, TRUE );
		board.words( 972, middle, homeAge( mate.age ), TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, 100 );
		if (view.isMine)
			drawMateKey( board, friends, mate, i, middle );
	}
}

//-------------------------------------------------------------------------------------------------
// What stands beside the sections.
//-------------------------------------------------------------------------------------------------

void onlineProfileWhose( const OnlineProfileView &view, const OnlineBoard &board, Real left, Real top )
{
	board.picture( homePlayerPortrait( view.id, view.nick ), left, top, left + 36, top + 36 );
	const Real wide = board.name( left + 50, top + 18, view.nick, TEXT_FIGURE, TRUE, HOME_LEFT, 460, TEXT_BODY );
	drawLevel( board, left + 50 + wide + 60, top + 31, view.card.level, 42, 26 );
}

UnicodeString onlineUnitArmyName( const ThingTemplate *thing )
{
	static const struct { const char *units, *army; } SIDES[] = { { "America", "FactionAmerica" }, { "China", "FactionChina" }, { "GLA", "FactionGLA" } };
	for (size_t i = 0; i < ARRAY_SIZE( SIDES ); ++i)
		if (thing->getDefaultOwningSide().startsWith( SIDES[ i ].units ))
			return homeArmyName( SIDES[ i ].army );
	return UnicodeString::TheEmptyString;
}

static void pressInvite( Int isFriend )
{
	if (s_view && isFriend)
		OnlineInviteFriend( s_view->id );
	else if (s_view)
		OnlineInviteToParty( s_view->nick );
}

static void pressMessage( Int id )
{
	FriendsOpenBox( id );
}

static void pressAdd( Int )
{
	if (s_view)
		OnlineAddFriend( s_view->nick );
}

/// CHANGE UNIT on my own page; INVITE on another's, with MESSAGE for a friend and ADD FRIEND for anybody else
static void drawPageKeys( const OnlineProfileView &view )
{
	enum { LEFT = 1580, RIGHT = 1860, TOP = 840, FOOT = 876, HALF = 136 };
	const OnlineBoard &board = view.board;
	const Real foot = FOOT + ( TouchUI_enabled() ? 8.0f : 0.0f );
	if (view.isMine)
	{
		homeKey( board.pane, board.at( LEFT, TOP, RIGHT, foot ), UIStyle::capitals( say( "GUI:OnlineHubChangeUnit" ) ), onlineProfileChangeUnit, 0, TRUE,
			HOME_TAB_TEXT );
		return;
	}
	const IRegion2D first = board.at( LEFT, TOP, LEFT + HALF, foot ), second = board.at( RIGHT - HALF, TOP, RIGHT, foot );
	std::vector<OnlineFriend> friends;
	OnlineGetFriends( friends );
	const OnlineFriend *known = NULL;
	for (size_t i = 0; i < friends.size() && known == NULL; ++i)
		if (friends[ i ].id == view.id)
			known = &friends[ i ];
	if (known && known->status == ONLINE_FRIEND_BLOCKED)
		return;
	const Bool isFriend = known && known->status == ONLINE_FRIEND_ACCEPTED, isAsked = known && known->status == ONLINE_FRIEND_PENDING_OUT;
	const Bool canInvite = !isFriend ? OnlineInviteByNickAvailable()
		: known->presence == ONLINE_PRESENCE_ONLINE || known->presence == ONLINE_PRESENCE_LOBBY;
	homeKey( board.pane, first, UIStyle::capitals( say( "GUI:FriendInvite" ) ), pressInvite, isFriend, canInvite && !onlineRoomLive(), HOME_TAB_TEXT );
	if (isFriend)
		homeKey( board.pane, second, UIStyle::capitals( say( "GUI:OnlineProfileMessage" ) ), pressMessage, view.id, TRUE, HOME_TAB_TEXT );
	else
		homeKey( board.pane, second, UIStyle::capitals( say( isAsked ? "GUI:FriendRequestSent" : "GUI:AddFriend" ) ), pressAdd, 0, !isAsked, HOME_TAB_TEXT );
}

void onlineProfileUnit( OnlineProfileView &view )
{
	enum { LEFT = 1272, RIGHT = 1860, FIGURES = 1580, CAMEO_PITCH = 96, CAMEO_WIDE = 88, CAMEO_TALL = 70 };
	const OnlineBoard &board = view.board;
	s_view = &view;
	if (!board.shows( LEFT, 690, RIGHT, 876 ))
		return;
	drawPageKeys( view );
	if (view.unit < 0 || view.unit >= (Int)view.units.size())
		return;
	const OnlineProfileUnit &shown = view.units[ view.unit ];
	const ThingTemplate *thing = TheThingFactory->findTemplate( shown.unit, FALSE );
	if (thing == NULL)
		return;
	const UnicodeString own = view.isMine ? onlineProfileUnitName( shown.unit ) : UnicodeString::TheEmptyString;
	board.title( LEFT, 712, own.isEmpty() ? thing->getDisplayName() : own, RIGHT - LEFT );
	const UnicodeString army = onlineUnitArmyName( thing );
	board.words( LEFT, 748, own.isEmpty() ? army : homeJoined( thing->getDisplayName(), army ), TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, RIGHT - LEFT );

	const struct { Int left, right; const char *label; UnicodeString value; } figures[] = {
		{ FIGURES, 1656, "GUI:SummaryUnitsBuilt", number( shown.built ) }, { 1664, 1764, "GUI:SummaryLost", number( shown.lost ) },
		{ 1772, RIGHT, "GUI:OnlineWinRateLabel", homePercent( shown.wins, shown.games ) } };
	for (size_t i = 0; i < ARRAY_SIZE( figures ); ++i)
	{
		const Int room = figures[ i ].right - figures[ i ].left;
		board.capitals( figures[ i ].left, 790, say( figures[ i ].label ), UIStyle::MUTED, HOME_LEFT, room );
		board.words( figures[ i ].left, 818, figures[ i ].value, TEXT_FIGURE, UIStyle::INK, TRUE, HOME_LEFT, room );
	}
	board.capitals( LEFT, 790, say( "GUI:OnlineProfileMostBuilt" ), UIStyle::MUTED, HOME_LEFT, FIGURES - LEFT - 12 );
	for (size_t i = 0; i < view.units.size(); ++i)
	{
		const ThingTemplate *each = TheThingFactory->findTemplate( view.units[ i ].unit, FALSE );
		const Real x = (Real)( LEFT + i * CAMEO_PITCH );
		const Bool isShown = (Int)i == view.unit;
		board.picture( each ? each->getButtonImage() : NULL, x, 806, x + CAMEO_WIDE, 806 + CAMEO_TALL, isShown ? 1.0f : 0.62f,
			isShown ? UIStyle::ACTIVE : UIStyle::FRAME, isShown );
		const IRegion2D cell = board.at( x, 806, x + CAMEO_WIDE, 806 + CAMEO_TALL );
		homeCell( board.pane, cell, onlineProfileShowUnit, (Int)i );
		if (each && homeHovered( board.pane, cell ))
			TheMouse->setCursorTooltip( each->getDisplayName() );
	}
}

void onlineProfileDraw( OnlineProfileView &view, OnlineProfileSection section )
{
	s_view = &view;
	switch (section)
	{
		case PROFILE_SECTION_STATS:
			drawStatistics( view );
			break;
		case PROFILE_SECTION_MATES:
			drawTeammates( view );
			break;
		case PROFILE_SECTION_TROPHIES:
			drawTrophySection( view );
			break;
		case PROFILE_SECTION_CLAN:
			onlineClanPageDraw( view );
			break;
		default:
			drawWho( view );
			drawGames( view );
			drawBestArmies( view );
			drawPass( view );
			drawCorners( view );
			drawTrophies( view );
			drawChallenge( view );
			break;
	}
}

Int onlineProfileMostTurned( const OnlineProfileView &view, OnlineProfileSection section )
{
	if (section == PROFILE_SECTION_MATES)
		return max( 0, (Int)view.page.mates.size() - rowsFit( MATES_TOP, view.foot, MATE_ROW ) );
	if (section == PROFILE_SECTION_CLAN)
		return onlineClanPageMostTurned( view );
	if (section != PROFILE_SECTION_STATS)
		return 0;
	OnlineHistory history;
	OnlineGetHistory( view.id, view.table, history );
	const Int games = (Int)history.rows.size() - rowsFit( TABLES_TOP + TABLES_HEAD, view.foot, GAME_ROW );
	return max( 0, max( games, EVERY_ARMY - rowsFit( TABLES_TOP + TABLES_HEAD, view.foot, ARMY_ROW ) ) );
}
