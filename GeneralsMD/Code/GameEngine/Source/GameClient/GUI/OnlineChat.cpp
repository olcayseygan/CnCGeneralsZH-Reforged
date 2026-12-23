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

// FILE: OnlineChat.cpp ///////////////////////////////////////////////////////////////////////////
//
// The chat line and its panel on the online pages.  See OnlineChat.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <vector>

#include "Lib/WideCharFns.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/LanguageFilter.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineChat.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlineRoom.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/GameSpy/GSConfig.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/Online/OnlineProfile.h"

static UnicodeString fromServer( const AsciiString &text )
{
	return UnicodeString( MultiByteToWideCharSingleLine( text.str() ).c_str() );
}

//-------------------------------------------------------------------------------------------------
// The channels.
//-------------------------------------------------------------------------------------------------

static Bool inParty( void )
{
	std::vector<OnlinePartyMember> party;
	OnlineGetParty( party );
	return OnlineTeamAIAvailable() && party.size() >= 2;
}

static void partyPeople( std::vector<OnlinePartyMember> &people )
{
	OnlineGetParty( people );
}

static Bool always( void )
{
	return TRUE;
}

/// the service's chat room, which a game's room takes its player out of
static Bool inChatRoom( void )
{
	return TheGameSpyInfo->getCurrentGroupRoom() != 0;
}

/// to the room he is in, the game's or the chat's
static void sayToRoom( const UnicodeString &text )
{
	TheGameSpyInfo->sendChat( text, FALSE, NULL );
}

static void chatRoomPeople( std::vector<OnlinePartyMember> &people )
{
	const PlayerInfoMap *room = TheGameSpyInfo->getPlayerInfoMap();
	for (PlayerInfoMap::const_iterator it = room->begin(); inChatRoom() && it != room->end(); ++it)
	{
		OnlinePartyMember person;
		person.id = it->second.m_profileID;
		person.nick = it->second.m_name;
		people.push_back( person );
	}
}

static OnlineClan s_clan;											///< as the server last told it, for its joins and leaves
static UnsignedInt s_clanSerial = 0;

static Bool inClan( void )
{
	return s_clan.id != 0;
}

static OnlinePartyMember personOf( const OnlineClanMember &member )
{
	OnlinePartyMember person;
	person.id = member.id;
	person.nick = member.nick;
	return person;
}

static void clanPeople( std::vector<OnlinePartyMember> &people )
{
	for (size_t i = 0; i < s_clan.members.size(); ++i)
		if (s_clan.members[ i ].presence != ONLINE_PRESENCE_OFFLINE)
			people.push_back( personOf( s_clan.members[ i ] ) );
}

static OnlinePlayPage s_page;

/// the offline shell's LAN page has the chat: TheLAN's two channels, and no service
static Bool onLan( void )
{
	return s_page.tab == UIStyle::SOLO_TAB_LAN;
}

/// a LAN player is his machine's address, as an online one is his account
static Int myId( void )
{
	return onLan() ? (Int)TheLAN->GetLocalIP() : TheGameSpyInfo->getLocalProfileID();
}

static LANGameInfo *lanRoom( void )
{
	return TheLAN ? TheLAN->GetMyGame() : NULL;
}

static Bool inLanRoom( void )
{
	return lanRoom() != NULL;
}

static Bool inLanLobby( void )
{
	return !inLanRoom();
}

static void sayOnLan( const UnicodeString &text )
{
	TheLAN->RequestChat( text, LANAPIInterface::LANCHAT_NORMAL );
}

static OnlinePartyMember personOnLan( UnsignedInt ip, const UnicodeString &name )
{
	OnlinePartyMember person;
	person.id = (Int)ip;
	person.nick = OnlineNickBytes( name );
	return person;
}

static void lanRoomPeople( std::vector<OnlinePartyMember> &people )
{
	for (Int seat = 0; inLanRoom() && seat < MAX_SLOTS; ++seat)
		if (const GameSlot *slot = lanRoom()->getConstSlot( seat ))
			if (slot->isHuman())
				people.push_back( personOnLan( slot->getIP(), slot->getName() ) );
}

static void lanLobbyPeople( std::vector<OnlinePartyMember> &people )
{
	for (LANPlayer *player = TheLAN->getLobbyPlayers(); player; player = player->getNext())
		people.push_back( personOnLan( player->getIP(), player->getName() ) );
}

/// General and the LAN's own are always his: what is in front falls back to them
static const struct
{
	const char *name;
	Bool (*have)( void );
	Bool (*takesWords)( void );
	void (*say)( const UnicodeString &text );
	void (*people)( std::vector<OnlinePartyMember> &people );
} CHANNELS[ ONLINE_CHAT_CHANNELS ] = {
	{ "GUI:OnlineHubParty", inParty, always, OnlineSayToParty, partyPeople },
	{ "GUI:RoomWord", onlineRoomLive, always, sayToRoom, onlineRoomPeople },
	{ "GUI:OnlineSectionClan", inClan, always, OnlineSayToClan, clanPeople },
	{ "GUI:OnlineLobbyRoomGeneral", always, inChatRoom, sayToRoom, chatRoomPeople },
	{ "GUI:RoomWord", inLanRoom, always, sayOnLan, lanRoomPeople },
	{ "GUI:SoloTabLan", inLanLobby, always, sayOnLan, lanLobbyPeople } };

static Bool isOfPage( Int channel )
{
	return ( channel >= ONLINE_CHAT_LAN_ROOM ) == onLan();
}

