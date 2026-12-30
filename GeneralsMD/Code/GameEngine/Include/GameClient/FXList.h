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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: FXList.h /////////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, December 2001
// Desc:   General Effects Descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _FXList_H_
#define _FXList_H_

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/GameMemory.h"
#include "Common/GameType.h"
#include "Common/NameKeyGenerator.h"
#include "Common/STLTypedefs.h"
#include "WWMath/matrix3d.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class Drawable;
class FXNugget;
class FXList;
class FXListStore;
class INI;
class Object;

//-------------------------------------------------------------------------------------------------
/**
	What an FX nugget reads of an object, taken when the FX was asked for.  An FX logic plays inside
	a tick runs after the tick (LOGIC-THREAD.md phase 2, M5), when the object may have moved on or
	been destroyed; it plays where and as the object stood at the call.
*/
struct FXObjectView
{
	ObjectID				id;
	Coord3D					position;
	Matrix3D				transform;
	Int							playerIndex;					///< of the controlling player, -1 without one
	Real						boundingCircleRadius;
	/// half the hull's length along the object's +X and half its width along +Y: a BOX geometry's
	/// major and minor radius, the radius both ways for a round one
	Coord2D					footprint;
	Real						height;								///< of the hull above the position
	Coord3D					door;									///< where what a building makes comes out of it, the middle of the hull's front edge without one
	/// the object answers clear for every player: always visible, or out of the partition (garrisoned)
	Bool						alwaysClear;
	Bool						onFoot;								///< a soldier, not a vehicle or a building
	Int							amount;								///< what the moment counts, 0 for one that counts nothing
	/// for the bones an FX reads; a drawable the tick destroyed is deleted only after the tick's FX ran
	const Drawable	*drawable;

	void take( const Object *obj );
};

//-------------------------------------------------------------------------------------------------
/**
	An FXNugget encapsulates a particular type of audio/video effect. FXNuggets are virtually
	never used on their own, but rather, as a component of an FXList (see below).
	
	Important notes:

	-- FXNugget is an ABC; all the implementations are (currently) located in FXList.cpp,
	thought they will probably be spread out more as we add more implementations.

	-- As part of an FXList, an FXNugget is shared between multiple units. The implication is that 
	an FXNugget should not require private data storage to do what it needs to do, aside from stuff 
	initialized at FXNugget instantiation time (eg, parameters from an INI file). To help 
	enforce this, all it's methods are declared 'const'. If you can't implement what you
	need within this framework, please *don't* simply de-const things, because it could lead to very
	strange side-effects. Instead, the system will have to be enhanced to allow for multiple instances
	of each FXNugget.

	-- an individual FXNugget is generally not directly accessible to anyone outside of the	
	FXList system; in fact, it could probably be a private class, but isn't, mainly for coding convenience.

	-- Unlike most other game systems, FXNuggets can't be overridden by subsequent INI file 
	loads. This isn't really a problem, because all you really need to do to "override" one is to
	specify a different one.
*/
class FXNugget : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_ABC(FXNugget)
public:

	FXNugget() { }
	//virtual ~FXNugget() { }

	/**
		The main guts of the system: actually perform the sound and/or video effects
		needed. Note that primary and/or secondary can be null, so you must check for this.
	*/
	virtual void doFXPos(const Coord3D *primary, const Matrix3D* primaryMtx = NULL, const Real primarySpeed = 0.0f, const Coord3D *secondary = NULL, const Real overrideRadius = 0.0f) const = 0;

	/**
		the object-based version... by default, just call the location-based implementation.
		Note that primary and/or secondary can be null, so you must check for this.
	*/
	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* secondary = NULL) const;

	/// How wide a burn this nugget's blast asks for under Battle Marks: 0 has no say, below 0 scorches the ground itself, as wide as the value's size.
	virtual Real blastMarkRadius() const { return 0.0f; }

private:

};
EMPTY_DTOR(FXNugget)

