# AutoWifi

Turns the Sailfish OS WiFi hotspot off when nobody uses it, so a forgotten hotspot doesn't drain the battery.

It's a small background service, `harbour-autowifid`, and an app to set it up. The service only listens to connman while the hotspot is off: no timers, no polling, no wakeups.

## How it decides

While the hotspot is on, the service looks at the devices connman reports as connected and at the traffic counters of the hotspot's network interface. Two rules can turn the hotspot off, each can be disabled:

* **No devices**: nobody was connected for the set time, 10 minutes by default.
* **Idle devices**: devices are connected, but moved less than the traffic limit on average for the set time. By default that's 2 kB/s for 30 minutes, which is 3.6 MB: enough for a sleeping phone to check its mail, not enough to watch a video.

Details worth knowing:

* While nobody is connected, only the first rule counts, so it can be set to wait longer than the second one. If the first rule is disabled, the second one handles an empty hotspot too.
* When the last device leaves, the time it was idle for counts towards the first rule: 6 idle minutes leave 4 of the 10 to wait.
* If data is being received over the hotspot, somebody is connected, whatever connman says.
* If connman can't list the connected devices, an interface that receives nothing counts as nobody connected.
* If neither the devices nor the traffic are known, the hotspot is left alone.
* Changing a setting restarts the countdowns.

The hotspot is turned off the same way the Settings app does it. After that WLAN returns to the state it had before the hotspot was turned on, or, with "Turn WLAN on" enabled, stays on and connects to a saved network. Mobile data is restored the same way Settings does it.

The device may be suspended while the hotspot is on. The service asks the system to wake it up for every check, a few times per timeout.

## Requirements

* Sailfish OS 5. It was written against its sources and has not been tried on anything older: the package needs connectionagent 0.12 or newer.
* The app isn't sandboxed and installs a systemd user service, so it's not for the Jolla Store.

## Building on the device

No Sailfish SDK is needed.

1. Install zypper, then the build dependencies with it:
   ```
   devel-su pkcon install zypper
   devel-su zypper in gcc-c++ git python3-base rpm-build meego-rpm-config qt5-qtcore-devel qt5-qtdbus-devel libkeepalive-devel
   ```
2. Get the sources and pack them the way the spec file expects, without a top-level directory:
   ```
   git clone <this repository> harbour-autowifi
   cd harbour-autowifi
   version=$(sed -n 's/^Version:[[:space:]]*//p' rpm/harbour-autowifi.spec)
   mkdir -p ~/rpmbuild/SOURCES
   git archive -o ~/rpmbuild/SOURCES/harbour-autowifi-$version.tar.gz HEAD
   ```
3. Build and install it:
   ```
   rpmbuild -bb rpm/harbour-autowifi.spec
   devel-su pkcon install-local ~/rpmbuild/RPMS/*/harbour-autowifi-*.rpm
   ```

The service starts right away and then with every boot.

To try a change without making a package:

```
./waf configure build
devel-su ./waf install
systemctl --user daemon-reload
systemctl --user restart harbour-autowifi
```

## Building on a desktop

The service builds with Qt 6 too, which is enough to run the tests:

```
./waf configure --enable-tests
./waf build
```

Without libkeepalive the service can't wake the device up, `configure` warns about it.

## Testing

The rules take a while to show themselves, so the app has a Testing page in its pull-down menu:

* **Fast timers**: minutes of the timeouts pass in seconds, 10 minutes become 10 seconds. This works on the real hotspot.
* **Simulated hotspot**: the rules run on a made-up hotspot instead of the real one. Choose whether it's on, how many devices it reports and how much traffic goes through it, or make it report neither, and watch what the service does. Nothing is turned off for real, and the notification says the hotspot was a simulated one.

Both are switched off when the app is closed.

## Troubleshooting

* Is the service running: `systemctl --user status harbour-autowifi`
* Its log: `devel-su journalctl --user-unit harbour-autowifi`. It says when the hotspot goes on, why it's being turned off, and whether that failed.
* The settings are in `~/.config/gay.fwgs/autowifi.conf`. The app doesn't show one of them: `interface`, the network interface the traffic is counted on. It's `tether`, the bridge connman creates for the hotspot. Restart the service after editing the file.

## D-Bus interface

The app talks to the service over the session bus: service `gay.fwgs.autowifi`, object `/gay/fwgs/autowifi`, interface `gay.fwgs.autowifi`.

| Member | |
| --- | --- |
| `getConfig() -> a{sv}` | all settings |
| `setConfig(a{sv})` | changes the given settings, the rest keep their values |
| `getState() -> a{sv}` | the hotspot as the service sees it |
| `getTest() -> a{sv}` | the test mode |
| `setTest(a{sv})` | changes the given test options |
| `configChanged(a{sv})`, `stateChanged(a{sv})`, `testChanged(a{sv})` | signals with the same contents |

Settings: `enabled`, `emptyEnabled`, `emptyTimeout` (seconds), `idleEnabled`, `idleTimeout` (seconds), `idleRate` (bytes per second), `keepWifi`, `notify`.

State: `tethering`, `clients` (-1 if unknown), `rate` (bytes per second since the previous check, every `getState` call makes one), `rate1m` and `rate10m` (the same averaged over the last minute and the last 10 minutes), `emptyLeft` and `idleLeft` (seconds until the rule turns the hotspot off, -1 if it isn't counting), `lastReason` (`empty` or `idle`) and `lastTime` (milliseconds since the epoch) of the last time the service turned the hotspot off.

Test options: `fast`, `simulate`, and for the simulated hotspot `tethering`, `clients` (-1 if unknown), `rate` (bytes per second, -1 if unknown) and `fail` (attempts to turn it off fail). The test mode ends when the connection that called `setTest` leaves the bus, so `dbus-send` can't keep it on.

```
dbus-send --session --print-reply --dest=gay.fwgs.autowifi /gay/fwgs/autowifi gay.fwgs.autowifi.getState
```

## License

GPLv3 or later, see COPYING.

The icon is drawn on a shape from [jolla-icon-shapes](https://github.com/Morpog/jolla-icon-shapes) by Morpog and is licensed under [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/).
