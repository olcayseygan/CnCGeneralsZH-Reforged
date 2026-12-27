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

// FILE: AodDirector.cpp //////////////////////////////////////////////////////////////////////////
// Art of Defense: waves down the generated lanes to their exits (AodDirector.h).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/EarlyCommandLine.h"
#include "Common/Energy.h"
#include "Common/MatchHistory.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameClient/ModeAnnouncer.h"
#include "GameLogic/AI.h"
#include "GameLogic/Armor.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GUIUtil.h"

static AodDirector theAodDirector;
AodDirector *TheAodDirector = &theAodDirector;

//-------------------------------------------------------------------------------------------------
/* The waves' units: retail ones every side builds without an upgrade, no transport, no hacker, nothing
	that carries a crew out with it.  Infantry, vehicles and, late, a helicopter, so no one kind of defence
	holds a lane alone.  Points are about a unit's worth against a defence.  Wave 1 is Technicals, which
	walk a lane in about 70 game seconds (a Rebel takes five minutes). */
static const AodKind theKinds[] =
{
	{ "GLAVehicleTechnical",				3, 1 },
	{ "GLAInfantryRebel",						1, 2 },
	{ "ChinaInfantryRedguard",			1, 2 },
	{ "AmericaInfantryRanger",			1, 3 },
	{ "AmericaVehicleHumvee",				4, 3 },
	{ "GLAInfantryTunnelDefender",	2, 4 },
	{ "GLATankScorpion",						5, 5 },
	{ "ChinaTankBattleMaster",			6, 6 },
	{ "AmericaTankCrusader",				7, 8 },
	{ "ChinaTankGattling",					7, 10 },
	{ "AmericaVehicleComanche",			8, 12 },
	{ "AmericaTankPaladin",					9, 13 },
};

Int Aod_kindCount( void ) { return (Int)( sizeof( theKinds ) / sizeof( theKinds[0] ) ); }
const AodKind &Aod_kind( Int kind ) { return theKinds[kind]; }
const char *Aod_bossName( void ) { return "ChinaTankOverlord"; }

Bool Aod_firesOnTheMove( const ThingTemplate *thing )
{
	if( thing != NULL && !thing->getBuildVariations().empty() && TheThingFactory != NULL )
		thing = TheThingFactory->findTemplate( thing->getBuildVariations()[0] );
	if( thing == NULL || thing->isKindOf( KINDOF_AIRCRAFT ) )
		return FALSE;
	const ModuleInfo &modules = thing->getBehaviorModuleInfo();
	for( Int m = 0; m < modules.getCount(); ++m )
	{
		const ModuleData *data = modules.getNthData( m );
		if( data != NULL && data->isAiModuleData() )
			return static_cast< const AIUpdateModuleData * >( data )->m_turretData[0] != NULL;
	}
	return FALSE;
}
/// the wave the formulas read: 1 at the least, AOD_WAVE_MOST at the most
static Int formulaWave( Int wave )
{
	return max( 1, min( wave, (Int)AOD_WAVE_MOST ) );
}

/* The ladder, the skirmish AI's seven rungs (AodDirector.h).  Retuned for shorter matches once the waves stopped
	 standing to fight (#958, the owner, 2026-11-29: "çok uzamış oyunlar, lütfen daha kısa olsun zorda 7. wave zor
	 gelsinler"): every unit's health climbs a ramp from wave 2 to 20, past 20 it grows by 75% a wave, which ends any
	 defence within a few waves, the kill pay is cut on every rung and the gaps are shorter.  Waves survived by the
	 reference defence (America, the whole budget, map 3, logic seeds 1 and 2) alone / two seats / four: Easy 25 / 25
	 / 22-23, Medium 18 / 13-15 / 15-17, Hard 14-15 / 11-15 / 14-15, Brutal 10 / 7-9 / 10-11, Vicious 9 / 8-9 / 7,
	 Savage 9 / 6-7 / 5-9, Insane 8 / 6 / 5; before it Easy, Medium and Hard all held past wave 35.  At half the
	 budget every rung falls by wave 15.  The money is what parts the rungs below Brutal: a defence that keeps up
	 earns enough to snowball to wave 20's wall, one that slips falls within a few waves, so a rung's start cash and
	 kill pay move it more than its health does. */
static const AodLevelRules theLevels[ AOD_LEVEL_COUNT ] =
{
	/* The last four columns are the resistances (AodBuff): a plain wave's chance a wave from AOD_BUFF_FIRST_WAVE and the
		 most it grows to, the boss's chance of a second one before the wave's point, and how deep a resistance cuts. */
	//	points	health	ramp	growth	boss	ranks	cash	kill pay	gap		buff/wave	buff most	boss 2nd	resist
	{	100,		100,		7,		175,		100,	0,			6000,	66,				34,		1,				15,				0,				60 },		// Easy
	{	115,		120,		7,		175,		125,	1,			5500,	63,				32,		2,				25,				10,				70 },		// Medium
	{	120,		130,		7,		175,		140,	1,			5500,	60,				30,		3,				35,				20,				80 },		// Hard
	{	130,		145,		8,		175,		165,	2,			5000,	55,				28,		4,				45,				30,				90 },		// Brutal
	{	140,		160,		10,		175,		185,	3,			4500,	50,				26,		5,				55,				45,				100 },	// Vicious
	{	150,		175,		12,		175,		205,	4,			4250,	46,				24,		6,				70,				60,				110 },	// Savage
	{	160,		190,		14,		175,		225,	5,			4000,	42,				22,		8,				85,				75,				120 },	// Insane
};

Int Aod_clampLevel( Int level )
{
	return level >= 0 && level < AOD_LEVEL_COUNT ? level : AOD_LEVEL_EASY;
}

Int Aod_levelOfGame( const GameInfo *game )
{
	return game != NULL && IsAodMap( game->getMap() ) ? Aod_clampLevel( game->getAodLevel() ) : AOD_LEVEL_EASY;
}

const AodLevelRules &Aod_levelRules( Int level )
{
	return theLevels[ Aod_clampLevel( level ) ];
}

/// the level's growth past AOD_GROWTH_WAVES alone, percent: 100 up to it, held at AOD_STRENGTH_MOST once there, so
/// every rung tops out at the same growth and its health and ramp keep it above the rung under it
static Int growthPercent( Int wave, Int level )
{
	const Int d = formulaWave( wave ) - AOD_GROWTH_WAVES;
	const Int growth = Aod_levelRules( level ).growth;
	Int strength = 100;
	for( Int i = 0; i < d && strength < AOD_STRENGTH_MOST; ++i )
		strength = strength * growth / 100;
	return min( strength, (Int)AOD_STRENGTH_MOST );
}

/* A unit's health: the level's health, up its ramp by so many points a wave from wave 2 to AOD_GROWTH_WAVES (Easy 7:
	 128% at wave 5, 163% at 10, 233% at 20), then grown by the level's growth a wave on the last, to AOD_STRENGTH_MOST
	 (Easy's 175%: 712% at wave 22, 3816% at 25).  Past wave 20 the points level off near AOD_POINTS_MOST and the health
	 is the wall: a defence that carried a rung that far falls within about five waves.  The square curve once there
	 (100 + 8d + d*d/8, 452% at 50) never ended a strong defence, and 11% a wave let the America four-seat reference
	 hold past wave 47 once the waves stopped standing to fight (#957). */
Int Aod_waveStrengthPercent( Int wave, Int level )
{
	const AodLevelRules &r = Aod_levelRules( level );
	const long long ramp = 100 + r.ramp * ( min( formulaWave( wave ), (Int)AOD_GROWTH_WAVES ) - 1 );
	return (Int)( (long long)growthPercent( wave, level ) * ramp / 100 * r.health / 100 );
}

/* The pay grows at AOD_PAY_PER_WAVE percent a wave past it, linear: 140% at wave 30, 220% at 50, 420% at 100.  When it
	 grew with the strength (8% a wave, linear) the America four-seat reference was at wave 60 with no leak at frame
	 250000; slower pay against faster health is what ends every run, and how far it gets is the score.  Tried on that
	 reference (map 3, logic seeds 1 and 2, waves survived): pay flat 28 and 28; pay +2 with health +8 linear 28 and 43;
	 pay +4 with it alive at 49 (frame 250000); pay +4 with d*d/4 more health 35 and 29; with d*d/8, kept, 32 and 37. */
Int Aod_wavePayPercent( Int wave )
{
	const Int d = formulaWave( wave ) - AOD_GROWTH_WAVES;
	return d <= 0 ? 100 : 100 + AOD_PAY_PER_WAVE * d;
}

/* The boss, AOD_BOSS_BASE + AOD_BOSS_PER_WAVE w percent of an Overlord to wave 20 (275% at wave 5, 350% at 10, 500% at
	 20); past it wave 20's 500% grows with the waves' growth (not their ramp): 1530% at 22, 8190% at 25 on Easy.  It was 50 + 20w (150% at 5,
	 450% at 20): with kills paying more on one and two lanes (Aod_killPayPercent) half the budget held a 150% Overlord
	 at wave 5, and at one and a half times that throughout China's whole budget let the wave 15 one through (525%). */
Int Aod_bossHealthPercent( Int wave, Int level )
{
	const Int w = formulaWave( wave );
	const Int easy = ( AOD_BOSS_BASE + AOD_BOSS_PER_WAVE * min( w, (Int)AOD_GROWTH_WAVES ) ) * growthPercent( w, level ) / 100;
	return (Int)( (long long)easy * Aod_levelRules( level ).boss / 100 );
}

/* A kill pays more where fewer lanes share the map: on a ring every seat's guns at the pit shoot every lane's waves as
	 they run in, so four seats held without a leak to wave 51 on the plain pay while one seat fell at 15 and two at 11
	 to 17 (batch b0, the whole budget); paying one lane 180% and two 190% took America and the GLA alone to waves 34-49
	 (probes q and r). Three lanes are between, unmeasured; five and six pay as four. */
Int Aod_killPayPercent( Int lanes, Int level )
{
	return ( lanes <= 1 ? 180 : lanes == 2 ? 190 : lanes == 3 ? 145 : 100 ) * Aod_levelRules( level ).killPay / 100;
}

Int Aod_unitHealthPercent( Int wave, Bool boss, Int level )
{
	return boss ? Aod_bossHealthPercent( wave, level ) : Aod_waveStrengthPercent( wave, level );
}

Int Aod_wavePay( Int wave, Int amount )
{
	return amount * Aod_wavePayPercent( wave ) / 100;
}

Bool Aod_isBossWave( Int wave ) { return wave > 0 && wave % AOD_BOSS_EVERY == 0; }

