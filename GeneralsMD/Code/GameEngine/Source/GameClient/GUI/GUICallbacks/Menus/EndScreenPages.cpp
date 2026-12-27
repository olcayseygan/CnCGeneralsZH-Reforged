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

// FILE: EndScreenPages.cpp ///////////////////////////////////////////////////////////////////////
//
// The MVP's page and the XP's (EndScreenPages.h).  Every place is on the 1920 by 1080 board, every time in seconds
// from the page's start; the MVP's are the film's.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <cmath>

#include "GameClient/Display.h"
#include "GameClient/EndScreenPages.h"
#include "GameClient/EndScreenSteps.h"
#include "GameClient/GameText.h"
#include "GameClient/Image.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePass.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/TankSkin.h"
#include "GameClient/UIStyle.h"
#include "GameNetwork/Online/OnlineProfile.h"

using namespace OnlineWords;
using UIStyle::through;
using UIStyle::settling;

static const Color WHITE = GameMakeColor( 255, 255, 255, 255 );
static const Color WARM = GameMakeColor( 255, 210, 122, 255 );
static const Color CYAN = GameMakeColor( 90, 225, 255, 255 );
static const Color MONEY_LINE = GameMakeColor( 216, 150, 50, 255 );
static const Int LARGEST_LETTER = 330;			///< pixels: a larger glyph outgrows the font's buffer (CHAR_BUFFER_LEN)
static const Real BASELINE = 0.3465f;				///< how far under a line's middle Arial's baseline is, of its size
static const Real SLIDE_IN = 0.45f, FADE_IN = 0.2f;

static Real between( Real from, Real to, Real share )
{
	return from + ( to - from ) * share;
}

static Color faded( Color color, Real share )
{
	return UIStyle::withAlpha( color, REAL_TO_INT( 255.0f * share ) );
}

static Color mixed( Color from, Color to, Real share )
{
	UnsignedByte red[ 2 ], green[ 2 ], blue[ 2 ], alpha[ 2 ];
	GameGetColorComponents( from, &red[ 0 ], &green[ 0 ], &blue[ 0 ], &alpha[ 0 ] );
	GameGetColorComponents( to, &red[ 1 ], &green[ 1 ], &blue[ 1 ], &alpha[ 1 ] );
	return GameMakeColor( REAL_TO_INT( between( red[ 0 ], red[ 1 ], share ) ), REAL_TO_INT( between( green[ 0 ], green[ 1 ], share ) ),
		REAL_TO_INT( between( blue[ 0 ], blue[ 1 ], share ) ), REAL_TO_INT( between( alpha[ 0 ], alpha[ 1 ], share ) ) );
}

/// past its place and back to it
static Real springing( Real share )
{
	static const Real PAST = 1.4f;
	const Real left = share - 1.0f;
	return 1.0f + ( PAST + 1.0f ) * left * left * left + PAST * left * left;
}

/// a light that goes out from at on, 0 before
static Real fading( Real seconds, Real at, Real speed )
{
	return seconds < at ? 0.0f : expf( -speed * ( seconds - at ) );
}

static Real shaking( Real seconds, Real at, Real reach, Real turns )
{
	static const Real CALMS = 8.0f;
	return reach * sinf( turns * ( seconds - at ) ) * fading( seconds, at, CALMS );
}

static Real middleOf( Real baseline, Int size )
{
	return baseline - BASELINE * size;
}

static Real words( const OnlineBoard &board, Real x, Real baseline, const UnicodeString &text, Int size, Color color, HomeAlign align = HOME_LEFT,
	Real room = 0.0f )
{
	return board.words( x, middleOf( baseline, size ), text, size, color, TRUE, align, room );
}

/// the size a text stands at in that room, down to three quarters of the largest; what is still too long is cut as it is drawn
static Int fitting( const UnicodeString &text, Int largest, Real room )
{
	const Int most = min( largest, REAL_TO_INT( homeUnits( LARGEST_LETTER ) ) );
	const Real wide = homeUnits( homeWidth( text, homeFont( most, TRUE ) ) );
	return wide > room ? max( REAL_TO_INT( most * room / wide ), most * 3 / 4 ) : most;
}

static IRegion2D around( const OnlineBoard &board, Real across, Real down, Real wide, Real tall )
{
	return board.at( across - wide / 2, down - tall / 2, across + wide / 2, down + tall / 2 );
}

void EndScreenPages_picture( const char *name, const IRegion2D &at, Color color )
{
	if (const Image *image = TheMappedImageCollection->findImageByName( name ))
		TheDisplay->drawImage( image, at.lo.x, at.lo.y, at.hi.x, at.hi.y, color );
}

void EndScreenPages_light( const char *name, const IRegion2D &at, Color color, Real share )
{
	const Image *image = share > 0.0f ? TheMappedImageCollection->findImageByName( name ) : NULL;
	if (image)
		TheDisplay->drawImage( image, at.lo.x, at.lo.y, at.hi.x, at.hi.y, mixed( GameMakeColor( 0, 0, 0, 255 ), color, min( share, 1.0f ) ),
			Display::DRAW_IMAGE_ADDITIVE );
}

//-------------------------------------------------------------------------------------------------
// The MVP.
//-------------------------------------------------------------------------------------------------
static const Real GENERAL_AT = 0.86f, LIT_AT = 1.12f, LIT_IN = 0.55f;
static const Real LETTER_APART = 0.11f, LETTER_FALLS = 0.16f;
static const Real STARS_AT = 2.32f, STAR_APART = 0.1f;
static const Real NAME_AT = 2.55f, ARMY_AFTER = 0.12f;
static const Real STATS_AT = 3.0f, STAT_APART = 0.3f, STAT_RUNS = 0.8f;
static const Real FAVOURITE_AT = 4.0f;
static const Real NOTES_AT = 4.75f, NOTE_APART = 0.25f;
enum { WORDS_LEFT = 934, WORDS_RIGHT = 1840, LETTERS = 3, STARS = 5, STATS = 3 };

