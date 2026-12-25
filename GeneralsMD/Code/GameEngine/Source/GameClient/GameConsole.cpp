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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

// FILE: GameConsole.cpp ////////////////////////////////////////////////////////////////////////
// Desc: The drop-down console.  Drawn with drawFillRect and DisplayStrings the way GraphDraw is,
//       rather than through a .wnd layout, so it needs no data file and works in the shell too.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/GameConsole.h"

#include "Common/ControlServer.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/GameEngine.h"
#include "Common/MessageStream.h"
#include "Common/OptionsCatalog.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Recorder.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/UserPreferences.h"
#include "Common/version.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/Online/OnlineQueues.h"

#include "GameClient/CinemaDirector.h"
#include "GameClient/Color.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Drawable.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/HotKey.h"
#include "GameClient/InGameUI.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/WindowLayout.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/GameText.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Keyboard.h"
#include "GameClient/MapEditor.h"
#include "GameClient/Mouse.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/UIStyle.h"
#include "GameClient/View.h"

GameConsole *TheGameConsole = NULL;

static const char *CONSOLE_FONT_NAME = "Courier";
static const Int CONSOLE_FONT_POINT_SIZE = 12;
static const Bool CONSOLE_FONT_BOLD = FALSE;

static const Real CONSOLE_HEIGHT_FRACTION = 0.45f;	///< share of the screen the panel covers
static const Int CONSOLE_PADDING = 6;
static const Int CONSOLE_LINE_GAP = 2;								///< pixels between rows on top of the font height
static const Int CONSOLE_EDGE_THICKNESS = 2;

static const Int CONSOLE_MAX_ROWS = 64;								///< display strings kept alive, one per drawable row
static const Int CONSOLE_SCROLLBACK_LIMIT = 256;
static const Int CONSOLE_HISTORY_LIMIT = 32;

static const WideChar *CONSOLE_PROMPT = u"> ";
static const WideChar *CONSOLE_CURSOR = u"_";
static const WideChar CONSOLE_FIRST_PRINTABLE_CHAR = u' ';

static const Color CONSOLE_PANEL_COLOR = GameMakeColor( 0, 0, 0, 190 );	///< Diplomacy.wnd's parent
static const Color CONSOLE_EDGE_COLOR = GameMakeColor( 47, 55, 168, 255 );
static const Color CONSOLE_INPUT_COLOR = GameMakeColor( 255, 255, 255, 255 );
static const Color CONSOLE_TEXT_COLOR = GameMakeColor( 190, 190, 190, 255 );
static const Color CONSOLE_SHADOW_COLOR = GameMakeColor( 0, 0, 0, 0 );

struct ConsoleCheat
{
	const char *name;
	CheatKind kind;
	Int defaultAmount;	///< what a bare command gives; zero marks a toggle
	const char *help;
};

/// "rankup max": more ranks than any general has, which Player::setRankLevel clamps to the top one
static const Int CHEAT_RANK_MAX = 100;

static const ConsoleCheat CONSOLE_CHEATS[] =
{
	{ "money",					CHEAT_MONEY,						10000,	"money [n]       add cash, 10000 by default" },
	{ "points",					CHEAT_GENERAL_POINTS,		1,			"points [n]      add general's points" },
	{ "freepoints",			CHEAT_UNLIMITED_POINTS,	0,			"freepoints      sciences cost no general's points" },
	{ "rankup",					CHEAT_RANK_UP,					1,			"rankup [n|max]  raise the general's rank, max to the top one" },
	{ "heroic",					CHEAT_HEROIC,						1,			"heroic          every unit you have goes heroic" },
	{ "reveal",					CHEAT_REVEAL_MAP,				1,			"reveal          lift the shroud for good" },
	{ "power",					CHEAT_INFINITE_POWER,		0,			"power           never run short of power" },
	{ "nocooldown",			CHEAT_NO_COOLDOWN,			0,			"nocooldown      generals powers and superweapons always ready" },
	{ "god",						CHEAT_GOD_MODE,					0,			"god             your side takes no damage" },
	{ "instantbuild",		CHEAT_INSTANT_BUILD,		0,			"instantbuild    build, train and upgrade in one frame" },
	{ "onehitkill",			CHEAT_ONE_HIT_KILL,			0,			"onehitkill      every hit you land kills" },
	{ "buildanywhere",	CHEAT_BUILD_ANYWHERE,		0,			"buildanywhere   structures stand up finished where you put them" },
};

static const Int CONSOLE_CHEAT_COUNT = sizeof( CONSOLE_CHEATS ) / sizeof( CONSOLE_CHEATS[ 0 ] );

//-------------------------------------------------------------------------------------------------
/** A match being played or watched, replays included.  The animated map behind the main menu is a
	* game to the logic too, which offered the cheats and the speed command on the main menu, and the
	* load before a match is not one yet. */
//-------------------------------------------------------------------------------------------------
static Bool isInMatch( void )
{
	return TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && !TheGameLogic->isLoadingMap();
}

//-------------------------------------------------------------------------------------------------
/** Cheats exist only in a campaign or skirmish match being played; anywhere else the console does
	* not mention them at all.  A Play vs AI match is rated online, so it has none either. */
//-------------------------------------------------------------------------------------------------
static Bool areCheatsAvailable( void )
{
	return isInMatch() && !TheGameLogic->isInMultiplayerGame() && !OnlineIsAIMatchLive()
		&& TheRecorder->getMode() != RECORDERMODETYPE_PLAYBACK;
}

/// what 'help' prints, a command's continuation lines carrying its flag
struct ConsoleHelpLine
{
	Bool matchOnly;
	const char *text;
};

static const ConsoleHelpLine CONSOLE_HELP[] =
{
	{ FALSE,	"help          this list" },
	{ FALSE,	"clear         empty the scrollback" },
	{ FALSE,	"echo <text>   print the text back" },
	{ FALSE,	"version       the game's version and build date" },
	{ FALSE,	"get [key]     a setting by its Options.ini key; no key lists them all" },
	{ FALSE,	"set <key> <v> change a setting and save it, e.g. 'set ShowNetBox no' hides the" },
	{ FALSE,	"              top right info strip" },
	{ FALSE,	"agent on [n]  let an AI on this PC (127.0.0.1, port 8787 or n) see your online lobby and play" },
	{ FALSE,	"              your seat in classic custom games; the room is told.  'agent off' ends it" },
	{ TRUE,		"speed [n]     game speed in percent of retail, 100 125 150 200, 'reset' the native one" },
	{ TRUE,		"freecam       photo mode: fly the camera anywhere, the whole map drawn, no interface." },
	{ TRUE,		"              W/S forward and back, A/D left and right, R up, F down, mouse turns," },
	{ TRUE,		"              wheel narrows and widens the lens, Shift faster; Esc or 'freecam' again" },
	{ TRUE,		"              lands.  'freecam x y z heading tilt [fov]' flies to a pose, angles in degrees" },
	{ TRUE,		"director      observer: the director camera on, again gives the camera back" },
	{ TRUE,		"pause, resume open and close the Esc menu, single player only" },
	{ TRUE,		"hidehud       the interface off, again brings it back; showmap=true keeps the radar" },
};

static const char *const MATCH_ONLY_COMMANDS[] =
	{ "speed", "freecam", "director", "pause", "resume", "hidehud", "cheats", "trainer", "spawn" };

static Bool isMatchOnlyCommand( const AsciiString &command )
{
	for( Int i = 0; i < (Int)ARRAY_SIZE( MATCH_ONLY_COMMANDS ); ++i )
		if( command == MATCH_ONLY_COMMANDS[ i ] )
			return TRUE;
	for( Int i = 0; i < CONSOLE_CHEAT_COUNT; ++i )
		if( command == CONSOLE_CHEATS[ i ].name )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Hands the cheat to the logic as a message and says what it will do.  A toggle reads the local
	* player's bit before the message lands, which is safe because only this machine sends one. */
//-------------------------------------------------------------------------------------------------
static AsciiString runCheat( const ConsoleCheat &cheat, AsciiString arguments )
{
	const Bool isToggle = cheat.defaultAmount == 0;
	Int amount = arguments.isEmpty() ? cheat.defaultAmount : atoi( arguments.str() );
	if( cheat.kind == CHEAT_RANK_UP && arguments.compareNoCase( "max" ) == 0 )
		amount = CHEAT_RANK_MAX;

	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_CHEAT );
	msg->appendIntegerArgument( cheat.kind );
	msg->appendIntegerArgument( amount );

	AsciiString result;
	if( isToggle )
		result.format( "%s %s", cheat.name, ThePlayerList->getLocalPlayer()->hasCheat( cheat.kind ) ? "off" : "on" );
	else
		result.format( "%s done", cheat.name );
	return result;
}

