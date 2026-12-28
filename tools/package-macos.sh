#!/bin/sh
# Turn the built Luch.app into a zip that runs on another Mac: add Qt and its
# license notices, sign ad hoc, check the result.
#
#   sh tools/package-macos.sh <build-dir> <out-dir>
#
# Writes Luch-<version>-macos-arm64.zip and its .sha256 file to <out-dir>.
set -eu

# Qt prefix the build directory was configured with.
qt_prefix() {
    config=$(sed -n 's/^Qt6_DIR:[A-Z]*=//p' "$1/CMakeCache.txt")
    [ -n "$config" ] || { echo "no Qt6_DIR in $1/CMakeCache.txt" >&2; return 1; }
    (cd "$config/../../.." && pwd)
}

# The macdeployqt report covers the SQL drivers removed right after it, so
# show it only on failure. The bundle check judges the result.
deploy_qt() {
    # The build tree's qt.conf names its own directory. Qt finds the plugins
    # and QML modules inside a bundle without one.
    rm -f "$app/Contents/Resources/qt.conf"
    if ! "$qt/bin/macdeployqt" "$app" "-qmldir=$repo/ui" -no-codesign \
        "-executable=$app/Contents/PlugIns/luch/debounce.so" \
        "-executable=$app/Contents/PlugIns/luch/brave-clean-url.so" \
        >"$stage/macdeployqt.log" 2>&1; then
        cat "$stage/macdeployqt.log" >&2
        return 1
    fi
    # Luch has no database. These link to libraries that are not on the Mac.
    rm -rf "$app/Contents/PlugIns/sqldrivers"
}

# License identifiers in Qt's records, without those whose text is inside them.
qt_license_ids() {
    sed -n 's/^PackageLicenseConcluded: //p' "$@" | tr -d '()' | tr ' ' '\n' \
        | grep -vE '^(AND|OR|WITH|NOASSERTION|NONE|LicenseRef-.*)?$' | sort -u
}

add_qt_licenses() {
    licenses=$app/Contents/Resources/licenses/qt
    mkdir -p "$licenses"
    cp "$repo"/packaging/qt-licenses/*.txt "$licenses/"
    for module in qtbase qtdeclarative qtsvg; do
        cp "$qt/sbom/$module-$qt_version.spdx" "$licenses/"
    done
    for id in $(qt_license_ids "$licenses"/*.spdx); do
        [ -f "$licenses/$id.txt" ] || { echo "missing Qt license text: $id" >&2; return 1; }
    done
}

sign() {
    /usr/bin/codesign --force --timestamp=none --sign - "$@" 2>>"$stage/codesign.log" || {
        cat "$stage/codesign.log" >&2
        return 1
    }
}

# Nested code first: a signature covers the signatures inside it.
sign_app() {
    find "$app/Contents/PlugIns" "$app/Contents/Resources" -type f \
        \( -name '*.dylib' -o -name '*.so' \) >"$stage/plugins"
    while IFS= read -r file; do sign "$file"; done <"$stage/plugins"
    for framework in "$app"/Contents/Frameworks/*; do sign "$framework"; done
    sign "$app"
}

main() {
    [ $# -eq 2 ] && [ -d "$1/Luch.app" ] || {
        echo "usage: $0 <build-dir> <out-dir>" >&2
        exit 2
    }
    repo=$(cd "$(dirname "$0")/.." && pwd)
    build=$(cd "$1" && pwd)
    mkdir -p "$2"
    out=$(cd "$2" && pwd)
    qt=$(qt_prefix "$build")
    qt_version=$("$qt/bin/qmake" -query QT_VERSION)

    stage=$(mktemp -d "$out/.package.XXXXXX")
    trap 'rm -rf "$stage"' EXIT
    trap 'exit 1' HUP INT TERM
    app=$stage/Luch.app
    /usr/bin/ditto "$build/Luch.app" "$app"
    version=$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$app/Contents/Info.plist")
    name=Luch-$version-macos-arm64.zip

    deploy_qt
    add_qt_licenses
    sign_app
    sh "$repo/tools/check-macos-bundle.sh" "$app"

    # Signatures live in the files, so leave extended attributes out: other unzip
    # tools would turn them into stray files that break the signature.
    /usr/bin/ditto -c -k --norsrc --noextattr --noqtn --keepParent "$app" "$stage/$name"
    (cd "$stage" && /usr/bin/shasum -a 256 "$name" >"$name.sha256")
    mv "$stage/$name" "$stage/$name.sha256" "$out/"
    echo "wrote $out/$name"
}

# The tests source this file for its functions.
case ${0##*/} in
    package-macos.sh) main "$@" ;;
esac
