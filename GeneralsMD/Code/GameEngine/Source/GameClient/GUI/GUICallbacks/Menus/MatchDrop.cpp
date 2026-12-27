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

// FILE: MatchDrop.cpp ////////////////////////////////////////////////////////////////////////////
//
// The skin a match dropped (MatchDrop.h).  ScoreScreen.cpp opens it once the server has said what fell, and runs it.
// The film sets the pace: the card and the words stand where its frame does, on a slow machine too.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <cmath>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/MatchDrop.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePass.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/UIStyle.h"
#include "GameClient/UnitCustomize.h"
#include "GameClient/VideoPlayer.h"
#include "Lib/Clock.h"

//-------------------------------------------------------------------------------------------------
// The opening's times, which the films were drawn to.
//-------------------------------------------------------------------------------------------------
static const Real FRAMES_A_SECOND = 60.0f;
static const Real SHAKES[] = { 0.2f, 0.9f, 1.5f, 2.0f, 2.4f };		///< each to the next grade; a common skin's crate shakes once
static const Real BURST_AFTER = 0.85f;														///< the last shake
static const Real HEADING_IN = 0.3f;
static const Real GLARE_OUT = 0.4f;
static const Real FLASH_SPEED = 4.2f;
static const Real SPIN_OUT = 1.45f;							///< after the burst, as every time below: the card has come to rest
static const Real HALF_TURNS = 7.0f;
static const Real ASIDE_FROM = 0.85f;
static const Real RISE_OUT = 1.05f;
static const Real GROWN = 0.95f;
static const Real WORDS_FROM = 1.15f;
static const Real WORDS_IN = 0.3f;

// where the card comes from and where it rests, in the film's units from its middle
static const Real CARD_ASIDE = -1.72f;
static const Real CARD_RISES_FROM = -0.8f;
static const Real CARD_RESTS = 0.12f;
static const Real CARD_SMALLEST = 0.12f;

using UIStyle::through;
using UIStyle::settling;

static Real between( Real from, Real to, Real share )
{
	return from + ( to - from ) * share;
}

static Real smoothed( Real share )
{
	return share * share * ( 3.0f - 2.0f * share );
}

/// past its place and back to it
static Real springing( Real share )
{
	static const Real PAST = 1.1f;
	const Real left = share - 1.0f;
	return 1.0f + ( PAST + 1.0f ) * left * left * left + PAST * left * left;
}

static Int shakeCount( TankSkinRarity grade )
{
	return max( (Int)grade, 1 );
}

Real MatchDrop_burst( TankSkinRarity grade )
{
	return SHAKES[ shakeCount( grade ) - 1 ] + BURST_AFTER;
}

MatchDropMoment MatchDrop_at( TankSkinRarity grade, Real seconds )
{
	MatchDropMoment now;
	Int shaken = 0;
	while (shaken < shakeCount( grade ) && seconds >= SHAKES[ shaken ])
		++shaken;
	now.reached = (TankSkinRarity)min( shaken, (Int)grade );
	now.isShaken = shaken > 0;
	now.glare = shaken > 0 ? 1.0f - through( seconds, SHAKES[ shaken - 1 ], GLARE_OUT ) : 0.0f;
	now.heading = through( seconds, 0.0f, HEADING_IN );

	const Real since = seconds - MatchDrop_burst( grade );
	now.isClimbing = since < 0.0f;
	now.flash = now.isClimbing ? 0.0f : expf( -FLASH_SPEED * since );
	now.turn = -PI * HALF_TURNS * ( 1.0f - settling( through( since, 0.0f, SPIN_OUT ) ) );
	now.across = CARD_ASIDE * smoothed( through( since, ASIDE_FROM, SPIN_OUT - ASIDE_FROM ) );
	now.up = between( CARD_RISES_FROM, CARD_RESTS, springing( through( since, 0.0f, RISE_OUT ) ) );
	now.size = between( CARD_SMALLEST, 1.0f, settling( through( since, 0.0f, GROWN ) ) );
	now.words = through( since, WORDS_FROM, WORDS_IN );
	now.landed = since - SPIN_OUT;
	return now;
}

