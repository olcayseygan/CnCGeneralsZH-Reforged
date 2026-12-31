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

// FILE: Player.h ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Westwood Studios Pacific.                          
//                                                                          
//                       Confidential Information					         
//                Copyright (C) 2001 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
// Project:    RTS3
//
// File name:  Player.h
//
// Created:    Steven Johnson, October 2001
//
// Desc:			 @todo
//
//-----------------------------------------------------------------------------

#pragma once

#ifndef _PLAYER_H_
#define _PLAYER_H_

#include "Common/AcademyStats.h"
#include "Common/Debug.h"
#include "Common/Energy.h"
#include "Common/GameType.h"
#include "Common/Handicap.h"
#include "Common/KindOf.h"
#include "Common/LogicThread.h"
#include "Common/MissionStats.h"
#include "Common/Money.h"
#include "Common/Science.h"
#include "GameLogic/AI.h"			// AISkillLevel and AIRole, asked of a player from outside the AI
#include "GameLogic/OrderQueue.h"
#include "Common/UnicodeString.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Thing.h"
#include "Common/STLTypedefs.h"
#include "Common/ScoreKeeper.h"
#include "Common/Team.h"
#include "Common/Upgrade.h"

// ----------------------------------------------------------------------------------------------

/// what a MSG_CHEAT asks for.  The first five act once, the rest toggle a bit on the Player.
enum CheatKind
{
	CHEAT_MONEY,
	CHEAT_GENERAL_POINTS,
	CHEAT_RANK_UP,
	CHEAT_HEROIC,
	CHEAT_REVEAL_MAP,
	CHEAT_INFINITE_POWER,
	CHEAT_NO_COOLDOWN,
	CHEAT_GOD_MODE,
	CHEAT_INSTANT_BUILD,
	CHEAT_ONE_HIT_KILL,
	CHEAT_TAKE_CONTROL,			///< Shift-Ctrl-T: the amount is the index of the player to take over
	// toggles again; after the rest because a replay carries the number
	CHEAT_UNLIMITED_POINTS,	///< sciences cost no general's points
	CHEAT_BUILD_ANYWHERE,		///< a placed structure stands up finished at once, no builder walks, the ground barely asked
	CHEAT_SPAWN_UNITS,			///< console 'spawn <n> [template]': spawn units at the cursor in single-player
	CHEAT_MISSION_VICTORY,	///< -control "victory": a mission's own victory, solo or co-op, for the online missions proof

	CHEAT_KIND_COUNT
};

// ----------------------------------------------------------------------------------------------

class BuildListInfo;
class ObjectTypes;
class PolygonTrigger;
class ThingTemplate;
class AIPlayer;
class AIGroup;
class GameMessage;
class ResourceGatheringManager;
class PlayerTemplate;
class Squad;
class Team;
class TeamPrototype;
class TeamRelationMap;
class TunnelTracker;
class Upgrade;
class UpgradeTemplate;
class SpecialPowerModule;

class BattlePlanBonuses;

enum BattlePlanStatus : Int;
enum UpgradeStatusType : Int;
enum CommandSourceType : Int;

enum ScienceAvailabilityType
{
	SCIENCE_AVAILABILITY_INVALID = -1,

	SCIENCE_AVAILABLE,
	SCIENCE_DISABLED,
	SCIENCE_HIDDEN,

	SCIENCE_AVAILABILITY_COUNT,
};

#ifdef DEFINE_SCIENCE_AVAILABILITY_NAMES
static const char *ScienceAvailabilityNames[] = 
{
	"Available",
	"Disabled",
	"Hidden",
	NULL
};
#endif	// end DEFINE_SCIENCE_AVAILABILITY_NAMES

//
// The lobby's superweapon rule reaches a building through here.  The host picks a mode - see the
// SUPERWEAPONS_ constants in GameNetwork/GUIUtil.h - and this says what it leaves one player: no cap
// at all, no superweapon at all, or a number of each type he may have standing.  It takes the
// player template's name because the rule has one exception, the USA Superweapon General, and
// because a name is what a test can hand it.  buildingName is the superweapon's own template: the
// nuclear silo is the one No leaves standing, one per player, human or computer, for the upgrades
// it sells.  Every superweapon shares the Superweapon link key, so a cap is on all of a player's
// superweapons together, not on each type.
//
enum { SUPERWEAPON_CAP_BANNED = -1, SUPERWEAPON_CAP_UNLIMITED = 0 };
Int SuperweaponBuildCap( Int restriction, const AsciiString &playerTemplateName,
                         const AsciiString &buildingName = AsciiString::TheEmptyString );

// The lobby's unit limit: 0 (UNIT_LIMIT_OFF) is unlimited, 1 (UNIT_LIMIT_AUTO) shares
// UNIT_LIMIT_TOTAL evenly between non-observer players, and any value > 1 is a fixed per-player cap.
enum { UNIT_LIMIT_OFF = 0, UNIT_LIMIT_AUTO = 1, UNIT_LIMIT_TOTAL = 840 };
Int UnitLimitPerPlayer( Int nonObserverPlayers );
Int UnitLimitCapForSetting( Int setting, Int nonObserverPlayers );
// Whether a build that adds unitsItAdds (a transport and its payload) goes past the share.  0 is no cap.
Bool UnitCapRefuses( Int unitsTowardCap, Int unitsItAdds, UnsignedInt unitCap );

// A computer player's superweapons are paid for in base defences: the first is free, and every
// defensesPerSuperweapon finished defences it stands allow it one more, counted across every type.  The number is
// the rung's (AIDifficultyProfile::m_superweaponDefenses), DEFENSES_PER_SUPERWEAPON on Hard, and
// 0 asks for none.  A human is held only by the lobby's rule and Pro Rules.  Whether one more is
// refused, given the finished defences and the superweapons he already has, foundations included.
// It sits on top of the lobby's rule and never loosens it.
enum { DEFENSES_PER_SUPERWEAPON = 12 };
// ... and what each rung's ration now asks, flat on every rung so the levels above Hard never ask more
// (a rising Int extrapolates: Easy 3 to Hard 12 asked 21 guns a superweapon at Elo 2800, 34 at 4200).
// The owner, 2026-11-21: turtles win on many superweapons while the AI put up one or two.  Twelve made
// Hard's first wait for the twelfth gun, six minutes on the defence clock, and the clock's 24 held it to
// two; four put the first up at the fourth and let the clock alone pay for six.  Since 2026-12-04 the first
// asks for none and the clock pays for seven (turtles stacked five while the AI waited).  How many a rating
// keeps and when the spares are asked for is AIPlayer::doSuperweapons'; the ration only lets them through.
// DEFENSES_PER_SUPERWEAPON stays the defence clock's measure (aiDefenseAllowance).
enum { AI_HARD_DEFENSES_PER_SUPERWEAPON = 4 };
Bool SuperweaponDefenseCapRefuses( Int finishedDefenses, Int superweapons, Real defensesPerSuperweapon );
// The ration a computer at this rating is held to: the rung's, lowered past Hard (4 up to Hard, 3.16 at Brutal,
// 2.61 at Vicious, 1.94 at Savage, 1.54 at Insane), never under one; 0 still asks none.
Real SuperweaponDefensesAtRating( Int ration, Real rating );
// Only a defence somebody paid for counts.  The Sneak Attack tunnel, its Start and every general's
// copy are the only FS_BASE_DEFENSE templates with no BuildCost: a power drops them for free.
Bool DefenseCountsForSuperweapons( Int buildCost );
// A GLA superweapon knocked down leaves a hole whose worker puts it back 20 seconds later at no
// cost.  Until that rebuild stands the hole counts as the superweapon, or a second one could go
// down on the same allowance in those 20 seconds and the hole would make it two.
Bool RebuildHoleHoldsSuperweapon( Bool rebuildsSuperweapon, Bool rebuildStanding );
// What a computer counts as one of its superweapons, for the defence ration and for its own count
// (AIPlayer's tallyBase) alike: one in the match, or a hole that will put one back for free.
Bool SuperweaponCountsStanding( Bool superweaponInMatch, Bool rebuildHole, Bool rebuildsSuperweapon, Bool rebuildStanding );
Bool ObjectHoldsSuperweapon( Object *obj );
// The silo whose missile No Superweapons or Pro Rules silences is a shop for China's upgrades, not a
// weapon, and is not asked for defences.  Neither is anything a human builds: computerPlayer is
// getPlayerType() == PLAYER_COMPUTER, which every machine and the replay hold alike.
Bool SuperweaponNeedsDefenses( const AsciiString &buildingName, Bool proRules, Int superweaponRestriction,
                               Bool computerPlayer );
