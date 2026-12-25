#!/bin/sh
# tools/check-macos-bundle.sh accepts a self-contained app and names what
# would break on another Mac.
set -eu
check=$1/tools/check-macos-bundle.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/luch-bundle-check.XXXXXX")
trap 'rm -rf "$work"' EXIT
cd "$work"

printf 'int helper(void) { return 0; }\n' >helper.c
printf 'int helper(void); int main(void) { return helper(); }\n' >main.c

# make_app <name> <helper install name>: an app with one bundled library.
make_app() {
    app=$1.app
    mkdir -p "$app/Contents/MacOS" "$app/Contents/Frameworks" "$app/Contents/Resources"
    /usr/bin/plutil -create xml1 "$app/Contents/Info.plist"
    /usr/bin/plutil -insert CFBundleExecutable -string Probe "$app/Contents/Info.plist"
    /usr/bin/plutil -insert CFBundleIdentifier -string app.example.probe "$app/Contents/Info.plist"
    /usr/bin/xcrun clang -arch arm64 -dynamiclib -install_name "$2" helper.c \
        -o "$app/Contents/Frameworks/libhelper.dylib"
    /usr/bin/xcrun clang -arch arm64 main.c "$app/Contents/Frameworks/libhelper.dylib" \
        -Wl,-rpath,@executable_path/../Frameworks -o "$app/Contents/MacOS/Probe"
}

sign_app() {
    /usr/bin/codesign --force --deep --sign - "$1.app" 2>/dev/null
}

# expect_problem <name> <text>
expect_problem() {
    if sh "$check" "$1.app" 2>"$1.log"; then
        echo "accepted a bundle with a problem: $1"
        exit 1
    fi
    grep -qF "$2" "$1.log" || { echo "wrong report for $1:"; cat "$1.log"; exit 1; }
}

make_app good @rpath/libhelper.dylib
printf '[Paths]\nPlugins = PlugIns\n' >good.app/Contents/Resources/qt.conf
sign_app good
sh "$check" good.app

make_app outside /opt/example/libhelper.dylib
sign_app outside
expect_problem outside 'outside path: /opt/example/libhelper.dylib'

make_app missing @rpath/libhelper.dylib
rm missing.app/Contents/Frameworks/libhelper.dylib
sign_app missing
expect_problem missing 'unresolved library: @rpath/libhelper.dylib'

make_app escape @executable_path/../../../libhelper.dylib
cp escape.app/Contents/Frameworks/libhelper.dylib .
sign_app escape
expect_problem escape 'unresolved library: @executable_path/../../../libhelper.dylib'

make_app conf @rpath/libhelper.dylib
printf '[Paths]\nQmlImports = /Users/builder/build\n' >conf.app/Contents/Resources/qt.conf
sign_app conf
expect_problem conf 'outside path: /Users/builder/build in qt.conf'

make_app changed @rpath/libhelper.dylib
sign_app changed
echo changed >changed.app/Contents/Resources/added.txt
expect_problem changed 'a sealed resource is missing or invalid'

# Links that stay in the app survive the move; others do not, even when their
# target exists on this Mac.
make_app links @rpath/libhelper.dylib
frameworks=links.app/Contents/Frameworks
mkdir -p "$frameworks/versions/a b"
mv "$frameworks/libhelper.dylib" "$frameworks/versions/a b/"
ln -s 'a b' "$frameworks/versions/current"
ln -s versions/current/libhelper.dylib "$frameworks/libhelper.dylib"
ln -s ../Frameworks/versions/current/../current links.app/Contents/Resources/helper
sign_app links
sh "$check" links.app

# expect_link_problem <name> <target>
expect_link_problem() {
    make_app "$1" @rpath/libhelper.dylib
    ln -s "$2" "$1.app/Contents/Resources/link"
    sign_app "$1"
    expect_problem "$1" "link out of the app: Contents/Resources/link -> $2"
}
# codesign accepts links into /System and /Library.
expect_link_problem library /Library/Preferences
echo shared >shared.txt
expect_link_problem relative ../../../shared.txt
expect_link_problem own-path "$(pwd -P)/own-path.app/Contents/Info.plist"
expect_link_problem reentry ../../../reentry.app/Contents/Info.plist
expect_link_problem dangling ../../../nowhere
