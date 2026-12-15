/*
test_policy.cpp - hotspot scenarios for the policy rules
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
#include <functional>
#include <vector>
#include "policy.h"

#define HOUR 3600
#define NEVER -1

static const PolicyConfig s_config = { true, true, 10 * 60, true, 30 * 60, 2000 };

struct Result
{
	int time; // the second the hotspot was turned off at, or NEVER
	PolicyVerdict verdict;
};

// fills in what the daemon would read at the given second
typedef std::function<void( int time, PolicySample &sample )> Feed;

/*
========================
Simulate

samples when the policy asks to and at the given seconds, where the daemon would get a signal
========================
*/
static Result Simulate( const PolicyConfig &config, int duration, const Feed &feed, std::vector<int> events = { } )
{
	Policy policy;
	PolicySample sample = { 0, -1, false, 0, 0 };

	policy.start( 0 );

	const int64_t end = (int64_t)duration * 1000;

	while( sample.time <= end )
	{
		feed((int)( sample.time / 1000 ), sample );
		policy.update( config, sample );

		const PolicyVerdict verdict = policy.verdict( config );

		if( verdict != POLICY_KEEP )
			return { (int)( sample.time / 1000 ), verdict };

		int64_t next = policy.nextUpdate( config );

		// no timer, the daemon only hears from signals
		if( next < 0 )
			next = end + 1;

		for( int event : events )
		{
			const int64_t at = (int64_t)event * 1000;

			if( at > sample.time )
				next = std::min( next, at - sample.time );
		}

		sample.time += next;
	}

	return { NEVER, POLICY_KEEP };
}

/*
========================
Traffic

steady stream that stops at the given second, a quarter of it is received
========================
*/
static void Traffic( PolicySample &sample, int time, int rate, int stop )
{
	const uint64_t total = (uint64_t)rate * std::min( time, stop );

	sample.counters = true;
	sample.rx = total / 4;
	sample.tx = total - sample.rx;
}

/*
========================
Test_Empty

========================
*/
static int Test_Empty()
{
	PolicyConfig config = s_config;

	Result r = Simulate( config, 4 * HOUR, []( int time, PolicySample &sample )
	{
		sample.clients = 0;
		Traffic( sample, time, 0, 0 );
	});
	if( r.time != config.emptyTimeout || r.verdict != POLICY_OFF_EMPTY )
		return 1;

	// connman alone is enough
	r = Simulate( config, 4 * HOUR, []( int, PolicySample &sample )
	{
		sample.clients = 0;
	});
	if( r.time != config.emptyTimeout || r.verdict != POLICY_OFF_EMPTY )
		return 2;

	// so are the counters alone
	r = Simulate( config, 4 * HOUR, []( int time, PolicySample &sample )
	{
		Traffic( sample, time, 0, 0 );
	});
	if( r.time != config.emptyTimeout || r.verdict != POLICY_OFF_EMPTY )
		return 3;

	// no information at all
	r = Simulate( config, 4 * HOUR, []( int, PolicySample & ) { } );
	if( r.time != NEVER )
		return 4;

	return 0;
}

/*
========================
Test_ClientLeaves

========================
*/
static int Test_ClientLeaves()
{
	PolicyConfig config = s_config;
	const int left = 1000;

	Result r = Simulate( config, 4 * HOUR, [left]( int time, PolicySample &sample )
	{
		sample.clients = time < left ? 1 : 0;
		Traffic( sample, time, 100000, left );
	}, { left } );
	if( r.time != left + config.emptyTimeout || r.verdict != POLICY_OFF_EMPTY )
		return 1;

	// comes back in time
	r = Simulate( config, 4 * HOUR, [left]( int time, PolicySample &sample )
	{
		sample.clients = ( time < left || time >= left + 500 ) ? 1 : 0;
		Traffic( sample, time, 100000, 4 * HOUR );
	}, { left, left + 500 } );
	if( r.time != NEVER )
		return 2;

	// was idle for 6 minutes before leaving, they count
	r = Simulate( config, 4 * HOUR, []( int time, PolicySample &sample )
	{
		sample.clients = time < 360 ? 1 : 0;
		Traffic( sample, time, 100, 360 );
	}, { 360 } );
	if( r.time != config.emptyTimeout || r.verdict != POLICY_OFF_EMPTY )
		return 3;

	// was idle for longer than the timeout
	r = Simulate( config, 4 * HOUR, [left]( int time, PolicySample &sample )
	{
		sample.clients = time < left ? 1 : 0;
		Traffic( sample, time, 100, left );
	}, { left } );
	if( r.time != left || r.verdict != POLICY_OFF_EMPTY )
		return 4;

	// traffic isn't looked at, so nobody is idle
	config.idleEnabled = false;
	r = Simulate( config, 4 * HOUR, [left]( int time, PolicySample &sample )
	{
		sample.clients = time < left ? 1 : 0;
		Traffic( sample, time, 100, left );
	}, { left } );
	if( r.time != left + config.emptyTimeout || r.verdict != POLICY_OFF_EMPTY )
		return 5;

	return 0;
}

