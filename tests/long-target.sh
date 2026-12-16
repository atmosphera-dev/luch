#!/usr/bin/env bash
# Guest Wayland integration regression: the consumer must receive the full
# original even when the picker has to elide it. Requires wtype and wl-paste.
set -euo pipefail
picker=$(realpath "$1")
fixture=$(mktemp -d "${TMPDIR:?TMPDIR must point to a writable workspace directory}/long-target.XXXXXXXX")
export XDG_CONFIG_HOME="$fixture/config" XDG_DATA_HOME="$fixture/data"
export XDG_DATA_DIRS="$fixture/data" LUCH_PLUGINS_DIR="$fixture/plugins"
export LUCH_CAPTURE="$fixture/launch" QSG_DISTANCEFIELD_ANTIALIASING=subpixel
mkdir -p "$XDG_CONFIG_HOME/luch" "$XDG_DATA_HOME" "$LUCH_PLUGINS_DIR"
cat > "$fixture/browser" <<'EOF'
#!/usr/bin/env bash
printf '%s' "$QSG_DISTANCEFIELD_ANTIALIASING" > "$LUCH_CAPTURE.env"
printf '%s' "$1" > "$LUCH_CAPTURE"
EOF
chmod +x "$fixture/browser"
printf '{"focus":{"followOnOpen":false},"browsers":[{"id":"fixture","source":"manual","name":"Capture","exec":"%s %%u"}]}' "$fixture/browser" > "$XDG_CONFIG_HOME/luch/config.json"

url='https://www.example.com/a/very/long/path/which/is/expected/to/lose/some/of/the/middle/but/keep/the/exact/selected/file/with/enough/segments/for/the/width/budget/to/show/example.html?item=42#details'
owner=
trap 'if [[ -n $owner ]]; then kill "$owner" 2>/dev/null || true; wait "$owner" 2>/dev/null || true; fi' EXIT
printf '%s' "$url" > "$fixture/expected"
printf 'Evidence: %s\n' "$fixture"
for mode in launch copy; do
    "$picker" "$url" > "$fixture/$mode.log" 2>&1 &
    owner=$!
    sleep .65
    kill -0 "$owner"
    if [[ $mode == launch ]]; then
        wtype -k Return
    else
        wtype -M ctrl -k c -m ctrl
    fi
    wait "$owner"
    owner=
    if [[ $mode == launch ]]; then
        for _ in {1..30}; do [[ -s $LUCH_CAPTURE ]] && break; sleep .05; done
        [[ $(cat "$LUCH_CAPTURE.env") == subpixel ]]
    else
        timeout 3s wl-paste -n > "$fixture/copy"
    fi
    cmp "$fixture/expected" "$fixture/$mode"
    printf '%s: %s\n' "$mode" "$(cat "$fixture/$mode")"
done