static AsciiString runSpawn( AsciiString arguments )
{
	AsciiString result;
	AsciiString countTok, nameTok;
	arguments.nextToken( &countTok );
	arguments.nextToken( &nameTok );

	Int count = countTok.isEmpty() ? 10 : atoi( countTok.str() );
	if( count < 1 ) count = 1;
	if( count > 200 ) count = 200;

	const ThingTemplate *tmpl = NULL;
	if( !nameTok.isEmpty() )
	{
		tmpl = TheThingFactory ? TheThingFactory->findTemplate( nameTok ) : NULL;
		if( tmpl == NULL )
		{
			result.format( "spawn: unknown unit '%s'", nameTok.str() );
			return result;
		}
	}
	else
	{
		if( TheInGameUI )
		{
			const DrawableList *sel = TheInGameUI->getAllSelectedDrawables();
			if( sel && !sel->empty() && sel->front() )
				tmpl = sel->front()->getTemplate();
		}
		if( tmpl == NULL && TheThingFactory )
			tmpl = TheThingFactory->findTemplate( AsciiString( "AmericaTankCrusader" ) );
		if( tmpl == NULL )
		{
			result = "spawn: no unit template found";
			return result;
		}
	}

	if( TheMouse == NULL || TheTacticalView == NULL )
	{
		result = "spawn: no mouse or view";
		return result;
	}

	const ICoord2D mousePos = TheMouse->getMouseStatus()->pos;
	Coord3D worldPos;
	TheTacticalView->screenToTerrain( &mousePos, &worldPos );

	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_CHEAT );
	msg->appendIntegerArgument( CHEAT_SPAWN_UNITS );
	msg->appendIntegerArgument( count );
	msg->appendLocationArgument( worldPos );
	msg->appendIntegerArgument( (Int)tmpl->getTemplateID() );

	result.format( "spawned %dx %s at (%.0f, %.0f)", count, tmpl->getName().str(), worldPos.x, worldPos.y );
	return result;
}

//-------------------------------------------------------------------------------------------------
/** In a skirmish or mission, the match's game speed in percent of retail's pace (100, 125, 150, 200):
	* the game time a tick advances, which the match keeps from its first frame, so it is only read here;
	* the lobby and Options > Interface set the next one.  In a replay, the playback's pace in percent of
	* the match's, 10 to 400 logic frames a second, which is wall pacing only; "reset" puts the recorded
	* pace back.  A network game is refused. */
//-------------------------------------------------------------------------------------------------
static const Int SPEED_MIN_FPS = 10;
static const Int SPEED_MAX_FPS = 400;

static AsciiString runSpeed( AsciiString arguments )
{
	AsciiString result;
	if( !TheGameLogic->isInGame() || TheGameLogic->isInMultiplayerGame() )
	{
		result = "speed: single-player matches only";
		return result;
	}

	if( !TheGameLogic->isInReplayGame() )
	{
		if( arguments.isEmpty() )
			result.format( "speed %d%%", (Int)GAME_SPEED_PERCENT );
		else
			result.format( "speed: a match keeps the speed it started at, %d%%; the lobby or Options set the next", (Int)GAME_SPEED_PERCENT );
		return result;
	}

	const Int recorded = GameEngine_matchFramesPerSecond();
	if( !arguments.isEmpty() )
	{
		const Int percent = arguments.compareNoCase( "reset" ) == 0 ? 100 : atoi( arguments.str() );
		Int fps = percent * recorded / 100;
		if( fps < SPEED_MIN_FPS ) fps = SPEED_MIN_FPS;
		if( fps > SPEED_MAX_FPS ) fps = SPEED_MAX_FPS;
		TheGameEngine->setFramesPerSecondLimit( fps );
	}

	result.format( "replay pace %d%% at game speed %d%%", TheGameEngine->getFramesPerSecondLimit() * 100 / recorded, (Int)GAME_SPEED_PERCENT );
	return result;
}

//-------------------------------------------------------------------------------------------------
/** agent on [port] | off | nothing for how it stands: the player's leave for an AI on this machine to play
	* the signed-in account's own seat over -control's socket (ControlServer.h). */
//-------------------------------------------------------------------------------------------------
static AsciiString runAgent( AsciiString arguments )
{
	AsciiString action;
	arguments.nextToken( &action );
	arguments.trim();
	AsciiString result;
	if( action.compareNoCase( "on" ) == 0 )
	{
		AsciiString refusal;
		if( !ControlServer_openAgent( arguments.isEmpty() ? CONTROL_DEFAULT_PORT : atoi( arguments.str() ), &refusal ) )
		{
			result.format( "agent: %s", refusal.str() );
			return result;
		}
	}
	else if( action.compareNoCase( "off" ) == 0 )
		ControlServer_closeAgent();
	else if( !action.isEmpty() )
		return AsciiString( "agent on [port] | off" );

	if( ControlServer_agentPort() > 0 )
		result.format( "agent: on, port %d", ControlServer_agentPort() );
	else
		result = "agent: off";
	return result;
}

//-------------------------------------------------------------------------------------------------
/** "Key = value (range)" for a row of TheOptionCatalog, the value this run is using. */
//-------------------------------------------------------------------------------------------------
static AsciiString describeOption( const OptionDef &def )
{
	AsciiString result;
	if( def.kind == OPTION_BOOL )
		result.format( "%s = %s (yes/no)", def.iniKey, formatOptionValue( def, def.get() ).str() );
	else
		result.format( "%s = %s (%d..%d)", def.iniKey, formatOptionValue( def, def.get() ).str(), def.lo, def.hi );
	return result;
}

static AsciiString unknownOption( const char *command, AsciiString key )
{
	AsciiString result;
	result.format( "%s: no setting called '%s'; 'get' lists them", command, key.str() );
	return result;
}

//-------------------------------------------------------------------------------------------------
/** Any setting in the options catalog by its Options.ini key, written to Options.ini the way the
	* options menu's Accept writes it.  A row that shows the moment its GlobalData field changes is
	* changed now too; the rest wait for the next launch, because the device reset or shell rebuild
	* the menu runs after them is not the console's to start. */
//-------------------------------------------------------------------------------------------------
static AsciiString runSetOption( AsciiString arguments )
{
	AsciiString key;
	arguments.nextToken( &key );
	arguments.trim();

	const OptionDef *def = findOptionDef( key.str() );
	if( def == NULL )
		return unknownOption( "set", key );

	AsciiString result;
	Int value;
	if( !parseOptionText( *def, arguments.str(), &value ) )
	{
		if( def->kind == OPTION_BOOL )
			result.format( "set: %s takes yes or no, not '%s'", def->iniKey, arguments.str() );
		else
			result.format( "set: %s takes a whole number from %d to %d, not '%s'", def->iniKey, def->lo, def->hi, arguments.str() );
		return result;
	}

	OptionPreferences pref;
	pref[ AsciiString( def->iniKey ) ] = formatOptionValue( *def, value );
	pref.write();

	if( def->apply != APPLY_LIVE )
	{
		result.format( "%s = %s saved, from the next launch", def->iniKey, formatOptionValue( *def, value ).str() );
		return result;
	}

	def->set( value );
	return describeOption( *def );
}

//-------------------------------------------------------------------------------------------------
/** The freecam, a photo mode: the tactical view flies free and draws the whole map, the interface
	* goes, and the keys and the mouse belong to the camera until it lands.  Nothing of it reaches the
	* logic, so it is offered in every match, network games and replays included. */
//-------------------------------------------------------------------------------------------------
static const char *const FREECAM_HELP =
	"freecam on: W/S or the arrows forward and back, A/D left and right, R or PgUp up, F or PgDn down, mouse turns, wheel zooms the lens, Shift faster; Esc or 'freecam' lands";
static const UnsignedInt FREECAM_STARTUP_FRAME = 2;	///< -freecam waits for the map's own opening view to land

static AsciiString theStartupFreeCamera;		///< -freecam's console line, run once the match is up
static Bool thePhotoMode = FALSE;						///< the flight was taken off F9, so it draws its key bar

void GameConsole_setStartupFreeCamera( const char *pose )
{
	theStartupFreeCamera.format( "freecam %s", pose );
}

static AsciiString describeFreeCameraPose( void )
{
	Coord3D eye;
	Real heading, tilt;
	TheTacticalView->getFreeCameraPose( &eye, &heading, &tilt );
	AsciiString result;
	result.format( "%.0f %.0f %.0f %.1f %.1f %.1f", eye.x, eye.y, eye.z, heading * 180.0f / PI, tilt * 180.0f / PI,
		TheTacticalView->getFreeCameraFov() * 180.0f / PI );
	return result;
}

/** The observer's director camera, for an interface that has no spectator page to pick it from:
	* 'director' hands the camera to it, again gives it back. */
static AsciiString runDirector( void )
{
	AsciiString result;
	const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	if( !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || local == NULL || local->isPlayerActive() )
	{
		result = "director: for an observer or a replay only";
		return result;
	}

	const Bool on = TheObserverCamera.getMode() != OBSERVER_CAMERA_DIRECTOR;
	TheObserverCamera.setMode( on ? OBSERVER_CAMERA_DIRECTOR : OBSERVER_CAMERA_FREE );
	result = on ? "director camera on; scrolling takes the camera back, 'director' again hands it over" : "director camera off";
	return result;
}