/*
========================
Test_StaleClients

connman says nobody is connected, the counters disagree
========================
*/
static int Test_StaleClients()
{
	PolicyConfig config = s_config;

	Result r = Simulate( config, 4 * HOUR, []( int time, PolicySample &sample )
	{
		sample.clients = 0;
		Traffic( sample, time, 100000, 4 * HOUR );
	});
	if( r.time != NEVER )
		return 1;

	r = Simulate( config, 4 * HOUR, []( int time, PolicySample &sample )
	{
		sample.clients = 0;
		Traffic( sample, time, 100, 4 * HOUR );
	});
	if( r.time != config.idleTimeout || r.verdict != POLICY_OFF_IDLE )
		return 2;

	// connman doesn't track clients at all
	r = Simulate( config, 4 * HOUR, []( int time, PolicySample &sample )
	{
		Traffic( sample, time, 100, 4 * HOUR );
	});
	if( r.time != config.idleTimeout || r.verdict != POLICY_OFF_IDLE )
		return 3;

	return 0;
}

/*
========================
Test_Idle

========================
*/
static int Test_Idle()
{
	PolicyConfig config = s_config;

	Result r = Simulate( config, 4 * HOUR, [&config]( int time, PolicySample &sample )
	{
		sample.clients = 1;
		Traffic( sample, time, config.idleRate - 1, 4 * HOUR );
	});
	if( r.time != config.idleTimeout || r.verdict != POLICY_OFF_IDLE )
		return 1;

	r = Simulate( config, 4 * HOUR, [&config]( int time, PolicySample &sample )
	{
		sample.clients = 1;
		Traffic( sample, time, config.idleRate, 4 * HOUR );
	});
	if( r.time != NEVER )
		return 2;

	// the countdown starts within a sample period from the moment heavy traffic stops
	const int stop = 3050;
	const int period = config.emptyTimeout / 4;

	r = Simulate( config, 4 * HOUR, [stop]( int time, PolicySample &sample )
	{
		sample.clients = 1;
		Traffic( sample, time, 50000, stop );
	});
	if( r.time <= stop + config.idleTimeout - period || r.time > stop + config.idleTimeout + period )
		return 3;

	if( r.verdict != POLICY_OFF_IDLE )
		return 4;

	// traffic can't be measured
	r = Simulate( config, 4 * HOUR, []( int, PolicySample &sample )
	{
		sample.clients = 1;
	});
	if( r.time != NEVER )
		return 5;

	return 0;
}

