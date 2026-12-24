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

// FILE: ControlServer.h /////////////////////////////////////////////////////////////////////////
//
// -control [port]: a WebSocket on 127.0.0.1 that drives the game from outside it.
//
// The scenario file answers "play this match the same way twice".  This answers the other half:
// poke the running game and ask it what happened.  Start a skirmish, spawn a worker, send a
// selection somewhere, take a picture, read the frame number and everybody's money back - from
// Python, from a browser console, from anything that speaks WebSocket.
//
// It listens on the loopback address only.  There is no authentication and none is wanted: the
// socket can start a match and create units, so it has to be unreachable from anywhere but this
// machine, and binding to 127.0.0.1 is what makes that true rather than a promise.
//
// Commands are one line of text per frame, and world commands are the same grammar the scenario
// files use, minus the leading frame number:
//
//   spawn <slot> <template> <count> <x> <y> [spacing]
//   move|attackmove <slot> <selector> <x> <y>
//   attack <slot> <selector> <targetSlot> <targetSelector>
//   stop <slot> <selector>
//
// A <selector> is a template name, "Prefix*", "*" (the seat's army, builders left out), or '#' and
// object ids from objects, comma-separated with no spaces: "attackmove 0 #12,40,77 1500 2300" orders
// those that are still alive and the seat's own, builders included, and skips the rest.
//
// plus a handful the files have no use for: ping, status, screenshot, skirmish, quit, and
//
//   key <KEY_name> [ALT] [CTRL] [SHIFT]
//
// which presses and releases one key through the message stream, the way the keyboard does.  It
// runs where it arrives, on the render pass, because that is where a real key arrives too.
//
// Replies are one JSON object per frame.  Every reply carries "ok", and a failed one carries
// "error" saying what was wrong with the command rather than dropping it.
//
// World commands do not take effect where they arrive.  Reading a socket happens on a render pass
// and creating an object has to happen inside a logic frame, so a command is queued by
// ControlServer_poll and carried out by ControlServer_runCommands on the next logic frame.  That is
// also what keeps the game deterministic while something is driving it.
//
// Verbs for driving an offline skirmish from outside:
//
//   step <frames>          lockstep.  The first step holds the match: from then on the logic runs
//                          only the frames a step asks for (1 to 300), as fast as the machine goes,
//                          and the reply {"ok":true,"cmd":"step","frame":F} comes once they have run.
//                          One step at a time.  Refused in a network match, a replay and a guarded
//                          match; let go by the end of the match.  Under -headless nothing is drawn.
//   step release           back to the wall clock: {"ok":true,"cmd":"step","released":true,"frame":F}
//   rlreset <seed>         the training's practice maps (Maps\RLPractice02_0 to _16) as their match began,
//                          without the load: everything but the two Command Centers destroyed, 10000 a
//                          seat, the logic stream on <seed>.  Between two steps of a headless offline
//                          skirmish only; the first frame of the next step does it.
//   objects <slot>         read now: {"ok":true,"cmd":"objects","frame":F,"slot":S,"money":M,
//                          "power":{"produced":P,"consumed":C},"defeated":false,"objects":[{"template",
//                          "id","x","y","kind":"structure|builder|unit","health":0..100,
//                          "underConstruction","built","queue":[names],"headPercent"}, a builder also
//                          "idle" and "task":"idle|build|repair|fortify|supplies|busy", a supply pile
//                          or dock also "boxes" (left in it)],"count":N,"truncated":false}.  Only
//                          structures, infantry, vehicles and aircraft: no shots or effects.
//                          Slot -1 is the map's own structures (civilian and neutral).
//   produce <slot> <building> <unit> <count>
//                          the building a template (each unit to the one of them with the shortest
//                          queue that takes it) or an object id.  {"ok":true,"cmd":"produce",
//                          "queued":N,"producer":id[,"refused":"why the rest did not"]}, or ok false
//                          with "error": the cost and the money, the missing prerequisites by name,
//                          a full queue, an unfinished factory, the unit limit.
//   construct <slot> <template> <x> <y>
//                          an idle builder only, the one nearest the site, named to the dispatcher by
//                          the ObjectID MSG_DOZER_CONSTRUCT takes, which is handed the message inside
//                          the frame for that seat.  {"ok":true,"cmd":"construct","id":site,"builder":
//                          id,"template":"...","cost":C}, or "error": money, prerequisites, the ground
//                          and why ("illegal location (x,y): objects in the way"), or "every builder
//                          is busy: id:task ...".  The -scenario file's construct is unchanged.
//   buildspot <slot> <template> <x> <y> <radius>
//                          read now: the legal spot nearest (x,y) within radius by construct's own
//                          test, {"ok":true,"cmd":"buildspot","x":..,"y":..}, or ok false.
//   ground <x> <y>         read now: the terrain under that screen pixel, {"ok":true,"ground":[x,y,z]}.
//                          status carries "aim", the object id the phone's CONTEXT key aims at (0 none),
//                          "pick", what the exact pick under the crosshair alone finds (0 none), and
//                          "context", whether that key is lit.
//   sell <slot> <id>       the sell button on that structure (id from objects, '#' optional): MSG_SELL
//                          with its id, handed to the dispatcher inside the frame for that seat.
//                          {"ok":true,"cmd":"sell","id":id,"template":"..."}; the money comes when the
//                          sale finishes, as for a player.  Or "error": no such living object, not the
//                          seat's, not a structure, already being sold, or no sell button (unfinished,
//                          subdued, unsellable).
//   science <slot> <SCIENCE_Name>
//                          the general's powers window's purchase (SCIENCE_PaladinTank) on the seat's
//                          own rank and points: MSG_PURCHASE_SCIENCE handed to the dispatcher inside the
//                          frame.  {"ok":true,"cmd":"science","science":"...","cost":C,"pointsLeft":P},
//                          or "error": no such science, already owned, not open to this seat,
//                          prerequisites missing (with the rank), not purchasable, or the cost against
//                          the points.  The -scenario file's purchase, which grants rank and points
//                          first, is unchanged.
//
// produce, construct, sell and science reply after the logic frame that ran them, not where they arrive.  In
// lockstep that frame is the first of the next step, so their replies come inside that step, ahead
// of the step's own, in the order sent: a client sends its orders, then step, and reads until the
// reply whose "cmd" is "step".  A world command sent while a step is running waits for that step's
// reply and runs on the first frame of the next, since a long step hands the pass back between its
// frames and the frame it landed on would otherwise depend on how fast the machine went.  Like spawn,
// they act outside the recorded command stream, so a match driven this way does not replay; a
// -scenario file and every replay play exactly as before.  Unlike spawn, produce, construct, sell and science are
// refused in a -netgame match and on an online test server: they act for any seat, and one machine's
// order would split the match.
//
// The player's own path, the one to drive a seat with when the match has to replay:
//
//   cmd <slot> move|attackmove|forceattack <ids> <x> <y>
//   cmd <slot> attack <ids> <targetId>       cmd <slot> stop <ids>
//   cmd <slot> guard <ids> <x> <y>           cmd <slot> guard <ids> #<targetId>
//   cmd <slot> enter <ids> <containerId>     cmd <slot> evacuate <containerId>
//   cmd <slot> dock <ids> <targetId>         (gatherers to a supply pile or the seat's supply center)
//   cmd <slot> build <dozerId> <Template> <x> <y> [angle in radians]
//   cmd <slot> train <factoryId> <Template> [count]       cmd <slot> canceltrain <factoryId>
//   cmd <slot> upgrade <objectId> <UpgradeName>           cmd <slot> cancelupgrade <objectId> <UpgradeName>
//   cmd <slot> power <objectId> <SpecialPower> [<x> <y> | #<targetId>]
//   cmd <slot> sell <id>     cmd <slot> science <SCIENCE_Name>     cmd <slot> rally <factoryId> <x> <y>
//
// <ids> is "#12,40,77" (or one id, '#' optional): every one the seat's, alive and selectable.  The order
// becomes the GameMessages that seat's selection and click make (MSG_DESTROY_SELECTED_GROUP and
// MSG_CREATE_SELECTED_GROUP in front of a group order), stamped with its player index and appended to
// TheCommandList on the next logic frame, so the recorder writes them, a replay plays them back on the
// same frame and the dispatcher checks them like anyone's.  The checks only the interface makes (the
// object's buttons, a placement's path and revealed ground, a power's countdown, a target the seat can
// see) are made here before the order is taken.  The reply comes at once:
// {"ok":true,"cmd":"cmd","queued":N,"frame":F}, N the orders put on (a train's count, selections not
// counted) and F the frame they run on; or ok false with "error" naming what failed.  What the frame then
// does is the game's to show (objects, observe), as it is for a player.  Sent during a step, the order
// runs on the first frame of the next.  In a LAN match (the lobby's, a relayed one, -netgame) cmd and
// observe answer only for the local player's own seat, and cmd's messages go onto the message stream
// where that player's clicks go, so the network stamps and carries them ({"network":true} in the reply,
// F the frame it was sent on); online matches, Play vs AI and replays refuse cmd, and observe too
// except in a replay.  The verbs above stay as they are; cmd is the one a replay can play.
//
// The LAN lobby, through its own controls (LanControl_command in LanGameOptionsMenu.cpp), with the game
// started to the shell: lan status | list | lobby | name <name> | host [<name> [<map>]] | join <game> |
// side <faction|random|observer> | color <n|random> | team <n|none> | spot <n|random> | ready |
// map <map> | option speed|cash|unitlimit|prorules|daynight|regrow <value> | start | say <words> | leave.
//
// The console's `agent on [port]` opens this same socket in a game that was not started with -control, for
// an agent (Claude, reinforcement_learning/claude_live.py) that plays the signed-in player's own seat.  It
// then answers ping, format, mapinfo, observe, buildspot, cmd, chat and online alone, for the local seat
// alone, and it is what lets cmd and observe into an online match: a classic custom game, never a rated one
// (OnlineControl.h).  The others are told in the chat.  It closes with `agent off` or the sign-in.
//
// The online lobby and room, signed in: online status | list | lobby | host <name> | join <game> | side |
// color | team | spot | ready | map | option speed|cash|unitlimit|superweapons|peace|prorules|daynight|regrow
// <value> | start | say <words> | leave, each as its lan namesake.  Classic rooms alone, and a room behind a
// password is the player's to join.
//
// chat all|allies <words> speaks in the running match.  chat log <from> is what was said there, the player's own
// lines too: {"ok":true,"cmd":"chat","total":T,"lines":[...]}, the lines numbered from <from> to T - 1.
//
// format binary|json: how this connection gets observe and mapinfo, JSON until it asks.  Binary is one
// WebSocket binary frame: a header naming its sections, a JSON section for the few things, and fixed-size
// records for the many (a unit's record, a grid cell's byte); replyPacked in ControlServer.cpp and the
// packed structs in ScenarioDrill.cpp lay it out.  A refused command still answers JSON.
//
// A new match without a new process: leave back to the shell (it lets lockstep go, since its message
// needs a logic frame to land), wait for status to say inGame false, then skirmish.
// -side 0 FactionAmerica -side 1 <faction> -aidiff easy on the command line set the seats it makes.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __CONTROLSERVER_H_
#define __CONTROLSERVER_H_

