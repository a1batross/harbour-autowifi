/*
daemon.cpp - turns the hotspot off when the policy says so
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
#include <time.h>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QFile>
#include <QSettings>
#include <QTimer>
#include "connman.h"
#include "daemon.h"
#include "waketimer.h"

#define DAEMON_SERVICE "gay.fwgs.autowifi"
#define DAEMON_PATH    "/gay/fwgs/autowifi"

#define CONNECTIOND_SERVICE "com.jolla.Connectiond"
#define CONNECTIOND_PATH    "/Connectiond"

#define NOTIFY_SERVICE "org.freedesktop.Notifications"
#define NOTIFY_PATH    "/org/freedesktop/Notifications"

// connman's tethering bridge, everything between the clients and the internet goes through it
#define DEFAULT_INTERFACE "tether"

#define STOP_GRACE_MS 10000 // how long the device is kept awake for the hotspot to go down
#define STOP_RETRY_MS 60000

struct Option
{
	const char *name;
	bool flag;
	int value;
	int min;
	int max;
};

static const Option s_options[] =
{
	{ "enabled", true, 1, 0, 0 },
	{ "emptyEnabled", true, 1, 0, 0 },
	{ "emptyTimeout", false, 10 * 60, 1, 24 * 60 * 60 },
	{ "idleEnabled", true, 1, 0, 0 },
	{ "idleTimeout", false, 30 * 60, 1, 24 * 60 * 60 },
	{ "idleRate", false, 2000, 1, 100 * 1000 * 1000 },
	{ "keepWifi", true, 0, 0, 0 },
	{ "notify", true, 1, 0, 0 },
};

/*
========================
BootTime

unlike the monotonic clock, keeps counting while the device is suspended
========================
*/
static qint64 BootTime()
{
	struct timespec ts;

	clock_gettime( CLOCK_BOOTTIME, &ts );
	return (qint64)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/*
========================
OptionValue

========================
*/
static QVariant OptionValue( const Option &option, const QVariant &value )
{
	if( option.flag )
		return value.toBool();

	return qBound( option.min, value.toInt(), option.max );
}

/*
========================
ReadCounter

========================
*/
static bool ReadCounter( const QString &interface, const char *name, uint64_t *value )
{
	QFile file( QString( "/sys/class/net/%1/statistics/%2" ).arg( interface, name ));

	if( !file.open( QIODevice::ReadOnly ))
		return false;

	bool ok;

	*value = file.readAll().trimmed().toULongLong( &ok );
	return ok;
}

/*
========================
Notify

========================
*/
static void Notify( const QString &summary, const QString &body )
{
	QDBusMessage call = QDBusMessage::createMethodCall( NOTIFY_SERVICE, NOTIFY_PATH, NOTIFY_SERVICE, "Notify" );

	// https://specifications.freedesktop.org/notification/latest/protocol.html#command-notify
	call << QString( "AutoWifi" ) << 0u << QString( "harbour-autowifi" ) << summary << body << QStringList() << QVariantMap() << -1;
	QDBusConnection::sessionBus().send( call );
}

/*
========================
Daemon::Daemon

========================
*/
Daemon::Daemon( QObject *parent ) : QObject( parent )
{
	QSettings settings;

	for( const Option &option : s_options )
		m_config[option.name] = OptionValue( option, settings.value( option.name, option.value ));

	m_interface = settings.value( "interface", DEFAULT_INTERFACE ).toString();

	if( m_interface.isEmpty() || m_interface.startsWith( '.' ) || m_interface.contains( '/' ))
	{
		qWarning( "bad interface name in the settings, using %s", DEFAULT_INTERFACE );
		m_interface = DEFAULT_INTERFACE;
	}

	applyConfig();

	m_timer = new WakeTimer( this );
	m_connman = new Connman( this );

	connect( m_timer, &WakeTimer::timeout, this, &Daemon::update );
	connect( m_connman, &Connman::tetheringChanged, this, &Daemon::tetheringChanged );
	connect( m_connman, &Connman::clientsChanged, this, &Daemon::clientsChanged );
}

/*
========================
Daemon::registerService

========================
*/
bool Daemon::registerService()
{
	QDBusConnection bus = QDBusConnection::sessionBus();

	if( !bus.registerObject( DAEMON_PATH, this, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals ) || !bus.registerService( DAEMON_SERVICE ))
	{
		qCritical( "can't register %s: %s", DAEMON_SERVICE, qPrintable( bus.lastError().message( )));
		return false;
	}

	return true;
}

/*
========================
Daemon::setConfig

========================
*/
void Daemon::setConfig( const QVariantMap &config )
{
	QSettings settings;
	bool changed = false;

	for( const Option &option : s_options )
	{
		if( !config.contains( option.name ))
			continue;

		const QVariant value = OptionValue( option, config.value( option.name ));

		if( m_config.value( option.name ) == value )
			continue;

		m_config[option.name] = value;
		settings.setValue( option.name, value );
		changed = true;
	}

	if( !changed )
		return;

	applyConfig();
	emit configChanged( m_config );

	// the settings were just chosen, so the hotspot gets full timeouts under them
	if( m_connman->tethering( ))
		m_policy.start( BootTime( ));

	update();
	emit stateChanged( state( ));
}

/*
========================
Daemon::getState

========================
*/
QVariantMap Daemon::getState()
{
	update();
	return state();
}

/*
========================
Daemon::update

========================
*/
void Daemon::update()
{
	if( !m_connman->tethering( ))
	{
		m_timer->stop();
		return;
	}

	PolicySample sample = { BootTime(), m_connman->clients(), false, 0, 0 };

	sample.counters = ReadCounter( m_interface, "rx_bytes", &sample.rx ) && ReadCounter( m_interface, "tx_bytes", &sample.tx );
	m_policy.update( m_policyConfig, sample );

	const PolicyVerdict verdict = m_policy.verdict( m_policyConfig );
	qint64 next = m_policy.nextUpdate( m_policyConfig );

	if( verdict != POLICY_KEEP )
	{
		const qint64 waited = m_stopTime ? sample.time - m_stopTime : STOP_RETRY_MS;

		if( waited >= STOP_RETRY_MS )
		{
			stopTethering( verdict );
			return;
		}

		// the timer is on hold for the previous attempt
		if( waited < STOP_GRACE_MS )
			return;

		next = STOP_RETRY_MS - waited;
	}

	if( next < 0 )
		m_timer->stop();
	else
		m_timer->start((int)(( next + 999 ) / 1000 ));
}

/*
========================
Daemon::tetheringChanged

========================
*/
void Daemon::tetheringChanged()
{
	if( m_connman->tethering( ))
	{
		qInfo( "the hotspot is on" );
		m_policy.start( BootTime( ));
	}
	else if( m_stopTime )
	{
		const bool empty = m_stopVerdict == POLICY_OFF_EMPTY;

		m_lastReason = empty ? "empty" : "idle";
		m_lastTime = QDateTime::currentMSecsSinceEpoch();

		if( m_config.value( "notify" ).toBool( ))
			Notify( "Hotspot turned off", empty ? "No devices were connected" : "Connected devices were idle" );
	}

	m_stopTime = 0;
	update();
	emit stateChanged( state( ));
}

/*
========================
Daemon::clientsChanged

========================
*/
void Daemon::clientsChanged()
{
	update();
	emit stateChanged( state( ));
}

/*
========================
Daemon::applyConfig

========================
*/
void Daemon::applyConfig()
{
	m_policyConfig.enabled = m_config.value( "enabled" ).toBool();
	m_policyConfig.emptyEnabled = m_config.value( "emptyEnabled" ).toBool();
	m_policyConfig.emptyTimeout = m_config.value( "emptyTimeout" ).toInt();
	m_policyConfig.idleEnabled = m_config.value( "idleEnabled" ).toBool();
	m_policyConfig.idleTimeout = m_config.value( "idleTimeout" ).toInt();
	m_policyConfig.idleRate = m_config.value( "idleRate" ).toInt();
}

/*
========================
Daemon::stopTethering

========================
*/
void Daemon::stopTethering( PolicyVerdict verdict )
{
	qInfo( "turning the hotspot off: %s", verdict == POLICY_OFF_EMPTY ? "no clients" : "clients are idle" );

	m_stopVerdict = verdict;
	m_stopTime = BootTime();

	QDBusMessage call = QDBusMessage::createMethodCall( CONNECTIOND_SERVICE, CONNECTIOND_PATH, CONNECTIOND_SERVICE, "stopTethering" );

	// the same call the settings app makes: wifi goes back to how it was before the hotspot, unless told to stay on
	call << QString( "wifi" ) << m_config.value( "keepWifi" ).toBool();

	QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher( QDBusConnection::sessionBus().asyncCall( call ), this );

	connect( watcher, &QDBusPendingCallWatcher::finished, this, []( QDBusPendingCallWatcher *done )
	{
		const QDBusPendingReply<> reply = *done;

		done->deleteLater();

		if( reply.isError( ))
			qWarning( "connectiond didn't turn the hotspot off: %s", qPrintable( reply.error().message( )));
	});

	// connectiond and connman can't finish if the device goes back to sleep right away
	m_timer->hold();
	QTimer::singleShot( STOP_GRACE_MS, this, SLOT( update( )));
}

/*
========================
Daemon::state

========================
*/
QVariantMap Daemon::state() const
{
	const bool tethering = m_connman->tethering();
	QVariantMap state;

	state["tethering"] = tethering;
	state["clients"] = tethering ? m_connman->clients() : 0;
	state["rate"] = tethering ? m_policy.rate() : 0.0;
	state["emptyLeft"] = tethering ? m_policy.emptyLeft( m_policyConfig ) : -1;
	state["idleLeft"] = tethering ? m_policy.idleLeft( m_policyConfig ) : -1;
	state["lastReason"] = m_lastReason;
	state["lastTime"] = (double)m_lastTime;
	return state;
}