//-------------------------------------------------------------------------------------------------
/// While one lives, what the FX lists play on its thread burns in that ability skin (TankSkin.h), 0 for none.  A list a tick puts off
/// until after itself takes the skin along.
class FXSkinScope
{
public:
	explicit FXSkinScope( Int skin ) : m_before( s_worn ) { s_worn = skin; }
	~FXSkinScope() { s_worn = m_before; }
	FXSkinScope( const FXSkinScope & ) = delete;
	FXSkinScope &operator=( const FXSkinScope & ) = delete;

	static Int worn( void ) { return s_worn; }

private:
	static thread_local Int s_worn;
	const Int m_before;
};

//-------------------------------------------------------------------------------------------------
/**
	An FXList is a way of encapsulating a particular set of audio/video effect(s).
	Lots of other game systems (eg, DamageFX) use FXLists to abstract AV effects into data files
	(rather than hardcoding them, which would be suboptimal).
	
	Important notes:

	-- an FXList is specified solely by name, and the only parameters it receives when performing
	its AV effects are a primary (and optional secondary) object position.
	
	-- There is no inheritance or overriding of FXLists; if you need an FXList that is nearly-but-not-quite
	identical to an existing one, you must simply make an entirely new FXList. Realistically, this shouldn't
	be a problem, since they are pretty simple to specify, and don't consume a lot of memory.

	-- an FXList is shared between multiple units. To help 
	enforce this, all it's methods are declared 'const'. If you can't implement the stuff you
	need within this framework, please *don't* simply de-const things, because it could lead to very
	strange side-effects. Instead, the system will have to be enhanced to allow for multiple instances
	of each FXNugget.

	-- Unlike most other game systems, FXList can't be overridden by subsequent INI file 
	loads. This isn't really a problem, because all you really need to do to "override" one is to
	specify a different one.
*/

/// what FXList::doMoment plays; an effect skin's FX line names one where another names the game's list
namespace SkinMoment
{
	inline constexpr const char *const BUILT = "MomentBuilt";							///< a building is finished
	inline constexpr const char *const UPGRADED = "MomentUpgraded";				///< the building researched an upgrade
	inline constexpr const char *const PRODUCED = "MomentProduced";				///< the building let a new unit out
	inline constexpr const char *const ROLLED_OUT = "MomentRolledOut";		///< the new unit itself
	inline constexpr const char *const CAPTURED = "MomentCaptured";				///< a building changed hands, its new owner's skin
	inline constexpr const char *const TOOK = "MomentTook";								///< the capturer's, on the building it took
	inline constexpr const char *const POWER_LOST = "MomentPowerLost";
	inline constexpr const char *const POWER_BACK = "MomentPowerBack";		///< a player has enough power again, on his latest power plant
	inline constexpr const char *const EARNED = "MomentEarned";						///< money came in through that unit or building
	inline constexpr const char *const MINE_LAID = "MomentMineLaid";				///< the skin of the building or the plane that lays it, on the mine
	inline constexpr const char *const SENT_FOR = "MomentSentFor";				///< a drop zone's plane sets out for it
	inline constexpr const char *const BOUNTY = "MomentBounty";						///< the killer's skin, on the one he was paid for
	inline constexpr const char *const STOLEN = "MomentStolen";						///< money was taken out of a building, played on the building; by a power that steals, the skin names the power
	inline constexpr const char *const SABOTAGED = "MomentSabotaged";			///< the saboteur's, on the building
	inline constexpr const char *const HIJACKED = "MomentHijacked";				///< the hijacker's, on the vehicle
	inline constexpr const char *const PILOT_KILLED = "MomentPilotKilled";	///< the sniper's, on the vehicle
	inline constexpr const char *const ABILITY = "MomentAbility";					///< a unit's special ability took effect
	inline constexpr const char *const POWER = "MomentPower";							///< a special power was used; the skin names the power, not who has it
	inline constexpr const char *const PROMOTED = "MomentPromoted";
	inline constexpr const char *const HID = "MomentHid";									///< a unit slipped into stealth
	inline constexpr const char *const SHOWED = "MomentShowed";						///< it came out by itself
	inline constexpr const char *const DISGUISED = "MomentDisguised";			///< it has just taken another's look
	inline constexpr const char *const ENTERED = "MomentEntered";					///< somebody got into the building or the transport
	inline constexpr const char *const LEFT = "MomentLeft";
	inline constexpr const char *const HEALED = "MomentHealed";						///< the healer's skin, on the one it mends, every pulse
	inline constexpr const char *const JAMMED = "MomentJammed";						///< the jammer's, on the missile that loses its way
	inline constexpr const char *const STOPPED = "MomentStopped";					///< on the vehicle or the building a disabling weapon brought to a stop
	inline constexpr const char *const GRANTED = "MomentGranted";					///< the skin of a power's marker, on each unit it frenzies or hides
	inline constexpr const char *const OWN_POWER = "MomentOwnPower";			///< beside POWER, seen by the one who used it alone
	inline constexpr const char *const ORDER_MOVE = "MomentOrderMove";		///< the local player sent his units there; in the game's own marker's place
	inline constexpr const char *const ORDER_ATTACK_MOVE = "MomentOrderAttackMove";
	inline constexpr const char *const ORDER_ATTACK = "MomentOrderAttack";	///< under the target, or on the ground he had them shoot
	inline constexpr const char *const SIGNALLED = "MomentSignalled";			///< a player pointed something out to his allies; beside the game's own mark
	inline constexpr const char *const SITED = "MomentSited";							///< the ground for a building was chosen; its owner's enemies do not see the plan
	inline constexpr const char *const GATHERED = "MomentGathered";				///< units came close enough to fight as a horde, on the first to see it
	inline constexpr const char *const HEADED_OFF = "MomentHeadedOff";		///< a plane dropped the last of what it brought and turns for home
	inline constexpr const char *const LINKED = "MomentLinked";						///< a battery told another of its target, from the one to the other
}