#include "Lib/BaseType.h"

#include <string>

class AsciiString;
class UnicodeString;

/** Accept connections, read commands, send replies.  Called once per engine pass. */
extern void ControlServer_poll( void );

/** Carry out the world commands that arrived since the last logic frame.  Called from
	  GameLogic::update, which is the only place it is safe to make an object. */
extern void ControlServer_runCommands( void );

/** Whether a step holds the match in lockstep: GameEngine then runs logic frames only while
	  ControlServer_stepFramesOwed says some are owed, back to back. */
extern Bool ControlServer_isLockstep( void );

/** How many logic frames the running step still owes, 0 between steps. */
extern Int ControlServer_stepFramesOwed( void );

/** Whether a script's touch finger is the mouse and is down.  Its press goes down the message stream
	  only, so the mouse's own button reads up all the while; the touch gestures ask this instead. */
extern Bool ControlServer_drillMouseDown( void );

/** Close the socket.  Called when the engine shuts down. */
extern void ControlServer_shutdown( void );

static const Int CONTROL_DEFAULT_PORT = 8787;

/** The console's agent on: this socket for the signed-in player's own seat, on that port, or on -control's
	  when it is up already.  FALSE, and why, when the account may not or the port is taken. */
extern Bool ControlServer_openAgent( Int port, AsciiString *why );

