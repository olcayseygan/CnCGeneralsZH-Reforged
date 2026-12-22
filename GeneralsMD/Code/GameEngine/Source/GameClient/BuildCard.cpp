// The card over a button of the command bar (BuildCard.h), in the bar's own metal.
// Every measure below is in pixels at 1080 on the command bar and is scaled with it.  The pieces come from
// Tools/hud_build_card.py, which holds the same lengths: a top, as much middle as the body needs, and a
// foot, or an end for a card with nothing to put in one.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/BuildCard.h"

#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GroupPanel.h"
#include "GameClient/HudDraw.h"
#include "GameClient/Image.h"
#include "GameClient/UIStyle.h"
#include "Lib/ArabicText.h"

using namespace HudDraw;

namespace
{
	// the generator's lengths
	const Real WIDE = 440.0f, RIM = 14.0f, GAP = 6.0f, MARGIN = 8.0f;
	const Real HEAD = 72.0f, HEAD_SHORT = 36.0f, FOOT = 40.0f, LIP = 10.0f, BODY_TILE = 192.0f;
	const Real POINT_WIDE = 38.0f, POINT_HIGH = 14.0f, POINT_OVER = 6.0f;

	const Real FOOT_OVER_BAR = 808.0f, FOOT_OVER_DECK = 762.0f;		///< the point clear of the money, which stands higher over the key deck
	const Real INSET = 12.0f;																			///< the wells' words from the wells' sides
	const Real NAME_SIZE = 21.0f, CHIP_SIZE = 14.0f, WORD_SIZE = 15.0f, FIGURE_SIZE = 18.0f, PRICE_SIZE = 20.0f;
	const Real PICTURE_WIDE = 75.0f, PICTURE_HIGH = 60.0f, NAME_LEFT = 93.0f;
	const Real WORD_ROW = 21.0f, FIGURE_ROW = 27.0f, UNIT_ROW = 34.0f, UPGRADE_ROW = 26.0f, ICON = 16.0f;

	const Color WHITE = GameMakeColor( 255, 255, 255, 255 );
	const Color PAPER = GameMakeColor( 236, 238, 242, 255 );
	const Color WORDS = GameMakeColor( 222, 226, 232, 255 );
	const Color GREY = GameMakeColor( 150, 156, 166, 255 );
	const Color GAIN = GameMakeColor( 112, 226, 92, 255 );
	const Color HARM = GameMakeColor( 255, 104, 88, 255 );
	const Color GOLD = GameMakeColor( 255, 206, 84, 255 );
	const Color HAIRLINE = GameMakeColor( 72, 80, 92, 255 );
	const Color KEY_GLASS = GameMakeColor( 8, 9, 11, 255 );
	const Color NO_COLOR = GameMakeColor( 0, 0, 0, 0 );

	/// the kinds by BuildCard::Kind: the chip's words, and the rim of the bar's buttons of that kind
	struct KindLook
	{
		const char *label;
		Color rim, glass;
	};
	const KindLook KINDS[ BuildCard::KIND_COUNT ] =
	{
		{ NULL, GameMakeColor( 96, 102, 112, 255 ), NO_COLOR },
		{ "TOOLTIP:KindUnit", GameMakeColor( 91, 146, 255, 255 ), GameMakeColor( 22, 36, 63, 255 ) },
		{ "TOOLTIP:KindBuilding", GameMakeColor( 91, 146, 255, 255 ), GameMakeColor( 22, 36, 63, 255 ) },
		{ "TOOLTIP:KindUpgrade", GameMakeColor( 208, 108, 0, 255 ), GameMakeColor( 52, 27, 0, 255 ) },
		{ "TOOLTIP:KindPower", GameMakeColor( 0, 200, 40, 255 ), GameMakeColor( 0, 50, 10, 255 ) },
	};

	// what a card is once laid out, in screen pixels from its top left corner
	struct Written
	{
		UnicodeString words;
		GameFont *font;
		Int x, middle;
		Color color;
	};
	/// a picture with a rim, or a plain fill with one; NO_COLOR for neither
	struct Box
	{
		IRegion2D at;
		const Image *image;
		Color fill, rim;
	};