/** 'hidehud' toggles the interface; 'hidehud showmap=true' (or 'showmap true', or 'showmap') hides it
	* with the radar left in the bottom left corner, and 'showmap=false' is the plain hide. */
static AsciiString runHideHud( AsciiString arguments )
{
	AsciiString result;
	if( !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() )
	{
		result = "hidehud: in a match or a replay only";
		return result;
	}

	Bool showMap = FALSE;
	if( !arguments.isEmpty() )
	{
		char text[ 64 ];
		strncpy( text, arguments.str(), sizeof( text ) - 1 );
		text[ sizeof( text ) - 1 ] = '\0';
		for( char *c = text; *c; ++c )
			if( *c == '=' )
				*c = ' ';

		char name[ 16 ], value[ 16 ] = "true";
		const Int given = sscanf( text, "%15s %15s", name, value );
		const AsciiString word( value );
		const Bool isTrue = word.compareNoCase( "true" ) == 0 || word.compareNoCase( "1" ) == 0;
		const Bool isFalse = word.compareNoCase( "false" ) == 0 || word.compareNoCase( "0" ) == 0;
		if( given < 1 || AsciiString( name ).compareNoCase( "showmap" ) != 0 || !( isTrue || isFalse ) )
		{
			result = "hidehud: takes nothing, or showmap=true to keep the radar in the bottom left corner";
			return result;
		}
		showMap = isTrue;
	}

	// with an argument it hides (again) with that setting, bare it toggles
	const Bool hide = arguments.isEmpty() ? !CinemaDirector_isHudHidden() : TRUE;
	CinemaDirector_setHudHidden( hide, showMap );
	result = hide ? "hud hidden; 'hidehud' again brings it back" : "hud shown";
	return result;
}

/** 'pause' opens the Esc menu, which stops the game, and 'resume' closes it again.  Not in a LAN or
	* internet game, where the Esc menu stops nothing. */
static AsciiString runPause( Bool pause )
{
	AsciiString result;
	const char *name = pause ? "pause" : "resume";
	if( !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || TheGameLogic->isInMultiplayerGame() )
	{
		result.format( "%s: in a single player match or a replay only", name );
		return result;
	}

	if( TheInGameUI->isQuitMenuVisible() == pause )
	{
		result.format( "%s: already %s", name, pause ? "paused" : "running" );
		return result;
	}

	ToggleQuitMenu();
	result = pause ? "paused; 'resume' closes the menu" : "resumed";
	return result;
}

static AsciiString runFreeCamera( AsciiString arguments )
{
	AsciiString result;
	if( TheTacticalView == NULL || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() )
	{
		result = "freecam: in a match or a replay only";
		return result;
	}

	Real pose[ 6 ];
	const Int given = arguments.isEmpty() ? 0
		: sscanf( arguments.str(), "%f %f %f %f %f %f", &pose[ 0 ], &pose[ 1 ], &pose[ 2 ], &pose[ 3 ], &pose[ 4 ], &pose[ 5 ] );
	if( !arguments.isEmpty() && given != 5 && given != 6 )
	{
		result = "freecam: takes nothing, or x y z heading tilt [fov] with the angles in degrees";
		return result;
	}

	// F9 marks its own flight after this; every other start and every landing draws no bar
	thePhotoMode = FALSE;
	if( given >= 5 )
	{
		TheTacticalView->setFreeCamera( TRUE );
		Coord3D eye;
		eye.set( pose[ 0 ], pose[ 1 ], pose[ 2 ] );
		TheTacticalView->setFreeCameraPose( &eye, pose[ 3 ] * PI / 180.0f, pose[ 4 ] * PI / 180.0f );
		if( given == 6 )
			TheTacticalView->setFreeCameraFov( pose[ 5 ] * PI / 180.0f );
	}
	else if( TheTacticalView->isFreeCamera() )
	{
		// where it landed, in the form 'freecam x y z heading tilt' takes back
		result.format( "freecam off, was at %s", describeFreeCameraPose().str() );
		TheTacticalView->setFreeCamera( FALSE );
		return result;
	}
	else
	{
		TheTacticalView->setFreeCamera( TRUE );
	}

	if( TheGameConsole )
		TheGameConsole->closeCheatPanel();	// it would be in every picture
	result = FREECAM_HELP;
	return result;
}

static const GameConsole_Key PHOTO_MODE_KEYS[] =
{
	{ "GUI:PhotoModeArrows", "GUI:PhotoModeFly" },
	{ "GUI:PhotoModeMouse", "GUI:PhotoModeLook" },
	{ "GUI:PhotoModeWheel", "GUI:PhotoModeLens" },
	{ "PgUp PgDn", "GUI:PhotoModeHeight" },
	{ "Shift", "GUI:PhotoModeFaster" },
	{ "F12", "GUI:PhotoModePhoto" },
	{ "F9", "GUI:PhotoModeBack" },
};

/// the bar in pixels at 1080, UIStyle::px each
enum
{
	PHOTO_BAR_FONT = 18, PHOTO_BAR_FOOT = 28, PHOTO_BAR_PAD = 10, PHOTO_BAR_KEY_GAP = 20,
	PHOTO_CAP_PAD_X = 7, PHOTO_CAP_PAD_Y = 3, PHOTO_CAP_GAP = 7
};

static UnicodeString photoModeText( const char *name )
{
	if( strncmp( name, "GUI:", 4 ) == 0 )
		return TheGameText->fetch( name );
	UnicodeString text;
	text.translate( AsciiString( name ) );
	return text;
}

Bool GameConsole_isPhotoMode( void )
{
	return thePhotoMode && TheTacticalView != NULL && TheTacticalView->isFreeCamera();
}

void GameConsole_drawPhotoModeBar( void )
{
	GameConsole_drawKeyBar( "GUI:PhotoMode", PHOTO_MODE_KEYS, (Int)ARRAY_SIZE( PHOTO_MODE_KEYS ) );
}

/** Centred over the bottom edge on the see-through panel: the mode's name in the layouts' green, then
	* each key in a framed cap with what it does beside it.  ponytail: the strings are made and freed
	* every picture, which only the photo mode and the map editor pay; keep them if the bar ever draws
	* in play. */
void GameConsole_drawKeyBar( const char *titleName, const GameConsole_Key *barKeys, Int count )
{
	GameFont *font = UIStyle::menuFont( PHOTO_BAR_FONT, TRUE );
	DisplayString *title = TheDisplayStringManager->newDisplayString();
	std::vector<DisplayString *> keys( count ), actions( count );
	title->setFont( font );
	title->setText( TheGameText->fetch( titleName ) );
	for( Int each = 0; each < count; ++each )
	{
		keys[ each ] = TheDisplayStringManager->newDisplayString();
		keys[ each ]->setFont( font );
		keys[ each ]->setText( photoModeText( barKeys[ each ].key ) );
		actions[ each ] = TheDisplayStringManager->newDisplayString();
		actions[ each ]->setFont( font );
		actions[ each ]->setText( photoModeText( barKeys[ each ].action ) );
	}

	const Int pad = UIStyle::px( PHOTO_BAR_PAD );
	const Int keyGap = UIStyle::px( PHOTO_BAR_KEY_GAP );
	const Int capPadX = UIStyle::px( PHOTO_CAP_PAD_X );
	const Int capPadY = UIStyle::px( PHOTO_CAP_PAD_Y );
	const Int capGap = UIStyle::px( PHOTO_CAP_GAP );
	Int titleWidth, textHeight;
	title->getSize( &titleWidth, &textHeight );
	Int barWidth = 2 * pad + titleWidth;
	for( Int each = 0; each < count; ++each )
		barWidth += keyGap + keys[ each ]->getWidth() + 2 * capPadX + capGap + actions[ each ]->getWidth();
	const Int barHeight = textHeight + 2 * ( pad + capPadY );
	const Int barX = ( (Int)TheDisplay->getWidth() - barWidth ) / 2;
	const Int barY = (Int)TheDisplay->getHeight() - UIStyle::px( PHOTO_BAR_FOOT ) - barHeight;
	TheDisplay->drawFillRect( barX, barY, barWidth, barHeight, UIStyle::PANEL );
	TheDisplay->drawOpenRect( barX, barY, barWidth, barHeight, 1.0f, UIStyle::FRAME );

	const Int textY = barY + pad + capPadY;
	Int at = barX + pad;
	title->draw( at, textY, UIStyle::ACTIVE, UIStyle::SHADOW );
	at += titleWidth;
	for( Int each = 0; each < count; ++each )
	{
		at += keyGap;
		const Int capWidth = keys[ each ]->getWidth() + 2 * capPadX;
		TheDisplay->drawFillRect( at, textY - capPadY, capWidth, textHeight + 2 * capPadY, UIStyle::CARD );
		TheDisplay->drawOpenRect( at, textY - capPadY, capWidth, textHeight + 2 * capPadY, 1.0f, UIStyle::EDGE );
		keys[ each ]->draw( at + capPadX, textY, UIStyle::INK, UIStyle::SHADOW );
		at += capWidth + capGap;
		actions[ each ]->draw( at, textY, UIStyle::MUTED, UIStyle::SHADOW );
		at += actions[ each ]->getWidth();
	}

	TheDisplayStringManager->freeDisplayString( title );
	for( Int each = 0; each < count; ++each )
	{
		TheDisplayStringManager->freeDisplayString( keys[ each ] );
		TheDisplayStringManager->freeDisplayString( actions[ each ] );
	}
}