class FXList
{

public:

	FXList();
	virtual ~FXList();

	/**
		Toss the contents.
	*/
	void clear();

	/**
		add a nugget to the list. It belongs to the FXList, who is responsible for freeing it.
	*/
	void addFXNugget(FXNugget *fxn)
	{
		m_nuggets.push_back(fxn);
	}

	/// trade contents; the nuggets are owned, so a list cannot be copied
	void swap(FXList &that)
	{
		m_nuggets.swap(that.m_nuggets);
		std::swap(m_markRadius, that.m_markRadius);
		std::swap(m_splashRadius, that.m_splashRadius);
		std::swap(m_diggingRadius, that.m_diggingRadius);
	}

	/// Battle Marks and Water Splashes: told the list's name once it is parsed, decides whether it is a blast on the ground.
	void noteBlastByName(const char *name);

	/// How wide this list splashes in water under Water Splashes, 0 for not at all.
	Real getSplashRadius() const { return m_splashRadius; }

	/// Plays fx, none for NULL, or what the skin in scope (FXSkinScope) has in its place.
	static void doFXPos(const FXList* fx, const Coord3D *primary, const Matrix3D* primaryMtx = NULL, const Real primarySpeed = 0.0f, const Coord3D *secondary = NULL, const Real overrideRadius = 0.0f);

	/// The same for what an object does at a spot, in its owner's effect skin for the object.
	static void doFXPosFor(const FXList* fx, const Object* owner, const Coord3D* primary);

	/// The same on an object, whose owner's effect skin for it may have another list in its place too.
	static void doFXObj(const FXList* fx, const Object* primary, const Object* secondary = NULL);

	/** The skin of that object's owner that fx burns in when a weapon or an object of that name plays it, 0 for
		* none: the effect skin with a list in its place, else the one that dresses the name. */
	static Int skinFor(const FXList* fx, const Object* obj, const AsciiString& name);

	/** A moment the game itself plays no FX at, one of SkinMoment's names: what the owner's player's effect skin has
		* in its place (its FX lines), on `at` or on the owner itself.  Nobody sees it on a unit hidden from him. */
	static void doMoment(const char* moment, const Object* owner, const Object* at = NULL);

	/// A moment between two objects, in the owner's skin: from the middle of one to the middle of the other (AlongShot).
	static void doLink(const char* moment, const Object* owner, const Object* from, const Object* to);

	/** SkinMoment::POWER, where the power was aimed or, for NULL, where its user stands.  The user sees his own even
		* on ground he is only about to uncover with it, and the list gets where he used it from as the secondary (AlongShot);
		* everybody else sees it where he can see the ground. */
	static void doPower(const AsciiString& power, const Object* user, const Coord3D* at);

