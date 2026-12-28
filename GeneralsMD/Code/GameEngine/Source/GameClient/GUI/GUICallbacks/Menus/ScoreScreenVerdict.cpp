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

// FILE: ScoreScreenVerdict.cpp ///////////////////////////////////////////////////////////////////
//
// The end screen's opening (ScoreScreenVerdict.h).  ScoreScreenGraphs.cpp words the verdict and opens
// it over its own panel; ScoreScreenUpdate runs its clock.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Lib/ArabicText.h"
#include "GameClient/Color.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/EndScreenLayout.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/ScoreScreenVerdict.h"
#include "GameClient/UIStyle.h"

#include <algorithm>
#include <vector>

// the opening in seconds
static const Real PICTURE_IN = 0.3f;
static const Real FRAME_FROM = 0.1f;
static const Real FRAME_IN = 0.6f;
static const Real WORD_FROM = 0.35f;
static const Real WORD_IN = 0.35f;
static const Real FLASH_FROM = 0.5f;
static const Real FLASH_OUT = 0.35f;
static const Real LEAVES_FROM = 2.0f;
static const Real LEAVES_IN = 0.4f;

// where the photograph stands inside retail's 800x600 picture, its blue frame and grid left out
static const Real PHOTO_LEFT = 38.0f / 800.0f;
static const Real PHOTO_TOP = 32.0f / 600.0f;
static const Real PHOTO_RIGHT = 766.0f / 800.0f;
static const Real PHOTO_BOTTOM = 544.0f / 600.0f;

// the band and its letters, at 1080
static const Real BAND_MIDDLE = 756.0f;
static const Real BAND_HEIGHT = 270.0f;
static const Real BAND_LEFT = 60.0f;
static const Real BAND_RIGHT = 1860.0f;
static const Int BAND_FADE_STEPS = 32;
static const Real BAND_FADE = 0.3f;						///< the share of its width each end fades over
static const Int BAND_ALPHA = 224;
static const Int LETTER_SIZE = 200;
static const Int LARGEST_LETTER = 330;				///< pixels: a larger glyph outgrows the font's buffer (CHAR_BUFFER_LEN)
static const Real SPACING = 0.14f;						///< between letters, as a share of their size
static const Real SPACING_WIDE = 0.6f;				///< and before they close up
static const Int METAL_STRIPS = 40;
static const Real METAL_TOP = 0.2f;						///< the capitals' top and foot, as shares of the line's height
static const Real METAL_FOOT = 0.82f;
static const Int GLOW_ALPHA = 26;
static const Int GLOW_RINGS = 3;
static const Real GLOW_STEP = 3.0f;						///< from one ring of the glow to the next, at 1080
static const Int FLASH_ALPHA = 90;
static const Real FRAME_WIDTH = 3.0f;
static const Real BAND_EDGE = 2.0f;

struct VerdictColors
{
	RGBColor top;				///< the letters' upper edge
	RGBColor foot;			///< and their lower one
	RGBColor line;			///< the frame, the band's edges and the light
};

static const VerdictColors WON_COLORS = { { 1.0f, 0.96f, 0.76f }, { 0.86f, 0.58f, 0.15f }, { 0.93f, 0.62f, 0.18f } };
static const VerdictColors LOST_COLORS = { { 1.0f, 0.78f, 0.70f }, { 0.68f, 0.09f, 0.06f }, { 0.78f, 0.17f, 0.12f } };
static const RGBColor BAND_COLOR = { 0.03f, 0.04f, 0.09f };

static GameWindow *s_pane = NULL;
static std::vector< DisplayString * > s_letters;
static const Image *s_photograph = NULL;
static const VerdictColors *s_colors = &WON_COLORS;
static Bool s_started = FALSE;
static Bool s_isHeld = FALSE;									///< it stands until it is closed
static UnsignedInt s_startedAt = 0;						///< timeGetTime

VerdictMoment ScoreScreenVerdict_at( Real seconds )
{
	using namespace UIStyle;
	VerdictMoment now;
	now.picture = through( seconds, 0.0f, PICTURE_IN );
	now.frame = settling( through( seconds, FRAME_FROM, FRAME_IN ) );
	now.word = settling( through( seconds, WORD_FROM, WORD_IN ) );
	now.flash = seconds < FLASH_FROM ? 0.0f : 1.0f - through( seconds, FLASH_FROM, FLASH_OUT );
	now.shown = 1.0f - through( seconds, LEAVES_FROM, LEAVES_IN );
	return now;
}

