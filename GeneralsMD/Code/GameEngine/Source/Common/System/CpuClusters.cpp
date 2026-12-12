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

// FILE: CpuClusters.cpp //////////////////////////////////////////////////////////////////////////
// A phone's fast cores, for the job pool's size and the busy threads' affinity (CpuClusters.h).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"
#include "Common/CpuClusters.h"

#include <stdio.h>

#if defined(__ANDROID__)
#include <sched.h>

static const char *const ANDROID_CPU_ROOT = "/sys/devices/system/cpu";
#endif

/// one core's cpu_capacity, or -1 when it has none
static Int readCoreCapacity( const char *cpuRoot, Int core )
{
	char path[ 256 ];
	snprintf( path, sizeof( path ), "%s/cpu%d/cpu_capacity", cpuRoot, core );
	FILE *file = fopen( path, "r" );
	if( file == NULL )
		return -1;
	Int capacity = -1;
	if( fscanf( file, "%d", &capacity ) != 1 )
		capacity = -1;
	fclose( file );
	return capacity;
}

UnsignedInt64 CpuClusters_readFastCores( const char *cpuRoot, Int *coreCount )
{
	Int capacities[ CPU_CLUSTERS_MAX_CORES ];
	Int cores = 0;
	Int fastest = 0;
	while( cores < CPU_CLUSTERS_MAX_CORES )
	{
		const Int capacity = readCoreCapacity( cpuRoot, cores );
		if( capacity < 0 )
			break;
		capacities[ cores++ ] = capacity;
		if( capacity > fastest )
			fastest = capacity;
	}
	*coreCount = cores;

	UnsignedInt64 fastCores = 0;
	for( Int core = 0; core < cores && fastest > 0; ++core )
		if( capacities[ core ] * 100 >= fastest * CPU_CLUSTERS_FAST_SHARE_PERCENT )
			fastCores |= (UnsignedInt64)1 << core;
	return fastCores;
}

/// popcount, spelled out: MSVC and the NDK's clang name the intrinsic differently
static Int countBits( UnsignedInt64 bits )
{
	Int count = 0;
	for( ; bits != 0; bits &= bits - 1 )
		++count;
	return count;
}

#if defined(__ANDROID__)
/// the phone's fast cores and how many it has in all, read on first use
static UnsignedInt64 thisPhonesFastCores( Int *coreCount )
{
	static Int s_coreCount = -1;
	static UnsignedInt64 s_fastCores = 0;
	if( s_coreCount < 0 )
	{
		Int cores = 0;
		s_fastCores = CpuClusters_readFastCores( ANDROID_CPU_ROOT, &cores );
		s_coreCount = cores;
		DEBUG_LOG(( "CpuClusters: %d of %d cores fast%s\n", countBits( s_fastCores ), cores,
			countBits( s_fastCores ) > 0 && countBits( s_fastCores ) <= WEAK_PHONE_MAX_FAST_CORES ? ", a weak phone" : "" ));
	}
	*coreCount = s_coreCount;
	return s_fastCores;
}
#endif

Int CpuClusters_fastCoreCount( void )
{
#if defined(__ANDROID__)
	Int cores = 0;
	return countBits( thisPhonesFastCores( &cores ) );
#else
	return 0;
#endif
}

Bool CpuClusters_isWeakPhone( void )
{
	const Int fastCores = CpuClusters_fastCoreCount();
	return fastCores > 0 && fastCores <= WEAK_PHONE_MAX_FAST_CORES;
}

void CpuClusters_pinThisThreadToFastCores( void )
{
#if defined(__ANDROID__)
	Int cores = 0;
	const UnsignedInt64 fastCores = thisPhonesFastCores( &cores );
	if( fastCores == 0 || countBits( fastCores ) == cores )
		return;
	cpu_set_t set;
	CPU_ZERO( &set );
	for( Int core = 0; core < cores; ++core )
		if( fastCores & ( (UnsignedInt64)1 << core ) )
			CPU_SET( core, &set );
	if( sched_setaffinity( 0, sizeof( set ), &set ) != 0 )
		DEBUG_LOG(( "CpuClusters: this thread stays on every core, sched_setaffinity refused\n" ));
#endif
}