static OnlineChatChannel homeChannel( void )
{
	return onLan() ? ONLINE_CHAT_LAN : ONLINE_CHAT_GENERAL;
}

struct ChatLine
{
	Int speaker;												///< 0 for what happened
	AsciiString nick;
	UnicodeString text;
	std::vector<UnicodeString> rows;		///< the text broken for that room and the speaker's width before it
	Int room, before;

	ChatLine() : speaker( 0 ), room( 0 ), before( 0 ) {}
};

static OnlineChatPlace s_place = ONLINE_CHAT_ON_PAGE;
static GameWindow *s_line = NULL;							///< the closed line, NULL while no page has the chat
static GameWindow *s_panel = NULL;						///< what opens over it
static GameWindow *s_entry = NULL;

// the player's, from page to page
static Int s_account = 0;
static std::vector<ChatLine> s_lines[ ONLINE_CHAT_CHANNELS ];
static Bool s_had[ ONLINE_CHAT_CHANNELS ] = { FALSE, FALSE, FALSE, TRUE, FALSE, FALSE };
static Bool s_unread[ ONLINE_CHAT_CHANNELS ];
static OnlineChatChannel s_front = ONLINE_CHAT_GENERAL;
static UnicodeString s_heard;									///< the last line of the front channel while the panel was closed, shown where he types
static UnicodeString s_typed;									///< words not sent yet, while no page has the chat
static std::vector<OnlinePartyMember> s_party;
static UnsignedInt s_partyHeard = 0;					///< the party's lines taken so far (OnlineGetPartyChat)
static UnsignedInt s_clanHeard = 0;						///< and the clan's

static Int s_back = 0;												///< the rows under the panel's last one in sight
static Int s_rowsBefore = 0;
static Int s_peopleFirst = 0;
static Bool s_roomAsked = FALSE;

//-------------------------------------------------------------------------------------------------
// The line.
//-------------------------------------------------------------------------------------------------

Bool onlineChatOpen( void )
{
	return s_panel && !s_panel->winIsHidden();
}

/// the open panel's parts on the screen; line is a phone's only
struct ChatPanel
{
	IRegion2D box, head, log, people, line;
};

static ChatPanel chatPanel( void )
{
	enum { SIDE = 16, GAP = 8, KEY = 30, TOUCH_KEY = 70, PEOPLE = 240, PEOPLE_PERCENT = 30 };
	const Bool touch = TouchUI_enabled();
	ChatPanel panel;
	panel.box = homeWindowBox( s_panel );
	const Real right = homeUnits( panel.box.hi.x - panel.box.lo.x ) - SIDE, tall = homeUnits( panel.box.hi.y - panel.box.lo.y );
	const Real key = touch ? (Real)TOUCH_KEY : (Real)KEY, top = key + 2 * GAP, foot = touch ? tall - key - 2 * GAP : tall - GAP;
	const Real people = right - min( (Real)PEOPLE, ( right - SIDE ) * PEOPLE_PERCENT / 100 );
	panel.head = homeIn( panel.box, SIDE, GAP, right, GAP + key );
	panel.log = homeIn( panel.box, SIDE, top, people - SIDE, foot );
	panel.people = homeIn( panel.box, people, top, right, foot );
	panel.line = homeIn( panel.box, SIDE, tall - GAP - key, right, tall - GAP );
	return panel;
}

static IRegion2D lineBox( void )
{
	return onlineChatOpen() && TouchUI_enabled() ? chatPanel().line : homeWindowBox( s_line );
}

/// a line heard on a channel that is not in front, which the closed line's key says too
static Bool unreadElsewhere( void )
{
	for (Int each = 0; each < ONLINE_CHAT_CHANNELS; ++each)
		if (s_unread[ each ] && each != s_front)
			return TRUE;
	return FALSE;
}

/// the line's left end, which names the channel and opens the panel; the whole of a line too short to type in
static IRegion2D channelKey( const IRegion2D &line )
{
	static const Real ROUND_NAME = 54.0f, DOT_ROOM = 16.0f;		// the margin, and the chevron between its gaps
	static const Real LEAST_FIELD = 180.0f;
	IRegion2D key = line;
	key.hi.x = line.lo.x + homePx( ROUND_NAME + ( unreadElsewhere() ? DOT_ROOM : 0.0f ) )
		+ homeWidth( TheGameText->fetch( CHANNELS[ s_front ].name ), homeFont( UIStyle::MENU_TEXT_BODY, TRUE ) );
	if (line.hi.x - key.hi.x < homePx( LEAST_FIELD ))
		key.hi.x = line.hi.x;
	return key;
}

/// the text field stood beside the key as it is now
static void showLine( void )
{
	enum { CHARACTERS = 200 };		// the server refuses a line over 255
	if (s_line == NULL || s_place == ONLINE_CHAT_AWAY)
		return;
	IRegion2D field = lineBox();
	const Int right = field.hi.x;
	field.lo.x = channelKey( field ).hi.x + homePx( 8.0f );
	s_entry->winHide( field.lo.x >= right );
	homeEntry( s_entry, field, s_heard.isEmpty() ? TheGameText->fetch( "GUI:DirectStrikeTypeToChat" ) : s_heard, CHARACTERS );
	const Color none = GameMakeColor( 0, 0, 0, 0 );		// the line is its box
	GadgetTextEntrySetEnabledColor( s_entry, none );
	GadgetTextEntrySetEnabledBorderColor( s_entry, none );
	GadgetTextEntrySetHiliteColor( s_entry, none );
	GadgetTextEntrySetHiliteBorderColor( s_entry, none );
	GadgetTextEntrySetDisabledColor( s_entry, none );
	GadgetTextEntrySetDisabledBorderColor( s_entry, none );
	s_entry->winBringToTop();
}

