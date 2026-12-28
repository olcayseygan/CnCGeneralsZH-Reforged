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

// FILE: AodDirector.h ////////////////////////////////////////////////////////////////////////////
//
// Art of Defense: the logic system that runs the tower defence mode on a map the random map
// generator's aod style wrote ("-randommap <seed> [players] [size] aod").  It switches itself on when
// the map carries the AOD_Exit area and at least one AOD_Entry_N waypoint; every other game never sees
// it.  Its state goes into the CRC only while it is on, and into every save (GameLogic version 25).
//
// A lane a seat, the map a mirror of itself (RMGLayout::buildAod): one seat's lane runs edge to edge,
// two to six seats' lanes run in from the rim to the pit in the middle.  The seats build on the plateau
// beside their lanes, all allied, humans only; the civilian player owns the waves and the director makes
// it every seat's enemy on a new game.  A wave is drawn from a table of retail units by points, more
// each wave, once for every lane alike, and comes out of every entry at once a unit at a time under a cap
// on how many may walk (issue #92: an AOD map with no cap crashed on its tank count).  Every unit
// attack-follows its lane, AOD_Entry_N through the AOD_Path_N_k, so it shoots back at what shoots it from
// the rim and walks on; the trench's cliffs keep it in the lane, and one that stops picks the lane up
// again at its next stop.  One that reaches the AOD_Exit area has got out: it goes in a flare and costs
// the seats a life, a boss more, out of the lives they share.  A kill pays the seat whose lane it died
// in; every wave pays every seat a stipend as it starts, more to a seat that leaked, and a bonus for a wave
// its lane let none of through (AOD_START_CASH and on).  Twenty lives a seat.  The waves never stop and
// nobody wins or loses (the owner, 2026-11-28: "kazanma yok bunda da kaybetme de şu kadar wave dayandı
// olacak. sınırsız wave sayısı olacak"): no lives left ends the match for every seat alike, and what it
// says is how many waves they held.
//
// Pure logic state, fed only by the map, the frame and the logic random stream.  Nothing here reads
// the client.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __AODDIRECTOR_H_
#define __AODDIRECTOR_H_

#include "Common/GameCommon.h"
#include "Common/GameType.h"
#include "Common/Snapshot.h"
#include "GameLogic/Damage.h"
#include <vector>

class Object;
class ArmorTemplate;
class ThingTemplate;
class PolygonTrigger;
class FXList;
class Player;

