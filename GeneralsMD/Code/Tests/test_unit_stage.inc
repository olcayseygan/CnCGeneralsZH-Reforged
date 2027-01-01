// The land the online screens' unit travels over (UnitStageLayout.h): what is laid by the way never
// comes in within the picture, never stands in another thing and never beside its twin, every climate
// and side has something to lay, and the ten minute day goes round without a jump.
// Included into test_gameengine.cpp.

#include "GameClient/UnitStageLayout.h"

namespace
{

const Real UNIT_STAGE_BEHIND = 900.0f;				// how far behind the unit the way is still in sight
const Real UNIT_STAGE_HALF_WIDE = 0.344f;			// the tangent of half the picture's width
const Real UNIT_STAGE_EYE = -120.0f;

/// one stock of every kind a visit draws, each with the reach its pool's models have about
void stockUnitStage( StageWay &way, std::vector< StageStock > &stock, const std::vector< Int > &kinds )
{
	static const Real REACHES[ STAGE_POOLS ] = { 60.0f, 20.0f, 35.0f, 45.0f, 25.0f, 15.0f, 14.0f, 6.0f, 4.0f, 5.0f, 14.0f, 30.0f, 8.0f, 8.0f, 12.0f, 16.0f };
	for( size_t i = 0; i < kinds.size(); ++i )
	{
		const StageStock one = { STAGE_KINDS[ kinds[ i ] ].pool, REACHES[ STAGE_KINDS[ kinds[ i ] ].pool ] };
		stock.push_back( one );
		way.add( one );
	}
}

} // namespace

TEST(unit_stage_round_a_building)
{
	const Real clearing[] = { 40.0f, 90.0f, 150.0f }, eye[] = { 170.0f, 250.0f, 420.0f };
	Int bare = 0, inside = 0, tall = 0, overlap = 0;
	for( Int climate = 0; climate < STAGE_CLIMATES; ++climate )
		for( Int seed = 0; seed < 50; ++seed )
			for( Real clear : clearing )
				for( Real away : eye )
				{
					StageDice dice( seed );
					size_t first = 0;
					StageWay way( climate, seed );
					std::vector< StageStock > stock;
					stockUnitStage( way, stock, UnitStage_kinds( climate, seed % STAGE_BASES, dice, &first ) );
					const std::vector< StageThing > laid = way.layRound( clear, away );
					Int quarters = 0;
					for( size_t i = 0; i < laid.size(); ++i )
					{
						const StageThing &it = laid[ i ];
						const Int pool = stock[ it.stock ].pool;
						const double distance = hypot( it.along, it.across );
						quarters |= 1 << ( ( it.along < 0 ? 2 : 0 ) + ( it.across < 0 ? 1 : 0 ) );
						if( distance < clear + it.reach )
							++inside;
						if( ( pool <= STAGE_TOWER || pool == STAGE_TREE || pool == STAGE_POLE || pool == STAGE_LAMP ) && distance < away )
							++tall;
						for( size_t j = 0; j < i; ++j )
						{
							const StageThing &other = laid[ j ];
							const Real both = it.reach + other.reach;
							if( fabs( it.along - other.along ) < both && fabsf( it.across - other.across ) < both )
								++overlap;
						}
					}
					if( quarters != 15 )
						++bare;
				}
	CHECK_EQ( bare, 0 );
	CHECK_EQ( inside, 0 );
	CHECK_EQ( tall, 0 );
	CHECK_EQ( overlap, 0 );
}

TEST(unit_stage_every_climate_and_side_has_something_for_every_place)
{
	for( Int climate = 0; climate < STAGE_CLIMATES; ++climate )
		for( Int base = 0; base < STAGE_BASES; ++base )
		{
			StageDice dice( 7 + climate * STAGE_BASES + base );
			size_t first = 0;
			const std::vector< Int > kinds = UnitStage_kinds( climate, base, dice, &first );
			Bool has[ STAGE_POOLS ] = {}, hasAtFirst[ STAGE_POOLS ] = {};
			for( size_t i = 0; i < kinds.size(); ++i )
			{
				has[ STAGE_KINDS[ kinds[ i ] ].pool ] = TRUE;
				if( i < first )
					hasAtFirst[ STAGE_KINDS[ kinds[ i ] ].pool ] = TRUE;
			}
			for( Int pool = 0; pool < STAGE_POOLS; ++pool )
			{
				CHECK( has[ pool ] );
				CHECK( hasAtFirst[ pool ] );
			}
		}
}