static void bringToFront( Int channel )
{
	s_front = (OnlineChatChannel)channel;
	s_unread[ channel ] = FALSE;
	s_heard.clear();
	s_back = s_peopleFirst = 0;
	showLine();
}

static void openPanel( void )
{
	if (s_place == ONLINE_CHAT_UNDER_LOG || onlinePlayWaiting() || ( s_page.busy && s_page.busy() ))
		return;
	// on a phone the field alone brings the keyboard up
	const Bool typing = !TouchUI_enabled() || TheWindowManager->winGetFocus() == s_entry;
	s_panel->winHide( FALSE );
	s_panel->winBringToTop();
	bringToFront( s_front );
	TheWindowManager->winSetFocus( typing ? s_entry : s_page.parent );
}

void onlineChatClose( void )
{
	if (!onlineChatOpen())
		return;
	s_panel->winHide( TRUE );
	showLine();
	TheWindowManager->winSetFocus( s_page.parent );
}

void onlineChatShow( OnlineChatChannel channel )
{
	if (s_line == NULL)
		return;
	s_had[ channel ] = TRUE;
	bringToFront( channel );
	if (!onlineChatOpen())
		openPanel();
}

static void pressChat( Int )
{
	if (onlineChatOpen())
		onlineChatClose();
	else
		openPanel();
}

static void sayTyped( void )
{
	UnicodeString text = GadgetTextEntryGetText( s_entry );
	text.trim();
	GadgetTextEntrySetText( s_entry, UnicodeString::TheEmptyString );
	if (!text.isEmpty())
		CHANNELS[ s_front ].say( text );
	else if (s_page.emptyLine)
		s_page.emptyLine();
}

//-------------------------------------------------------------------------------------------------
// What is heard.
//-------------------------------------------------------------------------------------------------

static void keepLine( OnlineChatChannel channel, const ChatLine &line )
{
	enum { LINES_KEPT = 200 };
	std::vector<ChatLine> &lines = s_lines[ channel ];
	if (lines.size() == LINES_KEPT)
		lines.erase( lines.begin() );
	lines.push_back( line );
}

/// the panel shows its front channel; a closed line shows that one's last words, and a mark for the others
static void showHeard( OnlineChatChannel channel, const UnicodeString &words )
{
	if (channel != s_front)
		s_unread[ channel ] = TRUE;
	else if (!onlineChatOpen() && s_place != ONLINE_CHAT_UNDER_LOG)
		s_heard = words;
	showLine();
}

static UnicodeString wordsOf( const ChatLine &line )
{
	UnicodeString words = line.text;
	if (line.speaker)
		words.format( u"%s: %s", fromServer( line.nick ).str(), line.text.str() );
	return words;
}

static void said( OnlineChatChannel channel, const OnlinePartyMember &who, const UnicodeString &text )
{
	ChatLine line;
	line.speaker = who.id;
	line.nick = who.nick;
	for (const WideChar *c = text.str(); *c; ++c)		// one line, whatever a client sends
		line.text.concat( *c < u' ' ? u' ' : *c );
	TheLanguageFilter->filterLine( line.text );
	keepLine( channel, line );
	// what online_check.py reads to know a line reached the chat, not only the log
	DEBUG_LOG(("ONLINE CHATBOX row=%d from=%s text=%s\n", (Int)s_lines[ channel ].size() - 1, who.nick.str(),
		WideCharAsUtf8( line.text.str() ).str()));
	showHeard( channel, wordsOf( line ) );
}

void onlineChatSaid( OnlineChatChannel channel, const PlayerInfo &who, const UnicodeString &text )
{
	if (TheGameSpyInfo->isChatRefused( who, text ))
		return;
	OnlinePartyMember speaker;
	speaker.id = who.m_profileID;
	speaker.nick = who.m_name;
	said( channel, speaker, text );
}

OnlineChatChannel onlineChatOnLan( void )
{
	return inLanRoom() ? ONLINE_CHAT_LAN_ROOM : ONLINE_CHAT_LAN;
}

void onlineChatSaidOnLan( UnsignedInt ip, const UnicodeString &name, const UnicodeString &text )
{
	said( onlineChatOnLan(), personOnLan( ip, name ), text );
}

void onlineChatLines( OnlineChatChannel channel, std::vector<UnicodeString> &lines )
{
	for (size_t i = 0; i < s_lines[ channel ].size(); ++i)
		lines.push_back( wordsOf( s_lines[ channel ][ i ] ) );
}

void onlineChatHappened( OnlineChatChannel channel, const UnicodeString &text )
{
	ChatLine line;
	line.text = text;
	keepLine( channel, line );
	showHeard( channel, text );
}

/// the server's message of the day heads General, without the colour a line may name ("\aarrggbbText")
static void keepMotd( void )
{
	enum { LINE_COLOUR = 9 };		// the backslash and its eight digits
	AsciiString motd = TheGameSpyInfo->getMOTD(), words;
	while (motd.nextToken( &words, "\n" ))
	{
		words.trim();
		if (words.startsWith( "\\\\" ))
			words = words.str() + 1;
		else if (words.startsWith( "\\" ) && words.getLength() > LINE_COLOUR)
			words = words.str() + LINE_COLOUR;
		ChatLine line;
		line.text = fromServer( words );
		if (!words.isEmpty())
			keepLine( ONLINE_CHAT_GENERAL, line );
	}
}