// That silo, by name and game setup: a building with upgrades in it and nothing more, for every
// player and every AI.  The InMatch one asks the match being played and is the test anything in
// logic or on screen uses for "is this a superweapon": FS_SUPERWEAPON, less that silo.
Bool SuperweaponSiloIsUpgradeBuilding( const AsciiString &buildingName, Bool proRules, Int superweaponRestriction );
class ThingTemplate;
Bool IsSuperweaponInMatch( const ThingTemplate *tmpl );

// The lobby's income sharing, an IncomeSharing from GameInfo.h: whether a payment is split in this
// match, and each ally's cut when it is split evenly between sharers players.  The earner keeps what
// the cuts leave, so rounding never loses a dollar.
Bool IncomeSharingSplits( Int incomeSharing, Bool fromTechBuilding );
UnsignedInt IncomeAllyShare( UnsignedInt amount, Int sharers );

// The lobby's late income cap (GameLogic::isLateIncomeCap): what hackers, black markets and supply drop
// zones may pay one player, all of them together, so the three armies meet the same figure whatever each
// one builds.  The allowance fills by the second and holds one drop zone round, because a drop zone pays
// two minutes of income at once.  Integers only, so every machine banks the same.
enum
{
	LATE_INCOME_DOLLARS_PER_SECOND = 25,
	LATE_INCOME_WINDOW_SECONDS = 120
};
struct LateIncomeAllowance
{
	UnsignedInt m_credit = 0;			///< dollars left times the ticks in a game second, which keeps the fractions
	UnsignedInt m_filledFrame = 0;		///< the frame m_credit was last filled on
	UnsignedInt m_cutFrame = 0;			///< the last frame a payment came out short, 0 when none has

	/// how much of a payment on this frame goes through; the rest is lost
	UnsignedInt take( UnsignedInt amount, UnsignedInt frame );
	/// a payment came out short within the window: more income buildings would earn nothing
	Bool isAtCap( UnsignedInt frame ) const;
	void xfer( Xfer *xfer );
};

// A skirmish computer player banks its rung's IncomePercent (AIDifficultyProfile) of what it earns by
// playing.  What one payment comes to in a recipient's bank at that percent, rounded down, integer
// only so every machine banks the same.  The bonus applies only when a computer earned it and a
// computer banks it, so a human ally's cut of a computer's income stays plain and a human's income
// never gets it.  Refunds, script grants and transfers between allies do not come through here:
// a bonus on a refund is a queue and cancel money loop.  The score keeper counts the plain amount.
UnsignedInt EarnedAmount( UnsignedInt amount, Int percent );

// The falling-behind bonus a skirmish computer is owed over its rung's percent, in points, with its own
// strength against its strongest living enemy's: 0 while it holds level, rising in a line to
// maxBonus (the profile's IncomeBonusMaxPercent) at a quarter of it and below.  Integers only.
Int IncomeBonusTarget( Int ownStrength, Int strongestEnemyStrength, Int maxBonus );
// The strengths that target is fed: of count living players in list order, worth[i] each and allies[i]
// a bit for every player mutually allied with i, the whole worth of self's side (itself and its allies),
// and the highest whole worth of the other sides, each a leader in list order and the players still
// ungrouped who are its mutual allies.  Free-for-all, every enemy is a side of one.  Whole, not a
// player at a time: averaged, a computer beside a weak human in a two against one read itself behind
// the lone enemy and banked the bonus while its side outnumbered him.
void IncomeSideWorths( const Int *worth, const PlayerMaskType *allies, Int count, Int self, Int *ownWorth, Int *strongestEnemyWorth );
// One weighing's move from the bonus it has toward that target, at most maxBonus over
// AI_INCOME_BONUS_STEPS rounded up, so every ceiling is reached in the same number of weighings.
Int IncomeBonusStep( Int bonus, Int target, Int maxBonus );
// What a skirmish computer banks in percent: its rung's IncomePercent plus the falling-behind bonus where
// the match gives them (Player::hasAIBonuses), and 100, a human's, elsewhere.
Int SkirmishAIIncomePercent( Bool hasBonuses, Int ratedPercent, Int bonus );

// Pro Rules, PRO-RULES.md: what every skirmish and network match refuses whoever plays it.
// GameLogic::isProRules() says whether a match is under them; these say what they cover, by name
// or by type, so a test can ask them without a match.
enum SpecialPowerType : Int;
class Player;
Bool ProRulesBanThing( const AsciiString &templateName );
Bool ProRulesExemptSuperweapon( const AsciiString &templateName );
Bool ProRulesBanRider( const AsciiString &riderTemplateName );

class SpecialPowerTemplate;

// Rule 15: nobody fires a Carpet Bomb below this rank.
enum { PRO_RULES_CARPET_BOMB_RANK = 3 };

// rules 6 and 12 to 14
Bool ProRulesBanUpgrade( const AsciiString &upgradeName );
// rules 2 and 15, for a player of this rank
Bool ProRulesBanSpecialPower( SpecialPowerType specialPowerType, Int rankLevel );
// the one above asked about the match being played, and about the player's own rank; it also
// refuses a missile SuperweaponMissileSilencedInMatch silences
Bool ProRulesRefuseSpecialPower( const Player *player, const SpecialPowerTemplate *power );

// The silo's missile under Pro Rules or under the lobby's No Superweapons: the silo stands for its
// upgrades and the missile is no special power at all (SpecialPowerModule::getSpecialPower), so it
// is never armed, listed, counted down, announced or fired.  Both read game setup only, the same on
// every machine.
Bool SuperweaponMissileSilenced( SpecialPowerType specialPowerType, Bool proRules, Int superweaponRestriction );
Bool SuperweaponMissileSilencedInMatch( const SpecialPowerTemplate *power );
// A mod gives a general's power any free type: Rise of the Reds' Bulldog turret has the nuke
// general's missile.  Bought with a science and counted down for nobody, it is no silo's missile.
Bool IsGeneralsPowerOfMissileType( SpecialPowerType specialPowerType, ScienceType requiredScience, Bool publicTimer );
// Its launch is the nuke everybody is warned of and a computer player scatters from.
Bool IsSiloMissile( const SpecialPowerTemplate *power );

// Rule 9: no foundation this close to an enemy building, edge to edge.  The same 300 world units
// the derrick cluster rules measure with, which is also more than a Patriot or a Stinger Site
// reaches on the ground, so a scaffold wall cannot be laid under an enemy's own defences.
enum { PRO_RULES_ENEMY_STRUCTURE_CLEARANCE = 300 };
// The Sneak Attack is a general's power meant for the enemy's base, not a scaffold: rule 9 leaves it out.
Bool ProRulesIsSneakAttackTunnel( const AsciiString &templateName );

// Rule 16: a player may have this many Patriots, Gatling Cannons and Stinger Sites around one cluster
// of oil derricks.  A cluster is every derrick reachable from another in steps no longer than the
// radius, and a structure whose centre is within the radius of any derrick in it belongs to it.
// Rule 17 allows tunnels without a cap, so it needs no check at all.
enum { PRO_RULES_DERRICK_CLUSTER_RADIUS = 300, PRO_RULES_DEFENSES_PER_DERRICK_CLUSTER = 2 };
Bool ProRulesIsOilDerrick( const AsciiString &templateName );
Bool ProRulesIsDerrickDefense( const AsciiString &templateName );
// How many of the defenses belong to the cluster the spot belongs to, 0 when no derrick is in reach
Int ProRulesCountDerrickClusterDefenses( const Coord2D &spot, const Coord2D *derricks, Int derrickCount,
																				 const Coord2D *defenses, Int defenseCount );

