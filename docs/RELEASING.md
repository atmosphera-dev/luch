# Releasing Luch

The [Build workflow](../.github/workflows/build.yml) builds, tests and packages
every merge to `main`. For a tag `v*` it also creates a draft release with the
files. A person tries the draft and publishes it.

Pull requests get the Linux build, tests and clean install. The macOS job runs
there only if the build or packaging files change, because its minutes are
expensive; a macOS problem can therefore show up after the merge. The Windows job
also runs if the shared sources or the tests change.

**Windows is not released yet.** Its job packages and checks
`Luch-<version>-windows-x64.zip`, but the zip is only in the run's artifact
`windows-zip`, for 14 days. It is not in the release files, `SHA256SUMS`, the notes
or the draft; do not add it to a release by hand. To build a branch for Windows
alone, start the workflow by hand:

```sh
gh workflow run build.yml --ref <branch> -f platform=windows
```

## 1. Choose the version

Raise the last number, unless the release needs more than that. The tag is the
version with a `v`, for example `v0.3.2`.

## 2. Release commit

On a branch, with a pull request:

1. `CMakeLists.txt`: the version in `project(Luch VERSION ...)`.
2. `CHANGELOG.md`: the newest section must be headed `## [0.3.2] - 2027-01-15`.
   If there is an `## [Unreleased]` section, rename that heading. If not, add a
   new section on top; do not touch the one of the last release. The text of the
   newest section goes into the release notes.

Merge the pull request and wait until the run on `main` is green. Its artifact
`luch-<version>-<commit>` already has the packages, `SHA256SUMS` and the notes;
it is kept for 14 days.

## 3. Tag

Put a signed tag on the merge commit:

```sh
git fetch origin
git tag -s v0.3.2 -m "v0.3.2" <merge-commit>
git push origin v0.3.2
```

The workflow runs again. It stops if the tag, `CMakeLists.txt`, the changelog
heading, the file names and `luch --version` do not agree, or if a release for
the tag exists.

## 4. Try the draft

Download the files from the draft on the
[releases page](https://github.com/atmosphera-dev/luch/releases), then:

```sh
sha256sum --check SHA256SUMS    # on a Mac: shasum -a 256 -c SHA256SUMS
```

**macOS**, with the zip downloaded in a browser:

1. Unzip it, move `Luch.app` to Applications and open it. macOS blocks it; allow
   it under System Settings > Privacy & Security with Open Anyway.
2. The icon is in the menu bar; no window opens. Open Luch a second time: the
   settings window appears.
3. Make Luch the default browser and click a link in another app. The picker
   appears in front and opens the link in the browser you choose.

**Arch Linux**, up to date, in a Wayland session with layer-shell (for example
niri):

1. `sudo pacman -U luch-*.pkg.tar.zst qt6-xdgiconqml-*.pkg.tar.zst`
2. `luch 'https://example.com/?utm_source=test'`: the picker appears with icons
   and opens the link without `utm_source`.
3. `luch --settings` opens, and `luch --daemon` shows the tray icon.

Read the notes too, and put a sentence about the release at the top.

## 5. Publish

Publish the files you tried. If the draft was made again in the meantime, compare
its `SHA256SUMS` with yours first, and try it again if they differ. Then press
"Publish release" on the draft, or:

```sh
gh release edit v0.3.2 --draft=false --latest
```

The AUR package is a separate step after that: its recipe downloads the source
of the published tag. The recipe in `packaging/arch` is only for the packages
built here.

## If something is wrong

- **A runner or a download failed:** run the failed jobs again. If the run is
  more than a day old, run all jobs, because the packages passed between jobs
  are kept for one day. Delete an existing draft for the tag first.
- **The files or the code are wrong:** delete the draft, fix it on `main`, and
  release the next patch version. Never move or reuse a tag that was pushed.
- **Already published:** leave the release and its files as they are, and release
  the next patch version.

## Building the packages by hand

The workflow uses the same scripts. They package the last commit (Arch) or the
given build directory (macOS, Windows).

Arch Linux, as a normal user with `base-devel` and `git`; it installs the build
dependencies with `sudo pacman`:

```sh
sh tools/package-arch.sh dist
```

macOS, with the tools listed in the
[README](../README.md#build-and-package):

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_PREFIX_PATH="$HOME/Qt/6.12.1/macos"
cmake --build build
sh tools/package-macos.sh build dist
```

Windows, with the tools listed in the [README](../README.md#build-the-zip); the
zip is only for trying it:

```bat
pwsh tools/package-windows.ps1 build dist
pwsh tools/check-windows-package.ps1 dist/Luch-<version>-windows-x64.zip build
```

With the three packages for Arch and macOS in `dist` on Arch, install the two for
Arch, then check all three and write `SHA256SUMS` and the notes to `release`,
which must be new or empty:

```sh
sudo pacman -U dist/luch-*.pkg.tar.zst dist/qt6-xdgiconqml-*.pkg.tar.zst
sh tools/release-files.sh --tag v0.3.2 dist release "$(luch --version)"
```

## What the workflow does not prove

- That the picker, the menu bar and tray icons, and the settings window look and
  work right on a real screen. The tests run without one.
- That a real browser receives the link.
- That macOS lets people open the downloaded app.
- That Windows offers Luch as a browser, or that a link clicked there reaches it.
- Other Macs than the runner's macOS version, and older Arch systems. The Arch
  packages fit the Qt of the day they were built.
- ARM Linux, and distributions other than Arch.
