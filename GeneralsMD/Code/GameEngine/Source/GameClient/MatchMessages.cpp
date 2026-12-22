// The match's words (MatchMessages.h): chat, the event feed and the refusal, one model for all three.
// Chat's open box stands over the money tab; shut, its fresh lines keep the same rows on a black band, so
// nothing moves when Enter opens it.  A feed plate grows from the screen's left edge to its last word.
// Every measure below is in pixels at 1080 on the command bar (experiments' README-inmatch.md has the
// approved picture) and is scaled with the bar; the pieces come from Tools/hud_match_chat.py.
//
// Thread: LOGIC-THREAD.md.  What the match says is queued past the tick and added on the main thread; the
// drawing reads the logic frame and, for a click, an object's place, nothing else of the logic's.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/MatchMessages.h"

#include "Common/GlobalData.h"
#include "Common/LogicThread.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OptionsCatalog.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingTemplate.h"
#include "Common/UnicodeString.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarKeyGrid.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GroupPanel.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/PlayerColorScheme.h"
#include "GameClient/TouchControls.h"
#include "GameClient/UIStyle.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameInfo.h"

#include "Lib/Clock.h"

#include <string>
#include <vector>

namespace
{
	/// a rectangle at 1080, where the bar's own painting has it
	struct Place
	{
		Real x, y, w, h;
	};

	const Real PIECE_MARGIN = 8.0f;											///< the shadow round a box or a plate, in its picture
	const Place BOX = { 566.0f, 566.0f, 818.0f, 246.0f };
	const Place HISTORY = { 580.0f, 580.0f, 742.0f, 166.0f };
	const Place ENTRY = { 866.0f, 758.0f, 358.0f, 40.0f };
	const Real ENTRY_INSET = 10.0f;											///< and the field's own two pixels
	const Real ROW = 22.0f, ROW_INSET = 10.0f, ROW_FOOT = 6.0f;
	const Int ROWS = 7;
	const Real CHAT_SIZE = 16.0f, CHIP_SIZE = 14.0f, KEY_SIZE = 15.0f;
	const Real THING_WIDTH = 25.0f, THING_HEIGHT = 20.0f, THING_GAP = 6.0f;	///< the picture of what a line is about
	const Real BAND_PAST = 10.0f, BAND_FADE = 60.0f;			///< a shut line's band goes on past its words, then fades out
	const Int BAND_ALPHA = 165;

	const Real FEED_TOP = 8.0f, FEED_PITCH = 38.0f, PLATE_HEIGHT = 34.0f;
	const Real FEED_INSET = 8.0f, FEED_END = 12.0f, FEED_WIDEST = 600.0f;
	const Real FEED_TAIL = 24.0f, END_PIECE = 48.0f, RUN_PIECE = 96.0f;	///< a plate's end starts TAIL before the plate does
	const Real FEED_NAME = 15.0f, FEED_WORD = 14.0f;
	const Int FEED_MOST = 6;

	const Real REFUSAL_HEIGHT = 38.0f, REFUSAL_MIDDLE = 975.0f, REFUSAL_SIZE = 18.0f, REFUSAL_PAD = 26.0f;
	const Real REFUSAL_FOOT = 808.0f, REFUSAL_FOOT_OVER_BOX = 560.0f;
	const Real REFUSAL_IN = 28.0f, REFUSAL_OUT = 20.0f;		///< an end piece's plate in from the body's side, and its picture out of it
	const UnsignedInt REFUSAL_MS = 2000, REFUSAL_FADE_MS = 300;

	const Int SMALLEST_EM = 13;													///< whatever the screen
	const UnsignedInt FRESH_FRAMES = 9 * LOGICFRAMES_PER_SECOND, FADE_FRAMES = LOGICFRAMES_PER_SECOND;
	const UnsignedInt JOIN_FRAMES = 3 * LOGICFRAMES_PER_SECOND;
	const size_t CHAT_KEPT = 200;

	const Color WORDS = GameMakeColor( 222, 226, 232, 255 );
	const Color WHITE = GameMakeColor( 255, 255, 255, 255 );
	const Color PAPER = GameMakeColor( 236, 238, 242, 255 );
	const Color HARM = GameMakeColor( 255, 104, 88, 255 );
	const Color GAIN = GameMakeColor( 112, 226, 92, 255 );
	const Color MONEY = GameMakeColor( 255, 206, 84, 255 );
	const Color REFUSED = GameMakeColor( 255, 178, 164, 255 );
	const Color LINK = GameMakeColor( 150, 156, 166, 255 );
	const Color RIM = GameMakeColor( 96, 102, 112, 255 );
	const Color CHIP_GLASS = GameMakeColor( 14, 16, 20, 235 );
	const Color SHADOW = GameMakeColor( 0, 0, 0, 255 );

	/// one word or picture of a line, sizes at 1080; the gap follows it
	struct Part
	{
		enum Style { WORD, WRAPPED, CHIP, PICTURE, RIMMED };	///< WRAPPED runs on under itself; CHIP stands in a small frame
		Style style;
		const Image *image;
		UnicodeString words;
		Real width, height, gap;														///< height is the words' size
		Color color;
	};

	/// a part laid out: screen pixels from the line's left end, on one of its rows
	struct Run
	{
		const Image *image;
		UnicodeString words;
		GameFont *font;
		Int x, row, width, height;
		Color color;
		Part::Style style;
	};

	/// a line of chat or a plate of the feed
	struct Line
	{
		std::vector< Part > parts;
		UnsignedInt born;
		InGameUI::SignalTarget target;											///< what a click looks at, or `place` without one
		Coord3D place;
		Bool hasPlace;

		// the feed's, for the same event again; event is NOTE_COUNT for a plain message
		MatchNote event;
		const Player *who;
		Int number, times;
		size_t numberPart, timesPart;												///< where those stand in parts, 0 for nowhere

		// laid out for one scale
		std::vector< Run > runs;
		Real laidScale;
		Int rows, width;
	};

	/// the text one surface draws, kept so a line that stands is set once
	struct TextPool
	{
		std::vector< DisplayString * > strings;
		size_t used;
	};