TEST(unit_stage_joined_model_stays_within_what_a_buffer_counts)
{
	CHECK( UnitStage_fitsOneModel( 65535, 21845, 1 ) );
	CHECK( !UnitStage_fitsOneModel( 65536, 21845, 1 ) );
	CHECK( !UnitStage_fitsOneModel( 40000, 21846, 1 ) );
	CHECK( !UnitStage_fitsOneModel( 40000, 25224, 1 ) );		// the building that brought v6.1.0 down
	CHECK( !UnitStage_fitsOneModel( 40000, 10923, 2 ) );		// a second pass has indices of its own
}

TEST(unit_stage_things_come_in_out_of_sight_and_stand_free_of_each_other)
{
	const Real STEP = 2.0f, WAY = 4000.0f;
	const StageSight sight( STAGE_FACING, 0.0f, UNIT_STAGE_EYE, UNIT_STAGE_HALF_WIDE );
	for( Int visit = 0; visit < STAGE_CLIMATES * STAGE_BASES; ++visit )
	{
		const Int climate = visit % STAGE_CLIMATES;
		StageDice dice( 100 + visit );
		size_t first = 0;
		const std::vector< Int > kinds = UnitStage_kinds( climate, visit / STAGE_CLIMATES, dice, &first );
		StageWay way( climate, 900 + visit );
		std::vector< StageStock > stock;
		stockUnitStage( way, stock, kinds );

		std::vector< StageThing > stood;
		Int inSight = 0;
		for( Real travelled = 0.0f; travelled < WAY; travelled += STEP )
		{
			const std::vector< StageThing > laid = way.lay( travelled, travelled, sight, UNIT_STAGE_BEHIND );
			for( size_t i = 0; i < laid.size(); ++i )
			{
				const Real passed = (Real)( travelled - laid[ i ].along );
				const Real x = sight.back[ 0 ] * passed + sight.right[ 0 ] * laid[ i ].across - sight.eye[ 0 ];
				const Real y = sight.back[ 1 ] * passed + sight.right[ 1 ] * laid[ i ].across - sight.eye[ 1 ];
				if( travelled > 0.0f && x > -sight.edge * y - laid[ i ].reach )
					++inSight;
				if( !laid[ i ].foreground )
					stood.push_back( laid[ i ] );
			}
		}
		CHECK_EQ( inSight, 0 );
		CHECK( stood.size() > 100 );

		Int inEachOther = 0, twins = 0;
		for( size_t a = 0; a < stood.size(); ++a )
			for( size_t b = a + 1; b < stood.size(); ++b )
			{
				const Real apart = (Real)fabs( stood[ a ].along - stood[ b ].along );
				const Real both = ( stood[ a ].reach + stood[ b ].reach ) * STAGE_CROWN;
				if( apart < both - 0.01f && fabsf( stood[ a ].across - stood[ b ].across ) < both - 0.01f )
					++inEachOther;
				const Int pool = stock[ stood[ a ].stock ].pool;
				const Bool grown = pool == STAGE_TREE || pool == STAGE_ROCK || pool == STAGE_SHRUB;
				const Bool ranked = pool == STAGE_FENCE || pool == STAGE_LAMP || pool == STAGE_POLE || pool == STAGE_SANDBAG;
				if( stood[ a ].stock == stood[ b ].stock && !grown && !ranked && apart < STAGE_APART - 0.01f )
					++twins;
			}
		CHECK_EQ( inEachOther, 0 );
		CHECK_EQ( twins, 0 );
	}
}

