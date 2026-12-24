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
// The missions page (MissionsPage.h).  A phone draws everything half as large again and has less room for it: its
// campaigns stand under three tabs, one group at a time, its rows leave the difficulty's word to the medal, and the
// picked mission goes without its goal.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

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
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/TouchUI.h"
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

/** The words a mission's map says of itself, by the map's name: the lines it opens on and its first objective.  The
	* maps' scripts name them, and no file lists them. */
struct MissionLabels
{
	const char *map, *opening, *objective;
};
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
static Int s_group = GROUP_ZERO_HOUR;		///< the tab a phone has open over its campaigns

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

Bool missionsGeneralPlayable( Int general )
{
	const GeneralPersona &persona = TheChallengeGenerals->getChallengeGenerals()[ general ];
	return persona.isStartingEnabled() && missionsInstalled( persona.getCampaign().str() )
		&& ThePlayerTemplateStore->getTemplateNumByName( persona.getPlayerTemplateName() ) >= 0;
}

static Int sideOf( const AsciiString &name )
{
	for (Int side = 0; side < MISSION_SIDES; ++side)
		if (name.compareNoCase( SIDES[ side ] ) == 0)
			return side;
	return SIDE_USA;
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

Int coopArmy( const GameInfo &game )
{
	if (game.getCoopKind() == GameInfo::COOP_KIND_CHALLENGE)		// retail's set, as the match itself reads it
		return ThePlayerTemplateStore->getTemplateNumByName(
			TheChallengeGenerals->getRetailGenerals()[ min( game.getCoopGeneral(), NUM_GENERALS - 1 ) ].getPlayerTemplateName() );
	const AsciiString name = game.getCoopCampaign();
	const Campaign *campaign = TheCampaignManager->findCampaign( name );
	return ThePlayerTemplateStore->getTemplateNumByName( SIDE_ARMIES[ sideOf( campaign ? campaign->getSide() : name ) ] );
}

static Bool isOneOf( WideChar character, const char *characters )
{
	enum { ASCII_END = 128 };
	return character < ASCII_END && strchr( characters, (char)character ) != NULL;
}

/// the words' lines without what stands round them
static std::vector<UnicodeString> linesOf( const UnicodeString &words, const char *around )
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
	const std::vector<UnicodeString> lines = linesOf( parted, " '." );
	place = lines.size() > 1 ? lines.front() : UnicodeString::TheEmptyString;
	title = lines.empty() ? UnicodeString::TheEmptyString : lines.back();
}

UnicodeString missionGoal( const UnicodeString &objective )
{
	const std::vector<UnicodeString> lines = linesOf( objective, " -." );
	UnicodeString goal;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		if (i == 0 && lines[ i ].getCharAt( lines[ i ].getLength() - 1 ) == ':')
			continue;
		if (!goal.isEmpty())
			goal.concat( u". " );
		goal.concat( lines[ i ] );
	}
	return goal;
}

/// what the page says and shows of a mission
struct MissionCard
{
	UnicodeString title, line, goal;
	const Image *art;
	const Image *portrait;		///< the opponent, unbeaten; NULL for a campaign's mission, whose art is its ground
	Int side;
	Bool isNamed;							///< the title is the mission's own, not the name of its map's file