//-------------------------------------------------------------------------------------------------
GameConsole::GameConsole()
	: m_isOpen( FALSE ),
		m_historyCursor( 0 ),
		m_font( NULL ),
		m_lineStrings( NULL ),
		m_lineStringCount( 0 ),
		m_cheatPanelOpen( FALSE ),
		m_cheatLayout( NULL )
{
	m_font = TheFontLibrary->getFont( AsciiString( CONSOLE_FONT_NAME ),
																		CONSOLE_FONT_POINT_SIZE,
																		CONSOLE_FONT_BOLD );

	m_lineStrings = new DisplayString *[ CONSOLE_MAX_ROWS ];
	for( Int row = 0; row < CONSOLE_MAX_ROWS; ++row )
	{
		m_lineStrings[ row ] = TheDisplayStringManager->newDisplayString();
		m_lineStrings[ row ]->setFont( m_font );
	}
	m_lineStringCount = CONSOLE_MAX_ROWS;

	printLine( AsciiString( "Zero Hour Reforged console.  'help' lists what there is." ) );
}

//-------------------------------------------------------------------------------------------------
GameConsole::~GameConsole()
{
	for( Int row = 0; row < m_lineStringCount; ++row )
		TheDisplayStringManager->freeDisplayString( m_lineStrings[ row ] );

	delete [] m_lineStrings;
	m_lineStrings = NULL;
	m_lineStringCount = 0;
}

//-------------------------------------------------------------------------------------------------
void GameConsole::toggle( void )
{
	m_isOpen = !m_isOpen;
	if( !m_isOpen )
		m_inputLine.clear();
	DEBUG_LOG(( "Console: %s\n", m_isOpen ? "open" : "shut" ));
}

//-------------------------------------------------------------------------------------------------
void GameConsole::close( void )
{
	m_isOpen = FALSE;
	m_inputLine.clear();
}

//-------------------------------------------------------------------------------------------------
void GameConsole::printLine( UnicodeString line )
{
	m_scrollback.push_back( line );
	while( (Int)m_scrollback.size() > CONSOLE_SCROLLBACK_LIMIT )
		m_scrollback.pop_front();
}

//-------------------------------------------------------------------------------------------------
void GameConsole::printLine( AsciiString line )
{
	UnicodeString wide;
	wide.translate( line );
	printLine( wide );
}

//-------------------------------------------------------------------------------------------------
void GameConsole::handleKey( UnsignedByte key, UnsignedShort keyState )
{
	if( !BitTest( keyState, KEY_STATE_DOWN ) )
		return;

	switch( key )
	{
		case KEY_ESC:
			close();
			return;

		case KEY_ENTER:
		case KEY_KPENTER:
			submitInputLine();
			return;

		case KEY_BACKSPACE:
			m_inputLine.removeLastChar();
			return;

		case KEY_UP:
			recallHistory( -1 );
			return;

		case KEY_DOWN:
			recallHistory( 1 );
			return;
	}

	// a modified key is a shortcut, not something to type
	if( BitTest( keyState, KEY_STATE_CONTROL | KEY_STATE_ALT ) )
		return;

	const Int shiftedTable = BitTest( keyState, KEY_STATE_SHIFT ) ? 1 : 0;
	const WideChar printable = TheKeyboard->getPrintableKey( key, shiftedTable );
	if( printable >= CONSOLE_FIRST_PRINTABLE_CHAR )
		m_inputLine.concat( printable );
}

//-------------------------------------------------------------------------------------------------
/** GameClient::update, which reads the keyboard, does not run while a map loads, and the load screen's
	* frames skipped the console's draw too, so it could not be opened during a load at all.  Nothing
	* else wants a key there, which is why this one reader can take them all. */
//-------------------------------------------------------------------------------------------------
void GameConsole::readLoadScreenKeys( void )
{
	if( TheKeyboard == NULL )
		return;

	TheKeyboard->UPDATE();
	for( KeyboardIO *io = TheKeyboard->getFirstKey(); io->key != KEY_NONE; ++io )
	{
		if( io->key != KEY_TICK )
		{
			if( m_isOpen )
				handleKey( io->key, io->state );
		}
		else if( BitTest( io->state, KEY_STATE_DOWN ) && !BitTest( io->state, KEY_STATE_AUTOREPEAT ) )
			toggle();
		io->status = KeyboardIO::STATUS_USED;
	}
}

//-------------------------------------------------------------------------------------------------
void GameConsole::recallHistory( Int direction )
{
	if( m_history.empty() )
		return;

	m_historyCursor += direction;
	if( m_historyCursor < 0 )
		m_historyCursor = 0;
	if( m_historyCursor > (Int)m_history.size() )
		m_historyCursor = (Int)m_history.size();

	if( m_historyCursor == (Int)m_history.size() )
		m_inputLine.clear();
	else
		m_inputLine.translate( m_history[ m_historyCursor ] );
}

//-------------------------------------------------------------------------------------------------
void GameConsole::submitInputLine( void )
{
	AsciiString commandLine;
	commandLine.translate( m_inputLine );
	commandLine.trim();
	m_inputLine.clear();

	if( commandLine.isEmpty() )
		return;

	UnicodeString typed;
	typed.translate( commandLine );
	UnicodeString echoed( CONSOLE_PROMPT );
	echoed.concat( typed );
	printLine( echoed );

	m_history.push_back( commandLine );
	while( (Int)m_history.size() > CONSOLE_HISTORY_LIMIT )
		m_history.erase( m_history.begin() );
	m_historyCursor = (Int)m_history.size();

	runCommand( commandLine );
}

//-------------------------------------------------------------------------------------------------
void GameConsole::runCommand( AsciiString commandLine )
{
	AsciiString arguments = commandLine;
	AsciiString command;
	arguments.nextToken( &command );
	command.toLower();
	arguments.trim();

	const Bool inMatch = isInMatch();
	if( !inMatch && isMatchOnlyCommand( command ) )
	{
		AsciiString refusal;
		refusal.format( "%s: works only in a match", command.str() );
		printLine( refusal );
		return;
	}

	if( command == "help" )
	{
		for( Int i = 0; i < (Int)ARRAY_SIZE( CONSOLE_HELP ); ++i )
			if( inMatch || !CONSOLE_HELP[ i ].matchOnly )
				printLine( AsciiString( CONSOLE_HELP[ i ].text ) );
		if( areCheatsAvailable() )
		{
			printLine( AsciiString( "cheats        single-player cheats" ) );
			printLine( AsciiString( "trainer       the cheats on a panel, one click each" ) );
		}
		return;
	}

	const Bool cheatsAvailable = areCheatsAvailable();
	if( cheatsAvailable && command == "cheats" )
	{
		for( Int i = 0; i < CONSOLE_CHEAT_COUNT; ++i )
			printLine( AsciiString( CONSOLE_CHEATS[ i ].help ) );
		printLine( AsciiString( "spawn <n> [unit] spawn n units at cursor (selected unit or Crusader by default)" ) );
		printLine( AsciiString( "trainer         all of these on a panel; trainer again, X or Esc closes it" ) );
		return;
	}

	if( command == "flowdebug" )
	{
		extern Bool g_showFlowFieldDebug;
		g_showFlowFieldDebug = !g_showFlowFieldDebug;
		printLine( g_showFlowFieldDebug ? "Flow field arrows: ON" : "Flow field arrows: OFF" );
		return;
	}

	if( cheatsAvailable && command == "spawn" )
	{
		printLine( runSpawn( arguments ) );
		return;
	}

	// the console drops out of the way so the panel is under the pointer at once
	if( cheatsAvailable && command == "trainer" )
	{
		m_cheatPanelOpen = !m_cheatPanelOpen;
		if( m_cheatPanelOpen )
			close();
		return;
	}

	for( Int i = 0; cheatsAvailable && i < CONSOLE_CHEAT_COUNT; ++i )
	{
		if( command == CONSOLE_CHEATS[ i ].name )
		{
			printLine( runCheat( CONSOLE_CHEATS[ i ], arguments ) );
			return;
		}
	}

	if( command == "clear" )
	{
		m_scrollback.clear();
		return;
	}

	if( command == "echo" )
	{
		printLine( arguments );
		return;
	}

	// what the options menu's corner says, with the build date that tells two builds of it apart
	if( command == "version" )
	{
		AsciiString line;
		line.format( "Reforged %s, built %s", TheVersion->getReleaseVersion().str(), TheVersion->getAsciiBuildTime().str() );
		printLine( line );
		return;
	}

	if( command == "agent" )
	{
		printLine( runAgent( arguments ) );
		return;
	}

	if( command == "speed" )
	{
		printLine( runSpeed( arguments ) );
		return;
	}

	if( command == "freecam" )
	{
		printLine( runFreeCamera( arguments ) );
		// out of the way of the picture, and of the keys the camera now takes
		if( TheTacticalView && TheTacticalView->isFreeCamera() )
			close();
		return;
	}

	if( command == "pause" || command == "resume" )
	{
		printLine( runPause( command == "pause" ) );
		// out of the way of the menu it opens
		if( TheInGameUI->isQuitMenuVisible() )
			close();
		return;
	}

	if( command == "director" )
	{
		printLine( runDirector() );
		return;
	}

	if( command == "hidehud" )
	{
		printLine( runHideHud( arguments ) );
		return;
	}

	if( command == "get" )
	{
		if( arguments.isEmpty() )
		{
			for( Int i = 0; i < TheOptionCatalogCount; ++i )
				printLine( describeOption( TheOptionCatalog[ i ] ) );
			return;
		}
		const OptionDef *def = findOptionDef( arguments.str() );
		printLine( def == NULL ? unknownOption( "get", arguments ) : describeOption( *def ) );
		return;
	}

	if( command == "set" )
	{
		printLine( runSetOption( arguments ) );
		return;
	}

	UnicodeString unknown( u"unknown command: " );
	UnicodeString name;
	name.translate( command );
	unknown.concat( name );
	printLine( unknown );
}

