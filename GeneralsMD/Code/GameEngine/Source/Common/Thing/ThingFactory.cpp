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

// FILE: ThingFactory.cpp /////////////////////////////////////////////////////////////////////////
// Created:   Colin Day, April 2001
// Desc:		This is how we go and make our things, we make our things, we make our things!	
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "zhio.h"

#include <atomic>

#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/FileSystem.h"
#include "Common/GameAudio.h"
#include "Common/MapObject.h"
#include "Common/ModuleFactory.h"
#include "Common/RandomValue.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Science.h"
#include "Common/Team.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/UpgradeModule.h"
#include "Common/ProductionPrerequisite.h"
#include "GameClient/GameClient.h"
#include "GameClient/Drawable.h"
#include "Common/INI.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

enum { TEMPLATE_HASH_SIZE = 12288 };

// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
ThingFactory *TheThingFactory = NULL;  ///< Thing manager singleton declaration

// STATIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE METHODS
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
/** Free all data loaded into this template database */
//-------------------------------------------------------------------------------------------------
void ThingFactory::freeDatabase( void )
{
	while (m_firstTemplate)
	{
		ThingTemplate* tmpl = m_firstTemplate;
		m_firstTemplate = m_firstTemplate->friend_getNextTemplate();
		tmpl->deleteInstance();
	}

	m_templateHashMap.clear();

}  // end freeDatabase

//-------------------------------------------------------------------------------------------------
/** add the thing template passed in, into the databse */
//-------------------------------------------------------------------------------------------------
void ThingFactory::addTemplate( ThingTemplate *tmplate )
{
	ThingTemplateHashMapIt tIt = m_templateHashMap.find(tmplate->getName());

	if (tIt != m_templateHashMap.end()) {
		DEBUG_CRASH(("Duplicate Thing Template name found: %s\n", tmplate->getName().str()));
	}

	// Link it to the list
	tmplate->friend_setNextTemplate(m_firstTemplate);
	m_firstTemplate = tmplate;

	// Add it to the hash table.
	m_templateHashMap[tmplate->getName()] = tmplate;
}  // end addTemplate

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC METHODS
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ThingFactory::ThingFactory()
{
	m_firstTemplate = NULL;
	m_nextTemplateID = 1;	// not zero!

	// SGI hash_map::resize(n) sized the bucket array; unordered_map spells that
	// reserve(), which takes an element count and sizes buckets from it.
	m_templateHashMap.reserve( TEMPLATE_HASH_SIZE );
}  // end ThingFactory

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ThingFactory::~ThingFactory()
{

	// free all the template data
	freeDatabase();

}  // end ~ThingFactory

//-------------------------------------------------------------------------------------------------
/** Create a new template with name 'name' and add to our template list */
//-------------------------------------------------------------------------------------------------
ThingTemplate *ThingFactory::newTemplate( const AsciiString& name )
{
	ThingTemplate *newTemplate;

	// allocate template
	newTemplate = newInstance(ThingTemplate);

	// if the default template is present, get it and copy over any data to the new template
	const ThingTemplate *defaultT = findTemplate( AsciiString( "DefaultThingTemplate" ), FALSE );
	if( defaultT )
	{

		// copy over static data
		*newTemplate = *defaultT;
		newTemplate->setCopiedFromDefault();

	}  // end if

	// give template a unique identifier
	newTemplate->friend_setTemplateID( m_nextTemplateID++ );
	DEBUG_ASSERTCRASH( m_nextTemplateID != 0, ("m_nextTemplateID wrapped to zero") );

	// assign name
	newTemplate->friend_setTemplateName( name );

	// add to list
	addTemplate( newTemplate );

	// return the newly created template
	return newTemplate;

}

//-------------------------------------------------------------------------------------------------
/** Create newTemplate, copy data from final override of 'thingTemplate' to the newly created one,
	* and add newTemplate as the m_override of that final override.  NOTE that newTemplate
	* is *NOT* added to master template list, it is a hidden place to store
	* override values for 'thingTemplate' */
