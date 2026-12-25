#!/usr/bin/env bash
# Run with a private sway session: bash tests/settings-window.sh <luch>
set -euo pipefail

luch=$(realpath "$1")
fixture=$(mktemp -d "$TMPDIR/settings-window.XXXXXXXX")
settings_pid=

cleanup() {
    if [[ -n "$settings_pid" ]]; then
        kill "$settings_pid" 2>/dev/null || true
        wait "$settings_pid" 2>/dev/null || true
    fi
    rm -rf "$fixture"
}
trap cleanup EXIT

is_settings_window_open() {
    swaymsg -t get_tree | grep -E '"name": "luch .* settings"' >/dev/null
}

XDG_CONFIG_HOME="$fixture" "$luch" --settings >"$fixture/luch.log" 2>&1 &
settings_pid=$!
for _ in {1..100}; do
    if ! kill -0 "$settings_pid" 2>/dev/null; then
        cat "$fixture/luch.log" >&2
        exit 1
    fi

    if is_settings_window_open; then
        swaymsg -q '[title="^luch .* settings$"] kill'
        wait "$settings_pid"
        settings_pid=
        printf 'Packaged settings window appeared and closed normally.\n'
        exit 0
    fi
    sleep .1
done

printf 'No settings window appeared.\n' >&2
cat "$fixture/luch.log" >&2
exit 1
