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

// FILE: MissionsPage.cpp /////////////////////////////////////////////////////////////////////////
//
// The missions page (MissionsPage.h).
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <cwctype>
#include <vector>

#include "Common/FileSystem.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomValue.h"
#include "Common/UserPreferences.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/Image.h"
#include "GameClient/MapPicker.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/ModMissions.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GUIUtil.h"

using namespace OnlineWords;

enum { TEXT_TAB = HOME_TAB_TEXT };

enum MissionSide { SIDE_USA, SIDE_CHINA, SIDE_GLA, MISSION_SIDES };
static const char *const SIDES[ MISSION_SIDES ] = { "USA", "China", "GLA" };
static const char *const SIDE_WORDS[ MISSION_SIDES ] = { "GUI:USA", "GUI:CHINA_Caps", "GUI:GLA" };
static const char *const SIDE_ARMIES[ MISSION_SIDES ] = { "FactionAmerica", "FactionChina", "FactionGLA" };
static const Color SIDE_TINTS[ MISSION_SIDES ] = { GameMakeColor( 10, 18, 46, 255 ), GameMakeColor( 48, 11, 9, 255 ), GameMakeColor( 10, 34, 14, 255 ) };

enum MissionGroup { GROUP_ZERO_HOUR, GROUP_GENERALS, GROUP_CHALLENGE, MISSION_GROUPS };
static const char *const GROUP_WORDS[ MISSION_GROUPS ] = { "GUI:CampaignZeroHour", "GUI:CampaignGenerals", "GUI:Generals_Challenge" };
static const char *const CAMPAIGNS[ GROUP_CHALLENGE ][ MISSION_SIDES ] = { { "usa", "china", "gla" }, { "gen_usa", "gen_china", "gen_gla" } };

enum { DIFFICULTIES = DIFFICULTY_HARD + 1 };
static const char *const DIFFICULTY_WORDS[ DIFFICULTIES ] = { "GUI:EasyCaps", "GUI:MediumDifficultyCaps", "GUI:HardCaps" };

static const MissionLabels LABELS[] =
{
	{ "MD_USA01", "MAP:MD_USA01Title", "MAP:MD_USA01Objective1" },
	{ "MD_USA02", "MAP:USAX02MissionStart", "MAP:USAX02Objectives1" },
	{ "MD_USA03", "MAP:USA03XOpen", "MAP:USA03XObjective02" },
	{ "MD_USA04", "MAP:MD-USA04_LOCALE", "MAP:MD-USA04_OBJECTIVE01" },
	{ "MD_USA05", "MAP:MD_USA06Open", "MAP:MD-USA06OBJECTIVE01" },
	{ "MD_CHI01", "MAP:CHI01XOpen", "MAP:CHI01XObjective01" },
	{ "MD_CHI02", "MAP:CHI02XOpen", "MAP:CHI02XObjective01" },
	{ "MD_CHI03", "MAP:MD_CHI03-Title-01", "MAP:MD_CHI03-Info-MissionObjective-01" },
	{ "MD_CHI04", "MAP:MD_CHI04Open", NULL },
	{ "MD_CHI05", "MAP:MD-CHI05_LOCALE", NULL },
	{ "MD_GLA01", "MAP:INTRO_TITLE", NULL },
	{ "MD_GLA02", "MDGLA02:Title", "MDGLA02:OBJ1" },
	{ "MD_GLA03", "MDGLA03:Title-01", "MDGLA03:InfoMissionObjective01" },
	{ "MD_GLA04", "MAP:MD_GLA04Title", "MAP:MD_GLA04OBJECTIVE1" },
	{ "MD_GLA05", "MD_GLA05-MILITARYBRIEFING:STRING_30", NULL },
	{ "USA01", "MAP:USA01Opening", "LOAD:USA01_3" },
	{ "USA02", "MAP:USA02Open", "LOAD:USA02_3" },
	{ "USA03", "MAP:USA03Open", "LOAD:USA03_3" },
	{ "USA04", "MAP:USA04Open", "LOAD:USA04_2" },
	{ "USA06", "OBJECT:KazakhstanDMZ", "LOAD:USA06_3" },
	{ "USA07", "MAP:USA07Open", "LOAD:USA07_3" },
	{ "USA08", "MAP:USA08OpenAlt", "LOAD:USA08_4" },
	{ "CHI01", "MAP:CHI01Open", "LOAD:China01_2" },
	{ "CHI02", "MAP:CHI02Open", "LOAD:China02_3" },
	{ "CHI03", "MAP:CHI03Open", "LOAD:China03_3" },
	{ "CHI04", "MAP:CHI04Open", "LOAD:China04_2" },
	{ "CHI05", "MAP:CHI05Open", "LOAD:China05_3" },
	{ "CHI06", "MAP:CHI06Open", "LOAD:China06_3" },
	{ "CHI07", "MAP:CHI07Open", "LOAD:China07_2" },
	{ "GLA01", "MAP:GLA01Open", "LOAD:GLA01_3" },
	{ "GLA02", "MAP:GLA02OpenAlt1", "LOAD:GLA02_3" },
	{ "GLA04", "OBJECT:Astana", "LOAD:GLA04_3" },
	{ "GLA05", "OBJECT:Incirlik", "LOAD:GLA05_3" },
	{ "GLA06", "MAP:GLA06OpenAlt1", "LOAD:GLA06_3" },
	{ "GLA07", "MAP:GLA07OpenAlt", "LOAD:GLA07_3" },
	{ "GLA08", "OBJECT:Baikonur", "LOAD:GLA08_1" },
};

static const MissionsActions *s_actions = NULL;
static MissionsFacts s_facts;
static CoopPick s_pick = { GameInfo::COOP_KIND_CAMPAIGN, "usa", 0, DIFFICULTY_NORMAL, -1 };
static Bool s_followsProgress = TRUE;		///< until he picks a mission himself, the pick is the next one to win
static std::vector<Int> s_sources;			///< whose campaigns there are to show: -1 for the game's own, then the mods
static std::vector<Campaign *> s_tiles;	///< the campaigns drawn at the left, for the press on one
static Int s_firstRow = 0;							///< of a campaign too long for the page
static Bool s_showsPick = TRUE;					///< the rows turn to the picked one
static GameWindow *s_rowsPane = NULL;		///< where they stand, for the wheel; NULL until they are drawn
static IRegion2D s_rowsAt;

//-------------------------------------------------------------------------------------------------
// The data.
//-------------------------------------------------------------------------------------------------

Mission *missionAt( Campaign *campaign, Int index )
{
	Mission *mission = campaign ? campaign->getNextMission( NULL ) : NULL;
	for (Int i = 0; mission && i < index; ++i)
		mission = campaign->getNextMission( mission );
	return mission;
}

Int missionCount( Campaign *campaign )
{
	Int count = 0;
	for (Mission *mission = missionAt( campaign, 0 ); mission; mission = campaign->getNextMission( mission ))
		++count;
	return count;
}

Bool missionsInstalled( const char *campaign )
{
	const Mission *first = missionAt( TheCampaignManager->findCampaign( campaign ), 0 );
	return first && TheFileSystem->doesFileExist( first->m_mapName.str() );
}

/// a Challenge general the data can play; one that leads to a story, as Cold War Crisis's do, is among the campaigns
static Bool isPlayable( const GeneralPersona &persona )
{
	Campaign *campaign = TheCampaignManager->findCampaign( persona.getCampaign() );
	return persona.isStartingEnabled() && missionsInstalled( persona.getCampaign().str() ) && campaign->isChallengeCampaign()
		&& ThePlayerTemplateStore->getTemplateNumByName( persona.getPlayerTemplateName() ) >= 0;
}

