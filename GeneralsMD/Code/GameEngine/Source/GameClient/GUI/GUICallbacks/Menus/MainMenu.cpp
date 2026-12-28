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

// FILE: MainMenu.cpp /////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, October 2001
// Description: Main menu window callbacks
//
// The fork's own main menu is SoloHome.cpp.  MainMenuInit serves a mod's retail MainMenu.wnd;
// MainMenuSystem serves both.
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "gamespy/ghttp/ghttp.h"

#include "Lib/BaseType.h"
#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RandomValue.h"
#include "Common/UserPreferences.h"
#include "Common/GameLOD.h"
#include "Common/FileSystem.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/ExtendedMessageBox.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Display.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/HeaderTemplate.h"
#include "GameClient/MapUtil.h"
#include "GameClient/OpeningDoors.h"
#include "GameClient/Shell.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/SkirmishRoom.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/UIStyle.h"
#include "GameNetwork/GUIUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/WindowVideoManager.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/HotKey.h"
#include "GameClient/GameClient.h"
#include "GameClient/GUICallbacks.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameClient/GameWindowTransitions.h"

#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/BuddyThread.h"

#include "GameNetwork/DownloadManager.h"
#include "GameNetwork/GameSpy/MainMenuUtils.h"
#include "GameNetwork/Online/OnlineQueues.h"

#include "GameClient/CDCheck.h"
//Added By Saad
//for accessing the InGameUI
#include "GameClient/InGameUI.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif


// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////

static Bool raiseMessageBoxes = TRUE;
static Bool campaignSelected = FALSE;
#if defined _DEBUG || defined _INTERNAL || defined _PROFILE
static GameWindow *buttonCampaign = NULL;
#ifdef TEST_COMPRESSION
static GameWindow *buttonCompressTest = NULL;
void DoCompressTest( void );
#endif // TEST_COMPRESSION
#endif

// window pointers --------------------------------------------------------------------------------
static GameWindow *parentMainMenu = NULL;
static GameWindow *buttonMultiPlayer = NULL;
static GameWindow *buttonOnline = NULL;
static GameWindow *buttonOptions = NULL;
static GameWindow *buttonCredits = NULL;
static GameWindow *buttonExit = NULL;
static GameWindow *buttonSkirmish = NULL;
static GameWindow *buttonLoad = NULL;
static GameWindow *buttonReplay = NULL;
static GameWindow *buttonWorldBuilder = NULL;
static GameWindow *getUpdate = NULL;

static Bool buttonPushed = FALSE;
static Bool isShuttingDown = FALSE;
static Bool startGame = FALSE;
static Bool FirstTimeRunningTheGame = TRUE;

//Added by Saad
void AcceptResolution();
void DeclineResolution();
GameWindow *resAcceptMenu = NULL;
extern DisplaySettings oldDispSettings, newDispSettings;
extern Bool dispChanged;

void HandleCanceledDownload( Bool )
{
	buttonPushed = FALSE;
}

static void quitCallback( void )
{
	buttonPushed = TRUE;
	TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_EXIT_SELECTED]);
	TheShell->pop();
	TheGameEngine->setQuitting( TRUE );

	if (TheGameLogic->isInGame())
		TheMessageStream->appendMessage( GameMessage::MSG_CLEAR_GAME_DATA );
}


void setupGameStart(AsciiString mapName, GameDifficulty diff)
{
	TheCampaignManager->setGameDifficulty(diff);
	buttonPushed = TRUE;

	startGame = TRUE;
	TheWritableGlobalData->m_pendingFile = mapName;
	TheShell->reverseAnimatewindow();
	TheTransitionHandler->setGroup("FadeWholeScreen");
}

void prepareCampaignGame(GameDifficulty diff)
{
	OptionPreferences pref;
	pref.setCampaignDifficulty(diff);
	pref.write();
	TheScriptEngine->setGlobalDifficulty(diff);

	buttonPushed = FALSE;
	setupGameStart(TheCampaignManager->getCurrentMap(), diff );
}

static MessageBoxReturnType cancelStartBecauseOfNoCD( void *userData )
{
	return MB_RETURN_CLOSE;
}

