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

// FILE: OnlineControl.h //////////////////////////////////////////////////////////////////////////
// Desc:   The online side of the console's agent command: whose account may open it, which matches it
//         may play, what the room is told, and the socket's online verbs (ControlServer.h).
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __ONLINECONTROL_H_
#define __ONLINECONTROL_H_

#include "Lib/BaseType.h"

#include <string>

class AsciiString;
class GameInfo;

/** The signed-in account when it may open the agent, a site admin's for now; empty, and why, when not. */
extern AsciiString OnlineAgent_account( AsciiString *why );

/** Whether that account is still the one signed in: the permission ends with the sign-in. */
extern Bool OnlineAgent_isSignedIn( const AsciiString &account );

/** Why the agent may not play that room's game, NULL when it may: classic and unrated games only. */
extern const char *OnlineAgent_roomRefusal( const GameInfo &game, Bool isRated );

/** The same for the match under way. */
extern const char *OnlineAgent_matchRefusal( void );

/** Tells the people here, once a match and again whenever somebody new sits down in the room, that an AI
	  plays this seat.  Called every pass while the agent has a client. */
extern void OnlineAgent_announce( void );

/** A public line said in the player's online room, nick and text in UTF-8, kept for online status. */
extern void OnlineControl_heard( const std::string &nick, const std::string &text );

/** online <verb> ..., ControlServer.h has the list: TRUE with the reply's members in out, FALSE with "error" there. */
extern Bool OnlineControl_command( const char *args, std::string *out );

#endif // __ONLINECONTROL_H_