/// the places of the ones there are to play in a mod's own Challenge
static std::vector<Int> playableGenerals( Int mod )
{
	std::vector<Int> playable;
	for (Int general = 0; TheChallengeGenerals->findSet( mod ) >= 0 && general < NUM_GENERALS; ++general)
		if (isPlayable( TheChallengeGenerals->getGeneralsOf( mod )[ general ] ))
			playable.push_back( general );
	return playable;
}

static Bool isSide( const AsciiString &name, Int side )
{
	return name.compareNoCase( SIDES[ side ] ) == 0;
}

/// USA for a name that is no side: some campaigns and armies of the mods
static Int sideOf( const AsciiString &name )
{
	return isSide( name, SIDE_CHINA ) ? SIDE_CHINA : isSide( name, SIDE_GLA ) ? SIDE_GLA : SIDE_USA;
}

static const PlayerTemplate *armyOf( const GeneralPersona &persona )
{
	const Int army = ThePlayerTemplateStore->getTemplateNumByName( persona.getPlayerTemplateName() );
	return army >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( army ) : NULL;
}

static Int sideOf( const GeneralPersona &persona )
{
	const PlayerTemplate *army = armyOf( persona );
	return army ? sideOf( army->getBaseSide() ) : SIDE_USA;
}

/// the mod's army of the side's own name, or its first of the side where the mod gave that name to another country:
/// Continue's FactionAmerica is Russia's
static Int armyOfSide( Int mod, Int side )
{
	AsciiString name;
	name.format( "M%d~%s", mod + 1, SIDE_ARMIES[ side ] );
	const Int named = ThePlayerTemplateStore->getTemplateNumByName( name );
	if (named >= 0 && isSide( ThePlayerTemplateStore->getNthPlayerTemplate( named )->getBaseSide(), side ))
		return named;
	for (Int army = 0; army < ThePlayerTemplateStore->getPlayerTemplateCount(); ++army)
	{
		const PlayerTemplate *each = ThePlayerTemplateStore->getNthPlayerTemplate( army );
		if (each->getModIndex() == mod && isSide( each->getBaseSide(), side ))
			return army;
	}
	return named;
}

Int coopArmy( const GameInfo &game )
{
	const AsciiString name = game.getCoopCampaign();
	const Int mod = CampaignManager::modOf( name );
	const GeneralPersona *generals = TheChallengeGenerals->getGeneralsOf( mod );
	if (game.getCoopKind() == GameInfo::COOP_KIND_CHALLENGE)
		return ThePlayerTemplateStore->getTemplateNumByName( generals[ min( game.getCoopGeneral(), NUM_GENERALS - 1 ) ].getPlayerTemplateName() );
	const Int leader = TheChallengeGenerals->findGeneral( mod, name );		// Cold War Crisis's stories each have one
	if (leader >= 0)
		return ThePlayerTemplateStore->getTemplateNumByName( generals[ leader ].getPlayerTemplateName() );
	const Campaign *campaign = TheCampaignManager->findCampaign( name );
	const Int side = sideOf( campaign ? campaign->getSide() : name );
	const Int army = mod >= 0 ? armyOfSide( mod, side ) : -1;
	return army >= 0 ? army : ThePlayerTemplateStore->getTemplateNumByName( SIDE_ARMIES[ side ] );
}

static Bool isOneOf( WideChar character, const char *characters )
{
	enum { ASCII_END = 128 };
	return character < ASCII_END && strchr( characters, (char)character ) != NULL;
}

std::vector<UnicodeString> missionLines( const UnicodeString &words, const char *around )
{
	std::vector<UnicodeString> lines;
	UnicodeString left = words, line;
	while (left.nextToken( &line, UnicodeString( u"\r\n" ) ))
	{
		Int first = 0, end = line.getLength();
		while (first < end && isOneOf( line.getCharAt( first ), around ))
			++first;
		while (end > first && isOneOf( line.getCharAt( end - 1 ), around ))
			--end;
		UnicodeString bare;
		for (Int i = first; i < end; ++i)
			bare.concat( line.getCharAt( i ) );
		if (!bare.isEmpty())
			lines.push_back( bare );
	}
	return lines;
}

void missionOpening( const UnicodeString &opening, UnicodeString &place, UnicodeString &title )
{
	// a translation may run both on in one line, where the title's quote alone parts them
	UnicodeString parted;
	for (Int i = 0; i < opening.getLength(); ++i)
	{
		const Bool isQuote = i > 0 && opening.getCharAt( i ) == '\'' && opening.getCharAt( i - 1 ) == ' ';
		parted.concat( isQuote ? (WideChar)'\n' : opening.getCharAt( i ) );
	}
	const std::vector<UnicodeString> lines = missionLines( parted, " '." );
	place = lines.size() > 1 ? lines.front() : UnicodeString::TheEmptyString;
	title = lines.empty() ? UnicodeString::TheEmptyString : lines.back();
}

/// MISSION OBJECTIVE, with a colon or none
static Bool isHeading( const UnicodeString &line )
{
	return line.getCharAt( line.getLength() - 1 ) == ':' || line.compare( UIStyle::nameCapitals( line ) ) == 0;
}

UnicodeString missionGoal( const UnicodeString &objective )
{
	const std::vector<UnicodeString> lines = missionLines( objective, " -." );
	UnicodeString goal;
	for (size_t i = lines.size() > 1 && isHeading( lines[ 0 ] ) ? 1 : 0; i < lines.size(); ++i)
	{
		// some mods break a sentence over two lines
		const Bool goesOn = !goal.isEmpty() && ( goal.getCharAt( goal.getLength() - 1 ) == ',' || WideCharIsLower( lines[ i ].getCharAt( 0 ) ) );
		if (!goal.isEmpty())
			goal.concat( goesOn ? u" " : u". " );
		goal.concat( lines[ i ] );
	}
	return goal;
}

/// what the page says and shows of a mission
struct MissionCard
{
	UnicodeString title, line, goal;
	const Image *art;
	const Image *map;					///< the map from above, small and sharp, for a mission nobody drew a picture for
	const Image *portrait;		///< the opponent, unbeaten; NULL for a campaign's mission, whose art is its ground
	Int side;
	Bool isNamed;							///< the title is the mission's own, not the name of its map's file
	Bool isNumbered;					///< the title is only its place in the campaign: a mod's map that says none

	MissionCard() : art( NULL ), map( NULL ), portrait( NULL ), side( SIDE_USA ), isNamed( FALSE ), isNumbered( FALSE ) {}
};

static MissionCard duelCard( const Mission &mission, Bool isWon )
{
	MissionCard card;
	const GeneralPersona *opponent = TheChallengeGenerals->getGeneralByGeneralName( mission.m_generalName );
	if (opponent == NULL)
		return card;
	card.isNamed = TRUE;
	card.title = TheGameText->fetch( opponent->getBioName() );
	card.goal = TheGameText->fetch( opponent->getBioStrategy() );
	card.portrait = opponent->getBioPortraitLarge();
	card.art = isWon ? opponent->getImageDefeated() : card.portrait;
	card.side = sideOf( *opponent );
	// nobody plays the last one's army, and it has no name on any card: she goes by her country
	AsciiString country;
	country.format( "SIDE:%s", SIDES[ card.side ] );
	card.line = opponent->isStartingEnabled() ? homeArmyName( opponent->getPlayerTemplateName() ) : TheGameText->fetch( country );
	return card;
}

