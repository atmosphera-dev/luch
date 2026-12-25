#!/bin/sh
# tools/make-icns.sh --iconset replaces an iconset left by an earlier run.
# A stand-in for rsvg-convert keeps this independent of the renderer.
set -eu
work=$(mktemp -d "${TMPDIR:-/tmp}/luch-make-icns.XXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir "$work/bin" "$work/tools" "$work/assets"
cp "$1/tools/make-icns.sh" "$work/tools/"
cp "$1/assets/luch.svg" "$work/assets/"
cat >"$work/bin/rsvg-convert" <<'SH'
#!/bin/sh
while [ "$1" != -o ]; do shift; done
echo png >"$2"
SH
chmod +x "$work/bin/rsvg-convert"
export PATH="$work/bin:$PATH" TMPDIR="$work"

sh "$work/tools/make-icns.sh" --iconset >/dev/null
ls "$work/luch.iconset" >"$work/first"
[ "$(grep -c '^icon_.*\.png$' "$work/first")" -eq 10 ]
touch "$work/luch.iconset/stale.png"
sh "$work/tools/make-icns.sh" --iconset >/dev/null
ls "$work/luch.iconset" | diff "$work/first" -
