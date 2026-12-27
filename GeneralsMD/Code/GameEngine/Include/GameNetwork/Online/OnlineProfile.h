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

// FILE: OnlineProfile.h //////////////////////////////////////////////////////////////////////////
// Desc:   Who a player is on the online service: his name and its change, his level, the battle pass, his
//         profile page and his clan.  Beside OnlineQueues.h, for the online screens.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_PROFILE_H_
#define _ONLINE_PROFILE_H_

#include "GameNetwork/Online/OnlineQueues.h"

/* An ask of one of the calls here: nothing sent for it yet, its answer awaited, the last answer kept, or
	 refused (or unanswered for ONLINE_HISTORY_TIMEOUT_MS). */
enum OnlineAsk { ONLINE_ASK_NONE, ONLINE_ASK_WAITING, ONLINE_ASK_READY, ONLINE_ASK_FAILED };

/* The player's own shown name, on a server whose welcome said names:1.  OnlineSetName sends name.set; the
	 answer comes once from OnlineTakeNameAnswer, an empty code for a name that was taken and else the server's
	 (badname, throttled, locked, busy, unavailable).  A name.ok nobody asked for (an admin's, a clan's tag)
	 changes the name the same way with no answer to take: TheGameSpyInfo->getLocalName() is the new one. */
Bool OnlineNamesAvailable( void );
void OnlineSetName( const UnicodeString &name );
Bool OnlineIsNameAsked( void );		///< name.set is out
Bool OnlineTakeNameAnswer( AsciiString &code );

/* Levels and the battle pass, on a server whose welcome said xp:1.  A player's level is on his card
	 (OnlinePlayerInfo::level, 0 for one nobody has said). */
Bool OnlineLevelsAvailable( void );

/* What the last match gave: xp{}, which follows the server's verdict on it.  why is empty when it counted in
	 full, else banned, abandoned, refused, noresult, short or cap. */
struct OnlineXp
{
	AsciiString match, why;
	Int gained, minutes, minutesXp, winXp, firstWinXp, rewardXp;
	Int levelBefore, intoBefore, level, into, need;
	Int season, passBefore, passIntoBefore, pass, passInto, passNeed;
	std::vector<Int> skins;		///< the skins it opened
	Int drop;									///< the skin it dropped, 0 for none

	OnlineXp() : drop( 0 ), gained( 0 ), minutes( 0 ), minutesXp( 0 ), winXp( 0 ), firstWinXp( 0 ), rewardXp( 0 ), levelBefore( 0 ), intoBefore( 0 ),
		level( 0 ), into( 0 ), need( 0 ), season( 0 ), passBefore( 0 ), passIntoBefore( 0 ), pass( 0 ), passInto( 0 ), passNeed( 0 ) {}
};
UnsignedInt OnlineGetXp( OnlineXp &out );		///< moves on with every one, 0 before the first this sign-in

/* The battle pass.  OnlineGetPass gives the last answer, moved on by every xp{} since, and asks for one where
	 there is none, so a page may simply read it. */
struct OnlinePass
{
	Int season, level, into, need, levels;
	Bool running;
	AsciiString name[ 2 ];				///< English, Turkish
	Int endsInSeconds, nextInSeconds;
	Int fifthXp, levelXp;				///< the profile XP a fifth level gives, and any other
	std::vector<Int> skinLevels, skinIds;

	OnlinePass() : season( 0 ), level( 0 ), into( 0 ), need( 0 ), levels( 0 ), running( FALSE ), endsInSeconds( 0 ), nextInSeconds( 0 ),
		fifthXp( 0 ), levelXp( 0 ) {}
};
OnlineAsk OnlineGetPass( OnlinePass &out );
void OnlineRequestPass( void );
UnsignedInt OnlineGetPassSerial( void );

/* A player's profile page, by account id.  OnlineRequestProfile asks; OnlineGetProfile gives the last answer,
	 kept while a new ask is out.  The numbers his card has too are on his card (OnlineGetPlayerInfo). */
struct OnlineProfileGame
{
	AsciiString mode, result, army;
	Real eloChange, eloAfter;		///< both 0 where nothing is rated
	Int age;
	AsciiString map, opponent, opponentArmy;		///< the last game's only
	Int seconds, unitsBuilt, unitsLost;					///< the same; the units -1 where no figures came
};
struct OnlineProfileArmy { AsciiString army; Int games, wins, streak; };
struct OnlineProfileMilestone { AsciiString kind; Int goal, have; };		///< kind wins, streak or armies; held at have >= goal
struct OnlineProfileMate { Int id; AsciiString nick; Int games, wins, age; };
struct OnlineProfileUnit { AsciiString unit; Int built, lost, games, wins; };
enum { ONLINE_CORNERS = 5, ONLINE_PROFILE_UNITS = 3 };		///< economy, army, fighting, siege, defence
struct OnlineProfile
{
	Int id;
	AsciiString nick;
	long long since;		///< Unix seconds
	std::vector<OnlineProfileGame> last, recent;
	std::vector<OnlineProfileArmy> armies;
	std::vector<OnlineProfileMilestone> milestones;
	std::vector<AsciiString> wonWith;
	AsciiString nextArmy;
	Int nextArmyGames;
	std::vector<OnlineProfileMate> mates;
	std::vector<Int> corners;			///< 0 to 100, none before cornerGamesMin games
	std::vector<Real> cornerValues;
	Int cornerGames, cornerGamesMin;
	Int passSeason, passLevel, passInto, passNeed;
	Bool passRunning;
	AsciiString passName[ 2 ];
	std::vector<Int> passSkins;
	Int passNextSkin, passNextSkinLevel;
	std::vector<OnlineProfileUnit> units;
	AsciiString stage;						///< the unit on his stage, empty for none

