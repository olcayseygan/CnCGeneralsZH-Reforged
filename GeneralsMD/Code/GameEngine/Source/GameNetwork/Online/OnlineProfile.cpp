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

// FILE: OnlineProfile.cpp ////////////////////////////////////////////////////////////////////////
// Desc:   Names with tags, levels, the battle pass, the profile page and clans as the server words them
//         (OnlineProfile.h).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameNetwork/GameSpy/GameResultsThread.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PingThread.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/Online/OnlineProfile.h"
#include "GameNetwork/Online/OnlineSession.h"

//-------------------------------------------------------------------------------------------------
// The shown name, "[IRON] Kim Lee#0a0": a clan's tag, the name, and the account's id in hex.
//-------------------------------------------------------------------------------------------------

/// where the "#0a0" that ends a shown name starts, or npos for a plain username
static size_t tagStart( const std::string &nick )
{
	enum { TAG_DIGITS_LEAST = 3 };
	const size_t hash = nick.find_last_of( '#' );
	if (hash == std::string::npos || nick.size() - hash - 1 < TAG_DIGITS_LEAST)
		return std::string::npos;
	return nick.find_first_not_of( "0123456789abcdefABCDEF", hash + 1 ) == std::string::npos ? hash : std::string::npos;
}

std::string OnlineNickKey( const std::string &nick )
{
	const size_t tag = tagStart( nick );
	std::string key = tag == std::string::npos ? nick : nick.substr( tag );
	for (size_t i = 0; i < key.size(); ++i)
		if (key[i] >= 'A' && key[i] <= 'Z')
			key[i] = (char)(key[i] - 'A' + 'a');
	return key;
}

UnicodeString OnlineNickText( const AsciiString &nick )
{
	return UnicodeString( MultiByteToWideCharSingleLine( nick.str() ).c_str() );
}

AsciiString OnlineNickBytes( const UnicodeString &name )
{
	return AsciiString( WideCharStringToMultiByte( name.str() ).c_str() );
}

Bool OnlineIsSameNick( const AsciiString &a, const AsciiString &b )
{
	return OnlineNickKey( a.str() ) == OnlineNickKey( b.str() );
}

UnicodeString OnlineNickFormat( const UnicodeString &format )
{
	WideCharString words = format.str();
	for (size_t at = words.find( u"%hs" ); at != WideCharString::npos; at = words.find( u"%hs", at ))
		words[ at + 1 ] = (WideChar)'l';
	return UnicodeString( words.c_str() );
}

void OnlineCopyText( char *out, size_t size, const char *text )
{
	size_t length = strlen( text );
	if (length >= size)
	{
		length = size - 1;
		while (length > 0 && ( text[ length ] & 0xC0 ) == 0x80)		// inside a character: back to its first byte
			--length;
	}
	memcpy( out, text, length );
	out[ length ] = 0;
}

OnlineNickParts OnlineSplitNick( const AsciiString &nick )
{
	enum { CLAN_ROOM = 7 };		// "[IRON] "
	OnlineNickParts parts;
	std::string name = nick.str();
	const size_t tag = tagStart( name );
	if (tag != std::string::npos)
	{
		parts.tag = UnicodeString( MultiByteToWideCharSingleLine( name.c_str() + tag ).c_str() );
		name.resize( tag );
		if (name.size() > CLAN_ROOM && name[ 0 ] == '[' && name[ CLAN_ROOM - 2 ] == ']' && name[ CLAN_ROOM - 1 ] == ' ')
		{
			parts.clan = UnicodeString( MultiByteToWideCharSingleLine( name.substr( 0, CLAN_ROOM - 1 ).c_str() ).c_str() );
			name.erase( 0, CLAN_ROOM );
		}
	}
	parts.name = UnicodeString( MultiByteToWideCharSingleLine( name.c_str() ).c_str() );
	return parts;
}

Bool OnlineNamesAvailable( void )
{
	const OnlineSession &s = OnlineSession::get();
	return s.authed && s.namesOn;
}

void OnlineSetName( const UnicodeString &name )
{
	OnlineSession &s = OnlineSession::get();
	if (!OnlineNamesAvailable() || s.nameAsked)
		return;
	s.nameAsked = TRUE;
	s.nameAnswered = FALSE;
	OnlineMessage m;
	m.setString( "t", "name.set" ).setString( "name", WideCharStringToMultiByte( name.str() ) );
	s.send( m );
}

