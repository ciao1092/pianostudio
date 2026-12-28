# Don't create a separate debuginfo package for this small desktop client;
# the debuginfo links would otherwise end up as unpackaged files.
%global debug_package %{nil}
%global _build_id_links none

Name:           pianostudio-client
Version:        1.0.8
Release:        1%{?dist}
Summary:        Desktop client for Piano di Studio

License:        MIT
URL:            https://ccond.net/pianostudio/
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  gcc
BuildRequires:  meson
BuildRequires:  ninja-build
BuildRequires:  pkgconfig(gtk4) >= 4.10
BuildRequires:  pkgconfig(json-glib-1.0)
BuildRequires:  pkgconfig(libcurl)
BuildRequires:  pkgconfig(libcanberra)

Requires:       hicolor-icon-theme
Requires:       sound-theme-freedesktop

%description
Native GTK 4 desktop client for the Piano di Studio study plan server at
https://ccond.net/pianostudio/.

It provides the day view ("Oggi"), the current and upcoming slots ("Adesso"),
and the full editing table ("Modifica") with add, edit and delete slots.
Login uses a one-time Nextcloud code obtained in the browser by default,
with a local PIN fallback.

%prep
%autosetup

%build
%meson
%meson_build

%install
%meson_install

%files
%{_bindir}/pianostudio-client
%{_datadir}/applications/pianostudio-client.desktop
%{_datadir}/icons/hicolor/512x512/apps/pianostudio-client.png
%{_datadir}/icons/hicolor/512x512/apps/net.ccond.pianostudio.png

%changelog
* Mon Dec 28 2026 Carlo <carlo.condo@outlook.com> - 1.0.8-1
- Center-crop the avatar picture to a full-size circular image

* Mon Dec 28 2026 Carlo <carlo.condo@outlook.com> - 1.0.7-1
- Show the user avatar (profile picture or initial) in the main toolbar

* Mon Dec 28 2026 Carlo <carlo.condo@outlook.com> - 1.0.6-1
- Automatically check GitHub for client updates and link to the new release

* Mon Dec 28 2026 Carlo <carlo.condo@outlook.com> - 1.0.5-1
- Make logout clear the remembered PIN so the client stays logged out

* Mon Dec 28 2026 Carlo <carlo.condo@outlook.com> - 1.0.4-1
- Make the Nextcloud short-code login the default login flow

* Mon Dec 28 2026 Carlo <carlo.condo@outlook.com> - 1.0.3-1
- Add short-code Nextcloud login flow for the desktop client

* Tue Dec 22 2026 Carlo <carlo.condo@outlook.com> - 1.0.2-1
- Play a chime when a slot begins or ends (libcanberra / sound theme)

* Mon Dec 21 2026 Carlo <carlo.condo@outlook.com> - 1.0.1-1
- Bump version for in-place upgrade

* Mon Dec 21 2026 Carlo <carlo.condo@outlook.com> - 1.0.0-1
- Initial package
