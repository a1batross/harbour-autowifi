/*
main.cpp - daemon entry point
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
#include <QCoreApplication>
#include <QLocale>
#include <QTranslator>
#include "daemon.h"

/*
========================
main

========================
*/
int main( int argc, char **argv )
{
	QCoreApplication app( argc, argv );

	// QSettings location
	QCoreApplication::setOrganizationName( "gay.fwgs" );
	QCoreApplication::setApplicationName( "autowifi" );

	// the same file sailfish-qml gives to the app
	QTranslator translator;

	if( translator.load( QLocale::system(), "harbour-autowifi", "-", TRANSLATIONS_DIR ))
		app.installTranslator( &translator );

	Daemon daemon;

	if( !daemon.registerService( ))
		return 1;

	return app.exec();
}