std::vector<MatchDropCue> MatchDrop_cues( TankSkinRarity grade )
{
	std::vector<MatchDropCue> cues;
	MatchDropCue cue;
	for (Int shake = 0; shake < shakeCount( grade ); ++shake)
	{
		cue.at = SHAKES[ shake ];
		cue.event.format( "MatchDropShake%d", shake + 1 );
		cues.push_back( cue );
	}
	const Real burst = MatchDrop_burst( grade );
	const struct { Real at; const char *event; } last[] = { { cue.at, "MatchDropRise" }, { burst, "MatchDropBurst" },
		{ burst + SPIN_OUT, "MatchDropReveal" } };
	for (size_t i = 0; i < ARRAY_SIZE( last ); ++i)
	{
		cue.at = last[ i ].at;
		cue.event = last[ i ].event;
		cues.push_back( cue );
	}
	return cues;
}

std::vector<MatchDropCue> MatchDrop_arrivalCues( const AsciiString &side )
{
	static const struct { const char *side; Real at; const char *event; } SOUNDS[] = {
		{ "USA", 0.0f, "MatchDropArrivalUSA" }, { "USA", 0.4f, "MatchDropPilotComes" }, { "USA", 2.27f, "MatchDropPilotGoes" },
		{ "China", 0.0f, "MatchDropArrivalChina" }, { "China", 0.0f, "MatchDropDriverComes" }, { "China", 2.2f, "MatchDropDriverGoes" },
		{ "GLA", 0.0f, "MatchDropArrivalGLA" }, { "GLA", 0.2f, "MatchDropWorkerComes" }, { "GLA", 3.95f, "MatchDropWorkerRests" },
		{ "GLA", 5.22f, "MatchDropWorkerRuns" } };
	std::vector<MatchDropCue> cues;
	for (size_t i = 0; i < ARRAY_SIZE( SOUNDS ); ++i)
	{
		if (side != SOUNDS[ i ].side)
			continue;
		const MatchDropCue cue = { SOUNDS[ i ].at, SOUNDS[ i ].event };
		cues.push_back( cue );
	}
	return cues;
}

//-------------------------------------------------------------------------------------------------
// What fell, and how far its opening has come.
//-------------------------------------------------------------------------------------------------
struct DroppedSkin
{
	Int id;
	TankSkinRarity grade;
	UnicodeString name, use, gradeName;			///< "MAGMA", "Raptor · Engine", "LEGENDARY"
	const Image *picture, *ability;					///< ability NULL for another slot's
};

static DroppedSkin s_skin;
static GameWindow *s_pane = NULL;
static VideoStreamInterface *s_film = NULL;
static VideoBuffer *s_picture = NULL;			///< the film's last frame, which stays between two films and behind the card
static Bool s_isFramed = FALSE;						///< a frame is in it
static Bool s_isArriving = FALSE;					///< the army's film, before the crate's opening
static Real s_seconds = 0.0f;							///< into the film that plays, the last of them once it has run out
static UnsignedInt s_updatedAt = 0;
static std::vector<MatchDropCue> s_cues;	///< that film's
static size_t s_nextCue = 0;
static std::vector<AudioHandle> s_sounds;	///< those of them that have been started

static void silence( void )
{
	for (size_t i = 0; i < s_sounds.size(); ++i)
		TheAudio->removeAudioEvent( s_sounds[ i ] );
	s_sounds.clear();
}

static void closeFilm( void )
{
	if (s_film)
		s_film->close();
	s_film = NULL;
}

static void freePicture( void )
{
	delete s_picture;
	s_picture = NULL;
	s_isFramed = FALSE;
}

/// FALSE for a film that is not installed or cannot be shown here
static Bool openFilm( const AsciiString &name )
{
	closeFilm();
	s_film = TheVideoPlayer->open( name );
	if (s_film == NULL)
		return FALSE;
	if (s_picture == NULL)
	{
		s_picture = TheDisplay->createVideoBuffer();
		if (s_picture == NULL || !s_picture->allocate( s_film->width(), s_film->height() ))
		{
			freePicture();
			closeFilm();
			return FALSE;
		}
	}
	return TRUE;
}

