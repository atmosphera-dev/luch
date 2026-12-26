# tools/package-windows.ps1 and tools/check-windows-package.ps1: what goes into
# the zip, and that the check names what would break on another computer.
param([string] $Repo, [string] $BuildFolder, [string] $Probe)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. "$Repo/tools/package-windows.ps1"

$failures = 0
function Expect([string] $What, [string[]] $Actual, [string[]] $Expected) {
    if (($Actual -join "`n") -cne ($Expected -join "`n")) {
        Write-Host "FAIL: $What`n  got:      $($Actual -join ' | ')`n  expected: $($Expected -join ' | ')"
        $script:failures++
    }
}

function Expect-Error([string] $What, [string] $Text, [scriptblock] $Action) {
    $message = try { & $Action | Out-Null; 'no error' } catch { "$_" }
    Expect $What ($message -like "*$Text*" ? $Text : $message) $Text
}

# A file with this text, and the folders around it.
function Set-File([string] $File, [string] $Text = 'x', [Text.Encoding] $Encoding = [Text.Encoding]::UTF8) {
    New-Item -ItemType Directory -Force (Split-Path $File) | Out-Null
    [IO.File]::WriteAllBytes($File, $Encoding.GetBytes($Text))
}

function Test-Imports([string] $Work) {
    $luch = Read-Image "$BuildFolder/luch.exe"
    Expect 'processor' $luch.Machine Amd64
    Expect 'imports' (@('Qt6Core.dll', 'KERNEL32.dll', 'VCRUNTIME140.dll') | Where-Object { $_ -in $luch.Imports }) `
        Qt6Core.dll, KERNEL32.dll, VCRUNTIME140.dll
    Expect 'imports on demand' ((Read-Image $Probe).Imports -contains 'version.dll') True

    foreach ($name in 'kernel32.dll', 'icuuc.dll', 'd3d11.dll', 'api-ms-win-crt-heap-l1-1-0.dll') {
        Expect "$name is part of Windows" (Test-WindowsLibrary $name) True
    }
    foreach ($name in 'msvcp140.dll', 'vcruntime140_1.dll', 'Qt6Core.dll') {
        Expect "$name is not part of Windows" (Test-WindowsLibrary $name) False
    }

    # The libraries only have to be there, in the folder of the program.
    $folder = "$Work/imports"
    Set-File "$folder/notes.txt"
    Copy-Item "$BuildFolder/luch.exe" $folder
    $needed = @($luch.Imports | Where-Object { $_ -match '^(Qt6|msvcp|vcruntime)' })
    Expect 'no library there' (Get-ImportProblems $folder) `
        @($needed | ForEach-Object { "missing library: $_ for luch.exe" })
    $needed | ForEach-Object { Set-File "$folder/$_" }
    Expect 'all libraries there' (Get-ImportProblems $folder) @()
    New-Item -ItemType Directory "$folder/bin" | Out-Null
    Move-Item "$folder/Qt6Core.dll" "$folder/bin"
    Expect 'library in another folder' (Get-ImportProblems $folder) 'missing library: Qt6Core.dll for luch.exe'
}