Real ScoreScreenVerdict_skipped( Real seconds )
{
	return max( seconds, LEAVES_FROM );
}

static Color inked( const RGBColor &color, Int alpha )
{
	return UIStyle::withAlpha( color.getAsInt(), alpha );
}

static RGBColor between( const RGBColor &from, const RGBColor &to, Real share )
{
	RGBColor mixed;
	mixed.red = from.red + ( to.red - from.red ) * share;
	mixed.green = from.green + ( to.green - from.green ) * share;
	mixed.blue = from.blue + ( to.blue - from.blue ) * share;
	return mixed;
}

void ScoreScreenVerdict_drawPhotograph( const Image *photograph, const IRegion2D &box, Int alpha )
{
	const Real imageWidth = (Real)photograph->getImageWidth();
	const Real imageHeight = (Real)photograph->getImageHeight();
	const Real scale = max( ( box.hi.x - box.lo.x ) / ( imageWidth * ( PHOTO_RIGHT - PHOTO_LEFT ) ),
		( box.hi.y - box.lo.y ) / ( imageHeight * ( PHOTO_BOTTOM - PHOTO_TOP ) ) );
	const Real width = imageWidth * scale;
	const Real height = imageHeight * scale;
	const Int left = REAL_TO_INT( ( box.lo.x + box.hi.x - width * ( PHOTO_LEFT + PHOTO_RIGHT ) ) / 2 );
	const Int top = REAL_TO_INT( ( box.lo.y + box.hi.y - height * ( PHOTO_TOP + PHOTO_BOTTOM ) ) / 2 );

	IRegion2D clip = box;
	TheDisplay->setClipRegion( &clip );
	TheDisplay->drawImage( photograph, left, top, left + REAL_TO_INT( width ), top + REAL_TO_INT( height ), GameMakeColor( 255, 255, 255, alpha ) );
	TheDisplay->enableClipping( FALSE );
}

/** The frame's four sides, each grown from its middle. */
static void drawFrame( Real grown, Int alpha )
{
	const IRegion2D frame = UIStyle::boardRect( EndScreen::PANEL_LEFT, EndScreen::PANEL_TOP, EndScreen::PANEL_RIGHT, EndScreen::PANEL_BOTTOM );
	const Color color = inked( s_colors->line, alpha );
	const Int thick = max( 1, UIStyle::px( FRAME_WIDTH ) );
	const Int wide = REAL_TO_INT( ( frame.hi.x - frame.lo.x ) * grown );
	const Int tall = REAL_TO_INT( ( frame.hi.y - frame.lo.y ) * grown );
	const Int x = ( frame.lo.x + frame.hi.x - wide ) / 2;
	const Int y = ( frame.lo.y + frame.hi.y - tall ) / 2;
	TheDisplay->drawFillRect( x, frame.lo.y, wide, thick, color );
	TheDisplay->drawFillRect( x, frame.hi.y - thick, wide, thick, color );
	TheDisplay->drawFillRect( frame.lo.x, y, thick, tall, color );
	TheDisplay->drawFillRect( frame.hi.x - thick, y, thick, tall, color );
}

/** A bar across the band's width that fades out at both ends. */
static void drawFadingBar( Int top, Int height, const RGBColor &color, Int alpha )
{
	const Int left = UIStyle::boardX( BAND_LEFT );
	const Int right = UIStyle::boardX( BAND_RIGHT );
	const Int fade = REAL_TO_INT( ( right - left ) * BAND_FADE );
	for( Int step = 0; step < BAND_FADE_STEPS; step++ )
	{
		const Int from = fade * step / BAND_FADE_STEPS;
		const Int to = fade * ( step + 1 ) / BAND_FADE_STEPS;
		const Color faint = inked( color, alpha * ( step + 1 ) / ( BAND_FADE_STEPS + 1 ) );
		TheDisplay->drawFillRect( left + from, top, to - from, height, faint );
		TheDisplay->drawFillRect( right - to, top, to - from, height, faint );
	}
	TheDisplay->drawFillRect( left + fade, top, right - left - 2 * fade, height, inked( color, alpha ) );
}

