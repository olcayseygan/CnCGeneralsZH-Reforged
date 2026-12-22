// The hand the match's own painted pieces are drawn with (HudDraw.h).
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/HudDraw.h"

#include "Common/NameKeyGenerator.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarKeyGrid.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/UIStyle.h"

namespace HudDraw
{

Placement barPlacement( void )
{
	const Real BAR_LEFT = 566.0f, BAR_MIDDLE = 975.0f, SCREEN = 1080.0f;
	const Real DECK_TOP = 818.0f;		///< the deck's top row stands where the bar's painting has this row
	const Real height = (Real)TheDisplay->getHeight();
	Placement at;
	static NameKeyType barKey = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ControlBarParent" );
	GameWindow *bar = TheWindowManager->winGetWindowFromId( NULL, barKey );
	if( bar == NULL || bar->winIsHidden() )
	{
		HudLayoutRects hud;
		TheControlBar->getHudLayoutRects( &hud );
		at.scale = height / SCREEN;
		at.x = ( hud.play.lo.x + hud.play.hi.x ) / 2.0f - BAR_MIDDLE * at.scale;
		at.y = 0.0f;
		return at;
	}
	if( TheControlBar->isKeyGridLayout() )
	{
		KeyGridRects grid;
		TheControlBar->getKeyGridRects( &grid );
		at.scale = grid.scale;
		at.x = grid.cells[ 0 ].lo.x - BAR_LEFT * at.scale;
		at.y = grid.cells[ 0 ].lo.y - DECK_TOP * at.scale;
		return at;
	}
	Real scaleX, scaleY, originX;
	ControlBarHudPieceTransform( ControlBar::CB_PANEL_CENTER, (Real)TheDisplay->getWidth(), height, &scaleX, &scaleY, &originX );
	const Real DESIGN_HEIGHT = 600.0f;
	ICoord2D now;
	bar->winGetScreenPosition( &now.x, &now.y );
	at.scale = scaleY * DESIGN_HEIGHT / SCREEN;
	at.x = originX + ( now.x - TheControlBar->getPanelOrigin()->x );
	at.y = height - SCREEN * at.scale + ( now.y - TheControlBar->getPanelOrigin()->y );
	return at;
}

GameFont *faceOf( Real size, Real scale )
{
	const Int SMALLEST_EM = 13;
	return TheFontLibrary->getFont( "Arial", UIStyle::menuFontPoints( max( REAL_TO_INT( size * scale + 0.5f ), SMALLEST_EM ) ), TRUE );
}

Int widthOf( const UnicodeString &words, GameFont *font )
{
	static DisplayString *measure = TheDisplayStringManager->newDisplayString();
	if( measure->getFont() != font )
		measure->setFont( font );
	measure->setText( words );
	return measure->getWidth();
}

void write( TextPool &pool, const UnicodeString &words, GameFont *font, Int x, Int middle, Color color )
{
	if( pool.used == pool.strings.size() )
		pool.strings.push_back( TheDisplayStringManager->newDisplayString() );
	DisplayString *string = pool.strings[ pool.used++ ];
	if( string->getFont() != font )
		string->setFont( font );
	if( string->peekText().compare( words ) != 0 )
		string->setText( words );
	UnsignedByte red, green, blue, alpha;
	GameGetColorComponents( color, &red, &green, &blue, &alpha );
	string->draw( x, middle - font->height / 2, color, GameMakeColor( 0, 0, 0, alpha ) );
}

void freePool( TextPool &pool )
{
	for( size_t i = 0; i < pool.strings.size(); ++i )
		TheDisplayStringManager->freeDisplayString( pool.strings[ i ] );
	pool.strings.clear();
	pool.used = 0;
}

void drawPiece( const Image *image, const IRegion2D &box, Color color )
{
	if( image != NULL )
		TheDisplay->drawImage( image, box.lo.x, box.lo.y, box.hi.x, box.hi.y, color );
}

}
