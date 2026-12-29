// What an effect skin does to a screen and not to the field (a skin's Screen line): the light out of a match's crate, a dropped
// card's frame, the end screen's opening, the loading board's map, the minimap, a heroic unit's star.  Only drawing: each is given
// the clock of the screen it dresses, and whoever draws that screen asks TankSkin_wearsScreen first.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#include <vector>

#include "Common/AsciiString.h"
#include "GameClient/Color.h"
#include "Lib/BaseType.h"

class BoardPaint;
class Image;
class UnicodeString;
struct BoardBox;
struct SkinMarkLook;

enum SkinScreenLook
{
	SKIN_SCREEN_PLAIN,
	SKIN_SCREEN_CRATE_LIGHT,		///< an amber light climbs out of the crate until it bursts
	SKIN_SCREEN_BURNT_FRAME,		///< the card's edges smoulder like paper
	SKIN_SCREEN_CIRCUIT_FRAME,	///< small lights run along the tracks of the card's frame
	SKIN_SCREEN_NEWSPAPER,			///< the verdict on the front page of a paper that spins in
	SKIN_SCREEN_POURED_WORD,		///< a victory poured of hot metal that cools
	SKIN_SCREEN_OLD_FILM,				///< a defeat as a scratched film in black and white
	SKIN_SCREEN_PARADE,					///< the units the player built most pass behind the verdict
	SKIN_SCREEN_SATELLITE,			///< the loading board's map seen from orbit, then nearer step by step
	SKIN_SCREEN_SCAN_LINES,			///< an old tube's lines over the minimap
	SKIN_SCREEN_BURNING_STAR		///< a heroic unit's star smoulders
};
/// their names in a Screen line, the last one NULL
extern const char *const THE_SKIN_SCREEN_NAMES[];

/// for the looks that never end: seconds that start over where all their patterns do, so they stay exact however long the game has run
Real SkinScreen_clock( void );
/// the part of a photograph that fills shown without being stretched, cut out of the middle of that part
BoardBox SkinScreen_cropped( const Image *photograph, const BoardBox &part, const BoardBox &shown );

/// over the crate's film, that many seconds into it, the crate bursting at burst
void SkinScreen_drawCrateLight( Real seconds, Real burst );
/// in the place of a card's frame: the card as it stands on the screen, whole pixels wide when it faces the player, in its rarity's colour
void SkinScreen_drawBurntFrame( const IRegion2D &card, Real whole, Real seconds );
void SkinScreen_drawCircuitFrame( const IRegion2D &card, Real whole, Real seconds, Color color );

/// the whole opening as a front page; part is what of the photograph is shown, share how much of the opening is still there
void SkinScreen_drawNewspaper( const Image *photograph, const BoardBox &part, const UnicodeString &word, Real seconds, Real share );
/// the metal of a poured word at down of its letters' height, and how solid it stands there
RGBColor SkinScreen_pouredMetal( Real down, Real seconds, Real &strength );
/// the light behind such a word and the metal that runs into it, the word standing in that box
void SkinScreen_drawGlowOfMetal( const BoardBox &word, Real seconds, Real share );
void SkinScreen_drawPouring( const BoardBox &word, Real seconds, Real share );
/// how far an old film jumps on its way through the projector, in board units
Coord2D SkinScreen_filmJump( Real seconds );
/// its scratches, its dirt and its dark corners
void SkinScreen_drawFilmWear( Real seconds, Real share );
/// those units one after another across the screen, the first of them in front
void SkinScreen_drawParade( const std::vector<AsciiString> &units, Real seconds );

/// one picture of a camera that comes down on the map: how far it reaches on the board (1 for all of it), how much of the picture is
/// seen there, and how solid
struct SkinScreenDescent
{
	const Image *picture;		///< NULL for the map itself
	Real reach, seen, strength;
};
enum { SKIN_SCREEN_DESCENT_STEPS = 4 };
const Real SKIN_SCREEN_LANDED = 1.95f;		///< seconds, when only the map is left
/// the pictures to draw one over the other that many seconds into it, and how high the camera is, in kilometres
Int SkinScreen_descent( Real seconds, SkinScreenDescent *steps, Int &height );

/// one that lies on the player's whole screen for a while, the FX list's Stamp: its sizes and its middle in board units
void SkinScreen_addStamp( const SkinMarkLook &look, const Coord2D &middle );
void SkinScreen_drawStamps( void );
void SkinScreen_clearStamps( void );

void SkinScreen_drawScanLines( const IRegion2D &map, Real seconds );
/// under the star, which its owner draws; seed keeps two of them from burning alike
void SkinScreen_drawStarFire( const IRegion2D &star, Real seconds, Int seed );
