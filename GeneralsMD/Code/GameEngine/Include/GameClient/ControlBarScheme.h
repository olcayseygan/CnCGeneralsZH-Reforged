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

// FILE: ControlBarScheme.h /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Electronic Arts Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2002 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
//	created:	Apr 2002
//
//	Filename: 	ControlBarScheme.h
//
//	author:		Chris Huybregts
//	
//	purpose:	
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __CONTROL_BAR_SCHEME_H_
#define __CONTROL_BAR_SCHEME_H_

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "GameClient/Color.h"

//-----------------------------------------------------------------------------
// FORWARD REFERENCES /////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
class AsciiString;
class PlayerTemplate;
class Image;
enum TimeOfDay : Int;

//-----------------------------------------------------------------------------
// TYPE DEFINES ///////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#define MAX_CONTROL_BAR_SCHEME_IMAGE_LAYERS 6
#define CONTROL_BAR_SCHEME_FOREGROUND_IMAGE_LAYERS 3

// Class that holds the images the control bar will draw
//-----------------------------------------------------------------------------
class ControlBarSchemeImage
{
public:
	ControlBarSchemeImage( void );
	~ControlBarSchemeImage( void );

	AsciiString m_name;						///< Name of the image
	ICoord2D m_position;					///< the position we'll draw it at
	ICoord2D m_size;							///< the size of the image needed when we draw it
	Image *m_image;								///< the actual pointer to the mapped image
	Image *m_imageNoTabs;					///< <ImageName>NoTabs when mapped: the painting without the command tabs' socket, drawn by the layouts that have no command tabs

	// m_layer is where the image will get drawn,  everything in layer 0-2 gets drawn during the forground draw
	// the layers 3-5 gets drawn during the background draw
	Int m_layer; //layer means how deep the image will be drawn, it's a number between 0-5 with 0 being on top 	
};

// Class that will hold the information needed for the animations
//-----------------------------------------------------------------------------
class ControlBarSchemeAnimation
{
public:
	ControlBarSchemeAnimation( void );
	~ControlBarSchemeAnimation( void );
	/// Enum that will contain all the kinds of animations we have... make sure in ControlBarScheme.cpp there's a
	/// mapping for it for the INI translation
	enum
	{
		CB_ANIM_SLIDE_RIGHT = 0,

		CB_ANIM_MAX
	};

	AsciiString m_name;										///< Current animation name
	Int m_animType;												///< Type of animation that this will follow
	ControlBarSchemeImage *m_animImage;		///< Pointer of the image that this animation will act on
	DurationFrames m_animDuration;						///< Contians how long the animation should take based off game frames
	ICoord2D m_finalPos;									///< The final position when we hit the m_animDuration frame

	UnsignedInt getCurrentFrame(void) { return m_currentFrame; }
	void setCurrentFrame( UnsignedInt currentFrame ) { m_currentFrame = currentFrame; }
	ICoord2D getStartPos( void ) { return m_startPos; }
	void setStartPos(ICoord2D startPos) { m_startPos = startPos;	}
private:
	ICoord2D m_startPos;									///< set when we first begin an animation
	UnsignedInt m_currentFrame;							///< This is the last frame (a value between 0 and m_animDuration)
};


/// The tooltips' art one TooltipImage prefix names (Tools/hud_command_bar.py, TIP_*): <prefix>Tip<piece> the
/// build card's nine (ControlBarPopupDescription.wnd), <prefix>CursorTip<piece> the pointer's nine
/// (Mouse::drawTooltip), <prefix>TipIcon<Kind> the card's figures, <prefix>TabPanel the Tab screen's painting
/// (Diplomacy.cpp).  NULL where the art has none.
//-----------------------------------------------------------------------------
struct ControlBarTooltipImages
{
	enum { ICON_MONEY, ICON_TIME, ICON_HEALTH, ICON_ARMOR, ICON_DAMAGE, ICON_RATE, ICON_RANGE, ICON_SPEED, ICON_POWER, ICON_COUNT };
	const Image *card[ 9 ];					///< in ControlBarScheme::FRAME_* order
	const Image *head[ 3 ];					///< <prefix>TipHead{TL,T,TR}: the card's top row without the figures' well, for a card with no figures
	const Image *cursor[ 9 ];
	const Image *icon[ ICON_COUNT ];
	const Image *tabPanel;