static MessageBoxReturnType checkCDCallback( void *userData )
{
	if (!IsFirstCDPresent())
	{
		return MB_RETURN_KEEPOPEN;
	}
	else
	{
		prepareCampaignGame((GameDifficulty)(Int)(intptr_t)userData);
		return MB_RETURN_CLOSE;
	}
}

static void doGameStart( void )
{
	startGame = FALSE;

	if (TheGameLogic->isInGame())
		TheGameLogic->clearGameData();

	// send a message to the logic for a new game
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
	msg->appendIntegerArgument(GAME_SINGLE_PLAYER);
	msg->appendIntegerArgument(TheCampaignManager->getGameDifficulty());
	msg->appendIntegerArgument(TheCampaignManager->getRankPoints());
	GameEngine_appendNewGameRates( msg, TheGlobalData->m_missionGameSpeedPercent );
	InitRandom(0);

	isShuttingDown = TRUE;
}

static void checkCDBeforeCampaign(GameDifficulty diff)
{
	if (!IsFirstCDPresent())
	{
		// popup a dialog asking for a CD
		ExMessageBoxOkCancel(TheGameText->fetch("GUI:InsertCDPrompt"), TheGameText->fetch("GUI:InsertCDMessage"),
			(void *)diff, checkCDCallback, cancelStartBecauseOfNoCD);
	}
	else
	{
		prepareCampaignGame(diff);
	}
}

/// the skirmish room (SkirmishGameOptionsMenu.cpp)
static void enterSkirmishRoom( void )
{
	if( campaignSelected || buttonPushed )
		return;
	SkirmishRoomSetMode( HOST_MODE_CLASSIC );
	buttonPushed = TRUE;
	campaignSelected = TRUE;
#ifdef _CAMPEA_DEMO
	TheCampaignManager->setCampaign( "MD_CAMPEA_DEMO" );
	checkCDBeforeCampaign(DIFFICULTY_NORMAL);
	return;
#endif
	TheShell->push( AsciiString("Menus/SkirmishGameOptionsMenu.wnd") );
	TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_SKIRMISH_SELECTED]);
}

static void shutdownComplete( WindowLayout *layout )
{
	isShuttingDown = FALSE;

	// hide the layout
	layout->hide( TRUE );

	// our shutdown is complete
	TheShell->shutdownComplete( layout );

}  // end if

/// -nomultiplayer, the launcher's Play past a waiting update: Multiplayer answers nothing
static Bool multiplayerLocked( GameWindow *window )
{
	return window != NULL && window == buttonMultiPlayer && TheGlobalData && TheGlobalData->m_noMultiplayer;
}

static GameWindow *findWindow( const char *name )
{
	return TheWindowManager->winGetWindowFromId( parentMainMenu, TheNameKeyGenerator->nameToKey( AsciiString( name ) ) );
}

void MainMenuOpened( WindowLayout *layout, GameWindow *parent )
{
	TheWritableGlobalData->m_breakTheMovie = FALSE;

	TheShell->showShellMap(TRUE);
	TheMouse->setVisibility(TRUE);
	buttonPushed = FALSE;
	isShuttingDown = FALSE;
	startGame = FALSE;
	campaignSelected = FALSE;

	layout->hide( FALSE );

	if (TheGameSpyPeerMessageQueue && !TheGameSpyPeerMessageQueue->isConnected())
	{
		DEBUG_LOG(("Tearing down GameSpy from MainMenuOpened()\n"));
		TearDownGameSpy();
	}
	if (TheMapCache)
		TheMapCache->updateCache();

	TheShell->loadScheme("MainMenu");
	raiseMessageBoxes = TRUE;

	if(FirstTimeRunningTheGame)
	{
		if(!OpeningDoors_areUp())
			TheTransitionHandler->reverse("FadeWholeScreen");
		FirstTimeRunningTheGame = FALSE;
	}

	layout->bringForward();
	// set keyboard focus to main parent: Escape and Enter come here
	TheWindowManager->winSetFocus( parent );
}

