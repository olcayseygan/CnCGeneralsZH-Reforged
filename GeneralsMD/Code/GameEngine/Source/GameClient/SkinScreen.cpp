// What an effect skin does to a screen (SkinScreen.h).
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <math.h>

#include "GameClient/BoardPaint.h"
#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/ScreenFilm.h"
#include "GameClient/SkinMark.h"
#include "GameClient/SkinScreen.h"
#include "Lib/Clock.h"

using namespace BoardMotion;
using UIStyle::through;
using UIStyle::settling;

// SkinScreenLook
const char *const THE_SKIN_SCREEN_NAMES[] = { "Plain", "CrateLight", "BurntFrame", "CircuitFrame", "Newspaper", "PouredWord", "OldFilm", "Parade",
	"Satellite", "ScanLines", "BurningStar", NULL };

namespace
{
	const Color BLACK = GameMakeColor( 0, 0, 0, 255 );
	const Real FULL_TURN = 2.0f * PI;
	const Real BOARD_WIDE = 1920.0f, BOARD_TALL = 1080.0f;

	/// one of the skins' own pictures, by its texture's name without the ending
	const Image *pictureOf( const char *name )
	{
		const AsciiString key( name );
		if( const Image *made = TheMappedImageCollection->findImageByName( key ) )
			return made;
		Image *image = newInstance( Image );
		image->setName( key );
		AsciiString texture = key;
		texture.concat( ".tga" );
		image->setFilename( texture );
		Region2D whole = { { 0.0f, 0.0f }, { 1.0f, 1.0f } };
		image->setUV( &whole );
		TheMappedImageCollection->addImage( image );
		return image;
	}

	/// the round soft light the boards are lit with
	const Image *softLight( void ) { return TheMappedImageCollection->findImageByName( "LightSpot" ); }

	/// 0 to 1, always the same for the same seed
	Real scattered( Int seed )
	{
		const Real wave = sinf( seed * 12.9898f ) * 43758.547f;
		return wave - floorf( wave );
	}

	Real shareOfRound( Real at ) { return at - floorf( at ); }

	Color shaded( Color color, Real share ) { return mixed( BLACK, color, min( max( share, 0.0f ), 1.0f ) ); }

	Display::ImageCorner corner( Real x, Real y, Real u, Real v, Color color )
	{
		const Display::ImageCorner made = { x, y, u, v, color };
		return made;
	}

	BoardShape fourCorners( const Display::ImageCorner &first, const Display::ImageCorner &second, const Display::ImageCorner &third, const Display::ImageCorner &fourth )
	{
		BoardShape shape;
		shape.push_back( first );
		shape.push_back( second );
		shape.push_back( third );
		shape.push_back( fourth );
		return shape;
	}

	void soft( const BoardPaint &paint, Real x, Real y, Real wide, Real tall, Color color, Real share )
	{
		paint.light( softLight(), boardAround( x, y, wide, tall ), color, share );
	}
}

//-------------------------------------------------------------------------------------------------
// The crate: its film covers the whole screen, so what is on it stands in the film's own 1920 by 1080.
//-------------------------------------------------------------------------------------------------
namespace
{
	/// rays that fan out upward, brightest in their middle and gone at their sides and their top
	void drawRays( const BoardPaint &paint, Real middle, Real foot, Real halfFoot, Real top, Real halfTop, Real from, Color color )
	{
		enum { SLICES = 16 };
		static const Real SHOWN = 0.5f;			// of the picture's width, so that it can drift
		static const Real TIP = 0.01f;			// down from its dark top row, which the bright bottom one would shine into
		for( Int slice = 0; slice < SLICES; ++slice )
		{
			const Real left = (Real)slice / SLICES, right = (Real)( slice + 1 ) / SLICES;
			const Real footLeft = middle + halfFoot * ( 2.0f * left - 1.0f ), footRight = middle + halfFoot * ( 2.0f * right - 1.0f );
			const Real topLeft = middle + halfTop * ( 2.0f * left - 1.0f ), topRight = middle + halfTop * ( 2.0f * right - 1.0f );
			const Color atLeft = shaded( color, sinf( PI * left ) ), atRight = shaded( color, sinf( PI * right ) );
			paint.shape( pictureOf( "SkinScreenRays" ), fourCorners( corner( topLeft, top, from + SHOWN * left, TIP, atLeft ), corner( topRight, top, from + SHOWN * right, TIP, atRight ),
				corner( footRight, foot, from + SHOWN * right, 1.0f, atRight ), corner( footLeft, foot, from + SHOWN * left, 1.0f, atLeft ) ), Display::DRAW_IMAGE_ADDITIVE );
		}
	}
}