//-------------------------------------------------------------------------------------------------
ThingTemplate* ThingFactory::newOverride( ThingTemplate *thingTemplate )
{

	// sanity
	DEBUG_ASSERTCRASH( thingTemplate, ("newOverride(): NULL 'parent' thing template\n") );

	// sanity just for debuging, the weapon must be in the master list to do overrides
	DEBUG_ASSERTCRASH( findTemplate( thingTemplate->getName() ) != NULL,
										 ("newOverride(): Thing template '%s' not in master list\n", 
										 thingTemplate->getName().str()) );

	// find final override of the 'parent' template
	ThingTemplate *child = (ThingTemplate*) thingTemplate->friend_getFinalOverride();

	// allocate new template
	ThingTemplate *newTemplate = newInstance(ThingTemplate);

	// copy data from final override to 'newTemplate' as a set of initial default values
	*newTemplate = *child;
	newTemplate->setCopiedFromDefault();

	newTemplate->markAsOverride();
	child->setNextOverride(newTemplate);

	// return the newly created override for us to set values with etc
	return newTemplate;

}  // end newOverride

//-------------------------------------------------------------------------------------------------
/** Init */
//-------------------------------------------------------------------------------------------------
void ThingFactory::init( void )
{

}  // end init

//-------------------------------------------------------------------------------------------------
/** Reset */
//-------------------------------------------------------------------------------------------------
void ThingFactory::reset( void )
{
	ThingTemplate *t;
	// go through all templates and delete any overrides
	for( t = m_firstTemplate; t; /* empty */ )
	{
		Bool possibleAdjustment = FALSE;
		// t itself can be deleted if it is something created for this map only. Therefore, 
		// we need to store what the next item is so that we don't orphan a bunch of templates.
		ThingTemplate *nextT = t->friend_getNextTemplate();
		if (t == m_firstTemplate) {
			possibleAdjustment = TRUE;
		}

		// if stillValid is NULL after we delete the overrides, then this template was created for 
		// this map only. If it also happens to be m_firstTemplate, then we need to update m_firstTemplate
		// as well. Finally, if it was only created for this map, we need to remove the name from the 
		// hash map, to prevent any crashes.

		AsciiString templateName = t->getName();
		
		Overridable *stillValid = t->deleteOverrides();
		if (stillValid == NULL && possibleAdjustment) {
			m_firstTemplate = nextT;
		}
		
		if (stillValid == NULL) {
			// Also needs to be removed from the Hash map.
			m_templateHashMap.erase(templateName);
		}

		t = nextT;
	}

	// The ids handed out above are what a network game and a save file identify templates by, so
	// they must depend only on the data loaded, not on how many matches this process has played.
	// m_nextTemplateID kept counting up across resets; it now goes back to just past the templates
	// that survived.
	// The assert is compiled out of a shipping build, and the line under it used to dereference
	// whatever the assert had just complained about.
	DEBUG_ASSERTCRASH( m_firstTemplate != NULL, ("no templates left after deleting overrides") );
	m_nextTemplateID = m_firstTemplate ? (UnsignedShort)(m_firstTemplate->getTemplateID() + 1) : 1;
}  // end reset

//-------------------------------------------------------------------------------------------------
/** Update */
//-------------------------------------------------------------------------------------------------
void ThingFactory::update( void )
{

}  // end update

//-------------------------------------------------------------------------------------------------
/** Return the template with the matching database name */
//-------------------------------------------------------------------------------------------------
const ThingTemplate *ThingFactory::findByTemplateID( UnsignedShort id )
{
	for (ThingTemplate *tmpl = m_firstTemplate; tmpl; tmpl = tmpl->friend_getNextTemplate())
	{
		if (tmpl->getTemplateID() == id)
			return tmpl;
	}
	DEBUG_CRASH(("template %d not found\n",(Int)id));
	return NULL;
}

