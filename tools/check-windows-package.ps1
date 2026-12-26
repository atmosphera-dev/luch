#Requires -Version 7.4
# Check that the Windows zip is complete and runs on a computer that has only
# Windows: unpack it, look at what its files need, and start Luch without the
# environment of this computer.
#
#   pwsh tools/check-windows-package.ps1 <zip> [<build-dir>]
#
# With the build directory it also looks for paths of this computer, runs
# without a screen, and compares the loaded files with those of the build.
param([string] $Zip, [string] $Build)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# The Visual C++ runtime is no part of Windows, but often installed.
$compilerRuntime = '^(msvc[pr]|vcruntime|concrt|vccorlib|vcomp|mfc|atl)\d'
$inspectedLink = 'https://example.com/shop?utm_source=town&item=42#details'
$cleanedLink = 'https://example.com/shop?item=42#details'
$wrappedLink = "https://go.redirectingat.com/?url=$([Uri]::EscapeDataString($inspectedLink))"

# The value of a variable that CMake stored in a build directory.
function Get-CacheValue([string] $Build, [string] $Name) {
    $line = Select-String "^${Name}:[A-Z]+=(.*)$" (Join-Path $Build CMakeCache.txt)
    if (-not $line) { throw "no $Name in $Build/CMakeCache.txt" }
    $line.Matches[0].Groups[1].Value
}

function Get-QtFolder([string] $Build) {
    [IO.Path]::GetFullPath((Join-Path (Get-CacheValue $Build Qt6_DIR) ../../..))
}

# --- What the files need ---

function Test-Image([string] $File) {
    $stream = [IO.File]::OpenRead($File)
    try { $stream.ReadByte() -eq 0x4d -and $stream.ReadByte() -eq 0x5a } finally { $stream.Dispose() }
}

# The names in an import table. Its entries end with an empty one.
function Read-ImportTable([byte[]] $Bytes, $Headers, $Directory, [int] $EntrySize, [int] $NameField) {
    if ($Directory.RelativeVirtualAddress -eq 0) { return }
    $offset = {
        param([int] $address)
        $section = $Headers.SectionHeaders[$Headers.GetContainingSectionIndex($address)]
        $address - $section.VirtualAddress + $section.PointerToRawData
    }
    $entry = & $offset $Directory.RelativeVirtualAddress
    while ($name = [BitConverter]::ToInt32($Bytes, $entry + $NameField)) {
        $start = & $offset $name
        [Text.Encoding]::ASCII.GetString($Bytes, $start, [Array]::IndexOf($Bytes, [byte] 0, $start) - $start)
        $entry += $EntrySize
    }
}

# The processor a program or library is for, and the libraries it needs at the
# start or asks for later.
function Read-Image([string] $File) {
    $bytes = [IO.File]::ReadAllBytes($File)
    $headers = [Reflection.PortableExecutable.PEHeaders]::new([IO.MemoryStream]::new($bytes))
    $tables = $headers.PEHeader
    [pscustomobject]@{
        Machine = $headers.CoffHeader.Machine
        Imports = @(
            Read-ImportTable $bytes $headers $tables.ImportTableDirectory 20 12
            Read-ImportTable $bytes $headers $tables.DelayImportTableDirectory 32 4)
    }
}

# Whether Windows brings the library. Its own files belong to its installer
# service; what other programs added to the same folder does not.
function Test-WindowsLibrary([string] $Name) {
    if ($Name -match '^(api|ext)-ms-win-') { return $true }
    if ($Name -match $compilerRuntime) { return $false }
    $file = Join-Path ([Environment]::SystemDirectory) $Name
    (Test-Path $file) -and (Get-Acl $file).Owner -eq 'NT SERVICE\TrustedInstaller'
}

# Windows looks for libraries beside luch.exe, not beside the file that needs them.
function Get-ImportProblems([string] $Folder) {
    foreach ($file in Get-ChildItem $Folder -Recurse -File | Where-Object { Test-Image $_.FullName }) {
        $name = [IO.Path]::GetRelativePath($Folder, $file.FullName)
        $image = Read-Image $file.FullName
        if ($image.Machine -ne 'Amd64') { "not for x64: $name" }
        foreach ($import in $image.Imports) {
            if (-not (Test-Path (Join-Path $Folder $import)) -and -not (Test-WindowsLibrary $import)) {
                "missing library: $import for $name"
            }
        }
    }
}