/// where the general stands: his picture's foot is at 1030, and those whose hats their portraits cut reach over the screen's top
static IRegion2D generalPlace( const OnlineBoard &board, const AsciiString &army, Real aside, Real size )
{
	enum { CENTRE = 432, FOOT = 1030, WIDE = 960, WHOLE_WIDE = 1080, WHOLE_FOOT = 1078 };
	static const struct { const char *army; Int top; } TOPS[] = { { "Neutral", 87 }, { "AmericaAirForceGeneral", 87 }, { "AmericaLaserGeneral", 86 },
		{ "AmericaSuperWeaponGeneral", 86 }, { "ChinaNukeGeneral", 86 }, { "ChinaTankGeneral", 86 }, { "BossGeneral", 83 }, { "ChinaInfantryGeneral", 83 },
		{ "GLADemolitionGeneral", 83 }, { "GLAStealthGeneral", 83 }, { "GLAToxinGeneral", 83 } };
	// a screen taller than the board has room over it: the cut hat grows up to its top, more to the left than to the words
	const Real over = homeUnits( max( board.at( 0.0f, 0.0f, 0.0f, 0.0f ).lo.y, 0 ) ), grown = 1.0f + over / WHOLE_FOOT;
	Real top = -over, wide = WHOLE_WIDE * grown, foot = WHOLE_FOOT;
	Real centre = CENTRE + ( WHOLE_WIDE - WIDE ) / 2 - 40 - ( wide - WHOLE_WIDE ) / 4;
	for (size_t i = 0; i < ARRAY_SIZE( TOPS ); ++i)
	{
		if (army != TOPS[ i ].army)
			continue;
		top = (Real)TOPS[ i ].top;
		wide = WIDE;
		foot = FOOT;
		centre = CENTRE;
	}
	return board.at( centre - aside - wide / 2 * size, foot - ( foot - top ) * size, centre - aside + wide / 2 * size, foot );
}

static const Color SHADE = GameMakeColor( 8, 10, 24, 255 );

/// the whole of it, as large as the place allows
static void containImage( const Image *image, const IRegion2D &at )
{
	const Real wide = (Real)( at.hi.x - at.lo.x ), tall = (Real)( at.hi.y - at.lo.y );
	const Real scale = min( wide / image->getImageWidth(), tall / image->getImageHeight() );
	const Int across = REAL_TO_INT( image->getImageWidth() * scale ), down = REAL_TO_INT( image->getImageHeight() * scale );
	const Int left = ( at.lo.x + at.hi.x - across ) / 2, top = ( at.lo.y + at.hi.y - down ) / 2;
	TheDisplay->drawImage( image, left, top, left + across, top + down );
}

/// a mod army's picture has its own ground, so it stands in a gold frame
static void drawFramed( const OnlineBoard &board, const UIStyle::ArmyPicture &picture, Real aside, Real lit, Real flash )
{
	enum { FRAME = 1024, GLOW = 1500, GLOW_ACROSS = 440, GLOW_DOWN = 460 };
	static const Color GROUND = GameMakeColor( 8, 11, 28, 255 );
	static const struct { const char *frame; Int frameLeft, frameTop, left, top, wide, tall; } FRAMES[] = {
		{ "MvpFrameSquare", 74, 89, 134, 149, 612, 606 }, { "MvpFrameWide", -14, 111, 46, 171, 800, 562 } };
	static const Real WIDE_FROM = 1.2f;
	const Bool isWide = picture.image->getImageWidth() > WIDE_FROM * picture.image->getImageHeight();
	const auto &place = FRAMES[ isWide ? 1 : 0 ];
	const IRegion2D at = board.at( place.left - aside, (Real)place.top, place.left - aside + place.wide, (Real)( place.top + place.tall ) );
	EndScreenPages_light( "LightSpot", around( board, GLOW_ACROSS, GLOW_DOWN, GLOW, GLOW ), WARM, 0.35f * lit + flash );
	homeFill( at, GROUND );
	if (picture.isEmblem)
		containImage( picture.image, at );
	else
		UIStyle::coverImage( picture.image, at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y );
	homeFill( at, faded( SHADE, 1.0f - lit ) );
	EndScreenPages_picture( place.frame, board.at( place.frameLeft - aside, (Real)place.frameTop, place.frameLeft - aside + FRAME, (Real)( place.frameTop + FRAME ) ),
		mixed( SHADE, WHITE, lit ) );
}

static void drawGeneral( const OnlineBoard &board, const EndMvp &mvp, Real seconds )
{
	enum { ASIDE = 190 };
	static const char NOBODY[] = "Neutral";
	static const Real FROM_SIZE = 1.13f, LIGHT = 0.55f, FLASH = 0.45f, FLASH_SPEED = 4.0f;
	const Real shown = through( seconds, GENERAL_AT, FADE_IN );
	if (shown <= 0.0f)
		return;
	const Real come = settling( through( seconds, GENERAL_AT, 0.6f ) ), lit = through( seconds, LIT_AT, LIT_IN );
	const Real aside = ASIDE * ( 1.0f - come ), flash = FLASH * fading( seconds, LIT_AT, FLASH_SPEED );
	if (mvp.general.isEmpty() && mvp.picture.image)
	{
		drawFramed( board, mvp.picture, aside, lit, flash );
		return;
	}
	const AsciiString general = mvp.general.isEmpty() ? AsciiString( NOBODY ) : mvp.general;
	const IRegion2D place = generalPlace( board, general, aside, between( FROM_SIZE, 1.0f, come ) );
	AsciiString picture, light;
	picture.format( "Mvp%s", general.str() );
	light.format( "Mvp%sLight", general.str() );
	EndScreenPages_picture( picture.str(), place, faded( mixed( SHADE, WHITE, lit ), shown ) );
	EndScreenPages_light( light.str(), place, WHITE, LIGHT * lit + flash );
}

