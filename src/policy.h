/*
policy.h - rules that decide when the hotspot isn't needed anymore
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
#ifndef POLICY_H
#define POLICY_H

#include <stdint.h>

struct PolicyConfig
{
	bool enabled;

	// nobody is connected for emptyTimeout seconds
	bool emptyEnabled;
	int emptyTimeout;

	// clients moved less than idleRate bytes per second on average for idleTimeout seconds
	bool idleEnabled;
	int idleTimeout;
	int idleRate;
};

struct PolicySample
{
	int64_t time; // milliseconds, must keep counting while the device is suspended
	int clients; // negative if unknown
	bool counters; // rx and tx are valid
	uint64_t rx;
	uint64_t tx;
};

enum PolicyVerdict
{
	POLICY_KEEP,
	POLICY_OFF_EMPTY,
	POLICY_OFF_IDLE,
};

class Policy
{
public:
	// restarts both countdowns
	void start( int64_t now );
	void update( const PolicyConfig &config, const PolicySample &sample );
	PolicyVerdict verdict( const PolicyConfig &config ) const;

	// milliseconds until the next sample is needed, negative if no rule is on
	int64_t nextUpdate( const PolicyConfig &config ) const;

	// seconds, negative if the rule isn't counting
	int emptyLeft( const PolicyConfig &config ) const;
	int idleLeft( const PolicyConfig &config ) const;

	// bytes per second between the last two samples
	double rate() const { return m_rate; }

private:
	int64_t m_time = 0;
	int m_clients = -1;
	bool m_counters = false;
	uint64_t m_rx = 0;
	uint64_t m_total = 0;
	double m_rate = 0.0;
	int64_t m_emptySince = 0;
	int64_t m_idleSince = 0;
	uint64_t m_idleBase = 0;
};

#endif // POLICY_H
