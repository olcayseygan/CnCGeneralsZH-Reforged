// The keyboard schemes' table (GameClient/HotkeyScheme.h).
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/HotkeyScheme.h"
#include "GameClient/HotKey.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OptionsCatalog.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"

/// What Key Grid changes over Classic: the bar's eighteen places on their own letters, bare, in
/// CommandPlace order (ControlBar_commandPlaceKey), and the commands the English CommandMap.ini had on
/// those letters moved to letters it leaves free, U J M I K L O bare and U J M under Ctrl.  Stop alone
/// gives up its S, the stop place's own (orderAtPlace).  Every other chord stays Classic's; the squad
/// tray's Ctrl+Tab is every scheme's (MetaMap's fork defaults).
static const HotkeySchemeKey GRID_KEYS[] =
{
	{ "COMMAND_SLOT01",								"KEY_Q",	"NONE" },
	{ "COMMAND_SLOT02",								"KEY_W",	"NONE" },
	{ "COMMAND_SLOT03",								"KEY_E",	"NONE" },
	{ "COMMAND_SLOT04",								"KEY_R",	"NONE" },
	{ "COMMAND_SLOT05",								"KEY_T",	"NONE" },
	{ "COMMAND_SLOT06",								"KEY_Y",	"NONE" },
	{ "COMMAND_SLOT07",								"KEY_A",	"NONE" },
	{ "COMMAND_SLOT08",								"KEY_S",	"NONE" },
	{ "COMMAND_SLOT09",								"KEY_D",	"NONE" },
	{ "COMMAND_SLOT10",								"KEY_F",	"NONE" },
	{ "COMMAND_SLOT11",								"KEY_G",	"NONE" },
	{ "COMMAND_SLOT12",								"KEY_H",	"NONE" },
	{ "COMMAND_SLOT13",								"KEY_Z",	"NONE" },
	{ "COMMAND_SLOT14",								"KEY_X",	"NONE" },
	{ "COMMAND_SLOT15",								"KEY_C",	"NONE" },
	{ "COMMAND_SLOT16",								"KEY_V",	"NONE" },
	{ "COMMAND_SLOT17",								"KEY_B",	"NONE" },
	{ "COMMAND_SLOT18",								"KEY_N",	"NONE" },
	// Q select all, E matching units, H the command center, X scatter, W all aircraft and F the
	// replay's fast forward gave their letters to the grid
	{ "SELECT_MATCHING_UNITS",				"KEY_U",	"NONE" },
	{ "SELECT_ALL",										"KEY_J",	"NONE" },
	{ "VIEW_COMMAND_CENTER",					"KEY_M",	"NONE" },
	{ "SELECT_NEXT_IDLE_WORKER",			"KEY_I",	"NONE" },
	{ "SELECT_ALL_AIRCRAFT",					"KEY_U",	"CTRL" },
	{ "SCATTER",											"KEY_J",	"CTRL" },
	{ "TOGGLE_FAST_FORWARD_REPLAY",		"KEY_M",	"CTRL" },
	// D deploy, F follow and the Z held for a path of walls gave theirs too
	{ "DEPLOY",												"KEY_K",	"NONE" },
	{ "FOLLOW",												"KEY_L",	"NONE" },
	{ "BEGIN_PATH_BUILD",							"KEY_O",	"NONE" },
};

//-------------------------------------------------------------------------------------------------
const HotkeySchemeKey *HotkeyScheme_keys( Int scheme, Int *count )
{
	if( scheme == HOTKEY_SCHEME_GRID )
	{
		*count = (Int)( sizeof( GRID_KEYS ) / sizeof( GRID_KEYS[ 0 ] ) );
		return GRID_KEYS;
	}
	*count = 0;
	return NULL;
}

//-------------------------------------------------------------------------------------------------
const char *HotkeyScheme_fileName( Int scheme )
{
	return scheme == HOTKEY_SCHEME_GRID ? "HotkeysGrid.ini" : "Hotkeys.ini";
}

//-------------------------------------------------------------------------------------------------
const char *HotkeyScheme_fixedLetters( Int scheme )
{
	// Key Grid's orders stand on their places (S stop, D attack move, X guard), not on fixed letters
	return scheme == HOTKEY_SCHEME_GRID ? "" : "ASGYVNCH";
}

