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

// FILE: EndScreenSteps.cpp ///////////////////////////////////////////////////////////////////////
//
// The steps the end of a match is told in (EndScreenSteps.h): what they say, and the pane that turns from one to the
// next.  EndScreenPages.cpp draws the held match's page, the MVP's and the XP's, the end screen its own score's.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <cmath>

#include "GameClient/Display.h"
#include "GameClient/EndScreenPages.h"
#include "GameClient/EndScreenSteps.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/HotKey.h"
#include "GameClient/MatchDrop.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/ScoreScreenVerdict.h"
#include "GameClient/ScreenFilm.h"
#include "GameClient/UIStyle.h"
#include "GameNetwork/Online/OnlineProfile.h"
#include "Lib/Clock.h"

using UIStyle::through;
using UIStyle::settling;

//-------------------------------------------------------------------------------------------------
// What the steps say.
//-------------------------------------------------------------------------------------------------
static Int partOf( Int own, Int64 everybodys, Int weight )
{
	return everybodys > 0 ? (Int)( (Int64)max( own, 0 ) * weight / everybodys ) : 0;
}

std::vector<Int> EndSteps_merits( const std::vector<EndSeat> &seats )
{
	enum { FOUGHT_FOR = 500, HELD = 200, EARNED = 200, ARMY = 100 };
	Int64 foughtFor = 0, held = 0, earned = 0, army = 0;
	for (size_t i = 0; i < seats.size(); ++i)
	{
		foughtFor += max( seats[ i ].foughtFor, 0 );
		held += max( seats[ i ].held, 0 );
		earned += max( seats[ i ].earned, 0 );
		army += max( seats[ i ].army, 0 );
	}
	std::vector<Int> merits;
	for (size_t i = 0; i < seats.size(); ++i)
		merits.push_back( partOf( seats[ i ].foughtFor, foughtFor, FOUGHT_FOR ) + partOf( seats[ i ].held, held, HELD )
			+ partOf( seats[ i ].earned, earned, EARNED ) + partOf( seats[ i ].army, army, ARMY ) );
	return merits;
}

/// the best of those who won, or of those who did not; -1 without one
static Int bestSeat( const std::vector<EndSeat> &seats, Bool isWinner )
{
	const std::vector<Int> merits = EndSteps_merits( seats );
	Int best = -1;
	for (Int i = 0; i < (Int)seats.size(); ++i)
	{
		if (seats[ i ].isWinner != isWinner)
			continue;
		const EndSeat &seat = seats[ i ];
		if (best < 0)
			best = i;
		else if (merits[ i ] != merits[ best ])
			best = merits[ i ] > merits[ best ] ? i : best;
		else if (seat.score != seats[ best ].score)
			best = seat.score > seats[ best ].score ? i : best;
		else if (seat.foughtFor != seats[ best ].foughtFor)
			best = seat.foughtFor > seats[ best ].foughtFor ? i : best;
		else if (seat.number < seats[ best ].number)
			best = i;
	}
	return best;
}

Int EndSteps_mvp( const std::vector<EndSeat> &seats )
{
	const Int best = bestSeat( seats, TRUE );
	const Bool hasFought = best >= 0 && ( seats[ best ].foughtFor > 0 || seats[ best ].held > 0 || seats[ best ].earned > 0 );
	return hasFought ? best : -1;
}

std::vector<EndNote> EndSteps_notes( const std::vector<EndSeat> &seats, Int mvp, const std::vector<Int> &holders )
{
	enum { DUEL = 2 };
	const size_t most = seats.size() <= DUEL ? 1 : 2;
	std::vector<EndNote> notes;
	Bool hasBeaten = FALSE;
	for (Int heading = 0; heading < (Int)holders.size() && notes.size() < most; ++heading)
	{
		const Int holder = holders[ heading ];
		if (holder < 0 || holder == mvp || ( !notes.empty() && notes[ 0 ].seat == holder ))
			continue;
		const EndNote note = { holder, heading };
		notes.push_back( note );
		hasBeaten = hasBeaten || !seats[ holder ].isWinner;
	}
	const Int beaten = hasBeaten ? -1 : bestSeat( seats, FALSE );
	if (beaten < 0)
		return notes;
	if (notes.size() == most)
		notes.pop_back();
	enum { DESTROYED, EARNED, ARMY };
	const EndSeat &seat = seats[ beaten ];
	const EndNote note = { beaten, seat.foughtFor > 0 ? DESTROYED : seat.earned > 0 ? EARNED : ARMY };
	notes.push_back( note );
	return notes;
}

