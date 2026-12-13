/*
traffic.h - average traffic over the last minutes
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
#ifndef TRAFFIC_H
#define TRAFFIC_H

#include <stdint.h>
#include <deque>

// the longest time an average can be asked for
#define TRAFFIC_SPAN_MS ( 10 * 60 * 1000 )

class Traffic
{
public:
	void reset();

	// time is in milliseconds, total is what the counters add up to, valid is false if they couldn't be read
	void update( int64_t time, bool valid, uint64_t total );

	// bytes per second over the last window milliseconds, or over as much of them as is known
	double average( int64_t window ) const;

private:
	struct Point
	{
		int64_t time;
		uint64_t total;
	};

	std::deque<Point> m_points;
	Point m_last = { 0, 0 };
	bool m_valid = false;
};

#endif // TRAFFIC_H
