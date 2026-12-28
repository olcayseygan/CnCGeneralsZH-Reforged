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
// FILE: OpeningTable.cpp /////////////////////////////////////////////////////////////////////////
//
// See OpeningTable.h.  Plain GDI on a picture in memory: three pictures of the table, dark, lit and bright, are brought
// to the screen's size once, and a tile is a piece of one of them.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "OpeningTable.h"

#include <objidl.h>
#include <gdiplus.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "Common/EarlyOptions.h"
#include "Common/StartupProgress.h"
#include "GameClient/OpeningBoard.h"
#include "OpeningText.h"

using std::max;
using std::min;

namespace
{

const wchar_t PICTURES[] = L"Data\\Opening\\";
const wchar_t WINDOW_CLASS[] = L"GameOpening";
const char TIMES_FILE[] = "StartupTimes.txt";
const int BOARD_WIDE = 1920, BOARD_TALL = 1080, PICTURE_WIDE = 2560;
const int STEPS_UNTIMED = 150;					///< about what the engine's start and the menu's map have, for the first start of all
const DWORD FRAME_MILLISECONDS = 16;
const float WAVE_LASTS = 0.35f, WAVE_THICK = 260.0f;		///< the light that runs out from Ankara when everything is loaded
const float WAKE_LASTS = 0.8f;		///< the same light's run as OpeningBase_wake counts it
enum { RING_WIDE = 256, RING_TALL = 128, RING_RADIUS = 100 };		///< a cell of OpeningBaseRings, in its own pixels
const COLORREF INK = RGB( 255, 255, 255 ), PALE = RGB( 164, 170, 190 ), BAR_GROUND = RGB( 24, 26, 58 ), DONE = RGB( 186, 255, 12 );
const COLORREF BAR_FROM = RGB( 29, 43, 220 ), BAR_TO = RGB( 0, 227, 255 );

struct Release { void operator()( void *object ) const { DeleteObject( (HGDIOBJ)object ); } };
typedef std::unique_ptr< void, Release > GdiObject;

/// a picture of the window's size to draw on
class Canvas
{
public:
	Canvas( int wide, int tall ) : m_context( CreateCompatibleDC( NULL ) )
	{
		BITMAPINFO info = {};
		info.bmiHeader.biSize = sizeof( info.bmiHeader );
		info.bmiHeader.biWidth = wide;
		info.bmiHeader.biHeight = -tall;
		info.bmiHeader.biPlanes = 1;
		info.bmiHeader.biBitCount = 32;
		m_bitmap.reset( CreateDIBSection( m_context, &info, DIB_RGB_COLORS, &m_pixels, NULL, 0 ) );
		m_before = SelectObject( m_context, m_bitmap.get() );
	}
	~Canvas()
	{
		SelectObject( m_context, m_before );
		DeleteDC( m_context );
	}
	Canvas( const Canvas & ) = delete;
	Canvas &operator=( const Canvas & ) = delete;
	HDC context() const { return m_context; }
	BYTE *pixels() const { return (BYTE *)m_pixels; }
	bool isMade() const { return m_context != NULL && m_bitmap; }

private:
	HDC m_context;
	void *m_pixels = NULL;
	GdiObject m_bitmap;
	HGDIOBJ m_before;
};

float shareOf( float seconds, float lasts ) { return min( max( seconds / lasts, 0.0f ), 1.0f ); }

COLORREF mixed( COLORREF from, COLORREF to, float share )
{
	const auto part = [ share ]( int a, int b ) { return (BYTE)( a + ( b - a ) * share ); };
	return RGB( part( GetRValue( from ), GetRValue( to ) ), part( GetGValue( from ), GetGValue( to ) ), part( GetBValue( from ), GetBValue( to ) ) );
}

/// what every step of this load took the last time it ran on this machine
class StepTimes
{
public:
	explicit StepTimes( const std::string &loadName ) : m_loadName( loadName )
	{
		char folder[ MAX_PATH ];
		if (!findUserDataDirectory( folder, sizeof( folder ) ))
			return;
		m_path = std::string( folder ) + TIMES_FILE;
		FILE *file = zh_fopen( m_path.c_str(), "r" );
		if (file == NULL)
			return;
		char line[ 1024 ];
		if (fgets( line, sizeof( line ), file ) != NULL && m_loadName + "\n" == line)
			while (fgets( line, sizeof( line ), file ) != NULL)
				m_last.push_back( (float)atof( line ) );
		fclose( file );
	}