enum
{
	/* The waves never end.  Up to AOD_GROWTH_WAVES they grow in points, dearer kinds, the level's health ramp and
		 ranks up to heroic at 18; past it their points level off towards AOD_POINTS_MOST, so a wave stays within
		 the walking cap, and every unit's health grows faster every wave while the pay a kill and a stipend bring
		 grows by a steady step, so the waves outgrow any defence in the end.  The formulas take the wave clamped
		 to AOD_WAVE_MOST, where nothing overflows (test_gameengine aod_wave_formulas_*). */
	AOD_GROWTH_WAVES = 20,
	AOD_POINTS_MOST = 266,				///< what a wave's points level off at: 166 at wave 20, 216 at 30, 241 at 50, 254 at 100
	AOD_STRENGTH_GROWTH = 175,		///< percent each wave past AOD_GROWTH_WAVES keeps of the last one's health on Easy: 175% at 21, 936% at 24, 1638% at 25
	AOD_STRENGTH_MOST = 1000000,	///< and the most that growth reaches, at wave 37 on Easy
	AOD_PAY_PER_WAVE = 4,					///< pay percent d waves past it: 100 + 4d, 140 at 30, 220 at 50
	AOD_WAVE_MOST = 1000,					///< the wave the formulas stop growing at
	AOD_BOSS_BASE = 200,					///< the boss's health percent of an Overlord: 200 + 15 a wave, 275 at wave 5, 500 at 20
	AOD_BOSS_PER_WAVE = 15,
	AOD_REFERENCE_WAVES = 100,		///< a -aodreference run (a dev aid) stops once this many are seen off; batches show where each side falls well before
	AOD_LIVES = 20,							///< leaks the seats can take together, for every seat
	AOD_BOSS_EVERY = 5,					///< every fifth wave brings a boss at its head
	AOD_BOSS_LEAK = 5,						///< lives a boss costs when it leaks
	AOD_ALIVE_CAP = 80,					///< wave units walking at once at the most, every lane together
	AOD_FIRST_WAVE_SECONDS = 60,		///< game seconds to build before the first wave
	AOD_WAVE_GAP_SECONDS = 34,			///< and between the last of one wave out and the next on Easy (30 stacked five waves in a lane by wave 8 before the waves walked on)
	AOD_SPAWN_GAP_FRAMES = 12,			///< logic frames a unit of a row holds the entry: a row of three waits 36 before the next
	AOD_FILES = 3,								///< units abreast in a row out of an entry, each walking its own file down the lane (2026-12-06)
	AOD_FILE_APART = 30,					///< world units between two files, across the lane
	/* The money (the owner, 2026-11-28: no harvesting, kills pay): the map has no supply, so a seat lives on
		 what dies in its lane, a stipend as every wave starts, and a bonus for a wave its lane let none of
		 through.  A kill pays about 60 to 90 percent of what the unit costs to build (100 a point: a Paladin
		 900), so the money tracks the waves' strength.  A seat whose lane leaked gets a catch-up on the next
		 stipend, so a lane that falls behind can build back; the bonus is a tenth of a clean wave's kills, so
		 a strong seat does not run away.  The reference batches of 2026-11-28 found kill pay 40, 60 and 100
		 a point nearly alike at the whole budget: what holds a lane is where its guns stand and that they
		 are built again, more than the money. */
	AOD_START_CASH = 6000,				///< every seat's money at the start, whatever the room set
	AOD_KILL_PAY_PER_POINT = 100,	///< credits a wave unit's point pays the seat whose lane it died in
	AOD_STIPEND = 150,						///< credits every seat gets as a wave starts
	AOD_CATCHUP_PER_POINT = 30,		///< and that much a point of the new wave more if its lane leaked the last one it finished
	AOD_CLEAN_PER_POINT = 10,			///< credits a point of a wave its lane let none of through
	AOD_LOG_SECONDS = 10,				///< game seconds between two HEADLESS AOD status lines
	AOD_RETARGET_SECONDS = 4,			///< game seconds between two looks at an idle wave unit
	/* game seconds a wave unit may go without reaching a stop further down its lane before it is sent on again,
		 and three times that before it is taken off the map: a unit caught chasing a gun it cannot reach held its
		 lane's share of the walking cap and stopped every wave after it (a GLA four-seat reference run, 2026-11-28) */
	AOD_STUCK_SECONDS = 40,
	AOD_LANES_MOST = 6,					///< a lane a seat
	/* World units round every lane's entry (AOD_Entry_N) where no structure may stand, any part of its footprint (a player's
		 suggestion the owner relayed, 2026-11-29: "make 100m distance from the spawn restricted to build defenses on", after
		 a screenshot of guns piled at an entry killing each unit as it came out).  BuildAssistant::isLocationLegalToBuild
		 refuses there for every placement, dozer, worker, Sneak Attack and the logic's own re-check alike; units still walk
		 in.  The client draws it on the ground (InGameUI).  450, not the 330 a hundred metres are (a unit is about a foot):
		 a Fire Base reaches 275 x 1.05 past both footprints, 355 from its middle to an Overlord's, so from a ring at 330
		 it still shot units standing at the entry (9 to 29 of each lane's kills there by wave 9, against 0 at 450). */
	AOD_NO_BUILD_RADIUS = 450,
	/* but never nearer a seat's start than this, so its Command Center (America's 60 by 70 box, 92 round) and a little
		 ground round it stay buildable: six seats stand a start 399 units from the next lane's entry, which leaves 299 there
		 (Aod_noBuildRadius) */
	AOD_NO_BUILD_HOME = 100,
};