void SkinScreen_drawCrateLight( Real seconds, Real burst )
{
	enum { FANS = 3, MOTES = 40 };
	static const Color AMBER = GameMakeColor( 255, 150, 36, 255 ), HONEY = GameMakeColor( 255, 205, 118, 255 );
	static const Real STARTS = 0.2f, GOES_OUT = 1.6f, REACH = 700.0f, MOTE_LIVES = 2.4f, MOTE_CLIMBS = 460.0f;
	static const Real LID_FIRST = 492.0f, LID_LAST = 432.0f, HALF_FIRST = 250.0f, HALF_LAST = 295.0f, FLOOR = 830.0f;		// the film comes nearer
	const BoardPaint paint;
	const Real unit = ScreenFilm_pixel() / paint.scale();
	const auto placeX = [ & ]( Real x ) { return paint.boardX( TheDisplay->getWidth() / 2.0f ) + ( x - BOARD_WIDE / 2 ) * unit; };
	const auto placeY = [ & ]( Real y ) { return paint.boardY( TheDisplay->getHeight() / 2.0f ) + ( y - BOARD_TALL / 2 ) * unit; };
	const Real nearer = min( seconds / burst, 1.0f ), rise = smooth( through( seconds, STARTS, burst - STARTS ) );
	const Real share = rise * ( seconds < burst ? 1.0f : fading( seconds, burst, GOES_OUT ) );
	const Real middle = placeX( BOARD_WIDE / 2 ), lid = placeY( between( LID_FIRST, LID_LAST, nearer ) ), half = between( HALF_FIRST, HALF_LAST, nearer ) * unit;
	const Real breath = 0.92f + 0.08f * sinf( seconds * 3.1f );

	soft( paint, middle, placeY( FLOOR ), half * 5.0f, half * 1.1f, AMBER, 0.42f * share * breath );
	soft( paint, middle, lid - REACH * 0.2f * rise * unit, half * 4.4f, REACH * 1.5f * unit, AMBER, 0.5f * share );
	for( Int fan = 0; fan < FANS; ++fan )
	{
		const Real drift = 0.25f + 0.2f * sinf( seconds * ( 0.35f + 0.17f * fan ) + 2.1f * fan );
		drawRays( paint, middle, lid + 6.0f * unit, half * ( 0.96f - 0.2f * fan ), lid - REACH * ( 1.0f - 0.16f * fan ) * rise * unit, half * ( 1.7f + 0.35f * fan ),
			drift, shaded( fan == 0 ? AMBER : HONEY, ( 0.8f - 0.16f * fan ) * share * breath ) );
	}
	soft( paint, middle, lid, half * 2.7f, 46.0f * unit, HONEY, 0.95f * share );			// the crack under the lid
	soft( paint, middle, lid, half * 2.2f, 14.0f * unit, GameMakeColor( 255, 236, 190, 255 ), share );
	for( Int mote = 0; mote < MOTES; ++mote )
	{
		const Real life = shareOfRound( seconds / MOTE_LIVES * ( 0.7f + 0.6f * scattered( mote + 200 ) ) + scattered( mote ) );
		const Real sway = 16.0f * sinf( seconds * 1.7f + 5.0f * mote ), side = 2.0f * scattered( mote + 100 ) - 1.0f;
		const Real size = ( 7.0f + 9.0f * scattered( mote + 300 ) ) * unit;
		soft( paint, middle + side * half * ( 0.85f + 0.6f * life ) + sway * unit, lid - MOTE_CLIMBS * life * rise * unit, size, size, HONEY, sinf( PI * life ) * share );
	}
}

//-------------------------------------------------------------------------------------------------
// The card's frames.
//-------------------------------------------------------------------------------------------------
namespace
{
	/// a card as it turns: places round its middle in the film's pixels, across them narrower the more it faces away
	struct TurnedCard
	{
		const BoardPaint paint;
		Real x, y, unit, facing;
		Real halfWide, halfTall;		///< in the film's pixels

		TurnedCard( const IRegion2D &card, Real whole ) :
			x( paint.boardX( ( card.lo.x + card.hi.x ) / 2.0f ) ), y( paint.boardY( ( card.lo.y + card.hi.y ) / 2.0f ) ), unit( ScreenFilm_pixel() / paint.scale() ),
			facing( ( card.hi.x - card.lo.x ) / whole ), halfWide( whole / ScreenFilm_pixel() / 2 ), halfTall( ( card.hi.y - card.lo.y ) / ScreenFilm_pixel() / 2 ) {}
		Real across( Real right ) const { return x + right * unit * facing; }
		Real down( Real below ) const { return y + below * unit; }
	};

	/// how brightly a place of an ember's edge glows: slow waves that cross each other
	Real smoulder( Real place, Real seconds )
	{
		const Real waves = 0.5f + 0.27f * sinf( place * 19.0f + seconds * 1.6f ) + 0.23f * sinf( place * 43.0f - seconds * 2.7f + 1.3f );
		return 0.18f + 0.82f * waves * waves;
	}
}