/*
========================
Test_RulesTogether

========================
*/
static int Test_RulesTogether()
{
	PolicyConfig config = s_config;

	config.emptyTimeout = 1800;
	config.idleTimeout = 600;

	// nobody is connected, so the shorter idle timeout must not cut the wait
	Result r = Simulate( config, 4 * HOUR, []( int time, PolicySample &sample )
	{
		sample.clients = 0;
		Traffic( sample, time, 0, 0 );
	});
	if( r.time != config.emptyTimeout || r.verdict != POLICY_OFF_EMPTY )
		return 1;

	r = Simulate( config, 4 * HOUR, []( int time, PolicySample &sample )
	{
		sample.clients = 1;
		Traffic( sample, time, 100, 4 * HOUR );
	});
	if( r.time != config.idleTimeout || r.verdict != POLICY_OFF_IDLE )
		return 2;

	config.emptyEnabled = false;
	r = Simulate( config, 4 * HOUR, []( int time, PolicySample &sample )
	{
		sample.clients = 0;
		Traffic( sample, time, 0, 0 );
	});
	if( r.time != config.idleTimeout || r.verdict != POLICY_OFF_IDLE )
		return 3;

	config.idleEnabled = false;
	r = Simulate( config, 4 * HOUR, []( int time, PolicySample &sample )
	{
		sample.clients = 0;
		Traffic( sample, time, 0, 0 );
	});
	if( r.time != NEVER )
		return 4;

	config = s_config;
	config.enabled = false;
	r = Simulate( config, 4 * HOUR, []( int time, PolicySample &sample )
	{
		sample.clients = 0;
		Traffic( sample, time, 0, 0 );
	});
	if( r.time != NEVER )
		return 5;

	return 0;
}

/*
========================
Test_CounterReset

========================
*/
static int Test_CounterReset()
{
	PolicyConfig config = s_config;
	const int reset = 1000;

	// the interface was created again, the counters start from zero
	Result r = Simulate( config, 4 * HOUR, [reset]( int time, PolicySample &sample )
	{
		sample.clients = 1;
		Traffic( sample, time < reset ? time : time - reset, 100, 4 * HOUR );
	}, { reset } );
	if( r.time != reset + config.idleTimeout || r.verdict != POLICY_OFF_IDLE )
		return 1;

	Policy policy;

	policy.start( 0 );
	policy.update( config, { 0, 1, true, 500000, 500000 } );
	policy.update( config, { 10000, 1, true, 100, 100 } );
	if( policy.rate() != 0.0 )
		return 2;

	if( policy.verdict( config ) != POLICY_KEEP )
		return 3;

	return 0;
}

/*
========================
Test_Reporting

========================
*/
static int Test_Reporting()
{
	PolicyConfig config = s_config;
	Policy policy;

	policy.start( 0 );
	policy.update( config, { 0, 0, true, 0, 0 } );
	if( policy.emptyLeft( config ) != config.emptyTimeout )
		return 1;

	if( policy.idleLeft( config ) != -1 )
		return 2;

	if( policy.nextUpdate( config ) != config.emptyTimeout * 1000 / 4 )
		return 3;

	policy.update( config, { 10000, 1, true, 4000, 6000 } );
	if( policy.rate() != 1000.0 )
		return 4;

	if( policy.emptyLeft( config ) != -1 )
		return 5;

	if( policy.idleLeft( config ) != config.idleTimeout - 10 )
		return 6;

	// the deadline is closer than a sample period
	policy.update( config, { ( config.idleTimeout - 20 ) * 1000, 1, true, 4000, 6000 } );
	if( policy.nextUpdate( config ) != 20000 )
		return 7;

	config.emptyEnabled = false;
	config.idleEnabled = false;
	if( policy.nextUpdate( config ) != -1 )
		return 8;

	if( policy.emptyLeft( config ) != -1 )
		return 9;

	if( policy.idleLeft( config ) != -1 )
		return 10;

	// nothing to judge by
	config = s_config;
	policy.start( 0 );
	policy.update( config, { 0, -1, false, 0, 0 } );
	if( policy.emptyLeft( config ) != -1 )
		return 11;

	if( policy.idleLeft( config ) != -1 )
		return 12;

	// never a busy loop, whatever the timeouts are
	config = s_config;
	config.emptyTimeout = 0;
	config.idleTimeout = 0;
	policy.start( 0 );
	policy.update( config, { 0, 1, true, 0, 0 } );
	if( policy.nextUpdate( config ) < 1000 )
		return 13;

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
	int ret = Test_Empty();

	if( ret )
		return ret;

	ret = Test_ClientLeaves();

	if( ret )
		return ret + 32;

	ret = Test_StaleClients();

	if( ret )
		return ret + 64;

	ret = Test_Idle();

	if( ret )
		return ret + 96;

	ret = Test_RulesTogether();

	if( ret )
		return ret + 128;

	ret = Test_CounterReset();

	if( ret )
		return ret + 160;

	ret = Test_Reporting();

	if( ret )
		return ret + 192;

	return 0;
}
