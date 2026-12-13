import QtQuick 2.0
import Sailfish.Silica 1.0

Column {
	id: root

	readonly property bool tethering: app.hotspot.tethering === true

	// seconds, negative if no rule is counting
	readonly property int offIn: {
		var empty = tethering ? app.hotspot.emptyLeft : -1
		var idle = tethering ? app.hotspot.idleLeft : -1

		if( empty >= 0 && idle >= 0 )
			return Math.min( empty, idle )

		if( empty >= 0 )
			return empty

		return idle >= 0 ? idle : -1
	}

	readonly property string testSummary: {
		var parts = [ ]

		if( app.testing.simulate === true )
			parts.push( qsTr( "simulated hotspot" ))

		if( app.testing.fast === true )
			parts.push( qsTr( "fast timers" ))

		return parts.join( ", " )
	}

	function reason( name ) {
		switch( name ) {
		case "empty": return qsTr( "no devices were connected" )
		case "idle": return qsTr( "devices were idle" )
		default: return ""
		}
	}

	width: parent.width

	DetailItem {
		visible: app.testMode
		label: qsTr( "Testing" )
		value: root.testSummary
	}

	DetailItem {
		label: qsTr( "State" )
		value: root.tethering ? qsTr( "On" ) : qsTr( "Off" )
	}

	DetailItem {
		visible: root.tethering
		label: qsTr( "Devices" )
		value: app.hotspot.clients >= 0 ? app.hotspot.clients : qsTr( "Unknown" )
	}

	DetailItem {
		visible: root.tethering
		label: qsTr( "Traffic" )
		value: qsTr( "%1/s" ).arg( Format.formatFileSize( root.tethering ? app.hotspot.rate : 0 ))
	}

	DetailItem {
		visible: root.tethering
		label: qsTr( "Average, 1 min" )
		value: qsTr( "%1/s" ).arg( Format.formatFileSize( root.tethering ? app.hotspot.rate1m : 0 ))
	}

	DetailItem {
		visible: root.tethering
		label: qsTr( "Average, 10 min" )
		value: qsTr( "%1/s" ).arg( Format.formatFileSize( root.tethering ? app.hotspot.rate10m : 0 ))
	}

	DetailItem {
		visible: root.offIn >= 0
		label: qsTr( "Turns off in" )
		value: Format.formatDuration( Math.max( root.offIn, 0 ), Formatter.DurationShort )
	}

	DetailItem {
		visible: app.hotspot.lastTime > 0
		label: qsTr( "Turned off" )
		value: visible ? qsTr( "%1, %2" ).arg( Qt.formatDateTime( new Date( app.hotspot.lastTime ), Qt.DefaultLocaleShortDate )).arg( root.reason( app.hotspot.lastReason )) : ""
	}
}