static const Int NUM_HOTKEY_SQUADS = 10;

enum { NO_HOTKEY_SQUAD = -1 };

//
// The control group keys hand out squad numbers 0 through NUM_HOTKEY_SQUADS-1, and every place
// that turns a key message into a squad number has to say so the same way.  One of them said
// "1 through 10" instead, which is the same count of numbers and none of the right ones.
//
inline Bool isValidHotkeySquadIndex( Int squadNumber )
{
	return squadNumber >= 0 && squadNumber < NUM_HOTKEY_SQUADS;
}

/// a group panel reinforcement's squad tag (Player::squadTag): a hotkey squad on one of a Player's seats
inline Bool isValidSquadTag( Int tag )
{
	return tag >= 0 && tag < MAX_PLAYER_COUNT * NUM_HOTKEY_SQUADS;
}

//
// A network command names the object it acts on by id, and an id is only a number - nothing in the
// message ties it to the machine that sent it, so a doctored one can name any object on the map,
// including one it does not own.  The dispatcher runs whatever it is handed, so the ownership
// question has to be asked there.  This compares identity and never looks inside either player.
//
class Player;
inline Bool isPlayerCommandingOwnObject( const Player *commandingPlayer, const Player *objectController )
{
	return commandingPlayer != NULL && commandingPlayer == objectController;
}

// ------------------------------------------------------------------------------------------------
typedef Int PlayerIndex;
#define PLAYER_INDEX_INVALID -1

// ------------------------------------------------------------------------------------------------
class KindOfPercentProductionChange : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(KindOfPercentProductionChange, "KindOfPercentProductionChange")		
public:
	KindOfMaskType		m_kindOf;
	Real							m_percent;
	UnsignedInt				m_ref;
};
EMPTY_DTOR(KindOfPercentProductionChange)

// ------------------------------------------------------------------------------------------------
struct SpecialPowerReadyTimerType
{
	SpecialPowerReadyTimerType()
	{
		clear();
	}
	void clear( void )
	{
		m_readyFrame = 0xffffffff;
		m_templateID = INVALID_ID;
	};

	UnsignedInt m_templateID;   ///< The ID of the specialpower template associated with this timer... no dupes allowed
	UnsignedInt m_readyFrame;   ///< on what game frame will this special power be ready?
};



// ------------------------------------------------------------------------------------------------
typedef std::hash_map< PlayerIndex, Relationship, std::hash<PlayerIndex>, std::equal_to<PlayerIndex> > PlayerRelationMapType;
class PlayerRelationMap : public MemoryPoolObject,
													public Snapshot
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( PlayerRelationMap, "PlayerRelationMapPool" )	

public:

	PlayerRelationMap( void );
	// virtual destructor provided by memory pool object

	/** @todo I'm jsut wrappign this up in a nice snapshot object, we really should isolate
		* m_map from public access and make access methods for our operations */
	PlayerRelationMapType m_map;

	/* Every "is that unit my enemy" asked in a fight ends in a hash lookup on this map, keyed by a
		 player index that is never more than fifteen: 3% of a 530-unit battle. The map stays the saved
		 form; this array is the same contents indexed directly, and every write goes through the three
		 calls below so the two cannot drift. */
	Bool lookup( PlayerIndex index, Relationship *r ) const
	{
		if (index < 0 || index >= MAX_PLAYER_COUNT)
		{
			PlayerRelationMapType::const_iterator it = m_map.find( index );
			if (it == m_map.end())
				return FALSE;
			*r = (*it).second;
			return TRUE;
		}
		if (!m_present[index])
			return FALSE;
		*r = m_dense[index];
		return TRUE;
	}
	void assign( PlayerIndex index, Relationship r );
	Bool remove( PlayerIndex index );
	void removeAll( void );

protected:

	virtual void crc( Xfer *xfer );
	virtual void xfer( Xfer *xfer );
	virtual void loadPostProcess( void );

	Relationship m_dense[ MAX_PLAYER_COUNT ];
	Bool m_present[ MAX_PLAYER_COUNT ];

};

// ----------------------------------------------------------------------------------------------
/**
	A "Player" as an entity that contains the persistent info of the Player, as well as containing 
	transient mission data.

	Some of the Player's attributes persist between missions, whereas others are "transient" and only 
	have meaning in a mission, wherein they change a lot (current tech tree state, current buildings 
	built, units trained, money, etc). (For clarity of nomenclature, we'll refer to all "persistent"
	vs "non-persistent" attributes, since "transient" has an unclear duration.)

	A "Player" consists of an entity controlling a single set of units in a mission. 
	A Player may be human or computer controlled. 

	All Players have a (transient) "Player Index" associated which allows us to do some shorthand for
	representing Players in some cases (mainly in bitfields). This is always a 0-based
	number (-1 is used as an illegal index). Note that a logical conclusion of this
	is that it makes it desirable to limit the maximum number of simultaneous Players
	to 32, but that seems quite reasonable.

	All persistent data associated with the Player will be saved to local storage and/or 
	synchronized with one of our servers for online play. 

	Note, simple accessor methods are omitted for brevity... for now, you may infer
	them from the data structures.

	Note also that the class (and the relevant subclasses) are almost certainly incomplete;
	a short perusal of the RA2 equivalent class(es) have waaay more tweaky data fields,
	some of which will probably be necessary (in some form, at some point), some of
	which won't ever be necessary. Rather than trying to guess at all of them here,
	we're limiting the initial setup to be the almost-certainly-necessary, filling in
	the extra things as needed. (Note that most of these will be non-persistent!)
*/
class Player : public Snapshot
{
public:

	Player( Int playerIndex );
	virtual ~Player();

	void update();			///< player update opportunity
	
	void newMap();			///< player after map loaded opportunity
	
	void init(const PlayerTemplate* pt);
	void initFromDict(const Dict* d);
	void setDefaultTeam(void);

	inline UnicodeString getPlayerDisplayName() { return m_playerDisplayName; }
	inline NameKeyType getPlayerNameKey() const { return m_playerNameKey; }

	inline AsciiString getSide() const { return m_side; }
	inline AsciiString getBaseSide() const { return m_baseSide; }

	inline const PlayerTemplate* getPlayerTemplate() const { return m_playerTemplate;	}
	/// return the Player's Handicap sub-object
	inline const Handicap *getHandicap() const { return &m_handicap; }
	inline Handicap *getHandicap() { return &m_handicap; }
	/// the lobby's handicap as a factor, exactly 1 for a seat without one
	inline Real getLobbyHandicap() const { return m_handicap.getGenericHandicap( Handicap::MAXHEALTH ); }
	/// a special power's reload in frames for this seat: the template's own at no handicap and no AI bonus
	UnsignedInt getSpecialPowerReloadTime( const SpecialPowerTemplate *temp ) const;

	/// a skirmish computer in a match that gives its rating's bonuses, on a map that does not script its opponents itself
	Bool hasAIBonuses() const;
	/// one of its rating's bonuses in percent, 0 for everybody else
	Real getAIStatPercent( AIStat stat ) const;
	/// the same as a factor, 1 for everybody else
	Real getAIStatFactor( AIStat stat ) const { return 1.0f + getAIStatPercent( stat ) * 0.01f; }

	/// return the Player's Money sub-object
	inline Money *getMoney() { return &m_money; }
	inline const Money *getMoney() const { return &m_money; }
	/// steady income - a supply run, a hacker's payout, a derrick's - banked and scored, and split with the allies when the lobby's income sharing covers it.  Returns what the payment came to, all banks together
	UnsignedInt earnIncome( UnsignedInt amount, Bool fromTechBuilding );
	/// money made by playing that nobody shares - a capture bonus, a crate, a bounty, stolen cash - banked and scored.  Returns what it came to
	UnsignedInt earnMoney( UnsignedInt amount );
	/// what the lobby's late income cap lets through of a hacker's, a black market's or a drop zone's payment; all of it when the box is off
	UnsignedInt capLateIncome( UnsignedInt amount );
	/// the cap is on and has cut this player's payments lately
	Bool isLateIncomeAtCap( void ) const;
	/// what this player banks of what it earns by playing, in percent: its rung's IncomePercent plus its falling-behind bonus for a skirmish AI, 100 for anyone else
	Int incomePercent( void );

