#!/bin/sh
# Check that the packages of a release belong together, then write their
# checksums and the release notes.
#
#   sh tools/release-files.sh [--tag <tag>] <in-dir> <out-dir> ["$(luch --version)"...]
#
# Copies the three packages to <out-dir>, which must be new or empty, and adds
# SHA256SUMS and notes.md. The file names and every given "luch --version" must
# have the version of CMakeLists.txt. For a release, --tag also checks the tag and
# the changelog heading, and needs at least one "luch --version".
set -eu

fail() {
    echo "$*" >&2
    exit 1
}

# project_version [<CMakeLists.txt>]: reads standard input without a file.
project_version() {
    found=$(sed -n 's/^project(Luch VERSION \([0-9.]*\) .*/\1/p' "$@")
    [ -n "$found" ] || fail "no version in CMakeLists.txt"
    printf '%s\n' "$found"
}

# one_file <dir> <pattern>: print the name of the only file that matches.
one_file() (
    cd "$1"
    pattern=$2
    # shellcheck disable=SC2086 # the pattern has to expand
    set -- $pattern
    [ $# -eq 1 ] && [ -f "$1" ] || fail "expected one $pattern, have: $(ls | tr '\n' ' ')"
    printf '%s\n' "$1"
)

checksums() {
    if command -v sha256sum >/dev/null; then
        sha256sum "$@"
    else
        shasum -a 256 "$@"
    fi
}

# The Qt version an Arch package was built with, from its own build record.
package_qt_version() {
    found=$(tar -xOf "$1" .BUILDINFO | sed -n 's/^installed = qt6-base-\([^-]*\)-.*/\1/p')
    [ -n "$found" ] || fail "no Qt version in ${1##*/}"
    printf '%s\n' "$found"
}

newest_heading() {
    sed -n '/^## /{p;q;}' "$1"
}

# The text under the newest heading, without the heading.
newest_section() {
    found=$(awk '/^## / { if (seen++) exit; next } seen' "$1" | sed '/./,$!d')
    [ -n "$found" ] || fail "no text in the newest section of ${1##*/}"
    printf '%s\n' "$found"
}

# check_release <tag> <version> <changelog>
check_release() {
    [ "$1" = "v$2" ] || fail "the tag is $1, CMakeLists.txt has $2"
    heading=$(newest_heading "$3")
    case $heading in
        "## [$2] - "[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]) ;;
        *) fail "the newest changelog heading is not '## [$2] - <date>': $heading" ;;
    esac
}

# check_reported <version> <luch --version output>...
check_reported() {
    expected="Luch $1"
    shift
    for reported in "$@"; do
        [ "$reported" = "$expected" ] || fail "luch --version says '$reported', not '$expected'"
    done
}

# write_notes <macos-zip> <luch-package> <icons-package> <qt-version> <changelog>
write_notes() {
    section=$(newest_section "$5")
    cat <<NOTES
### Downloads

| File | For |
| --- | --- |
| \`$1\` | Macs with Apple Silicon, macOS 14.4 or later |
| \`$2\` and \`$3\` | Up-to-date Arch Linux on x86_64 |
| \`SHA256SUMS\` | Checksums of these files |

**macOS:** unzip, move \`Luch.app\` to Applications and open it. The app is not notarized, so macOS blocks it the first time: open System Settings > Privacy & Security and click Open Anyway. Luch then sits in the menu bar.

**Arch Linux:** install both packages together with \`sudo pacman -U luch-*.pkg.tar.zst qt6-xdgiconqml-*.pkg.tar.zst\`. They are built against Qt $4. On other distributions, build from source; see the README.

Known limits on macOS: links opened together can come up in another order, and plugins are not blocked from the network as they are on Linux.

$section
NOTES
}

main() {
    tag=
    if [ "${1:-}" = --tag ]; then
        tag=${2:-}
        [ -n "$tag" ] && [ $# -ge 5 ] || fail "--tag needs a tag, both directories and a 'luch --version'"
        shift 2
    fi
    [ $# -ge 2 ] && [ -d "$1" ] || {
        echo "usage: $0 [--tag <tag>] <in-dir> <out-dir> [<luch --version>...]" >&2
        exit 2
    }
    repo=$(cd "$(dirname "$0")/.." && pwd)
    in=$1
    out=$2
    shift 2

    version=$(project_version "$repo/CMakeLists.txt")
    [ -z "$tag" ] || check_release "$tag" "$version" "$repo/CHANGELOG.md"
    check_reported "$version" "$@"
    macos=$(one_file "$in" "Luch-$version-macos-arm64.zip")
    luch=$(one_file "$in" "luch-$version-*-x86_64.pkg.tar.zst")
    icons=$(one_file "$in" "qt6-xdgiconqml-[0-9]*-x86_64.pkg.tar.zst")
    qt=$(package_qt_version "$in/$luch")
    notes=$(write_notes "$macos" "$luch" "$icons" "$qt" "$repo/CHANGELOG.md")

    # Older files would stay beside the new ones and not be in SHA256SUMS.
    [ ! -e "$out" ] || [ -z "$(ls -A "$out")" ] || fail "$out is not empty"

    # Everything fits; only now write something.
    mkdir -p "$out"
    cp "$in/$macos" "$in/$luch" "$in/$icons" "$out/"
    printf '%s\n' "$notes" >"$out/notes.md"
    (cd "$out" && checksums "$macos" "$luch" "$icons" >SHA256SUMS)
    echo "wrote the files of Luch $version to $out"
}

# tools/package-arch.sh and the tests source this file for its functions.
case ${0##*/} in
    release-files.sh) main "$@" ;;
esac