	std::vector< Written > s_written;
	std::vector< Box > s_boxes;
	TextPool s_text = { {}, 0 };
	Real s_scale = 1.0f;
	Real s_headHigh = HEAD, s_bodyHigh = 0.0f;
	Bool s_hasFoot = FALSE;
	Int s_pointX = -1;
}

static Int px( Real at1080 )
{
	return REAL_TO_INT_FLOOR( at1080 * s_scale + 0.5f );
}

// Laying out -------------------------------------------------------------------------------------
/// words from x, or up to it with toLeft, their middle on middle, no wider than widest; how wide they came out
static Int putWords( const UnicodeString &words, Real size, Color color, Int x, Real middle, Int widest, Bool toLeft = FALSE )
{
	GameFont *font = faceOf( size, s_scale );
	const UnicodeString fitted = UIStyle::fitText( words, font, widest );
	const Int width = widthOf( fitted, font );
	const Written written = { fitted, font, toLeft ? x - width : x, px( middle ), color };
	s_written.push_back( written );
	return width;
}

static void putBox( Real x, Real y, Real wide, Real high, const Image *image, Color fill, Color rim )
{
	const Box box = { { { px( x ), px( y ) }, { px( x + wide ), px( y + high ) } }, image, fill, rim };
	s_boxes.push_back( box );
}

static void putHead( const BuildCard &card )
{
	const Real right = WIDE - RIM - 10.0f;
	if( card.picture == NULL )
	{
		const Real left = RIM + INSET;
		putWords( card.name, NAME_SIZE, WHITE, px( left ), RIM + HEAD_SHORT / 2.0f, px( right - left ) );
		return;
	}
	const KindLook &look = KINDS[ card.kind ];
	const Real CHIP_TOP = RIM + 42.0f, CHIP_HIGH = 20.0f, CHIP_PAD = 8.0f, left = RIM + NAME_LEFT;
	putBox( RIM + 6.0f, RIM + 6.0f, PICTURE_WIDE, PICTURE_HIGH, card.picture, NO_COLOR, look.rim );
	putWords( card.name, NAME_SIZE, WHITE, px( left ), RIM + ( look.label ? 22.0f : HEAD / 2.0f ), px( right - left ) );
	if( look.label == NULL )
		return;
	const Int width = putWords( TheGameText->fetch( look.label ), CHIP_SIZE, WHITE, px( left + CHIP_PAD ), CHIP_TOP + CHIP_HIGH / 2.0f, px( right - left - 2.0f * CHIP_PAD ) );
	putBox( left, CHIP_TOP, width / s_scale + 2.0f * CHIP_PAD, CHIP_HIGH, NULL, look.glass, look.rim );
}

static Color inkOf( BuildCard::Ink ink )
{
	return ink == BuildCard::INK_GOOD ? GAIN : ink == BuildCard::INK_BAD ? HARM : WORDS;
}

/// the words from y down, a label's hanging after the widest label; where the next line goes
static Real putParagraphs( const BuildCard &card, Real y )
{
	const Real left = RIM + INSET, right = WIDE - RIM - INSET, LABEL_GAP = 10.0f;
	GameFont *font = faceOf( WORD_SIZE, s_scale );
	Int hang = 0;
	for( size_t i = 0; i < card.words.size(); ++i )
		if( !card.words[ i ].label.isEmpty() )
			hang = max( hang, widthOf( card.words[ i ].label, font ) + px( LABEL_GAP ) );
	auto measure = []( const UnicodeString &words, void *context ) { return widthOf( words, (GameFont *)context ); };
	const Bool fromRight = ArabicText::interfaceReadsRightToLeft();
	for( size_t i = 0; i < card.words.size(); ++i )
	{
		const BuildCard::Words &words = card.words[ i ];
		const Bool isLabelled = !words.label.isEmpty();
		const Int x = px( left ) + ( isLabelled ? hang : 0 ), widest = px( right ) - x;
		if( isLabelled )
			putWords( words.label, WORD_SIZE, inkOf( words.ink ), px( left ), y + WORD_ROW / 2.0f, hang );
		std::vector< UnicodeString > lines;
		UIStyle::wrapLines( words.text, widest, measure, font, lines );
		for( size_t line = 0; line < lines.size(); ++line, y += WORD_ROW )
			putWords( lines[ line ], WORD_SIZE, isLabelled ? WORDS : inkOf( words.ink ), fromRight ? x + widest : x, y + WORD_ROW / 2.0f, widest, fromRight );
	}
	return y;
}

