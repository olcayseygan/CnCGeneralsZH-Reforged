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
// The options menu's Hotkeys page: what the launcher's Hotkeys page does, inside the game.  Every
// command on the left with its chord, and on the right the command bar of one building or unit,
// picked by general and object, with each button's letter.  A double click, Enter or Change waits for
// the key; Esc lets go.  The page edits the keyboard scheme of the layout the HudLayout combo shows
// and the Grid Keys box (hotkeySchemeFor), Classic in Hotkeys.ini, Key Grid in HotkeysGrid.ini
// (HotkeyScheme_fileName); picking the other layout puts this scheme's edits aside and shows the other's.  Nothing is written until Accept, which writes
// each scheme's file that changed, in the user data folder in the launcher's own format
// (Hotkeys_format in HotKey.cpp), and reads every key again, so a key changed from Esc > Options in a
// match counts from the next press.  The bars are found the way
// the launcher finds them (hotkeys.js, loadHotbars): from each playable general's starting building
// and unit through every build button, in the engine's own templates instead of the INI text.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "zhio.h"

#include <map>
#include <utility>
#include <vector>

#include "Common/FileSystem.h"
#include "Common/file.h"
#include "Common/GlobalData.h"
#include "Common/OptionsCatalog.h"
#include "Common/PlayerTemplate.h"
#include "Common/Registry.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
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
#include "GameClient/MetaEvent.h"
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
std::string s_holdCandidate;	///< a hold's capture: the modifier pressed alone so far, "-" once anything else was
Bool s_filling = FALSE;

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

UnicodeString chordOf( const HotkeyBinding& binding )
{
	const std::string text = Hotkeys_chordText( binding );
	return text.empty() ? TheGameText->fetch( "GUI:HotkeysNone" ) : wide( text );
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
			keys[ name.str() ] = it->second.empty() ? 0 : (WideChar)it->second[ 0 ];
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

/// A button's letter in a bar's slot as text; empty for none.
UnicodeString buttonKeyText( const BarObject *object, Int slot, const std::map< std::string, WideChar >& keys )
{
	return letterText( slotKey( object, slot, keys ) );
}

/// The key a bar's slot has without the player's own blocks for its button.
WideChar gameKeyIn( const BarObject *object, Int slot )
{
	return slotKey( object, slot, buttonKeys( object->slots[ slot ] ) );
}

/// Whether the player's blocks change a bar slot's key, his slot block or his bare one.
Bool buttonChanged( const BarObject *object, Int slot, const std::map< std::string, WideChar >& keys )
{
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
		if( !s_rows[ each ].barOnly && s_rows[ each ].id != row.id && Hotkeys_canClash( row.id, s_rows[ each ].id )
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
			if( row.barOnly || strcmp( known ? own : "MISC", ORDER[ category ] ) != 0 )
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
			if( (Int)each == s_commandRow )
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
	GadgetListBoxReset( s_buttonList );
	const BarObject *object = selectedObject();
	if( object == NULL )
	{
		s_filling = FALSE;
		return;
	}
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
			waiting ? HEADING_COLOR : clashes.count( key.str() ) ? CLASH_COLOR : key.isEmpty() ? QUIET_COLOR : TEXT_COLOR, at, 2 );
		GadgetListBoxSetItemData( s_buttonList, const_cast< CommandButton * >( button ), at, 0 );
		if( button == s_button )
			selectedRow = at;
	}
	if( selectedRow >= 0 )
		GadgetListBoxSetSelected( s_buttonList, selectedRow );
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
			note = TheGameText->fetch( "GUI:HotkeysPressLetter" );
		else if( changed )
		{
			const UnicodeString key = letterText( gameKeyIn( object, slot ) );
			note.format( TheGameText->fetch( "GUI:HotkeysGameKey" ), key.isEmpty() ? TheGameText->fetch( "GUI:HotkeysNone" ).str() : key.str() );
		}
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
	// which scheme's keys these are comes first, the combo that picks it being on another page
	AsciiString schemeLabel;
	schemeLabel.format( "GUI:HotkeyScheme%d", s_scheme );
	UnicodeString shown;
	shown.format( TheGameText->fetch( "GUI:HotkeysEditingScheme" ), TheGameText->fetch( schemeLabel ).str() );
	if( !note.isEmpty() )
	{
		shown.concat( u" " );
		shown.concat( note );
	}
	GadgetStaticTextSetText( s_note, shown );
	s_change->winEnable( canChange );
	s_clear->winEnable( canChange );
	s_default->winEnable( changed );
}