/// under the steps' names, which a hat would hide
static void drawVeil( const OnlineBoard &board, Real shown )
{
	enum { FOOT = 120, DARKEST = 180 };
	const Int across = (Int)TheDisplay->getWidth(), dark = REAL_TO_INT( DARKEST * shown );
	const IRegion2D at = board.at( 0.0f, 0.0f, 0.0f, FOOT );
	const IRegion2D over = { { 0, 0 }, { across, at.lo.y } }, names = { { 0, at.lo.y }, { across, at.hi.y } };
	homeFill( over, UIStyle::withAlpha( SHADE, dark ) );
	homeFade( names, dark, 0, FALSE, SHADE );
}

static void drawLetters( const OnlineBoard &board, Real seconds )
{
	enum { PICTURE = 512, CORNER = 96, CORNER_DOWN = 376, BASE = 404, LETTER_MIDDLE = 286, RING_FROM = 120, RING_TO = 1420, GLOW = 900 };
	static const struct { const char *letter; Int left, wide; } PLACES[ LETTERS ] = { { "M", 920, 275 }, { "V", 1211, 220 }, { "P", 1447, 220 } };
	static const Real FROM_SIZE = 3.1f, FLASH_SPEED = 7.0f, RING_TIME = 0.7f, RING_SHARE = 489.0f / 512.0f;
	for (Int i = 0; i < LETTERS; ++i)
	{
		const Real at = END_LETTERS_AT + i * LETTER_APART, landed = at + LETTER_FALLS;
		const Real fallen = through( seconds, at, LETTER_FALLS );
		if (fallen <= 0.0f)
			continue;
		const Real size = between( FROM_SIZE, 1.0f, fallen * fallen );
		const Real centre = (Real)( PLACES[ i ].left + PLACES[ i ].wide / 2 );
		const Real left = centre - ( CORNER + PLACES[ i ].wide / 2 ) * size, top = LETTER_MIDDLE - ( CORNER_DOWN - BASE + LETTER_MIDDLE ) * size;
		const IRegion2D place = board.at( left, top, left + PICTURE * size, top + PICTURE * size );
		AsciiString picture, flash;
		picture.format( "MvpLetter%s", PLACES[ i ].letter );
		flash.format( "MvpLetter%sFlash", PLACES[ i ].letter );
		EndScreenPages_picture( picture.str(), place, faded( WHITE, min( 2.0f * fallen, 1.0f ) ) );
		EndScreenPages_light( flash.str(), place, WHITE, fading( seconds, landed, FLASH_SPEED ) );
		EndScreenPages_light( "LightSpot", around( board, centre, LETTER_MIDDLE, GLOW, GLOW ), WARM, 0.6f * fading( seconds, landed, FLASH_SPEED ) );
	}
	const Real landed = END_LETTERS_AT + ( LETTERS - 1 ) * LETTER_APART + LETTER_FALLS, ring = through( seconds, landed, RING_TIME );
	if (ring > 0.0f && ring < 1.0f)
	{
		const Real reach = 2.0f * between( RING_FROM, RING_TO, settling( ring ) ) / RING_SHARE;
		EndScreenPages_light( "LightRing", around( board, (Real)PLACES[ 1 ].left, LETTER_MIDDLE, reach, reach ), WARM, 1.0f - ring );
	}
}

static void drawStars( const OnlineBoard &board, Real seconds )
{
	enum { FIRST = 961, APART = 62, MIDDLE = 128, STAR = 75 };
	static const Real COMES_IN = 0.28f;
	for (Int i = 0; i < STARS; ++i)
	{
		const Real at = STARS_AT + i * STAR_APART, size = springing( through( seconds, at, COMES_IN ) );
		if (seconds > at)
			EndScreenPages_picture( "MvpStar", around( board, (Real)( FIRST + i * APART ), MIDDLE, STAR * size, STAR * size ), WHITE );
	}
}

/// words of the column at the right, which slide in from its right
struct ColumnMoment
{
	Real aside, shown;
};
static ColumnMoment columnAt( Real seconds, Real at )
{
	enum { SLIDE = 66 };
	const ColumnMoment now = { SLIDE * ( 1.0f - settling( through( seconds, at, SLIDE_IN ) ) ), through( seconds, at, FADE_IN ) };
	return now;
}

static void drawName( const OnlineBoard &board, const EndMvp &mvp, Real seconds )
{
	enum { NAME_BASE = 512, NAME_TEXT = 96, ARMY_BASE = 568, ARMY_TEXT = 40, LINE = 596 };
	const Real room = WORDS_RIGHT - WORDS_LEFT;
	const ColumnMoment name = columnAt( seconds, NAME_AT ), army = columnAt( seconds, NAME_AT + ARMY_AFTER );
	words( board, WORDS_LEFT + name.aside, NAME_BASE, mvp.name, fitting( mvp.name, NAME_TEXT, room ), faded( mvp.isLocal ? UIStyle::GOLD : WHITE, name.shown ),
		HOME_LEFT, room );
	words( board, WORDS_LEFT + army.aside, ARMY_BASE, mvp.army, ARMY_TEXT, faded( UIStyle::INK, army.shown ), HOME_LEFT, room );
	const Real drawn = settling( through( seconds, NAME_AT + ARMY_AFTER, 0.5f ) );
	homeFade( board.at( WORDS_LEFT, LINE, WORDS_LEFT + room * drawn, LINE + 3 ), 255, 0, TRUE, MONEY_LINE );
}