TEST(unit_stage_flight_changes_its_world_only_inside_the_cloud)
{
	const double STEP = 0.05;
	Int jumps = 0, bared = 0;
	Real lowest = 1e9f, highest = -1e9f;
	StageFlight before = UnitStage_flight( 0.0 );
	for( double at = STEP; at < STAGE_ROUND_MOST; at += STEP )
	{
		const StageFlight now = UnitStage_flight( at );
		const Real risen = now.height - before.height;
		if( fabsf( risen - now.climbs * (Real)STEP ) > 0.2f || fabsf( now.climbs ) > STAGE_CLIMB_MOST + 0.01f || fabsf( now.veil - before.veil ) > 0.03f )
			++jumps;
		// the land goes, the sheet of the sky changes and the clouds' sea comes in at one height, and none of it shows
		if( now.seesLand() != before.seesLand() && std::min( now.veil, before.veil ) < 0.99f )
			++bared;
		if( now.seesLand() == ( now.above > 0.0f ) )
			++bared;
		lowest = std::min( lowest, now.height );
		highest = std::max( highest, now.height );
		before = now;
	}
	CHECK_EQ( jumps, 0 );
	CHECK_EQ( bared, 0 );
	CHECK_EQ( lowest, STAGE_FLIES_LOW );
	CHECK_EQ( highest, STAGE_FLIES_OVER );
	// a cloud takes the light it comes in by, half way from one hour into the next
	CHECK_EQ( UnitStage_hour( STAGE_HOUR_HOLDS + 0.49 * STAGE_HOUR_CROSSES ), STAGE_DUSK );
	CHECK_EQ( UnitStage_hour( STAGE_HOUR_HOLDS + 0.51 * STAGE_HOUR_CROSSES ), STAGE_NIGHT );
	// and one that was there when the visit opened has its light, never that of a day before the first
	CHECK_EQ( UnitStage_hourBefore( STAGE_HOUR_HOLDS + STAGE_HOUR_CROSSES + 5.0, 90.0, 10.0 ), STAGE_NIGHT );
	CHECK_EQ( UnitStage_hourBefore( STAGE_HOUR_HOLDS + STAGE_HOUR_CROSSES + 5.0, 90.0, 100.0 ), STAGE_DUSK );
	CHECK_EQ( UnitStage_hourBefore( 5.0, 500.0, 600.0 ), STAGE_DUSK );
}

TEST(unit_stage_day_goes_round_without_a_jump)
{
	const double DAY = STAGE_HOURS * ( STAGE_HOUR_HOLDS + STAGE_HOUR_CROSSES ), STEP = 0.1;
	const size_t NUMBERS = sizeof( StageLook ) / sizeof( Real );
	for( Int climate = 0; climate < STAGE_CLIMATES; ++climate )
		for( Int weather = 0; weather < STAGE_WEATHERS; ++weather )
		{
			Int jumps = 0;
			StageLook before = UnitStage_moment( climate, weather, 0.0 ).look;
			for( double at = STEP; at < DAY + 1.0; at += STEP )
			{
				const StageLook now = UnitStage_moment( climate, weather, at ).look;
				const Real *was = before.sun, *is = now.sun;
				for( size_t i = 0; i < NUMBERS; ++i )
				{
					const Bool direction = ( i >= 3 && i < 6 ) || ( i >= 9 && i < 12 ) || ( i >= 15 && i < 18 );
					if( !direction && fabsf( is[ i ] - was[ i ] ) > 0.02f * std::max( 1.0f, fabsf( was[ i ] ) ) )
						++jumps;
				}
				const Real long1 = sqrtf( was[ 3 ] * was[ 3 ] + was[ 4 ] * was[ 4 ] + was[ 5 ] * was[ 5 ] );
				const Real long2 = sqrtf( is[ 3 ] * is[ 3 ] + is[ 4 ] * is[ 4 ] + is[ 5 ] * is[ 5 ] );
				if( was[ 3 ] * is[ 3 ] + was[ 4 ] * is[ 4 ] + was[ 5 ] * is[ 5 ] < 0.999f * long1 * long2 )
					++jumps;
				before = now;
			}
			CHECK_EQ( jumps, 0 );
		}
	// the four hours in their order, and the day begins again where it ended
	for( Int hour = 0; hour <= STAGE_HOURS; ++hour )
		CHECK_EQ( UnitStage_moment( STAGE_DESERT, STAGE_CLEAR, hour * ( STAGE_HOUR_HOLDS + STAGE_HOUR_CROSSES ) + 1.0 ).hour, hour % STAGE_HOURS );
}