//-------------------------------------------------------------------------------------------------
/* The resistances (AodDirector.h, AodBuff).  The armours are AodReforged.ini's; the labels the panel's tags. */
static const char *const theBuffArmors[ AOD_BUFF_COUNT ] =
	{ "AodResistEmp", "AodResistToxin", "AodResistFlame", "AodResistRocket", "AodResistAP", "AodResistRadiation" };
static const char *const theBuffLabels[ AOD_BUFF_COUNT ] =
	{ "GUI:AodBuffEmp", "GUI:AodBuffToxin", "GUI:AodBuffFlame", "GUI:AodBuffRocket", "GUI:AodBuffAP", "GUI:AodBuffRadiation" };

const char *Aod_buffArmorName( Int buff ) { return buff >= 0 && buff < AOD_BUFF_COUNT ? theBuffArmors[buff] : ""; }
const char *Aod_buffLabel( Int buff ) { return buff >= 0 && buff < AOD_BUFF_COUNT ? theBuffLabels[buff] : ""; }

/* A plain wave: none before AOD_BUFF_FIRST_WAVE, then the level's points a wave up to its most: Easy 1% at wave 3 and
	 15% from wave 17, Medium 2% to 25%, Insane 8% to 85% from wave 13. */
Int Aod_buffChance( Int wave, Int level )
{
	const AodLevelRules &r = Aod_levelRules( level );
	const Int w = formulaWave( wave );
	return w < AOD_BUFF_FIRST_WAVE ? 0 : min( r.buffMost, r.buffPerWave * ( w - AOD_BUFF_FIRST_WAVE + 1 ) );
}

/// the boss: always one, and a second at the level's chance and a point more a wave (Easy 5% at wave 5, Insane 80%)
Int Aod_bossSecondChance( Int wave, Int level )
{
	return min( 100, Aod_levelRules( level ).bossSecond + formulaWave( wave ) );
}

Int Aod_drawBuffs( Int wave, Int level, Bool boss )
{
	Int count = 0;
	if( boss )
		count = 1 + ( GameLogicRandomValue( 0, 99 ) < Aod_bossSecondChance( wave, level ) ? 1 : 0 );
	else
	{
		const Int chance = Aod_buffChance( wave, level );
		if( chance > 0 && GameLogicRandomValue( 0, 99 ) < chance )
			count = 1;
	}
	// each one a kind not already drawn, evenly; AOD_BUFF_MOST of the six leaves the rest as weaknesses
	Int buffs = 0;
	for( Int n = 0; n < count && n < AOD_BUFF_MOST; ++n )
	{
		Int free[ AOD_BUFF_COUNT ], left = 0;
		for( Int k = 0; k < AOD_BUFF_COUNT; ++k )
			if( ( buffs & ( 1 << k ) ) == 0 )
				free[ left++ ] = k;
		buffs |= 1 << free[ GameLogicRandomValue( 0, left - 1 ) ];
	}
	return buffs;
}

/* The armour's cut (50% in AodReforged.ini) at the level's share: Easy's 60 lets 70% of a resisted hit through, Brutal's
	 90 55%, Insane's 120 40%.  Never under nothing, never over the whole hit. */
Real Aod_resistFactor( Real coefficient, Int level )
{
	const Real factor = 1.0f - ( 1.0f - coefficient ) * (Real)Aod_levelRules( level ).resist / 100.0f;
	return factor < 0.0f ? 0.0f : factor > 1.0f ? 1.0f : factor;
}

Real Aod_noBuildRadius( const std::vector<Coord3D> &entries, const std::vector<Coord3D> &starts )
{
	Real radius = (Real)AOD_NO_BUILD_RADIUS;
	for( UnsignedInt e = 0; e < entries.size(); ++e )
		for( UnsignedInt s = 0; s < starts.size(); ++s )
		{
			const Real dx = starts[s].x - entries[e].x, dy = starts[s].y - entries[e].y;
			radius = min( radius, sqrtf( dx * dx + dy * dy ) - (Real)AOD_NO_BUILD_HOME );
		}
	return max( radius, 0.0f );
}

Bool Aod_noBuildAt( const Coord3D &entry, Real radius, const Coord3D &at, Real footprint )
{
	const Real reach = radius + footprint;
	const Real dx = at.x - entry.x, dy = at.y - entry.y;
	return radius > 0.0f && dx * dx + dy * dy < reach * reach;
}

/* 6 + 4w + w*w/3 on the first batches let China's and the GLA's whole-budget reference defences fall between
	 waves 7 and 12 (America's held to 16); this curve is a quarter lighter by wave 10.  Past wave 20 (166 points,
	 about 24 units a lane) it levels off towards AOD_POINTS_MOST, so a wave stays within the walking cap:
	 175 at 21, 216 at 30, 241 at 50, 254 at 100, 263 at 500. */
Int Aod_wavePoints( Int wave, Int level )
{
	const Int w = formulaWave( wave );
	const Int at20 = 6 + 3 * AOD_GROWTH_WAVES + AOD_GROWTH_WAVES * AOD_GROWTH_WAVES / 4;
	const Int easy = w <= AOD_GROWTH_WAVES ? 6 + 3 * w + w * w / 4
		: at20 + ( AOD_POINTS_MOST - at20 ) * ( w - AOD_GROWTH_WAVES ) / ( w - AOD_GROWTH_WAVES + 10 );
	return easy * Aod_levelRules( level ).points / 100;
}

/* A kind's weight in a wave's draw: even to wave 3, then leaning a point's worth more every wave towards the dear
	 ones: at wave 10 a Paladin (9 points) is drawn 5.7 times as often as a Rebel for its weight, at wave 20 7.2.
	 The lean stops growing at wave 100, where it hardly moves any more. */
Int Aod_kindWeight( Int kind, Int wave )
{
	return 10 + 2 * Aod_kind( kind ).points * max( 0, min( wave, 100 ) - 3 );
}

Int Aod_waveRank( Int wave, Int level )
{
	wave += Aod_levelRules( level ).rankEarlier;
	if( wave >= 18 ) return LEVEL_HEROIC;
	if( wave >= 14 ) return LEVEL_ELITE;
	if( wave >= 8 ) return LEVEL_VETERAN;
	return LEVEL_REGULAR;
}

/// ticks a game second at this match's speed, read every time (never kept: the speed is per match)
static UnsignedInt gameSecond( void )
{
	const UnsignedInt frames = (UnsignedInt)LOGICFRAMES_PER_GAME_SECOND;
	return frames > 0 ? frames : 1;
}

/// the reference defence's share as the replay being played back recorded it (RecorderClass::readReplayHeader)
static Int theReplayReferencePercent = 0;

Int Aod_referencePercentAsked( void )
{
	char percent[16];
	if( !findEarlyCommandLineValue( L"-aodreference", percent, sizeof( percent ) ) )
		return 0;
	return max( 0, min( 100, atoi( percent ) ) );
}

void Aod_setReplayReferencePercent( Int percent )
{
	theReplayReferencePercent = max( 0, min( 100, percent ) );
}

/// a seat: a playable side that is not watching
static Bool isSeat( const Player *player )
{
	return player != NULL && player->isPlayableSide() && !player->isPlayerObserver();
}

//-------------------------------------------------------------------------------------------------
AodDirector::AodDirector( void )
{
	m_active = FALSE;
	reset();
}

//-------------------------------------------------------------------------------------------------
void AodDirector::reset( void )
{
	m_active = FALSE;
	m_exit = NULL;
	m_enemyPlayer = -1;
	m_seats = 0;
	m_paths.clear();
	m_stops.clear();
	m_kinds.clear();
	m_boss = NULL;
	m_exitFX = NULL;
	for( Int k = 0; k < AOD_BUFF_COUNT; ++k )
		m_resist[k] = NULL;
	m_resistLogged = 0;
	m_shotsLogged = m_standingShotsLogged = 0;
	m_sentOn = m_takenOff = 0;
	m_noBuildRadius = 0.0f;
	m_wave = 0;
	m_nextWaveFrame = 0;
	m_nextSpawnFrame = 0;
	m_pending.clear();
	m_nextWave = 0;
	m_next.clear();
	m_nextBuffs = m_nextBossBuffs = 0;
	m_units.clear();
	m_lives = AOD_LIVES;
	m_over = OVER_NOT;
	m_spawnTurn = 0;
	m_spawned = m_kills = m_leaks = 0;
	m_books.clear();
	m_survived = 0;
	for( Int n = 0; n < AOD_LANES_MOST; ++n )
		m_catchUp[n] = FALSE;
	m_cashSet = FALSE;
	m_level = AOD_LEVEL_EASY;
	m_refPercent = 0;
	m_refStarted = FALSE;
	m_refSpots.clear();
	for( Int n = 0; n < AOD_LANES_MOST; ++n )
	{
		m_refEarned[n] = m_refSpent[n] = m_refBought[n] = m_refNextSpot[n] = m_refPlants[n] = 0;
		m_refHeld[n].clear();
	}
}