/* The difficulty (the owner, 2026-11-29: "ayarlar koy, easy normal hard gibi bizim insane kadar gitsin. şuan çok kolay
	 geldi diyorlar"): the skirmish AI's seven rungs, the host's pick in the room, AL=<level> in the options string and
	 written only off Easy, so every string without AL, and every save from before the setting, plays Easy; a room
	 opens on AOD_LEVEL_ROOM.  Each rung scales the waves (points, health, its ramp to wave 20 and its growth past it,
	 the boss, how soon the ranks come) and the money (start cash, kill pay) and the gap between waves (Aod_levelRules).
	 Retuned shorter on 2026-11-29 (#958), Easy with the rest. */
enum
{
	AOD_LEVEL_EASY = 0,
	AOD_LEVEL_MEDIUM,
	AOD_LEVEL_HARD,
	AOD_LEVEL_BRUTAL,
	AOD_LEVEL_VICIOUS,
	AOD_LEVEL_SAVAGE,
	AOD_LEVEL_INSANE,
	AOD_LEVEL_COUNT,
	AOD_LEVEL_ROOM = AOD_LEVEL_MEDIUM,		///< what a room opens on
};

/// What a difficulty does to the waves and the money; Easy's row is what the plain constants below say.
struct AodLevelRules
{
	Int points;					///< percent of a wave's points: more units, and more to kill for pay
	Int health;					///< percent of every wave unit's health, every wave
	Int ramp;						///< health percent points each wave from the second to AOD_GROWTH_WAVES adds on top (Aod_waveStrengthPercent)
	Int growth;					///< percent each wave past AOD_GROWTH_WAVES keeps of the last one's health (AOD_STRENGTH_GROWTH on Easy)
	Int boss;						///< percent of the boss's health
	Int rankEarlier;		///< waves sooner the ranks come (veteran at 8, elite at 14, heroic at 18 on Easy)
	Int startCash;			///< every seat's money at the start (AOD_START_CASH on Easy)
	Int killPay;				///< percent of what a kill pays
	Int waveGapSeconds;	///< game seconds between the last of one wave out and the next (AOD_WAVE_GAP_SECONDS on Easy)
	Int buffPerWave;		///< a plain wave's chance of a resistance, percent a wave from AOD_BUFF_FIRST_WAVE on (Aod_buffChance)
	Int buffMost;				///< and the most that chance grows to
	Int bossSecond;			///< the boss's chance of a second resistance, percent, plus a point a wave (Aod_bossSecondChance)
	Int resist;					///< percent of the cut AodReforged.ini's armour makes that a buffed unit gets (Aod_resistFactor)
};

/* Resistances (the owner, 2026-11-29: "aod da bazı wavelere falan bosslara mesela, emp direnci, toxin direnci alev direnci
	 roket direnci vs vs bufflar verebilir miyiz?").  A wave may come resisting one kind of damage, and a boss always resists
	 one or two, drawn with the wave a wave ahead so the panel shows them before it comes.  Each kind is an armour of the
	 game's own in AodReforged.ini (AodResistEmp and on), its percent per damage type laid over the unit's own armour, cut
	 as deep as the level's resist share.  A unit never resists more than AOD_BUFF_MOST of the six, so it always has a
	 weakness, and no kind covers plain explosions, lasers, crushing or melee. */