	UnsignedInt getSupplyBoxValue();///< Many things can affect the alue of a crate, but at heart it is a GlobalData ratio.

	inline Energy *getEnergy() { LOGIC_WINDOW_READ( WINDOW_PLAYER_STATE ); return &m_energy; }
	inline const Energy *getEnergy() const { LOGIC_WINDOW_READ( WINDOW_PLAYER_STATE ); return &m_energy; }

	// adds a power bonus to this player because of energy upgrade at his power plants
	inline void addPowerBonus(Object *obj) { m_energy.addPowerBonus(obj); }
	inline void removePowerBonus(Object *obj) { m_energy.removePowerBonus(obj); }

	inline ResourceGatheringManager *getResourceGatheringManager(){ return m_resourceGatheringManager; }
	inline TunnelTracker* getTunnelSystem(){ return m_tunnelSystem; }

	inline Color getPlayerColor() const { return m_color; }
	inline Color getPlayerNightColor() const { return m_nightColor;}
	/// return the type of controller
	inline PlayerType getPlayerType() const { return m_playerType; }
	void setPlayerType(PlayerType t, Bool skirmish);

	inline PlayerIndex getPlayerIndex() const { return m_playerIndex; }

	/// return a bitmask that is unique to this player.
	inline PlayerMaskType getPlayerMask() const { return playerIndexToMask( m_playerIndex ); }
	
	/// a convenience function to test the ThingTemplate against the players canBuild flags
	/// called by canBuild
	Bool allowedToBuild(const ThingTemplate *tmplate) const;

	/// true if we have the prereqs for this item
	Bool canBuild(const ThingTemplate *tmplate) const;

	// Can we afford to build?
	Bool canAffordBuild( const ThingTemplate *whatToBuild ) const;
  
  // Check MaxSimultaneousOfType
  // unitsPerOrder is what one queue entry delivers at the factory asking (QuantityModifier), 1 without one
  Bool canBuildMoreOfType( const ThingTemplate *whatToBuild, Int unitsPerOrder = 1 ) const;
  Int countUnitsTowardCap( void ) const;	///< units standing and queued, what the lobby's unit limit is checked against
  
	/// Difficulty level for this player.
	GameDifficulty getPlayerDifficulty(void) const;

	/** return the player's command center. (must be one of his "normal" ones,
			not a captured one.)
			if he has none, return null. 
			if he has multiple, return one arbitrarily. */
	Object* findNaturalCommandCenter();
	
	Object* findAnyExistingObjectWithThingTemplate( const ThingTemplate *thing );

	// Finds a short-cut firing special power of specified type returning the first ready power or 
	// the most ready if none ready.
	Object* findMostReadyShortcutSpecialPowerOfType( SpecialPowerType spType );
	
	//Find specified thing template's most ready weapon.
	Object* findMostReadyShortcutWeaponForThing( const ThingTemplate *thing, UnsignedInt &mostReadyPercentage );
	Object* findMostReadyShortcutSpecialPowerForThing( const ThingTemplate *thing, UnsignedInt &mostReadyPercentage );

	// Finds a short-cut firing special power of any type arbitrarily.
	Bool hasAnyShortcutSpecialPower();

	// Counts available shortcut special power of specified type that can fire now.
	Int countReadyShortcutSpecialPowersOfType( SpecialPowerType spType );

	/// return t if the player has the given science, either intrinsically, via specialization, or via capture.
	Bool hasScience(ScienceType t) const;
	Bool isScienceDisabled( ScienceType t ) const;	///< Can't purchase this science because of script reasons.
	Bool isScienceHidden( ScienceType t ) const;		///< This science is effectively hidden due to  script reasons.

	//Allows scripts to make specific sciences available, hidden, or disabled. 
	void setScienceAvailability( ScienceType science, ScienceAvailabilityType type );

	ScienceAvailabilityType getScienceAvailabilityTypeFromString( const AsciiString& name );

	/// return t iff the player has all sciences that are prereqs for knowing the given science
	Bool hasPrereqsForScience(ScienceType t) const;

	Bool hasUpgradeComplete( const UpgradeTemplate *upgradeTemplate ) const;		///< does player have totally done and produced upgrade
	Bool hasUpgradeComplete( UpgradeMaskType testMask ) const;		///< does player have totally done and produced upgrade
	UpgradeMaskType getCompletedUpgradeMask() const { return m_upgradesCompleted; }	///< get list of upgrades that are completed
	Bool hasUpgradeInProduction( const UpgradeTemplate *upgradeTemplate );		///< does player have this upgrade in progress right now
	Upgrade *addUpgrade( const UpgradeTemplate *upgradeTemplate,
											 UpgradeStatusType status );		///< add upgrade, or update existing upgrade status
	void removeUpgrade( const UpgradeTemplate *upgradeTemplate );	///< remove thsi upgrade from us

	/** find upgrade, NOTE, the upgrade may *NOT* be "complete" and therefore "active", it could be in production
	  This function is for actually retrieving the Upgrade.  To test existance, use the fast bit testers hasUpgradeX()
	*/
	Upgrade *findUpgrade( const UpgradeTemplate *upgradeTemplate );

	void onUpgradeCompleted( const UpgradeTemplate *upgradeTemplate );				///< An upgrade just finished, do things like tell all objects to recheck UpgradeModules
	void onUpgradeRemoved(){}					///< An upgrade just got removed, this doesn't do anything now.
 
#if defined(_DEBUG) || defined(_INTERNAL)
	/// Prereq disabling cheat key
	void toggleIgnorePrereqs(){ m_DEMO_ignorePrereqs = !m_DEMO_ignorePrereqs; }
	Bool ignoresPrereqs() const { return m_DEMO_ignorePrereqs; }

	/// No cost building cheat key
	void toggleFreeBuild(){ m_DEMO_freeBuild = !m_DEMO_freeBuild; }
	Bool buildsForFree() const { return m_DEMO_freeBuild; }

#endif

	/// the console's single-player cheats; only the toggles are kept here, the one-shots just act
	Bool hasCheat( CheatKind kind ) const { return BitTest( m_cheats, 1 << kind ); }
	void toggleCheat( CheatKind kind ) { m_cheats ^= 1 << kind; }

	/// No time building cheat key
	void toggleInstantBuild(){ toggleCheat( CHEAT_INSTANT_BUILD ); }
	Bool buildsInstantly() const { return hasCheat( CHEAT_INSTANT_BUILD ); }

	///< Power just changed at all.  Didn't make two functions so you can't forget to undo something you didin one of them.
	///< @todo Can't do edge trigger until after demo; make things check for power on creation
	void onPowerBrownOutChange( Bool brownOut );


	///< one of my command centers just fired a special power, let us reset timers for all command centers.
	void resetOrStartSpecialPowerReadyFrame( const SpecialPowerTemplate *temp );
	///< my new command center wants to init his timers to the status quo
	UnsignedInt getOrStartSpecialPowerReadyFrame( const SpecialPowerTemplate *temp);
	///< the shared timer's ready frame without starting one; FALSE when none runs yet
	Bool peekSpecialPowerReadyFrame( const SpecialPowerTemplate *temp, UnsignedInt *frame ) const;
	void expressSpecialPowerReadyFrame( const SpecialPowerTemplate *temp, UnsignedInt frame );
	void addNewSharedSpecialPowerTimer( const SpecialPowerTemplate *temp, UnsignedInt frame );


