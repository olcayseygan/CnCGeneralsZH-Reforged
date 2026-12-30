// Cosmetic unit skins (TankSkin.h): the table SkinsReforged.ini fills, the loadout field in the slot
// string, and this player's own loadout.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/TankSkin.h"

#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Object.h"
#include "GameNetwork/GameInfo.h"
#include "WW3D2/skinshader.h"

#include <algorithm>
#include <bitset>
#include <mutex>
#include <vector>

namespace
{
	struct SheetSwap
	{
		AsciiString from;									///< the model's sheet
		AsciiString to;										///< the one drawn in its place
		std::vector<AsciiString> models;	///< the models it is drawn on, empty for all of the skin's
	};

	/// what a dying one leaves that stays out of sight at first
	struct LateWreck
	{
		Real seconds;											///< 0 for good
		std::vector<AsciiString> names;		///< objects, or models of thrown pieces
	};

	typedef TankSkinSwap NameSwap;

	const char *const SLOT_NAMES[] = { "Look", "Engine", "Ability", "Steam", "Fire", "Effect", NULL };		// TankSkinSlot
	const char *const FALL_NAMES[] = { "Plain", "Dominoes", "Inward", "Ash", NULL };		// TankSkinFall
	const char *const MARK_NAMES[] = { "Ring", "Rally", "ToRally", "Door", "Taken", "Placing", "Area", NULL };		// TankSkinMarkPlace
	const RGBColor NO_TINT = { 0.0f, 0.0f, 0.0f };
	const TankSkinBeam AS_IT_IS = { 1.0f, 1.0f, 0.0f, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };

	const char *const RARITY_NAMES[] = { "Common", "Uncommon", "Rare", "Mythical", "Legendary", "Immortal", NULL };		// TankSkinRarity
	const Color RARITY_COLORS[ TANK_SKIN_RARITIES ] = { GameMakeColor( 176, 195, 217, 255 ), GameMakeColor( 94, 152, 217, 255 ),
		GameMakeColor( 75, 105, 255, 255 ), GameMakeColor( 136, 71, 255, 255 ), GameMakeColor( 211, 44, 230, 255 ), GameMakeColor( 228, 174, 57, 255 ) };

	struct SkinDef
	{
		Int id;
		AsciiString unit;									///< one skin a slot of a unit in a loadout
		Int slot;													///< TankSkinSlot
		AsciiString unitLabel;						///< the unit's name in the string table, for the menus
		AsciiString label;								///< the skin's own name there
		AsciiString earned;								///< how an account comes to own it, the line under a locked card
		Int passLevel;										///< the battle pass level that gives it in place of that, 0 for none
		TankSkinRarity rarity;
		std::vector<AsciiString> models;		///< the models it dresses, damaged states included; a fire's may be empty, for every building
		std::vector<SheetSwap> sheets;
		std::vector<TankSkinGlow> glows;		///< what it lights at night
		std::vector<NameSwap> modelSwaps;	///< a model of its own in the place of one of the unit's
		std::vector<NameSwap> particles;
		std::vector<TankSkinTrail> trails;
		std::vector<TankSkinMotion> motions;
		std::vector<AsciiString> hidden;		///< the model's own parts it puts out
		std::vector<AsciiString> buttons;	///< the command buttons of the ability it dresses, the menus' own first
		std::vector<AsciiString> weapons;	///< the weapons whose shots and hits burn in its tint; an effect's may be projectiles, units and buildings too
		RGBColor tint;										///< NO_TINT for none
		RGBColor core;										///< what an upgraded flame burns inside the tint
		std::vector<AsciiString> upgraded;	///< the systems and stream sheets of that flame
		std::vector<NameSwap> effectLists;	///< an FX list of its own in the place of the game's
		std::vector<TankSkinBurn> burns;
		std::vector<TankSkinGlow> lamps;
		std::vector<TankSkinCover> covers;
		std::vector<TankSkinMark> marks;
		std::vector<LateWreck> wrecks;
		TankSkinShadow shadow;
		Int screen;												///< SkinScreenLook
		Int fall;													///< TankSkinFall
		TankSkinBeam beam;

		Bool changesSomething() const { return !( sheets.empty() && modelSwaps.empty() && glows.empty() && particles.empty() && trails.empty() && !dressesEffects() ); }
		Bool dressesEffects() const { return dressesBeams() || fall != TANK_SKIN_FALLS_PLAINLY || screen != SKIN_SCREEN_PLAIN || !( effectLists.empty() && burns.empty() && lamps.empty() && covers.empty() && marks.empty() && wrecks.empty() && shadow.picture.isEmpty() ); }
		Bool dressesBeams() const { return beam.strands > 0 || beam.width != 1.0f || beam.light != 1.0f || beam.flicker != 0.0f || beam.end.isNotEmpty()
			|| !beam.beats.empty() || beam.core.strength > 0.0f || beam.round.strength > 0.0f; }
		/// one that goes by the names on its Weapon line
		Bool dressesWhatItNames() const { return slot == TANK_SKIN_ABILITY || slot == TANK_SKIN_EFFECT; }
		/// an effect all of the player's units and buildings have, for it names none of them
		Bool dressesAll() const { return slot == TANK_SKIN_EFFECT && models.empty() && weapons.empty(); }
		Bool burnsOrGlows() const { return !( burns.empty() && lamps.empty() ); }
		Bool hasTint() const { return tint.red + tint.green + tint.blue > 0.0f; }
	};

	Bool isListed( const std::vector<AsciiString> &names, const char *name )
	{
		for( size_t i = 0; i < names.size(); ++i )
			if( names[i].compareNoCase( name ) == 0 )
				return TRUE;
		return FALSE;
	}

	/// Texture = <sheet> <drawn in its place> [model ...]
	void parseSheetSwap( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		SheetSwap swap;
		swap.from = ini->getNextToken();
		swap.to = ini->getNextToken();
		while( const char *model = ini->getNextTokenOrNull() )
			swap.models.push_back( AsciiString( model ) );
		( (std::vector<SheetSwap> *)store )->push_back( swap );
	}

	/// ModelSwap = <model> <drawn in its place>, FX = <FX list> <played in its place>
	void parseNameSwap( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		NameSwap swap;
		swap.from = ini->getNextToken();
		swap.to = ini->getNextToken();
		( (std::vector<NameSwap> *)store )->push_back( swap );
	}

	/// Particle = <system> [lit in its place]: the system itself in the skin's Tint when it names no other
	void parseParticleSwap( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		NameSwap swap;
		swap.from = ini->getNextToken();
		const char *inItsPlace = ini->getNextTokenOrNull();
		swap.to = inItsPlace ? AsciiString( inItsPlace ) : swap.from;
		( (std::vector<NameSwap> *)store )->push_back( swap );
	}

	/// Trail = <bone> <system>
	void parseTrail( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		TankSkinTrail trail;
		trail.bone = ini->getNextToken();
		trail.particles = ini->getNextToken();
		( (std::vector<TankSkinTrail> *)store )->push_back( trail );
	}

	/// Spin = <bone> <degrees a second>
	void parseSpin( INI *ini, void *instance, void *store, const void *userData )
	{
		TankSkinMotion spin;
		spin.bone = ini->getNextToken();
		spin.reach = 0.0f;
		INI::parseAngleReal( ini, instance, &spin.rate, userData );
		( (std::vector<TankSkinMotion> *)store )->push_back( spin );
	}