//-------------------------------------------------------------------------------------------------
/** Return the template with the matching database name */
//-------------------------------------------------------------------------------------------------
ThingTemplate *ThingFactory::findTemplateInternal( const AsciiString& name, Bool check )
{
	ThingTemplateHashMapIt tIt = m_templateHashMap.find(name);

	if (tIt != m_templateHashMap.end()) {
		return tIt->second;
	}

	AsciiString retailName;
	if (TheModNamespace.findRetailName(name, MODNAME_OBJECT, &retailName))
		return findTemplateInternal(retailName, check);

#ifdef LOAD_TEST_ASSETS
	if (!strncmp(name.str(), TEST_STRING, strlen(TEST_STRING))) 
	{
		ThingTemplate *tmplate = newTemplate( AsciiString( "Un-namedTemplate" ) );

		// load the values
		tmplate->initForLTA( name );

		// Kinda lame, but necessary.
		m_templateHashMap.erase("Un-namedTemplate");
		m_templateHashMap[name] = tmplate;

		// add tmplate template to the database
		return findTemplateInternal( name );

	}
	
#endif
	
	if( check && name.isNotEmpty() )
	{
		DEBUG_CRASH( ("Failed to find thing template %s (case sensitive) This issue has a chance of crashing after you ignore it!", name.str() ) );
	}
	return NULL;

}  // end getTemplate

//=============================================================================
/** A weapon whose tracer is missing asks with every shot, from the logic thread and the client's both. */
static Bool isMissingTemplateWorthALine()
{
	const Int MISSING_TEMPLATE_LINES = 32;
	static std::atomic<Int> s_linesWritten( 0 );
	return s_linesWritten.fetch_add( 1 ) < MISSING_TEMPLATE_LINES;
}

//=============================================================================
Object *ThingFactory::newObject( const ThingTemplate *tmplate, Team *team, ObjectStatusMaskType statusBits, const Object *producer )
{
	if (tmplate == NULL)
	{
		// the caller looked a name up that the data lacks. EA threw here, which ended the match, while
		// nearly every caller was written to take a NULL and go on
		if (isMissingTemplateWorthALine())
			DEBUG_LOG(("ThingFactory::newObject - no template, team '%s', producer %d\n",
				team ? team->getName().str() : "-", producer ? (Int)producer->getID() : 0));
		return NULL;
	}

	const std::vector<AsciiString>& asv = tmplate->getBuildVariations();
	if (!asv.empty())
	{
		Int which = GameLogicRandomValue(0, asv.size()-1);
		const ThingTemplate* tmp = findTemplate( asv[which] );
		if (tmp != NULL)
			tmplate = tmp;
	}

	DEBUG_ASSERTCRASH(!tmplate->isKindOf(KINDOF_DRAWABLE_ONLY), ("You may not create Objects with the template %s, only Drawables\n",tmplate->getName().str()));

	// have the game logic create an object of the correct type.
	// (this will throw an exception on failure.)
	//Added ability to pass in optional statusBits. This is needed to be set prior to
	//the onCreate() calls... in the case of constructing.
	Object *obj = TheGameLogic->friend_createObject( tmplate, statusBits, team );

	// run the create function for the thing
	for (BehaviorModule** m = obj->getBehaviorModules(); *m; ++m)
	{
		CreateModuleInterface* create = (*m)->getCreate();
		if (!create)
			continue;
	
		create->onCreate();
	}

	//
	// all objects are part of the partition manager system, add it to that 
	// system now
	//
	ThePartitionManager->registerObject( obj );

	obj->initObject();

	return obj;

}

//=============================================================================
Drawable *ThingFactory::newDrawable(const ThingTemplate *tmplate, DrawableStatus statusBits)
{
	if (tmplate == NULL)
	{
		if (isMissingTemplateWorthALine())
			DEBUG_LOG(("ThingFactory::newDrawable - no template\n"));
		return NULL;
	}

	Drawable *draw = TheGameClient->friend_createDrawable( tmplate, statusBits );

	/** @todo we should keep track of all the drawables we've allocated here
	but we'll wait until we have an drawable storage to do that cause it will
	all be tied together */

	return draw;

}  // end newDrawableByType

#if defined(_DEBUG) || defined(_INTERNAL)
AsciiString TheThingTemplateBeingParsedName;
#endif