/** agent off.  A socket -control opened stays up, without the online matches. */
extern void ControlServer_closeAgent( void );

/** The port the agent answers on, 0 while it is closed. */
extern Int ControlServer_agentPort( void );

/** Whether a socket the console opened answers that command line. */
extern Bool ControlServer_isAgentVerb( const char *command );

/** A JSON string literal of text, for the replies other files build. */
extern void ControlServer_appendJson( std::string &out, const char *text );
extern void ControlServer_appendJson( std::string &out, const UnicodeString &text );

/** The words of a room's verbs, the LAN's and the online ones alike (LanGameOptionsMenu.cpp): an army by its
	  template's name or random or observer, a number or the word that stands for -1, and a multiplayer map by its
	  path, its folder or its own name.  FALSE when the word is none, for a map with why. */
extern Bool ControlServer_readArmy( const AsciiString &word, Int *index );
extern Bool ControlServer_readNumber( const AsciiString &word, const char *minusOne, Int *value );
extern Bool ControlServer_findMap( const AsciiString &asked, AsciiString *key, AsciiString *why );

/** The WebSocket handshake reply for a client key: SHA-1 of the key and the protocol's own GUID,
	  base64'd.  Public because it is the one piece of this file that can be tested without a socket,
	  and RFC 6455 ships a worked example to test it against. */
extern Bool ControlServer_computeAcceptKey( const char *clientKey, char *out, Int outSize );

/** Whether an upgrade request may have the socket: no Origin (a script) or a page on this machine.
	  Anything else, "null" included, is a web page reaching for ws://127.0.0.1 from the player's browser. */
extern Bool ControlServer_originAllowed( const char *request );

#endif // __CONTROLSERVER_H_