void SkinScreen_drawBurntFrame( const IRegion2D &card, Real whole, Real seconds )
{
	enum { SIDES = 4, SLICES = 26, SPARKS = 22 };
	static const Real OUTSIDE = 14.0f, INSIDE = 62.0f;			// film pixels the burnt strip reaches either way of the card's edge
	static const Real CHAR_FOOT = 0.49f, EMBER_TOP = 0.51f, EMBER_FOOT = 0.99f;		// the picture's upper half is the char, its lower the light in it
	static const Color EMBER = GameMakeColor( 255, 255, 255, 255 ), SPARK = GameMakeColor( 255, 140, 40, 255 );
	const TurnedCard turned( card, whole );
	const Image *burnt = pictureOf( "SkinScreenBurnt" );
	const Real wide = turned.halfWide, tall = turned.halfTall;
	for( Int side = 0; side < SIDES; ++side )
	{
		const Bool isLevel = side % 2 == 0;
		const Real out = side == 0 || side == 3 ? -1.0f : 1.0f, along = isLevel ? wide : tall, edge = isLevel ? tall : wide;
		const Real first = 0.27f * side, spanned = along / ( 2.0f * tall );			// of the picture's length: no two sides alike
		for( Int slice = 0; slice < SLICES; ++slice )
		{
			BoardShape strip[ 2 ];
			for( Int end = 0; end < 2; ++end )
				for( Int depth = 0; depth < 2; ++depth )
				{
					const Real share = (Real)( slice + ( end != depth ? 1 : 0 ) ) / SLICES;			// round the four corners in turn
					const Real place = ( 2.0f * share - 1.0f ) * ( along + OUTSIDE ), off = out * ( end == 0 ? edge + OUTSIDE : edge - INSIDE );
					const Real x = turned.across( isLevel ? place : off ), y = turned.down( isLevel ? off : place );
					const Real u = shareOfRound( first ) * ( 1.0f - spanned ) + share * spanned;
					strip[ 0 ].push_back( corner( x, y, u, end == 0 ? 0.0f : CHAR_FOOT, BoardPaint::WHITE ) );
					strip[ 1 ].push_back( corner( x, y, u, end == 0 ? EMBER_TOP : EMBER_FOOT, shaded( EMBER, smoulder( side + share * along / tall, seconds ) ) ) );
				}
			turned.paint.shape( burnt, strip[ 0 ] );
			turned.paint.shape( burnt, strip[ 1 ], Display::DRAW_IMAGE_ADDITIVE );
		}
	}
	for( Int spark = 0; spark < SPARKS; ++spark )
	{
		const Real round = seconds / ( 1.6f + scattered( spark ) ) + scattered( spark + 50 ), life = shareOfRound( round );
		const Int seed = spark * 131 + REAL_TO_INT_FLOOR( round ) * 17;
		const Bool isLevel = scattered( seed ) < 0.45f;
		const Real place = 2.0f * scattered( seed + 1 ) - 1.0f, out = scattered( seed + 2 ) < 0.5f ? -1.0f : 1.0f;
		const Real x = ( isLevel ? place : out ) * wide + 26.0f * life * sinf( seed + 6.0f * life ), y = ( isLevel ? out : place ) * tall - 170.0f * life;
		const Real size = ( 10.0f - 6.0f * life ) * turned.unit;
		soft( turned.paint, turned.across( x ), turned.down( y ), size, size, SPARK, 1.0f - life * life );
	}
}

namespace
{
	/// one track round a card, closed: its corners cut, and the middle of each side one step nearer to the card's middle
	std::vector<Coord2D> trackRound( Real halfWide, Real halfTall, Real steppedShare )
	{
		enum { SIDES = 4 };
		static const Real CUT = 30.0f, STEP = 9.0f;
		std::vector<Coord2D> track;
		for( Int side = 0; side < SIDES; ++side )
		{
			const Real along = side % 2 == 0 ? halfWide : halfTall, off = side % 2 == 0 ? halfTall : halfWide, stepped = along * steppedShare;
			const Real places[][ 2 ] = { { CUT - along, off }, { -stepped, off }, { STEP - stepped, off - STEP }, { stepped - STEP, off - STEP }, { stepped, off }, { along - CUT, off } };
			for( size_t i = 0; i < ARRAY_SIZE( places ); ++i )
			{
				// the top side, turned a quarter for each one after it
				Real x = places[ i ][ 0 ], y = -places[ i ][ 1 ];
				for( Int quarter = 0; quarter < side; ++quarter )
				{
					const Real turned = x;
					x = -y;
					y = turned;
				}
				const Coord2D place = { x, y };
				track.push_back( place );
			}
		}
		track.push_back( track.front() );
		return track;
	}

	Real lengthOf( const std::vector<Coord2D> &track )
	{
		Real length = 0.0f;
		for( size_t i = 1; i < track.size(); ++i )
			length += hypotf( track[ i ].x - track[ i - 1 ].x, track[ i ].y - track[ i - 1 ].y );
		return length;
	}

	Coord2D placeAlong( const std::vector<Coord2D> &track, Real distance )
	{
		for( size_t i = 1; i < track.size(); ++i )
		{
			const Coord2D &from = track[ i - 1 ], &to = track[ i ];
			const Real length = hypotf( to.x - from.x, to.y - from.y );
			if( distance <= length )
			{
				const Coord2D place = { between( from.x, to.x, distance / length ), between( from.y, to.y, distance / length ) };
				return place;
			}
			distance -= length;
		}
		return track.back();
	}
}

