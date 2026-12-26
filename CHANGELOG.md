# Changelog

## [Unreleased]

### Feature

Luch builds as a native program for Windows 11 on x64, with the same picker,
queue, URL history and bundled plugins as on Linux and macOS. It lists and opens
the installed browsers, has a tray icon with the settings, and can be chosen as
the default browser in the settings of Windows. It is a zip that runs from any
folder. There is no download yet: the program is not signed and has not been tried
widely. See the README for its limits.

### Fix

Tracking parameters are also removed from links that name a port, such as
`http://host:8088/?utm_source=x`, or an IPv6 address. A rule applies on
every port unless it names one itself. The port stays in the link. Links without
a slash behind the host, such as `http://example.com?utm_source=x`, are cleaned
too.

On Linux, a copied link no longer gets lost if the system is busy just when the
picker hands it to `wl-copy`.

Closing the picker no longer logs a QML TypeError about `blurAvailable`.

## [0.3.2] - 2026-12-25

### Fix

`luch --set-default` on Linux reports success only if Luch then handles both
http and https links; otherwise it shows the current handlers and fails. It
creates a missing configuration directory, without which nothing was saved.

On macOS, links opened together keep their order. Before, the first one could
come up last while Luch was in the menu bar or its settings window was open.

- fix: report success only if Luch is the default (`98eccb3`)
- fix: keep the order of links opened together (`f343215`)
- fix: go on if a picker cannot be started without a signal (`0845a2b`)

### Build

Every merge to `main` is built, tested and packaged for Linux and macOS, and a
version tag prepares the release; see `docs/RELEASING.md`.

## [0.3.1] - 2026-12-25

### Feature

Luch builds as a native Apple Silicon app for macOS 14.4 and later, with the
same picker, queue, URL history and bundled plugins as on Linux. It lists and
opens the installed browsers, blurs what is behind the picker, receives links
and HTML files from other apps, and can become the default browser from its
menu, with `--set-default` or in System Settings; the menu says so if only http
or https links changed, and can ask again if macOS never got an answer. Opening
Luch puts its icon in the menu bar, with the settings and Quit; opening it again
shows the settings window. The picker also appears above full-screen apps; for
that, Luch has no Dock icon. `tools/package-macos.sh` makes a zip with Qt and
all license notices. The app is signed ad hoc, not notarized, and has no network
sandbox for plugins. Linux install paths are unchanged.

`luch` takes several links or files at once and shows them in one picker.

- feat: build a macOS app bundle (`958e58e`)
- feat: discover and launch macOS browsers (`0749dc9`)
- feat: show the picker on macOS (`715eca3`)
- feat: receive links on macOS (`6b99616`)
- build: package the macOS app (`932558c`)
- feat: show the picker over full-screen apps (`f9e7242`)
- feat: keep Luch in the macOS menu bar (`b281777`)
- feat: set the default browser from the menu bar (`705c96e`)
- fix: say what the default browser change did (`b2cc1b0`)
- fix: open links from one request in one picker (`e7e6ec7`)

### Fix

Settings: `luch --settings` opens again. A failed read or save no longer loses
settings, unknown keys or changes made by another Luch process, and the tray
says why a change was refused. The tray menu and the settings window show what
another Luch process changed. An open picker follows changed settings, and a
broken file turns logging and online plugins off. The details panel opens even
if that cannot be saved, and follows the settings again once a save works.

Opening links: a link goes only to the chosen browser and profile; wrappers and
launcher scripts that Luch does not fully understand run as written. The picker
stays responsive while a browser answers, and changing the selection meanwhile
no longer opens the wrong link. An error stays with its link. A link or file
that cannot be handed to the open picker gets its own, also when that picker is
closing or hangs, and a relative file path no longer opens another file.

Display: the shown URL keeps encoded delimiters and IPv6 brackets. Sites under
non-ASCII public suffixes are told apart. A hidden or changed desktop entry of
the user no longer brings the system one back. A browser whose icon cannot be
loaded shows its letter.