static void loseChannel( Int channel )
{
	s_had[ channel ] = FALSE;
	s_unread[ channel ] = FALSE;
	if (channel != ONLINE_CHAT_LAN)		// the network's talk is there again after a game
		s_lines[ channel ].clear();
	if (s_front != channel)
		return;
	GadgetTextEntrySetText( s_entry, UnicodeString::TheEmptyString );		// words meant for that one
	bringToFront( homeChannel() );
}

static Bool isAmong( const std::vector<OnlinePartyMember> &people, Int id )
{
	for (size_t i = 0; i < people.size(); ++i)
		if (people[ i ].id == id)
			return TRUE;
	return FALSE;
}

static void tellOfMember( OnlineChatChannel channel, const char *words, const OnlinePartyMember &member )
{
	UnicodeString text;
	text.format( TheGameText->fetch( words ), fromServer( member.nick ).str() );
	onlineChatHappened( channel, text );
}

static void hearLines( OnlineChatChannel channel, const std::vector<OnlinePartyLine> &lines )
{
	for (size_t i = 0; i < lines.size(); ++i)
	{
		PlayerInfo who;
		who.m_name = lines[ i ].nick;
		who.m_profileID = lines[ i ].from;
		onlineChatSaid( channel, who, lines[ i ].text );
	}
}

static void forgetClan( void )
{
	s_clan = OnlineClan();
	s_clanSerial = 0;
}

/// what the clan heard, and who came into it and left it since the last pass; nobody came with the server's first word
static void followClan( void )
{
	if (OnlineGetClanSerial() != s_clanSerial)
	{
		const OnlineClan before = s_clan;
		const Bool isFirstWord = s_clanSerial == 0;
		s_clanSerial = OnlineGetClan( s_clan );
		const Bool isSame = before.id == s_clan.id;
		std::vector<OnlinePartyMember> was, are;
		for (size_t i = 0; i < before.members.size(); ++i)
			was.push_back( personOf( before.members[ i ] ) );
		for (size_t i = 0; i < s_clan.members.size(); ++i)
			are.push_back( personOf( s_clan.members[ i ] ) );
		for (size_t i = 0; i < are.size() && !isFirstWord; ++i)
			if (isSame ? !isAmong( was, are[ i ].id ) : are[ i ].id == TheGameSpyInfo->getLocalProfileID())
				tellOfMember( ONLINE_CHAT_CLAN, "GUI:ChatClanJoined", are[ i ] );
		for (size_t i = 0; i < was.size() && isSame; ++i)
			if (!isAmong( are, was[ i ].id ))
				tellOfMember( ONLINE_CHAT_CLAN, "GUI:ChatClanLeft", was[ i ] );
	}
	std::vector<OnlinePartyLine> lines;
	s_clanHeard = OnlineGetClanChat( s_clanHeard, lines );
	if (inClan())
		hearLines( ONLINE_CHAT_CLAN, lines );
}

/// who came into the party and who left it since the last pass
static void followParty( void )
{
	std::vector<OnlinePartyMember> party;
	if (s_had[ ONLINE_CHAT_PARTY ])
		OnlineGetParty( party );
	const Int me = TheGameSpyInfo->getLocalProfileID();
	const Bool forming = s_party.empty(), mine = !party.empty() && party[ 0 ].id == me;
	for (size_t i = 0; i < party.size(); ++i)
		// as it forms, its leader reads who came, and who came reads himself
		if (!isAmong( s_party, party[ i ].id ) && ( !forming || ( party[ i ].id == me ) != mine ))
			tellOfMember( ONLINE_CHAT_PARTY, "GUI:ChatPartyJoined", party[ i ] );
	for (size_t i = 0; i < s_party.size() && !party.empty(); ++i)
		if (!isAmong( party, s_party[ i ].id ))
			tellOfMember( ONLINE_CHAT_PARTY, "GUI:ChatPartyLeft", s_party[ i ] );
	s_party = party;

	std::vector<OnlinePartyLine> lines;
	s_partyHeard = OnlineGetPartyChat( s_partyHeard, lines );
	if (s_had[ ONLINE_CHAT_PARTY ])
		hearLines( ONLINE_CHAT_PARTY, lines );
}

void onlineChatTake( const PeerResponse &resp )
{
	switch (resp.peerResponseType)
	{
		case PeerResponse::PEERRESPONSE_JOINGROUPROOM:		// the home and the custom games answer their own
			if (resp.joinGroupRoom.ok)
				TheGameSpyInfo->setCurrentGroupRoom( resp.joinGroupRoom.id );
			break;
		case PeerResponse::PEERRESPONSE_PLAYERJOIN:
			if (resp.player.roomType != GroupRoom)
				break;
			// fall through
		case PeerResponse::PEERRESPONSE_PLAYERINFO:
		case PeerResponse::PEERRESPONSE_PLAYERCHANGEDFLAGS:
		case PeerResponse::PEERRESPONSE_PLAYERCHANGEDNICK:
		{
			PlayerInfo who;
			fillPlayerInfo( &resp, &who );
			TheGameSpyInfo->updatePlayerInfo( who );
			break;
		}
		case PeerResponse::PEERRESPONSE_PLAYERLEFT:
			TheGameSpyInfo->playerLeftGroupRoom( resp.nick.c_str() );
			break;
		case PeerResponse::PEERRESPONSE_MESSAGE:
		{
			PlayerInfo who;
			who.m_name = resp.nick.c_str();
			who.m_profileID = resp.message.profileID;
			DEBUG_LOG(("ONLINE CHAT where=general from=%s text=%s\n", resp.nick.c_str(), WideCharAsUtf8( resp.text.c_str() ).str()));
			onlineChatSaid( ONLINE_CHAT_GENERAL, who, UnicodeString( resp.text.c_str() ) );
			break;
		}
		default:
			break;
	}
}

