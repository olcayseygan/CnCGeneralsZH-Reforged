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
// The battle pass's skins, diamond, bars and the home's strip.  See OnlinePass.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/Image.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePass.h"
#include "GameClient/UIStyle.h"
#include "GameNetwork/Online/OnlineProfile.h"

/// the first season's ten, in the order of their levels
static const OnlinePassSkin PASS_SKINS[] = {
	{ 22, "OBJECT:Humvee", "SKIN:DustDevil" },
	{ 23, "OBJECT:GattlingTank", "SKIN:Tiger" },
	{ 24, "OBJECT:QuadCannon", "SKIN:Scrapyard" },
	{ 25, "OBJECT:Raptor", "SKIN:Aggressor" },
	{ 26, "OBJECT:Paladin", "SKIN:Ivory" },
	{ 27, "OBJECT:ScudLauncher", "SKIN:Viper" },
	{ 28, "OBJECT:Comanche", "SKIN:Shark" },
	{ 29, "OBJECT:MIG", "SKIN:Ember" },
	{ 30, "OBJECT:RocketBuggy", "SKIN:Warpaint" },
	{ 31, "OBJECT:Overlord", "SKIN:Dragon" },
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

Bool onlinePassStrip( GameWindow *pane, const IRegion2D &at )
{
	enum { DIAMOND_CENTRE = 42, DIAMOND_REACH = 32, TEXT_LEFT = 84, TEXT_RIGHT = 288 };
	OnlinePass pass;
	OnlineGetPass( pass );
	if (!OnlineLevelsAvailable() || pass.levels == 0)
		return FALSE;
	homeBox( at );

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
