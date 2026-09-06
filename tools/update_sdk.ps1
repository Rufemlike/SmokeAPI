<#
.SYNOPSIS
    Automates the process of adding/updating a Steamworks SDK version in SmokeAPI.

.DESCRIPTION
    1. Extracts headers and binaries from a Steamworks SDK archive into res/steamworks/<version>.
    2. Runs steamworks_parser to re-generate res/interface_lookup.json.
    3. Displays the newly added and updated interface versions.

.PARAMETER Version
    The SDK version string (e.g. "165", "166"). If not provided, it will be inferred from the zip filename.

.PARAMETER ZipPath
    Path to the steamworks_sdk_<version>.zip archive. Defaults to searching in ~/Downloads.

.EXAMPLE
    .\tools\update_sdk.ps1 -Version 165
    .\tools\update_sdk.ps1 -ZipPath "C:\Users\Bread\Downloads\steamworks_sdk_166.zip"
#>

[CmdletBinding()]
param (
    [Parameter(Position = 0)]
    [string]$Version,

    [Parameter(Position = 1)]
    [string]$ZipPath,

    [switch]$SkipParser
)

$ErrorActionPreference = "Stop"

# Determine repository root
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$resDir = Join-Path $repoRoot "res"
$steamworksDir = Join-Path $resDir "steamworks"
$lookupJsonPath = Join-Path $resDir "interface_lookup.json"

Write-Host "=================================================" -ForegroundColor Cyan
Write-Host " SmokeAPI Steamworks SDK Updater" -ForegroundColor Cyan
Write-Host "=================================================" -ForegroundColor Cyan

# 1. Locate Zip file
if (-not $ZipPath) {
    if ($Version) {
        $candidate = Join-Path "$env:USERPROFILE\Downloads" "steamworks_sdk_$Version.zip"
        if (Test-Path $candidate) {
            $ZipPath = $candidate
        }
    }
    
    if (-not $ZipPath) {
        # Search for newest zip in Downloads
        $downloadsZip = Get-ChildItem -Path "$env:USERPROFILE\Downloads" -Filter "steamworks_sdk_*.zip" -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1

        if ($downloadsZip) {
            $ZipPath = $downloadsZip.FullName
            Write-Host "Found SDK archive in Downloads: $($downloadsZip.Name)" -ForegroundColor Yellow
        } else {
            throw "Could not automatically find any 'steamworks_sdk_*.zip' in Downloads. Please specify -ZipPath or -Version."
        }
    }
}

if (-not (Test-Path $ZipPath)) {
    throw "Zip archive not found at path: $ZipPath"
}

# 2. Determine Version from filename if not specified
if (-not $Version) {
    if ($ZipPath -match 'steamworks_sdk_([0-9a-zA-Z_]+)\.zip') {
        $Version = $Matches[1]
    } else {
        throw "Could not determine SDK version from filename '$ZipPath'. Please pass -Version parameter explicitly."
    }
}

Write-Host "[1/3] Processing SDK version: $Version" -ForegroundColor Green
Write-Host "      Archive: $ZipPath" -ForegroundColor DarkGray

$destVersionDir = Join-Path $steamworksDir $Version
$destHeadersDir = Join-Path $destVersionDir "headers\steam"
$destBinariesDir = Join-Path $destVersionDir "binaries"
$destLinux32Dir = Join-Path $destBinariesDir "linux32"
$destLinux64Dir = Join-Path $destBinariesDir "linux64"

# Create destination directories
New-Item -ItemType Directory -Force -Path $destHeadersDir | Out-Null
New-Item -ItemType Directory -Force -Path $destLinux32Dir | Out-Null
New-Item -ItemType Directory -Force -Path $destLinux64Dir | Out-Null

# 3. Unpack archive
Write-Host "[2/3] Extracting files into res/steamworks/$Version..." -ForegroundColor Green

Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::OpenRead($ZipPath)

$headerCount = 0
$binaryCount = 0