	void find( const AsciiString& prefix );		///< every one NULL for an empty prefix
};

// Class that each scheme will have.  Contains all information about that scheme
//-----------------------------------------------------------------------------
class ControlBarScheme
{
public:
	ControlBarScheme( void );
	~ControlBarScheme( void );

	void validate( void ) const;
	void init( void );
	void update( void );
	void drawForeground( Coord2D multi, ICoord2D offset );	///< draw function to be called within a w3d draw procedure for the foreground 
	void drawBackground( Coord2D multi, ICoord2D offset );	///< draw function to be called within a w3d draw procedure for the background
	void reset( void );

	void addAnimation( ControlBarSchemeAnimation *schemeAnim );
	void addImage( ControlBarSchemeImage *schemeImage);
	void updateAnim (ControlBarSchemeAnimation * anim);


	AsciiString m_name;												///< it's name
	ICoord2D m_ScreenCreationRes;							///< Used to determine what screen res this will look the best on
	AsciiString m_side;												///< contain what faction type this command bar was made for (used when selecting command bar by template
	Bool m_controlBarPro;											///< read from ControlBarProReforged.ini, the bar every side wears
	Image *m_buttonQueueImage;								///< We'll probably want each one to have it's own image.
	Image *m_rightHUDImage;										///< We'll probably want each one to have it's own right HUD image.
	Color m_buildUpClockColor;								///< we can setup the color for the buildup clock if we want
	
	Color m_borderBuildColor;									///< we can setup the color for the button border colors
	Color m_borderActionColor;								///< we can setup the color for the button border colors
	Color m_borderUpgradeColor;								///< we can setup the color for the button border colors
	Color m_borderSystemColor;								///< we can setup the color for the button border colors

	Color m_commandBarBorderColor;

	Image *m_optionsButtonEnable;
	Image *m_optionsButtonHightlited;
	Image *m_optionsButtonPushed;
	Image *m_optionsButtonDisabled;

	Image *m_idleWorkerButtonEnable;
	Image *m_idleWorkerButtonHightlited;
	Image *m_idleWorkerButtonPushed;
	Image *m_idleWorkerButtonDisabled;

	Image *m_buddyButtonEnable;
	Image *m_buddyButtonHightlited;
	Image *m_buddyButtonPushed;
	Image *m_buddyButtonDisabled;

	Image *m_beaconButtonEnable;
	Image *m_beaconButtonHightlited;
	Image *m_beaconButtonPushed;
	Image *m_beaconButtonDisabled;

	Image *m_genBarButtonIn;
	Image *m_genBarButtonOn;

	Image *m_toggleButtonUpIn;
	Image *m_toggleButtonUpOn;
	Image *m_toggleButtonUpPushed;
	Image *m_toggleButtonDownIn;
	Image *m_toggleButtonDownOn;
	Image *m_toggleButtonDownPushed;

	Image *m_generalButtonEnable;
	Image *m_generalButtonHightlited;
	Image *m_generalButtonPushed;
	Image *m_generalButtonDisabled;

	Image *m_uAttackButtonEnable;
	Image *m_uAttackButtonHightlited;
	Image *m_uAttackButtonPushed;

	Image *m_minMaxButtonEnable;
	Image *m_minMaxButtonHightlited;
	Image *m_minMaxButtonPushed;

	Image *m_genArrow;


	ICoord2D m_moneyUL;
	ICoord2D m_moneyLR;
	/// MoneyFontSize: the money readout in bold at that many of the .wnd's points (0 keeps the .wnd's
	/// Arial 8); MoneyThousands: the amount written with a comma every three digits; MoneySignPainted:
	/// the painting carries the currency sign, so the readout drops its own and stands left-aligned
	Int m_moneyFontSize;
	Bool m_moneyThousands;
	Bool m_moneySignPainted;

	/// RadarUL/LR: where LeftHUD, the radar, stands; a scheme without them leaves it where it is
	ICoord2D m_radarUL;
	ICoord2D m_radarLR;