	OnlineProfile() : id( 0 ), since( 0 ), nextArmyGames( 0 ), cornerGames( 0 ), cornerGamesMin( 0 ), passSeason( 0 ), passLevel( 0 ),
		passInto( 0 ), passNeed( 0 ), passRunning( FALSE ), passNextSkin( 0 ), passNextSkinLevel( 0 ) {}
};
void OnlineRequestProfile( Int id );
OnlineAsk OnlineGetProfile( Int id, OnlineProfile &out );
UnsignedInt OnlineGetProfileSerial( Int id );
/* The units his own page shows to others, at most ONLINE_PROFILE_UNITS with the one on his stage among them
	 (units.set).  Nothing goes out while they are what the server was told last. */
void OnlineTellUnits( const std::vector<OnlineProfileUnit> &units, const AsciiString &stage );

/* Clans, on a server whose welcome said clan:1.  OnlineGetClan is the player's own as the server last told it,
	 or what he has without one (id 0: the invitations to him, and the wait before he may found one).  Its serial is
	 0 before the first word.  OnlineGetClanOf is another player's, asked for by OnlineRequestClanOf. */
enum OnlineClanRole { ONLINE_CLAN_MEMBER, ONLINE_CLAN_OFFICER, ONLINE_CLAN_LEADER };
struct OnlineClanMember
{
	Int id;
	AsciiString nick;
	Int role, level, elo;
	long long joined;				///< Unix seconds
	OnlinePresence presence;
	Int seenSeconds;				///< since he was last here, -1 while he is or where nobody said
};
struct OnlineClanInvitation { Int clan; AsciiString name, tag, by; Int elo, leftSeconds, members, online; };		///< to us
struct OnlineClanGuest { Int id; AsciiString nick, by; Int leftSeconds; };		///< one the clan asked in
struct OnlineClan
{
	Int id;
	AsciiString name, tag;
	long long founded;
	Int elo, mostMembers;
	Int heir;								///< who leads when the leader leaves, 0 for nobody
	Int renameWait, retagWait, foundWait;		///< seconds
	std::vector<OnlineClanMember> members;	///< the leader first, as the server lists them
	std::vector<OnlineClanInvitation> invitations;
	std::vector<OnlineClanGuest> guests;		///< for its officers and its leader

	OnlineClan() : id( 0 ), founded( 0 ), elo( 0 ), mostMembers( 0 ), heir( 0 ), renameWait( 0 ), retagWait( 0 ), foundWait( 0 ) {}
};
Bool OnlineClansAvailable( void );
UnsignedInt OnlineGetClan( OnlineClan &out );
UnsignedInt OnlineGetClanSerial( void );
void OnlineRequestClanOf( Int player );
OnlineAsk OnlineGetClanOf( Int player, OnlineClan &out );
UnsignedInt OnlineGetClanOfSerial( Int player );

enum OnlineClanDeed
{
	ONLINE_CLAN_DISBAND,
	ONLINE_CLAN_LEAVE,
	ONLINE_CLAN_REMOVE,				///< id: the member
	ONLINE_CLAN_PROMOTE,
	ONLINE_CLAN_DEMOTE,
	ONLINE_CLAN_LEAD,					///< hands the clan over
	ONLINE_CLAN_INVITE,				///< id: the player
	ONLINE_CLAN_UNINVITE,
	ONLINE_CLAN_ACCEPT,				///< id: the clan that asked
	ONLINE_CLAN_DECLINE,
};
void OnlineDoClan( OnlineClanDeed deed, Int id = 0 );
void OnlineInviteToClan( const UnicodeString &nick );
void OnlineFoundClan( const UnicodeString &name, const UnicodeString &tag );
void OnlineEditClan( const UnicodeString &name, const UnicodeString &tag );		///< an empty one stays as it is
Bool OnlineIsClanAsked( void );		///< one of these is out
/* Its answer, once: the message it answers ("clan.found") and the server's code, empty for one that was done. */
Bool OnlineTakeClanAnswer( AsciiString &what, AsciiString &code );
/* Whether a tag is free, asked as it is typed: OnlineAskClanTag sends clan.tag for a new one, and
	 OnlineGetClanTag reads READY for free and FAILED for taken (or not a tag), for that tag alone. */
void OnlineAskClanTag( const UnicodeString &tag );
OnlineAsk OnlineGetClanTag( const UnicodeString &tag );
/* The clan's chat, as the party's (OnlineSayToParty, OnlineGetPartyChat). */
void OnlineSayToClan( const UnicodeString &text );
UnsignedInt OnlineGetClanChat( UnsignedInt heard, std::vector<OnlinePartyLine> &out );

#endif // _ONLINE_PROFILE_H_
