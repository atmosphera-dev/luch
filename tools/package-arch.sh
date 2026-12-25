#!/bin/sh
# Build the Arch packages luch and qt6-xdgiconqml from the last commit.
#
#   sh tools/package-arch.sh <out-dir>
#
# Needs an up-to-date Arch with base-devel and git, and a normal user who may
# run pacman with sudo: it installs the build dependencies, qt6-xdgiconqml too.
set -eu

# The AUR recipe of qt6-xdgiconqml 0.1.0-1.
xdgiconqml_commit=f57f295ebb9dbc3dccf8334440af3819b1c6689d

# build_package <recipe-dir> <name>: print the path of the package. makepkg can
# make a debug package too; the digit leaves that one out.
build_package() {
    (cd "$1" && makepkg --syncdeps --cleanbuild --noconfirm --needed) >&2
    package=$(one_file "$PKGDEST" "$2-[0-9]*$PKGEXT")
    printf '%s\n' "$PKGDEST/$package"
}

main() {
    [ $# -eq 1 ] || {
        echo "usage: $0 <out-dir>" >&2
        exit 2
    }
    repo=$(cd "$(dirname "$0")/.." && pwd)
    . "$repo/tools/release-files.sh"
    mkdir -p "$1"
    out=$(cd "$1" && pwd)
    stage=$(mktemp -d "$out/.package.XXXXXX")
    trap 'rm -rf "$stage"' EXIT
    trap 'exit 1' HUP INT TERM
    mkdir "$stage/luch" "$stage/packages"
    export PKGDEST="$stage/packages" PKGEXT=.pkg.tar.zst BUILDDIR="${BUILDDIR:-$stage}"

    git clone --quiet https://aur.archlinux.org/qt6-xdgiconqml.git "$stage/qt6-xdgiconqml"
    git -C "$stage/qt6-xdgiconqml" checkout --quiet --detach "$xdgiconqml_commit"
    icons=$(build_package "$stage/qt6-xdgiconqml" qt6-xdgiconqml)
    sudo pacman -U --noconfirm --needed --asdeps "$icons"

    LUCH_VERSION=$(git -C "$repo" show HEAD:CMakeLists.txt | project_version)
    archive=luch-$LUCH_VERSION.tar.gz
    git -C "$repo" archive --format=tar.gz --prefix="luch-$LUCH_VERSION/" \
        -o "$stage/luch/$archive" HEAD
    LUCH_ARCHIVE_SHA256=$(cd "$stage/luch" && checksums "$archive" | cut -d ' ' -f 1)
    export LUCH_VERSION LUCH_ARCHIVE_SHA256
    cp "$repo/packaging/arch/PKGBUILD" "$stage/luch/"
    luch=$(build_package "$stage/luch" luch)

    mv "$icons" "$luch" "$out/"
    echo "wrote ${icons##*/} and ${luch##*/} to $out"
}

main "$@"
