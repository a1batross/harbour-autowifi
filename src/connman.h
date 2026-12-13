/*
connman.h - wifi hotspot state from connman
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
#ifndef CONNMAN_H
#define CONNMAN_H

#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QObject>
#include <QSet>
#include <QStringList>

class Connman : public QObject
{
	Q_OBJECT

public:
	explicit Connman( QObject *parent = nullptr );

	bool tethering() const { return m_tethering; }

	// negative if connman doesn't tell
	int clients() const { return m_clientsKnown ? m_clients.size() : -1; }

signals:
	void tetheringChanged();
	void clientsChanged();

private slots:
	void refresh();
	void reset();
	void technologyAdded( const QDBusObjectPath &path );
	void technologyRemoved( const QDBusObjectPath &path );
	void propertyChanged( const QString &name, const QDBusVariant &value );
	void clientsUpdated( const QStringList &changed, const QStringList &removed );

private:
	void setTethering( bool tethering );
	void queryClients();

	bool m_tethering = false;
	bool m_clientsKnown = false;
	QSet<QString> m_clients;
};

#endif // CONNMAN_H