//-------------------------------------------------------------------------------------------------
void GameConsole::render( void )
{
	if( !theStartupFreeCamera.isEmpty() && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()
			&& TheGameLogic->getFrame() >= FREECAM_STARTUP_FRAME )
	{
		const AsciiString line = theStartupFreeCamera;
		theStartupFreeCamera.clear();
		runCommand( line );
		DEBUG_LOG(( "-freecam: %s\n", line.str() ));
	}

	renderCheatPanel();		// under the console, which covers it when it drops

	if( !m_isOpen )
		return;

	const Int screenWidth = TheDisplay->getWidth();
	const Int panelHeight = REAL_TO_INT( TheDisplay->getHeight() * CONSOLE_HEIGHT_FRACTION );
	const Int lineHeight = m_font->height + CONSOLE_LINE_GAP;

	// EA's diplomacy and chat frame: its see-through black over a blue edge
	TheDisplay->drawFillRect( 0, 0, screenWidth, panelHeight, CONSOLE_PANEL_COLOR );
	TheDisplay->drawFillRect( 0, panelHeight - CONSOLE_EDGE_THICKNESS,
														screenWidth, CONSOLE_EDGE_THICKNESS, CONSOLE_EDGE_COLOR );

	Int y = panelHeight - CONSOLE_EDGE_THICKNESS - CONSOLE_PADDING - lineHeight;

	UnicodeString prompt( CONSOLE_PROMPT );
	prompt.concat( m_inputLine );
	prompt.concat( CONSOLE_CURSOR );
	m_lineStrings[ 0 ]->setText( prompt );
	m_lineStrings[ 0 ]->draw( CONSOLE_PADDING, y, CONSOLE_INPUT_COLOR, CONSOLE_SHADOW_COLOR );

	Int rowsThatFit = (y - CONSOLE_PADDING) / lineHeight;
	if( rowsThatFit > m_lineStringCount - 1 )
		rowsThatFit = m_lineStringCount - 1;

	Int row = 0;
	ScrollbackLines::reverse_iterator it = m_scrollback.rbegin();
	while( row < rowsThatFit && it != m_scrollback.rend() )
	{
		y -= lineHeight;
		m_lineStrings[ row + 1 ]->setText( *it );
		m_lineStrings[ row + 1 ]->draw( CONSOLE_PADDING, y, CONSOLE_TEXT_COLOR, CONSOLE_SHADOW_COLOR );
		++row;
		++it;
	}
}

//-------------------------------------------------------------------------------------------------
/** The trainer's window while it is open.  It shuts itself wherever the cheats are refused, so a
	* panel left open does not follow the player into a replay. */
//-------------------------------------------------------------------------------------------------
void GameConsole::renderCheatPanel( void )
{
	if( m_cheatPanelOpen && !areCheatsAvailable() )
		m_cheatPanelOpen = FALSE;
	updateCheatWindow();
}

//-------------------------------------------------------------------------------------------------
void GameConsole::runCheatPanelAction( const std::string &action )
{
	AsciiString arguments( action.c_str() );
	AsciiString name;
	arguments.nextToken( &name );
	arguments.trim();
	for( Int i = 0; !name.isEmpty() && areCheatsAvailable() && i < CONSOLE_CHEAT_COUNT; ++i )
	{
		if( name == CONSOLE_CHEATS[ i ].name )
		{
			const AsciiString result = runCheat( CONSOLE_CHEATS[ i ], arguments );
			printLine( result );
			DEBUG_LOG(( "Cheat panel: %s\n", result.str() ));
		}
	}
}

//-------------------------------------------------------------------------------------------------
// The trainer: Trainer.wnd's draggable window in the top left corner, framed in the side's tooltip
// card (<TooltipImage>TipHead and Tip, nine pieces, so it takes any size; Classic wears the
// console's Helpbox card), and on it, the talents' way (ControlBar.cpp), push buttons whose own draw
// lays the side's Tab screen pieces down (TabSend, TabSquare; grey plates under a scheme without
// them).  Every cheat on one page under Player, Units and Map headers, a toggle's row green while it
// is on.  Every rect is in texels of the art, one a pixel at 1080.
//-------------------------------------------------------------------------------------------------
namespace
{
	enum { TRAINER_DESIGN_W = 660 };
	enum { TRAINER_SECTION_PLAYER, TRAINER_SECTION_UNITS, TRAINER_SECTION_MAP, TRAINER_SECTION_COUNT };
	enum { TRAINER_ROW_BUTTONS = 4 };

	struct TrainerRow
	{
		Int section;
		const char *label;
		const char *cheat;									///< the console command its buttons run
		Int amounts[ TRAINER_ROW_BUTTONS ];	///< a button each, zero past the last; a toggle's one button is a zero
	};

	const TrainerRow TRAINER_ROWS[] =
	{
		{ TRAINER_SECTION_PLAYER,	"GUI:CheatMoney",						"money",					{ 1000, 10000, 100000, 1000000 } },
		{ TRAINER_SECTION_PLAYER,	"GUI:CheatPoints",					"points",					{ 1, 5, 10 } },
		{ TRAINER_SECTION_PLAYER,	"GUI:CheatUnlimitedPoints",	"freepoints",			{ 0 } },
		{ TRAINER_SECTION_PLAYER,	"GUI:CheatRankUp",					"rankup",					{ 1, CHEAT_RANK_MAX } },
		{ TRAINER_SECTION_PLAYER,	"GUI:CheatPower",						"power",					{ 0 } },
		{ TRAINER_SECTION_PLAYER,	"GUI:CheatInstantBuild",		"instantbuild",		{ 0 } },
		{ TRAINER_SECTION_PLAYER,	"GUI:CheatNoCooldown",			"nocooldown",			{ 0 } },
		{ TRAINER_SECTION_UNITS,	"GUI:CheatGod",							"god",						{ 0 } },
		{ TRAINER_SECTION_UNITS,	"GUI:CheatOneHitKill",			"onehitkill",			{ 0 } },
		{ TRAINER_SECTION_UNITS,	"GUI:CheatHeroic",					"heroic",					{ 1 } },
		{ TRAINER_SECTION_MAP,		"GUI:CheatReveal",					"reveal",					{ 1 } },
		{ TRAINER_SECTION_MAP,		"GUI:CheatBuildAnywhere",		"buildanywhere",	{ 0 } },
	};
	enum { TRAINER_ROW_COUNT = sizeof( TRAINER_ROWS ) / sizeof( TRAINER_ROWS[ 0 ] ) };
	const char *const TRAINER_SECTION_LABELS[ TRAINER_SECTION_COUNT ] = { "GUI:CheatSectionPlayer", "GUI:CheatSectionUnits", "GUI:CheatSectionMap" };

	/// the buttons: the close, then every row's in table order
	enum { TRAINER_BUTTON_CLOSE, TRAINER_FIRST_CHEAT_BUTTON,
				 TRAINER_MAX_BUTTONS = TRAINER_FIRST_CHEAT_BUTTON + TRAINER_ROW_COUNT * TRAINER_ROW_BUTTONS };

	// the card's head band (TipHead, 38 tall) holds the title and the close; under it a section header
	// opens each section and the rows follow, a row's buttons right-aligned beside its name
	const Int TRAINER_HEAD_H = 38, TRAINER_TOP = 46, TRAINER_BOTTOM_PAD = 22;
	const Int theTrainerTitle[ 4 ] = { 18, 4, 400, 34 };
	const Int theTrainerClose[ 4 ] = { 576, 6, 604, 32 };
	const Int TRAINER_SECTION_PITCH = 26, TRAINER_SECTION_H = 22;
	const Int TRAINER_ROW_PITCH = 34, TRAINER_ROW_H = 30;
	const Int theTrainerRowX[ 2 ] = { 14, 644 };
	const Int TRAINER_LAMP_W = 4;
	const Int theTrainerLabelX[ 2 ] = { 26, 244 };
	const Int TRAINER_BUTTON_W = 92, TRAINER_BUTTON_GAP = 6, TRAINER_BUTTONS_RIGHT = 638, TRAINER_BUTTON_INSET = 2;

