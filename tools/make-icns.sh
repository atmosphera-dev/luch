#!/bin/sh
# Regenerate assets/luch.icns from assets/luch.svg.
#
# Renders the required Apple iconset sizes with rsvg-convert, then packs
# them with iconutil. iconutil is macOS-only; on a Linux dev box produce the
# .iconset here and run `iconutil` on the macOS guest/host:
#
#   sh tools/make-icns.sh            # on macOS: full luch.icns
#   sh tools/make-icns.sh --iconset  # Linux: luch.iconset only (then iconutil on mac)
set -eu

SRC="$(dirname "$0")/../assets/luch.svg"
OUT="$(dirname "$0")/../assets/luch.icns"
ICONSET="$(mktemp -d)/luch.iconset"
mkdir -p "$ICONSET"

# name        pixels
render() { rsvg-convert -w "$2" -h "$2" "$SRC" -o "$ICONSET/$1"; }

render icon_16x16.png      16
render icon_16x16@2x.png   32
render icon_32x32.png      32
render icon_32x32@2x.png   64
render icon_128x128.png    128
render icon_128x128@2x.png 256
render icon_256x256.png    256
render icon_256x256@2x.png 512
render icon_512x512.png    512
render icon_512x512@2x.png 1024

if [ "${1:-}" = "--iconset" ]; then
    DEST="$(dirname "$0")/../luch.iconset"
    rm -rf "$DEST"
    cp -R "$ICONSET" "$DEST"
    echo "wrote luch.iconset (run: iconutil -c icns luch.iconset -o $OUT)"
else
    iconutil -c icns "$ICONSET" -o "$OUT"
    echo "wrote $OUT"
fi
