// The keyboard schemes' tables, files and bar letters (GameClient/HotkeyScheme.h).

#include "GameClient/HotkeyScheme.h"

/* HotkeyScheme.cpp: Key Grid's table gives each command one chord and each chord one command, or one
   key press would fire two things.  Classic has no table at all. */
TEST(hotkey_scheme_grid_table_is_one_command_a_chord)
{
	Int count = -1;
	CHECK( HotkeyScheme_keys( HOTKEY_SCHEME_CLASSIC, &count ) == NULL );
	CHECK_EQ( count, 0 );
	const HotkeySchemeKey *keys = HotkeyScheme_keys( HOTKEY_SCHEME_GRID, &count );
	CHECK( keys != NULL && count > 0 );
	for( Int one = 0; keys && one < count; one++ )
	{
		CHECK( keys[ one ].key[ 0 ] == 0 || Hotkeys_isKeyName( keys[ one ].key ) );
		for( Int other = one + 1; other < count; other++ )
		{
			CHECK( strcmp( keys[ one ].command, keys[ other ].command ) != 0 );
			CHECK( keys[ one ].key[ 0 ] == 0 || strcmp( keys[ one ].key, keys[ other ].key ) != 0
				|| strcmp( keys[ one ].modifiers, keys[ other ].modifiers ) != 0 );
		}
	}
	// the scheme numbers are what the loops over HOTKEY_SCHEME_COUNT load, no gap between them
	CHECK_EQ( (Int)HOTKEY_SCHEME_COUNT, 2 );
}

/* Classic keeps Hotkeys.ini, which the launcher reads byte for byte; Key Grid has its own file. */
TEST(hotkey_scheme_file_names_differ)
{
	CHECK_STR( HotkeyScheme_fileName( HOTKEY_SCHEME_CLASSIC ), "Hotkeys.ini" );
	CHECK_STR( HotkeyScheme_fileName( HOTKEY_SCHEME_GRID ), "HotkeysGrid.ini" );
	CHECK_STR( HotkeyScheme_fixedLetters( HOTKEY_SCHEME_CLASSIC ), "ASGYVNCH" );
	CHECK_STR( HotkeyScheme_fixedLetters( HOTKEY_SCHEME_GRID ), "" );
}

/* A Key Grid file the page writes reads back as written, the path build hold's release half included,
   and a key equal to the scheme's default is no change. */
TEST(hotkey_scheme_grid_file_round_trips)
{
	std::vector< HotkeyCommandRow > rows = Hotkeys_commandRows( HOTKEYS_COMMAND_MAP );
	HotkeyScheme_applyToRows( rows, HOTKEY_SCHEME_GRID );
	HotkeysFile file;
	file.commands[ "DEPLOY" ] = HotkeyBinding( "KEY_P", "NONE" );
	file.commands[ "BEGIN_PATH_BUILD" ] = HotkeyBinding( "KEY_X", "CTRL" );
	file.commands[ "FOLLOW" ] = HotkeyBinding( "", "NONE" );
	file.buttons[ "Command_Sell" ] = "U";
	const std::string text = Hotkeys_format( file, rows );
	CHECK( text.find( "CommandMap END_PATH_BUILD\r\n  Key = KEY_X\r\n  Transition = UP\r\n" ) != std::string::npos );
	const HotkeysFile again = Hotkeys_parse( text, rows );
	CHECK( again.commands.size() == file.commands.size() );
	CHECK( again.commands.count( "DEPLOY" ) && again.commands.find( "DEPLOY" )->second == HotkeyBinding( "KEY_P", "NONE" ) );
	CHECK( again.commands.count( "BEGIN_PATH_BUILD" ) && again.commands.find( "BEGIN_PATH_BUILD" )->second == HotkeyBinding( "KEY_X", "CTRL" ) );
	CHECK( again.commands.count( "FOLLOW" ) && again.commands.find( "FOLLOW" )->second == HotkeyBinding() );
	CHECK( again.buttons.count( "Command_Sell" ) && again.buttons.find( "Command_Sell" )->second == "U" );
	CHECK( Hotkeys_format( again, rows ) == text );
}