static AsciiString mapStem( const AsciiString &path )
{
	const char *slash = strrchr( path.str(), '\\' );
	AsciiString stem = slash ? slash + 1 : path.str();
	const char *dot = strrchr( stem.str(), '.' );
	while (dot && stem.str() + stem.getLength() > dot)
	{
		stem.removeLastChar();
		dot = strrchr( stem.str(), '.' );
	}
	return stem;
}

/// NULL for a map with no line in the table
static const MissionLabels *labelsOf( const AsciiString &stem )
{
	for (size_t i = 0; i < ARRAY_SIZE( LABELS ); ++i)
		if (stem.compareNoCase( LABELS[ i ].map ) == 0)
			return &LABELS[ i ];
	return NULL;
}

const MissionLabels *missionOpenedBy( const AsciiString &caption )
{
	for (size_t i = 0; i < ARRAY_SIZE( LABELS ); ++i)
	{
		AsciiString open;
		open.format( "MAP:%sOpen", LABELS[ i ].map );
		if (caption.startsWithNoCase( LABELS[ i ].opening ) || caption.startsWithNoCase( open ))
			return &LABELS[ i ];
	}
	return NULL;
}

UnicodeString missionTitleOfMap( const AsciiString &path )
{
	if (const MissionWords *words = modMissionWords( path ))
		return words->title;
	UnicodeString place, title;
	if (const MissionLabels *labels = labelsOf( mapStem( path ) ))
		missionOpening( TheGameText->fetch( labels->opening ), place, title );
	return title;
}

const Image *missionPictureOfMap( const AsciiString &path )
{
	const MissionWords *words = modMissionWords( path );
	AsciiString picture;
	picture.format( "ReforgedMission%s", words && words->retail ? words->retail->map : mapStem( path ).str() );
	return TheMappedImageCollection->findImageByName( picture );
}

/// the picture drawn for the mission, else its side's with the map set into it, else the map's alone
static void findPictures( const Campaign &campaign, const AsciiString &path, const Image *&art, const Image *&map )
{
	art = missionPictureOfMap( path );
	map = art ? NULL : homeMapPicture( path );
	if (art == NULL)
		art = missionLoadPicture( campaign );
	if (art == NULL)
		art = map;
}

static MissionCard missionCard( Campaign *campaign, Int index, Bool isWon )
{
	const Mission *mission = missionAt( campaign, index );
	if (campaign->isChallengeCampaign())
		return duelCard( *mission, isWon );
	const AsciiString &map = mission->m_mapName;
	const MissionLabels *labels = labelsOf( mapStem( map ) );
	MissionCard card;
	card.side = sideOf( campaign->getSide() );
	findPictures( *campaign, map, card.art, card.map );
	card.isNamed = labels || campaign->getMod() >= 0;
	if (labels)
	{
		missionOpening( TheGameText->fetch( labels->opening ), card.line, card.title );
		if (labels->objective)
			card.goal = missionGoal( TheGameText->fetch( labels->objective ) );
	}
	else if (const MissionWords *words = modMissionWords( map ))
	{
		card.title = words->title;
		card.line = words->place;
		card.goal = words->goal;
		card.isNumbered = words->isNumbered;
	}
	else
	{
		card.isNumbered = card.isNamed;
		card.title = card.isNumbered ? sayNumber( "GUI:LoadMission", index + 1 ) : homeMapName( map );
	}
	return card;
}