	ICoord2D m_minMaxUL;
	ICoord2D m_minMaxLR;

	ICoord2D m_generalUL;
	ICoord2D m_generalLR;

	ICoord2D m_uAttackUL;
	ICoord2D m_uAttackLR;

	ICoord2D m_optionsUL;
	ICoord2D m_optionsLR;

	ICoord2D m_workerUL;
	ICoord2D m_workerLR;

	ICoord2D m_chatUL;
	ICoord2D m_chatLR;

	ICoord2D m_beaconUL;
	ICoord2D m_beaconLR;

	ICoord2D m_powerBarUL;
	ICoord2D m_powerBarLR;

	/// where the bar's input blockers stand when the scheme's painting is not ControlBar.wnd's
	/// (Block<Name>UL/LR); a zero LR leaves the .wnd's rectangle.  ObserverInfo is the followed player's
	/// panel's, a child of ObserverPlayerInfoWindow, so it shows, hides and moves with the panel
	enum { BLOCK_RADAR, BLOCK_PRODUCTION, BLOCK_MONEY, BLOCK_UPGRADES, BLOCK_GEN_POWER, BLOCK_OBSERVER_INFO, BLOCK_COUNT };
	ICoord2D m_blockUL[ BLOCK_COUNT ];
	ICoord2D m_blockLR[ BLOCK_COUNT ];
	/// the Production blocker under the layouts without command tabs (BlockProductionNoTabsUL/LR): their
	/// painting (<ImageName>NoTabs) has no idle column, so its centre box ends sooner; a zero LR keeps BlockProduction
	ICoord2D m_blockProductionNoTabsUL;
	ICoord2D m_blockProductionNoTabsLR;

	/// the idle infantry, vehicle and aircraft buttons beside the command grid, and the select army
	/// button: Idle<Kind>ButtonImage (SelectArmyButtonImage) names the sheet piece, and its H, P and I
	/// copies are the other three states; Idle<Kind>UL/LR (SelectArmyUL/LR) where it stands.  A scheme
	/// without the rectangle leaves the button out.
	enum { IDLE_INFANTRY, IDLE_VEHICLE, IDLE_AIRCRAFT, IDLE_ARMY, IDLE_COUNT };
	AsciiString m_idleButtonImage[ IDLE_COUNT ];
	ICoord2D m_idleUL[ IDLE_COUNT ];
	ICoord2D m_idleLR[ IDLE_COUNT ];

	/// the command bar's tabs (ControlBar::CommandTab order): CommandTab<Kind>ButtonImage names the
	/// sheet piece, and its H, P, I and O copies are the hilite, pushed, disabled and open states (O
	/// optional).  Resolved by init; all NULL without the key, and the tabs then wear the idle
	/// buttons' pictures.  CommandTab<Kind>UL/LR seat each tab and CommandTabPlateUL/LR is the steel
	/// they sit in, in the painting's coordinates like Idle<Kind>UL/LR; a scheme without them has the
	/// tabs laid out by ControlBar::updateCommandTabButtons
	enum { COMMAND_TAB_IMAGE_COUNT = 3, COMMAND_TAB_STATE_COUNT = 5, COMMAND_TAB_OPEN = 4 };
	AsciiString m_commandTabImage[ COMMAND_TAB_IMAGE_COUNT ];
	const Image *m_commandTab[ COMMAND_TAB_IMAGE_COUNT ][ COMMAND_TAB_STATE_COUNT ];
	ICoord2D m_commandTabUL[ COMMAND_TAB_IMAGE_COUNT ];
	ICoord2D m_commandTabLR[ COMMAND_TAB_IMAGE_COUNT ];
	ICoord2D m_commandTabPlateUL;
	ICoord2D m_commandTabPlateLR;
	/// CommandTabPageNextImage / CommandTabPagePrevImage: a unit tab's page arrows, drawn to fill a
	/// command cell, with H, P and I copies; NULL without the key (the arrows are then a glyph)
	AsciiString m_commandTabPageImage[ 2 ];
	const Image *m_commandTabPage[ 2 ][ 4 ];

