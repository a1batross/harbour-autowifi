/*
waketimer.h - single shot timer that wakes the device from suspend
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
#ifndef WAKETIMER_H
#define WAKETIMER_H

#include <QObject>

class BackgroundActivity;
class QTimer;

// without libkeepalive it's a plain timer that doesn't count while the device is suspended
class WakeTimer : public QObject
{
	Q_OBJECT

public:
	explicit WakeTimer( QObject *parent = nullptr );

	// the device stays awake after timeout() until one of these is called
	void start( int seconds );
	void stop();

	// keeps the device awake until the next start() or stop()
	void hold();

signals:
	void timeout();

private slots:
	void wakeup();

private:
#if HAVE_KEEPALIVE
	BackgroundActivity *m_activity;
	bool m_holding = false;
#else
	QTimer *m_timer;
#endif
};

#endif // WAKETIMER_H