	struct Hit
	{
		IRegion2D box;
		InGameUI::SignalTarget target;
		Coord3D place;
	};

	/// 1080 to the screen: the bar's place now, or the screen's edges with the bar away
	struct Placement
	{
		Real x, y, scale;
		Int atX( Real x1080 ) const { return REAL_TO_INT_FLOOR( x + x1080 * scale + 0.5f ); }
		Int atY( Real y1080 ) const { return REAL_TO_INT_FLOOR( y + y1080 * scale + 0.5f ); }
		Int length( Real at1080 ) const { return max( REAL_TO_INT_FLOOR( at1080 * scale + 0.5f ), 1 ); }
		IRegion2D rect( const Place &place ) const
		{
			IRegion2D r;
			r.lo.x = atX( place.x );
			r.lo.y = atY( place.y );
			r.hi.x = atX( place.x + place.w );
			r.hi.y = atY( place.y + place.h );
			return r;
		}
	};

	enum BoxKey { BOX_UP, BOX_DOWN, BOX_NEWEST, BOX_EVERYONE, BOX_ALLIES, BOX_CLEAR, BOX_KEY_COUNT };
	const Place BOX_KEYS[ BOX_KEY_COUNT ] =
	{
		{ 1330.0f, 580.0f, 40.0f, 50.0f },
		{ 1330.0f, 638.0f, 40.0f, 50.0f },
		{ 1330.0f, 696.0f, 40.0f, 50.0f },
		{ 580.0f, 758.0f, 136.0f, 40.0f },
		{ 722.0f, 758.0f, 136.0f, 40.0f },
		{ 1232.0f, 758.0f, 138.0f, 40.0f },
	};
	const Place WATCHERS_KEY = { 580.0f, 758.0f, 278.0f, 40.0f };	///< the one audience of a watcher, over both audience keys' seats
	const char *const BOX_KEY_ART[ BOX_KEY_COUNT ] = { "ProChatUp", "ProChatDown", "ProChatNewest", "ProChatKey", "ProChatKey", "ProChatClear" };
	const Place BADGE = { 1349.0f, 692.0f, 24.0f, 18.0f };	///< the count of newer lines, on the newest key's corner

	std::vector< Line > s_chat, s_feed;										///< oldest first
	size_t s_newer = 0;																		///< lines of chat under the open box's foot
	Bool s_isLocalPlaying = TRUE;													///< read at the sync point, for the box is painted beside the tick
	UnicodeString s_refusal;
	UnsignedInt s_refusalMs = 0;
	TextPool s_boxText = { {}, 0 }, s_screenText = { {}, 0 };
	DisplayString *s_measure = NULL;
	std::vector< Hit > s_hits, s_boxHits;									///< the last draw's lines with a place
	Int s_heldKey = BOX_KEY_COUNT;
}

//-------------------------------------------------------------------------------------------------
Bool MatchMessages_on( void )
{
	return TheGlobalData->m_hudLayout != HUD_LAYOUT_RETAIL && !TheGlobalData->m_headless && !TouchControls_enabled();
}

// Text and pieces --------------------------------------------------------------------------------
static GameFont *faceOf( Real size, Real scale )
{
	return TheFontLibrary->getFont( "Arial", UIStyle::menuFontPoints( max( REAL_TO_INT( size * scale + 0.5f ), SMALLEST_EM ) ), TRUE );
}

static Int widthOf( const UnicodeString &words, GameFont *font )
{
	if( s_measure == NULL )
		s_measure = TheDisplayStringManager->newDisplayString();
	if( s_measure->getFont() != font )
		s_measure->setFont( font );
	s_measure->setText( words );
	return s_measure->getWidth();
}

/// a line's words with their left end on x and their middle on middle
static void write( TextPool &pool, const UnicodeString &words, GameFont *font, Int x, Int middle, Color color )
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
	string->draw( x, middle - font->height / 2, color, UIStyle::withAlpha( SHADOW, alpha ) );
}

static void writeCentred( TextPool &pool, const UnicodeString &words, GameFont *font, const IRegion2D &box, Color color )
{
	write( pool, words, font, ( box.lo.x + box.hi.x - widthOf( words, font ) ) / 2, ( box.lo.y + box.hi.y ) / 2, color );
}

static void freePool( TextPool &pool )
{
	for( size_t i = 0; i < pool.strings.size(); ++i )
		TheDisplayStringManager->freeDisplayString( pool.strings[ i ] );
	pool.strings.clear();
	pool.used = 0;
}

static const Image *mapped( const char *name )
{
	return TheMappedImageCollection->findImageByName( name );
}

static void drawPiece( const Image *image, const IRegion2D &box, Color color = WHITE )
{
	if( image != NULL )
		TheDisplay->drawImage( image, box.lo.x, box.lo.y, box.hi.x, box.hi.y, color );
}

/// how much of a line still stands at that age: whole, then gone within a second
static Int alphaAt( UnsignedInt born )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt age = now > born ? now - born : 0;
	if( age <= FRESH_FRAMES )
		return 255;
	return age >= FRESH_FRAMES + FADE_FRAMES ? 0 : (Int)( 255 * ( FRESH_FRAMES + FADE_FRAMES - age ) / FADE_FRAMES );
}

// Placement --------------------------------------------------------------------------------------
/** The bar's centre piece as it stands, dropping and sliding with it (MatchClock.cpp's gaugePlace).  Under
	* Key Grid the box stands on the deck's top row; with the bar away (a watcher, Direct Strike) in the
	* middle of the screen, where the bar would have had it. */
