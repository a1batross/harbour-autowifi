/*
waketimer.cpp - single shot timer that wakes the device from suspend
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
#include <QTimer>
#include "waketimer.h"

#if HAVE_KEEPALIVE
#include <backgroundactivity.h>

// lets dsme line the wakeup up with the ones other processes asked for
#define WAKEUP_SLACK_DIVISOR 8
#define WAKEUP_SLACK_MIN     12
#endif

/*
========================
WakeTimer::WakeTimer

========================
*/
WakeTimer::WakeTimer( QObject *parent ) : QObject( parent )
{
#if HAVE_KEEPALIVE
	m_activity = new BackgroundActivity( this );
	connect( m_activity, &BackgroundActivity::running, this, &WakeTimer::wakeup );
#else
	m_timer = new QTimer( this );
	m_timer->setSingleShot( true );
	connect( m_timer, &QTimer::timeout, this, &WakeTimer::wakeup );
#endif
}

/*
========================
WakeTimer::start

========================
*/
void WakeTimer::start( int seconds )
{
#if HAVE_KEEPALIVE
	// wait() doesn't reprogram a wakeup that is already set
	if( m_activity->isWaiting( ))
		m_activity->stop();

	m_activity->wait( seconds, seconds + qMax( seconds / WAKEUP_SLACK_DIVISOR, WAKEUP_SLACK_MIN ));
#else
	m_timer->start( seconds * 1000 );
#endif
}

/*
========================
WakeTimer::stop

========================
*/
void WakeTimer::stop()
{
#if HAVE_KEEPALIVE
	m_activity->stop();
#else
	m_timer->stop();
#endif
}

/*
========================
WakeTimer::hold

========================
*/
void WakeTimer::hold()
{
#if HAVE_KEEPALIVE
	m_holding = true;
	m_activity->run();
	m_holding = false;
#else
	m_timer->stop();
#endif
}

/*
========================
WakeTimer::wakeup

========================
*/
void WakeTimer::wakeup()
{
#if HAVE_KEEPALIVE
	// running() also comes from hold()
	if( m_holding )
		return;
#endif

	emit timeout();
}