Bool OnlineIsNameAsked( void )
{
	return OnlineSession::get().nameAsked;
}

Bool OnlineTakeNameAnswer( AsciiString &code )
{
	OnlineSession &s = OnlineSession::get();
	if (!s.nameAnswered)
		return FALSE;
	s.nameAnswered = FALSE;
	code = s.nameRefusal.c_str();
	return TRUE;
}

/// name.ok, or an error{for:name.set}
void OnlineSession::nameAnswer( const std::string &code )
{
	if (!nameAsked)
		return;
	nameAsked = FALSE;
	nameAnswered = TRUE;
	nameRefusal = code;
}

/* A new name for the account signed in: everything that kept the old one says the new one from here.  His card
	 stays where it is, under his tag. */
void OnlineSession::renamed( const std::string &shown )
{
	DEBUG_LOG(("ONLINE NAME %s -> %s\n", nick.c_str(), shown.c_str()));
	nick = shown;
	nicksById[ id ] = shown;
	++cardSerial;
	cards[ OnlineNickKey( nick ) ].serial = cardSerial;
	const std::map<long long, OnlineHistoryEntry>::iterator page = profiles.find( id );
	if (page != profiles.end() && page->second.reply.size() > 0)
	{
		page->second.reply.setString( "nick", shown );
		page->second.serial = ++profileSerial;
	}
	if (TheGameSpyInfo)
	{
		TheGameSpyInfo->setLocalName( shown.c_str() );
		TheGameSpyInfo->setLocalBaseName( shown.c_str() );
	}
}

//-------------------------------------------------------------------------------------------------
// Answers kept by what was asked, as OnlineRequestHistory's are.
//-------------------------------------------------------------------------------------------------

/// FALSE while one is out, which its answer, its error or its timeout ends
static Bool startAsk( OnlineHistoryEntry &entry, UnsignedInt &serial )
{
	const long long now = OnlineNowMs();
	if (entry.askedMs && now - entry.askedMs <= ONLINE_HISTORY_TIMEOUT_MS)
		return FALSE;
	entry.state = ONLINE_LADDER_WAITING;
	entry.askedMs = now;
	entry.serial = ++serial;
	return TRUE;
}

static void endAsk( OnlineHistoryEntry &entry, UnsignedInt &serial, const OnlineMessage *reply )
{
	entry.state = reply ? ONLINE_LADDER_READY : ONLINE_LADDER_FAILED;
	entry.askedMs = 0;
	entry.serial = ++serial;
	if (reply)
		entry.reply = *reply;
}

/// the last answer stays READY while it is asked for again, or after that ask failed
static OnlineAsk askState( const OnlineHistoryEntry &entry )
{
	if (entry.reply.size() > 0)
		return ONLINE_ASK_READY;
	if (entry.askedMs == 0)
		return entry.serial == 0 ? ONLINE_ASK_NONE : ONLINE_ASK_FAILED;
	return OnlineNowMs() - entry.askedMs > ONLINE_HISTORY_TIMEOUT_MS ? ONLINE_ASK_FAILED : ONLINE_ASK_WAITING;
}

static const OnlineHistoryEntry &entryOf( const std::map<long long, OnlineHistoryEntry> &entries, Int id )
{
	static const OnlineHistoryEntry NONE;
	const std::map<long long, OnlineHistoryEntry>::const_iterator it = entries.find( id );
	return it == entries.end() ? NONE : it->second;
}

static void askOf( std::map<long long, OnlineHistoryEntry> &entries, const char *what, Int id )
{
	OnlineSession &s = OnlineSession::get();
	if (id <= 0 || !startAsk( entries[ id ], s.profileSerial ))
		return;
	OnlineMessage m;
	m.setString( "t", what ).setInt( "id", id );
	s.send( m );
}

static std::vector<Int> wholeNumbers( const OnlineMessage &m, const char *key )
{
	const std::vector<long long> got = m.getInts( key );
	return std::vector<Int>( got.begin(), got.end() );
}

static AsciiString words( const OnlineMessage &m, const char *key )
{
	return AsciiString( m.getString( key ).c_str() );
}