static Placement barPlacement( void )
{
	const Real BAR_MIDDLE = 975.0f, DECK_GAP = 6.0f, SCREEN = 1080.0f;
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
		at.x = grid.cells[ 0 ].lo.x - BOX.x * at.scale;
		at.y = grid.cells[ 0 ].lo.y - ( DECK_GAP + BOX.y + BOX.h ) * at.scale;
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

/// the feed hangs off the top left corner of the area the interface keeps to
static Placement feedPlacement( void )
{
	HudLayoutRects hud;
	TheControlBar->getHudLayoutRects( &hud );
	Placement at;
	at.x = (Real)hud.play.lo.x;
	at.y = 0.0f;
	at.scale = TheDisplay->getHeight() / 1080.0f;
	return at;
}

// Building a line --------------------------------------------------------------------------------
static void addWords( Line &line, const UnicodeString &words, Real size, Real gap, Color color, Part::Style style = Part::WORD )
{
	Part part = { style, NULL, words, 0.0f, size, gap, color };
	line.parts.push_back( part );
}

/// a picture; nothing where the art is missing
static void addPicture( Line &line, const Image *image, Real width, Real height, Real gap, Color color = WHITE, Part::Style style = Part::RIMMED )
{
	if( image == NULL )
		return;
	Part part = { style, image, UnicodeString::TheEmptyString, width, height, gap, color };
	line.parts.push_back( part );
}

static const GameSlot *slotOf( const Player *player )
{
	if( TheGameInfo == NULL )
		return NULL;
	for( Int slot = 0; slot < MAX_SLOTS; ++slot )
	{
		AsciiString key;
		key.format( "player%d", slot );
		if( TheNameKeyGenerator->nameToKey( key ) == player->getPlayerNameKey() )
			return TheGameInfo->getConstSlot( slot );
	}
	return NULL;
}

/// the player's army by its general's face; a drawn army the local player may not know is a question mark
static void addFace( Line &line, const Player *player, Real width, Real height, Real gap )
{
	const GameSlot *slot = slotOf( player );
	const Bool isHidden = slot != NULL && slot->isArmyHidden();
	const Image *portrait = isHidden ? NULL : UIStyle::factionPortrait( player->getPlayerTemplate() );
	if( portrait == NULL )
	{
		Part unknown = { Part::RIMMED, NULL, UnicodeString( u"?" ), width, height, gap, LINK };
		line.parts.push_back( unknown );
		return;
	}
	AsciiString crop;
	crop.format( "ReforgedFace_%s", portrait->getName().str() );
	const Image *face = mapped( crop.str() );
	addPicture( line, face != NULL ? face : portrait, width, height, gap );
}

static Line newLine( void )
{
	const InGameUI::SignalTarget NOTHING = { INVALID_ID, NULL, NULL };
	Line line;
	line.born = TheGameLogic->getFrame();
	line.target = NOTHING;
	line.place.zero();
	line.hasPlace = FALSE;
	line.event = NOTE_COUNT;
	line.who = NULL;
	line.number = 0;
	line.times = 1;
	line.numberPart = line.timesPart = 0;
	line.laidScale = 0.0f;
	line.rows = line.width = 0;
	return line;
}

/// face, chip and name, the front of every line of chat
static Line chatLine( Player *from, Bool toAllies )
{
	const Real FACE_WIDTH = 34.0f, FACE_HEIGHT = 20.0f, GAP = 8.0f, NAME_GAP = 7.0f;
	Line line = newLine();
	addFace( line, from, FACE_WIDTH, FACE_HEIGHT, GAP );
	if( toAllies )
		addWords( line, TheGameText->fetch( "GUI:ChatAlliesChip" ), CHIP_SIZE, GAP, PAPER, Part::CHIP );
	const GameSlot *slot = slotOf( from );
	if( slot != NULL && slot->isHuman() )
	{
		AsciiString nick;
		nick.translate( slot->getName() );
		if( UIStyle::isAdminNick( nick ) )
			addWords( line, UnicodeString( u"ADMIN" ), CHIP_SIZE, GAP, MONEY, Part::CHIP );
	}
	UnicodeString name = HudSeat_name( from );
	name.concat( u':' );
	addWords( line, name, CHAT_SIZE, NAME_GAP, UIStyle::readable( clientPlayerColor( from ) ) );
	return line;
}

static void addChat( const Line &line )
{
	s_chat.push_back( line );
	if( s_chat.size() > CHAT_KEPT )
		s_chat.erase( s_chat.begin() );
	if( s_newer > 0 )
		s_newer = min( s_newer + 1, s_chat.size() - 1 );	// a reader further back keeps his place
}

// Laying a line out ------------------------------------------------------------------------------
static void addRun( Line &line, const Part &part, const UnicodeString &words, GameFont *font, Int x, Int row, Int width, Int height )
{
	const Run run = { part.image, words, font, x, row, width, height, part.color, part.style };
	line.runs.push_back( run );
	line.width = max( line.width, x + width );
}

/// how many of the letters fit in width, one at least
static size_t fittingLetters( const std::basic_string< WideChar > &word, GameFont *font, Int width )
{
	size_t fits = word.size();
	while( fits > 1 && widthOf( UnicodeString( word.substr( 0, fits ).c_str() ), font ) > width )
		--fits;
	return fits;
}

/** Words from x to widest, then on under hang, broken at the spaces; a word longer than a whole row is
	* cut where the row ends.  Returns where the last row's words end. */
static Int flowWords( Line &line, const Part &part, GameFont *font, Int x, Int hang, Int widest, Int *row )
{
	typedef std::basic_string< WideChar > Letters;
	const Letters all = part.words.str();
	Letters standing;
	auto widthOfLetters = [ font ]( const Letters &letters ) { return widthOf( UnicodeString( letters.c_str() ), font ); };
	auto finishRow = [ & ]()
	{
		if( !standing.empty() )
			addRun( line, part, UnicodeString( standing.c_str() ), font, x, *row, widthOfLetters( standing ), 0 );
		standing.clear();
		++*row;
		x = hang;
	};
	for( size_t from = 0; from < all.size(); )
	{
		const size_t space = min( all.find( u' ', from ), all.size() );
		Letters word = all.substr( from, space - from );
		from = space + 1;
		if( ( !standing.empty() || x > hang ) && x + widthOfLetters( standing.empty() ? word : standing + u' ' + word ) > widest )
			finishRow();
		while( x + widthOfLetters( word ) > widest && word.size() > 1 )
		{
			const size_t fits = fittingLetters( word, font, widest - x );
			standing = word.substr( 0, fits );
			word.erase( 0, fits );
			finishRow();
		}
		standing += standing.empty() ? word : u' ' + word;
	}
	const Int width = widthOfLetters( standing );
	if( !standing.empty() )
		addRun( line, part, UnicodeString( standing.c_str() ), font, x, *row, width, 0 );
	return x + width;
}

/// put every part in its place for this scale, unless it stands there already
static void lay( Line &line, Real scale, Int widest )
{
	const Real CHIP_PAD = 6.0f, CHIP_HEIGHT = 16.0f;
	if( line.laidScale == scale )
		return;
	line.laidScale = scale;
	line.runs.clear();
	line.width = 0;
	Int x = 0, row = 0, hang = -1;
	auto pixels = [ scale ]( Real at1080 ) { return REAL_TO_INT( at1080 * scale + 0.5f ); };
	for( size_t index = 0; index < line.parts.size(); ++index )
	{
		const Part &part = line.parts[ index ];
		if( part.style == Part::PICTURE || part.style == Part::RIMMED )
		{
			GameFont *font = faceOf( FEED_NAME, scale );
			addRun( line, part, part.words, font, x, row, pixels( part.width ), pixels( part.height ) );
			x += pixels( part.width ) + pixels( part.gap );
			continue;
		}
		GameFont *font = faceOf( part.height, scale );
		if( part.style == Part::WRAPPED )
		{
			if( hang < 0 )
				hang = x;
			x = flowWords( line, part, font, x, hang, widest, &row ) + pixels( part.gap );
			continue;
		}
		const Bool isChip = part.style == Part::CHIP;
		const Int width = widthOf( part.words, font ) + ( isChip ? 2 * pixels( CHIP_PAD ) : 0 );
		addRun( line, part, part.words, font, x, row, width, isChip ? max( pixels( CHIP_HEIGHT ), (Int)font->height ) : 0 );
		x += width + pixels( part.gap );
	}
	line.rows = row + 1;
}

/// the rows of a laid line from (left, top) down, `pitch` apart, those above `ceiling` left out
static void drawLine( TextPool &pool, const Line &line, Int left, Int top, Int pitch, Int alpha, Int ceiling )
{
	auto seen = [ alpha ]( Color color )
	{
		UnsignedByte red, green, blue, own;
		GameGetColorComponents( color, &red, &green, &blue, &own );
		return GameMakeColor( red, green, blue, own * alpha / 255 );
	};
	for( size_t index = 0; index < line.runs.size(); ++index )
	{
		const Run &run = line.runs[ index ];
		const Int rowTop = top + run.row * pitch;
		if( rowTop < ceiling )
			continue;
		const Int x = left + run.x, middle = rowTop + pitch / 2;
		const Int runTop = middle - run.height / 2;
		const IRegion2D box = { { x, runTop }, { x + run.width, runTop + run.height } };
		switch( run.style )
		{
			case Part::PICTURE:
				drawPiece( run.image, box, seen( run.color ) );
				break;
			case Part::RIMMED:
				if( run.image == NULL )
				{
					TheDisplay->drawFillRect( x, runTop, run.width, run.height, seen( CHIP_GLASS ) );
					writeCentred( pool, run.words, run.font, box, seen( run.color ) );
				}
				drawPiece( run.image, box, seen( run.color ) );
				TheDisplay->drawOpenRect( x, runTop, run.width, run.height, 1.0f, seen( RIM ) );
				break;
			case Part::CHIP:
				TheDisplay->drawFillRect( x, runTop, run.width, run.height, seen( CHIP_GLASS ) );
				TheDisplay->drawOpenRect( x, runTop, run.width, run.height, 1.0f, seen( LINK ) );
				writeCentred( pool, run.words, run.font, box, seen( run.color ) );
				break;
			default:
				write( pool, run.words, run.font, x, middle, seen( run.color ) );
				break;
		}
	}
}

static void addHit( std::vector< Hit > &hits, const Line &line, Int left, Int top, Int right, Int foot )
{
	if( !line.hasPlace )
		return;
	const Hit hit = { { { left, top }, { right, foot } }, line.target, line.place };
	hits.push_back( hit );
}

// What the match says ----------------------------------------------------------------------------
void MatchMessages_chat( Player *from, const UnicodeString &words, Bool toAllies, const Image *picture )
{
	LOGIC_AFTER_TICK( [=]() { MatchMessages_chat( from, words, toAllies, picture ); } );
	Line line = chatLine( from, toAllies );
	addPicture( line, picture, THING_WIDTH, THING_HEIGHT, THING_GAP );
	addWords( line, words, CHAT_SIZE, 0.0f, WORDS, Part::WRAPPED );
	addChat( line );
}

const Image *MatchMessages_picture( const ThingTemplate *thing )
{
	return thing->getButtonImage() != NULL ? thing->getButtonImage() : thing->getSelectedPortraitImage();
}

void MatchMessages_signal( Player *from, SignalKind kind, const UnicodeString &word, const InGameUI::SignalTarget &target,
	const Coord3D &place )
{
	const Real SIGN = 20.0f, SIGN_GAP = 5.0f, WORD_GAP = 7.0f;
	Line line = chatLine( from, TRUE );
	addPicture( line, Signal_image( "Small", kind ), SIGN, SIGN, SIGN_GAP, kind == SIGNAL_DANGER ? HARM : WHITE, Part::PICTURE );
	addWords( line, word, CHAT_SIZE, WORD_GAP, WORDS );
	if( target.thing != NULL )
	{
		addPicture( line, MatchMessages_picture( target.thing ), THING_WIDTH, THING_HEIGHT, THING_GAP );
		addWords( line, target.thing->getDisplayName(), CHAT_SIZE, 0.0f, UIStyle::readable( clientPlayerColor( target.owner ) ), Part::WRAPPED );
	}
	line.target = target;
	line.place = place;
	line.hasPlace = TRUE;
	addChat( line );
}

Bool MatchMessages_isOnSideOf( const Player *player )
{
	const Player *local = ThePlayerList->getLocalPlayer();
	return !local->isPlayerActive() || player == local
		|| ( player->getRelationship( local->getDefaultTeam() ) == ALLIES && local->getRelationship( player->getDefaultTeam() ) == ALLIES );
}

namespace
{
	enum EventReaders { READ_BY_ALL, READ_BY_SIDES, READ_BY_BOTH };	///< the sides: his, and the other one's it was done to; both: the two alone
	enum EventInk { INK_PLAIN, INK_GAIN, INK_HARM, INK_THREAT };	///< an enemy's gain or threat is harm; a friend's threat is plain
	struct EventRule
	{
		const char *word;
		EventReaders readers;
		EventInk ink;
		Bool isOwnSkipped;					///< his own screen says it somewhere else already
	};
	const EventRule EVENT_RULES[ NOTE_COUNT ] =
	{
		{ "GUI:FeedBuilt",		READ_BY_ALL,				INK_THREAT,	TRUE },
		{ "GUI:FeedReady",		READ_BY_ALL,				INK_GAIN,		FALSE },
		{ "GUI:FeedFired",		READ_BY_ALL,				INK_HARM,		TRUE },
		{ "GUI:FeedUsed",			READ_BY_SIDES,			INK_PLAIN,	TRUE },
		{ "GUI:FeedRank",			READ_BY_SIDES,			INK_PLAIN,	TRUE },
		{ "GUI:FeedLost",			READ_BY_SIDES,			INK_HARM,		FALSE },
		{ "GUI:FeedCaptured",	READ_BY_SIDES,			INK_GAIN,		FALSE },
		{ "GUI:FeedBounty",		READ_BY_SIDES,			INK_PLAIN,	TRUE },
		{ NULL,								READ_BY_BOTH,				INK_PLAIN,	FALSE },
		{ "GUI:FeedDefeated",	READ_BY_ALL,				INK_PLAIN,	FALSE },
		{ "GUI:FeedLeft",			READ_BY_ALL,				INK_PLAIN,	FALSE },
		{ "GUI:FeedNoDozer",	READ_BY_SIDES,			INK_HARM,		FALSE },
		{ "GUI:FeedNoWorker",	READ_BY_SIDES,			INK_HARM,		FALSE },
	};
}

static Bool isReadHere( MatchNote event, const Player *who, const Player *about )
{
	if( TheGlobalData->m_mutedNotes & ( 1u << event ) )
		return FALSE;
	const EventRule &rule = EVENT_RULES[ event ];
	const Player *local = ThePlayerList->getLocalPlayer();
	if( who == local )
		return !rule.isOwnSkipped;
	if( rule.readers == READ_BY_BOTH )
		return about == local || !local->isPlayerActive();
	return rule.readers == READ_BY_ALL || MatchMessages_isOnSideOf( who ) || ( about != NULL && MatchMessages_isOnSideOf( about ) );
}

static Color inkOf( MatchNote event, const Player *who )
{
	const EventInk ink = EVENT_RULES[ event ].ink;
	if( ink == INK_HARM || ( ink != INK_PLAIN && !MatchMessages_isOnSideOf( who ) ) )
		return HARM;
	return ink == INK_GAIN ? GAIN : WORDS;
}

static UnicodeString numbered( const WideChar *format, Int number )
{
	UnicodeString text;
	text.format( format, number );
	return text;
}

/// the plate the same event joins: that player's, of the last three seconds, about the same thing
static Line *standingPlate( MatchNote event, const Player *who, const Image *picture )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for( size_t index = s_feed.size(); index > 0; --index )
	{
		Line &line = s_feed[ index - 1 ];
		if( line.event != event || line.who != who || now > line.born + JOIN_FRAMES )
			continue;
		for( size_t part = 1; part < line.parts.size(); ++part )
			if( line.parts[ part ].image == picture )
				return &line;
		if( picture == NULL )
			return &line;
	}
	return NULL;
}

