/*
test_traffic.cpp - checks of the average traffic
Copyright (C) 2026 Alibek Omarov

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/
#include <math.h>
#include "traffic.h"

#define MINUTE 60

/*
========================
Near

========================
*/
static bool Near( double value, double expected )
{
	return fabs( value - expected ) <= expected * 0.02 + 0.5;
}

/*
========================
Feed

sends a sample every period seconds until the given second, returns the counter
========================
*/
static uint64_t Feed( Traffic &traffic, int from, int to, int period, int rate, uint64_t total )
{
	for( int time = from + period; time <= to; time += period )
	{
		total += (uint64_t)rate * period;
		traffic.update((int64_t)time * 1000, true, total );
	}

	return total;
}

/*
========================
Test_Steady

========================
*/
static int Test_Steady()
{
	Traffic traffic;

	if( traffic.average( MINUTE * 1000 ) != 0.0 )
		return 1;

	traffic.update( 0, true, 5000 );
	if( traffic.average( MINUTE * 1000 ) != 0.0 )
		return 2;

	// less is known than was asked for
	Feed( traffic, 0, 30, 1, 1000, 5000 );
	if( !Near( traffic.average( MINUTE * 1000 ), 1000 ))
		return 3;

	if( !Near( traffic.average( TRAFFIC_SPAN_MS ), 1000 ))
		return 4;

	Feed( traffic, 30, 30 * MINUTE, 1, 1000, 5000 + 30 * 1000 );
	if( !Near( traffic.average( MINUTE * 1000 ), 1000 ))
		return 5;

	if( !Near( traffic.average( TRAFFIC_SPAN_MS ), 1000 ))
		return 6;

	return 0;
}

/*
========================
Test_Burst

========================
*/
static int Test_Burst()
{
	Traffic traffic;

	traffic.update( 0, true, 0 );

	uint64_t total = Feed( traffic, 0, 20 * MINUTE, 1, 0, 0 );

	if( traffic.average( MINUTE * 1000 ) != 0.0 )
		return 1;

	if( traffic.average( TRAFFIC_SPAN_MS ) != 0.0 )
		return 2;

	total = Feed( traffic, 20 * MINUTE, 21 * MINUTE, 1, 6000, total );
	if( !Near( traffic.average( MINUTE * 1000 ), 6000 ))
		return 3;

	if( !Near( traffic.average( TRAFFIC_SPAN_MS ), 600 ))
		return 4;

	// the burst leaves the short window first
	total = Feed( traffic, 21 * MINUTE, 23 * MINUTE, 1, 0, total );
	if( traffic.average( MINUTE * 1000 ) != 0.0 )
		return 5;

	if( !Near( traffic.average( TRAFFIC_SPAN_MS ), 600 ))
		return 6;

	Feed( traffic, 23 * MINUTE, 32 * MINUTE, 1, 0, total );
	if( traffic.average( TRAFFIC_SPAN_MS ) != 0.0 )
		return 7;

	return 0;
}

/*
========================
Test_Sparse

the daemon samples every few minutes while nobody asks for the state
========================
*/
static int Test_Sparse()
{
	Traffic traffic;

	traffic.update( 0, true, 0 );

	uint64_t total = Feed( traffic, 0, 30 * MINUTE, 150, 400, 0 );

	if( !Near( traffic.average( MINUTE * 1000 ), 400 ))
		return 1;

	if( !Near( traffic.average( TRAFFIC_SPAN_MS ), 400 ))
		return 2;

	// the app is opened and asks every second
	Feed( traffic, 30 * MINUTE, 32 * MINUTE, 1, 4000, total );
	if( !Near( traffic.average( MINUTE * 1000 ), 4000 ))
		return 3;

	// measured from the last sample that is older than the span, 12 minutes back here
	if( !Near( traffic.average( TRAFFIC_SPAN_MS ), ( 400.0 * 10 + 4000.0 * 2 ) / 12 ))
		return 4;

	return 0;
}

/*
========================
Test_Counters

========================
*/
static int Test_Counters()
{
	Traffic traffic;

	traffic.update( 0, true, 0 );

	uint64_t total = Feed( traffic, 0, 5 * MINUTE, 1, 1000, 0 );

	// the interface was created again
	traffic.update(( 5 * MINUTE + 1 ) * 1000, true, 100 );
	if( traffic.average( MINUTE * 1000 ) != 0.0 )
		return 1;

	Feed( traffic, 5 * MINUTE + 1, 6 * MINUTE, 1, 200, 100 );
	if( !Near( traffic.average( TRAFFIC_SPAN_MS ), 200 ))
		return 2;

	traffic.update(( 6 * MINUTE + 1 ) * 1000, false, 0 );
	if( traffic.average( MINUTE * 1000 ) != 0.0 )
		return 3;

	traffic.update(( 6 * MINUTE + 2 ) * 1000, true, total );
	Feed( traffic, 6 * MINUTE + 2, 7 * MINUTE, 1, 300, total );
	if( !Near( traffic.average( TRAFFIC_SPAN_MS ), 300 ))
		return 4;

	traffic.reset();
	if( traffic.average( TRAFFIC_SPAN_MS ) != 0.0 )
		return 5;

	return 0;
}

/*
========================
main

the exit code is the number of the failed check, with 32 added for every test that passed before it
========================
*/
int main()
{
	int ret = Test_Steady();

	if( ret )
		return ret;

	ret = Test_Burst();

	if( ret )
		return ret + 32;

	ret = Test_Sparse();

	if( ret )
		return ret + 64;

	ret = Test_Counters();

	if( ret )
		return ret + 96;

	return 0;
}