// ponytail: mirrors the pick in PeerDefs.cpp joinBestGroupRoom; a Bool return from it would retire this copy
Bool onlineChatRoomToJoin( void )
{
	if (inChatRoom() || onlineRoomLive())		// the service takes a player out of his game to seat him in a chat room
		return FALSE;
	static const Int NO_ROOM_YET = 1000;		// EA's starting count, under which any room's waiting players fall
	static const Int SETTLED = 25;					// EA stops looking once a room this quiet is picked
	Int pick = -1;
	Int fewest = NO_ROOM_YET;
	const GroupRoomMap *rooms = TheGameSpyInfo->getGroupRoomList();
	for (GroupRoomMap::const_iterator it = rooms->begin(); it != rooms->end(); ++it)
	{
		const GameSpyGroupRoom &room = it->second;
		if (TheGameSpyConfig->getQMChannel() != room.m_groupID && fewest > SETTLED && room.m_numWaiting < fewest)
		{
			pick = room.m_groupID;
			fewest = room.m_numWaiting;
		}
	}
	return pick > 0;
}

//-------------------------------------------------------------------------------------------------
// The panel: what was said beside who hears it.
//-------------------------------------------------------------------------------------------------
enum { ROW_PITCH = 25, SCROLL_BAR = 9 };

/// who hears the front channel, the player himself first
static void frontPeople( std::vector<OnlinePartyMember> &people )
{
	CHANNELS[ s_front ].people( people );
	for (size_t i = 0; i < people.size(); ++i)
		if (people[ i ].id == myId())
		{
			std::rotate( people.begin(), people.begin() + i, people.begin() + i + 1 );
			return;
		}
}

static void pressPerson( Int id )
{
	std::vector<OnlinePartyMember> people;
	frontPeople( people );
	for (size_t i = 0; i < people.size(); ++i)
		if (people[ i ].id == id)
		{
			SetLookAtPlayer( id, people[ i ].nick );
			GameSpyToggleOverlay( GSOVERLAY_PLAYERINFO );
			return;
		}
}

void onlineChatTurnLog( Int lines )
{
	enum { WHEEL_ROWS = 3 };
	s_back = max( 0, s_back - lines * ( TouchUI_enabled() ? 1 : WHEEL_ROWS ) );
}

/// the list under the pointer; each draw keeps its own in bounds
static void scrollPanel( Int lines )
{
	if (TheMouse->getMouseStatus()->pos.x >= chatPanel().people.lo.x)
		s_peopleFirst = max( 0, s_peopleFirst + lines );
	else
		onlineChatTurnLog( lines );
}

static void drawLine( GameWindow *pane, const IRegion2D &line )
{
	if (pane == s_line)
		homeBox( line );
	else
		homeEdge( line, UIStyle::FRAME );		// a box blurs the page back in over the panel's own dark
	if (TheWindowManager->winGetFocus() == s_entry)
		homeEdge( line, UIStyle::EDGE_LIT );
	const IRegion2D key = channelKey( line );
	const Int middle = ( line.lo.y + line.hi.y ) / 2, left = line.lo.x + homePx( 16.0f );
	const Int name = homeWords( TheGameText->fetch( CHANNELS[ s_front ].name ), homeFont( UIStyle::MENU_TEXT_BODY, TRUE ), left, middle, UIStyle::INK );
	if (unreadElsewhere())
		homeDot( left + name + homePx( 8.0f ), middle, UIStyle::EDGE_LIT );
	const Bool opens = s_place != ONLINE_CHAT_UNDER_LOG;
	if (opens)
	{
		IRegion2D chevron = key;
		chevron.lo.x = key.hi.x - homePx( 38.0f );
		homeMark( chevron, HOME_MARK_OPEN, homeHovered( pane, key ) ? UIStyle::INK : UIStyle::MUTED );
	}
	if (key.hi.x < line.hi.x)
	{
		IRegion2D rule = key;
		rule.lo.x = key.hi.x - homePx( 1.0f );
		rule.lo.y += homePx( 10.0f );
		rule.hi.y -= homePx( 10.0f );
		homeFill( rule, UIStyle::FRAME );
	}
	if (opens)
		homeCell( pane, key, pressChat );
}

static void drawClosedLine( GameWindow *window, WinInstanceData *instData )
{
	drawLine( window, homePaneBegin( window ) );
}

/// stands for the speaker before the first row while a line is broken
static const WideChar SPEAKER = u'\x0001';

struct RowMeasure
{
	GameFont *font;
	Int before;
};

static Int measureRow( const UnicodeString &row, void *context )
{
	const RowMeasure &by = *(const RowMeasure *)context;
	return row.str()[ 0 ] == SPEAKER ? by.before + homeWidth( UnicodeString( row.str() + 1 ), by.font ) : homeWidth( row, by.font );
}