//-------------------------------------------------------------------------------------------------
/** Parse Object entry */
//-------------------------------------------------------------------------------------------------
/*static*/ void ThingFactory::parseObjectDefinition( INI* ini, const AsciiString& name, const AsciiString& reskinFrom )
{
#if defined(_DEBUG) || defined(_INTERNAL)
	TheThingTemplateBeingParsedName = name;
#endif

	/* An ObjectReskin of an object that is not there - FixesReforged.ini's SupW_SDILasers under a mod that
		 has no SDILasers - is skipped the same way as a patch of a missing object below, before a template
		 is made for it, instead of stopping the game at start. */
	if( reskinFrom.isNotEmpty() )
	{
		if( TheThingFactory->findTemplateInternal( reskinFrom, FALSE ) == NULL )
		{
			DEBUG_LOG(( "[LINE: %d in '%s'] %s reskins %s, an object that does not exist; the block is skipped.\n", ini->getLineNum(), ini->getFilename().str(), name.str(), reskinFrom.str() ));
			ThingTemplate *scratch = newInstance(ThingTemplate);
			ini->initFromINI( scratch, scratch->getReskinFieldParse() );
			scratch->deleteInstance();
			return;
		}
	}

	// find existing item if present
	ThingTemplate *thingTemplate = TheThingFactory->findTemplateInternal( name, FALSE );
	if( !thingTemplate && ini->getLoadType() == INI_LOAD_MULTIFILE && reskinFrom.isEmpty() )
	{
		/* A patch names an object EA's files built, and a new template made from a name that finds
			 nothing would change no unit.  The name is missing when a mod's archives replaced EA's object
			 files, and BalanceReforged.ini's price for Nuke_ChinaGattlingCannon stopped the game at start
			 on an install carrying AlternateINI's archives.  The block is read into a
			 template that is thrown away, so the parse stays in step and the rest of the file still applies.
			 An ObjectReskin is new by design and still names an original that has to exist. */
		DEBUG_LOG(( "[LINE: %d in '%s'] %s patches an object that does not exist; the block is skipped.\n", ini->getLineNum(), ini->getFilename().str(), name.str() ));
		ThingTemplate *scratch = newInstance(ThingTemplate);
		ini->initFromINI( scratch, scratch->getFieldParse() );
		scratch->deleteInstance();
		return;
	}
	else if( !thingTemplate )
	{
		// no item is present, create a new one
		thingTemplate = TheThingFactory->newTemplate( name );
		if ( ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES )
		{
			// This ThingTemplate is actually an override, so we will mark it as such so that it properly
			// gets deleted on ::reset().
			thingTemplate->markAsOverride();
		}
	}
	else if( ini->getLoadType() == INI_LOAD_MULTIFILE )
	{
		// BalanceReforged.ini: the fields it names are written over the template EA's file built, and
		// everything it does not name stays as it was
	}
	else if( ini->getLoadType() != INI_LOAD_CREATE_OVERRIDES )
	{
		//Holy crap, this sucks to debug!!!
		//If you have two different objects, the previous code would simply 
		//allow you to define multiple objects with the same name, and just 
		//nuke the old one with the new one. So, I (KM) have added this 
		//assert to notify in case of two same-name objects.
		DEBUG_CRASH(( "[LINE: %d in '%s'] Duplicate factionunit %s found!", ini->getLineNum(), ini->getFilename().str(), name.str() ));
	}
	else
	{
		thingTemplate = TheThingFactory->newOverride( thingTemplate );
	}

	if (reskinFrom.isNotEmpty())
	{
		const ThingTemplate* reskinTmpl = TheThingFactory->findTemplate(reskinFrom);
		if (reskinTmpl)
		{
			thingTemplate->copyFrom(reskinTmpl);
			thingTemplate->setCopiedFromDefault();
			thingTemplate->setReskinnedFrom(reskinTmpl);
			ini->initFromINI( thingTemplate, thingTemplate->getReskinFieldParse() );
		}
		else
		{
			DEBUG_CRASH(("ObjectReskin must come after the original Object (%s, %s).\n",reskinFrom.str(),name.str()));
			throw INI_INVALID_DATA;
		}
	}
	else
	{
		ini->initFromINI( thingTemplate, thingTemplate->getFieldParse() );
	}

	thingTemplate->validate();
	
	if( ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES )
	{
		thingTemplate->resolveNames();
	}

#if defined(_DEBUG) || defined(_INTERNAL)
	TheThingTemplateBeingParsedName.clear();
#endif
}