- fix: package the settings window (`1e84a82`)
- fix: never lose settings on a failed read or a concurrent write (`a4496f4`)
- fix: keep settings changed by another Luch process (`1ef32a2`)
- fix: show settings errors from the tray (`b6ab990`)
- fix: apply current settings to links an open picker receives (`d269d2d`)
- fix: fall back to safe settings when the file breaks under a running picker (`c4723bb`)
- fix: open the details panel when settings cannot be saved (`917a814`)
- fix: follow saved settings after a failed save (`03a5451`)
- fix: read the settings again when the window opens (`a28f183`)
- fix: hand links only to the exact browser and profile (`fccabad`)
- fix: trust only packaged browser programs (`4db4dd8`)
- fix: run launcher scripts that pick a profile as written (`6e16eb1`)
- fix: run launcher scripts that add options as written (`b456481`)
- fix: treat Firefox's lowercase -p in a script as an option (`f353a1f`)
- fix: keep each launch bound to its target and URL (`18930eb`)
- fix: keep the picker responsive while a browser answers (`30b7a5c`)
- fix: keep a launch error with its link (`3f888d2`)
- fix: forward local files by absolute URI (`6a2f546`)
- fix: confirm a forwarded link was sent (`f9ce9bc`)
- fix: hand a link over only when the picker has it (`be0706c`)
- fix: keep encoded delimiters and IPv6 brackets in the shown URL (`f3900b9`)
- fix: compare public suffixes in one normalized form (`32687a3`)
- fix: let user desktop entries mask system ones (`0d1163f`)
- fix: show the letter when an icon cannot load (`4f8daad`)

### Refactor

- refactor: split shared and Linux sources (`4c40d64`)
- refactor: resolve icons through one seam (`ef508b0`)

## [0.3.0] - 2026-12-17

### Feature

Luch moves from priority fan-out to a sequential Unwrap -> Clean -> Detect
plugin chain with two off-UI workers: the offline worker runs under a
per-thread seccomp network sandbox (`AF_UNIX` allowed; `AF_INET`/`AF_INET6`
denied at the syscall level), and the inet worker hosts opt-in online
plugins (disabled by default). The monolithic `urlclean` plugin splits into
`debounce` and `brave-clean-url` stage plugins. A minimal settings daemon
(`luch --daemon`) and settings window (`luch --settings`) manage
`~/.config/luch/settings.json` and automatically migrate legacy per-plugin
configs.

The picker is redesigned in neutral graphite Town frosted glass over
compositor blur (`ext-background-effect-v1`), with an automatic denser
fallback tint when a compositor does not advertise blur and an optional
`/usr/share/luch/niri/luch-picker.kdl` snippet (`xray false`, `saturation
0.60`) for live-window blur on niri. A full-width slim top crown displays
per-stage gel marble lights and sentence-case Inter labels; a top-aligned
rounded left history spine switches between the original URL (`0`) and
distinct URL-changing stages (`1+`, hidden when only one version exists);
a full-width bottom drawer stays visible as a slim chevron-only pull and
expands on click to a left-aligned 7-row URL anatomy table while persisting
`ui.showDissection`. Browser items gain letter mnemonics, bold hints, and a
whole-cell cyan selection card; bundled Inter, JetBrains Mono, and Luch
Labels fonts ship with installed OFL/MIT license notices.

- feat: chain model - working-URL state, trace, detected, main-level url, phase ordering (`0c38e2b`)
- feat: split urlclean into debounce and brave-clean-url stage plugins (`bfd084d`)
- feat: offline/inet workers with seccomp network sandbox (`a4ac5dc`)
- feat: QML-owned URL decomposition and presented-URL footer (`d624ffb`)
- feat: top lights subpanel with per-plugin signal lights (`82c4b10`)
- feat: variant radio pills and variant-agnostic main panel (`469ffe7`)
- feat: bottom dissection panel with contextual visibility (`8010f2f`)
- feat: minimal settings daemon with tray and panel preferences (`aa6f767`)
- feat: accessibility annotations for payload UI (`b56a4c1`)
- feat: frosted-glass picker - backdrop blur, elevation shadow, anatomy fixes (`ec4fead`)
- feat: picker visual overhaul - bundled typography, MSAA corners, marble lights (`7ca4bf3`)
- feat: finish the frosted picker and URL history rail (`822b659`)
- feat: restore compositor-blur Town glass with no-blur fallback (`fbc922d`)
- feat: adopt O1 slim crown, top-aligned spine and left-aligned anatomy (`d002d35`)
- feat: border the whole selected browser cell and bold its mnemonic (`5e62d04`)
- feat: add persistent one-line URL details handle to bottom drawer (`5b83a4d`)
- feat: use chevron-only drawer pull and match top drawer width (`58359bb`)

### Fix

Async augmentation results and processing lights now bind strictly to each
target's queue identity instead of the active cursor, preventing delayed
results for target A from contaminating target B on display, copy, or
launch. Wayland blur regions use one-shot frame-callback confirmation and
native-surface recreation replay, skip duplicate normalized rectangle
lists, and default `luch.blur` logging to `QtWarningMsg`. Text rendering
forces grayscale distance-field antialiasing inside the picker without
leaking the environment setting to launched browsers.