/// the line in rows no wider than room; a word wider than that, or a language without spaces, is cut where the row ends
static void breakLine( ChatLine &line, GameFont *font, Int room, Int before )
{
	if (line.room == room && line.before == before)
		return;
	line.room = room;
	line.before = before;
	line.rows.clear();
	RowMeasure by = { font, before };
	UnicodeString words;
	if (line.speaker)
	{
		words.concat( SPEAKER );
		words.concat( u' ' );
	}
	words.concat( line.text );
	std::vector<UnicodeString> wrapped;
	UIStyle::wrapLines( words, room, measureRow, &by, wrapped );
	for (size_t i = 0; i < wrapped.size(); ++i)
	{
		if (measureRow( wrapped[ i ], &by ) <= room)
		{
			line.rows.push_back( wrapped[ i ] );
			continue;
		}
		UnicodeString row;
		for (const WideChar *c = wrapped[ i ].str(); *c; ++c)
		{
			UnicodeString longer = row;
			longer.concat( *c );
			if (!row.isEmpty() && measureRow( longer, &by ) > room)
			{
				line.rows.push_back( row );
				longer.clear();
				longer.concat( *c );
			}
			row = longer;
		}
		line.rows.push_back( row );
	}
}

static Int badgeSize( void )
{
	return homePx( 18.0f );
}

/// anybody on a LAN may call himself what he likes, and has nobody's badges for it
static AsciiString badgeNick( const ChatLine &line )
{
	return onLan() ? AsciiString::TheEmptyString : line.nick;
}

static Int badgesBefore( const ChatLine &line )
{
	enum { BADGE_GAP = 6 };
	const Int wide = UIStyle::badgesWidth( badgeNick( line ), badgeSize() );
	return wide > 0 ? wide + homePx( (Real)BADGE_GAP ) : 0;
}

/// a few lines stand under the box's head, or over its foot
static void drawLog( const IRegion2D &at, Bool overFoot )
{
	enum { NAME_GAP = 5 };		// and the space the text begins with
	GameFont *font = homeFont( UIStyle::MENU_TEXT_BODY );
	std::vector<ChatLine> &lines = s_lines[ s_front ];
	const Int right = at.hi.x - homePx( (Real)SCROLL_BAR );
	Int all = 0;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		ChatLine &line = lines[ i ];
		breakLine( line, font, right - at.lo.x,
			line.speaker ? badgesBefore( line ) + homeNameWidth( line.nick, UIStyle::MENU_TEXT_BODY, TRUE ) + homePx( (Real)NAME_GAP ) : 0 );
		all += (Int)line.rows.size();
	}
	const Int fit = max( 1, (Int)( homeUnits( at.hi.y - at.lo.y ) / ROW_PITCH ) );
	if (s_back > 0 && all > s_rowsBefore)		// what he reads further up stays where it is while others talk
		s_back += all - s_rowsBefore;
	s_rowsBefore = all;
	s_back = max( 0, min( s_back, all - fit ) );
	const Int first = max( 0, all - fit - s_back ), end = min( all, first + fit );
	const Real above = overFoot ? homeUnits( at.hi.y - at.lo.y ) - ( end - first ) * ROW_PITCH : 0.0f;

	Int row = 0;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const ChatLine &line = lines[ i ];
		for (size_t part = 0; part < line.rows.size(); ++part, ++row)
		{
			if (row < first || row >= end)
				continue;
			const Int middle = homeIn( at, 0, above + ( row - first ) * ROW_PITCH + ROW_PITCH / 2.0f, 0, 0 ).lo.y;
			const Bool named = part == 0 && line.speaker != 0;
			if (named)
			{
				UIStyle::drawBadges( badgeNick( line ), at.lo.x, middle, badgeSize() );
				homeName( line.nick, UIStyle::MENU_TEXT_BODY, TRUE, at.lo.x + badgesBefore( line ), middle,
					line.speaker == myId() ? UIStyle::GOLD : UIStyle::EDGE_LIT, HOME_LEFT, 0 );
			}
			homeWords( named ? UnicodeString( line.rows[ part ].str() + 1 ) : line.rows[ part ], font, at.lo.x + ( named ? line.before : 0 ), middle,
				line.speaker ? UIStyle::INK : UIStyle::MUTED );
		}
	}
	if (all > fit)
	{
		const Real wide = homeUnits( at.hi.x - at.lo.x );
		homeScrollBar( homeIn( at, wide - 3, 0, wide, (Real)( fit * ROW_PITCH ) ), first, end, all );
	}
}

void onlineChatLog( const IRegion2D &box )
{
	drawLog( box, TRUE );
}

/// an account's own picture; on a LAN the army of his seat
static const Image *faceOf( const OnlinePartyMember &person )
{
	if (!onLan())
		return homePlayerPortrait( person.id, person.nick );
	for (Int seat = 0; inLanRoom() && seat < MAX_SLOTS; ++seat)
	{
		const GameSlot *slot = lanRoom()->getConstSlot( seat );
		if (slot->isHuman() && (Int)slot->getIP() == person.id)
			return homeArmyPortrait( lanRoom()->getCoopKind() > 0 ? coopArmy( *lanRoom() ) : slot->getPlayerTemplate() );
	}
	return NULL;
}

