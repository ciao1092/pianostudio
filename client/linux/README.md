# Piano di studio — Linux desktop client (C / GTK4)

A native Linux desktop client (written in **C**, GTK 4) for the Piano di
Studio server at <https://ccond.net/pianostudio/>.

It mirrors the web app (`static/index.html`, `attuale.html`, `edit.html`):

- **Oggi** — day view with date navigation, current-slot highlighting,
  live countdown, and the “Mostra terminati” filter (only meaningful for today).
- **Adesso** — current slot, next slot, and the one after, with remaining time.
- **Modifica** — full slot table with search, show-past filter, add/edit
  editor (materia completion from existing materie, integrated calendar,
  duration presets 30/45/60/90/120 min, overlap warning, validation) and
  delete confirmation.
- **Schermo intero (F11 o fullscreen del compositor)** — the whole window
  switches to the large “Studio in corso” status dashboard (current, next
  and after slot, live countdown, slot progress bar, green pausa style,
  error banner, auto-hiding cursor), scaled to the screen size. Press
  `F11` again or `Esc` to return to the normal tabbed window; `R`/`F5`
  refreshes immediately.
- Live clock (Italian), 1-second countdown refresh, slot refresh every 120 s
  (same as the web pages), and a manual refresh button.
- Plays a chime whenever a slot begins or ends (using the desktop sound theme).
- **Automatic update check** — at startup and periodically (every 6 hours)
  the client asks GitHub for the latest release of
  `ciao1092/pianostudio`. When a newer version is available, a banner at the
  top of the window shows the version and opens the release page in the
  browser (or can be dismissed). Network errors are ignored silently so the
  app keeps working offline.

## Requirements

Build-time (Fedora names; Debian/Ubuntu equivalents in parentheses):

- `gcc`, `meson`, `ninja-build`
- `gtk4-devel` (`libgtk-4-dev`), `json-glib-devel` (`libjson-glib-dev`),
  `libcurl-devel` (`libcurl4-openssl-dev`), `libcanberra-devel`
  (`libcanberra-gtk3-dev` / `libcanberra-dev`)

Runtime: GTK 4 (≥ 4.10), JSON-GLib, libcurl and libcanberra (plus a sound
theme such as `sound-theme-freedesktop` for the slot chime). Works on X11
and Wayland.

## Build & run

```sh
cd client/linux
./build.sh                     # or: meson setup build && ninja -C build
./build/pianostudio-client
```

## Install

```sh
./install.sh                   # user install to ~/.local
PREFIX=/usr/local ./install.sh # system install (may need sudo)
```

This installs the binary, a `Piano di studio` desktop entry
(`packaging/pianostudio-client.desktop`) and the 512×512 icon
(same artwork as the web app’s `static/icon.png`), under both
`pianostudio-client` and the application-id name
`net.ccond.pianostudio` (Wayland shells look icons up by app id).
The icon is also embedded as a GResource, so the header-bar icon
shows even when running uninstalled from the build tree.

Rendering note: the app defaults to GTK’s Cairo renderer
(`GSK_RENDERER=cairo`) unless the environment already sets it — the
Vulkan renderer leaves stale fragments on some Wayland compositors
(niri/WLroots) when lists are rebuilt, and the GL renderer leaves
ghost glyph fragments above labels after layout shifts (e.g. when
validation errors appear in the slot editor).

## RPM package (Fedora)

Build an installable RPM (plus source RPM) with:

```sh
./make-rpm.sh           # output in dist/
```

Requirements: `rpm-build`, `gcc`, `meson`, `ninja-build`, `gtk4-devel`,
`json-glib-devel`, `libcurl-devel`, `libcanberra-devel`.

```sh
sudo dnf install ./dist/pianostudio-client-1.0.6-1.fc45.x86_64.rpm
```

The package installs `/usr/bin/pianostudio-client`, the desktop entry in
`/usr/share/applications` and the icons in
`/usr/share/icons/hicolor/512x512/apps` (`pianostudio-client.png` and
`net.ccond.pianostudio.png`). The RPM is unsigned; if your system enforces
signature checks, install with `sudo dnf install --nogpgcheck ./dist/…rpm`
or sign it with `rpm --addsign` using your own key. Rebuild for another
Fedora release with `DIST=.fc44 ./make-rpm.sh`.

## DEB package (Debian / Ubuntu)

Build an installable Debian package with:

```sh
./make-deb.sh           # output in dist/
```

Requirements: `dpkg-deb` (from `dpkg`), `gcc`, `meson`, `ninja-build`,
`libgtk-4-dev` (≥ 4.10), `libjson-glib-dev`, `libcurl4-openssl-dev` (or
`libcurl4-gnutls-dev`) and `libcanberra-dev`.

```sh
sudo apt install ./dist/pianostudio-client_1.0.6-1_amd64.deb
```

The package is architecture-specific (`amd64` on x86_64, `arm64` on
AArch64) and installs the same files as the RPM: the binary in `/usr/bin`,
the desktop entry in `/usr/share/applications`, both icon names in
`/usr/share/icons/hicolor/512x512/apps`, and the copyright/changelog under
`/usr/share/doc/pianostudio-client`. Standard Debian metadata lives in
`debian/` (`control`, `changelog`, `copyright`, `rules`), so
`dpkg-buildpackage -us -uc -b` can also be used on Debian/Ubuntu once the
build dependencies are installed.