enum AodBuff
{
	AOD_BUFF_EMP = 0,		///< subdual damage (the ECM tank, the microwave tank's disablers) and an EMP's disabled time
	AOD_BUFF_TOXIN,			///< poison: toxin, anthrax
	AOD_BUFF_FLAME,			///< flame and molotovs
	AOD_BUFF_ROCKET,		///< missiles: the missile damage types, and the blast of any missile that goes off (a Patriot's, a Stinger's)
	AOD_BUFF_AP,				///< armour-piercing shells and bullets
	AOD_BUFF_RADIATION,	///< radiation and microwaves
	AOD_BUFF_COUNT,
	AOD_BUFF_MOST = 2,	///< the most one unit resists
	AOD_BUFF_FIRST_WAVE = 3,	///< the first plain wave that may come with one
};
/// The kind's armour in AodReforged.ini, and the label of its tag on the panel (GUI:AodBuffEmp and on).
extern const char *Aod_buffArmorName( Int buff );
extern const char *Aod_buffLabel( Int buff );
/// A plain wave's chance of a resistance at that level, percent; 0 before AOD_BUFF_FIRST_WAVE.
extern Int Aod_buffChance( Int wave, Int level );
/// The boss's chance of a second resistance, percent.
extern Int Aod_bossSecondChance( Int wave, Int level );
/// A wave's resistances, a bit per AodBuff, out of the logic stream: the boss always one or two, a plain wave none or one.
extern Int Aod_drawBuffs( Int wave, Int level, Bool boss );
/// What of a hit a resistance's armour takes to `coefficient` gets through at that level: the armour's cut times the level's share.
extern Real Aod_resistFactor( Real coefficient, Int level );
/// A level clamped into the ladder: anything out of it reads as Easy.
extern Int Aod_clampLevel( Int level );
/* The level a game plays: its AL on an AOD map (IsAodMap, by name), Easy on any other.  The options string writes
	 AL through this and the director reads it through this, so a host whose own game holds a room's level on a map
	 with AOD content but no AOD name plays the Easy its joiners and its replay parse. */
class GameInfo;
extern Int Aod_levelOfGame( const GameInfo *game );
extern const AodLevelRules &Aod_levelRules( Int level );

/// One kind of wave unit: a retail template, what it costs a wave, the first wave it comes in.
struct AodKind
{
	const char *name;
	Int points;
	Int firstWave;
};

extern Int Aod_kindCount( void );
extern const AodKind &Aod_kind( Int kind );
/* Whether a wave unit of this template shoots as it walks: a ground unit whose AI has a turret, as the mood matrix
	 sorts units (MM_UnitType_Turreted).  Waves walk their lane on a plain move and never stop to fight, so only a
	 turret's own idle scan finds them a target on the way; the panel tags these DANGER.  A template with build
	 variations (the Technical) answers for its first. */
extern Bool Aod_firesOnTheMove( const ThingTemplate *thing );
/// The boss's template, and its health on that wave as a share of the template's, percent.
extern const char *Aod_bossName( void );
extern Int Aod_bossHealthPercent( Int wave, Int level = AOD_LEVEL_EASY );
/// Every wave unit's health, percent: the level's share up its ramp to AOD_GROWTH_WAVES, grown past it (100 on Easy's wave 1).
extern Int Aod_waveStrengthPercent( Int wave, Int level = AOD_LEVEL_EASY );
/// A wave unit's health as it comes out, percent of its template's at its rank: the boss's share, or the wave's strength.
extern Int Aod_unitHealthPercent( Int wave, Bool boss, Int level = AOD_LEVEL_EASY );
/// Past AOD_GROWTH_WAVES the pay a wave brings, percent; 100 up to it, then slower than the strength.
extern Int Aod_wavePayPercent( Int wave );
/// An amount of money a wave pays, scaled by Aod_wavePayPercent.
extern Int Aod_wavePay( Int wave, Int amount );
/// What a kill pays on a map of that many lanes at that level, percent of AOD_KILL_PAY_PER_POINT's.
extern Int Aod_killPayPercent( Int lanes, Int level = AOD_LEVEL_EASY );
/// The points wave (1 on) is worth on one lane; every lane gets the same wave.
extern Int Aod_wavePoints( Int wave, Int level = AOD_LEVEL_EASY );
/// A kind's weight in that wave's draw: even early, leaning to the dearer kinds as the waves go on.
extern Int Aod_kindWeight( Int kind, Int wave );
extern Bool Aod_isBossWave( Int wave );
/// The no-build zones' radius on a map: AOD_NO_BUILD_RADIUS, short of every start by AOD_NO_BUILD_HOME at the least.
extern Real Aod_noBuildRadius( const std::vector<Coord3D> &entries, const std::vector<Coord3D> &starts );
/// A structure whose footprint reaches `footprint` units round `at` would stand inside the no-build zone of that radius round that entry.
extern Bool Aod_noBuildAt( const Coord3D &entry, Real radius, const Coord3D &at, Real footprint );
/// The rank a wave's units come in at: regular, then veteran, elite and heroic as the waves go on, sooner at a higher level.
extern Int Aod_waveRank( Int wave, Int level = AOD_LEVEL_EASY );
/** The reference defence's share of a seat's pay, percent: what this run's -aodreference asks (0 without
	  it), and what a replay being played back recorded ("AR=" in its header). */