Bool MatchMessages_note( MatchNote event, Player *who, const Image *picture, Int number, Player *about, const Coord3D *place )
{
	const Real FACE_WIDTH = 36.0f, FACE_HEIGHT = 22.0f, FACE_GAP = 7.0f, GAP = 9.0f, STAR = 18.0f, STAR_GAP = 4.0f;
	const Real PICTURE_WIDTH = 28.0f, PICTURE_HEIGHT = 22.0f, PICTURE_GAP = 8.0f, SIGN_GAP = 2.0f, ARROW_WIDTH = 10.0f, ARROW_HEIGHT = 12.0f, ARROW_GAP = 4.0f;
	if( !MatchMessages_on() )
		return FALSE;
	if( LogicThread::defersEffects() )
	{
		const Bool hasPlace = place != NULL;
		const Coord3D at = hasPlace ? *place : Coord3D();
		LogicThread::callAfterTick( [=]() { MatchMessages_note( event, who, picture, number, about, hasPlace ? &at : NULL ); } );
		return TRUE;
	}
	if( !isReadHere( event, who, about ) )
		return TRUE;

	if( Line *standing = event == NOTE_MONEY ? NULL : standingPlate( event, who, picture ) )
	{
		standing->born = TheGameLogic->getFrame();
		standing->number = event == NOTE_BOUNTY ? standing->number + number : number;
		++standing->times;
		if( event == NOTE_BOUNTY )
			standing->parts[ standing->numberPart ].words = UIStyle::grouped( standing->number );
		if( event == NOTE_RANK )
			standing->parts[ standing->numberPart ].words.format( TheGameText->fetch( EVENT_RULES[ event ].word ), number );
		else if( standing->timesPart != 0 )
			standing->parts[ standing->timesPart ].words = numbered( u"x%d", standing->times );
		else
		{
			standing->timesPart = standing->parts.size();
			addWords( *standing, numbered( u"x%d", standing->times ), FEED_NAME, GAP, PAPER );
		}
		standing->laidScale = 0.0f;
		return TRUE;
	}

	Line line = newLine();
	line.event = event;
	line.who = who;
	line.number = number;
	line.hasPlace = place != NULL && MatchMessages_isOnSideOf( who );
	if( line.hasPlace )
		line.place = *place;
	addFace( line, who, FACE_WIDTH, FACE_HEIGHT, FACE_GAP );
	addWords( line, HudSeat_name( who ), FEED_NAME, GAP, UIStyle::readable( clientPlayerColor( who ) ) );
	addPicture( line, picture, PICTURE_WIDTH, PICTURE_HEIGHT, PICTURE_GAP );
	if( event == NOTE_RANK )
	{
		addPicture( line, mapped( "ReforgedChatStar" ), STAR, STAR, STAR_GAP, PAPER, Part::PICTURE );
		line.numberPart = line.parts.size();
	}
	if( event == NOTE_BOUNTY || event == NOTE_MONEY )
	{
		addWords( line, UnicodeString( u"$" ), FEED_NAME, SIGN_GAP, MONEY );
		line.numberPart = line.parts.size();
		addWords( line, UIStyle::grouped( number ), FEED_NAME, GAP, PAPER );
	}
	if( EVENT_RULES[ event ].word != NULL )
	{
		UnicodeString word = TheGameText->fetch( EVENT_RULES[ event ].word );
		if( event == NOTE_RANK )
			word.format( UnicodeString( word ), number );
		addWords( line, word, FEED_WORD, GAP, inkOf( event, who ) );
	}
	if( about != NULL )
	{
		addPicture( line, mapped( "ReforgedChatArrow" ), ARROW_WIDTH, ARROW_HEIGHT, ARROW_GAP, LINK, Part::PICTURE );
		addFace( line, about, FACE_WIDTH, FACE_HEIGHT, FACE_GAP );
		addWords( line, HudSeat_name( about ), FEED_NAME, GAP, UIStyle::readable( clientPlayerColor( about ) ) );
	}
	s_feed.push_back( line );
	return TRUE;
}