void refresh( void )
{
	fillCommands();
	fillButtons();
	updateNote();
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
	s_holdCandidate.clear();
	// OptionsMenuParent has WIN_STATUS_NO_FOCUS so winSetFocus(s_parent) silently leaves focus on
	// the listbox, letting GadgetListBoxInput swallow letters (e.g. 'A') and arrows for navigation.
	// Move focus to the focusable root window (OptionsMenu.wnd:) which shares OptionsMenuInput.
	GameWindow *focusTarget = (s_parent && s_parent->winGetParent()) ? s_parent->winGetParent() : s_parent;
	if( focusTarget && BitTest( focusTarget->winGetStatus(), WIN_STATUS_NO_FOCUS ) )
		focusTarget = NULL;
	TheWindowManager->winSetFocus( focusTarget );
	refresh();
}

void setCommand( const std::string& id, const HotkeyBinding *binding )
{
	if( binding )
		s_file.commands[ id ] = *binding;
	else
		s_file.commands.erase( id );
}

/// Change to `binding`, or with NULL back to the game's own, whatever is selected.
void applySelected( const HotkeyBinding *binding, Bool backToGame )
{
	if( s_active == 0 && s_commandRow >= 0 )
		setCommand( s_rows[ s_commandRow ].id, backToGame ? NULL : binding );
	else if( s_active == 1 && s_button )
	{
		// the block the game reads for this slot, the button's own there before its bare one
		const std::string name = s_button->getName().str();
		const Int slot = selectedSlot();
		if( backToGame )
		{
			const WideChar game = slot >= 0 ? gameKeyIn( selectedObject(), slot ) : 0;
			Hotkeys_resetButton( &s_file, name, slot, game != 0 ? std::string( 1, (char)game ) : std::string() );
		}
		else
			s_file.buttons[ Hotkeys_buttonBlock( s_file, s_launcherButtons, name, slot ) ] = binding->key.size() == 5 ? binding->key.substr( 4 ) : std::string();
	}
	s_capture = CAPTURE_NONE;
	refresh();
}

std::string keyName( UnsignedByte key )
{
	for( const LookupListRec *rec = KeyNames; rec->name != NULL; ++rec )
		if( rec->value == (Int)key && Hotkeys_isKeyName( rec->name ) )
			return rec->name;
	return std::string();
}

const char *modifierName( Bool ctrl, Bool alt, Bool shift )
{
	static const char *const NAMES[ 8 ] = { "NONE", "CTRL", "ALT", "CTRL_ALT", "SHIFT", "SHIFT_CTRL", "SHIFT_ALT", "SHIFT_ALT_CTRL" };
	return NAMES[ ( ctrl ? 1 : 0 ) | ( alt ? 2 : 0 ) | ( shift ? 4 : 0 ) ];
}

GameWindow *s_picked = NULL;
std::map< std::pair< GameFont *, KeyText >, DisplayString * > s_pickedTexts;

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
}