	void addRadar( Bool disableProof );///< One more producer of Radar exists
	void removeRadar( Bool disableProof );///< One less thing produces radar
	void disableRadar();	///< No matter how many radar producers I have, I do not have radar
	void enableRadar();	///< remove the restriction imposed by disableRadar
	void jamRadarUntil( UnsignedInt frame );	///< an enemy's electronic blinding: no radar at all, disable proof or not, before this frame
	Bool hasRadar() const;///< A positive number of radar producers, plus my radar is not disabled
	Bool okToPlayRadarEdgeSound();///< just like it "sounds"
	//Battle plans effect the players abilities... so may as well add it here. Also
	//it's possible for multiple strategy centers to have the same plan, so we need
	//to keep track of that like radar. Keep in mind multiple strategy centers with
	//same plan do not stack, but different strategy centers with different plans do.
	void changeBattlePlan( BattlePlanStatus plan, Int delta, const BattlePlanBonuses *bonus );
	Int getNumBattlePlansActive() const { return m_bombardBattlePlans + m_holdTheLineBattlePlans + m_searchAndDestroyBattlePlans; }
	Int getBattlePlansActiveSpecific( BattlePlanStatus plan ) const;
	const BattlePlanBonuses *getBattlePlanBonuses() const { return m_battlePlanBonuses; }	///< NULL with no plan; read by the mismatch dump
	void applyBattlePlanBonusesForObject( Object *obj ) const;	//New object or converted object gaining our current battle plan bonuses.
	void removeBattlePlanBonusesForObject( Object *obj ) const; //Object left team
	void applyBattlePlanBonusesForPlayerObjects( const BattlePlanBonuses *bonus ); //Battle plan bonuses changing, so apply to all of our objects!
	Bool doesObjectQualifyForBattlePlan( Object *obj ) const;

	// If apply is false, then we are repealing already granted bonuses.
	// Note: Should only be called by Object.
	void friend_applyDifficultyBonusesForObject(Object* obj, Bool apply) const;

	/// Decrement the ref counter on the typeof production list node
	void removeKindOfProductionCostChange(KindOfMaskType kindOf, Real percent);
	/// add type of production cost change (Used for upgrades)
	void addKindOfProductionCostChange( KindOfMaskType kindOf, Real percent);
	/// Returns production cost change based on typeof (Used for upgrades)
	Real getProductionCostChangeBasedOnKindOf( KindOfMaskType kindOf ) const;

	/** Return bonus or penalty for construction of this thing (ThingTemplate::getNameKey).
	*/
	Real getProductionCostChangePercent( NameKeyType buildTemplateNameKey ) const;

	/** Return bonus or penalty for construction of this thing (ThingTemplate::getNameKey).
	*/
	Real getProductionTimeChangePercent( NameKeyType buildTemplateNameKey ) const;

	/** Return starting veterancy level of a newly built thing of this type (ThingTemplate::getNameKey)
	*/
	VeterancyLevel getProductionVeterancyLevel( NameKeyType buildTemplateNameKey ) const;

	// Friend function for the script engine's usage.
	void friend_setSkillset(Int skillSet);

	/**
		the given object has just become (or just ceased to be) a member of one of our teams (or subteams)
	*/
	void becomingTeamMember(Object *obj, Bool yes, Bool objectXferLoad = false);

	/**
		this is called when the player becomes the local player (yes==true)
		or ceases to be the local player (yes==false). you can't stop this
		from happening; you can only react to it.
	*/
	void becomingLocalPlayer(Bool yes);

	/// Is this player the local player?
	Bool isLocalPlayer() const;

	/// this player should be listed in the score screen.
	void setListInScoreScreen(Bool listInScoreScreen);

	/// return TRUE if this player should be listed in the score screen.
	Bool getListInScoreScreen();

	/// A unit was just created and is ready to control
	void onUnitCreated( Object *factory, Object *unit );

	/// A team is about to be destroyed.
	void preTeamDestroy( const Team *team );

	/// Is the nearest supply source safe?
	Bool isSupplySourceSafe( Int minSupplies );

	/// Is a supply source attacked?
	Bool isSupplySourceAttacked( void );

	/// Set delay between team production.
	void setTeamDelaySeconds(Int delay);

	/// Have the team guard a supply center.
	void guardSupplyCenter( Team *team, Int minSupplies );

	virtual Bool computeSuperweaponTarget(const SpecialPowerTemplate *power, Coord3D *pos, Int playerNdx, Real weaponRadius); ///< Calculates best pos for weapon given radius.

	/// Get the enemy an ai player is currently focused on.  NOTE - Can be NULL.
	Player  *getCurrentEnemy( void );
	void noteTeamRequest( Int kind, Int from, Int enemy, const Coord3D *pos );	///< an ally's request, for this player's AI if it has one (aiPostTeamRequest)
	void noteStrikeLaunched( const Player *launcher );	///< the word of a superweapon launch every seat hears, for this player's AI if it has one

	/// Is this player a skirmish ai player?
	Bool isSkirmishAIPlayer( void );
	Bool aiRunsOwnAI( void ) const;		///< a computer player on the fork's AI (AIPlayer::runsOwnAI); FALSE for a human and for EA's AI
	AIPlayer *getAIPlayer( void ) const { return m_ai; }	///< NULL for a human
	Bool isForkMapComputer( void ) const;	///< any computer player, the civilians included, in a match on a map the fork's AI plays (SidesList::forkAIMap)

	/// Have the ai check for bridges.
	virtual Bool checkBridges(Object *unit, Waypoint *way);

	/// The skirmish approach this player's team should take: the script's choice, unless the AI reads the map.
	AsciiString chooseApproachLabel(const Coord3D *from, const AsciiString &requested, Int pathSuffix, Team *team = NULL);	///< team: what goes, for the guns it fears

	/// TRUE when the AI parks this team to go out with the rest of its wave instead of on its own.
	Bool holdTeamForWave(Team *team, const AsciiString &approach, Int pathSuffix);

	/// A team about to walk the path from way as one group: the AI flies its helicopters later, at their own pace.
	void holdWaveAircraft(AIGroup *group, const Waypoint *way);

	/// TRUE when the AI parks this team instead of letting a script send it hunting or at an area from home.
	Bool gateTeamAttack(Team *team, const char *cause);

	/// One of this player's units died; the AI keeps count of the ones that died alone.
	void onUnitLost(const Object *obj);

	/// TRUE for an Ambulance the AI drives behind its army; it cleans only the hazards the AI sends it to.
	Bool isAIDutyAmbulance(const Object *obj) const;

	/// Get the center of the ai's base.
	virtual Bool getAiBaseCenter(Coord3D *pos);

	/// Have the ai check for bridges.
	virtual void repairStructure(ObjectID structureID);

	/// a structuer was just created, but is under construction
	void onStructureCreated( Object *builder, Object *structure );

	/// a structure that was under construction has become completed
	void onStructureConstructionComplete( Object *builder, Object *structure, Bool isRebuild );

	/// a structure that was created has been pre-emptively removed and shouldn't be counted in the score.
	void onStructureUndone(Object *structure);

	/**
		a convenience routine to count the number of owned objects that match a set of ThingTemplates.
		You input the count and an array of ThingTemplate*, and provide an array of Int of the same
		size. It fills in the array to the correct counts. It reads the per-template member lists
		below instead of walking every team, and gives the walk's answer at every call.
	*/
	void countObjectsByThingTemplate(Int numTmplates, const ThingTemplate* const * things, Bool ignoreDead, Int *counts, Bool ignoreUnderConstruction = TRUE ) const;

	/**
		the per-template member lists follow the team member lists: an object is in them exactly
		while it sits on a team whose prototype this player controls. becomingTeamMember and
		TeamPrototype::setControllingPlayer are the only callers.
	*/
	void addTemplateCountMember(Object *obj);
	void removeTemplateCountMember(Object *obj);

	/// whether any member of our teams, dead or alive, has a template equivalent to tmpl
	Bool hasTemplateMember(const ThingTemplate *tmpl) const;

	/// countObjectsByThingTemplate over every template of the list, summed
	Int countObjectsOfTypes(const ObjectTypes &types, Bool ignoreDead) const;

	/// the build cost of our members inside the area that are neither inert nor effectively dead
	Int countBuildCostInside(const PolygonTrigger *trig) const;

	/**
		simply returns the number of buildings owned by this player
	*/
	Int countBuildings(void);

	/**
		simply returns the number of objects owned by this player with a specific KindOfMaskType
	*/
	Int countObjects(KindOfMaskType setMask, KindOfMaskType clearMask);
	
	/// Returns the closest of a given type to the given object
	Object *findClosestByKindOf( Object *queryObject, KindOfMaskType setMask, KindOfMaskType clearMask );

