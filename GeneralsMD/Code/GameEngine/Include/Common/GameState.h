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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: GameState.h //////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, September 2002
// Desc:   Game state singleton from which to load and save the game state
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __GAME_STATE_H_
#define __GAME_STATE_H_

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/STLTypedefs.h"
#include "Common/Snapshot.h"
#include "Common/SubsystemInterface.h"
#include "Common/UnicodeString.h"
#include "Common/WallClock.h"
#include "GameNetwork/NetworkDefs.h"

#include <functional>
#include <vector>

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class GameWindow;
class WindowLayout;

///////////////////////////////////////////////////////////////////////////////////////////////////
typedef void (*IterateSaveFileCallback)( AsciiString filename, void *userData );

// ------------------------------------------------------------------------------------------------
/** The save/load window is used for a variety of formats, using this type during the 
	* save/load menu initialization you can make that menu allow loading only, or allow
	* both saving and loading from the same menu */
// ------------------------------------------------------------------------------------------------
enum SaveLoadLayoutType
{
	SLLT_INVALID = 0,
	SLLT_SAVE_AND_LOAD,
	SLLT_LOAD_ONLY,
	SLLT_SAVE_ONLY,

	SLLT_NUM_TYPES // keep this last, why? don't know, it's not really used, but we like it this way
};

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
struct SaveDate
{

	SaveDate() { year = month = day = dayOfWeek = hour = minute = second = milliseconds = 0; }
	Bool isNewerThan( SaveDate *other );

	UnsignedShort year;
	UnsignedShort month;
	UnsignedShort day;
	UnsignedShort dayOfWeek;
	UnsignedShort hour;
	UnsignedShort minute;
	UnsignedShort second;
	UnsignedShort milliseconds;

};

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
enum SaveFileType
{
	SAVE_FILE_TYPE_NORMAL,		///< a regular save game at any arbitrary point in the game
	SAVE_FILE_TYPE_MISSION,		///< a save game in between missions (a mission save)

	SAVE_FILE_TYPE_NUM_TYPES
};

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
class SaveGameInfo
{

public:

	SaveGameInfo( void );
	~SaveGameInfo( void );

	AsciiString saveGameMapName;			// map name of the "scratch pad" map extracted from save file
	AsciiString pristineMapName;			// pristine map in the map or user maps directory
	AsciiString mapLabel;							// pretty name of this level set in the editor
	SaveDate date;										// date of file save
	AsciiString campaignSide;					// which campaign side we're playing
	Int missionNumber;								// mission number in campaign
	UnicodeString description;				// user description for save game file
	SaveFileType saveFileType;				// type of save file we're dealing with
	AsciiString missionMapName;				// used for mission saves
	Int framesPerSecond;							// ticks a wall second the match was paced at when saved, 0 in saves older than that; a load takes the match pace instead
	Int version;											// GameState block version the file was written with, read with the header
	Int logicFramesPerSecond;					// ticks per game second the file's frame counts are in (LOGICFRAMES_PER_GAME_SECOND): the logic rate and the game speed in one; this build's until a header is read

	AsciiString modSet;								// the mods it was made under (CommandLine_modSet), empty without any or before block version 7
	AsciiString modNames;							// the same as the player knows them (GlobalData::m_modName)

	/// FALSE for a save written by the original game, by a build older than block version 5, or at
	/// ticks a game second no game speed of this build's runs, unless it is a mission save: that one
	/// holds no frame counts and loads.  FALSE too for any made under mods this game does not run.
	Bool isLoadable( void ) const;
	/// the file says "M1~..." for the first mod of its own set, which loaded does not start with
	Bool needsOtherMods( const AsciiString &loaded ) const;
	UnicodeString shownMods( void ) const;		///< modNames, to print
	/// the game speed the frame counts are at (GameState_speedForTicksPerGameSecond), 0 for none of ours
	Int gameSpeedPercent( void ) const;

};

/// the game speed whose ticks a game second these are (30, 24, 20, 15 at 30 Hz), 0 for none of ours
Int GameState_speedForTicksPerGameSecond( Int ticksPerGameSecond );

/** What the Load Game list shows of a save beyond SaveGameInfo (docs/plans/MENU-REDESIGN.md, package
	* 12): the campaign block's campaign and difficulty, the map block's pristine map, the logic block's
	* frame.  Read while the list
	* is built; when a folder of saves would take longer than SinglePlayerLayout's budget (200 ms for
	* fifty), none are kept and the details go without them. */
struct SaveGameExtras
{
	AsciiString campaign;					///< the campaign's name, empty for a skirmish
	Int difficulty;								///< a GameDifficulty
	UnsignedInt frames;						///< the logic frame the save was made on, 0 when the file holds none
	AsciiString pristineMap;			///< the map the match was started on, as TheMapCache keys it; empty for none
};
/// the extras the last populateSaveGameListbox or listSaveGames read for this save file (a leaf name), FALSE for none
Bool GameState_saveExtras( const AsciiString &filename, SaveGameExtras &extras );

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
struct AvailableGameInfo
{

	AsciiString filename;
	SaveGameInfo saveGameInfo;
	AvailableGameInfo *next;
	AvailableGameInfo *prev;

};

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
enum SaveCode
{
	SC_INVALID = -1,
	SC_OK,
	SC_NO_FILE_AVAILABLE,
	SC_FILE_NOT_FOUND,
	SC_UNABLE_TO_OPEN_FILE,
	SC_INVALID_XFER,
	SC_UNKNOWN_BLOCK,
	SC_INVALID_DATA,
	SC_ERROR,
};

