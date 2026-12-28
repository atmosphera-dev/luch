# Luch (Луч)

**Choose which browser opens each link.**

Luch is a link router for Linux/Wayland and macOS, with a Windows version on the
way. Set it as your
`http`/`https` handler and links from other apps open a fast, centered picker
above everything. Choose a browser or a profile you configured, and Luch sends
the link there.

Named after the Soviet Luch Satellite Data Relay Network: it intercepts
a signal (a link click) and relays it to the right destination.

![Luch picker](assets/screenshot.png)

*Screenshot of an earlier version.*

## Features

- Finds installed browsers; profiles and custom commands can be added.
- Unwraps redirect links and strips tracking parameters locally with bundled
  Brave lists.
- Keeps every version of the URL: footer, launch and copy use the one you
  select.
- Shows what each plugin did and how the URL is built.
- Queues further links in the open picker instead of opening a second one.
- Works with the keyboard or the mouse, and is annotated for assistive tools.
- Passes focus to the receiving browser, on Linux with Wayland activation
  tokens.
- Keeps online plugins off until you enable them; both bundled plugins work
  offline.

## Requirements and status

On Linux, Luch is Wayland-only: the compositor must support
`zwlr_layer_shell_v1`, as niri, mangowc and KDE Plasma do. X11 and stock GNOME
are not supported.

