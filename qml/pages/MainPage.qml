import QtQuick 2.0
import Sailfish.Silica 1.0

Page {
	id: page

	readonly property bool tethering: app.hotspot.tethering === true
	readonly property bool active: app.settings.enabled === true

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

	function option( name, fallback ) {
		return app.ready ? app.settings[name] : fallback
	}

	function reason( name ) {
		switch( name ) {
		case "empty": return qsTr( "no devices were connected" )
		case "idle": return qsTr( "devices were idle" )
		default: return ""
		}
	}

	allowedOrientations: Orientation.All

	SilicaFlickable {
		anchors.fill: parent
		contentHeight: column.height + Theme.paddingLarge

		ViewPlaceholder {
			enabled: !app.ready && app.failed
			text: qsTr( "Service isn't running" )
			hintText: qsTr( "Reinstall the app or restart the device" )
		}

		Column {
			id: column

			width: parent.width
			visible: app.ready

			PageHeader {
				title: "AutoWifi"
			}

			SectionHeader {
				text: qsTr( "Hotspot" )
			}

			DetailItem {
				label: qsTr( "State" )
				value: page.tethering ? qsTr( "On" ) : qsTr( "Off" )
			}

			DetailItem {
				visible: page.tethering
				label: qsTr( "Devices" )
				value: app.hotspot.clients >= 0 ? app.hotspot.clients : qsTr( "Unknown" )
			}

			DetailItem {
				visible: page.tethering
				label: qsTr( "Traffic" )
				value: qsTr( "%1/s" ).arg( Format.formatFileSize( page.tethering ? app.hotspot.rate : 0 ))
			}

			DetailItem {
				visible: page.offIn >= 0
				label: qsTr( "Turns off in" )
				value: Format.formatDuration( Math.max( page.offIn, 0 ), Formatter.DurationShort )
			}

			DetailItem {
				visible: app.hotspot.lastTime > 0
				label: qsTr( "Turned off" )
				value: visible ? qsTr( "%1, %2" ).arg( Qt.formatDateTime( new Date( app.hotspot.lastTime ), Qt.DefaultLocaleShortDate )).arg( page.reason( app.hotspot.lastReason )) : ""
			}

			SectionHeader {
				text: qsTr( "Automation" )
			}

			TextSwitch {
				text: qsTr( "Turn hotspot off automatically" )
				checked: page.active
				automaticCheck: false
				onClicked: app.setOption( "enabled", !checked )
			}

			SectionHeader {
				text: qsTr( "No devices" )
			}

			TextSwitch {
				enabled: page.active
				text: qsTr( "When no devices are connected" )
				checked: page.option( "emptyEnabled", false )
				automaticCheck: false
				onClicked: app.setOption( "emptyEnabled", !checked )
			}

			Slider {
				width: parent.width
				enabled: page.active && page.option( "emptyEnabled", false )
				opacity: enabled ? 1.0 : Theme.opacityLow
				minimumValue: 1
				maximumValue: 60
				stepSize: 1
				label: qsTr( "Turn off after" )
				valueText: qsTr( "%1 min" ).arg( sliderValue )
				value: page.option( "emptyTimeout", 60 ) / 60
				onDownChanged: {
					if( !down )
						app.setOption( "emptyTimeout", sliderValue * 60 )
				}
			}

			SectionHeader {
				text: qsTr( "Idle devices" )
			}

			TextSwitch {
				enabled: page.active
				text: qsTr( "When connected devices are idle" )
				description: qsTr( "Devices are idle while their traffic stays below the limit on average" )
				checked: page.option( "idleEnabled", false )
				automaticCheck: false
				onClicked: app.setOption( "idleEnabled", !checked )
			}

			Slider {
				id: idleTimeout

				width: parent.width
				enabled: page.active && page.option( "idleEnabled", false )
				opacity: enabled ? 1.0 : Theme.opacityLow
				minimumValue: 5
				maximumValue: 120
				stepSize: 5
				label: qsTr( "Turn off after" )
				valueText: qsTr( "%1 min" ).arg( sliderValue )
				value: page.option( "idleTimeout", 300 ) / 60
				onDownChanged: {
					if( !down )
						app.setOption( "idleTimeout", sliderValue * 60 )
				}
			}

			Slider {
				id: idleRate

				width: parent.width
				enabled: idleTimeout.enabled
				opacity: idleTimeout.opacity
				minimumValue: 1
				maximumValue: 50
				stepSize: 1
				label: qsTr( "Traffic limit" )
				valueText: qsTr( "%1 kB/s" ).arg( sliderValue )
				value: page.option( "idleRate", 1000 ) / 1000
				onDownChanged: {
					if( !down )
						app.setOption( "idleRate", sliderValue * 1000 )
				}
			}

			Label {
				x: Theme.horizontalPageMargin
				width: parent.width - 2 * Theme.horizontalPageMargin
				opacity: idleTimeout.opacity
				wrapMode: Text.Wrap
				horizontalAlignment: Text.AlignHCenter
				font.pixelSize: Theme.fontSizeExtraSmall
				color: Theme.secondaryHighlightColor
				text: qsTr( "Hotspot stays on if devices transfer more than %1 in %2 min" ).arg( Format.formatFileSize( idleRate.sliderValue * 1000 * idleTimeout.sliderValue * 60 )).arg( idleTimeout.sliderValue )
			}

			SectionHeader {
				text: qsTr( "After turning off" )
			}

			TextSwitch {
				enabled: page.active
				text: qsTr( "Turn WLAN on" )
				description: qsTr( "Connects to saved networks. Otherwise, WLAN returns to the state it had before the hotspot was turned on" )
				checked: page.option( "keepWifi", false )
				automaticCheck: false
				onClicked: app.setOption( "keepWifi", !checked )
			}

			TextSwitch {
				enabled: page.active
				text: qsTr( "Show notification" )
				checked: page.option( "notify", false )
				automaticCheck: false
				onClicked: app.setOption( "notify", !checked )
			}
		}

		VerticalScrollDecorator { }
	}
}