/* Deploy presses the selection's own command: the first showing, enabled one in slot order, past the
   build buttons and the orders every unit shares. */
TEST(hotkey_scheme_deploy_takes_first_own_command)
{
	const Int types[] = { GUI_COMMAND_UNIT_BUILD, GUI_COMMAND_ATTACK_MOVE, GUI_COMMAND_SPECIAL_POWER,
		GUI_COMMAND_FIRE_WEAPON, GUI_COMMAND_EVACUATE, GUI_COMMAND_NONE };
	Bool pressable[] = { TRUE, TRUE, FALSE, TRUE, TRUE, TRUE };
	CHECK_EQ( HotkeyScheme_firstOwnSlot( types, pressable, 6 ), 3 );
	pressable[ 2 ] = TRUE;
	CHECK_EQ( HotkeyScheme_firstOwnSlot( types, pressable, 6 ), 2 );
	CHECK_EQ( HotkeyScheme_firstOwnSlot( types, pressable, 2 ), -1 );
	const Int others[] = { GUI_COMMAND_STOP, GUI_COMMAND_GUARD, GUI_COMMAND_SELL, GUI_COMMAND_PLAYER_UPGRADE };
	const Bool all[] = { TRUE, TRUE, TRUE, TRUE };
	CHECK_EQ( HotkeyScheme_firstOwnSlot( others, all, 4 ), -1 );
	const Int own[] = { GUI_COMMAND_SWITCH_WEAPON, GUI_COMMAND_SPECIAL_POWER_CONSTRUCT, GUI_COMMAND_HACK_INTERNET,
		GUI_COMMAND_TOGGLE_OVERCHARGE, GUI_COMMAND_COMBATDROP, GUI_COMMAND_EXECUTE_RAILED_TRANSPORT };
	for( Int each = 0; each < (Int)( sizeof( own ) / sizeof( own[ 0 ] ) ); each++ )
		CHECK_EQ( HotkeyScheme_firstOwnSlot( own + each, all, 1 ), 0 );
}

/* Under Classic a label's letter stands unless it is a fixed letter: N is sell's, so a build button
   labelled N gives it up, and sell itself takes N. */
TEST(hotkey_scheme_label_gives_way)
{
	const AsciiString build( "Command_ConstructAmericaVehicleHumvee" );
	const std::map< std::string, WideChar > none;
	CHECK_EQ( HotKeyManager::buttonKeyIn( build, 'D', GUI_COMMAND_UNIT_BUILD, none, -1, -1, HOTKEY_SCHEME_CLASSIC ), (WideChar)'D' );
	CHECK_EQ( HotKeyManager::buttonKeyIn( build, 'L', GUI_COMMAND_UNIT_BUILD, none, -1, -1, HOTKEY_SCHEME_CLASSIC ), (WideChar)'L' );
	CHECK_EQ( HotKeyManager::buttonKeyIn( build, 'N', GUI_COMMAND_UNIT_BUILD, none, -1, -1, HOTKEY_SCHEME_CLASSIC ), 0 );

	const AsciiString sell( "Command_Sell" );
	CHECK_EQ( HotKeyManager::buttonKeyIn( sell, 'S', GUI_COMMAND_SELL, none, -1, -1, HOTKEY_SCHEME_CLASSIC ), (WideChar)'N' );
	CHECK_EQ( HotKeyManager::fixedKey( sell, GUI_COMMAND_SELL, HOTKEY_SCHEME_CLASSIC ), (WideChar)'N' );
	CHECK_EQ( HotKeyManager::fixedKey( AsciiString( "Command_Stop" ), GUI_COMMAND_STOP, HOTKEY_SCHEME_CLASSIC ), (WideChar)'S' );
}