//-------------------------------------------------------------------------------------------------
// Levels and the pass.
//-------------------------------------------------------------------------------------------------

Bool OnlineLevelsAvailable( void )
{
	const OnlineSession &s = OnlineSession::get();
	return s.authed && s.xpOn;
}

UnsignedInt OnlineGetXp( OnlineXp &out )
{
	const OnlineSession &s = OnlineSession::get();
	const OnlineMessage &m = s.xp;
	out = OnlineXp();
	out.match = words( m, "match" );
	out.why = words( m, "why" );
	out.gained = (Int)m.getInt( "gained" );
	out.minutes = (Int)m.getInt( "minutes" );
	out.minutesXp = (Int)m.getInt( "minutesXp" );
	out.winXp = (Int)m.getInt( "winXp" );
	out.firstWinXp = (Int)m.getInt( "firstWinXp" );
	out.rewardXp = (Int)m.getInt( "rewardXp" );
	out.levelBefore = (Int)m.getInt( "levelBefore" );
	out.intoBefore = (Int)m.getInt( "xpIntoBefore" );
	out.level = (Int)m.getInt( "level" );
	out.into = (Int)m.getInt( "xpInto" );
	out.need = (Int)m.getInt( "xpNeed" );
	out.season = (Int)m.getInt( "season" );
	out.passBefore = (Int)m.getInt( "passBefore" );
	out.passIntoBefore = (Int)m.getInt( "passIntoBefore" );
	out.pass = (Int)m.getInt( "pass" );
	out.passInto = (Int)m.getInt( "passInto" );
	out.passNeed = (Int)m.getInt( "passNeed" );
	out.skins = wholeNumbers( m, "skins" );
	out.drop = (Int)m.getInt( "drop" );
	return s.xpSerial;
}

/// xp{}: the card's level and the pass as this match left them
void OnlineSession::noteXp( const OnlineMessage &m )
{
	xp = m;
	++xpSerial;
	OnlineCard &card = cards[ OnlineNickKey( nick ) ];
	card.level = (Int)m.getInt( "level" );
	card.levelInto = (Int)m.getInt( "xpInto" );
	card.levelNeed = (Int)m.getInt( "xpNeed" );
	card.serial = ++cardSerial;
	if (pass.reply.size() > 0 && pass.reply.getInt( "season" ) == m.getInt( "season" ))
	{
		pass.reply.setInt( "level", m.getInt( "pass" ) ).setInt( "into", m.getInt( "passInto" ) ).setInt( "need", m.getInt( "passNeed" ) );
		pass.serial = ++profileSerial;
	}
	if (!m.getInts( "skins" ).empty() || m.getInt( "drop" ) > 0)
		OnlineRequestSkins();
	DEBUG_LOG(("ONLINE XP match=%s gained=%lld level=%lld pass=%lld skins=%d drop=%lld why=%s\n", m.getString( "match" ).c_str(),
		m.getInt( "gained" ), m.getInt( "level" ), m.getInt( "pass" ), (Int)m.getInts( "skins" ).size(), m.getInt( "drop" ),
		m.getString( "why" ).c_str()));
}

void OnlineRequestPass( void )
{
	OnlineSession &s = OnlineSession::get();
	if (!OnlineLevelsAvailable() || !startAsk( s.pass, s.profileSerial ))
		return;
	OnlineMessage m;
	m.setString( "t", "pass.get" );
	s.send( m );
}

OnlineAsk OnlineGetPass( OnlinePass &out )
{
	const OnlineSession &s = OnlineSession::get();
	if (askState( s.pass ) == ONLINE_ASK_NONE)
		OnlineRequestPass();
	const OnlineMessage &m = s.pass.reply;
	out = OnlinePass();
	out.season = (Int)m.getInt( "season" );
	out.running = m.getInt( "running" ) != 0;
	out.name[ 0 ] = words( m, "nameEn" );
	out.name[ 1 ] = words( m, "nameTr" );
	out.endsInSeconds = (Int)m.getInt( "left" );
	out.nextInSeconds = (Int)m.getInt( "nextIn" );
	out.level = (Int)m.getInt( "level" );
	out.into = (Int)m.getInt( "into" );
	out.need = (Int)m.getInt( "need" );
	out.levels = (Int)m.getInt( "levels" );
	out.fifthXp = (Int)m.getInt( "fifthXp" );
	out.levelXp = (Int)m.getInt( "levelXp" );
	out.skinLevels = wholeNumbers( m, "skinLevels" );
	out.skinIds = wholeNumbers( m, "skinIds" );
	return askState( s.pass );
}

