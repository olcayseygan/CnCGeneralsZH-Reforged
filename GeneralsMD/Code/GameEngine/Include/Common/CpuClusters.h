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

// FILE: CpuClusters.h ////////////////////////////////////////////////////////////////////////////
// A phone's fast and slow cores (GitHub #321). A Helio G81 is two Cortex-A75 and six A55: the job pool
// sized from all eight put most of a fork's items on the slow ones, and the join waited for them. The
// kernel's cpu_capacity (1024 for the fastest core) tells the clusters apart where the clock does not:
// that phone's A55 run at 1.8 GHz against the A75's 2.0. Client and threading only; nothing here
// reaches GameLogic's answers.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __CPUCLUSTERS_H_
#define __CPUCLUSTERS_H_

#include "Lib/BaseType.h"

enum
{
	CPU_CLUSTERS_MAX_CORES = 64,				///< one bit a core in the mask
	CPU_CLUSTERS_FAST_SHARE_PERCENT = 50,		///< a fast core has at least this share of the fastest one's capacity
	WEAK_PHONE_MAX_FAST_CORES = 2,				///< a phone with this many fast cores or fewer takes the weak-phone tier
};

/** The fast cores under a Linux sysfs cpu directory ("/sys/devices/system/cpu"), one bit each, read
	* from every cpuN/cpu_capacity up to the first core without one. 0 when no core says its capacity,
	* which leaves the caller on its old count. coreCount gets how many cores answered. */
extern UnsignedInt64 CpuClusters_readFastCores( const char *cpuRoot, Int *coreCount );

/** This machine's fast core count, read once: Android only, 0 anywhere else or when unknown. */
extern Int CpuClusters_fastCoreCount( void );

/** An Android phone with WEAK_PHONE_MAX_FAST_CORES fast cores or fewer. */
extern Bool CpuClusters_isWeakPhone( void );

/** Keep the calling thread on the fast cores. Android only, and only when the slow ones exist. */
extern void CpuClusters_pinThisThreadToFastCores( void );

#endif // __CPUCLUSTERS_H_