	const Color TRAINER_WHITE = GameMakeColor( 240, 240, 240, 255 );
	const Color TRAINER_DIM = GameMakeColor( 200, 198, 192, 255 );		// the talents' rejected text
	const Color TRAINER_GOLD = GameMakeColor( 242, 194, 48, 255 );		// the talents' waiting gold
	const Color TRAINER_GREEN = GameMakeColor( 72, 224, 64, 255 );
	const Color TRAINER_TRAY = GameMakeColor( 255, 255, 255, 14 );
	const Color TRAINER_TRAY_ON = GameMakeColor( 72, 224, 64, 30 );
	const Color TRAINER_RULE = GameMakeColor( 255, 255, 255, 48 );

	GameWindow *theTrainerButtons[ TRAINER_MAX_BUTTONS ];
	FittedLabel theTrainerButtonLabels[ TRAINER_MAX_BUTTONS ];
	FittedLabel theTrainerRowLabels[ TRAINER_ROW_COUNT ];
	FittedLabel theTrainerSectionLabels[ TRAINER_SECTION_COUNT ];
	FittedLabel theTrainerTitleLabel;

	const ConsoleCheat *findConsoleCheat( const char *name )
	{
		for( Int i = 0; i < CONSOLE_CHEAT_COUNT; ++i )
			if( strcmp( CONSOLE_CHEATS[ i ].name, name ) == 0 )
				return &CONSOLE_CHEATS[ i ];
		return NULL;
	}

	Bool isToggleRow( Int row )
	{
		const ConsoleCheat *cheat = findConsoleCheat( TRAINER_ROWS[ row ].cheat );
		return cheat && cheat->defaultAmount == 0;
	}

	Bool isRowOn( Int row )
	{
		const ConsoleCheat *cheat = findConsoleCheat( TRAINER_ROWS[ row ].cheat );
		const Player *local = ThePlayerList->getLocalPlayer();
		return cheat && cheat->defaultAmount == 0 && local && local->hasCheat( cheat->kind );
	}

	Int rowButtonCount( Int row )
	{
		Int n = 1;
		while( n < TRAINER_ROW_BUTTONS && TRAINER_ROWS[ row ].amounts[ n ] != 0 )
			++n;
		return n;
	}

	/// cheat button 'index' (from the first one): its row and its place in the row; FALSE past the last
	Bool trainerCheatButton( Int index, Int *row, Int *slot )
	{
		for( Int r = 0; r < TRAINER_ROW_COUNT; ++r )
		{
			const Int n = rowButtonCount( r );
			if( index < n )
			{
				*row = r;
				*slot = index;
				return TRUE;
			}
			index -= n;
		}
		return FALSE;
	}

	/// the first row of its section, which a header goes above
	Bool opensSection( Int row )
	{
		return row == 0 || TRAINER_ROWS[ row ].section != TRAINER_ROWS[ row - 1 ].section;
	}

	/// a row's top, counting every row and header above it
	Int rowTop( Int row )
	{
		Int y = TRAINER_TOP;
		for( Int r = 0; r < row; ++r )
			y += ( opensSection( r ) ? TRAINER_SECTION_PITCH : 0 ) + TRAINER_ROW_PITCH;
		return y + ( opensSection( row ) ? TRAINER_SECTION_PITCH : 0 );
	}

	Int trainerDesignHeight( void )
	{
		return rowTop( TRAINER_ROW_COUNT - 1 ) + TRAINER_ROW_PITCH + TRAINER_BOTTOM_PAD;
	}

	IRegion2D designRect( Int x0, Int y0, Int x1, Int y1 )
	{
		IRegion2D r;
		r.lo.x = x0;
		r.lo.y = y0;
		r.hi.x = x1;
		r.hi.y = y1;
		return r;
	}

	IRegion2D rowRect( Int row )
	{
		const Int top = rowTop( row );
		return designRect( theTrainerRowX[ 0 ], top, theTrainerRowX[ 1 ], top + TRAINER_ROW_H );
	}

	/// button 'button' in design texels; FALSE for none
	Bool trainerButtonRect( Int button, IRegion2D *r )
	{
		if( button == TRAINER_BUTTON_CLOSE )
		{
			*r = designRect( theTrainerClose[ 0 ], theTrainerClose[ 1 ], theTrainerClose[ 2 ], theTrainerClose[ 3 ] );
			return TRUE;
		}
		Int row, slot;
		if( !trainerCheatButton( button - TRAINER_FIRST_CHEAT_BUTTON, &row, &slot ) )
			return FALSE;
		const IRegion2D tray = rowRect( row );
		const Int right = TRAINER_BUTTONS_RIGHT - ( rowButtonCount( row ) - 1 - slot ) * ( TRAINER_BUTTON_W + TRAINER_BUTTON_GAP );
		*r = designRect( right - TRAINER_BUTTON_W, tray.lo.y + TRAINER_BUTTON_INSET, right, tray.hi.y - TRAINER_BUTTON_INSET );
		return TRUE;
	}

	/// what the button sends: a console line for a cheat's, a name for the log otherwise
	std::string trainerButtonAction( Int button )
	{
		if( button == TRAINER_BUTTON_CLOSE )
			return "close";
		Int row, slot;
		if( !trainerCheatButton( button - TRAINER_FIRST_CHEAT_BUTTON, &row, &slot ) )
			return std::string();
		const TrainerRow &r = TRAINER_ROWS[ row ];
		const Int amount = r.amounts[ slot ];
		char text[ 64 ];
		if( amount == 0 )
			return r.cheat;
		if( amount == CHEAT_RANK_MAX )
			sprintf( text, "%s max", r.cheat );
		else
			sprintf( text, "%s %d", r.cheat, amount );
		return text;
	}

	/// "+1,000,000"
	UnicodeString plusAmount( Int amount )
	{
		char digits[ 16 ];
		sprintf( digits, "%d", amount );
		const Int length = (Int)strlen( digits );
		UnicodeString text( u"+" );
		for( Int i = 0; i < length; ++i )
		{
			if( i > 0 && ( length - i ) % 3 == 0 )
				text.concat( u',' );
			text.concat( (WideChar)digits[ i ] );
		}
		return text;
	}

	UnicodeString trainerButtonText( Int button )
	{
		if( button == TRAINER_BUTTON_CLOSE )
			return UnicodeString( u"X" );
		Int row, slot;
		if( !trainerCheatButton( button - TRAINER_FIRST_CHEAT_BUTTON, &row, &slot ) )
			return UnicodeString::TheEmptyString;
		const Int amount = TRAINER_ROWS[ row ].amounts[ slot ];
		if( isToggleRow( row ) )
			return TheGameText->fetch( isRowOn( row ) ? "GUI:CheatOn" : "GUI:CheatOff" );
		if( amount == CHEAT_RANK_MAX )
			return TheGameText->fetch( "GUI:CheatRankMax" );
		if( rowButtonCount( row ) == 1 )
			return TheGameText->fetch( "GUI:CheatApply" );
		return plusAmount( amount );
	}

	/// a ring 'thick' pixels wide inside the rect, as drawCommandTab rings the open command tab
	void drawTrainerRing( const IRegion2D &r, Int thick, Color color )
	{
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y;
		if( w <= 2 * thick || h <= 2 * thick )
			return;
		TheDisplay->drawFillRect( r.lo.x, r.lo.y, w, thick, color );
		TheDisplay->drawFillRect( r.lo.x, r.hi.y - thick, w, thick, color );
		TheDisplay->drawFillRect( r.lo.x, r.lo.y + thick, thick, h - 2 * thick, color );
		TheDisplay->drawFillRect( r.hi.x - thick, r.lo.y + thick, thick, h - 2 * thick, color );
	}

	/// the scheme's Tab screen piece, <piece><state>; NULL under a scheme without that screen
	const Image *tabPiece( const char *piece, const char *state )
	{
		const ControlBarSchemeManager *schemes = TheControlBar ? TheControlBar->getControlBarSchemeManager() : NULL;
		if( schemes == NULL )
			return NULL;
		AsciiString name;
		name.format( "%s%s", piece, state );
		return schemes->getTabImage( name.str() );
	}

