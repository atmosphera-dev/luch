#!/usr/bin/env bash
# Guest Wayland integration regression. Requires wtype, compiled picker and
# the delay-unwrap test plugin; never launches a real browser or contacts a URL.
set -euo pipefail
picker=$(realpath "$1")
plugin=$(realpath "$2")
fixture=$(mktemp -d "$TMPDIR/queued-target.XXXXXXXX")
export XDG_CONFIG_HOME="$fixture/config" XDG_DATA_HOME="$fixture/data"
export XDG_DATA_DIRS="$fixture/data" LUCH_PLUGINS_DIR="$fixture/plugins"
export LUCH_CAPTURE="$fixture/launched"
mkdir -p "$XDG_CONFIG_HOME/luch" "$XDG_DATA_HOME" "$LUCH_PLUGINS_DIR"
cp "$plugin/delay-unwrap.so" "$LUCH_PLUGINS_DIR/"
cp "$(dirname "$0")/plugins/delay-unwrap/delayunwrapplugin.json" "$LUCH_PLUGINS_DIR/delay-unwrap.json"
cat > "$fixture/browser" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$1" >> "$LUCH_CAPTURE"
EOF
chmod +x "$fixture/browser"
printf '{"focus":{"followOnOpen":false},"browsers":[{"id":"fixture","source":"manual","name":"Capture","exec":"%s %%u"}]}' "$fixture/browser" > "$XDG_CONFIG_HOME/luch/config.json"
printf '{"plugins":{"delay-unwrap":{"enabled":true}}}' > "$XDG_CONFIG_HOME/luch/settings.json"

a='https://a.example.test/target-a'
b='https://b.example.test/target-b'
owner=
trap 'if [[ -n $owner ]]; then kill "$owner" 2>/dev/null || true; wait "$owner" 2>/dev/null || true; fi' EXIT

run_case() {
    local mode=$1 expected=$2 index=$3
    export LUCH_CAPTURE="$fixture/$mode.launched"
    "$picker" "$a" > "$fixture/$mode.log" 2>&1 &
    owner=$!
    sleep .55 # cold window focus, before the 2s fixture result
    "$picker" "$b" >> "$fixture/$mode.forward.log" 2>&1
    case $mode in
        removed) wtype -k Escape ;;
        *) wtype -M shift -k Right -m shift ;;
    esac
    sleep 1.85 # A has landed, B has not (one sequential inet worker)
    if [[ $index == a ]]; then
        wtype -M shift -k Left -m shift
    fi
    wtype -k Return
    for _ in {1..30}; do
        [[ -s $LUCH_CAPTURE ]] && break
        sleep .05
    done
    local actual
    actual=$(cat "$LUCH_CAPTURE")
    printf '%s: expected=%s actual=%s\n' "$mode" "$expected" "$actual"
    [[ $actual == "$expected" ]]
    if [[ $mode != removed ]]; then wtype -M shift -k Escape -m shift; fi
    wait "$owner"
    owner=
}

printf 'Evidence: %s\n' "$fixture"
run_case hidden "$b" b
run_case revisit "$a?delayed=1" a
run_case removed "$b" b

# Test mnemonic before creating a new clipboard owner in this session.
export LUCH_CAPTURE="$fixture/letter.launched"
"$picker" "$a" > "$fixture/letter.log" 2>&1 &
owner=$!
sleep .55
wtype -k c
wait "$owner"
owner=
for _ in {1..30}; do
    [[ -s $LUCH_CAPTURE ]] && break
    sleep .05
done
launched=$(cat "$LUCH_CAPTURE")
printf 'mnemonic launch: expected=%s actual=%s\n' "$a" "$launched"
[[ $launched == "$a" ]]

# Selecting original before the stage's no-op must survive it.
export LUCH_CAPTURE="$fixture/keyboard.launched"
"$picker" "$a" > "$fixture/keyboard.log" 2>&1 &
owner=$!
sleep 2.45
wtype -k 0
wtype -M ctrl -M alt -k c -m alt -m ctrl
sleep 1.9
kill -0 "$owner"
[[ ! -e $LUCH_CAPTURE ]]
wtype -M ctrl -k c -m ctrl
wait "$owner"
owner=
copied=$(timeout 3s wl-paste -n)
printf 'copy after no-op: expected=%s actual=%s\n' "$a" "$copied"
[[ $copied == "$a" ]]