	/// begun is how many steps have started, milliseconds the wall clock's since the last call
	void watch( int begun, float milliseconds )
	{
		const size_t present = m_now.size(), started = max( (size_t)begun, (size_t)1 );
		m_running += milliseconds;
		if (started <= present)
			return;
		const float each = max( m_running, 0.1f ) / max( started - present, (size_t)1 );
		if (present > 0)
			m_now[ present - 1 ] = each;
		m_now.resize( started, each );
		m_running = 0.0f;
	}

	float progress() const
	{
		const std::vector< float > untimed( STEPS_UNTIMED, 0.0f );
		std::vector< float > took = m_last.empty() ? untimed : m_last;
		took.resize( max( took.size(), m_now.size() + 1 ), 0.0f );
		return OpeningBoard_progress( took.data(), (int)took.size(), max( (int)m_now.size() - 1, 0 ), m_running );
	}

	void write()
	{
		if (m_path.empty() || m_now.empty())
			return;
		m_now.back() = max( m_running, 0.1f );
		FILE *file = zh_fopen( m_path.c_str(), "w" );
		if (file == NULL)
			return;
		fprintf( file, "%s\n", m_loadName.c_str() );
		for (float milliseconds : m_now)
			fprintf( file, "%.1f\n", milliseconds );
		fclose( file );
	}

private:
	std::string m_loadName, m_path;
	std::vector< float > m_last, m_now;		///< milliseconds, a step after the other
	float m_running = 0.0f;
};

/// the table at one size of the window
class Table
{
public:
	Table( int wide, int tall, const OpeningText &text )
		: m_text( text ), m_wide( wide ), m_tall( tall ), m_scale( min( wide / (float)BOARD_WIDE, tall / (float)BOARD_TALL ) ),
			m_left( ( wide - BOARD_WIDE * m_scale ) / 2 ), m_top( ( tall - BOARD_TALL * m_scale ) / 2 ),
			m_settled( wide, tall ), m_lit( wide, tall ), m_bright( wide, tall ), m_page( wide, tall ),
			m_cell( lround( SPRITE_CELL * m_scale ) ), m_sprites( m_cell * OPENING_BASES, m_cell * SPRITE_ROWS )
	{
		m_isMade = m_page.isMade() && lay( m_settled, L"OpeningDark.jpg" ) && lay( m_lit, L"OpeningLit.jpg" ) && lay( m_bright, L"OpeningBright.jpg" )
			&& layBases();
		for (int nth = 0; nth < OPENING_BOARD_TILES; ++nth)
		{
			Tile &tile = m_tiles[ nth ];
			float x[ 4 ], y[ 4 ];
			tile.size = OpeningBoard_tile( nth, x, y );
			for (int i = 0; i < 4; ++i)
			{
				tile.corners[ i ].x = lround( m_left + x[ i ] * m_scale );
				tile.corners[ i ].y = lround( m_top + y[ i ] * m_scale );
			}
			tile.x = ( x[ 0 ] + x[ 2 ] ) / 2;
			tile.y = ( y[ 0 ] + y[ 2 ] ) / 2;
		}
	}

	bool isMade() const { return m_isMade; }

	/// shown is how many tiles have started down, startedAt when each did, readyFor how long everything has been loaded (negative: not yet)
	void draw( HDC to, const float *startedAt, float shown, float now, float progress, float readyFor )
	{
		const int count = (int)shown;
		for (; m_down < count && now - startedAt[ m_down ] >= OPENING_BOARD_FALL; ++m_down)
			paste( m_settled.context(), m_lit, m_tiles[ m_down ], 0, 1.0f );
		BitBlt( m_page.context(), 0, 0, m_wide, m_tall, m_settled.context(), 0, 0, SRCCOPY );
		for (int nth = 0; nth < count; ++nth)
		{
			const Tile &tile = m_tiles[ nth ];
			const float since = now - startedAt[ nth ];
			if (since < OPENING_BOARD_FALL)
			{
				float alpha;
				const float height = OpeningBoard_height( since, tile.size, alpha );
				paste( m_page.context(), m_bright, tile, lround( height * m_scale ), alpha );
				continue;
			}
			static const float GLOWS = 0.9f;
			const float glow = 1.0f - shareOf( since - OPENING_BOARD_FALL, OPENING_BOARD_GLOW );
			paste( m_page.context(), m_bright, tile, 0, max( GLOWS * glow * glow, waveOn( tile, readyFor ) ) );
		}
		drawBases( startedAt, count, now, readyFor );
		drawFoot( progress, readyFor >= 0.0f );
		BitBlt( to, 0, 0, m_wide, m_tall, m_page.context(), 0, 0, SRCCOPY );
	}