/// the crate, or the card at once where it has no film
static void startOpening( void )
{
	silence();
	s_isArriving = FALSE;
	s_cues = MatchDrop_cues( s_skin.grade );
	s_nextCue = 0;
	AsciiString film;
	film.format( "MatchDropOpening%d", (Int)s_skin.grade );
	const Bool hasFilm = openFilm( film );
	if (!hasFilm)
		freePicture();
	s_seconds = hasFilm ? 0.0f : MatchDrop_burst( s_skin.grade );
	DEBUG_LOG(( "MATCH DROP opening skin=%d grade=%d film=%d\n", s_skin.id, (Int)s_skin.grade, hasFilm ));
}

/// on to the frame that is due; at the last one the film closes and its picture stays
static void turnFilm( void )
{
	enum { MOST_AT_ONCE = 3 };		// frames made up for in one pass, so that a slow machine still draws
	for (Int turned = 0; turned < MOST_AT_ONCE && s_film->isFrameReady(); ++turned)
	{
		s_film->frameDecompress();
		s_film->frameRender( s_picture );
		s_isFramed = TRUE;
		if (s_film->frameIndex() + 1 >= s_film->frameCount())
		{
			closeFilm();
			return;
		}
		s_film->frameNext();
	}
}

static void playCues( void )
{
	static const Real LATEST = 0.25f;			// a sound a skip has passed stays silent
	for (; s_nextCue < s_cues.size() && s_cues[ s_nextCue ].at <= s_seconds; ++s_nextCue)
	{
		if (s_seconds - s_cues[ s_nextCue ].at > LATEST)
			continue;
		AudioEventRTS sound( s_cues[ s_nextCue ].event );
		s_sounds.push_back( TheAudio->addAudioEvent( &sound ) );
	}
}

void MatchDrop_update( void )
{
	if (s_pane == NULL)
		return;
	const UnsignedInt now = Clock_Milliseconds();
	const Real passed = ( now - s_updatedAt ) / 1000.0f;
	s_updatedAt = now;
	if (s_film)
		turnFilm();
	else
		s_seconds += passed;
	if (s_film == NULL && s_isArriving)
		startOpening();
	if (s_film)
		s_seconds = s_film->frameIndex() / FRAMES_A_SECOND;
	playCues();
}

//-------------------------------------------------------------------------------------------------
// Drawing: the film's own places are 1920 by 1080 with the film over the whole screen, the words' the menu board's.
//-------------------------------------------------------------------------------------------------
static const Real FILM_WIDE = 1920.0f, FILM_TALL = 1080.0f;
static const Real FILM_UNIT = 241.0f;			///< pixels of a film's unit at the card's distance
static const Real CARD_WIDE = 569.0f, CARD_TALL = 711.0f, PICTURE_TALL = 488.0f;

/// a film pixel on this screen, which the film covers
static Real filmPixel( void )
{
	return max( TheDisplay->getWidth() / FILM_WIDE, TheDisplay->getHeight() / FILM_TALL );
}

static IRegion2D around( Real across, Real down, Real wide, Real tall )
{
	const IRegion2D box = { { REAL_TO_INT( across - wide / 2 ), REAL_TO_INT( down - tall / 2 ) },
		{ REAL_TO_INT( across + wide / 2 ), REAL_TO_INT( down + tall / 2 ) } };
	return box;
}

static Color faded( Color color, Real share )
{
	return UIStyle::withAlpha( color, REAL_TO_INT( 255.0f * share ) );
}

static void drawFilm( void )
{
	const Int wide = TheDisplay->getWidth(), tall = TheDisplay->getHeight();
	TheDisplay->drawFillRect( 0, 0, wide, tall, OnlineWords::BLACK );
	if (!s_isFramed)
		return;
	const IRegion2D film = around( wide / 2.0f, tall / 2.0f, FILM_WIDE * filmPixel(), FILM_TALL * filmPixel() );
	TheDisplay->drawVideoBuffer( s_picture, film.lo.x, film.lo.y, film.hi.x, film.hi.y );
}