extern Int Aod_referencePercentAsked( void );
extern void Aod_setReplayReferencePercent( Int percent );

class AodDirector : public Snapshot
{
public:
	AodDirector( void );

	void reset( void );
	/// Called once the map's objects are in: on when the map names what the mode needs.
	void newMap( Bool loadingSaveGame );
	Bool isActive( void ) const { return m_active; }
	void update( void );

	Int getWave( void ) const { return m_wave; }
	/// The waves the seats held: every one before the wave under way (the match's verdict, there is no winner)
	Int getWavesSurvived( void ) const { return m_over != OVER_NOT ? m_survived : m_wave > 1 ? m_wave - 1 : 0; }
	UnsignedInt getKills( void ) const { return m_kills; }
	UnsignedInt getLeaks( void ) const { return m_leaks; }
	Int getLives( void ) const { return m_lives; }
	Bool isOver( void ) const { return m_over != OVER_NOT; }
	Int getLaneCount( void ) const { return (Int)m_paths.size(); }
	/// the match's difficulty, AOD_LEVEL_*: the room's AL at a new game, the save's on a load
	Int getLevel( void ) const { return m_level; }
	/// one of the waves' units: the waves' player's, on an AOD map.  Object::scoreTheKill pays its killers experience
	/// though the waves' player is not a playable side
	Bool isWaveUnit( const Object *obj ) const;
	/// Two of the waves' walkers, never a shot: they pass through each other (the owner, 2026-11-30).  No contact between
	/// them (PartitionContactList), neither's cells block the other's route or goal (Pathfinder), neither steps aside
	/// for the other (AIUpdateInterface::privateMoveAwayFromUnit); against anything else both collide as ever
	Bool passesThrough( const Object *a, const Object *b ) const { return m_active && isWaveWalker( a ) && isWaveWalker( b ); }
	/// A hit on a wave unit after its own armour, cut by its wave's resistances (ActiveBody::attemptDamage); `missile`: the
	/// blast of a missile going off, which the rocket resistance takes as missile damage
	Real resistDamage( const Object *obj, DamageType type, Bool missile, Real amount ) const;
	/// An EMP's disabled time on a wave unit, cut by an EMP resistance (EMPUpdate)
	UnsignedInt resistEmpFrames( const Object *obj, UnsignedInt frames ) const;
	/// A wave's resistances, a bit per AodBuff, its plain units' or its boss's: the next wave's as drawn, or one under way
	Int getBuffs( Int wave, Bool boss ) const;
	/// no structure of that footprint may stand there: inside some lane's no-build zone (AOD_NO_BUILD_RADIUS), on an AOD map
	Bool forbidsBuildingAt( const Coord3D &at, Real footprint ) const;
	/// where a lane's waves come in (its AOD_Entry_N), and the zones' radius, for the client's drawing of them; NULL off the lanes
	const Coord3D *getEntry( Int lane ) const { return m_active && lane >= 0 && lane < (Int)m_paths.size() ? &m_paths[lane].front() : NULL; }
	Real getNoBuildRadius( void ) const { return m_noBuildRadius; }

