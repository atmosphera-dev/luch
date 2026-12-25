#!/bin/sh
# What macOS reads from the built app.
set -eu
plist=$1/Contents/Info.plist

# expect <key path> <json|raw> <value>
expect() {
    found=$(/usr/bin/plutil -extract "$1" "$2" -o - "$plist" || true)
    [ "$found" = "$3" ] || { echo "$1: expected $3, found $found"; exit 1; }
}

# System Settings lists an app under "Default web browser" only with both web
# schemes and both HTML types.
expect CFBundleURLTypes.0.CFBundleURLSchemes json '["http","https"]'
expect CFBundleDocumentTypes.0.LSItemContentTypes json '["public.html","public.xhtml"]'

# No Dock icon, so the picker opens above full-screen apps.
expect LSUIElement raw true
