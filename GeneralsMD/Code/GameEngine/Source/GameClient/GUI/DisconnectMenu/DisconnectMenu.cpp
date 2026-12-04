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

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/DisconnectMenu.h"
#include "GameClient/GUICallbacks.h"
#include "Common/GlobalData.h"
#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GameText.h"
#include "GameClient/MenuBoxParts.h"
#include "GameClient/TouchBox.h"
#include "GameClient/Mouse.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"

//-------------------------------------------------------------------------------------------------
// The disconnect box in the menu language (docs/plans/MENU-REDESIGN.md, package 5; the boxes
// README's boxes-3 and -3b).  EA's screen had seven fixed rows, one a seat whatever it was doing;
// the engine seats 32.  The menu keeps what the disconnect manager tells it per seat and draws one
// list: a row for each seat that has gone quiet or is rejoining (its state, the seconds before it
// leaves the lockstep as a draining figure, the vote key and the votes against the count that drops
// it), two seats to a line past eight, everyone still talking on lines of names under them, the
// chat, and the chat line with QUIT GAME in the foot.  No key is lit: Enter must never leave a match.
//-------------------------------------------------------------------------------------------------

static const Color chatNormalColor =  GameMakeColor(255,0,0,255);
static const char *TEXT_DISPLAY = "DisconnectScreen.wnd:ListboxTextDisplay";

DisconnectMenu *TheDisconnectMenu = NULL;

DisconnectBoxSize DisconnectBoxSizeFor(Int waiting, Int connectedLines, Bool hostRow) {
	DisconnectBoxSize size;
	size.halves = waiting > 8;
	Int rows = size.halves ? (waiting + 1) / 2 : waiting;
	const Int fixed = UIStyle::BOX_HEAD + 20 + DISCONNECT_HEADS + (hostRow ? DISCONNECT_ROW : 0)
		+ connectedLines * DISCONNECT_CONNECTED_LINE + 16 + 20 + 12 + UIStyle::BOX_FOOT;
	const Int most = max(0, (DISCONNECT_BOX_MAX - fixed - 2 * DISCONNECT_CHAT_LINE) / DISCONNECT_ROW);
	rows = min(rows, most);
	size.rows = rows;
	size.shown = size.halves ? min(waiting, 2 * rows) : rows;
	const Int rest = fixed + rows * DISCONNECT_ROW;
	size.chatLines = max(2, min(4, (DISCONNECT_BOX_MAX - rest) / DISCONNECT_CHAT_LINE));
	size.height = rest + size.chatLines * DISCONNECT_CHAT_LINE;
	return size;
}

DisconnectMenu::DisconnectMenu() {
	m_disconnectManager = NULL;
	m_menuState = DISCONNECTMENUSTATETYPE_SCREENOFF;
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		m_seats[i].state = SEAT_NONE;
		m_seats[i].msLeft = m_seats[i].msFull = m_seats[i].votes = 0;
		m_seats[i].voted = FALSE;
		m_seats[i].voteKey = MenuBox::region(0, 0, 0, 0);
	}
	m_votesToDrop = 0;
	m_hostRow = FALSE;
	m_hostSeconds = 0;
	m_chatCount = 0;
}

DisconnectMenu::~DisconnectMenu() {
	/* The window outlives the menu: its layout is made once and kept.  A screen still up when the match's
		 network went away stayed over the shell with its rows hidden, an empty frame whose Quit led nowhere.
		 The engine's own shutdown deletes the network after the window manager has gone. */
	if (TheWindowManager != NULL) {
		HideDisconnectWindow();
	}
}

void DisconnectMenu::init() {
	m_disconnectManager = NULL;
	HideDisconnectWindow();
	m_menuState = DISCONNECTMENUSTATETYPE_SCREENOFF;
}

void DisconnectMenu::attachDisconnectManager(DisconnectManager *disconnectManager) {
	m_disconnectManager = disconnectManager;
}