//-------------------------------------------------------------------------------------------------
void AodDirector::newMap( Bool loadingSaveGame )
{
	reset();

	PolygonTrigger *exit = TheTerrainLogic->getTriggerAreaByName( "AOD_Exit" );
	if( exit == NULL )
		return;
	for( Int n = 1; n <= AOD_LANES_MOST; ++n )
	{
		AsciiString name;
		name.format( "AOD_Entry_%d", n );
		const Waypoint *entry = TheTerrainLogic->getWaypointByName( name );
		if( entry == NULL )
			break;
		// the lane's stops in order, down the single link each has
		std::vector<Coord3D> stops;
		std::vector<AsciiString> names;
		for( const Waypoint *way = entry; way != NULL && stops.size() < 1000; way = way->getNumLinks() > 0 ? way->getLink( 0 ) : NULL )
		{
			stops.push_back( *way->getLocation() );
			names.push_back( way->getName() );
		}
		m_paths.push_back( stops );
		m_stops.push_back( names );
	}
	Player *civilian = ThePlayerList->findPlayerWithNameKey( NAMEKEY( "PlyrCivilian" ) );
	if( m_paths.empty() || civilian == NULL )
	{
		DEBUG_LOG(( "HEADLESS AOD: the map has AOD_Exit but %s, so the mode stays off\n",
								m_paths.empty() ? "no AOD_Entry_1" : "no PlyrCivilian to own the waves" ));
		m_paths.clear();
		m_stops.clear();
		return;
	}

	m_active = TRUE;
	m_exit = exit;
	m_enemyPlayer = civilian->getPlayerIndex();
	// the no-build zones round the entries, short of every start the map has (AOD_NO_BUILD_HOME), from the map alone
	{
		std::vector<Coord3D> entries, starts;
		for( UnsignedInt n = 0; n < m_paths.size(); ++n )
			entries.push_back( m_paths[n].front() );
		for( Int n = 1; n <= MAX_SLOTS; ++n )
		{
			AsciiString name;
			name.format( "Player_%d_Start", n );
			const Waypoint *start = TheTerrainLogic->getWaypointByName( name );
			if( start != NULL )
				starts.push_back( *start->getLocation() );
		}
		m_noBuildRadius = Aod_noBuildRadius( entries, starts );
	}
	for( Int k = 0; k < Aod_kindCount(); ++k )
	{
		m_kinds.push_back( TheThingFactory->findTemplate( Aod_kind( k ).name, FALSE ) );
		if( m_kinds.back() == NULL )
			DEBUG_LOG(( "HEADLESS AOD: no '%s' template in the data, the waves come without it\n", Aod_kind( k ).name ));
	}
	m_boss = TheThingFactory->findTemplate( Aod_bossName(), FALSE );
	// the mode's own exit flare (FXListReforged.ini); the uplink's death as before on data without it
	m_exitFX = TheFXListStore != NULL ? TheFXListStore->findFXList( "FX_AodExit" ) : NULL;
	if( m_exitFX == NULL && TheFXListStore != NULL )
		m_exitFX = TheFXListStore->findFXList( "FX_ParticleUplinkDeathInitial" );
	// the resistances' armours; data without one draws it still and lets its hits through whole
	for( Int k = 0; k < AOD_BUFF_COUNT; ++k )
	{
		m_resist[k] = TheArmorStore != NULL ? TheArmorStore->findArmorTemplate( Aod_buffArmorName( k ) ) : NULL;
		if( m_resist[k] == NULL )
			DEBUG_LOG(( "HEADLESS AOD: no armour '%s' in the data, that resistance stops nothing\n", Aod_buffArmorName( k ) ));
	}

	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
		if( isSeat( ThePlayerList->getNthPlayer( i ) ) )
			++m_seats;

	if( !loadingSaveGame )
	{
		// the map, not the lobby, makes the sides: every seat together, the waves against all of them
		for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
		{
			Player *player = ThePlayerList->getNthPlayer( i );
			if( !isSeat( player ) )
				continue;
			for( Int j = 0; j < ThePlayerList->getPlayerCount(); ++j )
			{
				Player *other = ThePlayerList->getNthPlayer( j );
				if( other != player && isSeat( other ) )
					player->setPlayerRelationship( other, ALLIES );
			}
			player->setPlayerRelationship( civilian, ENEMIES );
			civilian->setPlayerRelationship( player, ENEMIES );
			/* no shroud and no fog for a seat (the owner, 2026-11-29: "aod mapler açık olsun foga gerek yok"): a looker on
				 every cell for good, as the reveal-map-permanently script action does.  The cells' lookers are in the save,
				 so a load keeps it without this; the waves' player is left as it was. */
			ThePartitionManager->revealMapForPlayerPermanently( player->getPlayerIndex() );
		}
	}

	/* The reference defence: a skirmish dev aid that plays every seat with a fixed share of the money the
		 mode pays it, to tune the waves against (no human can play a test).  Dead in a network game.  The
		 skirmish's replay carries the share ("AR=" in its header, RecorderClass) and plays it back. */
	if( TheGameLogic->isInSkirmishGame() )
		m_refPercent = Aod_referencePercentAsked();
	else if( TheGameLogic->isInReplayGame() )
		m_refPercent = theReplayReferencePercent;
	if( m_refPercent > 0 )
		DEBUG_LOG(( "HEADLESS AOD: the reference defence plays every seat with %d%% of what it is paid\n", m_refPercent ));

	/* The difficulty: the room's AL, from the options every machine agreed on (a replay's from its header), Easy
		 without it or off an AOD-named map, the writer's own gate (Aod_levelOfGame); a load takes the save's (xfer)
		 over this. */
	if( !loadingSaveGame && TheGameInfo != NULL )
		m_level = Aod_levelOfGame( TheGameInfo );
	DEBUG_LOG(( "HEADLESS AOD LEVEL: %d\n", m_level ));

	m_nextWaveFrame = TheGameLogic->getFrame() + AOD_FIRST_WAVE_SECONDS * gameSecond();
	m_lives = AOD_LIVES * (Int)m_paths.size();		// twenty a seat; a save's own count comes back over it
	DEBUG_LOG(( "HEADLESS AOD: on; %d seats, %d lanes, %d lives, waves of player %d, first wave at frame %u\n",
							m_seats, (Int)m_paths.size(), m_lives, m_enemyPlayer, m_nextWaveFrame ));
	for( UnsignedInt n = 0; n < m_paths.size(); ++n )
		DEBUG_LOG(( "HEADLESS AOD: lane %d from (%.0f,%.0f) to (%.0f,%.0f), %d stops, no structure within %.0f of its entry\n", (Int)n + 1,
								m_paths[n].front().x, m_paths[n].front().y, m_paths[n].back().x, m_paths[n].back().y, (Int)m_paths[n].size() - 1,
								m_noBuildRadius ));
}

//-------------------------------------------------------------------------------------------------
Bool AodDirector::inExit( const Object *obj ) const
{
	ICoord3D at;
	at.x = (Int)obj->getPosition()->x;
	at.y = (Int)obj->getPosition()->y;
	at.z = 0;
	return m_exit != NULL && m_exit->pointInTrigger( at );
}

//-------------------------------------------------------------------------------------------------
Int AodDirector::nearestStop( const Object *obj, Int lane ) const
{
	Int best = 0;
	Real least = 1.0e30f;
	const std::vector<Coord3D> &stops = m_paths[lane];
	for( UnsignedInt k = 0; k < stops.size(); ++k )
	{
		const Real dx = obj->getPosition()->x - stops[k].x, dy = obj->getPosition()->y - stops[k].y;
		if( dx * dx + dy * dy < least )
		{
			least = dx * dx + dy * dy;
			best = (Int)k;
		}
	}
	return best;
}

//-------------------------------------------------------------------------------------------------
/// The map stands seat n's start in lane n's sector (RMGLayout::buildAod), so a lane's seat is the one on its start.
Player *AodDirector::seatOfLane( Int lane ) const
{
	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
	{
		Player *player = ThePlayerList->getNthPlayer( i );
		if( isSeat( player ) && player->getMpStartIndex() == lane )
			return player;
	}
	return NULL;
}

//-------------------------------------------------------------------------------------------------
void AodDirector::pay( Player *seat, Int lane, Int amount )
{
	if( amount <= 0 || seat == NULL || !seat->hasAnyObjects() )
		return;
	seat->getMoney()->deposit( (UnsignedInt)amount, FALSE );
	if( lane >= 0 && lane < AOD_LANES_MOST )
		m_refEarned[lane] += amount;
}

//-------------------------------------------------------------------------------------------------
/// a wave's kinds for a log line: "-1 0 0 3"
static AsciiString kindsText( const std::vector<Int> &kinds )
{
	AsciiString text, one;
	for( UnsignedInt i = 0; i < kinds.size(); ++i )
	{
		one.format( i == 0 ? "%d" : " %d", kinds[i] );
		text.concat( one );
	}
	return text;
}

/// a wave's resistances for a log line: "; resists FLAME, its boss EMP AP"
static AsciiString buffsText( Int buffs, Int bossBuffs )
{
	static const char *const NAMES[ AOD_BUFF_COUNT ] = { "EMP", "TOXIN", "FLAME", "ROCKET", "AP", "RADIATION" };
	AsciiString text;
	for( Int pass = 0; pass < 2; ++pass )
	{
		const Int mask = pass == 0 ? buffs : bossBuffs;
		if( mask == 0 )
			continue;
		text.concat( pass == 0 ? "; resists" : "; its boss resists" );
		for( Int k = 0; k < AOD_BUFF_COUNT; ++k )
			if( mask & ( 1 << k ) )
			{
				text.concat( " " );
				text.concat( NAMES[k] );
			}
	}
	return text;
}

//-------------------------------------------------------------------------------------------------
/* The announcer (the owner, 2026-11-29: Alice, a British command voice), as Apocalypse's and Direct Strike's: the
	 director names a moment of AnnouncerReforged.ini and ModeAnnouncer plays it after the tick for the local player,
	 one line at a time, a take drawn by the client.  Nothing comes back, so no logic value and no logic draw changes. */
enum { AOD_VOICE_NEXT_SECONDS = 10 };		///< game seconds before a wave that the announcer says the next one comes soon

/// what the announcer calls a wave as it comes out: a boss wave, an air wave, a DANGER wave (most of its units shoot on
/// the move, the panel's DANGER tag), or a plain one
static const char *aodWaveLine( const std::vector<Int> &kinds, const std::vector<const ThingTemplate *> &templates )
{
	if( !kinds.empty() && kinds.front() < 0 )
		return "AodAnnouncerBossWave";
	Int shooters = 0;
	for( UnsignedInt i = 0; i < kinds.size(); ++i )
	{
		const ThingTemplate *thing = kinds[i] >= 0 && kinds[i] < (Int)templates.size() ? templates[ kinds[i] ] : NULL;
		if( thing != NULL && thing->isKindOf( KINDOF_AIRCRAFT ) )
			return "AodAnnouncerAirWave";
		if( Aod_firesOnTheMove( thing ) )
			++shooters;
	}
	return 2 * shooters > (Int)kinds.size() ? "AodAnnouncerDangerWave" : "AodAnnouncerWave";
}

//-------------------------------------------------------------------------------------------------
/** A wave's units, drawn by points out of the kinds it has reached, the boss first on its wave.  One draw
	  serves every lane: each seat meets the same units in the same order (the map is a mirror too). */