/// the heading, and the grades the crate has come through
static void drawClimb( const OnlineBoard &board, const MatchDropMoment &now )
{
	enum { MIDDLE = 960, HEADING = 178, HEADING_TEXT = 50, NAME = 936, NAME_TEXT = 72, STEPS_TOP = 968, STEPS_FOOT = 988, STEP = 132, GAP = 12,
		SLANT = 10 };
	static const Real UNLIT = 0.3f;
	board.words( MIDDLE, HEADING, TheGameText->fetch( "SKIN:EarnedDrop" ), HEADING_TEXT, faded( UIStyle::INK, now.heading ), TRUE, HOME_CENTRE );
	if (now.isShaken)
	{
		const Color color = TankSkin_rarityColor( now.reached );
		const UnicodeString name = TheGameText->fetch( TankSkin_rarityLabel( now.reached ) );
		board.words( MIDDLE, NAME, name, NAME_TEXT, color, TRUE, HOME_CENTRE );
		board.words( MIDDLE, NAME, name, NAME_TEXT, faded( UIStyle::INK, now.glare ), TRUE, HOME_CENTRE );
	}
	const Int first = MIDDLE - ( TANK_SKIN_RARITIES * STEP + ( TANK_SKIN_RARITIES - 1 ) * GAP ) / 2;
	for (Int grade = 0; grade < TANK_SKIN_RARITIES; ++grade)
	{
		const Int left = first + grade * ( STEP + GAP );
		std::vector<ICoord2D> step;
		step.push_back( board.at( left + SLANT, STEPS_TOP, 0, 0 ).lo );
		step.push_back( board.at( left + STEP + SLANT, STEPS_TOP, 0, 0 ).lo );
		step.push_back( board.at( left + STEP - SLANT, STEPS_FOOT, 0, 0 ).lo );
		step.push_back( board.at( left - SLANT, STEPS_FOOT, 0, 0 ).lo );
		const Bool isLit = now.isShaken && grade <= now.reached;
		homeArea( step, isLit ? TankSkin_rarityColor( (TankSkinRarity)grade ) : faded( UIStyle::MUTED, UNLIT * now.heading ) );
	}
}

/// a frame inside a box, inset and thick in film pixels
static void drawFrame( const IRegion2D &box, Real inset, Real thick, Color color )
{
	const Int in = REAL_TO_INT( inset * filmPixel() ), line = max( 1, REAL_TO_INT( thick * filmPixel() ) );
	const Int left = box.lo.x + in, top = box.lo.y + in, wide = box.hi.x - box.lo.x - 2 * in, tall = box.hi.y - box.lo.y - 2 * in;
	if (wide <= 2 * line)
		return;
	TheDisplay->drawFillRect( left, top, wide, line, color );
	TheDisplay->drawFillRect( left, top + tall - line, wide, line, color );
	TheDisplay->drawFillRect( left, top + line, line, tall - 2 * line, color );
	TheDisplay->drawFillRect( left + wide - line, top + line, line, tall - 2 * line, color );
}

/// the rarer the skin, the more its frame has: thicker, then its corners, an inner line, and a crest for the rarest
static void drawCardFrame( const IRegion2D &card, Color color )
{
	enum { THIN = 4, CORNER = 74, CORNER_OUT = 9, CORNER_THICK = 9, INNER = 16, INNER_THICK = 2, CREST = 30 };
	drawFrame( card, 0.0f, (Real)( THIN + s_skin.grade ), color );
	const Real pixel = filmPixel();
	if (s_skin.grade >= TANK_SKIN_UNCOMMON)
	{
		const Int out = REAL_TO_INT( CORNER_OUT * pixel ), thick = REAL_TO_INT( CORNER_THICK * pixel );
		const Int across = min( REAL_TO_INT( CORNER * pixel ), ( card.hi.x - card.lo.x ) / 3 ), down = REAL_TO_INT( CORNER * pixel );
		for (Int x : { card.lo.x - out, card.hi.x + out - across })
			for (Int y : { card.lo.y - out, card.hi.y + out - thick })
				TheDisplay->drawFillRect( x, y, across, thick, color );
		for (Int x : { card.lo.x - out, card.hi.x + out - thick })
			for (Int y : { card.lo.y - out, card.hi.y + out - down })
				TheDisplay->drawFillRect( x, y, thick, down, color );
	}
	if (s_skin.grade >= TANK_SKIN_RARE)
		drawFrame( card, INNER, INNER_THICK, color );
	if (s_skin.grade == TANK_SKIN_IMMORTAL)
	{
		const Int reach = REAL_TO_INT( CREST * pixel ), middle = ( card.lo.x + card.hi.x ) / 2;
		const std::vector<ICoord2D> crest = { { middle, card.lo.y - reach }, { middle + reach, card.lo.y }, { middle, card.lo.y + reach },
			{ middle - reach, card.lo.y } };
		homeArea( crest, color );
	}
}

