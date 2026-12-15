/*
policy.cpp - rules that decide when the hotspot isn't needed anymore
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
#include <algorithm>
#include "policy.h"

// traffic is sampled a few times per timeout, so a countdown restarts close to the moment the traffic was seen
#define SAMPLES_PER_TIMEOUT 4
#define MIN_SAMPLE_PERIOD   ((int64_t)30 * 1000 )
#define MAX_SAMPLE_PERIOD   ((int64_t)5 * 60 * 1000 )
#define MIN_UPDATE_DELAY    ((int64_t)1000 )

/*
========================
Milliseconds

========================
*/
static int64_t Milliseconds( int seconds )
{
	return (int64_t)seconds * 1000;
}

/*
========================
SecondsLeft

========================
*/
static int SecondsLeft( int timeout, int64_t elapsed )
{
	return (int)(( std::max<int64_t>( Milliseconds( timeout ) - elapsed, 0 ) + 999 ) / 1000 );
}

/*
========================
Policy::start

========================
*/
void Policy::start( int64_t now )
{
	*this = Policy();
	m_time = m_emptySince = m_idleSince = now;
}

/*
========================
Policy::update

========================
*/
void Policy::update( const PolicyConfig &config, const PolicySample &sample )
{
	const uint64_t total = sample.rx + sample.tx;
	const bool comparable = m_counters && sample.counters && sample.rx >= m_rx && total >= m_total;

	// received data means somebody is connected, even when connman reports no clients
	const bool received = m_counters && sample.counters && sample.rx != m_rx;

	// with no way to tell, the hotspot counts as used
	const bool blind = sample.clients < 0 && !sample.counters;

	if( sample.clients > 0 || received || blind )
		m_emptySince = sample.time;

	const uint64_t budget = (uint64_t)std::max( config.idleRate, 0 ) * (uint64_t)std::max( config.idleTimeout, 0 );

	if( !comparable || total - m_idleBase >= budget )
	{
		m_idleSince = sample.time;
		m_idleBase = total;
	}

	// the last client has left: the time it was idle for isn't waited for again
	if( config.idleEnabled && m_clients > 0 && sample.clients == 0 )
		m_emptySince = std::min( m_emptySince, m_idleSince );

	if( comparable && sample.time > m_time )
		m_rate = ( total - m_total ) * 1000.0 / ( sample.time - m_time );
	else
		m_rate = 0.0;

	m_time = sample.time;
	m_clients = sample.clients;
	m_counters = sample.counters;
	m_rx = sample.rx;
	m_total = total;
}

/*
========================
Policy::verdict

========================
*/
PolicyVerdict Policy::verdict( const PolicyConfig &config ) const
{
	if( !config.enabled )
		return POLICY_KEEP;

	const int64_t empty = m_time - m_emptySince;

	if( config.emptyEnabled && empty >= Milliseconds( config.emptyTimeout ))
		return POLICY_OFF_EMPTY;

	// while nobody is connected, the empty rule decides: it may be set to wait longer
	if( config.emptyEnabled && empty > 0 )
		return POLICY_KEEP;

	if( config.idleEnabled && m_counters && m_time - m_idleSince >= Milliseconds( config.idleTimeout ))
		return POLICY_OFF_IDLE;

	return POLICY_KEEP;
}

/*
========================
Policy::nextUpdate

========================
*/
int64_t Policy::nextUpdate( const PolicyConfig &config ) const
{
	if( !config.enabled || ( !config.emptyEnabled && !config.idleEnabled ))
		return -1;

	const int64_t empty = config.emptyEnabled ? Milliseconds( config.emptyTimeout ) : INT64_MAX;
	const int64_t idle = config.idleEnabled ? Milliseconds( config.idleTimeout ) : INT64_MAX;
	int64_t next = std::min( std::max( std::min( empty, idle ) / SAMPLES_PER_TIMEOUT, MIN_SAMPLE_PERIOD ), MAX_SAMPLE_PERIOD );

	if( config.emptyEnabled && empty > m_time - m_emptySince )
		next = std::min( next, empty - ( m_time - m_emptySince ));

	if( config.idleEnabled && idle > m_time - m_idleSince )
		next = std::min( next, idle - ( m_time - m_idleSince ));

	return std::max( next, MIN_UPDATE_DELAY );
}

/*
========================
Policy::emptyLeft

========================
*/
int Policy::emptyLeft( const PolicyConfig &config ) const
{
	if( !config.enabled || !config.emptyEnabled || m_clients > 0 )
		return -1;

	if( m_clients < 0 && !m_counters )
		return -1;

	return SecondsLeft( config.emptyTimeout, m_time - m_emptySince );
}

/*
========================
Policy::idleLeft

========================
*/
int Policy::idleLeft( const PolicyConfig &config ) const
{
	if( !config.enabled || !config.idleEnabled || !m_counters )
		return -1;

	if( config.emptyEnabled && m_clients == 0 )
		return -1;

	return SecondsLeft( config.idleTimeout, m_time - m_idleSince );
}
