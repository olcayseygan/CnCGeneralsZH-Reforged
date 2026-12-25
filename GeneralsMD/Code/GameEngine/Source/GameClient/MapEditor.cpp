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

// FILE: MapEditor.cpp ////////////////////////////////////////////////////////////////////////////
//
// The in-game map editor (MapEditor.h).  Its map runs as a single player game, which gives nobody a
// base, and the logic is paused on its second frame.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/MapEditor.h"

#include "Compression.h"

#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/LocalFileSystem.h"
#include "Common/MapEditDocument.h"
#include "Common/MapObject.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomMapGenerator.h"
#include "Common/RandomValue.h"
#include "Common/Recorder.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameConsole.h"
#include "GameClient/GameText.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Keyboard.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/UIStyle.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"

#include <ctype.h>
#include <math.h>
#include <string>
#include <vector>

namespace
{

const char *const WORKING_FOLDER = "MapEditor";
const char *const WORKING_NAME = "working";
/// what belongs to a map beside the .map itself, copied with it (MapUtil.cpp, MAP_RULES_FILES)
const char *const MAP_COMPANIONS[] = { "map.ini", "solo.ini", "map.str" };
const Int NEW_MAP_CELLS = 200;
const Int LARGEST_MAP_BYTES = 256 * 1024 * 1024;		///< a packed file's own claim is not trusted past this
const UnsignedInt FIRST_EDIT_FRAME = 2;							///< the map's own opening view has landed
const Int SIZE_STEP = 10;														///< cells a click of - or +
const Int SIZE_STEP_FAST = 50;											///< with Shift
const Real WHEEL_STEP = 80.0f;											///< world units a notch flies along the look
const Real OPENING_TILT = -50.0f * PI / 180.0f;
const Real OPENING_HEIGHT = 1.1f;										///< of the map's longer side: most of it in view
const Real OPENING_HIGHEST = 4000.0f;

enum Action
{
	ACTION_WIDTH_LESS, ACTION_WIDTH_MORE, ACTION_LENGTH_LESS, ACTION_LENGTH_MORE, ACTION_APPLY_SIZE,
	ACTION_REMOVE_START, ACTION_SAVE, ACTION_EXIT,
	ACTION_START		///< the first start's tile; the others follow
};

/// a button as the last picture drew it, which is what a click is held against
struct Button
{
	IRegion2D box;
	Int action;
};

struct Pose
{
	Coord3D eye;
	Real heading, tilt;
};

struct Editor
{
	MapEditDocument document;
	AsciiString savePath;							///< the player's own map this one saves over; empty until it has one
	AsciiString sourcePath;						///< the map whose companions go along; empty for a new map
	AsciiString name;
	Bool isLoaded;										///< a map has been opened and not left
	Bool isHeld;											///< its game is up, revealed, paused and flown over
	Bool isChanged;
	Bool isBackedUp;									///< savePath as it was found has its .bak
	Bool isLeaving;										///< Exit was clicked once over unsaved changes
	Bool isResized;
	Int cellsX, cellsY;								///< what the panel asks for, until Apply
	Int selectedStart;
	Bool hasPose;
	Pose pose;
	UnsignedInt keys;									///< View::FreeCameraKeys held
	UnicodeString note;								///< what the last save did
	std::vector<Button> buttons;			///< empty until the first picture
	IRegion2D panel;									///< set with the buttons