enum SnapshotType {
	SNAPSHOT_SAVELOAD,
	SNAPSHOT_DEEPCRC_LOGICONLY,
	SNAPSHOT_DEEPCRC,
	SNAPSHOT_MAX
};

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
class GameState : public SubsystemInterface,
									public Snapshot
{

public:

	GameState( void );
	virtual ~GameState( void );

	// subsystem interface
	virtual void init( void );
	virtual void reset( void );
	virtual void update( void ) { }

	// save game methods
	SaveCode saveGame( AsciiString filename, 
										 UnicodeString desc, 
										 SaveFileType saveType, 
										 SnapshotType which = SNAPSHOT_SAVELOAD  );  ///< save a game
	SaveCode missionSave( void );																	 ///< do a in between mission save
	SaveCode loadGame( AvailableGameInfo gameInfo );							 ///< load a save file
	/// TRUE, having told the player why, when this save cannot load here (SaveGameInfo::isLoadable).
	/// Asked before anything is torn down, so the game or menu the player is in stays.
	Bool refuseUnloadableSave( const SaveGameInfo &saveGameInfo );
	/// A replay's rewind checkpoint: the whole world into a file at this path, and back out of it.
	/// Nothing on screen says so, and the load calls afterReset once the engine is empty and before
	/// the world goes back in, which is where the recorder picks its file up again.
	/// Each says FALSE when it failed: no file from a save, and from a load a match already cleared.
	Bool saveCheckpoint( AsciiString filepath );
	Bool loadCheckpoint( AsciiString filepath, const std::function< Bool( void ) > &afterReset );	///< afterReset FALSE stops the load as a failed one
	/// A network match's rejoin checkpoint (Network.cpp): the save into memory, sized up front, for a
	/// thread of its own to put on the disk.  FALSE, with nothing in bytes, when an object will not save.
	Bool saveCheckpointToMemory( std::vector< char > &bytes, size_t reserveBytes );
	/// loadCheckpoint for a seat coming back to a network match: a failed load says nothing to the
	/// player and clears nothing, since the seat starts its match again from frame 0 instead.
	Bool loadRejoinCheckpoint( AsciiString filepath, const std::function< Bool( void ) > &afterReset );
	SaveGameInfo *getSaveGameInfo( void ) { return &m_gameInfo; }

	// snapshot interaction
	void addPostProcessSnapshot( Snapshot *snapshot );					///< add snapshot to post process laod	

	// manipulating files
	Bool doesSaveGameExist( AsciiString filename );							///< does the save file exist
	void populateSaveGameListbox( GameWindow *listbox, SaveLoadLayoutType layoutType );	///< populate listbox with available save games
	std::vector< AvailableGameInfo > listSaveGames( void );			///< the saves on the disk, newest first, with GameState_saveExtras for each
	void getSaveGameInfoFromFile( AsciiString filename, SaveGameInfo *saveGameInfo );		///< get save game info from file

	void friend_xferSaveDataForCRC( Xfer *xfer, SnapshotType which );		///< This should only be called to DeepCRC sanity checking

	Bool isInLoadGame(void) { return m_isInLoadGame; } // Brutal hack to allow bone pos validation while loading games

	void setPristineMapName( AsciiString name ) { m_gameInfo.pristineMapName = name; }
	AsciiString getPristineMapName( void ) { return m_gameInfo.pristineMapName; }

	AsciiString getSaveDirectory() const;
	AsciiString getFilePathInSaveDirectory(const AsciiString& leaf) const;
	Bool isInSaveDirectory(const AsciiString& path) const;

	AsciiString realMapPathToPortableMapPath(const AsciiString& in) const;
	AsciiString portableMapPathToRealMapPath(const AsciiString& in) const;

	AsciiString getMapLeafName(const AsciiString& in) const;

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) { }
	virtual void xfer( Xfer *xfer );
	virtual void loadPostProcess( void ) { }

private:

	AsciiString findNextSaveFilename( UnicodeString desc );			///< find next acceptable filename for a new save game
	void iterateSaveFiles( IterateSaveFileCallback callback, void *userData );	///< iterate save files on disk

	void xferSaveData( Xfer *xfer, SnapshotType which );				///< save/load the file data

	void gameStatePostProcessLoad( void );											///< post process entry point after a game load

	void clearAvailableGames( void );		///< clear any available games resources we got in our list
	void readAvailableGames( void );

	struct SnapshotBlock
	{
		Snapshot *snapshot;								///< the snapshot object that handles this block
		AsciiString blockName;						///< the block name
	};	
	typedef std::list< SnapshotBlock > SnapshotBlockList;
	typedef SnapshotBlockList::iterator SnapshotBlockListIterator;
	void addSnapshotBlock( AsciiString blockName, Snapshot *snapshot, SnapshotType which );
	SnapshotBlock *findBlockInfoByToken( AsciiString token, SnapshotType which );

	SnapshotBlockList m_snapshotBlockList[SNAPSHOT_MAX];	///< list of snapshot blocks of save file data
	SaveGameInfo m_gameInfo;						///< save game info struct					

	typedef std::list< Snapshot * > SnapshotList;
	typedef SnapshotList::iterator SnapshotListIterator;
	typedef SnapshotList::reverse_iterator SnapshotListReverseIterator;
	SnapshotList m_snapshotPostProcessList;

	AvailableGameInfo *m_availableGames;		///< list of available games we can save over or load from

	Bool m_isInLoadGame; // Brutal hack to allow bone pos validation while loading games
};

// EXTERNALS //////////////////////////////////////////////////////////////////////////////////////
extern GameState *TheGameState;	


UnicodeString getUnicodeTimeBuffer(WallClockTime timeVal); 
UnicodeString getUnicodeDateBuffer(WallClockTime timeVal); 


#endif  // end __GAME_STATE_H_
