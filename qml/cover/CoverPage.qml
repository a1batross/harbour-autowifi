import QtQuick 2.0
import Sailfish.Silica 1.0

CoverBackground {
	Column {
		anchors.centerIn: parent
		width: parent.width - 2 * Theme.paddingLarge
		spacing: Theme.paddingMedium

		Label {
			width: parent.width
			horizontalAlignment: Text.AlignHCenter
			color: Theme.secondaryColor
			text: "AutoWifi"
		}

		Label {
			width: parent.width
			horizontalAlignment: Text.AlignHCenter
			wrapMode: Text.Wrap
			font.pixelSize: Theme.fontSizeLarge
			text: {
				if( app.testing.simulate === true )
					return app.hotspot.tethering ? qsTr( "Simulated hotspot is on" ) : qsTr( "Simulated hotspot is off" )

				return app.hotspot.tethering ? qsTr( "Hotspot is on" ) : qsTr( "Hotspot is off" )
			}
		}

		Label {
			width: parent.width
			horizontalAlignment: Text.AlignHCenter
			visible: app.hotspot.tethering === true && app.hotspot.clients >= 0
			text: qsTr( "Devices: %1" ).arg( app.hotspot.clients )
		}
	}
}
