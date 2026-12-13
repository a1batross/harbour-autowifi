import QtQuick 2.0
import Sailfish.Silica 1.0
import Nemo.DBus 2.0
import "pages"

ApplicationWindow {
	id: app

	// what the daemon returns from getState, getConfig and getTest, empty until it answers
	property var hotspot: ({ })
	property var settings: ({ })
	property var testing: ({ })
	readonly property bool ready: settings.enabled !== undefined
	readonly property bool testMode: testing.fast === true || testing.simulate === true
	property bool failed

	function setOption( name, value ) {
		var options = { }

		options[name] = value
		daemon.call( "setConfig", [options] )
	}

	function setTest( name, value ) {
		var options = { }

		options[name] = value
		daemon.call( "setTest", [options] )
	}

	function refresh() {
		daemon.call( "getState", [], function( state ) { app.hotspot = state } )
	}

	initialPage: Component { MainPage { } }
	cover: Qt.resolvedUrl( "cover/CoverPage.qml" )
	allowedOrientations: defaultAllowedOrientations

	DBusInterface {
		id: daemon

		bus: DBus.SessionBus
		service: "gay.fwgs.autowifi"
		path: "/gay/fwgs/autowifi"
		iface: "gay.fwgs.autowifi"
		signalsEnabled: true

		function configChanged( config ) {
			app.settings = config
		}

		function stateChanged( state ) {
			app.hotspot = state
		}

		function testChanged( test ) {
			app.testing = test
		}
	}

	Timer {
		// the countdown and the traffic rate change without a signal
		interval: 1000
		repeat: true
		triggeredOnStart: true
		running: Qt.application.active && app.hotspot.tethering === true
		onTriggered: app.refresh()
	}

	Component.onCompleted: {
		// D-Bus starts the daemon for this call, if it isn't running
		daemon.call( "getConfig", [], function( config ) { app.settings = config }, function() { app.failed = true } )
		daemon.call( "getTest", [], function( test ) { app.testing = test } )
		refresh()
	}
}
