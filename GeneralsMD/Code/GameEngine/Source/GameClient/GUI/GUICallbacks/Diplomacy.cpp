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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Diplomacy.cpp ///////////////////////////////////////////////////////////////////////
// Author: Matthew D. Campbell - August 2002
// Desc: GUI callbacks for the diplomacy menu
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Recorder.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Diplomacy.h"
#include "GameClient/DisconnectMenu.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetSlider.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetRadioButton.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameText.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameClient/TouchBox.h"
#include "GameClient/TouchControls.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameLogic/AI.h"
#include "GameLogic/ApocalypseDirector.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/DirectStrikeDirector.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"		// LobbySlotPlatform
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/Online/OnlineQueues.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

//-------------------------------------------------------------------------------------------------

static NameKeyType staticTextPlayerID[MAX_SLOTS];
static NameKeyType staticTextSideID[MAX_SLOTS];
static NameKeyType staticTextTeamID[MAX_SLOTS];
static NameKeyType staticTextStatusID[MAX_SLOTS];
static NameKeyType buttonMuteID[MAX_SLOTS];
static NameKeyType buttonUnMuteID[MAX_SLOTS];
static NameKeyType radioButtonInGameID = NAMEKEY_INVALID;
static NameKeyType radioButtonBuddiesID = NAMEKEY_INVALID;
static GameWindow *radioButtonInGame = NULL;
static GameWindow *radioButtonBuddies = NULL;
static NameKeyType winInGameID = NAMEKEY_INVALID;
static NameKeyType winBuddiesID = NAMEKEY_INVALID;
static NameKeyType winSoloID = NAMEKEY_INVALID;
static GameWindow *winInGame = NULL;
static GameWindow *winBuddies = NULL;
static GameWindow *winSolo = NULL;
static GameWindow *staticTextPlayer[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static GameWindow *staticTextSide[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static GameWindow *staticTextTeam[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static GameWindow *staticTextStatus[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static GameWindow *buttonMute[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static GameWindow *buttonUnMute[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static Int slotNumInRow[MAX_SLOTS];

// The money column (fork, Tools/diplomacy_layout.py).  The amount each row would send is kept per
// slot, so it survives the screen being closed and opened again.
static NameKeyType buttonMoneyMinusID[MAX_SLOTS];
static NameKeyType buttonMoneyPlusID[MAX_SLOTS];
static NameKeyType buttonMoneySendID[MAX_SLOTS];
static GameWindow *buttonMoneyMinus[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static GameWindow *staticTextMoney[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static GameWindow *buttonMoneyPlus[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static GameWindow *buttonMoneySend[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static GameWindow *staticTextMoneyTitle = NULL;
static Int moneyToSend[MAX_SLOTS] = {0, 0, 0, 0, 0, 0, 0, 0};

// Each player's ping and frame rate (fork, Tools/diplomacy_layout.py), from the run-ahead metrics
// every machine sends every other twice a second (ConnectionManager::updateRunAhead).
static GameWindow *staticTextPing[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static GameWindow *staticTextFps[MAX_SLOTS] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static GameWindow *staticTextPingTitle = NULL;
static GameWindow *staticTextFpsTitle = NULL;

//-------------------------------------------------------------------------------------------------

static WindowLayout *theLayout = NULL;
static GameWindow *theWindow = NULL;
static AnimateWindowManager *theAnimateWindowManager = NULL;
WindowMsgHandledType BuddyControlSystem( GameWindow *window, UnsignedInt msg, 
														 WindowMsgData mData1, WindowMsgData mData2);
void InitBuddyControls(Int type);
void updateBuddyInfo( void );

/* A network player's platform mark before his name: the name is set with spaces in front as wide as the mark
	 (PopulateInGameDiplomacyPopup), and the text's own draw is followed by the mark over them.  Client drawing only. */
static char platformInRow[MAX_SLOTS];
static AsciiString badgeNickInRow[MAX_SLOTS];		///< an online seat's nick, whose card's badges follow the name
static GameWinDrawFunc thePlayerTextDraw = NULL;

static Int platformMarkSize( GameWindow *window )
{
	GameFont *font = window ? window->winGetFont() : NULL;
	return font ? min( UIStyle::tallPx( 18.0f ), TheWindowManager->winFontHeight( font ) ) : 0;
}

static void playerTextDraw( GameWindow *window, WinInstanceData *instData )
{
	if (thePlayerTextDraw)
		thePlayerTextDraw( window, instData );
	Int row = 0;
	while (row < MAX_SLOTS && staticTextPlayer[row] != window)
		++row;
	TextData *data = (TextData *)window->winGetUserData();
	if (row >= MAX_SLOTS || data == NULL || data->text == NULL)
		return;
	// where W3DGadgetStaticTextDraw put the centred words: the platform's mark at their start, the site's
	// badges (the ADMIN pill first) after their end while the window still holds them
	Int x, y, width, height;
	window->winGetScreenPosition( &x, &y );
	window->winGetSize( &width, &height );
	const Int start = data->centered ? x + width / 2 - data->text->getWidth() / 2 : x + data->leftMargin;
	const Int size = platformMarkSize( window );
	UIStyle::drawPlatform( platformInRow[row], start, y + height / 2, size, window->winGetEnabledTextColor() );
	const Int after = start + data->text->getWidth() + max( 3, size / 3 );
	if (badgeNickInRow[row].isNotEmpty() && after + UIStyle::badgesWidth( badgeNickInRow[row], size ) <= x + width)
		UIStyle::drawBadges( badgeNickInRow[row], after, y + height / 2, size );
}

/// spaces in the window's font at least as wide as the platform's mark and its gap, for the name to follow
static UnicodeString platformSpaces( GameWindow *window, char platform )
{
	return UIStyle::platformSpaces( platform, platformMarkSize( window ), window->winGetFont() );
}

static void grabWindowPointers( void )
{
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		AsciiString temp;
		temp.format("Diplomacy.wnd:StaticTextPlayer%d", i);
		staticTextPlayerID[i] = NAMEKEY(temp);
		temp.format("Diplomacy.wnd:StaticTextSide%d", i);
		staticTextSideID[i] = NAMEKEY(temp);
		temp.format("Diplomacy.wnd:StaticTextTeam%d", i);
		staticTextTeamID[i] = NAMEKEY(temp);
		temp.format("Diplomacy.wnd:StaticTextStatus%d", i);
		staticTextStatusID[i] = NAMEKEY(temp);
		temp.format("Diplomacy.wnd:ButtonMute%d", i);
		buttonMuteID[i] = NAMEKEY(temp);
		temp.format("Diplomacy.wnd:ButtonUnMute%d", i);
		buttonUnMuteID[i] = NAMEKEY(temp);

		staticTextPlayer[i] = TheWindowManager->winGetWindowFromId(theWindow, staticTextPlayerID[i]);
		platformInRow[i] = 0;
		if (staticTextPlayer[i] && staticTextPlayer[i]->winGetDrawFunc() != playerTextDraw)
		{
			thePlayerTextDraw = staticTextPlayer[i]->winGetDrawFunc();
			staticTextPlayer[i]->winSetDrawFunc(playerTextDraw);
		}
		staticTextSide[i] =TheWindowManager->winGetWindowFromId(theWindow, staticTextSideID[i]);
		staticTextTeam[i] = TheWindowManager->winGetWindowFromId(theWindow, staticTextTeamID[i]);
		staticTextStatus[i] = TheWindowManager->winGetWindowFromId(theWindow, staticTextStatusID[i]);
		buttonMute[i] = TheWindowManager->winGetWindowFromId(theWindow, buttonMuteID[i]);
		buttonUnMute[i] = TheWindowManager->winGetWindowFromId(theWindow, buttonUnMuteID[i]);

		temp.format("Diplomacy.wnd:ButtonMoneyMinus%d", i);
		buttonMoneyMinusID[i] = NAMEKEY(temp);
		temp.format("Diplomacy.wnd:ButtonMoneyPlus%d", i);
		buttonMoneyPlusID[i] = NAMEKEY(temp);
		temp.format("Diplomacy.wnd:ButtonMoneySend%d", i);
		buttonMoneySendID[i] = NAMEKEY(temp);
		temp.format("Diplomacy.wnd:StaticTextMoney%d", i);
		buttonMoneyMinus[i] = TheWindowManager->winGetWindowFromId(theWindow, buttonMoneyMinusID[i]);
		buttonMoneyPlus[i] = TheWindowManager->winGetWindowFromId(theWindow, buttonMoneyPlusID[i]);
		buttonMoneySend[i] = TheWindowManager->winGetWindowFromId(theWindow, buttonMoneySendID[i]);
		staticTextMoney[i] = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY(temp));

		temp.format("Diplomacy.wnd:StaticTextPing%d", i);
		staticTextPing[i] = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY(temp));
		temp.format("Diplomacy.wnd:StaticTextFps%d", i);
		staticTextFps[i] = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY(temp));

		slotNumInRow[i] = -1;
	}
	staticTextMoneyTitle = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:StaticTextMoneyTitle"));
	staticTextPingTitle = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:StaticTextPingTitle"));
	staticTextFpsTitle = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:StaticTextFpsTitle"));
}

static void releaseWindowPointers( void )
{
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		staticTextPlayer[i] = NULL;
		staticTextSide[i] = NULL;
		staticTextTeam[i] = NULL;
		staticTextStatus[i] = NULL;
		buttonMute[i] = NULL;
		buttonUnMute[i] = NULL;
		buttonMoneyMinus[i] = NULL;
		staticTextMoney[i] = NULL;
		buttonMoneyPlus[i] = NULL;
		buttonMoneySend[i] = NULL;
		staticTextPing[i] = NULL;
		staticTextFps[i] = NULL;

		slotNumInRow[i] = -1;
	}
	staticTextMoneyTitle = NULL;
	staticTextPingTitle = NULL;
	staticTextFpsTitle = NULL;
}

//-------------------------------------------------------------------------------------------------
// Ping and frame rate.  Only a network game has them: a skirmish or a replay hides the columns.

static void showNetCell( GameWindow *cell, Int value, Color color )
{
	if (cell == NULL)
		return;
	UnicodeString text;
	if (value >= 0)
		text.format(u"%d", value);
	else
		text = UnicodeString(u"-");
	cell->winSetEnabledTextColors(color, GameMakeColor(0, 0, 0, 255));
	GadgetStaticTextSetText(cell, text);
}

static void updateNetColumns( void )
{
	const Bool show = TheNetwork != NULL;
	if (staticTextPingTitle)
		staticTextPingTitle->winHide(!show);
	if (staticTextFpsTitle)
		staticTextFpsTitle->winHide(!show);

	const Int slowest = show ? TheNetwork->getSlowestSlot() : -1;
	for (Int row = 0; row < MAX_SLOTS; ++row)
	{
		const Int slotNum = slotNumInRow[row];
		// a computer player runs on every machine, so it has no ping or frame rate of its own
		const Bool hasNumbers = show && slotNum >= 0 && TheGameInfo->getConstSlot(slotNum)->isHuman()
														&& TheNetwork->isPlayerConnected(slotNum);
		if (staticTextPing[row])
			staticTextPing[row]->winHide(!hasNumbers);
		if (staticTextFps[row])
			staticTextFps[row]->winHide(!hasNumbers);
		if (!hasNumbers)
			continue;

		const Color color = (slotNum == slowest) ? GameMakeColor(255, 255, 0, 255) : GameMakeColor(255, 255, 255, 255);
		const Real latency = TheNetwork->getSlotAverageLatency(slotNum);
		showNetCell(staticTextPing[row], latency > 0.0f ? REAL_TO_INT(latency * 1000.0f) : -1, color);
		showNetCell(staticTextFps[row], TheNetwork->getSlotAverageFPS(slotNum), color);
	}
}

//-------------------------------------------------------------------------------------------------
// The money column.  The screen only picks the amount and asks; MSG_TRANSFER_MONEY is checked and
// carried out in GameLogic on every machine alike (GameLogicDispatch.cpp).

static Player *playerInSlot( Int slotNum )
{
	AsciiString playerName;
	playerName.format("player%d", slotNum);
	return ThePlayerList->findPlayerWithNameKey(NAMEKEY(playerName));
}

/// 100 a step, 1,000 with Ctrl, 10,000 with Shift, 100,000 with both
static Int moneyStep( void )
{
	const Bool ctrl = TheKeyboard->isCtrl();
	const Bool shift = TheKeyboard->isShift();
	if (ctrl && shift)
		return 100000;
	if (shift)
		return 10000;
	if (ctrl)
		return 1000;
	return 100;
}

static void showMoneyToSend( Int row )
{
	if (staticTextMoney[row] == NULL || slotNumInRow[row] < 0)
		return;
	UnicodeString text;
	text.format(TheGameText->fetch("GUI:MoneyTransferAmount"), moneyToSend[slotNumInRow[row]]);
	GadgetStaticTextSetText(staticTextMoney[row], text);
}

/// direction +1 or -1, one step of moneyStep, kept between nothing and all the local player holds
static void adjustMoneyToSend( Int row, Int direction )
{
	Int &amount = moneyToSend[slotNumInRow[row]];
	const Int held = (Int)ThePlayerList->getLocalPlayer()->getMoney()->countMoney();
	amount += direction * moneyStep();
	if (amount > held)
		amount = held;
	if (amount < 0)
		amount = 0;
	showMoneyToSend(row);
}

/// what is set aside for slotNum goes to him (MSG_TRANSFER_MONEY) and the amount starts again from nothing
static void sendMoneyTo( Int slotNum )
{
	Int &amount = moneyToSend[slotNum];
	if (amount <= 0)
		return;
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_TRANSFER_MONEY);
	msg->appendIntegerArgument(playerInSlot(slotNum)->getPlayerIndex());
	msg->appendIntegerArgument(amount);
	amount = 0;
}

static void sendMoney( Int row )
{
	sendMoneyTo(slotNumInRow[row]);
	showMoneyToSend(row);
}

/// the money column is for a player still in the match, and never in a replay, where the transfers already
/// recorded play back by themselves.  Direct Strike and Apocalypse have no gifts at all (GameLogicDispatch.cpp
/// refuses the message there)
static Bool mayGiveMoney( void )
{
	const Bool modeMatch = (TheDirectStrikeDirector != NULL && TheDirectStrikeDirector->isActive())
										|| (TheApocalypseDirector != NULL && TheApocalypseDirector->isActive());
	return !modeMatch && !TheGameLogic->isInReplayGame() && ThePlayerList->getLocalPlayer()->isPlayerActive();
}

/// the same test MSG_TRANSFER_MONEY makes in GameLogicDispatch.cpp: allies both ways, still playing
static Bool mayGiveTo( Int slotNum, Player *player, Bool mayGive )
{
	Player *local = ThePlayerList->getLocalPlayer();
	// a Captain mate's row is this side's own purse
	return mayGive && TheGameInfo->getLocalSlotNum() != slotNum && player != local
		&& player->isPlayableSide() && player->isPlayerActive()
		&& local->getRelationship(player->getDefaultTeam()) == ALLIES
		&& player->getRelationship(local->getDefaultTeam()) == ALLIES;
}

/// a seat still in the game as this machine sees it: connected, a skirmish's human, or a computer player
static Bool seatInGame( const GameSlot *slot, Int slotNum )
{
	// Note - for skirmish, TheNetwork == NULL.  jba.
	if (TheNetwork && TheNetwork->isPlayerConnected(slotNum))
		return TRUE;
	if (TheNetwork == NULL && slot->isHuman())
		return TRUE;	// this is a skirmish game and it is the human player.
	return slot->isAI();
}

/// a seat's state on the Tab screen: its words' key, and their colour in color
static const char *seatStateKey( Bool isInGame, Player *player, Color &color )
{
	const Bool isAlive = !TheVictoryConditions->hasSinglePlayerBeenDefeated(player);
	const Bool isObserver = player->isPlayerObserver();
	if (isInGame && isAlive)
	{
		color = GameMakeColor(0, 255, 0, 255);
		return "GUI:PlayerAlive";
	}
	if (isInGame)
	{
		color = isObserver ? GameMakeColor(255, 255, 255, 255) : GameMakeColor(255, 0, 0, 255);
		return isObserver ? "GUI:PlayerObserver" : "GUI:PlayerDead";
	}
	color = isObserver ? GameMakeColor(196, 196, 196, 255) : GameMakeColor(196, 0, 0, 255);
	return isObserver ? "GUI:PlayerObserverGone" : "GUI:PlayerGone";
}

/// a seat's team as the Tab screen words it, "Team:AI" for a computer on none
static UnicodeString seatTeamText( const GameSlot *slot )
{
	AsciiString teamStr;
	teamStr.format("Team:%d", slot->getTeamNumber() + 1);
	if (slot->isAI() && slot->getTeamNumber() == -1)
		teamStr = "Team:AI";
	return TheGameText->fetch(teamStr);
}

/// the row whose money controls are under the mouse, or -1
static Int moneyRowAt( Int x, Int y )
{
	for (Int row = 0; row < MAX_SLOTS; ++row)
	{
		GameWindow *controls[] = { buttonMoneyMinus[row], staticTextMoney[row], buttonMoneyPlus[row], buttonMoneySend[row] };
		for (Int c = 0; c < 4; ++c)
			if (controls[c] && !controls[c]->winIsHidden() && controls[c]->winPointInWindow(x, y))
				return row;
	}
	return -1;
}


//-------------------------------------------------------------------------------------------------
// A watcher's Tab screen (round 24's observer HUD): the window wears his painting with its own draw, and the
// players, a column a team for up to 32 seats, are drawn over it by InGameUI::drawObserverTab; the In Game
// page's eight rows stay hidden.  Every other player keeps the page as it is.
static GameWinDrawFunc theDefaultDraw = NULL;
/// a phone's Tab screen: its title fitted once at open, and BACK held down
static DisplayString *theTabTitle = NULL;
static Bool theTabBackDown = FALSE;

static Bool watchingTab( void )
{
	const Player *local = ThePlayerList->getLocalPlayer();
	return local != NULL && !local->isPlayerActive() && TheRecorder->isMultiplayer()
		&& TheControlBar->getControlBarSchemeManager()->getTabPanelImage() != NULL;
}

static void observerTabDraw( GameWindow *window, WinInstanceData *instData )
{
	// a phone's is the menus' sheet over the whole safe area, BACK in its bar, no painting
	if (TouchUI_enabled())
		TouchBox::drawSheet(TouchBox::sheet(TRUE), theTabTitle, theTabBackDown ? UIStyle::KEY_PRESSED : UIStyle::KEY_NORMAL, FALSE);
	else if (theDefaultDraw)
		theDefaultDraw(window, instData);
	IRegion2D panel;
	Int width, height;
	window->winGetScreenPosition(&panel.lo.x, &panel.lo.y);
	window->winGetSize(&width, &height);
	panel.hi.x = panel.lo.x + width;
	panel.hi.y = panel.lo.y + height;
	TheInGameUI->drawObserverTab(panel);
}

/// A watcher's Tab screen on a phone: the window over the sheet's whole safe area (TouchBox), the title fitted
/// after BACK, which stands in for the painting's Main Menu key (DiplomacyInput); the players and the match's
/// facts are drawn by drawObserverTab
static void fitTabForTouch( void )
{
	const TouchBox::Sheet s = TouchBox::sheet(TRUE);
	TouchBox::place(theWindow, s.whole);
	GameWindow *hide = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:ButtonHide"));
	if (hide)
		hide->winHide(TRUE);
	if (theTabTitle == NULL)
		theTabTitle = TheDisplayStringManager->newDisplayString();
	GameFont *font = TouchUI_font(TOUCH_TEXT_TITLE_DP, TRUE);
	theTabTitle->setFont(font);
	theTabTitle->setText(UIStyle::fitText(UIStyle::capitals(TheGameText->fetch("GUI:ObsConPlayers")), font, s.title.hi.x - s.title.lo.x));
	theTabBackDown = FALSE;
}

//-------------------------------------------------------------------------------------------------
/* The phone's Tab screen and Communicator: one sheet over the safe area (TouchBox), BACK and two tabs in its
	 bar.  PLAYERS: a row a seat with his picture, colour, name, army, team and state, his ping and frame rate in
	 a network game, the money gift to an ally, and for another human his MESSAGE and MUTE keys (a watcher's page
	 is drawObserverTab's).  CHAT: whom to (everyone, allies, one player), the quick calls, the history the finger
	 scrolls, the line the soft keyboard types into and SEND.  Everything but three windows of its own is drawn by
	 touchSheetDraw and pressed through touchPress: the rows' list (owner drawn, there for the finger's scroll,
	 GWM_TOUCH_SCROLL), the history's list and the line.  Desktop never comes here. */
//-------------------------------------------------------------------------------------------------
enum TouchPage { TOUCH_PAGE_PLAYERS, TOUCH_PAGE_CHAT };
enum TouchAction { TA_NONE, TA_BACK, TA_PAGE, TA_MUTE, TA_MESSAGE, TA_GIFT_MINUS, TA_GIFT_PLUS, TA_GIFT_SEND, TA_TO,
	TA_QUICK, TA_SEND };
enum { CHAT_TO_EVERYONE = -1, CHAT_TO_ALLIES = -2 };
enum { QUICK_CALLS = 4, TOUCH_GIFT_STEP = 1000 };
struct TouchKey { IRegion2D box; Int action; Int arg; };
static const char *const QUICK_WORDS[ QUICK_CALLS ] = { "GUI:TouchQuickAttack", "GUI:TouchQuickHelp", "GUI:TouchQuickMoney", "GUI:TouchQuickGG" };
static const Int QUICK_REQUEST[ QUICK_CALLS ] = { AIREQ_ATTACK, AIREQ_HELP, AIREQ_MONEY, -1 };

static Int theTouchPage = TOUCH_PAGE_PLAYERS;
static Int theChatTo = CHAT_TO_EVERYONE;
static std::vector< TouchKey > theTouchKeys;
static Int thePressedAction = TA_NONE, thePressedArg = 0;
static GameWindow *theTouchRows = NULL, *theChatList = NULL, *theChatEntry = NULL;
static Int theRowFirst = 0, theRowCarry = 0, theRowCount = 0, theRowsShown = 1, theRowPitch = 1;
static Int theChatSeen = 0;
static MenuBox::TextPool theTouchWords;
/// a player's sheet wears their side's steel (TouchSteel), the promotion page's; a watcher's keeps the menus' look
static Bool theSteel = FALSE;
static const Color STEEL_LIT = GameMakeColor( 0, 227, 255, 255 );	///< the promotion page's cyan on its main key
static const Real STEEL_KEY_PAD_DP = 10.0f;		///< across, from a steel key's edge to its word
static const Real STEEL_ROW_GAP_DP = 4.0f;		///< between two players' tags

void ShowDiplomacy( Bool immediate );

/// the phone's sheet stands in for the Tab screen: touch, and a match with seats (the campaign keeps its briefing)
static Bool touchSheet( void )
{
	return TouchUI_enabled() && TheRecorder->isMultiplayer();
}

static Bool localWatching( void )
{
	const Player *local = ThePlayerList->getLocalPlayer();
	return local == NULL || !local->isPlayerActive();
}

/// the sheet where the window stands now: the soft keyboard's pan or the slide in moves the window, and the
/// drawing and the presses move with it
static TouchBox::Sheet placedSheet( Bool withKeys )
{
	TouchBox::Sheet s = TouchBox::sheet( withKeys );
	Int x = s.whole.lo.x, y = s.whole.lo.y;
	if (theWindow)
		theWindow->winGetScreenPosition( &x, &y );
	const Int dx = x - s.whole.lo.x, dy = y - s.whole.lo.y;
	IRegion2D *rects[] = { &s.whole, &s.back, &s.title, &s.body, &s.keys };
	for (Int each = 0; each < 5; ++each)
	{
		rects[ each ]->lo.x += dx;
		rects[ each ]->hi.x += dx;
		rects[ each ]->lo.y += dy;
		rects[ each ]->hi.y += dy;
	}
	s.barBottom += dy;
	return s;
}

static GameFont *touchBody( Bool bold = FALSE ) { return TouchUI_font( TOUCH_TEXT_BODY_DP, bold ); }
static GameFont *touchLabel( Bool bold = FALSE ) { return TouchUI_font( TOUCH_TEXT_SMALL_DP, bold ); }

static Int touchWords( const UnicodeString &text, GameFont *font, Int x, Int middle, Color color, MenuBox::Align align = MenuBox::LEFT )
{
	return MenuBox::words( theTouchWords.get( text ), font, x, middle, color, align );
}

static Int touchTextWidth( const UnicodeString &text, GameFont *font )
{
	DisplayString *words = theTouchWords.get( text );
	if (words->getFont() != font)
		words->setFont( font );
	Int w, h;
	words->getSize( &w, &h );
	return w;
}

static UIStyle::KeyState touchKeyState( Int action, Int arg )
{
	return thePressedAction == action && thePressedArg == arg ? UIStyle::KEY_PRESSED : UIStyle::KEY_NORMAL;
}

/// a key in the side's bezel, its word in capitals cut to fit inside it, centred
static void steelKey( const IRegion2D &box, const UnicodeString &label, Bool pressed, Color ink )
{
	TouchSteel::bezel( box, pressed, FALSE );
	GameFont *font = touchBody( TRUE );
	const Int room = max( 1, box.hi.x - box.lo.x - 2 * TouchUI_dp( STEEL_KEY_PAD_DP ) );
	touchWords( UIStyle::fitText( UIStyle::capitals( label ), font, room ), font, ( box.lo.x + box.hi.x ) / 2,
		( box.lo.y + box.hi.y ) / 2, ink, MenuBox::CENTRE );
}

/// a key drawn and kept for the presses; its word in capitals
static void touchKey( const IRegion2D &box, const UnicodeString &label, Int action, Int arg, Bool primary = FALSE )
{
	if (theSteel)
		steelKey( box, label, touchKeyState( action, arg ) == UIStyle::KEY_PRESSED, primary ? STEEL_LIT : UIStyle::INK );
	else
		UIStyle::menuKey( box, theTouchWords.get( UIStyle::capitals( label ) ), touchKeyState( action, arg ), primary );
	const TouchKey key = { box, action, arg };
	theTouchKeys.push_back( key );
}

/// a toggle: a tab, the open one lit (in steel held in, its word green)
static void touchToggle( const IRegion2D &box, const UnicodeString &label, Bool open, Int action, Int arg )
{
	const Bool pressed = touchKeyState( action, arg ) == UIStyle::KEY_PRESSED;
	if (theSteel)
		steelKey( box, label, open || pressed, open ? UIStyle::ACTIVE : UIStyle::INK );
	else
		UIStyle::menuTab( box, theTouchWords.get( UIStyle::capitals( label ) ), open, pressed );
	const TouchKey key = { box, action, arg };
	theTouchKeys.push_back( key );
}

/// window over r (screen pixels), moved only when it is not there already: a list rewraps on every resize
static void touchPlace( GameWindow *window, const IRegion2D &r )
{
	if (window == NULL)
		return;
	Int x, y, w, h;
	window->winGetScreenPosition( &x, &y );
	window->winGetSize( &w, &h );
	if (x != r.lo.x || y != r.lo.y || w != r.hi.x - r.lo.x || h != r.hi.y - r.lo.y)
		TouchBox::place( window, r );
}

/// another human in the match this machine can still reach: whom a line can go to alone and who can be muted
static Bool reachableHuman( Int slotNum )
{
	const GameSlot *slot = TheGameInfo->getConstSlot( slotNum );
	return TheNetwork != NULL && slot != NULL && slot->isOccupied() && slot->isHuman()
		&& slotNum != TheGameInfo->getLocalSlotNum() && TheNetwork->isPlayerConnected( slotNum );
}

static void setTouchPage( Int page )
{
	theTouchPage = page;
	if (page != TOUCH_PAGE_CHAT && theChatEntry && TheWindowManager->winGetFocus() == theChatEntry)
		TheWindowManager->winSetFocus( NULL );
}

//-------------------------------------------------------------------------------------------------
// PLAYERS

static void drawTouchRow( const IRegion2D &row, Int slotNum, Bool zebra, Bool mayGive )
{
	const GameSlot *slot = TheGameInfo->getConstSlot( slotNum );
	Player *player = playerInSlot( slotNum );
	if (slot == NULL || player == NULL)
		return;
	const Bool local = slotNum == TheGameInfo->getLocalSlotNum();
	if (theSteel)
	{
		// each seat its own tag, a hair apart; one's own with the lit edge
		const Int half = TouchUI_dp( STEEL_ROW_GAP_DP ) / 2;
		const IRegion2D tag = MenuBox::region( row.lo.x, row.lo.y + half, row.hi.x, row.hi.y - half );
		TouchSteel::tag( tag );
		if (local)
			MenuBox::outline( tag, UIStyle::EDGE_LIT );
	}
	else
		UIStyle::menuRow( row, local ? UIStyle::ROW_LOCAL : UIStyle::ROW_PLAIN, zebra );
	const Int rowH = row.hi.y - row.lo.y, ym = ( row.lo.y + row.hi.y ) / 2;
	const Int pad = TouchUI_dp( 6.0f ), gap = TouchUI_gap();
	const Bool inGame = seatInGame( slot, slotNum );
	Color stateColor;
	const char *stateKey = seatStateKey( inGame, player, stateColor );
	const Bool out = stateKey != NULL && strcmp( stateKey, "GUI:PlayerAlive" ) != 0;

	// his army's picture, dimmed once he is out
	const Int ps = min( rowH - 2 * pad, TouchUI_dp( 80.0f ) );
	const IRegion2D pic = MenuBox::region( row.lo.x + pad, ym - ps / 2, row.lo.x + pad + ps, ym - ps / 2 + ps );
	MenuBox::fill( pic, GameMakeColor( 0, 0, 0, 200 ) );
	const Int army = slot->getApparentPlayerTemplate();
	const PlayerTemplate *armyTemplate = army >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( army ) : NULL;
	UIStyle::coverImage( UIStyle::factionPortrait( armyTemplate ), pic.lo.x, pic.lo.y, ps, ps, &pic );
	if (out)
		MenuBox::fill( pic, GameMakeColor( 0, 0, 0, 150 ) );
	MenuBox::outline( pic, theSteel ? GameMakeColor( 0, 0, 0, 220 ) : UIStyle::FRAME );

	const Color colour = TheMultiplayerSettings->getColor( slot->getApparentColor() )->getColor();
	const Int stripeX = pic.hi.x + TouchUI_dp( 10.0f ), stripeW = TouchUI_dp( 6.0f );
	MenuBox::stripe( stripeX, ym - TouchUI_dp( 18.0f ), ym + TouchUI_dp( 18.0f ), stripeW, colour );
	const Int nameX = stripeX + stripeW + TouchUI_dp( 10.0f );

	// the keys from the row's right: MUTE, MESSAGE, then the gift
	Int right = row.hi.x - pad;
	const Int keyH = TouchUI_target(), keyTop = ym - keyH / 2;
	const Int wordKey = TouchUI_dp( 112.0f );
	if (reachableHuman( slotNum ))
	{
		IRegion2D key = MenuBox::region( right - wordKey, keyTop, right, keyTop + keyH );
		touchKey( key, TheGameText->fetch( slot->isMuted() ? "GUI:TouchUnmute" : "GUI:TouchMute" ), TA_MUTE, slotNum );
		right -= wordKey + gap;
		if (IsInGameChatAvailable() && !localWatching())
		{
			key = MenuBox::region( right - wordKey, keyTop, right, keyTop + keyH );
			touchKey( key, TheGameText->fetch( "GUI:TouchMessage" ), TA_MESSAGE, slotNum );
			right -= wordKey + gap;
		}
	}
	// the gift only where the name keeps a few letters beside it: the keys never run over the picture
	const Int sendW = TouchUI_dp( 96.0f ), amountW = TouchUI_dp( 96.0f ), nameFloor = TouchUI_dp( 64.0f );
	const Int giftW = sendW + gap + keyH + amountW + keyH + gap;
	if (mayGiveTo( slotNum, player, mayGive ) && right - giftW >= nameX + nameFloor)
	{
		touchKey( MenuBox::region( right - sendW, keyTop, right, keyTop + keyH ), TheGameText->fetch( "GUI:MoneyTransferSend" ), TA_GIFT_SEND, slotNum );
		right -= sendW + gap;
		touchKey( MenuBox::region( right - keyH, keyTop, right, keyTop + keyH ), UnicodeString( u"+" ), TA_GIFT_PLUS, slotNum );
		right -= keyH;
		UnicodeString amount;
		amount.format( TheGameText->fetch( "GUI:MoneyTransferAmount" ), moneyToSend[ slotNum ] );
		touchWords( amount, touchBody( TRUE ), right - amountW / 2, ym, UIStyle::INK, MenuBox::CENTRE );
		right -= amountW;
		touchKey( MenuBox::region( right - keyH, keyTop, right, keyTop + keyH ), UnicodeString( u"\u2212" ), TA_GIFT_MINUS, slotNum );
		right -= keyH + gap;
	}
	// ping and frame rate, a word over its figure, where a name still has room beside them
	const Int cellW = TouchUI_dp( 72.0f ), nameLeast = TouchUI_dp( 200.0f );
	if (TheNetwork != NULL && slot->isHuman() && TheNetwork->isPlayerConnected( slotNum ) && right - 2 * cellW - nameX >= nameLeast)
	{
		const Color ink = slotNum == TheNetwork->getSlowestSlot() ? GameMakeColor( 255, 255, 0, 255 ) : UIStyle::INK;
		const Real latency = TheNetwork->getSlotAverageLatency( slotNum );
		UnicodeString values[ 2 ];
		if (latency > 0.0f)
			values[ 0 ].format( u"%d", REAL_TO_INT( latency * 1000.0f ) );
		else
			values[ 0 ] = UnicodeString( u"-" );
		values[ 1 ].format( u"%d", TheNetwork->getSlotAverageFPS( slotNum ) );
		const char *const heads[ 2 ] = { "GUI:DiplomacyFps", "GUI:DiplomacyPing" };
		for (Int c = 0; c < 2; ++c)
		{
			const Int centre = right - cellW / 2;
			touchWords( UIStyle::capitals( TheGameText->fetch( heads[ c ] ) ), touchLabel( TRUE ), centre, ym - TouchUI_dp( 10.0f ), UIStyle::MUTED, MenuBox::CENTRE );
			touchWords( values[ c == 0 ? 1 : 0 ], touchBody(), centre, ym + TouchUI_dp( 10.0f ), ink, MenuBox::CENTRE );
			right -= cellW;
		}
		right -= gap;
	}

	// the name, and under it his army, his team and his state
	const Int room = max( right - nameX, 1 );
	const UnicodeString name = slot->getName();
	AsciiString nick;
	if (slot->isHuman())
		nick = OnlineNickBytes( name );
	// his site badges (the ADMIN pill first) after the name, which gives way to them
	GameFont *nameFont = touchBody( TRUE ), *lineFont = touchLabel();
	const Int badgeSize = nameFont ? TheWindowManager->winFontHeight( nameFont ) : 0;
	const Int badgeGap = TouchUI_dp( 6.0f );
	const Int badges = nick.isEmpty() ? 0 : UIStyle::badgesWidth( nick, badgeSize );
	const Int nameRoom = badges > 0 && room - badges - badgeGap > room / 2 ? room - badges - badgeGap : room;
	const Int nameWidth = touchWords( UIStyle::fitName( name, nameFont, nameRoom ), nameFont, nameX, ym - TouchUI_dp( 11.0f ), UIStyle::readable( colour ) );
	if (nameRoom < room)
		UIStyle::drawBadges( nick, nameX + nameWidth + badgeGap, ym - TouchUI_dp( 11.0f ), badgeSize );
	const UnicodeString dot( u"  \u00B7  " );
	UnicodeString line = slot->getApparentPlayerTemplateDisplayName();
	line.concat( dot );
	line.concat( seatTeamText( slot ) );
	line.concat( dot );
	const UnicodeString state = TheGameText->fetch( stateKey );
	const Int lineW = touchWords( UIStyle::fitText( line, lineFont, max( room - TouchUI_dp( 90.0f ), 1 ) ), lineFont, nameX, ym + TouchUI_dp( 12.0f ), UIStyle::MUTED );
	touchWords( UIStyle::fitText( state, lineFont, max( room - lineW, 1 ) ), lineFont, nameX + lineW, ym + TouchUI_dp( 12.0f ), stateColor );
}

static void drawTouchPlayers( const TouchBox::Sheet &s )
{
	std::vector< Int > slots;
	for (Int slotNum = 0; slotNum < MAX_SLOTS; ++slotNum)
	{
		const GameSlot *slot = TheGameInfo->getConstSlot( slotNum );
		if (slot && slot->isOccupied() && playerInSlot( slotNum ) != NULL)
			slots.push_back( slotNum );
	}
	// rows grown into the body, 56 to 96 dp; past what fits the finger scrolls them a whole row at a time
	const Int bodyH = s.body.hi.y - s.body.lo.y, n = (Int)slots.size();
	const Int rowH = max( TouchUI_dp( 56.0f ), min( TouchUI_dp( 96.0f ), bodyH / max( n, 1 ) ) );
	theRowCount = n;
	theRowPitch = max( rowH, 1 );
	theRowsShown = max( 1, bodyH / theRowPitch );
	theRowFirst = max( 0, min( theRowFirst, n - theRowsShown ) );
	const Bool scrolls = n > theRowsShown;
	const Int bar = scrolls ? TouchUI_dp( 4.0f ) : 0;
	const Int shown = min( theRowsShown, n - theRowFirst );
	const IRegion2D rows = MenuBox::region( s.body.lo.x, s.body.lo.y, s.body.hi.x, s.body.lo.y + max( shown, 1 ) * rowH );
	touchPlace( theTouchRows, rows );
	const Bool mayGive = mayGiveMoney();
	for (Int j = 0; j < shown; ++j)
	{
		const Int y0 = rows.lo.y + j * rowH;
		drawTouchRow( MenuBox::region( rows.lo.x, y0, rows.hi.x - 2 * bar, y0 + rowH ), slots[ theRowFirst + j ], ( theRowFirst + j ) % 2 == 1, mayGive );
	}
	// where the shown rows stand in all of them, a slim bar at the right
	if (scrolls)
	{
		const Int trackH = rows.hi.y - rows.lo.y;
		const Int thumbH = max( TouchUI_dp( 24.0f ), trackH * theRowsShown / n );
		const Int thumbY = rows.lo.y + ( trackH - thumbH ) * theRowFirst / max( n - theRowsShown, 1 );
		MenuBox::fill( MenuBox::region( rows.hi.x - bar, rows.lo.y, rows.hi.x, rows.hi.y ), UIStyle::withAlpha( UIStyle::FRAME, 80 ) );
		MenuBox::fill( MenuBox::region( rows.hi.x - bar, thumbY, rows.hi.x, thumbY + thumbH ), UIStyle::EDGE_LIT );
	}
}

/// the rows' list: no drawing of its own, the finger's drag steps the rows and a tap is the sheet's press
static void touchRowsDraw( GameWindow *, WinInstanceData * )
{
}

static Bool touchPress( Int x, Int y, Bool down );

static WindowMsgHandledType touchRowsInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	switch (msg)
	{
		case GWM_TOUCH_SCROLL:
		{
			// ponytail: whole rows, as the map picker's grid; a pixel offset needs clipped rows
			const Int pixels = (Int)mData1;
			Int *taken = (Int *)mData2;
			const Int last = max( 0, theRowCount - theRowsShown );
			if (( pixels > 0 && theRowFirst >= last ) || ( pixels < 0 && theRowFirst <= 0 ))
			{
				theRowCarry = 0;
				if (taken)
					*taken = 0;
				return MSG_HANDLED;
			}
			theRowCarry += pixels;
			while (theRowCarry >= theRowPitch / 2 && theRowFirst < last)
			{
				++theRowFirst;
				theRowCarry -= theRowPitch;
			}
			while (theRowCarry <= -theRowPitch / 2 && theRowFirst > 0)
			{
				--theRowFirst;
				theRowCarry += theRowPitch;
			}
			if (taken)
				*taken = pixels;
			return MSG_HANDLED;
		}
		case GWM_WHEEL_UP:
		case GWM_WHEEL_DOWN:
			theRowFirst = max( 0, min( theRowFirst + ( msg == GWM_WHEEL_UP ? -1 : 1 ), theRowCount - theRowsShown ) );
			return MSG_HANDLED;
		case GWM_LEFT_DOWN:
		case GWM_LEFT_UP:
			touchPress( LOLONGTOSHORT( mData1 ), HILONGTOSHORT( mData1 ), msg == GWM_LEFT_DOWN );
			return MSG_HANDLED;
	}
	return MSG_IGNORED;
}

//-------------------------------------------------------------------------------------------------
// CHAT

/// the line in the field goes to whom the toggles say, and the field empties
static void touchSendLine( const UnicodeString &line )
{
	const InGameChatType type = theChatTo == CHAT_TO_ALLIES ? INGAME_CHAT_ALLIES : INGAME_CHAT_EVERYONE;
	InGameChat_sendLine( line, type, theChatTo >= 0 ? theChatTo : -1 );
}

static void touchSend( void )
{
	if (theChatEntry == NULL)
		return;
	touchSendLine( GadgetTextEntryGetText( theChatEntry ) );
	GadgetTextEntrySetText( theChatEntry, UnicodeString::TheEmptyString );
}

/// a quick call: its words as a line, and to the computer allies the request it names
static void touchQuick( Int which )
{
	if (which < 0 || which >= QUICK_CALLS)
		return;
	if (QUICK_REQUEST[ which ] >= 0 && !localWatching())
		InGameChat_teamRequest( QUICK_REQUEST[ which ] );
	touchSendLine( TheGameText->fetch( QUICK_WORDS[ which ] ) );
}

/// the history's list catches up with the chat said since it last looked
static void feedChatHistory( void )
{
	if (theChatList == NULL)
		return;
	const Int total = InGameChat_logTotal();
	if (theChatSeen > total)
	{
		GadgetListBoxReset( theChatList );
		theChatSeen = 0;
	}
	for (; theChatSeen < total; ++theChatSeen)
	{
		UnicodeString text;
		Color color;
		if (InGameChat_logLine( theChatSeen, text, color ))
			GadgetListBoxAddEntryText( theChatList, text, UIStyle::readable( color ), -1 );
	}
}

static void drawTouchChat( const TouchBox::Sheet &s )
{
	const Int gap = TouchUI_gap(), keyH = TouchUI_target(), bodyW = s.body.hi.x - s.body.lo.x;
	Int y = s.body.lo.y;
	const Bool watcher = localWatching();

	// whom to: everyone (a watcher's are the watchers), the allies, and each other human; a seat gone or a watcher's
	// allies fall back to everyone
	if (IsInGameChatAvailable())
	{
		if (( theChatTo == CHAT_TO_ALLIES && watcher ) || ( theChatTo >= 0 && ( watcher || !reachableHuman( theChatTo ) ) ))
			theChatTo = CHAT_TO_EVERYONE;
		Int x = s.body.lo.x;
		GameFont *font = touchBody( TRUE );
		const Int least = TouchUI_dp( 132.0f ), most = TouchUI_dp( 220.0f );
		const UnicodeString everyone = TheGameText->fetch( watcher ? "GUI:TouchChatObservers" : "GUI:TouchChatEveryone" );
		touchToggle( MenuBox::region( x, y, x + least, y + keyH ), everyone, theChatTo == CHAT_TO_EVERYONE, TA_TO, CHAT_TO_EVERYONE );
		x += least + gap;
		if (!watcher)
		{
			touchToggle( MenuBox::region( x, y, x + least, y + keyH ), TheGameText->fetch( "GUI:TouchChatAllies" ), theChatTo == CHAT_TO_ALLIES, TA_TO, CHAT_TO_ALLIES );
			x += least + gap;
			for (Int slotNum = 0; slotNum < MAX_SLOTS; ++slotNum)
			{
				if (!reachableHuman( slotNum ))
					continue;
				const UnicodeString name = UIStyle::fitName( TheGameInfo->getConstSlot( slotNum )->getName(), font, most - TouchUI_dp( 24.0f ) );
				const Int w = max( least, min( most, touchTextWidth( UIStyle::capitals( name ), font ) + TouchUI_dp( 24.0f ) ) );
				if (x + w > s.body.hi.x)
					break;		// ponytail: the seats past the row's end are reached from their row's MESSAGE
				touchToggle( MenuBox::region( x, y, x + w, y + keyH ), name, theChatTo == slotNum, TA_TO, slotNum );
				x += w + gap;
			}
		}
		y += keyH + gap;
	}

	// the quick calls, for a player still in the match
	if (!watcher)
	{
		const Int w = min( TouchUI_dp( 220.0f ), ( bodyW - ( QUICK_CALLS - 1 ) * gap ) / QUICK_CALLS );
		for (Int q = 0; q < QUICK_CALLS; ++q)
		{
			const Int x = s.body.lo.x + q * ( w + gap );
			touchKey( MenuBox::region( x, y, x + w, y + keyH ), TheGameText->fetch( QUICK_WORDS[ q ] ), TA_QUICK, q );
		}
		y += keyH + gap;
	}

	// the history: the list the finger scrolls, or a line saying there is none yet
	feedChatHistory();
	const IRegion2D history = MenuBox::region( s.body.lo.x, y, s.body.hi.x, max( y + 1, s.body.hi.y ) );
	const Bool empty = theChatList == NULL || GadgetListBoxGetNumEntries( theChatList ) == 0;
	if (theChatList)
	{
		// on steel the list draws no ground or frame of its own: the tag under it is the panel
		static Int dressedSteel = -1;
		if (dressedSteel != (Int)theSteel)
		{
			dressedSteel = (Int)theSteel;
			if (theSteel)
			{
				const Color none = WIN_COLOR_UNDEFINED, picked = UIStyle::withAlpha( UIStyle::EDGE, 90 );
				GadgetListBoxSetColors( theChatList, none, none, picked, none, none, none, picked, none, none, none, picked, none );
			}
			else
				UIStyle::setMenuListBox( theChatList );
		}
		theChatList->winHide( empty );
		touchPlace( theChatList, history );
	}
	if (theSteel)
		TouchSteel::tag( history );
	else
		MenuBox::outline( history, UIStyle::withAlpha( UIStyle::FRAME, 140 ) );
	if (empty)
		touchWords( TheGameText->fetch( "GUI:TouchChatEmpty" ), touchBody(), ( history.lo.x + history.hi.x ) / 2, ( history.lo.y + history.hi.y ) / 2,
			UIStyle::MUTED, MenuBox::CENTRE );

	// the line and SEND across the key row
	const IRegion2D send = TouchBox::sheetKey( s, 0 );
	touchKey( send, TheGameText->fetch( "GUI:TouchChatSend" ), TA_SEND, 0, TRUE );
	const IRegion2D field = MenuBox::region( s.keys.lo.x, s.keys.lo.y, send.lo.x - gap, s.keys.hi.y );
	const Bool focused = theChatEntry != NULL && TheWindowManager->winGetFocus() == theChatEntry;
	if (theSteel)
	{
		TouchSteel::tag( field );
		if (focused)
			MenuBox::outline( field, UIStyle::EDGE_LIT );
	}
	else
	{
		MenuBox::fill( field, GameMakeColor( 0, 0, 0, 200 ) );
		MenuBox::outline( field, focused ? UIStyle::EDGE_LIT : UIStyle::EDGE );
	}
	const Int inset = TouchUI_dp( 12.0f );
	touchPlace( theChatEntry, MenuBox::region( field.lo.x + inset, field.lo.y, field.hi.x - inset, field.hi.y ) );
}

//-------------------------------------------------------------------------------------------------
// the sheet

static void touchSheetDraw( GameWindow *window, WinInstanceData *instData )
{
	theTouchWords.begin();
	theTouchKeys.clear();
	// CHAT only where the Communicator has someone to reach
	const Bool chat = InGameChat_communicatorAvailable();
	if (!chat && theTouchPage == TOUCH_PAGE_CHAT)
		setTouchPage( TOUCH_PAGE_PLAYERS );
	const Bool players = theTouchPage == TOUCH_PAGE_PLAYERS;
	const Bool watcherPlayers = players && localWatching() && TheControlBar->getControlBarSchemeManager()->getTabPanelImage() != NULL;
	// a player's rows run to the sheet's foot; the Communicator's line and a watcher's facts take the key row
	const TouchBox::Sheet s = placedSheet( !players || watcherPlayers );
	theSteel = !localWatching() && TouchSteel::use( ThePlayerList->getLocalPlayer() );
	if (theSteel)
	{
		// edge to edge on the side's plate, the bar its hanging plate across the top, as the promotion page
		TouchSteel::backdrop();
		TouchSteel::bar( MenuBox::region( 0, s.barBottom - TouchBox::barBottom(), TheDisplay->getWidth(), s.barBottom ) );
		steelKey( s.back, TheGameText->fetch( "GUI:Back" ), touchKeyState( TA_BACK, 0 ) == UIStyle::KEY_PRESSED, UIStyle::INK );
	}
	else
		TouchBox::drawSheet( s, NULL, touchKeyState( TA_BACK, 0 ), FALSE );
	const TouchKey back = { s.back, TA_BACK, 0 };
	theTouchKeys.push_back( back );

	// the two pages as tabs after BACK
	const Int tabW = TouchUI_dp( 176.0f ), gap = TouchUI_gap();
	touchToggle( MenuBox::region( s.title.lo.x, s.title.lo.y, s.title.lo.x + tabW, s.title.hi.y ), TheGameText->fetch( "GUI:ObsConPlayers" ),
		theTouchPage == TOUCH_PAGE_PLAYERS, TA_PAGE, TOUCH_PAGE_PLAYERS );
	if (chat)
		touchToggle( MenuBox::region( s.title.lo.x + tabW + gap, s.title.lo.y, s.title.lo.x + 2 * tabW + gap, s.title.hi.y ),
			TheGameText->fetch( "GUI:TouchChatTab" ), theTouchPage == TOUCH_PAGE_CHAT, TA_PAGE, TOUCH_PAGE_CHAT );

	if (theTouchRows)
		theTouchRows->winHide( !players || watcherPlayers );
	if (theChatList && players)
		theChatList->winHide( TRUE );
	if (theChatEntry)
		theChatEntry->winHide( players );

	if (watcherPlayers)
	{
		IRegion2D panel;
		Int width, height;
		window->winGetScreenPosition( &panel.lo.x, &panel.lo.y );
		window->winGetSize( &width, &height );
		panel.hi.x = panel.lo.x + width;
		panel.hi.y = panel.lo.y + height;
		TheInGameUI->drawObserverTab( panel );
	}
	else if (players)
		drawTouchPlayers( s );
	else
		drawTouchChat( s );
}

static const TouchKey *touchKeyAt( Int x, Int y )
{
	for (size_t each = 0; each < theTouchKeys.size(); ++each)
		if (TouchBox::holds( theTouchKeys[ each ].box, x, y ))
			return &theTouchKeys[ each ];
	return NULL;
}

static void runTouchKey( Int action, Int arg )
{
	switch (action)
	{
		case TA_BACK:
			HideDiplomacy();
			return;
		case TA_PAGE:
			setTouchPage( arg );
			return;
		case TA_MUTE:
			if (GameSlot *slot = TheGameInfo->getSlot( arg ))
				slot->mute( !slot->isMuted() );
			PopulateInGameDiplomacyPopup();
			return;
		case TA_MESSAGE:
			theChatTo = arg;
			setTouchPage( TOUCH_PAGE_CHAT );
			return;
		case TA_GIFT_MINUS:
		case TA_GIFT_PLUS:
		{
			Int &amount = moneyToSend[ arg ];
			const Int held = (Int)ThePlayerList->getLocalPlayer()->getMoney()->countMoney();
			amount = max( 0, min( held, amount + ( action == TA_GIFT_PLUS ? TOUCH_GIFT_STEP : -TOUCH_GIFT_STEP ) ) );
			return;
		}
		case TA_GIFT_SEND:
			sendMoneyTo( arg );
			return;
		case TA_TO:
			theChatTo = arg;
			return;
		case TA_QUICK:
			touchQuick( arg );
			return;
		case TA_SEND:
			touchSend();
			return;
	}
}

/// a finger down or up on the sheet at x, y: a key runs when the finger lifts on the key it went down on
static Bool touchPress( Int x, Int y, Bool down )
{
	const TouchKey *key = touchKeyAt( x, y );
	if (down)
	{
		thePressedAction = key ? key->action : TA_NONE;
		thePressedArg = key ? key->arg : 0;
		return TRUE;
	}
	const Bool same = key != NULL && key->action == thePressedAction && key->arg == thePressedArg && key->action != TA_NONE;
	thePressedAction = TA_NONE;
	if (same)
		runTouchKey( key->action, key->arg );
	else if (theTouchPage == TOUCH_PAGE_PLAYERS && localWatching())
		TheInGameUI->clickObserverTab( x, y );	// a watcher's mute keys, drawObserverTab's
	return TRUE;
}

/// the sheet's own windows, made once a layout: the rows' list, the history and the line (the Communicator's
/// field, the look of the page's own chat line)
static void makeTouchWindows( void )
{
	if (theTouchRows != NULL || theWindow == NULL)
		return;
	ListboxData listData;
	memset( &listData, 0, sizeof( listData ) );
	listData.listLength = 200;
	// one column takes the whole width and needs no columnWidthPercentage.  The list box deletes that array
	// with itself, so it may never be one of ours: a static one here aborted Android's free()
	listData.columns = 1;
	listData.autoScroll = TRUE;
	listData.autoPurge = TRUE;
	listData.scrollIfAtEnd = TRUE;

	WinInstanceData inst;
	inst.init();
	BitSet( inst.m_style, GWS_SCROLL_LISTBOX | GWS_MOUSE_TRACK );
	inst.m_decoratedNameString = "Diplomacy.wnd:TouchRows";
	inst.m_id = (Int)TheNameKeyGenerator->nameToKey( inst.m_decoratedNameString );
	theTouchRows = TheWindowManager->gogoGadgetListBox( theWindow, WIN_STATUS_ENABLED, 0, 0, 1, 1, &inst, &listData, touchBody(), TRUE );
	if (theTouchRows)
	{
		theTouchRows->winSetDrawFunc( touchRowsDraw );
		theTouchRows->winSetInputFunc( touchRowsInput );
	}

	WinInstanceData chatInst;
	chatInst.init();
	BitSet( chatInst.m_style, GWS_SCROLL_LISTBOX | GWS_MOUSE_TRACK );
	chatInst.m_decoratedNameString = "Diplomacy.wnd:TouchChatList";
	chatInst.m_id = (Int)TheNameKeyGenerator->nameToKey( chatInst.m_decoratedNameString );
	theChatList = TheWindowManager->gogoGadgetListBox( theWindow, WIN_STATUS_ENABLED, 0, 0, 1, 1, &chatInst, &listData, touchBody(), TRUE );
	if (theChatList)
	{
		UIStyle::setMenuListBox( theChatList );
		GadgetListBoxSetFont( theChatList, touchBody() );
		GadgetListBoxSetMinRowHeight( theChatList, 0 );	// prose: a line its own height
	}
	theChatSeen = 0;

	GameWindow *model = TheWindowManager->winGetWindowFromId( theWindow, NAMEKEY( "Diplomacy.wnd:TextEntryChat" ) );
	WinInstanceData entryInst;
	entryInst.init();
	BitSet( entryInst.m_style, GWS_ENTRY_FIELD | GWS_MOUSE_TRACK );
	if (model)
	{
		WinInstanceData *look = model->winGetInstanceData();
		for (Int i = 0; i < MAX_DRAW_DATA; ++i)
		{
			entryInst.m_enabledDrawData[ i ] = look->m_enabledDrawData[ i ];
			entryInst.m_disabledDrawData[ i ] = look->m_disabledDrawData[ i ];
			entryInst.m_hiliteDrawData[ i ] = look->m_hiliteDrawData[ i ];
		}
	}
	entryInst.m_decoratedNameString = "Diplomacy.wnd:TouchChatEntry";
	entryInst.m_id = (Int)TheNameKeyGenerator->nameToKey( entryInst.m_decoratedNameString );
	EntryData entryData;
	memset( &entryData, 0, sizeof( entryData ) );
	const EntryData *modelData = model ? (const EntryData *)model->winGetUserData() : NULL;
	entryData.maxTextLen = modelData && modelData->maxTextLen > 0 ? modelData->maxTextLen : 128;
	theChatEntry = TheWindowManager->gogoGadgetTextEntry( theWindow, WIN_STATUS_ENABLED, 0, 0, 1, 1, &entryInst, &entryData, touchBody(), TRUE );
	if (theChatEntry)
	{
		// its box is the sheet's drawing: the field keeps only its words, white
		GadgetTextEntrySetEnabledColor( theChatEntry, WIN_COLOR_UNDEFINED );
		GadgetTextEntrySetEnabledBorderColor( theChatEntry, WIN_COLOR_UNDEFINED );
		GadgetTextEntrySetHiliteColor( theChatEntry, WIN_COLOR_UNDEFINED );
		GadgetTextEntrySetHiliteBorderColor( theChatEntry, WIN_COLOR_UNDEFINED );
		GadgetTextEntrySetDisabledColor( theChatEntry, WIN_COLOR_UNDEFINED );
		GadgetTextEntrySetDisabledBorderColor( theChatEntry, WIN_COLOR_UNDEFINED );
		theChatEntry->winSetEnabledTextColors( GameMakeColor( 255, 255, 255, 255 ), GameMakeColor( 0, 0, 0, 255 ) );
		theChatEntry->winSetHiliteTextColors( GameMakeColor( 255, 255, 255, 255 ), GameMakeColor( 0, 0, 0, 255 ) );
		theChatEntry->winSetDrawFunc( TheWindowManager->getTextEntryDrawFunc() );
		theChatEntry->winSetFont( touchBody() );
	}
}

/// before the slide in: the window over the safe area, the sheet's windows made
static void placeTouchSheet( void )
{
	TouchBox::place( theWindow, TouchBox::sheet( TRUE ).whole );
	makeTouchWindows();
	theTouchPage = TOUCH_PAGE_PLAYERS;
	thePressedAction = TA_NONE;
}

/// after ShowDiplomacy has shown its pages: every window of the desktop's hidden, the sheet's draw on
static void dressTouchSheet( void )
{
	const char *const desktop[] = { "Diplomacy.wnd:InGameParent", "Diplomacy.wnd:BuddiesParent", "Diplomacy.wnd:SoloParent",
		"Diplomacy.wnd:RadioButtonInGame", "Diplomacy.wnd:RadioButtonBuddies", "Diplomacy.wnd:ButtonHide" };
	for (Int each = 0; each < (Int)( sizeof( desktop ) / sizeof( desktop[ 0 ] ) ); ++each)
		if (GameWindow *window = TheWindowManager->winGetWindowFromId( theWindow, NAMEKEY( desktop[ each ] ) ))
			window->winHide( TRUE );
	theWindow->winSetDrawFunc( touchSheetDraw );
}

/// the Communicator on the phone, opened from the HUD's chat key
void Diplomacy_showCommunicator( void )
{
	if (!touchSheet() || !InGameChat_communicatorAvailable())
		return;
	if (!Diplomacy_isShown())
	{
		HideQuitMenu();
		ShowDiplomacy( FALSE );
	}
	if (Diplomacy_isShown())
		setTouchPage( TOUCH_PAGE_CHAT );
}

Bool Diplomacy_isShown( void )
{
	return theWindow != NULL && !theWindow->winIsHidden();
}

static void updateFunc( WindowLayout *layout, void *param )
{
	if (theAnimateWindowManager && TheGlobalData->m_animateWindows)
	{
		Bool wasFinished = theAnimateWindowManager->isFinished();
		theAnimateWindowManager->update();
		if (theAnimateWindowManager->isFinished() && !wasFinished && theAnimateWindowManager->isReversed())
			theWindow->winHide( TRUE );
	}

	// the metrics arrive twice a second; twice a second is as often as the numbers can change
	if (theWindow && !theWindow->winIsHidden() && TheGameClient->getFrame() % (LOGICFRAMES_PER_SECOND / 2) == 0)
		updateNetColumns();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static BriefingList theBriefingList;

//-------------------------------------------------------------------------------------------------
BriefingList* GetBriefingTextList(void)
{
	return &theBriefingList;
}

//-------------------------------------------------------------------------------------------------
void UpdateDiplomacyBriefingText(AsciiString newText, Bool clear)
{
	GameWindow *listboxSolo = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:ListboxSolo"));

	if (clear)
	{
		theBriefingList.clear();
		if (listboxSolo)
			GadgetListBoxReset(listboxSolo);
	}

	if (newText.isEmpty())
		return;

	if (std::find(theBriefingList.begin(), theBriefingList.end(), newText) != theBriefingList.end())
		return;

	theBriefingList.push_back(newText);
	if (!listboxSolo)
		return;

	UnicodeString translated = TheGameText->fetch(newText);

	Int numEntries = GadgetListBoxGetNumEntries(listboxSolo);
	GadgetListBoxAddEntryText(listboxSolo, translated, TheInGameUI->getMessageColor(numEntries%2), -1);
}

/// a Diplomacy.wnd button in the scheme's own pieces beside its painting, <TooltipImage>Tab<piece>{,H,P,D}:
/// one picture stretched over the button where the layout named EA's three
static void dressTabButton( GameWindow *button, const char *piece )
{
	if (button == NULL)	// a seat row past the layout's eight
		return;
	const ControlBarSchemeManager *schemes = TheControlBar->getControlBarSchemeManager();
	AsciiString name;
	GadgetButtonSetEnabledImage(button, schemes->getTabImage(piece));
	name.format("%sH", piece);
	GadgetButtonSetHiliteImage(button, schemes->getTabImage(name.str()));
	name.format("%sP", piece);
	GadgetButtonSetHiliteSelectedImage(button, schemes->getTabImage(name.str()));
	name.format("%sD", piece);
	GadgetButtonSetDisabledImage(button, schemes->getTabImage(name.str()));
}

/// one of the online Tab screen's two tabs (a radio button: the ends at their width, the middle repeated) in the
/// scheme's pieces, <TooltipImage>TabRadio{L,C,R}{,H,P,D}: up, under the pointer, open (the radio's selected
/// images, hilite 3 to 5) and disabled, the label gold under the pointer as the command tabs' glyphs are
static void dressTabRadio( GameWindow *radio )
{
	const ControlBarSchemeManager *schemes = TheControlBar->getControlBarSchemeManager();
	if (radio == NULL || schemes->getTabImage("RadioL") == NULL)	// a sheet without the pieces keeps EA's
		return;
	static const char *const ENDS[ 3 ] = { "L", "C", "R" };
	AsciiString name;
	for (Int i = 0; i < 3; ++i)
	{
		name.format("Radio%s", ENDS[i]);
		radio->winSetEnabledImage(i, schemes->getTabImage(name.str()));
		name.format("Radio%sH", ENDS[i]);
		radio->winSetHiliteImage(i, schemes->getTabImage(name.str()));
		name.format("Radio%sP", ENDS[i]);
		radio->winSetHiliteImage(i + 3, schemes->getTabImage(name.str()));
		name.format("Radio%sD", ENDS[i]);
		radio->winSetDisabledImage(i, schemes->getTabImage(name.str()));
	}
	radio->winSetEnabledTextColors(GameMakeColor(255, 255, 255, 255), GameMakeColor(0, 0, 0, 255));
	radio->winSetHiliteTextColors(GameMakeColor(242, 194, 48, 255), GameMakeColor(0, 0, 0, 255));
}

/// a list on the painting: no veil or rule of EA's, the well it stands in is the painting's, and its scroll
/// bar's arrows, thumb and groove (TAB_TRACK) in the scheme's pieces
static void dressListbox( GameWindow *listbox )
{
	if (listbox == NULL)
		return;
	GadgetListBoxSetEnabledColor(listbox, WIN_COLOR_UNDEFINED);
	GadgetListBoxSetEnabledBorderColor(listbox, WIN_COLOR_UNDEFINED);
	GadgetListBoxSetHiliteColor(listbox, WIN_COLOR_UNDEFINED);
	GadgetListBoxSetHiliteBorderColor(listbox, WIN_COLOR_UNDEFINED);
	GadgetListBoxSetDisabledColor(listbox, WIN_COLOR_UNDEFINED);
	GadgetListBoxSetDisabledBorderColor(listbox, WIN_COLOR_UNDEFINED);

	GameWindow *slider = GadgetListBoxGetSlider(listbox);
	if (slider == NULL)
		return;
	dressTabButton(GadgetListBoxGetUpButton(listbox), "Up");
	dressTabButton(GadgetListBoxGetDownButton(listbox), "Down");
	dressTabButton(GadgetSliderGetThumb(slider), "Thumb");
	const ControlBarSchemeManager *schemes = TheControlBar->getControlBarSchemeManager();
	const Image *top = schemes->getTabImage("TrackTop");
	const Image *bottom = schemes->getTabImage("TrackBottom");
	const Image *center = schemes->getTabImage("TrackCenter");
	const Image *smallCenter = schemes->getTabImage("TrackSmall");
	GadgetSliderSetEnabledImages(slider, top, bottom, center, smallCenter);
	GadgetSliderSetHiliteImages(slider, top, bottom, center, smallCenter);
	GadgetSliderSetDisabledImages(slider, top, bottom, center, smallCenter);
	// gogoGadgetSlider gives a listbox's slider the colour draw whatever its images
	slider->winSetDrawFunc(TheWindowManager->getVerticalSliderImageDrawFunc());
}

/// stand a control at lo..hi of the painting, in its texels at 1080 (1379x714), as a share of the window
static void placeInPanel( GameWindow *control, Int loX, Int loY, Int hiX, Int hiY )
{
	if (control == NULL)
		return;
	Int width, height, x, y, screenX, screenY, panelX, panelY;
	theWindow->winGetSize(&width, &height);
	theWindow->winGetScreenPosition(&panelX, &panelY);
	control->winGetPosition(&x, &y);
	control->winGetScreenPosition(&screenX, &screenY);
	control->winSetPosition(x + panelX + width * loX / 1379 - screenX, y + panelY + height * loY / 714 - screenY);
	control->winSetSize(width * (hiX - loX) / 1379, height * (hiY - loY) / 714);
}

/// the painting the page on show stands on: the Communicator's (<TooltipImage>TabComm) with its three wells,
/// else the In Game page's, or the campaign's (TabSolo) outside a network game
static void wearPanelPainting( Bool communicator )
{
	const ControlBarSchemeManager *schemes = TheControlBar->getControlBarSchemeManager();
	const Image *panel = schemes->getTabPanelImage();
	if (theWindow == NULL || panel == NULL)
		return;
	const Image *comm = communicator ? schemes->getTabImage("Comm") : NULL;
	const Image *solo = TheRecorder->isMultiplayer() ? NULL : schemes->getTabImage("Solo");
	theWindow->winSetEnabledImage(0, comm ? comm : solo ? solo : panel);
}

/// The Tab screen's controls on the scheme's painting (Tools/hud_command_bar.py tab_panel, TAB_BUTTONS): the
/// Main Menu, mute and money buttons in the side's pieces, the campaign's briefing list standing in the solo
/// painting's one well (y 99..608), and the Communicator's buddy list, chat and the line typed into it each in
/// its well of the TabComm painting (TAB_COMM_WELLS, 6 in), the line without EA's bright frame.
static void dressForPanel( void )
{
	dressTabButton(TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:ButtonHide")), "Exit");
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		dressTabButton(buttonMute[i], "Mute");
		dressTabButton(buttonUnMute[i], "Unmute");
		dressTabButton(buttonMoneyMinus[i], "Square");
		dressTabButton(buttonMoneyPlus[i], "Square");
		dressTabButton(buttonMoneySend[i], "Send");
	}
	dressTabRadio(radioButtonInGame);
	dressTabRadio(radioButtonBuddies);

	GameWindow *listboxSolo = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:ListboxSolo"));
	dressListbox(listboxSolo);
	if (listboxSolo)
	{
		Int width, height, x, y, screenX, screenY, panelX, panelY, listWidth, listHeight;
		theWindow->winGetSize(&width, &height);
		listboxSolo->winGetPosition(&x, &y);
		listboxSolo->winGetScreenPosition(&screenX, &screenY);
		theWindow->winGetScreenPosition(&panelX, &panelY);
		listboxSolo->winGetSize(&listWidth, &listHeight);
		listboxSolo->winSetPosition(x, y + panelY + height * 99 / 714 - screenY);
		listboxSolo->winSetSize(listWidth, height * (608 - 99) / 714);
	}

	// the Communicator, only where the sheet has its painting: a scheme without keeps EA's page as it was
	if (TheControlBar->getControlBarSchemeManager()->getTabImage("Comm") == NULL)
		return;
	GameWindow *listboxBuddies = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:ListboxBuddies"));
	GameWindow *listboxChat = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:ListboxBuddyChat"));
	GameWindow *entry = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:TextEntryChat"));
	dressListbox(listboxBuddies);
	dressListbox(listboxChat);
	// the page's own window first, over all three wells and clear of Main Menu, or a click on the lists' far
	// side (their scroll bars) would fall outside it
	placeInPanel(winBuddies, 8, 88, 1370, 620);
	placeInPanel(listboxBuddies, 22, 99, 1356, 312);
	placeInPanel(listboxChat, 22, 334, 1356, 550);
	if (entry)
	{
		GadgetTextEntrySetEnabledColor(entry, WIN_COLOR_UNDEFINED);
		GadgetTextEntrySetEnabledBorderColor(entry, WIN_COLOR_UNDEFINED);
		GadgetTextEntrySetHiliteColor(entry, WIN_COLOR_UNDEFINED);
		GadgetTextEntrySetHiliteBorderColor(entry, WIN_COLOR_UNDEFINED);
		GadgetTextEntrySetDisabledColor(entry, WIN_COLOR_UNDEFINED);
		GadgetTextEntrySetDisabledBorderColor(entry, WIN_COLOR_UNDEFINED);
		entry->winSetHiliteTextColors(GameMakeColor(255, 255, 255, 255), GameMakeColor(0, 0, 0, 255));
		entry->winSetDrawFunc(TheWindowManager->getTextEntryDrawFunc());
		placeInPanel(entry, 26, 567, 1352, 613);
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ShowDiplomacy( Bool immediate )
{
	if (!TheInGameUI->getInputEnabled() || TheGameLogic->isIntroMoviePlaying() || 
			TheGameLogic->isLoadingMap())
		return;
	

	if (TheInGameUI->isQuitMenuVisible())
		return;

	if (TheDisconnectMenu && TheDisconnectMenu->isScreenVisible())
		return;

	if (theWindow)
	{
		theWindow->winHide(FALSE);
		theWindow->winEnable(TRUE);
	}
	else
	{
		theLayout = TheWindowManager->winCreateLayout( "Diplomacy.wnd" );
		theWindow = theLayout->getFirstWindow();
		theLayout->setUpdate(updateFunc);
		theAnimateWindowManager = NEW AnimateWindowManager;
		radioButtonInGameID = TheNameKeyGenerator->nameToKey("Diplomacy.wnd:RadioButtonInGame");
		radioButtonBuddiesID = TheNameKeyGenerator->nameToKey("Diplomacy.wnd:RadioButtonBuddies");
		radioButtonInGame = TheWindowManager->winGetWindowFromId(NULL, radioButtonInGameID);
		radioButtonBuddies = TheWindowManager->winGetWindowFromId(NULL, radioButtonBuddiesID);
		winInGameID = TheNameKeyGenerator->nameToKey("Diplomacy.wnd:InGameParent");
		winBuddiesID = TheNameKeyGenerator->nameToKey("Diplomacy.wnd:BuddiesParent");
		winSoloID = TheNameKeyGenerator->nameToKey("Diplomacy.wnd:SoloParent");
		winInGame = TheWindowManager->winGetWindowFromId(NULL, winInGameID);
		winBuddies = TheWindowManager->winGetWindowFromId(NULL, winBuddiesID);
		winSolo = TheWindowManager->winGetWindowFromId(NULL, winSoloID);

		// on a phone the chat and the briefing are prose: their lines keep their own height, not a tap row's
		if (TouchUI_enabled())
		{
			GadgetListBoxSetMinRowHeight(TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:ListboxBuddyChat")), 0);
			GadgetListBoxSetMinRowHeight(TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:ListboxSolo")), 0);
		}

		if (!TheRecorder->isMultiplayer())
		{
			GameWindow *listboxSolo = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:ListboxSolo"));
			if (listboxSolo)
			{
				for (BriefingList::iterator it = theBriefingList.begin(); it != theBriefingList.end(); ++it)
				{
					UnicodeString translated = TheGameText->fetch(*it);
					Int numEntries = GadgetListBoxGetNumEntries(listboxSolo);
					GadgetListBoxAddEntryText(listboxSolo, translated, TheInGameUI->getMessageColor(numEntries%2), -1);
				}
			}
		}
	}
	theLayout->hide(FALSE);

	// A scheme with a painting of its own (<TooltipImage>TabPanel, Tools/hud_command_bar.py tab_panel) wears
	// it over the whole window, standing in the screen's top left corner, square on both edges, and the
	// Main Menu button steps out of the cut corner into the painting's socket (TAB_HIDE, 1160,650 of the
	// 1379x714 the window is at 1080).  A scheme without one (Classic) keeps EA's dark glass and blue rule
	// where the layout put them.
	const Image *panel = TheControlBar->getControlBarSchemeManager()->getTabPanelImage();
	if (panel)
	{
		// the campaign's briefing list wants the painting without the table's rows (<TooltipImage>TabSolo)
		const Image *solo = TheRecorder->isMultiplayer() ? NULL : TheControlBar->getControlBarSchemeManager()->getTabImage("Solo");
		theWindow->winSetEnabledImage(0, solo ? solo : panel);
		theWindow->winSetStatus(WIN_STATUS_IMAGE);
		theWindow->winSetPosition(0, 0);
		Int width, height;
		theWindow->winGetSize(&width, &height);
		GameWindow *hide = TheWindowManager->winGetWindowFromId(theWindow, NAMEKEY("Diplomacy.wnd:ButtonHide"));
		if (hide)
			hide->winSetPosition(width * 1160 / 1379, height * 650 / 714);
		if (TouchUI_enabled() && watchingTab())
			fitTabForTouch();
	}
	if (touchSheet())
		placeTouchSheet();

	radioButtonInGame->winHide(TRUE);
	radioButtonBuddies->winHide(TRUE);
	GadgetRadioSetSelection(radioButtonInGame, FALSE);
	if (TheRecorder->isMultiplayer())
	{
		winInGame->winHide(FALSE);
		winBuddies->winHide(TRUE);
		winSolo->winHide(TRUE);
	}
	else
	{
		winInGame->winHide(TRUE);
		winBuddies->winHide(TRUE);
		winSolo->winHide(FALSE);
	}

	theAnimateWindowManager->reset();
	if (!immediate && TheGlobalData->m_animateWindows)
		theAnimateWindowManager->registerGameWindow( theWindow, WIN_ANIMATION_SLIDE_TOP, TRUE, 200 );

	TheInGameUI->registerWindowLayout(theLayout);
	grabWindowPointers();
	if (panel)
		dressForPanel();
	PopulateInGameDiplomacyPopup();

	if (theDefaultDraw == NULL && observerTabDraw != theWindow->winGetDrawFunc())
		theDefaultDraw = theWindow->winGetDrawFunc();
	if (watchingTab())
	{
		winInGame->winHide(TRUE);
		theWindow->winSetDrawFunc(observerTabDraw);
	}
	else if (theDefaultDraw)
		theWindow->winSetDrawFunc(theDefaultDraw);

	if(TheGameSpyInfo && TheGameSpyInfo->getLocalProfileID() != 0)
	{
		radioButtonInGame->winHide(FALSE);
		radioButtonBuddies->winHide(FALSE);
		InitBuddyControls(1);
		PopulateOldBuddyMessages();
		updateBuddyInfo();
	}
	if (touchSheet())
		dressTouchSheet();
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ResetDiplomacy( void )
{
	if(theLayout)
	{
		TheInGameUI->unregisterWindowLayout(theLayout);
		theLayout->destroyWindows();
		theLayout->deleteInstance();
		InitBuddyControls(-1);
	}
	theLayout = NULL;
	theWindow = NULL;
	// the sheet's own windows went with the layout's
	theTouchRows = theChatList = theChatEntry = NULL;
	theTouchWords.clear();
	theTouchKeys.clear();
	theChatSeen = 0;
	theRowFirst = theRowCarry = 0;
	if (theTabTitle && TheDisplayStringManager)
		TheDisplayStringManager->freeDisplayString(theTabTitle);
	theTabTitle = NULL;
	if (theAnimateWindowManager)
		delete theAnimateWindowManager;
	theAnimateWindowManager = NULL;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void HideDiplomacy( Bool immediate )
{
	releaseWindowPointers();
	// the Communicator's line lets the soft keyboard go
	if (theChatEntry && TheWindowManager->winGetFocus() == theChatEntry)
		TheWindowManager->winSetFocus( NULL );
	if (theWindow)
	{
		if (immediate || !TheGlobalData->m_animateWindows)
		{
			theWindow->winHide(TRUE);
			theWindow->winEnable(FALSE);
		}
		else
		{
			if (theAnimateWindowManager->isFinished())
				theAnimateWindowManager->reverseAnimateWindow();
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ToggleDiplomacy( Bool immediate )
{
	// If we bring this up, let's hide the quit menu
	HideQuitMenu();

	if (theWindow)
	{
		Bool show = theWindow->winIsHidden();
		if (show)
			ShowDiplomacy( immediate );
		else
			HideDiplomacy( immediate );
	}
	else
	{
		ShowDiplomacy( immediate );
	}
}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType DiplomacyInput( GameWindow *window, UnsignedInt msg,
																			WindowMsgData mData1, WindowMsgData mData2 )
{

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
					HideDiplomacy();
					return MSG_HANDLED;
					//return MSG_IGNORED;
				}  // end escape

			}  // end switch( key )

			return MSG_HANDLED;

		}  // end char

		// --------------------------------------------------------------------------------------------
		// a watcher's mute keys, drawn by InGameUI over his painting
		case GWM_LEFT_DOWN:
		case GWM_LEFT_UP:
		{
			// the phone's sheet: its keys, drawn by touchSheetDraw
			if (touchSheet())
				return touchPress(LOLONGTOSHORT(mData1), HILONGTOSHORT(mData1), msg == GWM_LEFT_DOWN) ? MSG_HANDLED : MSG_IGNORED;
			if (!watchingTab())
				return MSG_IGNORED;
			const Int x = LOLONGTOSHORT(mData1), y = HILONGTOSHORT(mData1);
			// a phone's BACK, the sheet's and no window's: pressed and lifted on it, the screen closes as Escape closes it
			if (TouchUI_enabled())
			{
				const Bool onBack = TouchBox::holds(TouchBox::sheet(TRUE).back, x, y);
				if (msg == GWM_LEFT_DOWN)
				{
					theTabBackDown = onBack;
					return MSG_HANDLED;
				}
				const Bool close = theTabBackDown && onBack;
				theTabBackDown = FALSE;
				if (close)
				{
					HideDiplomacy();
					return MSG_HANDLED;
				}
			}
			if (msg == GWM_LEFT_UP)
				TheInGameUI->clickObserverTab(x, y);
			return MSG_HANDLED;
		}

		// --------------------------------------------------------------------------------------------
		// the wheel over a row's money controls moves its amount; every control there lets it through
		case GWM_WHEEL_UP:
		case GWM_WHEEL_DOWN:
		{
			Int row = moneyRowAt(LOLONGTOSHORT(mData1), HILONGTOSHORT(mData1));
			if (row < 0)
				return MSG_IGNORED;
			adjustMoneyToSend(row, msg == GWM_WHEEL_UP ? 1 : -1);
			return MSG_HANDLED;
		}

	}

	return MSG_IGNORED;

}  // end DiplomacyInput

//-------------------------------------------------------------------------------------------------
WindowMsgHandledType DiplomacySystem( GameWindow *window, UnsignedInt msg, 
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	if(BuddyControlSystem(window, msg, mData1, mData2) == MSG_HANDLED)
	{
		return MSG_HANDLED;
	}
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
		// the phone's Communicator: Enter or the soft keyboard's Done in its line sends it, as SEND does
		case GEM_EDIT_DONE:
		{
			if (theChatEntry == NULL || (GameWindow *)mData1 != theChatEntry)
				return MSG_IGNORED;
			touchSend();
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{
			// if we're given the opportunity to take the keyboard focus we must say we don't want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = FALSE;

			return MSG_HANDLED;
		}//case GWM_INPUT_FOCUS:

		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{
			GameWindow *control = (GameWindow *)mData1;
			NameKeyType controlID = (NameKeyType)control->winGetWindowId();
			static NameKeyType buttonHideID = NAMEKEY( "Diplomacy.wnd:ButtonHide" );
			if (controlID == buttonHideID)
			{
				HideDiplomacy( FALSE );
			}
			else if( controlID == radioButtonInGameID)
			{
				winInGame->winHide(FALSE);
				winBuddies->winHide(TRUE);
				wearPanelPainting(FALSE);
			}
			else if( controlID == radioButtonBuddiesID)
			{
				winInGame->winHide(TRUE);
				winBuddies->winHide(FALSE);
				wearPanelPainting(TRUE);
			}

			for (Int i=0; i<MAX_SLOTS; ++i)
			{
				if (controlID == buttonMuteID[i] && slotNumInRow[i] >= 0)
				{
					TheGameInfo->getSlot(slotNumInRow[i])->mute(TRUE);
					PopulateInGameDiplomacyPopup();
					break;
				}
				if (controlID == buttonUnMuteID[i] && slotNumInRow[i] >= 0)
				{
					TheGameInfo->getSlot(slotNumInRow[i])->mute(FALSE);
					PopulateInGameDiplomacyPopup();
					break;
				}
				if (slotNumInRow[i] < 0)
					continue;
				if (controlID == buttonMoneyMinusID[i])
				{
					adjustMoneyToSend(i, -1);
					break;
				}
				if (controlID == buttonMoneyPlusID[i])
				{
					adjustMoneyToSend(i, 1);
					break;
				}
				if (controlID == buttonMoneySendID[i])
				{
					sendMoney(i);
					break;
				}
			}
			break;

		}  // end button selected

		//---------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}  // end switch( msg )

	return MSG_HANDLED;

}  // end DiplomacySystem

void PopulateInGameDiplomacyPopup( void )
{
	if (!TheGameInfo)
		return;

	const Bool mayGive = mayGiveMoney();
	if (staticTextMoneyTitle)
		staticTextMoneyTitle->winHide(!mayGive);

	Int rowNum = 0;
	for (Int slotNum=0; slotNum<MAX_SLOTS; ++slotNum)
	{
		const GameSlot *slot = TheGameInfo->getConstSlot(slotNum);
		if (slot && slot->isOccupied())
		{
			const Bool isInGame = seatInGame(slot, slotNum);
			Player *player = playerInSlot(slotNum);
			// a seat the match made no Player for has no row, as on the touch sheet (drawTouchPlayers)
			if (player == NULL)
			{
				DEBUG_LOG(("DIPLOMACY frame %d: seat %d has no player, state %d template %d team %d, game mode %d\n", TheGameLogic->getFrame(),
					slotNum, (Int)slot->getState(), slot->getPlayerTemplate(), slot->getTeamNumber(), (Int)TheGameLogic->getGameMode()));
				continue;
			}

			if (slot->isHuman() && TheGameInfo->getLocalSlotNum() != slotNum && isInGame)
			{
				// show mute button
				if (buttonMute[rowNum])
				{
					buttonMute[rowNum]->winHide(slot->isMuted());
				}
				if (buttonUnMute[rowNum])
				{
					buttonUnMute[rowNum]->winHide(!slot->isMuted());
				}
			}
			else
			{
				// can't mute self, AI players, or MIA humans
				if (buttonMute[rowNum])
					buttonMute[rowNum]->winHide(TRUE);
				if (buttonUnMute[rowNum])
					buttonUnMute[rowNum]->winHide(TRUE);
			}

			Color playerColor = TheMultiplayerSettings->getColor(slot->getApparentColor())->getColor();
			Color backColor = GameMakeColor(0, 0, 0, 255);

			if (staticTextPlayer[rowNum])
			{
				staticTextPlayer[rowNum]->winSetEnabledTextColors( playerColor, backColor );
				UnicodeString shown = slot->getName();
				badgeNickInRow[rowNum].clear();
				if (slot->isHuman())
					badgeNickInRow[rowNum] = OnlineNickBytes( shown );		// no card unless online: no badges
				// a network player's platform before his name, the room for it in spaces
				platformInRow[rowNum] = TheRecorder->isMultiplayer() ? LobbySlotPlatform(slot) : 0;
				if (platformInRow[rowNum])
				{
					UnicodeString spaced = platformSpaces(staticTextPlayer[rowNum], platformInRow[rowNum]);
					spaced.concat(shown);
					shown = spaced;
				}
				GadgetStaticTextSetText(staticTextPlayer[rowNum], shown);
			}
			if (staticTextSide[rowNum])
			{
				staticTextSide[rowNum]->winSetEnabledTextColors( playerColor, backColor );
				GadgetStaticTextSetText(staticTextSide[rowNum], slot->getApparentPlayerTemplateDisplayName() );
			}
			if (staticTextTeam[rowNum])
			{
				staticTextTeam[rowNum]->winSetEnabledTextColors( playerColor, backColor );
				GadgetStaticTextSetText(staticTextTeam[rowNum], seatTeamText(slot) );
			}
			if (staticTextStatus[rowNum])
			{
				staticTextStatus[rowNum]->winHide(FALSE);
				Color stateColor;
				const char *stateKey = seatStateKey(isInGame, player, stateColor);
				staticTextStatus[rowNum]->winSetEnabledTextColors( stateColor, backColor );
				GadgetStaticTextSetText(staticTextStatus[rowNum], TheGameText->fetch(stateKey));
			}

			const Bool canGiveTo = mayGiveTo(slotNum, player, mayGive);
			GameWindow *money[] = { buttonMoneyMinus[rowNum], staticTextMoney[rowNum], buttonMoneyPlus[rowNum], buttonMoneySend[rowNum] };
			for (Int c = 0; c < 4; ++c)
				if (money[c])
					money[c]->winHide(!canGiveTo);

			slotNumInRow[rowNum] = slotNum;
			showMoneyToSend(rowNum);
			++rowNum;
		}
	}

	while (rowNum < MAX_SLOTS)
	{
		slotNumInRow[rowNum] = -1;
		if (staticTextPlayer[rowNum])
			staticTextPlayer[rowNum]->winHide(TRUE);
		if (staticTextSide[rowNum])
			staticTextSide[rowNum]->winHide(TRUE);
		if (staticTextTeam[rowNum])
			staticTextTeam[rowNum]->winHide(TRUE);
		if (staticTextStatus[rowNum])
			staticTextStatus[rowNum]->winHide(TRUE);
		if (buttonMute[rowNum])
			buttonMute[rowNum]->winHide(TRUE);
		if (buttonUnMute[rowNum])
			buttonUnMute[rowNum]->winHide(TRUE);
		GameWindow *money[] = { buttonMoneyMinus[rowNum], staticTextMoney[rowNum], buttonMoneyPlus[rowNum], buttonMoneySend[rowNum] };
		for (Int c = 0; c < 4; ++c)
			if (money[c])
				money[c]->winHide(TRUE);

		++rowNum;
	}
	updateNetColumns();
}



