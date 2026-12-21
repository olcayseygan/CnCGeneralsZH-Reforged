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
// Modified 2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

// OptionsMenuHotkeys.cpp
//
// The options menu's Hotkeys page.  The player's keyboard along the top, drawn as his Windows layout
// prints it (KeyboardMap.h) with what each key does on it; under it every command with its chord, and
// the command bar of one building or unit, picked by general and object, with each button's key.  A row
// or a key dragged onto a key takes it, with the Ctrl, Alt and Shift ticked over the keyboard or held; a
// double click, Enter or Change waits for a press instead, and Esc lets go.
//
// The page edits the keyboard scheme of the layout the HudLayout combo shows and the Grid Keys box
// (hotkeySchemeFor), Classic in Hotkeys.ini, Key Grid in HotkeysGrid.ini (HotkeyScheme_fileName);
// picking the other layout puts this scheme's edits aside and shows the other's.  A Classic bar button
// has a letter of its own, bare; a Key Grid one is pressed by its place's command, so its key is that
// command's (selectedCommand).  Nothing is written until Accept, which writes each scheme's file that
// changed, in the user data folder in the launcher's old format (Hotkeys_format in HotKey.cpp), and
// reads every key again, so a key changed from Esc > Options in a match counts from the next press.
// Export writes the shown keys to HotkeyProfiles beside those files, and Import puts one of that
// folder's files on the page.
//
// The bars are found from each playable general's starting building and unit through every build button,
// in the engine's own templates.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "zhio.h"
#include "Lib/Clock.h"

#include <map>
#include <time.h>
#include <utility>
#include <vector>
#if defined(_WIN32)
#include <shellapi.h>		// ShellExecuteA, the Folder key
#else
#include "GameNetwork/Online/OnlineQueues.h"	// TheOnlineOpenURLHook, the platform's opener
#endif

#include "Common/FileSystem.h"
#include "Common/file.h"
#include "Common/GlobalData.h"
#include "Common/OptionsCatalog.h"
#include "Common/PlayerTemplate.h"
#include "Common/Registry.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarKeyGrid.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/HotKey.h"
#include "GameClient/HotkeyScheme.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Keyboard.h"
#include "GameClient/KeyboardMap.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/Mouse.h"
#include "GameClient/UIStyle.h"