## Login & sessions

- **Nextcloud one-time code (default):** on the login screen, click
  **Accedi con Nextcloud nel browser**. The app opens
  `https://ccond.net/pianostudio/login/nextcloud?client=1` in the default
  browser; after the normal Nextcloud login the browser shows a short,
  one-time code (for example `ABCD-EFGH`, valid for 5 minutes). Copy it into
  **Codice di accesso Nextcloud** in the app and press **Accedi con codice**
  (or Enter). The app exchanges the code for its own session cookie via
  `POST /auth/exchange` (chunked cookies are reassembled automatically) and
  validates it against `/auth-status` before entering. Each code can be used
  once; to get a new one, click **Accedi con Nextcloud nel browser** again.
  The session is then persisted, and renewals (the cookie is sliding) are
  saved back automatically.
- **Local PIN (fallback):** expand **Accesso locale (PIN)** on the login
  screen. Enter the username (prefilled `admin`, as on the web login page)
  and the 6-digit PIN, via `POST /login`. The server’s `pianostudio-auth`
  session cookie is stored and reused; at startup it is validated with
  `GET /auth-status`. Optional “Ricorda accesso” stores the PIN as well so an
  expired cookie can be renewed automatically.
- **Apri la versione web** simply opens the web app in the browser.

Settings and session live in
`$XDG_CONFIG_HOME/pianostudio-client/config.ini`
(fallback `~/.config/pianostudio-client/config.ini`), written with `0600`
permissions when a cookie/PIN is saved. Delete that file to forget the
saved session. The server URL is editable on the login screen (default
`https://ccond.net/pianostudio/`), so the client can also talk to a
self-hosted instance.

## Headless check (`--probe`)

```sh
./build/pianostudio-client --probe
PIANOSTUDIO_PASSWORD=123456 ./build/pianostudio-client --probe
```

Verifies, without a GUI: saved-session validity (or a fresh login when
`PIANOSTUDIO_PASSWORD` is set), then prints the user JSON and the slot
count. Environment overrides: `PIANOSTUDIO_BASE_URL`,
`PIANOSTUDIO_USERNAME`, `PIANOSTUDIO_PASSWORD`. Exit code 0 = OK.

## Update check (`--check-updates`)

```sh
./build/pianostudio-client --check-updates
```

Checks GitHub (`api.github.com/repos/ciao1092/pianostudio/releases/latest`,
falling back to the repository tags when no GitHub Release is published) and
prints whether a newer version than the compiled-in one is available. Exit
code 0 means the request succeeded (even when an update exists), 1 means the
check failed. `PIANOSTUDIO_UPDATE_URL` can override the release URL, which is
handy for testing against a local mock server.

## Server API used

Base URL `https://ccond.net/pianostudio/` (trailing slash normalized).
Redirects are never followed by the client: an auth redirect is treated
as “session expired” rather than parsed as a login page.

| Endpoint | Method | Purpose |
| --- | --- | --- |
| `/login` | `POST {username, password}` | 200 + `Set-Cookie: pianostudio-auth=…`, 401 on bad credentials |
| `/login/nextcloud?client=1` | `GET` | starts the browser OIDC flow, ending on the one-time code page |
| `/login/code` | `GET` (browser, authenticated) | shows a 5-minute one-time code for the desktop client |
| `/auth/exchange` | `POST {code}` | 200 + `Set-Cookie: pianostudio-auth=…` (possibly chunked); 401 invalid/expired, 429 rate-limited |
| `/auth-status` | `GET` | 200 iff the session cookie is valid |
| `/user` | `GET` | `{userName, fullName, picture, local}` |
| `/pianostudio.json` | `GET` | `[{id, startDateTime, endDateTime, materia, argomento}]` |
| `/update` | `POST [SlotUpdateDto]` | create (`id=-1`), edit, or delete (`deleted:true`); returns saved items with new ids |
| `/logout` | `POST` | ends the local session |

**Dates:** the server stores naive local wall-clock datetimes
(`2026-12-21T16:00:00`, no timezone) and the web client interprets them
as local time. This client does the same in both directions — it reads
them as local wall-clock times and sends naive local values on update —
so a slot shows the same time in the web app and here.

## Layout

```
client/linux/
├── meson.build
├── build.sh / install.sh
├── make-rpm.sh / make-deb.sh
├── rpm/                       RPM spec
├── debian/                    Debian control, changelog, copyright, rules
├── packaging/                 .desktop entry + icon
└── src/
    ├── main.c                 app entry, --probe/--check-updates/--help
    ├── app.c/.h               window, session flow, async orchestration
    ├── login_view.c           login page
    ├── day_view.c             “Oggi” tab
    ├── now_view.c             “Adesso” tab
    ├── fullscreen_view.c      fullscreen “Studio in corso” dashboard (F11)
    ├── edit_view.c            “Modifica” tab (table, search, delete)
    ├── editor.c               add/edit slot dialog
    ├── api_client.c/.h        libcurl transport (worker threads via GTask)
    ├── config.c/.h            XDG config.ini (0600)
    ├── update_check.c/.h      GitHub release check and version comparison
    └── slots.c/.h             slot model, filtering, Italian formatting
```

Network calls run on worker threads (`GTask` + libcurl) so the UI stays
responsive; results are applied on the main context.