void DisconnectMenu::showScreen() {
	HideDiplomacy();
	HideInGameChat();
	HideQuitMenu();
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		m_seats[i].voted = FALSE;
	}
	m_chatCount = 0;
	ShowDisconnectWindow();
	m_menuState = DISCONNECTMENUSTATETYPE_SCREENON;
}

void DisconnectMenu::hideScreen() {
	HideDisconnectWindow();
	m_menuState = DISCONNECTMENUSTATETYPE_SCREENOFF;
}

void DisconnectMenu::setSeat(Int slot, SeatState state) {
	if (slot < 0 || slot >= MAX_SLOTS)
		return;
	m_seats[slot].state = state;
}

void DisconnectMenu::setPlayerName(Int playerNum, UnicodeString name) {
	if (playerNum < 0 || playerNum >= MAX_SLOTS)
		return;
	m_seats[playerNum].name = name;
	setSeat(playerNum, name.getLength() > 0 ? SEAT_TALKING : SEAT_NONE);
}

void DisconnectMenu::setPlayerTimeoutTime(Int playerNum, time_t newTime) {
	if (playerNum < 0 || playerNum >= MAX_SLOTS || m_seats[playerNum].state == SEAT_NONE)
		return;
	m_seats[playerNum].msLeft = (Int)newTime;
	setSeat(playerNum, SEAT_TALKING);
}

void DisconnectMenu::setPlayerReconnectTime(Int playerNum, UnicodeString name, time_t msLeft) {
	if (playerNum < 0 || playerNum >= MAX_SLOTS)
		return;
	Seat &seat = m_seats[playerNum];
	seat.name = name;
	/* The manager waits on a seat two ways, and says which only through the time it gives: one gone
		 quiet counts down from NetworkSilentPlayerDropTime, one readmitted and replaying the match up to
		 the room is held longer than that (DisconnectManager::timeBeforeDrop). */
	const Int drop = (Int)TheGlobalData->m_networkSilentPlayerDropTime;
	const SeatState state = ((Int)msLeft > drop) ? SEAT_REJOINING : SEAT_SILENT;
	if (state != seat.state)
		seat.msFull = (state == SEAT_SILENT) ? drop : (Int)msLeft;
	seat.msFull = max(seat.msFull, (Int)msLeft);
	seat.msLeft = (Int)msLeft;
	seat.state = state;
}

void DisconnectMenu::showPlayerControls(Int slot) {
	if (slot >= 0 && slot < MAX_SLOTS && m_seats[slot].state == SEAT_NONE && m_seats[slot].name.getLength() > 0)
		setSeat(slot, SEAT_TALKING);
}

void DisconnectMenu::hidePlayerControls(Int slot) {
	setSeat(slot, SEAT_NONE);
}

void DisconnectMenu::showPacketRouterTimeout() {
	m_hostRow = TRUE;
	m_hostSeconds = 0;
}

void DisconnectMenu::hidePacketRouterTimeout() {
	m_hostRow = FALSE;
}

void DisconnectMenu::setPacketRouterTimeoutTime(time_t newTime) {
	m_hostSeconds = (Int)((newTime + 999) / 1000);
}

void DisconnectMenu::addChat(UnicodeString text, Bool system) {
	if (m_chatCount == CHAT_KEPT) {
		for (Int i = 1; i < CHAT_KEPT; ++i) {
			m_chat[i - 1] = m_chat[i];
			m_chatSystem[i - 1] = m_chatSystem[i];
		}
		--m_chatCount;
	}
	m_chat[m_chatCount] = text;
	m_chatSystem[m_chatCount] = system;
	++m_chatCount;

	// the layout's list box keeps the whole conversation, as EA's did, for anything that reads it
	GameWindow *display = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey(TEXT_DISPLAY));
	if (display != NULL) {
		GadgetListBoxAddEntryText(display, text, chatNormalColor, -1, -1);
	}
}

void DisconnectMenu::sendChat(UnicodeString text) {
	TheNetwork->sendDisconnectChat(text);
}

void DisconnectMenu::showChat(UnicodeString text) {
	addChat(text, FALSE);
}