namespace
{

enum { BAR_SLOTS = MAX_COMMANDS_PER_SET };	///< ButtonCommand01 to 18; which of them the bar uses is ControlBar::hasCommandWindow

struct BarObject
{
	UnicodeString name;
	Bool building;
	const CommandButton *slots[ BAR_SLOTS ];
};

struct BarFaction
{
	UnicodeString name;
	std::vector< BarObject > objects;
};

enum CaptureKind { CAPTURE_NONE, CAPTURE_COMMAND, CAPTURE_BUTTON };

typedef std::basic_string< WideChar > KeyText;	///< a key as the page shows it, for a map

// The front end's tokens (UI-STYLE.md).  References, so they read UIStyle's values whatever order
// the two files' statics are built in.  A clash keeps its own red, the one error on the page.
const Color &TEXT_COLOR = UIStyle::INK;
const Color &HEADING_COLOR = UIStyle::ACTIVE;
const Color &CHANGED_COLOR = UIStyle::GOLD;
const Color CLASH_COLOR = GameMakeColor( 255, 104, 72, 255 );
const Color &QUIET_COLOR = UIStyle::MUTED;
const WideChar WAITING[] = u"...";	///< the key cell while a key is awaited; the note under the lists says what to press

GameWindow *s_parent = NULL;
GameWindow *s_commandList = NULL;
GameWindow *s_factionCombo = NULL;
GameWindow *s_objectCombo = NULL;
GameWindow *s_buttonList = NULL;
GameWindow *s_note = NULL;
GameWindow *s_change = NULL;
GameWindow *s_clear = NULL;
GameWindow *s_default = NULL;
GameWindow *s_schemeCombo = NULL;	///< the catalog's HudLayout combo, on another page; the page follows its layout's scheme

// the shown scheme's keys
std::vector< HotkeyCommandRow > s_rows;
HotkeysFile s_file;
std::string s_fileText;		///< the scheme's file as the page opened, to write only what changed
std::map< std::string, HotkeyBinding > s_launcherCommands;
std::map< std::string, std::string > s_launcherButtons;
std::vector< BarFaction > s_factions;

/// A scheme's keys while the other is shown; the shown one's slot holds nothing until it is put aside.
struct SchemeKeys
{
	std::vector< HotkeyCommandRow > rows;
	HotkeysFile file;
	std::string fileText;
	std::map< std::string, HotkeyBinding > launcherCommands;
	std::map< std::string, std::string > launcherButtons;
};
SchemeKeys s_stash[ HOTKEY_SCHEME_COUNT ];
Int s_scheme = HOTKEY_SCHEME_CLASSIC;			///< the scheme shown, HOTKEY_SCHEME_*
Int s_openScheme = HOTKEY_SCHEME_CLASSIC;	///< the scheme in force when the page opened
GameWindow *s_gridCheck = NULL;					///< the catalog's Grid Keys box on the Interface page, which picks Key Grid's keys with its layout
Bool s_openGridKeys = FALSE;							///< the box as the page opened: a change gives the bar its letters again on Accept

/// the layout the combo shows, its entry turned back into the layout (optionValueForEntry)
Int shownLayout( void )
{
	Int entry = -1;
	const OptionDef *layouts = findOptionDef( "HudLayout" );
	if( s_schemeCombo == NULL || layouts == NULL )
		return TheGlobalData->m_hudLayout;
	GadgetComboBoxGetSelectedPos( s_schemeCombo, &entry );
	return entry >= 0 ? optionValueForEntry( *layouts, entry ) : TheGlobalData->m_hudLayout;
}

/// the scheme of the layout the combo shows and the Grid Keys box (hotkeySchemeFor)
Int shownScheme( void )
{
	const Int layout = shownLayout();
	const Bool grid = s_gridCheck ? GadgetCheckBoxIsChecked( s_gridCheck ) : TheGlobalData->m_gridKeys;
	return hotkeySchemeFor( layout, grid );
}

Int s_active = 0;					///< the list touched last: 0 the commands, 1 the bar
Int s_commandRow = -1;		///< index into s_rows
const CommandButton *s_button = NULL;
CaptureKind s_capture = CAPTURE_NONE;
const Int HOLD_SPOILT = -1;
Int s_holdCandidate = NONE;	///< a hold's capture: the modifier pressed alone so far, HOLD_SPOILT once anything else was
Bool s_filling = FALSE;

// the drawn keyboard
GameWindow *s_keyboard = NULL;
GameWindow *s_layoutLine = NULL;	///< the layout's and the scheme's names over it
GameWindow *s_ghost = NULL;				///< over the whole page, drawing what is dragged; hidden otherwise
enum { MODIFIER_COUNT = 3 };
const struct { MappableKeyModState bit; Int states; UnsignedByte left, right; const char *box; } MODIFIERS[ MODIFIER_COUNT ] =
{
	{ CTRL, KEY_STATE_CONTROL, KEY_LCTRL, KEY_RCTRL, "OptionsMenu.wnd:CheckHotkeyCtrl" },
	{ ALT, KEY_STATE_ALT, KEY_LALT, KEY_RALT, "OptionsMenu.wnd:CheckHotkeyAlt" },
	{ SHIFT, KEY_STATE_SHIFT, KEY_LSHIFT, KEY_RSHIFT, "OptionsMenu.wnd:CheckHotkeyShift" },
};
GameWindow *s_modifierBoxes[ MODIFIER_COUNT ];
GameWindow *s_showCommands = NULL;	///< the commands head's box: unticked, only the bar's buttons are on the page
Bool s_commandsShown = TRUE;				///< the box as the player left it, for the next time the menu opens
const KeyboardMapKey *s_keys = NULL;
Int s_keyCount = 0;
UnsignedInt s_layoutId = 0;
UnicodeString s_layoutName;
std::map< UnsignedByte, UnicodeString > s_caps;		///< by scan code

typedef std::pair< Int, Int > KeyChord;		///< a scan code and MappableKeyModState bits; a hold on a modifier alone is that key and NONE

/// What a chord does.  A command that presses a button of the shown bar by its place is there as the button.
struct KeyUse
{
	std::vector< Int > slots;			///< of the shown bar
	std::vector< Int > commands;	///< indexes into s_rows
	Bool changed, clashing;
	KeyUse() : changed( FALSE ), clashing( FALSE ) {}
};
std::map< KeyChord, KeyUse > s_uses;
Int s_places[ BAR_SLOTS ];		///< Key Grid's place of each slot of the shown bar, -1 for none

enum DragPhase { DRAG_NONE, DRAG_PRESSED, DRAG_MOVING };
DragPhase s_drag = DRAG_NONE;
ICoord2D s_dragFrom;

// import and export
GameWindow *s_import = NULL;
GameWindow *s_export = NULL;
GameWindow *s_folder = NULL;
std::vector< std::string > s_profiles;		///< the file names the Import list shows
UnsignedInt s_profilesReadMs = 0;

UnicodeString wide( const std::string& text )
{
	UnicodeString out;
	out.translate( AsciiString( text.c_str() ) );
	return out;
}

std::string readText( const char *path )
{
	File *file = TheFileSystem->openFile( path, File::READ | File::BINARY );
	if( file == NULL )
		return std::string();
	const Int size = file->size();
	char *contents = file->readEntireAndClose();
	std::string text( contents, size );
	delete [] contents;
	return text;
}

AsciiString hotkeysPath( Int scheme )
{
	AsciiString path = TheGlobalData->getPath_UserData();
	path.concat( HotkeyScheme_fileName( scheme ) );
	return path;
}

/// The shown keys and scheme's stash change places.
void swapShown( Int scheme )
{
	SchemeKeys& stash = s_stash[ scheme ];
	s_rows.swap( stash.rows );
	std::swap( s_file, stash.file );
	s_fileText.swap( stash.fileText );
	s_launcherCommands.swap( stash.launcherCommands );
	s_launcherButtons.swap( stash.launcherButtons );
}

/// A scheme's rows and file into the shown keys: Classic's with Hotkeys.ini's launcher part, Key
/// Grid's rows with its defaults in place of the game's own.
void loadShown( Int scheme, const std::string& commandMapText )
{
	s_rows = Hotkeys_commandRows( commandMapText );
	if( scheme != HOTKEY_SCHEME_CLASSIC )
		HotkeyScheme_applyToRows( s_rows, scheme );
	const AsciiString path = hotkeysPath( scheme );
	s_fileText = TheFileSystem->doesFileExist( path.str() ) ? readText( path.str() ) : std::string();
	s_file = Hotkeys_parse( s_fileText, s_rows );
	s_launcherCommands.clear();
	s_launcherButtons.clear();
	Hotkeys_launcherKeys( s_file.launcherPart, &s_launcherCommands, &s_launcherButtons );
}

/// What a command answers to in a match with the keys on the page: the player's, else the launcher's
/// part of the file, else the game's own.  The launcher's own defaults reach the game only from its part.
HotkeyBinding bindingOf( const HotkeyCommandRow& row )
{
	std::map< std::string, HotkeyBinding >::const_iterator mine = s_file.commands.find( row.id );
	if( mine != s_file.commands.end() )
		return mine->second;
	std::map< std::string, HotkeyBinding >::const_iterator launcher = s_launcherCommands.find( row.id );
	if( launcher != s_launcherCommands.end() )
		return launcher->second;
	return row.launcherDefault ? HotkeyBinding() : row.binding;
}

/// One letter as text, upper case; empty for 0.
UnicodeString letterText( WideChar letter )
{
	if( letter >= u'a' && letter <= u'z' )
		letter -= u'a' - u'A';
	const WideChar one[ 2 ] = { letter, 0 };
	return letter != 0 ? UnicodeString( one ) : UnicodeString();
}

/// The KEY_ name of a scan code, empty for a key no command takes.
std::string keyName( UnsignedByte key )
{
	for( const LookupListRec *rec = KeyNames; rec->name != NULL; ++rec )
		if( rec->value == (Int)key && Hotkeys_isKeyName( rec->name ) )
			return rec->name;
	return std::string();
}

/// A KeyNames or ModifierNames value by its name, 0 for a name the list lacks.
Int valueNamed( const LookupListRec *names, const std::string& name )
{
	for( const LookupListRec *rec = names; rec->name != NULL; ++rec )
		if( name == rec->name )
			return rec->value;
	return 0;
}

std::string modifierName( Int modifiers )
{
	for( const LookupListRec *rec = ModifierNames; rec->name != NULL; ++rec )
		if( rec->value == modifiers )
			return rec->name;
	return "NONE";
}

/// The MODIFIERS bit of a Ctrl, Alt or Shift key, NONE for any other.
Int modifierOf( UnsignedByte scanCode )
{
	for( Int each = 0; each < MODIFIER_COUNT; each++ )
		if( scanCode == MODIFIERS[ each ].left || scanCode == MODIFIERS[ each ].right )
			return MODIFIERS[ each ].bit;
	return NONE;
}

/// The keyboard's KEY_STATE_ bits, either side's keys, as MappableKeyModState ones.
Int modifiersIn( Int keyState )
{
	Int modifiers = NONE;
	for( Int each = 0; each < MODIFIER_COUNT; each++ )
		if( BitTest( keyState, MODIFIERS[ each ].states ) )
			modifiers |= MODIFIERS[ each ].bit;
	return modifiers;
}

/// A key as the player's layout prints it: its character, or the word on it ("Tab", "Num 7").
UnicodeString capText( UnsignedByte scanCode )
{
	const WideChar cap = KeyboardMap_cap( scanCode );
	if( cap != 0 )
		return letterText( cap );
	if( modifierOf( scanCode ) != NONE )
		return wide( Hotkeys_chordText( HotkeyBinding( "", modifierName( modifierOf( scanCode ) ) ) ) );
	if( scanCode == KEY_CAPS )
		return UnicodeString( u"Caps" );
	if( scanCode == KEY_NUM )
		return UnicodeString( u"Num" );
	return wide( Hotkeys_chordText( HotkeyBinding( keyName( scanCode ), "NONE" ) ) );
}

/// capText as short as it fits a drawn key: the number block's place says its keys' "Num ".
UnicodeString drawnCap( UnsignedByte scanCode )
{
	if( scanCode == KEY_PGUP )
		return UnicodeString( u"PgUp" );
	if( scanCode == KEY_PGDN )
		return UnicodeString( u"PgDn" );
	const KeyText word = capText( scanCode ).str();
	const KeyText numberBlock = u"Num ";
	return UnicodeString( word.compare( 0, numberBlock.size(), numberBlock ) == 0 ? word.c_str() + numberBlock.size() : word.c_str() );
}

UnicodeString chordOf( const HotkeyBinding& binding )
{
	UnicodeString text = wide( Hotkeys_chordText( HotkeyBinding( "", binding.modifiers ) ) );
	if( !binding.key.empty() )
	{
		if( !text.isEmpty() )
			text.concat( u" + " );
		text.concat( capText( (UnsignedByte)valueNamed( KeyNames, binding.key ) ) );
	}
	return text.isEmpty() ? TheGameText->fetch( "GUI:HotkeysNone" ) : text;
}

UnicodeString commandName( const HotkeyCommandRow& row )
{
	static const struct { const char *prefix; const char *label; } FAMILIES[] =
	{
		{ "SAVE_VIEW", "GUI:HotkeysFamilySaveView" }, { "VIEW_VIEW", "GUI:HotkeysFamilyViewView" },
		{ "ADD_TEAM", "GUI:HotkeysFamilyAddTeam" }, { "SHORTCUT_SLOT", "GUI:HotkeysFamilyShortcut" },
		{ "COMMAND_SLOT", "GUI:HotkeysFamilySlot" },
	};
	for( size_t each = 0; each < sizeof( FAMILIES ) / sizeof( FAMILIES[ 0 ] ); each++ )
	{
		const size_t length = strlen( FAMILIES[ each ].prefix );
		if( row.id.compare( 0, length, FAMILIES[ each ].prefix ) == 0 && row.id.size() > length && isdigit( (unsigned char)row.id[ length ] ) )
		{
			UnicodeString name;
			name.format( TheGameText->fetch( FAMILIES[ each ].label ), atoi( row.id.c_str() + length ) );
			return name;
		}
	}
	// a command the game's text has no name for has one of the fork's
	AsciiString own;
	own.format( "GUI:HotkeysCommand%s", row.id.c_str() );
	Bool exists = FALSE;
	const UnicodeString named = TheGameText->fetch( own, &exists );
	if( exists )
		return named;
	if( !row.label.empty() )
		return TheGameText->fetch( row.label.c_str() );
	return wide( row.id );
}

const char *categoryOf( const HotkeyCommandRow& row )
{
	// the beacon keys sit with the smoke signals, both being what a player shows allies
	if( row.id.size() > 7 && row.id.compare( row.id.size() - 7, 7, "_BEACON" ) == 0 )
		return "INFORMATION";
	return row.category.c_str();
}

/// The bar's letters on the page: the launcher's moves, then the player's own over them, by lower case
/// name; with `without`, none of the player's own for that button, which leaves the key it has without him.
std::map< std::string, WideChar > buttonKeys( const CommandButton *without = NULL )
{
	AsciiString skip = without ? without->getName() : AsciiString();
	skip.toLower();
	std::map< std::string, WideChar > keys;
	for( int pass = 0; pass < 2; pass++ )
	{
		const std::map< std::string, std::string >& from = pass == 0 ? s_launcherButtons : s_file.buttons;
		for( std::map< std::string, std::string >::const_iterator it = from.begin(); it != from.end(); ++it )
		{
			AsciiString name( it->first.c_str() );
			name.toLower();
			if( pass == 1 && !skip.isEmpty() && strncmp( name.str(), skip.str(), skip.getLength() ) == 0
					&& ( name.getLength() == skip.getLength() || name.getCharAt( skip.getLength() ) == '@' ) )
				continue;
			keys[ name.str() ] = Hotkeys_letterOf( it->second );
		}
	}
	return keys;
}

/// A button's letter in a bar's slot; 0 for none.
WideChar slotKey( const BarObject *object, Int slot, const std::map< std::string, WideChar >& keys )
{
	const CommandButton *button = object->slots[ slot ];
	Int types[ BAR_SLOTS ], ranks[ BAR_SLOTS ];
	for( Int each = 0; each < BAR_SLOTS; each++ )
		types[ each ] = object->slots[ each ] ? object->slots[ each ]->getCommandType() : GUI_COMMAND_NONE;
	HotKeyManager::commandBarUpgradeRanks( types, BAR_SLOTS, ranks );
	return HotKeyManager::buttonKeyIn( button->getName(),
		TheGameText->fetchEnglishHotKey( button->getTextLabel() ), button->getCommandType(), keys, slot, ranks[ slot ], s_scheme );
}

/// The command that presses a slot of the shown bar by its place, an index into s_rows; -1 for a slot
/// with a letter of its own, which is every one but Key Grid's.
Int placeCommand( Int slot )
{
	if( slot < 0 || s_places[ slot ] < 0 )
		return -1;
	char id[ 32 ];
	snprintf( id, sizeof( id ), "COMMAND_SLOT%02d", s_places[ slot ] + 1 );
	for( size_t each = 0; each < s_rows.size(); each++ )
		if( s_rows[ each ].id == id )
			return (Int)each;
	return -1;
}

/// A button's key in the shown bar's slot as text; empty for none.
UnicodeString buttonKeyText( const BarObject *object, Int slot, const std::map< std::string, WideChar >& keys )
{
	const Int command = placeCommand( slot );
	if( command < 0 )
		return letterText( slotKey( object, slot, keys ) );
	const HotkeyBinding binding = bindingOf( s_rows[ command ] );
	return binding == HotkeyBinding() ? UnicodeString() : chordOf( binding );
}

/// The key a bar's slot has without the player's own blocks for its button.
WideChar gameKeyIn( const BarObject *object, Int slot )
{
	return slotKey( object, slot, buttonKeys( object->slots[ slot ] ) );
}

/// Whether the player's blocks change a bar slot's key: its place's command, his slot block or his bare one.
Bool buttonChanged( const BarObject *object, Int slot, const std::map< std::string, WideChar >& keys )
{
	const Int command = placeCommand( slot );
	if( command >= 0 )
		return s_file.commands.count( s_rows[ command ].id ) != 0;
	return slotKey( object, slot, keys ) != gameKeyIn( object, slot );
}

UnicodeString buttonName( const CommandButton *button )
{
	UnicodeString text = TheGameText->fetch( button->getTextLabel() );
	UnicodeString out;
	for( const WideChar *at = text.str(); *at; at++ )
		if( *at != u'&' )
		{
			const WideChar one[ 2 ] = { *at, 0 };
			out.concat( one );
		}
	return out.isEmpty() ? wide( button->getName().str() ) : out;
}

/// A text a player should read: not EA's "<<ANGRY M0B>>" placeholders, not a label the text lacks.
Bool shownText( const UnicodeString& text )
{
	static const WideChar MISSING[] = u"MISSING";
	if( text.isEmpty() || text.getCharAt( 0 ) == u'<' )
		return FALSE;
	for( Int at = 0; MISSING[ at ]; at++ )
		if( at >= text.getLength() || text.getCharAt( at ) != MISSING[ at ] )
			return TRUE;
	return FALSE;
}

/// Every playable general with each building and unit its first building and worker lead to.
void findBars( void )
{
	s_factions.clear();
	for( Int index = 0; index < ThePlayerTemplateStore->getPlayerTemplateCount(); index++ )
	{
		const PlayerTemplate *side = ThePlayerTemplateStore->getNthPlayerTemplate( index );
		if( !side->isPlayableSide() || side->isObserver() )
			continue;
		BarFaction faction;
		faction.name = side->getDisplayName();
		std::vector< AsciiString > queue;
		queue.push_back( side->getStartingBuilding() );
		queue.push_back( side->getStartingUnit( 0 ) );
		std::map< std::string, Bool > seen;
		std::map< std::string, UnicodeString > builtBy;
		for( size_t at = 0; at < queue.size(); at++ )
		{
			if( queue[ at ].isEmpty() || seen.count( queue[ at ].str() ) )
				continue;
			seen[ queue[ at ].str() ] = TRUE;
			const ThingTemplate *thing = TheThingFactory->findTemplate( queue[ at ], FALSE );
			const CommandSet *set = thing ? TheControlBar->findCommandSet( thing->friend_getCommandSetString() ) : NULL;
			if( set == NULL )
				continue;
			BarObject object;
			object.building = thing->isKindOf( KINDOF_STRUCTURE );
			Bool any = FALSE;
			for( Int slot = 0; slot < BAR_SLOTS; slot++ )
			{
				// the windows as the bar fills them (ControlBar::populateCommand), so a slot here is the
				// slot a Name@slot key and the grid's letters mean
				const CommandButton *button = set->getCommandButton( slot );
				if( !TheControlBar->hasCommandWindow( slot ) || ( button && BitTest( button->getOptions(), SCRIPT_ONLY ) ) )
					button = NULL;
				object.slots[ slot ] = button;
				// a button with no picture is a blank cell on the bar that still holds its key and its
				// place among the upgrades; it is not listed, and what only it builds is not reached
				if( button == NULL || button->getButtonImage() == NULL )
					continue;
				any = TRUE;
				const GUICommandType type = button->getCommandType();
				const ThingTemplate *built = button->getThingTemplate();
				if( ( type == GUI_COMMAND_UNIT_BUILD || type == GUI_COMMAND_DOZER_CONSTRUCT ) && built )
				{
					queue.push_back( built->getName() );
					if( !builtBy.count( built->getName().str() ) )
						builtBy[ built->getName().str() ] = buttonName( button );
				}
			}
			if( !any )
				continue;
			object.name = thing->getDisplayName();
			if( !shownText( object.name ) )
				object.name = builtBy.count( queue[ at ].str() ) ? builtBy[ queue[ at ].str() ] : wide( queue[ at ].str() );
			faction.objects.push_back( object );
		}
		if( !faction.objects.empty() )
			s_factions.push_back( faction );
	}
}

const BarObject *selectedObject( void )
{
	Int faction = -1, object = -1;
	GadgetComboBoxGetSelectedPos( s_factionCombo, &faction );
	GadgetComboBoxGetSelectedPos( s_objectCombo, &object );
	if( faction < 0 || faction >= (Int)s_factions.size() || object < 0 )
		return NULL;
	const Int index = (Int)(intptr_t)GadgetComboBoxGetItemData( s_objectCombo, object );
	return &s_factions[ faction ].objects[ index ];
}

/// The open bar's slot of the selected button; -1 for none.
Int selectedSlot( void )
{
	const BarObject *object = selectedObject();
	for( Int slot = 0; object && s_button && slot < BAR_SLOTS; slot++ )
		if( object->slots[ slot ] == s_button )
			return slot;
	return -1;
}

/// The command whose key the selection changes, an index into s_rows: the picked command, or the place
/// a Key Grid button stands on.  -1 with nothing picked and for a button with a letter of its own.
Int selectedCommand( void )
{
	return s_active == 0 ? s_commandRow : placeCommand( selectedSlot() );
}

/// The chords a binding answers to; a hold on modifiers alone stands on each of their keys.
std::vector< KeyChord > chordsOf( const HotkeyBinding& binding )
{
	std::vector< KeyChord > chords;
	const Int modifiers = valueNamed( ModifierNames, binding.modifiers );
	if( !binding.key.empty() )
		chords.push_back( KeyChord( valueNamed( KeyNames, binding.key ), modifiers ) );
	else
		for( Int each = 0; each < MODIFIER_COUNT; each++ )
			if( BitTest( modifiers, MODIFIERS[ each ].bit ) )
			{
				chords.push_back( KeyChord( MODIFIERS[ each ].left, NONE ) );
				chords.push_back( KeyChord( MODIFIERS[ each ].right, NONE ) );
			}
	return chords;
}

/// The keys the player's layout types a bar button's letter with, bare.
std::vector< KeyChord > chordsTyping( WideChar letter )
{
	std::vector< KeyChord > chords;
	const AsciiString wanted = HotKeyManager::nameOf( letter );
	for( Int each = 0; letter != 0 && each < s_keyCount; each++ )
	{
		const UnsignedByte scanCode = s_keys[ each ].scanCode;
		if( KeyboardMap_cap( scanCode ) != 0 && HotKeyManager::nameOf( HotKeyManager::typedLetter( scanCode ) ) == wanted )
			chords.push_back( KeyChord( scanCode, NONE ) );
	}
	return chords;
}

/// Whether a slot's own letter is on no key of the Windows layout in use, a Turkish one on a US board.
Bool offLayout( const BarObject *object, Int slot, const std::map< std::string, WideChar >& keys )
{
	if( placeCommand( slot ) >= 0 )
		return FALSE;
	const WideChar letter = slotKey( object, slot, keys );
	return letter != 0 && chordsTyping( letter ).empty();
}

/// Letters two or more buttons of the open bar share, each with those buttons' names.
std::map< KeyText, std::vector< UnicodeString > > barClashes( const BarObject *object )
{
	std::map< KeyText, std::vector< UnicodeString > > byKey, clashes;
	if( object == NULL )
		return clashes;
	const std::map< std::string, WideChar > keys = buttonKeys();
	for( Int slot = 0; slot < BAR_SLOTS; slot++ )
		if( object->slots[ slot ] )
		{
			const UnicodeString key = buttonKeyText( object, slot, keys );
			if( !key.isEmpty() )
				byKey[ key.str() ].push_back( buttonName( object->slots[ slot ] ) );
		}
	for( std::map< KeyText, std::vector< UnicodeString > >::const_iterator it = byKey.begin(); it != byKey.end(); ++it )
		if( it->second.size() > 1 )
			clashes[ it->first ] = it->second;
	return clashes;
}

/// The commands holding the same chord as row, by name.
std::vector< UnicodeString > sameChord( const HotkeyCommandRow& row )
{
	std::vector< UnicodeString > others;
	const HotkeyBinding binding = bindingOf( row );
	if( binding.key.empty() && binding.modifiers == "NONE" )
		return others;
	for( size_t each = 0; each < s_rows.size(); each++ )
		if( s_rows[ each ].id != row.id && Hotkeys_canClash( row.id, s_rows[ each ].id )
				&& bindingOf( s_rows[ each ] ) == binding )
			others.push_back( commandName( s_rows[ each ] ) );
	return others;
}

/// A bare letter one of the shown scheme's fixed bar orders owns (stop on S excepted, being the same order).
Bool onFixedKey( const HotkeyCommandRow& row, const HotkeyBinding& binding )
{
	return binding.modifiers == "NONE" && binding.key.size() == 5 && binding.key.compare( 0, 4, "KEY_" ) == 0
		&& strchr( HotkeyScheme_fixedLetters( s_scheme ), binding.key[ 4 ] ) != NULL && !( row.id == "STOP" && binding.key == "KEY_S" );
}

/// s_uses for the keys on the page: the shown bar's buttons and every command by its chord.
void mapKeys( void )
{
	s_uses.clear();
	std::map< Int, Bool > pressesSlot;
	const BarObject *object = selectedObject();
	const std::map< std::string, WideChar > keys = buttonKeys();
	for( Int slot = 0; object && slot < BAR_SLOTS; slot++ )
	{
		if( object->slots[ slot ] == NULL || object->slots[ slot ]->getButtonImage() == NULL )
			continue;
		const Int command = placeCommand( slot );
		if( command >= 0 )
			pressesSlot[ command ] = TRUE;
		const std::vector< KeyChord > chords = command >= 0 ? chordsOf( bindingOf( s_rows[ command ] ) )
			: chordsTyping( slotKey( object, slot, keys ) );
		for( size_t each = 0; each < chords.size(); each++ )
		{
			KeyUse& use = s_uses[ chords[ each ] ];
			use.clashing = use.clashing || !use.slots.empty();
			use.changed = use.changed || buttonChanged( object, slot, keys );
			use.slots.push_back( slot );
		}
	}

	// a hidden command says nothing of its own; one that shares a shown button's key still turns it red
	const auto onPage = [ & ]( Int row ) { return s_commandsShown || pressesSlot.count( row ) != 0; };
	std::map< KeyChord, std::vector< Int > > rowsOn;
	for( Int each = 0; each < (Int)s_rows.size(); each++ )
	{
		const HotkeyCommandRow& row = s_rows[ each ];
		const HotkeyBinding binding = bindingOf( row );
		const Bool changed = onPage( each ) && s_file.commands.count( row.id ) != 0;
		const std::vector< KeyChord > chords = chordsOf( binding );
		for( size_t chord = 0; chord < chords.size(); chord++ )
		{
			KeyUse& use = s_uses[ chords[ chord ] ];
			std::vector< Int >& rows = rowsOn[ chords[ chord ] ];
			for( size_t other = 0; other < rows.size(); other++ )
				use.clashing = use.clashing || ( ( onPage( each ) || onPage( rows[ other ] ) ) && Hotkeys_canClash( row.id, s_rows[ rows[ other ] ].id ) );
			use.clashing = use.clashing || ( changed && onFixedKey( row, binding ) );
			use.changed = use.changed || changed;
			rows.push_back( each );
			if( s_commandsShown && !pressesSlot.count( each ) )
				use.commands.push_back( each );
		}
	}
	// a key with only hidden commands on it is an empty one
	for( std::map< KeyChord, KeyUse >::iterator it = s_uses.begin(); it != s_uses.end(); )
		it = it->second.slots.empty() && it->second.commands.empty() ? s_uses.erase( it ) : std::next( it );
}

UnicodeString joined( const std::vector< UnicodeString >& names )
{
	UnicodeString out;
	for( size_t each = 0; each < names.size(); each++ )
	{
		if( each > 0 )
			out.concat( u", " );
		out.concat( names[ each ] );
	}
	return out;
}

void fillCommands( void )
{
	s_filling = TRUE;
	const Int top = GadgetListBoxGetTopVisibleEntry( s_commandList );
	GadgetListBoxReset( s_commandList );
	static const char *const ORDER[] = { "SELECTION", "TEAM", "INFORMATION", "CONTROL", "INTERFACE", "SHORTCUTS", "GRID", "OBSERVER", "MISC" };
	Int selectedRow = -1;
	for( size_t category = 0; category < sizeof( ORDER ) / sizeof( ORDER[ 0 ] ); category++ )
	{
		Bool headed = FALSE;
		for( size_t each = 0; each < s_rows.size(); each++ )
		{
			const HotkeyCommandRow& row = s_rows[ each ];
			const char *own = categoryOf( row );
			Bool known = FALSE;
			for( size_t other = 0; other < sizeof( ORDER ) / sizeof( ORDER[ 0 ] ); other++ )
				known = known || strcmp( own, ORDER[ other ] ) == 0;
			if( strcmp( known ? own : "MISC", ORDER[ category ] ) != 0 )
				continue;
			if( !headed )
			{
				AsciiString label;
				label.format( "GUI:HotkeysCategory%s", ORDER[ category ] );
				const Int heading = GadgetListBoxAddEntryText( s_commandList, TheGameText->fetch( label ), HEADING_COLOR, -1, 0 );
				GadgetListBoxSetItemData( s_commandList, (void *)0, heading, 0 );
				headed = TRUE;
			}
			const HotkeyBinding binding = bindingOf( row );
			const Bool waiting = s_capture == CAPTURE_COMMAND && (Int)each == s_commandRow;
			const Bool changed = s_file.commands.count( row.id ) != 0;
			const Bool clash = !sameChord( row ).empty() || ( changed && onFixedKey( row, binding ) );
			const Int at = GadgetListBoxAddEntryText( s_commandList, commandName( row ), changed ? CHANGED_COLOR : TEXT_COLOR, -1, 0 );
			GadgetListBoxAddEntryText( s_commandList, waiting ? UnicodeString( WAITING ) : chordOf( binding ),
				waiting ? HEADING_COLOR : clash ? CLASH_COLOR : binding.key.empty() && binding.modifiers == "NONE" ? QUIET_COLOR : TEXT_COLOR, at, 1 );
			GadgetListBoxSetItemData( s_commandList, (void *)(intptr_t)( each + 1 ), at, 0 );
			if( s_active == 0 && (Int)each == s_commandRow )
				selectedRow = at;
		}
	}
	if( selectedRow >= 0 )
		GadgetListBoxSetSelected( s_commandList, selectedRow );
	GadgetListBoxSetTopVisibleEntry( s_commandList, top );
	s_filling = FALSE;
}

void fillButtons( void )
{
	s_filling = TRUE;
	// a bar just picked has no button selected yet and shows from its first
	const Int top = s_button ? GadgetListBoxGetTopVisibleEntry( s_buttonList ) : 0;
	GadgetListBoxReset( s_buttonList );
	const BarObject *object = selectedObject();
	std::fill( s_places, s_places + BAR_SLOTS, -1 );
	if( object == NULL )
	{
		s_filling = FALSE;
		return;
	}
	if( s_scheme == HOTKEY_SCHEME_GRID )
		ControlBar_commandSetPlaces( object->slots, s_places );
	const std::map< std::string, WideChar > keys = buttonKeys();
	const std::map< KeyText, std::vector< UnicodeString > > clashes = barClashes( object );
	// a cameo is 61 by 48 on the bar; a third of that keeps a bar's rows to a short scroll
	const Int height = 22;
	Int selectedRow = -1;
	// the bar's own order: two rows, seven across, read down each column, 1 over 2
	for( Int slot = 0; slot < BAR_SLOTS; slot++ )
	{
		const CommandButton *button = object->slots[ slot ];
		if( button == NULL || button->getButtonImage() == NULL )
			continue;
		const UnicodeString key = buttonKeyText( object, slot, keys );
		const Bool waiting = s_capture == CAPTURE_BUTTON && button == s_button;
		const Bool changed = buttonChanged( object, slot, keys );
		const Int at = GadgetListBoxAddEntryImage( s_buttonList, button->getButtonImage(), -1, 0, height, height * 61 / 48 );
		GadgetListBoxAddEntryText( s_buttonList, buttonName( button ), changed ? CHANGED_COLOR : TEXT_COLOR, at, 1 );
		GadgetListBoxAddEntryText( s_buttonList,
			waiting ? UnicodeString( WAITING ) : key.isEmpty() ? TheGameText->fetch( "GUI:HotkeysNone" ) : key,
			waiting ? HEADING_COLOR : clashes.count( key.str() ) || offLayout( object, slot, keys ) ? CLASH_COLOR : key.isEmpty() ? QUIET_COLOR : TEXT_COLOR, at, 2 );
		GadgetListBoxSetItemData( s_buttonList, const_cast< CommandButton * >( button ), at, 0 );
		if( s_active == 1 && button == s_button )
			selectedRow = at;
	}
	if( selectedRow >= 0 )
		GadgetListBoxSetSelected( s_buttonList, selectedRow );
	GadgetListBoxSetTopVisibleEntry( s_buttonList, top );
	s_filling = FALSE;
}

void fillObjects( void )
{
	s_filling = TRUE;
	GadgetComboBoxReset( s_objectCombo );
	Int faction = -1;
	GadgetComboBoxGetSelectedPos( s_factionCombo, &faction );
	if( faction >= 0 && faction < (Int)s_factions.size() )
	{
		// buildings first, then what they build, each in the order the general reaches them
		const std::vector< BarObject >& objects = s_factions[ faction ].objects;
		for( Int pass = 0; pass < 2; pass++ )
			for( size_t each = 0; each < objects.size(); each++ )
				if( objects[ each ].building == ( pass == 0 ) )
				{
					const Int at = GadgetComboBoxAddEntry( s_objectCombo, objects[ each ].name, TEXT_COLOR );
					GadgetComboBoxSetItemData( s_objectCombo, at, (void *)(intptr_t)each );
				}
		GadgetComboBoxSetSelectedPos( s_objectCombo, 0 );
	}
	s_filling = FALSE;
	s_button = NULL;
	fillButtons();
}

/// The line under the lists: what is being waited for, or what the selection's key is and what it clashes with.
void updateNote( void )
{
	const Int command = selectedCommand();
	UnicodeString note;
	const BarObject *object = selectedObject();
	Bool canChange = FALSE, changed = FALSE;
	if( s_active == 0 && s_commandRow >= 0 )
	{
		const HotkeyCommandRow& row = s_rows[ s_commandRow ];
		const HotkeyBinding binding = bindingOf( row );
		changed = s_file.commands.count( row.id ) != 0;
		canChange = TRUE;
		if( s_capture == CAPTURE_COMMAND )
			note = TheGameText->fetch( row.hold ? "GUI:HotkeysPressHold" : "GUI:HotkeysPressKey" );
		else
		{
			note.format( u"%s: %s.", commandName( row ).str(), chordOf( binding ).str() );
			const std::vector< UnicodeString > others = sameChord( row );
			UnicodeString line;
			if( !others.empty() )
			{
				line.format( TheGameText->fetch( "GUI:HotkeysAlsoOn" ), joined( others ).str() );
				note.concat( u" " );
				note.concat( line );
			}
			if( changed && onFixedKey( row, binding ) )
			{
				note.concat( u" " );
				note.concat( TheGameText->fetch( "GUI:HotkeysOnFixedKey" ) );
			}
			if( !changed && s_launcherCommands.count( row.id ) && !row.launcherDefault )
			{
				line.format( TheGameText->fetch( "GUI:HotkeysMoved" ), chordOf( row.binding ).str() );
				note.concat( u" " );
				note.concat( line );
			}
		}
	}
	else if( s_active == 1 && s_button )
	{
		const WideChar fixed = HotKeyManager::fixedKey( s_button->getName(), s_button->getCommandType(), s_scheme );
		const std::string name = s_button->getName().str();
		const Int slot = selectedSlot();
		changed = slot >= 0 && buttonChanged( object, slot, buttonKeys() );
		canChange = TRUE;
		if( s_capture == CAPTURE_BUTTON )
			note = TheGameText->fetch( command >= 0 ? "GUI:HotkeysPressKey" : "GUI:HotkeysPressLetter" );
		else if( slot >= 0 && offLayout( object, slot, buttonKeys() ) )
			note.format( TheGameText->fetch( "GUI:HotkeysOffLayout" ), s_layoutName.str(), buttonKeyText( object, slot, buttonKeys() ).str() );
		else if( changed )
		{
			const UnicodeString letter = command >= 0 ? UnicodeString() : letterText( gameKeyIn( object, slot ) );
			const UnicodeString key = command >= 0 ? chordOf( s_rows[ command ].binding )
				: letter.isEmpty() ? TheGameText->fetch( "GUI:HotkeysNone" ) : letter;
			note.format( TheGameText->fetch( "GUI:HotkeysGameKey" ), key.str() );
		}
		else if( command >= 0 )
			note.format( u"%s: %s.", commandName( s_rows[ command ] ).str(), chordOf( bindingOf( s_rows[ command ] ) ).str() );
		else if( fixed != 0 )
			note = TheGameText->fetch( "GUI:HotkeysFixed" );
		else if( s_launcherButtons.count( name ) )
			note = TheGameText->fetch( "GUI:HotkeysButtonMoved" );
	}
	else
		note = TheGameText->fetch( "GUI:HotkeysPick" );

	// a clash on the open bar is said whatever is selected, as the launcher says it under the bar
	if( s_capture == CAPTURE_NONE )
	{
		const std::map< KeyText, std::vector< UnicodeString > > clashes = barClashes( object );
		for( std::map< KeyText, std::vector< UnicodeString > >::const_iterator it = clashes.begin(); it != clashes.end(); ++it )
		{
			UnicodeString line;
			line.format( TheGameText->fetch( "GUI:HotkeysClash" ), it->first.c_str(), joined( it->second ).str() );
			if( !note.isEmpty() )
				note.concat( u" " );
			note.concat( line );
		}
	}
	GadgetStaticTextSetText( s_note, note );
	s_change->winEnable( canChange );
	s_clear->winEnable( canChange );
	s_default->winEnable( changed );
}

void refresh( void )
{
	fillCommands();
	fillButtons();
	mapKeys();
	updateNote();
}

/// The commands on the page or off it, list and keys both, so the bar's buttons can be worked on alone.
void showCommands( Bool shown )
{
	s_commandsShown = shown;
	s_capture = CAPTURE_NONE;
	s_commandList->winHide( !shown );
	if( !shown )
	{
		s_active = 1;
		s_commandRow = -1;
	}
	refresh();
}

/// The other scheme's keys on the page, this one's edits put aside until Accept or Back.
void showScheme( Int scheme )
{
	swapShown( s_scheme );
	s_scheme = scheme;
	swapShown( s_scheme );
	s_active = 0;
	s_commandRow = -1;
	s_button = NULL;
	s_capture = CAPTURE_NONE;
	refresh();
}

void startCapture( void )
{
	if( s_active == 0 && s_commandRow >= 0 )
		s_capture = CAPTURE_COMMAND;
	else if( s_active == 1 && s_button )
		s_capture = CAPTURE_BUTTON;
	else
		return;
	s_holdCandidate = NONE;
	// OptionsMenuParent has WIN_STATUS_NO_FOCUS so winSetFocus(s_parent) silently leaves focus on
	// the listbox, letting GadgetListBoxInput swallow letters (e.g. 'A') and arrows for navigation.
	// Move focus to the focusable root window (OptionsMenu.wnd:) which shares OptionsMenuInput.
	GameWindow *focusTarget = (s_parent && s_parent->winGetParent()) ? s_parent->winGetParent() : s_parent;
	if( focusTarget && BitTest( focusTarget->winGetStatus(), WIN_STATUS_NO_FOCUS ) )
		focusTarget = NULL;
	TheWindowManager->winSetFocus( focusTarget );
	refresh();
}

/// Whether the selection can go on a key.  A command takes any key the game names but Esc, and a hold a
/// modifier alone as well.  A button with a letter of its own takes a key that types one letter or
/// digit: the bar finds its button by the character the key types (HotKeyManager::nameOf).
Bool takesSelected( UnsignedByte scanCode )
{
	const Int command = selectedCommand();
	if( command < 0 )
		return s_active == 1 && s_button && KeyboardMap_cap( scanCode ) != 0
			&& !Hotkeys_letterKey( HotKeyManager::typedLetter( scanCode ) ).empty();
	if( modifierOf( scanCode ) != NONE )
		return s_rows[ command ].hold;
	return scanCode != KEY_ESC && !keyName( scanCode ).empty();
}

/// A bar button's letter as a Hotkeys_letterKey, in the block the game reads for its slot: the button's
/// own there before its bare one.
void setButtonLetter( const std::string& letter )
{
	const std::string name = s_button->getName().str();
	s_file.buttons[ Hotkeys_buttonBlock( s_file, s_launcherButtons, name, selectedSlot() ) ] = letter;
}

/// The selection onto a key with these modifiers; FALSE, with nothing changed, for a key it cannot
/// take.  A stroke with Ctrl or Alt is never a bar button's own (barHoldsKey), so that takes it bare.
Bool bindSelected( UnsignedByte scanCode, Int modifiers )
{
	if( !takesSelected( scanCode ) )
		return FALSE;
	const Int command = selectedCommand();
	if( command < 0 )
		setButtonLetter( Hotkeys_letterKey( HotKeyManager::typedLetter( scanCode ) ) );
	else if( modifierOf( scanCode ) != NONE )
		s_file.commands[ s_rows[ command ].id ] = HotkeyBinding( "", modifierName( modifierOf( scanCode ) ) );
	else
		s_file.commands[ s_rows[ command ].id ] = HotkeyBinding( keyName( scanCode ), modifierName( modifiers ) );
	s_capture = CAPTURE_NONE;
	refresh();
	return TRUE;
}

void clearSelected( void )
{
	const Int command = selectedCommand();
	if( command >= 0 )
		s_file.commands[ s_rows[ command ].id ] = HotkeyBinding();
	else
		setButtonLetter( std::string() );
	refresh();
}

/// The selection back to the game's own key.
void resetSelected( void )
{
	const Int command = selectedCommand();
	const Int slot = selectedSlot();
	if( command >= 0 )
		s_file.commands.erase( s_rows[ command ].id );
	else
		Hotkeys_resetButton( &s_file, s_button->getName().str(), slot,
			slot >= 0 ? Hotkeys_letterKey( gameKeyIn( selectedObject(), slot ) ) : std::string() );
	refresh();
}

/// A list's row as the selection; FALSE for a category's heading and for no row.
Bool selectRow( GameWindow *list, Int row )
{
	if( row < 0 )
		return FALSE;
	void *data = GadgetListBoxGetItemData( list, row, 0 );
	if( data == NULL )
		return FALSE;
	s_active = list == s_commandList ? 0 : 1;
	if( s_active == 0 )
		s_commandRow = (Int)(intptr_t)data - 1;
	else
		s_button = (const CommandButton *)data;
	return TRUE;
}

/// The selected row where it can be seen, for a selection made on the keyboard.
void scrollToSelected( void )
{
	GameWindow *list = s_active == 0 ? s_commandList : s_buttonList;
	Int selected = -1;
	GadgetListBoxGetSelected( list, &selected );
	const Int ROWS_ABOVE = 3;
	if( selected >= 0 && ( selected < GadgetListBoxGetTopVisibleEntry( list ) || selected >= GadgetListBoxGetBottomVisibleEntry( list ) ) )
		GadgetListBoxSetTopVisibleEntry( list, max( 0, selected - ROWS_ABOVE ) );
}

//-------------------------------------------------------------------------------------------------
// The drawn keyboard
//-------------------------------------------------------------------------------------------------

/// Ctrl, Alt and Shift as the board shows them and a drop takes them: the boxes ticked over it or the
/// player's own keys held.  A button with a letter of its own is carried over the bare keys.
Int shownModifiers( void )
{
	if( s_drag == DRAG_MOVING && selectedCommand() < 0 )
		return NONE;
	Int modifiers = modifiersIn( TheKeyboard->getModifierFlags() );
	for( Int each = 0; each < MODIFIER_COUNT; each++ )
		if( GadgetCheckBoxIsChecked( s_modifierBoxes[ each ] ) )
			modifiers |= MODIFIERS[ each ].bit;
	return modifiers;
}

/// The keyboard as the player's Windows layout has it now.
void readLayout( void )
{
	s_layoutId = KeyboardMap_layoutId();
	s_layoutName = KeyboardMap_layoutName();
	s_keys = KeyboardMap_keys( KeyboardMap_isIso(), &s_keyCount );
	s_caps.clear();
	for( Int each = 0; each < s_keyCount; each++ )
		s_caps[ s_keys[ each ].scanCode ] = drawnCap( s_keys[ each ].scanCode );
}

IRegion2D keyRegion( const KeyboardMapKey& key )
{
	Int x, y, w, h;
	s_keyboard->winGetScreenPosition( &x, &y );
	s_keyboard->winGetSize( &w, &h );
	const Int gap = UIStyle::px( 2.0f );
	IRegion2D r;
	r.lo.x = x + key.left * w / KEYBOARD_MAP_WIDTH;
	r.lo.y = y + key.top * h / KEYBOARD_MAP_HEIGHT;
	r.hi.x = x + ( key.left + key.width ) * w / KEYBOARD_MAP_WIDTH - gap;
	r.hi.y = y + ( key.top + key.height ) * h / KEYBOARD_MAP_HEIGHT - gap;
	return r;
}

/// The key under a point of the screen, an index into s_keys; -1 for none.
Int keyAt( const ICoord2D& at )
{
	for( Int each = 0; each < s_keyCount; each++ )
	{
		const IRegion2D r = keyRegion( s_keys[ each ] );
		if( at.x >= r.lo.x && at.x < r.hi.x && at.y >= r.lo.y && at.y < r.hi.y )
			return each;
	}
	return -1;
}

Bool importListOpen( void )
{
	return !GadgetComboBoxGetListBox( s_import )->winIsHidden();
}

/// The key under the mouse; -1 for none, and while the Import list hangs over the board.
Int hoveredKey( void )
{
	return importListOpen() ? -1 : keyAt( TheMouse->getMouseStatus()->pos );
}

/// What a key does with these modifiers held, NULL for nothing.  A modifier's own key is a hold's, the
/// same whatever is held.
const KeyUse *useOf( UnsignedByte scanCode, Int modifiers )
{
	const std::map< KeyChord, KeyUse >::const_iterator it =
		s_uses.find( KeyChord( scanCode, modifierOf( scanCode ) != NONE ? NONE : modifiers ) );
	return it == s_uses.end() ? NULL : &it->second;
}

Bool selectionOn( const KeyUse& use )
{
	const Int slot = selectedSlot();
	if( s_active == 0 )
	{
		for( size_t each = 0; each < use.slots.size(); each++ )
			if( s_commandRow >= 0 && placeCommand( use.slots[ each ] ) == s_commandRow )
				return TRUE;
		return std::find( use.commands.begin(), use.commands.end(), s_commandRow ) != use.commands.end();
	}
	return std::find( use.slots.begin(), use.slots.end(), slot ) != use.slots.end();
}

/// What is on a key as the selection: with `next` each click takes the following of several, without it
/// one already selected stays.  FALSE for a key with nothing on it.
Bool pickOn( const KeyUse *use, Bool next )
{
	if( use == NULL )
		return FALSE;
	const Int slots = (Int)use->slots.size(), count = slots + (Int)use->commands.size();
	const std::vector< Int >& own = s_active == 1 ? use->slots : use->commands;
	const std::vector< Int >::const_iterator found = std::find( own.begin(), own.end(), s_active == 1 ? selectedSlot() : s_commandRow );
	const Int current = found == own.end() ? -1 : (Int)( found - own.begin() ) + ( s_active == 1 ? 0 : slots );
	const Int picked = next ? ( current + 1 ) % count : max( current, 0 );
	s_active = picked < slots ? 1 : 0;
	if( s_active == 1 )
		s_button = selectedObject()->slots[ use->slots[ picked ] ];
	else
		s_commandRow = use->commands[ picked - slots ];
	return TRUE;
}

void endDrag( void )
{
	s_drag = DRAG_NONE;
	s_ghost->winHide( TRUE );
	TheWindowManager->winRelease( s_keyboard );
}

/// The mouse moved with the button down on a list or on the board: past a few pixels what it went down
/// on is carried, the board taking the mouse until it is let go.  TRUE while something is.
Bool carry( GameWindow *from, const ICoord2D& at )
{
	const Int still = UIStyle::px( 6.0f );
	if( s_drag == DRAG_PRESSED && ( abs( at.x - s_dragFrom.x ) > still || abs( at.y - s_dragFrom.y ) > still ) )
	{
		s_drag = DRAG_NONE;
		Bool picked = FALSE;
		if( from == s_keyboard )
		{
			const Int key = keyAt( s_dragFrom );
			picked = key >= 0 && pickOn( useOf( s_keys[ key ].scanCode, shownModifiers() ), FALSE );
		}
		else
		{
			Int row = -1, column = 0;
			GadgetListBoxGetEntryBasedOnXY( from, s_dragFrom.x, s_dragFrom.y, row, column );
			picked = selectRow( from, row );
		}
		if( picked )
		{
			s_drag = DRAG_MOVING;
			s_capture = CAPTURE_NONE;
			// the release goes to the board, so the list is told here that its press is over
			from->winClearStatus( WIN_STATUS_ACTIVE );
			TheWindowManager->winCapture( s_keyboard );
			s_ghost->winHide( FALSE );
			refresh();
		}
	}
	return s_drag == DRAG_MOVING;
}

ICoord2D pointOf( WindowMsgData packed )
{
	ICoord2D at;
	at.x = LOLONGTOSHORT( packed );
	at.y = HILONGTOSHORT( packed );
	return at;
}

/// EA's list box, whose rows can be dragged onto the keyboard.
WindowMsgHandledType listInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if( msg == GWM_LEFT_DOWN )
	{
		s_drag = DRAG_PRESSED;
		s_dragFrom = pointOf( mData1 );
	}
	else if( msg == GWM_LEFT_UP )
		s_drag = DRAG_NONE;
	else if( msg == GWM_LEFT_DRAG && carry( window, pointOf( mData1 ) ) )
		return MSG_HANDLED;
	return GadgetListBoxInput( window, msg, mData1, mData2 );
}