	/// Swing = <bone> <degrees to each side> <seconds there and back>
	void parseSwing( INI *ini, void *instance, void *store, const void *userData )
	{
		TankSkinMotion swing;
		swing.bone = ini->getNextToken();
		INI::parseAngleReal( ini, instance, &swing.reach, userData );
		const Real seconds = INI::scanReal( ini->getNextToken() );
		if( swing.reach <= 0.0f || seconds <= 0.0f )
		{
			DEBUG_LOG(( "Swing of bone %s goes %g radians in %g seconds, wanted both above 0\n", swing.bone.str(), swing.reach, seconds ));
			throw INI_INVALID_DATA;
		}
		swing.rate = 2.0f * PI / seconds;
		( (std::vector<TankSkinMotion> *)store )->push_back( swing );
	}

	/// Core = <colour> <system or stream sheet> ...
	void parseCore( INI *ini, void *instance, void *store, const void *userData )
	{
		SkinDef *skin = (SkinDef *)instance;
		INI::parseRGBColor( ini, instance, &skin->core, userData );
		while( const char *name = ini->getNextTokenOrNull() )
			skin->upgraded.push_back( AsciiString( name ) );
	}

	const Int HEX_DIGITS = 6;
	const Color TEAM_COLOR = 0;
	const Int MAX_BURNS = 32;			// TankSkin_burnsLit's bits
	const Int MAX_STRANDS = 32;

	/// RRGGBB, or Team for TEAM_COLOR
	Color scanColor( const char *color )
	{
		if( strcasecmp( color, "Team" ) == 0 )
			return TEAM_COLOR;
		char *end = NULL;
		const unsigned long rgb = strtoul( color, &end, 16 );
		if( (Int)strlen( color ) != HEX_DIGITS || *end != '\0' )
		{
			DEBUG_LOG(( "Skin colour '%s' is neither RRGGBB nor Team\n", color ));
			throw INI_INVALID_DATA;
		}
		return GameMakeColor( ( rgb >> 16 ) & 0xFF, ( rgb >> 8 ) & 0xFF, rgb & 0xFF, 255 );
	}

	/// <bone> <colour> <size> <x> <y> <z>, the offset from the bone along its own axes
	TankSkinGlow scanGlow( INI *ini )
	{
		TankSkinGlow glow;
		glow.period = glow.litShare = glow.phase = 0.0f;
		glow.bone = ini->getNextToken();
		for( Int i = 0; i < glow.bone.getLength(); ++i )
			glow.spacedBone.concat( glow.bone.getCharAt( i ) == '_' ? ' ' : glow.bone.getCharAt( i ) );
		const Color color = scanColor( ini->getNextToken() );
		Real alpha;
		glow.teamColor = color == TEAM_COLOR;
		glow.red = glow.green = glow.blue = 1.0f;
		if( !glow.teamColor )
			GameGetColorComponentsReal( color, &glow.red, &glow.green, &glow.blue, &alpha );
		glow.size = INI::scanReal( ini->getNextToken() );
		if( glow.size <= 0.0f )
		{
			DEBUG_LOG(( "Glow size %g on bone %s, wanted above 0\n", glow.size, glow.bone.str() ));
			throw INI_INVALID_DATA;
		}
		glow.offsetX = INI::scanReal( ini->getNextToken() );
		glow.offsetY = INI::scanReal( ini->getNextToken() );
		glow.offsetZ = INI::scanReal( ini->getNextToken() );
		return glow;
	}

	/// NightGlow = <glow>
	void parseNightGlow( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		( (std::vector<TankSkinGlow> *)store )->push_back( scanGlow( ini ) );
	}

	const struct { const char *word; TankSkinWhen::Doing doing; } AT_WORK[] =
	{
		{ "Rearming",						TankSkinWhen::REARMING },
		{ "Rebuilding",					TankSkinWhen::REBUILDING },
		{ "UnderConstruction",	TankSkinWhen::UNDER_CONSTRUCTION },
		{ "Selling",						TankSkinWhen::SELLING },
		{ "Repairing",					TankSkinWhen::REPAIRING },
		{ "Unpowered",					TankSkinWhen::UNPOWERED },
		{ "Placing",						TankSkinWhen::PLACING }
	};

	/// NOTHING for a word that names none
	TankSkinWhen::Doing doingNamed( const char *word )
	{
		for( const auto &work : AT_WORK )
			if( strcasecmp( word, work.word ) == 0 )
				return work.doing;
		return TankSkinWhen::NOTHING;
	}

	/// the rest of the line: names of model conditions to wait for, a '!' before one that must not be there, and of upgrades
	TankSkinWhen scanWhen( INI *ini )
	{
		const Real LOW_CEILING = 45.0f;			// a helicopter flies at 100 and washes up dust below this
		const char UPGRADE_PREFIX[] = "Upgrade_";
		TankSkinWhen when;
		when.ceiling = FLT_MAX;
		when.atWork = TankSkinWhen::NOTHING;
		while( const char *name = ini->getNextTokenOrNull() )
		{
			if( strncmp( name, UPGRADE_PREFIX, sizeof( UPGRADE_PREFIX ) - 1 ) == 0 )
			{
				// a mod may have thrown the upgrade out, and then nobody ever has it
				const UpgradeTemplate *upgrade = TheUpgradeCenter->findUpgrade( name );
				if( upgrade )
					when.researched.set( upgrade->getUpgradeMask() );
				else
					when.ceiling = -FLT_MAX;
				continue;
			}
			if( strcasecmp( name, TANK_SKIN_LOW ) == 0 )
			{
				when.ceiling = LOW_CEILING;
				continue;
			}
			if( const TankSkinWhen::Doing doing = doingNamed( name ) )
			{
				when.atWork |= doing;
				continue;
			}
			const Bool isForbidden = name[0] == '!';
			ModelConditionFlags &wanted = isForbidden ? when.off : when.on;
			wanted.set( INI::scanIndexList( isForbidden ? name + 1 : name, ModelConditionFlags::getBitNames() ) );
		}
		return when;
	}

	/// Lamp = <glow> <seconds a beat> <share of it lit> <phase> [condition ...]
	void parseLamp( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		TankSkinGlow lamp = scanGlow( ini );
		lamp.period = INI::scanReal( ini->getNextToken() );
		lamp.litShare = INI::scanReal( ini->getNextToken() );
		lamp.phase = INI::scanReal( ini->getNextToken() );
		if( lamp.period < 0.0f || lamp.litShare <= 0.0f || lamp.litShare > 1.0f )
		{
			DEBUG_LOG(( "Lamp on bone %s beats every %g s and is lit for %g of it, wanted 0 or more and a share above 0\n",
				lamp.bone.str(), lamp.period, lamp.litShare ));
			throw INI_INVALID_DATA;
		}
		lamp.when = scanWhen( ini );
		( (std::vector<TankSkinGlow> *)store )->push_back( lamp );
	}

	/// Burn = <bone or place> <system> <x> <y> <z> [condition ...]
	void parseBurn( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		std::vector<TankSkinBurn> &burns = *(std::vector<TankSkinBurn> *)store;
		TankSkinBurn burn;
		burn.bone = ini->getNextToken();
		burn.particles = ini->getNextToken();
		burn.offset.x = INI::scanReal( ini->getNextToken() );
		burn.offset.y = INI::scanReal( ini->getNextToken() );
		burn.offset.z = INI::scanReal( ini->getNextToken() );
		burn.when = scanWhen( ini );
		if( burns.size() == MAX_BURNS )
		{
			DEBUG_LOG(( "Burn %s on %s is one more than the %d a skin can have\n", burn.particles.str(), burn.bone.str(), MAX_BURNS ));
			throw INI_INVALID_DATA;
		}
		burns.push_back( burn );
	}