- fix: restore Town glass and enlarge the picker (`0f376d2`)
- fix: confirm the blur region after the first applied commit (`2450043`)
- fix: make blur logging opt-in and deduplicate blur regions (`3db2e74`)
- fix: address CodeRabbit review comments (`99c2cc3`)

### Docs

- docs: payload UI - chain model, phases, lights, pills, panels (`8b22988`)

## [0.2.0] — 2026-08-31

### Feature

Luch gains a plugin architecture: runtime-loadable `.so` plugins with
sidecar manifests augment a per-target payload (`{"original": …,
"plugins": {<id>: {…}}}`) that flows from the engine toward the UI. The
first plugin, `urlclean`, unwraps redirect wrappers and strips tracking
parameters with Brave's own data lists (debounce, query-filter,
clean-urls), offering the cleaned destination as `plugins.urlclean.url`.
Launch and copy keep using the original URL — payload-aware UI arrives
in a later round. `luch --inspect <url>` prints the roster and payload
as JSON without touching Wayland/QML. The picker also gains accessibility
annotations (named tiles, list, footer, copy control, queue chrome,
alert on errors) exposed over AT-SPI.

- feat: urlclean plugin — Brave-parity tracker stripping as first .so (`a6d44a4`)
- feat: plugin augmentation framework — .so plugins, payload pipeline, roster (`338bb59`)
- feat: URL-cleaning engine — eTLD matcher + Brave-style three-stage cleaner (`88cc0e6`)
- feat: vendor Brave URL-cleaning lists and PSL snapshot (`c23c98f`)
- feat: accessibility annotations for the picker (`b4e7b6e`)

### Fix

The footer's long-URL handling is corrected: instead of collapsing the
entire middle to a stub while the window ballooned to fit the full text,
the middle now elides only as much as needed — as two fragments around a
spaced accent-colored marker — and the tail matches the middle tone.
Surface opacity bumped 85% → 90% so labels survive busy backgrounds.
Routine transport narration dropped to the debug category so launches
stay silent.

- fix: elide footer middle only as much as needed (`25a73de`)
- fix: quiet routine transport logs to the debug category (`4c3b494`)

## [0.1.0] — 2026-08-28

### Feature

The link router arrives whole. The layer-shell picker popup lists your
installed browsers as icon tiles (digits and arrows to choose); it routes
http(s) URLs and local HTML files, shows exactly what is about to open in a
segmented footer with protected host and tail, and a copy control takes the
target as text instead of opening it. Focus follows the link: an
xdg-activation token rides every open path — the spawned child's environment
on cold start, and the browser's own remoting payload in-band for a running
instance (Mozilla `OpenURL` carries it as `STARTUP_TOKEN` in argv[0],
Chromium's singleton socket as `--xdg-activation-token=`, GTK/GApplication
`Activate` as `desktop-startup-id` in platform-data). A second `luch`
invocation while the picker is open queues its target into the same popup
(carousel badge, chevrons, indicator dots), and the whole session exits 0
when anything was routed or copied, 1 otherwise.

- feat: single-instance queue with carousel navigation (`0414fe0`)
- feat: Chromium singleton-socket transport (`7220398`)
- feat: D-Bus transport for running browser instances (`c796871`)
- feat: focus-follow via xdg-activation token (`ebbba56`)
- feat: universal target footer with copy control (`e5ba679`)
- feat: accept local HTML files as targets (`b0b855a`)
- feat: velja-style horizontal prompt (`686373d`)
- feat: desktop integration, icon, docs (`f7e9449`)
- feat: browser registry, config, and launch flow (`1d1de05`)
- scaffold: Qt6 + LayerShellQt overlay popup shell (`88240dc`)

### Fix

Child processes no longer inherit Luch's terminal (browsers used to print
into the calling tty and hold it open), no longer inherit
`QT_WAYLAND_SHELL_INTEGRATION` (Qt browsers died on launch), and manual
config entries honor `hidden: true` like scanned ones do.

- fix: honor hidden flag on manual config entries (`c31f35f`)
- fix: don't leak QT_WAYLAND_SHELL_INTEGRATION to launched apps (`3c89d59`)
- fix: detach child stdio from the terminal (`27ad570`)
- fix: render browser icons — XdgIcon is a resolver, not a visual (`3d2c61a`)

### Docs

- docs: focus-follow requires native-Wayland browsers (`d1d2da6`)
- docs: use full desktop screenshot in README (`8c443d8`)
- docs: add picker screenshot to README (`54e4257`)
- build: make xdgiconqml a required dependency (`37f44b6`)