/// The board: a key waited for is taken by a click too, a click selects what is on a key, and a drag
/// from a key, or from a list, ends on another.  A click on Ctrl, Alt or Shift ticks its box.
WindowMsgHandledType keyboardInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	const ICoord2D at = pointOf( mData1 );
	const Int key = keyAt( at );
	if( msg == GWM_LEFT_DOWN )
	{
		if( s_capture != CAPTURE_NONE )
		{
			if( key >= 0 )
				bindSelected( s_keys[ key ].scanCode, shownModifiers() );
			return MSG_HANDLED;
		}
		s_drag = DRAG_PRESSED;
		s_dragFrom = at;
		TheWindowManager->winCapture( window );
		return MSG_HANDLED;
	}
	if( msg == GWM_LEFT_DRAG )
	{
		carry( window, at );
		return MSG_HANDLED;
	}
	if( msg != GWM_LEFT_UP )
		return MSG_IGNORED;

	const DragPhase phase = s_drag;
	const Int modifiers = shownModifiers();
	endDrag();
	if( key < 0 || phase == DRAG_NONE )
		return MSG_HANDLED;
	const UnsignedByte scanCode = s_keys[ key ].scanCode;
	if( phase == DRAG_MOVING )
	{
		bindSelected( scanCode, modifiers );
		scrollToSelected();
	}
	else if( modifierOf( scanCode ) != NONE )
	{
		for( Int each = 0; each < MODIFIER_COUNT; each++ )
			if( MODIFIERS[ each ].bit == modifierOf( scanCode ) )
				GadgetCheckBoxToggle( s_modifierBoxes[ each ] );
	}
	else if( pickOn( useOf( scanCode, modifiers ), TRUE ) )
	{
		refresh();
		scrollToSelected();
	}
	return MSG_HANDLED;
}