void AodDirector::drawWave( Int wave, std::vector<Int> &kinds, Int &buffs, Int &bossBuffs ) const
{
	Int points = Aod_wavePoints( wave, m_level );
	kinds.clear();
	if( Aod_isBossWave( wave ) && m_boss != NULL )
		kinds.push_back( -1 );
	/* Each unit one draw on the logic stream, weighted towards the dearer kinds as the waves go on
		 (Aod_kindWeight), so a late wave is fewer, heavier units and not a crowd of one-point soldiers. */
	while( points > 0 )
	{
		Int eligible[ 32 ], weights[ 32 ], count = 0, total = 0;
		for( Int k = 0; k < Aod_kindCount() && count < 32; ++k )
			if( m_kinds[k] != NULL && Aod_kind( k ).firstWave <= wave && Aod_kind( k ).points <= points )
			{
				weights[ count ] = Aod_kindWeight( k, wave );
				total += weights[ count ];
				eligible[ count++ ] = k;
			}
		if( count == 0 )
			break;
		Int roll = GameLogicRandomValue( 0, total - 1 ), pick = 0;
		while( roll >= weights[ pick ] )
			roll -= weights[ pick++ ];
		const Int k = eligible[ pick ];
		kinds.push_back( k );
		points -= Aod_kind( k ).points;
	}
	// then its resistances, the plain units' and the boss's (Aod_drawBuffs), on the same stream
	buffs = Aod_drawBuffs( wave, m_level, FALSE );
	bossBuffs = !kinds.empty() && kinds.front() < 0 ? Aod_drawBuffs( wave, m_level, TRUE ) : 0;
}

//-------------------------------------------------------------------------------------------------
/** The wave drawn a wave ahead (update) comes out now; a save from before version 5 has none drawn, and the
	  wave is drawn here as it was then. */
void AodDirector::startWave( UnsignedInt now )
{
	++m_wave;
	TheMatchHistory.noteStage( m_wave );
	if( m_nextWave != m_wave )
		drawWave( m_wave, m_next, m_nextBuffs, m_nextBossBuffs );
	m_pending = m_next;
	m_next.clear();
	m_nextWave = 0;
	// the stipend, with the catch-up for a seat whose lane leaked the last wave it finished, both at the wave's pay (Aod_wavePay)
	WaveBook &started = book( m_wave );
	started.buffs = m_nextBuffs;
	started.bossBuffs = m_nextBossBuffs;
	m_nextBuffs = m_nextBossBuffs = 0;
	m_resistLogged = 0;
	m_shotsLogged = m_standingShotsLogged = 0;
	Int lowest = 0, highest = 0;
	for( Int n = 0; n < (Int)m_paths.size(); ++n )
	{
		const Int stipend = Aod_wavePay( m_wave, AOD_STIPEND + ( m_catchUp[n] ? AOD_CATCHUP_PER_POINT * Aod_wavePoints( m_wave ) : 0 ) );
		pay( seatOfLane( n ), n, stipend );
		if( n < AOD_LANES_MOST )
			started.paidStipend[n] = stipend;
		lowest = n == 0 ? stipend : min( lowest, stipend );
		highest = max( highest, stipend );
		// the economy table's money column (econ.py): paid so far (with the start money under the reference), spent by it, in the bank
		Player *seat = seatOfLane( n );
		if( n < AOD_LANES_MOST )
			DEBUG_LOG(( "HEADLESS AOD MONEY: frame %u wave %d lane %d paid %d spent %d bank %d\n", now, m_wave, n + 1, m_refEarned[n], m_refSpent[n],
									seat != NULL ? (Int)seat->getMoney()->countMoney() : 0 ));
	}
	m_nextSpawnFrame = now;
	DEBUG_LOG(( "HEADLESS AOD: frame %u wave %d starts, %d units a lane for %d points%s, strength %d%%, stipend %d to %d, lives %d\n", now, m_wave,
							(Int)m_pending.size(), Aod_wavePoints( m_wave, m_level ), Aod_isBossWave( m_wave ) && m_boss != NULL ? " with a boss" : "",
							Aod_waveStrengthPercent( m_wave, m_level ), lowest, highest, m_lives ));
	DEBUG_LOG(( "HEADLESS AOD KINDS: wave %d comes as %s%s\n", m_wave, kindsText( m_pending ).str(), buffsText( started.buffs, started.bossBuffs ).str() ));
	ModeAnnouncer_say( aodWaveLine( m_pending, m_kinds ) );
}

//-------------------------------------------------------------------------------------------------
Int AodDirector::getBuffs( Int wave, Bool boss ) const
{
	if( wave > 0 && wave == m_nextWave )
		return boss ? m_nextBossBuffs : m_nextBuffs;
	if( wave > 0 && wave <= m_wave && wave < (Int)m_books.size() )
		return boss ? m_books[wave].bossBuffs : m_books[wave].buffs;
	return 0;
}

/** A wave unit's resistances against a hit of that type: each one it has cuts the share its armour in AodReforged.ini
	  lets through, as deep as the level says (Aod_resistFactor).  Off the waves, or with none, the whole hit. */
Real AodDirector::resistShare( const Object *obj, DamageType type ) const
{
	if( !isWaveUnit( obj ) )
		return 1.0f;
	const ObjectID id = obj->getID();
	for( UnsignedInt i = 0; i < m_units.size(); ++i )
	{
		if( m_units[i].id != id )
			continue;
		const Int buffs = getBuffs( m_units[i].wave, m_units[i].kind < 0 );
		Real share = 1.0f;
		for( Int k = 0; k < AOD_BUFF_COUNT; ++k )
			if( ( buffs & ( 1 << k ) ) && m_resist[k] != NULL )
				share *= Aod_resistFactor( m_resist[k]->adjustDamage( type, 1.0f ), m_level );
		return share;
	}
	return 1.0f;
}

Real AodDirector::resistDamage( const Object *obj, DamageType type, Bool missile, Real amount ) const
{
	if( !m_active || amount <= 0.0f )
		return amount;
	// EA's Patriot, Stinger, Tomahawk and rocket buggy missiles hit as plain explosions; their blast is a missile's here
	if( missile && type == DAMAGE_EXPLOSION )
		type = DAMAGE_INFANTRY_MISSILE;
	const Real share = resistShare( obj, type );
	if( share >= 1.0f )
		return amount;
	// the first few cut hits of each wave, for the proof scenarios and the batches' logs
	if( m_resistLogged < 6 )
	{
		++m_resistLogged;
		DEBUG_LOG(( "HEADLESS AOD RESIST: frame %u '%s' %d of wave %d takes %.1f of %.1f (type %d%s)\n", TheGameLogic->getFrame(),
								obj->getTemplate()->getName().str(), (Int)obj->getID(), m_wave, amount * share, amount, (Int)type, missile ? ", a missile's blast" : "" ));
	}
	return amount * share;
}

/// the EMP armour's cut of subdual damage (SUBDUAL_VEHICLE) is the cut of the disabled time
UnsignedInt AodDirector::resistEmpFrames( const Object *obj, UnsignedInt frames ) const
{
	if( !m_active )
		return frames;
	const Real share = resistShare( obj, DAMAGE_SUBDUAL_VEHICLE );
	return share < 1.0f ? (UnsignedInt)REAL_TO_INT( (Real)frames * share ) : frames;
}

//-------------------------------------------------------------------------------------------------
Int AodDirector::countLeft( Int lane, Int kind ) const
{
	Int left = 0;
	for( UnsignedInt i = 0; i < m_pending.size(); ++i )
		left += m_pending[i] == kind ? 1 : 0;
	for( UnsignedInt i = 0; i < m_units.size(); ++i )
		left += m_units[i].wave == m_wave && m_units[i].lane == lane && m_units[i].kind == kind ? 1 : 0;
	return left;
}

Bool AodDirector::isWaveUnit( const Object *obj ) const
{
	return m_active && obj != NULL && obj->getControllingPlayer() != NULL && obj->getControllingPlayer()->getPlayerIndex() == m_enemyPlayer;
}

/// the waves' shells and missiles keep EA's collision rules (WeaponTemplate::shouldProjectileCollideWith)
Bool AodDirector::isWaveWalker( const Object *obj ) const
{
	return isWaveUnit( obj ) && !obj->isKindOf( KINDOF_PROJECTILE );
}

/// every lane's entry from the map (newMap), so every machine and every replay refuses the same spots
Bool AodDirector::forbidsBuildingAt( const Coord3D &at, Real footprint ) const
{
	if( !m_active )
		return FALSE;
	for( UnsignedInt n = 0; n < m_paths.size(); ++n )
		if( Aod_noBuildAt( m_paths[n].front(), m_noBuildRadius, at, footprint ) )
			return TRUE;
	return FALSE;
}

const ThingTemplate *AodDirector::kindTemplate( Int kind ) const
{
	if( kind < 0 )
		return m_boss;
	return kind < (Int)m_kinds.size() ? m_kinds[kind] : NULL;
}

//-------------------------------------------------------------------------------------------------
/** A wave is settled in a lane once all of it is out and the last of it there is dead or gone: a lane that
	  let none through pays its seat the clean wave's bonus, one that leaked earns its seat the catch-up on
	  the next stipend.  alive counts each wave's units still walking each lane. */
void AodDirector::settleWaves( UnsignedInt now, const std::vector<Int> &alive )
{
	const Int lanes = min( (Int)m_paths.size(), (Int)AOD_LANES_MOST );
	for( Int w = 1; w <= m_wave; ++w )
	{
		if( w == m_wave && !m_pending.empty() )
			continue;		// still coming out
		WaveBook &b = book( w );
		for( Int n = 0; n < lanes; ++n )
		{
			const UnsignedInt at = (UnsignedInt)( w * AOD_LANES_MOST + n );
			if( b.settled[n] || ( at < alive.size() && alive[at] > 0 ) )
				continue;
			b.settled[n] = TRUE;
			const Bool clean = b.leaked[n] == 0;
			const Int bonus = clean ? Aod_wavePay( w, AOD_CLEAN_PER_POINT * Aod_wavePoints( w ) ) : 0;
			pay( seatOfLane( n ), n, bonus );
			m_catchUp[n] = !clean;
			DEBUG_LOG(( "HEADLESS AOD PAY: frame %u wave %d lane %d settled, %d leaked; kills %d stipend %d bonus %d\n", now, w, n + 1,
									b.leaked[n], b.paidKills[n], b.paidStipend[n], bonus ));
			// a clean wave is the lane's own news: the announcer tells only the seat that held it
			if( clean && seatOfLane( n ) != NULL )
				ModeAnnouncer_sayTo( seatOfLane( n )->getPlayerIndex(), FALSE, "AodAnnouncerClean", NULL );
		}
	}
}

//-------------------------------------------------------------------------------------------------
AodDirector::WaveBook &AodDirector::book( Int wave )
{
	const UnsignedInt w = (UnsignedInt)max( 0, wave );
	if( w >= m_books.size() )
	{
		WaveBook none;
		memset( &none, 0, sizeof( none ) );
		m_books.resize( w + 1, none );
	}
	return m_books[w];
}