static void drawPeople( GameWindow *window, const IRegion2D &pane, const std::vector<OnlinePartyMember> &people )
{
	enum { ROW = 28, TOUCH_ROW = 62, FACE = 22, TOUCH_FACE = 40, FACE_GAP = 10 };
	const Real row = TouchUI_enabled() ? (Real)TOUCH_ROW : (Real)ROW, face = TouchUI_enabled() ? (Real)TOUCH_FACE : (Real)FACE;
	const Real right = homeUnits( pane.hi.x - pane.lo.x ) - SCROLL_BAR;
	const Int all = (Int)people.size(), fit = max( 1, (Int)( homeUnits( pane.hi.y - pane.lo.y ) / row ) );
	s_peopleFirst = min( s_peopleFirst, max( 0, all - fit ) );
	const Int end = min( all, s_peopleFirst + fit );
	for (Int i = s_peopleFirst; i < end; ++i)
	{
		const OnlinePartyMember &person = people[ i ];
		const Real top = ( i - s_peopleFirst ) * row, faceTop = top + ( row - face ) / 2;
		const IRegion2D at = homeIn( pane, 0, top, right, top + row ), name = homeIn( pane, face + FACE_GAP, top, right, top + row );
		const Bool hasProfile = !onLan();
		const Color color = person.id == myId() ? UIStyle::GOLD : hasProfile && homeHovered( window, at ) ? UIStyle::EDGE_LIT : UIStyle::INK;
		homePortrait( faceOf( person ), homeIn( pane, 0, faceTop, face, faceTop + face ) );
		homeName( person.nick, UIStyle::MENU_TEXT_HINT, FALSE, name.lo.x, ( at.lo.y + at.hi.y ) / 2, color, HOME_LEFT, name.hi.x - name.lo.x );
		if (hasProfile)
			homeCell( window, at, pressPerson, person.id );
	}
	if (all > fit)
		homeScrollBar( homeIn( pane, right + 6, 0, right + SCROLL_BAR, fit * row ), s_peopleFirst, end, all );
}

/// a tab for each channel he has, or the one's name
static void drawTabs( GameWindow *window, const IRegion2D &head )
{
	enum { TAB_WIDTH = 150, TAB_GAP = 8, DOT_FROM_END = 17 };
	const Int middle = ( head.lo.y + head.hi.y ) / 2;
	const Int had = (Int)std::count( s_had, s_had + ONLINE_CHAT_CHANNELS, (Bool)TRUE );
	if (had == 1)
	{
		homeCapitals( TheGameText->fetch( CHANNELS[ s_front ].name ), head.lo.x, middle, UIStyle::ACTIVE );
		return;
	}
	Real left = 0;
	for (Int each = 0; each < ONLINE_CHAT_CHANNELS; ++each)
	{
		if (!s_had[ each ])
			continue;
		homeTab( window, homeIn( head, left, 0, left + TAB_WIDTH, homeUnits( head.hi.y - head.lo.y ) ),
			UIStyle::capitals( TheGameText->fetch( CHANNELS[ each ].name ) ), each == s_front, bringToFront, each );
		if (s_unread[ each ])
			homeDot( homeIn( head, left + TAB_WIDTH - DOT_FROM_END, 0, 0, 0 ).lo.x, middle, UIStyle::EDGE_LIT );
		left += TAB_WIDTH + TAB_GAP;
	}
}

static void drawPanel( GameWindow *window, WinInstanceData *instData )
{
	enum { CLOSE_WIDTH = 34, TOUCH_CLOSE_WIDTH = 70 };
	homePaneBegin( window );
	const ChatPanel panel = chatPanel();
	homePanelGround( window, panel.box );
	drawTabs( window, panel.head );

	std::vector<OnlinePartyMember> people;
	frontPeople( people );
	UnicodeString online;
	const Bool isRoom = s_front == ONLINE_CHAT_ROOM || s_front == ONLINE_CHAT_LAN_ROOM;
	online.format( TheGameText->fetch( isRoom ? "GUI:RoomMapPlayers" : "GUI:FriendsOnline" ), (Int)people.size() );
	if (!isRoom || people.size() > 1)		// "1 players" over a host still alone
		homeWords( online, homeFont( UIStyle::MENU_TEXT_HINT ), panel.people.lo.x, ( panel.head.lo.y + panel.head.hi.y ) / 2, UIStyle::MUTED );
	IRegion2D close = panel.head;
	close.lo.x = close.hi.x - homePx( TouchUI_enabled() ? (Real)TOUCH_CLOSE_WIDTH : (Real)CLOSE_WIDTH );
	homeMark( close, HOME_MARK_NO, homeHovered( window, close ) ? UIStyle::INK : UIStyle::MUTED );
	homeCell( window, close, pressChat );

	IRegion2D rule = panel.people;
	rule.lo.x = ( panel.log.hi.x + panel.people.lo.x ) / 2;
	rule.hi.x = rule.lo.x + homePx( 1.0f );
	homeFill( rule, UIStyle::FRAME );
	drawLog( panel.log, FALSE );
	drawPeople( window, panel.people, people );
	if (TouchUI_enabled())
		drawLine( window, panel.line );
}

//-------------------------------------------------------------------------------------------------
// The page's windows.
//-------------------------------------------------------------------------------------------------

static WindowMsgHandledType chatSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	switch (msg)
	{
		case GEM_EDIT_DONE:
			sayTyped();
			return MSG_HANDLED;
		case GWM_INPUT_FOCUS:
			return MSG_HANDLED;		// the field alone takes the keyboard
		case GWM_DESTROY:
			if (window == s_line)
				s_line = s_panel = s_entry = NULL;
			return MSG_HANDLED;
		default:
			return MSG_IGNORED;
	}
}