	/// the smoke signal keys on the radar's top edge (SignalKind order: attack, defend, attention):
	/// Signal<Kind>ButtonImage with H, P and I, Signal<Kind>UL/LR the seats at 100% radar and
	/// SignalPlateUL/LR the steel, in the painting's coordinates.  A scheme naming none has no keys
	enum { SIGNAL_KEY_COUNT = 3 };
	AsciiString m_signalImage[ SIGNAL_KEY_COUNT ];
	const Image *m_signal[ SIGNAL_KEY_COUNT ][ 4 ];
	ICoord2D m_signalUL[ SIGNAL_KEY_COUNT ];
	ICoord2D m_signalLR[ SIGNAL_KEY_COUNT ];
	ICoord2D m_signalPlateUL;
	ICoord2D m_signalPlateLR;
	/// SignalPlateImage: the plate's own picture, drawn by the keys' window into the plate's rect so it
	/// can ride a grown radar's top edge; NULL without the key
	AsciiString m_signalPlateImageName;
	const Image *m_signalPlateImage;

	/// GrownRadarImage: the side's own frame round a radar Minimap Size grew, <name>TL, T, TR, L, R, BL,
	/// B, BR, C laid by drawGrownRadarFrame (hud_command_bar.py's grown_compose); GrownRadarRight the
	/// right lip and GrownRadarLedge the glass top to the frame's top edge, in creation pixels.  A
	/// scheme naming no image keeps the flat bands
	enum { GROWN_TL, GROWN_T, GROWN_TR, GROWN_L, GROWN_R, GROWN_BL, GROWN_B, GROWN_BR, GROWN_C, GROWN_PIECE_COUNT };
	AsciiString m_grownRadarName;
	const Image *m_grownRadar[ GROWN_PIECE_COUNT ];
	Int m_grownRadarRight;
	Int m_grownRadarPeriod;
	Int m_grownRadarLedge;
	/// the C piece sampled at its centre alone, so stretched over the glass it is one flat colour (C's
	/// texels straddle a DXT block seam and differ by a few levels, a gradient once stretched); owned
	Image *m_grownRadarGlass;

	/// The Key Grid layout's console (ControlBarKeyGrid.cpp; Tools/hud_key_grid.py paints it):
	/// <TooltipImage prefix>KeyGrid<piece>, so a general's scheme takes its side's with no key of its own.
	/// Laid by ControlBar::drawKeyGridConsole as hud_key_grid.py's compose() lays them, each at its own
	/// size at 1080.  A piece a scheme lacks is drawn as plain steel
	enum
	{
		KEY_GRID_DECK, KEY_GRID_RIGHT,
		KEY_GRID_BOX_TL, KEY_GRID_BOX_T, KEY_GRID_BOX_TR, KEY_GRID_BOX_L, KEY_GRID_BOX_C, KEY_GRID_BOX_R,
		KEY_GRID_BOX_BL, KEY_GRID_BOX_B, KEY_GRID_BOX_BR,
		KEY_GRID_SPINE, KEY_GRID_SHOULDER, KEY_GRID_SHELF_LEFT, KEY_GRID_SHELF_MID, KEY_GRID_SHELF_RIGHT,
		KEY_GRID_QUEUE_CAP, KEY_GRID_QUEUE_CELL, KEY_GRID_QUEUE_LAST, KEY_GRID_KEY_EMPTY,
		KEY_GRID_TOOL_FIRST,																	///< Tool{Options,Beacon,Worker,Chat}{,H,P,I}
		KEY_GRID_SWITCH_GROUP = KEY_GRID_TOOL_FIRST + 16,	///< SwitchGroup{,H,P,I}: leads to the squad's tray
		KEY_GRID_SWITCH_BACK = KEY_GRID_SWITCH_GROUP + 4,		///< SwitchBack{,H,P,I}: leads back to the commands
		KEY_GRID_PIECE_COUNT = KEY_GRID_SWITCH_BACK + 4
	};
	const Image *m_keyGrid[ KEY_GRID_PIECE_COUNT ];