	/// Cover = <look> <seconds> <rest> <colour> [condition ...]
	void parseCover( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		static const char *const LOOKS[] = SKIN_COVER_NAMES;
		TankSkinCover cover;
		cover.look = INI::scanIndexList( ini->getNextToken(), LOOKS );
		cover.seconds = INI::scanReal( ini->getNextToken() );
		cover.rest = INI::scanReal( ini->getNextToken() );
		cover.color = scanColor( ini->getNextToken() );
		cover.when = scanWhen( ini );
		if( cover.look == SKIN_COVER_NONE || cover.seconds < 0.0f || cover.rest < 0.0f )
		{
			DEBUG_LOG(( "Cover %s takes %g s and rests for %g, wanted a look and neither below 0\n", LOOKS[ cover.look ], cover.seconds, cover.rest ));
			throw INI_INVALID_DATA;
		}
		( (std::vector<TankSkinCover> *)store )->push_back( cover );
	}

	/// When = [condition ...]
	void parseMarkWhen( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		*(TankSkinWhen *)store = scanWhen( ini );
	}

	/// Mark = <place>, then the look's fields (SkinMark.h) and the four below, to its End
	void parseMark( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		static const FieldParse OWN_FIELDS[] =
		{
			{ "Step",					INI::parsePositiveNonZeroReal,	NULL, offsetof( TankSkinMark, step ) },
			{ "Lag",					INI::parseReal,									NULL, offsetof( TankSkinMark, lag ) },
			{ "ReplacesRing",	INI::parseBool,									NULL, offsetof( TankSkinMark, replacesRing ) },
			{ "When",					parseMarkWhen,									NULL, offsetof( TankSkinMark, when ) },
			{ NULL,						NULL,														NULL, 0 }
		};
		const Real STEP = 15.0f;
		TankSkinMark mark;
		mark.place = INI::scanIndexList( ini->getNextToken(), MARK_NAMES );
		mark.step = STEP;
		mark.lag = 0.0f;
		mark.replacesRing = FALSE;
		mark.when.ceiling = FLT_MAX;
		mark.when.atWork = TankSkinWhen::NOTHING;
		MultiIniFieldParse fields;
		fields.add( THE_SKIN_MARK_FIELDS, offsetof( TankSkinMark, look ) );
		fields.add( OWN_FIELDS );
		ini->initFromINIMulti( &mark, fields );
		if( mark.look.picture.isEmpty() )
		{
			DEBUG_LOG(( "Mark %s has no Picture\n", MARK_NAMES[ mark.place ] ));
			throw INI_INVALID_DATA;
		}
		( (std::vector<TankSkinMark> *)store )->push_back( mark );
	}

	/// Wreck = <game seconds> <object or piece's model> ...
	void parseWreck( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		LateWreck wreck;
		wreck.seconds = INI::scanReal( ini->getNextToken() );
		INI::parseAsciiStringVector( ini, NULL, &wreck.names, NULL );
		( (std::vector<LateWreck> *)store )->push_back( wreck );
	}

	/// Shadow = <picture> <length> <width>
	void parseShadow( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		TankSkinShadow &shadow = *(TankSkinShadow *)store;
		shadow.picture = ini->getNextToken();
		shadow.length = INI::scanReal( ini->getNextToken() );
		shadow.width = INI::scanReal( ini->getNextToken() );
	}

	/// Beam = <width> <light> <flicker>: shares of the beam's own, 1 1 0 as it is
	void parseBeam( INI *ini, void *instance, void * /*store*/, const void * /*userData*/ )
	{
		TankSkinBeam &beam = ( (SkinDef *)instance )->beam;
		beam.width = INI::scanReal( ini->getNextToken() );
		beam.light = INI::scanReal( ini->getNextToken() );
		beam.flicker = INI::scanReal( ini->getNextToken() );
	}

	/// Strands = <count> <width> <off the middle> <turns in 100 units> <turns a second>
	void parseStrands( INI *ini, void *instance, void * /*store*/, const void * /*userData*/ )
	{
		TankSkinBeam &beam = ( (SkinDef *)instance )->beam;
		beam.strands = INI::scanInt( ini->getNextToken() );
		beam.strandWidth = INI::scanReal( ini->getNextToken() );
		beam.distance = INI::scanReal( ini->getNextToken() );
		beam.turns = INI::scanReal( ini->getNextToken() );
		beam.spin = INI::scanReal( ini->getNextToken() );
		if( beam.strands < 1 || beam.strands > MAX_STRANDS || beam.strandWidth <= 0.0f )
		{
			DEBUG_LOG(( "Strands: %d of width %g, wanted 1 to %d above 0 wide\n", beam.strands, beam.strandWidth, MAX_STRANDS ));
			throw INI_INVALID_DATA;
		}
	}

	/// StrandColors = <RRGGBB> ...: a colour a strand, from the first again when they run out
	void parseStrandColors( INI *ini, void *instance, void * /*store*/, const void * /*userData*/ )
	{
		std::vector<RGBColor> &colors = ( (SkinDef *)instance )->beam.strandColors;
		colors.clear();
		while( const char *token = ini->getNextTokenOrNull() )
		{
			const Color color = scanColor( token );
			if( color == TEAM_COLOR )
			{
				DEBUG_LOG(( "StrandColors has Team in it, wanted RRGGBB alone\n" ));
				throw INI_INVALID_DATA;
			}
			RGBColor strand;
			strand.setFromInt( color );
			colors.push_back( strand );
		}
		if( colors.empty() )
		{
			DEBUG_LOG(( "StrandColors names no colour, wanted one or more RRGGBB\n" ));
			throw INI_INVALID_DATA;
		}
	}

	void parseBeamEnd( INI *ini, void *instance, void *store, const void *userData )
	{
		INI::parseAsciiString( ini, instance, &( (SkinDef *)instance )->beam.end, userData );
	}

	/// Dashes = <length> <units a second>: the Strands as dashes that run along the beam
	void parseDashes( INI *ini, void *instance, void * /*store*/, const void * /*userData*/ )
	{
		TankSkinBeam &beam = ( (SkinDef *)instance )->beam;
		beam.dash = INI::scanReal( ini->getNextToken() );
		beam.pour = INI::scanReal( ini->getNextToken() );
	}

	/// Beats = <seconds in all> then <from> <to> for each: the beam's light comes in that rhythm
	void parseBeats( INI *ini, void *instance, void * /*store*/, const void * /*userData*/ )
	{
		TankSkinBeam &beam = ( (SkinDef *)instance )->beam;
		beam.rhythm = INI::scanReal( ini->getNextToken() );
		beam.beats.clear();
		while( const char *moment = ini->getNextTokenOrNull() )
			beam.beats.push_back( INI::scanReal( moment ) );
		const Bool isInOrder = std::is_sorted( beam.beats.begin(), beam.beats.end() );
		if( beam.beats.empty() || beam.beats.size() % 2 != 0 || !isInOrder || beam.beats.back() > beam.rhythm )
		{
			DEBUG_LOG(( "Beats: %d moments in %g seconds, wanted pairs one after the other within them\n", (Int)beam.beats.size(), beam.rhythm ));
			throw INI_INVALID_DATA;
		}
	}