	/* For the HUD (AOD panel in InGameUI.cpp), read at the render's sync point and never written back.  The next
		 wave is drawn a wave ahead (on the first frame, and as each wave starts), so what the panel shows is what
		 comes: its kinds a lane, the next first, -1 the boss. */
	Int getNextWave( void ) const { return m_nextWave; }		///< the wave getNextKinds is, 0 when none is drawn
	const std::vector<Int> &getNextKinds( void ) const { return m_next; }
	/// the frame the next wave starts, once the last of this one is out; 0 while it is still coming out
	UnsignedInt getNextWaveFrame( void ) const { return m_pending.empty() ? m_nextWaveFrame : 0; }
	/// the current wave's units of a kind (-1 the boss) still to come out of a lane or walking it
	Int countLeft( Int lane, Int kind ) const;
	const ThingTemplate *kindTemplate( Int kind ) const;		///< -1 the boss; NULL for a kind the data lacks

protected:
	virtual void crc( Xfer *xfer );
	virtual void xfer( Xfer *xfer );
	virtual void loadPostProcess( void );

private:
	void xferAs( Xfer *xfer, UnsignedByte currentVersion );		///< xfer, written as that XferVersion
	Bool isWaveWalker( const Object *obj ) const;		///< a wave unit that is no projectile (passesThrough)
	enum { OVER_NOT = 0, OVER_WON, OVER_LOST };		///< OVER_WON: a save from before the waves were endless, or a reference run stopped
	enum { OLD_WAVE_SLOTS = 21 };			///< waves 0..20, the fixed books a save before version 6 carries
	/// one wave's book, kept for every wave started (version 6; a fixed 21 before)
	struct WaveBook
	{
		Int leaks;													///< lives lost to its units
		Int leaked[ AOD_LANES_MOST ];				///< its units that got out of each lane
		Bool settled[ AOD_LANES_MOST ];			///< its last unit in each lane gone, its bonus paid or not
		Int paidKills[ AOD_LANES_MOST ];		///< what it paid each lane's seat, for the log alone; not saved
		Int paidStipend[ AOD_LANES_MOST ];
		Int buffs;													///< its plain units' resistances, a bit per AodBuff (version 8)
		Int bossBuffs;											///< and its boss's
	};
	struct Unit
	{
		ObjectID id;
		Int kind;												///< into the kind table, -1 for the boss
		Int lane;												///< the lane it walks, from 0
		Int wave;												///< the wave it came with
		Int best;												///< the furthest stop it has been nearest (version 4)
		UnsignedInt since;							///< the frame it got there or spawned (version 4)
		Int file;												///< its file across the lane in half AOD_FILE_APART steps, 0 the middle (version 9)
	};

	Object *spawn( Int kind, Int lane, Int file );
	Coord3D fileSpot( Int lane, Int stop, Int file ) const;	///< stop of a lane moved across it to a file, on the ground
	void walkOn( Object *obj, const Unit &unit, Int from ) const;	///< down its file from that stop to the exit
	Bool inExit( const Object *obj ) const;
	Int nearestStop( const Object *obj, Int lane ) const;	///< the stop of its lane nearest a unit
	Player *seatOfLane( Int lane ) const;		///< the seat on the start of that lane's sector, or NULL
	void drawWave( Int wave, std::vector<Int> &kinds, Int &buffs, Int &bossBuffs ) const;	///< a wave's units and resistances out of the logic stream
	Real resistShare( const Object *obj, DamageType type ) const;	///< what of a hit of that type a wave unit's resistances let through, 1 for none
	void startWave( UnsignedInt now );
	void pay( Player *seat, Int lane, Int amount );
	void lose( UnsignedInt now );
	void logWaves( UnsignedInt now ) const;
	void settleWaves( UnsignedInt now, const std::vector<Int> &alive );	///< alive: a wave's units walking a lane, wave * AOD_LANES_MOST + lane
	WaveBook &book( Int wave );							///< that wave's book, the books grown to it
	// the reference defence (-aodreference <percent>, a skirmish dev aid, dead in any network game)
	void referenceDefence( UnsignedInt now );
	void findReferenceSpots( void );