	/// RadarFrameImage: the nine pieces the radar's frame is drawn from round the map's own shape,
	/// <name>TL, T, TR, L, C, R, BL, B, BR.  The corners' sizes are the frame's thickness on each side.
	enum { FRAME_TL, FRAME_T, FRAME_TR, FRAME_L, FRAME_C, FRAME_R, FRAME_BL, FRAME_B, FRAME_BR, FRAME_PIECE_COUNT };
	AsciiString m_radarFrameName;
	const Image *m_radarFrame[ FRAME_PIECE_COUNT ];		///< resolved by init; all NULL without the key

	/// PowerTrayImage: the general's powers tray's pieces, <name>Cell, EdgeTop, EdgeLeft, EdgeBottom,
	/// CornerTopLeft, CornerBottomLeft, Step; see ControlBar::arrangeSpecialPowerShortcutGrid
	enum { TRAY_CELL, TRAY_EDGE_TOP, TRAY_EDGE_LEFT, TRAY_EDGE_BOTTOM, TRAY_CORNER_TL, TRAY_CORNER_BL, TRAY_STEP, TRAY_PIECE_COUNT };
	AsciiString m_powerTrayName;
	const Image *m_powerTray[ TRAY_PIECE_COUNT ];			///< resolved by init; all NULL without the key

	/// TooltipImage: the prefix of the tooltips' art; a scheme without it wears the console's, Helpbox
	AsciiString m_tooltipName;
	ControlBarTooltipImages m_tooltip;								///< resolved by init





	Image *m_expBarForeground;

	Image *m_commandMarkerImage;

	Image *m_powerPurchaseImage;

	/// TalentImage: the prefix of the talents' art (Tools/hud_command_bar.py, paint_talents), <prefix> then
	/// each TALENT_* name below; a scheme without it draws the promotion window's right half plain
	enum { TALENT_WINDOW, TALENT_PLATE, TALENT_NODE = TALENT_PLATE + 4, TALENT_SPINE = TALENT_NODE + 4,
				 TALENT_ARM_LEFT, TALENT_ARM_RIGHT, TALENT_PIECE_COUNT };
	AsciiString m_talentName;
	const Image *m_talent[ TALENT_PIECE_COUNT ];				///< resolved by init; all NULL without the key

	/// PowerPurchaseCloseButton*: the promotion window's close button (GeneralsExpPoints.wnd:ButtonExit)
	/// in the side's own art; a scheme without them leaves the .wnd's images on the button
	Image *m_powerPurchaseCloseButtonEnable;
	Image *m_powerPurchaseCloseButtonHightlited;
	Image *m_powerPurchaseCloseButtonPushed;
	Image *m_powerPurchaseCloseButtonDisabled;

	typedef std::list< ControlBarSchemeImage* > ControlBarSchemeImageList;
	ControlBarSchemeImageList m_layer[MAX_CONTROL_BAR_SCHEME_IMAGE_LAYERS];

	typedef std::list< ControlBarSchemeAnimation* > ControlBarSchemeAnimationList;
	ControlBarSchemeAnimationList m_animations;

};


class ControlBarSchemeManager
{
public:
	ControlBarSchemeManager( void );
	~ControlBarSchemeManager( void );

	void init( void );						///< Initialize from the INI files
	void update( void );					///< move the animations if we have any
	void drawForeground( ICoord2D offset );	///< draw function to be called within a w3d draw procedure for the foreground 
	void drawBackground( ICoord2D offset );	///< draw function to be called within a w3d draw procedure for the background

	void setControlBarSchemeByPlayer(Player *p);																				///< Based off the playerTemplate, pick the right scheme for the control bar
	void setControlBarSchemeByPlayerTemplate( const PlayerTemplate *pt, Bool useSmall = FALSE);
	void setControlBarScheme(AsciiString schemeName);																										///< SchemeName must be a valid INI entry

	/** The side whose bar is on screen right now - the artwork actually being drawn, not whoever the
		* seat belongs to.  Empty when no scheme is up; "Observer" while watching from no seat at all,
		* and the side with "Small" on the end for the shell's small bar. */
	AsciiString getCurrentSide( void ) const
	{ return m_currentScheme ? m_currentScheme->m_side : AsciiString::TheEmptyString; }