function Test-Paths([string] $Work) {
    $folder = "$Work/paths"
    Set-File "$folder/a.txt" 'from C:\Some One\build\x'
    Set-File "$folder/b.txt" 'from c:/some one/BUILD/x'
    Set-File "$folder/c.txt" 'xfrom C:\Some One\build\x' ([Text.Encoding]::Unicode)
    Set-File "$folder/d.txt" 'from C:\Some Other\build'
    Expect 'paths of the computer' (Get-PathProblems $folder 'C:\Some One\build', 'D:\Qt') `
        @('a.txt', 'b.txt', 'c.txt' | ForEach-Object { "path of this computer: C:\Some One\build in $_" })
}

function Test-Zip([string] $Work) {
    $time = [DateTimeOffset]::FromUnixTimeSeconds(1700000000)
    $zips = foreach ($round in 'one', 'two') {
        foreach ($file in 'b.txt', 'a/z.txt', 'B.txt2') { Set-File "$Work/$round/Luch/$file" $file }
        $zip = "$Work/$round/Luch-1.2.3-windows-x64.zip"
        Write-Zip "$Work/$round/Luch" $zip $time
        $zip
        Start-Sleep -Milliseconds 2100 # a zip stores even seconds
    }
    Expect 'the same files give the same zip' (Get-FileHash $zips[0]).Hash (Get-FileHash $zips[1]).Hash
    $zip = [IO.Compression.ZipFile]::OpenRead($zips[0])
    Expect 'names in the zip' $zip.Entries.FullName 'Luch/B.txt2', 'Luch/a/z.txt', 'Luch/b.txt'
    Expect 'time in the zip' $zip.Entries[0].LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss') '2023-11-14 22:13:20'
    $zip.Dispose()

    $wrong = 'wrong or missing checksum: Luch-1.2.3-windows-x64.zip.sha256'
    Expect 'no checksum' (Get-ChecksumProblems $zips[0]) $wrong
    Write-Checksum $zips[0]
    Expect 'checksum' (Get-ChecksumProblems $zips[0]) @()
    Set-File $zips[0] 'changed'
    Expect 'changed zip' (Get-ChecksumProblems $zips[0]) $wrong
}

function Test-Layout([string] $Work) {
    $folder = "$Work/layout"
    Set-File "$folder/Luch/luch.exe"
    Set-File "$folder/extra.txt"
    $problems = @(Get-LayoutProblems $folder)
    Expect 'more than one folder' $problems[0] 'not only the folder Luch in the zip: extra.txt Luch'
    Expect 'license missing' ('missing file: licenses/LICENSE' -in $problems) True
    Expect 'style of the tray menu missing' ('missing file: styles/qmodernwindowsstyle.dll' -in $problems) True
    Expect 'program there' ('missing file: luch.exe' -in $problems) False
}

function Test-Licenses([string] $Work) {
    $record = "$Work/sample.spdx"
    Set-File $record (@(
            'PackageLicenseConcluded: LicenseRef-Qt-Commercial OR GPL-3.0-only WITH Qt-GPL-exception-1.0'
            'PackageLicenseConcluded: (MIT AND Zlib) OR GPL-3.0-only'
            'PackageLicenseConcluded: NOASSERTION'
            'PackageLicenseDeclared: BSL-1.0') -join "`r`n")
    Expect 'license identifiers' (Get-LicenseIds $record) GPL-3.0-only, MIT, Qt-GPL-exception-1.0, Zlib
    Add-QtLicenses $record "$Repo/packaging/qt-licenses" "$Work/licenses"
    Expect 'license texts' (Test-Path "$Work/licenses/Zlib.txt", "$Work/licenses/sample.spdx") True, True
    Set-File "$Work/texts/MIT.txt"
    Expect-Error 'license text missing' 'missing Qt license text: GPL-3.0-only' {
        Add-QtLicenses $record "$Work/texts" "$Work/incomplete"
    }
}

function Test-Program([string] $Work) {
    New-Item -ItemType Directory "$Work/app" | Out-Null
    Copy-Program $BuildFolder "$Work/app"
    Expect 'files of Luch' (Get-ChildItem "$Work/app" -Recurse -File | ForEach-Object Name | Sort-Object) `
        brave-clean-url.dll, brave-clean-url.json, clean-urls.json, debounce.dll, debounce.json, debounce.json,
        luch.exe, public_suffix_list.dat, query-filter.json
}

function Test-Environment([string] $Work) {
    $env:QT_PLUGIN_PATH = 'C:\Qt\plugins'
    $clean = New-CleanEnvironment "$Work\user"
    Remove-Item Env:QT_PLUGIN_PATH
    Expect 'nothing of Qt' ($clean.Keys -match '^QT_(?!FORCE_STDERR)') @()
    Expect 'only Windows in PATH' $clean.PATH "$env:SystemRoot\System32;$env:SystemRoot"
    Expect 'home of its own' $clean.LOCALAPPDATA "$Work\user\AppData\Local"
}