/// as the site counts it (App\Online levels): 500 for the first, 50 more for each after it
Int EndSteps_profileNeed( Int level )
{
	enum { FIRST = 500, MORE = 50 };
	return FIRST + MORE * ( level - 1 );
}

EndLevel EndSteps_levelAfter( Int level, Int into, Int gained, const std::vector<Int> &needs )
{
	EndLevel now = { level, into + gained, needs.empty() ? 0 : needs[ 0 ] };
	for (size_t next = 1; next < needs.size() && now.need > 0 && now.into >= now.need; ++next)
	{
		now.into -= now.need;
		now.need = needs[ next ];
		++now.level;
	}
	return now;
}

static const Real HELD_FROM = 1.5f, HELD_RUNS = 2.6f;

Real EndSteps_heldAt( Bool hasNights, Int count, Int step )
{
	static const Real EVER_FASTER = 0.72f;
	const Real share = count > 1 ? (Real)step / ( count - 1 ) : 0.0f;
	return HELD_FROM + HELD_RUNS * ( hasNights ? share : powf( share, EVER_FASTER ) );
}

Int EndSteps_heldBy( Bool hasNights, Int count, Real seconds )
{
	Int reached = 0;
	while (reached < count && seconds >= EndSteps_heldAt( hasNights, count, reached ))
		++reached;
	return reached;
}

EndRowMoment EndSteps_rowAt( Real seconds, Int row, Bool isRight, Bool isCrowded )
{
	static const Real FIRST = 0.45f, APART = 0.11f, APART_CROWDED = 0.032f, RIGHT_LATER = 0.1f, COMES = 0.6f, SHOWS = 0.25f;
	static const Real CHART_AFTER = 0.35f, CHART_DRAWS = 1.4f;
	const Real at = FIRST + row * ( isCrowded ? APART_CROWDED : APART ) + ( isRight ? RIGHT_LATER : 0.0f );
	EndRowMoment now;
	now.aside = 1.0f - settling( through( seconds, at, COMES ) );
	now.shown = through( seconds, at, SHOWS );
	now.chart = settling( through( seconds, at + CHART_AFTER, CHART_DRAWS ) );
	return now;
}

Real EndSteps_figuresAt( Real seconds )
{
	return settling( through( seconds, 1.0f, 1.35f ) );
}

Real EndSteps_bestAt( Real seconds, Int column )
{
	return through( seconds, 2.5f + column * 0.055f, 0.25f );
}

static const Real RIBBON_AT = 3.25f, RIBBON_FALLS = 0.14f;

EndStampMoment EndSteps_ribbonAt( Real seconds )
{
	static const Real FROM_SIZE = 3.4f, FLASH_SPEED = 5.0f;
	const Real fallen = through( seconds, RIBBON_AT, RIBBON_FALLS ), landed = RIBBON_AT + RIBBON_FALLS;
	EndStampMoment now;
	now.size = fallen > 0.0f ? FROM_SIZE + ( 1.0f - FROM_SIZE ) * fallen * fallen : 0.0f;
	now.flash = seconds < landed ? 0.0f : expf( -FLASH_SPEED * ( seconds - landed ) );
	return now;
}

Real EndSteps_settled( EndStep step )
{
	switch (step)
	{
		case END_STEP_RESULT: return 6.3f;
		case END_STEP_MVP: return 5.5f;
		case END_STEP_SCORE: return 4.0f;
		case END_STEP_XP: return 4.6f;
	}
	return 0.0f;
}

Real EndSteps_stands( EndStep step, Bool isCrowded )
{
	switch (step)
	{
		case END_STEP_RESULT: return 8.4f;
		case END_STEP_MVP: return 7.8f;
		case END_STEP_SCORE: return isCrowded ? 9.0f : 6.2f;
		case END_STEP_XP: return 6.6f;
	}
	return 0.0f;
}

