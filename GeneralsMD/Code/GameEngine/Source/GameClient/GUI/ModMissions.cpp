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

// FILE: ModMissions.cpp //////////////////////////////////////////////////////////////////////////
//
// The mods' own campaigns, for the missions page (ModMissions.h).
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <climits>
#include <cwctype>
#include <map>
#include <set>
#include <string>

#include "Common/Dict.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/MapReaderWriterInfo.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/GameText.h"
#include "GameClient/Image.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/ModMissions.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameLogic/GameLogic.h"
#include "Lib/Clock.h"

//-------------------------------------------------------------------------------------------------
// The captions of a map.
//-------------------------------------------------------------------------------------------------

template <typename Number> static Number numberAt( const char *bytes )
{
	Number number;
	memcpy( &number, bytes, sizeof( number ) );
	return number;
}

std::vector<AsciiString> mapCaptionLabels( const char *map, Int size )
{
	static const char MAGIC[] = "CkMp", CAPTION[] = "SHOW_MILITARY_CAPTION";
	enum { COUNT_AT = 4, HEAD = 8, ID_BYTES = 4, ID_SHIFT = 8, LONGEST_LABEL = 128 };
	std::vector<AsciiString> labels;
	if (size < HEAD || memcmp( map, MAGIC, COUNT_AT ) != 0)
		return labels;

	// the file names its chunks and its scripts' actions once, up front, and calls them by number from there on
	UnsignedInt caption = 0;
	Int at = HEAD;
	for (Int left = numberAt<Int>( map + COUNT_AT ); left > 0; --left)
	{
		const Int length = at < size ? (UnsignedByte)map[ at ] : 0, id = at + 1 + length;
		if (id + ID_BYTES > size)
			return labels;
		if (length == sizeof( CAPTION ) - 1 && memcmp( map + at + 1, CAPTION, length ) == 0)
			caption = numberAt<UnsignedInt>( map + id ) << ID_SHIFT | Dict::DICT_ASCIISTRING;
		at = id + ID_BYTES;
	}
	if (caption == 0)
		return labels;

	// an action is its name, how many parameters it has, and each of them: a type, an integer, a real, and a string
	// behind its length
	enum { LENGTH_AT = 20, LABEL_AT = 22 };
	for (; at + LABEL_AT <= size; ++at)
	{
		if (numberAt<UnsignedInt>( map + at ) != caption)
			continue;
		const Int length = numberAt<UnsignedShort>( map + at + LENGTH_AT );
		if (length == 0 || length > LONGEST_LABEL || at + LABEL_AT + length > size)
			continue;
		const AsciiString label = std::string( map + at + LABEL_AT, length ).c_str();
		if (std::find( labels.begin(), labels.end(), label ) == labels.end())
			labels.push_back( label );
	}
	return labels;
}

//-------------------------------------------------------------------------------------------------
// The words in them.
//-------------------------------------------------------------------------------------------------

static Bool isQuote( WideChar character )
{
	return character == '\'' || character == '"' || ( character >= 0x2018 && character <= 0x201F );
}

/// 'Covert Operation', Operation: Final Justice, Operation "Iron Fist"; not "Operation to free the hostages"
static Bool isTitle( const UnicodeString &line )
{
	static const char OPERATION[] = "operation";
	const Int last = line.getLength() - 1;
	if (last > 1 && isQuote( line.getCharAt( 0 ) ) && isQuote( line.getCharAt( last ) ))
		return TRUE;
	AsciiString plain;
	plain.translate( line );
	if (!plain.startsWithNoCase( OPERATION ))
		return FALSE;
	const char *rest = plain.str() + sizeof( OPERATION ) - 1;
	return *rest == ':' || ( *rest == ' ' && ( isupper( (UnsignedByte)rest[ 1 ] ) || rest[ 1 ] == '\'' || rest[ 1 ] == '"' || rest[ 1 ] == ':' ) );
}

/// a mark within a word stays: The Dragon's Destiny
static UnicodeString withoutQuotes( const UnicodeString &line )
{
	UnicodeString bare;
	for (Int i = 0; i < line.getLength(); ++i)
	{
		const Bool isWithin = i > 0 && i + 1 < line.getLength() && WideCharIsAlpha( line.getCharAt( i - 1 ) ) && WideCharIsAlpha( line.getCharAt( i + 1 ) );
		if (isWithin || !isQuote( line.getCharAt( i ) ))
			bare.concat( line.getCharAt( i ) );
	}
	return bare;
}

/// "Task 1 - destroy the port", "Objective 1: ..."
static Bool isFirstTask( const UnicodeString &text )
{
	AsciiString plain;
	plain.translate( text );
	const char *letter = plain.str();
	while (isalpha( (UnsignedByte)*letter ))
		++letter;
	return letter != plain.str() && letter[ 0 ] == ' ' && letter[ 1 ] == '1' && !isalnum( (UnsignedByte)letter[ 2 ] );
}

/// the label past its category, in small letters
static std::string ownLabel( const AsciiString &label )
{
	const char *colon = strrchr( label.str(), ':' );
	AsciiString own = colon ? colon + 1 : label.str();
	own.toLower();
	return own.str();
}