/// What is picked, under the bar's three keys (menu package 8): PICKED, its key large in a box with
/// a cyan edge, its name, and ALSO ON THIS KEY with every other binding of that key, so a clash shows
/// before it is played.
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
	if( s_active == 0 && s_commandRow >= 0 && s_commandRow < (Int)s_rows.size() )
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

	UIStyle::drawTracked( UIStyle::capitals( TheGameText->fetch( "GUI:HotkeysPicked" ) ), label, x, y, UIStyle::MUTED, UIStyle::MENU_LABEL_TRACKING );
	// the key in its box: 40 high, as wide as its word asks
	const Int boxTop = y + 6 * unit, boxH = 10 * unit;
	const Int kw = pickedWidth( key, figure );
	const Int keyW = max( boxH, kw + 6 * unit );
	TheDisplay->drawFillRect( x, boxTop, keyW, boxH, GameMakeColor( 0, 0, 0, 200 ) );
	IRegion2D box;
	box.lo.x = x;
	box.lo.y = boxTop;
	box.hi.x = x + keyW;
	box.hi.y = boxTop + boxH;
	UIStyle::litEdge( box, UIStyle::EDGE_LIT );
	pickedDraw( key, figure, x + ( keyW - kw ) / 2, boxTop + boxH / 2, others.empty() ? UIStyle::INK : CLASH_COLOR );
	pickedDraw( UIStyle::fitText( name, body, w - keyW - 4 * unit ), body, x + keyW + 4 * unit, boxTop + boxH / 2, UIStyle::INK );

	if( others.empty() )
		return;
	const Int listTop = boxTop + boxH + 4 * unit;
	UIStyle::drawTracked( UIStyle::capitals( TheGameText->fetch( "GUI:HotkeysAlsoOnKey" ) ), label, x, listTop, UIStyle::MUTED, UIStyle::MENU_LABEL_TRACKING );
	Int line = listTop + 5 * unit + 3 * unit;
	for( size_t each = 0; each < others.size() && line + 3 * unit <= y + h; each++, line += 6 * unit )
		pickedDraw( UIStyle::fitText( others[ each ], body, w ), body, x, line, CLASH_COLOR );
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
	s_filling = FALSE;
	fillObjects();
	refresh();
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
	const Bool ours = control == s_commandList || control == s_buttonList || control == s_factionCombo
		|| control == s_objectCombo || control == s_change || control == s_clear || control == s_default;
	if( !ours )
		return FALSE;
	// a press anywhere on the page lets go of a key being waited for
	const Bool wasWaiting = s_capture != CAPTURE_NONE;
	s_capture = CAPTURE_NONE;

	if( msg == GCM_SELECTED )
	{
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
		if( (Int)row < 0 )
			return TRUE;
		if( control == s_commandList )
		{
			const Int index = (Int)(intptr_t)GadgetListBoxGetItemData( s_commandList, (Int)row, 0 ) - 1;
			if( index < 0 )
				return TRUE;	// a category's heading
			s_active = 0;
			s_commandRow = index;
		}
		else
		{
			s_active = 1;
			s_button = (const CommandButton *)GadgetListBoxGetItemData( s_buttonList, (Int)row, 0 );
		}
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
		{
			const HotkeyBinding none;
			applySelected( &none, FALSE );
			return TRUE;
		}
		if( control == s_default )
		{
			applySelected( NULL, TRUE );
			return TRUE;
		}
	}
	refresh();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool OptionsHotkeysKey( UnsignedByte key, Int state )
{
	if( s_capture == CAPTURE_NONE )
		return FALSE;
	const Bool down = BitTest( state, KEY_STATE_DOWN );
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
	const Bool ctrl = BitTest( state, KEY_STATE_CONTROL ), alt = BitTest( state, KEY_STATE_ALT ), shift = BitTest( state, KEY_STATE_SHIFT );
	const Bool ctrlKey = key == KEY_LCTRL || key == KEY_RCTRL, altKey = key == KEY_LALT || key == KEY_RALT;
	const Bool shiftKey = key == KEY_LSHIFT || key == KEY_RSHIFT;
	const Bool hold = s_capture == CAPTURE_COMMAND && s_rows[ s_commandRow ].hold;

	if( hold )
	{
		// a modifier let go with no key between is the hold alone
		const char *alone = ctrlKey ? "CTRL" : altKey ? "ALT" : shiftKey ? "SHIFT" : NULL;
		if( alone )
		{
			if( down )
				s_holdCandidate = s_holdCandidate.empty() ? std::string( alone ) : std::string( "-" );
			else if( s_holdCandidate == alone )
			{
				const HotkeyBinding binding( "", alone );
				applySelected( &binding, FALSE );
			}
			return TRUE;
		}
		const std::string name = keyName( key );
		if( down && !name.empty() )
		{
			const HotkeyBinding binding( name, modifierName( ctrl, alt, shift ) );
			applySelected( &binding, FALSE );
		}
		else if( down )
			s_holdCandidate = "-";
		return TRUE;
	}
	if( !down || ctrlKey || altKey || shiftKey )
		return TRUE;
	const std::string name = keyName( key );
	if( name.empty() )
		return TRUE;
	if( s_capture == CAPTURE_BUTTON )
	{
		// a button takes a key that types one letter or digit, bare: the bar finds its button by the
		// character the key types (HotKeyManager::nameOf), and a stroke with Ctrl or Alt is the
		// command map's (barHoldsKey). A digit on a showing button takes the stroke from that team key
		if( name.size() == 5 && isalnum( (unsigned char)name[ 4 ] ) )
		{
			const HotkeyBinding letter( name, "NONE" );
			applySelected( &letter, FALSE );
		}
		return TRUE;
	}
	const HotkeyBinding chord( name, modifierName( ctrl, alt, shift ) );
	applySelected( &chord, FALSE );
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
	s_commandList = NULL;
	s_capture = CAPTURE_NONE;
	s_picked = NULL;
	freePickedTexts();
}