void SkinScreen_drawCircuitFrame( const IRegion2D &card, Real whole, Real seconds, Color color )
{
	enum { TRACKS = 3, LIGHTS = 3, TAIL = 16 };
	static const Real BAND = 58.0f, FIRST = 9.0f, APART = 17.0f, TRACK_THICK = 2.6f, PAD = 9.0f, HOLE = 4.0f, RUN = 210.0f, TAIL_STEP = 9.0f, HEAD = 34.0f;
	static const Real STEPPED[ TRACKS ] = { 0.72f, 0.58f, 0.40f };
	static const Color BOARD = GameMakeColor( 6, 20, 17, 246 );
	const TurnedCard turned( card, whole );
	const BoardPaint &paint = turned.paint;
	const Real wide = turned.halfWide, tall = turned.halfTall;
	const BoardBox strips[] = { { -wide, -tall, wide, BAND - tall }, { -wide, tall - BAND, wide, tall }, { -wide, BAND - tall, BAND - wide, tall - BAND }, { wide - BAND, BAND - tall, wide, tall - BAND } };
	for( size_t i = 0; i < ARRAY_SIZE( strips ); ++i )
		paint.fill( boardBox( turned.across( strips[ i ].left ), turned.down( strips[ i ].top ), turned.across( strips[ i ].right ), turned.down( strips[ i ].bottom ) ), BOARD );
	for( Real edge : { 0.0f, BAND } )
		paint.frame( BoardShape_box( boardBox( turned.across( edge - wide ), turned.down( edge - tall ), turned.across( wide - edge ), turned.down( tall - edge ) ), color ), 3.0f * turned.unit, color );
	for( Int track = 0; track < TRACKS; ++track )
	{
		const Real in = FIRST + APART * track;
		const std::vector<Coord2D> way = trackRound( wide - in, tall - in, STEPPED[ track ] );
		for( size_t i = 1; i < way.size(); ++i )
			paint.line( turned.across( way[ i - 1 ].x ), turned.down( way[ i - 1 ].y ), turned.across( way[ i ].x ), turned.down( way[ i ].y ), TRACK_THICK * turned.unit, mixed( BOARD, color, 0.42f ) );
		for( size_t i = 1; i < way.size(); i += 3 )			// a soldered hole where a side steps
		{
			const Real x = turned.across( way[ i ].x ), y = turned.down( way[ i ].y );
			paint.fill( boardAround( x, y, PAD * turned.unit * turned.facing, PAD * turned.unit ), mixed( BOARD, color, 0.75f ) );
			paint.fill( boardAround( x, y, HOLE * turned.unit * turned.facing, HOLE * turned.unit ), BOARD );
		}
		const Real length = lengthOf( way ), onward = track % 2 == 0 ? 1.0f : -1.0f;
		for( Int light = 0; light < LIGHTS; ++light )
			for( Int step = TAIL; step >= 0; --step )
			{
				const Real left = 1.0f - (Real)step / ( TAIL + 1 );
				const Real distance = shareOfRound( ( onward * ( RUN * seconds * ( 1.0f + 0.22f * track ) - TAIL_STEP * step ) ) / length + ( light + 0.31f * track ) / LIGHTS ) * length;
				const Coord2D place = placeAlong( way, distance );
				const Real size = HEAD * ( step == 0 ? 1.0f : 0.5f * left ) * turned.unit;
				soft( paint, turned.across( place.x ), turned.down( place.y ), size * turned.facing, size, step == 0 ? BoardPaint::WHITE : color, step == 0 ? 0.9f : left );
			}
	}
}

//-------------------------------------------------------------------------------------------------
// The verdict.
//-------------------------------------------------------------------------------------------------
namespace
{
	const Real PAGE_WIDE = 1120.0f, PAGE_TALL = 1000.0f;
	const Real PAGE_FROM = 0.05f, PAGE_IN = 0.8f, PAGE_TURNS = 3.0f;
	const Real SPUN = PAGE_FROM + PAGE_IN;

	/// a page on its way: shares of it, 0 to 1 from its upper left corner, to places on the board
	struct TurnedPage
	{
		Real turn, size;
		Display::ImageCorner at( Real across, Real down, Real u, Real v, Color color, Real shift = 0.0f ) const
		{
			const Real x = ( across - 0.5f ) * PAGE_WIDE * size, y = ( down - 0.5f ) * PAGE_TALL * size;
			return corner( BOARD_WIDE / 2 + shift + x * cosf( turn ) - y * sinf( turn ), BOARD_TALL / 2 + shift + x * sinf( turn ) + y * cosf( turn ), u, v, color );
		}
		BoardShape part( const BoardBox &box, const BoardBox &shown, Color color, Real shift = 0.0f ) const
		{
			return fourCorners( at( box.left, box.top, shown.left, shown.top, color, shift ), at( box.right, box.top, shown.right, shown.top, color, shift ),
				at( box.right, box.bottom, shown.right, shown.bottom, color, shift ), at( box.left, box.bottom, shown.left, shown.bottom, color, shift ) );
		}
	};
}