	/**
		a convenience routine to quickly check if any buildings are owned.
	*/
	Bool hasAnyBuildings(void) const;

	/**
		a convenience routine to quickly check if any buildings with a specific KindOfType flag are owned.
	*/
	Bool hasAnyBuildings(KindOfMaskType kindOf) const;

	/**
		a convenience routine to quickly check if any units are owned.
	*/
	Bool hasAnyUnits(void) const;

	/**
		a convenience routine to quickly check if any objects are owned.
	*/
	Bool hasAnyObjects(void) const;

	/**
		a convenience routine to quickly check if any buildfacilities are owned.
	*/
	Bool hasAnyBuildFacility(void) const;

	/**
		a convenience routine to quickly update the state flags on all teams.
	*/
	void updateTeamStates(void);

	/**
		This player will heal everything owned by it
	*/
	void healAllObjects();

	/**
		* Iterate all objects that this player has
		*/	
	void iterateObjects( ObjectIterateFunc func, void *userData ) const;

	/**
		return this player's "default" team.
	*/
	Team *getDefaultTeam() { DEBUG_ASSERTCRASH(m_defaultTeam!=NULL,("default team is null")); return m_defaultTeam; }
	const Team *getDefaultTeam() const { DEBUG_ASSERTCRASH(m_defaultTeam!=NULL,("default team is null")); return m_defaultTeam; }

	void setBuildList(BuildListInfo *pBuildList);			///< sets the build list.
	BuildListInfo *getBuildList( void ) { return m_pBuildList; }		///< returns the build list. (build list might be modified by the solo AI)
	void addToBuildList(Object *obj);			///< Adds this to the build list.	 Used for factories placed instead of in build list.
	void addToPriorityBuildList(AsciiString templateName, Coord3D *pos, Real angle);			///< Adds this to the build list.	 Used for factories placed instead of in build list.

	/// get the relationship between this->that. 
	Relationship getRelationship(const Team *that) const;
	Bool hasTeamRelationships() const;		///< does any single team get a relationship of its own?

	/// set the relationship between this->that. (note that this doesn't affect the that->this relationship.)
	void setPlayerRelationship(const Player *that, Relationship r);
	Bool removePlayerRelationship(const Player *that);
	void setTeamRelationship(const Team *that, Relationship r);
	Bool removeTeamRelationship(const Team *that);

	void addTeamToList(TeamPrototype* team);
	void removeTeamFromList(TeamPrototype* team);

	typedef std::list<TeamPrototype*> PlayerTeamList;
	inline const PlayerTeamList* getPlayerTeams() const { return &m_playerTeamPrototypes; }

	inline Int getMpStartIndex(void) {return m_mpStartIndex;}

	/// Set that all units should begin hunting.
	void setUnitsShouldHunt(Bool unitsShouldHunt, CommandSourceType source);
	Bool getUnitsShouldHunt() const { return m_unitsShouldHunt; }
	
	/// All of our units are new spied upon; they sight for the given enemy
	void setUnitsVisionSpied( Bool setting, KindOfMaskType whichUnits, PlayerIndex byWhom );
	/// Put a unit joining (or leaving) this player under (or out of) every spy vision now on against it
	void applyVisionSpies( Object *obj, Bool setting ) const;

	/// Destroy all of the teams for this player, causing him to DIE.
	void killPlayer(void);

	/// Give up: hand everything to a living ally when giveToAlly and one exists, then die.  A
	/// human's surrender message and a hopeless skirmish AI both end here.
	void surrender(Bool giveToAlly);

	/// Enabled/Disable all objects of type templateTypeToAffect
	void setObjectsEnabled(AsciiString templateTypeToAffect, Bool enable);

	/// Build an instance of a specific team.  Gets passed to aiPlayer.
	void buildSpecificTeam(TeamPrototype *teamProto);

	/// Build an instance of a specific building.  Gets passed to aiPlayer.
	void buildSpecificBuilding(const AsciiString &thingName);

	/// Build a building near a supply dump with at least cash.  Gets passed to aiPlayer.
	void buildBySupplies(Int minimumCash, const AsciiString &thingName);
	
	/// Build an instance of a specific building nearest specified team.  Gets passed to aiPlayer.
	void buildSpecificBuildingNearestTeam( const AsciiString &thingName, const Team *team );

	/// Build an upgrade.  Gets passed to aiPlayer.
	void buildUpgrade(const AsciiString &upgrade);

	/// Build base defense on front or flank of base.  Gets passed to aiPlayer.
	void buildBaseDefense(Bool flank);

	/// Build structure type on front or flank of base.  Gets passed to aiPlayer.
	void buildBaseDefenseStructure(const AsciiString &thingName, Bool flank);

	/// Recruits an instance of a specific team.  Gets passed to aiPlayer.
	void recruitSpecificTeam(TeamPrototype *teamProto, Real recruitRadius);

	/// Calculates the closest construction zone location based on a template. Gets plassed to aiPlayer
	Bool calcClosestConstructionZoneLocation( const ThingTemplate *constructTemplate, Coord3D *location );

	/// Enable/Disable the construction of units
	Bool getCanBuildUnits(void) { return m_canBuildUnits; }
	void setCanBuildUnits(Bool canProduce) { m_canBuildUnits = canProduce; }
	
	/// Enable/Disable the construction of base buildings.
	Bool getCanBuildBase(void) { return m_canBuildBase; }
	void setCanBuildBase(Bool canProduce) { m_canBuildBase = canProduce; }

	/// Transfer all assets from player that to this
	void transferAssetsFromThat(Player* that);
	
	/// Sell everything this player owns.
	void sellEverythingUnderTheSun(void);

	void garrisonAllUnits(CommandSourceType source);
	void ungarrisonAllUnits(CommandSourceType source);

	void setUnitsShouldIdleOrResume(Bool idle);
	
	Bool isPlayableSide( void ) const;

	Bool isPlayerObserver( void ) const; // Favor !isActive() - this is used for Observer GUI mostly, not in-game stuff
	Bool isPlayerDead(void) const; // Favor !isActive() - this is used so OCLs don't give us stuff after death.
	Bool isPlayerActive(void) const;

	Bool didPlayerPreorder( void ) const { return m_isPreorder; }

	/// Grab the scorekeeper so we can score up in here!
	ScoreKeeper* getScoreKeeper( void ) { return &m_scoreKeeper; }

	/// time to create a hotkey team based on this GameMessage
	void processCreateTeamGameMessage(Int hotkeyNum, GameMessage *msg);

	/// time to select a hotkey team based on this GameMessage
	void processSelectTeamGameMessage(Int hotkeyNum, GameMessage *msg);

	// add to the player's current selection this hotkey team.
	void processAddTeamGameMessage(Int hotkeyNum, GameMessage *msg);

	// returns an AIGroup object that is the currently selected group.
	void getCurrentSelectionAsAIGroup(AIGroup *group);

	// sets the currently selected group to be the given AIGroup
	void setCurrentlySelectedAIGroup(AIGroup *group);

	// adds the given AIGroup to the current selection of this player.
	void addAIGroupToCurrentSelection(AIGroup *group);

	// return the requested hotkey squad of a seat (a co-op mission's, COOP-MISSIONS.md; 0 for every other
	// game).  An explicit seat, never the active one, because the client asks it about its own.
	Squad *getHotkeySquad(Int squadNumber, Int seat = 0);

	/* Seats.  A co-op mission's Player is driven from several network slots, and each keeps its own
		 selection and ten hotkey squads, so one seat's orders never move another's units.  Seat 0 is the
		 Player's own m_squads and m_currentSelection, the only seat of every other Player.  The logic
		 works on the active seat, which logicMessageDispatcher sets to the sender's for one message and
		 puts back to 0 after it. */
	void setSeatCount( Int count );
	Int getSeatCount() const { return 1 + (Int)m_extraSeats.size(); }
	void setActiveSeat( Int seat ) { m_activeSeat = (seat > 0 && seat < getSeatCount()) ? seat : 0; }
	Int getActiveSeat() const { return m_activeSeat; }
	// last seat standing: a seat that quit or forfeited is marked, and the Player surrenders only once
	// every seat is.  markSeatGone answers whether that was the last one.
	Bool markSeatGone( Int seat );
	Bool isSeatGone( Int seat ) const { return seat >= 0 && seat < 32 && (m_seatsGone & (1u << seat)) != 0; }