static void drawStats( const OnlineBoard &board, const EndMvp &mvp, Real seconds )
{
	enum { FIRST = 654, APART = 61, LABEL_TEXT = 38, FIGURE_TEXT = 54, RULE_DOWN = 19 };
	const struct { const char *label; Int value; Bool isMoney; } LINES[ STATS ] = { { "GUI:GraphValueDestroyed", mvp.destroyed, TRUE },
		{ "GUI:MvpUnits", mvp.units, FALSE }, { "GUI:GraphEarned", mvp.earned, TRUE } };
	for (Int i = 0; i < STATS; ++i)
	{
		const Real at = STATS_AT + i * STAT_APART, base = (Real)( FIRST + i * APART );
		const ColumnMoment now = columnAt( seconds, at );
		if (now.shown <= 0.0f)
			continue;
		UnicodeString figure( LINES[ i ].isMoney ? u"$" : u"" );
		figure.concat( UIStyle::grouped( REAL_TO_INT( LINES[ i ].value * settling( through( seconds, at, STAT_RUNS ) ) ) ) );
		const Real wide = words( board, WORDS_RIGHT + now.aside, base, figure, FIGURE_TEXT, faded( WHITE, now.shown ), HOME_RIGHT );
		words( board, WORDS_LEFT + now.aside, base, say( LINES[ i ].label ), LABEL_TEXT, faded( UIStyle::INK, now.shown ), HOME_LEFT,
			WORDS_RIGHT - WORDS_LEFT - wide - 20 );
		board.across( WORDS_LEFT, base + RULE_DOWN, WORDS_RIGHT, UIStyle::withAlpha( UIStyle::FRAME, REAL_TO_INT( 200 * now.shown ) ) );
	}
}

static void drawFavourite( const OnlineBoard &board, const EndMvp &mvp, Real seconds )
{
	enum { HEAD = 862, HEAD_TEXT = 28, UNIT = 922, UNIT_TEXT = 56, PICTURE_LEFT = 1690, PICTURE_TOP = 816, PICTURE_FOOT = 936, GAP = 22 };
	const ColumnMoment now = columnAt( seconds, FAVOURITE_AT );
	if (mvp.favourite == NULL || now.shown <= 0.0f)
		return;
	UnicodeString count( u"\u00D7" );
	count.concat( number( max( REAL_TO_INT( mvp.favouriteCount * settling( through( seconds, FAVOURITE_AT, STAT_RUNS ) ) ), 1 ) ) );
	const Real left = WORDS_LEFT + now.aside, countWide = homeUnits( homeWidth( count, homeFont( UNIT_TEXT, TRUE ) ) );
	const Real room = PICTURE_LEFT - GAP - WORDS_LEFT - countWide - GAP;
	words( board, left, HEAD, UIStyle::capitals( say( "GUI:ScoreboardFavourite" ) ), HEAD_TEXT, faded( UIStyle::ACTIVE, now.shown ) );
	const Real wide = words( board, left, UNIT, mvp.favouriteName, fitting( mvp.favouriteName, UNIT_TEXT, room ), faded( WHITE, now.shown ), HOME_LEFT, room );
	words( board, left + wide + GAP, UNIT, count, UNIT_TEXT, faded( UIStyle::GOLD, now.shown ) );
	const IRegion2D picture = board.at( PICTURE_LEFT + now.aside, PICTURE_TOP, WORDS_RIGHT + now.aside, PICTURE_FOOT );
	TheDisplay->drawImage( mvp.favourite, picture.lo.x, picture.lo.y, picture.hi.x, picture.hi.y, faded( WHITE, now.shown ) );
	homeEdge( picture, faded( UIStyle::EDGE, now.shown ) );
}

static void drawNotes( const OnlineBoard &board, const EndMvp &mvp, Real seconds )
{
	enum { LEFT = 48, TOP = 844, WIDE = 416, TALL = 108, APART = 430, HEAD = 826, HEAD_TEXT = 28, RISES = 130, BAR = 6, INSET = 14,
		NAME = 36, NAME_TEXT = 30, WHY = 66, WHY_TEXT = 25, WHAT = 97, WHAT_TEXT = 29 };
	static const Color GROUND = GameMakeColor( 7, 10, 30, 255 );
	static const Real COMES_IN = 0.42f, SEEN = 0.88f;
	if (mvp.notes.empty())
		return;
	words( board, LEFT + 2, HEAD, UIStyle::capitals( say( "GUI:ScoreHighlights" ) ), HEAD_TEXT, faded( UIStyle::ACTIVE, through( seconds, NOTES_AT, FADE_IN ) ) );
	for (size_t i = 0; i < mvp.notes.size(); ++i)
	{
		const EndNoteCard &note = mvp.notes[ i ];
		const Real at = NOTES_AT + i * NOTE_APART, shown = through( seconds, at, FADE_IN );
		if (shown <= 0.0f)
			continue;
		const Real left = (Real)( LEFT + (Int)i * APART ), top = TOP + RISES * ( 1.0f - springing( through( seconds, at, COMES_IN ) ) );
		homeFill( board.at( left, top, left + WIDE, top + TALL ), faded( GROUND, SEEN * shown ) );
		homeFill( board.at( left, top, left + BAR, top + TALL ), faded( note.color, shown ) );
		const IRegion2D picture = board.at( left + BAR, top, left + BAR + TALL, top + TALL );
		if (note.picture && shown >= 1.0f)
			UIStyle::coverImage( note.picture, picture.lo.x, picture.lo.y, picture.hi.x - picture.lo.x, picture.hi.y - picture.lo.y );
		homeEdge( board.at( left, top, left + WIDE, top + TALL ), faded( UIStyle::FRAME, shown ) );
		const Real x = left + BAR + TALL + INSET, room = left + WIDE - INSET - x;
		words( board, x, top + NAME, note.name, NAME_TEXT, faded( note.isLocal ? UIStyle::GOLD : WHITE, shown ), HOME_LEFT, room );
		words( board, x, top + WHY, note.why, WHY_TEXT, faded( UIStyle::MUTED, shown ), HOME_LEFT, room );
		words( board, x, top + WHAT, note.what, WHAT_TEXT, faded( UIStyle::EDGE_LIT, shown ), HOME_LEFT, room );
	}
}

