#!/bin/sh
# Check that an app bundle is complete and safe to move to another Mac:
# arm64 code only depends on the bundle and the system, links stay inside, and
# the code signature is valid.
#
#   sh tools/check-macos-bundle.sh Luch.app
set -eu

is_macho() {
    case $(/usr/bin/file -b "$1") in
        Mach-O*) return 0 ;;
        *) return 1 ;;
    esac
}

# Print "<id|load|rpath> <path>" for each arm64 load command with a path.
macho_paths() {
    /usr/bin/otool -arch arm64 -l "$1" | /usr/bin/awk '
        $1 == "cmd" { kind = "" }
        $1 == "cmd" && $2 == "LC_ID_DYLIB" { kind = "id" }
        $1 == "cmd" && $2 == "LC_RPATH" { kind = "rpath" }
        $1 == "cmd" && $2 ~ /^LC_(LOAD|LOAD_WEAK|REEXPORT|LOAD_UPWARD|LAZY_LOAD)_DYLIB$/ { kind = "load" }
        kind != "" && ($1 == "name" || $1 == "path") {
            sub(/^ *(name|path) /, "")
            sub(/ \(offset [0-9]+\)$/, "")
            print kind, $0
            kind = ""
        }'
}

is_system_path() {
    case $1 in
        */../*) return 1 ;;
        /usr/lib/*|/System/Library/*) return 0 ;;
        *) return 1 ;;
    esac
}

# expand_path <path> <file>: replace the loader's path variables.
expand_path() {
    case $1 in
        @loader_path*) printf '%s\n' "$(dirname "$2")${1#@loader_path}" ;;
        @executable_path*) printf '%s\n' "$app/Contents/MacOS${1#@executable_path}" ;;
        *) printf '%s\n' "$1" ;;
    esac
}

is_in_bundle() {
    [ -f "$1" ] || return 1
    case $(cd "$(dirname "$1")" && pwd -P)/ in
        "$app"/*) return 0 ;;
        *) return 1 ;;
    esac
}

# resolves_in_bundle <reference> <file>: a file inside the bundle satisfies it.
resolves_in_bundle() {
    case $1 in
        @rpath/*)
            { macho_paths "$2" | sed -n 's/^rpath //p'
              printf '%s\n' "$main_rpaths"; } | {
                while IFS= read -r rpath; do
                    if is_in_bundle "$(expand_path "$rpath" "$2")/${1#@rpath/}"; then
                        exit 0
                    fi
                done
                exit 1
            }
            ;;
        @*) is_in_bundle "$(expand_path "$1" "$2")" ;;
        *) return 1 ;;
    esac
}

# Print one line for each problem in a Mach-O file.
check_macho() {
    case " $(/usr/bin/lipo -archs "$1") " in
        *' arm64 '*) ;;
        *) echo "no arm64 code: $1"; return ;;
    esac
    macho_paths "$1" | while read -r kind path; do
        is_system_path "$path" && continue
        case $kind:$path in
            load:*)
                resolves_in_bundle "$path" "$1" || echo "unresolved library: $path in $1" ;;
            *:@*) ;;
            *) echo "outside path: $path in $1" ;;
        esac
    done
}

# leads_out_of_bundle <link>: follow the link's target step by step. Links on
# the way are checked on their own. An absolute target stays behind when the app
# moves, even if it names the app's current place.
leads_out_of_bundle() (
    target=$(readlink "$1")
    case $target in
        /*) return 0 ;;
    esac
    place=$(cd "$(dirname "$1")" && pwd -P)
    set -f
    IFS=/
    for step in $target; do
        case $step in
            ''|.) ;;
            ..) place=$(dirname "$place") ;;
            *) place=$place/$step ;;
        esac
        [ ! -d "$place" ] || place=$(cd "$place" && pwd -P)
        case $place/ in
            "$app"/*) ;;
            *) return 0 ;;
        esac
    done
    return 1
)

# Print one line for each link that leads out of the app. codesign lets links
# into /System and /Library pass.
check_links() {
    find "$app" -type l | while IFS= read -r link; do
        ! leads_out_of_bundle "$link" \
            || echo "link out of the app: ${link#"$app"/} -> $(readlink "$link")"
    done
}

# Qt reads its plugin and QML directories from qt.conf. An absolute one works
# only on the Mac that built the app.
check_qt_conf() {
    [ -f "$1" ] || return 0
    sed -n 's/^[^=]*=[[:space:]]*\(\/.*\)$/outside path: \1 in qt.conf/p' "$1"
}

[ $# -eq 1 ] && [ -d "$1/Contents/MacOS" ] || {
    echo "usage: $0 <app bundle>" >&2
    exit 2
}
app=$(cd "$1" && pwd -P)
main=$app/Contents/MacOS/$(/usr/libexec/PlistBuddy -c 'Print CFBundleExecutable' "$app/Contents/Info.plist")
main_rpaths=$(macho_paths "$main" | sed -n 's/^rpath //p' | while IFS= read -r rpath; do
    expand_path "$rpath" "$main"
done)

problems=$(find "$app" -type f | while IFS= read -r file; do
    if is_macho "$file"; then
        check_macho "$file"
    fi
done
check_links
check_qt_conf "$app/Contents/Resources/qt.conf")
if [ -n "$problems" ]; then
    printf '%s\n' "$problems" >&2
    exit 1
fi
/usr/bin/codesign --verify --deep --strict "$app"
