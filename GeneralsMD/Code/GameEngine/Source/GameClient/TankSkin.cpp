// Cosmetic unit skins (TankSkin.h): the table SkinsReforged.ini fills, the loadout field in the slot
// string, and this player's own loadout.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/TankSkin.h"

#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Object.h"
#include "GameNetwork/GameInfo.h"

#include <atomic>
#include <vector>

namespace
{
	struct SheetSwap
	{
		AsciiString from;									///< the model's sheet
		AsciiString to;										///< the one drawn in its place
		std::vector<AsciiString> models;	///< the models it is drawn on, empty for all of the skin's
	};

	struct NameSwap
	{
		AsciiString from, to;
	};

	const char *const SLOT_NAMES[] = { "Look", "Engine", "Ability", "Steam", "Fire", NULL };		// TankSkinSlot
	const RGBColor NO_TINT = { 0.0f, 0.0f, 0.0f };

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
		std::vector<AsciiString> weapons;	///< the weapons whose shots and hits burn in its tint
		RGBColor tint;										///< NO_TINT for none
		RGBColor core;										///< what an upgraded flame burns inside the tint
		std::vector<AsciiString> upgraded;	///< the systems and stream sheets of that flame

		Bool changesSomething() const { return !( sheets.empty() && modelSwaps.empty() && glows.empty() && particles.empty() && trails.empty() ); }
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