Real SkinScreen_clock( void )
{
	static const UnsignedInt STARTS_OVER = 480000;		// a whole number of the bands, the lines' creeps and the star's sixteen pictures
	return ( Clock_Milliseconds() % STARTS_OVER ) * 0.001f;
}

BoardBox SkinScreen_cropped( const Image *photograph, const BoardBox &part, const BoardBox &shown )
{
	const Real wide = photograph->getImageWidth() * part.width(), tall = photograph->getImageHeight() * part.height();
	const Real scale = max( shown.width() / wide, shown.height() / tall );
	return boardAround( part.middleX(), part.middleY(), part.width() * shown.width() / ( wide * scale ), part.height() * shown.height() / ( tall * scale ) );
}

void SkinScreen_drawNewspaper( const Image *photograph, const BoardBox &part, const UnicodeString &word, Real seconds, Real share )
{
	enum { LARGEST = 230, SMALLEST = 60 };
	static const Real SHADOW = 26.0f, HEADLINE = 392.0f, ROOM = 1010.0f, WORD_IN = 0.12f, BACKDROP = 0.38f;
	static const Color INK = GameMakeColor( 26, 23, 20, 255 );
	const BoardBox whole = boardBox( 0.0f, 0.0f, 1.0f, 1.0f ), picture = boardBox( 0.05f, 0.445f, 0.63f, 0.905f );
	const Real arrived = landing( through( seconds, PAGE_FROM, PAGE_IN ) );
	const TurnedPage page = { -FULL_TURN * PAGE_TURNS * ( 1.0f - arrived ), arrived };
	const BoardPaint paint;
	paint.fill( paint.screen(), faded( BLACK, share ) );
	if( photograph )
	{
		const BoardBox backdrop = SkinScreen_cropped( photograph, part, paint.screen() );
		paint.picture( photograph, paint.screen(), faded( BoardPaint::WHITE, BACKDROP * share * through( seconds, 0.0f, PAGE_FROM + PAGE_IN / 2 ) ), Display::DRAW_IMAGE_ALPHA, NULL, &backdrop );
	}
	paint.shape( NULL, page.part( whole, whole, faded( BLACK, 0.5f * share ), SHADOW * arrived ) );
	paint.shape( pictureOf( "SkinScreenPage" ), page.part( whole, whole, faded( BoardPaint::WHITE, share ) ) );
	// the grey is drawn without an alpha, so it goes at once when the page fades
	if( photograph && share >= 1.0f )
		paint.shape( photograph, page.part( picture, part, BoardPaint::WHITE ), Display::DRAW_IMAGE_GRAYSCALE );
	const Real printed = share * through( seconds, SPUN, WORD_IN );
	if( printed > 0.0f )
		paint.words( BOARD_WIDE / 2, HEADLINE, word, paint.fitting( word, LARGEST, SMALLEST, ROOM ), faded( INK, printed ), HOME_CENTRE );
}

namespace
{
	const Real POUR_FROM = 0.25f, POUR_TAKES = 0.8f;
	const Real COLD_AFTER = 1.0f;			///< its last light

	/// how much heat is left in metal that stands since that long
	Real heatLeft( Real since ) { return 1.0f - through( since, 0.0f, COLD_AFTER ); }
}

RGBColor SkinScreen_pouredMetal( Real down, Real seconds, Real &strength )
{
	static const struct { Real heat; RGBColor color; } GLOWS[] = { { 0.0f, { 0.0f, 0.0f, 0.0f } }, { 0.22f, { 0.24f, 0.03f, 0.01f } }, { 0.5f, { 0.86f, 0.20f, 0.03f } },
		{ 0.78f, { 1.0f, 0.60f, 0.12f } }, { 1.0f, { 1.0f, 0.95f, 0.70f } } };
	static const RGBColor MOULD = { 0.09f, 0.07f, 0.06f };
	static const Real MOULD_STRENGTH = 0.8f, SHINE_AT = 0.24f, SHINE_WIDE = 0.10f;
	const Real since = seconds - POUR_FROM - POUR_TAKES * ( 1.0f - down );
	if( since < 0.0f )
	{
		strength = MOULD_STRENGTH;
		return MOULD;
	}
	strength = 1.0f;
	const Real heat = heatLeft( since );
	size_t above = 1;
	while( above + 1 < ARRAY_SIZE( GLOWS ) && GLOWS[ above ].heat < heat )
		++above;
	const RGBColor &from = GLOWS[ above - 1 ].color, &to = GLOWS[ above ].color;
	const Real way = ( heat - GLOWS[ above - 1 ].heat ) / ( GLOWS[ above ].heat - GLOWS[ above - 1 ].heat );
	// cold it is dark iron, lit from above, with one bright line where its edge is rounded
	const Real off = ( down - SHINE_AT ) / SHINE_WIDE, iron = ( 0.44f - 0.32f * down + 0.42f * expf( -off * off ) ) * powf( 1.0f - heat, 3.0f );
	const RGBColor color = { min( between( from.red, to.red, way ) + iron, 1.0f ), min( between( from.green, to.green, way ) + iron * 0.96f, 1.0f ), min( between( from.blue, to.blue, way ) + iron * 0.94f, 1.0f ) };
	return color;
}