	Editor( void ) : isLoaded( FALSE ), isHeld( FALSE ), isChanged( FALSE ), isBackedUp( FALSE ), isLeaving( FALSE ), isResized( FALSE ),
		cellsX( 0 ), cellsY( 0 ), selectedStart( 0 ), hasPose( FALSE ), keys( 0 ) { }
};

Editor theEditor;
AsciiString theStartupMap;

//-------------------------------------------------------------------------------------------------
// Files.
//-------------------------------------------------------------------------------------------------

AsciiString mapPathIn( const AsciiString &folder, const AsciiString &name )
{
	AsciiString path;
	path.format( "%s\\%s\\%s.map", folder.str(), name.str(), name.str() );
	return path;
}

AsciiString workingFolder( void )
{
	AsciiString folder = TheGlobalData->getPath_UserData();
	folder.concat( WORKING_FOLDER );
	return folder;
}

AsciiString workingPath( void ) { return mapPathIn( workingFolder(), WORKING_NAME ); }

Bool readFile( const AsciiString &path, std::vector<char> &bytesOut )
{
	File *file = TheFileSystem->openFile( path.str(), File::READ | File::BINARY );
	if( file == NULL )
		return FALSE;
	const Int size = file->size();
	bytesOut.resize( max( size, 0 ) );
	const Bool isRead = size > 0 && file->read( &bytesOut[ 0 ], size ) == size;
	file->close();
	return isRead;
}

Bool writeFile( const AsciiString &path, const std::vector<char> &bytes )
{
	File *file = TheFileSystem->openFile( path.str(), File::WRITE | File::CREATE | File::TRUNCATE | File::BINARY );
	if( file == NULL )
		return FALSE;
	const Int size = (Int)bytes.size();
	const Bool isWritten = file->write( &bytes[ 0 ], size ) == size;
	file->close();
	return isWritten;
}

Bool readMap( const AsciiString &path, MapEditDocument &documentOut )
{
	std::vector<char> packed;
	if( !readFile( path, packed ) )
		return FALSE;
	const Int packedSize = (Int)packed.size();
	if( !CompressionManager::isDataCompressed( &packed[ 0 ], packedSize ) )
		return documentOut.load( packed );
	const Int size = CompressionManager::getUncompressedSize( &packed[ 0 ], packedSize );
	if( size <= 0 || size > LARGEST_MAP_BYTES )
		return FALSE;
	std::vector<char> bytes( size );
	return CompressionManager::decompressData( &packed[ 0 ], packedSize, &bytes[ 0 ], size ) == size && documentOut.load( bytes );
}

/// the map's own rules and words beside its copy, and none left there from a map before it
void copyCompanions( const AsciiString &from, const AsciiString &to )
{
	if( from.compareNoCase( to ) == 0 )
		return;
	for( Int i = 0; i < (Int)ARRAY_SIZE( MAP_COMPANIONS ); ++i )
	{
		const AsciiString target = FileSystem::mapFolderFile( to, MAP_COMPANIONS[ i ] );
		std::vector<char> bytes;
		if( from.isNotEmpty() && readFile( FileSystem::mapFolderFile( from, MAP_COMPANIONS[ i ] ), bytes ) )
			writeFile( target, bytes );
		else if( TheLocalFileSystem->doesFileExist( target.str() ) )
			TheLocalFileSystem->deleteFile( target.str() );
	}
}

/// a name in the player's maps that nothing there has yet: "Name", "Name 2", "Name 3"
AsciiString freeMapName( const AsciiString &wanted )
{
	AsciiString name = wanted;
	for( Int number = 2; TheLocalFileSystem->doesFileExist( mapPathIn( TheMapCache->getUserMapDir(), name ).str() ); ++number )
		name.format( "%s %d", wanted.str(), number );
	return name;
}

AsciiString leafName( const AsciiString &mapPath )
{
	const char *slash = mapPath.reverseFind( '\\' );
	AsciiString leaf = slash ? slash + 1 : mapPath.str();
	for( Int i = (Int)strlen( ".map" ); i > 0; --i )
		leaf.removeLastChar();
	return leaf;
}

/// the map cache keeps its paths in small letters: "alpine assault" as "Alpine Assault"
AsciiString headlineCase( const AsciiString &name )
{
	std::string cased( name.str() );
	for( size_t i = 0; i < cased.size(); ++i )
		if( i == 0 || cased[ i - 1 ] == ' ' )
			cased[ i ] = (char)toupper( (UnsignedByte)cased[ i ] );
	return AsciiString( cased.c_str() );
}

//-------------------------------------------------------------------------------------------------
// Coming, reloading and going.
//-------------------------------------------------------------------------------------------------

/// end whatever game stands behind the editor, the menus' own included, without its score screen
void leaveGame( void )
{
	if( !TheGameLogic->isInGame() )
		return;
	if( TheRecorder && TheRecorder->getMode() == RECORDERMODETYPE_RECORD )
		TheRecorder->stopRecording();
	TheGameLogic->setGamePaused( FALSE );
	TheGameLogic->clearGameData( FALSE );
	TheGameEngine->setQuitting( FALSE );
}

/// the document as it stands, on screen
Bool showDocument( void )
{
	std::vector<char> bytes;
	theEditor.document.save( bytes );
	const AsciiString folder = workingFolder();
	TheFileSystem->createDirectory( folder );
	AsciiString mapFolder;
	mapFolder.format( "%s\\%s", folder.str(), WORKING_NAME );
	TheFileSystem->createDirectory( mapFolder );
	if( !writeFile( workingPath(), bytes ) )
		return FALSE;
	copyCompanions( theEditor.sourcePath, workingPath() );

	leaveGame();
	theEditor.isHeld = FALSE;
	theEditor.keys = 0;
	theEditor.buttons.clear();
	TheWritableGlobalData->m_pendingFile = workingPath();
	GameMessage *start = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
	start->appendIntegerArgument( GAME_SINGLE_PLAYER );
	start->appendIntegerArgument( DIFFICULTY_NORMAL );
	start->appendIntegerArgument( 0 );
	GameEngine_appendNewGameRates( start, TheGlobalData->m_missionGameSpeedPercent );
	InitRandom( 0 );
	return TRUE;
}

void leaveEditor( void )
{
	leaveGame();
	theEditor = Editor();
	TheShell->showShell();
}

/// over the south edge, looking north and down on the middle
Pose openingPose( void )
{
	Region3D map;
	TheTerrainLogic->getExtent( &map );
	Pose pose;
	pose.eye.x = ( map.lo.x + map.hi.x ) * 0.5f;
	const Real middleY = ( map.lo.y + map.hi.y ) * 0.5f;
	pose.eye.z = min( max( map.width(), map.height() ) * OPENING_HEIGHT, OPENING_HIGHEST );
	pose.eye.y = middleY + pose.eye.z / tan( OPENING_TILT );
	pose.heading = PI * 0.5f;
	pose.tilt = OPENING_TILT;
	return pose;
}

//-------------------------------------------------------------------------------------------------
// What the panel's buttons do.
//-------------------------------------------------------------------------------------------------

void applySize( void )
{
	Coord2D shift;
	if( !theEditor.document.resize( theEditor.cellsX, theEditor.cellsY, &shift ) )
		return;
	TheTacticalView->getFreeCameraPose( &theEditor.pose.eye, &theEditor.pose.heading, &theEditor.pose.tilt );
	theEditor.pose.eye.x += shift.x;
	theEditor.pose.eye.y += shift.y;
	theEditor.hasPose = TRUE;
	theEditor.isChanged = theEditor.isResized = TRUE;
	if( !showDocument() )
		theEditor.note = TheGameText->fetch( "GUI:MapEditNotSaved" );
}

/** Into the player's own maps.  A map of his is written over, its first state kept once as .bak; any
	* other gets a folder of its own.  The bytes go to a file beside it first, so a full disk or a crash
	* costs the new save and never the old map. */
Bool saveMap( void )
{
	const AsciiString userMaps = TheMapCache->getUserMapDir();
	const Bool isNew = theEditor.savePath.isEmpty();
	const AsciiString name = isNew ? freeMapName( theEditor.name ) : theEditor.name;
	const AsciiString path = isNew ? mapPathIn( userMaps, name ) : theEditor.savePath;
	if( isNew )
	{
		theEditor.document.clearDisplayName();
		AsciiString folder;
		folder.format( "%s\\%s", userMaps.str(), name.str() );
		TheFileSystem->createDirectory( userMaps );
		TheFileSystem->createDirectory( folder );
	}

	std::vector<char> bytes;
	theEditor.document.save( bytes );
	AsciiString written = path, backup = path;
	written.concat( ".tmp" );
	backup.concat( ".bak" );
	if( !writeFile( written, bytes ) )
		return FALSE;
	if( !isNew && !theEditor.isBackedUp && !TheLocalFileSystem->copyFile( path.str(), backup.str(), FALSE ) )
		return FALSE;
	if( !TheLocalFileSystem->moveFileReplacing( written.str(), path.str() ) )
		return FALSE;

	if( isNew )
	{
		copyCompanions( theEditor.sourcePath, path );
		// the picture still shows the map while its size does
		std::vector<char> picture;
		AsciiString pictureLeaf = leafName( theEditor.sourcePath.isEmpty() ? path : theEditor.sourcePath );
		pictureLeaf.concat( ".tga" );
		AsciiString pictureCopy = name;
		pictureCopy.concat( ".tga" );
		if( !theEditor.isResized && theEditor.sourcePath.isNotEmpty()
				&& readFile( FileSystem::mapFolderFile( theEditor.sourcePath, pictureLeaf.str() ), picture ) )
			writeFile( FileSystem::mapFolderFile( path, pictureCopy.str() ), picture );
	}
	theEditor.isBackedUp = TRUE;
	theEditor.savePath = theEditor.sourcePath = path;
	theEditor.name = name;
	theEditor.isChanged = FALSE;

	// the cache tells a changed map by its size alone, and a moved start leaves that as it was
	AsciiString key = path;
	key.toLower();
	TheMapCache->erase( key );
	TheMapCache->updateCache();
	return TRUE;
}

void changeSize( Int &cells, Int direction )
{
	const Int step = TheKeyboard && TheKeyboard->isShift() ? SIZE_STEP_FAST : SIZE_STEP;
	cells = min( max( cells + direction * step, (Int)MapEditDocument::MIN_CELLS ), (Int)MapEditDocument::MAX_CELLS );
}

void press( Int action )
{
	const Bool wasLeaving = theEditor.isLeaving;
	theEditor.isLeaving = FALSE;
	switch( action )
	{
		case ACTION_WIDTH_LESS: changeSize( theEditor.cellsX, -1 ); break;
		case ACTION_WIDTH_MORE: changeSize( theEditor.cellsX, 1 ); break;
		case ACTION_LENGTH_LESS: changeSize( theEditor.cellsY, -1 ); break;
		case ACTION_LENGTH_MORE: changeSize( theEditor.cellsY, 1 ); break;
		case ACTION_APPLY_SIZE: applySize(); break;
		case ACTION_REMOVE_START:
			if( theEditor.document.removeStart( theEditor.selectedStart ) )
				theEditor.isChanged = TRUE;
			break;
		case ACTION_SAVE:
			if( saveMap() )
			{
				UnicodeString name;
				name.translate( theEditor.name );
				theEditor.note.format( TheGameText->fetch( "GUI:MapEditSaved" ), name.str() );
			}
			else
				theEditor.note = TheGameText->fetch( "GUI:MapEditNotSaved" );
			break;
		case ACTION_EXIT:
			if( wasLeaving || !theEditor.isChanged )
				leaveEditor();
			else
				theEditor.isLeaving = TRUE;
			break;
		default: theEditor.selectedStart = action - ACTION_START; break;
	}
}

void placeStart( const ICoord2D &pixel )
{
	Coord3D ground;
	if( !TheTacticalView->screenToTerrain( &pixel, &ground ) )
		return;
	Coord2D at;
	at.x = ground.x;
	at.y = ground.y;
	const Bool isNew = theEditor.selectedStart == (Int)theEditor.document.getStarts().size();
	if( !theEditor.document.setStart( theEditor.selectedStart, at ) )
		return;
	theEditor.isChanged = TRUE;
	theEditor.isLeaving = FALSE;
	// a new map's starts are laid one click after the other
	if( isNew && theEditor.selectedStart + 1 < MapEditDocument::MAX_STARTS )
		theEditor.selectedStart++;
}

//-------------------------------------------------------------------------------------------------
// The picture.  ponytail: every string is made and freed each picture, as the photo mode's bar does.
//-------------------------------------------------------------------------------------------------

class Words
{
public:
	Words( const UnicodeString &text, Int size, Bool bold = FALSE ) : m_string( TheDisplayStringManager->newDisplayString() )
	{
		m_string->setFont( UIStyle::menuFont( size, bold ) );
		m_string->setText( text );
		m_string->getSize( &m_width, &m_height );
	}
	~Words( void ) { TheDisplayStringManager->freeDisplayString( m_string ); }