	// the orders this player has lined up with shift (fork)
	OrderQueue *getOrderQueue() { return &m_orderQueue; }
	const OrderQueue *getOrderQueue() const { return &m_orderQueue; }

	// return the hotkey squad that a unit is in on a seat, or NO_HOTKEY_SQUAD if it isn't in one.
	Int getSquadNumberForObject(const Object *objToFind, Int seat = 0) const;
	
	// remove an object from any hotkey squads that its in.
	void removeObjectFromHotkeySquad(Object *objToRemove);

	/* Group panel reinforcements name their squad by a tag: seat * NUM_HOTKEY_SQUADS + the hotkey number,
		 so a shared Player's seats (Captain, co-op) each fill their own squads; on seat 0 the tag is the
		 hotkey number itself.  The functions below that take a squad take this tag. */
	static Int squadTag( Int seat, Int squad ) { return seat * NUM_HOTKEY_SQUADS + squad; }
	Int getActiveSquadTag( Int squad ) const { return squadTag( m_activeSeat, squad ); }

	// group panel (fork).  The centre of a hotkey squad's live members.  Reinforcements still walking
	// to it are left out unless they are all that is left, and a member in a tunnel counts from where
	// it is going, not the mouth it is waiting in.  FALSE when there is nobody to walk to.
	Bool getHotkeySquadCentroid( Int squadTag, Coord3D *centroid );
	// this player's finished factory that can queue the unit now: shortest queue, then nearest to
	// squadCentre (left out when it is NULL), then lowest ObjectID.  NULL when none can.
	Object *findFactoryForGroupUnit( const ThingTemplate *unit, const Coord3D *squadCentre ) const;
	// obj is this player's live factory and can queue the unit now: the build button's canMakeUnit
	// test, and its bar offers the button.  findFactoryForGroupUnit's filter, and the sidebar's pick.
	Bool factoryTakesGroupUnit( Object *obj, const ThingTemplate *unit ) const;
	// a unit the group panel ordered just came out: it joins the squad and attack moves to its
	// centre.  An empty squad leaves it on the factory's rally point.
	void sendReinforcementToSquad( Object *unit, Int squad );
	// a reinforcement went idle: re-sent once if the squad moved off, otherwise it has arrived
	void onReinforcementIdle( Object *unit );
	// a reinforcement still on a tunnel trip is pointed at the squad again before it picks a mouth,
	// and again before the walk out of that mouth.  Once only, the same retarget as the idle one.
	void refreshReinforcementTunnel( Object *unit );
	// units queued for the squad in this player's factories plus those walking to it
	Int countGroupReinforcements( Int squad ) const;

	void setAttackedBy( Int playerNdx );
	Bool getAttackedBy( Int playerNdx ) const;
	UnsignedInt getAttackedFrame(void) {return m_attackedFrame;}  // Return last frame attacked.

	Real getCashBounty() const { return m_cashBountyPercent; }
	void setCashBounty(Real percentage) { m_cashBountyPercent = percentage; }
	void doBountyForKill(const Object* killer, const Object* victim);

	AcademyStats* getAcademyStats() { return &m_academyStats; }
	const AcademyStats* getAcademyStats() const { return &m_academyStats; }

	//Set via logical message. Options menu sets the client value in global data. Player::update()
	//detects a change, and posts a message. When the message gets processed, this value gets set.
	Bool isLogicalRetaliationModeEnabled() const { return m_logicalRetaliationModeEnabled; }
	void setLogicalRetaliationModeEnabled( Bool set ) { m_logicalRetaliationModeEnabled = set; }

private:

	/** give the science. doesn't check prereqs, nor charge to purchase points...
	 just grants it! so be careful! NOTE that this is private to Player,
	 and for a good reason; if public, this could be used to grant sciences
	 that shouldn't be directly granted (e.g., SCIENCE_RankX, which should
	 be managed via setRankLevel instead). If you think you need to use
	 this call externally, you probably don't... you should probably be
	 using grantScience() instead.
	*/
	Bool addScience(ScienceType science);

public:
	Int getSkillPoints() const						{ return m_skillPoints; }
	Int getSciencePurchasePoints() const	{ return m_sciencePurchasePoints; }
	Int getRankLevel() const							{ return m_rankLevel; }
	const ScienceVec &getSciences() const	{ return m_sciences; }
	Int getSkillPointsLevelUp() const			{ return m_levelUp;	}
	Int getSkillPointsLevelDown() const			{ return m_levelDown;	}
	/// How far from this rank to the next, 0 to 100.  A level a script disabled (-1 points) or two
	/// ranks a Rank.ini gave the same points leave no way on, and count as full; the bars used to
	/// divide by that difference.
	Int getRankProgressPercent() const
	{
		LOGIC_WINDOW_READ( WINDOW_PLAYER_STATE );
		const Int span = m_levelUp - m_levelDown;
		if( span <= 0 )
			return 100;
		const Int progress = ( m_skillPoints - m_levelDown ) * 100 / span;
		return progress < 0 ? 0 : ( progress > 100 ? 100 : progress );
	}
	UnicodeString getGeneralName() const	{ return m_generalName; }	
	void setGeneralName( UnicodeString name ){ m_generalName = name;	}
	/// returns TRUE if rank level really changed.
	Bool setRankLevel(Int level);

	/// returns TRUE if the player gained/lost levels as a result.
	Bool addSkillPoints(Int delta);

	/// returns TRUE if the player gained/lost levels as a result.
	Bool addSkillPointsForKill(const Object* killer, const Object* victim);

	void addSciencePurchasePoints(Int delta);
	
	void setSkillPointsModifier(Real expMod) { m_skillPointsModifier = expMod; }
	Real getSkillPointsModifier(void) const { return m_skillPointsModifier; }

	/// reset the sciences to just the intrinsic ones from the playertemplate, if any.
	void resetSciences();

	/// reset rank to 1.
	void resetRank();

	/** 
		attempt to purchase the science, but use prereqs, and charge points.
		return true if successful.
	*/
	Bool attemptToPurchaseScience(ScienceType science);

	/** 
		grant the science, ignore prereqs & charge no points,
		but still restrict you to purchasable sciences (ie, intrinsic and rank sciences
		are not allowed)
		return true if successful.
	*/
	Bool grantScience(ScienceType science);

	/** return true attemptToPurchaseScience() would succeed for this science. */
	Bool isCapableOfPurchasingScience(ScienceType science) const;

	/// a card of this player's general's TalentSciences; bought for no points, and it loses its partner
	Bool isTalent(ScienceType science) const;
	/// how many talent cards the player owns
	Int getTalentCount() const;
	/// a rank's pick is open: a row with neither card owned and one of them purchasable
	Bool hasTalentWaiting() const;

	/** What kind of AI is behind this player, for the handful of places outside GameLogic/AI/ that
		* have to ask.  Both answer their neutral value for a human seat. */
	AISkillLevel getAISkillLevel(void) const;
	AIRole getAIRole(void) const;
	AIPersonality getAIPersonality(void) const;
	void logAIPersonaSummary(void);		///< HEADLESS PERSONA for a computer seat, nothing for a human one

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer );
	virtual void xfer( Xfer *xfer );
	virtual void loadPostProcess( void );
	
	void deleteUpgradeList( void );															///< delete all our upgrades

