#!/bin/sh
# Regenerate the macOS menu bar icon, assets/luch-tray-*.png, from
# assets/luch.svg: the emblem without its tile, black on transparent. macOS
# recolors it for light and dark menu bars. Needs rsvg-convert.
#
#   sh tools/make-tray-icon.sh
set -eu

assets=$(cd "$(dirname "$0")/../assets" && pwd)
style=$(mktemp)
trap 'rm -f "$style"' EXIT

# The lines of the app icon are a fifth of a pixel wide at this size, so they
# are drawn heavier. The shapes stay the same.
cat >"$style" <<'CSS'
rect { display: none }
[stroke] { stroke: #000 }
circle[stroke] { stroke-width: 14 }
path[stroke] { stroke-width: 18 }
circle:not([stroke]) { fill: #000 }
CSS

# The emblem reaches from the top edge down to y = 207 and is centered at
# x = 128: this square of the drawing holds it.
left=24
side=208

# 18 pt at 1x and 2x
for pixels in 18 36; do
    zoom=$(awk "BEGIN { print $pixels / $side }")
    offset=$(awk "BEGIN { print -$left * $zoom }")
    rsvg-convert --stylesheet "$style" --zoom "$zoom" --left="$offset" \
        --page-width "$pixels" --page-height "$pixels" \
        "$assets/luch.svg" -o "$assets/luch-tray-$pixels.png"
done