//-------------------------------------------------------------------------------------------------
/** Initialize the main menu */
//-------------------------------------------------------------------------------------------------
void MainMenuInit( WindowLayout *layout, void *userData )
{
	parentMainMenu = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( AsciiString( "MainMenu.wnd:MainMenuParent" ) ) );
	buttonMultiPlayer = findWindow( "MainMenu.wnd:ButtonMultiplayer" );
	buttonOnline = findWindow( "MainMenu.wnd:ButtonOnline" );
	buttonOptions = findWindow( "MainMenu.wnd:ButtonOptions" );
	buttonCredits = findWindow( "MainMenu.wnd:ButtonCredits" );
	buttonExit = findWindow( "MainMenu.wnd:ButtonExit" );
	buttonSkirmish = findWindow( "MainMenu.wnd:ButtonSkirmish" );
	buttonLoad = findWindow( "MainMenu.wnd:ButtonLoadGame" );
	buttonReplay = findWindow( "MainMenu.wnd:ButtonReplay" );
	buttonWorldBuilder = findWindow( "MainMenu.wnd:ButtonWorldBuilder" );
	getUpdate = findWindow( "MainMenu.wnd:ButtonGetUpdate" );

#if defined _DEBUG || defined _INTERNAL || defined _PROFILE
	WinInstanceData instData;