	/// ModelSwap = <model> <drawn in its place>
	void parseModelSwap( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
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

	const Int GLOW_HEX_DIGITS = 6;

	/** NightGlow = <bone> <colour> <size> <x> <y> <z>: the colour as RRGGBB or Team, the offset from the
		bone along its own axes. */
	void parseNightGlow( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		TankSkinGlow glow;
		glow.bone = ini->getNextToken();
		for( Int i = 0; i < glow.bone.getLength(); ++i )
			glow.spacedBone.concat( glow.bone.getCharAt( i ) == '_' ? ' ' : glow.bone.getCharAt( i ) );
		const char *color = ini->getNextToken();
		glow.teamColor = strcasecmp( color, "Team" ) == 0;
		glow.red = glow.green = glow.blue = 1.0f;
		if( !glow.teamColor )
		{
			char *end = NULL;
			const unsigned long rgb = strtoul( color, &end, 16 );
			if( (Int)strlen( color ) != GLOW_HEX_DIGITS || *end != '\0' )
			{
				DEBUG_LOG(( "NightGlow colour '%s' is neither RRGGBB nor Team\n", color ));
				throw INI_INVALID_DATA;
			}
			glow.red = ( ( rgb >> 16 ) & 0xFF ) / 255.0f;
			glow.green = ( ( rgb >> 8 ) & 0xFF ) / 255.0f;
			glow.blue = ( rgb & 0xFF ) / 255.0f;
		}
		glow.size = INI::scanReal( ini->getNextToken() );
		if( glow.size <= 0.0f )
		{
			DEBUG_LOG(( "NightGlow size %g on bone %s, wanted above 0\n", glow.size, glow.bone.str() ));
			throw INI_INVALID_DATA;
		}
		glow.offsetX = INI::scanReal( ini->getNextToken() );
		glow.offsetY = INI::scanReal( ini->getNextToken() );
		glow.offsetZ = INI::scanReal( ini->getNextToken() );
		( (std::vector<TankSkinGlow> *)store )->push_back( glow );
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
		{ "ModelSwap",	parseModelSwap,											NULL, offsetof( SkinDef, modelSwaps ) },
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
		{ NULL,				NULL,																NULL, 0 }
	};

	std::vector<SkinDef> theSkins;
	std::atomic<SkinLoadout> theLocalLoadout( 0 );		// set by the online session's thread, read by the lobby

	SkinDef *findSkin( Int id )
	{
		for( size_t i = 0; i < theSkins.size(); ++i )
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

	SkinLoadout bit( Int id ) { return (SkinLoadout)1 << id; }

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
	ini->initFromINI( &skin, theSkinFieldParse );
	if( skin.unit.isEmpty() || ( skin.models.empty() && skin.slot != TANK_SKIN_FIRE ) || !skin.changesSomething() )
		throw INI_INVALID_DATA;
	const Bool isAbility = skin.slot == TANK_SKIN_ABILITY, isTinted = isAbility || dressesBuildings( skin );
	if( isAbility == skin.buttons.empty() || isTinted != skin.hasTint() )
	{
		DEBUG_LOG(( "Skin %d: an Ability skin has a Button and a Tint, a Steam or a Fire a Tint, one of another slot neither\n", id ));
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

const char *TankSkin_replacementParticles( Int id, const AsciiString &particles )
{
	const SkinDef *skin = findSkin( id );
	for( size_t i = 0; skin && i < skin->particles.size(); ++i )
		if( skin->particles[i].from.compareNoCase( particles ) == 0 )
			return skin->particles[i].to.str();
	return NULL;
}

/// the skin in the loadout that `dresses` says yes to, 0 for none
template <typename Dresses>
static Int skinWorn( SkinLoadout loadout, Dresses dresses )
{
	for( size_t i = 0; loadout != 0 && i < theSkins.size(); ++i )
		if( ( loadout & bit( theSkins[i].id ) ) && dresses( theSkins[i] ) )
			return theSkins[i].id;
	return 0;
}

template <typename Dresses>
static Int abilityWorn( SkinLoadout loadout, Dresses dresses )
{
	return skinWorn( loadout, [&]( const SkinDef &skin ) { return skin.slot == TANK_SKIN_ABILITY && dresses( skin ); } );
}

Int TankSkin_forButton( SkinLoadout loadout, const AsciiString &button )
{
	return abilityWorn( loadout, [&]( const SkinDef &skin ) { return isListed( skin.buttons, button.str() ); } );
}

Int TankSkin_forWeapon( SkinLoadout loadout, const AsciiString &weapon )
{
	return abilityWorn( loadout, [&]( const SkinDef &skin ) { return isListed( skin.weapons, weapon.str() ); } );
}

Int TankSkin_forParticles( SkinLoadout loadout, const AsciiString &particles )
{
	return abilityWorn( loadout, [&]( const SkinDef &skin ) { return TankSkin_replacementParticles( skin.id, particles ) != NULL; } );
}

Int TankSkin_forStream( SkinLoadout loadout, const AsciiString &sheet )
{
	return abilityWorn( loadout, [&]( const SkinDef &skin ) { return TankSkin_replacementSheet( skin.id, sheet.str() ) != NULL; } );
}

Int TankSkin_forBuilding( SkinLoadout loadout, const AsciiString &particles, const char *modelName )
{
	return skinWorn( loadout, [&]( const SkinDef &skin ) {
		return dressesBuildings( skin ) && ( skin.models.empty() || ( modelName && isListed( skin.models, modelName ) ) )
			&& TankSkin_replacementParticles( skin.id, particles ) != NULL;
	} );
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
	for( Int id = 1; id <= TANK_SKIN_MAX_ID; ++id )
	{
		const SkinDef *skin = findSkin( id );
		if( skin && skin->slot == slot && skin->unit.compareNoCase( unit ) == 0 )
			ids.push_back( id );
	}
}

Int TankSkin_worn( SkinLoadout loadout, const AsciiString &unit, TankSkinSlot slot )
{
	std::vector<Int> ids;
	TankSkin_ofUnit( unit, slot, ids );
	for( size_t i = 0; i < ids.size(); ++i )
		if( loadout & bit( ids[i] ) )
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
		if( ( loadout & bit( id ) ) == 0 )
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

AsciiString TankSkin_slotField( SkinLoadout loadout )
{
	AsciiString field;
	for( Int id = 1; id <= TANK_SKIN_MAX_ID; ++id )
	{
		if( ( loadout & bit( id ) ) == 0 )
			continue;
		AsciiString one;
		one.format( field.isEmpty() ? ",K%d" : ".%d", id );
		field.concat( one );
	}
	return field;
}

SkinLoadout TankSkin_fromSlotField( const char *field )
{
	if( field == NULL || field[0] != 'K' )
		return 0;
	SkinLoadout loadout = 0;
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
	SkinLoadout kept = 0;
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
	theLocalLoadout.store( kept );
	return kept;
}

SkinLoadout TankSkin_localLoadout( void )
{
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

SkinLoadout TankSkin_ofPlayer( Int playerIndex )
{
	if( TheGameInfo == NULL || ThePlayerList == NULL )
		return 0;
	// set as the match starts and never changed in it, so the overlap window may read it too
	const Int slot = ThePlayerList->getSlotIndex( playerIndex );
	const GameSlot *seat = slot >= 0 ? TheGameInfo->getConstSlot( slot ) : NULL;
	return ( seat && seat->isHuman() ) ? seat->getSkins() : 0;
}