void MatchMessages_text( const UnicodeString &words, const Color *color, const Coord3D *place )
{
	Line line = newLine();
	line.hasPlace = place != NULL;
	if( place != NULL )
		line.place = *place;
	addWords( line, words, FEED_NAME, FEED_INSET, color != NULL ? UIStyle::readable( *color ) : PAPER, Part::WRAPPED );
	s_feed.push_back( line );
}

void MatchMessages_refuse( const UnicodeString &words )
{
	LOGIC_AFTER_TICK( [=]() { MatchMessages_refuse( words ); } );
	s_refusal = words;
	s_refusalMs = Clock_Milliseconds();
}

// Drawing ----------------------------------------------------------------------------------------
static const Image *sidePiece( const char *piece )
{
	return GroupPanel_sidePiece( piece );
}

/** A plate of any length: its left piece from x, its run over and over to where the end piece starts at
	* `endFrom`, the last copy cut there. */
static void drawPlate( const char *leftName, const char *runName, const char *endName, Int x, Int endFrom, Int top, const Placement &at, Real height, Color color )
{
	const Image *run = sidePiece( runName );
	const Int end = at.length( END_PIECE ), foot = top + at.length( height + 2.0f * PIECE_MARGIN ), copy = at.length( RUN_PIECE );
	const IRegion2D leftBox = { { x, top }, { x + end, foot } }, endBox = { { endFrom, top }, { endFrom + end, foot } };
	IRegion2D between = { { x + end, top }, { endFrom, foot } };
	drawPiece( sidePiece( leftName ), leftBox, color );
	if( between.hi.x > between.lo.x )
	{
		TheDisplay->setClipRegion( &between );
		for( Int from = between.lo.x; from < between.hi.x; from += copy )
		{
			const IRegion2D box = { { from, top }, { from + copy, foot } };
			drawPiece( run, box, color );
		}
		TheDisplay->enableClipping( FALSE );
	}
	drawPiece( sidePiece( endName ), endBox, color );
}

