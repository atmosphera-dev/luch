#!/bin/sh
# Regenerate the Windows icon, assets/luch.ico, from assets/luch-*.png. Windows
# reads PNG files inside of an icon.
#
#   sh tools/make-ico.sh
set -eu

assets=$(cd "$(dirname "$0")/../assets" && pwd)
sizes='256 128 64 48 32'

byte() { printf "\\$(printf '%03o' "$1")"; }
word() { byte $(($1 & 255)); byte $(($1 >> 8 & 255)); }
long() { word $(($1 & 65535)); word $(($1 >> 16)); }

count() { echo $#; }

directory() {
    images=$(count $sizes)
    word 0
    word 1 # an icon
    word "$images"
    offset=$((6 + 16 * images))
    for size in $sizes; do
        length=$(($(wc -c <"$assets/luch-$size.png")))
        byte $((size % 256)) # 0 means 256
        byte $((size % 256))
        byte 0
        byte 0
        word 1
        word 32
        long "$length"
        long "$offset"
        offset=$((offset + length))
    done
}

{
    directory
    for size in $sizes; do
        cat "$assets/luch-$size.png"
    done
} >"$assets/luch.ico.new"
mv "$assets/luch.ico.new" "$assets/luch.ico"