UnsignedInt OnlineGetPassSerial( void )
{
	return OnlineSession::get().pass.serial;
}

//-------------------------------------------------------------------------------------------------
// The profile page.
//-------------------------------------------------------------------------------------------------

void OnlineRequestProfile( Int id )
{
	if (OnlineLevelsAvailable())
		askOf( OnlineSession::get().profiles, "profile.get", id );
}

UnsignedInt OnlineGetProfileSerial( Int id )
{
	return entryOf( OnlineSession::get().profiles, id ).serial;
}

static std::vector<OnlineProfileGame> profileGames( const OnlineMessage &m, const char *key )
{
	std::vector<OnlineProfileGame> games;
	const std::vector<OnlineMessage> rows = m.getObjects( key );
	for (size_t i = 0; i < rows.size(); ++i)
	{
		const OnlineMessage &row = rows[ i ];
		OnlineProfileGame game;
		game.mode = words( row, "mode" );
		game.result = words( row, "result" );
		game.army = words( row, "army" );
		game.eloChange = (Real)row.getNumber( "eloChange" );
		game.eloAfter = (Real)row.getNumber( "eloAfter" );
		game.age = (Int)row.getInt( "age" );
		game.map = words( row, "map" );
		game.opponent = words( row, "opponent" );
		game.opponentArmy = words( row, "opponentArmy" );
		game.seconds = (Int)row.getInt( "seconds" );
		game.unitsBuilt = (Int)row.getInt( "unitsBuilt", -1 );
		game.unitsLost = (Int)row.getInt( "unitsLost", -1 );
		games.push_back( game );
	}
	return games;
}

OnlineAsk OnlineGetProfile( Int id, OnlineProfile &out )
{
	const OnlineHistoryEntry &entry = entryOf( OnlineSession::get().profiles, id );
	const OnlineMessage &m = entry.reply;
	out = OnlineProfile();
	out.id = id;
	out.nick = words( m, "nick" );
	out.since = m.getInt( "since" );
	out.last = profileGames( m, "last" );
	out.recent = profileGames( m, "recent" );

	std::vector<OnlineMessage> rows = m.getObjects( "armies" );
	for (size_t i = 0; i < rows.size(); ++i)
	{
		OnlineProfileArmy army = { words( rows[ i ], "army" ), (Int)rows[ i ].getInt( "games" ), (Int)rows[ i ].getInt( "wins" ),
			(Int)rows[ i ].getInt( "streak" ) };
		out.armies.push_back( army );
	}
	rows = m.getObjects( "milestones" );
	for (size_t i = 0; i < rows.size(); ++i)
	{
		OnlineProfileMilestone milestone = { words( rows[ i ], "kind" ), (Int)rows[ i ].getInt( "goal" ), (Int)rows[ i ].getInt( "have" ) };
		out.milestones.push_back( milestone );
	}
	rows = m.getObjects( "mates" );
	for (size_t i = 0; i < rows.size(); ++i)
	{
		OnlineProfileMate mate = { (Int)rows[ i ].getInt( "id" ), words( rows[ i ], "nick" ), (Int)rows[ i ].getInt( "games" ),
			(Int)rows[ i ].getInt( "wins" ), (Int)rows[ i ].getInt( "age" ) };
		out.mates.push_back( mate );
	}
	rows = m.getObjects( "units" );
	for (size_t i = 0; i < rows.size(); ++i)
	{
		OnlineProfileUnit unit = { words( rows[ i ], "unit" ), (Int)rows[ i ].getInt( "built" ), (Int)rows[ i ].getInt( "lost" ),
			(Int)rows[ i ].getInt( "games" ), (Int)rows[ i ].getInt( "wins" ) };
		out.units.push_back( unit );
	}
	const std::vector<std::string> wonWith = m.getStrings( "wonWith" );
	for (size_t i = 0; i < wonWith.size(); ++i)
		out.wonWith.push_back( wonWith[ i ].c_str() );
	out.nextArmy = words( m, "nextArmy" );
	out.nextArmyGames = (Int)m.getInt( "nextArmyGames" );

	out.corners = wholeNumbers( m, "corners" );
	const OnlineValue *values = m.find( "cornerValues" );
	for (size_t i = 0; values != NULL && i < values->items.size(); ++i)
		out.cornerValues.push_back( (Real)atof( values->items[ i ].text.c_str() ) );
	if (out.corners.size() != ONLINE_CORNERS || out.cornerValues.size() != ONLINE_CORNERS)
	{
		out.corners.clear();
		out.cornerValues.clear();
	}
	out.cornerGames = (Int)m.getInt( "cornerGames" );
	out.cornerGamesMin = (Int)m.getInt( "cornerGamesMin" );

	out.passSeason = (Int)m.getInt( "passSeason" );
	out.passRunning = m.getInt( "passRunning" ) != 0;
	out.passName[ 0 ] = words( m, "passNameEn" );
	out.passName[ 1 ] = words( m, "passNameTr" );
	out.passLevel = (Int)m.getInt( "passLevel" );
	out.passInto = (Int)m.getInt( "passInto" );
	out.passNeed = (Int)m.getInt( "passNeed" );
	out.passSkins = wholeNumbers( m, "passSkins" );
	out.passNextSkin = (Int)m.getInt( "passNextSkin" );
	out.passNextSkinLevel = (Int)m.getInt( "passNextSkinLevel" );
	out.stage = words( m, "stage" );
	return askState( entry );
}