try {
    foreach ($entry in $zip.Entries) {
        # C/C++ Headers
        if ($entry.FullName -like "sdk/public/steam/*.h") {
            $fileName = [System.IO.Path]::GetFileName($entry.FullName)
            $outFile = Join-Path $destHeadersDir $fileName
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $outFile, $true)
            $headerCount++
        }
        # Windows 32-bit binary
        elseif ($entry.FullName -eq "sdk/redistributable_bin/steam_api.dll") {
            $outFile = Join-Path $destBinariesDir "steam_api.dll"
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $outFile, $true)
            $binaryCount++
        }
        # Windows 64-bit binary
        elseif ($entry.FullName -eq "sdk/redistributable_bin/win64/steam_api64.dll") {
            $outFile = Join-Path $destBinariesDir "steam_api64.dll"
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $outFile, $true)
            $binaryCount++
        }
        # Linux 32-bit binary
        elseif ($entry.FullName -eq "sdk/redistributable_bin/linux32/libsteam_api.so") {
            $outFile = Join-Path $destLinux32Dir "libsteam_api.so"
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $outFile, $true)
            $binaryCount++
        }
        # Linux 64-bit binary
        elseif ($entry.FullName -eq "sdk/redistributable_bin/linux64/libsteam_api.so") {
            $outFile = Join-Path $destLinux64Dir "libsteam_api.so"
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $outFile, $true)
            $binaryCount++
        }
    }
} finally {
    $zip.Dispose()
}

Write-Host "      Extracted $headerCount headers and $binaryCount binaries." -ForegroundColor DarkGray

if ($SkipParser) {
    Write-Host "Skipping parser execution (-SkipParser specified)." -ForegroundColor Yellow
    return
}

# 4. Locate steamworks_parser executable
$parserExe = $null
$possiblePaths = @(
    (Join-Path $repoRoot "build\steamworks_parser.exe"),
    (Join-Path $repoRoot "steamworks_parser.exe"),
    (Join-Path $repoRoot "tools\steamworks_parser.exe")
)

foreach ($path in $possiblePaths) {
    if (Test-Path $path) {
        $parserExe = $path
        break
    }
}

if (-not $parserExe) {
    Write-Host "[WARNING] steamworks_parser.exe not found!" -ForegroundColor Yellow
    Write-Host "Please build steamworks_parser first or place it in 'build\steamworks_parser.exe'." -ForegroundColor Yellow
    return
}

Write-Host "[3/3] Running steamworks_parser to rebuild interface_lookup.json..." -ForegroundColor Green

# Read current lookup to compare after parsing
$oldKeys = @()
if (Test-Path $lookupJsonPath) {
    try {
        $oldJson = Get-Content $lookupJsonPath -Raw | ConvertFrom-Json
        $oldKeys = $oldJson.psobject.properties.Name
    } catch {
        $oldKeys = @()
    }
}

# Execute parser from the res folder
Push-Location $resDir
try {
    & $parserExe
} finally {
    Pop-Location
}

# Compare results
if (Test-Path $lookupJsonPath) {
    $newJson = Get-Content $lookupJsonPath -Raw | ConvertFrom-Json
    $newKeys = $newJson.psobject.properties.Name
    $addedKeys = $newKeys | Where-Object { $_ -notin $oldKeys }

    Write-Host ""
    Write-Host "=================================================" -ForegroundColor Cyan
    Write-Host " Update Summary" -ForegroundColor Cyan
    Write-Host "=================================================" -ForegroundColor Cyan
    Write-Host "Total interfaces registered: $($newKeys.Count)" -ForegroundColor White

    if ($addedKeys.Count -gt 0) {
        Write-Host "New interfaces added ($($addedKeys.Count)):" -ForegroundColor Green
        foreach ($k in $addedKeys) {
            $methods = ($newJson.$k.psobject.properties.Name).Count
            Write-Host "  + $k ($methods methods)" -ForegroundColor Green
        }
    } else {
        Write-Host "No new interface version names added (existing interfaces were refreshed)." -ForegroundColor Gray
    }
    Write-Host ""
    Write-Host "File updated: $lookupJsonPath" -ForegroundColor Cyan
}

Write-Host "Done! Remember to recompile SmokeAPI (.\build.ps1) so the new lookup map is embedded." -ForegroundColor Magenta