void SkinScreen_drawGlowOfMetal( const BoardBox &word, Real seconds, Real share )
{
	static const Color HOT = GameMakeColor( 255, 104, 20, 255 );
	const BoardPaint paint;
	const Real poured = through( seconds, POUR_FROM, POUR_TAKES ), warm = poured * heatLeft( seconds - POUR_FROM - POUR_TAKES );
	soft( paint, word.middleX(), word.middleY(), word.width() * 1.5f, word.height() * 2.6f, HOT, 0.62f * warm * share );
}

void SkinScreen_drawPouring( const BoardBox &word, Real seconds, Real share )
{
	enum { STREAMS = 3, SPARKS = 16 };
	static const Color CORE = GameMakeColor( 255, 236, 168, 255 ), EDGE = GameMakeColor( 255, 120, 24, 255 );
	static const Real LADLE = 330.0f, FALLS_IN = 0.22f, THINS = 0.14f, SPARK_LIVES = 0.5f, SPARK_FLIES = 210.0f, GRAVITY = 900.0f;
	const Real ends = POUR_FROM + POUR_TAKES;
	const Real poured = through( seconds, POUR_FROM, POUR_TAKES ), level = between( word.bottom, word.top, poured );
	if( seconds > ends + SPARK_LIVES || seconds <= POUR_FROM - FALLS_IN )
		return;
	const BoardPaint paint;
	const Real thick = 1.0f - through( seconds, ends - THINS, THINS ), ladle = word.top - LADLE;
	const Real tip = between( ladle, level, through( seconds, POUR_FROM - FALLS_IN, FALLS_IN ) );
	for( Int stream = 0; stream < STREAMS; ++stream )
	{
		const Real x = between( word.left, word.right, ( stream + 0.5f ) / STREAMS ), wide = ( 15.0f + 2.5f * sinf( seconds * 31.0f + stream ) ) * thick;
		if( thick > 0.0f )
		{
			soft( paint, x, ( ladle + tip ) / 2, wide * 8.0f, ( tip - ladle ) * 1.5f, EDGE, 0.4f * share );
			paint.fadeDown( boardAround( x, ( ladle + tip ) / 2, wide, tip - ladle ), faded( CORE, 0.0f ), faded( CORE, share ) );
			soft( paint, x, tip, 190.0f, 90.0f, EDGE, share );
		}
		for( Int spark = 0; spark < SPARKS; ++spark )
		{
			const Real born = POUR_FROM + POUR_TAKES * scattered( stream * 97 + spark ), age = seconds - born;
			if( age < 0.0f || age > SPARK_LIVES )
				continue;
			const Real way = FULL_TURN * scattered( stream * 31 + spark + 7 ), speed = SPARK_FLIES * ( 0.6f + scattered( spark + 400 ) );
			const Real from = between( word.bottom, word.top, through( born, POUR_FROM, POUR_TAKES ) ), size = 13.0f * ( 1.0f - age / SPARK_LIVES );
			soft( paint, x + cosf( way ) * speed * age, from - fabsf( sinf( way ) ) * speed * 1.6f * age + GRAVITY * age * age / 2, size, size, CORE, share );
		}
	}
}

namespace
{
	const Real FILM_RUNS = 16.0f;			///< pictures a second
}

Coord2D SkinScreen_filmJump( Real seconds )
{
	static const Real WEAVES = 5.0f, SLIPS = 34.0f, SLIP_CHANCE = 0.07f;
	const Int picture = REAL_TO_INT_FLOOR( seconds * FILM_RUNS );
	const Coord2D jump = { WEAVES * ( 2.0f * scattered( picture ) - 1.0f ), WEAVES * ( 2.0f * scattered( picture + 500 ) - 1.0f ) + ( scattered( picture + 900 ) < SLIP_CHANCE ? SLIPS : 0.0f ) };
	return jump;
}