/// letters, digits and '_', 64 at most: the names of units the server takes, and refuses the whole line for another
static Bool isUnitOnTheWire( const AsciiString &unit )
{
	enum { UNIT_NAME_MOST = 64 };
	Bool plain = unit.getLength() > 0 && unit.getLength() <= UNIT_NAME_MOST;
	for (Int i = 0; i < unit.getLength() && plain; ++i)
		plain = isalnum( (unsigned char)unit.getCharAt( i ) ) || unit.getCharAt( i ) == '_';
	return plain;
}

void OnlineTellUnits( const std::vector<OnlineProfileUnit> &units, const AsciiString &stage )
{
	OnlineSession &s = OnlineSession::get();
	if (!OnlineLevelsAvailable())
		return;
	std::vector<OnlineMessage> rows;
	for (size_t i = 0; i < units.size() && rows.size() < ONLINE_PROFILE_UNITS; ++i)
		if (isUnitOnTheWire( units[ i ].unit ))
			rows.push_back( OnlineMessage().setString( "unit", units[ i ].unit.str() ).setInt( "built", units[ i ].built )
				.setInt( "lost", units[ i ].lost ).setInt( "games", units[ i ].games ).setInt( "wins", units[ i ].wins ) );
	OnlineMessage m;
	m.setString( "t", "units.set" ).setObjects( "units", rows ).setString( "stage", isUnitOnTheWire( stage ) ? stage.str() : "" );
	std::string line;
	if (rows.empty() || !m.toLine( line ) || line == s.unitsTold)
		return;
	s.unitsTold = line;
	s.send( m );
}

//-------------------------------------------------------------------------------------------------
// Clans.
//-------------------------------------------------------------------------------------------------

Bool OnlineClansAvailable( void )
{
	const OnlineSession &s = OnlineSession::get();
	return s.authed && s.clanOn;
}

static OnlinePresence clanPresence( const std::string &at )
{
	return at == "match" ? ONLINE_PRESENCE_MATCH : at == "room" ? ONLINE_PRESENCE_ROOM
		: at == "online" ? ONLINE_PRESENCE_ONLINE : ONLINE_PRESENCE_OFFLINE;
}