	/// Trainer.wnd:Parent's draw: the tooltip card's steel round it (the head row without the figures'
	/// well, where the card has one), or a plain plate; the title in the head band, then each section's
	/// header and its rows, a row a tray with its name, lit green while its toggle is on
	void drawTrainerWindow( GameWindow *window, WinInstanceData *instData )
	{
		ICoord2D origin, size;
		window->winGetScreenPosition( &origin.x, &origin.y );
		window->winGetSize( &size.x, &size.y );
		const Real s = size.x / (Real)TRAINER_DESIGN_W;
		struct
		{
			ICoord2D o;
			Real s;
			IRegion2D operator()( const IRegion2D &d ) const
			{
				return designRect( o.x + REAL_TO_INT_FLOOR( d.lo.x * s ), o.y + REAL_TO_INT_FLOOR( d.lo.y * s ),
													 o.x + REAL_TO_INT_FLOOR( d.hi.x * s ), o.y + REAL_TO_INT_FLOOR( d.hi.y * s ) );
			}
		} map = { origin, s };

		const IRegion2D box = designRect( origin.x, origin.y, origin.x + size.x, origin.y + size.y );
		const ControlBarSchemeManager *schemes = TheControlBar ? TheControlBar->getControlBarSchemeManager() : NULL;
		Bool framed = FALSE;
		if( schemes )
		{
			const ControlBarTooltipImages &tip = schemes->getTooltipImages();
			const Bool head = tip.head[ 0 ] && tip.head[ 1 ] && tip.head[ 2 ];
			const Image *frame[ 9 ] = { head ? tip.head[ 0 ] : tip.card[ 0 ], head ? tip.head[ 1 ] : tip.card[ 1 ],
				head ? tip.head[ 2 ] : tip.card[ 2 ], tip.card[ 3 ], tip.card[ 4 ], tip.card[ 5 ], tip.card[ 6 ], tip.card[ 7 ], tip.card[ 8 ] };
			framed = ControlBarDrawNinePieceBox( frame, box, s );
		}
		if( !framed )
		{
			TheDisplay->drawFillRect( origin.x, origin.y, size.x, size.y, GameMakeColor( 24, 26, 30, 235 ) );
			TheDisplay->drawFillRect( origin.x, origin.y, size.x, REAL_TO_INT( TRAINER_HEAD_H * s ), GameMakeColor( 44, 46, 50, 235 ) );
			TheDisplay->drawOpenRect( origin.x, origin.y, size.x, size.y, 2.0f, GameMakeColor( 110, 114, 120, 255 ) );
		}

		drawFittedLabel( theTrainerTitleLabel, TheGameText->fetch( "GUI:CheatPanelTitle" ), REAL_TO_INT( 17 * s + 0.5f ),
										 map( designRect( theTrainerTitle[ 0 ], theTrainerTitle[ 1 ], theTrainerTitle[ 2 ], theTrainerTitle[ 3 ] ) ),
										 TRAINER_WHITE, FALSE, FITTED_ALIGN_LEFT );

		for( Int row = 0; row < TRAINER_ROW_COUNT; ++row )
		{
			if( opensSection( row ) )
			{
				const Int section = TRAINER_ROWS[ row ].section;
				const Int top = rowTop( row ) - TRAINER_SECTION_PITCH;
				drawFittedLabel( theTrainerSectionLabels[ section ], TheGameText->fetch( TRAINER_SECTION_LABELS[ section ] ),
												 REAL_TO_INT( 13 * s + 0.5f ), map( designRect( theTrainerLabelX[ 0 ] - 4, top, theTrainerLabelX[ 1 ], top + TRAINER_SECTION_H ) ),
												 TRAINER_DIM, FALSE, FITTED_ALIGN_LEFT );
				const IRegion2D rule = map( designRect( theTrainerRowX[ 0 ], top + TRAINER_SECTION_H - 1, theTrainerRowX[ 1 ], top + TRAINER_SECTION_H ) );
				TheDisplay->drawFillRect( rule.lo.x, rule.lo.y, rule.hi.x - rule.lo.x, MAX( 1, rule.hi.y - rule.lo.y ), TRAINER_RULE );
			}
			const Bool on = isRowOn( row );
			const IRegion2D tray = map( rowRect( row ) );
			TheDisplay->drawFillRect( tray.lo.x, tray.lo.y, tray.hi.x - tray.lo.x, tray.hi.y - tray.lo.y, on ? TRAINER_TRAY_ON : TRAINER_TRAY );
			if( on )
				TheDisplay->drawFillRect( tray.lo.x, tray.lo.y, REAL_TO_INT( TRAINER_LAMP_W * s + 0.5f ), tray.hi.y - tray.lo.y, TRAINER_GREEN );
			// the name runs up to the row's first button, so a toggle's long name keeps its size
			const Int labelRight = TRAINER_BUTTONS_RIGHT - rowButtonCount( row ) * ( TRAINER_BUTTON_W + TRAINER_BUTTON_GAP ) - TRAINER_BUTTON_GAP;
			const IRegion2D well = map( designRect( theTrainerLabelX[ 0 ], rowRect( row ).lo.y, labelRight, rowRect( row ).hi.y ) );
			drawFittedLabel( theTrainerRowLabels[ row ], TheGameText->fetch( TRAINER_ROWS[ row ].label ), REAL_TO_INT( 16 * s + 0.5f ),
											 well, on ? TRAINER_GREEN : TRAINER_WHITE, FALSE, FITTED_ALIGN_LEFT );
		}
	}

	/// a button's draw: its piece in the scheme's off, hover (H) or pushed (P) state, a toggle that is on
	/// pushed and ringed green, the text gold under the pointer
	void drawTrainerButton( GameWindow *window, WinInstanceData *instData )
	{
		const Int button = (Int)(intptr_t)GadgetButtonGetData( window ) - 1;
		if( button < 0 || button >= TRAINER_MAX_BUTTONS )
			return;
		ICoord2D pos, size;
		window->winGetScreenPosition( &pos.x, &pos.y );
		window->winGetSize( &size.x, &size.y );
		const IRegion2D r = designRect( pos.x, pos.y, pos.x + size.x, pos.y + size.y );
		const Real s = TheDisplay->getHeight() / 1080.0f;

		const Bool hover = BitTest( instData->getState(), WIN_STATE_HILITED );
		const Bool pressed = BitTest( instData->getState(), WIN_STATE_SELECTED );
		Int row = -1, slot = 0;
		if( button >= TRAINER_FIRST_CHEAT_BUTTON )
			trainerCheatButton( button - TRAINER_FIRST_CHEAT_BUTTON, &row, &slot );
		const Bool on = row >= 0 && isRowOn( row );

		const Image *image = tabPiece( row >= 0 ? "Send" : "Square", pressed || on ? "P" : ( hover ? "H" : "" ) );
		if( image )
			TheDisplay->drawImage( image, r.lo.x, r.lo.y, r.hi.x, r.hi.y );
		else
		{
			TheDisplay->drawFillRect( r.lo.x, r.lo.y, size.x, size.y, pressed || on ? GameMakeColor( 58, 60, 66, 255 ) : GameMakeColor( 44, 46, 50, 255 ) );
			TheDisplay->drawOpenRect( r.lo.x, r.lo.y, size.x, size.y, 1.0f, hover ? TRAINER_GOLD : GameMakeColor( 110, 114, 120, 255 ) );
		}

		const Int ring = MAX( 1, REAL_TO_INT( 2 * s + 0.5f ) );
		if( on )
			drawTrainerRing( r, ring, TRAINER_GREEN );

		const Color text = on ? TRAINER_GREEN : ( hover ? TRAINER_GOLD : TRAINER_DIM );
		IRegion2D well = r;
		well.lo.x += 2 * ring;
		well.hi.x -= 2 * ring;
		drawFittedLabel( theTrainerButtonLabels[ button ], trainerButtonText( button ), REAL_TO_INT( 14 * s + 0.5f ), well, text, FALSE );
	}

	WindowMsgHandledType cheatWindowSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
	{
		if( msg != GBM_SELECTED )
			return MSG_IGNORED;
		TheGameConsole->runCheatWindowButton( (Int)(intptr_t)GadgetButtonGetData( (GameWindow *)mData1 ) - 1 );
		return MSG_HANDLED;
	}
}

//-------------------------------------------------------------------------------------------------
void GameConsole::runCheatWindowButton( Int button )
{
	if( button == TRAINER_BUTTON_CLOSE )
		closeCheatPanel();
	else if( button >= TRAINER_FIRST_CHEAT_BUTTON && button < TRAINER_MAX_BUTTONS )
		runCheatPanelAction( trainerButtonAction( button ) );
}

//-------------------------------------------------------------------------------------------------
void GameConsole::resetCheatWindow( void )
{
	if( m_cheatLayout )
	{
		m_cheatLayout->destroyWindows();
		m_cheatLayout->deleteInstance();
	}
	m_cheatLayout = NULL;
	for( Int button = 0; button < TRAINER_MAX_BUTTONS; ++button )
		theTrainerButtons[ button ] = NULL;		// gone with their parent
}

//-------------------------------------------------------------------------------------------------
/** The trainer: Window/Trainer.wnd's draggable window, left where the layout puts it in the top left
	* corner and sized to its rows at the screen's height over 1080, and a push button for the close
	* and every cheat laid on it.  Everything after that is drawn live from the local player, so
	* nothing is refreshed here.  The windows are thrown away when it shuts, never from inside their
	* own callback. */