	/// Dark = <width> <strength> down the middle, then the same behind the beam
	void parseDark( INI *ini, void *instance, void * /*store*/, const void * /*userData*/ )
	{
		TankSkinBeam &beam = ( (SkinDef *)instance )->beam;
		for( TankSkinBeamDark *line : { &beam.core, &beam.round } )
		{
			line->width = INI::scanReal( ini->getNextToken() );
			line->strength = INI::scanReal( ini->getNextToken() );
		}
	}

	const FieldParse theSkinFieldParse[] =
	{
		{ "Unit",			INI::parseAsciiString,							NULL, offsetof( SkinDef, unit ) },
		{ "Slot",			INI::parseIndexList,								SLOT_NAMES, offsetof( SkinDef, slot ) },
		{ "UnitLabel",	INI::parseAsciiString,						NULL, offsetof( SkinDef, unitLabel ) },
		{ "Label",		INI::parseAsciiString,							NULL, offsetof( SkinDef, label ) },
		{ "Earned",		INI::parseAsciiString,							NULL, offsetof( SkinDef, earned ) },
		{ "PassLevel",	INI::parseInt,											NULL, offsetof( SkinDef, passLevel ) },
		{ "Model",		INI::parseAsciiStringVectorAppend,	NULL, offsetof( SkinDef, models ) },
		{ "Texture",	parseSheetSwap,											NULL, offsetof( SkinDef, sheets ) },
		{ "ModelSwap",	parseNameSwap,											NULL, offsetof( SkinDef, modelSwaps ) },
		{ "NightGlow",	parseNightGlow,											NULL, offsetof( SkinDef, glows ) },
		{ "Particle",	parseParticleSwap,									NULL, offsetof( SkinDef, particles ) },
		{ "Trail",		parseTrail,													NULL, offsetof( SkinDef, trails ) },
		{ "Spin",			parseSpin,													NULL, offsetof( SkinDef, motions ) },
		{ "Swing",		parseSwing,													NULL, offsetof( SkinDef, motions ) },
		{ "Hide",			INI::parseAsciiStringVectorAppend,	NULL, offsetof( SkinDef, hidden ) },
		{ "Button",		INI::parseAsciiStringVectorAppend,	NULL, offsetof( SkinDef, buttons ) },
		{ "Weapon",		INI::parseAsciiStringVectorAppend,	NULL, offsetof( SkinDef, weapons ) },
		{ "Tint",			INI::parseRGBColor,									NULL, offsetof( SkinDef, tint ) },
		{ "Core",			parseCore,													NULL, 0 },
		{ "FX",				parseNameSwap,											NULL, offsetof( SkinDef, effectLists ) },
		{ "Burn",			parseBurn,													NULL, offsetof( SkinDef, burns ) },
		{ "Lamp",			parseLamp,													NULL, offsetof( SkinDef, lamps ) },
		{ "Cover",		parseCover,													NULL, offsetof( SkinDef, covers ) },
		{ "Mark",			parseMark,													NULL, offsetof( SkinDef, marks ) },
		{ "Wreck",		parseWreck,													NULL, offsetof( SkinDef, wrecks ) },
		{ "Shadow",		parseShadow,												NULL, offsetof( SkinDef, shadow ) },
		{ "Screen",		INI::parseIndexList,								THE_SKIN_SCREEN_NAMES, offsetof( SkinDef, screen ) },
		{ "Fall",			INI::parseIndexList,								FALL_NAMES, offsetof( SkinDef, fall ) },
		{ "Beam",			parseBeam,													NULL, 0 },
		{ "BeamEnd",	parseBeamEnd,												NULL, 0 },
		{ "Strands",	parseStrands,												NULL, 0 },
		{ "StrandColors",	parseStrandColors,							NULL, 0 },
		{ "Dashes",		parseDashes,												NULL, 0 },
		{ "Beats",		parseBeats,													NULL, 0 },
		{ "Dark",			parseDark,													NULL, 0 },
		{ NULL,				NULL,																NULL, 0 }
	};

	std::vector<SkinDef> theSkins;
	std::mutex theLocalLoadoutLock;		// set by the online session's thread, read by the lobby
	SkinLoadout theLocalLoadout;
	std::bitset<MAX_PLAYER_COUNT> theHiddenPlayers;		// by player index, TankSkin_updateShown's
	const Int BITS_IN_DIGIT = 4;
	const Int MOST_DIGITS = ( TANK_SKIN_MAX_ID + 1 ) / BITS_IN_DIGIT;

	SkinDef *findSkin( Int id )
	{
		for( size_t i = 0; id != 0 && i < theSkins.size(); ++i )
			if( theSkins[i].id == id )
				return &theSkins[i];
		return NULL;
	}

	// "AVCrusader_R.tga" and "avcrusader_r.dds" name one sheet
	Bool sameSheet( const char *a, const char *b )
	{
		const char *dotA = strrchr( a, '.' );
		const char *dotB = strrchr( b, '.' );
		const size_t lenA = dotA ? (size_t)( dotA - a ) : strlen( a );
		const size_t lenB = dotB ? (size_t)( dotB - b ) : strlen( b );
		return lenA == lenB && strncasecmp( a, b, lenA ) == 0;
	}

	SkinLoadout bit( Int id ) { return SkinLoadout( 1 ) << id; }

	/// how much of the table a loadout has to be held against: none of it for an empty one, most players'
	size_t skinsFor( const SkinLoadout &loadout ) { return loadout.any() ? theSkins.size() : 0; }

	Bool dressesBuildings( const SkinDef &skin ) { return skin.slot == TANK_SKIN_STEAM || skin.slot == TANK_SKIN_FIRE; }
}

