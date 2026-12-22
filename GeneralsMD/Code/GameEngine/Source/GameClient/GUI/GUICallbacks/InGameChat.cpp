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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: InGameChat.cpp ///////////////////////////////////////////////////////////////////////
// Author: Matthew D. Campbell - June 2002
// Desc: GUI callbacks for the in-game chat entry
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "Lib/Clock.h"
#include "Common/MessageStream.h"

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Recorder.h"
#include "GameClient/DisconnectMenu.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameText.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/InGameUI.h"
#include "GameClient/LanguageFilter.h"
#include "GameClient/MatchMessages.h"
#include "GameClient/TouchControls.h"
#include "GameClient/View.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"

#include <vector>

static GameWindow *chatWindow = NULL;
static GameWindow *chatTextEntry = NULL;
static GameWindow *chatTypeStaticText = NULL;
static UnicodeString s_savedChat;
static Bool s_isBox = FALSE;		///< chatWindow was made as MatchMessages' box, not as EA's bar
static InGameChatType inGameChatType;
static const UnsignedInt SAME_PRESS_MS = 150;	///< ToggleInGameChat: two calls this close are one Enter

// ------------------------------------------------------------------------------------------------
/** The box's entry field: Tab turns the line to the other audience and Page Up and Page Down go
	* through the history, three keys the gadget has no use for here. */
