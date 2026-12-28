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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Armor.h /////////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, March 2002
// Desc:   Damage Multiplier Descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _Armor_H_
#define _Armor_H_

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/NameKeyGenerator.h"
#include "Common/STLTypedefs.h"
#include "GameLogic/Damage.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class ArmorStore;

//-------------------------------------------------------------------------------------------------
/** 
	An Armor encapsulates the a particular type of actual modifier to damage taken, in order
	to simulate different materials, and to help make game balance easier to adjust.
*/
//-------------------------------------------------------------------------------------------------
class ArmorTemplate
{
public:

	ArmorTemplate();

	void clear();

	/**
		This is the real "meat" of the class: given a damage type and amount, adjust the damage
		and return the amount that should be dealt. 
	*/	
	Real adjustDamage(DamageType t, Real damage) const;

	static void parseArmorCoefficients( INI* ini, void *instance, void* /* store */, const void* userData );

	/// the Armor block's name, which the build tooltip shows as the armour's class
	const AsciiString& getName() const { return m_name; }

protected:

private:
	friend class ArmorStore;
	Real						m_damageCoefficient[DAMAGE_NUM_TYPES];	///< modifiers to damage
	Real						m_defaultCoefficient;	///< the "Default" line's, what a type the block does not name takes
	AsciiString			m_name;
	/// this armour as each game defines it, [0] retail's and [1 + n] the n-th -mod's; NULL where one has none by the name.
	/// ArmorStore::linkMods fills it, and it stays empty without mods
	std::vector< const ArmorTemplate* > m_counterparts;
};

//-------------------------------------------------------------------------------------------------
class Armor
{
public:

	inline Armor(const ArmorTemplate* tmpl = NULL) : m_template(tmpl) 
	{ 
	}

	inline Real adjustDamage(DamageType t, Real damage) const
	{
		return m_template ? m_template->adjustDamage(t, damage) : damage;
	}

	/** The same for a hit that may come from another mod's weapon.  Mods give the damage types meanings of their
		* own (Contra's PARTICLE_BEAM sets off mines, so nearly every armour of its ignores it), and a Particle
		* Cannon of retail's did nothing to Contra.  An armour that stops such a hit whole answers as the
		* attacker's own game would have it, and one that lets it through stops it when the type is a mod's tool that
		* hurts nothing at home: Enhanced's infantry checks for water with 999 WATER damage every 40 ms, which blew
		* up any stock building it garrisoned.  attackerMod and victimMod are getModOfName of the two names. */
	Real adjustDamageBetweenMods(DamageType t, Real damage, Int attackerMod, Int victimMod) const;

	/// the -mod a template's "M<n>~" name belongs to, -1 for retail's; allocates nothing, so a logic job may ask
	static Int getModOfName(const AsciiString& name);

	inline void clear()
	{
		m_template = NULL;
	}

private:
	const ArmorTemplate* m_template;		///< the kind of armor this is
};

//------------------------------------------------------------------------------------------------
/** Interface class for TheArmorStore, which is just a convenient place for us to
	* store each Armor we read from INI together in a list, with some access
	* methods for finding Armors */
//-------------------------------------------------------------------------------------------------
class ArmorStore : public SubsystemInterface
{

public:

	ArmorStore();
	~ArmorStore();

	void init() { }
	void reset();
	void update() { }

	/**
		Find the Armor with the given name. If no such Armor exists, return null.
	*/
	const ArmorTemplate* findArmorTemplate(AsciiString name) const;

	inline Armor makeArmor(const ArmorTemplate *tmpl) const
	{
		return Armor(tmpl);	// my, that was easy
	}

	static void parseArmorDefinition(INI* ini);

	/// once every armour file is read: pair each armour with its namesakes in the other games, and count which
	/// damage types each game's armours ignore.  Logic jobs read both, so nothing is worked out later
	void linkMods(Int modCount);

	/// what an armour that ignores t lets through of a hit from another game's weapon
	Real getForeignCoefficient(const ArmorTemplate& armor, DamageType t, Int attackerMod) const;

	/// whether t is a type nearly every armour of the attacking mod ignores, this armour's namesake there with them
	Bool isHarmlessInAttackersGame(const ArmorTemplate& armor, DamageType t, Int attackerMod) const;

private:

	/// how many armours one game has, and how many of them ignore each damage type
	struct IgnoredTypes
	{
		IgnoredTypes() : m_armors(0) { std::fill(m_ignoring, m_ignoring + DAMAGE_NUM_TYPES, 0); }
		Int m_armors;
		Int m_ignoring[DAMAGE_NUM_TYPES];
	};
	std::vector<IgnoredTypes> m_ignoredTypes;		///< [0] retail's, [1 + n] the n-th -mod's; empty without mods

	typedef std::hash_map< NameKeyType, ArmorTemplate, rts::hash<NameKeyType>, rts::equal_to<NameKeyType> > ArmorTemplateMap;
	ArmorTemplateMap m_armorTemplates;

	/// What a map.ini overwrote, in the order it did, put back by reset() so the next match starts from the stock armour.
	std::vector< std::pair<NameKeyType, ArmorTemplate> > m_beforeMapOverrides;

};

// EXTERNALS //////////////////////////////////////////////////////////////////////////////////////
extern ArmorStore *TheArmorStore;

#endif // _Armor_H_