//-------------------------------------------------------------------------------------------------
void HotkeyScheme_applyToRows( std::vector< HotkeyCommandRow > &rows, Int scheme )
{
	Int count = 0;
	const HotkeySchemeKey *keys = HotkeyScheme_keys( scheme, &count );
	if( keys == NULL )
		return;
	// the scheme's file has no launcher part, so no row's key is the launcher's
	for( size_t each = 0; each < rows.size(); each++ )
		rows[ each ].launcherDefault = FALSE;

	std::vector< Bool > inTable( rows.size(), FALSE );
	for( Int key = 0; key < count; key++ )
	{
		size_t at = 0;
		while( at < rows.size() && rows[ at ].id != keys[ key ].command )
			at++;
		if( at == rows.size() )
		{
			// a command no language file binds: Deploy, the path build hold
			HotkeyCommandRow row;
			row.id = keys[ key ].command;
			row.usableIn = "GAME";
			const Bool begin = row.id.compare( 0, 6, "BEGIN_" ) == 0;
			row.category = ( begin || row.id == "DEPLOY" ) ? "CONTROL" : "INTERFACE";
			if( begin )
				row.pair = "END_" + row.id.substr( 6 );
			row.barOnly = FALSE;
			row.hold = FALSE;
			row.launcherDefault = FALSE;
			rows.push_back( row );
			inTable.push_back( FALSE );
		}
		rows[ at ].binding = keys[ key ].key[ 0 ] ? HotkeyBinding( keys[ key ].key, keys[ key ].modifiers ) : HotkeyBinding();
		inTable[ at ] = TRUE;
	}

	// a command left on a chord the table hands out loses it, as MetaMap::applyScheme frees its record
	for( size_t each = 0; each < rows.size(); each++ )
	{
		if( inTable[ each ] || rows[ each ].binding.key.empty() )
			continue;
		for( Int key = 0; key < count; key++ )
			if( keys[ key ].key[ 0 ] && rows[ each ].binding == HotkeyBinding( keys[ key ].key, keys[ key ].modifiers )
					&& Hotkeys_canClash( rows[ each ].id, keys[ key ].command ) )
			{
				rows[ each ].binding = HotkeyBinding();
				break;
			}
	}
}

//-------------------------------------------------------------------------------------------------
/// What Deploy presses: the selection's own command, never an order every unit shares or a build button.
static Bool isOwnCommand( Int type )
{
	switch( type )
	{
		case GUI_COMMAND_SWITCH_WEAPON:
		case GUI_COMMAND_SPECIAL_POWER:
		case GUI_COMMAND_SPECIAL_POWER_CONSTRUCT:
		case GUI_COMMAND_FIRE_WEAPON:
		case GUI_COMMAND_HACK_INTERNET:
		case GUI_COMMAND_TOGGLE_OVERCHARGE:
#ifdef ALLOW_SURRENDER
		case GUI_COMMAND_POW_RETURN_TO_PRISON:
#endif
		case GUI_COMMAND_COMBATDROP:
		case GUI_COMMAND_EXECUTE_RAILED_TRANSPORT:
		case GUI_COMMAND_EVACUATE:
			return TRUE;
	}
	return FALSE;
}

Int HotkeyScheme_firstOwnSlot( const Int *types, const Bool *pressable, Int count )
{
	for( Int slot = 0; slot < count; slot++ )
		if( pressable[ slot ] && isOwnCommand( types[ slot ] ) )
			return slot;
	return -1;
}

//-------------------------------------------------------------------------------------------------
Bool HotkeyScheme_pressDeploy( void )
{
	if( TheWindowManager == NULL || TheNameKeyGenerator == NULL )
		return FALSE;
	GameWindow *windows[ MAX_COMMANDS_PER_SET ];
	Int types[ MAX_COMMANDS_PER_SET ];
	Bool pressable[ MAX_COMMANDS_PER_SET ];
	AsciiString name;
	for( Int slot = 0; slot < MAX_COMMANDS_PER_SET; slot++ )
	{
		name.format( "ControlBar.wnd:ButtonCommand%02d", slot + 1 );
		GameWindow *win = TheWindowManager->winGetWindowFromId( NULL, TheNameKeyGenerator->nameToKey( name.str() ) );
		const CommandButton *command = win ? (const CommandButton *)GadgetButtonGetData( win ) : NULL;
		windows[ slot ] = win;
		types[ slot ] = command ? command->getCommandType() : GUI_COMMAND_NONE;
		// showing: neither the window nor anything it stands in is hidden (the bar's command pane)
		Bool showing = command != NULL && BitTest( win->winGetStatus(), WIN_STATUS_ENABLED );
		for( GameWindow *up = win; showing && up; up = up->winGetParent() )
			showing = !up->winIsHidden();
		pressable[ slot ] = showing;
	}
	const Int slot = HotkeyScheme_firstOwnSlot( types, pressable, MAX_COMMANDS_PER_SET );
	if( slot < 0 )
	{
		DEBUG_LOG(( "HOTKEYS: deploy found no command of the selection's own to press\n" ));
		return FALSE;
	}
	GameWindow *win = windows[ slot ];
	const CommandButton *command = (const CommandButton *)GadgetButtonGetData( win );
	DEBUG_LOG(( "HOTKEYS: deploy pressed %s in slot %d\n", command->getName().str(), slot + 1 ));
	// the press executeHotKey sends, and its click
	TheWindowManager->winSendSystemMsg( win->winGetParent(), GBM_SELECTED, (WindowMsgData)win, win->winGetWindowId() );
	AudioEventRTS buttonClick( "GUIClick" );
	if( TheAudio )
		TheAudio->addAudioEvent( &buttonClick );
	return TRUE;
}