GameWindow *s_picked = NULL;
std::map< std::pair< GameFont *, KeyText >, DisplayString * > s_pickedTexts;
std::map< std::pair< Int, KeyText >, std::vector< UnicodeString > > s_keyLines;	///< a command's name broken for a key, by the key's width

DisplayString *pickedText( const UnicodeString &text, GameFont *font )
{
	const std::pair< GameFont *, KeyText > key( font, KeyText( text.str() ) );
	DisplayString *&s = s_pickedTexts[ key ];
	if( s == NULL )
	{
		s = TheDisplayStringManager->newDisplayString();
		s->setFont( font );
		s->setText( text );
	}
	return s;
}

Int pickedWidth( const UnicodeString &text, GameFont *font )
{
	return text.isEmpty() || font == NULL ? 0 : pickedText( text, font )->getWidth( -1 );
}

Int pickedDraw( const UnicodeString &text, GameFont *font, Int x, Int middle, Color color )
{
	if( text.isEmpty() || font == NULL )
		return 0;
	DisplayString *s = pickedText( text, font );
	Int w, h;
	s->getSize( &w, &h );
	s->draw( x, middle - h / 2, color, GameMakeColor( 0, 0, 0, 160 ) );
	return w;
}

void freePickedTexts( void )
{
	for( std::map< std::pair< GameFont *, KeyText >, DisplayString * >::iterator it = s_pickedTexts.begin(); it != s_pickedTexts.end(); ++it )
		TheDisplayStringManager->freeDisplayString( it->second );
	s_pickedTexts.clear();
	s_keyLines.clear();
}