#ifdef TEST_COMPRESSION
	instData.init();
	BitSet( instData.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
	instData.m_textLabelString = "Debug: Compress/Decompress Maps";
	instData.setTooltipText(UnicodeString(u"Only Used in Debug and Internal!"));
	buttonCompressTest = TheWindowManager->gogoGadgetPushButton( parentMainMenu,
																									 WIN_STATUS_ENABLED | WIN_STATUS_IMAGE,
																									 25, 175,
																									 400, 400,
																									 &instData, NULL, TRUE );
#endif // TEST_COMPRESSION

	instData.init();
	BitSet( instData.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
	instData.m_textLabelString = "Debug: Load Map";

	instData.setTooltipText(UnicodeString(u"Only Used in Debug and Internal!"));
	buttonCampaign = TheWindowManager->gogoGadgetPushButton( parentMainMenu,
																									 WIN_STATUS_ENABLED,
																									 25, 54,
																									 180, 26,
																									 &instData, NULL, TRUE );
#endif

	MainMenuOpened( layout, parentMainMenu );

}  // end MainMenuInit

//-------------------------------------------------------------------------------------------------
/** Main menu shutdown method */
//-------------------------------------------------------------------------------------------------
void MainMenuShutdown( WindowLayout *layout, void *userData )
{
	if (!startGame)
		isShuttingDown = TRUE;

	CancelPatchCheckCallback();

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;

	if( popImmediate )
	{
		shutdownComplete( layout );
		return;

	}  //end if

	if (!startGame)
		TheShell->reverseAnimatewindow();
}  // end MainMenuShutdown

extern Bool DontShowMainMenu;

////////////////////////////////////////////////////////////////////////////
//Added By Sadullah Nader
//Added as a fix to the resolution change
//Allows the user to confirm the change, goes back to the previous mode
//if the time to change expires.
////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
// Accept Resolution callback method
//-------------------------------------------------------------------------------------------------
void AcceptResolution()
{
	//Keep new settings and bail with setting the display changed flag
	//set to off
	oldDispSettings = newDispSettings;
	dispChanged = FALSE;
}

//-------------------------------------------------------------------------------------------------
// Decline Resolution callback method
//-------------------------------------------------------------------------------------------------
void DeclineResolution()
{
	//Revert back to old resolution and reset all necessary
	//parts of the shell

	if (TheDisplay->setDisplayMode(oldDispSettings.xRes, oldDispSettings.yRes,
										oldDispSettings.bitDepth, oldDispSettings.windowed))
	{
		dispChanged = FALSE;
		newDispSettings = oldDispSettings;

		TheWritableGlobalData->m_xResolution = newDispSettings.xRes;
		TheWritableGlobalData->m_yResolution = newDispSettings.yRes;

		TheHeaderTemplateManager->headerNotifyResolutionChange();
		TheMouse->mouseNotifyResolutionChange();

		AsciiString prefString;
		prefString.format("%d %d", newDispSettings.xRes, newDispSettings.yRes);

		OptionPreferences optionPref;
		optionPref["Resolution"] = prefString;
		optionPref.write();

		MainMenuRebuildShell();
	}
}

//-------------------------------------------------------------------------------------------------
// Accept/Decline Resolution dialog method: the message box in the menu language, as every other
//-------------------------------------------------------------------------------------------------
void DoResolutionDialog()
{
	UnicodeString resolutionNew;
	UnicodeString resTimerString = TheGameText->fetch("GUI:Resolution");
	resolutionNew.format(u": %dx%d\n", newDispSettings.xRes , newDispSettings.yRes);
	resTimerString.concat(resolutionNew);

	resAcceptMenu = MessageBoxOkCancel( TheGameText->fetch("GUI:Resolution"), resTimerString, AcceptResolution, DeclineResolution );
}

//-------------------------------------------------------------------------------------------------
/** Main menu update method */
//-------------------------------------------------------------------------------------------------
void DownloadMenuUpdate( WindowLayout *layout, void *userData );
void MainMenuUpdate( WindowLayout *layout, void *userData )
{
	if( TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() )
	{
		return;
	}

	if (TheDownloadManager && !TheDownloadManager->isDone())
	{
		TheDownloadManager->update();
		DownloadMenuUpdate(layout, userData);
	}

	if (raiseMessageBoxes)
	{
		RaiseGSMessageBox();
		raiseMessageBoxes = FALSE;
	}

	HTTPThinkWrapper();
	GameSpyUpdateOverlays();

	if (startGame && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
	{
		doGameStart();
	}

	// We'll only be successful if we've requested to
	if(isShuttingDown && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
	{
		shutdownComplete(layout);
	}

}  // end MainMenuUpdate

//-------------------------------------------------------------------------------------------------
/** Main menu input callback: nothing is its own */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType MainMenuInput( GameWindow *window, UnsignedInt msg,
																		WindowMsgData mData1, WindowMsgData mData2 )
{
	return MSG_IGNORED;

}  // end MainMenuInput

//-------------------------------------------------------------------------------------------------
/* Starts the map editor beside the game, without waiting for it.  WorldBuilder is a Windows program:
	 off Windows there is none to start, so this says it failed and the menu shows its "could not
	 load" box, as it does on Windows when the exe is missing. */
static Bool startWorldBuilder( const char *exe )
{
#if defined(_WIN32)
	return _spawnl(_P_NOWAIT, exe, exe, NULL) >= 0;
#else
	(void)exe;
	return FALSE;
#endif
}

void MainMenuOpenWorldBuilder( void )
{
#if defined _DEBUG
	const char *const exe = "WorldBuilderD.exe";
#elif defined _INTERNAL
	const char *const exe = "WorldBuilderI.exe";
#else
	const char *const exe = "WorldBuilder.exe";
#endif
	if( !startWorldBuilder( exe ) )
		MessageBoxOk( TheGameText->fetch( "GUI:WorldBuilder" ), TheGameText->fetch( "GUI:WorldBuilderLoadFailed" ), NULL );
}

//-------------------------------------------------------------------------------------------------
// The main menu's destroy tears GameSpy, ghttp and the DNS check down, which is right when the
// shell goes for good. The options menu rebuilds the shell after a resolution change, and in an
// online match that destroy came a frame later and took the session out from under the match
// (TheGameInfo NULL in GameLogic::update). The rebuild names the live main menu here first, and
// its destroy keeps everything up. ponytail: ghttp's reference from this menu is never returned
// after that, so ghttp stays started until the process ends.
//-------------------------------------------------------------------------------------------------
static GameWindow *mainMenuKeptOnline = NULL;

static void keepOnlineThroughRebuild( void )
{
	mainMenuKeptOnline = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( AsciiString( "MainMenu.wnd:MainMenuParent" ) ) );
}

void MainMenuRebuildShell( void )
{
	const Bool inMatch = TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	const UIStyle::OnlineTab tab = !inMatch && UIStyle::onlinePageShowing() ? UIStyle::onlineTabOpen() : UIStyle::ONLINE_TAB_NONE;
	const Bool isSolo = tab >= UIStyle::SOLO_TAB_HOME, isOnline = TheGameSpyInfo && !isSolo && tab != UIStyle::ONLINE_TAB_NONE;
	if( inMatch || isOnline )
		keepOnlineThroughRebuild();

	delete TheShell;
	TheShell = NULL;

	TheShell = MSGNEW("GameClientSubsystem") Shell;
	TheShell->init();

	TheInGameUI->notifyResolutionChange();

	//
	// Out of a match the shell is what you are looking at, so it opens on the main menu, and on the
	// online page over it when one was up.  In one, the menus were rebuilt for the next time you want
	// them and the thing on screen is the battlefield: pushing the main menu over a running game is
	// why the resolution list used to be greyed out in-game at all.  The command bar has just been
	// built from its layouts and comes up hidden, so it is put back.
	//
	if( inMatch )
	{
		//
		// A Shell is born active - the constructor says so, because a shell that is being built is
		// normally a shell somebody is about to look at.  In a match nobody is, and an active shell
		// is not a cosmetic detail: WindowXlat hands every mouse and key message to the window
		// system and then marks it used whenever the shell is active, so nothing reaches the
		// command translator, the selection translator or the camera.  The menus went on answering
		// clicks while production, unit orders, the camera keys and the whole keyboard did nothing.
		//
		TheShell->hideShell();

		ShowControlBar( TRUE );
		return;
	}
	TheShell->push( AsciiString("Menus/MainMenu.wnd") );
	if( isOnline )
	{
		WOLWelcomeMenuOpenTab( tab );
		TheShell->push( AsciiString("Menus/WOLWelcomeMenu.wnd"), TRUE );
	}
	else if( isSolo && UIStyle::onlineTabScreen( tab ) )
		TheShell->push( UIStyle::onlineTabScreen( tab ), TRUE );
}

/// a main menu's destroy gives the menu state up only when it is the menu in use, or none is
Bool MainMenu_destroyClearsMenu( const GameWindow *dying, const GameWindow *live )
{
	return live == NULL || dying == live;
}

//-------------------------------------------------------------------------------------------------
/** Main menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType MainMenuSystem( GameWindow *window, UnsignedInt msg,
										 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg )
	{

		//---------------------------------------------------------------------------------------------
		case GWM_CREATE:
		{
			ghttpStartup();
			break;
		}  // end case

		//---------------------------------------------------------------------------------------------
		case GWM_DESTROY:
		{
			// A resolution change deletes the shell and pushes a new main menu at once, but the window
			// manager frees the old one's windows, and sends this, on a later pass: after the new menu's
			// init has looked its own windows up.
			// Only the menu this file is driving gives its state up.
			if( MainMenu_destroyClearsMenu( window, parentMainMenu ) )
				parentMainMenu = NULL;
			// Thrown away by a resolution change in a match, not left: the online session, its relay
			// and the game info the running match reads every frame stay up.
			if( window != NULL && window == mainMenuKeptOnline )
			{
				mainMenuKeptOnline = NULL;
				DEBUG_LOG(("MainMenuSystem(GWM_DESTROY) - shell rebuilt while online, GameSpy kept\n"));
				break;
			}
			ghttpCleanup();
			DEBUG_LOG(("Tearing down GameSpy from MainMenuSystem(GWM_DESTROY)\n"));
			TearDownGameSpy();
			StopAsyncDNSCheck(); // kill off the async DNS check thread in case it is still running
			break;

		}  // end case

		// --------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{

			// if we're givin the opportunity to take the keyboard focus we must say we want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = TRUE;

			break;

		}  // end input
		//---------------------------------------------------------------------------------------------
		case GBM_MOUSE_ENTERING:
		case GBM_MOUSE_LEAVING:
		{
			// the shell map's scripts listen for these; the faction logos EA flashed are gone
			const Bool entering = msg == GBM_MOUSE_ENTERING;
			GameWindow *control = (GameWindow *)mData1;
			if( control == buttonOnline )
				TheScriptEngine->signalUIInteract(TheShellHookNames[entering ? SHELL_SCRIPT_HOOK_MAIN_MENU_ONLINE_HIGHLIGHTED : SHELL_SCRIPT_HOOK_MAIN_MENU_ONLINE_UNHIGHLIGHTED]);
			else if( control == buttonMultiPlayer )
				TheScriptEngine->signalUIInteract(TheShellHookNames[entering ? SHELL_SCRIPT_HOOK_MAIN_MENU_NETWORK_HIGHLIGHTED : SHELL_SCRIPT_HOOK_MAIN_MENU_NETWORK_UNHIGHLIGHTED]);
			else if( control == buttonOptions )
				TheScriptEngine->signalUIInteract(TheShellHookNames[entering ? SHELL_SCRIPT_HOOK_MAIN_MENU_OPTIONS_HIGHLIGHTED : SHELL_SCRIPT_HOOK_MAIN_MENU_OPTIONS_UNHIGHLIGHTED]);
			else if( control == buttonExit )
				TheScriptEngine->signalUIInteract(TheShellHookNames[entering ? SHELL_SCRIPT_HOOK_MAIN_MENU_EXIT_HIGHLIGHTED : SHELL_SCRIPT_HOOK_MAIN_MENU_EXIT_UNHIGHLIGHTED]);
			break;
		}
		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{

			GameWindow *control = (GameWindow *)mData1;

			if( buttonPushed )
				break;

#if defined _DEBUG || defined _INTERNAL || defined _PROFILE
			if( control == buttonCampaign )
			{
				buttonPushed = TRUE;
				TheShell->push(AsciiString( "Menus/MapSelectMenu.wnd" ));
				break;
			}
#ifdef TEST_COMPRESSION
			if( control == buttonCompressTest )
			{
				DoCompressTest();
				break;
			}
#endif // TEST_COMPRESSION
#endif
			if( multiplayerLocked( control ) )
				DEBUG_LOG(( "NOMULTIPLAYER: Multiplayer pressed, refused\n" ));
			else if( control == buttonMultiPlayer )
			{
				// straight to the LAN lobby (owner, 2026-11-25); Direct Connect is a key in there
				buttonPushed = TRUE;
				TheShell->push( AsciiString("Menus/LanLobbyMenu.wnd") );
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_NETWORK_SELECTED]);
			}
			else if( control == buttonOnline )
			{
				// back to the online screens the launcher's start opened: login, then the hub
				buttonPushed = TRUE;
				StartPatchCheck();
			}
			else if( control == buttonCredits )
			{
				buttonPushed = TRUE;
				TheShell->push( "Menus/CreditsMenu.wnd" );
			}
			else if( control == buttonLoad )
			{
				buttonPushed = TRUE;
				TheShell->push(AsciiString("Menus/SaveLoad.wnd"));
			}
			else if( control == buttonReplay )
			{
				buttonPushed = TRUE;
				TheShell->push(AsciiString("Menus/ReplayMenu.wnd"));
			}
			else if( control == buttonSkirmish )
				enterSkirmishRoom();
			else if( control == buttonOptions )
			{
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_OPTIONS_SELECTED]);

				// load the options menu
				WindowLayout *optLayout = TheShell->getOptionsLayout(TRUE);
				DEBUG_ASSERTCRASH(optLayout != NULL, ("unable to get options menu layout"));
				optLayout->runInit();
				optLayout->hide(FALSE);
				optLayout->bringForward();
			}  // end else if
			else if( control == buttonWorldBuilder && buttonWorldBuilder )
			{
				MainMenuOpenWorldBuilder();
			}
			else if( control == getUpdate && getUpdate )
			{
				StartDownloadingPatches();
			}
			else if( control == buttonExit )
			{
				// every game asks first, windowed or not, with keys of its own (QuitMenu's "EXIT?" is
				// about leaving a match)
				QuitMessageBoxYesNo(TheGameText->fetch("GUI:MainMenuExitTitle"), TheGameText->fetch("GUI:MainMenuExitMessage"), quitCallback, NULL);
			}  // end else if

			break;

		}  // end selected

		//---------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}  // end switch

	return MSG_HANDLED;

}  // end MainMenuSystem
