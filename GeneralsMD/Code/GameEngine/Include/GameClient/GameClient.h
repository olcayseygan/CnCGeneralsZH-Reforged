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

// GameClient.h ///////////////////////////////////////////////////////////////
// GameClient singleton class - defines interface to GameClient methods and drawables
// Author: Michael S. Booth, March 2001

#pragma once

#ifndef _GAME_INTERFACE_H_
#define _GAME_INTERFACE_H_

#include "Common/GameType.h"
#include "Common/LogicThread.h"
#include "Common/MessageStream.h"		// for GameMessageTranslator
#include "Common/Snapshot.h"
#include "Common/STLTypedefs.h"
#include "Common/SubsystemInterface.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Drawable.h"

// forward declarations
class AsciiString;
class Display;
class DisplayStringManager;
class Drawable;
class FontLibrary;
class GameWindowManager;
class InGameUI;
class Keyboard;
class Mouse;
class ParticleSystemManager;
class TerrainVisual;
class ThingTemplate;
class VideoPlayerInterface;
struct RayEffectData;
class ChallengeGenerals;
class SnowManager;

/// Function pointers for use by GameClient callback functions.
typedef void (*GameClientFuncPtr)( Drawable *draw, void *userData ); 
//typedef std::hash_map<DrawableID, Drawable *, rts::hash<DrawableID>, rts::equal_to<DrawableID> > DrawablePtrHash;
//typedef DrawablePtrHash::iterator DrawablePtrHashIt;

typedef std::vector<Drawable*> DrawablePtrVector;

//-----------------------------------------------------------------------------
/** Does this screen pixel land on a health bar's click target?  `pad` widens the drawn rectangle
	* on all four sides - a bar is three pixels tall, which is a bar to read, not a bar to hit. */
//-----------------------------------------------------------------------------
extern Bool GameClient_healthBarPickHit( const IRegion2D& region, const ICoord2D& screen, Int pad );

//-----------------------------------------------------------------------------
/** Squared pixel distance from the click to the centre of a bar.  When bars overlap - a column of
	* tanks seen side on - the one whose middle the cursor is nearest wins. */
//-----------------------------------------------------------------------------
extern Int GameClient_healthBarPickScore( const IRegion2D& region, const ICoord2D& screen );

//-----------------------------------------------------------------------------
/** The Client message dispatcher, this is the last "translator" on the message
	* stream before the messages go to the network for processing.  It gives
	* the client itself the opportunity to respond to any messages on the stream
	* or create new ones to pass along to the network and logic */
class GameClientMessageDispatcher : public GameMessageTranslator
{
public:
	virtual GameMessageDisposition translateGameMessage(const GameMessage *msg);
	virtual ~GameClientMessageDispatcher() { }
};	


//-----------------------------------------------------------------------------
/**
 * The GameClient class is used to instantiate a singleton which 
 * implements the interface to all GameClient operations such as Drawable access and user-interface functions.
 */