function Test-Reports() {
    $complaints = @(
        'qrc:/Luch/ui/Main.qml:7:1: module "QtQuick.Effects" is not installed'
        'QQmlApplicationEngine failed to load component'
        'qrc:/Luch/ui/Main.qml:40: TypeError: Cannot read property of null'
        'qt.qpa.plugin: Could not find the Qt platform plugin "windows" in ""')
    $harmless = 'qt.scenegraph.time.renderloop: Frame rendered in 3ms', 'luch payload: {"url":"https://a.test/"}',
        'This plugin does not support raise()'
    Expect 'complaints' (Select-Complaints ($harmless + $complaints)) $complaints

    $windows = $env:SystemRoot
    Expect 'files from elsewhere' (Get-StrayFiles `
            "$windows\System32\user32.dll", 'C:\p\Luch\Qt6Core.dll', 'C:\Qt\bin\Qt6Gui.dll', 'C:\t\qoffscreen.dll',
        "$windows\System32\msvcp140.dll" 'C:\p\Luch' 'C:\t\qoffscreen.dll') `
        'C:\Qt\bin\Qt6Gui.dll', "$windows\System32\msvcp140.dll"
}

function Test-Missing([string] $Work) {
    Set-File "$Work\p\Qt6Core.dll"
    Set-File "$Work\p\styles\one.dll"
    Set-File "$Work\p\qml\QtQuick\two.dll"
    $loaded = 'bin\Qt6Core.dll', 'plugins\styles\one.dll', 'qml\QtQuick\two.dll', 'plugins\tls\three.dll' |
        ForEach-Object { "$Work\Qt\$_" }
    Expect 'loaded but not packaged' (Get-MissingFiles ($loaded + 'C:\other.dll') "$Work\p" "$Work\Qt") $loaded[3]
}

function Test-Runs([string] $Work) {
    $environment = New-CleanEnvironment "$Work\user"
    $environment.PATH = $env:PATH
    $environment.QT_QPA_PLATFORM = 'offscreen'
    Expect 'printed text' (Read-Luch "$BuildFolder\luch.exe" '--version' $environment) `
        "Luch $(Get-CacheValue $BuildFolder CMAKE_PROJECT_VERSION)"
    Expect-Error 'failed run' 'failed (2)' { Read-Luch "$BuildFolder\luch.exe" 'nonsense://a' $environment }
    $run = Watch-Luch "$BuildFolder\luch.exe" 'nonsense://a' $environment
    Expect 'no window' $run.Failure 'ended (2): '
    Expect 'log' @($run.Log -match 'nonsense').Count 1
}

# The windows of a real package, whole and with a part of Qt missing that no
# file lists as an import.
function Test-Package([string] $Work) {
    Invoke-Package $BuildFolder "$Work\out"
    [IO.Compression.ZipFile]::ExtractToDirectory((Get-Item "$Work\out\Luch-*.zip").FullName, "$Work\unpacked")
    $folder = "$Work\unpacked\Luch"
    $environment = New-CleanEnvironment "$Work\user"
    $offscreen = Copy-Offscreen (Get-QtFolder $BuildFolder) $Work
    Expect 'whole package' (Get-WindowProblems $folder offscreen $environment $offscreen) @()

    Remove-Item "$folder\qml\QtQuick\Effects" -Recurse
    Expect 'imports without a QML module' (Get-ImportProblems $folder) @()
    $problems = @(Get-WindowProblems $folder offscreen $environment $offscreen)
    Expect 'QML module missing' (@($problems -match 'module "QtQuick.Effects" is not installed').Count -gt 0) True
    Expect 'no picker without it' (@($problems -match 'ended \(1\)').Count) 1
}

$work = "$BuildFolder/package-test"
if (Test-Path $work) { Remove-Item $work -Recurse }
foreach ($test in 'Imports', 'Paths', 'Zip', 'Layout', 'Licenses', 'Program', 'Environment', 'Reports', 'Missing',
    'Runs', 'Package') {
    Write-Host "Test-$test"
    $place = (New-Item -ItemType Directory "$work/$test").FullName
    & "Test-$test" $place
}
Remove-Item $work -Recurse
Write-Host "$failures failures"
exit [int] ($failures -gt 0)
