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

// FILE: SparseMatchFinder.h /////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, March 2002
// Desc:   
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __SparseMatchFinder_H_
#define __SparseMatchFinder_H_

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/BitFlags.h"
#include "Common/STLTypedefs.h"

#include <atomic>

#if defined(_DEBUG) || defined(_INTERNAL)
	#define SPARSEMATCH_DEBUG
#else
	#undef SPARSEMATCH_DEBUG
#endif

//-------------------------------------------------------------------------------------------------
template<class MATCHABLE, class BITSET>
class SparseMatchFinder
{
private:

	//-------------------------------------------------------------------------------------------------
	// TYPEDEFS
	//-------------------------------------------------------------------------------------------------

	/** A remembered answer: written before it is linked in, never changed after, freed by clear(). */
	struct Match
	{
		BITSET						bits;
		const MATCHABLE*	info;
		const Match*			next;
	};

	enum { BUCKET_COUNT = 16 };

	//-------------------------------------------------------------------------------------------------
	// MEMBER VARS
	//-------------------------------------------------------------------------------------------------

	/** The cache is filled by const lookups from more than one thread: a model's finder lives in its
		* template's module data and is asked by the tick (getProjectileLaunchOffset, getBarrelCount,
		* getPristineBonePositions) while the render beside it, and the logic pool's workers, ask the same
		* one. Two unlocked inserts into a std::map left it with a null child (crash report 3999), and a
		* lock had fifteen workers queue at one tank's armor in a big battle, so the buckets are lists that
		* only grow at the head. Two threads that miss together both add the same answer, findBestInfoSlow's. */
	mutable std::atomic<const Match*> m_buckets[BUCKET_COUNT];

	//-------------------------------------------------------------------------------------------------
	// METHODS
	//-------------------------------------------------------------------------------------------------

	//-------------------------------------------------------------------------------------------------
	inline static Int countConditionIntersection(const BITSET& a, const BITSET& b)
	{
		return a.countIntersection(b);
	} 

	//-------------------------------------------------------------------------------------------------
	inline static Int countConditionInverseIntersection(const BITSET& a, const BITSET& b)
	{
		return a.countInverseIntersection(b);
	} 

	//-------------------------------------------------------------------------------------------------
	const MATCHABLE* findBestInfoSlow(const std::vector<MATCHABLE>& v, const BITSET& bits) const
	{
		const MATCHABLE* result = NULL;
		Int bestYesMatch = 0;							// want to maximize this
		Int bestYesExtraneousBits = 999;	// want to minimize this

	#ifdef SPARSEMATCH_DEBUG 
		Int numDupMatches = 0; 
		AsciiString curBestMatchStr, dupMatchStr;
	#endif

		for (typename std::vector<MATCHABLE>::const_iterator it = v.begin(); it != v.end(); ++it)
		{
			for (Int i = it->getConditionsYesCount()-1; i >= 0; --i)
			{
				const BITSET& yesFlags = it->getNthConditionsYes(i);

				// the best match has the most "yes" matches and the smallest number of "no" matches.
				// if there are ties, then prefer the model with the smaller number of irrelevant 'yes' bits.
				// (example of why tiebreaker is necessary: if we want to match FRONTCRUSHED,
				// it would tie with both FRONTCRUSHED and FRONTCRUSHED|BACKCRUSHED, since they
				// both match a single YES bit.)
				Int yesMatch = countConditionIntersection(bits, yesFlags);
				Int yesExtraneousBits = countConditionInverseIntersection(bits, yesFlags);

	#ifdef SPARSEMATCH_DEBUG
				if (yesMatch == bestYesMatch && 
						yesExtraneousBits == bestYesExtraneousBits)
				{
					++numDupMatches;
					dupMatchStr = it->getDescription();
				}
	#endif

				if ((yesMatch > bestYesMatch) ||
						(yesMatch >= bestYesMatch && yesExtraneousBits < bestYesExtraneousBits))
				{
					result = &(*it);
					bestYesMatch = yesMatch;
					bestYesExtraneousBits = yesExtraneousBits;
	#ifdef SPARSEMATCH_DEBUG
					numDupMatches = 0;
					curBestMatchStr = it->getDescription();
	#endif
				}
			}	// end for i

		}	// end for it

#ifdef SPARSEMATCH_DEBUG
		if (numDupMatches > 0)
		{
			AsciiString curConditionStr;
			bits.buildDescription(&curConditionStr); 
			DEBUG_CRASH(("ambiguous model match in findBestInfoSlow \n\nbetween \n(%s)\n<and>\n(%s)\n\n(%d extra matches found)\n\ncurrent bits are (\n%s)\n",
					curBestMatchStr.str(),
					dupMatchStr.str(),
					numDupMatches,
					curConditionStr.str()));
		}
#endif

		return result;
	}

	//-------------------------------------------------------------------------------------------------
public:

	//-------------------------------------------------------------------------------------------------
	/**
		m_buckets hold pointers *into the vector that was handed to findBestInfo*, so a copy of
		this finder would point at the original owner's vector - which is exactly what happened to a
		ThingTemplate override: the copy answered with weapon and armor sets belonging to another
		template, and freeing the original left the copy pointing at dead memory.  The buckets are only
		a cache, so a copy simply starts empty and refills itself.
	*/
	SparseMatchFinder() : m_buckets() { }
	SparseMatchFinder(const SparseMatchFinder& other) : m_buckets() { }
	~SparseMatchFinder() { clear(); }
	SparseMatchFinder& operator=(const SparseMatchFinder& other)
	{
		if (this != &other)
			clear();
		return *this;
	}

	//-------------------------------------------------------------------------------------------------
	/** Only while nobody looks anything up: as the data is parsed and as it is thrown away. */
	void clear()
	{
		for (std::atomic<const Match*>& bucket : m_buckets)
		{
			const Match* match = bucket.exchange(NULL);
			while (match != NULL)
			{
				const Match* next = match->next;
				delete match;
				match = next;
			}
		}
	}

	//-------------------------------------------------------------------------------------------------
	const MATCHABLE* findBestInfo(const std::vector<MATCHABLE>& v, const BITSET& bits) const
	{
		std::atomic<const Match*>& bucket = m_buckets[bits.hash() % BUCKET_COUNT];
		for (const Match* match = bucket.load(std::memory_order_acquire); match != NULL; match = match->next)
		{
			if (match->bits == bits)
				return match->info;
		}

		const MATCHABLE* info = findBestInfoSlow(v, bits);

		DEBUG_ASSERTCRASH(info != NULL, ("no suitable match for criteria was found!\n"));
		if (info != NULL) {
			Match* match = new Match{ bits, info, bucket.load(std::memory_order_relaxed) };
			while (!bucket.compare_exchange_weak(match->next, match, std::memory_order_release, std::memory_order_relaxed))
				;
		}

		return info;
	}

};

#endif // __SparseMatchFinder_H_