On macOS, it needs Apple Silicon and macOS 14.4 or later; see [macOS](#macos).

There is no Windows release yet. You can build a zip for Windows 11 on x64; it
has not been tried widely. See [Windows](#windows).

The other sections describe Linux where the systems differ.

There is no rules engine yet: `rules[]` in the config is reserved and ignored.
No phishing detector is bundled.

## Download

Each [release](https://github.com/atmosphera-dev/luch/releases) has these files:

| File | For |
| --- | --- |
| `Luch-<version>-macos-arm64.zip` | Macs with Apple Silicon, macOS 14.4 or later; see [Install and first run](#install-and-first-run) |
| `luch-<version>-1-x86_64.pkg.tar.zst` and `qt6-xdgiconqml-<version>-1-x86_64.pkg.tar.zst` | Up-to-date Arch Linux on x86_64 |

There is no download for Windows yet; see [Windows](#windows).

On Arch, install both packages together:

```sh
sudo pacman -U luch-*.pkg.tar.zst qt6-xdgiconqml-*.pkg.tar.zst
```

They are built against the Qt that Arch ships on the day of the release. After
a later Qt update, use the `luch` package from the AUR, which builds on your
system. On other Linux distributions, build from source.

Maintainers: see [how to release](docs/RELEASING.md).

## Build and install

| Dependency | Needed for |
| --- | --- |
| C++20 compiler, CMake 3.21+, pkg-config | Building |
| Qt 6.5+ | Core, DBus, Gui (with private headers), Network, Quick, Widgets, WaylandClient, WaylandScannerTools |
| `layer-shell-qt` | Showing the picker above other windows |
| `wayland` (client headers, `wayland-scanner`), `wayland-protocols` | The `xdg-activation-v1` and `ext-background-effect-v1` protocols |
| `xdgiconqml` | Browser icons (the `XdgIcon` QML module, also needed at runtime) |
| `libseccomp` | The offline plugin worker's network filter |

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
sudo cmake --install build
```

Without `-DBUILD_TESTING=OFF` the tests are built too. They also need Qt Test,
Qt Quick Test, `wayland-server` and `dbus-run-session`.

Optional: with `wl-clipboard` installed, a copied URL survives the picker
exiting. A browser without a usable icon is shown as a letter.

Try the picker, then make it the handler for links from other apps:

```sh
luch 'https://example.com/?utm_source=newsletter'
luch --set-default
```

Installing never changes your default handler. `--set-default` wraps
`xdg-mime default luch.desktop x-scheme-handler/http x-scheme-handler/https`.

## macOS

### Build and package

You need Xcode, CMake, Ninja and Qt 6.6 or later for macOS; tested with Xcode
27.2 and Qt 6.12.1. Packaging also needs the `sbom` directory that comes with the
official Qt builds, because its license records go into the app.

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_PREFIX_PATH="$HOME/Qt/6.12.1/macos"
cmake --build build
ctest --test-dir build --output-on-failure
sh tools/package-macos.sh build dist
```

The last command writes `Luch-<version>-macos-arm64.zip` and its SHA-256 file
to `dist`. The app in it contains Qt and both bundled plugins.

### Install and first run

1. Unzip the file and move `Luch.app` to the Applications folder.
2. Open Luch. The app is signed ad hoc and not notarized, so macOS blocks a
   downloaded copy the first time.
3. If you trust the copy, open System Settings > Privacy & Security, scroll
   down and click Open Anyway, then confirm with Open. Apple describes this in
   [Safely open apps on your Mac](https://support.apple.com/en-us/102445).

### In the menu bar

Opening Luch puts its icon in the menu bar and leaves it running. The menu has
two settings, "Make Luch the default browser" and "Quit Luch". Open Luch once
more, from Finder or Spotlight, to get the settings window, for example when the
icon is hidden behind the notch. Closing that window, also with Cmd+W or Cmd+Q,
keeps the icon.

Links work without the icon too: each one opens the picker, also after you quit
Luch. The icon does not come back by itself after a restart.

### Make it the default browser

Choose "Make Luch the default browser" in the menu and confirm. You can also
open System Settings > Desktop & Dock and choose Luch under "Default web
browser", or run:

```sh
/Applications/Luch.app/Contents/MacOS/Luch --set-default
```

macOS may ask you to confirm; the command waits up to five minutes for an
answer and stops if you decline. It prints the resulting handlers and fails
unless Luch handles both `http` and `https`. Luch never does this on its own.

### Use

Luch has no Dock icon and is not in the Cmd+Tab list. For the settings, open
Luch from Finder or Spotlight, or run it with `--settings`.

The options under [Usage](#usage) work with
`/Applications/Luch.app/Contents/MacOS/Luch` in place of `luch`. `--daemon` does
the same as opening Luch; if the icon is there already, it says so and exits.
If macOS delivers a link to the running menu bar or settings process, that
process starts a picker for it.

The picker lists the apps that macOS reports for web links, or for HTML files.
In `config.json`, the `exec` of a manual entry is either the full path of an
`.app` or a command line, for example for a Firefox profile:
`/Applications/Firefox.app/Contents/MacOS/firefox -P work %u`.
`focus.followOnOpen` decides whether a chosen `.app` comes to the front. It has
no effect on entries with a command line.

| # | Files | Location |
|---|---|---|
| 1 | `config.json`, `settings.json` | `~/Library/Preferences/luch/` |
| 2 | Your own plugins | `~/Library/Application Support/luch/plugins/` |

### Limits

- The signature is ad hoc: no Developer ID and no notarization.
- There is no network sandbox for plugins. Offline plugins run on their own
  worker, but macOS does not stop them from using the network. The bundled
  plugins make no requests.
- Apple Silicon only.

## Windows

There is no Windows release yet, and few people have tried this version. It is
for Windows 11 and Windows Server 2025 on x64.

### Build the zip

You need Visual Studio 2022 or its Build Tools with C++, CMake, Ninja, Git,
PowerShell 7.4 or later, and Qt 6.12.1 for MSVC 2022 64-bit from the official Qt
builds. In the "x64 Native Tools Command Prompt for VS 2022":

```bat
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_PREFIX_PATH=C:/Qt/6.12.1/msvc2022_64
cmake --build build
ctest --test-dir build --output-on-failure
pwsh tools/package-windows.ps1 build dist
pwsh tools/check-windows-package.ps1 dist/Luch-<version>-windows-x64.zip build
```

This writes the zip and its SHA-256 file to `dist`. The last command unpacks the
zip and starts Luch from it a few times; its windows appear for a moment.

### Unpack and start

1. Unpack the zip to a folder where it can stay, for example
   `C:\Users\<you>\AppData\Local\Programs`. "Extract All" does not accept
   `%LOCALAPPDATA%`, so write the path out. Everything is in one folder, `Luch`.
   There is nothing to install, and you do not need to be an administrator.
2. Open `luch.exe` in it; Explorer usually shows it as `luch`. The program is not
   signed, so Windows may stop a downloaded copy with "Windows protected your PC".
3. If you trust the copy, click "More info", then "Run anyway".

Luch opens no window. Its icon is in the notification area of the taskbar, maybe
behind the arrow there. Click it for the settings window, or open `luch.exe`
again. The menu of the icon has two settings, "Make Luch the default browser" and
"Quit Luch".

Links work without the icon too: each one opens the picker. The icon does not
come back by itself after a restart.

### Choose Luch as the default browser

Windows lets only you choose the default browser. "Make Luch the default browser"
in the menu registers Luch for your account and opens the settings of Windows;
press "Set default" for Luch there. You can also open Settings > Apps > Default
apps > Luch yourself. The button also chooses Luch for `.htm` and `.html` files, not
for `.xhtml`; you can change each of them on the same page.

With the first link and the first HTML file, Windows may ask once more which app to
use: choose Luch and "Always".

`luch.exe --set-default` does the same. It succeeds only if Luch is the default
for both `http` and `https`, so it fails the first time: choose Luch, then run it
again to check.

If you move the folder, open `luch.exe` once in its new place. Until then, links
open nothing.

### Use it

The picker lists the browsers that are registered in Windows. The options under
[Usage](#usage) work with `luch.exe` in place of `luch`. It is not a console
program, so the prompt can come back before its output; in a batch file, use
`start /wait`.

In `config.json`, the `exec` of a manual entry is the full path of a program or a
command line, for example for a Firefox profile:

```json
"exec": "\"C:\\Program Files\\Mozilla Firefox\\firefox.exe\" -P work %u"
```

Batch files (`.bat`, `.cmd`) and `cmd.exe` are refused, because Windows could run
parts of a link as commands.

| # | Files | Location |
|---|---|---|
| 1 | `config.json`, `settings.json` | `%LOCALAPPDATA%\luch\` |
| 2 | Your own plugins | `%LOCALAPPDATA%\luch\plugins\` |

### Remove it

1. Choose "Quit Luch" in the menu of the icon.
2. Run `luch.exe --unregister`, before you delete the folder. It removes Luch
   from the browsers that Windows offers.
3. Choose another default browser in the settings of Windows.
4. Delete the folder `Luch` and, if you do not need your settings any more,
   `%LOCALAPPDATA%\luch`.

### Limits on Windows

- The program is not signed.
- There is no network filter for plugins. Offline plugins run on their own
  worker, but Windows does not stop them from using the network. The bundled
  plugins make no requests.
- Nothing is blurred behind the picker. Its background is darker instead, and what is
  behind it still shows through.
- Touch and pen are not tried yet: a tap next to the picker may not close it.
- x64 only.
- Browsers that come only from the Microsoft Store are not listed.

## Usage

```sh
luch <url|html-file>...   # show the picker for URLs or local HTML files
luch --inspect <url>      # print plugin roster + payload as JSON (no GUI)
luch --daemon             # tray icon with the settings toggles
luch --settings           # open the settings window (no daemon needed)
luch --set-default        # register as the http/https handler
luch --unregister         # take that back (Windows only)
luch --version
```

Targets are http(s) URLs and local HTML files (`text/html`,
`application/xhtml+xml`), given as a path or a `file://` URI. Anything else is
refused with a message.

| Key | Action |
| --- | --- |
| Letter under a browser | Launch it |
| `Left` / `Right`, then `Enter` or `Space` | Select a browser and launch it |
| `0`, `1`-`9` | Select the original URL, or one of the next nine versions |
| `Up` / `Down` | Step through all versions |
| `Ctrl+C` | Copy the selected URL |
| `Esc` | Dismiss the current target |
| `Shift+Left` / `Shift+Right` | Move between queued targets |
| `Shift+Esc` | Dismiss the whole queue |

Clicking works too, including the copy glyph next to the target line. That
line always shows what is about to be opened: host and filename are never
truncated, long paths collapse in the middle or wrap.

Running `luch` again while the picker is open adds the target to its queue,
shown with a counter and arrows. Launching, copying or dismissing one target
leaves the others. A launch you already chose still completes if you dismiss
the picker right after; if it fails while the target is still shown, the
picker says so and you can choose again.

Exit codes: `0` a browser was launched, the target was copied, or the target
was passed to an open picker; `1` dismissed without launching; `2` the target
was not routable.

### Optional niri frost

The picker uses compositor blur (`ext-background-effect-v1`) when available,
and a denser graphite tint otherwise.

By default niri blurs the wallpaper behind the picker. To let the blurred
windows behind it show through and tone down the backdrop color, add this
line at the top level of your niri config:

```kdl
include optional=true "/usr/share/luch/niri/luch-picker.kdl"
```

For a custom prefix, use the installed path (for example,
`/usr/local/share/luch/niri/luch-picker.kdl`). The rule only affects the Luch
picker and does not force blur on. Remove the include line to use your normal
niri settings again.

## Config

`~/.config/luch/config.json` (honors `XDG_CONFIG_HOME`) is yours to edit. Luch
creates it with defaults if it is missing and never changes it afterwards:

```json
{
  "version": 1,
  "ui": { "accent": "cyan", "theme": "light" },
  "browsers": [
    {
      "id": "firefox-work",
      "name": "Firefox (Work)",
      "exec": "firefox -P work %u",
      "icon": "firefox",
      "source": "manual",
      "hidden": false
    }
  ],
  "rules": [],
  "focus": { "followOnOpen": true }
}
```

- The picker lists every desktop entry that handles `x-scheme-handler/http`,
  or `text/html` / `application/xhtml+xml` for HTML files.
- `browsers[]` entries with `"source": "manual"` are added to the list:
  browser profiles, remote browsers, anything with an Exec line. `%u` receives
  the selected URL (a `file://` URI for HTML files), `%f` the file path. Give
  each one its own `id`; one that repeats a listed browser's is not added.
- An entry with `"hidden": true` is not shown. To hide an installed browser,
  use its desktop file name without `.desktop` as the `id`.
- `focus.followOnOpen` (default `true`): see
  [Focus and running browsers](#focus-and-running-browsers).
- `ui` and `rules[]` are not used yet.

If the file cannot be read or is not valid JSON, Luch logs a warning and uses
the defaults, so manual entries are missing until you fix it.

### Hiding and replacing desktop entries

Desktop entries follow the XDG rules: the first directory that has an entry
owns it, usually `~/.local/share/applications` before the system ones. Your
copy replaces the system copy even if it is not shown itself. So `Hidden=true`,
`NoDisplay=true`, or a link to `/dev/null` in your directory removes that
browser from the picker. An entry in a subdirectory is named with dashes:
`vendor/browser.desktop` is `vendor-browser`.

## Focus and running browsers

After you pick, Luch asks the compositor for an `xdg-activation-v1` token and
attaches it to the launch, so the receiving window can take focus. This needs a
browser that **runs native Wayland** and uses the token, such as Firefox or
Chromium. For a Chromium-family browser that defaults to X11, add
`--ozone-platform=wayland` to its command, or to a flags file such as
`~/.config/chromium-flags.conf` if your package reads one.

If the browser is already running, Luch can hand it the link directly instead
of starting the command. It does so only when it knows exactly what the
command would do:

| Browser | Handed over when |
| --- | --- |
| Chromium, Chrome, Brave | The only options are `--incognito`, `--new-window`, `--profile-directory=`, `--user-data-dir=` with an absolute path, and `--`; and no flags file or environment variable adds others |
| Firefox, LibreWolf, Thunderbird | The command names a profile with `--profile <absolute path>`, or with `-P <name>` and only one profile has that name; the only other options are `--private-window`, `--new-window` and `--new-tab` |
| Other apps | The desktop entry says `DBusActivatable=true` and the command is just the program and the URL |

The first two rows also need the browser's own program, in the directory where
its package installs it. A launcher script there that adds options of its own is
run as written. Luch sees only options written in the script, not those from
other files or variables. If you customized it that way, add a `config.json` entry with `env` in front of your
full command, for example `env chromium --profile-directory=Work %u`; it is
always run as written. Each link goes only to the browser and profile you
picked, with all of its options.

In every other case Luch runs the command as written: wrapper scripts, `env`,
Flatpak, Snap, Firefox without a named profile, or a browser that is not
running. Most browsers then pass the link to their open window themselves. Luch
also runs the command if the running browser does not confirm the link. A
browser that was only slow to answer can then open it twice, but the link is
not lost.

Set `focus.followOnOpen` to `false` to always run the command, without a token.

On macOS and Windows there is no such hand-over: Luch opens the app or runs the
command you picked.

## Plugins and settings

Plugins process a target in order: **Unwrap -> Clean -> Detect**.

| Bundled plugin | What it does |
| --- | --- |
| `debounce` | Takes the destination out of redirect links, from the URL itself |
| `brave-clean-url` | Removes tracking parameters and applies Brave's clean-URL rules |

Both work offline with vendored Brave lists and a public-suffix-list snapshot
(`assets/lists/`, MPL-2.0; refresh with `tools/update-lists.sh`). Plugins that
declare network use are disabled until you enable them. The
[plugin reference](docs/PLUGINS.md) covers discovery, the payload format, the
workers and their limits, and writing your own.

`~/.config/luch/settings.json` holds what Luch itself stores:

```json
{
  "ui": { "showDissection": false },
  "maxHops": 10,
  "logPayload": false,
  "plugins": { "debounce": { "enabled": true } }
}
```

- `ui.showDissection` keeps the bottom drawer open. The drawer's handle, the
  tray and `luch --settings` all change it.
- `logPayload` logs the payload of each target. It contains your URLs.
- `maxHops` and `plugins` are explained in the plugin reference.

You can edit this file at any time, also while the daemon runs. Each change
Luch makes rereads the file, changes only that one setting, keeps keys it does
not know, and replaces the file in one step. A running picker notices your
edits when it stores a change or receives another link; the tray when its menu
or settings window opens; the window of `luch --settings` when it stores a change
or is restarted. Some plugin changes
[need a new picker](docs/PLUGINS.md#settings).

Luch's own processes never overwrite each other's settings. An edit saved in
another program at the same instant as a Luch change can be lost, so check the
file after editing while Luch is in use.

If the file is broken (unreadable, not valid JSON, or `ui` or `plugins` is not
an object), Luch never overwrites it. It uses the defaults, which also means
your plugin overrides do not apply, and shows the error in the settings window,
from the tray, and in the picker unless a failed launch or a dangerous link has
something more urgent to say there. Changes are refused until you fix or remove
the file; then they work again without a restart.

The daemon is optional. Its tray icon needs a StatusNotifier host; without
one, use `luch --settings`.

## The picker UI

- **Top drawer** - one light per loaded plugin, in chain order: dim (queued),
  shimmer (working), green (nothing found or changed), amber (found or
  changed), red (dangerous). Green is not a safety verdict.
- **URL history rail** - the original is always version 0. Each distinct URL
  the chain produces adds the next number. The rail appears when there is a
  choice, scrolls for longer histories, and opens at the selected version. A
  new version is selected automatically.
- **Bottom drawer** - the parts of the URL: scheme, host, domain, port, path,
  query and fragment. Only its handle shows until you open it. Escapes that
  would change the meaning, such as `%2F`, stay as written; launch and copy
  always use the exact URL.
- A dangerous verdict from a detector plugin opens the bottom drawer and shows
  "Flagged by ...". It does not block launching.

Lists, buttons, versions, lights and the full URL have accessible names, roles
and actions; errors and warnings are announced as alerts.

## Picker verification

Configure without `-DBUILD_TESTING=OFF`, then run
`ctest --test-dir build --output-on-failure`
inside the project VM with its disk-backed `TMPDIR`. The QML
fixtures are in `tests/qml`; the Wayland render-loop probe is built from
`tests/blur-sync`. Exercise `--scenario startup`, `idle`, and `resize` under
both `QSG_RENDER_LOOP=threaded` and `QSG_RENDER_LOOP=basic`.
In the isolated guest's Wayland session, run
`bash source/tests/queued-target.sh build/luch build/tests` to exercise
version selection, copy, and delayed queued results at the browser
launch boundary. This test uses `wtype` and `wl-paste`; it does not
open a real browser.

## License

GPL-3.0-or-later - see [LICENSE](LICENSE). REUSE-compliant via
[REUSE.toml](REUSE.toml).