/// icon and label from left, the figure up to right with the better one after it; the icon says what a label
/// shortened by a long figure no longer does
static void putFigure( const BuildCard::Figure &figure, Real left, Real right, Real y )
{
	const Real LABEL_LEFT = 24.0f, BETTER_GAP = 8.0f, LABEL_GAP = 6.0f, middle = y + FIGURE_ROW / 2.0f;
	putBox( left, y + 5.0f, ICON, ICON, TheControlBar->getControlBarSchemeManager()->getTooltipImages().icon[ figure.icon ], NO_COLOR, NO_COLOR );
	const Int labelLeft = px( left + LABEL_LEFT );
	Int end = px( right );
	if( !figure.better.isEmpty() )
		end -= putWords( figure.better, FIGURE_SIZE, GAIN, end, middle, end - labelLeft, TRUE ) + px( BETTER_GAP );
	end -= putWords( figure.value, FIGURE_SIZE, figure.better.isEmpty() ? WHITE : PAPER, end, middle, end - labelLeft, TRUE ) + px( LABEL_GAP );
	putWords( figure.label, WORD_SIZE, GREY, labelLeft, middle, end - labelLeft );
}

static Real putFigures( const BuildCard &card, Real y )
{
	const Real left = RIM + INSET, right = WIDE - RIM - INSET, middle = ( left + right ) / 2.0f - 6.0f, COLUMN_GAP = 8.0f;
	std::vector< BuildCard::Figure > columns[ 2 ] = { card.body, card.weapon };
	if( card.body.empty() || card.weapon.empty() )		// one list goes over both, row by row
	{
		const std::vector< BuildCard::Figure > all = card.body.empty() ? card.weapon : card.body;
		columns[ 0 ].clear();
		columns[ 1 ].clear();
		for( size_t i = 0; i < all.size(); ++i )
			columns[ i % 2 ].push_back( all[ i ] );
	}
	const size_t rows = max( columns[ 0 ].size(), columns[ 1 ].size() );
	for( size_t i = 0; i < columns[ 0 ].size(); ++i )
		putFigure( columns[ 0 ][ i ], left, middle - COLUMN_GAP, y + i * FIGURE_ROW );
	for( size_t i = 0; i < columns[ 1 ].size(); ++i )
		putFigure( columns[ 1 ][ i ], middle + COLUMN_GAP, right, y + i * FIGURE_ROW );
	if( !columns[ 1 ].empty() )
		putBox( middle, y + 3.0f, 1.0f / s_scale, rows * FIGURE_ROW - 7.0f, NULL, HAIRLINE, NO_COLOR );
	return y + rows * FIGURE_ROW;
}

/// the units an upgrade changes in high rows, the upgrades a unit takes in low ones
static Real putRows( const BuildCard &card, Real y )
{
	const Bool isHigh = card.kind == BuildCard::KIND_UPGRADE;
	const Real high = isHigh ? UNIT_ROW : UPGRADE_ROW, wide = isHigh ? 35.0f : 25.0f, tall = isHigh ? 28.0f : 20.0f;
	const Real left = RIM + INSET, right = WIDE - RIM - INSET, PICTURE_GAP = 8.0f, WORD_GAP = 8.0f;
	for( size_t i = 0; i < card.rows.size(); ++i, y += high )
	{
		const BuildCard::Row &row = card.rows[ i ];
		const Real middle = y + high / 2.0f, size = row.value.isEmpty() ? WORD_SIZE : FIGURE_SIZE;
		if( row.picture )
		{
			// a cameo fills the box; a mark that is no cameo, the talents' star, stands square in it without a rim
			const Bool isSquare = row.picture->getImageWidth() == row.picture->getImageHeight();
			putBox( isSquare ? left + ( wide - tall ) / 2.0f : left, y + 3.0f, isSquare ? tall : wide, tall, row.picture, NO_COLOR,
				isSquare ? NO_COLOR : KINDS[ BuildCard::KIND_NONE ].rim );
		}
		const Int nameLeft = px( left + wide + PICTURE_GAP );
		Int end = px( right );
		const Int widest = ( end - nameLeft ) * 2 / 3;
		if( !row.better.isEmpty() )
			end -= putWords( row.better, size, GAIN, end, middle, widest, TRUE ) + px( WORD_GAP );
		if( !row.value.isEmpty() )
			end -= putWords( row.value, size, PAPER, end, middle, widest, TRUE ) + px( WORD_GAP );
		if( !row.label.isEmpty() )
			end -= putWords( row.label, WORD_SIZE, GREY, end, middle, widest, TRUE ) + px( WORD_GAP );
		putWords( row.name, isHigh ? WORD_SIZE + 1.0f : WORD_SIZE, isHigh ? WHITE : WORDS, nameLeft, middle, end - nameLeft );
	}
	return y;
}