//-------------------------------------------------------------------------------------------------
Coord3D AodDirector::fileSpot( Int lane, Int stop, Int file ) const
{
	// across the lane at that stop: square to the way from the stop before it to the one after
	const std::vector<Coord3D> &stops = m_paths[lane];
	const Int last = (Int)stops.size() - 1;
	Coord3D spot = stops[stop];
	const Real dx = stops[ min( stop + 1, last ) ].x - stops[ max( stop - 1, 0 ) ].x;
	const Real dy = stops[ min( stop + 1, last ) ].y - stops[ max( stop - 1, 0 ) ].y;
	const Real length = sqrtf( dx * dx + dy * dy );
	if( file != 0 && length > 0.0f )
	{
		const Real across = (Real)file * 0.5f * (Real)AOD_FILE_APART;
		spot.x -= dy / length * across;
		spot.y += dx / length * across;
	}
	spot.z = TheTerrainLogic->getGroundHeight( spot.x, spot.y );
	return spot;
}

//-------------------------------------------------------------------------------------------------
/* A plain walk down the lane, never an attack move (the owner, 2026-11-29): nothing stops to fight.  A turret's own
	 idle scan (TurretAI) still aims and fires at what comes in reach while the hull drives on; infantry and every unit
	 without a turret walk past the guns to the exit.  Each unit keeps its file, so a row that came out abreast goes
	 down the lane abreast (the owner, 2026-12-06). */
void AodDirector::walkOn( Object *obj, const Unit &unit, Int from ) const
{
	AIUpdateInterface *ai = obj->getAI();
	if( ai == NULL )
		return;
	std::vector<Coord3D> path;
	for( Int k = from; k < (Int)m_paths[unit.lane].size(); ++k )
		path.push_back( fileSpot( unit.lane, k, unit.file ) );
	if( !path.empty() )
		ai->aiFollowPath( &path, NULL, CMD_FROM_AI );
}

//-------------------------------------------------------------------------------------------------
Object *AodDirector::spawn( Int kind, Int lane, Int file )
{
	const ThingTemplate *tmpl = kind < 0 ? m_boss : m_kinds[kind];
	if( tmpl == NULL || m_paths[lane].empty() )
		return NULL;
	Team *team = ThePlayerList->getNthPlayer( m_enemyPlayer )->getDefaultTeam();
	Object *obj = TheThingFactory->newObject( tmpl, team );
	if( obj == NULL )
		return NULL;
	// on its file at the entry, a little scatter, inside the trench's floor (6.5 cells, 65 units, either side of its middle)
	Coord3D pos = fileSpot( lane, 0, file );
	pos.x += GameLogicRandomValueReal( -6.0f, 6.0f );
	pos.y += GameLogicRandomValueReal( -6.0f, 6.0f );
	pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );
	obj->setOrientation( 0.0f );
	obj->setPosition( &pos );
	for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
	{
		CreateModuleInterface *create = (*m)->getCreate();
		if( create )
			create->onBuildComplete();
	}
	const Int rank = Aod_waveRank( m_wave, m_level );
	if( rank > LEVEL_REGULAR && obj->getExperienceTracker() != NULL )
		obj->getExperienceTracker()->setVeterancyLevel( (VeterancyLevel)rank, FALSE );
	// the boss's share, or the wave's strength (Aod_unitHealthPercent; 100 for a plain unit on Easy's wave 1)
	const Int health = Aod_unitHealthPercent( m_wave, kind < 0, m_level );
	if( health != 100 && obj->getBodyModule() != NULL )
		obj->getBodyModule()->setMaxHealth( obj->getBodyModule()->getMaxHealth() * (Real)health / 100.0f, FULLY_HEAL );
	team->setActive();
	TheAI->pathfinder()->addObjectToPathfindMap( obj );

	Unit unit;
	unit.id = obj->getID();
	unit.kind = kind;
	unit.lane = lane;
	unit.wave = m_wave;
	unit.best = 0;
	unit.since = TheGameLogic->getFrame();
	unit.file = file;
	walkOn( obj, unit, min( 1, (Int)m_paths[lane].size() - 1 ) );
	m_units.push_back( unit );
	++m_spawned;
	if( m_spawned == 1 || ( kind < 0 && lane == 0 ) )
		DEBUG_LOG(( "HEADLESS AOD: frame %u %s '%s' %d out of %s\n", TheGameLogic->getFrame(), kind < 0 ? "the boss" : "the first unit",
								tmpl->getName().str(), (Int)unit.id, m_stops[lane][0].str() ));
	// the first row of lane 1, file by file: abreast across its entry
	if( lane == 0 && m_spawned <= (UnsignedInt)( AOD_FILES * m_paths.size() ) )
		DEBUG_LOG(( "HEADLESS AOD FILE: frame %u '%s' %d on file %d at (%.0f,%.0f)\n", TheGameLogic->getFrame(), tmpl->getName().str(),
								(Int)unit.id, file, pos.x, pos.y ));
	return obj;
}

//-------------------------------------------------------------------------------------------------
/** The match ends for every seat alike: no lives left, or a reference run's waves all seen off.  Nobody wins; the
	* verdict is the waves held (getWavesSurvived), every one before the wave under way, or all of them for a
	* reference run that stopped with nothing walking. */
void AodDirector::lose( UnsignedInt now )
{
	const Bool stopped = m_lives > 0;
	m_over = stopped ? OVER_WON : OVER_LOST;
	m_survived = stopped ? m_wave : max( 0, m_wave - 1 );
	if( stopped )
		DEBUG_LOG(( "HEADLESS AOD: frame %u won, the reference run stops after wave %d, lives %d, %u leaks, %u kills\n", now, m_wave, m_lives, m_leaks, m_kills ));
	else
	{
		DEBUG_LOG(( "HEADLESS AOD: frame %u lost at wave %d, %u leaks, %u kills\n", now, m_wave, m_leaks, m_kills ));
		ModeAnnouncer_say( "AodAnnouncerGameOver", 0 );
	}
	DEBUG_LOG(( "HEADLESS AOD SURVIVED: frame %u %d waves\n", now, m_survived ));
	logWaves( now );
	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
	{
		Player *player = ThePlayerList->getNthPlayer( i );
		if( isSeat( player ) )
			player->killPlayer();
	}
}

//-------------------------------------------------------------------------------------------------
void AodDirector::logWaves( UnsignedInt now ) const
{
	// the last 200 waves at the most, so the line fits the log's buffer
	AsciiString line, one;
	const Int first = max( 1, m_wave - 199 );
	for( Int w = first; w <= m_wave; ++w )
	{
		one.format( " %d", w < (Int)m_books.size() ? m_books[w].leaks : 0 );
		line.concat( one );
	}
	DEBUG_LOG(( "HEADLESS AOD WAVES: frame %u lives lost to waves %d..%d:%s; lives %d; watchdog sent on %d, took off %d\n", now, first, m_wave,
							line.str(), m_lives, m_sentOn, m_takenOff ));
}