// ------------------------------------------------------------------------------------------------
static WindowMsgHandledType chatEntryInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	const Int PAGE_LINES = 6;
	if( msg == GWM_CHAR && ( mData1 == KEY_TAB || mData1 == KEY_PGUP || mData1 == KEY_PGDN ) )
	{
		if( !BitTest( mData2, KEY_STATE_DOWN ) )
			return MSG_HANDLED;
		if( mData1 != KEY_TAB )
			MatchMessages_scroll( mData1 == KEY_PGUP ? PAGE_LINES : -PAGE_LINES );
		else if( ThePlayerList->getLocalPlayer()->isPlayerActive() )
			SetInGameChatType( inGameChatType == INGAME_CHAT_ALLIES ? INGAME_CHAT_EVERYONE : INGAME_CHAT_ALLIES );
		return MSG_HANDLED;
	}
	return GadgetTextEntryInput( window, msg, mData1, mData2 );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ShowInGameChat( Bool immediate )
{
	if (TheGameLogic->isInReplayGame())
		return;

	if (TheInGameUI->isQuitMenuVisible())
		return;

	if (TheDisconnectMenu && TheDisconnectMenu->isScreenVisible())
		return;

	if (chatWindow && s_isBox != MatchMessages_on())
	{
		// the HUD layout was changed in the options since: the other one's windows, with the line kept
		const UnicodeString typed = s_savedChat;
		ResetInGameChat();
		s_savedChat = typed;
	}
	if (chatWindow)
	{
		chatWindow->winHide(FALSE);
		chatWindow->winEnable(TRUE);
		chatTextEntry->winHide(FALSE);
		chatTextEntry->winEnable(TRUE);
		GadgetTextEntrySetText( chatTextEntry, s_savedChat );
		s_savedChat.clear();
	}
	else
	{
		chatWindow = TheWindowManager->winCreateFromScript( AsciiString("InGameChat.wnd") );

		static NameKeyType textEntryChatID = TheNameKeyGenerator->nameToKey( "InGameChat.wnd:TextEntryChat" );
		chatTextEntry = TheWindowManager->winGetWindowFromId( NULL, textEntryChatID );
		GadgetTextEntrySetText( chatTextEntry, s_savedChat );
		s_savedChat.clear();

		static NameKeyType chatTypeStaticTextID = TheNameKeyGenerator->nameToKey( "InGameChat.wnd:StaticTextChatType" );
		chatTypeStaticText = TheWindowManager->winGetWindowFromId( NULL, chatTypeStaticTextID );

		s_isBox = MatchMessages_on();
		if (s_isBox)
		{
			MatchMessages_openBox( chatWindow, chatTextEntry );
			chatTextEntry->winSetInputFunc( chatEntryInput );
		}
	}
	TheWindowManager->winSetFocus( chatTextEntry );
	SetInGameChatType( INGAME_CHAT_EVERYONE );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ResetInGameChat( void )
{
	if(chatWindow)
		TheWindowManager->winDestroy( chatWindow );
	chatWindow = NULL;
	chatTextEntry = NULL;
	chatTypeStaticText = NULL;
	s_savedChat.clear();
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void HideInGameChat( Bool immediate )
{
	if (chatWindow)
	{
		s_savedChat = GadgetTextEntryGetText( chatTextEntry );
		chatWindow->winHide(TRUE);
		chatWindow->winEnable(FALSE);
		chatTextEntry->winHide(TRUE);
		chatTextEntry->winEnable(FALSE);
		TheWindowManager->winSetFocus( NULL );
	}
	TheWindowManager->winSetFocus( NULL );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void SetInGameChatType( InGameChatType chatType )
{
	inGameChatType = chatType;
	if (chatTypeStaticText)
	{
		switch (inGameChatType)
		{
		case INGAME_CHAT_EVERYONE:
			if (ThePlayerList->getLocalPlayer()->isPlayerActive())
				GadgetStaticTextSetText( chatTypeStaticText, TheGameText->fetch("Chat:Everyone") );
			else
				GadgetStaticTextSetText( chatTypeStaticText, TheGameText->fetch("Chat:Observers") );
			break;
		case INGAME_CHAT_ALLIES:
			GadgetStaticTextSetText( chatTypeStaticText, TheGameText->fetch("Chat:Allies") );
			break;
		case INGAME_CHAT_PLAYERS:
			GadgetStaticTextSetText( chatTypeStaticText, TheGameText->fetch("Chat:Players") );
			break;
		}
	}
}

InGameChatType GetInGameChatType( void )
{
	return inGameChatType;
}

GameWindow *GetInGameChatEntryField( void )
{
	return chatTextEntry;
}

void ClearInGameChatEntry( void )
{
	if (chatTextEntry)
		GadgetTextEntrySetText( chatTextEntry, UnicodeString::TheEmptyString );
	s_savedChat.clear();
}

// ------------------------------------------------------------------------------------------------
/** While the chat is open: the line being typed and whom it goes to, and the chat's windows moved
	* over the page's typing bar, `x` `y` `width` `height` on screen, so the invisible layout takes no
	* clicks anywhere else.  FALSE while it is shut. */
// ------------------------------------------------------------------------------------------------
Bool GetInGameChatEntry( UnicodeString &typed, UnicodeString &audience, Int x, Int y, Int width, Int height )
{
	if( !IsInGameChatActive() )
		return FALSE;

	typed = GadgetTextEntryGetText( chatTextEntry );
	audience = GadgetStaticTextGetText( chatTypeStaticText );
	chatWindow->winSetPosition( x, y );
	chatWindow->winSetSize( width, height );
	for( GameWindow *child = chatWindow->winGetChild(); child; child = child->winGetNext() )
	{
		child->winSetPosition( 0, 0 );
		child->winSetSize( child == chatTextEntry ? width : 0, child == chatTextEntry ? height : 0 );
	}
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
/** Under touch, once a frame while the chat is open: its windows on `bar` (TouchControls' chat line,
	* above the soft keyboard while that shows), the audience on the left, the clear key on the right,
	* the field between them, all at the bar's height and in body text of CHAT_TEXT_DP. */
// ------------------------------------------------------------------------------------------------
void InGameChat_touchLayout( const IRegion2D &bar, Real pixelsPerDp )
{
	if( !IsInGameChatActive() )
		return;

	const Real CHAT_TEXT_DP = 16.0f;
	const Real POINTS_PER_PIXEL = 0.75f;
	const Int height = bar.height(), width = bar.width();
	const Int gap = height / 6;
	const Int audienceWidth = height * 3, clearWidth = height * 2;
	chatWindow->winSetPosition( bar.lo.x, bar.lo.y );
	chatWindow->winSetSize( width, height );

	static const NameKeyType clearID = NAMEKEY( "InGameChat.wnd:ButtonClear" );
	GameFont *font = TheWindowManager->winFindFont( AsciiString( "Arial" ),
		REAL_TO_INT( CHAT_TEXT_DP * pixelsPerDp * POINTS_PER_PIXEL ), FALSE );
	for( GameWindow *child = chatWindow->winGetChild(); child; child = child->winGetNext() )
	{
		if( child == chatTypeStaticText )
		{
			child->winSetPosition( 0, 0 );
			child->winSetSize( audienceWidth, height );
		}
		else if( child == chatTextEntry )
		{
			child->winSetPosition( audienceWidth + gap, 0 );
			child->winSetSize( width - audienceWidth - clearWidth - 2 * gap, height );
		}
		else if( child->winGetWindowId() == clearID )
		{
			child->winSetPosition( width - clearWidth, 0 );
			child->winSetSize( clearWidth, height );
		}
		if( font != NULL && child->winGetFont() != font )
			child->winSetFont( font );
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool IsInGameChatActive() {
	if (chatWindow != NULL) {
		if (chatWindow->winIsHidden() == FALSE) {
			return TRUE;
		}
	}
	return FALSE;
}

Bool IsInGameChatAvailable() {
	if (TheGameLogic->isInReplayGame())
		return FALSE;
	// EA's sandbox rule: a game that is not multiplayer has no chat unless -netMinPlayers 0
	return TheGameInfo != NULL && (TheGameInfo->isMultiPlayer() || !TheGlobalData->m_netMinPlayers);
}

// Slash commands -------------------------------------------------------------------------
extern "C" {
int getQR2HostingStatus(void);
}
extern int isThreadHosting;

Bool handleInGameSlashCommands(UnicodeString uText)
{
	AsciiString message;
	message.translate(uText);

	if (message.getCharAt(0) != '/')
	{
		return FALSE; // not a slash command
	}

	AsciiString remainder = message.str() + 1;
	AsciiString token;
	remainder.nextToken(&token);
	token.toLower();

	if (token == "host")
	{
		UnicodeString s;
		s.format(u"Hosting qr2:%d thread:%d", getQR2HostingStatus(), isThreadHosting);
		TheInGameUI->message(s);
		return TRUE; // was a slash command
	}

	// The vote kick: "/kick name" opens one (and is a yes), "/yes" and "/no" answer the open one.
	// This only asks; GameLogic::processKickVote decides on every machine alike whether it counts.
	if (token == "kick" || token == "yes" || token == "no")
	{
		Int target = TheGameLogic->getKickVoteTarget();
		if (token == "kick")
		{
			UnicodeString name(uText.str() + 5);	// what follows "/kick"
			name.trim();
			target = -1;
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *player = ThePlayerList->getNthPlayer(i);
				if (player != ThePlayerList->getLocalPlayer() && player->getPlayerType() == PLAYER_HUMAN
						&& player->isPlayerActive() && player->getPlayerDisplayName().compareNoCase(name) == 0)
					target = i;
			}
			if (target < 0)
			{
				TheInGameUI->message("GUI:KickVoteNoPlayer", name.str());
				return TRUE;
			}
		}
		else if (target < 0)
		{
			TheInGameUI->message("GUI:KickVoteNone");
			return TRUE;
		}

		GameMessage *vote = TheMessageStream->appendMessage(GameMessage::MSG_VOTE_KICK);
		vote->appendIntegerArgument(target);
		vote->appendBooleanArgument(token != "no");
		return TRUE;
	}

	if (token == "pause" || token == "resume" || token == "unpause")
	{
		if (TheGameLogic && ThePlayerList && TheMessageStream)
		{
			const Bool wantPause = (token == "pause");
			Player *local = ThePlayerList->getLocalPlayer();
			if (!local || local->getPlayerType() != PLAYER_HUMAN || !local->isPlayableSide() || !local->isPlayerActive())
				return TRUE;
			if (wantPause && TheGameLogic->isMatchPaused())
			{
				if (TheInGameUI)
					TheInGameUI->message("GUI:MatchAlreadyPaused");
				return TRUE;
			}
			if (wantPause && TheGameLogic->getMatchPausesRemaining(local->getPlayerIndex()) <= 0)
			{
				if (TheInGameUI)
					TheInGameUI->message("GUI:MatchPauseNoRemaining", (Int)GameLogic::MATCH_PAUSE_MAX_PER_PLAYER);
				return TRUE;
			}
			if (!wantPause && !TheGameLogic->isMatchPaused())
				return TRUE;

			GameMessage *pauseMsg = TheMessageStream->appendMessage(GameMessage::MSG_MATCH_PAUSE);
			pauseMsg->appendBooleanArgument(wantPause);
		}
		return TRUE;
	}

	return FALSE; // not a slash command
}

// ------------------------------------------------------------------------------------------------
/// a request to the computer allies (MSG_TEAM_REQUEST, an AIREQ_ kind) at where the camera looks
// ------------------------------------------------------------------------------------------------
void InGameChat_teamRequest( Int kind )
{
	Coord3D pos;
	TheTacticalView->getPosition( &pos );
	GameMessage *request = TheMessageStream->appendMessage( GameMessage::MSG_TEAM_REQUEST );
	request->appendIntegerArgument( kind );
	request->appendLocationArgument( pos );
}

// ------------------------------------------------------------------------------------------------
/** help / attack / money, or yardim / saldir / para, as the whole line: a request to the computer
	* allies (MSG_TEAM_REQUEST) at where the camera looks.  The taunts that ask the same (39, 31, 3)
	* do too.  The line still goes out as chat. */
// ------------------------------------------------------------------------------------------------
static void sendTeamRequest( const UnicodeString &line )
{
	static const struct { const WideChar *word; Int kind; } COMMANDS[] = {
		{ u"help", AIREQ_HELP }, { u"yardim", AIREQ_HELP }, { u"yard\u0131m", AIREQ_HELP },
		{ u"attack", AIREQ_ATTACK }, { u"saldir", AIREQ_ATTACK }, { u"sald\u0131r", AIREQ_ATTACK },
		{ u"money", AIREQ_MONEY }, { u"para", AIREQ_MONEY } };
	static const struct { Int taunt; Int kind; } TAUNTS[] = {
		{ 39, AIREQ_HELP }, { 31, AIREQ_ATTACK }, { 3, AIREQ_MONEY } };
	for( Int c = 0; c < (Int)( sizeof( COMMANDS ) / sizeof( COMMANDS[ 0 ] ) ); ++c )
	{
		if( line.compareNoCase( COMMANDS[ c ].word ) != 0 )
			continue;
		InGameChat_teamRequest( COMMANDS[ c ].kind );
		return;
	}
	const Int taunt = InGameChat_tauntNumber( line );
	for( Int t = 0; t < (Int)( sizeof( TAUNTS ) / sizeof( TAUNTS[ 0 ] ) ); ++t )
	{
		if( TAUNTS[ t ].taunt != taunt )
			continue;
		InGameChat_teamRequest( TAUNTS[ t ].kind );
		return;
	}
}

// ------------------------------------------------------------------------------------------------
/** The taunt a line of chat calls, Age of Empires style: a number alone from 1 to CHAT_TAUNT_COUNT,
	* blanks around it allowed.  0 for any other line. */
// ------------------------------------------------------------------------------------------------
Int InGameChat_tauntNumber( const UnicodeString &msg )
{
	const Int MOST_DIGITS = 2;
	UnicodeString trimmed = msg;
	trimmed.trim();
	const Int length = trimmed.getLength();
	if( length == 0 || length > MOST_DIGITS )
		return 0;
	Int number = 0;
	for( Int i = 0; i < length; ++i )
	{
		const WideChar digit = trimmed.getCharAt( i );
		if( digit < u'0' || digit > u'9' )
			return 0;
		number = number * 10 + ( digit - u'0' );
	}
	return number <= CHAT_TAUNT_COUNT ? number : 0;
}

// ------------------------------------------------------------------------------------------------
// Returns TRUE if an in-game chat message is a standard "gg" surrender call ("gg", "gg wp", "ggwp")
// after trimming whitespace and trailing punctuation (!, ., ?).
// ------------------------------------------------------------------------------------------------
Bool InGameChat_isGGMessage( const UnicodeString &msg )
{
	UnicodeString trimmed = msg;
	trimmed.trim();
	const WideChar *s = trimmed.str();
	Int len = trimmed.getLength();
	while (len > 0 && (s[len - 1] == u'!' || s[len - 1] == u'.' || s[len - 1] == u'?' || s[len - 1] == u' '))
		--len;
	if (len < 2 || len > 5)
		return FALSE;

	char buf[8];
	Int out = 0;
	for (Int i = 0; i < len && out < 7; ++i)
	{
		const WideChar ch = s[i];
		if (ch >= u'A' && ch <= u'Z')
			buf[out++] = (char)(ch - u'A' + 'a');
		else if (ch >= u'a' && ch <= u'z')
			buf[out++] = (char)ch;
		else if (ch == u' ')
			buf[out++] = ' ';
		else
			return FALSE;
	}
	buf[out] = '\0';
	return (strcmp( buf, "gg" ) == 0 || strcmp( buf, "ggwp" ) == 0 || strcmp( buf, "gg wp" ) == 0);
}

// ------------------------------------------------------------------------------------------------
/** One line said: a request to the computer allies when it is one, a slash command, else chat to
	* type's audience through the network (toSlot >= 0: that seat alone, and the sender sees it too).
	* With no network (a skirmish, where only the computer allies listen) the line is shown here only. */
// ------------------------------------------------------------------------------------------------
void InGameChat_sendLine( UnicodeString msg, InGameChatType type, Int toSlot )
{
	msg.trim();
	if (msg.isEmpty())
		return;
	HudCall call;
	const Bool isCall = HudCall_read( msg, &call );		// names and numbers, no words to act on or to filter
	if (!isCall)
		sendTeamRequest(msg);
	if (!isCall && handleInGameSlashCommands(msg))
		return;
	const Player *localPlayer = ThePlayerList->getLocalPlayer();
	if (TheNetwork == NULL)
	{
		if (localPlayer && TheInGameUI)
			TheInGameUI->chatMessage(const_cast<Player *>(localPlayer), msg);
		return;
	}
	AsciiString playerName;
	SlotMask playerMask = 0;

	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		playerName.format("player%d", i);
		const Player *player = ThePlayerList->findPlayerWithNameKey( TheNameKeyGenerator->nameToKey( playerName ) );
		if (player && localPlayer)
		{
			if (toSlot >= 0)
			{
				// by slot: a Captain mate drives this same Player and is not in the whisper
				if (i == toSlot || i == TheGameInfo->getLocalSlotNum())
					playerMask |= slotBit(i);
				continue;
			}
			switch (type)
			{
			case INGAME_CHAT_EVERYONE:
				if (!TheGameInfo->getConstSlot(i)->isMuted())
					playerMask |= slotBit(i);
				break;
			case INGAME_CHAT_ALLIES:
				if ( (player->getRelationship(localPlayer->getDefaultTeam()) == ALLIES &&
					localPlayer->getRelationship(player->getDefaultTeam()) == ALLIES) || player==localPlayer )
					playerMask |= slotBit(i);
				break;
			case INGAME_CHAT_PLAYERS:
				if ( player == localPlayer )
					playerMask |= slotBit(i);
				break;
			}
		}
	}
	if (!isCall)
		TheLanguageFilter->filterLine(msg);
	TheNetwork->sendChat(msg, playerMask);
	if (localPlayer && !localPlayer->isPlayerObserver() && localPlayer->isPlayerActive()
		&& (!TheVictoryConditions || TheVictoryConditions->getEndFrame() == 0)
		&& (!TheRecorder || TheRecorder->getMode() != RECORDERMODETYPE_PLAYBACK)
		&& TheGameLogic && (TheGameLogic->isInMultiplayerGame() || TheGameLogic->isInSkirmishGame())
		&& InGameChat_isGGMessage(msg)
		&& TheInGameUI && !TheInGameUI->isGGCountdownActive())
	{
		TheInGameUI->startGGCountdown();
	}
}

// ------------------------------------------------------------------------------------------------
/** The chat this match said to this machine, for the touch Communicator's history; at most
	* CHAT_LOG_MOST lines, the oldest dropped.  Lines are numbered from the match's first. */
// ------------------------------------------------------------------------------------------------
enum { CHAT_LOG_MOST = 200 };
struct ChatLogLine { UnicodeString text; Color color; };
static std::vector< ChatLogLine > theChatLog;
static Int theChatLogTotal = 0;

void InGameChat_remember( const UnicodeString &line, Color color )
{
	ChatLogLine said;
	said.text = line;
	said.color = color;
	theChatLog.push_back( said );
	if ((Int)theChatLog.size() > CHAT_LOG_MOST)
		theChatLog.erase( theChatLog.begin() );
	++theChatLogTotal;
}

void InGameChat_forgetLog( void )
{
	theChatLog.clear();
	theChatLogTotal = 0;
}

Int InGameChat_logTotal( void )
{
	return theChatLogTotal;
}

Bool InGameChat_logLine( Int number, UnicodeString &text, Color &color )
{
	const Int index = number - (theChatLogTotal - (Int)theChatLog.size());
	if (index < 0 || index >= (Int)theChatLog.size())
		return FALSE;
	text = theChatLog[ index ].text;
	color = theChatLog[ index ].color;
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
/// the touch Communicator has someone to reach: chat, or a skirmish's computer allies for the quick calls
// ------------------------------------------------------------------------------------------------
Bool InGameChat_communicatorAvailable( void )
{
	if (IsInGameChatAvailable())
		return TRUE;
	if (TheGameLogic == NULL || TheGameLogic->isInReplayGame() || ThePlayerList == NULL)
		return FALSE;
	const Player *local = ThePlayerList->getLocalPlayer();
	if (local == NULL || !local->isPlayerActive())
		return FALSE;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *player = ThePlayerList->getNthPlayer( i );
		if (player != local && player->getPlayerType() == PLAYER_COMPUTER && player->isPlayableSide()
				&& player->getRelationship( local->getDefaultTeam() ) == ALLIES
				&& local->getRelationship( player->getDefaultTeam() ) == ALLIES)
			return TRUE;
	}
	return FALSE;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ToggleInGameChat( Bool immediate )
{
	// One Enter that sends reaches here twice, once as the text entry's end of edit and once as the
	// chat key, in either order; the second must not open the chat straight back up.  A flag that
	// swallowed the next call ate the following Enter instead whenever the text entry took the key,
	// so opening the chat again after a line took two presses.  The second of one press comes within
	// the same few frames; a press of its own does not.
	static UnsignedInt hiddenAtMs = 0;
	if (Clock_Milliseconds() - hiddenAtMs < SAME_PRESS_MS)
		return;

	if (!IsInGameChatAvailable())
		return;

	if (chatWindow)
	{
		Bool show = chatWindow->winIsHidden();
		if (show)
			ShowInGameChat( immediate );
		else
		{
			if (chatTextEntry)
			{
				// Send what is there, clear it out, and hide the window
				InGameChat_sendLine( GadgetTextEntryGetText( chatTextEntry ), inGameChatType, -1 );
				GadgetTextEntrySetText( chatTextEntry, UnicodeString::TheEmptyString );
				HideInGameChat( immediate );
				hiddenAtMs = Clock_Milliseconds();
			}
		}
	}
	else
	{
		ShowInGameChat( immediate );
	}
}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType InGameChatInput( GameWindow *window, UnsignedInt msg,
																			WindowMsgData mData1, WindowMsgData mData2 )
{
	if( s_isBox )
	{
		ICoord2D mouse;
		mouse.x = mData1 & 0xFFFF;
		mouse.y = mData1 >> 16;
		if( MatchMessages_boxInput( msg, mouse ) )
		{
			TheWindowManager->winSetFocus( chatTextEntry );		// a press on the box does not stop the typing
			return MSG_HANDLED;
		}
	}

	switch( msg )
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
//			UnsignedByte state = mData2;

			switch( key )
			{

				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{
					HideInGameChat();
					return MSG_HANDLED;
					//return MSG_IGNORED;
				}  // end escape

			}  // end switch( key )

			return MSG_HANDLED;

		}  // end char

	}

	return MSG_IGNORED;

}  // end InGameChatInput

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType InGameChatSystem( GameWindow *window, UnsignedInt msg, 
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg ) 
	{
		//---------------------------------------------------------------------------------------------
		case GGM_FOCUS_CHANGE:
		{
//			Bool focus = (Bool) mData1;
			//if (focus)
				//TheWindowManager->winSetGrabWindow( chatTextEntry );
			break;
		} // end focus change

		//---------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{	
			// if we're givin the opportunity to take the keyboard focus we must say we want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = TRUE;

			return MSG_HANDLED;
		}//case GWM_INPUT_FOCUS:

		//---------------------------------------------------------------------------------------------
		case GEM_EDIT_DONE:
		{
			ToggleInGameChat();
			//HideInGameChat();

			break;

		}  // end button selected

		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{
			GameWindow *control = (GameWindow *)mData1;
			static NameKeyType buttonClearID = TheNameKeyGenerator->nameToKey( AsciiString( "InGameChat.wnd:ButtonClear" ) );
			if (control && control->winGetWindowId() == buttonClearID)
				ClearInGameChatEntry();
			break;

		}  // end button selected

		//---------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}  // end switch( msg )

	return MSG_HANDLED;

}  // end InGameChatSystem