	MissionCard() : art( NULL ), portrait( NULL ), side( SIDE_USA ), isNamed( FALSE ) {}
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

UnicodeString missionTitleOfMap( const AsciiString &path )
{
	UnicodeString place, title;
	if (const MissionLabels *labels = labelsOf( mapStem( path ) ))
		missionOpening( TheGameText->fetch( labels->opening ), place, title );
	return title;
}

const Image *missionPictureOfMap( const AsciiString &path )
{
	AsciiString picture;
	picture.format( "ReforgedMission%s", mapStem( path ).str() );
	return TheMappedImageCollection->findImageByName( picture );
}

static MissionCard missionCard( Campaign *campaign, Int index, Bool isWon )
{
	const Mission *mission = missionAt( campaign, index );
	if (campaign->isChallengeCampaign())
		return duelCard( *mission, isWon );
	MissionCard card;
	card.side = sideOf( campaign->getSide() );
	card.title = homeMapName( mission->m_mapName );
	card.art = missionPictureOfMap( mission->m_mapName );
	if (card.art == NULL)
		card.art = homeMapPicture( mission->m_mapName );
	if (card.art == NULL)
	{
		AsciiString picture;
		picture.format( "MissionLoad_%s", SIDES[ card.side ] );
		card.art = TheMappedImageCollection->findImageByName( picture );
	}
	if (const MissionLabels *labels = labelsOf( mapStem( mission->m_mapName ) ))
	{
		card.isNamed = TRUE;
		missionOpening( TheGameText->fetch( labels->opening ), card.line, card.title );
		if (labels->objective)
			card.goal = missionGoal( TheGameText->fetch( labels->objective ) );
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

static void pickOther( const CoopPick &pick )
{
	s_pick = pick;
	s_actions->picked( s_pick );
}

static void pickCampaign( Int kind, const AsciiString &campaign, Int general )
{
	CoopPick pick = { kind, campaign, nextMission( campaign ), s_pick.difficulty, general };
	s_followsProgress = TRUE;
	pickOther( pick );
}

static void pressCampaign( Int index )
{
	pickCampaign( GameInfo::COOP_KIND_CAMPAIGN, CAMPAIGNS[ index / MISSION_SIDES ][ index % MISSION_SIDES ], -1 );
}

static void pressGeneral( Int general )
{
	AsciiString campaign = TheChallengeGenerals->getChallengeGenerals()[ general ].getCampaign();
	campaign.toLower();
	pickCampaign( GameInfo::COOP_KIND_CHALLENGE, campaign, general );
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

static void pressGroup( Int group )
{
	s_group = group;
}

static void pressSeat( Int seat )
{
	s_actions->lookAt( seat );
}

void missionsPageOpen( const MissionsActions &actions )
{
	s_actions = &actions;
	if (isChallenge( s_pick ) ? !missionsGeneralPlayable( s_pick.general ) : !missionsInstalled( s_pick.campaign.str() ))
	{
		s_pick.kind = GameInfo::COOP_KIND_CAMPAIGN;
		s_pick.campaign = CAMPAIGNS[ GROUP_ZERO_HOUR ][ SIDE_USA ];
		s_pick.general = -1;
	}
	s_followsProgress = TRUE;
	s_pick.mission = nextMission( s_pick.campaign );
	s_pick.difficulty = max( (Int)DIFFICULTY_EASY, min( (Int)DIFFICULTY_HARD, OptionPreferences().getCampaignDifficulty() ) );
	s_group = groupOf( s_pick );
}

const CoopPick &missionsPagePick( void )
{
	return s_pick;
}

void missionsPageFollow( const CoopPick &pick )
{
	if (pick.campaign.compareNoCase( s_pick.campaign ) != 0)
		s_group = groupOf( pick );
	s_pick = pick;
	s_pick.campaign.toLower();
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
	const Real gap = 3.0f, pitch = ( right - left + gap ) / progress.count;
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

static void drawCampaign( const OnlineBoard &board, Int group, Int side, Real top, Real right, Real tall )
{
	enum { ART_WIDE = 170, ART_FADE = 110, INDENT = 18, NAME_UP = 8, NAME_ROOM = 120, PIPS_DOWN = 10, PIP_PITCH = 20, PIP_TALL = 5, MEDAL = 40,
		MEDAL_IN = 12, PICKED_LIGHT = 70, ART_DARK = 51 };
	static const Real EMBLEM_LINE = 0.42f;
	const AsciiString name = CAMPAIGNS[ group ][ side ];
	const IRegion2D at = board.at( 0, top, right, top + tall ), art = board.at( right - ART_WIDE, top, right, top + tall );
	const Bool isPicked = name == s_pick.campaign, answers = s_facts.mayPick && !isPicked;
	const Real middle = top + tall / 2;
	homeFill( at, SIDE_TINTS[ side ] );
	AsciiString emblem;
	emblem.format( "MissionLoad_%s", SIDES[ side ] );
	coverRound( TheMappedImageCollection->findImageByName( emblem ), art, EMBLEM_LINE );
	homeFill( art, UIStyle::withAlpha( BLACK, ART_DARK ) );
	homeFade( board.at( right - ART_WIDE, top, right - ART_WIDE + ART_FADE, top + tall ), 255, 0, TRUE, SIDE_TINTS[ side ] );
	if (isPicked)
		homeFill( at, UIStyle::withAlpha( UIStyle::EDGE, PICKED_LIGHT ) );
	drawEdge( at, isPicked ? UIStyle::ACTIVE : answers && homeHovered( board.pane, at ) ? UIStyle::EDGE_LIT : UIStyle::FRAME, isPicked );

	const CampaignProgress progress( name );
	board.words( INDENT, middle - NAME_UP, TheGameText->fetch( SIDE_WORDS[ side ] ), TEXT_KEY, UIStyle::INK, TRUE, HOME_LEFT, NAME_ROOM );
	drawPips( board, INDENT, (Real)( INDENT + progress.count * PIP_PITCH ), middle + PIPS_DOWN, PIP_TALL, progress );
	const Int win = progress.campaignWin();
	if (win >= 0)
		drawMedal( board, FALSE, side, win, right - MEDAL_IN, middle, MEDAL );
	if (answers)
		homeCell( board.pane, at, pressCampaign, group * MISSION_SIDES + side );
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
	const GeneralPersona &persona = TheChallengeGenerals->getChallengeGenerals()[ general ];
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
static void drawGenerals( const OnlineBoard &board, Real right, Real top, Real foot, Real tallest )
{
	enum { GAP = 9 };
	std::vector<Int> columns[ MISSION_SIDES ];
	size_t down = 0;
	for (Int general = 0; general < NUM_GENERALS; ++general)
	{
		if (!missionsGeneralPlayable( general ))
			continue;
		std::vector<Int> &column = columns[ sideOf( TheChallengeGenerals->getChallengeGenerals()[ general ] ) ];
		column.push_back( general );
		down = max( down, column.size() );
	}
	if (down == 0)
		return;
	const Real wide = ( right - ( MISSION_SIDES - 1 ) * GAP ) / MISSION_SIDES, tall = min( tallest, ( foot - top + GAP ) / down - GAP );
	for (Int side = 0; side < MISSION_SIDES; ++side)
		for (size_t i = 0; i < columns[ side ].size(); ++i)
			drawGeneral( board, columns[ side ][ i ], side * ( wide + GAP ), top + i * ( tall + GAP ), wide, tall );
}

static std::vector<Int> installedSides( Int group )
{
	std::vector<Int> sides;
	for (Int side = 0; side < MISSION_SIDES; ++side)
		if (missionsInstalled( CAMPAIGNS[ group ][ side ] ))
			sides.push_back( side );
	return sides;
}

static OnlineBoard boardOn( GameWindow *pane, const IRegion2D &area )
{
	OnlineBoard board;
	board.pane = pane;
	board.zero = board.sight = area;
	return board;
}

static void drawTracks( GameWindow *pane )
{
	enum { LEFT = 60, TOP = 132, RIGHT = 420, FOOT = 1028, HEAD_AT = 16, UNDER_HEAD = 16, TILE = 56, PITCH = 62, GROUP_GAP = 18, FACES_UNDER = 20, FACE = 134 };
	const IRegion2D area = homeRect( LEFT, TOP, RIGHT, FOOT );
	const OnlineBoard board = boardOn( pane, area );
	const Real right = homeUnits( area.hi.x - area.lo.x );
	Real y = HEAD_AT;
	for (Int group = 0; group < GROUP_CHALLENGE; ++group)
	{
		const std::vector<Int> sides = installedSides( group );
		if (sides.empty())
			continue;
		board.head( 0, y, GROUP_WORDS[ group ] );
		for (size_t i = 0; i < sides.size(); ++i)
			drawCampaign( board, group, sides[ i ], y + UNDER_HEAD + i * PITCH, right, TILE );
		y += UNDER_HEAD + sides.size() * PITCH + GROUP_GAP;
	}
	board.head( 0, y, GROUP_WORDS[ GROUP_CHALLENGE ] );
	drawGenerals( board, right, y + FACES_UNDER, homeUnits( area.hi.y - area.lo.y ), FACE );
}

static void drawTouchTracks( GameWindow *pane )
{
	enum { LEFT = 60, TOP = 126, RIGHT = 400, FOOT = 1028, TAB = 56, GAP = 8, TILE = 76 };
	const IRegion2D area = homeRect( LEFT, TOP, RIGHT, FOOT );
	const OnlineBoard board = boardOn( pane, area );
	const Real right = homeUnits( area.hi.x - area.lo.x ), foot = homeUnits( area.hi.y - area.lo.y );
	Real y = 0;
	for (Int group = 0; group < MISSION_GROUPS; ++group)
	{
		if (group != GROUP_CHALLENGE && installedSides( group ).empty())
			continue;
		homeTab( pane, board.at( 0, y, right, y + TAB ), UIStyle::capitals( TheGameText->fetch( GROUP_WORDS[ group ] ) ), group == s_group, pressGroup, group );
		y += TAB + GAP;
	}
	y += GAP;
	if (s_group == GROUP_CHALLENGE)
	{
		drawGenerals( board, right, y, foot, foot );
		return;
	}
	const std::vector<Int> sides = installedSides( s_group );
	for (size_t i = 0; i < sides.size(); ++i)
		drawCampaign( board, s_group, sides[ i ], y + i * ( TILE + GAP ), right, TILE );
}

//-------------------------------------------------------------------------------------------------
// The missions in the middle.
//-------------------------------------------------------------------------------------------------

static void drawArt( const OnlineBoard &board, const MissionCard &card, Real top, Real right, Real foot, Color tint, Bool isLocked )
{
	enum { GROUND_AT = 230, GROUND_FADE = 260, RIGHT_DARK = 220, RIGHT_DARKEST = 190, FACE_LEFT_IN = 480, FACE_RIGHT_IN = 150, FACE_FADE = 90, LOCKED_DARK = 163 };
	static const Real FACE_LINE = 0.37f;
	const Bool isFace = card.portrait != NULL;
	const Real artLeft = max( (Real)GROUND_AT / 2, isFace ? right - FACE_LEFT_IN : right - 740.0f ), artRight = isFace ? right - FACE_RIGHT_IN : right;
	const IRegion2D at = board.at( artLeft, top, artRight, foot );
	if (isFace)
		coverRound( card.art, at, FACE_LINE );
	else
		UIStyle::coverImage( card.art, at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y );
	if (isLocked)
		homeFill( at, UIStyle::withAlpha( BLACK, LOCKED_DARK ) );
	homeFade( board.at( artLeft, top, artLeft + ( isFace ? FACE_FADE : GROUND_FADE ), foot ), 255, 0, TRUE, tint );
	if (isFace)
		homeFade( board.at( artRight - FACE_FADE, top, artRight, foot ), 0, 255, TRUE, tint );
	else
		homeFade( board.at( right - RIGHT_DARK, top, right, foot ), 0, RIGHT_DARKEST, TRUE );
}

/// where a row has its words: a phone's is little wider than half a screen's
struct RowPlaces
{
	Int number, words, clear;		///< clear: the room the words leave at the right
	Bool saysDifficulty;
};
static const RowPlaces ROW_PLACES = { 44, 92, 200, TRUE }, TOUCH_ROW_PLACES = { 28, 56, 76, FALSE };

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
	enum { TALL = 130, NUMBER = 32, NUMBER_TALL = 40, TITLE_UP = 14, LINE_DOWN = 16, LOCK_IN = 36, MEDAL_IN = 12, MEDAL = 48, WORD_IN = 72,
		WORD_ROOM = 110, GLOW = 4, TICK_IN = 36 };
	const RowPlaces &places = TouchUI_enabled() ? TOUCH_ROW_PLACES : ROW_PLACES;
	const IRegion2D at = board.at( 0, top, right, foot );
	const Bool isPicked = row.index == s_pick.mission, answers = s_facts.mayPick && !row.isLocked && !isPicked;
	const Real middle = ( top + foot ) / 2, room = right - places.words - places.clear;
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
	board.title( (Real)places.words, card.line.isEmpty() ? middle : middle - TITLE_UP, card.title, room, TEXT_NAME, ink );
	board.words( (Real)places.words, middle + LINE_DOWN, card.line, TEXT_TAB, ink, FALSE, HOME_LEFT, room );
	if (row.isLocked)
		drawLock( board, right - LOCK_IN, middle );
	else if (row.win >= 0)
	{
		drawMedal( board, card.portrait != NULL, sideOf( TheCampaignManager->findCampaign( s_pick.campaign )->getSide() ), row.win, right - MEDAL_IN, middle, MEDAL );
		if (places.saysDifficulty)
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
		return TheGameText->fetch( TheChallengeGenerals->getChallengeGenerals()[ s_pick.general ].getBioName() );
	return TheGameText->fetch( SIDE_WORDS[ sideOf( TheCampaignManager->findCampaign( s_pick.campaign )->getSide() ) ] );
}

static void drawRows( GameWindow *pane )
{
	enum { LEFT = 440, TOUCH_LEFT = 420, TOP = 164, RIGHT = 1410, TOUCH_RIGHT = 1156, HEAD_UP = 16, HEAD_GAP = 14, COUNT_ROOM = 80, GAP = 8 };
	const Bool touch = TouchUI_enabled();
	// both ends measured from the left on a phone, whose bar is anchored there too
	const IRegion2D area = homeRect( touch ? TOUCH_LEFT : LEFT, TOP, touch ? TOUCH_RIGHT : RIGHT, s_facts.rowsFoot );
	const OnlineBoard board = boardOn( pane, area );
	const Real right = homeUnits( area.hi.x - area.lo.x ), foot = homeUnits( area.hi.y - area.lo.y );
	Campaign *campaign = TheCampaignManager->findCampaign( s_pick.campaign );
	const CampaignProgress progress( s_pick.campaign );
	const Int open = s_actions->open( s_pick.campaign, progress.count );

	const Real whose = board.head( 0, -HEAD_UP, GROUP_WORDS[ groupOf( s_pick ) ] ) + HEAD_GAP;
	board.words( whose, -HEAD_UP, whoseMissions(), TEXT_HINT, UIStyle::INK, TRUE, HOME_LEFT, right - whose - COUNT_ROOM );
	UnicodeString howFar;
	howFar.format( u"%d / %d", progress.countWon(), progress.count );
	board.words( right, -HEAD_UP, howFar, TEXT_HINT, UIStyle::INK, TRUE, HOME_RIGHT );

	const Real pitch = ( foot + GAP ) / progress.count;
	for (Int i = 0; i < progress.count; ++i)
	{
		MissionRow row;
		row.index = i;
		row.isWon = progress.isWon( i );
		row.isLocked = i >= open;
		row.win = progress.winOf( i );
		drawRow( board, missionCard( campaign, i, row.isWon ), row, i * pitch, right, ( i + 1 ) * pitch - GAP );
	}
}

//-------------------------------------------------------------------------------------------------
// The picked mission at the right.
//-------------------------------------------------------------------------------------------------

/// from the bar's own top left, a phone's from under its header; 0 for what it goes without
struct BarPlaces
{
	Int picture, pictureFoot, fade, fadeFoot, head, title, line, goal, difficulty, tabs, tabsFoot, players, seats, seatPitch, seatTall, under, foot;
};
static const BarPlaces BAR_PLACES = { 112, 402, 172, 312, 132, 270, 300, 337, 424, 440, 482, 510, 526, 54, 50, 634, 932 };
static const BarPlaces TOUCH_BAR_PLACES = { -9, 104, 24, 104, 12, 62, 88, 0, 0, 112, 168, 0, 176, 58, 52, 292, 492 };

static void drawGround( const OnlineBoard &board, const BarPlaces &places, const MissionCard &card )
{
	enum { SIDE = 30 };
	IRegion2D head = board.at( -SIDE, places.picture, 0, places.pictureFoot );
	head.hi.x = TheDisplay->getWidth();
	homeStandingBar( board.pane, head, board.at( 0, places.fade, 0, 0 ).lo.y, board.at( 0, places.fadeFoot, 0, 0 ).lo.y,
		card.portrait ? card.portrait : card.art, HOST_MODE_COOP );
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
	enum { GAP = 8, MEDAL_LEFT = 8, MEDAL = 30, TOUCH_MEDAL_LEFT = 5, TOUCH_MEDAL = 24, WORD_SIDE = 3 };
	const Real medal = TouchUI_enabled() ? TOUCH_MEDAL : MEDAL, medalRight = medal + ( TouchUI_enabled() ? TOUCH_MEDAL_LEFT : MEDAL_LEFT );
	const Real head = (Real)( places.difficulty ? places.difficulty : ( places.tabs + places.tabsFoot ) / 2 );
	if (places.difficulty || !s_facts.mayPick)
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
	enum { TOUCH_TOP = 126, GOAL_LINES = 3, GOAL_PITCH = 22, COUNT_GAP = 10 };
	const Bool touch = TouchUI_enabled();
	const BarPlaces &places = touch ? TOUCH_BAR_PLACES : BAR_PLACES;
	const IRegion2D area = touch ? homeRect( TOUCH_PLAY_LEFT, TOUCH_TOP, PLAY_RIGHT, PLAY_BOTTOM ) : homeRect( PLAY_LEFT, 0, PLAY_RIGHT, PLAY_BOTTOM );
	const OnlineBoard board = boardOn( pane, area );
	const Real right = homeUnits( area.hi.x - area.lo.x );
	Campaign *campaign = TheCampaignManager->findCampaign( s_pick.campaign );
	const MissionCard card = missionCard( campaign, s_pick.mission, FALSE );
	const Bool isFull = s_facts.seats[ 1 ].isTaken;
	drawGround( board, places, card );

	board.capitals( 0, (Real)places.head, sayNumber( "GUI:LoadMission", s_pick.mission + 1 ), UIStyle::INK );
	if (isFull)
		drawServer( board, right, (Real)places.head );
	board.title( 0, (Real)places.title, card.title, right, TEXT_NAME );
	board.words( 0, (Real)places.line, card.line, TEXT_TAB, UIStyle::INK, FALSE, HOME_LEFT, right );
	if (places.goal)
	{
		const std::vector<UnicodeString> &goal = homeLines( card.goal, homeFont( TEXT_TAB ), homePx( right ), GOAL_LINES );
		for (size_t i = 0; i < goal.size(); ++i)
			board.words( 0, (Real)( places.goal + i * GOAL_PITCH ), goal[ i ], TEXT_TAB, UIStyle::MUTED );
	}
	drawDifficulty( board, places, right, campaign->isChallengeCampaign(), sideOf( campaign->getSide() ) );
	if (places.players)
	{
		const Real wide = board.head( 0, (Real)places.players, "GUI:Players" );
		UnicodeString count;
		count.format( u"%d / %d", isFull ? 2 : 1, (Int)COOP_SEATS );
		board.words( wide + COUNT_GAP, (Real)places.players, count, TEXT_HINT, UIStyle::INK, TRUE );
	}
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
	if (TouchUI_enabled())
		drawTouchTracks( pane );
	else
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
	const Int army = ThePlayerTemplateStore->getTemplateNumByName( TheChallengeGenerals->getChallengeGenerals()[ s_pick.general ].getPlayerTemplateName() );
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