static void drawLetters( Int x, Int y, Int spacing, const IRegion2D &clip, Color color, Color shadow )
{
	IRegion2D region = clip;
	for( size_t each = 0; each < s_letters.size(); each++ )
	{
		s_letters[ each ]->setClipRegion( &region );
		s_letters[ each ]->draw( x, y, color, shadow );
		x += s_letters[ each ]->getWidth() + spacing;
	}
}

static void drawWord( Real arrived, Int alpha )
{
	const Int bandHeight = UIStyle::px( BAND_HEIGHT );
	const Int middle = UIStyle::boardY( BAND_MIDDLE );
	const Int edge = max( 1, UIStyle::px( BAND_EDGE ) );
	drawFadingBar( middle - bandHeight / 2, bandHeight, BAND_COLOR, alpha * BAND_ALPHA / 255 );
	drawFadingBar( middle - bandHeight / 2, edge, s_colors->line, alpha );
	drawFadingBar( middle + bandHeight / 2 - edge, edge, s_colors->line, alpha );
	if( s_letters.empty() )
		return;

	Int width = 0, height = 0;
	for( size_t each = 0; each < s_letters.size(); each++ )
	{
		Int letterWidth;
		s_letters[ each ]->getSize( &letterWidth, &height );
		width += letterWidth;
	}
	const Int spacing = REAL_TO_INT( height * ( SPACING_WIDE + ( SPACING - SPACING_WIDE ) * arrived ) );
	width += spacing * ( (Int)s_letters.size() - 1 );
	const Int x = ( UIStyle::boardX( BAND_LEFT ) + UIStyle::boardX( BAND_RIGHT ) - width ) / 2;
	const Int y = middle - height / 2;

	IRegion2D strip;
	strip.lo.x = 0;
	strip.hi.x = TheDisplay->getWidth();
	strip.lo.y = 0;
	strip.hi.y = TheDisplay->getHeight();
	const Color none = GameMakeColor( 0, 0, 0, 0 );
	const Color glow = inked( s_colors->line, alpha * GLOW_ALPHA / 255 );
	for( Int ring = 1; ring <= GLOW_RINGS; ring++ )
	{
		const Int reach = UIStyle::px( GLOW_STEP * ring );
		for( Int across : { -reach, reach } )
			for( Int down : { -reach, reach } )
				drawLetters( x + across, y + down, spacing, strip, glow, none );
	}

	// the metal: one color a strip, the first and last reaching past the capitals for an accent or a tail
	const Color shadow = GameMakeColor( 0, 0, 0, alpha / 2 );
	const Int metalTop = y + REAL_TO_INT( height * METAL_TOP );
	const Int metalHeight = REAL_TO_INT( height * ( METAL_FOOT - METAL_TOP ) );
	for( Int each = 0; each < METAL_STRIPS; each++ )
	{
		strip.lo.y = each == 0 ? 0 : metalTop + metalHeight * each / METAL_STRIPS;
		strip.hi.y = each + 1 == METAL_STRIPS ? TheDisplay->getHeight() : metalTop + metalHeight * ( each + 1 ) / METAL_STRIPS;
		const RGBColor color = between( s_colors->top, s_colors->foot, (Real)each / ( METAL_STRIPS - 1 ) );
		drawLetters( x, y, spacing, strip, inked( color, alpha ), shadow );
	}
}

static Real secondsShown( void )
{
	return ( timeGetTime() - s_startedAt ) / 1000.0f;
}

static void drawOpening( GameWindow *, WinInstanceData * )
{
	const Real seconds = s_started ? secondsShown() : 0.0f;
	const VerdictMoment now = ScoreScreenVerdict_at( s_isHeld ? min( seconds, LEAVES_FROM ) : seconds );
	const Int alpha = REAL_TO_INT( 255 * now.shown );
	IRegion2D screen;
	screen.lo.x = screen.lo.y = 0;
	screen.hi.x = TheDisplay->getWidth();
	screen.hi.y = TheDisplay->getHeight();
	TheDisplay->drawFillRect( 0, 0, screen.hi.x, screen.hi.y, GameMakeColor( 0, 0, 0, alpha ) );
	if( s_photograph )
		ScoreScreenVerdict_drawPhotograph( s_photograph, screen, REAL_TO_INT( alpha * now.picture ) );
	drawFrame( now.frame, alpha );
	drawWord( now.word, REAL_TO_INT( alpha * now.word ) );
	TheDisplay->drawFillRect( 0, 0, screen.hi.x, screen.hi.y, inked( s_colors->line, REAL_TO_INT( FLASH_ALPHA * now.flash * now.shown ) ) );
}

