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

// FILE: OnlineChat.h /////////////////////////////////////////////////////////////////////////////
//
// The chat line at the foot of every online page and the panel it opens upward (OnlineChat.cpp).  What was said, the
// channel in front and the words half typed are the player's and not a page's, so they go with him from tab to tab.
//
// A page has the line by giving OnlinePlayPage::chat its place.  The PLAY module (OnlinePlay.h) attaches, ticks,
// closes and detaches it, and hands it the responses; the page does nothing more.
//
// A channel is a value of OnlineChatChannel, in the tabs' order, and its row in CHANNELS (OnlineChat.cpp): its name,
// whether the player has it, whether it takes words now, how they are said and who hears them.  It comes to the front
// as he gets it, but for the clan's, which is his from one sign-in to the next, and its lines go as he loses it.
// Whatever is heard goes through onlineChatSaid, and a join, a leave or the like through onlineChatHappened; the module
// draws the lines and marks the tab of a channel not in front.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_CHAT_H_
#define _ONLINE_CHAT_H_

#include <vector>

#include "Common/UnicodeString.h"
#include "GameClient/OnlinePlay.h"

class PlayerInfo;

/// the LAN's two after the service's: a page has the ones or the others
enum OnlineChatChannel
{
	ONLINE_CHAT_PARTY, ONLINE_CHAT_ROOM, ONLINE_CHAT_CLAN, ONLINE_CHAT_GENERAL, ONLINE_CHAT_LAN_ROOM, ONLINE_CHAT_LAN,
	ONLINE_CHAT_CHANNELS
};

/// a line said on a channel, unless the player ignores who said it or filters it out
void onlineChatSaid( OnlineChatChannel channel, const PlayerInfo &who, const UnicodeString &text );
/// a grey line of nobody's: somebody joined, somebody left
void onlineChatHappened( OnlineChatChannel channel, const UnicodeString &text );
/// the channel TheLAN's player stands in, his room's or the network's; and a line said there by the machine at ip
OnlineChatChannel onlineChatOnLan( void );
void onlineChatSaidOnLan( UnsignedInt ip, const UnicodeString &name, const UnicodeString &text );
/// every line a channel keeps, "name: words" where somebody said it
void onlineChatLines( OnlineChatChannel channel, std::vector<UnicodeString> &lines );

/// what else opens over the page closes the chat, and closes itself while the chat is open
Bool onlineChatOpen( void );
void onlineChatClose( void );
/// opened on that channel
void onlineChatShow( OnlineChatChannel channel );
/// where the line stands: the page's place, the same under a log the page draws for good, so that no panel opens,
/// left of the open room's bar and over its dark, or not at all
enum OnlineChatPlace { ONLINE_CHAT_ON_PAGE, ONLINE_CHAT_UNDER_LOG, ONLINE_CHAT_BY_ROOM, ONLINE_CHAT_AWAY };
void onlineChatStand( OnlineChatPlace place );
/// that log in the page's own draw, its last line at the box's foot, and the page's wheel over it
void onlineChatLog( const IRegion2D &box );
void onlineChatTurnLog( Int lines );

/// no chat room is held and joinBestGroupRoom would ask for one: its answer comes.  Else none ever would
Bool onlineChatRoomToJoin( void );

/// the PLAY module's calls
void onlineChatAttach( const OnlinePlayPage &page );
void onlineChatTick( void );
void onlineChatTake( const PeerResponse &resp );
void onlineChatCutOff( void );				///< the connection went: the party with it
void onlineChatDetach( void );

#endif // _ONLINE_CHAT_H_