//-------------------------------------------------------------------------------------------------
// Which step stands, and the way to the next.
//-------------------------------------------------------------------------------------------------
static const Real TURN_HALF = 0.21f;					///< the slab covers the old step, then uncovers the new one
static const Real TURN = 2.0f * TURN_HALF;
static const Real WORD_OUT = 0.15f;						///< the verdict's letters, over the film that follows them
static const Real STILL_FILM_FROM = 1.0f;			///< second of the MVP's page at which the film without a photograph begins
enum { VERDICT = -1 };												///< before the first step

static Bool s_isOpen = FALSE;
static EndStepFacts s_facts;
static GameWindow *s_screen = NULL, *s_pane = NULL;
static std::vector<EndStep> s_steps;
static Int s_at = VERDICT, s_from = VERDICT;	///< an index into them, their number for the panel
static Int s_furthest = VERDICT;
static Bool s_isRevisited = FALSE;						///< he went back to it, so it stays until he leaves it
static Real s_seconds = 0.0f, s_fromSeconds = 0.0f;
static Real s_turned = TURN;									///< seconds into the turn from s_from to s_at
static Bool s_isUncovered = TRUE;
static Real s_barShown = 0.0f, s_barSteps = 0.0f;		///< how much of it has come, and for how many steps it is laid
static UnsignedInt s_updatedAt = 0;						///< 0 until the first update, before which no time has passed
static ScreenFilm s_film;
static Real s_filmFrom = 0.0f;								///< the page's second at which the film's first frame is due
static Bool s_hasFilm = FALSE;
static Bool s_isOverVerdict = FALSE;					///< the film has begun and the verdict's letters are still going
static ScreenSounds s_sounds;
static OnlineXp s_xp;
static AsciiString s_carrier;

static Bool isStep( Int at )
{
	return at >= 0 && at < (Int)s_steps.size();
}

static Bool isTurning( void )
{
	return s_turned < TURN;
}

static std::vector<ScreenCue> scoreCues( void )
{
	static const Real ROWS_AT = 0.45f, ROW_APART = 0.11f, COUNTS_FROM = 1.0f, COUNTS_UNTIL = 2.2f, COUNT_APART = 0.12f;
	std::vector<ScreenCue> cues;
	for (Int row = 0; row < 2; ++row)
		cues.push_back( { ROWS_AT + row * ROW_APART, "GUIScoreScreenPictures" } );
	for (Real at = COUNTS_FROM; at < COUNTS_UNTIL; at += COUNT_APART)
		cues.push_back( { at, "GUIScoreScreenTick" } );
	if (s_facts.hasMvp)
	{
		cues.push_back( { RIBBON_AT + RIBBON_FALLS, "EndScreenLetter" } );
		cues.push_back( { RIBBON_AT + RIBBON_FALLS, "EndScreenLevel" } );
	}
	return cues;
}

static void startSounds( void )
{
	std::vector<ScreenCue> cues;
	if (isStep( s_at ) && s_steps[ s_at ] == END_STEP_RESULT)
		cues = EndScreenPages_heldCues( s_facts.held );
	else if (isStep( s_at ) && s_steps[ s_at ] == END_STEP_MVP)
		cues = EndScreenPages_mvpCues( s_facts.mvp, s_facts.isWon );
	else if (isStep( s_at ) && s_steps[ s_at ] == END_STEP_SCORE)
		cues = scoreCues();
	else if (isStep( s_at ) && s_steps[ s_at ] == END_STEP_XP)
		cues = EndScreenPages_xpCues( s_xp );
	s_sounds.start( cues );
}

static void openFilm( const char *name, Real from )
{
	s_hasFilm = s_film.open( name );
	s_filmFrom = from;
	if (s_hasFilm && s_seconds > from)
		s_film.goTo( s_seconds - from );
}