static void drawFeed( void )
{
	while( !s_feed.empty() && alphaAt( s_feed.front().born ) == 0 )
		s_feed.erase( s_feed.begin() );
	const Placement at = feedPlacement();
	// the newest at the foot, as many as six rows hold
	size_t first = s_feed.size();
	for( Int rows = 0; first > 0; --first )
	{
		Line &line = s_feed[ first - 1 ];
		lay( line, at.scale, at.length( FEED_WIDEST ) );
		rows += line.rows;
		if( rows > FEED_MOST && first < s_feed.size() )
			break;
	}
	s_feed.erase( s_feed.begin(), s_feed.begin() + first );

	Int row = 0;
	const Int left = at.atX( 0.0f ), pitch = at.length( FEED_PITCH );
	for( size_t index = 0; index < s_feed.size(); ++index )
	{
		const Line &line = s_feed[ index ];
		const Int alpha = alphaAt( line.born );
		if( alpha == 0 )
			continue;		// joined plates keep an older one's place, so one in the middle may go first
		const Int top = at.atY( FEED_TOP ) + row * pitch, high = at.length( PLATE_HEIGHT );
		const Int body = max( line.width + at.length( FEED_INSET + FEED_END ), at.length( END_PIECE + FEED_TAIL ) );
		for( Int each = 0; each < line.rows; ++each )
			drawPlate( "ProFeedL", "ProFeedRun", "ProFeedEnd", left, left + body - at.length( FEED_TAIL ),
				top + each * pitch - at.length( PIECE_MARGIN ), at, PLATE_HEIGHT, UIStyle::withAlpha( WHITE, alpha ) );
		drawLine( s_screenText, line, left + at.length( FEED_INSET ), top - ( pitch - high ) / 2, pitch, alpha, 0 );
		addHit( s_hits, line, left, top, left + body, top + ( line.rows - 1 ) * pitch + high );
		row += line.rows;
	}
}

/// chat's rows are as high as its letters where a small screen keeps those from shrinking
static Int chatRow( const Placement &at )
{
	return max( at.length( ROW ), (Int)faceOf( CHAT_SIZE, at.scale )->height );
}

/** The chat from the well's foot up, s_newer lines back from the newest: in the box all of them, shut only
	* the fresh ones, each on its band.  A line that does not go in whole is left out. */
