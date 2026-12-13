/*
daemon.h - turns the hotspot off when the policy says so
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
#ifndef DAEMON_H
#define DAEMON_H

#include <QObject>
#include <QString>
#include <QVariantMap>
#include "policy.h"

class Connman;
class WakeTimer;

class Daemon : public QObject
{
	Q_OBJECT
	Q_CLASSINFO( "D-Bus Interface", "gay.fwgs.autowifi" )

public:
	explicit Daemon( QObject *parent = nullptr );

	bool registerService();

public slots:
	Q_SCRIPTABLE QVariantMap getConfig() const { return m_config; }

	// options that are missing from the map keep their values
	Q_SCRIPTABLE void setConfig( const QVariantMap &config );
	Q_SCRIPTABLE QVariantMap getState();

signals:
	Q_SCRIPTABLE void configChanged( const QVariantMap &config );
	Q_SCRIPTABLE void stateChanged( const QVariantMap &state );

private slots:
	void update();
	void tetheringChanged();
	void clientsChanged();

private:
	void applyConfig();
	void stopTethering( PolicyVerdict verdict );
	QVariantMap state() const;

	Connman *m_connman;
	WakeTimer *m_timer;
	Policy m_policy;
	PolicyConfig m_policyConfig;
	QVariantMap m_config;
	QString m_interface;
	PolicyVerdict m_stopVerdict = POLICY_KEEP;
	qint64 m_stopTime = 0;
	QString m_lastReason;
	qint64 m_lastTime = 0;
};

#endif // DAEMON_H
