#!/bin/sh
# The packaged zip unpacks to a signed, self-contained app with its licenses.
set -eu
repo=$1
build=$2
work=$(mktemp -d "${TMPDIR:-/tmp}/luch-package.XXXXXX")
trap 'rm -rf "$work"' EXIT

. "$repo/tools/package-macos.sh"

cat >"$work/sample.spdx" <<'SPDX'
PackageLicenseConcluded: LicenseRef-Qt-Commercial OR GPL-3.0-only WITH Qt-GPL-exception-1.0
PackageLicenseConcluded: (MIT AND Zlib) OR GPL-3.0-only
PackageLicenseConcluded: NOASSERTION
PackageLicenseDeclared: BSL-1.0
SPDX
ids=$(qt_license_ids "$work/sample.spdx" | tr '\n' ' ')
[ "$ids" = 'GPL-3.0-only MIT Qt-GPL-exception-1.0 Zlib ' ] || {
    echo "wrong license identifiers: $ids"
    exit 1
}

sh "$repo/tools/package-macos.sh" "$build" "$work/out"
cd "$work/out"
/usr/bin/shasum -a 256 -c ./*.sha256
/usr/bin/ditto -x -k ./Luch-*-macos-arm64.zip "$work/unpacked"
app=$work/unpacked/Luch.app
sh "$repo/tools/check-macos-bundle.sh" "$app"
"$app/Contents/MacOS/Luch" --version
cd "$app/Contents/Resources/licenses"
for file in LICENSE MIT-Tabler.txt OFL-Inter.txt OFL-JetBrainsMono.txt \
    qt/README.txt qt/LGPL-3.0-only.txt qt/GPL-3.0-only.txt qt/qtbase-*.spdx; do
    [ -s "$file" ] || { echo "missing license: $file"; exit 1; }
done