	/// What a power took out of a building, counted in dollars, with the thief's skin.
	static void doStolen(const AsciiString& power, const Object* thief, const Object* victim, Int amount);

	/** One of SkinMoment's ORDERs, on this screen only: facing `heading`, on a target of that radius, 0 for ground.
		* FALSE when the local player's skins have nothing for it. */
	static Bool doOrder(const char* moment, const Coord3D& at, Real heading, Real radius);

	/// SkinMoment::SIGNALLED, in that player's skin; called only where this screen is shown the signal.
	static void doSignal(Int playerIndex, const Coord3D& at);

	/// Once a client pass: plays what an Each put off whose time has come.
	static void playDue();

protected:


	/**
		The main guts of the system: actually perform the sound and/or video effects
		needed. Note that primary and/or secondary can be null, so you must check for this.
	*/
	void doFXPos(const Coord3D *primary, const Matrix3D* primaryMtx = NULL, const Real primarySpeed = 0.0f, const Coord3D *secondary = NULL, const Real overrideRadius = 0.0f) const;

	/**
		the object-based version... by default, just call the location-based implementation.
		Note that primary and/or secondary can be null, so you must check for this.
	*/
	void doFXObj(const Object* primary, const Object* secondary = NULL) const;

private:

	friend class LaterFXNugget;

	/// what the two above do, at once outside a tick and after it for one a tick asked for
	void doFXPosNow(const Coord3D *primary, const Matrix3D* primaryMtx, const Real primarySpeed, const Coord3D *secondary, const Real overrideRadius) const;
	void play(const Coord3D *primary, const Matrix3D* primaryMtx, const Real primarySpeed, const Coord3D *secondary, const Real overrideRadius) const;	///< seen or not
	void doFXObjNow(const FXObjectView* primary, const FXObjectView* secondary, const Object* primaryObject) const;
	void leaveBlastMark(const Coord3D *at) const;

	typedef std::list< FXNugget* > FXNuggetList;

	FXNuggetList m_nuggets;
	Real m_markRadius;	///< the burn this list leaves on the ground under Battle Marks, 0 for none
	Real m_splashRadius;	///< how wide it splashes in water under Water Splashes, 0 for not at all
	Real m_diggingRadius;	///< the blast's reach, for the crater it may dig under Battle Marks, 0 for one that burns nothing

};  

//-------------------------------------------------------------------------------------------------
/**
	The "store" used to hold all the FXLists in existence. 
*/
class FXListStore : public SubsystemInterface
{

public:

	FXListStore();
	~FXListStore();

	void init() { }
	void reset();
	void update() { }

	/**
		return the FXList with the given namekey.
		return NULL if no such FXList exists.
	*/
	const FXList *findFXList( const char* name ) const;
	
	static void parseFXListDefinition(INI* ini);

	/** FXListReforged.ini under Classic Graphics: the file is read, and so checksummed, like anyone's, and
		* its blocks go nowhere. */
	void setClassicDropsBlocks( Bool drops ) { m_classicDropsBlocks = drops; }

private:

	// use the hashing function for Ints. 
	typedef std::hash_map< NameKeyType, FXList, rts::hash<NameKeyType>, rts::equal_to<NameKeyType> > FXListMap;

	FXListMap m_fxmap;

	FXListMap m_beforeMapOverrides;					///< a map.ini's edited lists, as they were before it
	std::vector<NameKeyType> m_addedByMap;	///< names a map.ini brought
	Bool m_classicDropsBlocks = FALSE;
	Bool m_classicDroppedGeneralCopies = FALSE;	///< SupW_ names now answer with EA's plain list

};

/// up to `most` of those places by how near they are to the spot, or in a chain to the one taken before: an Each's order
std::vector<size_t> FXList_nearestInTurn(const Coord3D &spot, const std::vector<Coord3D> &places, size_t most, Bool isChain);

// EXTERNALS //////////////////////////////////////////////////////////////////////////////////////
extern FXListStore *TheFXListStore;

#endif // _FXList_H_