void DisconnectMenu::quitGame() {
	TheNetwork->quitGame();
}

void DisconnectMenu::removePlayer(Int slot, UnicodeString playerName, Bool mayComeBack) {
	hidePlayerControls(slot);
	UnicodeString text;
	text.format(TheGameText->fetch(mayComeBack ? "Network:PlayerLostConnection" : "Network:PlayerLeftGame"), playerName.str());
	addChat(text, TRUE);
}

void DisconnectMenu::voteForPlayer(Int slot) {
	DEBUG_LOG(("Casting vote for disconnect slot %d\n", slot));
	if (slot >= 0 && slot < MAX_SLOTS)
		m_seats[slot].voted = TRUE;
	TheNetwork->voteForPlayerDisconnect(slot); // Do this next.
}

void DisconnectMenu::updateVotes(Int slot, Int votes, Int votesToDrop) {
	if (slot < 0 || slot >= MAX_SLOTS)
		return;
	m_seats[slot].votes = votes;
	if (votesToDrop > 0)
		m_votesToDrop = votesToDrop;
}

Bool DisconnectMenu::voteAt(Int x, Int y) {
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		const Seat &seat = m_seats[i];
		if ((seat.state == SEAT_SILENT || seat.state == SEAT_REJOINING) && !seat.voted
				&& x >= seat.voteKey.lo.x && x < seat.voteKey.hi.x && y >= seat.voteKey.lo.y && y < seat.voteKey.hi.y) {
			voteForPlayer(i);
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
// drawing
//-------------------------------------------------------------------------------------------------

/// a seat's colour: the disconnect slots skip the local player's own
static Color seatColour(Int slot) {
	if (TheGameInfo == NULL || TheMultiplayerSettings == NULL)
		return UIStyle::MUTED;
	const Int local = TheGameInfo->getLocalSlotNum();
	const Int gameSlot = (local >= 0 && slot >= local) ? slot + 1 : slot;
	const GameSlot *game = TheGameInfo->getConstSlot(gameSlot);
	const MultiplayerColorDefinition *def = game ? TheMultiplayerSettings->getColor(game->getApparentColor()) : NULL;
	return def ? def->getColor() : UIStyle::MUTED;
}

static UnicodeString figureText(const Int ms, Bool rejoining) {
	const Int seconds = max(0, (ms + 999) / 1000);
	UnicodeString text;
	if (rejoining)
		text.format(u"%d:%02d", seconds / 60, seconds % 60);
	else
		text.format(u"%d s", seconds);
	return text;
}

//-------------------------------------------------------------------------------------------------
// Touch mode (docs/plans/ANDROID-TOUCH-MENUS.md): the box's 1080 design drawn at the scale that fills
// the safe area's width (or its height, for a tall box), centred in it, its type in dp to match, so a
// row is about 46 dp and VOTE fills it; QUIT and the chat line take 60 of the foot's 84.  The b*
// helpers are UIStyle's board calls when the flag is off, so the desktop box is what it was.
//-------------------------------------------------------------------------------------------------
static Bool s_touchFit = FALSE;
static Real s_touchScale = 1.0f, s_touchX = 0.0f, s_touchY = 0.0f;

/// the scale from the box's width, before its height is known (the connected names wrap by it)
static void touchFitStart() {
	s_touchFit = TouchUI_enabled();
	if (!s_touchFit)
		return;
	const IRegion2D s = TouchBox::safe();
	s_touchScale = (Real)(s.hi.x - s.lo.x) / (Real)UIStyle::BOX_LIST;
	s_touchX = (Real)s.lo.x - (Real)((UIStyle::BOARD_WIDTH - UIStyle::BOX_LIST) / 2) * s_touchScale;
	s_touchY = (Real)s.lo.y;
}

/// the box known: the scale down to the height when it is tall, the box centred.  ponytail: the names
/// were wrapped at the width's scale, so a box tall enough to shrink can run a name line a little long
static void touchFitFinish(const IRegion2D &at1080) {
	if (!s_touchFit)
		return;
	const IRegion2D s = TouchBox::safe();
	const Real w = (Real)(at1080.hi.x - at1080.lo.x), h = (Real)(at1080.hi.y - at1080.lo.y);
	s_touchScale = min((Real)(s.hi.x - s.lo.x) / w, (Real)(s.hi.y - s.lo.y) / h);
	s_touchX = (Real)s.lo.x + ((Real)(s.hi.x - s.lo.x) - w * s_touchScale) * 0.5f - (Real)at1080.lo.x * s_touchScale;
	s_touchY = (Real)s.lo.y + ((Real)(s.hi.y - s.lo.y) - h * s_touchScale) * 0.5f - (Real)at1080.lo.y * s_touchScale;
}

static Int bx(Real v) { return s_touchFit ? (Int)floor(s_touchX + v * s_touchScale + 0.5f) : UIStyle::boardX(v); }
static Int by(Real v) { return s_touchFit ? (Int)floor(s_touchY + v * s_touchScale + 0.5f) : UIStyle::boardY(v); }
static Int bpx(Real v) {
	if (!s_touchFit)
		return UIStyle::px(v);
	const Int p = (Int)floor(v * s_touchScale + 0.5f);
	return (p == 0 && v != 0.0f) ? 1 : p;
}
static IRegion2D brect(Int l, Int t, Int r, Int b) {
	if (!s_touchFit)
		return UIStyle::boardRect(l, t, r, b);
	return MenuBox::region(bx((Real)l), by((Real)t), bx((Real)r), by((Real)b));
}
static IRegion2D bon(const IRegion2D &r1080) { return brect(r1080.lo.x, r1080.lo.y, r1080.hi.x, r1080.hi.y); }
static void bplace(GameWindow *window, const IRegion2D &r1080) {
	if (s_touchFit)
		TouchBox::place(window, bon(r1080));
	else
		MenuBox::place(window, r1080);
}
/// menuFont, or in touch mode Arial at the same size on the box's scale in dp, never under 13
static GameFont *bfont(Int px1080, Bool bold = FALSE) {
	if (!s_touchFit)
		return UIStyle::menuFont(px1080, bold);
	return TouchUI_font(max(TOUCH_TEXT_SMALL_DP, (Real)px1080 * s_touchScale / TouchUI_pixelsPerDp()), bold);
}
/// QUIT in the foot: the desktop's key, or in touch mode 60 of the foot's 84 and 200 dp wide
static IRegion2D quitKey1080(const IRegion2D &at1080) {
	if (!s_touchFit)
		return UIStyle::boxKeyRect1080(at1080, 0);
	const Int w = (Int)ceil((Real)TouchUI_primaryKeyWidth() / s_touchScale);
	return MenuBox::region(at1080.hi.x - UIStyle::BOX_PAD - w, at1080.hi.y - 74, at1080.hi.x - UIStyle::BOX_PAD, at1080.hi.y - 14);
}
/// the chat line left of QUIT, as tall as it
static IRegion2D entry1080(const IRegion2D &at1080, const IRegion2D &quit) {
	return MenuBox::region(at1080.lo.x + UIStyle::BOX_PAD, quit.lo.y, quit.lo.x - 16, quit.hi.y);
}

/// the drop's drain: a faint track, white as far as the time left goes
static void drain(Int x0, Int x1, Int cy, Real share) {
	const Int h = max(2, bpx(4.0f));
	share = max(0.0f, min(1.0f, share));
	TheDisplay->drawFillRect(x0, cy - h / 2, x1 - x0, h, UIStyle::withAlpha(UIStyle::FRAME, 90));
	TheDisplay->drawFillRect(x0, cy - h / 2, REAL_TO_INT((x1 - x0) * share), h, GameMakeColor(255, 255, 255, 200));
}

/// VOTE TO DROP: an edged key; once pressed, the EDGE wash and VOTED.  Never cyan: Quit is never lit
static void voteKey(const IRegion2D &r, DisplayString *word, Bool voted, Bool hovered) {
	MenuBox::fill(r, GameMakeColor(0, 0, 0, 160));
	if (voted)
		MenuBox::fill(r, UIStyle::withAlpha(UIStyle::EDGE, 70));
	else if (hovered)
		MenuBox::fill(r, GameMakeColor(255, 255, 255, 16));
	MenuBox::outline(r, (hovered && !voted) ? UIStyle::EDGE_LIT : UIStyle::EDGE);
	MenuBox::words(word, bfont(UIStyle::MENU_TEXT_LABEL, TRUE), (r.lo.x + r.hi.x) / 2, (r.lo.y + r.hi.y) / 2,
		UIStyle::INK, MenuBox::CENTRE);
}

/// the votes as squares, one a vote, lit when cast; past eight the figure alone
static Int pips(Int x, Int cy, Int votes, Int of) {
	if (of <= 0 || of > 8)
		return 0;
	const Int step = bpx(14.0f), side = bpx(10.0f);
	for (Int i = 0; i < of; ++i) {
		const IRegion2D r = MenuBox::region(x + i * step, cy - side / 2, x + i * step + side, cy - side / 2 + side);
		if (i < votes)
			MenuBox::fill(r, UIStyle::EDGE_LIT);
		else
			MenuBox::outline(r, UIStyle::FRAME);
	}
	return of * step + bpx(10.0f) - (step - side);
}

void DisconnectMenu::drawBox(GameWindow *box) {
	static MenuBox::TextPool pool;
	static Int placedHeight = -1, placedWidth = -1, placedScreen = -1;
	static GameWindow *placedFor = NULL;
	static Bool placedTouch = FALSE;
	pool.begin();
	touchFitStart();

	GameFont *body = bfont(UIStyle::MENU_TEXT_BODY);
	GameFont *label = bfont(UIStyle::MENU_TEXT_LABEL, TRUE);
	GameFont *figure = bfont(UIStyle::MENU_TEXT_ROW_FIGURE);
	GameFont *name20 = bfont(UIStyle::MENU_TEXT_BODY + 2);

	Int waiting[MAX_SLOTS], talking[MAX_SLOTS];
	Int nWaiting = 0, nTalking = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_seats[i].state == SEAT_SILENT || m_seats[i].state == SEAT_REJOINING)
			waiting[nWaiting++] = i;
		else if (m_seats[i].state == SEAT_TALKING)
			talking[nTalking++] = i;
		m_seats[i].voteKey = MenuBox::region(0, 0, 0, 0);
	}

	// the connected names on lines, measured on this screen: CONNECTED, then a stripe and a name each
	const Int left1080 = (UIStyle::BOARD_WIDTH - UIStyle::BOX_LIST) / 2 + UIStyle::BOX_PAD;
	const Int right1080 = (UIStyle::BOARD_WIDTH + UIStyle::BOX_LIST) / 2 - UIStyle::BOX_PAD;
	DisplayString *connected = pool.get(UIStyle::capitals(TheGameText->fetch("GUI:ConnectedCaps")));
	connected->setFont(label);
	const Int namesStart = bx((Real)left1080 + 20) + connected->getWidth() + bpx(24.0f);
	const Int namesEnd = bx((Real)right1080);
	Int nameLine[MAX_SLOTS], nameX[MAX_SLOTS];
	DisplayString *names[MAX_SLOTS];
	Int lines = 0, x = namesStart;
	for (Int i = 0; i < nTalking; ++i) {
		names[i] = pool.get(m_seats[talking[i]].name);
		names[i]->setFont(body);
		const Int w = bpx(12.0f) + names[i]->getWidth() + bpx(28.0f);
		if (x + w > namesEnd && x > namesStart) {
			++lines;
			x = namesStart;
		}
		nameLine[i] = lines;
		nameX[i] = x;
		x += w;
	}
	const Int connectedLines = nTalking ? lines + 1 : 0;

	const DisconnectBoxSize size = DisconnectBoxSizeFor(nWaiting, connectedLines, m_hostRow);
	const IRegion2D at1080 = UIStyle::boxRect1080(UIStyle::BOX_LIST, size.height, TRUE);
	touchFitFinish(at1080);
	if (box != placedFor || size.height != placedHeight || TheDisplay->getWidth() != placedWidth || TheDisplay->getHeight() != placedScreen
		|| s_touchFit != placedTouch) {
		placedFor = box;
		placedHeight = size.height;
		placedWidth = TheDisplay->getWidth();
		placedScreen = TheDisplay->getHeight();
		placedTouch = s_touchFit;
		bplace(box, at1080);
		const IRegion2D quit = quitKey1080(at1080);
		bplace(TheWindowManager->winGetWindowFromId(box, NAMEKEY("DisconnectScreen.wnd:ButtonQuitGame")), quit);
		bplace(TheWindowManager->winGetWindowFromId(box, NAMEKEY("DisconnectScreen.wnd:TextEntry")), entry1080(at1080, quit));
	}

	const IRegion2D r = bon(at1080);
	DisplayString *title = pool.get(UIStyle::capitals(TheGameText->fetch("GUI:WaitingForPlayers")));
	if (s_touchFit) {
		// boxShell's title and rule at the box's scale
		UIStyle::boxShell(r, NULL, TRUE);
		MenuBox::words(title, bfont(UIStyle::MENU_TEXT_BOX_TITLE, TRUE), r.lo.x + bpx(32.0f), r.lo.y + bpx(44.0f), UIStyle::INK);
		UIStyle::litLine(r.lo.x + bpx(2.0f), r.lo.y + bpx(80.0f), r.hi.x - r.lo.x - 2 * bpx(2.0f), max(1, bpx(2.0f)), UIStyle::FRAME);
	} else
		UIStyle::boxShell(r, title, TRUE);
	UnicodeString count;
	count.format(TheGameText->fetch("GUI:NotRespondingCount"), nWaiting);
	MenuBox::words(pool.get(count), body, r.lo.x + bpx(32.0f) + title->getWidth() + bpx(20.0f),
		r.lo.y + bpx(44.0f), UIStyle::MUTED);

	const Int x0 = left1080, x1 = right1080;
	Int y = at1080.lo.y + UIStyle::BOX_HEAD + 20;
	const Int headMiddle = y + 9;
	const Int hw = (x1 - x0 - 24) / 2;
	const Int starts[2] = { x0, x0 + hw + 24 };
	if (size.halves) {
		for (Int c = 0; c < 2; ++c) {
			MenuBox::words(pool.get(UIStyle::capitals(TheGameText->fetch("GUI:DisconnectPlayer"))), label, bx((Real)starts[c] + 20), by((Real)headMiddle), UIStyle::MUTED);
			MenuBox::words(pool.get(UIStyle::capitals(UIStyle::fitKey("GUI:DropsIn", label, bpx(110.0f)))), label, bx((Real)starts[c] + 180), by((Real)headMiddle), UIStyle::MUTED);
			MenuBox::words(pool.get(UIStyle::capitals(TheGameText->fetch("GUI:DisconnectVotes"))), label, bx((Real)starts[c] + hw - 66), by((Real)headMiddle), UIStyle::MUTED);
		}
	} else {
		MenuBox::words(pool.get(UIStyle::capitals(TheGameText->fetch("GUI:DisconnectPlayer"))), label, bx((Real)x0 + 20), by((Real)headMiddle), UIStyle::MUTED);
		MenuBox::words(pool.get(UIStyle::capitals(TheGameText->fetch("GUI:DisconnectState"))), label, bx((Real)x0 + 286), by((Real)headMiddle), UIStyle::MUTED);
		MenuBox::words(pool.get(UIStyle::capitals(UIStyle::fitKey("GUI:DropsIn", label, bpx(168.0f)))), label, bx((Real)x0 + 476), by((Real)headMiddle), UIStyle::MUTED);
		MenuBox::words(pool.get(UIStyle::capitals(TheGameText->fetch("GUI:DisconnectVotes"))), label, bx((Real)x0 + 828), by((Real)headMiddle), UIStyle::MUTED);
	}
	y += DISCONNECT_HEADS;
	UIStyle::litLine(bx((Real)x0), by((Real)y - 3), bpx((Real)(x1 - x0)), 1, UIStyle::FRAME);

	const Int row = DISCONNECT_ROW;
	const Int mouseX = TheMouse ? TheMouse->getMouseStatus()->pos.x : -1;
	const Int mouseY = TheMouse ? TheMouse->getMouseStatus()->pos.y : -1;
	if (m_hostRow) {
		const Int cy = by((Real)y + row / 2);
		MenuBox::words(pool.get(TheGameText->fetch("GUI:HostNotResponding")), body, bx((Real)x0 + 20), cy, UIStyle::INK);
		UnicodeString seconds;
		seconds.format(u"%d s", m_hostSeconds);
		const Int fw = MenuBox::words(pool.get(seconds), figure, bx((Real)x0 + 476), cy, UIStyle::INK);
		drain(bx((Real)x0 + 476) + fw + bpx(14.0f), bx((Real)x0 + 644), cy,
			m_hostSeconds / (TheGlobalData->m_networkPlayerTimeoutTime / 1000.0f));
		y += row;
	}

	for (Int n = 0; n < size.shown; ++n) {
		Seat &seat = m_seats[waiting[n]];
		const Bool rejoining = seat.state == SEAT_REJOINING;
		const Real share = seat.msFull > 0 ? seat.msLeft / (Real)seat.msFull : 0.0f;
		const Color colour = seatColour(waiting[n]);
		UnicodeString votes;
		votes.format(u"%d / %d", seat.votes, max(m_votesToDrop, 1));
		if (size.halves) {
			const Int a = starts[n % 2];
			const Int yy = y + (n / 2) * row;
			const Int cy = by((Real)yy + row / 2);
			if ((n / 2) % 2)
				MenuBox::fill(brect(a, yy, a + hw, yy + row), GameMakeColor(255, 255, 255, 7));
			const IRegion2D stripe = brect(a + 2, yy + 8, a + 8, yy + row - 8);
			MenuBox::stripe(stripe.lo.x, stripe.lo.y, stripe.hi.y, stripe.hi.x - stripe.lo.x, colour);
			MenuBox::words(pool.get(UIStyle::fitName(seat.name, body, bpx(150.0f))), body, bx((Real)a + 20), by((Real)yy + 15), UIStyle::INK);
			MenuBox::words(pool.get(UIStyle::fitKey(rejoining ? "GUI:Reconnecting" : "GUI:NotResponding", label, bpx(150.0f))),
				bfont(UIStyle::MENU_TEXT_LABEL), bx((Real)a + 20), by((Real)yy + 36), UIStyle::MUTED);
			const Int fw = MenuBox::words(pool.get(figureText(seat.msLeft, rejoining)), figure, bx((Real)a + 180), cy, UIStyle::INK);
			drain(bx((Real)a + 180) + fw + bpx(10.0f), bx((Real)a + 280), cy, share);
			const Int air = s_touchFit ? 1 : 10;		// touch: VOTE fills its row, a thumb's height
			seat.voteKey = brect(a + 292, yy + air, a + hw - 76, yy + row - air);
			const Bool hovered = mouseX >= seat.voteKey.lo.x && mouseX < seat.voteKey.hi.x && mouseY >= seat.voteKey.lo.y && mouseY < seat.voteKey.hi.y;
			voteKey(seat.voteKey, pool.get(UIStyle::capitals(TheGameText->fetch(seat.voted ? "GUI:Voted_Short" : "Network:Vote_Short"))), seat.voted, hovered);
			MenuBox::words(pool.get(votes), body, bx((Real)a + hw - 66), cy, UIStyle::INK);
		} else {
			const Int cy = by((Real)y + row / 2);
			if (n % 2)
				MenuBox::fill(brect(x0, y, x1, y + row), GameMakeColor(255, 255, 255, 7));
			const IRegion2D stripe = brect(x0 + 2, y + 8, x0 + 8, y + row - 8);
			MenuBox::stripe(stripe.lo.x, stripe.lo.y, stripe.hi.y, stripe.hi.x - stripe.lo.x, colour);
			MenuBox::words(pool.get(UIStyle::fitName(seat.name, name20, bpx(250.0f))), name20, bx((Real)x0 + 20), cy, UIStyle::INK);
			MenuBox::words(pool.get(UIStyle::fitKey(rejoining ? "GUI:Reconnecting" : "GUI:NotResponding", body, bpx(174.0f))), body,
				bx((Real)x0 + 286), cy, UIStyle::INK);
			const Int fw = MenuBox::words(pool.get(figureText(seat.msLeft, rejoining)), figure, bx((Real)x0 + 476), cy, UIStyle::INK);
			drain(bx((Real)x0 + 476) + fw + bpx(14.0f), bx((Real)x0 + 644), cy, share);
			const Int air = s_touchFit ? 1 : 9;		// touch: VOTE fills its row, a thumb's height
			seat.voteKey = brect(x0 + 660, y + air, x0 + 808, y + row - air);
			const Bool hovered = mouseX >= seat.voteKey.lo.x && mouseX < seat.voteKey.hi.x && mouseY >= seat.voteKey.lo.y && mouseY < seat.voteKey.hi.y;
			voteKey(seat.voteKey, pool.get(UIStyle::capitals(UIStyle::fitKey(seat.voted ? "GUI:Voted" : "Network:Vote", label, bpx(136.0f)))), seat.voted, hovered);
			const Int pw = pips(bx((Real)x0 + 828), cy, seat.votes, m_votesToDrop);
			MenuBox::words(pool.get(votes), body, bx((Real)x0 + 828) + pw, cy, UIStyle::INK);
			y += row;
		}
	}
	if (size.halves)
		y += size.rows * row;

	// everyone still talking
	MenuBox::rule(bx((Real)x0), bx((Real)x1), by((Real)y), 70);
	const Int line = DISCONNECT_CONNECTED_LINE;
	MenuBox::words(connected, label, bx((Real)x0 + 20), by((Real)y + line / 2), UIStyle::MUTED);
	for (Int i = 0; i < nTalking; ++i) {
		const Int cy = by((Real)y + nameLine[i] * line + line / 2);
		const Int half = bpx(9.0f);
		MenuBox::stripe(nameX[i], cy - half, cy + half, max(2, bpx(4.0f)), seatColour(talking[i]));
		MenuBox::words(names[i], body, nameX[i] + bpx(12.0f), cy, UIStyle::INK);
	}
	y += connectedLines * line + 16 + 20;

	// the chat, its last lines
	MenuBox::rule(bx((Real)x0), bx((Real)x1), by((Real)y - 10), 110);
	for (Int i = max(0, m_chatCount - size.chatLines); i < m_chatCount; ++i) {
		MenuBox::words(pool.get(m_chat[i]), body, bx((Real)x0), by((Real)y + DISCONNECT_CHAT_LINE / 2),
			m_chatSystem[i] ? UIStyle::MUTED : UIStyle::INK);
		y += DISCONNECT_CHAT_LINE;
	}

	if (s_touchFit)
		MenuBox::rule(r.lo.x + bpx((Real)UIStyle::BOX_PAD), r.hi.x - bpx((Real)UIStyle::BOX_PAD), r.hi.y - bpx((Real)UIStyle::BOX_FOOT), 110);
	else
		UIStyle::boxFootRule(r);
	// the chat line's frame, under EA's entry field
	const IRegion2D quit = quitKey1080(at1080);
	const IRegion2D entry = bon(entry1080(at1080, quit));
	MenuBox::fill(entry, GameMakeColor(0, 0, 0, 120));
	MenuBox::outline(entry, UIStyle::FRAME);
}
