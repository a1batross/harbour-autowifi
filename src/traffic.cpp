/*
traffic.cpp - average traffic over the last minutes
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
#include "traffic.h"

// points that are closer to each other than this aren't worth remembering
#define POINT_STEP_MS 5000

/*
========================
Traffic::reset

========================
*/
void Traffic::reset()
{
	m_points.clear();
	m_valid = false;
}

/*
========================
Traffic::update

========================
*/
void Traffic::update( int64_t time, bool valid, uint64_t total )
{
	// counters that were lost or started over say nothing about the traffic before them
	if( !valid || ( m_valid && total < m_last.total ))
		reset();

	if( !valid )
		return;

	const Point point = { time, total };

	if( m_points.empty() || time - m_points.back().time >= POINT_STEP_MS )
		m_points.push_back( point );

	// one point older than the span stays, the whole span is measured from it
	while( m_points.size() > 1 && m_points[1].time <= time - TRAFFIC_SPAN_MS )
		m_points.pop_front();

	m_last = point;
	m_valid = true;
}

/*
========================
Traffic::average

========================
*/
double Traffic::average( int64_t window ) const
{
	if( !m_valid || m_points.empty( ))
		return 0.0;

	// the newest point that is a whole window old, the oldest one if there is none yet
	size_t start = 0;

	for( size_t i = 1; i < m_points.size() && m_points[i].time <= m_last.time - window; i++ )
		start = i;

	const Point &from = m_points[start];

	if( m_last.time <= from.time )
		return 0.0;

	return ( m_last.total - from.total ) * 1000.0 / ( m_last.time - from.time );
}