/// clan{} and clan.of{} alike; at overrides what a member's row said, for where he went since
static void readClan( const OnlineMessage &m, const std::map<long long, std::string> &at, OnlineClan &out )
{
	out = OnlineClan();
	out.id = (Int)m.getInt( "clan" );
	out.name = words( m, "name" );
	out.tag = words( m, "tag" );
	out.founded = m.getInt( "founded" );
	out.elo = (Int)m.getInt( "elo" );
	out.mostMembers = (Int)m.getInt( "max" );
	out.heir = (Int)m.getInt( "heir" );
	out.renameWait = (Int)m.getInt( "renameWait" );
	out.retagWait = (Int)m.getInt( "retagWait" );
	out.foundWait = (Int)m.getInt( "foundWait" );
	std::vector<OnlineMessage> rows = m.getObjects( "members" );
	for (size_t i = 0; i < rows.size(); ++i)
	{
		OnlineClanMember member;
		member.id = (Int)rows[ i ].getInt( "id" );
		member.nick = words( rows[ i ], "nick" );
		member.role = (Int)rows[ i ].getInt( "role" );
		member.level = (Int)rows[ i ].getInt( "level" );
		member.elo = (Int)rows[ i ].getInt( "elo" );
		member.joined = rows[ i ].getInt( "joined" );
		const std::map<long long, std::string>::const_iterator moved = at.find( member.id );
		member.presence = clanPresence( moved == at.end() ? rows[ i ].getString( "at" ) : moved->second );
		member.seenSeconds = moved == at.end() ? (Int)rows[ i ].getInt( "seen", -1 ) : member.presence == ONLINE_PRESENCE_OFFLINE ? 0 : -1;
		out.members.push_back( member );
	}
	rows = m.getObjects( "invites" );
	for (size_t i = 0; i < rows.size(); ++i)
	{
		OnlineClanInvitation invitation = { (Int)rows[ i ].getInt( "clan" ), words( rows[ i ], "name" ), words( rows[ i ], "tag" ),
			words( rows[ i ], "by" ), (Int)rows[ i ].getInt( "elo" ), (Int)rows[ i ].getInt( "left" ), (Int)rows[ i ].getInt( "members" ),
			(Int)rows[ i ].getInt( "online" ) };
		out.invitations.push_back( invitation );
	}
}

UnsignedInt OnlineGetClan( OnlineClan &out )
{
	const OnlineSession &s = OnlineSession::get();
	readClan( s.clan, s.clanAt, out );
	const std::vector<OnlineMessage> rows = s.clanOut.getObjects( "rows" );
	for (size_t i = 0; i < rows.size(); ++i)
	{
		OnlineClanGuest guest = { (Int)rows[ i ].getInt( "id" ), words( rows[ i ], "nick" ), words( rows[ i ], "by" ), (Int)rows[ i ].getInt( "left" ) };
		out.guests.push_back( guest );
	}
	return s.clanSerial;
}

UnsignedInt OnlineGetClanSerial( void )
{
	return OnlineSession::get().clanSerial;
}

void OnlineRequestClanOf( Int player )
{
	if (OnlineClansAvailable())
		askOf( OnlineSession::get().clansOf, "clan.get", player );
}

OnlineAsk OnlineGetClanOf( Int player, OnlineClan &out )
{
	const OnlineHistoryEntry &entry = entryOf( OnlineSession::get().clansOf, player );
	readClan( entry.reply, std::map<long long, std::string>(), out );
	return askState( entry );
}

UnsignedInt OnlineGetClanOfSerial( Int player )
{
	return entryOf( OnlineSession::get().clansOf, player ).serial;
}

/// one change of the clan at a time: its answer is the clan{} or clan.out{} that follows, or an error{for}
static void askClan( OnlineMessage &m )
{
	OnlineSession &s = OnlineSession::get();
	if (!OnlineClansAvailable() || !s.clanAsked.empty())
		return;
	s.clanAsked = m.type();
	s.clanAskedMs = OnlineNowMs();
	s.clanAnswered.clear();
	s.send( m );
}