void ScoreScreenVerdict_drawWord( Real shown )
{
	const Int alpha = REAL_TO_INT( 255 * shown );
	drawFrame( 1.0f, alpha );
	drawWord( 1.0f, alpha );
}

void ScoreScreenVerdict_hold( void )
{
	s_isHeld = s_pane != NULL;
}

Bool ScoreScreenVerdict_isOver( void )
{
	return s_pane == NULL || ( s_started && secondsShown() >= LEAVES_FROM );
}

Bool ScoreScreenVerdict_skip( void )
{
	if( s_pane == NULL )
		return FALSE;
	if( s_started )
	{
		const Real seconds = secondsShown();
		s_startedAt -= REAL_TO_INT( ( ScoreScreenVerdict_skipped( seconds ) - seconds ) * 1000.0f );
	}
	return TRUE;
}

static WindowMsgHandledType openingInput( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
{
	if( msg == GWM_CHAR )
		return MSG_IGNORED;
	if( msg == GWM_LEFT_UP )
		ScoreScreenVerdict_skip();
	return MSG_HANDLED;
}

static void addLetters( const UnicodeString &letters, GameFont *font )
{
	DisplayString *made = TheDisplayStringManager->newDisplayString();
	made->setFont( font );
	made->setText( letters );
	s_letters.push_back( made );
}

void ScoreScreenVerdict_open( GameWindow *screen, const UnicodeString &word, Bool won, const Image *photograph )
{
	ScoreScreenVerdict_close();
	s_photograph = photograph;
	s_colors = won ? &WON_COLORS : &LOST_COLORS;
	s_started = FALSE;

	const Int pixels = UIStyle::menuTextPixels( LETTER_SIZE, TheDisplay->getWidth(), TheDisplay->getHeight() );
	const Int largest = min( LETTER_SIZE, LETTER_SIZE * LARGEST_LETTER / pixels );
	GameFont *font = UIStyle::menuFont( largest, TRUE );
	// "SURVIVED 23:12" is longer than a victory
	const Int width = homeWidth( word, font ) + REAL_TO_INT( font->height * SPACING ) * word.getLength();
	const Int room = UIStyle::boardX( BAND_RIGHT ) - UIStyle::boardX( BAND_LEFT );
	if( width > room )
		font = UIStyle::menuFont( largest * room / width, TRUE );
	// Arabic letters join, so the word stays whole
	if( ArabicText::needsPreparing( word.str() ) )
		addLetters( word, font );
	else
		for( Int each = 0; each < word.getLength(); each++ )
		{
			UnicodeString letter;
			letter.concat( word.getCharAt( each ) );
			addLetters( letter, font );
		}

	s_pane = TheWindowManager->winCreate( screen, WIN_STATUS_ENABLED, 0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameWinDefaultSystem );
	s_pane->winSetDrawFunc( drawOpening );
	s_pane->winSetInputFunc( openingInput );
}

Bool ScoreScreenVerdict_update( void )
{
	if( s_pane == NULL )
		return FALSE;
	if( !s_started )
	{
		s_started = TRUE;
		s_startedAt = timeGetTime();
	}
	else if( !s_isHeld && ScoreScreenVerdict_at( secondsShown() ).shown <= 0.0f )
		ScoreScreenVerdict_close();
	return s_pane != NULL;
}

void ScoreScreenVerdict_close( void )
{
	if( s_pane )
		TheWindowManager->winDestroy( s_pane );
	s_pane = NULL;
	s_isHeld = FALSE;
	for( size_t each = 0; each < s_letters.size(); each++ )
		TheDisplayStringManager->freeDisplayString( s_letters[ each ] );
	s_letters.clear();
	s_photograph = NULL;
}