/// A TextMeasure that keeps none of the many cuts wrapFitted tries.
Int measureOnce( const UnicodeString &text, void *font )
{
	DisplayString *words = TheDisplayStringManager->newDisplayString();
	words->setFont( (GameFont *)font );
	words->setText( text );
	const Int width = words->getWidth( -1 );
	TheDisplayStringManager->freeDisplayString( words );
	return width;
}

enum { LINES_ON_A_KEY = 2 };	///< of a command's name, under the cap

/// A command's name as its key wears it, without the "(hold)" the list adds.
const std::vector< UnicodeString >& keyLines( const UnicodeString &name, GameFont *font, Int widest )
{
	const KeyText text( name.str() );
	std::vector< UnicodeString >& lines = s_keyLines[ std::pair< Int, KeyText >( widest, text ) ];
	if( lines.empty() )
		UIStyle::wrapFitted( UnicodeString( text.substr( 0, text.find( u" (" ) ).c_str() ), widest, LINES_ON_A_KEY,
			TheGlobalData->m_textLanguage, measureOnce, font, lines );
	return lines;
}

void fillRegion( const IRegion2D &r, Color color )
{
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, color );
}

/// The dark ground a word at x needs to be read over a cameo.
void drawPlate( const UnicodeString& word, GameFont *font, Int x, Int middle )
{
	const Int pad = UIStyle::px( 4.0f );
	IRegion2D plate;
	plate.lo.x = x - pad;
	plate.hi.x = x + pickedWidth( word, font ) + pad;
	plate.lo.y = middle - font->height / 2 - UIStyle::px( 2.0f );
	plate.hi.y = middle + font->height / 2 + 1;
	fillRegion( plate, GameMakeColor( 0, 0, 0, 190 ) );
}