static void putFoot( const BuildCard &card, Real top )
{
	const Real middle = top + FOOT / 2.0f, NEXT = 26.0f, ICON_GAP = 6.0f, KEY_WIDE = 26.0f, KEY_PAD = 6.0f;
	const Int whole = px( WIDE );
	Int x = px( RIM + INSET );
	if( !card.cost.isEmpty() )
	{
		if( card.costIsMoney )
			x += putWords( UnicodeString( u"$" ), PRICE_SIZE, GOLD, x, middle, whole ) + px( 3.0f );
		x += putWords( card.cost, PRICE_SIZE, WHITE, x, middle, whole ) + px( NEXT );
	}
	if( !card.time.isEmpty() )
	{
		putBox( x / s_scale, middle - ICON / 2.0f, ICON, ICON,
			TheControlBar->getControlBarSchemeManager()->getTooltipImages().icon[ ControlBarTooltipImages::ICON_TIME ], NO_COLOR, NO_COLOR );
		x += px( ICON + ICON_GAP );
		if( card.timeIsReload )
			x += putWords( TheGameText->fetch( "TOOLTIP:StatReload" ), WORD_SIZE, GREY, x, middle, whole ) + px( ICON_GAP );
		putWords( card.time, FIGURE_SIZE, WHITE, x, middle, whole );
	}
	if( !card.key.isEmpty() )
	{
		const Real right = WIDE - RIM - 10.0f;
		const Int width = widthOf( card.key, faceOf( FIGURE_SIZE, s_scale ) );
		const Real wide = max( KEY_WIDE, width / s_scale + 2.0f * KEY_PAD );
		putBox( right - wide, top + 7.0f, wide, FOOT - 14.0f, NULL, KEY_GLASS, GREY );
		putWords( card.key, FIGURE_SIZE, GOLD, px( right - wide / 2.0f ) - width / 2, middle, whole );
	}
}

ICoord2D BuildCard_fill( const BuildCard &card )
{
	const Real BODY_TOP = 10.0f, WORDS_FOOT = 8.0f, BODY_FOOT = 6.0f;
	s_written.clear();
	s_boxes.clear();
	s_scale = barPlacement().scale;
	s_pointX = -1;
	s_headHigh = card.picture ? HEAD : HEAD_SHORT;
	s_hasFoot = !card.cost.isEmpty() || !card.time.isEmpty() || !card.key.isEmpty();

	putHead( card );
	const Real bodyTop = RIM + s_headHigh + GAP;
	Real y = putParagraphs( card, bodyTop + BODY_TOP );
	const Bool hasFigures = !card.body.empty() || !card.weapon.empty();
	if( hasFigures || !card.rows.empty() )
	{
		if( !card.words.empty() )
		{
			putBox( RIM + 4.0f, y + WORDS_FOOT / 2.0f, WIDE - 2.0f * ( RIM + 4.0f ), 1.0f / s_scale, NULL, HAIRLINE, NO_COLOR );
			y += WORDS_FOOT;
		}
		if( hasFigures )
			y = putFigures( card, y );
		y = putRows( card, y );
	}
	s_bodyHigh = max( y + BODY_FOOT - bodyTop, 2.0f * LIP );
	const Real footTop = bodyTop + s_bodyHigh + GAP;
	if( s_hasFoot )
		putFoot( card, footTop );
	const ICoord2D size = { px( WIDE ), px( s_hasFoot ? footTop + FOOT + RIM : bodyTop + s_bodyHigh + RIM ) };
	return size;
}

