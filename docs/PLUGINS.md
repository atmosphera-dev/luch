# Plugin reference

[Back to the README](../README.md#plugins-and-settings)

Luch loads native plugins (`.so`, on Windows `.dll`) through `QPluginLoader`. They run as a
sequential chain over three phases, **Unwrap -> Clean -> Detect**, and each run
adds a slice of data to the target's payload.

## Discovery and manifests

Install a pair named `<id>.so` (or `<id>.dll`) and `<id>.json` in a discovery
directory. The manifest's `id` must match both file names:

```json
{
  "id": "example-cleaner",
  "title": "Example cleaner",
  "description": "Removes example tracking parameters",
  "phase": "clean",
  "inet": false
}
```

`phase` must be `unwrap`, `clean` or `detect`; a manifest with anything else is
skipped with a warning. `inet` says that the plugin uses the network and
defaults to `false`. There is no `priority`.

The first valid manifest for an ID wins, so your pair replaces a bundled one:

| Order | Directory |
| --- | --- |
| 1 | `$LUCH_PLUGINS_DIR`, if set |
| 2 | `~/.local/share/luch/plugins/` (honors `XDG_DATA_HOME`) |
| 3 | `<libdir>/luch/plugins`, fixed at build time |

On macOS:

| Order | Directory |
| --- | --- |
| 1 | `$LUCH_PLUGINS_DIR`, if set |
| 2 | `~/Library/Application Support/luch/plugins/` |
| 3 | inside `Luch.app` |

On Windows:

| Order | Directory |
| --- | --- |
| 1 | `%LUCH_PLUGINS_DIR%`, if set |
| 2 | `%LOCALAPPDATA%\luch\plugins` |
| 3 | `luch-plugins` beside `luch.exe` |

Discovery order does not affect execution order: Unwrap, then Clean, then
Detect. Within Unwrap, offline plugins run before online ones; otherwise the
order is by ID.

## Chain state and slices

`augment(chainState, priorSlices)` receives two maps. The chain state is:

```json
{
  "kind": "url",
  "url": "https://example.com/?utm_source=mail",
  "raw": "https://example.com/?utm_source=mail",
  "original": "https://example.com/?utm_source=mail"
}
```

`kind` is `url` or `htmlfile`. `url` is the current working URL, `original` the
one the target started with, and `raw` the original argument. HTML files use a
`file://` URL. If the file was passed on to an open picker, `raw` is that URL
too, in encoded form.

Each plugin runs until it settles: if it changed the URL, it runs again on its
own result, until it changes nothing or has run `maxHops` times (default 10).
Every run is a trace entry, including the last one that changed nothing.

`priorSlices` maps plugin IDs to their latest slice. Use it for data other than
the URL; the URL to work on is always `url` from the chain state.

Return a map with your own keys. The only reserved key is `url`:

- Set it only when you changed the working URL. It must be a nonempty string;
  any other value is removed with a warning and the rest of the slice is kept.
- More keys may be reserved later, but `url` will not change its meaning.

A Detect plugin can also return `verdict` and `source`, which are copied to the
payload's `detected` list. The picker treats `malicious`, `dangerous` and
`phishing` as red and any other nonempty verdict as amber.

## Payload and inspection

```sh
luch --inspect 'https://example.com/?utm_medium=social&foo=1'
```

This prints a JSON object with `roster` (each plugin found, and whether it is
enabled and loaded) and `payload`, without opening a window. A shortened
payload; the detector is made up:

```json
{
  "original": {
    "kind": "url",
    "url": "https://example.com/?utm_medium=social&foo=1",
    "raw": "https://example.com/?utm_medium=social&foo=1"
  },
  "url": "https://example.com/?foo=1",
  "detected": [
    {"plugin": "example-detector", "verdict": "malicious", "source": "example-list"}
  ],
  "trace": [
    {
      "plugin": "brave-clean-url",
      "iteration": 1,
      "data": {
        "url": "https://example.com/?foo=1",
        "strippedCount": 1,
        "strippedParams": ["utm_medium"]
      }
    }
  ]
}
```

Top-level `url` is the URL after the last change. The picker's versions are the
original plus each distinct URL in `trace`.

`--inspect` leaves out the results of online plugins: the chain stops at the
first one, and nothing after it is in the output. It may still wait for a call
that is already running before it exits.

## Workers and limits of the network filter

Plugins run on two worker threads:

| Worker | Behavior |
| --- | --- |
| Offline | The caller waits for each result. On Linux, a seccomp filter on this thread makes `socket()` fail for IPv4 and IPv6 and allows local sockets. |
| Online | No filter. The picker does not wait; the chain continues when the result arrives. |

macOS and Windows have no such filter: offline plugins use the same separate
worker there, but nothing stops them from using the network.

`augment()` is a plain blocking call on either worker. While an online plugin
works, its light shimmers. Its result goes to the target it was started for,
also when another queued target is shown. If that target was launched, copied
or dismissed meanwhile, the result is dropped; a running call is not
interrupted.

Plugins that declare `inet: true` are **disabled by default**. You can enable
one in `settings.json`. To run it on the filtered worker instead, its entry
needs both keys; `"inet": false` alone leaves it disabled:

```json
{
  "plugins": {
    "example-online-plugin": { "enabled": true, "inet": false }
  }
}
```

No setting gives network access to a plugin that did not declare it. On macOS and
Windows, turning `inet` off does not block access either: the plugin only moves to
the offline worker, which has no filter there.

The filter is not a security boundary for untrusted code. Loading and `init()`
happen on the main thread, before any filter applies. It does not cover files,
sockets opened earlier or local IPC, and if it cannot be installed Luch logs a
warning and carries on. There is no crash or process isolation. Install only
plugins you trust.

## Settings

Plugin settings are in `~/.config/luch/settings.json` (honors
`XDG_CONFIG_HOME`), on macOS in `~/Library/Preferences/luch/settings.json`, on
Windows in `%LOCALAPPDATA%\luch\settings.json`:

```json
{
  "maxHops": 10,
  "plugins": {
    "debounce": { "enabled": false },
    "example-online-plugin": { "enabled": true }
  }
}
```

- A plugin without an entry is enabled if it is offline and disabled if it is
  online. Its whole entry is passed to `init()`, so it can hold keys of its own.
- `maxHops` is at least 1.
- The tray and the settings window have no per-plugin switches; edit the file.
- Plugins are loaded and given their keys when a picker starts. For each further
  link, an open picker checks `enabled` and `inet` again for the plugins it has
  loaded. One that is now disabled is skipped, and so is one running on the online
  worker that now has `"inet": false`; both run again once they are allowed.
  Loading another plugin, or passing on changed keys of its own, needs a new
  picker.
- If the file is broken, no entry applies: offline plugins are on, except those
  an older file below turns off, and online plugins are off until it is fixed. See the
  [README](../README.md#plugins-and-settings).

Older `plugins/<id>.json` files next to `settings.json` still count for IDs
without an entry here. The daemon copies them into `settings.json` when it starts. While
`settings.json` is broken, only the plugins they turn off count.

## Bundled plugins and lists

| Plugin | Phase | Slice data |
| --- | --- | --- |
| `debounce` | Unwrap, offline | `debounced`; `url` and `debouncedFrom` when changed; `shortener` when the host matches a known wrapper, even if nothing was unwrapped |
| `brave-clean-url` | Clean, offline | `strippedCount`, `strippedParams`; `url` when changed |

Both return an empty slice for HTML files. They read their lists from
`$LUCH_LISTS_DIR` if set, else from `~/.config/luch/lists/` if it exists, else
from the installed `<datadir>/luch/lists`. On macOS, the last two are
`~/Library/Preferences/luch/lists/` and the copy in `Luch.app`; on Windows,
`%LOCALAPPDATA%\luch\lists` and `lists` beside `luch.exe`. The lists are in
[`assets/lists/`](../assets/lists/) (MPL-2.0); refresh them with
[`tools/update-lists.sh`](../tools/update-lists.sh).

## Writing a plugin

Build a Qt plugin against the installed `<includedir>/luch/luchaugmenter.h`
(in the source tree:
[`src/pluginapi/luchaugmenter.h`](../src/pluginapi/luchaugmenter.h)).
Implement `LuchTargetAugmenter` on a `QObject`. The
[`debounce` plugin](../src/plugins/debounce/debounceplugin.h) is a small
example; its build target is in [`CMakeLists.txt`](../CMakeLists.txt).

`init(userConfig)` is called once after loading. `augment()` must be fast and
must not throw. Put the library and its manifest in a discovery directory.

Before 1.0 the interface may still change, with a new IID for each breaking
change. Build with the header and the Qt version of the Luch you use.
