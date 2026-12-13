/*
connman.cpp - wifi hotspot state from connman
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
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QVariantMap>
#include "connman.h"

#define CONNMAN_SERVICE       "net.connman"
#define CONNMAN_MANAGER_PATH  "/"
#define CONNMAN_MANAGER_IFACE "net.connman.Manager"
#define CONNMAN_WIFI_PATH     "/net/connman/technology/wifi"
#define CONNMAN_TECH_IFACE    "net.connman.Technology"

/*
========================
Connman::Connman

========================
*/
Connman::Connman( QObject *parent ) : QObject( parent )
{
	QDBusConnection bus = QDBusConnection::systemBus();
	QDBusServiceWatcher *watcher = new QDBusServiceWatcher( CONNMAN_SERVICE, bus, QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration, this );

	connect( watcher, &QDBusServiceWatcher::serviceRegistered, this, &Connman::refresh );
	connect( watcher, &QDBusServiceWatcher::serviceUnregistered, this, &Connman::reset );

	bus.connect( CONNMAN_SERVICE, CONNMAN_MANAGER_PATH, CONNMAN_MANAGER_IFACE, "TechnologyAdded", this, SLOT( technologyAdded( QDBusObjectPath )));
	bus.connect( CONNMAN_SERVICE, CONNMAN_MANAGER_PATH, CONNMAN_MANAGER_IFACE, "TechnologyRemoved", this, SLOT( technologyRemoved( QDBusObjectPath )));
	bus.connect( CONNMAN_SERVICE, CONNMAN_MANAGER_PATH, CONNMAN_MANAGER_IFACE, "TetheringClientsChanged", this, SLOT( clientsUpdated( QStringList, QStringList )));
	bus.connect( CONNMAN_SERVICE, CONNMAN_WIFI_PATH, CONNMAN_TECH_IFACE, "PropertyChanged", this, SLOT( propertyChanged( QString, QDBusVariant )));

	refresh();
}

/*
========================
Connman::refresh

========================
*/
void Connman::refresh()
{
	const QDBusMessage call = QDBusMessage::createMethodCall( CONNMAN_SERVICE, CONNMAN_WIFI_PATH, CONNMAN_TECH_IFACE, "GetProperties" );
	QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher( QDBusConnection::systemBus().asyncCall( call ), this );

	connect( watcher, &QDBusPendingCallWatcher::finished, this, [this]( QDBusPendingCallWatcher *done )
	{
		const QDBusPendingReply<QVariantMap> reply = *done;

		done->deleteLater();

		// an error means there is no connman or no wifi yet, a signal comes when they appear
		setTethering( !reply.isError() && reply.value().value( "Tethering" ).toBool( ));
	});
}

/*
========================
Connman::reset

========================
*/
void Connman::reset()
{
	setTethering( false );
}

/*
========================
Connman::technologyAdded

========================
*/
void Connman::technologyAdded( const QDBusObjectPath &path )
{
	if( path.path() == CONNMAN_WIFI_PATH )
		refresh();
}

/*
========================
Connman::technologyRemoved

========================
*/
void Connman::technologyRemoved( const QDBusObjectPath &path )
{
	if( path.path() == CONNMAN_WIFI_PATH )
		setTethering( false );
}

/*
========================
Connman::propertyChanged

========================
*/
void Connman::propertyChanged( const QString &name, const QDBusVariant &value )
{
	if( name == "Tethering" )
		setTethering( value.variant().toBool( ));
}

/*
========================
Connman::clientsUpdated

========================
*/
void Connman::clientsUpdated( const QStringList &changed, const QStringList &removed )
{
	if( !m_tethering )
		return;

	for( const QString &mac : changed )
		m_clients.insert( mac );

	for( const QString &mac : removed )
		m_clients.remove( mac );

	m_clientsKnown = true;
	emit clientsChanged();
}

/*
========================
Connman::setTethering

========================
*/
void Connman::setTethering( bool tethering )
{
	if( m_tethering == tethering )
		return;

	m_tethering = tethering;
	m_clients.clear();
	m_clientsKnown = false;

	if( tethering )
		queryClients();

	emit tetheringChanged();
}

/*
========================
Connman::queryClients

========================
*/
void Connman::queryClients()
{
	const QDBusMessage call = QDBusMessage::createMethodCall( CONNMAN_SERVICE, CONNMAN_MANAGER_PATH, CONNMAN_MANAGER_IFACE, "GetTetheringClients" );
	QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher( QDBusConnection::systemBus().asyncCall( call ), this );

	connect( watcher, &QDBusPendingCallWatcher::finished, this, [this]( QDBusPendingCallWatcher *done )
	{
		const QDBusPendingReply<QStringList> reply = *done;

		done->deleteLater();

		if( !m_tethering )
			return;

		if( reply.isError( ))
		{
			qWarning( "connman doesn't report hotspot clients: %s", qPrintable( reply.error().message( )));
			return;
		}

		for( const QString &mac : reply.value( ))
			m_clients.insert( mac );

		m_clientsKnown = true;
		emit clientsChanged();
	});
}
