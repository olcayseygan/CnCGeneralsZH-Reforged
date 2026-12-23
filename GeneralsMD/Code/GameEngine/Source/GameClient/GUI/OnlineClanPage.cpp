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

// FILE: OnlineClanPage.cpp ///////////////////////////////////////////////////////////////////////
//
// The clan section, as OnlineClanPage.h has it: x 60 to 1240 of the drawing, from y 176 to where the page ends.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <time.h>
#include <vector>

#include "Lib/Clock.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineClanPage.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/OnlineRoom.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"

using namespace OnlineWords;

enum { CLAN_TAG = 4, CLAN_NAME_LEAST = 3, CLAN_NAME_MOST = 24, TAG_HELD_DAYS = 30, SECONDS_A_DAY = 24 * 60 * 60 };		///< the site's rules
enum { NO_ROLE = -1 };
enum { LEFT = 60, TOP = 176, RIGHT = 1240, FULL_FOOT = 1028 };		///< a phone's page ends far over FULL_FOOT

enum ClanBox { BOX_NONE, BOX_INVITE, BOX_MANAGE, BOX_REMOVE, BOX_HAND_OVER, BOX_LEAVE, BOX_DISBAND };

static OnlineProfileView *s_view = NULL;
static OnlineClan s_mine;									///< my own clan, or what I have without one
static UnsignedInt s_mineSerial = 0;			///< 0 until the server has said
static OnlineClan s_his;									///< the clan of him whose page it is
static Int s_hisId = 0;
static OnlineAsk s_hisAsked = ONLINE_ASK_NONE;
static UnsignedInt s_hisSerial = 0;
static Int s_opened = 0;									///< the member whose row is open

static ClanBox s_box = BOX_NONE;
static GameWindow *s_boxPane = NULL;
static GameWinInputFunc s_boxPaneInput = NULL;
static Int s_about = 0;										///< the member the box asks about
static Int s_boxFirst = 0;								///< how far its list is turned

static GameWindow *s_name = NULL;					///< the fields of the form that is up: founding, managing or inviting
static GameWindow *s_tag = NULL;
static UnicodeString s_nameWas, s_tagWas;
static UnicodeString s_refusal;						///< what the server had against the last thing asked, empty for nothing
static AsciiString s_refused;							///< and what that was ("clan.found")
static Bool s_isNameRefused = FALSE;			///< the refusal is the name's: asking again needs another one

//-------------------------------------------------------------------------------------------------
// The rules.
//-------------------------------------------------------------------------------------------------

static Bool isBefore( const OnlineClanMember &a, const OnlineClanMember &b )
{
	const Bool aHere = a.presence != ONLINE_PRESENCE_OFFLINE, bHere = b.presence != ONLINE_PRESENCE_OFFLINE;
	if (aHere != bHere)
		return aHere;
	if (!aHere)
		return a.seenSeconds < b.seenSeconds;
	return a.role != b.role ? a.role > b.role : a.elo > b.elo;
}

void onlineClanOrder( std::vector<OnlineClanMember> &members )
{
	std::stable_sort( members.begin(), members.end(), isBefore );
}

UnicodeString onlineClanTagOf( const UnicodeString &typed )
{
	UnicodeString tag;
	for (Int i = 0; i < typed.getLength() && tag.getLength() < CLAN_TAG; ++i)
	{
		const WideChar letter = typed.getCharAt( i );
		if (letter >= 'a' && letter <= 'z')
			tag.concat( (WideChar)( letter - 'a' + 'A' ) );
		else if (( letter >= 'A' && letter <= 'Z' ) || ( letter >= '0' && letter <= '9' ))
			tag.concat( letter );
	}
	return tag;
}

Bool onlineClanMayRemove( Int role, Int other )
{
	return role >= ONLINE_CLAN_OFFICER && other < role;
}

static Int daysOf( Int seconds )
{
	return max( 1, ( seconds + SECONDS_A_DAY - 1 ) / SECONDS_A_DAY );
}

UnicodeString onlineClanRefusal( const AsciiString &code, Int wait )
{
	static const struct { const char *code, *words; } REFUSALS[] = { { "badname", "GUI:OnlineClanNameBad" }, { "nametaken", "GUI:OnlineClanNameTaken" },
		{ "badtag", "GUI:OnlineClanTagBad" }, { "tagtaken", "GUI:OnlineClanTagHeldBy" }, { "inclan", "GUI:OnlineClanInOne" },
		{ "locked", "GUI:OnlineNameLocked" }, { "already", "GUI:OnlineClanInvited" }, { "full", "GUI:OnlineClanFull" },
		{ "toomany", "GUI:OnlineClanTooMany" }, { "not_found", "GUI:FriendError_not_found" }, { "ambiguous", "GUI:OnlineClanAmbiguous" },
		{ "throttled", "GUI:FriendError_rate" }, { "unavailable", "GUI:OnlineNameUnavailable" } };
	if (code == "toosoon")
		return sayCount( "GUI:OnlineClanTooSoon", daysOf( wait ) );
	for (size_t i = 0; i < ARRAY_SIZE( REFUSALS ); ++i)
		if (code == REFUSALS[ i ].code)
			return say( REFUSALS[ i ].words );
	return say( "GUI:FriendError" );
}

//-------------------------------------------------------------------------------------------------
// Who is who.
//-------------------------------------------------------------------------------------------------

static Int localId( void )
{
	return TheGameSpyInfo->getLocalProfileID();
}

static const OnlineClanMember *memberOf( const OnlineClan &clan, Int id )
{
	for (size_t i = 0; i < clan.members.size(); ++i)
		if (clan.members[ i ].id == id)
			return &clan.members[ i ];
	return NULL;
}

static Int myRole( void )
{
	const OnlineClanMember *me = s_mine.id ? memberOf( s_mine, localId() ) : NULL;
	return me ? me->role : NO_ROLE;
}

static const OnlineFriend *friendOf( const std::vector<OnlineFriend> &friends, Int id )
{
	for (size_t i = 0; i < friends.size(); ++i)
		if (friends[ i ].id == id)
			return &friends[ i ];
	return NULL;
}

static UnicodeString roleWord( Int role )
{
	return say( role == ONLINE_CLAN_LEADER ? "GUI:OnlineClanLeader" : role == ONLINE_CLAN_OFFICER ? "GUI:OnlineClanOfficer" : "GUI:OnlineClanMember" );
}

/// "9 Jan 2027"
static UnicodeString dayWords( long long when )
{
	const time_t seconds = (time_t)when;
	const struct tm *day = localtime( &seconds );
	UnicodeString words, months = say( "GUI:OnlineMonths" ), month;
	if (day == NULL)		// the server's own number, out of the calendar
		return words;
	for (Int i = 0; i <= day->tm_mon; ++i)
		months.nextToken( &month, UnicodeString( u" " ) );
	enum { FIRST_YEAR = 1900 };
	words.format( u"%d %s %d", day->tm_mday, month.str(), day->tm_year + FIRST_YEAR );
	return words;
}

/// a player's shown name as it stands with that tag before it, once the tag is whole
static AsciiString nickInClan( const AsciiString &nick, const UnicodeString &tag )
{
	const Int hisClan = OnlineSplitNick( nick ).clan.getLength();
	const char *name = nick.str() + ( hisClan ? hisClan + 1 : 0 );
	AsciiString shown;
	if (tag.getLength() < CLAN_TAG)
		shown = name;
	else
		shown.format( "[%s] %s", OnlineNickBytes( tag ).str(), name );
	return shown;
}

//-------------------------------------------------------------------------------------------------
// The fields: a clan's name and its tag, or the player to ask in.
//-------------------------------------------------------------------------------------------------

static UnicodeString typedIn( GameWindow *field )
{
	UnicodeString text = field ? GadgetTextEntryGetText( field ) : UnicodeString::TheEmptyString;
	text.trim();
	return text;
}

static void dropFields( void )
{
	if (s_name)
		TheWindowManager->winDestroy( s_name );
	if (s_tag)
		TheWindowManager->winDestroy( s_tag );
	s_name = s_tag = NULL;
}

/// the tag's letters stand in cells of their own
static void drawNothing( GameWindow *, WinInstanceData * )
{
}