void EndScreenPages_drawMvp( const OnlineBoard &still, const EndMvp &mvp, Real seconds )
{
	static const Real SHAKES[ LETTERS ] = { 9.0f, 9.0f, 28.0f }, ACROSS = 47.0f, DOWN = 39.0f;
	OnlineBoard board = still;
	Real across = 0.0f, down = 0.0f;
	for (Int i = 0; i < LETTERS; ++i)
	{
		const Real landed = END_LETTERS_AT + i * LETTER_APART + LETTER_FALLS;
		across += shaking( seconds, landed, SHAKES[ i ], ACROSS );
		down += shaking( seconds, landed, SHAKES[ i ], DOWN );
	}
	board.zero = still.at( across, down, across, down );
	drawGeneral( board, mvp, seconds );
	drawVeil( still, through( seconds, GENERAL_AT, FADE_IN ) );
	drawLetters( board, seconds );
	drawStars( board, seconds );
	drawName( board, mvp, seconds );
	drawStats( board, mvp, seconds );
	drawFavourite( board, mvp, seconds );
	drawNotes( board, mvp, seconds );
}

static void addCue( std::vector<ScreenCue> &cues, Real at, const AsciiString &event )
{
	const ScreenCue cue = { at, event };
	cues.push_back( cue );
}

static Bool isEarlier( const ScreenCue &a, const ScreenCue &b )
{
	return a.at < b.at;
}

std::vector<ScreenCue> EndScreenPages_mvpCues( const EndMvp &mvp, Bool isWon )
{
	std::vector<ScreenCue> cues;
	addCue( cues, 0.0f, "EndScreenJets" );
	addCue( cues, 0.12f, "EndScreenJetPasses" );
	for (Int i = 0; i < LETTERS; ++i)
		addCue( cues, END_LETTERS_AT + i * LETTER_APART + LETTER_FALLS, i + 1 < LETTERS ? "EndScreenLetter" : "EndScreenLastLetter" );
	if (isWon)
		addCue( cues, STARS_AT, "EndScreenCheer" );
	for (Int i = 0; i < STATS; ++i)
		addCue( cues, STATS_AT + i * STAT_APART, "EndScreenLine" );
	if (mvp.favourite && !mvp.favouriteVoice.isEmpty())
		addCue( cues, FAVOURITE_AT, mvp.favouriteVoice );
	for (size_t i = 0; i < mvp.notes.size(); ++i)
		addCue( cues, NOTES_AT + i * NOTE_APART, "EndScreenLine" );
	return cues;
}

//-------------------------------------------------------------------------------------------------
// The XP.
//-------------------------------------------------------------------------------------------------
static const Real LINE_FIRST = 0.75f, LINE_APART = 0.65f, REWARD_LATER = 0.55f;
static const Real LIGHT_FLIES = 0.42f, BAR_FILLS = 0.55f;

struct XpLine
{
	UnicodeString words;
	Int xp;
	Bool isReward;			///< the battle pass gave it: it fills the profile alone
	Real at;
};

/// what the match brought and for what, the lines that brought nothing left out
static std::vector<XpLine> xpLines( const OnlineXp &xp )
{
	const XpLine parts[] = { { sayNumber( "GUI:OnlineXpMinutes", xp.minutes ), xp.minutesXp, FALSE, 0.0f }, { say( "GUI:OnlineXpWin" ), xp.winXp, FALSE, 0.0f },
		{ say( "GUI:OnlineXpFirstWin" ), xp.firstWinXp, FALSE, 0.0f }, { say( "GUI:OnlineTabPass" ), xp.rewardXp, TRUE, 0.0f } };
	std::vector<XpLine> lines;
	for (size_t i = 0; i < ARRAY_SIZE( parts ); ++i)
	{
		if (parts[ i ].xp <= 0)
			continue;
		lines.push_back( parts[ i ] );
		lines.back().at = LINE_FIRST + ( lines.size() - 1 ) * LINE_APART + ( parts[ i ].isReward ? REWARD_LATER : 0.0f );
	}
	return lines;
}

/// how much of it has run into the bars by then
static Int gainedBy( const std::vector<XpLine> &lines, Real seconds, Bool isPass )
{
	Int gained = 0;
	for (size_t i = 0; i < lines.size(); ++i)
		if (!isPass || !lines[ i ].isReward)
			gained += REAL_TO_INT( lines[ i ].xp * settling( through( seconds, lines[ i ].at + LIGHT_FLIES, BAR_FILLS ) ) );
	return gained;
}

struct XpBar
{
	Int levelBefore, intoBefore, level;
	std::vector<Int> needs;
};

static XpBar profileBar( const OnlineXp &xp )
{
	XpBar bar = { xp.levelBefore, xp.intoBefore, xp.level };
	for (Int level = xp.levelBefore; level < xp.level; ++level)
		bar.needs.push_back( EndSteps_profileNeed( level ) );
	bar.needs.push_back( xp.need );
	return bar;
}

static XpBar passBar( const OnlineXp &xp )
{
	XpBar bar = { xp.passBefore, xp.passIntoBefore, xp.pass };
	bar.needs.assign( max( xp.pass - xp.passBefore, 0 ) + 1, xp.passNeed );
	return bar;
}

/// the last moment by then at which the bar came to a new level, negative before the first
static Real levelledAt( const std::vector<XpLine> &lines, const XpBar &bar, Real seconds, Bool isPass )
{
	static const Real STEP = 1.0f / 60.0f;
	Real last = -1.0f;
	Int before = bar.levelBefore;
	for (Real at = LINE_FIRST; at <= seconds && before < bar.level; at += STEP)
	{
		const Int level = EndSteps_levelAfter( bar.levelBefore, bar.intoBefore, gainedBy( lines, at, isPass ), bar.needs ).level;
		if (level > before)
			last = at;
		before = level;
	}
	return last;
}