/// the words' size on the menu board for one in film pixels, smaller where they would not fit in room film pixels
static Int fittingText( const UnicodeString &words, Int filmText, Real room )
{
	const Int text = REAL_TO_INT( homeUnits( REAL_TO_INT( filmText * filmPixel() ) ) );
	const Real wide = (Real)homeWidth( words, homeFont( text, TRUE ) ), most = room * filmPixel();
	return wide > most ? REAL_TO_INT( text * most / wide ) : text;
}

static void drawCardFace( const IRegion2D &card, Real size, Real words )
{
	enum { NAME_TEXT = 58, USE_TEXT = 30, GRADE_TEXT = 36, NAME = 548, USE = 602, GRADE = 660, TINT_FIRST = 40, TINT_LAST = 110 };
	static const Real ROOM = CARD_WIDE - 60.0f;
	static const Real ABILITY_SHARE = 0.3f, ABILITY_TALL = 0.8f;			// of the card's width, and an EA button's 60 by 48
	const Color color = TankSkin_rarityColor( s_skin.grade );
	IRegion2D picture = card, ground = card;
	picture.hi.y = ground.lo.y = card.lo.y + REAL_TO_INT( PICTURE_TALL * filmPixel() * size );
	TheDisplay->drawImage( s_skin.picture, picture.lo.x, picture.lo.y, picture.hi.x, picture.hi.y );
	homeFade( ground, TINT_FIRST, TINT_LAST, FALSE, color );
	if (s_skin.ability)
	{
		const Int wide = REAL_TO_INT( ( card.hi.x - card.lo.x ) * ABILITY_SHARE );
		const IRegion2D button = { { picture.lo.x, picture.hi.y - REAL_TO_INT( CARD_WIDE * filmPixel() * size * ABILITY_SHARE * ABILITY_TALL ) },
			{ picture.lo.x + wide, picture.hi.y } };
		TheDisplay->drawImage( s_skin.ability, button.lo.x, button.lo.y, button.hi.x, button.hi.y );
		homeEdge( button, UIStyle::FRAME );
	}
	if (words <= 0.0f)
		return;
	const struct { UnicodeString words; Int text, middle; Color color; } lines[] = { { s_skin.name, NAME_TEXT, NAME, UIStyle::INK },
		{ s_skin.use, USE_TEXT, USE, UIStyle::MUTED }, { s_skin.gradeName, GRADE_TEXT, GRADE, color } };
	for (size_t i = 0; i < ARRAY_SIZE( lines ); ++i)
		homeWords( lines[ i ].words, homeFont( fittingText( lines[ i ].words, lines[ i ].text, ROOM ), TRUE ), ( card.lo.x + card.hi.x ) / 2,
			card.lo.y + REAL_TO_INT( lines[ i ].middle * filmPixel() ), faded( lines[ i ].color, words ), HOME_CENTRE );
}

static void drawCard( const MatchDropMoment &now )
{
	enum { SIDE_ROOM = 24, BACK_INSET = 40, BACK_THICK = 3 };
	static const Color GROUND = GameMakeColor( 0x10, 0x13, 0x1f, 0xff );
	static const Real THINNEST = 0.02f;
	const Real pixel = filmPixel(), facing = cosf( now.turn );
	const Real whole = CARD_WIDE * pixel * now.size, wide = whole * max( fabsf( facing ), THINNEST );
	const Real across = max( TheDisplay->getWidth() / 2.0f + now.across * FILM_UNIT * pixel, whole / 2 + SIDE_ROOM * pixel );
	const Real down = TheDisplay->getHeight() / 2.0f - now.up * FILM_UNIT * pixel;
	const IRegion2D card = around( across, down, wide, CARD_TALL * pixel * now.size );
	const Color color = TankSkin_rarityColor( s_skin.grade );
	homeFill( card, GROUND );
	if (facing > 0.0f)
		drawCardFace( card, now.size, now.words );
	else
		drawFrame( card, BACK_INSET * fabsf( facing ), BACK_THICK, color );
	drawCardFrame( card, color );
	homeFill( card, faded( UIStyle::INK, now.flash ) );
}