//#define CHECK_THING_NAMES
#ifdef CHECK_THING_NAMES

#include "Common/STLTypedefs.h"

const char *outFilenameINI				= "thing.txt";
const char *outFilenameStringFile	= "thingString.txt";

void resetReportFile( void )
{
	FILE *fp = zh_fopen(outFilenameINI, "w");
	if (fp)
	{
		fprintf(fp, "-- ThingTemplate INI Report --\n\n");
		fclose(fp);
	}

	fp = zh_fopen(outFilenameStringFile, "w");
	if (fp)
	{
		fprintf(fp, "-- ThingTemplate String File Report --\n\n");
		fclose(fp);
	}
}

AsciiStringList missingStrings;
void reportMissingNameInStringFile( AsciiString templateName )
{
	// see if we've seen it before
	AsciiStringListConstIterator cit = std::find(missingStrings.begin(), missingStrings.end(), templateName);
	if (cit != missingStrings.end())
		return;

	missingStrings.push_back(templateName);
}

void dumpMissingStringNames( void )
{
	missingStrings.sort();
	FILE *fp = zh_fopen(outFilenameStringFile, "w");
	if (fp)
	{
		fprintf(fp, "-- ThingTemplate String File Report --\n\n");
		for (AsciiStringListConstIterator cit = missingStrings.begin(); cit!=missingStrings.end(); cit++)
		{
			fprintf(fp, "OBJECT:%s\n\"%s\"\nEND\n\n", cit->str(), cit->str());
		}
		fclose(fp);
	}
}

AsciiStringList missingNames;
void reportMissingNameInTemplate( AsciiString templateName )
{
	// see if we've seen it before
	AsciiStringListConstIterator cit = std::find(missingNames.begin(), missingNames.end(), templateName);
	if (cit != missingNames.end())
		return;

	missingNames.push_back(templateName);

	FILE *fp = zh_fopen(outFilenameINI, "a+");
	if (fp)
	{
		fprintf(fp, "  DisplayName      = OBJECT:%s\n", templateName.str());
		fclose(fp);
	}

	//reportMissingNameInStringFile( templateName );
}

#endif

//-------------------------------------------------------------------------------------------------
/* Port defect 33: an override that replaced a thing's AI module and left it with no SET_NORMAL locomotor.  An
	 object's "Locomotor = SET_..." lines are stored in its AI module's data (ThingTemplate's "Locomotor"
	 field parses into AIUpdateModuleData), so a ReplaceModule of that module discards them unless the
	 block re-states them: upstream's fbe8dc6f and 179e1f65 did it to three Chinooks, three Humvees, three
	 ECM tanks and three Nuke Cannons, and the first Chinook a Supply Center made crashed every platform.
	 parseReplaceModule counts what the replacement discarded; this reports each thing that got none back,
	 "LocomotorCheck: <name> lost ...", whichever build, for Tests/run_locomotor_check.sh to read, and is a
	 DEBUG_CRASH in a debug build.  A thing EA made with no locomotor (a structure, a rider, a bomb) is
	 not one: 118 have an AI module and no SET_NORMAL in the shipped data, measured. */
//-------------------------------------------------------------------------------------------------
static void checkLocomotors( ThingTemplate *first )
{
	Int replaced = 0, lost = 0;
	for( ThingTemplate *t = first; t; t = t->friend_getNextTemplate() )
	{
		const Int setsLost = t->friend_getLocomotorSetsLostToReplace();
		if( setsLost == 0 )
			continue;
		++replaced;
		AIUpdateModuleData *ai = t->friend_getAIModuleInfo();
		const LocomotorTemplateVector *normal = ai ? ai->findLocomotorTemplateVector( LOCOMOTORSET_NORMAL ) : NULL;
		if( normal != NULL && !normal->empty() )
			continue;
		++lost;
		DEBUG_LOG(( "LocomotorCheck: %s lost its %d locomotor set(s) to a ReplaceModule of its AI module, and has no SET_NORMAL\n",
			t->getName().str(), setsLost ));
		DEBUG_CRASH(( "%s lost its locomotors to a ReplaceModule of its AI module (port defect 33): re-state its Locomotor lines", t->getName().str() ));
	}
	DEBUG_LOG(( "LocomotorCheck: %d things had an AI module with locomotors replaced, %d of them left without a SET_NORMAL\n", replaced, lost ));
}