static void drawBar( const IRegion2D &at, Real share, Color from, Color to, Real shown, Real hot )
{
	enum { PARTS = 20, INSET = 3, GLOW = 300, GLOW_TALL = 180 };
	static const Color GROUND = GameMakeColor( 6, 9, 28, 235 );
	homeFill( at, faded( GROUND, 0.92f * shown ) );
	const Int inset = homePx( INSET ), wide = REAL_TO_INT( ( at.hi.x - at.lo.x - 2 * inset ) * share );
	IRegion2D filled = { { at.lo.x + inset, at.lo.y + inset }, { at.lo.x + inset + wide, at.hi.y - inset } };
	homeFill( filled, faded( from, shown ) );
	homeFade( filled, 0, REAL_TO_INT( 255 * shown ), TRUE, to );
	IRegion2D gloss = filled;
	gloss.hi.y = filled.lo.y + ( filled.hi.y - filled.lo.y ) * 2 / 5;
	homeFill( gloss, faded( WHITE, 0.2f * shown ) );
	for (Int part = 1; part < PARTS; ++part)
	{
		const Int x = at.lo.x + ( at.hi.x - at.lo.x ) * part / PARTS;
		TheDisplay->drawFillRect( x, at.lo.y + inset, max( homePx( 2 ), 1 ), at.hi.y - at.lo.y - 2 * inset, faded( GROUND, 0.55f * shown ) );
	}
	homeEdge( at, faded( UIStyle::FRAME, shown ) );
	const Int reach = homePx( GLOW ) / 2, tall = homePx( GLOW_TALL ) / 2, middle = ( at.lo.y + at.hi.y ) / 2;
	const IRegion2D head = { { filled.hi.x - reach, middle - tall }, { filled.hi.x + reach, middle + tall } };
	EndScreenPages_light( "LightSpot", head, to, hot * shown );
}

static void drawMedal( const OnlineBoard &board, Int level, Real seconds, Real levelled )
{
	enum { CENTRE = 420, MIDDLE = 396, SIZE = 560, HEAD_BASE = 304, HEAD_TEXT = 38, FIGURE_BASE = 474, FIGURE_TEXT = 200, GLOW = 1000, RING_FROM = 400, RING_TO = 2200 };
	static const Color BLUE = GameMakeColor( 74, 108, 255, 255 ), PALE = GameMakeColor( 196, 208, 255, 255 );
	static const Real COMES_IN = 0.15f, POPS = 0.45f, TURNS = 0.28f, RING_TIME = 0.75f, THINNEST = 0.04f;
	const Real come = springing( through( seconds, COMES_IN, POPS ) ), shown = through( seconds, COMES_IN, FADE_IN );
	if (shown <= 0.0f)
		return;
	const Bool hasLevelled = levelled >= 0.0f;
	const Real since = seconds - levelled, turned = hasLevelled ? through( since, 0.0f, TURNS ) : 1.0f;
	const Bool isGold = hasLevelled && turned > 0.5f;
	const Real pop = hasLevelled ? 1.0f + 0.3f * expf( -6.0f * since ) * cosf( 13.0f * since ) : 1.0f;
	const Real size = SIZE * come * pop, facing = max( fabsf( cosf( PI * turned ) ), THINNEST );
	EndScreenPages_light( "LightSpot", around( board, CENTRE, MIDDLE, GLOW, GLOW ), isGold ? WARM : BLUE,
		( hasLevelled ? 0.42f + 0.8f * expf( -3.0f * since ) : 0.3f ) * shown );
	EndScreenPages_picture( isGold ? "LevelMedalGold" : "LevelMedalBlue", around( board, CENTRE, MIDDLE, size * facing, size ), faded( WHITE, shown ) );
	if (facing > 0.5f)
	{
		const UnicodeString figure = number( isGold || !hasLevelled ? level : level - 1 );
		words( board, CENTRE, HEAD_BASE, UIStyle::capitals( say( "GUI:OnlineClanLevel" ) ), HEAD_TEXT, faded( isGold ? UIStyle::GOLD : PALE, shown ), HOME_CENTRE );
		words( board, CENTRE, FIGURE_BASE, figure, fitting( figure, FIGURE_TEXT, SIZE - 160 ), faded( isGold ? UIStyle::GOLD : WHITE, shown ), HOME_CENTRE );
	}
	const Real ring = through( since, 0.0f, RING_TIME );
	if (hasLevelled && ring < 1.0f)
	{
		const Real reach = between( RING_FROM, RING_TO, settling( ring ) );
		EndScreenPages_light( "LightRing", around( board, CENTRE, MIDDLE, reach, reach ), WARM, 0.9f * ( 1.0f - ring ) );
	}
}