/// One key: its cap at the top left, under it the bar button's cameo or the command's name, and how
/// many more things it does at the top right.  Gold is the player's own, red a clash, a lit edge the
/// selection; while something is carried the keys that cannot take it go dark.
void drawKey( const KeyboardMapKey& key, Int modifiers, Bool hovered )
{
	const IRegion2D r = keyRegion( key );
	const Int modifier = modifierOf( key.scanCode );
	const KeyUse *use = useOf( key.scanCode, modifiers );
	const Bool usable = s_drag == DRAG_MOVING ? takesSelected( key.scanCode ) : modifier != NONE || !keyName( key.scanCode ).empty();
	const Bool lit = hovered && usable;
	fillRegion( r, lit ? UIStyle::withAlpha( UIStyle::EDGE_LIT, 90 ) : use ? UIStyle::withAlpha( UIStyle::EDGE, 80 ) : GameMakeColor( 0, 0, 0, 150 ) );

	GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	const Int inset = UIStyle::px( 4.0f );
	const Int capMiddle = r.lo.y + UIStyle::px( 2.0f ) + font->height / 2;
	const UnicodeString cap = UIStyle::fitText( s_caps[ key.scanCode ], font, r.hi.x - r.lo.x - 2 * inset );
	const Bool cameo = use && !use->slots.empty();
	if( cameo )
	{
		// the cameo in its own shape, 61 by 48 on the bar
		const Int cameoH = r.hi.y - r.lo.y - 2;
		const Int cameoW = min( r.hi.x - r.lo.x - 2, cameoH * 61 / 48 );
		const Int left = ( r.lo.x + r.hi.x - cameoW ) / 2;
		TheDisplay->drawImage( selectedObject()->slots[ use->slots[ 0 ] ]->getButtonImage(), left, r.lo.y + 1, left + cameoW, r.lo.y + 1 + cameoH );
		drawPlate( cap, font, r.lo.x + inset, capMiddle );
	}
	else if( use )
	{
		const std::vector< UnicodeString >& lines = keyLines( commandName( s_rows[ use->commands[ 0 ] ] ), font, r.hi.x - r.lo.x - 2 * inset );
		// the lines share what the cap leaves of a letter key's height, a little closer than the font's own
		const Int left = r.hi.y - UIStyle::px( 2.0f ) - ( capMiddle + font->height / 2 );
		const Int step = min( font->height, left / LINES_ON_A_KEY );
		for( size_t line = 0; line < lines.size(); line++ )
			pickedDraw( lines[ line ], font, r.lo.x + inset, capMiddle + (Int)( line + 1 ) * step, UIStyle::INK );
	}
	const Int more = use ? (Int)( use->slots.size() + use->commands.size() ) - 1 : 0;
	if( more > 0 )
	{
		UnicodeString count;
		count.format( u"+%d", more );
		const Int countX = r.hi.x - inset - pickedWidth( count, font );
		if( cameo )
			drawPlate( count, font, countX, capMiddle );
		pickedDraw( count, font, countX, capMiddle, use->clashing ? CLASH_COLOR : UIStyle::MUTED );
	}
	if( !usable )
		fillRegion( r, GameMakeColor( 0, 0, 0, 130 ) );
	pickedDraw( cap, font, r.lo.x + inset, capMiddle, !usable ? UIStyle::withAlpha( UIStyle::MUTED, 130 ) : use == NULL ? UIStyle::MUTED
		: use->clashing ? CLASH_COLOR : use->changed ? CHANGED_COLOR : UIStyle::ACTIVE );

	const Bool held = ( modifier & modifiers ) != 0;
	if( held || ( use && selectionOn( *use ) ) )
		TheDisplay->drawOpenRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, (Real)max( 1, UIStyle::px( 2.0f ) ), UIStyle::ACTIVE );
	else
		UIStyle::litEdge( r, lit ? UIStyle::EDGE_LIT : UIStyle::withAlpha( UIStyle::FRAME, 150 ) );
}

void drawKeyboard( GameWindow *window, WinInstanceData *instData )
{
	const Int modifiers = shownModifiers();
	const Int hovered = hoveredKey();
	for( Int each = 0; each < s_keyCount; each++ )
		drawKey( s_keys[ each ], modifiers, each == hovered );
}

/// Over the board's left: the Windows layout it is drawn in and the scheme whose keys are on it.
void drawLayoutLine( GameWindow *window, WinInstanceData *instData )
{
	Int x, y, w, h;
	window->winGetScreenPosition( &x, &y );
	window->winGetSize( &w, &h );
	GameFont *label = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	GameFont *body = UIStyle::menuFont( UIStyle::MENU_TEXT_BODY );
	AsciiString scheme;
	scheme.format( "GUI:HotkeyScheme%d", s_scheme );
	const struct { const char *key; UnicodeString words; } PARTS[] =
	{
		{ "GUI:HotkeysKeyboard", s_layoutName }, { "GUI:HotkeysScheme", TheGameText->fetch( scheme ) },
	};
	const Int middle = y + h / 2, right = x + w;
	for( Int part = 0; part < ARRAY_SIZE( PARTS ); part++ )
	{
		if( PARTS[ part ].words.isEmpty() )
			continue;
		x += UIStyle::drawTracked( UIStyle::capitals( TheGameText->fetch( PARTS[ part ].key ) ), label, x, middle - label->height / 2,
			UIStyle::MUTED, UIStyle::MENU_LABEL_TRACKING ) + UIStyle::px( 10.0f );
		x += pickedDraw( UIStyle::fitText( PARTS[ part ].words, body, right - x ), body, x, middle, UIStyle::INK ) + UIStyle::px( 32.0f );
	}
}