# Files that mention one of the folders, in any spelling and as 8 or 16 bit text.
function Get-PathProblems([string] $Folder, [string[]] $Paths) {
    $latin = [Text.Encoding]::Latin1
    $spellings = foreach ($path in $Paths) {
        foreach ($text in $path.Replace('/', '\'), $path.Replace('\', '/')) {
            foreach ($encoding in [Text.Encoding]::UTF8, [Text.Encoding]::Unicode) {
                [pscustomobject]@{ Path = $path; Bytes = $latin.GetString($encoding.GetBytes($text)) }
            }
        }
    }
    foreach ($file in Get-ChildItem $Folder -Recurse -File) {
        $content = $latin.GetString([IO.File]::ReadAllBytes($file.FullName))
        $spellings | Where-Object { $content.Contains($_.Bytes, 'OrdinalIgnoreCase') } |
            ForEach-Object Path | Select-Object -Unique |
            ForEach-Object { "path of this computer: $_ in $([IO.Path]::GetRelativePath($Folder, $file.FullName))" }
    }
}

# --- The zip ---

function Get-ChecksumProblems([string] $Zip) {
    $name = Split-Path $Zip -Leaf
    $line = "$((Get-FileHash $Zip).Hash.ToLower())  $name"
    if (-not (Test-Path "$Zip.sha256") -or (Get-Content "$Zip.sha256") -cne $line) {
        "wrong or missing checksum: $name.sha256"
    }
}

# Everything is in one folder, so that unpacking leaves one thing behind.
function Get-LayoutProblems([string] $Unpacked) {
    $names = @(Get-ChildItem $Unpacked -Force | ForEach-Object Name | Sort-Object)
    if ("$names" -cne 'Luch') { "not only the folder Luch in the zip: $names" }
    # Nothing here loads the style; the menu of the tray does.
    foreach ($file in 'luch.exe', 'styles/qmodernwindowsstyle.dll',
        'licenses/LICENSE', 'licenses/MIT-Tabler.txt', 'licenses/OFL-Inter.txt', 'licenses/OFL-JetBrainsMono.txt',
        'licenses/visual-cpp-runtime.txt', 'licenses/qt/README.txt',
        'licenses/qt/LGPL-3.0-only.txt', 'licenses/qt/GPL-3.0-only.txt') {
        if (-not (Test-Path "$Unpacked/Luch/$file")) { "missing file: $file" }
    }
}

# --- Luch without the environment of this computer ---

# What every session of Windows has, and an empty home. Programs are found only
# in the folders of Windows.
function New-CleanEnvironment([string] $UserFolder) {
    $clean = @{}
    foreach ($name in 'SystemRoot', 'SystemDrive', 'windir', 'ComSpec', 'ProgramData', 'ProgramFiles',
        'NUMBER_OF_PROCESSORS', 'PROCESSOR_ARCHITECTURE', 'USERNAME', 'USERDOMAIN', 'SESSIONNAME') {
        $value = [Environment]::GetEnvironmentVariable($name)
        if ($value) { $clean[$name] = $value }
    }
    $clean.PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $clean.USERPROFILE = $UserFolder
    $clean.APPDATA = "$UserFolder\AppData\Roaming"
    $clean.LOCALAPPDATA = "$UserFolder\AppData\Local"
    $clean.TEMP = $clean.TMP = "$UserFolder\AppData\Local\Temp"
    New-Item -ItemType Directory -Force $clean.APPDATA, $clean.TEMP | Out-Null
    # Qt would report to a debugger instead.
    $clean.QT_FORCE_STDERR_LOGGING = '1'
    $clean
}

function Start-Luch([string] $Program, [string[]] $Arguments, [hashtable] $Environment) {
    $start = [Diagnostics.ProcessStartInfo]::new($Program)
    $start.WorkingDirectory = $Environment.USERPROFILE
    $start.RedirectStandardOutput = $start.RedirectStandardError = $true
    $start.StandardOutputEncoding = $start.StandardErrorEncoding = [Text.Encoding]::UTF8
    foreach ($argument in $Arguments) { $start.ArgumentList.Add($argument) }
    $start.Environment.Clear()
    foreach ($name in $Environment.Keys) { $start.Environment[$name] = $Environment[$name] }
    [Diagnostics.Process]::Start($start)
}

# What Luch prints before it ends by itself.
function Read-Luch([string] $Program, [string[]] $Arguments, [hashtable] $Environment) {
    $luch = Start-Luch $Program $Arguments $Environment
    try {
        $output = $luch.StandardOutput.ReadToEndAsync()
        $errors = $luch.StandardError.ReadToEndAsync()
        if (-not $luch.WaitForExit(60000)) { throw "luch $Arguments does not end" }
        if ($luch.ExitCode -ne 0) { throw "luch $Arguments failed ($($luch.ExitCode)): $($errors.Result)" }
        $output.Result.Trim()
    } finally {
        if (-not $luch.HasExited) { $luch.Kill() }
    }
}

function Get-OutputProblems([string] $Program, [string] $Version, [hashtable] $Environment) {
    $output = Read-Luch $Program '--version' $Environment
    Write-Host $output
    if ($output -cne "Luch $Version") { "wrong version: $output, not Luch $Version" }

    # The second one also needs the list of the other plugin.
    foreach ($link in $inspectedLink, $wrappedLink) {
        $output = Read-Luch $Program ('--inspect', $link) $Environment
        Write-Host $output
        $report = $output | ConvertFrom-Json
        $plugins = "$($report.roster | Where-Object loaded | ForEach-Object id | Sort-Object)"
        if ($plugins -cne 'brave-clean-url debounce') { "wrong plugins loaded: $plugins" }
        if ($report.payload.url -cne $cleanedLink) { "$link not cleaned: $($report.payload.url)" }
    }
}

# Complaints about QML and about plugins. Qt puts the place in front of those
# from QML files. What a platform without a screen cannot do is no defect.
function Select-Complaints([string[]] $Log) {
    $Log | Where-Object {
        $_ -match '(qrc|file):/.*:\d+|is not installed|not a type|failed to load|cannot load|could not (find|load)|no such|plugin' -and
        $_ -notmatch 'This plugin does not support'
    }
}

# Start Luch and wait until it has drawn a window, and then until it loads no
# more files. Returns its log, the files, and why that failed.
function Watch-Luch([string] $Program, [string[]] $Arguments, [hashtable] $Environment) {
    $log = [Collections.Generic.List[string]]::new()
    $loaded = @()
    $failure = $null
    $ready = $settled = $false
    $luch = Start-Luch $Program $Arguments $Environment
    try {
        $output = $luch.StandardOutput.ReadToEndAsync()
        $line = $luch.StandardError.ReadLineAsync()
        $look = [DateTime]::UtcNow
        $end = $look.AddSeconds(60)
        while (-not $settled -and [DateTime]::UtcNow -lt $end) {
            if ($line.Wait(200)) {
                if ($null -eq $line.Result) { break }
                $log.Add($line.Result)
                if ($line.Result -match 'frame rendered') { $ready = $true }
                $line = $luch.StandardError.ReadLineAsync()
            }
            if ($luch.HasExited) { continue }
            if ($ready -and [DateTime]::UtcNow -ge $look) {
                $luch.Refresh()
                $files = @($luch.Modules | ForEach-Object FileName)
                $settled = $files.Count -eq $loaded.Count
                $loaded = $files
                $look = [DateTime]::UtcNow.AddSeconds(1)
            }
        }
        if (-not $settled) {
            $failure = if ($luch.WaitForExit(1000)) { "ended ($($luch.ExitCode)): $($output.Result)" }
                elseif ($ready) { 'does not stop loading files' }
                else { 'shows nothing' }
        }
    } finally {
        if (-not $luch.HasExited) { $luch.Kill() }
        $luch.WaitForExit()
    }
    [pscustomobject]@{ Log = $log; Loaded = $loaded; Failure = $failure }
}

# The ways to start Luch that show a window. Not the tray: it registers the
# program it runs as, in the account of whoever checks the zip.
$starts = '--settings', 'https://example.com/'

# Files from anywhere but the package and Windows. Only Windows' own programs may
# use a compiler runtime that is not in the package.
function Get-StrayFiles([string[]] $Loaded, [string] $Folder, [string[]] $Allowed) {
    foreach ($file in $Loaded) {
        if ($file.StartsWith("$Folder\", 'OrdinalIgnoreCase') -or $file -in $Allowed) { continue }
        if ($file.StartsWith("$env:SystemRoot\", 'OrdinalIgnoreCase') -and
            (Split-Path $file -Leaf) -notmatch $compilerRuntime) { continue }
        $file
    }
}

# Where a file of Qt has to be in the package.
function Get-PlaceInPackage([string] $Folder, [string] $Qt, [string] $File) {
    $relative = [IO.Path]::GetRelativePath($Qt, $File) -replace '^(bin|plugins)[\\/]', ''
    Join-Path $Folder $relative
}

# Files that Luch loaded from Qt after a build and that the package lacks.
# Windows does not list them as imports.
function Get-MissingFiles([string[]] $Loaded, [string] $Folder, [string] $Qt) {
    $Loaded | Where-Object { $_.StartsWith("$Qt\", 'OrdinalIgnoreCase') } |
        Where-Object { -not (Test-Path (Get-PlaceInPackage $Folder $Qt $_)) }
}

function Get-WindowProblems([string] $Folder, [string] $Platform, [hashtable] $Environment, [string] $Offscreen) {
    $settings = $Environment.Clone()
    $settings.QT_QPA_PLATFORM = $Platform
    $settings.QT_LOGGING_RULES = 'qt.scenegraph.time.renderloop.debug=true;qt.scenegraph.general.debug=true'
    if ($Offscreen) {
        $settings.QT_QPA_PLATFORM_PLUGIN_PATH = Split-Path $Offscreen
        $settings.QT_QPA_FONTDIR = "$env:SystemRoot\Fonts"
        $settings.QT_QUICK_BACKEND = 'software'
    }
    foreach ($argument in $starts) {
        $name = "luch $argument ($Platform)"
        $run = Watch-Luch "$Folder\luch.exe" $argument $settings
        $frames, $other = $run.Log.Where({ $_ -match 'time\.renderloop' }, 'Split')
        Write-Host "--- ${name}: $($frames.Count) lines about frames, $($run.Loaded.Count) files loaded"
        $other | Write-Host
        if ($run.Failure) { "${name}: $($run.Failure)" }
        Select-Complaints $run.Log | ForEach-Object { "${name}: $_" }
        Get-StrayFiles $run.Loaded $Folder @($Offscreen) | ForEach-Object { "${name} uses $_" }
    }
}

# Qt's plugin for running without a screen, which is not in the package. A copy, so
# that nothing else of Qt can be found beside it.
function Copy-Offscreen([string] $Qt, [string] $Work) {
    $folder = (New-Item -ItemType Directory "$Work\offscreen").FullName
    Copy-Item "$Qt\plugins\platforms\qoffscreen.dll" $folder
    "$folder\qoffscreen.dll"
}

# Start the program in the build directory, with all of Qt at hand.
function Get-ComparisonProblems([string] $Folder, [string] $Build, [string] $Qt, [hashtable] $Environment) {
    $settings = $Environment.Clone()
    $settings.PATH = "$Qt\bin;$($settings.PATH)"
    $settings.QT_LOGGING_RULES = 'qt.scenegraph.time.renderloop.debug=true'
    foreach ($argument in $starts) {
        $run = Watch-Luch "$Build\luch.exe" $argument $settings
        if ($run.Failure) { "luch $argument in the build directory: $($run.Failure)" }
        $files = @($run.Loaded | Where-Object { $_.StartsWith("$Qt\", 'OrdinalIgnoreCase') })
        Write-Host "--- luch $argument in the build directory: $($files.Count) files of Qt"
        $files | ForEach-Object { [IO.Path]::GetRelativePath($Qt, $_) } | Sort-Object | Write-Host
        Get-MissingFiles $files $Folder $Qt | ForEach-Object { "luch $argument needs $_" }
    }
}

function Get-PackageProblems([string] $Zip, [string] $Build, [string] $Work) {
    if ((Split-Path $Zip -Leaf) -notmatch '^Luch-(\d+\.\d+\.\d+)-windows-x64\.zip$') { return "wrong name: $Zip" }
    $version = $Matches[1]
    $unpacked = "$Work\else where"
    $folder = "$unpacked\Luch"
    [IO.Compression.ZipFile]::ExtractToDirectory($Zip, $unpacked)
    $environment = New-CleanEnvironment "$Work\user"

    Get-ChecksumProblems $Zip
    Get-LayoutProblems $unpacked
    Get-ImportProblems $folder
    Get-OutputProblems "$folder\luch.exe" $version $environment
    Get-WindowProblems $folder windows $environment
    if (-not $Build) { return }

    $qt = Get-QtFolder $Build
    Get-PathProblems $folder ($Build, (Get-CacheValue $Build CMAKE_HOME_DIRECTORY), $qt, $env:USERPROFILE)
    Get-WindowProblems $folder offscreen $environment (Copy-Offscreen $qt $Work)
    Get-ComparisonProblems $folder $Build $qt $environment
}

function Invoke-Check([string] $Zip, [string] $Build) {
    if (-not $Zip -or -not (Test-Path $Zip -PathType Leaf)) {
        throw 'usage: check-windows-package.ps1 <zip> [<build-dir>]'
    }
    $Zip = (Resolve-Path $Zip).ProviderPath
    if ($Build) { $Build = (Resolve-Path $Build).ProviderPath }
    # Beside the zip: the temporary folder may have a short name, which would not
    # match the names of loaded files.
    $work = "$(Split-Path $Zip)\check-$PID"
    New-Item -ItemType Directory $work | Out-Null
    try {
        $problems = @(Get-PackageProblems $Zip $Build $work)
    } finally {
        Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
    }
    if ($problems) { throw "$Zip is not ready:`n$($problems -join "`n")" }
    Write-Host "$Zip is complete"
}

# The packaging script and the tests load this file for its functions.
if ($MyInvocation.InvocationName -ne '.') { Invoke-Check $Zip $Build }
