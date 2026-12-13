import QtQuick 2.0
import Sailfish.Silica 1.0
import "../components"

Page {
	id: page

	readonly property bool simulated: app.testing.simulate === true
	readonly property int limit: app.settings.idleRate > 0 ? app.settings.idleRate : 2000

	function rateIndex( rate ) {
		if( rate === undefined || rate === 0 )
			return 1

		if( rate < 0 )
			return 0

		return rate < limit ? 2 : 3
	}

	allowedOrientations: Orientation.All

	SilicaFlickable {
		anchors.fill: parent
		contentHeight: column.height + Theme.paddingLarge

		Column {
			id: column

			width: parent.width

			PageHeader {
				title: qsTr( "Testing" )
			}

			Label {
				x: Theme.horizontalPageMargin
				width: parent.width - 2 * Theme.horizontalPageMargin
				wrapMode: Text.Wrap
				font.pixelSize: Theme.fontSizeSmall
				color: Theme.highlightColor
				text: qsTr( "Everything here is switched off when the app is closed." )
			}

			TextSwitch {
				text: qsTr( "Fast timers" )
				description: qsTr( "Minutes of the timeouts pass in seconds, for the real hotspot too" )
				checked: app.testing.fast === true
				automaticCheck: false
				onClicked: app.setTest( "fast", !checked )
			}

			TextSwitch {
				text: qsTr( "Simulated hotspot" )
				description: qsTr( "The rules run on the made-up hotspot below, the real one is left alone" )
				checked: page.simulated
				automaticCheck: false
				onClicked: app.setTest( "simulate", !checked )
			}

			SectionHeader {
				text: qsTr( "Simulated hotspot" )
			}

			TextSwitch {
				enabled: page.simulated
				text: qsTr( "Hotspot is on" )
				checked: app.testing.tethering === true
				automaticCheck: false
				onClicked: app.setTest( "tethering", !checked )
			}

			ComboBox {
				enabled: page.simulated
				label: qsTr( "Devices" )
				currentIndex: app.testing.clients >= -1 ? Math.min( app.testing.clients + 1, 4 ) : 1

				menu: ContextMenu {
					MenuItem {
						text: qsTr( "Unknown" )
						onClicked: app.setTest( "clients", -1 )
					}

					MenuItem {
						text: "0"
						onClicked: app.setTest( "clients", 0 )
					}

					MenuItem {
						text: "1"
						onClicked: app.setTest( "clients", 1 )
					}

					MenuItem {
						text: "2"
						onClicked: app.setTest( "clients", 2 )
					}

					MenuItem {
						text: "3"
						onClicked: app.setTest( "clients", 3 )
					}
				}
			}

			ComboBox {
				enabled: page.simulated
				label: qsTr( "Traffic" )
				description: qsTr( "The limit is %1/s" ).arg( Format.formatFileSize( page.limit ))
				currentIndex: page.rateIndex( app.testing.rate )

				menu: ContextMenu {
					MenuItem {
						text: qsTr( "Unknown" )
						onClicked: app.setTest( "rate", -1 )
					}

					MenuItem {
						text: qsTr( "None" )
						onClicked: app.setTest( "rate", 0 )
					}

					MenuItem {
						text: qsTr( "Below the limit" )
						onClicked: app.setTest( "rate", Math.max( Math.floor( page.limit / 2 ), 1 ))
					}

					MenuItem {
						text: qsTr( "Above the limit" )
						onClicked: app.setTest( "rate", page.limit * 2 )
					}
				}
			}

			TextSwitch {
				enabled: page.simulated
				text: qsTr( "Turning off fails" )
				description: qsTr( "A failed attempt is repeated in a minute" )
				checked: app.testing.fail === true
				automaticCheck: false
				onClicked: app.setTest( "fail", !checked )
			}

			SectionHeader {
				text: qsTr( "Hotspot" )
			}

			HotspotStatus { }
		}

		VerticalScrollDecorator { }
	}
}