//-------------------------------------------------------------------------------------------------
void AodDirector::update( void )
{
	if( !m_active )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = gameSecond();
	const Int lanes = (Int)m_paths.size();

	// the announcer's opening line a little into the match (ModeAnnouncer.h); nothing comes back
	if( now == 3 * LOGICFRAMES_PER_SECOND )
		ModeAnnouncer_say( "AodAnnouncerStart" );

	// every seat starts on the mode's money, whatever the room set (no harvesting here: AodDirector.h)
	if( !m_cashSet )
	{
		m_cashSet = TRUE;
		for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
		{
			Player *player = ThePlayerList->getNthPlayer( i );
			if( !isSeat( player ) )
				continue;
			player->getMoney()->withdraw( player->getMoney()->countMoney(), FALSE );
			player->getMoney()->deposit( (UnsignedInt)Aod_levelRules( m_level ).startCash, FALSE );
		}
	}

	// the dead come off the list and pay, the ones that got out leak, the idle are sent on down their lane
	const UnsignedInt retarget = AOD_RETARGET_SECONDS * second;
	Int walking[ AOD_LANES_MOST ] = { 0 };
	std::vector<Int> alive( (UnsignedInt)( m_wave + 1 ) * AOD_LANES_MOST, 0 );		// wave * AOD_LANES_MOST + lane
	UnsignedInt kept = 0;
	for( UnsignedInt i = 0; i < m_units.size(); ++i )
	{
		Unit unit = m_units[i];
		if( unit.lane < 0 || unit.lane >= lanes )
			unit.lane = 0;		// a save's lane this map does not have
		Object *obj = TheGameLogic->findObjectByID( unit.id );
		if( obj == NULL || obj->isEffectivelyDead() )
		{
			++m_kills;
			// as strong as its wave: past wave 20 a kill pays the wave's strength share of the points
			const Int points = unit.kind < 0 ? 4 * Aod_wavePoints( max( 1, unit.wave ) ) / 10 : Aod_kind( unit.kind ).points;
			const Int earned = Aod_wavePay( unit.wave, AOD_KILL_PAY_PER_POINT * points * Aod_killPayPercent( lanes, m_level ) / 100 );
			pay( seatOfLane( unit.lane ), unit.lane, earned );
			if( unit.wave >= 0 && unit.lane < AOD_LANES_MOST )
				book( unit.wave ).paidKills[unit.lane] += earned;
			continue;
		}
		if( inExit( obj ) )
		{
			const Int cost = unit.kind < 0 ? AOD_BOSS_LEAK : 1;
			++m_leaks;
			m_lives -= cost;
			if( unit.wave >= 0 )
			{
				WaveBook &b = book( unit.wave );
				b.leaks += cost;
				if( unit.lane < AOD_LANES_MOST )
					++b.leaked[unit.lane];
			}
			/* The lives are every seat's, so every seat hears it: the last life, the lives falling to a quarter of the
				 start's, or a leak; nothing on the leak that ends the match, which has the game over line. */
			const Int lowLives = AOD_LIVES * lanes / 4;
			if( m_lives == 1 )
				ModeAnnouncer_say( "AodAnnouncerLastLife", 0 );
			else if( m_lives > 1 && m_lives <= lowLives && m_lives + cost > lowLives )
				ModeAnnouncer_say( "AodAnnouncerLivesLow", 0 );
			else if( m_lives > 0 )
				ModeAnnouncer_say( "AodAnnouncerLeak", 20 );
			if( m_leaks <= 3 || m_leaks % 10 == 0 || unit.kind < 0 )
				DEBUG_LOG(( "HEADLESS AOD: frame %u '%s' %d of wave %d got out of lane %d at (%.0f,%.0f), lives %d\n", now,
										obj->getTemplate()->getName().str(), (Int)unit.id, unit.wave, unit.lane + 1, obj->getPosition()->x, obj->getPosition()->y, m_lives ));
			// it goes in a flare (the client draws it; nothing in the logic reads it back)
			FXList::doFXPos( m_exitFX, obj->getPosition() );
			TheGameLogic->destroyObject( obj );
			continue;
		}
		/* One that has stopped (pushed off its path, a walk the pathfinder gave up on) picks its lane up at the stop
			after the nearest one; the trench walls keep it from going anywhere else. */
		AIUpdateInterface *ai = obj->getAI();
		if( ai != NULL && ( now + (UnsignedInt)unit.id ) % retarget == 0 )
		{
			/* One that has reached no stop further down in AOD_STUCK_SECONDS is sent on as if idle, again every
				 AOD_STUCK_SECONDS, and after three times that is taken off the map: no life, no pay. */
			const Int at = nearestStop( obj, unit.lane );
			const UnsignedInt stuckFor = AOD_STUCK_SECONDS * second;
			if( at > unit.best || now < unit.since )
			{
				unit.best = at;
				unit.since = now;
			}
			const UnsignedInt still = now - unit.since;
			if( still >= 3 * stuckFor )
			{
				DEBUG_LOG(( "HEADLESS AOD: frame %u '%s' %d of wave %d stuck at stop %d of lane %d since frame %u, taken off\n", now,
										obj->getTemplate()->getName().str(), (Int)unit.id, unit.wave, at, unit.lane + 1, unit.since ));
				++m_takenOff;
				TheGameLogic->destroyObject( obj );
				continue;
			}
			if( ai->isIdle() || ( still >= stuckFor && still % stuckFor < retarget ) )
			{
				const Int last = (Int)m_paths[unit.lane].size() - 1;
				++m_sentOn;
				walkOn( obj, unit, min( at + 1, last ) );
			}
		}
		/* The first four shots of each wave on the move and the first eight of a shooter off its walk (the director runs
			 before the object walk, so a shot of the last frame): a turret fires on the move, nothing stops to fight
			 (aodmove scenario). */
		if( obj->getLastShotFiredFrame() + 1 == now )
		{
			const Bool onTheMove = ai != NULL && ai->isMoving();
			Int &logged = onTheMove ? m_shotsLogged : m_standingShotsLogged;
			if( logged < ( onTheMove ? 4 : 8 ) )
			{
				++logged;
				const PhysicsBehavior *physics = obj->getPhysics();
				DEBUG_LOG(( "HEADLESS AOD SHOT: frame %u '%s' %d of wave %d fires near stop %d of lane %d at (%.0f,%.0f), speed %.1f, %s\n", now,
										obj->getTemplate()->getName().str(), (Int)unit.id, unit.wave, nearestStop( obj, unit.lane ), unit.lane + 1,
										obj->getPosition()->x, obj->getPosition()->y, physics != NULL ? physics->getVelocityMagnitude() : 0.0f,
										onTheMove ? "walking" : "standing" ));
			}
		}
		++walking[unit.lane];
		if( unit.wave >= 0 && unit.wave <= m_wave && unit.lane < AOD_LANES_MOST )
			++alive[ (UnsignedInt)( unit.wave * AOD_LANES_MOST + unit.lane ) ];
		m_units[kept++] = unit;
	}
	m_units.resize( kept );
	settleWaves( now, alive );

	if( m_over == OVER_NOT && m_lives <= 0 )
		lose( now );
	if( m_over != OVER_NOT )
		return;

	if( m_pending.empty() )
	{
		/* The waves never end; a -aodreference run alone (a dev aid, dead in a network game) stops once its
			 AOD_REFERENCE_WAVES are seen off, so a batch of them ends as it did when wave 20 was the win. */
		const Bool referenceDone = m_refPercent > 0 && m_wave >= AOD_REFERENCE_WAVES;
		if( referenceDone && m_units.empty() )
		{
			lose( now );
			return;
		}
		if( !referenceDone && now >= m_nextWaveFrame )
			startWave( now );
		else if( !referenceDone && now + AOD_VOICE_NEXT_SECONDS * second == m_nextWaveFrame )
			ModeAnnouncer_say( "AodAnnouncerNextWave" );
	}
	/* The next wave drawn a wave ahead, on the first frame and as each wave starts, so the HUD shows what comes; the
		 same draw startWave made before 2026-11-28, one wave sooner on the stream. */
	if( m_nextWave != m_wave + 1 )
	{
		m_nextWave = m_wave + 1;
		drawWave( m_nextWave, m_next, m_nextBuffs, m_nextBossBuffs );
		DEBUG_LOG(( "HEADLESS AOD KINDS: frame %u wave %d drawn as %s%s\n", now, m_nextWave, kindsText( m_next ).str(),
								buffsText( m_nextBuffs, m_nextBossBuffs ).str() ));
	}
	/* The next row out of every entry at once, up to AOD_FILES abreast, while every lane is under its share of the
		 cap: no lane gets its units sooner because another lane's are slow to die, and a row stops at the cap. */
	Int row = now >= m_nextSpawnFrame ? min( (Int)AOD_FILES, (Int)m_pending.size() ) : 0;
	for( Int n = 0; n < lanes; ++n )
		row = min( row, (Int)AOD_ALIVE_CAP / lanes - walking[n] );
	if( row > 0 )
	{
		for( Int i = 0; i < row; ++i )
		{
			// files -2, 0 and 2 for a row of three (half AOD_FILE_APART steps), -1 and 1 for two, the middle for one
			const Int file = 2 * i - ( row - 1 );
			for( Int n = 0; n < lanes; ++n )
				spawn( m_pending[i], n, file );
		}
		m_pending.erase( m_pending.begin(), m_pending.begin() + row );
		m_nextSpawnFrame = now + AOD_SPAWN_GAP_FRAMES * row;
		if( m_pending.empty() )
			m_nextWaveFrame = now + Aod_levelRules( m_level ).waveGapSeconds * second;
	}

	if( m_refPercent > 0 && now % second == 0 )
		referenceDefence( now );

	if( now % ( AOD_LOG_SECONDS * second ) == 0 )
	{
		// the oldest walker's place on its lane: how far down it the waves have got
		Int stop = -1, lane = 0;
		Coord3D at;
		at.zero();
		const Object *oldest = m_units.empty() ? NULL : TheGameLogic->findObjectByID( m_units[0].id );
		if( oldest != NULL )
		{
			lane = m_units[0].lane;
			stop = nearestStop( oldest, lane );
			at = *oldest->getPosition();
		}
		DEBUG_LOG(( "HEADLESS AOD: frame %u wave %d walking %d to come %d spawned %u kills %u leaks %u lives %d; oldest at (%.0f,%.0f) stop %d of %d on lane %d\n",
								now, m_wave, (Int)m_units.size(), (Int)m_pending.size(), m_spawned, m_kills, m_leaks, m_lives, at.x, at.y, stop,
								(Int)m_paths[lane].size() - 1, lane + 1 ));
		if( now % ( 6 * AOD_LOG_SECONDS * second ) == 0 )
			logWaves( now );
	}
}

//-------------------------------------------------------------------------------------------------
// The reference defence: a dev aid.  It stands in for a human on every seat so the waves can be tuned
// without one: whatever share of the money the mode has paid a seat it is allowed, it spends on its side's
// standard defences, put on the rim beside the seat's lane from the exit back, a power plant first whenever
// the side runs short.  The rest of the seat's money stays in the bank.
//-------------------------------------------------------------------------------------------------

/// the widest footprint the reference puts down, a China power plant's box (27 by 34) round: its spots keep out of the no-build zones by it
static const Real AOD_REF_FOOTPRINT = 45.0f;

/// spots on the high ground beside each lane, either side of every stop, the ones that cover the most lane first
void AodDirector::findReferenceSpots( void )
{
	m_refSpots.assign( m_paths.size(), std::vector<Coord3D>() );
	for( UnsignedInt n = 0; n < m_paths.size(); ++n )
	{
		const std::vector<Coord3D> &stops = m_paths[n];
		std::vector<Coord3D> candidates;
		for( Int k = (Int)stops.size() - 2; k >= 1; --k )
		{
			const Real dx = stops[k + 1].x - stops[k - 1].x, dy = stops[k + 1].y - stops[k - 1].y;
			const Real length = sqrtf( dx * dx + dy * dy );
			if( length <= 0.0f )
				continue;
			for( Int side = -1; side <= 1; side += 2 )
			{
				// every spot on the plateau 90 to 190 units out (the floor is 24 bytes, the plateau 62: 15 units over the stop is well up the wall)
				for( Real out = 90.0f; out <= 190.0f; out += 25.0f )
				{
					Coord3D spot;
					spot.x = stops[k].x - dy / length * out * (Real)side;
					spot.y = stops[k].y + dx / length * out * (Real)side;
					spot.z = TheTerrainLogic->getGroundHeight( spot.x, spot.y );
					// and none where a player may not build, round any lane's entry (AOD_NO_BUILD_RADIUS)
					if( spot.z >= stops[k].z + 15.0f && !forbidsBuildingAt( spot, AOD_REF_FOOTPRINT ) )
						candidates.push_back( spot );
				}
			}
		}
		/* The lane as points 20 units apart, each worth 1 until a gun covers it and half as much again for each gun
			 after: the spots taken in turn by how much lane they see within 220 units, so the first guns stand at the
			 turns where the lane passes them twice and the last ones fill the straights. Seeing counts the terrain:
			 a gun's shot needs a clear line over the rim (Weapon::isClearFiringLineOfSightTerrain), and from 150 units
			 back the trench wall hides its floor, so guns there never fired (a GLA one-seat run, 0 kills in 20
			 leaks). Taking the stops from the exit back put the first guns at a ring's run into the pit, where a
			 Technical is in reach for two seconds. */
		std::vector<Coord3D> lane;
		for( UnsignedInt k = 1; k < stops.size(); ++k )
		{
			const Real dx = stops[k].x - stops[k - 1].x, dy = stops[k].y - stops[k - 1].y;
			const Int steps = max( 1, (Int)( sqrtf( dx * dx + dy * dy ) / 20.0f ) );
			for( Int s = 0; s < steps; ++s )
			{
				Coord3D p = stops[k - 1];
				p.x += dx * (Real)s / (Real)steps;
				p.y += dy * (Real)s / (Real)steps;
				lane.push_back( p );
			}
		}
		const Real reach2 = 220.0f * 220.0f;
		// the lane points each spot sees: in reach, a gun's height over the spot to a man's height over the floor
		std::vector< std::vector<Int> > sees( candidates.size() );
		for( UnsignedInt c = 0; c < candidates.size(); ++c )
		{
			Coord3D gun = candidates[c];
			gun.z += 12.0f;
			for( UnsignedInt i = 0; i < lane.size(); ++i )
			{
				const Real lx = lane[i].x - gun.x, ly = lane[i].y - gun.y;
				if( lx * lx + ly * ly > reach2 )
					continue;
				Coord3D target = lane[i];
				target.z = TheTerrainLogic->getGroundHeight( target.x, target.y ) + 6.0f;
				if( ThePartitionManager->isClearLineOfSightTerrain( NULL, gun, NULL, target ) )
					sees[c].push_back( (Int)i );
			}
		}
		std::vector<Real> worth( lane.size(), 1.0f );
		std::vector<Bool> taken( candidates.size(), FALSE );
		for( ;; )
		{
			Int best = -1;
			Real bestWorth = 0.0f;
			for( UnsignedInt c = 0; c < candidates.size(); ++c )
			{
				if( taken[c] )
					continue;
				Bool clear = TRUE;
				for( UnsignedInt s = 0; s < m_refSpots[n].size() && clear; ++s )
				{
					const Real sx = candidates[c].x - m_refSpots[n][s].x, sy = candidates[c].y - m_refSpots[n][s].y;
					clear = sx * sx + sy * sy > 90.0f * 90.0f;
				}
				if( !clear )
				{
					taken[c] = TRUE;
					continue;
				}
				Real covered = 0.0f;
				for( UnsignedInt i = 0; i < sees[c].size(); ++i )
					covered += worth[ sees[c][i] ];
				if( covered > bestWorth )
				{
					best = (Int)c;
					bestWorth = covered;
				}
			}
			if( best < 0 )
				break;
			taken[best] = TRUE;
			m_refSpots[n].push_back( candidates[best] );
			for( UnsignedInt i = 0; i < sees[best].size(); ++i )
				worth[ sees[best][i] ] *= 0.5f;
		}
	}
}