/// the line and the panel over it put where they stand now; a phone's panel fills the page, with the line at its foot
static void stand( void )
{
	enum { GAP = 8, TALL = 362, LEAST_WIDTH = 1000, BY_ROOM_WIDTH = 990, MARGIN = 60, LINE_TOP = 980, LINE_FOOT = 1028 };
	const Bool byRoom = s_place == ONLINE_CHAT_BY_ROOM, touch = TouchUI_enabled();
	homeStandOn( s_page.menuBoard && !byRoom );
	const IRegion2D &at = s_page.chat;
	IRegion2D line = homeRect( at.lo.x, at.lo.y, at.hi.x, at.hi.y );
	IRegion2D panel = homeRect( at.lo.x, at.lo.y - GAP - TALL, max( at.hi.x, at.lo.x + LEAST_WIDTH ), at.lo.y - GAP );
	if (byRoom && touch)
		line = homeRect( MARGIN, TOUCH_PLAY_TOP + TOUCH_KEY / 4, TOUCH_ASIDE_LEFT - MARGIN / 2, LINE_FOOT );
	else if (byRoom)
	{
		// to the bar's edge, as wide as the room's pages over it where the screen has room for that
		line = homeRect( MARGIN, LINE_TOP, HOME_BAR_LEFT, LINE_FOOT );
		line.lo.x = max( line.lo.x, line.hi.x - homePx( (Real)BY_ROOM_WIDTH ) );
		panel = line;
		panel.hi.y = line.lo.y - homePx( (Real)GAP );
		panel.lo.y = panel.hi.y - homePx( (Real)TALL );
	}
	if (touch)
		panel = homeRect( 52, 44, 1868, 1036 );
	homeStandOn( FALSE );
	LobbyPlaceOnScreen( s_line, line );
	LobbyPlaceOnScreen( s_panel, panel );
	showLine();
}

void onlineChatStand( OnlineChatPlace place )
{
	if (s_line == NULL || place == s_place)
		return;
	const Bool away = place == ONLINE_CHAT_AWAY;
	if (away)
		onlineChatClose();
	s_place = place;
	s_line->winHide( away );
	s_entry->winHide( away );
	if (away)
		return;
	s_line->winBringToTop();
	s_panel->winBringToTop();
	stand();
	if (place == ONLINE_CHAT_UNDER_LOG)		// what was said is in sight, so he answers without a click
		TheWindowManager->winSetFocus( s_entry );
}

void onlineChatAttach( const OnlinePlayPage &page )
{
	if (page.chat.hi.x <= page.chat.lo.x)
		return;
	s_page = page;
	s_place = ONLINE_CHAT_ON_PAGE;
	s_roomAsked = FALSE;
	if (s_account != myId())
	{
		s_account = myId();
		for (Int each = 0; each < ONLINE_CHAT_CHANNELS; ++each)
		{
			s_lines[ each ].clear();
			s_unread[ each ] = FALSE;
			s_had[ each ] = each == homeChannel();
		}
		s_front = homeChannel();
		s_party.clear();
		s_partyHeard = s_clanHeard = 0;
		forgetClan();
		s_heard.clear();
		s_typed.clear();
	}
	if (!onLan() && s_lines[ ONLINE_CHAT_GENERAL ].empty())
		keepMotd();

	s_line = homeMakePane( page.parent, "OnlineChat.wnd:Line", chatSystem, drawClosedLine );
	s_panel = homeMakePane( page.parent, "OnlineChat.wnd:Panel", chatSystem, drawPanel, scrollPanel );
	s_panel->winHide( TRUE );
	s_entry = homeMakeEntry( page.parent, "OnlineChat.wnd:Entry", s_line );
	GadgetTextEntrySetText( s_entry, s_typed );
	stand();
}

void onlineChatTick( void )
{
	if (s_line == NULL)
		return;
	if (!onLan())
		followClan();
	for (Int each = 0; each < ONLINE_CHAT_CHANNELS; ++each)
	{
		const Bool have = isOfPage( each ) && CHANNELS[ each ].have();
		if (have && !s_had[ each ])
		{
			s_had[ each ] = TRUE;
			if (each != ONLINE_CHAT_CLAN)
				bringToFront( each );
		}
		else if (!have && s_had[ each ])
			loseChannel( each );
	}
	if (!onLan())
		followParty();
	// the home and the custom games join the room among their own joins; a game being joined would be left for it
	const Bool isAwaiting = onLan() || ( s_page.busy && s_page.busy() );
	if (s_page.tab != UIStyle::ONLINE_TAB_HOME && s_page.tab != UIStyle::ONLINE_TAB_CUSTOM && !s_roomAsked && !isAwaiting && onlineChatRoomToJoin())
	{
		s_roomAsked = TRUE;
		TheGameSpyInfo->joinBestGroupRoom();
	}
	if (TheWindowManager->winGetFocus() == s_entry && !onlineChatOpen())
		openPanel();
	s_entry->winEnable( CHANNELS[ s_front ].takesWords() );
}

void onlineChatCutOff( void )
{
	if (s_line == NULL)
		return;
	onlineChatClose();
	s_party.clear();
	forgetClan();
	for (Int each = 0; each < ONLINE_CHAT_GENERAL; ++each)
		loseChannel( each );
	s_line->winHide( TRUE );
	s_entry->winHide( TRUE );
}

void onlineChatDetach( void )
{
	if (s_line == NULL)
		return;
	s_typed = GadgetTextEntryGetText( s_entry );
	GameWindow *const made[] = { s_entry, s_panel, s_line };
	for (size_t i = 0; i < ARRAY_SIZE( made ); ++i)
		TheWindowManager->winDestroy( made[ i ] );
	s_line = s_panel = s_entry = NULL;
}