//-------------------------------------------------------------------------------------------------
/* Port defect 34: an ObjectReskin that ended up without a behaviour module its source has.  A reskin copies its
	 source's modules, and EA's reskins restate only their Draw, so in EA's data a reskin's behaviour modules
	 are its source's, name for name.  Upstream's fbe8dc6f added a module to two reskins in a normal load,
	 and the parse then erased every copied module sharing an interface with it: the Demolition General's
	 Technical reskins lost their AI, physics, contain and die modules, and the first AI that recruited one
	 crashed.  Each reskin missing one of its source's behaviour modules (by module name) is logged,
	 "ReskinCheck: <name> lacks ...", whichever build, for Tests/run_locomotor_check.sh to read, and is a
	 DEBUG_CRASH in a debug build. A module whose tag the reskin's own RemoveModule took out is exempt;
	 a loss with no such line, or a RemoveModule naming a tag that was not there, is still reported.
	 The source is read as it stands after every patch, so a fix to the source in place that the reskin
	 did not get is reported too.  One more exemption: an upgrade module every TriggeredBy upgrade of
	 which is granted only by another side's talent cards (PlayerTemplate TalentSciences, GrantsUpgrade).
	 A talent that adds an upgrade module to a source after another side's reskin of it was copied leaves
	 the reskin without it, and a player of the reskin's side never holds that upgrade. */
//-------------------------------------------------------------------------------------------------
static Bool isForeignTalentUpgradeModule( const AsciiString& moduleName, const ModuleData *data, const AsciiString& side )
{
	if( data == NULL || ThePlayerTemplateStore == NULL || TheScienceStore == NULL || TheModuleFactory == NULL )
		return FALSE;
	// only UpgradeModule itself has exactly this mask, and none of its subclasses widens it, so the data is an
	// UpgradeModuleData; a module mixing the upgrade interface into another one keeps its mux elsewhere
	if( TheModuleFactory->findModuleInterfaceMask( moduleName, MODULETYPE_BEHAVIOR ) != MODULEINTERFACE_UPGRADE )
		return FALSE;
	const std::vector<AsciiString>& triggers = ((const UpgradeModuleData *)data)->m_upgradeMuxData.m_activationUpgradeNames;
	if( triggers.empty() )
		return FALSE;
	for( const AsciiString& upgrade : triggers )
	{
		Bool foreign = FALSE;
		for( Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i )
		{
			const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate( i );
			if( pt == NULL )
				continue;
			for( ScienceType science : pt->getTalentSciences() )
			{
				if( TheScienceStore->getGrantedUpgradeName( science ) != upgrade )
					continue;
				if( pt->getSide() == side )
					return FALSE;	// the reskin's own side can earn it
				foreign = TRUE;
			}
		}
		if( !foreign )
			return FALSE;
	}
	return TRUE;
}

static void checkReskins( ThingTemplate *first )
{
	Int reskins = 0, lacking = 0;
	for( ThingTemplate *t = first; t; t = t->friend_getNextTemplate() )
	{
		const ThingTemplate *source = t->friend_getReskinnedFrom();
		if( source == NULL )
			continue;
		++reskins;
		const ModuleInfo& sourceModules = source->getBehaviorModuleInfo();
		std::vector<ModuleInfo::InheritedModule> wanted;
		for( Int i = 0; i < sourceModules.getCount(); ++i )
		{
			if( isForeignTalentUpgradeModule( sourceModules.getNthName( i ), sourceModules.getNthData( i ), t->getDefaultOwningSide() ) )
				continue;
			wanted.push_back( { sourceModules.getNthName( i ), sourceModules.getNthTag( i ) } );
		}
		const AsciiString missing = t->getBehaviorModuleInfo().missingInheritedTypes( wanted );
		if( missing.isEmpty() )
			continue;
		++lacking;
		DEBUG_LOG(( "ReskinCheck: %s lacks behaviour modules its source %s has:%s\n", t->getName().str(),
			source->getName().str(), missing.str() ));
		DEBUG_CRASH(( "%s lacks modules its source %s has (port defect 34):%s", t->getName().str(), source->getName().str(), missing.str() ));
	}
	DEBUG_LOG(( "ReskinCheck: %d reskins, %d of them lacking a behaviour module their source has\n", reskins, lacking ));
}