void AodDirector::referenceDefence( UnsignedInt now )
{
	if( !m_refStarted )
	{
		m_refStarted = TRUE;
		findReferenceSpots();
		for( Int n = 0; n < (Int)m_paths.size() && n < AOD_LANES_MOST; ++n )
		{
			Player *seat = seatOfLane( n );
			m_refEarned[n] += seat != NULL ? (Int)seat->getMoney()->countMoney() : 0;		// the start money
			DEBUG_LOG(( "HEADLESS AOD REF: lane %d seat %s, start money %d, %d spots\n", n + 1,
									seat != NULL ? seat->getBaseSide().str() : "none", m_refEarned[n], (Int)m_refSpots[n].size() ));
		}
	}
	for( Int n = 0; n < (Int)m_paths.size() && n < AOD_LANES_MOST; ++n )
	{
		Player *seat = seatOfLane( n );
		if( seat == NULL || !seat->hasAnyObjects() )
			continue;
		const AsciiString side = seat->getBaseSide();
		/* The side's defences, taken in turn, the power plant they need, and the upgrades a player buys for them, one
			 for every four guns.  China's Gattling cannons and Overlords get Chain Guns and Uranium Shells; the GLA's
			 Stinger sites and Marauders AP Rockets, Junk Repair and fortified structures, with a tunnel's gun in the
			 turn.  Without upgrades China and the GLA fell at waves 8-12 with the whole budget (#869).  The Inferno
			 cannon and the Rocket Buggy were tried in their place (batch e10) and did worse: from the rim the lane is
			 inside their shortest reach.  America's Patriots and Fire Bases held longest and are left as they were. */
		const char *gla[5] = { "GLAStingerSite", "GLATankMarauder", "GLAStingerSite", "GLATankMarauder", "GLATunnelNetwork" };
		const char *glaUp[3] = { "Upgrade_GLAAPRockets", "Upgrade_GLAJunkRepair", "Upgrade_GLAFortifiedStructure" };
		const char *usa[3] = { "AmericaPatriotBattery", "AmericaFireBase", "AmericaPatriotBattery" };
		const char *china[3] = { "ChinaGattlingCannon", "ChinaTankOverlord", "ChinaTankOverlord" };
		const char *chinaUp[2] = { "Upgrade_ChinaChainGuns", "Upgrade_ChinaUraniumShells" };
		const char **buys = gla, **ups = glaUp;
		Int buyCount = 5, upCount = 3;
		const char *plant = NULL;
		if( side.compareNoCase( "USA" ) == 0 || side.compareNoCase( "America" ) == 0 )
		{
			buys = usa;
			buyCount = 3;
			ups = NULL;
			upCount = 0;
			plant = "AmericaPowerPlant";
		}
		else if( side.compareNoCase( "China" ) == 0 )
		{
			buys = china;
			buyCount = 3;
			ups = chinaUp;
			upCount = 2;
			plant = "ChinaPowerPlant";
		}
		/* One repair a second, as a player's one dozer or worker does: the most hurt of the seat's guns gets back 3% of
			 its health, free, as a repair is.  A gun at the rim trades fire with every wave that passes it. */
		{
			Object *hurt = NULL;
			Real worst = 1.0f;
			for( UnsignedInt s = 0; s < m_refHeld[n].size(); ++s )
			{
				Object *gun = m_refHeld[n][s] != INVALID_ID ? TheGameLogic->findObjectByID( m_refHeld[n][s] ) : NULL;
				if( gun == NULL || gun->isEffectivelyDead() || gun->getBodyModule() == NULL || gun->getBodyModule()->getMaxHealth() <= 0.0f )
					continue;
				const Real share = gun->getBodyModule()->getHealth() / gun->getBodyModule()->getMaxHealth();
				if( share < worst )
				{
					worst = share;
					hurt = gun;
				}
			}
			if( hurt != NULL )
				hurt->attemptHealing( 0.03f * hurt->getBodyModule()->getMaxHealth(), NULL );
		}
		// the next upgrade the seat lacks, once it has four guns for every upgrade it owns; saved up for before another gun
		Bool saving = FALSE;
		for( Int u = 0, owned = 0; u < upCount; ++u )
		{
			const UpgradeTemplate *up = TheUpgradeCenter->findUpgrade( ups[u] );
			if( up == NULL )
				continue;
			if( seat->hasUpgradeComplete( up ) )
			{
				++owned;
				continue;
			}
			const Int cost = up->calcCostToBuild( seat );
			if( m_refBought[n] < 4 * ( owned + 1 ) )
				break;
			saving = cost > m_refEarned[n] * m_refPercent / 100 - m_refSpent[n] || cost > (Int)seat->getMoney()->countMoney();
			if( !saving )
			{
				seat->getMoney()->withdraw( (UnsignedInt)cost, FALSE );
				m_refSpent[n] += cost;
				seat->addUpgrade( up, UPGRADE_STATUS_COMPLETE );
				DEBUG_LOG(( "HEADLESS AOD REF: frame %u lane %d buys '%s' for %d, spent %d of %d earned\n", now, n + 1, ups[u], cost,
										m_refSpent[n], m_refEarned[n] ));
			}
			break;
		}
		for( Int guard = 0; guard < 8 && !saving; ++guard )
		{
			const Bool needPower = plant != NULL && !seat->getEnergy()->hasSufficientPower();
			const ThingTemplate *tmpl = TheThingFactory->findTemplate( needPower ? plant : buys[ m_refBought[n] % buyCount ], FALSE );
			if( tmpl == NULL )
				break;
			/* An Overlord comes with its Gattling Cannon on top, as every player builds it: without it China's guns had no answer
				 to the Comanches from wave 12 but the Gattling Cannon, one gun in three. */
			const UpgradeTemplate *addOn = !needPower && tmpl->getName().compare( "ChinaTankOverlord" ) == 0
				? TheUpgradeCenter->findUpgrade( "Upgrade_ChinaOverlordGattlingCannon" ) : NULL;
			const Int cost = tmpl->calcCostToBuild( seat ) + ( addOn != NULL ? addOn->calcCostToBuild( seat ) : 0 );
			const Int allowed = m_refEarned[n] * m_refPercent / 100 - m_refSpent[n];
			if( cost > allowed || cost > (Int)seat->getMoney()->countMoney() )
				break;
			Coord3D pos;
			Int spot = -1;
			if( needPower )
			{
				// beside the start, a ring of plants
				AsciiString name;
				name.format( "Player_%d_Start", n + 1 );
				const Waypoint *start = TheTerrainLogic->getWaypointByName( name );
				if( start == NULL )
					break;
				// a row of five, rows going on: any spread will do, the plants only have to stand apart and clear of the start
				// and out of the no-build zones (a slot inside one is passed over for good; ten rows of them in one go, no plant)
				Bool placed = FALSE;
				for( Int tries = 0; tries < 50 && !placed; ++tries )
				{
					const Int plants = m_refPlants[n]++;
					pos = *start->getLocation();
					pos.x += 70.0f * (Real)( ( plants % 5 ) - 2 );
					pos.y -= 160.0f + 70.0f * (Real)( plants / 5 );
					placed = !forbidsBuildingAt( pos, AOD_REF_FOOTPRINT );
				}
				if( !placed )
					break;
			}
			else
			{
				/* The first spot whose gun is gone: a gun at the rim trades fire with the waves (they see it as it sees
					 them), and a player builds again where one fell. */
				std::vector<ObjectID> &held = m_refHeld[n];
				if( held.size() < m_refSpots[n].size() )
					held.resize( m_refSpots[n].size(), INVALID_ID );
				spot = -1;
				for( UnsignedInt s = 0; s < held.size() && spot < 0; ++s )
				{
					const Object *gun = held[s] != INVALID_ID ? TheGameLogic->findObjectByID( held[s] ) : NULL;
					if( gun == NULL || gun->isEffectivelyDead() )
						spot = (Int)s;
				}
				if( spot < 0 )
					break;
				pos = m_refSpots[n][spot];
				m_refNextSpot[n] = max( m_refNextSpot[n], spot + 1 );
			}
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );
			Object *obj = TheThingFactory->newObject( tmpl, seat->getDefaultTeam() );
			if( obj == NULL )
				break;
			obj->setPosition( &pos );
			for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
			{
				CreateModuleInterface *create = (*m)->getCreate();
				if( create )
					create->onBuildComplete();
			}
			TheAI->pathfinder()->addObjectToPathfindMap( obj );
			if( addOn != NULL )
				obj->giveUpgrade( addOn );
			/* A tank put down as a gun guards its spot and goes after nothing beyond it, as a player parks it on the rim: an idle
				 unit chases what it sees, and since #878 it sees the whole trench. */
			if( !needPower && obj->getAI() != NULL && !obj->isKindOf( KINDOF_STRUCTURE ) )
				obj->getAI()->aiGuardPosition( &pos, GUARDMODE_GUARD_WITHOUT_PURSUIT, CMD_FROM_AI );
			if( spot >= 0 )
				m_refHeld[n][spot] = obj->getID();
			seat->getMoney()->withdraw( (UnsignedInt)cost, FALSE );
			m_refSpent[n] += cost;
			if( !needPower )
				++m_refBought[n];
			DEBUG_LOG(( "HEADLESS AOD REF: frame %u lane %d buys '%s' for %d at (%.0f,%.0f), spent %d of %d earned\n", now, n + 1,
									tmpl->getName().str(), cost, pos.x, pos.y, m_refSpent[n], m_refEarned[n] ));
		}
	}
}

