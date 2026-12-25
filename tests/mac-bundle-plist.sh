#!/bin/sh
# The built app declares everything System Settings requires before it lists an
# app under "Default web browser": both web schemes and both HTML types.
set -eu
plist=$1/Contents/Info.plist

# expect <key path> <json>
expect() {
    found=$(/usr/bin/plutil -extract "$1" json -o - "$plist")
    [ "$found" = "$2" ] || { echo "$1: expected $2, found $found"; exit 1; }
}

expect CFBundleURLTypes.0.CFBundleURLSchemes '["http","https"]'
expect CFBundleDocumentTypes.0.LSItemContentTypes '["public.html","public.xhtml"]'