//-------------------------------------------------------------------------------------------------
/** Skin <id> ... End.  A second block for an id replaces the first. */
//-------------------------------------------------------------------------------------------------
void INI::parseSkinDefinition( INI *ini )
{
	const Int id = INI::scanInt( ini->getNextToken() );
	if( id < 1 || id > TANK_SKIN_MAX_ID )
		throw INI_INVALID_DATA;

	SkinDef skin;
	skin.id = id;
	skin.slot = TANK_SKIN_LOOK;
	skin.passLevel = 0;
	skin.rarity = TANK_SKIN_COMMON;
	skin.tint = skin.core = NO_TINT;
	skin.screen = SKIN_SCREEN_PLAIN;
	skin.fall = TANK_SKIN_FALLS_PLAINLY;
	skin.beam = AS_IT_IS;
	ini->initFromINI( &skin, theSkinFieldParse );
	const Bool isEffect = skin.slot == TANK_SKIN_EFFECT;
	if( skin.unit.isEmpty() || ( skin.models.empty() && skin.slot != TANK_SKIN_FIRE && !isEffect )
			|| !( skin.changesSomething() || ( isEffect && skin.hasTint() ) ) )
		throw INI_INVALID_DATA;
	const Bool isAbility = skin.slot == TANK_SKIN_ABILITY, isTinted = isAbility || dressesBuildings( skin );
	const Bool mayGoUntinted = isEffect || ( isAbility && skin.dressesEffects() );
	if( isAbility == skin.buttons.empty() || ( isTinted != skin.hasTint() && !mayGoUntinted ) )
	{
		DEBUG_LOG(( "Skin %d: an Ability skin has a Button, and a Tint or an FX or a Beam, a Steam or a Fire a Tint, an Effect may, one of another slot neither\n", id ));
		throw INI_INVALID_DATA;
	}
	if( skin.dressesEffects() && ( !skin.dressesWhatItNames() || ( skin.burnsOrGlows() && skin.models.empty() && !skin.weapons.empty() ) ) )
	{
		DEBUG_LOG(( "Skin %d: only an Effect or an Ability skin has an FX, a Burn, a Lamp, a Cover, a Mark, a Shadow, a Screen, a Fall or a Beam, and a Burn or a Lamp of a skin with a Weapon needs the Models it is on\n", id ));
		throw INI_INVALID_DATA;
	}
	const Bool goesByObject = !( skin.covers.empty() && skin.wrecks.empty() ) || skin.fall != TANK_SKIN_FALLS_PLAINLY;
	if( goesByObject && !skin.models.empty() && skin.weapons.empty() )
	{
		DEBUG_LOG(( "Skin %d: a Cover, a Wreck or a Fall goes by the objects the Weapon line names, not by the Models\n", id ));
		throw INI_INVALID_DATA;
	}
	if( skin.shadow.picture.isNotEmpty() && skin.models.empty() )
	{
		DEBUG_LOG(( "Skin %d: a Shadow goes by the Models that cast it\n", id ));
		throw INI_INVALID_DATA;
	}
	if( !skin.marks.empty() && !skin.dressesAll() )
	{
		DEBUG_LOG(( "Skin %d: a Mark is for all of the player's, so its skin has no Weapon and no Model\n", id ));
		throw INI_INVALID_DATA;
	}

	for( size_t i = 0; i < theSkins.size(); ++i )
		if( theSkins[i].id == id )
		{
			theSkins[i] = skin;
			return;
		}
	theSkins.push_back( skin );
}

/// SkinRarity <rarity> = <skin id> ...  One line, no End, of skins above it
void INI::parseSkinRarity( INI *ini )
{
	const TankSkinRarity rarity = (TankSkinRarity)INI::scanIndexList( ini->getNextToken(), RARITY_NAMES );
	while( const char *id = ini->getNextTokenOrNull() )
	{
		SkinDef *skin = findSkin( INI::scanInt( id ) );
		if( skin == NULL )
		{
			DEBUG_LOG(( "SkinRarity %s names skin %s, which has no Skin block above it\n", RARITY_NAMES[ rarity ], id ));
			throw INI_INVALID_DATA;
		}
		skin->rarity = rarity;
	}
}

void TankSkin_clearTable( void )
{
	theSkins.clear();
}

Bool TankSkin_describe( Int id, AsciiString &unit, AsciiString &unitLabel, AsciiString &label )
{
	const SkinDef *skin = findSkin( id );
	if( skin == NULL )
		return FALSE;
	unit = skin->unit;
	unitLabel = skin->unitLabel;
	label = skin->label;
	return TRUE;
}

AsciiString TankSkin_earnedBy( Int id )
{
	const SkinDef *skin = findSkin( id );
	return skin ? skin->earned : AsciiString::TheEmptyString;
}

Int TankSkin_passLevel( Int id )
{
	const SkinDef *skin = findSkin( id );
	return skin ? skin->passLevel : 0;
}

TankSkinRarity TankSkin_rarity( Int id )
{
	const SkinDef *skin = findSkin( id );
	return skin ? skin->rarity : TANK_SKIN_COMMON;
}

AsciiString TankSkin_rarityLabel( TankSkinRarity rarity )
{
	AsciiString label;
	label.format( "SKIN:Rarity%s", RARITY_NAMES[ rarity ] );
	return label;
}

Color TankSkin_rarityColor( TankSkinRarity rarity )
{
	return RARITY_COLORS[ rarity ];
}

Color TankSkin_frame( Int id )
{
	return TankSkin_rarityColor( TankSkin_rarity( id ) );
}

Int TankSkin_nightGlowCount( Int id )
{
	const SkinDef *skin = findSkin( id );
	return skin ? (Int)skin->glows.size() : 0;
}

const TankSkinGlow *TankSkin_nightGlow( Int id, Int index )
{
	const SkinDef *skin = findSkin( id );
	if( skin == NULL || index < 0 || index >= (Int)skin->glows.size() )
		return NULL;
	return &skin->glows[index];
}

const char *TankSkin_houseColorPart( const char *sheet )
{
	if( sheet == NULL )
		return NULL;
	if( strncasecmp( sheet, "ZHC", 3 ) == 0 )
		return sheet;
	if( strncasecmp( sheet, "Skin", 4 ) != 0 )
		return NULL;
	// the first "_ZHC" past the prefix, which may hold underscores of its own (Skin_Thx_ZHCA_x)
	for( const char *rest = strchr( sheet, '_' ); rest; rest = strchr( rest + 1, '_' ) )
		if( strncasecmp( rest + 1, "ZHC", 3 ) == 0 )
			return rest + 1;
	return NULL;
}

const std::vector<TankSkinTrail> &TankSkin_trails( Int id )
{
	static const std::vector<TankSkinTrail> NONE;
	const SkinDef *skin = findSkin( id );
	return skin ? skin->trails : NONE;
}

const std::vector<TankSkinMotion> &TankSkin_motions( Int id )
{
	static const std::vector<TankSkinMotion> NONE;
	const SkinDef *skin = findSkin( id );
	return skin ? skin->motions : NONE;
}

Real TankSkin_motionAngle( const TankSkinMotion &motion, UnsignedInt milliseconds )
{
	const double SECONDS_PER_MILLISECOND = 0.001;
	const double phase = fmod( motion.rate * ( milliseconds * SECONDS_PER_MILLISECOND ), 2.0 * PI );
	return (Real)( motion.reach > 0.0f ? motion.reach * sin( phase ) : phase );
}

const std::vector<AsciiString> &TankSkin_hiddenParts( Int id )
{
	static const std::vector<AsciiString> NONE;
	const SkinDef *skin = findSkin( id );
	return skin ? skin->hidden : NONE;
}

const char *TankSkin_replacementParticles( Int id, const AsciiString &particles, UnsignedInt turn )
{
	const SkinDef *skin = findSkin( id );
	std::vector<const char *> inTheirPlace;
	for( size_t i = 0; skin && i < skin->particles.size(); ++i )
		if( skin->particles[i].from.compareNoCase( particles ) == 0 )
			inTheirPlace.push_back( skin->particles[i].to.str() );
	return inTheirPlace.empty() ? NULL : inTheirPlace[ turn % inTheirPlace.size() ];
}

/// the skin in the loadout that `dresses` says yes to, 0 for none
template <typename Dresses>
static Int skinWorn( SkinLoadout loadout, Dresses dresses )
{
	for( size_t i = 0, count = skinsFor( loadout ); i < count; ++i )
		if( loadout[ theSkins[i].id ] && dresses( theSkins[i] ) )
			return theSkins[i].id;
	return 0;
}

template <typename Dresses>
static Int abilityWorn( SkinLoadout loadout, Dresses dresses )
{
	return skinWorn( loadout, [&]( const SkinDef &skin ) { return skin.slot == TANK_SKIN_ABILITY && dresses( skin ); } );
}