private:

	const PlayerTemplate*				m_playerTemplate;			///< Pointer back to the Player Template

	UnicodeString								m_playerDisplayName;					///< This player's persistent name.
	Handicap										m_handicap;										///< adjustment to varied capabilities (@todo: is this persistent or recalced each time?)
	AsciiString									m_playerName;									///< player's itnernal name 9for matching map objects)
	NameKeyType									m_playerNameKey;							///< This player's internal name (for matching map objects)
	PlayerIndex									m_playerIndex;								///< player unique index.
	AsciiString									m_side;												///< the "side" this player is on
	AsciiString									m_baseSide;											///< the base side, GLA, USA, or China
	PlayerType									m_playerType;									///< human/computer control
	Money												m_money;											///< Player's current wealth
	Upgrade*										m_upgradeList;								///< list of all upgrades this player has
	Int													m_radarCount;									///< # of facilities that have a radar under the players control
	Int													m_disableProofRadarCount;			///< # of disable proof radars.  A disable proof one will be in both refcounts
	Bool												m_radarDisabled;							///< The radar is disabled regardless of the number of radar objects
	UnsignedInt									m_radarJammedUntilFrame;			///< no radar at all before this logic frame (jamRadarUntil)
	Int													m_bombardBattlePlans;					///< Number of strategy centers with active bombardment plan
	Int													m_holdTheLineBattlePlans;			///< Number of strategy centers with active hold the line plan
	Int													m_searchAndDestroyBattlePlans;///< Number of strategy centers with active search and destroy plan
	BattlePlanBonuses*					m_battlePlanBonuses;
	UpgradeMaskType							m_upgradesInProgress;					///< Bit field of in Production status upgrades
	UpgradeMaskType							m_upgradesCompleted;					///< Bit field of upgrades completed.  Bits are assigned by UpgradeCenter
	Energy											m_energy;											///< current energy production & consumption
	MissionStats								m_stats;											///< stats about the current mission (units destroyed, etc)
	BuildListInfo*							m_pBuildList;									///< linked list of buildings for PLAYER_COMPUTER.
	Color												m_color;											///< color for our units
	Color												m_nightColor;	///<tweaked version of regular color to make it easier to see on night maps.
	ProductionChangeMap					m_productionCostChanges;			///< Map to keep track of Faction specific discounts or penalties on prices of units
	ProductionChangeMap					m_productionTimeChanges;			///< Map to keep track of Faction specific discounts or penalties on build times of units
	ProductionVeterancyMap			m_productionVeterancyLevels;	///< Map to keep track of starting level of produced units
	AIPlayer*										m_ai;													///< if PLAYER_COMPUTER, the entity that does the thinking
	Int													m_mpStartIndex;								///< The player's starting index for multiplayer.
	ResourceGatheringManager*		m_resourceGatheringManager;		///< Keeps track of all Supply Centers and Warehouses
	TunnelTracker*							m_tunnelSystem;								///< All TunnelContain buildings use this part of me for actual conatinment
	Team*												m_defaultTeam;								///< our "default" team.

	ScienceVec						m_sciences;					///< (SAVE) sciences that we know (either intrinsically or via later purchases)
	ScienceVec						m_sciencesDisabled;	///< (SAVE) sciences that we are not permitted to purchase "yet". Controlled by mission scripts.
	ScienceVec						m_sciencesHidden;		///< (SAVE) sciences that aren't shown. Controlled by mission scripts.
	
	Int										m_rankLevel;			///< (SAVE) our RankLevel, 1...n
	Int										m_skillPoints;		///< (SAVE) our cumulative SkillPoint total
	Int										m_sciencePurchasePoints;		///< (SAVE) our unspent SciencePurchasePoint total
	Int										m_levelUp, m_levelDown;			///< (NO-SAVE) skill points to go up/down a level (runtime only)
	UnicodeString					m_generalName;		///< (SAVE) This is the name of the general the player is allowed to change.
	
	PlayerTeamList				m_playerTeamPrototypes;				///< ALL the teams we control, via prototype
	mutable ObjectID			m_standingBuildingID = INVALID_ID;		///< (NO-SAVE) hasAnyBuildings' last find, checked again before it is believed

	struct TemplateCountMembers
	{
		const ThingTemplate		*m_template;					///< every object here answers getTemplate() with this
		std::vector<Object *>	m_objects;						///< in no particular order; counts are sums
	};
	std::vector<TemplateCountMembers>	m_templateCountMembers;	///< (NO-SAVE) every member of our teams, grouped by template
	PlayerRelationMap			*m_playerRelations;						///< allies & enemies
	TeamRelationMap				*m_teamRelations;							///< allies & enemies
	
	AcademyStats					m_academyStats;				///< Keeps track of various statistics in order to provide advice to the player about how to improve playing.

	Bool									m_canBuildUnits;		///< whether the current player is allowed to build units
	Bool									m_canBuildBase;			///< whether the current player is allowed to build Base buildings
	Bool									m_observer;
	Bool									m_isPreorder;
	Real									m_skillPointsModifier;	///< Multiplied by skill points before they are applied

	Bool									m_listInScoreScreen;	///< should this player be listed in the score screen or not.
	Bool									m_unitsShouldHunt;

	Bool									m_attackedBy[MAX_PLAYER_COUNT];	///< For each player, have they attacked me?

	struct VisionSpy
	{
		KindOfMaskType	kinds;
		PlayerIndex			byWhom;
	};
	typedef std::vector<VisionSpy> VisionSpyList;
	VisionSpyList					m_visionSpies;	///< Spy visions on against this player, one entry per switch-on, so a unit made later is spied too
	UnsignedInt						m_attackedFrame;	///< Last frame attacked.
	
	Real									m_cashBountyPercent;
	LateIncomeAllowance		m_lateIncome;	///< what the lobby's late income cap still lets this player be paid

	/// @todo REMOVE (not disable) these cheat keys
#if defined(_DEBUG) || defined(_INTERNAL)
	Bool									m_DEMO_ignorePrereqs;		///< Can I ignore prereq checks?
	Bool									m_DEMO_freeBuild;				///< Can I build everything for no money?
#endif

	UnsignedInt						m_cheats;								///< one bit per toggled CheatKind; saved, or a replay rewound to a checkpoint would play on without them

	ScoreKeeper						m_scoreKeeper;					///< The local scorekeeper for this player

	typedef std::list<KindOfPercentProductionChange*> KindOfPercentProductionChangeList;
	typedef KindOfPercentProductionChangeList::iterator KindOfPercentProductionChangeListIt;
	mutable KindOfPercentProductionChangeList m_kindOfPercentProductionChangeList;
	

	typedef std::list<SpecialPowerReadyTimerType> SpecialPowerReadyTimerList;
	typedef SpecialPowerReadyTimerList::iterator SpecialPowerReadyTimerListIterator;
	SpecialPowerReadyTimerList m_specialPowerReadyTimerList;

	Squad									*m_squads[NUM_HOTKEY_SQUADS];	///< The hotkeyed squads
	Squad									*m_currentSelection;		///< This player's currently selected group
	struct SeatSquads
	{
		Squad *squads[NUM_HOTKEY_SQUADS];
		Squad *selection;
	};
	std::vector<SeatSquads>	m_extraSeats;						///< seats 1..n-1 of a co-op mission's Player, empty otherwise
	Int										m_activeSeat;						///< the seat the logic is acting for, 0 outside a co-op seat's message
	UnsignedInt						m_seatsGone;						///< one bit per seat that left a co-op mission
	void freeExtraSeats();
	Squad *&seatSquad( Int seat, Int n ) { return seat > 0 && seat <= (Int)m_extraSeats.size() ? m_extraSeats[seat - 1].squads[n] : m_squads[n]; }
	Squad *const &seatSquad( Int seat, Int n ) const { return seat > 0 && seat <= (Int)m_extraSeats.size() ? m_extraSeats[seat - 1].squads[n] : m_squads[n]; }
	Squad *&seatSelection( Int seat ) { return seat > 0 && seat <= (Int)m_extraSeats.size() ? m_extraSeats[seat - 1].selection : m_currentSelection; }
	/// the squad a reinforcement tag names (squadTag), NULL for a tag naming none
	Squad *taggedSquad( Int tag ) const { return tag >= 0 && tag < getSeatCount() * NUM_HOTKEY_SQUADS ? seatSquad( tag / NUM_HOTKEY_SQUADS, tag % NUM_HOTKEY_SQUADS ) : NULL; }
	OrderQueue						m_orderQueue;						///< shift-queued orders, handed out as the units finish each one (fork)

	Bool									m_isPlayerDead;
	Bool									m_logicalRetaliationModeEnabled;
};

#endif // _PLAYER_H_