	/// the last frame over a window that has just changed its size, while the table is laid again
	void stretch( HDC to, SIZE size ) const
	{
		SetStretchBltMode( to, COLORONCOLOR );
		StretchBlt( to, 0, 0, size.cx, size.cy, m_page.context(), 0, 0, m_wide, m_tall, SRCCOPY );
	}

private:
	enum { BASE_CELL = 256, NAME_WIDE = 128, NAME_TALL = 48, SPRITE_ROWS = 4 };
	enum { SPRITE_CELL = 280 };		///< a base on the table's near edge stands a little larger than its cell
	enum SpriteRow { PLAIN, FLARING, NAME, RING };
	struct Tile
	{
		POINT corners[ 4 ];
		float x, y, size;
	};
	struct Base
	{
		int tile;			///< the one it stands on, counted as they lock
		float x, y, scale;
	};

	int across( float x ) const { return lround( m_left + x * m_scale ); }
	int down( float y ) const { return lround( m_top + y * m_scale ); }

	/// the picture under the table's words, all of it still
	bool lay( const Canvas &canvas, const wchar_t *name )
	{
		if (!canvas.isMade())
			return false;
		const std::wstring folder( PICTURES );
		Gdiplus::Image table( ( folder + name ).c_str() ), title( ( folder + L"OpeningTitle.png" ).c_str() ), medallion( ( folder + L"OpeningEA.png" ).c_str() );
		if (table.GetLastStatus() != Gdiplus::Ok)
			return false;
		static const float MEDALLION_X = 60.0f, MEDALLION_Y = 900.0f, MEDALLION = 92.0f;
		static const float COPYRIGHT_X = 172.0f, COPYRIGHT_Y = 954.0f;
		enum { COPYRIGHT = 22 };
		Gdiplus::Graphics graphics( canvas.context() );
		graphics.SetInterpolationMode( Gdiplus::InterpolationModeHighQualityBicubic );
		graphics.SetPixelOffsetMode( Gdiplus::PixelOffsetModeHighQuality );
		graphics.Clear( Gdiplus::Color( 255, 4, 4, 16 ) );
		const auto place = [ & ]( Gdiplus::Image &image, float x, float y, float wide, float tall )
		{
			graphics.DrawImage( &image, Gdiplus::RectF( m_left + x * m_scale, m_top + y * m_scale, wide * m_scale, tall * m_scale ) );
		};
		place( table, ( BOARD_WIDE - PICTURE_WIDE ) / 2.0f, 0.0f, (float)PICTURE_WIDE, (float)BOARD_TALL );
		place( title, 0.0f, 0.0f, (float)title.GetWidth(), (float)title.GetHeight() );
		place( medallion, MEDALLION_X, MEDALLION_Y, MEDALLION, MEDALLION );
		graphics.Flush( Gdiplus::FlushIntentionSync );
		write( canvas.context(), m_text.copyright, COPYRIGHT, COPYRIGHT_X, COPYRIGHT_Y, PALE, TA_LEFT );
		return true;
	}

