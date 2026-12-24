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

// FILE: OnlinePass.cpp ///////////////////////////////////////////////////////////////////////////
//
// The battle pass's skins, diamond, bars, the home's strip and the end screen's.  See OnlinePass.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GlobalData.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/Image.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePass.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/TankSkin.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameNetwork/Online/OnlineProfile.h"
#include "GameNetwork/Online/OnlineQueues.h"

using namespace OnlineWords;

/// the first season's ten, in the order of their levels
static const OnlinePassSkin PASS_SKINS[] = {
	{ 22, "AmericaVehicleHumvee", "OBJECT:Humvee", "SKIN:DustDevil", FALSE },
	{ 23, "ChinaTankGattling", "OBJECT:GattlingTank", "SKIN:Tiger", FALSE },
	{ 24, "GLAVehicleQuadCannon", "OBJECT:QuadCannon", "SKIN:Scrapyard", FALSE },
	{ 25, "AmericaJetRaptor", "OBJECT:Raptor", "SKIN:Aggressor", FALSE },
	{ 26, "AmericaTankPaladin", "OBJECT:Paladin", "SKIN:Ivory", FALSE },
	{ 27, "GLAVehicleScudLauncher", "OBJECT:ScudLauncher", "SKIN:Viper", FALSE },
	{ 28, "AmericaVehicleComanche", "OBJECT:Comanche", "SKIN:Shark", FALSE },
	{ 29, "ChinaJetMIG", "OBJECT:MIG", "SKIN:Ember", FALSE },
	{ 30, "GLAVehicleRocketBuggy", "OBJECT:RocketBuggy", "SKIN:Warpaint", FALSE },
	{ 31, "ChinaTankOverlord", "OBJECT:Overlord", "SKIN:Dragon", TRUE },
};

const OnlinePassSkin *onlinePassSkin( Int id )
{
	for (size_t i = 0; i < ARRAY_SIZE( PASS_SKINS ); ++i)
		if (PASS_SKINS[ i ].id == id)
			return &PASS_SKINS[ i ];
	return NULL;
}

Int onlinePassNextSkin( const OnlinePass &pass )
{
	const Int count = (Int)min( pass.skinLevels.size(), pass.skinIds.size() );
	for (Int i = 0; i < count; ++i)
		if (pass.skinLevels[ i ] > pass.level)
			return i;
	return count - 1;
}

UnicodeString onlinePassSeasonName( const AsciiString name[ 2 ] )
{
	return OnlineNickText( name[ TheGlobalData->m_textLanguage == TEXT_LANGUAGE_TURKISH ? 1 : 0 ] );
}

void onlinePassPicture( const IRegion2D &at, Int skin )
{
	static const Real MARGIN = 0.94f;		// the outline stays off the picture's edge
	homeFill( at, GameMakeColor( 97, 117, 145, 255 ) );
	AsciiString name;
	name.format( "ReforgedPassSkin%d", skin );
	const Image *image = TheMappedImageCollection->findImageByName( name );
	if (image == NULL)
		return;
	const Real wide = (Real)( at.hi.x - at.lo.x ), tall = (Real)( at.hi.y - at.lo.y );
	const Real scale = MARGIN * min( wide / image->getImageWidth(), tall / image->getImageHeight() );
	const Int width = REAL_TO_INT( image->getImageWidth() * scale ), height = REAL_TO_INT( image->getImageHeight() * scale );
	const Int left = ( at.lo.x + at.hi.x - width ) / 2, top = ( at.lo.y + at.hi.y - height ) / 2;
	TheDisplay->drawImage( image, left, top, left + width, top + height );
}

void onlineLevelPlate( const IRegion2D &at, Int level, Int text1080 )
{
	homeFill( at, GameMakeColor( 0, 0, 0, 255 ) );
	homeEdge( at, UIStyle::EDGE_LIT );
	UnicodeString words;
	words.format( u"%d", level );
	homeWords( words, homeFont( text1080, TRUE ), ( at.lo.x + at.hi.x ) / 2, ( at.lo.y + at.hi.y ) / 2, UIStyle::INK, HOME_CENTRE, at.hi.x - at.lo.x );
}

void onlineDiamond( Int centre, Int middle, Int reach, Color fill, Color edge, Real stroke )
{
	for (Int row = -reach; row <= reach; ++row)
	{
		const Int half = reach - abs( row );
		TheDisplay->drawFillRect( centre - half, middle + row, 2 * half + 1, 1, fill );
	}
	const ICoord2D corners[] = { { centre, middle - reach }, { centre + reach, middle }, { centre, middle + reach }, { centre - reach, middle } };
	for (size_t i = 0; i < ARRAY_SIZE( corners ); ++i)
	{
		const ICoord2D &from = corners[ i ], &to = corners[ ( i + 1 ) % ARRAY_SIZE( corners ) ];
		TheDisplay->drawLine( from.x, from.y, to.x, to.y, stroke, edge );
	}
}