/// the effect skin of all the player's that has something in the place of that system, 0 for none
static Int commonEffectWorn( SkinLoadout loadout, const AsciiString &particles )
{
	return skinWorn( loadout, [&]( const SkinDef &skin ) { return skin.dressesAll() && TankSkin_replacementParticles( skin.id, particles ) != NULL; } );
}

void TankSkin_effectsOf( SkinLoadout loadout, const AsciiString &name, std::vector<Int> &ids )
{
	ids.clear();
	for( size_t i = 0, count = skinsFor( loadout ); i < count; ++i )
	{
		const SkinDef &skin = theSkins[i];
		if( !skin.dressesWhatItNames() || !loadout[ skin.id ] )
			continue;
		if( isListed( skin.weapons, name.str() ) )
			ids.insert( ids.begin(), skin.id );
		else if( skin.dressesAll() )
			ids.push_back( skin.id );
	}
}

const std::vector<TankSkinSwap> &TankSkin_effectLists( Int id )
{
	static const std::vector<TankSkinSwap> NONE;
	const SkinDef *skin = findSkin( id );
	return skin ? skin->effectLists : NONE;
}

const char *const TANK_SKIN_PLACE_GROUND = "Ground";
const char *const TANK_SKIN_PLACE_FOOTPRINT = "Footprint";
const char *const TANK_SKIN_PLACE_ROOF = "Roof";
const char *const TANK_SKIN_PLACE_HULL = "Hull";
const char *const TANK_SKIN_LOW = "Low";

const std::vector<TankSkinBurn> &TankSkin_burns( Int id )
{
	static const std::vector<TankSkinBurn> NONE;
	const SkinDef *skin = findSkin( id );
	return skin ? skin->burns : NONE;
}

UnsignedInt TankSkin_burnsLit( Int id, const ModelConditionFlags &conditions, Real height, const UpgradeMaskType &completed, UnsignedInt doing )
{
	const std::vector<TankSkinBurn> &burns = TankSkin_burns( id );
	UnsignedInt lit = 0;
	for( size_t i = 0; i < burns.size(); ++i )
		if( burns[i].when.holds( conditions, height, completed, doing ) )
			lit |= 1u << i;
	return lit;
}

void TankSkin_burningOnAll( SkinLoadout loadout, std::vector<Int> &ids )
{
	ids.clear();
	for( size_t i = 0, count = skinsFor( loadout ); i < count; ++i )
		if( loadout[ theSkins[i].id ] && theSkins[i].dressesAll() && theSkins[i].burnsOrGlows() )
			ids.push_back( theSkins[i].id );
}

const std::vector<TankSkinGlow> &TankSkin_lamps( Int id )
{
	static const std::vector<TankSkinGlow> NONE;
	const SkinDef *skin = findSkin( id );
	return skin ? skin->lamps : NONE;
}

const TankSkinShadow &TankSkin_shadow( Int id )
{
	static const TankSkinShadow NONE = { AsciiString::TheEmptyString, 0.0f, 0.0f };
	const SkinDef *skin = findSkin( id );
	return skin ? skin->shadow : NONE;
}

const TankSkinCover *TankSkin_coverOn( SkinLoadout loadout, const AsciiString &name, Bool isBuilding, const ModelConditionFlags &conditions,
	Real height, const UpgradeMaskType &completed, UnsignedInt doing )
{
	const TankSkinCover *chosen = NULL;
	for( size_t i = 0, count = skinsFor( loadout ); i < count; ++i )
	{
		const SkinDef &skin = theSkins[i];
		if( !loadout[ skin.id ] || skin.covers.empty() || !( skin.weapons.empty() ? isBuilding : isListed( skin.weapons, name.str() ) ) )
			continue;
		for( size_t j = 0; j < skin.covers.size(); ++j )
		{
			const TankSkinCover &cover = skin.covers[j];
			const Bool leavesOutageAlone = ( doing & ~cover.when.atWork & TankSkinWhen::UNPOWERED ) == 0;
			if( leavesOutageAlone && cover.when.holds( conditions, height, completed, doing ) && ( chosen == NULL || cover.when.atWork > chosen->when.atWork ) )
				chosen = &cover;
		}
	}
	return chosen;
}

void TankSkin_marksAt( SkinLoadout loadout, TankSkinMarkPlace place, std::vector<const TankSkinMark *> &marks )
{
	marks.clear();
	for( size_t i = 0, count = skinsFor( loadout ); i < count; ++i )
		for( size_t j = 0; loadout[ theSkins[i].id ] && j < theSkins[i].marks.size(); ++j )
			if( theSkins[i].marks[j].place == place )
				marks.push_back( &theSkins[i].marks[j] );
}

Bool TankSkin_wearsScreen( SkinLoadout loadout, SkinScreenLook look )
{
	for( size_t i = 0, count = skinsFor( loadout ); i < count; ++i )
		if( theSkins[i].screen == look && loadout[ theSkins[i].id ] )
			return TRUE;
	return FALSE;
}

Bool TankSkin_holdsBack( SkinLoadout loadout, const AsciiString &name, const AsciiString &wreck, Real &seconds )
{
	for( size_t i = 0, count = skinsFor( loadout ); i < count; ++i )
	{
		const SkinDef &skin = theSkins[i];
		if( !loadout[ skin.id ] || !( skin.weapons.empty() || isListed( skin.weapons, name.str() ) ) )
			continue;
		for( size_t j = 0; j < skin.wrecks.size(); ++j )
			if( isListed( skin.wrecks[j].names, wreck.str() ) )
			{
				seconds = skin.wrecks[j].seconds;
				return TRUE;
			}
	}
	return FALSE;
}

TankSkinFall TankSkin_fallOf( SkinLoadout loadout, const AsciiString &name )
{
	for( size_t i = 0, count = skinsFor( loadout ); i < count; ++i )
	{
		const SkinDef &skin = theSkins[i];
		if( loadout[ skin.id ] && skin.fall != TANK_SKIN_FALLS_PLAINLY && ( skin.weapons.empty() || isListed( skin.weapons, name.str() ) ) )
			return (TankSkinFall)skin.fall;
	}
	return TANK_SKIN_FALLS_PLAINLY;
}

Real TankSkin_lampLight( const TankSkinGlow &lamp, UnsignedInt milliseconds )
{
	if( lamp.period <= 0.0f )
		return 1.0f;
	const double SECONDS_PER_MILLISECOND = 0.001;
	const double inBeat = fmod( milliseconds * SECONDS_PER_MILLISECOND / lamp.period + lamp.phase, 1.0 );
	return inBeat < lamp.litShare ? (Real)sin( PI * inBeat / lamp.litShare ) : 0.0f;
}

const TankSkinBeam *TankSkin_beam( Int id )
{
	const SkinDef *skin = findSkin( id );
	return skin && skin->dressesBeams() ? &skin->beam : NULL;
}

Real TankSkin_beatAt( const TankSkinBeam &beam, double seconds )
{
	const Real BETWEEN = 0.12f;		// the light left between two beats, so the beam is never lost
	const Real EASE = 0.04f;			// seconds a beat takes to come and to go
	if( beam.beats.empty() )
		return 1.0f;
	const Real now = (Real)fmod( seconds, (double)beam.rhythm );
	Real light = BETWEEN;
	for( size_t i = 0; i < beam.beats.size(); i += 2 )
		light = max( light, min( 1.0f, min( now - beam.beats[ i ], beam.beats[ i + 1 ] - now ) / EASE ) );
	return light;
}