/// Whether a template's modules hold one of this name.
static Bool hasModule( const ModuleInfo &info, const char *name )
{
	for( Int i = 0; i < info.getCount(); ++i )
		if( info.getNthName( i ).compareNoCase( name ) == 0 )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** A building whose INI names no fracture set breaks apart too: with no FractureFile, W3DFractureDraw
	cuts its own model as the map loads.  Given here and in no INI, so a mod's buildings get it with none
	of its files touched, and a save from before it loads as it did.  Left out are bridges, walls, what
	cannot be shot at, a slab with nothing to come down (W3DGameClient::structureCollapsing's height), and
	a tower that topples: it crushes what it falls on, so the picture has to fall the way the logic does. */
//-------------------------------------------------------------------------------------------------
static void breakBuildingsApart( ThingTemplate *first )
{
	const AsciiString name( "W3DFractureDraw" ), tag( "ModuleTag_FractureOwnModel" );
	const Real MIN_HEIGHT = 8.0f;
	const ModuleData *data = TheModuleFactory->newModuleDataFromINI( NULL, name, MODULETYPE_DRAW, tag );
	const Int interfaceMask = TheModuleFactory->findModuleInterfaceMask( name, MODULETYPE_DRAW );
	Int given = 0;
	for( ThingTemplate *t = first; t; t = t->friend_getNextTemplate() )
	{
		if( !t->isKindOf( KINDOF_STRUCTURE ) || t->isKindOf( KINDOF_BRIDGE ) || t->isKindOf( KINDOF_LANDMARK_BRIDGE )
			|| t->isKindOf( KINDOF_BRIDGE_TOWER ) || t->isKindOf( KINDOF_DEFENSIVE_WALL ) || t->isKindOf( KINDOF_WALK_ON_TOP_OF_WALL )
			|| t->isKindOf( KINDOF_UNATTACKABLE ) || t->isKindOf( KINDOF_REBUILD_HOLE )
			|| t->getTemplateGeometryInfo().getMaxHeightAbovePosition() < MIN_HEIGHT
			|| hasModule( t->getBehaviorModuleInfo(), "StructureToppleUpdate" ) || hasModule( t->getDrawModuleInfo(), name.str() ) )
			continue;
		t->friend_addDrawModule( name, tag, data, interfaceMask );
		++given;
	}
	DEBUG_LOG(( "FRACTURE: %d buildings no INI names a set for are cut from their own models\n", given ));
}

//-------------------------------------------------------------------------------------------------
/** Post process phase after loading the database files */
//-------------------------------------------------------------------------------------------------
void ThingFactory::postProcessLoad()
{
#ifdef CHECK_THING_NAMES
	//resetReportFile();
#endif

	// go through all thing templates
	for( ThingTemplate *thingTemplate = m_firstTemplate; 
			 thingTemplate; 
			 thingTemplate = thingTemplate->friend_getNextTemplate() )
	{

		// resolve the prerequisite names
		thingTemplate->resolveNames();

#ifdef CHECK_THING_NAMES
		if (thingTemplate->getDisplayName().isEmpty())
		{
			reportMissingNameInTemplate( thingTemplate->getName() );
		}
		else if (WideCharStr(thingTemplate->getDisplayName().str(), u"MISSING:"))
		{
			AsciiString asciiName;
			asciiName.translate(thingTemplate->getDisplayName());
			asciiName.removeLastChar();
			asciiName = asciiName.str() + 17;
			reportMissingNameInStringFile( asciiName );
		}
#endif

	}  // end for 

	checkLocomotors( m_firstTemplate );
	checkReskins( m_firstTemplate );
	breakBuildingsApart( m_firstTemplate );

#ifdef CHECK_THING_NAMES
	dumpMissingStringNames();
	exit(0);
#endif
}  // end postProcess