	/** The side another scheme is dressed in, when the one on screen has no artwork of its own.  The
		* observer bar is a side called "Observer" and every plate on it is American - EA built it out
		* of that side's art - so the scheme wearing the same right hand plate names the side the bar
		* is really showing.  Empty when nothing else shares it. */
	AsciiString getCurrentArtTwinSide( void ) const;

	/// the bar on screen wears its scheme's own painting, ControlBar Pro's
	Bool isCurrentSchemePainted( void ) const;

	/// the radar frame's nine pieces (ControlBarScheme::FRAME_*) of the scheme on screen, or NULL
	/// when it names none or lacks the two corners that size it; the radar then keeps its square well
	const Image *const *getRadarFrame( void ) const;
	/// the frame round a radar standing at 'radar' on screen: the corners' sizes, at the screen's
	/// height over 1080, are its thickness on each side
	static void radarFrameRect( const Image *const *frame, const IRegion2D& radar, IRegion2D *outer );
	/// the steel round a radar Minimap Size grew out of a scheme with no radar frame; painted or plate-drawn bar alike
	static void drawGrownRadarFrame( void );
	/// the side's own grown frame laid round 'well' from the left edge of 'outer' (grown_compose);
	/// drawGrownRadarFrame's art path
	static void drawGrownRadarPieces( const Image *const *pieces, Real scale, const IRegion2D &outer, const IRegion2D &well, Bool lit, const Image *glass );
	/// the general's powers tray's pieces (ControlBarScheme::TRAY_*) of the scheme on screen, or NULL
	/// without a cell; the tray then keeps the shipped column
	const Image *const *getPowerTray( void ) const;
	/// the scheme on screen's pictures for command tab 'tab' (ControlBar::CommandTab), enabled, hilite,
	/// pushed and disabled, or NULL when it names none for that tab
	const Image *const *getCommandTabImages( Int tab ) const;
	/** The scheme on screen's seats for the command tabs and the plate they sit in, in 800x600 design
		* units (the painting's own, as drawPainting places its images); FALSE when it names none, or
		* any tab's rectangle is empty. */
	Bool getCommandTabSeats( IRegion2D *tabs, IRegion2D *plate ) const;
	/// the scheme on screen's page arrow 'arrow' (0 next, 1 previous): enabled, hilite, pushed,
	/// disabled, or NULL when it names none
	const Image *const *getCommandTabPageImages( Int arrow ) const;
	/// the scheme on screen's signal key 'kind' pictures (enabled, hilite, pushed, disabled), NULL for none
	const Image *const *getSignalImages( Int kind ) const;
	/// its signal seats and plate in 800x600 design units, as getCommandTabSeats; FALSE for none
	Bool getSignalSeats( IRegion2D *keys, IRegion2D *plate ) const;
	/// the scheme on screen's grown radar frame pieces (ControlBarScheme::GROWN_*), NULL unless it names
	/// all nine; with the right lip and the ledge in screen pixels, scaled as its art is
	const Image *const *getGrownRadarPieces( void ) const;
	Int getGrownRadarRight( void ) const;
	Int getGrownRadarLedge( void ) const;
	const Image *getGrownRadarGlass( void ) const;	///< m_grownRadarGlass, NULL without a scheme or a C piece
	/// the scheme on screen's Key Grid pieces (ControlBarScheme::KEY_GRID_*), any of them NULL; NULL without a scheme
	const Image *const *getKeyGridPieces( void ) const;
	/// the scheme's art pixels to the screen's: the display's height over its creation height
	Real getArtScale( void ) const;
	/// its signal plate picture, NULL for none
	const Image *getSignalPlateImage( void ) const { return m_currentScheme ? m_currentScheme->m_signalPlateImage : NULL; }
	/// the current scheme's talent pieces in ControlBarScheme::TALENT_* order, NULL when it names none
	const Image *const *getTalentImages( void ) const;
	/// the scheme on screen writes the money with thousands separators (MoneyThousands)
	Bool isMoneyGrouped( void ) const;
	/// the scheme on screen paints the currency sign itself (MoneySignPainted)
	Bool isMoneySignPainted( void ) const;
	/// the top of the radar's art on screen when the scheme names its own radar blocker (BlockRadar),
	/// which is the bounding box of the painting's radar box and its ledge; otherwise 'fallback'
	Int radarArtTop( Int fallback ) const;
	/// the tooltips' art of the scheme on screen, or the console's when it has no card of its own
	const ControlBarTooltipImages& getTooltipImages( void ) const;
	/// the console's tooltips (Helpbox), which the shell wears
	const ControlBarTooltipImages& getConsoleTooltipImages( void ) const { return m_consoleTooltip; }
	/// the Tab screen's painting of the scheme on screen, NULL when it names none (Classic keeps EA's screen)
	const Image *getTabPanelImage( void ) const { return m_currentScheme ? m_currentScheme->m_tooltip.tabPanel : NULL; }
	/// one of the Tab screen's buttons beside that painting, <TooltipImage>Tab<piece> ("SendH", "Mute"), NULL
	/// under a scheme without the painting
	const Image *getTabImage( const char *piece ) const;
	/// the scheme's painting, cut at the panel seams and each piece drawn where its panel stands
	void drawPainting( ICoord2D offset, Bool foreground );
	/** One piece of it (ControlBar::CB_PANEL_*), every layer, the copy with the command tabs whatever the
		* HUD layout option says: the Direct Strike HUD wears the radar and centre boxes over a hidden bar. */
	void drawPaintingPiece( Int panel );