//-------------------------------------------------------------------------------------------------
void GameConsole::updateCheatWindow( void )
{
	if( !m_cheatPanelOpen )
	{
		resetCheatWindow();
		return;
	}
	if( m_cheatLayout != NULL )
		return;

	m_cheatLayout = TheWindowManager->winCreateLayout( AsciiString( "Trainer.wnd" ) );
	GameWindow *parent = m_cheatLayout ? m_cheatLayout->getFirstWindow() : NULL;
	if( parent == NULL )
	{
		printLine( AsciiString( "trainer: Window/Trainer.wnd is missing" ) );
		resetCheatWindow();
		m_cheatPanelOpen = FALSE;
		return;
	}

	const Real s = TheDisplay->getHeight() / 1080.0f;
	parent->winSetSize( REAL_TO_INT( TRAINER_DESIGN_W * s ), REAL_TO_INT( trainerDesignHeight() * s ) );
	parent->winSetDrawFunc( drawTrainerWindow );
	parent->winSetSystemFunc( cheatWindowSystem );

	for( Int button = 0; button < TRAINER_MAX_BUTTONS; ++button )
	{
		theTrainerButtons[ button ] = NULL;
		IRegion2D r;
		if( !trainerButtonRect( button, &r ) )
			continue;
		WinInstanceData inst;
		inst.init();
		BitSet( inst.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
		const Int left = REAL_TO_INT_FLOOR( r.lo.x * s ), top = REAL_TO_INT_FLOOR( r.lo.y * s );
		GameWindow *window = TheWindowManager->gogoGadgetPushButton( parent, WIN_STATUS_ENABLED, left, top,
			REAL_TO_INT_FLOOR( r.hi.x * s ) - left, REAL_TO_INT_FLOOR( r.hi.y * s ) - top, &inst, NULL, TRUE );
		if( window == NULL )
			continue;
		GadgetButtonSetData( window, (void *)(intptr_t)( button + 1 ) );
		window->winSetDrawFunc( drawTrainerButton );
		theTrainerButtons[ button ] = window;
	}
	m_cheatLayout->hide( FALSE );

	// where each button landed, so a script driving the game over -control knows where to click; a
	// cheat's is the line it sends
	for( Int button = 0; button < TRAINER_MAX_BUTTONS; ++button )
	{
		if( theTrainerButtons[ button ] == NULL )
			continue;
		Int bx, by, bw, bh;
		theTrainerButtons[ button ]->winGetScreenPosition( &bx, &by );
		theTrainerButtons[ button ]->winGetSize( &bw, &bh );
		DEBUG_LOG(( "Cheat window: \"%s\" at %d %d\n", trainerButtonAction( button ).c_str(), bx + bw / 2, by + bh / 2 ));
	}
}

//-------------------------------------------------------------------------------------------------
/** While the freecam flies every key is the camera's, so nothing reaches a hotkey or an order:
	* W/A/S/D/R/F and the arrows with PgUp and PgDn are held for the flight, Esc and F9 land on their
	* release (the press is eaten too, so the quit menu never sees either half), and F12 still takes a
	* picture. */
//-------------------------------------------------------------------------------------------------
static UnsignedInt theFreeCameraKeys = 0;

static GameMessageDisposition translateFreeCameraKey( UnsignedByte key, UnsignedShort keyState )
{
	const Bool down = BitTest( keyState, KEY_STATE_DOWN );
	UnsignedInt bit = 0;
	switch( key )
	{
		case KEY_W: case KEY_UP: bit = View::FREECAM_FORWARD; break;
		case KEY_S: case KEY_DOWN: bit = View::FREECAM_BACK; break;
		case KEY_A: case KEY_LEFT: bit = View::FREECAM_LEFT; break;
		case KEY_D: case KEY_RIGHT: bit = View::FREECAM_RIGHT; break;
		case KEY_R: case KEY_PGUP: bit = View::FREECAM_UP; break;
		case KEY_F: case KEY_PGDN: bit = View::FREECAM_DOWN; break;

		case KEY_ESC:
		case KEY_F9:
			if( !down )
			{
				TheGameConsole->printLine( runFreeCamera( AsciiString::TheEmptyString ) );
				theFreeCameraKeys = 0;
			}
			return DESTROY_MESSAGE;

		case KEY_F12:
			return KEEP_MESSAGE;
	}

	if( bit != 0 )
	{
		if( down )
			theFreeCameraKeys |= bit;
		else
			theFreeCameraKeys &= ~bit;
		TheTacticalView->setFreeCameraKeys( theFreeCameraKeys );
	}
	return DESTROY_MESSAGE;
}

//-------------------------------------------------------------------------------------------------
GameMessageDisposition GameConsoleTranslator::translateGameMessage( const GameMessage *msg )
{
	if( TheGameConsole == NULL )
		return KEEP_MESSAGE;

	const Bool freeCamera = TheTacticalView && TheTacticalView->isFreeCamera();
	if( !freeCamera )
		theFreeCameraKeys = 0;

	// the map editor's keys and clicks are its own, but the key that opens the console is not
	const Bool isKey = msg->getType() == GameMessage::MSG_RAW_KEY_DOWN || msg->getType() == GameMessage::MSG_RAW_KEY_UP;
	if( MapEditor_isOpen() && !TheGameConsole->isOpen() && !( isKey && msg->getArgument( 0 )->integer == KEY_TICK ) )
		return MapEditor_translate( msg );

	switch( msg->getType() )
	{
		case GameMessage::MSG_RAW_KEY_DOWN:
		case GameMessage::MSG_RAW_KEY_UP:
		{
			const UnsignedByte key = msg->getArgument( 0 )->integer;
			const UnsignedShort keyState = msg->getArgument( 1 )->integer;

			// The key above Tab belongs to the console whether it is open or shut, unless a button on
			// screen is labelled with it: Contra's Special Powers menu is "&`", and its tooltip sends the
			// player to this key.  Shift still reaches the console.  The button is asked for by name and
			// not by what the layout types here, which on a Turkish keyboard is a double quote.
			if( key == KEY_TICK )
			{
				if( BitTest( keyState, KEY_STATE_DOWN ) && !BitTest( keyState, KEY_STATE_AUTOREPEAT ) )
				{
					const Bool plain = !BitTest( keyState, KEY_STATE_CONTROL | KEY_STATE_SHIFT | KEY_STATE_ALT );
					if( TheGameConsole->isOpen() || !plain || !TheHotKeyManager->executeHotKey( HotKeyManager::nameOf( u'`' ) ) )
						TheGameConsole->toggle();
				}
				return DESTROY_MESSAGE;
			}

			if( TheGameConsole->isOpen() )
			{
				// a flight key let go while the console had it would otherwise stay held
				if( freeCamera && theFreeCameraKeys != 0 )
				{
					theFreeCameraKeys = 0;
					TheTacticalView->setFreeCameraKeys( 0 );
				}
				TheGameConsole->handleKey( key, keyState );
				return DESTROY_MESSAGE;
			}

			if( freeCamera )
				return translateFreeCameraKey( key, keyState );

			// F9 takes off into the player's photo mode on its release, the press eaten with it, so the
			// release that lands it again is the only F9 the flight sees
			if( key == KEY_F9 && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && TheGlobalData->m_cinemaScript.isEmpty() )
			{
				if( !BitTest( keyState, KEY_STATE_DOWN ) )
				{
					runFreeCamera( AsciiString::TheEmptyString );
					thePhotoMode = TheTacticalView->isFreeCamera();
				}
				return DESTROY_MESSAGE;
			}

			// Esc shuts the cheat panel rather than opening the quit menu: the press is eaten, and the
			// release shuts it so that release is not left to open the menu either
			if( key == KEY_ESC && TheGameConsole->isCheatPanelOpen() )
			{
				if( !BitTest( keyState, KEY_STATE_DOWN ) )
					TheGameConsole->closeCheatPanel();
				return DESTROY_MESSAGE;
			}
			return KEEP_MESSAGE;
		}

		// the cursor's moves are everybody's
		case GameMessage::MSG_RAW_MOUSE_POSITION:
			return freeCamera ? DESTROY_MESSAGE : KEEP_MESSAGE;

		// in the freecam the wheel is the lens: up narrows it, a notch an eighth tighter, down widens it
		case GameMessage::MSG_RAW_MOUSE_WHEEL:
			if( !freeCamera )
				return KEEP_MESSAGE;
			if( !TheGameConsole->isOpen() )
			{
				const Real notches = msg->getArgument( 1 )->real;
				TheTacticalView->setFreeCameraFov( TheTacticalView->getFreeCameraFov() * powf( 0.88f, notches ) );
			}
			return DESTROY_MESSAGE;
	}

	// the freecam's mouse only turns the view (W3DView reads the pointer itself): no click selects,
	// orders or scrolls anything while it flies
	if( freeCamera && msg->getType() > GameMessage::MSG_RAW_MOUSE_BEGIN && msg->getType() < GameMessage::MSG_RAW_MOUSE_END )
		return DESTROY_MESSAGE;

	return KEEP_MESSAGE;
}