//-------------------------------------------------------------------------------------------------
/* The CRC is the save's bytes.  An Easy match wrote version 6 until the resistances, so that a replay from before the
	 difficulty checked against the CRCs it recorded; the resistances' draw moved every wave after wave 2 on the logic
	 stream, so no older AOD replay plays on and the CRC writes the version a save does. */
void AodDirector::crc( Xfer *xfer )
{
	xferAs( xfer, 9 );
}

//-------------------------------------------------------------------------------------------------
/** Version 1: the wave clock, the wave's units still to come, the walking units, lives and counts.
	  The lanes, the exit, the owner and the templates come from the map and the data on every load.
	  Version 2 adds each walking unit's lane and wave, and the lives lost to each wave: the waves walk
	  entry to exit, every lane at once (version 1 walked to a base; its units read lane 1, wave 0).
	  Version 3 adds the reference defence's book (a dev aid's, so a reloaded reference game does not buy
	  again on spots it took); its spots come from the map again (loadPostProcess).  Older saves keep
	  the book newMap began with.
	  Version 4 adds the money's book: what got out of each lane in each wave, which waves each lane has
	  settled, which lanes are owed the catch-up, that the start money was set, and how far each walking
	  unit has got and since when, and the reference's spots and its gun on each.  An older save had its
	  money set already and is taken as settled up to its last wave; its units start their watch at the
	  load; its reference sees every spot free and may build on one it holds.
	  Version 5 adds the next wave, drawn a wave ahead for the HUD; an older save draws it on its first frame.
	  Version 6: the waves never end, so every wave's book (lives lost, leaks and settling per lane) goes at the end
	  as long as the waves have run, with the waves held; an older save's fixed books for waves 0..20 are read
	  where they lay, and its waves held reckoned from its wave.
	  Version 7 adds the difficulty at the end; an older save plays Easy, the game it was made in.
	  Version 8 adds the resistances at the end: the next wave's, then every book's; an older save's waves have none.
	  Version 9 adds each walking unit's file at the end; an older save's units walk the middle. */
void AodDirector::xfer( Xfer *xfer )
{
	xferAs( xfer, 9 );
}

void AodDirector::xferAs( Xfer *xfer, UnsignedByte currentVersion )
{
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	xfer->xferInt( &m_wave );
	xfer->xferUnsignedInt( &m_nextWaveFrame );
	xfer->xferUnsignedInt( &m_nextSpawnFrame );
	xfer->xferInt( &m_lives );
	xfer->xferInt( &m_over );
	xfer->xferInt( &m_spawnTurn );
	xfer->xferUnsignedInt( &m_spawned );
	xfer->xferUnsignedInt( &m_kills );
	xfer->xferUnsignedInt( &m_leaks );

	UnsignedInt count = (UnsignedInt)m_pending.size();
	xfer->xferUnsignedInt( &count );
	if( xfer->getXferMode() == XFER_LOAD )
		m_pending.resize( count );
	for( UnsignedInt i = 0; i < count; ++i )
		xfer->xferInt( &m_pending[i] );

	count = (UnsignedInt)m_units.size();
	xfer->xferUnsignedInt( &count );
	if( xfer->getXferMode() == XFER_LOAD )
		m_units.resize( count );
	for( UnsignedInt i = 0; i < count; ++i )
	{
		xfer->xferObjectID( &m_units[i].id );
		xfer->xferInt( &m_units[i].kind );
		if( version >= 2 )
		{
			xfer->xferInt( &m_units[i].lane );
			xfer->xferInt( &m_units[i].wave );
		}
		else
		{
			m_units[i].lane = 0;
			m_units[i].wave = 0;
		}
	}
	// before version 6 the books were fixed at waves 0..20 and lay in two places (version 6 keeps them at the end)
	if( version < 6 && xfer->getXferMode() == XFER_LOAD )
		book( OLD_WAVE_SLOTS - 1 );
	if( version >= 2 && version < 6 )
		for( Int w = 0; w < OLD_WAVE_SLOTS; ++w )
			xfer->xferInt( &m_books[w].leaks );

	if( version >= 3 )
	{
		xfer->xferInt( &m_refPercent );
		xfer->xferBool( &m_refStarted );
		for( Int n = 0; n < AOD_LANES_MOST; ++n )
		{
			xfer->xferInt( &m_refEarned[n] );
			xfer->xferInt( &m_refSpent[n] );
			xfer->xferInt( &m_refBought[n] );
			xfer->xferInt( &m_refNextSpot[n] );
			xfer->xferInt( &m_refPlants[n] );
		}
	}

	if( version >= 4 )
	{
		if( version < 6 )
			for( Int w = 0; w < OLD_WAVE_SLOTS; ++w )
				for( Int n = 0; n < AOD_LANES_MOST; ++n )
				{
					xfer->xferInt( &m_books[w].leaked[n] );
					xfer->xferBool( &m_books[w].settled[n] );
				}
		for( Int n = 0; n < AOD_LANES_MOST; ++n )
			xfer->xferBool( &m_catchUp[n] );
		xfer->xferBool( &m_cashSet );
		for( UnsignedInt i = 0; i < count; ++i )
		{
			xfer->xferInt( &m_units[i].best );
			xfer->xferUnsignedInt( &m_units[i].since );
		}
		for( Int n = 0; n < AOD_LANES_MOST; ++n )
		{
			UnsignedInt held = (UnsignedInt)m_refHeld[n].size();
			xfer->xferUnsignedInt( &held );
			if( xfer->getXferMode() == XFER_LOAD )
				m_refHeld[n].resize( held, INVALID_ID );
			for( UnsignedInt s = 0; s < held; ++s )
				xfer->xferObjectID( &m_refHeld[n][s] );
		}
		/* The spots themselves: found again on a load they read the ground as saved, and a dozer or a crater since
			 frame 0 moves the list m_refHeld and m_refNextSpot index into. */
		UnsignedInt lanes = (UnsignedInt)m_refSpots.size();
		xfer->xferUnsignedInt( &lanes );
		if( xfer->getXferMode() == XFER_LOAD )
			m_refSpots.assign( lanes, std::vector<Coord3D>() );
		for( UnsignedInt n = 0; n < lanes; ++n )
		{
			UnsignedInt spots = (UnsignedInt)m_refSpots[n].size();
			xfer->xferUnsignedInt( &spots );
			if( xfer->getXferMode() == XFER_LOAD )
				m_refSpots[n].resize( spots );
			for( UnsignedInt s = 0; s < spots; ++s )
				xfer->xferCoord3D( &m_refSpots[n][s] );
		}
	}
	else if( xfer->getXferMode() == XFER_LOAD )
	{
		for( UnsignedInt i = 0; i < count; ++i )
		{
			m_units[i].best = 0;
			m_units[i].since = TheGameLogic->getFrame();
		}
		m_cashSet = TRUE;
		for( Int w = 0; w < m_wave && w < OLD_WAVE_SLOTS; ++w )
			for( Int n = 0; n < AOD_LANES_MOST; ++n )
				m_books[w].settled[n] = TRUE;
	}

	if( version >= 5 )
	{
		xfer->xferInt( &m_nextWave );
		UnsignedInt next = (UnsignedInt)m_next.size();
		xfer->xferUnsignedInt( &next );
		if( xfer->getXferMode() == XFER_LOAD )
			m_next.resize( next );
		for( UnsignedInt i = 0; i < next; ++i )
			xfer->xferInt( &m_next[i] );
	}
	else if( xfer->getXferMode() == XFER_LOAD )
	{
		m_nextWave = 0;
		m_next.clear();
	}

	if( version >= 6 )
	{
		xfer->xferInt( &m_survived );
		UnsignedInt books = (UnsignedInt)m_books.size();
		xfer->xferUnsignedInt( &books );
		if( xfer->getXferMode() == XFER_LOAD )
		{
			m_books.clear();
			if( books > 0 )
				book( (Int)books - 1 );
		}
		for( UnsignedInt w = 0; w < books; ++w )
		{
			xfer->xferInt( &m_books[w].leaks );
			for( Int n = 0; n < AOD_LANES_MOST; ++n )
			{
				xfer->xferInt( &m_books[w].leaked[n] );
				xfer->xferBool( &m_books[w].settled[n] );
			}
		}
	}
	else if( xfer->getXferMode() == XFER_LOAD )
	{
		m_survived = m_over == OVER_WON ? m_wave : max( 0, m_wave - 1 );
		// the old fixed slots past the wave under way were never booked: as many books as a match that was never saved has
		m_books.resize( m_wave > 0 ? m_wave + 1 : 0 );
	}

	if( version >= 7 )
	{
		xfer->xferInt( &m_level );
		m_level = Aod_clampLevel( m_level );
	}
	else if( xfer->getXferMode() == XFER_LOAD )
		m_level = AOD_LEVEL_EASY;

	if( version >= 8 )
	{
		xfer->xferInt( &m_nextBuffs );
		xfer->xferInt( &m_nextBossBuffs );
		// as many as the books version 6 sized above (book() zeroes a new one, so an older save's read none)
		for( UnsignedInt w = 0; w < m_books.size(); ++w )
		{
			xfer->xferInt( &m_books[w].buffs );
			xfer->xferInt( &m_books[w].bossBuffs );
		}
	}
	else if( xfer->getXferMode() == XFER_LOAD )
		m_nextBuffs = m_nextBossBuffs = 0;

	if( version >= 9 )
	{
		for( UnsignedInt i = 0; i < count; ++i )
			xfer->xferInt( &m_units[i].file );
	}
	else if( xfer->getXferMode() == XFER_LOAD )
		for( UnsignedInt i = 0; i < count; ++i )
			m_units[i].file = 0;
}

//-------------------------------------------------------------------------------------------------
void AodDirector::loadPostProcess( void )
{
	// a save before version 4 kept no spots: found again from the ground as it was saved (version 4 saves them)
	if( m_active && m_refStarted && m_refSpots.empty() )
		findReferenceSpots();
}
