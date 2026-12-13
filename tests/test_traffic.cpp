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
#include <stdio.h>
#include <math.h>
#include "traffic.h"

#define MINUTE 60

#define CHECK( cond ) Check( cond, #cond, __func__, __LINE__ )

static int s_failures;

/*
========================
Check

========================
*/
static void Check( bool passed, const char *expr, const char *func, int line )
{
	if( passed )
		return;

	s_failures++;
	printf( "FAILED %s:%d: %s\n", func, line, expr );
}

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
static void Test_Steady()
{
	Traffic traffic;

	CHECK( traffic.average( MINUTE * 1000 ) == 0.0 );

	traffic.update( 0, true, 5000 );
	CHECK( traffic.average( MINUTE * 1000 ) == 0.0 );

	// less is known than was asked for
	Feed( traffic, 0, 30, 1, 1000, 5000 );
	CHECK( Near( traffic.average( MINUTE * 1000 ), 1000 ));
	CHECK( Near( traffic.average( TRAFFIC_SPAN_MS ), 1000 ));

	Feed( traffic, 30, 30 * MINUTE, 1, 1000, 5000 + 30 * 1000 );
	CHECK( Near( traffic.average( MINUTE * 1000 ), 1000 ));
	CHECK( Near( traffic.average( TRAFFIC_SPAN_MS ), 1000 ));
}

/*
========================
Test_Burst

========================
*/
static void Test_Burst()
{
	Traffic traffic;

	traffic.update( 0, true, 0 );

	uint64_t total = Feed( traffic, 0, 20 * MINUTE, 1, 0, 0 );

	CHECK( traffic.average( MINUTE * 1000 ) == 0.0 );
	CHECK( traffic.average( TRAFFIC_SPAN_MS ) == 0.0 );

	total = Feed( traffic, 20 * MINUTE, 21 * MINUTE, 1, 6000, total );
	CHECK( Near( traffic.average( MINUTE * 1000 ), 6000 ));
	CHECK( Near( traffic.average( TRAFFIC_SPAN_MS ), 600 ));

	// the burst leaves the short window first
	total = Feed( traffic, 21 * MINUTE, 23 * MINUTE, 1, 0, total );
	CHECK( traffic.average( MINUTE * 1000 ) == 0.0 );
	CHECK( Near( traffic.average( TRAFFIC_SPAN_MS ), 600 ));

	Feed( traffic, 23 * MINUTE, 32 * MINUTE, 1, 0, total );
	CHECK( traffic.average( TRAFFIC_SPAN_MS ) == 0.0 );
}

/*
========================
Test_Sparse

the daemon samples every few minutes while nobody asks for the state
========================
*/
static void Test_Sparse()
{
	Traffic traffic;

	traffic.update( 0, true, 0 );

	uint64_t total = Feed( traffic, 0, 30 * MINUTE, 150, 400, 0 );

	CHECK( Near( traffic.average( MINUTE * 1000 ), 400 ));
	CHECK( Near( traffic.average( TRAFFIC_SPAN_MS ), 400 ));

	// the app is opened and asks every second
	Feed( traffic, 30 * MINUTE, 32 * MINUTE, 1, 4000, total );
	CHECK( Near( traffic.average( MINUTE * 1000 ), 4000 ));

	// measured from the last sample that is older than the span, 12 minutes back here
	CHECK( Near( traffic.average( TRAFFIC_SPAN_MS ), ( 400.0 * 10 + 4000.0 * 2 ) / 12 ));
}

/*
========================
Test_Counters

========================
*/
static void Test_Counters()
{
	Traffic traffic;

	traffic.update( 0, true, 0 );

	uint64_t total = Feed( traffic, 0, 5 * MINUTE, 1, 1000, 0 );

	// the interface was created again
	traffic.update(( 5 * MINUTE + 1 ) * 1000, true, 100 );
	CHECK( traffic.average( MINUTE * 1000 ) == 0.0 );

	Feed( traffic, 5 * MINUTE + 1, 6 * MINUTE, 1, 200, 100 );
	CHECK( Near( traffic.average( TRAFFIC_SPAN_MS ), 200 ));

	traffic.update(( 6 * MINUTE + 1 ) * 1000, false, 0 );
	CHECK( traffic.average( MINUTE * 1000 ) == 0.0 );

	traffic.update(( 6 * MINUTE + 2 ) * 1000, true, total );
	Feed( traffic, 6 * MINUTE + 2, 7 * MINUTE, 1, 300, total );
	CHECK( Near( traffic.average( TRAFFIC_SPAN_MS ), 300 ));

	traffic.reset();
	CHECK( traffic.average( TRAFFIC_SPAN_MS ) == 0.0 );
}

int main()
{
	Test_Steady();
	Test_Burst();
	Test_Sparse();
	Test_Counters();

	if( s_failures )
		printf( "%d checks failed\n", s_failures );

	return s_failures ? 1 : 0;
}