/// What is carried, under the mouse.
void drawGhost( GameWindow *window, WinInstanceData *instData )
{
	const ICoord2D at = TheMouse->getMouseStatus()->pos;
	if( s_active == 1 )
	{
		const Int halfW = UIStyle::px( 61.0f ) / 2, halfH = UIStyle::px( 48.0f ) / 2;
		TheDisplay->drawImage( s_button->getButtonImage(), at.x - halfW, at.y - halfH, at.x + halfW, at.y + halfH );
		return;
	}
	GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_BODY );
	const UnicodeString name = commandName( s_rows[ s_commandRow ] );
	const Int pad = UIStyle::px( 8.0f ), halfW = pickedWidth( name, font ) / 2;
	IRegion2D box;
	box.lo.x = at.x - halfW - pad;
	box.hi.x = at.x + halfW + pad;
	box.lo.y = at.y - font->height / 2 - pad / 2;
	box.hi.y = at.y + font->height / 2 + pad / 2;
	fillRegion( box, GameMakeColor( 0, 0, 0, 220 ) );
	UIStyle::litEdge( box, UIStyle::EDGE_LIT );
	pickedDraw( name, font, box.lo.x + pad, at.y, UIStyle::INK );
}

/// Everything a chord does, by name.
std::vector< UnicodeString > namesOn( const KeyUse& use )
{
	std::vector< UnicodeString > names;
	for( size_t each = 0; each < use.slots.size(); each++ )
		names.push_back( buttonName( selectedObject()->slots[ use.slots[ each ] ] ) );
	for( size_t each = 0; each < use.commands.size(); each++ )
		names.push_back( commandName( s_rows[ use.commands[ each ] ] ) );
	return names;
}

/// The key under the mouse, or what is picked, beside the bar's list (menu package 8): its key large in
/// a box with a cyan edge, its name, and ALSO ON THIS KEY with every other binding of that key, so a
/// clash shows before it is played.
void drawPicked( GameWindow *window, WinInstanceData *instData )
{
	Int x, y, w, h;
	window->winGetScreenPosition( &x, &y );
	window->winGetSize( &w, &h );
	const Real scale = UIStyle::boardFit( TheDisplay->getWidth(), TheDisplay->getHeight() ).scale;
	const Int unit = max( 1, REAL_TO_INT_FLOOR( 4.0f * scale + 0.5f ) );	// 4 px at 1080
	GameFont *label = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	GameFont *body = UIStyle::menuFont( UIStyle::MENU_TEXT_BODY );
	GameFont *figure = UIStyle::menuFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE );

	UnicodeString name, key;
	std::vector< UnicodeString > others;
	Bool clashing = TRUE;	// the selection's others are only ever clashes
	const Int hovered = s_drag == DRAG_NONE ? hoveredKey() : -1;
	const Int modifiers = shownModifiers();
	const KeyUse *use = hovered >= 0 ? useOf( s_keys[ hovered ].scanCode, modifiers ) : NULL;
	if( use )
	{
		const UnsignedByte scanCode = s_keys[ hovered ].scanCode;
		others = namesOn( *use );
		name = others.front();
		others.erase( others.begin() );
		key = modifierOf( scanCode ) != NONE ? s_caps[ scanCode ] : chordOf( HotkeyBinding( keyName( scanCode ), modifierName( modifiers ) ) );
		clashing = use->clashing;
	}
	else if( s_active == 0 && s_commandRow >= 0 && s_commandRow < (Int)s_rows.size() )
	{
		const HotkeyCommandRow& row = s_rows[ s_commandRow ];
		name = commandName( row );
		key = chordOf( bindingOf( row ) );
		others = sameChord( row );
	}
	else if( s_active == 1 && s_button )
	{
		const BarObject *object = selectedObject();
		name = buttonName( s_button );
		if( object )
		{
			const std::map< std::string, WideChar > keys = buttonKeys();
			for( Int slot = 0; slot < BAR_SLOTS; slot++ )
				if( object->slots[ slot ] == s_button )
					key = buttonKeyText( object, slot, keys );
			const std::map< KeyText, std::vector< UnicodeString > > clashes = barClashes( object );
			std::map< KeyText, std::vector< UnicodeString > >::const_iterator it = clashes.find( key.str() );
			if( it != clashes.end() )
				for( size_t each = 0; each < it->second.size(); each++ )
					if( it->second[ each ].compare( name ) != 0 )
						others.push_back( it->second[ each ] );
		}
		if( key.isEmpty() )
			key = TheGameText->fetch( "GUI:HotkeysNone" );
	}
	if( name.isEmpty() )
		return;

	// the key in its box: 40 high, as wide as its word asks
	const Int boxTop = y, boxH = 10 * unit;
	const Int kw = pickedWidth( key, figure );
	const Int keyW = max( boxH, kw + 6 * unit );
	TheDisplay->drawFillRect( x, boxTop, keyW, boxH, GameMakeColor( 0, 0, 0, 200 ) );
	IRegion2D box;
	box.lo.x = x;
	box.lo.y = boxTop;
	box.hi.x = x + keyW;
	box.hi.y = boxTop + boxH;
	UIStyle::litEdge( box, UIStyle::EDGE_LIT );
	pickedDraw( key, figure, x + ( keyW - kw ) / 2, boxTop + boxH / 2, others.empty() || !clashing ? UIStyle::INK : CLASH_COLOR );
	pickedDraw( UIStyle::fitText( name, body, w - keyW - 4 * unit ), body, x + keyW + 4 * unit, boxTop + boxH / 2, UIStyle::INK );

	if( others.empty() )
		return;
	const Int listTop = boxTop + boxH + 4 * unit;
	UIStyle::drawTracked( UIStyle::capitals( TheGameText->fetch( "GUI:HotkeysAlsoOnKey" ) ), label, x, listTop, UIStyle::MUTED, UIStyle::MENU_LABEL_TRACKING );
	Int line = listTop + 5 * unit + 3 * unit;
	for( size_t each = 0; each < others.size() && line + 3 * unit <= y + h; each++, line += 6 * unit )
		pickedDraw( UIStyle::fitText( others[ each ], body, w ), body, x, line, clashing ? CLASH_COLOR : UIStyle::INK );
}

//-------------------------------------------------------------------------------------------------
// Export and import
//-------------------------------------------------------------------------------------------------

/// A file of HotkeyProfiles beside the player's keys, or with no name the folder itself.
AsciiString profilePath( const std::string& name )
{
	AsciiString path = TheGlobalData->getPath_UserData();
	path.concat( "HotkeyProfiles\\" );
	path.concat( name.c_str() );
	return path;
}

/// The folder's files into the Import list when they are not the ones it shows.
void readProfiles( void )
{
	s_profilesReadMs = Clock_Milliseconds();
	FilenameList files;
	TheFileSystem->getFileListInDirectory( profilePath( "" ), "*.ini", files, FALSE );
	std::vector< std::string > names;
	for( FilenameListIter it = files.begin(); it != files.end(); ++it )
		names.push_back( it->reverseFind( '\\' ) + 1 );
	if( names == s_profiles )
		return;
	s_profiles.swap( names );
	s_filling = TRUE;
	GadgetComboBoxReset( s_import );
	for( size_t each = 0; each < s_profiles.size(); each++ )
		GadgetComboBoxAddEntry( s_import, wide( s_profiles[ each ] ), TEXT_COLOR );
	GadgetComboBoxSetText( s_import, TheGameText->fetch( "GUI:HotkeysImport" ) );
	s_import->winEnable( !s_profiles.empty() );
	s_filling = FALSE;
}

void noteFile( const char *label, const std::string& name )
{
	UnicodeString note;
	note.format( TheGameText->fetch( label ), wide( name ).str() );
	GadgetStaticTextSetText( s_note, note );
}

/// The shown scheme's keys, unsaved changes included, into a file named after the scheme and the day.
void exportKeys( void )
{
	const time_t now = time( NULL );
	char day[ 16 ];
	strftime( day, sizeof( day ), "%Y-%m-%d", localtime( &now ) );
	TheFileSystem->createDirectory( profilePath( "" ) );
	const std::string base = std::string( s_scheme == HOTKEY_SCHEME_GRID ? "Key Grid " : "Classic " ) + day;
	std::string name = base + ".ini";
	for( Int copy = 2; TheFileSystem->doesFileExist( profilePath( name ).str() ); copy++ )
		name = base + " (" + std::to_string( copy ) + ").ini";

	const std::string text = Hotkeys_exportText( s_file, s_rows, s_scheme );
	FILE *file = zh_fopen( profilePath( name ).str(), "wb" );
	const Bool wrote = file != NULL && fwrite( text.data(), 1, text.size(), file ) == text.size();
	if( file == NULL || fclose( file ) != 0 || !wrote )
	{
		noteFile( "GUI:HotkeysExportFailed", name );
		return;
	}
	readProfiles();
	noteFile( "GUI:HotkeysExported", name );
}

/// A profile in place of the keys of the scheme it names, or of the shown one where it names none; like
/// every change here, written on Accept.
void importKeys( const std::string& name )
{
	const Int LARGEST_KEYS_FILE = 256 * 1024;
	File *file = TheFileSystem->openFile( profilePath( name ).str(), File::READ | File::BINARY );
	const Bool readable = file != NULL && file->size() <= LARGEST_KEYS_FILE;
	if( file )
		file->close();
	const std::string text = readable ? readText( profilePath( name ).str() ) : std::string();
	const Int named = Hotkeys_exportScheme( text );
	const Int scheme = named >= 0 ? named : s_scheme;
	SchemeKeys& stash = s_stash[ scheme ];
	const HotkeysFile keys = Hotkeys_import( text, scheme == s_scheme ? s_rows : stash.rows );
	if( named < 0 && keys.commands.empty() && keys.buttons.empty() )
	{
		noteFile( "GUI:HotkeysNoKeysIn", name );
		return;
	}
	( scheme == s_scheme ? s_file : stash.file ) = keys;
	( scheme == s_scheme ? s_launcherCommands : stash.launcherCommands ).clear();
	( scheme == s_scheme ? s_launcherButtons : stash.launcherButtons ).clear();
	refresh();
	AsciiString imported;
	imported.format( "GUI:HotkeysImported%d", scheme );
	noteFile( imported.str(), name );
}

void openProfileFolder( void )
{
	const AsciiString folder = profilePath( "" );
	TheFileSystem->createDirectory( folder );
#if defined(_WIN32)
	ShellExecuteA( NULL, "open", folder.str(), NULL, NULL, SW_SHOWNORMAL );
#else
	std::string url = std::string( "file://" ) + folder.str();
	std::replace( url.begin(), url.end(), '\\', '/' );
	if( TheOnlineOpenURLHook )
		TheOnlineOpenURLHook( url.c_str() );
#endif
}

}	// namespace