static void turnTo( Int at )
{
	s_from = s_at;
	s_fromSeconds = s_seconds;
	s_at = at;
	s_turned = 0.0f;
	s_isUncovered = FALSE;
	s_isRevisited = at <= s_furthest;
	s_furthest = max( s_furthest, at );
	s_seconds = 0.0f;
	if (isStep( at ) && s_isRevisited)
		s_seconds = EndSteps_settled( s_steps[ at ] );
	else if (isStep( at ) && s_steps[ at ] == END_STEP_MVP)
		s_seconds = STILL_FILM_FROM;
	if (isStep( at ) && s_steps[ at ] == END_STEP_MVP)
		openFilm( "MvpOpening", STILL_FILM_FROM );
	startSounds();
	AudioEventRTS sound( "GUITransitionFade" );
	TheAudio->addAudioEvent( &sound );
}

/// the slab covers everything: what stood under it goes, what comes is made
static void uncover( void )
{
	s_isUncovered = TRUE;
	if (s_from == VERDICT)
		ScoreScreenVerdict_close();
	else if (isStep( s_from ) && s_steps[ s_from ] == END_STEP_MVP)
		s_film.close();
	else if (isStep( s_from ) && s_steps[ s_from ] == END_STEP_DROP)
		MatchDrop_close();
	if (!isStep( s_at ))
		s_facts.layScore( FALSE );
	else if (s_steps[ s_at ] == END_STEP_SCORE)
		s_facts.layScore( TRUE );
	else if (s_steps[ s_at ] == END_STEP_DROP)
		MatchDrop_open( s_screen, s_xp.drop, s_carrier );
}

static void pressOn( Int )
{
	EndScreenSteps_press();
}

static void pressStep( Int index )
{
	if (!isTurning() && index != s_at)
		turnTo( index );
}

//-------------------------------------------------------------------------------------------------
// Drawing.
//-------------------------------------------------------------------------------------------------
static const Color SLAB = GameMakeColor( 7, 10, 34, 255 );

/// slanted across the screen, from one line to another, each named by where it is at the screen's middle
static void drawSlant( Real left, Real right, Color color )
{
	static const Real LEAN = 0.38f;			// of the screen's height, from its top to its foot
	static const Real BEYOND = 1.0f;		// screens over and under this one, where the line's square ends are out of sight
	const Real tall = (Real)TheDisplay->getHeight(), middle = ( left + right ) / 2, reach = tall * ( 0.5f + BEYOND );
	const Int thick = REAL_TO_INT_CEIL( ( right - left ) / sqrtf( 1.0f + LEAN * LEAN ) );
	TheDisplay->drawLine( REAL_TO_INT( middle + LEAN * reach ), REAL_TO_INT( tall / 2 - reach ), REAL_TO_INT( middle - LEAN * reach ),
		REAL_TO_INT( tall / 2 + reach ), (Real)max( thick, 1 ), color );
}

static void drawTurn( void )
{
	static const Real GLOW = 80.0f, LINE = 12.0f, OUTSIDE = 0.3f;
	static const Color LINE_COLOR = GameMakeColor( 235, 250, 255, 255 );
	const Real wide = (Real)TheDisplay->getWidth(), outside = wide * OUTSIDE;
	const Real covered = s_turned / TURN_HALF, half = covered < 1.0f ? covered : covered - 1.0f;
	const Real edge = -outside + ( wide + 2.0f * outside ) * half * half * ( 3.0f - 2.0f * half );
	if (covered < 1.0f)
		drawSlant( -2.0f * outside, edge, SLAB );
	else
		drawSlant( edge, wide + 2.0f * outside, SLAB );
	const Real glow = homePx( GLOW ), line = homePx( LINE );
	drawSlant( edge - glow, edge + glow, UIStyle::withAlpha( UIStyle::EDGE_LIT, 60 ) );
	drawSlant( edge - glow / 3, edge + glow / 3, UIStyle::withAlpha( UIStyle::EDGE_LIT, 120 ) );
	drawSlant( edge - line / 2, edge + line / 2, LINE_COLOR );
}