void SkinScreen_drawFilmWear( Real seconds, Real share )
{
	enum { SCRATCHES = 4, SHEETS_ACROSS = 2 };
	static const Color SCRATCH = GameMakeColor( 235, 232, 224, 255 );
	const BoardPaint paint;
	const BoardBox &screen = paint.screen();
	const Int picture = REAL_TO_INT_FLOOR( seconds * FILM_RUNS );
	paint.fill( screen, faded( BLACK, 0.20f * scattered( picture + 40 ) * share ) );			// the lamp flickers

	// one of the sheets of dirt, turned over by chance
	const Real side = 1.0f / SHEETS_ACROSS;
	const Int sheet = REAL_TO_INT_FLOOR( scattered( picture + 77 ) * SHEETS_ACROSS * SHEETS_ACROSS );
	BoardBox dirt = boardBox( side * ( sheet % SHEETS_ACROSS ), side * ( sheet / SHEETS_ACROSS ), side * ( sheet % SHEETS_ACROSS + 1 ), side * ( sheet / SHEETS_ACROSS + 1 ) );
	if( scattered( picture + 78 ) < 0.5f )
		std::swap( dirt.left, dirt.right );
	if( scattered( picture + 79 ) < 0.5f )
		std::swap( dirt.top, dirt.bottom );
	paint.picture( pictureOf( "SkinScreenDirt" ), screen, faded( BoardPaint::WHITE, share ), Display::DRAW_IMAGE_ALPHA, NULL, &dirt );

	for( Int scratch = 0; scratch < SCRATCHES; ++scratch )
	{
		const Int spell = REAL_TO_INT_FLOOR( seconds * ( 1.1f + 0.5f * scattered( scratch ) ) + scattered( scratch + 10 ) );			// it stays a while, then another comes
		const Real x = between( screen.left, screen.right, scattered( spell * 13 + scratch * 5 ) ) + 7.0f * sinf( picture * 0.7f + scratch );
		const Real seen = 0.42f * scattered( picture * 3 + scratch );
		paint.fill( boardAround( x, screen.middleY(), 1.6f, screen.height() ), faded( scratch % 2 == 0 ? SCRATCH : BLACK, seen * share ) );
	}
	paint.picture( pictureOf( "SkinScreenGate" ), screen, faded( BoardPaint::WHITE, share ) );
}

void SkinScreen_drawParade( const std::vector<AsciiString> &units, Real seconds )
{
	static const Color HOUSE = GameMakeColor( 0x2a, 0x6e, 0xd8, 0xff );
	static const Real STARTS = 0.15f, SPEED = 560.0f, APART = 470.0f, WIDE = 430.0f, TALL = 340.0f, TOP = 270.0f, SIDEWAYS = 0.55f;
	if( units.empty() )
		return;
	const BoardPaint paint;
	const BoardBox &screen = paint.screen();
	const Int side = REAL_TO_INT( WIDE * paint.scale() ), high = REAL_TO_INT( TALL * paint.scale() );
	const Real gone = max( seconds - STARTS, 0.0f ) * SPEED, column = max( APART * units.size(), screen.width() + APART );
	for( size_t each = 0; each < units.size(); ++each )
	{
		const Real walked = gone - APART * each;
		if( walked <= 0.0f )
			continue;
		const Real left = screen.right - fmodf( walked, column );			// in again on the right when it is out on the left
		if( left > screen.left - WIDE )
			TheDisplay->drawModelPreview( units[ each ], 0, HOUSE, paint.pixelsX( left ), paint.pixelsY( TOP ), side, high, SIDEWAYS, FALSE, "MOVING" );
	}
}

//-------------------------------------------------------------------------------------------------
// The loading board's map, the minimap and the star.
//-------------------------------------------------------------------------------------------------
Int SkinScreen_descent( Real seconds, SkinScreenDescent *steps, Int &height )
{
	static const Real NEARER = 8.0f;			///< each picture shows that much more of the ground than the next
	static const Real STEP_FROM[ SKIN_SCREEN_DESCENT_STEPS - 1 ] = { 0.45f, 1.0f, 1.55f }, STEP_TAKES = 0.4f;
	static const Real SEEN_FROM = 0.14f, SEEN_WHOLE = 0.34f, MAP_HEIGHT = 4.0f;			// kilometres
	static const char *const PICTURES[ SKIN_SCREEN_DESCENT_STEPS ] = { "SkinScreenOrbit", "SkinScreenCoast", "SkinScreenLand", NULL };
	Real down = 0.0f;
	for( Int step = 0; step < SKIN_SCREEN_DESCENT_STEPS - 1; ++step )
		down += smooth( through( seconds, STEP_FROM[ step ], STEP_TAKES ) );
	const Real view = powf( NEARER, SKIN_SCREEN_DESCENT_STEPS - 1 - down );			// how much is seen, 1 being the map
	height = REAL_TO_INT( MAP_HEIGHT * view );
	Int drawn = 0;
	for( Int each = 0; each < SKIN_SCREEN_DESCENT_STEPS; ++each )
	{
		const Real wide = powf( NEARER, (Real)( SKIN_SCREEN_DESCENT_STEPS - 1 - each ) );
		SkinScreenDescent step;
		step.picture = PICTURES[ each ] ? pictureOf( PICTURES[ each ] ) : NULL;
		step.reach = min( wide / view, 1.0f );
		step.seen = min( view / wide, 1.0f );
		step.strength = each == 0 ? 1.0f : smooth( through( step.reach, SEEN_FROM, SEEN_WHOLE - SEEN_FROM ) );
		if( step.strength <= 0.0f )
			break;
		if( step.reach >= 1.0f && step.strength >= 1.0f )
			drawn = 0;			// it hides all under it
		steps[ drawn++ ] = step;
	}
	return drawn;
}

//-------------------------------------------------------------------------------------------------
namespace
{
	struct Stamp
	{
		SkinMarkLook look;
		Coord2D middle;
		UnsignedInt bornMs;
	};
	std::vector<Stamp> s_stamps;

	Real ageOf( const Stamp &stamp ) { return ( Clock_Milliseconds() - stamp.bornMs ) * 0.001f; }
}