static void pressWear( Int )
{
	onlineWearSkin( s_skin.id );
}

static void pressContinue( Int )
{
	MatchDrop_close();
}

static const Real KEYS_FROM = 0.95f;			///< after the card has landed

/// beside the card: what fell, how rare it is, and the keys
static void drawReveal( const OnlineBoard &board, Real landed )
{
	enum { LEFT = 1010, SLIDE = 70, ROOM = 850, HEADING = 372, HEADING_TEXT = 40, NAME = 500, NAME_TEXT = 160, USE = 612, USE_TEXT = 50,
		TAG_TOP = 654, TAG_FOOT = 730, TAG_TEXT = 56, TAG_PAD = 28, TAG_SLANT = 18, TAG_GROUND = 60, KEYS_TOP = 796, KEYS_FOOT = 878, WEAR_RIGHT = 1340,
		GO_LEFT = 1366, GO_RIGHT = 1696, KEY_TEXT = 34, TICK_WIDE = 60, TICK_ROOM = 70 };
	static const Real SLIDE_IN = 0.45f, APART = 0.1f, TICK_LARGER = 3.4f;
	static const Int LARGEST_LETTER = 330;			// pixels: a larger glyph outgrows the font's buffer (CHAR_BUFFER_LEN)
	const Color color = TankSkin_rarityColor( s_skin.grade );
	const Int largest = min( (Int)NAME_TEXT, REAL_TO_INT( homeUnits( LARGEST_LETTER ) ) );
	const Real wide = homeUnits( homeWidth( s_skin.name, homeFont( largest, TRUE ) ) );
	const struct { UnicodeString words; Int text, middle; Color color; } lines[] = {
		{ UIStyle::capitals( TheGameText->fetch( "GUI:OnlineXpNewSkin" ) ), HEADING_TEXT, HEADING, UIStyle::ACTIVE },
		{ s_skin.name, wide > ROOM ? REAL_TO_INT( largest * ROOM / wide ) : largest, NAME, UIStyle::GOLD },
		{ s_skin.use, USE_TEXT, USE, UIStyle::INK } };
	for (size_t i = 0; i < ARRAY_SIZE( lines ); ++i)
	{
		const Real shown = settling( through( landed, i * APART, SLIDE_IN ) );
		board.words( LEFT + ( 1.0f - shown ) * SLIDE, lines[ i ].middle, lines[ i ].words, lines[ i ].text, faded( lines[ i ].color, shown ), TRUE,
			HOME_LEFT, ROOM );
	}
	const Real tagged = settling( through( landed, ARRAY_SIZE( lines ) * APART, SLIDE_IN ) );
	const Real right = LEFT + 2 * TAG_PAD + homeUnits( homeWidth( s_skin.gradeName, homeFont( TAG_TEXT, TRUE ) ) );
	const std::vector<ICoord2D> tag = { board.at( LEFT + TAG_SLANT, TAG_TOP, 0, 0 ).lo, board.at( right + TAG_SLANT, TAG_TOP, 0, 0 ).lo,
		board.at( right, TAG_FOOT, 0, 0 ).lo, board.at( LEFT, TAG_FOOT, 0, 0 ).lo };
	homeArea( tag, UIStyle::withAlpha( color, REAL_TO_INT( TAG_GROUND * tagged ) ) );
	board.words( LEFT + TAG_PAD + TAG_SLANT / 2, ( TAG_TOP + TAG_FOOT ) / 2, s_skin.gradeName, TAG_TEXT, faded( color, tagged ), TRUE );
	if (landed < KEYS_FROM)
		return;
	const IRegion2D wear = board.at( LEFT, KEYS_TOP, WEAR_RIGHT, KEYS_FOOT );
	if (TankSkin_localLoadout() & TankSkin_alone( s_skin.id ))
	{
		homeMark( board.at( LEFT, KEYS_TOP, LEFT + TICK_WIDE, KEYS_FOOT ), HOME_MARK_YES, UIStyle::ACTIVE, TICK_LARGER );
		board.words( LEFT + TICK_ROOM, ( KEYS_TOP + KEYS_FOOT ) / 2, TheGameText->fetch( "GUI:UnitEquipped" ), KEY_TEXT, UIStyle::ACTIVE, TRUE,
			HOME_LEFT, WEAR_RIGHT - LEFT - TICK_ROOM );
	}
	else
		homeMainKey( board.pane, wear, TheGameText->fetch( "GUI:OnlineSkinsWear" ), UnicodeString::TheEmptyString, pressWear, TRUE, TRUE, KEY_TEXT );
	homeMainKey( board.pane, board.at( GO_LEFT, KEYS_TOP, GO_RIGHT, KEYS_FOOT ), TheGameText->fetch( "GUI:SoloContinue" ),
		UnicodeString::TheEmptyString, pressContinue, TRUE, FALSE, KEY_TEXT );
}