void OnlineDoClan( OnlineClanDeed deed, Int id )
{
	OnlineMessage m;
	switch (deed)
	{
		case ONLINE_CLAN_DISBAND:		m.setString( "t", "clan.disband" ); break;
		case ONLINE_CLAN_LEAVE:			m.setString( "t", "clan.leave" ); break;
		case ONLINE_CLAN_REMOVE:		m.setString( "t", "clan.remove" ).setInt( "id", id ); break;
		case ONLINE_CLAN_PROMOTE:		m.setString( "t", "clan.role" ).setInt( "id", id ).setInt( "role", ONLINE_CLAN_OFFICER ); break;
		case ONLINE_CLAN_DEMOTE:		m.setString( "t", "clan.role" ).setInt( "id", id ).setInt( "role", ONLINE_CLAN_MEMBER ); break;
		case ONLINE_CLAN_LEAD:			m.setString( "t", "clan.lead" ).setInt( "id", id ); break;
		case ONLINE_CLAN_INVITE:		m.setString( "t", "clan.invite" ).setInt( "id", id ); break;
		case ONLINE_CLAN_UNINVITE:	m.setString( "t", "clan.uninvite" ).setInt( "id", id ); break;
		case ONLINE_CLAN_ACCEPT:		m.setString( "t", "clan.answer" ).setInt( "clan", id ).setBool( "ok", true ); break;
		case ONLINE_CLAN_DECLINE:		m.setString( "t", "clan.answer" ).setInt( "clan", id ).setBool( "ok", false ); break;
	}
	askClan( m );
}

void OnlineInviteToClan( const UnicodeString &nick )
{
	OnlineMessage m;
	m.setString( "t", "clan.invite" ).setString( "nick", WideCharStringToMultiByte( nick.str() ) );
	askClan( m );
}

void OnlineFoundClan( const UnicodeString &name, const UnicodeString &tag )
{
	OnlineMessage m;
	m.setString( "t", "clan.found" ).setString( "name", WideCharStringToMultiByte( name.str() ) ).setString( "tag", WideCharStringToMultiByte( tag.str() ) );
	askClan( m );
}

void OnlineEditClan( const UnicodeString &name, const UnicodeString &tag )
{
	OnlineMessage m;
	m.setString( "t", "clan.edit" );
	if (!name.isEmpty())
		m.setString( "name", WideCharStringToMultiByte( name.str() ) );
	if (!tag.isEmpty())
		m.setString( "tag", WideCharStringToMultiByte( tag.str() ) );
	askClan( m );
}

Bool OnlineIsClanAsked( void )
{
	OnlineSession &s = OnlineSession::get();
	if (!s.clanAsked.empty() && OnlineNowMs() - s.clanAskedMs > ONLINE_HISTORY_TIMEOUT_MS)
		s.clanAnswer( "unavailable" );
	return !s.clanAsked.empty();
}

Bool OnlineTakeClanAnswer( AsciiString &what, AsciiString &code )
{
	OnlineSession &s = OnlineSession::get();
	if (OnlineIsClanAsked() || s.clanAnswered.empty())
		return FALSE;
	what = s.clanAnswered.c_str();
	code = s.clanRefusal.c_str();
	s.clanAnswered.clear();
	return TRUE;
}

void OnlineSession::clanAnswer( const std::string &code )
{
	if (clanAsked.empty())
		return;
	clanAnswered = clanAsked;
	clanRefusal = code;
	clanAsked.clear();
}

void OnlineAskClanTag( const UnicodeString &tag )
{
	OnlineSession &s = OnlineSession::get();
	const std::string typed = WideCharStringToMultiByte( tag.str() );
	if (!OnlineClansAvailable() || typed == s.tagAsked)
		return;
	s.tagAsked = typed;
	s.tagState = ONLINE_ASK_WAITING;
	OnlineMessage m;
	m.setString( "t", "clan.tag" ).setString( "tag", typed );
	s.send( m );
}

OnlineAsk OnlineGetClanTag( const UnicodeString &tag )
{
	const OnlineSession &s = OnlineSession::get();
	return WideCharStringToMultiByte( tag.str() ) == s.tagAsked ? (OnlineAsk)s.tagState : ONLINE_ASK_NONE;
}

void OnlineSayToClan( const UnicodeString &text )
{
	OnlineSession &s = OnlineSession::get();
	if (!OnlineClansAvailable() || s.clan.getInt( "clan" ) == 0 || text.isEmpty())
		return;
	OnlineMessage m;
	m.setString( "t", "clan.chat" ).setString( "text", WideCharStringToMultiByte( text.str() ) );
	s.send( m );
}

UnsignedInt OnlineGetClanChat( UnsignedInt heard, std::vector<OnlinePartyLine> &out )
{
	const OnlineSession &s = OnlineSession::get();
	const size_t fresh = min( (size_t)( s.clanLinesSaid - heard ), s.clanLines.size() );
	out.assign( s.clanLines.end() - fresh, s.clanLines.end() );
	return s.clanLinesSaid;
}

