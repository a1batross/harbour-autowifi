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
#include <QDBusServiceWatcher>
#include <QDateTime>
#include <QFile>
#include <QSettings>
#include <QStringList>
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

#define RATE_SHORT_MS ( 60 * 1000 )
#define RATE_LONG_MS  TRAFFIC_SPAN_MS

// in the test mode a minute of a timeout passes in a second
#define FAST_DIVISOR 60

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

// clients and rate are negative when the simulated hotspot doesn't report them
static const Option s_testOptions[] =
{
	{ "fast", true, 0, 0, 0 },
	{ "simulate", true, 0, 0, 0 },
	{ "tethering", true, 0, 0, 0 },
	{ "clients", false, 0, -1, 100 },
	{ "rate", false, 0, -1, 100 * 1000 * 1000 },
	{ "fail", true, 0, 0, 0 },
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
StopTethering

========================
*/
static void StopTethering( QObject *owner, bool keepWifi )
{
	QDBusMessage call = QDBusMessage::createMethodCall( CONNECTIOND_SERVICE, CONNECTIOND_PATH, CONNECTIOND_SERVICE, "stopTethering" );

	// the same call the settings app makes: wifi goes back to how it was before the hotspot, unless told to stay on
	call << QString( "wifi" ) << keepWifi;

	QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher( QDBusConnection::sessionBus().asyncCall( call ), owner );

	QObject::connect( watcher, &QDBusPendingCallWatcher::finished, owner, []( QDBusPendingCallWatcher *done )
	{
		const QDBusPendingReply<> reply = *done;

		done->deleteLater();

		if( reply.isError( ))
			qWarning( "connectiond didn't turn the hotspot off: %s", qPrintable( reply.error().message( )));
	});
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

	for( const Option &option : s_testOptions )
		m_test[option.name] = OptionValue( option, option.value );

	m_simTime = BootTime();
	applyConfig();

	m_timer = new WakeTimer( this );
	m_connman = new Connman( this );
	m_tester = new QDBusServiceWatcher( this );
	m_tester->setConnection( QDBusConnection::sessionBus( ));
	m_tester->setWatchMode( QDBusServiceWatcher::WatchForUnregistration );

	connect( m_timer, &WakeTimer::timeout, this, &Daemon::update );
	connect( m_connman, &Connman::tetheringChanged, this, &Daemon::tetheringChanged );
	connect( m_connman, &Connman::clientsChanged, this, &Daemon::clientsChanged );
	connect( m_tester, &QDBusServiceWatcher::serviceUnregistered, this, &Daemon::testerGone );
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
	if( tethering( ))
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
Daemon::setTest

========================
*/
void Daemon::setTest( const QVariantMap &test )
{
	applyTest( test );

	if( !simulated() && !m_test.value( "fast" ).toBool( ))
		m_tester->setWatchedServices( QStringList( ));
	else if( calledFromDBus( ))
		m_tester->setWatchedServices( QStringList( message().service( )));
}

/*
========================
Daemon::update

========================
*/
void Daemon::update()
{
	if( !tethering( ))
	{
		m_timer->stop();
		return;
	}

	const PolicySample current = sample();

	m_policy.update( m_policyConfig, current );
	m_traffic.update( current.time, current.counters, current.rx + current.tx );

	const PolicyVerdict verdict = m_policy.verdict( m_policyConfig );
	qint64 next = m_policy.nextUpdate( m_policyConfig );

	if( verdict != POLICY_KEEP )
	{
		const qint64 waited = m_stopTime ? current.time - m_stopTime : STOP_RETRY_MS;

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
	if( !simulated( ))
		hotspotChanged();
}

/*
========================
Daemon::clientsChanged

========================
*/
void Daemon::clientsChanged()
{
	if( simulated( ))
		return;

	update();
	emit stateChanged( state( ));
}

/*
========================
Daemon::testerGone

========================
*/
void Daemon::testerGone()
{
	QVariantMap defaults;

	for( const Option &option : s_testOptions )
		defaults[option.name] = OptionValue( option, option.value );

	qInfo( "the tester is gone, leaving the test mode" );
	m_tester->setWatchedServices( QStringList( ));
	applyTest( defaults );
}

/*
========================
Daemon::simulated

========================
*/
bool Daemon::simulated() const
{
	return m_test.value( "simulate" ).toBool();
}

/*
========================
Daemon::tethering

========================
*/
bool Daemon::tethering() const
{
	return simulated() ? m_test.value( "tethering" ).toBool() : m_connman->tethering();
}

/*
========================
Daemon::clients

========================
*/
int Daemon::clients() const
{
	return simulated() ? m_test.value( "clients" ).toInt() : m_connman->clients();
}

/*
========================
Daemon::advanceSimulation

========================
*/
void Daemon::advanceSimulation( qint64 now )
{
	const int rate = m_test.value( "rate" ).toInt();

	if( rate > 0 && now > m_simTime )
		m_simTraffic += (uint64_t)rate * (uint64_t)( now - m_simTime );

	m_simTime = now;
}

/*
========================
Daemon::sample

========================
*/
PolicySample Daemon::sample()
{
	PolicySample sample = { BootTime(), clients(), false, 0, 0 };

	if( !simulated( ))
	{
		sample.counters = ReadCounter( m_interface, "rx_bytes", &sample.rx ) && ReadCounter( m_interface, "tx_bytes", &sample.tx );
		return sample;
	}

	advanceSimulation( sample.time );

	const uint64_t bytes = m_simTraffic / 1000;

	sample.counters = m_test.value( "rate" ).toInt() >= 0;
	sample.tx = bytes / 2;
	sample.rx = bytes - sample.tx;
	return sample;
}

/*
========================
Daemon::applyConfig

========================
*/
void Daemon::applyConfig()
{
	const int divisor = m_test.value( "fast" ).toBool() ? FAST_DIVISOR : 1;

	m_policyConfig.enabled = m_config.value( "enabled" ).toBool();
	m_policyConfig.emptyEnabled = m_config.value( "emptyEnabled" ).toBool();
	m_policyConfig.emptyTimeout = qMax( m_config.value( "emptyTimeout" ).toInt() / divisor, 1 );
	m_policyConfig.idleEnabled = m_config.value( "idleEnabled" ).toBool();
	m_policyConfig.idleTimeout = qMax( m_config.value( "idleTimeout" ).toInt() / divisor, 1 );
	m_policyConfig.idleRate = m_config.value( "idleRate" ).toInt();
}

/*
========================
Daemon::applyTest

========================
*/
void Daemon::applyTest( const QVariantMap &test )
{
	const bool wasSimulated = simulated();
	const bool wasTethering = tethering();
	const bool wasFast = m_test.value( "fast" ).toBool();
	bool changed = false;

	// the traffic up to this moment went at the old rate
	advanceSimulation( BootTime( ));

	for( const Option &option : s_testOptions )
	{
		if( !test.contains( option.name ))
			continue;

		const QVariant value = OptionValue( option, test.value( option.name ));

		if( m_test.value( option.name ) == value )
			continue;

		m_test[option.name] = value;
		changed = true;
	}

	if( !changed )
		return;

	applyConfig();
	emit testChanged( m_test );

	if( simulated() != wasSimulated && m_lastSimulated )
	{
		m_lastReason.clear();
		m_lastTime = 0;
		m_lastSimulated = false;
	}

	if( simulated() != wasSimulated || tethering() != wasTethering )
	{
		// it's the tester who switched the hotspot, not the rules
		m_stopTime = 0;
		hotspotChanged();
		return;
	}

	if( tethering() && m_test.value( "fast" ).toBool() != wasFast )
		m_policy.start( BootTime( ));

	update();
	emit stateChanged( state( ));
}

/*
========================
Daemon::hotspotChanged

========================
*/
void Daemon::hotspotChanged()
{
	const bool simulation = simulated();

	if( tethering( ))
	{
		qInfo( "the %shotspot is on", simulation ? "simulated " : "" );
		m_policy.start( BootTime( ));
		m_traffic.reset();
	}
	else if( m_stopTime )
	{
		const bool empty = m_stopVerdict == POLICY_OFF_EMPTY;

		m_lastReason = empty ? "empty" : "idle";
		m_lastTime = QDateTime::currentMSecsSinceEpoch();
		m_lastSimulated = simulation;

		if( m_config.value( "notify" ).toBool( ))
			Notify( simulation ? tr( "Simulated hotspot turned off" ) : tr( "Hotspot turned off" ), empty ? tr( "No devices were connected" ) : tr( "Connected devices were idle" ));
	}

	m_stopTime = 0;
	update();
	emit stateChanged( state( ));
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

	if( !simulated( ))
		StopTethering( this, m_config.value( "keepWifi" ).toBool( ));
	else if( m_test.value( "fail" ).toBool( ))
		qWarning( "the simulated hotspot didn't turn off" );
	else
	{
		m_test["tethering"] = false;
		emit testChanged( m_test );
		hotspotChanged();
		return;
	}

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
	const bool on = tethering();
	QVariantMap state;

	state["tethering"] = on;
	state["clients"] = on ? clients() : 0;
	state["rate"] = on ? m_policy.rate() : 0.0;
	state["rate1m"] = on ? m_traffic.average( RATE_SHORT_MS ) : 0.0;
	state["rate10m"] = on ? m_traffic.average( RATE_LONG_MS ) : 0.0;
	state["emptyLeft"] = on ? m_policy.emptyLeft( m_policyConfig ) : -1;
	state["idleLeft"] = on ? m_policy.idleLeft( m_policyConfig ) : -1;
	state["lastReason"] = m_lastReason;
	state["lastTime"] = (double)m_lastTime;
	return state;
}