static UnicodeString stepName( EndStep step )
{
	switch (step)
	{
		case END_STEP_RESULT: return UIStyle::capitals( TheGameText->fetch( "GUI:EndResult" ) );
		case END_STEP_MVP: return UnicodeString( u"MVP" );
		case END_STEP_SCORE: return UIStyle::capitals( TheGameText->fetch( "GUI:SummaryScore" ) );
		case END_STEP_XP: return UnicodeString( u"XP" );
		case END_STEP_DROP: return UIStyle::capitals( TheGameText->fetch( "GUI:StepDrop" ) );
	}
	return UnicodeString::TheEmptyString;
}

static Real stepShare( Int index )
{
	const Real stands = EndSteps_stands( s_steps[ index ], s_facts.isCrowded );
	return s_isRevisited || stands <= 0.0f ? 1.0f : min( s_seconds / stands, 1.0f );
}

static void drawBar( const OnlineBoard &board, Real shown )
{
	enum { MIDDLE = 960, WIDE = 236, GAP = 14, TOP = 62, FOOT = 69, NAME = 39, NAME_TEXT = 28, TICK = 24, TICK_TOP = 27, TICK_FOOT = 51, TICK_ROOM = 32, COMING = 76,
		PASSED = 128 };
	const Int current = s_isUncovered ? s_at : s_from;
	const Real first = MIDDLE - ( s_barSteps * ( WIDE + GAP ) - GAP ) / 2;
	for (Int i = 0; i < (Int)s_steps.size(); ++i)
	{
		const Real left = first + i * ( WIDE + GAP );
		const Bool isPassed = i < current, isCurrent = i == current;
		homeFill( board.at( left, TOP, left + WIDE, FOOT ), UIStyle::withAlpha( UIStyle::TAB_EDGE, REAL_TO_INT( COMING * shown ) ) );
		if (isPassed || isCurrent)
			homeFill( board.at( left, TOP, left + WIDE * ( isCurrent && s_isUncovered ? stepShare( i ) : 1.0f ), FOOT ),
				UIStyle::withAlpha( UIStyle::ACTIVE, REAL_TO_INT( ( isCurrent ? 255 : PASSED ) * shown ) ) );
		if (isPassed)
			homeMark( board.at( left, TICK_TOP, left + TICK, TICK_FOOT ), HOME_MARK_YES, UIStyle::withAlpha( UIStyle::ACTIVE, REAL_TO_INT( 190 * shown ) ), 1.6f );
		board.words( left + ( isPassed ? TICK_ROOM : 0 ), NAME, stepName( s_steps[ i ] ), NAME_TEXT,
			UIStyle::withAlpha( isPassed || isCurrent ? UIStyle::INK : UIStyle::MUTED, REAL_TO_INT( 255 * shown ) ), TRUE, HOME_LEFT, WIDE - TICK_ROOM );
		if (isPassed)
			homeCell( board.pane, board.at( left, TICK_TOP, left + WIDE, FOOT ), pressStep, i );
	}
}

void EndScreenSteps_drawOver( const OnlineBoard &board )
{
	enum { KEY_LEFT = 1588, KEY_TOP = 974, KEY_RIGHT = 1888, KEY_FOOT = 1036, KEY_TEXT = 34 };
	static const Real LEAVES = 0.3f, KEY_FROM = 0.5f;
	if (!s_isOpen)
		return;
	const Real shown = isStep( s_at ) ? s_barShown : 1.0f - through( s_turned, 0.0f, LEAVES );
	if (shown > 0.0f)
		drawBar( board, shown );
	if (shown > KEY_FROM)
		homeMainKey( board.pane, board.at( KEY_LEFT, KEY_TOP, KEY_RIGHT, KEY_FOOT ), TheGameText->fetch( "GUI:SoloContinue" ), UnicodeString::TheEmptyString,
			pressOn, TRUE, TRUE, KEY_TEXT );
	if (isTurning())
		drawTurn();
}

/// the photograph under a dark, which the figures are read on
static void drawGround( Int dark )
{
	const IRegion2D screen = { { 0, 0 }, { (Int)TheDisplay->getWidth(), (Int)TheDisplay->getHeight() } };
	homeFill( screen, SLAB );
	if (s_facts.photograph)
	{
		ScoreScreenVerdict_drawPhotograph( s_facts.photograph, screen, 255 );
		homeFill( screen, UIStyle::withAlpha( SLAB, dark ) );
	}
	TheDisplay->staleBackdrop();
}