void SkinScreen_addStamp( const SkinMarkLook &look, const Coord2D &middle )
{
	const Stamp fresh = { look, middle, Clock_Milliseconds() };
	s_stamps.push_back( fresh );
}

void SkinScreen_drawStamps( void )
{
	s_stamps.erase( std::remove_if( s_stamps.begin(), s_stamps.end(), []( const Stamp &stamp ) { return ageOf( stamp ) >= stamp.look.delay + stamp.look.seconds; } ), s_stamps.end() );
	if( s_stamps.empty() )
		return;
	const BoardPaint paint;
	for( const Stamp &stamp : s_stamps )
	{
		SkinMarkPose pose;
		if( !SkinMark_at( stamp.look, ageOf( stamp ), 0.0f, FALSE, pose ) )
			continue;
		const Color own = stamp.look.color != 0 ? stamp.look.color : BoardPaint::WHITE;
		const Real half = stamp.look.size * pose.width / 2.0f, along = half * cosf( pose.angle ), down = half * sinf( pose.angle );
		const auto turned = [ & ]( Real right, Real below )
		{
			return corner( stamp.middle.x + right * along - below * down, stamp.middle.y + right * down + below * along, ( right + 1.0f ) / 2.0f, ( below + 1.0f ) / 2.0f,
				faded( own, pose.strength ) );
		};
		paint.shape( pictureOf( stamp.look.picture.str() ), fourCorners( turned( -1.0f, -1.0f ), turned( 1.0f, -1.0f ), turned( 1.0f, 1.0f ), turned( -1.0f, 1.0f ) ),
			stamp.look.adds ? Display::DRAW_IMAGE_ADDITIVE : Display::DRAW_IMAGE_ALPHA );
	}
}

void SkinScreen_clearStamps( void )
{
	s_stamps.clear();
}

//-------------------------------------------------------------------------------------------------
void SkinScreen_drawScanLines( const IRegion2D &map, Real seconds )
{
	enum { LINE_APART = 3, BAND_STEPS = 8 };
	static const Color DARK = GameMakeColor( 0, 0, 0, 46 );
	static const Real CREEPS = 4.0f, BAND_PASSES = 5.0f, BAND_SHARE = 0.2f, BAND_LIGHT = 26.0f;
	const Int wide = map.hi.x - map.lo.x, tall = map.hi.y - map.lo.y;
	if( wide <= 0 || tall <= 0 )
		return;
	for( Int y = map.lo.y + REAL_TO_INT_FLOOR( seconds * CREEPS ) % LINE_APART; y < map.hi.y; y += LINE_APART )
		TheDisplay->drawFillRect( map.lo.x, y, wide, 1, DARK );
	// the brighter band that rolls down an old tube, its foot the brightest
	const Real step = tall * BAND_SHARE / BAND_STEPS, foot = map.lo.y + shareOfRound( seconds / BAND_PASSES ) * tall * ( 1.0f + BAND_SHARE );
	for( Int each = 0; each < BAND_STEPS; ++each )
	{
		const Int top = max( REAL_TO_INT( foot - step * ( each + 1 ) ), map.lo.y ), end = min( REAL_TO_INT( foot - step * each ), map.hi.y );
		if( end > top )
			TheDisplay->drawFillRect( map.lo.x, top, wide, end - top, GameMakeColor( 190, 255, 215, REAL_TO_INT( BAND_LIGHT * ( BAND_STEPS - each ) / BAND_STEPS ) ) );
	}
}

void SkinScreen_drawStarFire( const IRegion2D &star, Real seconds, Int seed )
{
	enum { ACROSS = 4 };
	static const Real PLAYS = 9.0f, WIDE = 2.1f, ABOVE = 1.25f, BELOW = 0.32f;			// of the star's own size
	const Real side = 1.0f / ACROSS, wide = (Real)( star.hi.x - star.lo.x ), tall = (Real)( star.hi.y - star.lo.y );
	const Int picture = ( REAL_TO_INT_FLOOR( seconds * PLAYS ) + REAL_TO_INT_FLOOR( scattered( seed ) * ACROSS * ACROSS ) ) % ( ACROSS * ACROSS );
	const Real u = side * ( picture % ACROSS ), v = side * ( picture / ACROSS ), middle = ( star.lo.x + star.hi.x ) / 2.0f;
	const Real left = middle - wide * WIDE / 2, right = middle + wide * WIDE / 2, top = star.lo.y - tall * ABOVE, foot = star.hi.y + tall * BELOW;
	const Display::ImageCorner first = corner( left, top, u, v, BoardPaint::WHITE ), third = corner( right, foot, u + side, v + side, BoardPaint::WHITE );
	const std::vector<Display::ImageCorner> triangles = { first, corner( right, top, u + side, v, BoardPaint::WHITE ), third, first, third, corner( left, foot, u, v + side, BoardPaint::WHITE ) };
	TheDisplay->drawImageTriangles( pictureOf( "SkinScreenStarFire" ), triangles, Display::DRAW_IMAGE_ADDITIVE );
}