	DisplayString *get( void ) { return m_string; }
	void draw( Int x, Int middle, Color color ) { m_string->draw( x, middle - m_height / 2, color, UIStyle::SHADOW ); }
	void drawCentred( const IRegion2D &box, Color color )
	{
		draw( ( box.lo.x + box.hi.x - m_width ) / 2, ( box.lo.y + box.hi.y ) / 2, color );
	}

private:
	Words( const Words & );
	Words &operator=( const Words & );

	DisplayString *m_string;
	Int m_width, m_height;
};

/// the panel in pixels at 1080, UIStyle::px each
enum
{
	PANEL_LEFT = 24, PANEL_TOP = 24, PANEL_WIDTH = 304, PANEL_PAD = 16, PANEL_INNER = PANEL_WIDTH - 2 * PANEL_PAD,
	ROW = 40, ROW_GAP = 8, SECTION_GAP = 18, STEP_KEY = 40, STEPPER = 168, START_COLUMNS = 4, MARKER = 34
};

IRegion2D boxAt( Int x, Int y, Int width, Int height )
{
	IRegion2D box;
	box.lo.x = UIStyle::px( (Real)x );
	box.lo.y = UIStyle::px( (Real)y );
	box.hi.x = UIStyle::px( (Real)( x + width ) );
	box.hi.y = UIStyle::px( (Real)( y + height ) );
	return box;
}

Bool isInside( const IRegion2D &box, const ICoord2D &at )
{
	return at.x >= box.lo.x && at.x < box.hi.x && at.y >= box.lo.y && at.y < box.hi.y;
}

void addButton( const IRegion2D &box, Int action )
{
	Button button;
	button.box = box;
	button.action = action;
	theEditor.buttons.push_back( button );
}

void drawKey( const IRegion2D &box, const UnicodeString &label, Int action, Bool enabled, Bool primary = FALSE )
{
	Words words( label, UIStyle::MENU_TEXT_KEY, TRUE );
	const Bool isUnder = isInside( box, TheMouse->getMouseStatus()->pos );
	UIStyle::menuKey( box, words.get(), !enabled ? UIStyle::KEY_DISABLED : isUnder ? UIStyle::KEY_HOVER : UIStyle::KEY_NORMAL, primary );
	if( enabled )
		addButton( box, action );
}

UnicodeString numberText( Int number )
{
	UnicodeString text;
	text.format( u"%d", number );
	return text;
}

void drawSizeRow( const char *label, Int cells, Int less, Int y )
{
	const Int right = PANEL_LEFT + PANEL_WIDTH - PANEL_PAD, left = right - STEPPER;
	const IRegion2D row = boxAt( PANEL_LEFT + PANEL_PAD, y, PANEL_INNER, ROW );
	Words name( TheGameText->fetch( label ), UIStyle::MENU_TEXT_BODY );
	name.draw( row.lo.x, ( row.lo.y + row.hi.y ) / 2, UIStyle::MUTED );
	drawKey( boxAt( left, y, STEP_KEY, ROW ), UnicodeString( u"-" ), less, cells > MapEditDocument::MIN_CELLS );
	drawKey( boxAt( right - STEP_KEY, y, STEP_KEY, ROW ), UnicodeString( u"+" ), less + 1, cells < MapEditDocument::MAX_CELLS );
	Words value( numberText( cells ), UIStyle::MENU_TEXT_KEY, TRUE );
	value.drawCentred( boxAt( left + STEP_KEY, y, STEPPER - 2 * STEP_KEY, ROW ), UIStyle::INK );
}

/// one tile a seat: laid ones lit, the next to lay plain, the ones past it off
void drawStartTiles( Int y )
{
	const Int count = (Int)theEditor.document.getStarts().size();
	const Int width = ( PANEL_INNER - ( START_COLUMNS - 1 ) * ROW_GAP ) / START_COLUMNS;
	for( Int start = 0; start < MapEditDocument::MAX_STARTS; ++start )
	{
		const IRegion2D box = boxAt( PANEL_LEFT + PANEL_PAD + start % START_COLUMNS * ( width + ROW_GAP ),
			y + start / START_COLUMNS * ( ROW + ROW_GAP ), width, ROW );
		Words number( numberText( start + 1 ), UIStyle::MENU_TEXT_KEY, TRUE );
		const Bool isSelected = start == theEditor.selectedStart;
		TheDisplay->drawFillRect( box.lo.x, box.lo.y, box.width(), box.height(), start < count ? UIStyle::withAlpha( UIStyle::EDGE, 110 ) : UIStyle::CARD );
		const Bool isHovered = start <= count && isInside( box, TheMouse->getMouseStatus()->pos );
		TheDisplay->drawOpenRect( box.lo.x, box.lo.y, box.width(), box.height(), isSelected ? 2.0f : 1.0f,
			isSelected ? UIStyle::ACTIVE : isHovered ? UIStyle::EDGE_LIT : start <= count ? UIStyle::EDGE : UIStyle::FRAME );
		number.drawCentred( box, isSelected ? UIStyle::ACTIVE : start <= count ? UIStyle::INK : UIStyle::MUTED );
		if( start <= count )
			addButton( box, ACTION_START + start );
	}
}

void drawPanel( void )
{
	const Int startCount = (Int)theEditor.document.getStarts().size();
	const Int left = PANEL_LEFT + PANEL_PAD, half = ( PANEL_INNER - ROW_GAP ) / 2;
	const Int titleY = PANEL_TOP + PANEL_PAD, nameY = titleY + ROW - ROW_GAP;
	const Int sizeY = nameY + ROW + ROW_GAP, applyY = sizeY + 2 * ( ROW + ROW_GAP );
	const Int startsY = applyY + ROW + SECTION_GAP, tilesY = startsY + ROW - ROW_GAP;
	const Int removeY = tilesY + 2 * ( ROW + ROW_GAP ), saveY = removeY + ROW + SECTION_GAP;
	const Int noteY = saveY + ROW + ROW_GAP;
	const Bool hasNote = !theEditor.note.isEmpty();
	const IRegion2D panel = boxAt( PANEL_LEFT, PANEL_TOP, PANEL_WIDTH, ( hasNote ? noteY + ROW : saveY + ROW + PANEL_PAD ) - PANEL_TOP );
	theEditor.panel = panel;
	TheDisplay->drawFillRect( panel.lo.x, panel.lo.y, panel.width(), panel.height(), UIStyle::PANEL );
	TheDisplay->drawOpenRect( panel.lo.x, panel.lo.y, panel.width(), panel.height(), 1.0f, UIStyle::FRAME );

	const Int innerWidth = UIStyle::px( (Real)PANEL_INNER );
	Words title( TheGameText->fetch( "GUI:MapEditor" ), UIStyle::MENU_TEXT_KEY, TRUE );
	title.draw( UIStyle::px( (Real)left ), UIStyle::px( titleY + ROW * 0.3f ), UIStyle::ACTIVE );
	UnicodeString mapName;
	mapName.translate( theEditor.name );
	if( theEditor.isChanged )
		mapName.concat( u" *" );
	Words name( UIStyle::fitName( mapName, UIStyle::menuFont( UIStyle::MENU_TEXT_BODY ), innerWidth ), UIStyle::MENU_TEXT_BODY );
	name.draw( UIStyle::px( (Real)left ), UIStyle::px( nameY + ROW * 0.4f ), UIStyle::INK );

	drawSizeRow( "GUI:MapEditWidth", theEditor.cellsX, ACTION_WIDTH_LESS, sizeY );
	drawSizeRow( "GUI:MapEditLength", theEditor.cellsY, ACTION_LENGTH_LESS, sizeY + ROW + ROW_GAP );
	const Bool isAsked = theEditor.cellsX != theEditor.document.getCellsX() || theEditor.cellsY != theEditor.document.getCellsY();
	drawKey( boxAt( left, applyY, PANEL_INNER, ROW ), TheGameText->fetch( "GUI:MapEditApply" ), ACTION_APPLY_SIZE, isAsked, isAsked );

	Words starts( TheGameText->fetch( "GUI:MapEditStarts" ), UIStyle::MENU_TEXT_BODY );
	starts.draw( UIStyle::px( (Real)left ), UIStyle::px( startsY + ROW * 0.35f ), UIStyle::MUTED );
	drawStartTiles( tilesY );
	drawKey( boxAt( left, removeY, PANEL_INNER, ROW ), TheGameText->fetch( "GUI:MapEditRemove" ), ACTION_REMOVE_START, theEditor.selectedStart < startCount );

	drawKey( boxAt( left, saveY, half, ROW ), TheGameText->fetch( "GUI:Save" ), ACTION_SAVE, theEditor.isChanged || theEditor.savePath.isEmpty() );
	drawKey( boxAt( left + half + ROW_GAP, saveY, half, ROW ), TheGameText->fetch( theEditor.isLeaving ? "GUI:MapEditDiscard" : "GUI:MapEditExit" ),
		ACTION_EXIT, TRUE );
	if( hasNote )
	{
		Words note( UIStyle::fitName( theEditor.note, UIStyle::menuFont( UIStyle::MENU_TEXT_HINT ), innerWidth ), UIStyle::MENU_TEXT_HINT );
		note.draw( UIStyle::px( (Real)left ), UIStyle::px( noteY + ROW * 0.35f ), UIStyle::ACTIVE );
	}
}

/// a line along the ground, in pieces so it follows the hills and drops only where it leaves the view
void drawGroundLine( const Coord2D &from, const Coord2D &to, Color color )
{
	static const Real PIECE = 100.0f;
	static const Real LIFT = 3.0f;
	const Real dx = to.x - from.x, dy = to.y - from.y;
	const Int pieces = max( 1, (Int)( sqrt( dx * dx + dy * dy ) / PIECE ) );
	ICoord2D last;
	Bool hasLast = FALSE;
	for( Int i = 0; i <= pieces; ++i )
	{
		Coord3D at;
		at.x = from.x + dx * i / pieces;
		at.y = from.y + dy * i / pieces;
		at.z = TheTerrainLogic->getGroundHeight( at.x, at.y ) + LIFT;
		ICoord2D pixel;
		const Bool isSeen = TheTacticalView->worldToScreen( &at, &pixel );
		if( isSeen && hasLast )
			TheDisplay->drawLine( last.x, last.y, pixel.x, pixel.y, 2.0f, color );
		last = pixel;
		hasLast = isSeen;
	}
}

/// the ground a match plays on
void drawOutline( void )
{
	const Real right = theEditor.document.getCellsX() * MAP_XY_FACTOR, top = theEditor.document.getCellsY() * MAP_XY_FACTOR;
	const Coord2D corners[] = { { 0.0f, 0.0f }, { right, 0.0f }, { right, top }, { 0.0f, top } };
	const Int count = (Int)ARRAY_SIZE( corners );
	for( Int i = 0; i < count; ++i )
		drawGroundLine( corners[ i ], corners[ ( i + 1 ) % count ], UIStyle::EDGE_LIT );
}

void drawStarts( void )
{
	const std::vector<Coord2D> &starts = theEditor.document.getStarts();
	const Int size = UIStyle::px( MARKER );
	for( size_t i = 0; i < starts.size(); ++i )
	{
		Coord3D at;
		at.x = starts[ i ].x;
		at.y = starts[ i ].y;
		at.z = TheTerrainLogic->getGroundHeight( at.x, at.y );
		ICoord2D foot;
		if( !TheTacticalView->worldToScreen( &at, &foot ) )
			continue;
		const Color color = (Int)i == theEditor.selectedStart ? UIStyle::ACTIVE : UIStyle::EDGE_LIT;
		IRegion2D box;
		box.lo.x = foot.x - size / 2;
		box.lo.y = foot.y - 2 * size;
		box.hi.x = box.lo.x + size;
		box.hi.y = box.lo.y + size;
		TheDisplay->drawLine( foot.x, box.hi.y, foot.x, foot.y, 2.0f, color );
		TheDisplay->drawFillRect( box.lo.x, box.lo.y, size, size, UIStyle::PANEL );
		TheDisplay->drawOpenRect( box.lo.x, box.lo.y, size, size, 2.0f, color );
		Words number( numberText( (Int)i + 1 ), UIStyle::MENU_TEXT_KEY, TRUE );
		number.drawCentred( box, color );
	}
}

/// the button under a click; the panel lies over the markers, so it is asked first
Bool pressButton( const ICoord2D &at )
{
	for( size_t i = 0; i < theEditor.buttons.size(); ++i )
		if( isInside( theEditor.buttons[ i ].box, at ) )
		{
			press( theEditor.buttons[ i ].action );
			return TRUE;
		}
	// no button there, but the panel's own ground is not the map's
	return !theEditor.buttons.empty() && isInside( theEditor.panel, at );
}

void translateKey( UnsignedByte key, Bool isDown )
{
	UnsignedInt bit = 0;
	switch( key )
	{
		case KEY_W: case KEY_UP: bit = View::FREECAM_FORWARD; break;
		case KEY_S: case KEY_DOWN: bit = View::FREECAM_BACK; break;
		case KEY_A: case KEY_LEFT: bit = View::FREECAM_LEFT; break;
		case KEY_D: case KEY_RIGHT: bit = View::FREECAM_RIGHT; break;
		case KEY_R: case KEY_PGUP: bit = View::FREECAM_UP; break;
		case KEY_F: case KEY_PGDN: bit = View::FREECAM_DOWN; break;
		default: return;
	}
	theEditor.keys = isDown ? theEditor.keys | bit : theEditor.keys & ~bit;
	TheTacticalView->setFreeCameraKeys( theEditor.keys );
}

void flyAlongLook( Real distance )
{
	Pose pose;
	TheTacticalView->getFreeCameraPose( &pose.eye, &pose.heading, &pose.tilt );
	pose.eye.x += distance * cos( pose.tilt ) * cos( pose.heading );
	pose.eye.y += distance * cos( pose.tilt ) * sin( pose.heading );
	pose.eye.z += distance * sin( pose.tilt );
	TheTacticalView->setFreeCameraPose( &pose.eye, pose.heading, pose.tilt );
}

}	// namespace

