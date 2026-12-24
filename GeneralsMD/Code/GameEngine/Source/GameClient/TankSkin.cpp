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

	struct SkinDef
	{
		Int id;
		AsciiString unit;									///< one skin a unit in a loadout
		AsciiString unitLabel;						///< the unit's name in the string table, for the Skins screen
		AsciiString label;								///< the skin's own name there
		AsciiString earned;								///< how an account comes to own it, the line under a locked card
		Int passLevel;										///< the battle pass level that gives it in place of that, 0 for none
		Bool rare;												///< the one of a kind, drawn in gold on the Skins screen
		std::vector<AsciiString> models;		///< the models it dresses, damaged states included
		std::vector<SheetSwap> sheets;
		std::vector<TankSkinGlow> glows;		///< what it lights at night
	};

	Bool namesModel( const std::vector<AsciiString> &models, const char *modelName )
	{
		for( size_t m = 0; m < models.size(); ++m )
			if( models[m].compareNoCase( modelName ) == 0 )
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
		{ "UnitLabel",	INI::parseAsciiString,						NULL, offsetof( SkinDef, unitLabel ) },
		{ "Label",		INI::parseAsciiString,							NULL, offsetof( SkinDef, label ) },
		{ "Earned",		INI::parseAsciiString,							NULL, offsetof( SkinDef, earned ) },
		{ "PassLevel",	INI::parseInt,											NULL, offsetof( SkinDef, passLevel ) },
		{ "Rare",			INI::parseBool,											NULL, offsetof( SkinDef, rare ) },
		{ "Model",		INI::parseAsciiStringVectorAppend,	NULL, offsetof( SkinDef, models ) },
		{ "Texture",	parseSheetSwap,											NULL, offsetof( SkinDef, sheets ) },
		{ "NightGlow",	parseNightGlow,											NULL, offsetof( SkinDef, glows ) },
		{ NULL,				NULL,																NULL, 0 }
	};

	std::vector<SkinDef> theSkins;
	std::atomic<SkinLoadout> theLocalLoadout( 0 );		// set by the online session's thread, read by the lobby

	const SkinDef *findSkin( Int id )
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
	skin.passLevel = 0;
	skin.rare = FALSE;
	ini->initFromINI( &skin, theSkinFieldParse );
	// a skin dresses its models in other sheets, lights them at night, or both
	if( skin.unit.isEmpty() || skin.models.empty() || ( skin.sheets.empty() && skin.glows.empty() ) )
		throw INI_INVALID_DATA;

	for( size_t i = 0; i < theSkins.size(); ++i )
		if( theSkins[i].id == id )
		{
			theSkins[i] = skin;
			return;
		}
	theSkins.push_back( skin );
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

Bool TankSkin_isRare( Int id )
{
	const SkinDef *skin = findSkin( id );
	return skin ? skin->rare : FALSE;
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

Int TankSkin_forModel( SkinLoadout loadout, const char *modelName )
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
		if( namesModel( skin->models, modelName ) )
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
		else if( modelName && namesModel( swap.models, modelName ) )
			return swap.to.str();
	}
	return onAnyModel;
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
	std::vector<AsciiString> unitsDressed;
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
		if( const SkinDef *skin = findSkin( (Int)id ) )
		{
			Bool dressed = FALSE;
			for( size_t u = 0; u < unitsDressed.size(); ++u )
				dressed |= ( unitsDressed[u].compareNoCase( skin->unit ) == 0 );
			if( dressed )
				continue;
			unitsDressed.push_back( skin->unit );
		}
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