static void makeFields( GameWindow *parent, Bool hasTag )
{
	dropFields();
	s_name = homeMakeEntry( parent, "WOLProfileScreen.wnd:EntryClanName", parent );
	if (hasTag)
		s_tag = homeMakeEntry( parent, "WOLProfileScreen.wnd:EntryClanTag", parent );
	s_nameWas.clear();
	s_tagWas.clear();
	s_refusal.clear();
}

/// a tag is asked about as its last letter is in; whatever he types next takes a refusal down
static void followFields( void )
{
	if (s_name == NULL)
		return;
	const UnicodeString name = GadgetTextEntryGetText( s_name ), typed = s_tag ? GadgetTextEntryGetText( s_tag ) : UnicodeString::TheEmptyString;
	const UnicodeString tag = onlineClanTagOf( typed );
	if (s_tag && tag.compare( typed ) != 0)
		GadgetTextEntrySetText( s_tag, tag );
	if (name.compare( s_nameWas ) == 0 && tag.compare( s_tagWas ) == 0)
		return;
	s_nameWas = name;
	s_tagWas = tag;
	s_refusal.clear();
	if (tag.getLength() == CLAN_TAG && tag.compare( OnlineNickText( s_mine.tag ) ) != 0)
		OnlineAskClanTag( tag );
}

enum TagState { TAG_SHORT, TAG_MINE, TAG_ASKED, TAG_FREE, TAG_TAKEN };

static TagState tagState( const UnicodeString &tag )
{
	if (tag.getLength() < CLAN_TAG)
		return TAG_SHORT;
	if (tag.compare( OnlineNickText( s_mine.tag ) ) == 0)
		return TAG_MINE;
	const OnlineAsk asked = OnlineGetClanTag( tag );
	return asked == ONLINE_ASK_READY ? TAG_FREE : asked == ONLINE_ASK_FAILED ? TAG_TAKEN : TAG_ASKED;
}

static void drawNameField( const OnlineBoard &board, Real left, Real right, Real top )
{
	enum { TALL = 48, HEAD_UP = 16 };
	const UnicodeString typed = typedIn( s_name );
	board.capitals( left, top - HEAD_UP, say( "GUI:OnlineClanName" ) );
	UnicodeString count;
	count.format( u"%d / %d", typed.getLength(), (Int)CLAN_NAME_MOST );
	board.words( right, top - HEAD_UP, count, TEXT_HINT, UIStyle::INK, FALSE, HOME_RIGHT );
	if (s_name == NULL)
		return;
	homeEntry( s_name, board.at( left, top, right, top + TALL ), UnicodeString::TheEmptyString, CLAN_NAME_MOST );
	s_name->winSetFont( homeFont( TEXT_NAME ) );
}

/// four cells for four letters, and over their right end whether the tag may be had
static void drawTagCells( const OnlineBoard &board, Real left, Real right, Real top, Real tall )
{
	enum { HEAD_UP = 16, GAP = 12, CARET_BLINK_MS = 500 };
	const UnicodeString tag = typedIn( s_tag );
	const TagState state = tagState( tag );
	const Bool isTyping = s_tag && TheWindowManager->winGetFocus() == s_tag;
	board.capitals( left, top - HEAD_UP, say( "GUI:OnlineClanTag" ) );
	if (state == TAG_FREE || state == TAG_TAKEN)
		board.words( right, top - HEAD_UP, say( state == TAG_FREE ? "GUI:OnlineClanTagFree" : "GUI:OnlineClanTagTaken" ), TEXT_HINT,
			state == TAG_FREE ? UIStyle::ACTIVE : HOME_RED, TRUE, HOME_RIGHT );
	if (s_tag)
	{
		homeEntry( s_tag, board.at( left, top, right, top + tall ), UnicodeString::TheEmptyString, CLAN_TAG );
		s_tag->winSetDrawFunc( drawNothing );
	}
	const Real pitch = ( right - left + GAP ) / CLAN_TAG, middle = top + tall / 2;
	const Int next = min( tag.getLength(), CLAN_TAG - 1 );
	for (Int i = 0; i < CLAN_TAG; ++i)
	{
		const Real x = left + i * pitch, centre = x + ( pitch - GAP ) / 2;
		const IRegion2D cell = board.at( x, top, x + pitch - GAP, top + tall );
		homeFill( cell, UIStyle::withAlpha( BLACK, 200 ) );
		homeEdge( cell, state == TAG_TAKEN ? HOME_RED : isTyping && i == next ? UIStyle::EDGE_LIT : UIStyle::EDGE );
		UnicodeString letter;
		if (i < tag.getLength())
			letter.concat( tag.getCharAt( i ) );
		const Real wide = letter.isEmpty() ? 0.0f : board.words( centre, middle + 1, letter, TEXT_TITLE, UIStyle::INK, TRUE, HOME_CENTRE ) / 2 + 5;
		if (isTyping && i == next && Clock_Milliseconds() / CARET_BLINK_MS % 2 == 0)
			homeFill( board.at( centre + wide, middle - 19, centre + wide + 2, middle + 19 ), UIStyle::EDGE_LIT );
	}
}

/// a clan's name the server can be asked for
static Bool isNameFit( const UnicodeString &name )
{
	return name.getLength() >= CLAN_NAME_LEAST && !( s_isNameRefused && !s_refusal.isEmpty() );
}

//-------------------------------------------------------------------------------------------------
// Pieces.
//-------------------------------------------------------------------------------------------------

static void drawPlate( const OnlineBoard &board, Real left, Real top, Real right, Real bottom, const UnicodeString &tag, Int size )
{
	enum { SIDE = 8 };
	homeClanPlate( board.at( left, top, right, bottom ) );
	board.words( ( left + right ) / 2, ( top + bottom ) / 2 + 1, tag, size, UIStyle::INK, TRUE, HOME_CENTRE, right - left - 2 * SIDE );
}

/// me as the others will read me
static void drawMyRow( const OnlineBoard &board, Real left, Real top, Real right, Real bottom, const AsciiString &nick )
{
	const IRegion2D row = board.at( left, top, right, bottom );
	homeFill( row, UIStyle::withAlpha( BLACK, 120 ) );
	UIStyle::menuRow( row, UIStyle::ROW_LOCAL );
	const Real side = bottom - top - 16;
	board.picture( homePlayerPortrait( localId(), s_view->nick ), left + 12, top + 8, left + 12 + side, top + 8 + side );
	board.name( left + 30 + side, ( top + bottom ) / 2, nick, TEXT_NAME, TRUE, HOME_LEFT, right - left - side - 46, TEXT_BODY );
}

static void drawRefusal( const OnlineBoard &board, Real x, Real middle, Real room, HomeAlign align = HOME_LEFT )
{
	board.words( x, middle, s_refusal, TEXT_HINT, HOME_RED, FALSE, align, room );
}

static UnicodeString presenceWords( OnlinePresence presence )
{
	return say( presence == ONLINE_PRESENCE_MATCH ? "GUI:InAMatch" : presence == ONLINE_PRESENCE_ROOM ? "GUI:OnlineHubInRoom"
		: presence == ONLINE_PRESENCE_OFFLINE ? "Buddy:Offline" : "Buddy:Online" );
}

static void drawLamp( const OnlineBoard &board, Real x, Real middle )
{
	enum { RADIUS = 5 };
	const ICoord2D centre = board.at( x, middle, x, middle ).lo;
	homeDisc( centre.x, centre.y, homePx( (Real)RADIUS ), UIStyle::ACTIVE );
}

/// a key as wide as its words, from left on, or ending at right where it is given; its width
static Real wordKey( const OnlineBoard &board, Real left, Real right, Real top, Real bottom, const UnicodeString &label, HomePress press, Int index,
	Bool isLive = TRUE, Bool isRed = FALSE )
{
	enum { AROUND_WORDS = 36 };
	const UnicodeString words = UIStyle::capitals( label );
	const Real wide = homeUnits( homeWidth( words, homeFont( TEXT_LABEL, TRUE ) ) ) + AROUND_WORDS;
	const Real x = right > 0.0f ? right - wide : left;
	const IRegion2D at = board.at( x, top, x + wide, bottom );
	if (isRed)
		homeRedKey( board.pane, at, words, UnicodeString::TheEmptyString, FALSE, press, index, TEXT_LABEL );
	else
		homeKey( board.pane, at, words, press, index, isLive );
	return wide;
}