//-------------------------------------------------------------------------------------------------
// The server's lines.
//-------------------------------------------------------------------------------------------------

Bool OnlineSession::profileLine( const OnlineMessage &m )
{
	const std::string t = m.type();
	if (t == "name.ok")
	{
		renamed( m.getString( "nick" ) );
		nameAnswer( "" );
	}
	else if (t == "xp")
	{
		noteXp( m );
	}
	else if (t == "pass")
	{
		endAsk( pass, profileSerial, &m );
	}
	else if (t == "profile")
	{
		noteCard( m );
		endAsk( profiles[ m.getInt( "id" ) ], profileSerial, &m );
	}
	else if (t == "clan")
	{
		if (m.getInt( "clan" ) != clan.getInt( "clan" ))
		{
			clanOut.clear();
			clanLines.clear();
		}
		clan = m;
		clanAt.clear();
		++clanSerial;
		clanAnswer( "" );
		DEBUG_LOG(("ONLINE CLAN id=%lld tag=%s members=%d invites=%d\n", m.getInt( "clan" ), m.getString( "tag" ).c_str(),
			(Int)m.getObjects( "members" ).size(), (Int)m.getObjects( "invites" ).size()));
	}
	else if (t == "clan.out")
	{
		clanOut = m;
		++clanSerial;
		clanAnswer( "" );
		DEBUG_LOG(("ONLINE CLAN invited=%d\n", (Int)m.getObjects( "rows" ).size()));
	}
	else if (t == "clan.at")
	{
		clanAt[ m.getInt( "id" ) ] = m.getString( "at" );
		++clanSerial;
	}
	else if (t == "clan.of")
	{
		endAsk( clansOf[ m.getInt( "id" ) ], profileSerial, &m );
	}
	else if (t == "clan.tag")
	{
		if (m.getString( "tag" ) == tagAsked)
			tagState = m.getBool( "free" ) ? ONLINE_ASK_READY : ONLINE_ASK_FAILED;
	}
	else if (t == "clan.chat")
	{
		OnlineMessage from;
		m.getObject( "from", from );
		OnlinePartyLine line;
		line.from = (Int)from.getInt( "id" );
		line.nick = words( from, "nick" );
		line.text = MultiByteToWideCharSingleLine( m.getString( "text" ).c_str() ).c_str();
		if (clanLines.size() == PARTY_LINES_KEPT)
			clanLines.erase( clanLines.begin() );
		clanLines.push_back( line );
		++clanLinesSaid;
	}
	else
		return FALSE;
	return TRUE;
}

Bool OnlineSession::profileRefused( const OnlineMessage &m )
{
	const std::string what = m.getString( "for" ), code = m.getString( "code" );
	if (what == "name.set")
		nameAnswer( code );
	else if (what == "pass.get")
		endAsk( pass, profileSerial, NULL );
	else if (what == "profile.get")
		endAsk( profiles[ m.getInt( "id", id ) ], profileSerial, NULL );
	else if (what == "units.set")
		unitsTold.clear();		// told again with the next match or the next look at the hub
	else if (what == "clan.get")
		endAsk( clansOf[ m.getInt( "id", id ) ], profileSerial, NULL );
	else if (what == "clan.tag")
	{
		if (m.getString( "tag" ) == tagAsked)
			tagState = ONLINE_ASK_FAILED;
	}
	else if (what.compare( 0, 5, "clan." ) == 0)
	{
		if (what == clanAsked)
			clanAnswer( code.empty() ? "unavailable" : code );
	}
	else
		return FALSE;
	return TRUE;
}

void OnlineSession::forgetProfile()
{
	nameAsked = nameAnswered = FALSE;
	nameRefusal.clear();
	xp.clear();
	xpSerial = 0;
	pass = OnlineHistoryEntry();
	profiles.clear();
	clansOf.clear();
	unitsTold.clear();
	clan.clear();
	clanOut.clear();
	clanAt.clear();
	clanSerial = 0;
	clanAsked.clear();
	clanAnswered.clear();
	clanRefusal.clear();
	clanAskedMs = 0;
	tagAsked.clear();
	tagState = ONLINE_ASK_NONE;
	clanLines.clear();
}