Int TankSkin_forButton( SkinLoadout loadout, const AsciiString &button )
{
	return abilityWorn( loadout, [&]( const SkinDef &skin ) { return isListed( skin.buttons, button.str() ); } );
}

Int TankSkin_forWeapon( SkinLoadout loadout, const AsciiString &weapon )
{
	return skinWorn( loadout, [&]( const SkinDef &skin ) {
		return skin.dressesWhatItNames() && isListed( skin.weapons, weapon.str() );
	} );
}

Int TankSkin_forParticles( SkinLoadout loadout, const AsciiString &particles )
{
	const Int ability = abilityWorn( loadout, [&]( const SkinDef &skin ) { return TankSkin_replacementParticles( skin.id, particles ) != NULL; } );
	return ability != 0 ? ability : commonEffectWorn( loadout, particles );
}

Int TankSkin_forParticlesOf( SkinLoadout loadout, const AsciiString &object, const AsciiString &particles )
{
	return skinWorn( loadout, [&]( const SkinDef &skin ) {
		return skin.dressesWhatItNames() && isListed( skin.weapons, object.str() )
			&& TankSkin_replacementParticles( skin.id, particles ) != NULL;
	} );
}

Int TankSkin_forParticlesOn( const Object *obj, const AsciiString &particles )
{
	const SkinLoadout loadout = TankSkin_ofPlayer( TankSkin_seenPlayerIndex( obj ) );
	if( loadout == 0 )
		return 0;
	// a missile burns as the unit that fired it says before its own name does: two units may fire the same one
	const Object *shooter = obj->isKindOf( KINDOF_PROJECTILE ) ? TheGameLogic->findObjectByID( obj->getProducerID() ) : NULL;
	for( const Object *named : { shooter, obj } )
	{
		const Int own = named ? TankSkin_forParticlesOf( loadout, named->getTemplate()->getName(), particles ) : 0;
		if( own != 0 )
			return own;
	}
	return obj->isKindOf( KINDOF_STRUCTURE ) ? TankSkin_forBuilding( loadout, particles ) : TankSkin_forParticles( loadout, particles );
}

Int TankSkin_forStream( SkinLoadout loadout, const AsciiString &sheet )
{
	return abilityWorn( loadout, [&]( const SkinDef &skin ) { return TankSkin_replacementSheet( skin.id, sheet.str() ) != NULL; } );
}

Int TankSkin_forBuilding( SkinLoadout loadout, const AsciiString &particles, const char *modelName )
{
	const Int own = skinWorn( loadout, [&]( const SkinDef &skin ) {
		return dressesBuildings( skin ) && ( skin.models.empty() || ( modelName && isListed( skin.models, modelName ) ) )
			&& TankSkin_replacementParticles( skin.id, particles ) != NULL;
	} );
	return own != 0 ? own : commonEffectWorn( loadout, particles );
}

AsciiString TankSkin_abilityButton( Int id )
{
	const SkinDef *skin = findSkin( id );
	return skin && !skin->buttons.empty() ? skin->buttons[0] : AsciiString::TheEmptyString;
}

AsciiString TankSkin_abilityParticles( Int id )
{
	const SkinDef *skin = findSkin( id );
	return skin && !skin->particles.empty() ? skin->particles[0].from : AsciiString::TheEmptyString;
}

Bool TankSkin_hasTint( Int id )
{
	const SkinDef *skin = findSkin( id );
	return skin && skin->hasTint();
}

RGBColor TankSkin_tinted( Int id, const RGBColor &color )
{
	const Real OWN_HUE = 0.15f;
	const SkinDef *skin = findSkin( id );
	if( skin == NULL || !skin->hasTint() )
		return color;
	const Real bright = ( 1.0f - OWN_HUE ) * max( color.red, max( color.green, color.blue ) );
	const RGBColor tinted = { bright * skin->tint.red + OWN_HUE * color.red, bright * skin->tint.green + OWN_HUE * color.green,
		bright * skin->tint.blue + OWN_HUE * color.blue };
	return tinted;
}

const RGBColor *TankSkin_core( Int id, const AsciiString &burning )
{
	const SkinDef *skin = findSkin( id );
	return skin && isListed( skin->upgraded, burning.str() ) ? &skin->core : NULL;
}

SkinLoadout TankSkin_ofOwner( const Object *obj )
{
	const Player *owner = obj ? obj->getControllingPlayer() : NULL;
	return owner ? TankSkin_ofPlayer( owner->getPlayerIndex() ) : 0;
}

TankSkinSlot TankSkin_slot( Int id )
{
	const SkinDef *skin = findSkin( id );
	return skin ? (TankSkinSlot)skin->slot : TANK_SKIN_LOOK;
}

void TankSkin_ofUnit( const AsciiString &unit, TankSkinSlot slot, std::vector<Int> &ids )
{
	ids.clear();
	for( size_t i = 0; i < theSkins.size(); ++i )
		if( theSkins[i].slot == slot && theSkins[i].unit.compareNoCase( unit ) == 0 )
			ids.push_back( theSkins[i].id );
	std::sort( ids.begin(), ids.end() );
}

void TankSkin_unitsOnPageOf( const AsciiString &object, const std::vector<AsciiString> &models, std::vector<AsciiString> &units )
{
	units.clear();
	for( size_t i = 0; i < theSkins.size(); ++i )
	{
		const SkinDef &skin = theSkins[i];
		Bool isOnPage = isListed( skin.weapons, object.str() );
		for( size_t j = 0; !isOnPage && j < models.size(); ++j )
			isOnPage = isListed( skin.models, models[j].str() );
		if( isOnPage && !isListed( units, skin.unit.str() ) )
			units.push_back( skin.unit );
	}
}

Int TankSkin_worn( SkinLoadout loadout, const AsciiString &unit, TankSkinSlot slot )
{
	std::vector<Int> ids;
	TankSkin_ofUnit( unit, slot, ids );
	for( size_t i = 0; i < ids.size(); ++i )
		if( loadout[ ids[i] ] )
			return ids[i];
	return 0;
}

SkinLoadout TankSkin_wearing( SkinLoadout loadout, const AsciiString &unit, TankSkinSlot slot, Int id )
{
	std::vector<Int> ids;
	TankSkin_ofUnit( unit, slot, ids );
	for( size_t i = 0; i < ids.size(); ++i )
		loadout &= ~bit( ids[i] );
	return loadout | TankSkin_alone( id );
}

SkinLoadout TankSkin_alone( Int id )
{
	return id ? bit( id ) : 0;
}

Int TankSkin_forModel( SkinLoadout loadout, const char *modelName, TankSkinSlot slot )
{
	if( loadout == 0 || modelName == NULL )
		return 0;
	for( Int id = 1; id <= TANK_SKIN_MAX_ID; ++id )
	{
		if( !loadout[ id ] )
			continue;
		const SkinDef *skin = findSkin( id );
		if( skin == NULL )
			continue;		// a newer build's skin
		if( skin->slot == slot && isListed( skin->models, modelName ) )
			return id;
	}
	return 0;
}