//-------------------------------------------------------------------------------------------------
// The boxes over the page.
//-------------------------------------------------------------------------------------------------

static void closeBox( Int = 0 )
{
	if (s_boxPane == NULL)
		return;
	GameWindow *page = s_view && s_view->board.pane ? s_view->board.pane->winGetParent() : NULL;
	s_name = s_tag = NULL;		// they go with it
	TheWindowManager->winDestroy( s_boxPane );
	s_boxPane = NULL;
	s_box = BOX_NONE;
	s_refusal.clear();
	if (page)
		TheWindowManager->winSetFocus( page );
}

/// what the box is about still stands as it did when it opened
static Bool mayBoxStand( void )
{
	const Int role = myRole();
	const OnlineClanMember *about = memberOf( s_mine, s_about );
	switch (s_box)
	{
		case BOX_INVITE:			return role >= ONLINE_CLAN_OFFICER;
		case BOX_MANAGE:
		case BOX_DISBAND:			return role == ONLINE_CLAN_LEADER;
		case BOX_REMOVE:			return about && onlineClanMayRemove( role, about->role );
		case BOX_HAND_OVER:		return about && role == ONLINE_CLAN_LEADER;
		case BOX_LEAVE:				return role != NO_ROLE;
		default:							return TRUE;
	}
}

static Bool canInviteTyped( void )
{
	return !OnlineIsClanAsked() && !typedIn( s_name ).isEmpty();
}

static void inviteTyped( Int )
{
	if (!canInviteTyped())
		return;
	s_refusal.clear();
	OnlineInviteToClan( typedIn( s_name ) );
}

static Bool canSaveClan( void )
{
	const UnicodeString name = typedIn( s_name ), tag = typedIn( s_tag );
	const TagState state = tagState( tag );
	const Bool isChanged = name.compare( OnlineNickText( s_mine.name ) ) != 0 || state != TAG_MINE;
	return isChanged && isNameFit( name ) && ( state == TAG_MINE || state == TAG_FREE ) && !OnlineIsClanAsked();
}

static void saveClan( Int )
{
	if (!canSaveClan())
		return;
	const UnicodeString name = typedIn( s_name ), tag = typedIn( s_tag );
	s_refusal.clear();
	OnlineEditClan( name.compare( OnlineNickText( s_mine.name ) ) == 0 ? UnicodeString::TheEmptyString : name,
		tagState( tag ) == TAG_MINE ? UnicodeString::TheEmptyString : tag );
}

/// Enter in a field: never what takes something away
static void answerEnter( void )
{
	if (s_box == BOX_INVITE)
		inviteTyped( 0 );
	else if (s_box == BOX_MANAGE)
		saveClan( 0 );
}

static WindowMsgHandledType boxSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	switch (msg)
	{
		case GEM_EDIT_DONE:
			answerEnter();
			return MSG_HANDLED;
		case GWM_INPUT_FOCUS:
			return MSG_HANDLED;		// a field alone takes the keyboard
		case GWM_DESTROY:
			if (window == s_boxPane)
			{
				s_boxPane = s_name = s_tag = NULL;
				s_box = BOX_NONE;
			}
			return MSG_HANDLED;
		default:
			return MSG_IGNORED;
	}
}

/// what a field makes nothing of ends here: Escape closes the box as it is let go
static WindowMsgHandledType boxInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg != GWM_CHAR)
		return s_boxPaneInput( window, msg, mData1, mData2 );
	if (mData1 == KEY_ESC && BitTest( mData2, KEY_STATE_UP ))
		closeBox();
	return MSG_HANDLED;
}

static void turnBox( Int lines )
{
	s_boxFirst = max( 0, s_boxFirst + lines );		// its draw keeps it in the list
}

static void drawBox( GameWindow *pane, WinInstanceData *instData );

static void openBox( ClanBox box, Int about )
{
	closeBox();
	s_box = box;
	s_about = about;
	s_boxFirst = 0;
	s_refusal.clear();
	s_boxPane = homeMakePane( NULL, "WOLProfileScreen.wnd:ClanBox", boxSystem, drawBox, turnBox );
	s_boxPaneInput = s_boxPane->winGetInputFunc();
	s_boxPane->winSetInputFunc( boxInput );
	s_boxPane->winSetPosition( 0, 0 );
	s_boxPane->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );
	TheWindowManager->winSetModal( s_boxPane );
	if (box == BOX_INVITE || box == BOX_MANAGE)
	{
		makeFields( s_boxPane, box == BOX_MANAGE );
		if (box == BOX_MANAGE)
		{
			GadgetTextEntrySetText( s_name, OnlineNickText( s_mine.name ) );
			GadgetTextEntrySetText( s_tag, OnlineNickText( s_mine.tag ) );
		}
	}
	TheWindowManager->winSetFocus( s_name ? s_name : s_boxPane );
}

static void openInvite( Int )
{
	openBox( BOX_INVITE, 0 );
}

static void openManage( Int )
{
	openBox( BOX_MANAGE, 0 );
}

static void askDisband( Int )
{
	openBox( BOX_DISBAND, 0 );
}

static void askLeave( Int )
{
	openBox( s_mine.members.size() > 1 ? BOX_LEAVE : BOX_DISBAND, 0 );		// a clan without its last member is none
}

static void askRemove( Int member )
{
	openBox( BOX_REMOVE, member );
}

static void askHandOver( Int member )
{
	openBox( BOX_HAND_OVER, member );
}

static void doClan( OnlineClanDeed deed, Int id )
{
	if (OnlineIsClanAsked())
		return;
	s_refusal.clear();
	OnlineDoClan( deed, id );
}

static void pressYes( Int )
{
	switch (s_box)
	{
		case BOX_REMOVE:			doClan( ONLINE_CLAN_REMOVE, s_about ); break;
		case BOX_HAND_OVER:		doClan( ONLINE_CLAN_LEAD, s_about ); break;
		case BOX_LEAVE:				doClan( ONLINE_CLAN_LEAVE, 0 ); break;
		case BOX_DISBAND:			doClan( ONLINE_CLAN_DISBAND, 0 ); break;
		default:							break;
	}
}

static void pressInvite( Int id )
{
	doClan( ONLINE_CLAN_INVITE, id );
}

static void pressWithdraw( Int id )
{
	doClan( ONLINE_CLAN_UNINVITE, id );
}

/// a row of the invite box: a head, one the clan asked in, or a friend without a clan
struct InviteLine
{
	const char *head;
	Int id;
	AsciiString nick;
	Int leftSeconds;							///< of an invitation, -1 on a friend
	OnlinePresence presence;
	Int seenSeconds;
};

static InviteLine inviteHead( const char *label )
{
	InviteLine line = InviteLine();
	line.head = label;
	return line;
}

static void inviteLines( std::vector<InviteLine> &lines )
{
	if (!s_mine.guests.empty())
		lines.push_back( inviteHead( "GUI:OnlineClanSent" ) );
	for (size_t i = 0; i < s_mine.guests.size(); ++i)
	{
		InviteLine line = InviteLine();
		line.id = s_mine.guests[ i ].id;
		line.nick = s_mine.guests[ i ].nick;
		line.leftSeconds = s_mine.guests[ i ].leftSeconds;
		lines.push_back( line );
	}
	std::vector<OnlineFriend> friends;
	OnlineGetFriends( friends );
	const size_t head = lines.size();
	for (Int isHere = 1; isHere >= 0; --isHere)		// those here now first
		for (size_t i = 0; i < friends.size(); ++i)
		{
			const OnlineFriend &each = friends[ i ];
			Bool isAsked = FALSE;
			for (size_t guest = 0; guest < s_mine.guests.size(); ++guest)
				isAsked = isAsked || s_mine.guests[ guest ].id == each.id;
			if (each.status != ONLINE_FRIEND_ACCEPTED || isAsked || !OnlineSplitNick( each.nick ).clan.isEmpty()
				|| ( each.presence != ONLINE_PRESENCE_OFFLINE ) != ( isHere == 1 ))
				continue;
			InviteLine line = InviteLine();
			line.id = each.id;
			line.nick = each.nick;
			line.leftSeconds = -1;
			line.presence = each.presence;
			lines.push_back( line );
		}
	if (lines.size() > head)
		lines.insert( lines.begin() + head, inviteHead( "GUI:OnlineClanFriends" ) );
}

