#!/bin/sh
# assets/luch.ico is what tools/make-ico.sh makes of the current PNG files.
set -eu
work=$(mktemp -d "${TMPDIR:-/tmp}/luch-make-ico.XXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir "$work/tools" "$work/assets"
cp "$1/tools/make-ico.sh" "$work/tools/"
cp "$1"/assets/luch-*.png "$work/assets/"
sh "$work/tools/make-ico.sh"
cmp "$work/assets/luch.ico" "$1/assets/luch.ico"