const char *TankSkin_replacementSheet( Int id, const char *sheet, const char *modelName )
{
	const SkinDef *skin = findSkin( id );
	if( skin == NULL || sheet == NULL )
		return NULL;
	const char *onAnyModel = NULL;
	for( size_t i = 0; i < skin->sheets.size(); ++i )
	{
		const SheetSwap &swap = skin->sheets[i];
		if( !sameSheet( swap.from.str(), sheet ) )
			continue;
		if( swap.models.empty() )
			onAnyModel = onAnyModel ? onAnyModel : swap.to.str();
		else if( modelName && isListed( swap.models, modelName ) )
			return swap.to.str();
	}
	return onAnyModel;
}

const char *TankSkin_replacementModel( Int id, const char *modelName )
{
	const SkinDef *skin = findSkin( id );
	for( size_t i = 0; skin && i < skin->modelSwaps.size(); ++i )
		if( skin->modelSwaps[i].from.compareNoCase( modelName ) == 0 )
			return skin->modelSwaps[i].to.str();
	return NULL;
}

static AsciiString wideSlotField( const SkinLoadout &loadout )
{
	AsciiString field = ",KX";
	Bool isLeading = TRUE;
	for( Int digit = MOST_DIGITS - 1; digit >= 0; --digit )
	{
		Int value = 0;
		for( Int bitOfDigit = BITS_IN_DIGIT - 1; bitOfDigit >= 0; --bitOfDigit )
			value = value * 2 + loadout[ digit * BITS_IN_DIGIT + bitOfDigit ];
		isLeading = isLeading && value == 0;
		if( !isLeading )
			field.concat( "0123456789abcdef"[ value ] );
	}
	return field;
}

static SkinLoadout fromWideDigits( const char *digits )
{
	const size_t count = strlen( digits );
	if( count == 0 || count > (size_t)MOST_DIGITS || strspn( digits, "0123456789abcdef" ) != count )
		return 0;
	SkinLoadout loadout;
	for( const char *digit = digits; *digit; ++digit )
		loadout = loadout << BITS_IN_DIGIT | SkinLoadout( *digit <= '9' ? *digit - '0' : *digit - 'a' + 10 );
	return loadout[ 0 ] ? 0 : loadout;		// no skin has id 0
}

AsciiString TankSkin_slotField( SkinLoadout loadout )
{
	if( loadout.none() )
		return AsciiString::TheEmptyString;
	AsciiString field;
	for( Int id = 1; id <= TANK_SKIN_MAX_ID; ++id )
	{
		if( !loadout[ id ] )
			continue;
		AsciiString one;
		one.format( field.isEmpty() ? ",K%d" : ".%d", id );
		field.concat( one );
	}
	const AsciiString wide = wideSlotField( loadout );
	const Bool isForAnyBuild = ( loadout >> ( TANK_SKIN_V6_MAX_ID + 1 ) ).none();
	return isForAnyBuild || field.getLength() <= wide.getLength() ? field : wide;
}

SkinLoadout TankSkin_fromSlotField( const char *field )
{
	if( field == NULL || field[0] != 'K' )
		return 0;
	if( field[1] == 'X' )
		return fromWideDigits( field + 2 );
	SkinLoadout loadout;
	const char *p = field + 1;
	while( *p )
	{
		char *end = NULL;
		const long id = strtol( p, &end, 10 );
		if( end == p || id < 1 || id > TANK_SKIN_MAX_ID || ( *end != '.' && *end != 0 ) || ( *end == '.' && end[1] == 0 ) )
			return 0;		// a field no build wrote: none rather than half
		loadout |= bit( (Int)id );
		p = *end ? end + 1 : end;
	}
	return loadout;
}

SkinLoadout TankSkin_setLocalLoadout( const char *ids )
{
	SkinLoadout kept;
	const char *p = ids ? ids : "";
	while( *p )
	{
		char *end = NULL;
		const long id = strtol( p, &end, 10 );
		if( end == p )
		{
			++p;		// a separator
			continue;
		}
		p = end;
		if( id < 1 || id > TANK_SKIN_MAX_ID )
			continue;
		// a skin this build's table lacks rides along and dresses nothing here
		const SkinDef *skin = findSkin( (Int)id );
		if( skin && TankSkin_worn( kept, skin->unit, (TankSkinSlot)skin->slot ) != 0 )
			continue;
		kept |= bit( (Int)id );
	}
	const std::lock_guard<std::mutex> lock( theLocalLoadoutLock );
	theLocalLoadout = kept;
	return kept;
}

SkinLoadout TankSkin_localLoadout( void )
{
	const std::lock_guard<std::mutex> lock( theLocalLoadoutLock );
	return theLocalLoadout;
}

Int TankSkin_seenPlayerIndex( const Object *obj )
{
	const Player *owner = obj ? obj->getControllingPlayer() : NULL;
	if( owner == NULL )
		return -1;
	// a fake Crusader in stock paint among an enemy's gold ones would give the truck away, and so would
	// the reverse: a non-ally sees the disguise's owner's skins, as he sees its colour
	const StealthUpdate *stealth = obj->getStealth();
	const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	if( stealth && stealth->isDisguised() && local
		&& owner->getRelationship( local->getDefaultTeam() ) != ALLIES && local->isPlayerActive() )
		return stealth->getDisguisedPlayerIndex();
	return owner->getPlayerIndex();
}

Bool TankSkin_isShown( SkinWearer wearer )
{
	return (Int)wearer >= TheGlobalData->m_shownSkins;
}

SkinLoadout TankSkin_localShown( void )
{
	return TankSkin_isShown( SKIN_WEARER_SELF ) ? TankSkin_localLoadout() : SkinLoadout();
}

Bool TankSkin_updateShown( void )
{
	std::bitset<MAX_PLAYER_COUNT> hidden;
	// out of a match TheGameInfo can still name a LAN game that is freed
	if( TheGameLogic->isInGame() && TheGameInfo && TheGlobalData->m_shownSkins != SHOWN_SKINS_EVERYONES )
	{
		AsciiString seatName;
		seatName.format( "player%d", TheGameInfo->getLocalSlotNum() );
		const Player *seated = ThePlayerList->findPlayerWithNameKey( NAMEKEY( seatName ) );
		const Player *viewer = seated && seated->isPlayableSide() ? seated : NULL;
		for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
		{
			const Player *player = ThePlayerList->getNthPlayer( i );
			const Bool isTeammate = viewer == NULL || viewer->getRelationship( player->getDefaultTeam() ) == ALLIES;
			const SkinWearer wearer = player == viewer ? SKIN_WEARER_SELF : isTeammate ? SKIN_WEARER_TEAMMATE : SKIN_WEARER_OTHER;
			hidden[ i ] = !TankSkin_isShown( wearer );
		}
	}
	const Bool isChanged = hidden != theHiddenPlayers;
	theHiddenPlayers = hidden;
	if( isChanged )
		DEBUG_LOG(( "ShownSkins %d hides the skins of players %s, player 0 last\n", TheGlobalData->m_shownSkins, hidden.to_string().c_str() ));
	return isChanged;
}

SkinLoadout TankSkin_ofPlayer( Int playerIndex )
{
	if( TheGameInfo == NULL || ThePlayerList == NULL )
		return 0;
	if( isValidPlayerIndex( playerIndex ) && theHiddenPlayers[ playerIndex ] )
		return 0;
	// set as the match starts and never changed in it, so the overlap window may read it too
	const Int slot = ThePlayerList->getSlotIndex( playerIndex );
	const GameSlot *seat = slot >= 0 ? TheGameInfo->getConstSlot( slot ) : NULL;
	return ( seat && seat->isHuman() ) ? seat->getSkins() : 0;
}