	/// every base at the size it stands in, a column each, so a frame only copies
	bool layBases()
	{
		if (!m_sprites.isMade())
			return false;
		const std::wstring folder( PICTURES );
		Gdiplus::Image bases( ( folder + L"OpeningBases.png" ).c_str() ), names( ( folder + L"OpeningBaseNames.png" ).c_str() );
		Gdiplus::Image rings( ( folder + L"OpeningBaseRings.png" ).c_str() );
		enum { PIXEL_BYTES = 4 };
		const int wide = m_cell * OPENING_BASES;
		Gdiplus::Bitmap sheet( wide, m_cell * SPRITE_ROWS, wide * PIXEL_BYTES, PixelFormat32bppPARGB, m_sprites.pixels() );
		Gdiplus::Graphics graphics( &sheet );
		graphics.SetInterpolationMode( Gdiplus::InterpolationModeHighQualityBicubic );
		graphics.SetPixelOffsetMode( Gdiplus::PixelOffsetModeHighQuality );
		for (int which = 0; which < OPENING_BASES; ++which)
		{
			Base &base = m_bases[ which ];
			base.tile = OpeningBoard_base( which, base.x, base.y, base.scale );
			const int army = OPENING_BASE[ which ].army;
			const auto place = [ & ]( Gdiplus::Image &image, SpriteRow row, int column, int line, int cellWide, int cellTall, float scale )
			{
				graphics.DrawImage( &image, Gdiplus::RectF( (float)which * m_cell, (float)row * m_cell, cellWide * scale * m_scale, cellTall * scale * m_scale ),
					(float)column * cellWide, (float)line * cellTall, (float)cellWide, (float)cellTall, Gdiplus::UnitPixel );
			};
			enum { NAMES_ACROSS = 2 };
			place( bases, PLAIN, army, 0, BASE_CELL, BASE_CELL, base.scale );
			place( bases, FLARING, army, 1, BASE_CELL, BASE_CELL, base.scale );
			place( names, NAME, which % NAMES_ACROSS, which / NAMES_ACROSS, NAME_WIDE, NAME_TALL, 1.0f );
			place( rings, RING, army, 0, RING_WIDE, RING_TALL, 1.0f );
		}
		return bases.GetLastStatus() == Gdiplus::Ok && names.GetLastStatus() == Gdiplus::Ok && rings.GetLastStatus() == Gdiplus::Ok;
	}

	/// one cell of the bases' sheet on the page; the sizes are the board's
	void sprite( int which, SpriteRow row, float x, float y, float cellWide, float cellTall, float wide, float tall, float alpha ) const
	{
		const BLENDFUNCTION blend = { AC_SRC_OVER, 0, (BYTE)lround( 255 * min( max( alpha, 0.0f ), 1.0f ) ), AC_SRC_ALPHA };
		AlphaBlend( m_page.context(), across( x ), down( y ), lround( wide * m_scale ), lround( tall * m_scale ),
			m_sprites.context(), which * m_cell, row * m_cell, lround( cellWide * m_scale ), lround( cellTall * m_scale ), blend );
	}

	/// the bases on the tiles that are down, each a moment after its tile
	void drawBases( const float *startedAt, int count, float now, float readyFor ) const
	{
		static const float FOOT_X = 128.0f, FOOT_Y = 216.0f, NAME_X = 34.0f, NAME_INDENT = 3.0f, NAME_Y = 96.0f, NAME_LASTS = 0.18f;
		const auto landedFor = [ & ]( const Base &base ) { return now - startedAt[ base.tile ] - OPENING_BOARD_FALL - OPENING_BASE_AFTER; };
		const auto litFor = [ & ]( const Base &base )		// since it landed, or since the last light ran by
		{
			const float wave = readyFor - OpeningBase_wake( base.x, base.y ) * WAVE_LASTS / WAKE_LASTS;
			return readyFor >= 0.0f && wave >= 0.0f ? wave : landedFor( base );
		};
		for (int which = 0; which < OPENING_BASES; ++which)
		{
			const Base &base = m_bases[ which ];
			float radius, alpha;
			if (base.tile >= count || !OpeningBase_ring( litFor( base ), base.scale, radius, alpha ))
				continue;
			const float wide = RING_WIDE * radius / RING_RADIUS, tall = RING_TALL * radius / RING_RADIUS;
			sprite( which, RING, base.x - wide / 2, base.y - tall / 2, RING_WIDE, RING_TALL, wide, tall, alpha );
		}
		for (int which = 0; which < OPENING_BASES; ++which)
		{
			const Base &base = m_bases[ which ];
			if (base.tile >= count || landedFor( base ) <= -OPENING_BASE_FALL)
				continue;
			const float landed = landedFor( base ), size = BASE_CELL * base.scale;
			sprite( which, NAME, base.x + NAME_X * base.scale - NAME_INDENT, base.y - NAME_Y * base.scale - NAME_TALL / 2, NAME_WIDE, NAME_TALL, NAME_WIDE, NAME_TALL,
				shareOf( landed, NAME_LASTS ) );
			float alpha;
			const float height = OpeningBase_height( landed + OPENING_BASE_FALL, base.scale, alpha );
			const float left = base.x - FOOT_X * base.scale, top = base.y - height - FOOT_Y * base.scale;
			sprite( which, PLAIN, left, top, size, size, size, size, alpha );
			sprite( which, FLARING, left, top, size, size, size, size, OpeningBase_flare( litFor( base ) ) );
		}
	}