/// the light that carries a line's XP from its figure into the head of a bar
static void drawFlight( const OnlineBoard &board, const XpLine &line, Real lineMiddle, const ICoord2D &head, Real seconds, Color color )
{
	enum { STREAKS = 14, FROM = 1750, SPREAD = 110, SIZE = 34 };
	const ICoord2D from = board.at( FROM, lineMiddle, FROM, lineMiddle ).lo;
	for (Int i = 0; i < STREAKS; ++i)
	{
		// scattered by the golden ratio, so no two fly alike
		const Real lot = fmodf( i * 0.618f, 1.0f ), flown = through( seconds, line.at + 0.12f + lot * BAR_FILLS * 0.9f, LIGHT_FLIES );
		if (flown <= 0.0f || flown >= 1.0f)
			continue;
		const Real startX = from.x + homePx( SPREAD ) * ( lot - 0.5f ), bendX = between( startX, (Real)head.x, 0.25f ) + homePx( 420 ) * ( lot - 0.5f );
		const Real bendY = between( (Real)from.y, (Real)head.y, 0.35f ) - homePx( 90 ) + homePx( 170 ) * fmodf( i * 0.381f, 1.0f );
		const Real eased = flown * flown * ( 1.0f - 0.5f * flown ) + 0.5f * flown, rest = 1.0f - eased;
		const Int x = REAL_TO_INT( rest * rest * startX + 2.0f * eased * rest * bendX + eased * eased * head.x );
		const Int y = REAL_TO_INT( rest * rest * from.y + 2.0f * eased * rest * bendY + eased * eased * head.y ), reach = homePx( SIZE ) / 2;
		const IRegion2D at = { { x - reach, y - reach }, { x + reach, y + reach } };
		EndScreenPages_light( "LightSpot", at, color, 1.0f );
		homeDisc( x, y, max( homePx( 3 ), 1 ), faded( WHITE, 0.9f ) );
	}
}

static void drawLines( const OnlineBoard &board, const std::vector<XpLine> &lines, Real seconds )
{
	enum { LEFT = 800, RIGHT = 1840, FIRST = 246, APART = 82, UP = 48, TALL = 68, BAR = 5, PAD = 28, TEXT = 40, FIGURE = 54, SLIDE = 220, HEAD = 178, HEAD_TEXT = 30,
		TOTAL_BASE = 598, TOTAL_TEXT = 74 };
	static const Color GROUND = GameMakeColor( 20, 30, 96, 255 ), GREEN = GameMakeColor( 70, 110, 6, 255 );
	words( board, LEFT, HEAD, UIStyle::capitals( say( "GUI:OnlineXpEarned" ) ), HEAD_TEXT, faded( UIStyle::ACTIVE, through( seconds, 0.3f, 0.25f ) ) );
	Real hit = 0.0f;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const Real since = seconds - lines[ i ].at, shown = through( since, 0.0f, FADE_IN );
		if (shown <= 0.0f)
			continue;
		hit = max( hit, fading( since, LIGHT_FLIES + 0.5f * BAR_FILLS, 5.0f ) );
		const Real base = (Real)( FIRST + (Int)i * APART ), left = LEFT + SLIDE * ( 1.0f - settling( through( since, 0.0f, SLIDE_IN ) ) );
		const Color ink = lines[ i ].isReward ? UIStyle::ACTIVE : UIStyle::EDGE_LIT;
		homeFade( board.at( left, base - UP, RIGHT, base - UP + TALL ), REAL_TO_INT( 160 * shown ), REAL_TO_INT( 60 * shown ), TRUE, lines[ i ].isReward ? GREEN : GROUND );
		homeFill( board.at( left, base - UP, left + BAR, base - UP + TALL ), faded( ink, shown ) );
		homeFill( board.at( left, base - UP, RIGHT, base - UP + TALL ), faded( CYAN, 0.5f * fading( since, 0.0f, 5.0f ) ) );
		const Real wide = words( board, RIGHT - 24, base + 3, gain( lines[ i ].xp ), FIGURE, faded( ink, shown ), HOME_RIGHT );
		words( board, left + PAD, base, lines[ i ].words, TEXT, faded( UIStyle::INK, shown ), HOME_LEFT, RIGHT - 24 - wide - 20 - left - PAD );
	}
	const Real shown = through( seconds, LINE_FIRST, 0.3f );
	UnicodeString total = gain( gainedBy( lines, seconds, FALSE ) );
	total.concat( u" XP" );
	words( board, LEFT + PAD, TOTAL_BASE - 4, say( "GUI:ScoreTotal" ), TEXT, faded( UIStyle::INK, shown ) );
	words( board, RIGHT - 24, TOTAL_BASE, total, TOTAL_TEXT, faded( mixed( UIStyle::GOLD, WHITE, 0.6f * hit ), shown ), HOME_RIGHT );
}

static void drawSkinToCome( const OnlineBoard &board, const OnlineXp &xp, Real shown )
{
	enum { LEFT = 1496, TOP = 800, WIDE = 344, TALL = 124, PAD = 16, HEAD = 36, HEAD_TEXT = 24, NAME = 72, NAME_TEXT = 27, TO_GO = 106, TO_GO_TEXT = 25 };
	const OnlineMatchSkin skin = onlineMatchSkin( xp );
	const OnlinePassSkin *known = onlinePassSkin( skin.id );
	if (known == NULL || shown < 1.0f)
		return;
	const Real x = LEFT + TALL + PAD, room = WIDE - TALL - 2 * PAD;
	homeFill( board.at( LEFT, TOP, LEFT + WIDE, TOP + TALL ), GameMakeColor( 8, 11, 30, 216 ) );
	homeEdge( board.at( LEFT, TOP, LEFT + WIDE, TOP + TALL ), UIStyle::FRAME );
	const IRegion2D picture = board.at( LEFT, TOP, LEFT + TALL, TOP + TALL );
	onlinePassPicture( picture, skin.id );
	UIStyle::litEdge( picture, TankSkin_frame( skin.id ) );
	words( board, x, TOP + HEAD, say( skin.isNew ? "GUI:OnlineXpNewSkin" : "GUI:OnlinePassNextSkin" ), HEAD_TEXT, skin.isNew ? UIStyle::ACTIVE : UIStyle::MUTED,
		HOME_LEFT, room );
	words( board, x, TOP + NAME, say( known->label ), NAME_TEXT, WHITE, HOME_LEFT, room );
	words( board, x, TOP + TO_GO, skin.isNew ? say( known->unitLabel ) : sayCount( "GUI:OnlinePassToGo", skin.toGo ), TO_GO_TEXT, UIStyle::INK, HOME_LEFT, room );
}