	// parse Functions for the INI file
	const FieldParse *getFieldParse() const { return m_controlBarSchemeFieldParseTable; }								///< returns the parsing fields
	static const FieldParse m_controlBarSchemeFieldParseTable[];																				///< the parse table
	static void parseImagePart( INI* ini, void *instance, void *store, const void *userData );					///< Parse the image part of the INI file
	static void parseAnimatingPart( INI* ini, void *instance, void *store, const void *userData );			///< Parse the animation part of the INI file
	static void parseAnimatingPartImage( INI* ini, void *instance, void *store, const void *userData );	///< parse the image part of the animation part :) 
	
	ControlBarScheme *findControlBarScheme( AsciiString name ); ///< attempt to find the control bar scheme by it's name
	ControlBarScheme *newControlBarScheme( AsciiString name );	///< create a new control bar scheme and return it.

	void preloadAssets( TimeOfDay timeOfDay );									///< preload the assets

private:
	ControlBarScheme *findSchemeForSide( const AsciiString& side, Bool controlBarProOnly = FALSE ) const;	///< the widest of that side's schemes the screen can wear
	ControlBarScheme *findSchemeForFaction( const AsciiString& side ) const;	///< the side's own ControlBar Pro scheme, else its country's, else America's

	ControlBarScheme *m_currentScheme;													///< the current scheme that everythign uses
	Bool m_loadingControlBarPro;														///< newControlBarScheme marks what it makes as ControlBar Pro's
	ControlBarTooltipImages m_consoleTooltip;									///< Helpbox, resolved by init
	Coord2D m_multiplyer;																	
	
	typedef std::list< ControlBarScheme* > ControlBarSchemeList;			///< list of control bar schemes
	ControlBarSchemeList m_schemeList;

};

//-----------------------------------------------------------------------------
// INLINING ///////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// EXTERNALS //////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
/// nine pieces (ControlBarScheme::FRAME_* order) filling box: the corners at their size times scale (the
/// art's texels are 1080 pixels), the edges and the centre stretched between them.  FALSE, and nothing
/// drawn, when the art lacks the two corners that size it
Bool ControlBarDrawNinePieceBox( const Image *const *pieces, const IRegion2D& box, Real scale );
/// the scheme on screen's radar frame (RadarFrameImage) round the radar window where it stands; FALSE,
/// and nothing drawn, when the scheme names none
Bool ControlBarDrawRadarFrame( void );
/// the scheme on screen's powers tray (PowerTrayImage) as one box: its cell piece under each of `cells`,
/// its top, foot and left edges and the two left corners outside `box`, no right edge (the tray's
/// screen side).  FALSE, and nothing drawn, without the pieces
Bool ControlBarDrawPowerTrayBox( const IRegion2D *cells, Int count, const IRegion2D &box );

#endif // __CONTROL_BAR_SCHEME_H_