//-------------------------------------------------------------------------------------------------
Bool MapEditor_open( const AsciiString &mapName )
{
	Editor opened;
	if( mapName.isEmpty() )
	{
		if( !opened.document.createFlat( NEW_MAP_CELLS, NEW_MAP_CELLS ) )
			return FALSE;
		opened.name = freeMapName( "New Map" );
	}
	else
	{
		if( !readMap( mapName, opened.document ) )
			return FALSE;
		opened.sourcePath = mapName;
		opened.name = headlineCase( leafName( mapName ) );
		// a generated map's name is its recipe, and its file is thrown away with the next one
		if( isGeneratedMapPath( mapName ) )
			opened.name = "Random Map";
		else if( mapName.startsWithNoCase( TheMapCache->getUserMapDir() ) )
			opened.savePath = mapName;
		else
			opened.name.concat( " Edit" );
	}
	opened.isLoaded = TRUE;
	opened.cellsX = opened.document.getCellsX();
	opened.cellsY = opened.document.getCellsY();
	opened.selectedStart = min( (Int)opened.document.getStarts().size(), MapEditDocument::MAX_STARTS - 1 );
	theEditor = opened;
	if( showDocument() )
		return TRUE;
	theEditor = Editor();
	return FALSE;
}

void MapEditor_setStartup( const AsciiString &mapName )
{
	theStartupMap = mapName;
}