/// a level's words over its bar, the bar, and the light that runs into it
static void drawLevel( const OnlineBoard &board, const std::vector<XpLine> &lines, const XpBar &bar, Bool isPass, Real seconds )
{
	enum { LEFT = 80, PROFILE_RIGHT = 1840, PROFILE_TOP = 700, PROFILE_FOOT = 746, PASS_RIGHT = 1436, PASS_TOP = 872, PASS_FOOT = 902, WORDS_UP = 18, TEXT = 34, GAP = 24,
		LINE_FIRST_MIDDLE = 230, LINES_APART = 82 };
	static const Color PROFILE_FROM = GameMakeColor( 27, 59, 255, 255 ), PROFILE_TO = GameMakeColor( 34, 216, 255, 255 );
	static const Color PASS_FROM = GameMakeColor( 79, 138, 0, 255 ), PASS_TO = GameMakeColor( 186, 255, 12, 255 );
	const Real right = isPass ? PASS_RIGHT : PROFILE_RIGHT, top = isPass ? PASS_TOP : PROFILE_TOP, foot = isPass ? PASS_FOOT : PROFILE_FOOT;
	const Color from = isPass ? PASS_FROM : PROFILE_FROM, to = isPass ? PASS_TO : PROFILE_TO;
	const Real shown = through( seconds, isPass ? 0.5f : 0.35f, 0.3f );
	const EndLevel now = EndSteps_levelAfter( bar.levelBefore, bar.intoBefore, gainedBy( lines, seconds, isPass ), bar.needs );
	const Real levelled = levelledAt( lines, bar, seconds, isPass ), light = levelled < 0.0f ? 0.0f : fading( seconds, levelled, 4.0f );
	const Real share = now.need > 0 ? min( (Real)now.into / now.need, 1.0f ) : 1.0f;

	Real hot = 0.0f;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const Real since = seconds - lines[ i ].at - LIGHT_FLIES;
		if (!isPass || !lines[ i ].isReward)
			hot = max( hot, through( since, -0.05f, 0.15f ) * ( 1.0f - through( since, BAR_FILLS - 0.1f, 0.35f ) ) );
	}
	const IRegion2D place = board.at( LEFT, top, right, foot );
	drawBar( place, share, from, to, shown, 0.9f * hot );
	homeFill( place, faded( WHITE, 0.7f * light ) );

	const Real figure = now.need > 0 ? words( board, right, top - WORDS_UP, sayPair( "GUI:OnlineXpOf", now.into, now.need ), TEXT, faded( UIStyle::INK, shown ), HOME_RIGHT ) : 0.0f;
	const Real wide = words( board, LEFT, top - WORDS_UP, say( isPass ? "GUI:OnlineTabPass" : "GUI:OnlineProfileLevel" ), TEXT, faded( WHITE, shown ) );
	const Real levelLeft = LEFT + wide + GAP, room = right - figure - GAP - levelLeft;
	if (isPass)
		words( board, levelLeft, top - WORDS_UP, sayNumber( "GUI:OnlineLevelValue", now.level ), TEXT, faded( UIStyle::ACTIVE, shown ), HOME_LEFT, room );
	else if (levelled >= 0.0f)
		words( board, levelLeft, top - WORDS_UP, sayPair( "GUI:OnlineLevelUp", bar.levelBefore, now.level ), TEXT, UIStyle::GOLD, HOME_LEFT, room );

	const ICoord2D head = { place.lo.x + REAL_TO_INT( ( place.hi.x - place.lo.x ) * share ), ( place.lo.y + place.hi.y ) / 2 };
	for (size_t i = 0; i < lines.size(); ++i)
		if (!isPass || !lines[ i ].isReward)
			drawFlight( board, lines[ i ], (Real)( LINE_FIRST_MIDDLE + (Int)i * LINES_APART ), head, seconds, lines[ i ].isReward || isPass ? PASS_TO : PROFILE_TO );
}

void EndScreenPages_drawXp( const OnlineBoard &still, const OnlineXp &xp, Real seconds )
{
	static const Real SHAKE = 14.0f, ACROSS = 47.0f, DOWN = 39.0f;
	const std::vector<XpLine> lines = xpLines( xp );
	const XpBar profile = profileBar( xp );
	const Real levelled = levelledAt( lines, profile, seconds, FALSE );
	OnlineBoard board = still;
	if (levelled >= 0.0f)
	{
		const Real across = shaking( seconds, levelled, SHAKE, ACROSS ), down = shaking( seconds, levelled, SHAKE, DOWN );
		board.zero = still.at( across, down, across, down );
	}
	const Int level = EndSteps_levelAfter( profile.levelBefore, profile.intoBefore, gainedBy( lines, seconds, FALSE ), profile.needs ).level;
	drawMedal( board, level, seconds, levelled );
	drawLines( board, lines, seconds );
	if (xp.season > 0)
	{
		drawLevel( board, lines, passBar( xp ), TRUE, seconds );
		drawSkinToCome( board, xp, through( seconds, 0.6f, 0.3f ) );
	}
	drawLevel( board, lines, profile, FALSE, seconds );
}

std::vector<ScreenCue> EndScreenPages_xpCues( const OnlineXp &xp )
{
	static const Real LONG_AFTER = 60.0f;
	const std::vector<XpLine> lines = xpLines( xp );
	std::vector<ScreenCue> cues;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		addCue( cues, lines[ i ].at, "EndScreenLine" );
		addCue( cues, lines[ i ].at + LIGHT_FLIES, "EndScreenFills" );
	}
	const Real levelled = levelledAt( lines, profileBar( xp ), min( LONG_AFTER, lines.empty() ? 0.0f : lines.back().at + LIGHT_FLIES + BAR_FILLS + 0.1f ), FALSE );
	if (levelled >= 0.0f)
		addCue( cues, levelled, "EndScreenLevel" );
	std::sort( cues.begin(), cues.end(), isEarlier );
	return cues;
}