/// NULL for a map that shows no opening: the first of retail's openings, else the first caption with a title in it
static const MapCaption *openingOf( const std::vector<MapCaption> &captions )
{
	enum { MOST_LINES = 4 };
	for (const MapCaption &each : captions)
		if (missionOpenedBy( each.label ))
			return &each;
	for (const MapCaption &each : captions)
	{
		const std::vector<UnicodeString> lines = missionLines( each.text, " ." );
		if (lines.size() <= MOST_LINES && std::any_of( lines.begin(), lines.end(), isTitle ))
			return &each;
	}
	return NULL;
}

/// the first by its label of those named for an objective, the scripts being in no order; else the first task by its
/// own number; else, in a map with no opening, whatever it says first
static const MapCaption *goalOf( const std::vector<MapCaption> &captions, const MapCaption *opening )
{
	const MapCaption *goal = NULL;
	for (const MapCaption &each : captions)
	{
		const std::string label = ownLabel( each.label );
		if (&each != opening && label.find( "obj" ) != std::string::npos && label.find( "complete" ) == std::string::npos
			&& ( goal == NULL || label < ownLabel( goal->label ) ))
			goal = &each;
	}
	for (size_t i = 0; goal == NULL && i < captions.size(); ++i)
		if (&captions[ i ] != opening && isFirstTask( captions[ i ].text ))
			goal = &captions[ i ];
	return goal == NULL && opening == NULL && !captions.empty() ? &captions.front() : goal;
}

MissionWords missionWordsOf( const std::vector<MapCaption> &captions )
{
	MissionWords words;
	const MapCaption *opening = openingOf( captions ), *goal = goalOf( captions, opening );
	if (opening)
	{
		words.retail = missionOpenedBy( opening->label );
		std::vector<UnicodeString> lines = missionLines( opening->text, " ." );
		std::vector<UnicodeString>::iterator title = std::find_if( lines.begin(), lines.end(), isTitle );
		if (title == lines.end() && !lines.empty())
			--title;
		if (title != lines.end())
		{
			words.title = withoutQuotes( *title );
			lines.erase( title );
		}
		if (!lines.empty())
			words.place = withoutQuotes( lines.back() );
	}
	if (goal)
		words.goal = missionGoal( goal->text );
	return words;
}

//-------------------------------------------------------------------------------------------------
// A mod's own maps.
//-------------------------------------------------------------------------------------------------

/// the mod's words for the label, else the game's, else the map's own
static Bool fetchFor( Int mod, const AsciiString &label, UnicodeString &text )
{
	AsciiString own;
	own.format( "M%d~%s", mod + 1, label.str() );
	Bool isKnown = FALSE;
	text = TheGameText->fetch( own, &isKnown );
	return isKnown && !text.isEmpty();
}

static MissionWords readWords( const AsciiString &map, Int mod )
{
	CachedFileInputStream file;
	if (!file.open( map ))
		return MissionWords();
	file.absoluteSeek( INT_MAX );
	std::vector<char> bytes( file.tell() );
	file.rewind();
	file.read( bytes.data(), (Int)bytes.size() );

	const AsciiString strings = mapStringFile( map );
	const Bool hasStrings = TheFileSystem->doesFileExist( strings.str() );
	if (hasStrings)
		TheGameText->initMapStringFile( strings );
	std::vector<MapCaption> captions;
	for (const AsciiString &label : mapCaptionLabels( bytes.data(), (Int)bytes.size() ))
	{
		const MissionLabels *retail = missionOpenedBy( label );
		MapCaption caption;
		caption.label = label;
		if (fetchFor( mod, retail ? retail->opening : label, caption.text ))
			captions.push_back( caption );
	}
	MissionWords words = missionWordsOf( captions );
	UnicodeString objective;
	if (words.retail && words.retail->objective && fetchFor( mod, words.retail->objective, objective ))
		words.goal = missionGoal( objective );
	if (hasStrings)
		TheGameText->reset();
	return words;
}

static AsciiString inSmallLetters( AsciiString map )
{
	map.toLower();
	return map;
}

/// every map a mod's story campaign plays, and its place in it from 1 on
static const std::map<AsciiString, Int> &storyMaps( void )
{
	static std::map<AsciiString, Int> s_maps;
	static Bool s_isRead = FALSE;
	if (s_isRead)
		return s_maps;
	s_isRead = TRUE;
	for (Int mod = 0; mod < (Int)TheGlobalData->m_modNames.size(); ++mod)
		for (Campaign *campaign : modCampaigns( mod ))
		{
			Int place = 0;
			for (Mission *mission = campaign->getNextMission( NULL ); mission; mission = campaign->getNextMission( mission ))
				s_maps.insert( std::make_pair( inSmallLetters( mission->m_mapName ), ++place ) );
		}
	return s_maps;
}