static void drawChat( const Placement &at, Bool isShut )
{
	const Int left = at.atX( HISTORY.x + ROW_INSET ), pitch = chatRow( at );
	const Int widest = at.length( HISTORY.w - 2.0f * ROW_INSET );
	Int foot = at.atY( HISTORY.y + HISTORY.h - ROW_FOOT );
	const Int ceiling = isShut ? foot - ROWS * pitch : at.atY( HISTORY.y );
	const Image *fade = mapped( "ReforgedChatFade" );
	TextPool &pool = isShut ? s_screenText : s_boxText;
	std::vector< Hit > &hits = isShut ? s_hits : s_boxHits;
	for( size_t index = s_chat.size() - ( isShut ? 0 : s_newer ); index > 0; --index )
	{
		Line &line = s_chat[ index - 1 ];
		const Int alpha = isShut ? alphaAt( line.born ) : 255;
		if( alpha == 0 )
			break;
		lay( line, at.scale, widest );
		const Int top = foot - line.rows * pitch;
		if( top < ceiling && foot < at.atY( HISTORY.y + HISTORY.h - ROW_FOOT ) )
			break;
		if( isShut )
		{
			const Int band = at.atX( HISTORY.x ), end = left + line.width + at.length( BAND_PAST );
			TheDisplay->drawFillRect( band, top, end - band, foot - top, GameMakeColor( 0, 0, 0, BAND_ALPHA * alpha / 255 ) );
			const IRegion2D past = { { end, top }, { end + at.length( BAND_FADE ), foot } };
			drawPiece( fade, past, GameMakeColor( 0, 0, 0, BAND_ALPHA * alpha / 255 ) );
		}
		drawLine( pool, line, left, top, pitch, alpha, ceiling );
		addHit( hits, line, left, top, left + line.width, foot );
		foot = top;
	}
}

static void drawRefusal( const Placement &at )
{
	const UnsignedInt age = Clock_Milliseconds() - s_refusalMs;
	if( s_refusal.isEmpty() || age >= REFUSAL_MS )
		return;
	const UnsignedInt left = REFUSAL_MS - age;
	const Int alpha = left >= REFUSAL_FADE_MS ? 255 : (Int)( 255 * left / REFUSAL_FADE_MS );
	GameFont *font = faceOf( REFUSAL_SIZE, at.scale );
	const Int half = widthOf( s_refusal, font ) / 2 + at.length( REFUSAL_PAD );
	const Int middle = at.atX( REFUSAL_MIDDLE ), foot = at.atY( IsInGameChatActive() ? REFUSAL_FOOT_OVER_BOX : REFUSAL_FOOT );
	const Int top = foot - at.length( REFUSAL_HEIGHT );
	drawPlate( "ProRefusalL", "ProRefusalRun", "ProRefusalR", middle - half - at.length( REFUSAL_OUT ), middle + half - at.length( REFUSAL_IN ),
		top - at.length( PIECE_MARGIN ), at, REFUSAL_HEIGHT, UIStyle::withAlpha( WHITE, alpha ) );
	const IRegion2D body = { { middle - half, top }, { middle + half, foot } };
	writeCentred( s_screenText, s_refusal, font, body, UIStyle::withAlpha( REFUSED, alpha ) );
}

void MatchMessages_draw( void )
{
	s_hits.clear();
	s_screenText.used = 0;
	s_isLocalPlaying = ThePlayerList->getLocalPlayer()->isPlayerActive();
	drawFeed();
	const Placement at = barPlacement();
	if( !IsInGameChatActive() )
	{
		s_newer = 0;
		drawChat( at, TRUE );
	}
	drawRefusal( at );
}

void MatchMessages_clear( void )
{
	s_chat.clear();
	s_feed.clear();
	s_hits.clear();
	s_boxHits.clear();
	s_newer = 0;
	s_refusal.clear();
	s_heldKey = BOX_KEY_COUNT;
	freePool( s_boxText );
	freePool( s_screenText );
	if( s_measure != NULL )
		TheDisplayStringManager->freeDisplayString( s_measure );
	s_measure = NULL;
}

Int MatchMessages_feedFoot( void )
{
	const Placement at = feedPlacement();
	return at.atY( FEED_TOP + FEED_PITCH * ( FEED_MOST - 1 ) + PLATE_HEIGHT );
}

// Presses ----------------------------------------------------------------------------------------
static Bool isInside( const IRegion2D &box, const ICoord2D &mouse )
{
	return mouse.x >= box.lo.x && mouse.x < box.hi.x && mouse.y >= box.lo.y && mouse.y < box.hi.y;
}

static Bool lookAtHit( const std::vector< Hit > &hits, const ICoord2D &mouse, Bool cancel )
{
	for( size_t index = 0; index < hits.size(); ++index )
	{
		if( !isInside( hits[ index ].box, mouse ) )
			continue;
		if( !cancel )
		{
			Coord3D place = hits[ index ].place;
			InGameUI::followSignalTarget( hits[ index ].target, &place );
			TheTacticalView->lookAt( &place );
		}
		return TRUE;
	}
	return FALSE;
}

Bool MatchMessages_click( const ICoord2D *mouse, Bool cancel )
{
	return lookAtHit( s_hits, *mouse, cancel );
}

// The open box -----------------------------------------------------------------------------------
/// the furthest back the box goes: the oldest line on its top row
static size_t mostNewer( void )
{
	Int rows = 0;
	for( size_t index = 0; index < s_chat.size(); ++index )
	{
		rows += max( s_chat[ index ].rows, 1 );
		if( rows >= ROWS )
			return s_chat.size() - 1 - index;
	}
	return 0;
}

void MatchMessages_scroll( Int lines )
{
	const Int newer = (Int)s_newer + lines;
	s_newer = min( (size_t)max( newer, 0 ), mostNewer() );
}

/// a beaten player and a watcher write to the watchers alone, so they have the one audience key
static Bool isKeyShown( Int key )
{
	return key != BOX_ALLIES || s_isLocalPlaying;
}

static Bool isWatchersKey( Int key )
{
	return key == BOX_EVERYONE && !s_isLocalPlaying;
}

static IRegion2D keyBox( const Placement &at, Int key )
{
	return at.rect( isWatchersKey( key ) ? WATCHERS_KEY : BOX_KEYS[ key ] );
}

static Bool isKeyOn( Int key )
{
	switch( key )
	{
		case BOX_UP:			return s_newer < mostNewer();
		case BOX_DOWN:
		case BOX_NEWEST:	return s_newer > 0;
		default:					return TRUE;
	}
}

