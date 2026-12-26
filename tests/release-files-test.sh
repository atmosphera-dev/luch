#!/bin/sh
# tools/release-files.sh accepts files that belong together, writes their
# checksums and notes, and names whatever does not fit.
set -eu
work=$(mktemp -d "${TMPDIR:-/tmp}/luch-release-files.XXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir "$work/tools"
cp "$1/tools/release-files.sh" "$work/tools/"
. "$1/tools/release-files.sh"
cd "$work"

# The real CMakeLists.txt has a version that the script can read.
project_version "$1/CMakeLists.txt" | grep -qE '^[0-9]+\.[0-9]+\.[0-9]+$'

macos=Luch-1.2.3-macos-arm64.zip
luch=luch-1.2.3-1-x86_64.pkg.tar.zst
icons=qt6-xdgiconqml-0.1.0-1-x86_64.pkg.tar.zst

# A release that fits; every case below breaks one thing in it.
reset() {
    rm -rf in out
    mkdir in
    echo 'project(Luch VERSION 1.2.3 LANGUAGES C CXX)' >CMakeLists.txt
    cat >CHANGELOG.md <<'MD'
# Changelog

## [1.2.3] - 2026-12-25

### Fix

New text with `code` and $5.

## [1.2.2] - 2026-12-01

Old text.
MD
    echo app >"in/$macos"
    echo icons >"in/$icons"
    printf 'installed = qt6-base-6.12.1-2-x86_64\n' >.BUILDINFO
    tar -cf "in/$luch" .BUILDINFO
}

release() {
    sh tools/release-files.sh --tag v1.2.3 in out 'Luch 1.2.3' 'Luch 1.2.3'
}

# expect_problem <text> <command>...
expect_problem() {
    text=$1
    shift
    if "$@" >log 2>&1; then
        echo "accepted: $text"
        exit 1
    fi
    grep -qF -- "$text" log || { echo "wrong report for: $text"; cat log; exit 1; }
    [ ! -e out ] || { echo "wrote files in spite of: $text"; exit 1; }
}

reset
release
[ "$(ls out | wc -l)" -eq 5 ]
[ "$(wc -l <out/SHA256SUMS)" -eq 3 ]
(cd out && checksums "$macos" "$luch" "$icons" | diff SHA256SUMS -)
grep -qF "| \`$macos\` |" out/notes.md
grep -qF "| \`$luch\` and \`$icons\` |" out/notes.md
grep -qF 'against Qt 6.12.1.' out/notes.md
grep -qF 'New text with `code` and $5.' out/notes.md
if grep -qE 'Old text|\[1\.2' out/notes.md; then
    echo "the notes have more than the newest section"
    exit 1
fi

# Files of an earlier run would not be in SHA256SUMS.
echo old >out/older.zip
rm out/notes.md
if release >log 2>&1; then
    echo "accepted a directory with older files"
    exit 1
fi
grep -qF 'out is not empty' log
[ ! -e out/notes.md ]

reset
expect_problem 'the tag is v1.2.4, CMakeLists.txt has 1.2.3' \
    sh tools/release-files.sh --tag v1.2.4 in out 'Luch 1.2.3'
expect_problem "--tag needs" sh tools/release-files.sh --tag v1.2.3 in out
expect_problem "luch --version says 'Luch 1.2.2'" \
    sh tools/release-files.sh --tag v1.2.3 in out 'Luch 1.2.3' 'Luch 1.2.2'
expect_problem "luch --version says ''" sh tools/release-files.sh in out ''

echo 'project(Luch LANGUAGES CXX)' >CMakeLists.txt
expect_problem 'no version in CMakeLists.txt' release

for file in "$macos" "$luch" "$icons"; do
    reset
    rm "in/$file"
    expect_problem 'expected one' release
done
reset
mv "in/$macos" in/Luch-1.2.2-macos-arm64.zip
expect_problem "expected one $macos" release
reset
cp "in/$luch" in/luch-1.2.3-2-x86_64.pkg.tar.zst
expect_problem 'expected one luch-1.2.3-' release
reset
echo none >.BUILDINFO
tar -cf "in/$luch" .BUILDINFO
expect_problem 'no Qt version' release

# Between releases the newest section may be about another version.
for heading in '## [1.2.4] - 2026-12-26' '## [1.2.3]' '## Unreleased'; do
    reset
    sed "s/^## \[1\.2\.3\].*/$heading/" CHANGELOG.md >changed
    mv changed CHANGELOG.md
    expect_problem 'the newest changelog heading' release
    sh tools/release-files.sh in out
    grep -qF 'New text' out/notes.md
done
reset
printf '# Changelog\n' >CHANGELOG.md
expect_problem 'the newest changelog heading' release
expect_problem 'no text in the newest section' sh tools/release-files.sh in out
reset
printf '## [1.2.3] - 2026-12-25\n\n## [1.2.2] - 2026-12-01\n\nOld text.\n' >CHANGELOG.md
expect_problem 'no text in the newest section' release