Bool missionFace( Campaign *campaign, Int index, UnicodeString &title, const Image *&art )
{
	const MissionCard card = missionAt( campaign, index ) ? missionCard( campaign, index, FALSE ) : MissionCard();
	if (!card.isNamed)
		return FALSE;
	title = card.title;
	art = card.art;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// The pick.
//-------------------------------------------------------------------------------------------------

static Bool isChallenge( const CoopPick &pick )
{
	return pick.kind == GameInfo::COOP_KIND_CHALLENGE;
}

static Int groupOf( const CoopPick &pick )
{
	return isChallenge( pick ) ? GROUP_CHALLENGE : pick.campaign.startsWithNoCase( "gen_" ) ? GROUP_GENERALS : GROUP_ZERO_HOUR;
}

/// how far a campaign is won.  The server counts from the first mission on, this computer's record knows them one by one
class CampaignProgress
{
public:
	Int count;

	explicit CampaignProgress( const AsciiString &campaign )
		: count( missionCount( TheCampaignManager->findCampaign( campaign ) ) ), m_wonInOrder( s_actions->won( campaign, m_best ) ) {}

	/// a mission's hardest win, -1 for one nobody wrote down
	Int winOf( Int mission ) const
	{
		const Int won = mission < m_best.getLength() ? m_best.getCharAt( mission ) - '0' : -1;
		return won >= 0 && won < DIFFICULTIES ? won : -1;
	}

	Bool isWon( Int mission ) const { return mission < m_wonInOrder || winOf( mission ) >= 0; }

	Int countWon( void ) const
	{
		Int won = 0;
		for (Int mission = 0; mission < count; ++mission)
			won += isWon( mission );
		return won;
	}

	Int firstToWin( void ) const
	{
		Int mission = 0;
		while (mission < count && isWon( mission ))
			++mission;
		return mission;
	}

	/// the easiest win of a campaign won to its end, -1 for one that is not, or with a win nobody wrote down
	Int campaignWin( void ) const
	{
		Int easiest = DIFFICULTY_HARD;
		for (Int mission = 0; mission < count; ++mission)
			easiest = min( easiest, winOf( mission ) );
		return easiest;
	}

private:
	AsciiString m_best;
	Int m_wonInOrder;
};

static Int nextMission( const AsciiString &campaign )
{
	const CampaignProgress progress( campaign );
	return max( 0, min( progress.firstToWin(), s_actions->open( campaign, progress.count ) - 1 ) );
}

static void setPick( const CoopPick &pick )
{
	const CoopPick before = s_pick;
	s_pick = pick;
	s_pick.campaign.toLower();
	s_showsPick = s_showsPick || s_pick.mission != before.mission || s_pick.campaign != before.campaign;
	TheChallengeGenerals->selectSetOf( CampaignManager::modOf( s_pick.campaign ) );
}

static void pickOther( const CoopPick &pick )
{
	setPick( pick );
	s_actions->picked( s_pick );
}

static void pickCampaign( Int kind, const AsciiString &campaign, Int general )
{
	CoopPick pick = { kind, campaign, nextMission( campaign ), s_pick.difficulty, general };
	s_followsProgress = TRUE;
	pickOther( pick );
}

static void pressCampaign( Int tile )
{
	pickCampaign( GameInfo::COOP_KIND_CAMPAIGN, s_tiles[ tile ]->m_name, -1 );
}

static void pickGeneral( Int mod, Int general )
{
	pickCampaign( GameInfo::COOP_KIND_CHALLENGE, TheChallengeGenerals->getGeneralsOf( mod )[ general ].getCampaign(), general );
}

static Int shownSource( void )
{
	return CampaignManager::modOf( s_pick.campaign );
}

static void pressGeneral( Int general )
{
	pickGeneral( shownSource(), general );
}

/// campaigns under one head
struct CampaignGroup
{
	UnicodeString head;
	std::vector<Campaign *> campaigns;
};

static std::vector<CampaignGroup> groupsOf( Int source )
{
	std::vector<CampaignGroup> groups;
	if (source >= 0)
	{
		const CampaignGroup own = { TheGameText->fetch( "GUI:SPCampaign" ), modCampaigns( source ) };
		groups.push_back( own );
	}
	for (Int group = 0; source < 0 && group < GROUP_CHALLENGE; ++group)
	{
		CampaignGroup installed = { TheGameText->fetch( GROUP_WORDS[ group ] ) };
		for (Int side = 0; side < MISSION_SIDES; ++side)
			if (missionsInstalled( CAMPAIGNS[ group ][ side ] ))
				installed.campaigns.push_back( TheCampaignManager->findCampaign( CAMPAIGNS[ group ][ side ] ) );
		groups.push_back( installed );
	}
	groups.erase( std::remove_if( groups.begin(), groups.end(), []( const CampaignGroup &group ) { return group.campaigns.empty(); } ), groups.end() );
	return groups;
}

/// on its first campaign, or on its first general when it has a Challenge alone
static void pressSource( Int source )
{
	const std::vector<CampaignGroup> groups = groupsOf( source );
	if (groups.empty())
		pickGeneral( source, playableGenerals( source ).front() );
	else
		pickCampaign( GameInfo::COOP_KIND_CAMPAIGN, groups.front().campaigns.front()->m_name, -1 );
}

static void pressMission( Int mission )
{
	CoopPick pick = s_pick;
	pick.mission = mission;
	s_followsProgress = FALSE;
	pickOther( pick );
}

static void pressDifficulty( Int difficulty )
{
	CoopPick pick = s_pick;
	pick.difficulty = difficulty;
	OptionPreferences pref;
	pref.setCampaignDifficulty( difficulty );
	pref.write();
	pickOther( pick );
}

static void pressSeat( Int seat )
{
	s_actions->lookAt( seat );
}

void missionsPageOpen( const MissionsActions &actions )
{
	s_actions = &actions;
	s_rowsPane = NULL;		// the last visit's
	s_sources.assign( 1, -1 );
	for (Int mod = 0; mod < (Int)TheGlobalData->m_modNames.size(); ++mod)
		if (!modCampaigns( mod ).empty() || !playableGenerals( mod ).empty())
			s_sources.push_back( mod );
	CoopPick pick = s_pick;
	if (isChallenge( pick ) ? !isPlayable( TheChallengeGenerals->getGeneralsOf( shownSource() )[ pick.general ] ) : !missionsInstalled( pick.campaign.str() ))
	{
		pick.kind = GameInfo::COOP_KIND_CAMPAIGN;
		pick.campaign = CAMPAIGNS[ GROUP_ZERO_HOUR ][ SIDE_USA ];
		pick.general = -1;
	}
	pick.mission = nextMission( pick.campaign );
	pick.difficulty = max( (Int)DIFFICULTY_EASY, min( (Int)DIFFICULTY_HARD, OptionPreferences().getCampaignDifficulty() ) );
	setPick( pick );
	s_followsProgress = s_showsPick = TRUE;
}

const CoopPick &missionsPagePick( void )
{
	return s_pick;
}

void missionsPageFollow( const CoopPick &pick )
{
	setPick( pick );
	s_followsProgress = FALSE;
}

//-------------------------------------------------------------------------------------------------
// The pieces.
//-------------------------------------------------------------------------------------------------

/// the picture over the box, cropped to its shape round the line that far down it
static void coverRound( const Image *image, const IRegion2D &box, Real line )
{
	const Int wide = box.hi.x - box.lo.x, tall = box.hi.y - box.lo.y;
	if (image == NULL || image->getImageWidth() <= 0 || image->getImageHeight() <= 0)
		return;
	const Real scale = max( (Real)wide / image->getImageWidth(), (Real)tall / image->getImageHeight() );
	const Int drawnWide = max( wide, REAL_TO_INT( image->getImageWidth() * scale + 0.5f ) );
	const Int drawnTall = max( tall, REAL_TO_INT( image->getImageHeight() * scale + 0.5f ) );
	const Int left = box.lo.x - ( drawnWide - wide ) / 2;
	const Int top = max( box.hi.y - drawnTall, min( box.lo.y, ( box.lo.y + box.hi.y ) / 2 - REAL_TO_INT( drawnTall * line ) ) );
	TheDisplay->setClipRegion( const_cast<IRegion2D *>( &box ) );
	TheDisplay->drawImage( image, left, top, left + drawnWide, top + drawnTall );
	TheDisplay->enableClipping( FALSE );
}

static void drawEdge( const IRegion2D &at, Color color, Bool isThick )
{
	homeEdge( at, color );
	if (!isThick)
		return;
	const Int thin = homePx( 1.0f );
	const IRegion2D inner = { { at.lo.x + thin, at.lo.y + thin }, { at.hi.x - thin, at.hi.y - thin } };
	homeEdge( inner, color );
}

static void drawPips( const OnlineBoard &board, Real left, Real right, Real top, Real tall, const CampaignProgress &progress )
{
	static const Real GAP = 3.0f, MOST_OF_A_PITCH = 0.25f;		// a mod's campaign of 78 missions keeps its pips apart in less
	const Real gap = min( GAP, ( right - left ) / progress.count * MOST_OF_A_PITCH ), pitch = ( right - left + gap ) / progress.count;
	for (Int i = 0; i < progress.count; ++i)
		homeFill( board.at( left + i * pitch, top, left + ( i + 1 ) * pitch - gap, top + tall ), progress.isWon( i ) ? UIStyle::ACTIVE : UIStyle::FRAME );
}

/// a translation may leave the label in small letters
static UnicodeString difficultyWord( Int difficulty )
{
	return UIStyle::capitals( TheGameText->fetch( DIFFICULTY_WORDS[ difficulty ] ) );
}

/// EA's medal for a win at the difficulty.  It lies on a black square, which adding it to a black disc leaves out
static void drawMedal( const OnlineBoard &board, Bool isDuel, Int side, Int difficulty, Real right, Real middle, Real size )
{
	static const char *const METALS[ DIFFICULTIES ] = { "b", "s", "g" };
	static const char *const DUEL_METALS[ DIFFICULTIES ] = { "Bronz", "Silver", "Gold" };
	AsciiString name;
	if (isDuel)
		name.format( "Challenge_%s", DUEL_METALS[ difficulty ] );
	else
		name.format( "%sCampaign_%s", SIDES[ side ], METALS[ difficulty ] );
	const Image *medal = TheMappedImageCollection->findImageByName( name );
	if (medal == NULL)
		return;
	const IRegion2D at = board.at( right - size, middle - size / 2, right, middle + size / 2 );
	homeDisc( ( at.lo.x + at.hi.x ) / 2, ( at.lo.y + at.hi.y ) / 2, homePx( size / 2 - 1 ), BLACK );
	TheDisplay->drawImage( medal, at.lo.x, at.lo.y, at.hi.x, at.hi.y, 0xFFFFFFFF, Display::DRAW_IMAGE_ADDITIVE );
}

//-------------------------------------------------------------------------------------------------
// The campaigns and the generals at the left.
//-------------------------------------------------------------------------------------------------

static UnicodeString campaignName( Campaign *campaign )
{
	return campaign->getMod() >= 0 ? modCampaignName( campaign ) : TheGameText->fetch( SIDE_WORDS[ sideOf( campaign->getSide() ) ] );
}

static void drawCampaign( const OnlineBoard &board, Int tile, Real top, Real right, Real tall )
{
	enum { ART_WIDE = 170, ART_FADE = 110, INDENT = 18, NAME_UP = 8, PIPS_DOWN = 10, PIP_PITCH = 20, PIP_TALL = 5, MEDAL = 40,
		MEDAL_IN = 12, PICKED_LIGHT = 70, ART_DARK = 51 };
	static const Real EMBLEM_LINE = 0.42f;
	Campaign *campaign = s_tiles[ tile ];
	const Int side = sideOf( campaign->getSide() );
	const IRegion2D at = board.at( 0, top, right, top + tall ), art = board.at( right - ART_WIDE, top, right, top + tall );
	const Bool isPicked = campaign->m_name == s_pick.campaign, answers = s_facts.mayPick && !isPicked;
	const Real middle = top + tall / 2, room = right - INDENT - 2 * MEDAL_IN - MEDAL;
	const Image *emblem = missionLoadPicture( *campaign );
	homeFill( at, SIDE_TINTS[ side ] );
	coverRound( emblem ? emblem : homeMapPicture( missionAt( campaign, 0 )->m_mapName ), art, EMBLEM_LINE );
	homeFill( art, UIStyle::withAlpha( BLACK, ART_DARK ) );
	homeFade( board.at( right - ART_WIDE, top, right - ART_WIDE + ART_FADE, top + tall ), 255, 0, TRUE, SIDE_TINTS[ side ] );
	if (isPicked)
		homeFill( at, UIStyle::withAlpha( UIStyle::EDGE, PICKED_LIGHT ) );
	drawEdge( at, isPicked ? UIStyle::ACTIVE : answers && homeHovered( board.pane, at ) ? UIStyle::EDGE_LIT : UIStyle::FRAME, isPicked );

	const CampaignProgress progress( campaign->m_name );
	board.words( INDENT, middle - NAME_UP, campaignName( campaign ), TEXT_KEY, UIStyle::INK, TRUE, HOME_LEFT, room );
	drawPips( board, INDENT, INDENT + min( room, (Real)( progress.count * PIP_PITCH ) ), middle + PIPS_DOWN, PIP_TALL, progress );
	const Int win = progress.campaignWin();
	if (win >= 0)
		drawMedal( board, FALSE, side, win, right - MEDAL_IN, middle, MEDAL );
	if (answers)
		homeCell( board.pane, at, pressCampaign, tile );
}

static UnicodeString surnameOf( const GeneralPersona &persona )
{
	UnicodeString left = TheGameText->fetch( persona.getBioName() ), word, surname;
	while (left.nextToken( &word, UnicodeString( u" " ) ))
		surname = word;
	return surname;
}

static void drawGeneral( const OnlineBoard &board, Int general, Real left, Real top, Real wide, Real tall )
{
	enum { FOOT_DARK = 60, NAME_IN = 24, NAME_SIDE = 4, PIPS_IN = 11, PIPS_SIDE = 10, PIP_TALL = 4, DARKEST = 235 };
	static const Real NOT_PICKED = 0.75f;
	const GeneralPersona &persona = TheChallengeGenerals->getGeneralsOf( shownSource() )[ general ];
	const IRegion2D at = board.at( left, top, left + wide, top + tall );
	const Bool isPicked = isChallenge( s_pick ) && s_pick.general == general, answers = s_facts.mayPick && !isPicked;
	board.picture( persona.getBioPortraitLarge(), left, top, left + wide, top + tall, isPicked ? 1.0f : NOT_PICKED );
	homeFade( board.at( left, top + tall - FOOT_DARK, left + wide, top + tall ), 0, DARKEST, FALSE );
	board.words( left + wide / 2, top + tall - NAME_IN, surnameOf( persona ), TEXT_HINT, isPicked ? UIStyle::ACTIVE : UIStyle::INK, TRUE, HOME_CENTRE,
		wide - 2 * NAME_SIDE );
	drawPips( board, left + PIPS_SIDE, left + wide - PIPS_SIDE, top + tall - PIPS_IN, PIP_TALL, CampaignProgress( persona.getCampaign() ) );
	drawEdge( at, isPicked ? UIStyle::ACTIVE : answers && homeHovered( board.pane, at ) ? UIStyle::EDGE_LIT : UIStyle::FRAME, isPicked );
	if (answers)
		homeCell( board.pane, at, pressGeneral, general );
}

/// a column a side, as many down as the fullest has
static void drawGenerals( const OnlineBoard &board, const std::vector<Int> &generals, Real right, Real top, Real foot, Real tallest )
{
	enum { GAP = 9 };
	std::vector<Int> columns[ MISSION_SIDES ];
	size_t down = 0;
	for (const Int general : generals)
	{
		std::vector<Int> &column = columns[ sideOf( TheChallengeGenerals->getGeneralsOf( shownSource() )[ general ] ) ];
		column.push_back( general );
		down = max( down, column.size() );
	}
	const Real wide = ( right - ( MISSION_SIDES - 1 ) * GAP ) / MISSION_SIDES, tall = min( tallest, ( foot - top + GAP ) / down - GAP );
	for (Int side = 0; side < MISSION_SIDES; ++side)
		for (size_t i = 0; i < columns[ side ].size(); ++i)
			drawGeneral( board, columns[ side ][ i ], side * ( wide + GAP ), top + i * ( tall + GAP ), wide, tall );
}

static OnlineBoard boardOn( GameWindow *pane, const IRegion2D &area )
{
	OnlineBoard board;
	board.pane = pane;
	board.zero = board.sight = area;
	return board;
}

/// whose campaigns are shown, two abreast; how tall they stand, 0 with no mod on that brings any
static Real drawSources( const OnlineBoard &board, Real right )
{
	enum { ACROSS = 2, GAP = 4, PITCH = 36, TALLEST = 180, UNDER = 14 };
	const Int count = (Int)s_sources.size();
	if (count < ACROSS)
		return 0;
	const Int down = ( count + ACROSS - 1 ) / ACROSS;
	const Real pitch = min( (Real)PITCH, (Real)TALLEST / down ), wide = ( right + GAP ) / ACROSS;
	for (Int i = 0; i < count; ++i)
	{
		const Real left = i % ACROSS * wide, top = i / ACROSS * pitch;
		const Bool isShown = s_sources[ i ] == shownSource();
		homeTab( board.pane, board.at( left, top, left + wide - GAP, top + pitch - GAP ), RoomModName( s_sources[ i ] ), isShown,
			isShown || !s_facts.mayPick ? NULL : pressSource, s_sources[ i ], TEXT_LABEL );
	}
	return down * pitch + UNDER;
}

static void drawTracks( GameWindow *pane )
{
	enum { LEFT = 60, TOP = 132, RIGHT = 420, FOOT = 1028, HEAD_AT = 16, UNDER_HEAD = 16, TILE = 56, PITCH = 62, GROUP_GAP = 18, FACES_UNDER = 20, FACE = 134 };
	const IRegion2D area = homeRect( LEFT, TOP, RIGHT, FOOT );
	const OnlineBoard board = boardOn( pane, area );
	const Real right = homeUnits( area.hi.x - area.lo.x );
	Real y = drawSources( board, right ) + HEAD_AT;
	s_tiles.clear();
	for (const CampaignGroup &group : groupsOf( shownSource() ))
	{
		board.capitals( 0, y, group.head, UIStyle::ACTIVE );
		y += UNDER_HEAD;
		for (Campaign *campaign : group.campaigns)
		{
			s_tiles.push_back( campaign );
			drawCampaign( board, (Int)s_tiles.size() - 1, y, right, TILE );
			y += PITCH;
		}
		y += GROUP_GAP;
	}
	const std::vector<Int> generals = playableGenerals( shownSource() );
	if (generals.empty())
		return;
	board.head( 0, y, GROUP_WORDS[ GROUP_CHALLENGE ] );
	drawGenerals( board, generals, right, y + FACES_UNDER, homeUnits( area.hi.y - area.lo.y ), FACE );
}

//-------------------------------------------------------------------------------------------------
// The missions in the middle.
//-------------------------------------------------------------------------------------------------

/// where a row has its words
struct RowPlaces
{
	Int number, words, clear;		///< clear: the room the words leave at the right
	Int medal;									///< the room at the right that a face and a map leave to the medal and its word
};
static const RowPlaces ROW_PLACES = { 44, 92, 200, 150 };

static void drawArt( const OnlineBoard &board, const MissionCard &card, Real top, Real right, Real foot, Color tint, Bool isLocked )
{
	enum { LEFTMOST = 115, GROUND_WIDE = 740, GROUND_FADE = 260, RIGHT_DARK = 220, RIGHT_DARKEST = 190, FACE_WIDE = 330, FACE_FADE = 90, LOCKED_DARK = 163, EMBLEM_DARK = 51 };
	static const Real FACE_LINE = 0.37f, EMBLEM_LINE = 0.42f, LOCKED_LIGHT = 0.36f;
	static const Real EMBLEM_WIDE = 3.0f, EMBLEM_FADE = 2.0f;		// of the row's height, as on a campaign's tile
	const Bool isFace = card.portrait != NULL, isEmblem = card.map != NULL;
	const Real clear = right - ROW_PLACES.medal, tall = foot - top;
	const Real artRight = isFace ? clear : isEmblem ? clear - tall : right;
	const Real artLeft = max( (Real)LEFTMOST, artRight - ( isFace ? FACE_WIDE : isEmblem ? EMBLEM_WIDE * tall : GROUND_WIDE ) );
	const IRegion2D at = board.at( artLeft, top, artRight, foot );
	if (isFace || isEmblem)
		coverRound( card.art, at, isFace ? FACE_LINE : EMBLEM_LINE );
	else
		UIStyle::coverImage( card.art, at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y );
	if (isLocked || isEmblem)
		homeFill( at, UIStyle::withAlpha( BLACK, isLocked ? LOCKED_DARK : EMBLEM_DARK ) );
	homeFade( board.at( artLeft, top, artLeft + ( isFace ? FACE_FADE : isEmblem ? EMBLEM_FADE * tall : GROUND_FADE ), foot ), 255, 0, TRUE, tint );
	if (isFace)
		homeFade( board.at( artRight - FACE_FADE, top, artRight, foot ), 0, 255, TRUE, tint );
	else if (!isEmblem)
		homeFade( board.at( right - RIGHT_DARK, top, right, foot ), 0, RIGHT_DARKEST, TRUE );
	if (isEmblem)
		board.picture( card.map, artRight, top, clear, foot, isLocked ? LOCKED_LIGHT : 1.0f );
}

struct MissionRow
{
	Int index;
	Bool isWon, isLocked;
	Int win;					///< the hardest, -1 for none that is known
};

/// grey as the locked row's words; homeLock's is the gold one of a room with a password
static void drawLock( const OnlineBoard &board, Real centre, Real middle )
{
	enum { BODY = 7, BODY_TOP = 1, BODY_FOOT = 8, SHACKLE_UP = 2, SHACKLE = 5 };
	const ICoord2D shackle = board.at( centre, middle - SHACKLE_UP, 0, 0 ).lo;
	homeRing( shackle.x, shackle.y, homePx( (Real)SHACKLE ), UIStyle::MUTED );
	homeFill( board.at( centre - BODY, middle - BODY_TOP, centre + BODY, middle + BODY_FOOT ), UIStyle::MUTED );
}

static void drawRow( const OnlineBoard &board, const MissionCard &card, const MissionRow &row, Real top, Real right, Real foot )
{
	enum { TALL = 130, NUMBER = 32, NUMBER_TALL = 40, THIN = 70, TITLE_UP = 14, TITLE_UP_THIN = 10, LINE_DOWN = 16, LINE_DOWN_THIN = 14, MAP_GAP = 14, LOCK_IN = 36, MEDAL_IN = 12, MEDAL = 48, WORD_IN = 72,
		WORD_ROOM = 110, GLOW = 4, TICK_IN = 36 };
	const RowPlaces &places = ROW_PLACES;
	const IRegion2D at = board.at( 0, top, right, foot );
	const Bool isPicked = row.index == s_pick.mission, answers = s_facts.mayPick && !row.isLocked && !isPicked;
	const Bool isThin = foot - top < THIN;
	const Real middle = ( top + foot ) / 2, clear = card.map ? places.medal + foot - top + MAP_GAP : (Real)places.clear, room = right - places.words - clear;
	UnsignedByte red, green, blue, alpha;
	GameGetColorComponents( SIDE_TINTS[ card.side ], &red, &green, &blue, &alpha );
	const Color tint = row.isLocked ? GameMakeColor( red / 3, green / 3, blue / 3, 255 ) : SIDE_TINTS[ card.side ];
	homeFill( at, tint );
	drawArt( board, card, top, right, foot, tint, row.isLocked );
	drawEdge( at, isPicked ? UIStyle::ACTIVE : answers && homeHovered( board.pane, at ) ? UIStyle::EDGE_LIT : UIStyle::FRAME, isPicked );
	if (isPicked)
		UIStyle::litLine( at.lo.x, at.lo.y, homePx( (Real)GLOW ), at.hi.y - at.lo.y, UIStyle::ACTIVE );

	const Color ink = row.isLocked ? UIStyle::MUTED : UIStyle::INK;
	board.words( (Real)places.number, middle, number( row.index + 1 ), foot - top > TALL ? NUMBER_TALL : NUMBER, isPicked ? UIStyle::ACTIVE : ink, TRUE, HOME_CENTRE );
	const UnicodeString &line = card.isNumbered ? card.goal : card.line;		// its goal tells it from the others
	board.title( (Real)places.words, line.isEmpty() ? middle : middle - ( isThin ? TITLE_UP_THIN : TITLE_UP ), card.title, room, isThin ? TEXT_FIGURE : TEXT_NAME, ink );
	const ICoord2D from = board.at( (Real)places.words, middle + ( isThin ? LINE_DOWN_THIN : LINE_DOWN ), right, foot ).lo;
	homeWords( line, homeFont( TEXT_TAB ), from.x, from.y, ink, HOME_LEFT, homePx( room ), TRUE );		// a sentence ends in dots, abbreviated it reads as noise
	if (row.isLocked)
		drawLock( board, right - LOCK_IN, middle );
	else if (row.win >= 0)
	{
		drawMedal( board, card.portrait != NULL, sideOf( TheCampaignManager->findCampaign( s_pick.campaign )->getSide() ), row.win, right - MEDAL_IN, middle, MEDAL );
		board.words( right - WORD_IN, middle, difficultyWord( row.win ), TEXT_HINT, UIStyle::INK, TRUE, HOME_RIGHT, WORD_ROOM );
	}
	else if (row.isWon)
		homeMark( board.at( right - 2 * TICK_IN, middle - TICK_IN, right, middle + TICK_IN ), HOME_MARK_YES, UIStyle::ACTIVE, 1.4f );
	if (answers)
		homeCell( board.pane, at, pressMission, row.index );
}

static UnicodeString whoseMissions( void )
{
	if (isChallenge( s_pick ))
		return TheGameText->fetch( TheChallengeGenerals->getGeneralsOf( shownSource() )[ s_pick.general ].getBioName() );
	return campaignName( TheCampaignManager->findCampaign( s_pick.campaign ) );
}

static void turnRowsTo( Int first )
{
	s_firstRow = first;
}

Bool missionsPageTurn( Int lines )
{
	if (s_rowsPane == NULL || !homeHovered( s_rowsPane, s_rowsAt ))
		return FALSE;
	turnRowsTo( s_firstRow + lines );
	return TRUE;
}

static void drawRows( GameWindow *pane )
{
	enum { LEFT = 440, TOP = 164, RIGHT = 1410, HEAD_UP = 16, HEAD_GAP = 14, COUNT_ROOM = 80, GAP = 8, LEAST_PITCH = 62, MOST_PITCH = 175, TRACK_AFTER = 5, TRACK_WIDE = 4 };
	const IRegion2D area = homeRect( LEFT, TOP, RIGHT, s_facts.rowsFoot );
	s_rowsPane = pane;
	s_rowsAt = area;
	const OnlineBoard board = boardOn( pane, area );
	const Real right = homeUnits( area.hi.x - area.lo.x ), foot = homeUnits( area.hi.y - area.lo.y );
	Campaign *campaign = TheCampaignManager->findCampaign( s_pick.campaign );
	const CampaignProgress progress( s_pick.campaign );
	const Int open = s_actions->open( s_pick.campaign, progress.count );

	const Bool isModStory = shownSource() >= 0 && !isChallenge( s_pick );
	const Real whose = board.capitals( 0, -HEAD_UP, isModStory ? RoomModName( shownSource() ) : TheGameText->fetch( GROUP_WORDS[ groupOf( s_pick ) ] ), UIStyle::ACTIVE )
		+ HEAD_GAP;
	board.words( whose, -HEAD_UP, whoseMissions(), TEXT_HINT, UIStyle::INK, TRUE, HOME_LEFT, right - whose - COUNT_ROOM );
	UnicodeString howFar;
	howFar.format( u"%d / %d", progress.countWon(), progress.count );
	board.words( right, -HEAD_UP, howFar, TEXT_HINT, UIStyle::INK, TRUE, HOME_RIGHT );

	const Int shown = min( progress.count, REAL_TO_INT( ( foot + GAP ) / LEAST_PITCH ) );
	if (s_showsPick)
		s_firstRow = max( s_pick.mission - shown + 1, min( s_firstRow, s_pick.mission ) );
	s_showsPick = FALSE;
	s_firstRow = max( 0, min( s_firstRow, progress.count - shown ) );
	const Int end = s_firstRow + shown;
	if (shown < progress.count)
		homeScrollBar( board.at( right + TRACK_AFTER, 0, right + TRACK_AFTER + TRACK_WIDE, foot ), s_firstRow, end, progress.count, pane, turnRowsTo );
	const Real pitch = min( (Real)MOST_PITCH, ( foot + GAP ) / shown );
	for (Int i = s_firstRow; i < end; ++i)
	{
		const Real top = ( i - s_firstRow ) * pitch;
		MissionRow row;
		row.index = i;
		row.isWon = progress.isWon( i );
		row.isLocked = i >= open;
		row.win = progress.winOf( i );
		drawRow( board, missionCard( campaign, i, row.isWon ), row, top, right, top + pitch - GAP );
	}
}

//-------------------------------------------------------------------------------------------------
// The picked mission at the right.
//-------------------------------------------------------------------------------------------------

/// from the bar's own top left
struct BarPlaces
{
	Int picture, pictureFoot, fade, fadeFoot, head, title, line, goal, difficulty, tabs, tabsFoot, players, seats, seatPitch, seatTall, under, foot;
};
static const BarPlaces BAR_PLACES = { 112, 402, 172, 312, 132, 270, 300, 337, 424, 440, 482, 510, 526, 54, 50, 634, 932 };

static void drawGround( const OnlineBoard &board, const BarPlaces &places, const MissionCard &card, Real right )
{
	enum { SIDE = 30, MAP = 106, MAP_TOP = 148 };
	IRegion2D head = board.at( -SIDE, places.picture, 0, places.pictureFoot );
	head.hi.x = TheDisplay->getWidth();
	homeStandingBar( board.pane, head, board.at( 0, places.fade, 0, 0 ).lo.y, board.at( 0, places.fadeFoot, 0, 0 ).lo.y,
		card.portrait ? card.portrait : card.art, HOST_MODE_COOP );
	if (card.map)
		board.picture( card.map, right - MAP, MAP_TOP, right, MAP_TOP + MAP );
}

static void drawServer( const OnlineBoard &board, Real right, Real middle )
{
	enum { BARS = 32, CITY_GAP = 10 };
	if (s_facts.serverPing >= 0)
	{
		UnicodeString ping;
		ping.format( u"%d ms", s_facts.serverPing );
		right -= board.words( right, middle, ping, TEXT_HINT, UIStyle::INK, FALSE, HOME_RIGHT ) + BARS;
		const ICoord2D bars = board.at( right, middle - 1, right, middle ).lo;
		homePingBars( bars.x, bars.y, s_facts.serverPing );
		right -= CITY_GAP;
	}
	board.words( right, middle, s_facts.server, TEXT_HINT, UIStyle::INK, FALSE, HOME_RIGHT );
}

static void drawDifficulty( const OnlineBoard &board, const BarPlaces &places, Real right, Bool isDuel, Int side )
{
	enum { GAP = 8, MEDAL_LEFT = 8, MEDAL = 30, WORD_SIDE = 3 };
	const Real medal = MEDAL, medalRight = medal + MEDAL_LEFT;
	const Real head = (Real)places.difficulty;
	board.head( 0, head, "GUI:MainMenuDifficulty" );
	if (!s_facts.mayPick)
	{
		board.words( right, head, difficultyWord( s_pick.difficulty ), TEXT_KEY, UIStyle::INK, TRUE, HOME_RIGHT );
		return;
	}
	const Real pitch = ( right + GAP ) / DIFFICULTIES, middle = ( places.tabs + places.tabsFoot ) / 2.0f;
	for (Int i = 0; i < DIFFICULTIES; ++i)
	{
		const Real left = i * pitch, foot = left + pitch - GAP;
		const Bool isPicked = i == s_pick.difficulty;
		homeTab( board.pane, board.at( left, (Real)places.tabs, foot, (Real)places.tabsFoot ), UnicodeString::TheEmptyString, isPicked, isPicked ? NULL : pressDifficulty, i );
		drawMedal( board, isDuel, side, i, left + medalRight, middle, medal );
		board.words( ( left + medalRight + foot ) / 2, middle, difficultyWord( i ), TEXT_TAB, isPicked ? UIStyle::ACTIVE : UIStyle::INK, TRUE,
			HOME_CENTRE, foot - left - medalRight - 2 * WORD_SIDE );
	}
}

static void drawSeat( const OnlineBoard &board, Int index, Real top, Real tall, Real right )
{
	enum { FACE_IN = 4, NAME_AT = 60, STAR = 7, STAR_ROOM = 22, PLUS_AT = 27, OPEN_AT = 64, READY_IN = 20, BARS_IN = 64, NAME_CLEAR = 76 };
	static const Color READY = GameMakeColor( 62, 209, 46, 255 );
	const MissionSeat &seat = s_facts.seats[ index ];
	const IRegion2D at = board.at( 0, top, right, top + tall );
	const Real middle = top + tall / 2;
	homeFill( at, GameMakeColor( 0, 0, 0, 150 ) );
	if (!seat.isTaken)
	{
		homeEdge( at, UIStyle::FRAME );
		homeMark( board.at( 0, top, 2 * PLUS_AT, top + tall ), HOME_MARK_PLUS, UIStyle::MUTED, 1.3f );
		board.words( OPEN_AT, middle, TheGameText->fetch( "GUI:Open" ), TEXT_BODY, UIStyle::MUTED, FALSE, HOME_LEFT, right - OPEN_AT );
		return;
	}
	if (!seat.isMine)
	{
		if (homeHovered( board.pane, at ))
			homeEdge( at, UIStyle::EDGE_LIT );
		homeCell( board.pane, at, pressSeat, index );
	}
	homePortrait( seat.face ? seat.face : homePlayerPortrait( seat.id, seat.nick ), board.at( FACE_IN, top + FACE_IN, tall - FACE_IN, top + tall - FACE_IN ) );
	Real left = NAME_AT;
	if (index == 0)
	{
		const ICoord2D star = board.at( left + STAR, middle - 1, 0, 0 ).lo;
		MapPickerDrawStar( star.x, star.y, homePx( (Real)STAR ), UIStyle::INK );
		left += STAR_ROOM;
	}
	const ICoord2D name = board.at( left, middle, 0, 0 ).lo;
	homeName( seat.nick, TEXT_KEY, TRUE, name.x, name.y, seat.isMine ? UIStyle::GOLD : UIStyle::INK, HOME_LEFT, homePx( right - NAME_CLEAR - left ), TEXT_TAB );
	if (!seat.isMine && seat.ping >= 0)
	{
		const ICoord2D bars = board.at( right - BARS_IN, middle - 1, 0, 0 ).lo;
		homePingBars( bars.x, bars.y, seat.ping );
	}
	const IRegion2D mark = board.at( right - 2 * READY_IN, top, right, top + tall );
	if (seat.isReady)
		homeMark( mark, HOME_MARK_YES, READY, 1.4f );
	else
		homeRing( ( mark.lo.x + mark.hi.x ) / 2, ( mark.lo.y + mark.hi.y ) / 2, homePx( 7.0f ), UIStyle::MUTED );
}

static void drawBar( GameWindow *pane )
{
	enum { GOAL_LINES = 3, GOAL_PITCH = 22, COUNT_GAP = 10 };
	const BarPlaces &places = BAR_PLACES;
	const IRegion2D area = homeRect( PLAY_LEFT, 0, PLAY_RIGHT, PLAY_BOTTOM );
	const OnlineBoard board = boardOn( pane, area );
	const Real right = homeUnits( area.hi.x - area.lo.x );
	Campaign *campaign = TheCampaignManager->findCampaign( s_pick.campaign );
	const MissionCard card = missionCard( campaign, s_pick.mission, FALSE );
	const Bool isFull = s_facts.seats[ 1 ].isTaken;
	drawGround( board, places, card, right );

	board.capitals( 0, (Real)places.head, sayNumber( "GUI:LoadMission", s_pick.mission + 1 ), UIStyle::INK );
	if (isFull)
		drawServer( board, right, (Real)places.head );
	if (!card.isNumbered)		// the head has said its number
	{
		board.title( 0, (Real)places.title, card.title, right, TEXT_NAME );
		board.words( 0, (Real)places.line, card.line, TEXT_TAB, UIStyle::INK, FALSE, HOME_LEFT, right );
	}
	const std::vector<UnicodeString> &goal = homeLines( card.goal, homeFont( TEXT_TAB ), homePx( right ), GOAL_LINES );
	for (size_t i = 0; i < goal.size(); ++i)
		board.words( 0, (Real)( ( card.isNumbered ? places.line : places.goal ) + i * GOAL_PITCH ), goal[ i ], TEXT_TAB, UIStyle::MUTED );
	drawDifficulty( board, places, right, campaign->isChallengeCampaign(), sideOf( campaign->getSide() ) );
	const Real wide = board.head( 0, (Real)places.players, "GUI:Players" );
	UnicodeString count;
	count.format( u"%d / %d", isFull ? 2 : 1, (Int)COOP_SEATS );
	board.words( wide + COUNT_GAP, (Real)places.players, count, TEXT_HINT, UIStyle::INK, TRUE );
	for (Int seat = 0; seat < COOP_SEATS; ++seat)
		drawSeat( board, seat, (Real)( places.seats + seat * places.seatPitch ), (Real)places.seatTall, right );
	s_actions->drawUnderSeats( board, right, (Real)places.under, (Real)places.foot );
}

void missionsPageDraw( GameWindow *pane, const MissionsFacts &facts )
{
	s_facts = facts;
	const Int next = nextMission( s_pick.campaign );
	// a pick past what is open: his host's, whose room he has left
	s_followsProgress = s_followsProgress || s_pick.mission >= s_actions->open( s_pick.campaign, missionCount( TheCampaignManager->findCampaign( s_pick.campaign ) ) );
	if (s_followsProgress && s_facts.mayPick && next != s_pick.mission)
	{
		CoopPick pick = s_pick;
		pick.mission = next;
		pickOther( pick );
	}
	drawTracks( pane );
	drawRows( pane );
	drawBar( pane );
}

//-------------------------------------------------------------------------------------------------
// START alone.
//-------------------------------------------------------------------------------------------------

/// a Challenge is played from a game of its own with the general in its first seat, as its screen sets one up
static void setUpChallenge( void )
{
	if (TheChallengeGameInfo == NULL)
		TheChallengeGameInfo = NEW SkirmishGameInfo;
	const Int army = ThePlayerTemplateStore->getTemplateNumByName( TheChallengeGenerals->getGeneralsOf( shownSource() )[ s_pick.general ].getPlayerTemplateName() );
	TheChallengeGenerals->setCurrentPlayerTemplateNum( army );
	TheChallengeGenerals->setCurrentDifficulty( (GameDifficulty)s_pick.difficulty );
	TheChallengeGameInfo->init();
	TheChallengeGameInfo->clearSlotList();
	TheChallengeGameInfo->reset();
	TheChallengeGameInfo->enterGame();
	TheChallengeGameInfo->setMap( TheCampaignManager->getCurrentMap() );
	GameSlot slot;
	slot.setState( SLOT_PLAYER, ThePlayerTemplateStore->getNthPlayerTemplate( army )->getDisplayName() );
	slot.setPlayerTemplate( army );
	TheChallengeGameInfo->setSlot( 0, slot );
}

void missionsPageStart( void )
{
	const GameDifficulty difficulty = (GameDifficulty)s_pick.difficulty;
	TheCampaignManager->setCampaignAndMission( s_pick.campaign, missionAt( TheCampaignManager->findCampaign( s_pick.campaign ), s_pick.mission )->m_name );
	TheCampaignManager->setGameDifficulty( difficulty );
	TheScriptEngine->setGlobalDifficulty( difficulty );
	if (TheGameLogic->isInGame())
		TheGameLogic->clearGameData( FALSE );		// the shell map
	TheWritableGlobalData->m_pendingFile = TheCampaignManager->getCurrentMap();
	if (isChallenge( s_pick ))
		setUpChallenge();
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
	msg->appendIntegerArgument( GAME_SINGLE_PLAYER );
	msg->appendIntegerArgument( difficulty );
	msg->appendIntegerArgument( TheCampaignManager->getRankPoints() );
	GameEngine_appendNewGameRates( msg, TheGlobalData->m_missionGameSpeedPercent );
	InitRandom( 0 );
}