void onlineXpBar( const IRegion2D &at, Int into, Int need )
{
	IRegion2D filled = at;
	if (need > 0)
		filled.hi.x = at.lo.x + ( at.hi.x - at.lo.x ) * min( max( into, 0 ), need ) / need;
	homeFill( at, UIStyle::FRAME );
	homeFill( filled, UIStyle::EDGE_LIT );
}

static void openPage( Int )
{
	onlineHeadPress( UIStyle::ONLINE_TAB_PASS );
}

Bool onlinePassStrip( GameWindow *pane, const IRegion2D &at )
{
	enum { DIAMOND_CENTRE = 42, DIAMOND_REACH = 32, TEXT_LEFT = 84, TEXT_RIGHT = 288 };
	OnlinePass pass;
	OnlineGetPass( pass );
	if (!OnlineLevelsAvailable() || pass.season <= 0)		// an older server, no answer yet, or no season so far
		return FALSE;
	homeBox( at );
	homeCell( pane, at, openPage );
	if (homeHovered( pane, at ))
		homeEdge( at, UIStyle::EDGE_LIT );

	const IRegion2D middle = homeIn( at, DIAMOND_CENTRE, ONLINE_PASS_STRIP_TALL / 2, 0, 0 );
	onlineDiamond( middle.lo.x, middle.lo.y, homePx( (Real)DIAMOND_REACH ), GameMakeColor( 0, 0, 0, 215 ), UIStyle::EDGE_LIT,
		(Real)homePx( 2.2f ) );
	UnicodeString words;
	words.format( u"%d", pass.level );
	homeWords( words, homeFont( UIStyle::MENU_TEXT_KEY, TRUE ), middle.lo.x, middle.lo.y, UIStyle::INK, HOME_CENTRE );

	const IRegion2D text = homeIn( at, TEXT_LEFT, 0, TEXT_RIGHT, 0 );
	const Int room = text.hi.x - text.lo.x, gap = homePx( 8.0f );
	homeCapitals( TheGameText->fetch( "GUI:OnlineTabPass" ), text.lo.x, homeIn( at, 0, 18, 0, 0 ).lo.y, UIStyle::ACTIVE, HOME_LEFT, room );
	onlineXpBar( homeIn( at, TEXT_LEFT, 32, TEXT_RIGHT, 38 ), pass.into, pass.level < pass.levels ? pass.need : 0 );

	const Int seasonMiddle = homeIn( at, 0, 54, 0, 0 ).lo.y;
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	Int xpWide = 0;
	if (pass.level < pass.levels)
	{
		words.format( TheGameText->fetch( "GUI:OnlineXpOf" ), pass.into, pass.need );
		xpWide = homeWords( words, hint, text.hi.x, seasonMiddle, UIStyle::MUTED, HOME_RIGHT ) + gap;
	}
	words.format( TheGameText->fetch( pass.running ? "GUI:OnlinePassSeason" : "GUI:OnlinePassSeasonOver" ), pass.season );
	homeWords( words, hint, text.lo.x, seasonMiddle, UIStyle::INK, HOME_LEFT, room - xpWide );

	const Int next = onlinePassNextSkin( pass );
	if (next < 0)
		return TRUE;
	if (const OnlinePassSkin *skin = onlinePassSkin( pass.skinIds[ next ] ))
	{
		words = TheGameText->fetch( skin->unitLabel );
		words.concat( u"  " );
		words.concat( TheGameText->fetch( skin->label ) );
		homeWords( words, homeFont( UIStyle::MENU_TEXT_HINT, TRUE ), text.lo.x, homeIn( at, 0, 82, 0, 0 ).lo.y, UIStyle::INK, HOME_LEFT, room );
	}
	const IRegion2D picture = homeIn( at, 300, 6, 392, 94 );
	onlinePassPicture( picture, pass.skinIds[ next ] );
	IRegion2D foot = picture;
	foot.lo.y = homeIn( at, 0, 64, 0, 0 ).lo.y;
	homeFade( foot, 0, 235, FALSE );
	words.format( TheGameText->fetch( "GUI:OnlineLevelValue" ), pass.skinLevels[ next ] );
	homeWords( words, homeFont( UIStyle::MENU_TEXT_LABEL, TRUE ), ( picture.lo.x + picture.hi.x ) / 2, homeIn( at, 0, 84, 0, 0 ).lo.y, UIStyle::INK,
		HOME_CENTRE, picture.hi.x - picture.lo.x - gap );
	if (pass.skinLevels[ next ] <= pass.level)
		homeMark( homeIn( at, 372, 8, 390, 26 ), HOME_MARK_YES, UIStyle::ACTIVE );
	homeEdge( picture, UIStyle::FRAME );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// The end screen's.
//-------------------------------------------------------------------------------------------------

/// one of the two bars a match fills
struct LevelGain
{
	const char *name;
	Int before, intoBefore;
	Int level, into, need;

	Bool isUp( void ) const { return level > before; }
};

static void drawGain( const OnlineBoard &board, const LevelGain &gained, Real left, Real right, Real middle, Bool hasWords )
{
	enum { BAR_DOWN = 15, BAR_TALL = 8, WORDS_DOWN = 38, GAP = 8, WAS_THERE = 120 };
	const Bool isFull = gained.need <= 0;
	const Real figure = isFull ? 0.0f : board.words( right, middle, sayPair( "GUI:OnlineXpOf", gained.into, gained.need ), TEXT_HINT, UIStyle::INK, FALSE,
		HOME_RIGHT ) + GAP;
	board.capitals( left, middle, say( gained.name ), UIStyle::MUTED, HOME_LEFT, right - left - figure );
	const Real top = middle + BAR_DOWN, foot = top + BAR_TALL, wide = right - left;
	const Real now = isFull ? right : left + wide * gained.into / gained.need;
	const Real was = isFull ? right : gained.isUp() ? left : left + wide * min( gained.intoBefore, gained.into ) / gained.need;
	homeFill( board.at( left, top, right, foot ), UIStyle::FRAME );
	homeFill( board.at( left, top, was, foot ), UIStyle::withAlpha( UIStyle::EDGE_LIT, WAS_THERE ) );
	const IRegion2D lit = board.at( was, top, now, foot );
	if (lit.hi.x > lit.lo.x)
		UIStyle::litLine( lit.lo.x, lit.lo.y, lit.hi.x - lit.lo.x, lit.hi.y - lit.lo.y, UIStyle::EDGE_LIT );
	if (hasWords)
		board.words( left, middle + WORDS_DOWN, gained.isUp() ? sayPair( "GUI:OnlineLevelUp", gained.before, gained.level )
			: sayNumber( "GUI:OnlineLevelValue", gained.level ), TEXT_HINT, gained.isUp() ? UIStyle::EDGE_LIT : UIStyle::INK, TRUE, HOME_LEFT, wide );
}

static void drawPlate( const OnlineBoard &board, Real centre, Real middle, Real wide, Real tall, Int level )
{
	onlineLevelPlate( board.at( centre - wide / 2, middle - tall / 2, centre + wide / 2, middle + tall / 2 ), level, tall > 40 ? TEXT_FIGURE : TEXT_BODY );
}

static void drawPassLevel( const OnlineBoard &board, Real centre, Real middle, Real reach, Int level )
{
	const ICoord2D at = board.at( centre, middle, 0, 0 ).lo;
	onlineDiamond( at.x, at.y, homePx( reach ), UIStyle::withAlpha( BLACK, 215 ), UIStyle::EDGE_LIT, (Real)homePx( 2.2f ) );
	board.words( centre, middle, number( level ), reach > 25 ? TEXT_KEY : TEXT_HINT, UIStyle::INK, TRUE, HOME_CENTRE );
}

/// the skin of the pass's in the place of whatever its unit wore
static void wearSkin( Int id )
{
	enum { LOADOUT_BITS = 64 };
	AsciiString unit, otherUnit, unitLabel, label;
	if (!TankSkin_describe( id, unit, unitLabel, label ))
		return;
	SkinLoadout wear = TankSkin_localLoadout() | (SkinLoadout)1 << id;
	for (Int other = 1; other < LOADOUT_BITS; ++other)
		if (other != id && TankSkin_describe( other, otherUnit, unitLabel, label ) && otherUnit == unit)
			wear &= ~( (SkinLoadout)1 << other );
	OnlineSaveSkins( wear );
}

/// the skin this match opened, else the next one with the levels to it; -1 for a pass without any
struct StripSkin
{
	Int id;
	Bool isNew;
	Int toGo;
};

/// between two seasons a match fills the profile's level alone, and the pass figures of its answer are all 0
static Bool fedPass( const OnlineXp &xp )
{
	return xp.season > 0;
}

static StripSkin stripSkin( const OnlineXp &xp )
{
	StripSkin skin = { -1, !xp.skins.empty(), 0 };
	if (!fedPass( xp ))
		return skin;
	if (skin.isNew)
	{
		skin.id = xp.skins.back();
		return skin;
	}
	OnlinePass pass;
	OnlineGetPass( pass );
	const Int next = onlinePassNextSkin( pass );
	if (next < 0 || pass.skinLevels[ next ] <= xp.pass)
		return skin;
	skin.id = pass.skinIds[ next ];
	skin.toGo = pass.skinLevels[ next ] - xp.pass;
	return skin;
}

static void drawStripSkin( const OnlineBoard &board, const StripSkin &skin, Real left, Real right, Real foot )
{
	enum { PAD = 14, PICTURE = 150, WORDS_ROOM = 116, HEAD = 20, UNIT = 52, NAME = 80, TO_GO = 104, KEY_WIDE = 108, KEY_UP = 50, KEY_TALL = 34 };
	const OnlinePassSkin *known = onlinePassSkin( skin.id );
	if (known == NULL)
		return;
	board.head( left, HEAD, skin.isNew ? "GUI:OnlineXpNewSkin" : "GUI:OnlinePassNextSkin", WORDS_ROOM );
	board.words( left, UNIT, say( known->unitLabel ), TEXT_FIGURE, UIStyle::INK, TRUE, HOME_LEFT, WORDS_ROOM );
	board.words( left, NAME, say( known->label ), TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, WORDS_ROOM );
	AsciiString unit, unitLabel, label;
	if (!skin.isNew)
		board.words( left, TO_GO, sayCount( "GUI:OnlinePassToGo", skin.toGo ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_LEFT, WORDS_ROOM );
	else if (TankSkin_describe( skin.id, unit, unitLabel, label ))
		homeKey( board.pane, board.at( left, foot - KEY_UP, left + KEY_WIDE, foot - KEY_UP + KEY_TALL ), say( "GUI:OnlineSkinsWear" ), wearSkin, skin.id,
			( TankSkin_localLoadout() & (SkinLoadout)1 << skin.id ) == 0 );
	const IRegion2D picture = board.at( right - PAD - PICTURE, PAD, right - PAD, foot - PAD );
	onlinePassPicture( picture, skin.id );
	if (skin.isNew)
		UIStyle::litEdge( picture, UIStyle::EDGE_LIT );
	else
		homeEdge( picture, UIStyle::FRAME );
}

static void drawWholeStrip( const OnlineBoard &board, const OnlineXp &xp, const LevelGain &profile, const LevelGain &pass, const StripSkin &skin,
	Real right, Real foot )
{
	enum { PAD = 14, LEFT = 16, PARTS_END = 252, FIRST_RULE = 270, BADGE = 320, BAR_LEFT = 366, BAR_RIGHT = 640, SECOND_RULE = 658, SKIN_LEFT = 676,
		HEAD = 20, TOTAL = 58, FIRST_PART = 98, PART = 23, TIGHT_FIRST_PART = 92, TIGHT_PART = 19, PARTS_ROOMY = 3,
		PROFILE_ROW = 26, PROFILE_ROW_ALONE = 65, BADGE_DOWN = 19 };
	const struct { UnicodeString words; Int xp; } parts[] = { { sayNumber( "GUI:OnlineXpMinutes", xp.minutes ), xp.minutesXp },
		{ say( "GUI:OnlineXpWin" ), xp.winXp }, { say( "GUI:OnlineXpFirstWin" ), xp.firstWinXp }, { say( "GUI:OnlineTabPass" ), xp.rewardXp } };
	board.head( LEFT, HEAD, "GUI:OnlineXpEarned", PARTS_END - LEFT );
	board.words( LEFT, TOTAL, gain( xp.gained ), TEXT_TITLE, UIStyle::INK, TRUE );
	Int shown = 0;
	for (size_t i = 0; i < ARRAY_SIZE( parts ); ++i)
		shown += parts[ i ].xp > 0;
	Real middle = shown > PARTS_ROOMY ? TIGHT_FIRST_PART : FIRST_PART;
	for (size_t i = 0; i < ARRAY_SIZE( parts ); ++i)
	{
		if (parts[ i ].xp <= 0)
			continue;
		const Real figure = board.words( PARTS_END, middle, gain( parts[ i ].xp ), TEXT_HINT, UIStyle::INK, TRUE, HOME_RIGHT );
		board.words( LEFT, middle, parts[ i ].words, TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, PARTS_END - LEFT - figure - 8 );
		middle += shown > PARTS_ROOMY ? TIGHT_PART : PART;
	}
	board.down( FIRST_RULE, PAD, foot - PAD );
	const Real profileRow = fedPass( xp ) ? PROFILE_ROW : PROFILE_ROW_ALONE;
	drawPlate( board, BADGE, profileRow + BADGE_DOWN, 56, 46, xp.level );
	drawGain( board, profile, BAR_LEFT, BAR_RIGHT, profileRow, TRUE );
	if (fedPass( xp ))
	{
		drawPassLevel( board, BADGE, 122, 32, xp.pass );
		drawGain( board, pass, BAR_LEFT, BAR_RIGHT, 104, TRUE );
	}
	if (skin.id < 0)
		return;
	board.down( SECOND_RULE, PAD, foot - PAD );
	drawStripSkin( board, skin, SKIN_LEFT, right, foot );
}

/// one line over the keys, two on a phone: the total and the skin over the levels
static void drawLowStrip( const OnlineBoard &board, const OnlineXp &xp, const LevelGain &profile, const LevelGain &pass, const StripSkin &skin,
	Real right, Real foot )
{
	enum { PAD = 16, TWO_LINES = 70, TOTAL_WIDE = 130, SKIN_WIDE = 236, BADGE_ROOM = 54, BADGE_HALF = 20, GAP = 20, PLATE_WIDE = 40, PLATE_TALL = 32 };
	const Bool isTwo = foot >= TWO_LINES;
	const Real upper = isTwo ? 19 : foot / 2, lower = isTwo ? foot - 21 : foot / 2;
	UnicodeString total = gain( xp.gained );
	total.concat( u" XP" );
	board.words( PAD, upper, total, TEXT_FIGURE, UIStyle::INK, TRUE, HOME_LEFT, TOTAL_WIDE );
	if (const OnlinePassSkin *known = onlinePassSkin( skin.id ))
		board.words( right - PAD, upper, homeJoined( say( known->unitLabel ), skin.isNew ? say( known->label ) : sayCount( "GUI:OnlinePassToGo", skin.toGo ) ),
			TEXT_HINT, skin.isNew ? UIStyle::EDGE_LIT : UIStyle::MUTED, skin.isNew, HOME_RIGHT, isTwo ? right - 2 * PAD - TOTAL_WIDE : SKIN_WIDE );
	const Real left = isTwo ? PAD : PAD + TOTAL_WIDE, end = isTwo ? right - PAD : right - PAD - SKIN_WIDE - GAP;
	const Real each = fedPass( xp ) ? ( end - left - GAP ) / 2 : end - left, second = left + each + GAP;
	drawPlate( board, left + BADGE_HALF, lower, PLATE_WIDE, PLATE_TALL, xp.level );
	drawGain( board, profile, left + BADGE_ROOM, left + each, lower - 9, FALSE );
	if (!fedPass( xp ))
		return;
	drawPassLevel( board, second + BADGE_HALF, lower, BADGE_HALF, xp.pass );
	drawGain( board, pass, second + BADGE_ROOM, end, lower - 9, FALSE );
}

void onlineXpStrip( GameWindow *pane, Real touchUnit )
{
	enum { WHOLE_TALL = 160, GROUND = 120 };
	homeStandOn( TRUE, 1.0f );
	if (TouchUI_enabled())
		homeStandOn( TRUE, touchUnit * homeUnits( 1 ) );
	OnlineBoard board;
	board.pane = pane;
	board.zero = board.sight = homePaneBegin( pane );
	OnlineXp xp;
	OnlineGetXp( xp );
	const LevelGain profile = { "GUI:OnlineProfileLevel", xp.levelBefore, xp.intoBefore, xp.level, xp.into, xp.need };
	const LevelGain pass = { "GUI:OnlineTabPass", xp.passBefore, xp.passIntoBefore, xp.pass, xp.passInto, xp.passNeed };
	const StripSkin skin = stripSkin( xp );
	const Real right = homeUnits( board.sight.hi.x - board.sight.lo.x ), foot = homeUnits( board.sight.hi.y - board.sight.lo.y );
	homeFill( board.sight, UIStyle::withAlpha( BLACK, GROUND ) );
	homeEdge( board.sight, UIStyle::FRAME );
	if (foot >= WHOLE_TALL)
		drawWholeStrip( board, xp, profile, pass, skin, right, foot );
	else
		drawLowStrip( board, xp, profile, pass, skin, right, foot );
	homeStandOn( FALSE );
}