static void pressSkip( Int )
{
	MatchDrop_skip();
}

static void drawDrop( GameWindow *pane, WinInstanceData * )
{
	homeStandOn( TRUE );
	OnlineBoard board;
	board.pane = pane;
	board.sight = homePaneBegin( pane );
	board.zero = homeRect( 0, 0, 0, 0 );
	drawFilm();
	const MatchDropMoment now = MatchDrop_at( s_skin.grade, s_seconds );
	if (s_isArriving || now.isClimbing)
		homeCell( pane, board.sight, pressSkip );
	if (!s_isArriving && now.isClimbing)
		drawClimb( board, now );
	else if (!s_isArriving)
	{
		drawCard( now );
		drawReveal( board, now.landed );
	}
	homeStandOn( FALSE );
}

//-------------------------------------------------------------------------------------------------
Bool MatchDrop_open( GameWindow *screen, Int id, const AsciiString &side )
{
	AsciiString unit, unitLabel, label;
	if (!TankSkin_describe( id, unit, unitLabel, label ))
		return FALSE;
	MatchDrop_close();
	const CommandButton *ability = TheControlBar->findCommandButton( TankSkin_abilityButton( id ) );
	s_skin.id = id;
	s_skin.grade = TankSkin_rarity( id );
	s_skin.name = UIStyle::capitals( TheGameText->fetch( label ) );
	s_skin.use = homeJoined( TheGameText->fetch( unitLabel ), skinSlotName( TankSkin_slot( id ), ability ) );
	s_skin.gradeName = TheGameText->fetch( TankSkin_rarityLabel( s_skin.grade ) );
	s_skin.picture = skinEffectPicture( id );
	s_skin.ability = ability ? ControlBar_abilityImage( ability, id ) : NULL;

	s_updatedAt = Clock_Milliseconds();
	s_seconds = 0.0f;
	s_cues = MatchDrop_arrivalCues( side );
	s_nextCue = 0;
	AsciiString arrival;
	arrival.format( "MatchDropArrival%s", side.str() );
	s_isArriving = openFilm( arrival );
	DEBUG_LOG(( "MATCH DROP arrival side=%s film=%d\n", side.str(), s_isArriving ));
	if (!s_isArriving)
		startOpening();

	s_pane = homeMakePane( screen, "ScoreScreen.wnd:MatchDrop", GameWinDefaultSystem, drawDrop );
	s_pane->winSetPosition( 0, 0 );
	s_pane->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );
	return TRUE;
}

Bool MatchDrop_skip( void )
{
	if (s_pane == NULL)
		return FALSE;
	if (s_isArriving)
		startOpening();
	const Real burst = MatchDrop_burst( s_skin.grade );
	if (s_seconds < burst)
		s_film->frameGoto( REAL_TO_INT( burst * FRAMES_A_SECOND + 0.5f ) + 1 );		// the player counts its frames from 1
	else if (s_seconds >= burst + SPIN_OUT + KEYS_FROM)
		MatchDrop_close();
	return TRUE;
}

void MatchDrop_close( void )
{
	if (s_pane)
		TheWindowManager->winDestroy( s_pane );
	s_pane = NULL;
	silence();
	closeFilm();
	freePicture();
}