enum { INVITE_WIDE = 640, INVITE_TALL = 628, MANAGE_TALL = 640, ASK_WIDE = 560, ASK_TALL = 278, BOX_PAD = 32, BOX_KEYS = 84 };

static void drawInviteLine( const OnlineBoard &board, const InviteLine &line, Real middle )
{
	enum { LAST = INVITE_WIDE - BOX_PAD, KEY_WIDE = 128, RANK = 18, NAME = BOX_PAD + 50, STATUS_ROOM = 130 };
	board.picture( homePlayerPortrait( line.id, line.nick ), BOX_PAD, middle - RANK, BOX_PAD + 2 * RANK, middle + RANK );
	board.name( NAME, middle, line.nick, TEXT_BODY, FALSE, HOME_LEFT, LAST - KEY_WIDE - STATUS_ROOM - NAME - 32 );
	const Real right = LAST - KEY_WIDE - 16;
	if (line.leftSeconds >= 0)
		board.words( right, middle, sayCount( "GUI:OnlinePassDaysLeft", daysOf( line.leftSeconds ) ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_RIGHT, STATUS_ROOM );
	else
	{
		const Bool isHere = line.presence != ONLINE_PRESENCE_OFFLINE;
		const Real wide = board.words( right, middle, presenceWords( line.presence ), TEXT_HINT, isHere ? UIStyle::INK : UIStyle::MUTED, FALSE, HOME_RIGHT,
			STATUS_ROOM );
		if (isHere)
			drawLamp( board, right - wide - 14, middle );
	}
	const IRegion2D key = board.at( LAST - KEY_WIDE, middle - 17, LAST, middle + 17 );
	if (line.leftSeconds >= 0)
		homeKey( board.pane, key, say( "GUI:OnlineClanWithdraw" ), pressWithdraw, line.id, !OnlineIsClanAsked() );
	else
		homeKey( board.pane, key, say( "GUI:FriendInvite" ), pressInvite, line.id, !OnlineIsClanAsked() );
}

static void drawInviteBox( const OnlineBoard &board )
{
	enum { LAST = INVITE_WIDE - BOX_PAD, KEY_WIDE = 128, FIELD_TOP = 106, FIELD_FOOT = 154, LIST_TOP = 168, HEAD_ROW = 45, HEAD_MIDDLE = 29, ROW = 46,
		LIST_FOOT = INVITE_TALL - BOX_KEYS - 4 };
	homeEntry( s_name, board.at( BOX_PAD, FIELD_TOP, LAST - KEY_WIDE - 12, FIELD_FOOT ), say( "GUI:OnlineLadderPlayer" ), ONLINE_NICK_BYTES );
	homeKey( board.pane, board.at( LAST - KEY_WIDE, FIELD_TOP, LAST, FIELD_FOOT ), UIStyle::capitals( say( "GUI:FriendInvite" ) ), inviteTyped, 0,
		canInviteTyped(), HOME_TAB_TEXT );
	drawRefusal( board, BOX_PAD, 168, LAST - BOX_PAD );

	std::vector<InviteLine> lines;
	inviteLines( lines );
	Real below = 0.0f;
	Int last = (Int)lines.size();		// the first line the list can start at and still end with its last one
	for (; last > 0; --last)
	{
		below += lines[ last - 1 ].head ? HEAD_ROW : ROW;
		if (LIST_TOP + below > LIST_FOOT)
			break;
	}
	s_boxFirst = min( s_boxFirst, last );
	Real top = LIST_TOP;
	size_t end = s_boxFirst;
	for (; end < lines.size() && top + ( lines[ end ].head ? HEAD_ROW : ROW ) <= LIST_FOOT; ++end)
	{
		const Real tall = lines[ end ].head ? HEAD_ROW : ROW;
		if (lines[ end ].head)
			board.head( BOX_PAD, top + HEAD_MIDDLE, lines[ end ].head );
		else
			drawInviteLine( board, lines[ end ], top + tall / 2 );
		top += tall;
	}
	if (last > 0)
		homeScrollBar( board.at( INVITE_WIDE - 15, LIST_TOP, INVITE_WIDE - 12, LIST_FOOT ), s_boxFirst, (Int)end, (Int)lines.size() );
	homeKey( board.pane, board.at( BOX_PAD, INVITE_TALL - 66, LAST, INVITE_TALL - 18 ), UIStyle::capitals( say( "GUI:Close" ) ), closeBox, 0, TRUE,
		HOME_TAB_TEXT );
}

static void drawManageBox( const OnlineBoard &board )
{
	enum { LAST = INVITE_WIDE - BOX_PAD, MIDDLE = INVITE_WIDE / 2, KEY_TOP = MANAGE_TALL - 66, KEY_FOOT = MANAGE_TALL - 18 };
	drawNameField( board, BOX_PAD, LAST, 130 );
	drawTagCells( board, BOX_PAD, LAST, 228, 104 );
	if (s_refusal.isEmpty())
		board.capitals( BOX_PAD, 362, say( "GUI:OnlineClanPreview" ) );
	else
		drawRefusal( board, BOX_PAD, 362, LAST - BOX_PAD );
	drawMyRow( board, BOX_PAD, 382, LAST, 454, nickInClan( s_view->nick, typedIn( s_tag ) ) );
	board.across( 0, 474, INVITE_WIDE );
	homeRedKey( board.pane, board.at( BOX_PAD, 492, LAST, 536 ), UIStyle::capitals( say( "GUI:OnlineClanDisband" ) ), UnicodeString::TheEmptyString, FALSE,
		askDisband );
	homeKey( board.pane, board.at( BOX_PAD, KEY_TOP, MIDDLE - 6, KEY_FOOT ), UIStyle::capitals( say( "GUI:Close" ) ), closeBox, 0, TRUE, HOME_TAB_TEXT );
	homeMainKey( board.pane, board.at( MIDDLE + 6, KEY_TOP, LAST, KEY_FOOT ), UIStyle::capitals( say( "GUI:OnlineSkinsSave" ) ), UnicodeString::TheEmptyString,
		saveClan, canSaveClan(), TRUE, HOME_TAB_TEXT );
}

/// the box that asks: whom or what it is about, and what comes of it
static void drawAskBox( const OnlineBoard &board, const char *yes )
{
	enum { LAST = ASK_WIDE - BOX_PAD, MIDDLE = ASK_WIDE / 2, FACE = 76, FACE_TOP = 100, BESIDE_FACE = BOX_PAD + 96, PLATE = 124, BESIDE_PLATE = BOX_PAD + 144,
		KEY_TOP = ASK_TALL - 66, KEY_FOOT = ASK_TALL - 18 };
	const Bool isLeading = myRole() == ONLINE_CLAN_LEADER;
	const OnlineClanMember *who = memberOf( s_mine, s_box == BOX_LEAVE && isLeading ? s_mine.heir : s_about );
	if (who && s_box != BOX_DISBAND)
	{
		board.picture( homePlayerPortrait( who->id, who->nick ), BOX_PAD, FACE_TOP, BOX_PAD + FACE, FACE_TOP + FACE );
		board.name( BESIDE_FACE, FACE_TOP + 24, who->nick, TEXT_FIGURE, TRUE, HOME_LEFT, LAST - BESIDE_FACE, TEXT_BODY );
		board.words( BESIDE_FACE, FACE_TOP + 56, s_box == BOX_REMOVE ? roleWord( who->role )
			: say( s_box == BOX_LEAVE ? "GUI:OnlineClanHeir" : "GUI:OnlineClanYouOfficer" ), TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, LAST - BESIDE_FACE );
	}
	else
	{
		const Int others = (Int)s_mine.members.size() - 1;
		drawPlate( board, BOX_PAD, FACE_TOP, BOX_PAD + PLATE, FACE_TOP + FACE, OnlineNickText( s_mine.tag ), TEXT_FIGURE );
		const Real room = LAST - BESIDE_PLATE;
		board.title( BESIDE_PLATE, FACE_TOP + 14, OnlineNickText( s_mine.name ), room, TEXT_FIGURE );
		if (s_box == BOX_DISBAND)
		{
			if (others > 0)
				board.words( BESIDE_PLATE, FACE_TOP + 43, sayCount( "GUI:OnlineClanLosing", others ), TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, room );
			board.words( BESIDE_PLATE, FACE_TOP + 67, sayNumber( "GUI:OnlineClanTagHeld", TAG_HELD_DAYS ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_LEFT, room );
		}
	}
	drawRefusal( board, BOX_PAD, ASK_TALL - 94, LAST - BOX_PAD );
	homeKey( board.pane, board.at( BOX_PAD, KEY_TOP, MIDDLE - 6, KEY_FOOT ), UIStyle::capitals( say( "GUI:Cancel" ) ), closeBox, 0, TRUE, HOME_TAB_TEXT );
	const IRegion2D key = board.at( MIDDLE + 6, KEY_TOP, LAST, KEY_FOOT );
	if (s_box == BOX_HAND_OVER)
		homeMainKey( board.pane, key, UIStyle::capitals( say( yes ) ), UnicodeString::TheEmptyString, pressYes, !OnlineIsClanAsked(), TRUE, HOME_TAB_TEXT );
	else
		homeRedKey( board.pane, key, UIStyle::capitals( say( yes ) ), UnicodeString::TheEmptyString, FALSE, pressYes );
}

static void drawBox( GameWindow *pane, WinInstanceData *instData )
{
	static const struct { const char *title, *yes; Int wide, tall; } SHAPES[] = { { "", "", 0, 0 },
		{ "GUI:OnlineClanInvite", "", INVITE_WIDE, INVITE_TALL }, { "GUI:OnlineClanManage", "", INVITE_WIDE, MANAGE_TALL },
		{ "GUI:OnlineClanRemove", "GUI:OnlineClanRemove", ASK_WIDE, ASK_TALL }, { "GUI:OnlineClanHandOver", "GUI:OnlineClanHandOver", ASK_WIDE, ASK_TALL },
		{ "GUI:OnlineClanLeave", "GUI:OnlineHubLeaveParty", ASK_WIDE, ASK_TALL },
		{ "GUI:OnlineClanDisband", "GUI:OnlineClanDisband", ASK_WIDE, ASK_TALL } };
	const Real wide = (Real)SHAPES[ s_box ].wide, tall = (Real)SHAPES[ s_box ].tall;
	OnlineBoard board;
	board.pane = pane;
	board.sight = homePaneBegin( pane );
	homeStandOn( TRUE );
	const Real across = homeUnits( board.sight.hi.x - board.sight.lo.x ), down = homeUnits( board.sight.hi.y - board.sight.lo.y );
	board.zero = homeIn( board.sight, ( across - wide ) / 2, ( down - tall ) / 2, ( across + wide ) / 2, ( down + tall ) / 2 );
	homeBoxGround( pane, board.zero, say( SHAPES[ s_box ].title ), BOX_KEYS, closeBox );
	if (s_box == BOX_INVITE)
		drawInviteBox( board );
	else if (s_box == BOX_MANAGE)
		drawManageBox( board );
	else
		drawAskBox( board, SHAPES[ s_box ].yes );
	homeStandOn( FALSE );
}

//-------------------------------------------------------------------------------------------------
// Without a clan: the form that founds one, and the clans that asked.
//-------------------------------------------------------------------------------------------------

static Bool canFound( void )
{
	return isNameFit( typedIn( s_name ) ) && tagState( typedIn( s_tag ) ) == TAG_FREE && s_mine.foundWait <= 0 && !OnlineIsClanAsked();
}

static void pressFound( Int )
{
	if (!canFound())
		return;
	s_refusal.clear();
	OnlineFoundClan( typedIn( s_name ), typedIn( s_tag ) );
}

/// the clan's page, a list's row, the ladder and the chat as they will read
static void drawPreview( const OnlineProfileView &view, Real left, Real right )
{
	const OnlineBoard &board = view.board;
	const UnicodeString tag = typedIn( s_tag );
	const AsciiString nick = nickInClan( view.nick, tag );
	board.capitals( left, 500, say( "GUI:OnlineClanPreview" ) );
	const IRegion2D ground = board.at( left, 516, right, 936 );
	homeFill( ground, UIStyle::withAlpha( BLACK, 90 ) );
	homeEdge( ground, UIStyle::FRAME );
	drawPlate( board, left + 16, 532, left + 186, 636, tag, TEXT_TITLE );
	board.title( left + 212, 562, typedIn( s_name ), right - left - 228 );
	const Real leader = board.capitals( left + 212, 606, roleWord( ONLINE_CLAN_LEADER ) );
	board.name( left + 222 + leader, 605, nick, TEXT_HINT, FALSE, HOME_LEFT, 240 );
	drawMyRow( board, left + 16, 656, right - 16, 744, nick );

	const Real first = left + 16, last = right - 16;
	homeFill( board.at( first, 760, last, 820 ), UIStyle::withAlpha( BLACK, 120 ) );
	board.words( first + 50, 790, view.card.rank > 0 ? number( view.card.rank ) : UnicodeString( u"-" ), TEXT_KEY, UIStyle::INK, TRUE, HOME_RIGHT );
	board.picture( homePlayerPortrait( view.id, view.nick ), first + 66, 770, first + 106, 810 );
	board.name( first + 120, 790, nick, TEXT_BODY, FALSE, HOME_LEFT, 276 );
	const Bool isRanked = UIStyle::playerTier( view.card ) != UIStyle::TIER_UNRANKED;
	board.words( last - 16, 790, isRanked ? UIStyle::ladderText( view.card.shown(), view.card.hasElo ) : UnicodeString( u"-" ), TEXT_KEY, UIStyle::INK, TRUE,
		HOME_RIGHT );

	homeFill( board.at( first, 836, last, 920 ), UIStyle::withAlpha( BLACK, 120 ) );
	UnicodeString joined;
	joined.format( say( "GUI:ChatClanJoined" ), OnlineNickText( nick ).str() );
	board.words( first + 16, 866, joined, TEXT_BODY, UIStyle::MUTED, FALSE, HOME_LEFT, last - first - 32 );
	const ICoord2D line = board.at( first + 16, 891, 0, 0 ).lo;
	const HomeName said = homeName( nick, TEXT_BODY, TRUE, line.x, line.y, UIStyle::GOLD, HOME_LEFT, homePx( 400.0f ) );
	board.words( first + 26 + homeUnits( said.width ), 891, say( "GUI:OnlineClanHello" ), TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, 120 );
}

static void drawFounding( const OnlineProfileView &view )
{
	enum { BLOCK_RIGHT = 644, FIRST = LEFT + 16, LAST = 628, CELLS_TOP = 350, CELLS_TALL = 116, SHORT_CELLS = 92, KEY_TALL = 56, SHORT_KEY = 74 };
	const OnlineBoard &board = view.board;
	if (!board.block( LEFT, TOP, BLOCK_RIGHT, view.foot ))
		return;
	const Bool isShort = view.foot < FULL_FOOT;		// a phone's has no room for how it will look
	const Real keyFoot = view.foot - 16, keyTop = keyFoot - ( isShort ? SHORT_KEY : KEY_TALL );
	board.head( FIRST, 198, "GUI:OnlineClanFound" );
	drawNameField( board, FIRST, LAST, 252 );
	drawTagCells( board, FIRST, LAST, CELLS_TOP, isShort ? SHORT_CELLS : CELLS_TALL );
	if (!isShort)
		drawPreview( view, FIRST, LAST );
	if (s_mine.foundWait > 0)
		board.words( ( FIRST + LAST ) / 2, keyTop - 10, sayCount( "GUI:OnlineClanTooSoon", daysOf( s_mine.foundWait ) ), TEXT_HINT, HOME_RED, FALSE, HOME_CENTRE,
			LAST - FIRST );
	else if (s_refused == "clan.found")
		drawRefusal( board, ( FIRST + LAST ) / 2, keyTop - 10, LAST - FIRST, HOME_CENTRE );
	homeMainKey( board.pane, board.at( FIRST, keyTop, LAST, keyFoot ), UIStyle::capitals( say( "GUI:OnlineClanFoundKey" ) ), UnicodeString::TheEmptyString,
		pressFound, canFound(), FALSE, TEXT_BODY );
}

enum { INVITATION_ROW = 202, INVITATIONS_TOP = 216 };

static void pressAccept( Int clan )
{
	doClan( ONLINE_CLAN_ACCEPT, clan );
}

static void pressDecline( Int clan )
{
	doClan( ONLINE_CLAN_DECLINE, clan );
}

static Int invitationsFit( const OnlineProfileView &view )
{
	return max( 1, REAL_TO_INT( ( view.foot - INVITATIONS_TOP ) / INVITATION_ROW ) );
}

static void drawInvitation( const OnlineBoard &board, const OnlineClanInvitation &asked, Real top )
{
	enum { FIRST = 672, LAST = 1224, WORDS = FIRST + 170 };
	drawPlate( board, FIRST, top + 16, FIRST + 146, top + 106, OnlineNickText( asked.tag ), TEXT_NAME );
	const Real left = board.words( LAST, top + 29, sayCount( "GUI:OnlinePassDaysLeft", daysOf( asked.leftSeconds ) ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_RIGHT );
	board.title( WORDS, top + 28, OnlineNickText( asked.name ), LAST - WORDS - left - 16, TEXT_FIGURE );
	UnicodeString members;
	members.format( u"%d / %d", asked.members, max( s_mine.mostMembers, asked.members ) );
	const struct { Int x; const char *label; UnicodeString value; } figures[] = { { WORDS, "GUI:OnlineClanMembers", s_mine.mostMembers ? members : number( asked.members ) },
		{ WORDS + 116, "Buddy:Online", number( asked.online ) }, { WORDS + 238, "GUI:OnlineClanElo", number( asked.elo ) } };
	for (size_t i = 0; i < ARRAY_SIZE( figures ); ++i)
	{
		const Int room = ( i + 1 < ARRAY_SIZE( figures ) ? figures[ i + 1 ].x : LAST + 8 ) - figures[ i ].x - 8;
		board.capitals( (Real)figures[ i ].x, top + 62, say( figures[ i ].label ), UIStyle::MUTED, HOME_LEFT, room );
		board.words( (Real)figures[ i ].x, top + 86, figures[ i ].value, TEXT_KEY, UIStyle::INK, TRUE, HOME_LEFT, room );
	}
	const Real from = board.capitals( WORDS, top + 122, say( "GUI:OnlineClanInvitedBy" ) );
	board.name( WORDS + from + 10, top + 121, asked.by, TEXT_HINT, FALSE, HOME_LEFT, LAST - WORDS - from - 10 );
	const Bool isLive = !OnlineIsClanAsked();
	homeKey( board.pane, board.at( WORDS, top + 144, WORDS + 186, top + 180 ), UIStyle::capitals( say( "GUI:Accept" ) ), pressAccept, asked.clan, isLive );
	homeKey( board.pane, board.at( WORDS + 196, top + 144, LAST, top + 180 ), UIStyle::capitals( say( "GUI:FriendDecline" ) ), pressDecline, asked.clan, isLive );
}

static void drawInvitations( const OnlineProfileView &view )
{
	enum { BLOCK_LEFT = 656, FIRST = 672, LAST = 1224 };
	const OnlineBoard &board = view.board;
	if (!board.block( BLOCK_LEFT, TOP, RIGHT, view.foot ))
		return;
	const Real head = board.head( FIRST, 198, "GUI:OnlineClanInvitations" );
	const std::vector<OnlineClanInvitation> &asked = s_mine.invitations;
	if (s_refused == "clan.answer")
		drawRefusal( board, LAST, 198, LAST - FIRST - head - 40, HOME_RIGHT );
	if (asked.empty())
	{
		board.words( FIRST, 252, say( "GUI:OnlineClanNoInvitations" ), TEXT_HINT, UIStyle::MUTED );
		return;
	}
	board.words( FIRST + head + 10, 198, number( (Int)asked.size() ), TEXT_HINT, UIStyle::INK, TRUE );
	const Int all = (Int)asked.size(), fit = invitationsFit( view ), first = min( view.first, max( 0, all - fit ) );
	for (Int i = first; i < all && i < first + fit; ++i)
	{
		const Real top = (Real)( INVITATIONS_TOP + ( i - first ) * INVITATION_ROW );
		if (i > first)
			board.across( FIRST, top, LAST );
		drawInvitation( board, asked[ i ], top );
	}
	if (all > fit && !TouchUI_enabled())		// a phone's page has its own bar
		homeScrollBar( board.at( RIGHT - 9, INVITATIONS_TOP, RIGHT - 6, view.foot - 4 ), first, first + fit, all );
}

//-------------------------------------------------------------------------------------------------
// A clan: whose it is with its figures, and its members.
//-------------------------------------------------------------------------------------------------

static void drawClanKeys( const OnlineBoard &board, Int role )
{
	enum { FIRST = 1056, LAST = 1224, PITCH = 42, TALL = 34, MIDDLE = 246 };
	struct ClanKey { const char *label; HomePress press; };
	std::vector<ClanKey> keys;
	const ClanKey invite = { "GUI:OnlineClanInvite", openInvite }, manage = { "GUI:OnlineClanManage", openManage }, leave = { "GUI:OnlineClanLeave", askLeave };
	if (role >= ONLINE_CLAN_OFFICER)
		keys.push_back( invite );
	if (role == ONLINE_CLAN_LEADER)
		keys.push_back( manage );
	keys.push_back( leave );
	const Real top = MIDDLE - ( (Int)keys.size() * PITCH - ( PITCH - TALL ) ) / 2.0f;
	for (size_t i = 0; i < keys.size(); ++i)
	{
		const IRegion2D at = board.at( FIRST, top + i * PITCH, LAST, top + i * PITCH + TALL );
		const UnicodeString words = UIStyle::capitals( say( keys[ i ].label ) );
		if (keys[ i ].press == askLeave)
		{
			homeRedKey( board.pane, at, words, UnicodeString::TheEmptyString, FALSE, keys[ i ].press, 0, TEXT_LABEL );
			continue;
		}
		const Bool isFull = keys[ i ].press == openInvite && s_mine.mostMembers > 0 && (Int)s_mine.members.size() >= s_mine.mostMembers;
		homeKey( board.pane, at, words, keys[ i ].press, 0, !isFull );
		if (isFull && homeHovered( board.pane, at ))
			TheMouse->setCursorTooltip( say( "GUI:OnlineClanFull" ) );
	}
}

static void drawClanHead( const OnlineBoard &board, const OnlineClan &clan, Int role )
{
	enum { STRIP_FOOT = 316, NAME = 272, MINE_AT = 630, MINE_PITCH = 140, HIS_AT = 770, HIS_PITCH = 160 };
	if (!board.block( LEFT, TOP, RIGHT, STRIP_FOOT ))
		return;
	const Bool isMine = role != NO_ROLE;
	const Int figuresAt = isMine ? MINE_AT : HIS_AT, pitch = isMine ? MINE_PITCH : HIS_PITCH;
	drawPlate( board, 76, 194, 246, 298, OnlineNickText( clan.tag ), TEXT_TITLE );
	board.title( NAME, 214, OnlineNickText( clan.name ), figuresAt - NAME - 24 );
	UnicodeString founded;
	founded.format( say( "GUI:OnlineClanFounded" ), dayWords( clan.founded ).str() );
	board.words( NAME, 250, founded, TEXT_HINT, UIStyle::MUTED, FALSE, HOME_LEFT, figuresAt - NAME - 24 );
	Int here = 0;
	for (size_t i = 0; i < clan.members.size(); ++i)
	{
		const OnlineClanMember &member = clan.members[ i ];
		here += member.presence != ONLINE_PRESENCE_OFFLINE;
		if (member.role != ONLINE_CLAN_LEADER)
			continue;
		const Real leader = board.capitals( NAME, 282, roleWord( ONLINE_CLAN_LEADER ) );
		board.name( NAME + leader + 10, 281, member.nick, TEXT_HINT, FALSE, HOME_LEFT, figuresAt - NAME - leader - 34 );
	}
	const Int all = (Int)clan.members.size();
	UnicodeString members;
	members.format( u"%d / %d", all, clan.mostMembers );
	const struct { const char *label; UnicodeString value; } figures[] = { { "GUI:OnlineClanMembers", members }, { "Buddy:Online", number( here ) },
		{ "GUI:OnlineClanElo", number( clan.elo ) } };
	for (size_t i = 0; i < ARRAY_SIZE( figures ); ++i)
	{
		const Real x = (Real)( figuresAt + (Int)i * pitch );
		board.capitals( x, 222, say( figures[ i ].label ), UIStyle::MUTED, HOME_LEFT, pitch - 8 );
		board.words( x, 252, figures[ i ].value, TEXT_FIGURE, UIStyle::INK, TRUE, HOME_LEFT, pitch - 8 );
	}
	board.bar( figuresAt, figuresAt + 100, 274, all, clan.mostMembers, 4 );
	if (!isMine)
		return;
	drawClanKeys( board, role );
	if (s_boxPane == NULL)
		drawRefusal( board, MINE_AT, 298, 410 );
}

enum { MEMBERS_TOP = 374, MEMBERS_RIGHT = RIGHT - 12 };

static Real memberRow( void )
{
	return TouchUI_enabled() ? 56.0f : 40.0f;
}

static Real openedRow( void )
{
	return TouchUI_enabled() ? 70.0f : 50.0f;
}

static Int membersFit( const OnlineProfileView &view, Bool isOpened )
{
	return max( 1, REAL_TO_INT( ( view.foot - MEMBERS_TOP - ( isOpened ? openedRow() : 0.0f ) ) / memberRow() ) );
}

static void pressMember( Int id )
{
	s_opened = s_opened == id ? 0 : id;
}

static void lookAt( Int id )
{
	const OnlineClanMember *member = s_view ? memberOf( s_view->isMine ? s_mine : s_his, id ) : NULL;
	if (member == NULL)
		return;
	SetLookAtPlayer( id, member->nick );
	GameSpyToggleOverlay( GSOVERLAY_PLAYERINFO );
}

static void writeTo( Int id )
{
	FriendsOpenBox( id );
}

static void befriend( Int id )
{
	if (const OnlineClanMember *member = memberOf( s_mine, id ))
		OnlineAddFriend( member->nick );
}

static void takeToParty( Int id )
{
	if (const OnlineClanMember *member = memberOf( s_mine, id ))
		OnlineInviteToParty( member->nick );
}

static void promote( Int id )
{
	doClan( ONLINE_CLAN_PROMOTE, id );
}

static void demote( Int id )
{
	doClan( ONLINE_CLAN_DEMOTE, id );
}

/// what may be done with him, and at the right what my role may do to him
static void drawMemberKeys( const OnlineBoard &board, const OnlineClanMember &member, Int role, Real top )
{
	enum { FIRST = 116, LAST = MEMBERS_RIGHT - 12, GAP = 8 };
	const Real keyTop = top + 6, keyFoot = top + openedRow() - 10;
	homeFill( board.at( LEFT + 1, top, MEMBERS_RIGHT, top + openedRow() ), UIStyle::withAlpha( BLACK, 110 ) );
	std::vector<OnlineFriend> friends;
	OnlineGetFriends( friends );
	const OnlineFriend *known = friendOf( friends, member.id );
	const Bool isFriend = known && known->status == ONLINE_FRIEND_ACCEPTED, isAsked = known && known->status == ONLINE_FRIEND_PENDING_OUT;
	Real x = FIRST;
	x += wordKey( board, x, 0, keyTop, keyFoot, say( "GUI:OnlineSectionProfile" ), lookAt, member.id ) + GAP;
	if (isFriend)
		x += wordKey( board, x, 0, keyTop, keyFoot, say( "GUI:OnlineProfileMessage" ), writeTo, member.id ) + GAP;
	else
		x += wordKey( board, x, 0, keyTop, keyFoot, say( isAsked ? "GUI:FriendRequestSent" : "GUI:AddFriend" ), befriend, member.id, known == NULL ) + GAP;
	const Bool isFree = member.presence != ONLINE_PRESENCE_OFFLINE && member.presence != ONLINE_PRESENCE_MATCH;
	wordKey( board, x, 0, keyTop, keyFoot, say( "GUI:OnlineClanToParty" ), takeToParty, member.id,
		isFree && OnlineInviteByNickAvailable() && !onlineRoomLive() );

	x = LAST;
	if (onlineClanMayRemove( role, member.role ))
		x -= wordKey( board, 0, x, keyTop, keyFoot, say( "GUI:OnlineClanRemove" ), askRemove, member.id, TRUE, TRUE ) + GAP;
	if (role != ONLINE_CLAN_LEADER)
		return;
	x -= wordKey( board, 0, x, keyTop, keyFoot, say( "GUI:OnlineClanHandOver" ), askHandOver, member.id ) + GAP;
	if (member.role == ONLINE_CLAN_OFFICER)
		wordKey( board, 0, x, keyTop, keyFoot, say( "GUI:OnlineClanDemote" ), demote, member.id, !OnlineIsClanAsked() );
	else
		wordKey( board, 0, x, keyTop, keyFoot, say( "GUI:OnlineClanPromote" ), promote, member.id, !OnlineIsClanAsked() );
}

static void drawMember( const OnlineBoard &board, const OnlineClanMember &member, Real middle )
{
	enum { RANK = 15, ROLE_ICON = 428, ICON = 15, LEAST_ELO = 800, ELO_SPAN = 1600 };
	board.picture( homePlayerPortrait( member.id, member.nick ), 76, middle - RANK, 76 + 2 * RANK, middle + RANK );
	board.name( 116, middle, member.nick, TEXT_BODY, FALSE, HOME_LEFT, 290 );
	if (member.role != ONLINE_CLAN_MEMBER)
	{
		const ICoord2D icon = board.at( ROLE_ICON, middle, 0, 0 ).lo;
		homeIcon( member.role == ONLINE_CLAN_LEADER ? "Leader" : "Officer", icon.x, icon.y, ICON, UIStyle::INK );
	}
	board.words( 446, middle, roleWord( member.role ), TEXT_HINT, member.role == ONLINE_CLAN_MEMBER ? UIStyle::MUTED : UIStyle::INK, FALSE, HOME_LEFT, 100 );
	board.words( 610, middle, member.level > 0 ? number( member.level ) : UnicodeString( u"-" ), TEXT_HINT, UIStyle::INK, FALSE, HOME_RIGHT );
	board.words( 690, middle, number( member.elo ), TEXT_KEY, UIStyle::INK, TRUE, HOME_RIGHT );
	board.bar( 706, 826, middle - 2, member.elo - LEAST_ELO, ELO_SPAN, 4 );
	board.words( 870, middle, dayWords( member.joined ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_LEFT, 150 );
	const Bool isHere = member.presence != ONLINE_PRESENCE_OFFLINE;
	if (isHere)
		drawLamp( board, 1040, middle );
	board.words( 1054, middle, isHere || member.seenSeconds < 0 ? presenceWords( member.presence ) : homeAge( member.seenSeconds ), TEXT_HINT,
		isHere ? UIStyle::INK : UIStyle::MUTED, FALSE, HOME_LEFT, 160 );
}

static void drawMembers( const OnlineProfileView &view, const OnlineClan &clan, Int role )
{
	enum { BLOCK_TOP = 328, HEADS = 348, RULE = 366 };
	const OnlineBoard &board = view.board;
	if (!board.block( LEFT, BLOCK_TOP, RIGHT, view.foot ))
		return;
	const Bool isMine = role != NO_ROLE;
	const struct { Real x; const char *label; HomeAlign align; Real room; } heads[] = { { 116, "GUI:OnlineLadderPlayer", HOME_LEFT, 290 },
		{ 420, "GUI:OnlineClanRole", HOME_LEFT, 110 }, { 610, "GUI:OnlineClanLevel", HOME_RIGHT, 74 }, { 690, "GUI:OnlineLadderRatingLabel", HOME_RIGHT, 68 },
		{ 870, "GUI:OnlineClanJoinedOn", HOME_LEFT, 154 } };
	for (size_t i = 0; i < ARRAY_SIZE( heads ); ++i)
		board.capitals( heads[ i ].x, HEADS, say( heads[ i ].label ), UIStyle::MUTED, heads[ i ].align, heads[ i ].room );
	const Real ordered = 1034 + board.capitals( 1034, HEADS, say( isMine ? "GUI:OnlineClanSeen" : "GUI:OnlineClanStatus" ), UIStyle::ACTIVE, HOME_LEFT, 174 );
	homeMark( board.at( ordered + 4, HEADS - 7, ordered + 18, HEADS + 7 ), HOME_MARK_OPEN, UIStyle::ACTIVE, 0.7f );
	board.across( LEFT, RULE, RIGHT );

	const OnlineClanMember *opened = isMine ? memberOf( clan, s_opened ) : NULL;
	const Int all = (Int)clan.members.size(), fit = membersFit( view, opened != NULL ), first = min( view.first, max( 0, all - fit ) );
	Real top = MEMBERS_TOP;
	for (Int i = first; i < all && i < first + fit; ++i)
	{
		const OnlineClanMember &member = clan.members[ i ];
		const Real foot = top + memberRow();
		const IRegion2D row = board.at( LEFT + 1, top, MEMBERS_RIGHT, foot );
		const Bool isMe = member.id == localId(), isPressed = !isMine || !isMe;
		if (i % 2)
			homeFill( row, GameMakeColor( 255, 255, 255, 9 ) );
		if (&member == opened)
			homeFill( row, UIStyle::withAlpha( UIStyle::EDGE, 90 ) );
		else if (isMe)
			UIStyle::menuRow( row, UIStyle::ROW_LOCAL );
		else if (member.id == view.id || homeHovered( board.pane, row ))
			homeFill( row, GameMakeColor( 255, 255, 255, 18 ) );
		if (isPressed)
			homeCell( board.pane, row, isMine ? pressMember : lookAt, member.id );
		if (!isMine && member.id == view.id)
			homeFill( board.at( LEFT + 1, top, LEFT + 4, foot ), UIStyle::EDGE_LIT );
		drawMember( board, member, ( top + foot ) / 2 );
		if (&member == opened)
		{
			drawMemberKeys( board, member, role, foot );
			homeFill( board.at( LEFT + 1, top, LEFT + 4, foot + openedRow() ), UIStyle::ACTIVE );
			top += openedRow();
		}
		top += memberRow();
	}
	if (all > fit && !TouchUI_enabled())
		homeScrollBar( board.at( RIGHT - 9, MEMBERS_TOP, RIGHT - 6, view.foot - 4 ), first, first + fit, all );
}

/// another player without one, whom I may ask into mine
static void pressInviteHim( Int id )
{
	doClan( ONLINE_CLAN_INVITE, id );
}

static void drawNoClan( const OnlineProfileView &view )
{
	enum { STRIP_FOOT = 316, MIDDLE = 246, KEY_LEFT = 1056, KEY_RIGHT = 1224 };
	const OnlineBoard &board = view.board;
	if (!board.block( LEFT, TOP, RIGHT, STRIP_FOOT ))
		return;
	board.words( 76, MIDDLE, say( "GUI:OnlineClanNone" ), TEXT_FIGURE, UIStyle::MUTED, TRUE );
	if (myRole() < ONLINE_CLAN_OFFICER)
		return;
	Bool isAsked = FALSE;
	for (size_t i = 0; i < s_mine.guests.size(); ++i)
		isAsked = isAsked || s_mine.guests[ i ].id == view.id;
	homeKey( board.pane, board.at( KEY_LEFT, MIDDLE - 17, KEY_RIGHT, MIDDLE + 17 ),
		UIStyle::capitals( say( isAsked ? "GUI:FriendRequestSent" : "GUI:OnlineClanInvite" ) ), pressInviteHim, view.id, !isAsked && !OnlineIsClanAsked() );
	drawRefusal( board, KEY_LEFT - 16, MIDDLE, 500, HOME_RIGHT );
}

//-------------------------------------------------------------------------------------------------
// The section.
//-------------------------------------------------------------------------------------------------

static void readClans( const OnlineProfileView &view )
{
	if (OnlineGetClanSerial() != s_mineSerial)
	{
		s_mineSerial = OnlineGetClan( s_mine );
		onlineClanOrder( s_mine.members );
	}
	if (view.isMine)
		return;
	if (view.id != s_hisId)
	{
		s_hisId = view.id;
		s_his = OnlineClan();
		s_hisAsked = ONLINE_ASK_NONE;
		s_hisSerial = 0;
		OnlineRequestClanOf( view.id );
	}
	if (OnlineGetClanOfSerial( view.id ) != s_hisSerial)
	{
		s_hisSerial = OnlineGetClanOfSerial( view.id );
		s_hisAsked = OnlineGetClanOf( view.id, s_his );
		onlineClanOrder( s_his.members );
	}
}

/// the seconds a "toosoon" stands for: what was changed, and may not be again before that
static Int waitOf( const AsciiString &what )
{
	if (what != "clan.edit")
		return s_mine.foundWait;
	const Bool isRenamed = typedIn( s_name ).compare( OnlineNickText( s_mine.name ) ) != 0;
	return max( isRenamed ? s_mine.renameWait : 0, tagState( typedIn( s_tag ) ) != TAG_MINE ? s_mine.retagWait : 0 );
}

static void takeAnswer( void )
{
	AsciiString what, code;
	if (!OnlineTakeClanAnswer( what, code ))
		return;
	DEBUG_LOG(( "ONLINE CLAN answer %s %s\n", what.str(), code.isEmpty() ? "ok" : code.str() ));
	s_refused = what;
	s_refusal = code.isEmpty() ? UnicodeString::TheEmptyString : onlineClanRefusal( code, waitOf( what ) );
	s_isNameRefused = code == "badname" || code == "nametaken";
	if (!code.isEmpty())
		return;
	if (s_box != BOX_INVITE)
		closeBox();
	else if (what == "clan.invite")
		GadgetTextEntrySetText( s_name, UnicodeString::TheEmptyString );
}

void onlineClanPageTick( OnlineProfileView &view, Bool isOpen )
{
	s_view = &view;
	readClans( view );
	takeAnswer();
	if (s_boxPane && !mayBoxStand())
		closeBox();
	const Bool isFounding = isOpen && view.isMine && s_mineSerial != 0 && s_mine.id == 0;
	if (s_boxPane == NULL && isFounding != ( s_name != NULL ))
	{
		if (!isFounding)
			dropFields();
		else if (view.board.pane)
			makeFields( view.board.pane, TRUE );
	}
	followFields();
}

void onlineClanPageDraw( OnlineProfileView &view )
{
	s_view = &view;
	const OnlineClan &clan = view.isMine ? s_mine : s_his;
	const Bool isAnswered = view.isMine ? s_mineSerial != 0 : s_hisId == view.id && s_hisAsked == ONLINE_ASK_READY;
	if (!isAnswered)
	{
		if (!view.isMine && s_hisAsked == ONLINE_ASK_FAILED)
			view.board.words( LEFT + 16, 198, say( "GUI:OnlineNameUnavailable" ), TEXT_HINT, UIStyle::MUTED );
		return;
	}
	if (clan.id != 0)
	{
		const Int role = view.isMine ? myRole() : (Int)NO_ROLE;
		drawClanHead( view.board, clan, role );
		drawMembers( view, clan, role );
	}
	else if (view.isMine)
	{
		drawFounding( view );
		drawInvitations( view );
	}
	else
		drawNoClan( view );
}

Int onlineClanPageMostTurned( const OnlineProfileView &view )
{
	const OnlineClan &clan = view.isMine ? s_mine : s_his;
	const Int most = clan.id == 0 ? (Int)clan.invitations.size() - invitationsFit( view )
		: (Int)clan.members.size() - membersFit( view, view.isMine && memberOf( clan, s_opened ) != NULL );
	return max( 0, most );
}

void onlineClanPageClose( void )
{
	closeBox();
	dropFields();
	s_view = NULL;
	s_opened = s_hisId = 0;
	s_mineSerial = 0;		// read again with the next page
	s_refusal.clear();
}