const MissionWords *modMissionWords( const AsciiString &map )
{
	static std::map<AsciiString, MissionWords> s_words;
	static UnsignedInt s_readAt = 0;
	enum { READ_PACE_MS = 15 };
	Int mod = -1;
	AsciiString bare;
	if (!FileSystem::splitModName( map, &mod, &bare ))
		return NULL;
	const AsciiString key = inSmallLetters( map );
	const std::map<AsciiString, MissionWords>::const_iterator known = s_words.find( key );
	if (known != s_words.end())
		return &known->second;
	// a match has its own map's strings loaded, and reading another map's would throw them out
	const Bool isPlaying = TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	const UnsignedInt now = Clock_Milliseconds();
	const std::map<AsciiString, Int>::const_iterator story = storyMaps().find( key );
	if (isPlaying || now - s_readAt < READ_PACE_MS || story == storyMaps().end())
		return NULL;
	MissionWords &words = s_words[ key ] = readWords( map, mod );
	words.isNumbered = words.title.isEmpty();
	if (words.isNumbered)
		words.title = OnlineWords::sayNumber( "GUI:LoadMission", story->second );
	s_readAt = Clock_Milliseconds();
	DEBUG_LOG(( "MODMISSION %s read in %u ms\n", key.str(), s_readAt - now ));
	return &words;
}

//-------------------------------------------------------------------------------------------------
// Its campaigns.
//-------------------------------------------------------------------------------------------------

static const char *const SIDES[] = { "usa", "china", "gla" };

/// its place in SIDES, their count for a campaign of no side
static size_t sidePlace( const Campaign *campaign )
{
	const AsciiString side = campaign->getSide();
	size_t place = 0;
	while (place < ARRAY_SIZE( SIDES ) && side.compareNoCase( SIDES[ place ] ) != 0)
		++place;
	return place;
}

static std::set<AsciiString> mapsOf( Campaign *campaign )
{
	std::set<AsciiString> maps;
	for (Mission *mission = campaign->getNextMission( NULL ); mission; mission = campaign->getNextMission( mission ))
		maps.insert( inSmallLetters( mission->m_mapName ) );
	return maps;
}

static std::vector<Campaign *> gatherCampaigns( Int mod )
{
	std::vector<Campaign *> all, kept;
	for (Campaign *campaign : TheCampaignManager->getCampaigns())
		if (campaign->getMod() == mod && !campaign->isChallengeCampaign() && missionCount( campaign ) > 0)
			all.push_back( campaign );
	for (Campaign *campaign : all)
	{
		const std::set<AsciiString> maps = mapsOf( campaign );
		const Bool isPart = std::any_of( all.begin(), all.end(), [ &maps ]( Campaign *other )
		{
			const std::set<AsciiString> larger = mapsOf( other );
			return larger.size() > maps.size() && std::includes( larger.begin(), larger.end(), maps.begin(), maps.end() );
		} );
		if (!isPart)
			kept.push_back( campaign );
	}
	std::stable_sort( kept.begin(), kept.end(), []( const Campaign *left, const Campaign *right ) { return sidePlace( left ) < sidePlace( right ); } );
	return kept;
}

const std::vector<Campaign *> &modCampaigns( Int mod )
{
	static std::map< Int, std::vector<Campaign *> > s_campaigns;		// the data is read once, at the start
	const std::map< Int, std::vector<Campaign *> >::iterator known = s_campaigns.find( mod );
	return known != s_campaigns.end() ? known->second : s_campaigns[ mod ] = gatherCampaigns( mod );
}

UnicodeString modCampaignName( Campaign *campaign )
{
	static const char *const SIDE_WORDS[ ARRAY_SIZE( SIDES ) ] = { "GUI:USA", "GUI:CHINA_Caps", "GUI:GLA" };
	Bool isKnown = FALSE;
	const UnicodeString own = TheGameText->fetch( campaign->m_campaignNameLabel, &isKnown );
	if (isKnown && !own.isEmpty())
		return own;
	const size_t side = sidePlace( campaign );
	if (side < ARRAY_SIZE( SIDES ))
		return TheGameText->fetch( SIDE_WORDS[ side ] );
	const Mission *first = campaign->getNextMission( NULL );
	const MissionWords *words = first ? modMissionWords( first->m_mapName ) : NULL;
	return words ? words->title : UnicodeString::TheEmptyString;
}

UnicodeString modCampaignFullName( Campaign *campaign )
{
	UnicodeString name;
	name.format( u"%s %s", RoomModName( campaign->getMod() ).str(), modCampaignName( campaign ).str() );
	return name;
}

const Image *missionLoadPicture( const Campaign &campaign )
{
	static const char *const PICTURES[ ARRAY_SIZE( SIDES ) ] = { "MissionLoad_USA", "MissionLoad_China", "MissionLoad_GLA" };
	const size_t side = sidePlace( &campaign );
	if (side == ARRAY_SIZE( SIDES ))
		return NULL;
	AsciiString picture = PICTURES[ side ];
	if (campaign.getMod() >= 0)
		picture.format( "M%d~%s", campaign.getMod() + 1, PICTURES[ side ] );
	return TheMappedImageCollection->findImageByName( picture );
}