	// from the map and the data, on every newMap; not saved
	Bool m_active;
	PolygonTrigger *m_exit;							///< the map's AOD_Exit area
	Int m_enemyPlayer;									///< the civilian player's index, who owns the waves
	Int m_seats;
	std::vector< std::vector<Coord3D> > m_paths;	///< each lane's waypoints in order, its entry first
	std::vector< std::vector<AsciiString> > m_stops;	///< and their names
	std::vector<const ThingTemplate *> m_kinds;
	const ThingTemplate *m_boss;
	const FXList *m_exitFX;							///< what a unit that gets out goes in
	const ArmorTemplate *m_resist[ AOD_BUFF_COUNT ];	///< each resistance's armour (AodReforged.ini), NULL on data without it
	mutable Int m_resistLogged;					///< cut hits logged this wave (HEADLESS AOD RESIST), for the log alone
	Int m_shotsLogged;									///< wave units' shots on the move logged this wave (HEADLESS AOD SHOT), for the log alone
	Int m_standingShotsLogged;					///< and shots off the walk
	Int m_sentOn;												///< wave units the watchdog sent on down their lane, this match (HEADLESS AOD WAVES), for the log alone
	Int m_takenOff;											///< and the ones it took off stuck
	Real m_noBuildRadius;								///< the no-build zones' radius round every entry (Aod_noBuildRadius)

	// saved
	Int m_wave;													///< the last wave started, 0 before the first
	UnsignedInt m_nextWaveFrame;
	UnsignedInt m_nextSpawnFrame;
	std::vector<Int> m_pending;					///< kinds still to come out on every lane this wave, the next first; -1 the boss
	Int m_nextWave;											///< the wave m_next was drawn for, 0 for none (version 5)
	std::vector<Int> m_next;						///< that wave's kinds, drawn a wave ahead for the HUD (version 5)
	Int m_nextBuffs, m_nextBossBuffs;		///< and its resistances, its plain units' and its boss's (version 8)
	std::vector<Unit> m_units;					///< wave units walking
	Int m_lives;
	Int m_over;
	Int m_spawnTurn;										///< unused since version 2 (every lane gets each unit at once); kept in the save
	UnsignedInt m_spawned, m_kills, m_leaks;
	std::vector<WaveBook> m_books;			///< every wave's book, wave 0 the first (version 6)
	Int m_survived;											///< the waves held, set as the match ends (version 6)
	Bool m_catchUp[ AOD_LANES_MOST ];		///< the lane leaked the last wave it finished: its next stipend carries the catch-up
	Bool m_cashSet;											///< the seats' start money set
	Int m_level;												///< the difficulty, AOD_LEVEL_* (version 7; Easy before)

	// the reference defence's book, per lane; a dev aid, saved (version 3), its spots found again on a load
	Int m_refPercent;
	Int m_refEarned[ AOD_LANES_MOST ], m_refSpent[ AOD_LANES_MOST ], m_refBought[ AOD_LANES_MOST ];
	Bool m_refStarted;
	std::vector< std::vector<Coord3D> > m_refSpots;
	Int m_refNextSpot[ AOD_LANES_MOST ], m_refPlants[ AOD_LANES_MOST ];
	std::vector<ObjectID> m_refHeld[ AOD_LANES_MOST ];	///< the gun on each spot, gone or never built a spot to build on (version 4)
};

extern AodDirector *TheAodDirector;

#endif // __AODDIRECTOR_H_