void MapEditor_openStartup( void )
{
	if( theStartupMap.isEmpty() )
		return;
	const AsciiString map = theStartupMap.compareNoCase( "new" ) == 0 ? AsciiString::TheEmptyString : theStartupMap;
	const Bool isOpened = MapEditor_open( map );
	DEBUG_LOG(( "-mapedit %s: %s\n", theStartupMap.str(), isOpened ? "opened" : "cannot be edited" ));
	theStartupMap.clear();
}

Bool MapEditor_isOpen( void )
{
	return theEditor.isLoaded && theEditor.isHeld && TheGameLogic->isInGame() && TheGlobalData->m_mapName.compareNoCase( workingPath() ) == 0;
}

void MapEditor_update( void )
{
	if( !theEditor.isLoaded || !TheGameLogic->isInGame() || TheGlobalData->m_mapName.compareNoCase( workingPath() ) != 0 )
		return;
	if( theEditor.isHeld )
	{
		// a key let go while the console has the keyboard would otherwise stay held
		if( theEditor.keys != 0 && TheGameConsole && TheGameConsole->isOpen() )
		{
			theEditor.keys = 0;
			TheTacticalView->setFreeCameraKeys( 0 );
		}
		return;
	}
	if( TheGameLogic->getFrame() < FIRST_EDIT_FRAME )
		return;
	ThePartitionManager->revealMapForPlayerPermanently( ThePlayerList->getLocalPlayer()->getPlayerIndex() );
	if( !theEditor.hasPose )
		theEditor.pose = openingPose();
	TheTacticalView->setFreeCamera( TRUE );
	TheTacticalView->setFreeCameraPointer( TRUE );
	TheTacticalView->setFreeCameraPose( &theEditor.pose.eye, theEditor.pose.heading, theEditor.pose.tilt );
	TheGameLogic->setGamePaused( TRUE );
	theEditor.isHeld = TRUE;
	DEBUG_LOG(( "MAPEDIT: %s, %d x %d cells, %d starts\n", theEditor.name.str(), theEditor.document.getCellsX(),
		theEditor.document.getCellsY(), (Int)theEditor.document.getStarts().size() ));
}

