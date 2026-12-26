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
#include "GameClient/UIStyle.h"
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
static const Int SEAT_ROWS = 8;										///< Diplomacy.wnd's rows; the seats past them are reached with the wheel
static Int seatsScrolledPast = 0;									///< how many seats stand above the first row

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
static Bool watchingTab( void )
{
	const Player *local = ThePlayerList->getLocalPlayer();
	return local != NULL && !local->isPlayerActive() && TheRecorder->isMultiplayer()
		&& TheControlBar->getControlBarSchemeManager()->getTabPanelImage() != NULL;
}

static void observerTabDraw( GameWindow *window, WinInstanceData *instData )
{
	if (theDefaultDraw)
		theDefaultDraw(window, instData);
	IRegion2D panel;
	Int width, height;
	window->winGetScreenPosition(&panel.lo.x, &panel.lo.y);
	window->winGetSize(&width, &height);
	panel.hi.x = panel.lo.x + width;
	panel.hi.y = panel.lo.y + height;
	TheInGameUI->drawObserverTab(panel);
}

/// seats listed below the last row: PopulateInGameDiplomacyPopup numbers them on past the window's own
static Int seatsBelowRows( void )
{
	Int below = 0;
	while (SEAT_ROWS + below < MAX_SLOTS && slotNumInRow[SEAT_ROWS + below] >= 0)
		++below;
	return below;
}

static Bool seatListOverflows( void )
{
	return !winInGame->winIsHidden() && seatsScrolledPast + seatsBelowRows() > 0;
}

/// the In Game page, with a bar beside its rows once there are more seats than rows
static void seatListDraw( GameWindow *window, WinInstanceData *instData )
{
	if (theDefaultDraw)
		theDefaultDraw(window, instData);
	GameWindow *first = staticTextPlayer[0], *last = staticTextPlayer[SEAT_ROWS - 1];
	if (first == NULL || last == NULL || !seatListOverflows())
		return;
	static const Color GROOVE = GameMakeColor(0, 0, 0, 160), THUMB = GameMakeColor(196, 196, 196, 255);
	Int panelX, panelY, panelWidth, panelHeight, x, top, bottom, rowWidth, rowHeight;
	theWindow->winGetScreenPosition(&panelX, &panelY);
	theWindow->winGetSize(&panelWidth, &panelHeight);
	first->winGetScreenPosition(&x, &top);
	last->winGetScreenPosition(&x, &bottom);
	last->winGetSize(&rowWidth, &rowHeight);
	bottom += rowHeight;
	const Int barX = panelX + panelWidth * 1348 / 1379, barWidth = max(3, panelWidth * 6 / 1379);
	const Int seats = seatsScrolledPast + SEAT_ROWS + seatsBelowRows(), tall = bottom - top;
	TheDisplay->drawFillRect(barX, top, barWidth, tall, GROOVE);
	TheDisplay->drawFillRect(barX, top + tall * seatsScrolledPast / seats, barWidth, tall * SEAT_ROWS / seats, THUMB);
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
	}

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
	seatsScrolledPast = 0;
	if (panel)
		dressForPanel();
	PopulateInGameDiplomacyPopup();

	if (theDefaultDraw == NULL)
		theDefaultDraw = theWindow->winGetDrawFunc();
	if (watchingTab())
	{
		winInGame->winHide(TRUE);
		theWindow->winSetDrawFunc(observerTabDraw);
	}
	else
		theWindow->winSetDrawFunc(seatListDraw);

	if(TheGameSpyInfo && TheGameSpyInfo->getLocalProfileID() != 0)
	{
		radioButtonInGame->winHide(FALSE);
		radioButtonBuddies->winHide(FALSE);
		InitBuddyControls(1);
		PopulateOldBuddyMessages();
		updateBuddyInfo();
	}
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
	if (theAnimateWindowManager)
		delete theAnimateWindowManager;
	theAnimateWindowManager = NULL;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void HideDiplomacy( Bool immediate )
{
	releaseWindowPointers();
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
			if (!watchingTab())
				return MSG_IGNORED;
			const Int x = LOLONGTOSHORT(mData1), y = HILONGTOSHORT(mData1);
			if (msg == GWM_LEFT_UP)
				TheInGameUI->clickObserverTab(x, y);
			return MSG_HANDLED;
		}

		// --------------------------------------------------------------------------------------------
		// the wheel over a row's money controls moves its amount, anywhere else it moves the list; every
		// control there lets it through
		case GWM_WHEEL_UP:
		case GWM_WHEEL_DOWN:
		{
			Int row = moneyRowAt(LOLONGTOSHORT(mData1), HILONGTOSHORT(mData1));
			if (row < 0)
			{
				if (!seatListOverflows())
					return MSG_IGNORED;
				if (msg == GWM_WHEEL_UP && seatsScrolledPast > 0)
					--seatsScrolledPast;
				else if (msg == GWM_WHEEL_DOWN && seatsBelowRows() > 0)
					++seatsScrolledPast;
				PopulateInGameDiplomacyPopup();
				return MSG_HANDLED;
			}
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

	Int rowNum = 0, seatsPassed = 0;
	for (Int slotNum=0; slotNum<MAX_SLOTS; ++slotNum)
	{
		const GameSlot *slot = TheGameInfo->getConstSlot(slotNum);
		if (slot && slot->isOccupied())
		{
			const Bool isInGame = seatInGame(slot, slotNum);
			Player *player = playerInSlot(slotNum);
			// a seat the match made no Player for has no row
			if (player == NULL)
			{
				DEBUG_LOG(("DIPLOMACY frame %d: seat %d has no player, state %d template %d team %d, game mode %d\n", TheGameLogic->getFrame(),
					slotNum, (Int)slot->getState(), slot->getPlayerTemplate(), slot->getTeamNumber(), (Int)TheGameLogic->getGameMode()));
				continue;
			}
			if (seatsPassed++ < seatsScrolledPast)
				continue;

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