Int BuildCard_footOverBar( void )
{
	return barPlacement().atY( TheControlBar->isKeyGridLayout() ? FOOT_OVER_DECK : FOOT_OVER_BAR );
}

void BuildCard_pointAt( Int x )
{
	// clear of the corners' cuts
	const Int nearest = px( RIM + POINT_WIDE / 2.0f );
	s_pointX = max( nearest, min( x, px( WIDE ) - nearest ) );
}

Int BuildCard_pointHeight( void )
{
	return px( POINT_HIGH );
}

// Drawing ----------------------------------------------------------------------------------------
/// a piece as wide as the card and its shadow, over its rows from top to foot
static void drawStrip( const char *name, const ICoord2D &at, Real top, Real foot )
{
	const IRegion2D box = { { at.x + px( -MARGIN ), at.y + px( top ) }, { at.x + px( WIDE + MARGIN ), at.y + px( foot ) } };
	drawPiece( GroupPanel_sidePiece( name ), box );
}

static void drawMetal( const ICoord2D &at )
{
	const Real bodyTop = RIM + s_headHigh + GAP, bodyFoot = bodyTop + s_bodyHigh;
	const Real middleTop = bodyTop + LIP, middleFoot = bodyFoot - LIP;
	drawStrip( s_headHigh == HEAD ? "ProCardTop" : "ProCardTopShort", at, -MARGIN, middleTop );
	IRegion2D between = { { at.x + px( -MARGIN ), at.y + px( middleTop ) }, { at.x + px( WIDE + MARGIN ), at.y + px( middleFoot ) } };
	if( between.hi.y > between.lo.y )
	{
		TheDisplay->setClipRegion( &between );
		for( Real top = middleTop; top < middleFoot; top += BODY_TILE )
			drawStrip( "ProCardMiddle", at, top, top + BODY_TILE );
		TheDisplay->enableClipping( FALSE );
	}
	const Real foot = s_hasFoot ? bodyFoot + GAP + FOOT + RIM : bodyFoot + RIM;
	drawStrip( s_hasFoot ? "ProCardFoot" : "ProCardEnd", at, middleFoot, foot + MARGIN );
	if( s_pointX < 0 )
		return;
	const Int left = at.x + s_pointX - px( POINT_WIDE / 2.0f );
	const IRegion2D point = { { left, at.y + px( foot - POINT_OVER ) }, { left + px( POINT_WIDE ), at.y + px( foot + POINT_HIGH + MARGIN ) } };
	drawPiece( GroupPanel_sidePiece( "ProCardPoint" ), point );
}

void BuildCard_draw( GameWindow *window )
{
	ICoord2D at;
	window->winGetScreenPosition( &at.x, &at.y );
	drawMetal( at );
	for( size_t i = 0; i < s_boxes.size(); ++i )
	{
		const Box &box = s_boxes[ i ];
		const Int x = at.x + box.at.lo.x, y = at.y + box.at.lo.y;
		const Int wide = max( box.at.hi.x - box.at.lo.x, 1 ), high = max( box.at.hi.y - box.at.lo.y, 1 );
		if( box.fill != NO_COLOR )
			TheDisplay->drawFillRect( x, y, wide, high, box.fill );
		const IRegion2D picture = { { x, y }, { x + wide, y + high } };
		drawPiece( box.image, picture );
		if( box.rim != NO_COLOR )
			TheDisplay->drawOpenRect( x, y, wide, high, 1.0f, box.rim );
	}
	s_text.used = 0;
	for( size_t i = 0; i < s_written.size(); ++i )
	{
		const Written &written = s_written[ i ];
		write( s_text, written.words, written.font, at.x + written.x, at.y + written.middle, written.color );
	}
}