void MapEditor_draw( void )
{
	static const GameConsole_Key EDITOR_KEYS[] =
	{
		{ "W A S D", "GUI:PhotoModeFly" },
		{ "R F", "GUI:PhotoModeHeight" },
		{ "GUI:MapEditRight", "GUI:PhotoModeLook" },
		{ "Shift", "GUI:PhotoModeFaster" },
	};
	drawOutline();
	drawStarts();
	theEditor.buttons.clear();
	drawPanel();
	GameConsole_drawKeyBar( "GUI:MapEditor", EDITOR_KEYS, (Int)ARRAY_SIZE( EDITOR_KEYS ) );
}

GameMessageDisposition MapEditor_translate( const GameMessage *msg )
{
	switch( msg->getType() )
	{
		case GameMessage::MSG_RAW_KEY_DOWN:
		case GameMessage::MSG_RAW_KEY_UP:
		{
			const UnsignedByte key = (UnsignedByte)msg->getArgument( 0 )->integer;
			if( key == KEY_F12 )
				return KEEP_MESSAGE;
			translateKey( key, BitTest( msg->getArgument( 1 )->integer, KEY_STATE_DOWN ) );
			return DESTROY_MESSAGE;
		}
		case GameMessage::MSG_RAW_MOUSE_WHEEL:
			flyAlongLook( msg->getArgument( 1 )->real * WHEEL_STEP );
			return DESTROY_MESSAGE;

		// a quick second click arrives as a double click and is a click all the same
		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN:
		case GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK:
		{
			const ICoord2D at = msg->getArgument( 0 )->pixel;
			// but never the answer to "Discard?", which has only just come up under it
			if( theEditor.isLeaving && msg->getType() == GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK )
				return DESTROY_MESSAGE;
			if( !pressButton( at ) )
				placeStart( at );
			return DESTROY_MESSAGE;
		}
	}
	return msg->getType() > GameMessage::MSG_RAW_MOUSE_BEGIN && msg->getType() < GameMessage::MSG_RAW_MOUSE_END ? DESTROY_MESSAGE : KEEP_MESSAGE;
}