static void drawPage( const OnlineBoard &board, EndStep step, Real seconds )
{
	enum { UNDER_MVP = 170, UNDER_SCORE = 150, UNDER_XP = 200 };
	switch (step)
	{
		case END_STEP_RESULT:
			EndScreenPages_drawHeld( board, s_facts.held, seconds );
			TheDisplay->staleBackdrop();
			break;
		case END_STEP_MVP:
			if (s_hasFilm)
				s_film.draw();
			else
				drawGround( UNDER_MVP );
			if (s_isOverVerdict)
				ScoreScreenVerdict_drawWord( 1.0f - through( seconds, 0.0f, WORD_OUT ) );
			EndScreenPages_drawMvp( board, s_facts.mvp, seconds );
			break;
		case END_STEP_SCORE:
			drawGround( UNDER_SCORE );
			s_facts.drawScore( seconds );
			break;
		case END_STEP_XP:
			drawGround( UNDER_XP );
			EndScreenPages_drawXp( board, s_xp, seconds );
			break;
		case END_STEP_DROP:
			break;
	}
}

static Int stepShown( void )
{
	return s_isUncovered ? s_at : s_from;
}

static void drawSteps( GameWindow *pane, WinInstanceData * )
{
	homeStandOn( TRUE );
	OnlineBoard board;
	board.pane = pane;
	board.sight = homePaneBegin( pane );
	board.zero = homeRect( 0, 0, 0, 0 );
	homeCell( pane, board.sight, pressOn );
	const Int shown = stepShown();
	if (isStep( shown ))
		drawPage( board, s_steps[ shown ], s_isUncovered ? s_seconds : s_fromSeconds );
	const Bool isDropsOwn = isStep( shown ) && s_steps[ shown ] == END_STEP_DROP;
	if (!isDropsOwn)
		EndScreenSteps_drawOver( board );
	homeStandOn( FALSE );
}

//-------------------------------------------------------------------------------------------------
static void begin( void )
{
	s_pane = homeMakePane( s_screen, "ScoreScreen.wnd:Steps", GameWinDefaultSystem, drawSteps );
	s_pane->winSetPosition( 0, 0 );
	s_pane->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );
	if (s_facts.hasMvp && !s_facts.isHeld && !s_facts.film.isEmpty())
		openFilm( s_facts.film.str(), 0.0f );
	if (!s_hasFilm && !s_facts.isHeld)
	{
		turnTo( 0 );
		return;
	}
	s_at = s_furthest = 0;
	s_isOverVerdict = s_hasFilm;
	startSounds();
}

void EndScreenSteps_open( GameWindow *screen, const EndStepFacts &facts )
{
	EndScreenSteps_close();
	s_facts = facts;
	s_screen = screen;
	if (facts.isHeld)
		s_steps.push_back( END_STEP_RESULT );
	if (facts.hasMvp)
		s_steps.push_back( END_STEP_MVP );
	s_steps.push_back( END_STEP_SCORE );
	s_isOpen = TRUE;
	s_updatedAt = 0;
	ScoreScreenVerdict_hold();
	DEBUG_LOG(( "END STEPS held=%d mvp=%d notes=%d won=%d film=%s\n", facts.isHeld ? facts.held.count : -1, facts.hasMvp, (Int)facts.mvp.notes.size(),
		facts.isWon, facts.film.str() ));
	// a held match has no verdict before its first step, which itself comes out of the black
	if (facts.isHeld)
		begin();
}

Bool EndScreenSteps_bringXp( const OnlineXp &xp, const AsciiString &carrier )
{
	if (!s_isOpen || ( s_at != VERDICT && !isStep( s_at ) ))
		return FALSE;
	s_xp = xp;
	s_carrier = carrier;
	if (xp.gained > 0)
		s_steps.push_back( END_STEP_XP );
	AsciiString unit, unitLabel, label;
	if (TankSkin_describe( xp.drop, unit, unitLabel, label ))
		s_steps.push_back( END_STEP_DROP );
	return TRUE;
}