//-------------------------------------------------------------------------------------------------
void OptionsHotkeysInit( void )
{
	s_parent = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:OptionsMenuParent" ) );
	s_commandList = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ListboxHotkeyCommands" ) );
	s_factionCombo = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ComboBoxHotkeyFaction" ) );
	s_objectCombo = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ComboBoxHotkeyObject" ) );
	s_buttonList = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ListboxHotkeyButtons" ) );
	s_note = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:HotkeyNote" ) );
	s_change = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ButtonHotkeyChange" ) );
	s_clear = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ButtonHotkeyClear" ) );
	s_default = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ButtonHotkeyDefault" ) );
	s_schemeCombo = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ComboBoxHudLayout" ) );
	freePickedTexts();
	s_picked = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:HotkeyPicked" ) );
	if( s_picked )
	{
		s_picked->winClearStatus( WIN_STATUS_SEE_THRU );
		s_picked->winSetDrawFunc( drawPicked );
	}
	s_import = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ComboBoxHotkeyImport" ) );
	s_export = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ButtonHotkeyExport" ) );
	s_folder = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ButtonHotkeyFolder" ) );
	for( Int each = 0; each < MODIFIER_COUNT; each++ )
	{
		s_modifierBoxes[ each ] = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( MODIFIERS[ each ].box ) );
		GadgetCheckBoxSetText( s_modifierBoxes[ each ], capText( MODIFIERS[ each ].left ) );
		GadgetCheckBoxSetChecked( s_modifierBoxes[ each ], FALSE );
	}
	s_keyboard = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:HotkeyKeyboard" ) );
	s_layoutLine = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:HotkeyLayout" ) );
	s_ghost = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:HotkeyGhost" ) );
	const struct { GameWindow *window; GameWinDrawFunc draw; } DRAWN[] =
	{
		{ s_keyboard, drawKeyboard }, { s_layoutLine, drawLayoutLine }, { s_ghost, drawGhost },
	};
	for( Int each = 0; each < ARRAY_SIZE( DRAWN ); each++ )
	{
		DRAWN[ each ].window->winClearStatus( WIN_STATUS_SEE_THRU );
		DRAWN[ each ].window->winSetDrawFunc( DRAWN[ each ].draw );
	}
	s_keyboard->winSetInputFunc( keyboardInput );
	s_commandList->winSetInputFunc( listInput );
	s_buttonList->winSetInputFunc( listInput );
	s_drag = DRAG_NONE;
	readLayout();

	AsciiString commandMap;
	commandMap.format( "Data\\%s\\CommandMap.ini", GetRegistryLanguage().str() );
	const std::string commandMapText = readText( commandMap.str() );
	for( Int scheme = 0; scheme < HOTKEY_SCHEME_COUNT; scheme++ )
	{
		loadShown( scheme, commandMapText );
		swapShown( scheme );
	}
	// the scheme of the layout the combo shows and of the Grid Keys box, which fillCatalogWidgets has just
	// put there
	s_openScheme = TheGlobalData->m_hotkeyScheme;
	s_openGridKeys = TheGlobalData->m_gridKeys;
	s_gridCheck = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:CheckGridKeys" ) );
	s_scheme = shownScheme();
	swapShown( s_scheme );
	s_active = 0;
	s_commandRow = -1;
	s_button = NULL;
	s_capture = CAPTURE_NONE;

	findBars();
	s_filling = TRUE;
	GadgetComboBoxReset( s_factionCombo );
	for( size_t each = 0; each < s_factions.size(); each++ )
		GadgetComboBoxAddEntry( s_factionCombo, s_factions[ each ].name, TEXT_COLOR );
	GadgetComboBoxSetSelectedPos( s_factionCombo, 0 );
	GadgetComboBoxSetText( s_import, TheGameText->fetch( "GUI:HotkeysImport" ) );
	s_import->winEnable( FALSE );
	s_filling = FALSE;
	s_profiles.clear();
	readProfiles();
	fillObjects();
	s_showCommands = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:CheckHotkeyCommands" ) );
	GadgetCheckBoxSetChecked( s_showCommands, s_commandsShown );
	showCommands( s_commandsShown );
}

//-------------------------------------------------------------------------------------------------
/** The board follows a switch of the Windows layout, and the Import list a file dropped in its folder. */
//-------------------------------------------------------------------------------------------------
void OptionsHotkeysUpdate( void )
{
	const UnsignedInt PROFILES_EVERY_MS = 1000;
	if( s_commandList == NULL || s_commandList->winGetParent()->winIsHidden() )
		return;
	if( KeyboardMap_layoutId() != s_layoutId )
	{
		readLayout();
		refresh();
	}
	if( Clock_Milliseconds() - s_profilesReadMs >= PROFILES_EVERY_MS && !importListOpen() )
		readProfiles();
}

//-------------------------------------------------------------------------------------------------
Bool OptionsHotkeysSystem( UnsignedInt msg, GameWindow *control, WindowMsgData row )
{
	if( s_commandList == NULL || s_filling )
		return FALSE;
	// the layout combo and the Grid Keys box are the catalog's, so the menu goes on with them after the
	// page follows.  Picking Key Grid ticks Grid Keys and picking another layout clears it (the owner's,
	// 2026-11-27); the player may still change the box after
	if( control != NULL && ( control == s_schemeCombo || ( control == s_gridCheck && s_gridCheck != NULL ) ) )
	{
		if( control == s_schemeCombo && msg == GCM_SELECTED && s_gridCheck != NULL )
			GadgetCheckBoxSetChecked( s_gridCheck, shownLayout() == HUD_LAYOUT_GRID );
		if( shownScheme() != s_scheme )
			showScheme( shownScheme() );
		return FALSE;
	}
	// a modifier's box is read as the board draws, and a key being waited for can still be clicked with it
	for( Int each = 0; each < MODIFIER_COUNT; each++ )
		if( control != NULL && control == s_modifierBoxes[ each ] )
			return TRUE;
	if( control != NULL && control == s_showCommands )
	{
		showCommands( GadgetCheckBoxIsChecked( s_showCommands ) );
		return TRUE;
	}
	const Bool ours = control == s_commandList || control == s_buttonList || control == s_factionCombo
		|| control == s_objectCombo || control == s_change || control == s_clear || control == s_default
		|| control == s_import || control == s_export || control == s_folder;
	if( !ours )
		return FALSE;
	// a press anywhere on the page lets go of a key being waited for
	const Bool wasWaiting = s_capture != CAPTURE_NONE;
	s_capture = CAPTURE_NONE;

	if( msg == GCM_SELECTED )
	{
		if( control == s_import )
		{
			Int picked = -1;
			GadgetComboBoxGetSelectedPos( s_import, &picked );
			if( picked >= 0 && picked < (Int)s_profiles.size() )
				importKeys( s_profiles[ picked ] );
			// the list is filled afresh at the next look, which puts its own word back in the box
			s_profiles.clear();
			return TRUE;
		}
		if( control == s_factionCombo )
			fillObjects();
		else
		{
			s_button = NULL;
			fillButtons();
		}
	}
	else if( msg == GLM_SELECTED || msg == GLM_DOUBLE_CLICKED )
	{
		if( !selectRow( control, (Int)row ) )
			return TRUE;
		if( msg == GLM_DOUBLE_CLICKED )
		{
			startCapture();
			return TRUE;
		}
	}
	else if( msg == GBM_SELECTED )
	{
		if( control == s_change && !wasWaiting )
		{
			startCapture();
			return TRUE;
		}
		if( control == s_clear )
			clearSelected();
		else if( control == s_default )
			resetSelected();
		else if( control == s_export )
		{
			refresh();
			exportKeys();
			return TRUE;
		}
		else if( control == s_folder )
			openProfileFolder();
	}
	refresh();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool OptionsHotkeysKey( UnsignedByte key, Int state )
{
	const Bool down = BitTest( state, KEY_STATE_DOWN );
	if( s_capture == CAPTURE_NONE )
	{
		if( s_drag != DRAG_MOVING || key != KEY_ESC )
			return FALSE;
		if( !down )
			endDrag();
		return TRUE;
	}
	if( key == KEY_ESC )
	{
		if( !down )
		{
			s_capture = CAPTURE_NONE;
			refresh();
		}
		return TRUE;
	}
	if( BitTest( state, KEY_STATE_AUTOREPEAT ) )
		return TRUE;
	const Int modifier = modifierOf( key );
	if( modifier != NONE )
	{
		// a modifier let go with no key between is a hold alone; any other command waits on for its key
		if( down )
			s_holdCandidate = s_holdCandidate == NONE ? modifier : HOLD_SPOILT;
		else if( s_holdCandidate == modifier )
			bindSelected( key, NONE );
		// Alt+Shift, which switches the Windows layout, is no hold; with both let go the next press starts afresh
		if( !down && modifiersIn( state ) == NONE )
			s_holdCandidate = NONE;
		return TRUE;
	}
	if( down && !bindSelected( key, modifiersIn( state ) ) )
		s_holdCandidate = HOLD_SPOILT;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void OptionsHotkeysSave( void )
{
	if( s_commandList == NULL )
		return;
	s_commandList = NULL;
	// every scheme into the stash, the shown one included
	swapShown( s_scheme );
	Bool wrote = FALSE;
	for( Int scheme = 0; scheme < HOTKEY_SCHEME_COUNT; scheme++ )
	{
		const SchemeKeys& keys = s_stash[ scheme ];
		const std::string text = Hotkeys_format( keys.file, keys.rows );
		// a page looked at and left alone writes nothing, so a file never written stays unwritten
		if( text == Hotkeys_format( Hotkeys_parse( keys.fileText, keys.rows ), keys.rows ) )
			continue;
		const AsciiString path = hotkeysPath( scheme );
		FILE *file = zh_fopen( path.str(), "wb" );
		if( file == NULL )
		{
			DEBUG_LOG(( "HOTKEYS: %s could not be written\n", path.str() ));
			continue;
		}
		fwrite( text.data(), 1, text.size(), file );
		fclose( file );
		DEBUG_LOG(( "HOTKEYS: wrote %s from the options menu\n", path.str() ));
		wrote = TRUE;
	}
	// saveOptions has put the layout's scheme in force by now (set_m_hudLayout, set_m_gridKeys); Grid
	// Keys on another layout changes no scheme, only the bar's letters
	if( wrote || TheGlobalData->m_hotkeyScheme != s_openScheme || TheGlobalData->m_gridKeys != s_openGridKeys )
		HotKeyManager::reloadKeys();
}

//-------------------------------------------------------------------------------------------------
void OptionsHotkeysClose( void )
{
	if( s_drag != DRAG_NONE )
		endDrag();
	s_commandList = NULL;
	s_capture = CAPTURE_NONE;
	s_picked = NULL;
	freePickedTexts();
}