class GameClient : public SubsystemInterface,
									 public Snapshot
{

public:

	GameClient();
	virtual ~GameClient();

	// subsystem methods
	virtual void init( void );																					///< Initialize resources
	virtual void update( void );																				///< Updates the GUI, display, audio, etc
	virtual void reset( void );																					///< reset system

	virtual void setFrame( UnsignedInt frame ) { LOGIC_CENSUS( CENSUS_GAMECLIENT ); m_frame = frame; }	///< Set the GameClient's internal frame number
	virtual void registerDrawable( Drawable *draw );										///< Given a drawable, register it with the GameClient and give it a unique ID

	void addDrawableToLookupTable( Drawable *draw );			///< add drawable ID to hash lookup table
	void removeDrawableFromLookupTable( Drawable *draw );	///< remove drawable ID from hash lookup table

	virtual Drawable *findDrawableByID( const DrawableID id );					///< Given an ID, return the associated drawable

	void setDrawableIDCounter( DrawableID nextDrawableID ) { m_nextDrawableID = nextDrawableID; }
	DrawableID getDrawableIDCounter( void ) { return m_nextDrawableID; }

	virtual Drawable *firstDrawable( void ) { return m_drawableList; }

	/// what a walk of the drawable list reads of each one
	enum WalkReads { WALK_PLACES, WALK_DRAWABLES, WALK_OBJECTS };
	/** For a walk standing at `draw`: asks for the memory of the drawables a few places on.  The list alone
		* names only the next one, so with ten thousand units a pass's ten walks were mostly waiting for memory. */
	void prefetchDrawablesAfter( const Drawable *draw, WalkReads reads ) const;

	/// does a walk's work for one drawable inside a job, or answers FALSE with nothing changed
	typedef Bool (*DrawableJob)( Drawable *draw, void *context );
	/** Runs `job` on the job pool for every drawable.  Returns the ones it answered FALSE for, in the list's order,
		* for the caller to do itself: by id, since doing one may free another.  Good until the next call. */
	const std::vector<DrawableID> &walkDrawablesInJobs( WalkReads reads, DrawableJob job, void *context );

	virtual GameMessage::Type evaluateContextCommand( Drawable *draw, 
																										const Coord3D *pos, 
																										CommandTranslator::CommandEvaluateType cmdType );
	void addTextBearingDrawable( Drawable *tbd );
	void flushTextBearingDrawables( void);

	void addHealthBarPickRegion( Drawable *draw, const IRegion2D& region );	///< a drawable that just drew a health bar, and where
	void clearHealthBarPickRegions( void );																	///< start a fresh frame's worth
	Drawable *pickDrawableByHealthBar( const ICoord2D *screen );						///< the drawable whose health bar is under this pixel, if any

	void updateFakeDrawables(void);
	
	virtual void removeFromRayEffects( Drawable *draw );  ///< remove the drawable from the ray effect system if present
	virtual void getRayEffectData( Drawable *draw, RayEffectData *effectData );  ///< get ray effect data for a drawable
	virtual void createRayEffectByTemplate( const Coord3D *start, const Coord3D *end, const ThingTemplate* tmpl ) = 0;  ///< create effect needing start and end location

	virtual void addScorch(const Coord3D *pos, Real radius, Scorches type) = 0;
	virtual void addGroundMark(const Coord3D *pos, Real radius, Int type) {}	///< the Battle Marks option: a burn that fades, nothing logic reads
	virtual void addCrater(const Coord3D *pos, Real blastRadius) {}	///< the same option's dent under a big blast, one a spot, none for a small one
	virtual void structureFell(const Coord3D *pos, Real radius) {}							///< a building is down: what the client alone does about it
	virtual void foliageHit(const Coord3D *pos, Real radius, Bool fire) {}	///< a blast throws the grass off and the trees down, a flame sets them alight; nothing logic reads
	virtual void splashInWater(const Coord3D *pos, Real radius) {}							///< the Water Splashes option: a blast or a body came down here, nothing logic reads
	/** Where a shot that flew from stepStart to `at` came through the drawn face of the object it struck; `at`
		stays when it stopped short of the model.  Main thread, after the tick, and for drawing alone. */
	virtual void moveToStruckFace(ObjectID struck, const Coord3D &stepStart, Coord3D &at) {}
	virtual void structureCollapsing(Drawable *draw, Real height) {}	///< the Buildings Break option: this drawable's model as it stands is the building's last, nothing logic reads

	virtual Bool loadMap( AsciiString mapName );  ///< load a map into our scene
	virtual void unloadMap( AsciiString mapName );  ///< unload the specified map from our scene

	/** Calls userFunc for each drawable contained within the region.  With `tryInJob`, only for the ones that answered
		* FALSE to it in a job. */
	virtual void iterateDrawablesInRegion( Region3D *region, GameClientFuncPtr userFunc, void *userData, DrawableJob tryInJob = NULL );

	virtual Drawable *friend_createDrawable( const ThingTemplate *thing, DrawableStatus statusBits = DRAWABLE_STATUS_NONE ) = 0;
	virtual void destroyDrawable( Drawable *draw );											///< Destroy the given drawable
	void flushDestroyedDrawables( void );		///< delete what destroyDrawable left for after the tick (Drawable::tickDefersLifetime)
	void linkDrawablesOfTick( void );				///< after the tick: what it destroyed leaves the list and the lookup, what it made joins them

	virtual void setTimeOfDay( TimeOfDay tod );													///< Tell all the drawables what time of day it is now
	virtual Bool isGroundLitEveryFrame( void ) { return FALSE; }				///< the ground takes the sun and the ambient every frame, no rebuild (the day and night cycle's steps)
	virtual void refreshMapLight( void ) {}															///< the day and night cycle wrote the hour's light tables: objects, shadows and ground take them
	virtual void setShadowFade( Real /*fade*/ ) {}											///< the stencil shadows' darkness, 1 the map's own, for the cycle's handovers
	virtual void setNightLook( Real /*night*/ ) {}									///< the day and night cycle's sky and water: night's, or the map's own hour's

	virtual void selectDrawablesInGroup( Int group );									///< select all drawables belong to the specifies group
	virtual void assignSelectedDrawablesToGroup( Int group );						///< assign all selected drawables to the specified group
	//---------------------------------------------------------------------------------------
	virtual UnsignedInt getFrame( void ) { return LogicThread::isInsideWindow() ? m_frameForDraw : m_frame; }	///< Returns the current simulation frame number
	/** LOGIC-THREAD.md phase 3, step 3b: the frame the render draws.  A tick handed over beside the render
		* moves m_frame to its own frame first (LogicThread::runTick), and the window's clocks (tree sway,
		* move hints, string caches) read the frame they read when the tick ran after the draw. */
	void takeFrameForDraw( void ) { m_frameForDraw = m_frame; }

	//---------------------------------------------------------------------------
	virtual void setTeamColor( Int red, Int green, Int blue ) = 0;  ///< @todo superhack for demo, remove!!!
	virtual void adjustLOD( Int adj ) = 0; ///< @todo hack for evaluation, remove.

	virtual void releaseShadows(void);	///< frees all shadow resources used by this module - used by Options screen.
	virtual void allocateShadows(void); ///< create shadow resources if not already present. Used by Options screen.

  virtual void preloadAssets( TimeOfDay timeOfDay );									///< preload assets

	virtual Drawable *getDrawableList( void ) { return m_drawableList; }
	
	void resetRenderedObjectCount() { m_renderedObjectCount = 0; }
	UnsignedInt getRenderedObjectCount() const { return m_renderedObjectCount; }
	void incrementRenderedObjectCount() { m_renderedObjectCount++; }
	virtual void notifyTerrainObjectMoved(Object *obj) = 0;


protected:

	// snapshot methods
	virtual void crc( Xfer *xfer );
	virtual void xfer( Xfer *xfer );
	virtual void loadPostProcess( void );

	// @todo Should there be a separate GameClient frame counter?
	UnsignedInt m_frame;																				///< Simulation frame number from server
	UnsignedInt m_frameForDraw = 0;																///< see takeFrameForDraw

	void linkDrawable( Drawable *draw );												///< to the head of m_drawableList
	void unlinkDrawable( Drawable *draw );											///< and off it
	Drawable *m_drawableList;																		///< All of the drawables in the world
	DrawablePtrVector m_drawableSlots;													///< the same ones, the list's last first; NULL where one has left
	size_t m_emptyDrawableSlots = 0;
	std::vector<Byte> m_isSlotWalked;														///< walkDrawablesInJobs: by slot, whether the job did it
	std::vector<DrawableID> m_leftByWalk;												///< and what it returns
//	DrawablePtrHash m_drawableHash;															///< Used for DrawableID lookups
	DrawablePtrVector m_drawableVector;
	std::vector<Drawable*> m_destroyedInTick;										///< destroyed inside a tick: unlinked by linkDrawablesOfTick, deleted by flushDestroyedDrawables
	std::vector<Drawable*> m_madeInTick;												///< made inside a tick: neither in the list nor in the lookup until linkDrawablesOfTick

	DrawableID m_nextDrawableID;																///< For allocating drawable id's
	DrawableID allocDrawableID( void );													///< Returns a new unique drawable id

	enum { MAX_CLIENT_TRANSLATORS = 32 };
	TranslatorID m_translators[ MAX_CLIENT_TRANSLATORS ];				///< translators we have used
	UnsignedInt m_numTranslators;																///< number of translators in m_translators[]
	CommandTranslator *m_commandTranslator;											///< the command translator on the message stream

private:

	UnsignedInt m_renderedObjectCount;													///< Keeps track of the number of rendered objects -- resets each frame.

	//---------------------------------------------------------------------------

	virtual Display *createGameDisplay( void ) = 0;							///< Factory for Display classes. Called during init to instantiate TheDisplay.
	virtual InGameUI *createInGameUI( void ) = 0;								///< Factory for InGameUI classes. Called during init to instantiate TheInGameUI
	virtual GameWindowManager *createWindowManager( void ) = 0; ///< Factory to window manager
	virtual FontLibrary *createFontLibrary( void ) = 0;					///< Factory for font library
	virtual DisplayStringManager *createDisplayStringManager( void ) = 0;  ///< Factory for display strings
	virtual VideoPlayerInterface *createVideoPlayer( void ) = 0;///< Factory for video device
	virtual TerrainVisual *createTerrainVisual( void ) = 0;			///< Factory for TerrainVisual classes. Called during init to instance TheTerrainVisual
	virtual Keyboard *createKeyboard( void ) = 0;								///< factory for the keyboard
	virtual Mouse *createMouse( void ) = 0;											///< factory for the mouse
	virtual SnowManager *createSnowManager(void) = 0;
	virtual void setFrameRate(Real msecsPerFrame) = 0;

	// ----------------------------------------------------------------------------------------------
	struct DrawableTOCEntry
	{
		AsciiString name;
		UnsignedShort id;
	};
	typedef std::list< DrawableTOCEntry > DrawableTOCList;
	typedef DrawableTOCList::iterator DrawableTOCListIterator;
	DrawableTOCList m_drawableTOC;														///< the drawable TOC
	void addTOCEntry( AsciiString name, UnsignedShort id );		///< add a new name/id TOC pair
	DrawableTOCEntry *findTOCEntryByName( AsciiString name );	///< find DrawableTOC by name
	DrawableTOCEntry *findTOCEntryById( UnsignedShort id );		///< find DrawableTOC by id
	void xferDrawableTOC( Xfer *xfer );												///< save/load drawable TOC for current state of map
	
	typedef std::list< Drawable* > TextBearingDrawableList;
	typedef TextBearingDrawableList::iterator TextBearingDrawableListIterator;
	TextBearingDrawableList m_textBearingDrawableList;	///< the drawables that have registered here during drawablepostdraw

	//
	// Where each health bar was drawn this frame.  The bars are a 2D overlay - they are not in the
	// scene the pick ray is cast against - so a click that lands on one hits nothing.  Recording the
	// rectangles as they are drawn costs nothing (they are already computed) and inherits every rule
	// the drawing has: shrouded, hidden and scenery objects never register, so they can never be
	// picked this way.
	//
	struct HealthBarPickEntry
	{
		IRegion2D region;
		DrawableID id;
	};
	typedef std::vector< HealthBarPickEntry > HealthBarPickList;
	typedef HealthBarPickList::iterator HealthBarPickListIterator;
	HealthBarPickList m_healthBarPickList;
};

//Kris: Try not to use this if possible. In every case I found in the code base, the status was always Drawable::SELECTED.
//      There is another iterator already in game that stores JUST selected drawables. Take a look at the efficient 
//      example, InGameUI::getAllSelectedDrawables(). 
#define BEGIN_ITERATE_DRAWABLES_WITH_STATUS(STATUS, DRAW) \
	do \
	{ \
		Drawable* _xq_nextDrawable; \
		for (Drawable* DRAW = TheGameClient->firstDrawable(); DRAW != NULL; DRAW = _xq_nextDrawable ) \
		{ \
			_xq_nextDrawable = DRAW->getNextDrawable(); \
			if (DRAW->getStatusFlags() & (STATUS)) \
			{ 

#define END_ITERATE_DRAWABLES \
			} \
		} \
	} while (0);



// the singleton
///< does the shroud hide this drawable from the local player?
extern Bool GameClient_hiddenByShroud( ObjectShroudStatus status, Bool ownPlacementSilhouette );

extern GameClient *TheGameClient;

#endif // _GAME_INTERFACE_H_
