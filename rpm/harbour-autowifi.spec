# See README.md for build instructions

Name: harbour-autowifi
Summary: Turns the WiFi hotspot off when nobody uses it
Version: 0.1
Release: 1
Group: Applications/Internet
# the icon is CC-BY-SA
License: GPLv3+ and CC-BY-SA
Source0: %{name}-%{version}.tar.gz
BuildRequires: python3-base
BuildRequires: qt5-qttools-linguist
BuildRequires: pkgconfig(Qt5Core)
BuildRequires: pkgconfig(Qt5DBus)
BuildRequires: pkgconfig(keepalive)
Requires: libsailfishapp-launcher
Requires: sailfishsilica-qt5
Requires: nemo-qml-plugin-dbus-qt5
# stopTethering with the technology argument
Requires: connectionagent-qt5 >= 0.12.0
Requires: systemd-user-session-targets
# because of systemctl-user
Requires(post): systemd
Requires(postun): systemd

%define debug_package %{nil}

%description
A background service that watches the WiFi hotspot and turns it off when
no devices are connected or the connected devices are idle, and an app
to set it up.

%prep
%setup -q -c

%build
export CXXFLAGS="%{optflags}"
python3 waf configure --prefix=%{_prefix}
python3 waf build %{?_smp_mflags}

%install
python3 waf install --destdir=%{buildroot}

%post
systemctl-user daemon-reload || :
systemctl-user restart %{name}.service || :

%postun
if [ "$1" -eq 0 ]; then
	systemctl-user stop %{name}.service || :
	systemctl-user daemon-reload || :
fi

%files
%defattr(-,root,root,-)
%license COPYING
%{_bindir}/%{name}d
%{_datadir}/%{name}
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/*/apps/%{name}.png
%{_datadir}/dbus-1/services/gay.fwgs.autowifi.service
%{_prefix}/lib/systemd/user/%{name}.service
%{_prefix}/lib/systemd/user/user-session.target.wants/%{name}.service

%changelog
* Sun Dec 13 2026 a1batross <a1ba.omarov@gmail.com>
- initial release