static void showBar( Real passed )
{
	static const Real WITH_RESULT_FROM = 1.0f, WITH_MVP_FROM = 1.1f, COMES = 0.4f, STEPS_A_SECOND = 3.0f;
	const EndStep step = s_steps[ s_at ];
	const Bool isEarly = ( step == END_STEP_RESULT && s_seconds < WITH_RESULT_FROM ) || ( step == END_STEP_MVP && s_seconds < WITH_MVP_FROM );
	if (!isEarly && s_isUncovered)
		s_barShown = min( s_barShown + passed / COMES, 1.0f );
	const Real steps = (Real)s_steps.size();
	s_barSteps = s_barShown > 0.0f ? min( s_barSteps + passed * STEPS_A_SECOND, steps ) : steps;
}

/// the page's clock: the film's own while one plays, so that the pictures stay with it
static void turnClock( Real passed )
{
	const Bool isFilmed = s_steps[ s_at ] == END_STEP_MVP && s_film.isPlaying();
	if (isFilmed)
		s_film.turn();
	if (isFilmed && s_film.isPlaying())
		s_seconds = max( s_seconds, s_filmFrom + s_film.seconds() );
	else
		s_seconds += passed;
	s_sounds.play( s_seconds );
}

Bool EndScreenSteps_update( void )
{
	if (!s_isOpen)
		return FALSE;
	const UnsignedInt now = Clock_Milliseconds();
	const Real passed = s_updatedAt > 0 ? ( now - s_updatedAt ) / 1000.0f : 0.0f;
	s_updatedAt = now;
	if (s_at == VERDICT)
	{
		if (ScoreScreenVerdict_isOver())
			begin();
		return TRUE;
	}
	if (isTurning())
		s_turned += passed;
	if (!s_isUncovered && s_turned >= TURN_HALF)
		uncover();
	if (!isStep( s_at ))
	{
		if (!isTurning())
			EndScreenSteps_close();
		return s_isOpen;
	}
	turnClock( passed );
	showBar( passed );
	if (s_isOverVerdict && s_seconds >= WORD_OUT)
	{
		ScoreScreenVerdict_close();
		s_isOverVerdict = FALSE;
	}
	const Real stands = EndSteps_stands( s_steps[ s_at ], s_facts.isCrowded );
	if (!isTurning() && !s_isRevisited && stands > 0.0f && s_seconds >= stands)
		turnTo( s_at + 1 );
	return TRUE;
}

Bool EndScreenSteps_isOpen( void )
{
	return s_isOpen;
}

Bool EndScreenSteps_isCovering( void )
{
	return s_isOpen && isStep( stepShown() );
}

Bool EndScreenSteps_press( void )
{
	if (!s_isOpen || s_at == VERDICT)
		return FALSE;
	if (isTurning())
		return TRUE;
	const EndStep step = s_steps[ s_at ];
	const Real settled = EndSteps_settled( step );
	if (step == END_STEP_DROP && !MatchDrop_isResting())
		MatchDrop_skip();
	else if (s_seconds >= settled)
		turnTo( s_at + 1 );
	else
	{
		s_seconds = settled;
		if (step == END_STEP_MVP)
			s_film.goTo( settled - s_filmFrom );
	}
	return TRUE;
}

Bool EndScreenSteps_leave( void )
{
	if (!s_isOpen || s_at == VERDICT)
		return FALSE;
	if (!isTurning())
		turnTo( (Int)s_steps.size() );
	return TRUE;
}

void EndScreenSteps_close( void )
{
	if (s_pane)
		TheWindowManager->winDestroy( s_pane );
	s_pane = NULL;
	s_isOpen = s_hasFilm = s_isOverVerdict = FALSE;
	s_sounds.silence();
	s_film.close();
	s_steps.clear();
	s_at = s_from = s_furthest = VERDICT;
	s_isRevisited = FALSE;
	s_seconds = s_fromSeconds = s_filmFrom = s_barShown = s_barSteps = 0.0f;
	s_turned = TURN;
	s_isUncovered = TRUE;
}
