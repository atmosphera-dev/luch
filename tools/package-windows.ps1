#Requires -Version 7.4
# Turn a build of Luch into a zip that runs on another computer with Windows: add
# Qt, the Visual C++ runtime and the license notices.
#
#   pwsh tools/package-windows.ps1 <build-dir> <out-dir>
#
# Run it with the compiler set up, as for the build. Writes
# Luch-<version>-windows-x64.zip and its .sha256 file to <out-dir>. Check them
# with check-windows-package.ps1.
param([string] $From, [string] $To)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/check-windows-package.ps1"

# The build directory has the layout of the package, among other files.
function Copy-Program([string] $Build, [string] $App) {
    New-Item -ItemType Directory "$App/luch-plugins", "$App/lists" | Out-Null
    Copy-Item "$Build/luch.exe" $App
    foreach ($id in 'debounce', 'brave-clean-url') {
        Copy-Item "$Build/luch-plugins/$id.dll", "$Build/luch-plugins/$id.json" "$App/luch-plugins"
    }
    foreach ($list in 'clean-urls.json', 'debounce.json', 'public_suffix_list.dat', 'query-filter.json') {
        Copy-Item "$Build/lists/$list" "$App/lists"
    }
}

# Left out: what Windows has (Direct3D compilers), software OpenGL, Qt's
# translations, and plugins for SVG and other image files, touch input over the
# network, the state of the network and QML debugging. The TLS plugins stay for
# online plugins of the user.
function Add-Qt([string] $Qt, [string] $App, [string] $QmlFolder) {
    $report = & "$Qt/bin/windeployqt.exe" --release --qmldir $QmlFolder --dir $App `
        --no-compiler-runtime --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw --no-translations `
        --skip-plugin-types 'generic,iconengines,imageformats,networkinformation,qmltooling,sqldrivers' `
        "$App/luch.exe" "$App/luch-plugins/debounce.dll" "$App/luch-plugins/brave-clean-url.dll" 2>&1
    if ($LASTEXITCODE -ne 0) { throw "windeployqt failed:`n$($report -join "`n")" }
    # Descriptions for editors.
    Get-ChildItem "$App/qml" -Recurse -Filter *.qmltypes | Remove-Item
}

# Beside the program, as Microsoft allows for the files in this folder.
function Add-CompilerRuntime([string] $App) {
    $folder = "$env:VCToolsRedistDir/x64/Microsoft.VC143.CRT"
    if (-not $env:VCToolsRedistDir -or -not (Test-Path $folder)) {
        throw 'no Visual C++ runtime: run this with the environment of vcvars64.bat'
    }
    Copy-Item "$folder/msvcp140*.dll", "$folder/vcruntime140*.dll" $App
}

# License identifiers in Qt's records, without those whose text is inside them.
function Get-LicenseIds([string[]] $Records) {
    Select-String '^PackageLicenseConcluded: (.*)$' $Records |
        ForEach-Object { $_.Matches[0].Groups[1].Value -replace '[()]', '' -split ' ' } |
        Where-Object { $_ -cnotmatch '^(AND|OR|WITH|NOASSERTION|NONE|LicenseRef-.*)?$' } |
        Sort-Object -Unique -CaseSensitive
}

function Add-QtLicenses([string[]] $Records, [string] $Texts, [string] $Folder) {
    New-Item -ItemType Directory $Folder | Out-Null
    Copy-Item "$Texts/*.txt" $Folder
    Copy-Item $Records $Folder
    foreach ($id in Get-LicenseIds $Records) {
        if (-not (Test-Path "$Folder/$id.txt")) { throw "missing Qt license text: $id" }
    }
}

function Add-Licenses([string] $Repo, [string] $Qt, [string] $App) {
    New-Item -ItemType Directory "$App/licenses" | Out-Null
    Copy-Item "$Repo/LICENSE", "$Repo/assets/fonts/MIT-Tabler.txt", "$Repo/assets/fonts/OFL-Inter.txt",
        "$Repo/assets/fonts/OFL-JetBrainsMono.txt", "$Repo/packaging/windows/visual-cpp-runtime.txt" "$App/licenses"
    $version = & "$Qt/bin/qmake.exe" -query QT_VERSION
    $records = foreach ($module in 'qtbase', 'qtdeclarative') { "$Qt/sbom/$module-$version.spdx" }
    Add-QtLicenses $records "$Repo/packaging/qt-licenses" "$App/licenses/qt"
}

# The time of the commit, so that the same files give the same zip.
function Get-SourceTime([string] $Repo) {
    $seconds = $env:SOURCE_DATE_EPOCH
    if (-not $seconds) { $seconds = & git -C $Repo log -1 --format=%ct }
    if (-not $seconds) { throw 'no commit time: set SOURCE_DATE_EPOCH' }
    [DateTimeOffset]::FromUnixTimeSeconds([long] $seconds)
}

# The folder itself is in the zip. Names in a fixed order, one time for all.
function Write-Zip([string] $Folder, [string] $File, [DateTimeOffset] $Time) {
    $top = Split-Path $Folder
    $names = [string[]] @(Get-ChildItem $Folder -Recurse -File -Force |
            ForEach-Object { [IO.Path]::GetRelativePath($top, $_.FullName).Replace('\', '/') })
    [Array]::Sort($names, [StringComparer]::Ordinal)
    $zip = [IO.Compression.ZipFile]::Open($File, 'Create')
    try {
        foreach ($name in $names) {
            $entry = $zip.CreateEntry($name, 'SmallestSize')
            $entry.LastWriteTime = $Time
            $target = $entry.Open()
            $source = [IO.File]::OpenRead("$top/$name")
            try { $source.CopyTo($target) } finally { $source.Dispose(); $target.Dispose() }
        }
    } finally {
        $zip.Dispose()
    }
}

# As sha256sum writes it.
function Write-Checksum([string] $File) {
    $hash = (Get-FileHash $File).Hash.ToLower()
    [IO.File]::WriteAllText("$File.sha256", "$hash  $(Split-Path $File -Leaf)`n")
}

function Invoke-Package([string] $Build, [string] $Out) {
    if (-not $Build -or -not $Out -or -not (Test-Path "$Build/luch.exe")) {
        throw 'usage: package-windows.ps1 <build-dir> <out-dir>'
    }
    $repo = Split-Path $PSScriptRoot
    $Build = (Resolve-Path $Build).ProviderPath
    $Out = (New-Item -ItemType Directory -Force $Out).FullName
    $qt = Get-QtFolder $Build
    $name = "Luch-$(Get-CacheValue $Build CMAKE_PROJECT_VERSION)-windows-x64.zip"

    $stage = "$Out/package-$PID"
    $app = "$stage/Luch"
    try {
        New-Item -ItemType Directory $app | Out-Null
        Copy-Program $Build $app
        Add-Qt $qt $app "$repo/ui"
        Add-CompilerRuntime $app
        Add-Licenses $repo $qt $app
        Write-Zip $app "$stage/$name" (Get-SourceTime $repo)
        Write-Checksum "$stage/$name"
        Move-Item -Force "$stage/$name", "$stage/$name.sha256" $Out
    } finally {
        Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
    }
    $size = (Get-Item "$Out/$name").Length / 1MB
    Write-Host ('wrote {0} ({1:N1} MB)' -f "$Out/$name", $size)
}

# The tests load this file for its functions.
if ($MyInvocation.InvocationName -ne '.') { Invoke-Package $From $To }