	void write( HDC to, const wchar_t *words, int size, float x, float baseline, COLORREF color, UINT align ) const
	{
		const GdiObject font( CreateFontW( -(int)lround( size * m_scale ), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Arial" ) );
		const HGDIOBJ before = SelectObject( to, font.get() );
		SetBkMode( to, TRANSPARENT );
		SetTextColor( to, color );
		SetTextAlign( to, align | TA_BASELINE | ( m_text.rightToLeft ? TA_RTLREADING : 0 ) );
		TextOutW( to, across( x ), down( baseline ), words, (int)wcslen( words ) );
		SelectObject( to, before );
	}

	/// a tile's piece of a picture, that far over its place
	void paste( HDC to, const Canvas &from, const Tile &tile, int above, float alpha ) const
	{
		const int strength = lround( 255 * min( alpha, 1.0f ) );
		if (strength <= 0)
			return;
		POINT corners[ 4 ];
		RECT box = { LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN };
		for (int i = 0; i < 4; ++i)
		{
			corners[ i ].x = tile.corners[ i ].x;
			corners[ i ].y = tile.corners[ i ].y - above;
			box.left = min( box.left, corners[ i ].x );
			box.top = min( box.top, corners[ i ].y );
			box.right = max( box.right, corners[ i ].x );
			box.bottom = max( box.bottom, corners[ i ].y );
		}
		const GdiObject shape( CreatePolygonRgn( corners, 4, WINDING ) );
		SelectClipRgn( to, (HRGN)shape.get() );
		// AlphaBlend refuses a source that is not wholly on its picture, and the near edge of the table is off it
		RECT source = { box.left, box.top + above, box.right, box.bottom + above };
		const RECT whole = { 0, 0, m_wide, m_tall };
		if (IntersectRect( &source, &source, &whole ))
		{
			const int wide = source.right - source.left, tall = source.bottom - source.top;
			const BLENDFUNCTION blend = { AC_SRC_OVER, 0, (BYTE)strength, 0 };
			AlphaBlend( to, source.left, source.top - above, wide, tall, from.context(), source.left, source.top, wide, tall, blend );
		}
		SelectClipRgn( to, NULL );
	}

	float waveOn( const Tile &tile, float readyFor ) const
	{
		if (readyFor < 0.0f || readyFor > WAVE_LASTS)
			return 0.0f;
		const float away = hypotf( tile.x - m_tiles[ 0 ].x, tile.y - m_tiles[ 0 ].y );
		const float reach = readyFor / WAVE_LASTS * ( BOARD_WIDE + WAVE_THICK );
		return max( 0.0f, 1.0f - fabsf( away - reach ) / ( WAVE_THICK / 2 ) );
	}

	void fill( float left, float top, float right, float bottom, COLORREF color ) const
	{
		const RECT box = { across( left ), down( top ), across( right ), down( bottom ) };
		SetDCBrushColor( m_page.context(), color );
		FillRect( m_page.context(), &box, (HBRUSH)GetStockObject( DC_BRUSH ) );
	}

	void drawFoot( float progress, bool isReady ) const
	{
		static const float LEFT = 60.0f, RIGHT = 1860.0f, TOP = 1022.0f, BOTTOM = 1042.0f, GAP = 4.0f, WORDS_Y = 1000.0f;
		enum { PARTS = 20, WORDS = 28, MOST_LETTERS = 64 };
		const float wide = ( RIGHT - LEFT + GAP ) / PARTS;
		for (int part = 0; part < PARTS; ++part)
		{
			const float left = LEFT + part * wide, right = left + wide - GAP, full = shareOf( progress * PARTS - part, 1.0f );
			fill( left, TOP, right, BOTTOM, BAR_GROUND );
			if (full > 0.0f)
				fill( left, TOP, left + ( right - left ) * full, BOTTOM, isReady ? DONE : mixed( BAR_FROM, BAR_TO, part / (float)( PARTS - 1 ) ) );
		}
		wchar_t words[ MOST_LETTERS ];
		_snwprintf_s( words, MOST_LETTERS, _TRUNCATE, m_text.loading, min( (int)( progress * 100 ), 99 ) );
		write( m_page.context(), isReady ? m_text.ready : words, WORDS, RIGHT, WORDS_Y, isReady ? DONE : INK, TA_RIGHT );
	}

	const OpeningText &m_text;
	int m_wide, m_tall;
	float m_scale, m_left, m_top;
	Canvas m_settled, m_lit, m_bright, m_page;		///< the table with the tiles that are down, the pictures they come from, and the frame
	int m_cell;		///< of the sheet after it, in pixels
	Canvas m_sprites;
	Tile m_tiles[ OPENING_BOARD_TILES ];
	Base m_bases[ OPENING_BASES ];
	int m_down = 0;
	bool m_isMade;
};

struct Opening
{
	HINSTANCE instance;
	HWND game;
	bool isWholeScreen;
	const OpeningText *text;
	std::string loadName;
};

LRESULT CALLBACK openingProcedure( HWND window, UINT message, WPARAM wide, LPARAM low )
{
	switch (message)
	{
		case WM_LBUTTONDOWN:
		case WM_RBUTTONDOWN:
			StartupProgress::isHurried = true;
			return 0;
		case WM_MOUSEACTIVATE:
			return MA_NOACTIVATE;
		case WM_ERASEBKGND:
			return 1;
		case WM_SETCURSOR:
			SetCursor( NULL );
			return TRUE;
	}
	return DefWindowProcW( window, message, wide, low );
}

RECT placeOf( const Opening &opening )
{
	RECT place;
	if (opening.isWholeScreen)
	{
		MONITORINFO monitor = { sizeof( monitor ) };
		GetMonitorInfoW( MonitorFromWindow( opening.game, MONITOR_DEFAULTTONEAREST ), &monitor );
		return monitor.rcMonitor;
	}
	GetClientRect( opening.game, &place );
	MapWindowPoints( opening.game, NULL, (POINT *)&place, 2 );
	return place;
}

/// the player at the game's own window, whose messages nobody reads yet
bool isKeyPressed( HWND game )
{
	const auto isDown = []( int key ) { return ( GetAsyncKeyState( key ) & 0x8000 ) != 0; };
	if (GetForegroundWindow() != game)
		return false;
	for (int key = VK_ESCAPE; key <= 'Z'; ++key)		// escape, space, the arrows, digits and letters
		if (key != VK_SNAPSHOT && isDown( key ))
			return true;
	return isDown( VK_RETURN );
}

/// a full screen game stands over every ordinary window, a borderless one only over those the player has left
bool isOverAll( HWND game ) { return ( GetWindowLongW( game, GWL_EXSTYLE ) & WS_EX_TOPMOST ) != 0; }

bool isPlayerElsewhere()
{
	DWORD process = GetCurrentProcessId();
	GetWindowThreadProcessId( GetForegroundWindow(), &process );		// no window in front leaves it as it is
	return process != GetCurrentProcessId();
}

void runWindow( const Opening &opening, HWND window )
{
	const HDC screen = GetDC( window );
	StepTimes times( opening.loadName );
	std::unique_ptr< Table > table;
	SIZE laidFor = {};
	bool wasInFront = false;		///< a start Windows keeps behind another program still shows its table
	float startedAt[ OPENING_BOARD_TILES ], shown = 0.0f, now = 0.0f, readyAt = -1.0f;
	ULONGLONG drawnAt = GetTickCount64();
	while (StartupProgress::stage < StartupProgress::COVERED)
	{
		MSG message;
		while (PeekMessageW( &message, NULL, 0, 0, PM_REMOVE ))
			DispatchMessageW( &message );

		const RECT place = placeOf( opening );
		const SIZE size = { place.right - place.left, place.bottom - place.top };
		const bool isElsewhere = isPlayerElsewhere();
		wasInFront = wasInFront || !isElsewhere;
		if (IsIconic( opening.game ) || size.cx <= 0 || size.cy <= 0 || ( isOverAll( opening.game ) && wasInFront && isElsewhere ))
		{
			ShowWindow( window, SW_HIDE );
			StartupProgress::isEnded = StartupProgress::stage != StartupProgress::LOADING;		// the game does not wait for a player who has left
			Sleep( FRAME_MILLISECONDS );
			continue;
		}

		const auto lay = [ & ]()
		{
			table.reset( new Table( size.cx, size.cy, *opening.text ) );
			laidFor = size;
			return table->isMade();
		};
		if (!table && !lay())
			break;
		// right over the game and under everything else, its message boxes among it
		const HWND above = GetWindow( opening.game, GW_HWNDPREV );
		const UINT order = above == window ? SWP_NOZORDER : 0;
		SetWindowPos( window, above ? above : HWND_TOP, place.left, place.top, size.cx, size.cy, order | SWP_NOACTIVATE | SWP_SHOWWINDOW );
		if (size.cx != laidFor.cx || size.cy != laidFor.cy)
		{
			table->stretch( screen, size );
			if (!lay())
				break;
		}

		const ULONGLONG clock = GetTickCount64();
		const float milliseconds = (float)( clock - drawnAt ), seconds = milliseconds / 1000.0f;
		drawnAt = clock;
		now += seconds;
		const bool isLoaded = StartupProgress::stage != StartupProgress::LOADING;
		if (!isLoaded)
			times.watch( StartupProgress::steps, milliseconds );
		const float progress = isLoaded ? 1.0f : times.progress();
		const int before = (int)shown;
		shown = OpeningBoard_follow( shown, progress, seconds );
		for (int nth = before; nth < (int)shown; ++nth)
			startedAt[ nth ] = now;
		if (readyAt < 0.0f && isLoaded && (int)shown == OPENING_BOARD_TILES)
			readyAt = now;
		table->draw( screen, startedAt, shown, now, progress, readyAt < 0.0f ? -1.0f : now - readyAt );
		if (readyAt >= 0.0f && now - readyAt >= WAVE_LASTS)
			StartupProgress::isEnded = true;
		if (isKeyPressed( opening.game ))
			StartupProgress::isHurried = true;
		const DWORD spent = (DWORD)( GetTickCount64() - clock );
		if (spent < FRAME_MILLISECONDS)
			Sleep( FRAME_MILLISECONDS - spent );
	}
	ReleaseDC( window, screen );
	if (StartupProgress::stage == StartupProgress::COVERED)
		times.write();
}

void runThread( Opening opening )
{
	Gdiplus::GdiplusStartupInput input;
	ULONG_PTR token;
	if (Gdiplus::GdiplusStartup( &token, &input, NULL ) == Gdiplus::Ok)
	{
		WNDCLASSW kind = {};
		kind.lpfnWndProc = openingProcedure;
		kind.hInstance = opening.instance;
		kind.lpszClassName = WINDOW_CLASS;
		RegisterClassW( &kind );
		const RECT place = placeOf( opening );
		const DWORD order = isOverAll( opening.game ) ? WS_EX_TOPMOST : 0;
		if (HWND window = CreateWindowExW( order | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, WINDOW_CLASS, L"", WS_POPUP, place.left, place.top,
			place.right - place.left, place.bottom - place.top, NULL, NULL, opening.instance, NULL ))
		{
			runWindow( opening, window );
			DestroyWindow( window );
		}
		Gdiplus::GdiplusShutdown( token );
	}
	StartupProgress::isEnded = true;
}

}  // namespace

void OpeningTable_open( HINSTANCE instance, HWND game, bool isWholeScreen, const char *language, const char *loadName )
{
	Opening opening = { instance, game, isWholeScreen, &OPENING_TEXTS[ 0 ], loadName };
	for (const OpeningText &text : OPENING_TEXTS)
		if (_stricmp( text.folder, language ) == 0)
			opening.text = &text;
	StartupProgress::isEnded = false;
	std::thread( runThread, opening ).detach();
}
