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

// FILE: ArmorTemplate.cpp ///////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, November 2001
// Desc:   ArmorTemplate descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine


#include "Common/INI.h"
#include "Common/ThingFactory.h"
#include "GameLogic/Armor.h"
#include "GameLogic/Damage.h"

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
ArmorStore* TheArmorStore = NULL;					///< the ArmorTemplate store definition

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
ArmorTemplate::ArmorTemplate()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void ArmorTemplate::clear()
{
	for (int i = 0; i < DAMAGE_NUM_TYPES; i++)
	{
		m_damageCoefficient[i] = 1.0f;
	}
	m_defaultCoefficient = 1.0f;
}

//-------------------------------------------------------------------------------------------------
Real ArmorTemplate::adjustDamage(DamageType t, Real damage) const 
{ 
	if (t == DAMAGE_UNRESISTABLE)
		return damage;
	if (t == DAMAGE_SUBDUAL_UNRESISTABLE)
		return damage;

	damage *= m_damageCoefficient[t];

	if (damage < 0.0f)
		damage = 0.0f;
	
	return damage;
}

//-------------------------------------------------------------------------------------------Static
/*static*/ void ArmorTemplate::parseArmorCoefficients( INI* ini, void *instance, void* /* store */, const void* userData )
{
	ArmorTemplate* self = (ArmorTemplate*) instance;

	const char* damageName = INI::withoutModPrefix(ini->getNextToken());
	Real pct = INI::scanPercentToReal(ini->getNextToken());

	if (strcasecmp(damageName, "Default") == 0)
	{
		for (Int i = 0; i < DAMAGE_NUM_TYPES; i++)
		{
			self->m_damageCoefficient[i] = pct;
		}
		self->m_defaultCoefficient = pct;
		return;
	}

	// EA's parse let a misspelt type through (The Power of the West has INFANTRY_MISSIL) and wrote it at
	// index -1; the line is skipped instead, as a mod's data written against retail expects
	Int dt = DamageTypeFlags::getSingleBitFromName(damageName);
	if (dt < 0)
	{
		DEBUG_LOG(("[LINE: %d in '%s'] damage type '%s' does not exist; the armor line is skipped.\n", ini->getLineNum(), ini->getFilename().str(), damageName));
		return;
	}
	self->m_damageCoefficient[dt] = pct;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Int Armor::getModOfName(const AsciiString& name)
{
	if (TheGlobalData == NULL || !TheGlobalData->m_modFactions)
		return -1;
	const char *text = name.str();
	if (text[0] != 'M' || text[1] < '1' || text[1] > '9')
		return -1;
	char *tilde = NULL;
	const long number = strtol(text + 1, &tilde, 10);
	return *tilde == '~' ? (Int)number - 1 : -1;
}

//-------------------------------------------------------------------------------------------------
Real Armor::adjustDamageBetweenMods(DamageType t, Real damage, Int attackerMod, Int victimMod) const
{
	const Real adjusted = adjustDamage(t, damage);
	if (damage <= 0.0f || m_template == NULL || attackerMod == victimMod)
		return adjusted;
	if (adjusted > 0.0f)
		return TheArmorStore->isHarmlessInAttackersGame(*m_template, t, attackerMod) ? 0.0f : adjusted;
	return damage * TheArmorStore->getForeignCoefficient(*m_template, t, attackerMod);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ArmorStore::ArmorStore()
{
	m_armorTemplates.clear();
}

//-------------------------------------------------------------------------------------------------
ArmorStore::~ArmorStore()
{
	m_armorTemplates.clear();
}

//-------------------------------------------------------------------------------------------------
const ArmorTemplate* ArmorStore::findArmorTemplate(AsciiString name) const
{
	NameKeyType namekey = TheNameKeyGenerator->nameToKey(name);
  ArmorTemplateMap::const_iterator it = m_armorTemplates.find(namekey);
  if (it == m_armorTemplates.end())
	{
		AsciiString retailName;
		return TheModNamespace.findRetailName(name, MODNAME_ARMOR, &retailName) ? findArmorTemplate(retailName) : NULL;
	}
	else
	{
		return &(*it).second;
	}
}

//-------------------------------------------------------------------------------------------------
void ArmorStore::linkMods(Int modCount)
{
	m_ignoredTypes.assign(modCount > 0 ? 1 + modCount : 0, IgnoredTypes());
	if (modCount <= 0)
		return;

	std::map< std::string, std::vector<const ArmorTemplate*> > namesakes;
	for (ArmorTemplateMap::iterator it = m_armorTemplates.begin(); it != m_armorTemplates.end(); ++it)
	{
		const ArmorTemplate& armor = it->second;
		const Int game = 1 + Armor::getModOfName(armor.m_name);
		if (game > modCount)
			continue;
		const char *bareName = game > 0 ? strchr(armor.m_name.str(), '~') + 1 : armor.m_name.str();
		std::vector<const ArmorTemplate*>& inEachGame = namesakes[bareName];
		inEachGame.resize(1 + modCount, NULL);
		inEachGame[game] = &armor;

		IgnoredTypes& types = m_ignoredTypes[game];
		++types.m_armors;
		for (Int t = 0; t < DAMAGE_NUM_TYPES; ++t)
			types.m_ignoring[t] += armor.m_damageCoefficient[t] <= 0.0f;
	}
	for (ArmorTemplateMap::iterator it = m_armorTemplates.begin(); it != m_armorTemplates.end(); ++it)
	{
		ArmorTemplate& armor = it->second;
		const Int game = 1 + Armor::getModOfName(armor.m_name);
		if (game <= modCount)
			armor.m_counterparts = namesakes[game > 0 ? strchr(armor.m_name.str(), '~') + 1 : armor.m_name.str()];
	}
}

//-------------------------------------------------------------------------------------------------
Real ArmorStore::getForeignCoefficient(const ArmorTemplate& armor, DamageType t, Int attackerMod) const
{
	if (armor.m_counterparts.empty())
		return 0.0f;	// a map.ini's own armour

	// a mod without an armour file plays on retail's
	size_t attacker = 1 + attackerMod;
	if (attacker >= m_ignoredTypes.size() || m_ignoredTypes[attacker].m_armors == 0)
		attacker = 0;
	const ArmorTemplate *counterpart = armor.m_counterparts[attacker];
	if (counterpart != NULL)
		return counterpart->m_damageCoefficient[t];

	// No armour of that name there: when this game's armours mostly ignore the type and the attacker's mostly
	// do not, the two mean different things by it, and the hit counts as one this armour has no word for
	const Int MOSTLY = 2, IN_ALL = 3;
	const IgnoredTypes& here = m_ignoredTypes[1 + Armor::getModOfName(armor.m_name)];
	const IgnoredTypes& there = m_ignoredTypes[attacker];
	const Bool ignoredHere = here.m_ignoring[t] * IN_ALL >= here.m_armors * MOSTLY;
	const Bool ignoredThere = there.m_ignoring[t] * IN_ALL > there.m_armors * (IN_ALL - MOSTLY);
	return ignoredHere && !ignoredThere ? armor.m_defaultCoefficient : 0.0f;
}

//-------------------------------------------------------------------------------------------------
Bool ArmorStore::isHarmlessInAttackersGame(const ArmorTemplate& armor, DamageType t, Int attackerMod) const
{
	const size_t attacker = 1 + attackerMod;
	if (attackerMod < 0 || armor.m_counterparts.empty() || attacker >= m_ignoredTypes.size())
		return FALSE;
	if (t == DAMAGE_UNRESISTABLE || t == DAMAGE_SUBDUAL_UNRESISTABLE)
		return FALSE;	// no armour is asked about these

	const Int MOSTLY = 2, IN_ALL = 3;
	const IgnoredTypes& there = m_ignoredTypes[attacker];
	if (there.m_armors == 0 || there.m_ignoring[t] * IN_ALL < there.m_armors * MOSTLY)
		return FALSE;

	const ArmorTemplate *counterpart = armor.m_counterparts[attacker];
	if (counterpart != NULL)
		return counterpart->m_damageCoefficient[t] <= 0.0f;
	const IgnoredTypes& here = m_ignoredTypes[1 + Armor::getModOfName(armor.m_name)];
	return here.m_ignoring[t] * IN_ALL <= here.m_armors * (IN_ALL - MOSTLY);
}

//-------------------------------------------------------------------------------------------------
/** A map.ini changes armour in place and the next match in this process would play with it, where a
	* machine that never loaded that map plays the stock values.  Backwards, so an armour both map.ini and
	* solo.ini changed goes back to what it was before either.  In place, because every ArmorSet holds a
	* pointer to its template. */
//-------------------------------------------------------------------------------------------------
void ArmorStore::reset()
{
	for (Int i = (Int)m_beforeMapOverrides.size() - 1; i >= 0; --i)
		m_armorTemplates[m_beforeMapOverrides[i].first] = m_beforeMapOverrides[i].second;
	m_beforeMapOverrides.clear();
}

//-------------------------------------------------------------------------------------------------
/*static */ void ArmorStore::parseArmorDefinition(INI *ini)
{
	static const FieldParse myFieldParse[] = 
	{
		{ "Armor", ArmorTemplate::parseArmorCoefficients, NULL, 0 },
		{ NULL, NULL, NULL, 0 }
	};

	const char *c = ini->getNextToken();
	NameKeyType key = TheNameKeyGenerator->nameToKey(c);
	ArmorTemplateMap::const_iterator existing = TheArmorStore->m_armorTemplates.find(key);
	if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES && existing != TheArmorStore->m_armorTemplates.end())
		TheArmorStore->m_beforeMapOverrides.push_back(std::make_pair(key, existing->second));
	if (ini->getLoadType() == INI_LOAD_MULTIFILE && existing == TheArmorStore->m_armorTemplates.end())
	{
		// BalanceReforged.ini rewrites armors objects already wear; a new name would reach nothing.
		// A mod's Armor.ini without it: the block is read and dropped, as for a missing object.
		DEBUG_LOG(("[LINE: %d in '%s'] Armor '%s' is patched but was never defined; the block is skipped.\n", ini->getLineNum(), ini->getFilename().str(), c));
		ArmorTemplate scratch;
		ini->initFromINI(&scratch, myFieldParse);
		return;
	}
	ArmorTemplate& armorTmpl = TheArmorStore->m_armorTemplates[key];
	armorTmpl.clear();
	armorTmpl.m_name = c;
	ini->initFromINI(&armorTmpl, myFieldParse);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void INI::parseArmorDefinition(INI *ini)
{
	ArmorStore::parseArmorDefinition(ini);
}