static Int keyUnder( const Placement &at, const ICoord2D &mouse )
{
	for( Int key = 0; key < BOX_KEY_COUNT; ++key )
		if( isKeyShown( key ) && isInside( keyBox( at, key ), mouse ) )
			return key;
	return BOX_KEY_COUNT;
}

static void pressKey( Int key )
{
	switch( key )
	{
		case BOX_UP:				MatchMessages_scroll( 1 ); break;
		case BOX_DOWN:			MatchMessages_scroll( -1 ); break;
		case BOX_NEWEST:		s_newer = 0; break;
		case BOX_EVERYONE:	SetInGameChatType( INGAME_CHAT_EVERYONE ); break;
		case BOX_ALLIES:		SetInGameChatType( INGAME_CHAT_ALLIES ); break;
		case BOX_CLEAR:			ClearInGameChatEntry(); break;
	}
}

static void drawKey( const Placement &at, Int key, Int hovered )
{
	const Real KEY_PAD = 8.0f;
	const Bool isAudience = key == BOX_EVERYONE || key == BOX_ALLIES;
	const Bool isLit = isAudience ? ( key == BOX_ALLIES ) == ( GetInGameChatType() == INGAME_CHAT_ALLIES ) : key == BOX_NEWEST && s_newer > 0;
	const char *state = !isKeyOn( key ) ? "D" : s_heldKey == key && hovered == key ? "P" : isLit ? "Lit" : hovered == key ? "H" : "";
	AsciiString name;
	name.format( "%s%s", BOX_KEY_ART[ key ], state );
	const IRegion2D box = keyBox( at, key );
	drawPiece( sidePiece( isWatchersKey( key ) ? "ProChatWatchersKey" : name.str() ), box );
	const char *const label = key == BOX_CLEAR ? "GUI:Clear" : !isAudience ? NULL : !s_isLocalPlaying ? "GUI:ChatObservers"
		: key == BOX_ALLIES ? "GUI:ChatAllies" : "GUI:ChatEveryone";
	if( label == NULL )
		return;
	GameFont *font = faceOf( KEY_SIZE, at.scale );
	writeCentred( s_boxText, UIStyle::fitText( UIStyle::capitals( TheGameText->fetch( label ) ), font, box.width() - 2 * at.length( KEY_PAD ) ), font, box,
		isLit || hovered == key ? WHITE : WORDS );
}

/// the layout's windows on the box: the parent takes every press on it, the entry field stands in its well
static void placeWindows( GameWindow *parent, GameWindow *entry, const Placement &at )
{
	const IRegion2D box = at.rect( BOX ), well = at.rect( ENTRY );
	const Int inset = at.length( ENTRY_INSET );
	GameFont *font = faceOf( CHAT_SIZE, at.scale );
	const Int high = font->height + 2 * at.length( 4.0f );
	parent->winSetPosition( box.lo.x, box.lo.y );
	parent->winSetSize( box.width(), box.height() );
	entry->winSetPosition( well.lo.x + inset - box.lo.x, ( well.lo.y + well.hi.y - high ) / 2 - box.lo.y );
	entry->winSetSize( well.width() - 2 * inset, high );
	if( entry->winGetFont() != font )
		entry->winSetFont( font );
}

void MatchMessages_openBox( GameWindow *parent, GameWindow *entry )
{
	for( GameWindow *child = parent->winGetChild(); child != NULL; child = child->winGetNext() )
		child->winHide( child != entry );
	parent->winSetDrawFunc( MatchMessages_drawBox );
	GadgetTextEntrySetEnabledColor( entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetEnabledBorderColor( entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetHiliteColor( entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetHiliteBorderColor( entry, WIN_COLOR_UNDEFINED );
	entry->winSetEnabledTextColors( WHITE, SHADOW );
	entry->winSetHiliteTextColors( WHITE, SHADOW );
	s_heldKey = BOX_KEY_COUNT;
	placeWindows( parent, entry, barPlacement() );
}

void MatchMessages_drawBox( GameWindow *parent, WinInstanceData * )
{
	const Placement at = barPlacement();
	placeWindows( parent, GetInGameChatEntryField(), at );
	s_boxText.used = 0;
	s_boxHits.clear();
	const Place picture = { BOX.x - PIECE_MARGIN, BOX.y - PIECE_MARGIN, BOX.w + 2.0f * PIECE_MARGIN, BOX.h + 2.0f * PIECE_MARGIN };
	drawPiece( sidePiece( "ProChatBox" ), at.rect( picture ) );
	drawChat( at, FALSE );
	const Int hovered = keyUnder( at, TheMouse->getMouseStatus()->pos );
	for( Int key = 0; key < BOX_KEY_COUNT; ++key )
		if( isKeyShown( key ) )
			drawKey( at, key, hovered );
	if( s_newer > 0 )
	{
		const IRegion2D badge = at.rect( BADGE );
		drawPiece( sidePiece( "ProChatBadge" ), badge );
		writeCentred( s_boxText, numbered( u"%d", (Int)s_newer ), faceOf( CHIP_SIZE, at.scale ), badge, WHITE );
	}
}

Bool MatchMessages_boxInput( UnsignedInt message, const ICoord2D &mouse )
{
	const Int WHEEL_LINES = 2;
	const Int key = keyUnder( barPlacement(), mouse );
	switch( message )
	{
		case GWM_LEFT_DOWN:
			s_heldKey = key;
			return TRUE;
		case GWM_LEFT_UP:
			if( key != BOX_KEY_COUNT && key == s_heldKey && isKeyOn( key ) )
				pressKey( key );
			else if( key == BOX_KEY_COUNT && s_heldKey == BOX_KEY_COUNT )
				lookAtHit( s_boxHits, mouse, FALSE );
			s_heldKey = BOX_KEY_COUNT;
			return TRUE;
		case GWM_WHEEL_UP:
			MatchMessages_scroll( WHEEL_LINES );
			return TRUE;
		case GWM_WHEEL_DOWN:
			MatchMessages_scroll( -WHEEL_LINES );
			return TRUE;
		case GWM_RIGHT_DOWN:
		case GWM_RIGHT_UP:
		case GWM_LEFT_DRAG:
			return TRUE;
		default:
			return FALSE;
	}
}
