<#
.SYNOPSIS
    Автоматическое обновление SmokeAPI на новую версию Steamworks SDK.

.DESCRIPTION
    1. Находит или принимает архив steamworks_sdk_<версия>.zip.
    2. Распаковывает заголовки и бинарники в res/steamworks/<версия>/.
    3. Запускает tools/steamworks_parser.exe и обновляет res/interface_lookup.json.
    4. Анализирует новые заголовки на предмет изменения версий (STEAMAPPS, SteamClient).
    5. При необходимости обновляет fallback-версии и flat-хуки в исходниках src/.
    6. При наличии D:\Yes\repos\SmokeAPI_orginal синхронизирует изменения туда.

.EXAMPLE
    .\update_sdk.ps1
    .\update_sdk.ps1 -ZipPath "C:\Users\Bread\Downloads\steamworks_sdk_165.zip"
    .\update_sdk.ps1 -Version "166"
#>

[CmdletBinding()]
param (
    [Parameter(Position = 0)]
    [string]$ZipPath,

    [Parameter(Position = 1)]
    [string]$Version
)

$ErrorActionPreference = "Stop"
$scriptDir = $PSScriptRoot
if (-not $scriptDir) { $scriptDir = (Get-Location).Path }

Write-Host "==========================================================" -ForegroundColor Cyan
Write-Host "           SmokeAPI SDK Auto-Updater                      " -ForegroundColor Cyan
Write-Host "==========================================================" -ForegroundColor Cyan

# 1. Поиск zip-архива, если путь не указан
if (-not $ZipPath) {
    $downloadsDir = Join-Path $env:USERPROFILE "Downloads"
    $foundZips = Get-ChildItem -Path $downloadsDir -Filter "steamworks_sdk_*.zip" -ErrorAction SilentlyContinue |
                 Sort-Object LastWriteTime -Descending

    if ($foundZips.Count -gt 0) {
        $ZipPath = $foundZips[0].FullName
        Write-Host "[+] Найден архив в Downloads: $ZipPath" -ForegroundColor Green
    } else {
        Write-Error "[-] Архив steamworks_sdk_*.zip не найден в Downloads. Укажите путь через параметр -ZipPath."
        return
    }
}

if (-not (Test-Path $ZipPath)) {
    Write-Error "[-] Файл не найден: $ZipPath"
    return
}

# 2. Определение версии SDK
if (-not $Version) {
    $fileName = [System.IO.Path]::GetFileName($ZipPath)
    if ($fileName -match "steamworks_sdk_([0-9a-zA-Z]+)\.zip") {
        $Version = $matches[1]
    } else {
        Write-Host "[?] Введите номер версии (например, 165 или 166): " -NoNewline -ForegroundColor Yellow
        $Version = Read-Host
    }
}

if (-not $Version) {
    Write-Error "[-] Не удалось определить версию SDK."
    return
}

Write-Host "[*] Версия SDK: $Version" -ForegroundColor Cyan

# 3. Пути назначения
$destDir = Join-Path $scriptDir "res\steamworks\$Version"
$headersDir = Join-Path $destDir "headers\steam"
$binWinDir = Join-Path $destDir "binaries"
$binLinux32Dir = Join-Path $destDir "binaries\linux32"
$binLinux64Dir = Join-Path $destDir "binaries\linux64"

New-Item -ItemType Directory -Force -Path $headersDir | Out-Null
New-Item -ItemType Directory -Force -Path $binWinDir | Out-Null
New-Item -ItemType Directory -Force -Path $binLinux32Dir | Out-Null
New-Item -ItemType Directory -Force -Path $binLinux64Dir | Out-Null

Write-Host "[*] Распаковка архива в $destDir..." -ForegroundColor Yellow

Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::OpenRead($ZipPath)
$extractedCount = 0

try {
    foreach ($entry in $zip.Entries) {
        $name = $entry.FullName
        $targetPath = $null

        if ($name -like "sdk/public/steam/*.h") {
            $fName = [System.IO.Path]::GetFileName($name)
            $targetPath = Join-Path $headersDir $fName
        }
        elseif ($name -eq "sdk/redistributable_bin/steam_api.dll") {
            $targetPath = Join-Path $binWinDir "steam_api.dll"
        }
        elseif ($name -eq "sdk/redistributable_bin/win64/steam_api64.dll") {
            $targetPath = Join-Path $binWinDir "steam_api64.dll"
        }
        elseif ($name -eq "sdk/redistributable_bin/linux32/libsteam_api.so") {
            $targetPath = Join-Path $binLinux32Dir "libsteam_api.so"
        }
        elseif ($name -eq "sdk/redistributable_bin/linux64/libsteam_api.so") {
            $targetPath = Join-Path $binLinux64Dir "libsteam_api.so"
        }

        if ($targetPath) {
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $targetPath, $true)
            $extractedCount++
        }
    }
} finally {
    $zip.Dispose()
}

Write-Host "[+] Извлечено $extractedCount файлов в res\steamworks\$Version." -ForegroundColor Green

# 4. Запуск steamworks_parser.exe
$parserPath = Join-Path $scriptDir "tools\steamworks_parser.exe"
if (-not (Test-Path $parserPath)) {
    # Попробуем найти в Downloads или build
    $altParser = Join-Path $env:USERPROFILE "Downloads\steamworks_parser.exe"
    if (Test-Path $altParser) {
        Copy-Item $altParser $parserPath -Force
    } else {
        $buildParser = Join-Path $scriptDir "build\steamworks_parser.exe"
        if (Test-Path $buildParser) {
            Copy-Item $buildParser $parserPath -Force
        }
    }
}

if (-not (Test-Path $parserPath)) {
    Write-Error "[-] Утилита steamworks_parser.exe не найдена по пути: $parserPath"
    return
}

Write-Host "[*] Запуск генератора таблицы интерфейсов (steamworks_parser.exe)..." -ForegroundColor Yellow
$resDir = Join-Path $scriptDir "res"
Push-Location $resDir
try {
    & $parserPath
    if ($LASTEXITCODE -ne 0) {
        Write-Error "[-] Ошибка выполнения парсера (код возврата: $LASTEXITCODE)."
        return
    }
} finally {
    Pop-Location
}

Write-Host "[+] res\interface_lookup.json успешно обновлен!" -ForegroundColor Green

# 5. Анализ новых версий в заголовках
$isteamapps = Join-Path $headersDir "isteamapps.h"
$isteamclient = Join-Path $headersDir "isteamclient.h"
$steam_api_flat = Join-Path $headersDir "steam_api_flat.h"

$newAppsVer = $null
if (Test-Path $isteamapps) {
    $match = Select-String -Path $isteamapps -Pattern '#define\s+STEAMAPPS_INTERFACE_VERSION\s+"([^"]+)"'
    if ($match -and $match.Matches.Groups.Count -gt 1) {
        $newAppsVer = $match.Matches.Groups[1].Value
    }
}

$newClientVer = $null
if (Test-Path $isteamclient) {
    $match = Select-String -Path $isteamclient -Pattern '#define\s+STEAMCLIENT_INTERFACE_VERSION\s+"([^"]+)"'
    if ($match -and $match.Matches.Groups.Count -gt 1) {
        $newClientVer = $match.Matches.Groups[1].Value
    }
}

$newFlatAppsFn = $null
if (Test-Path $steam_api_flat) {
    $match = Select-String -Path $steam_api_flat -Pattern 'S_API\s+ISteamApps\s*\*\s*(SteamAPI_SteamApps_v[0-9]+)\(\);'
    if ($match -and $match.Matches.Groups.Count -gt 1) {
        $newFlatAppsFn = $match.Matches.Groups[1].Value
    }
}

Write-Host "`n[*] Обнаруженные версии интерфейсов в SDK ${Version}:" -ForegroundColor Cyan
Write-Host "    - STEAMAPPS_INTERFACE_VERSION: $newAppsVer" -ForegroundColor White
Write-Host "    - STEAMCLIENT_INTERFACE_VERSION: $newClientVer" -ForegroundColor White
Write-Host "    - Flat Accessor: $newFlatAppsFn" -ForegroundColor White

# 6. Проверка и обновление src/steam_api/steam_interfaces.cpp
$interfacesCpp = Join-Path $scriptDir "src\steam_api\steam_interfaces.cpp"
if (Test-Path $interfacesCpp) {
    $content = Get-Content -Raw $interfacesCpp
    $modified = $false

    if ($newAppsVer) {
        $oldPattern = '(?s)(data\.entry_map\s*=\s*\{[^}]*BIsSubscribedApp.*?map\.emplace\("STEAMAPPS_INTERFACE_VERSION",\s*std::move\(data\)\);)'
        if ($content -match 'data\.fallback_version\s*=\s*"STEAMAPPS_INTERFACE_VERSION[0-9]+";') {
            $updated = $content -replace 'data\.fallback_version\s*=\s*"STEAMAPPS_INTERFACE_VERSION[0-9]+";', "data.fallback_version = `"$newAppsVer`";"
            if ($updated -ne $content) {
                $content = $updated
                $modified = $true
                Write-Host "[+] Обновлена fallback-версия STEAMAPPS -> $newAppsVer" -ForegroundColor Green
            }
        }
    }

    if ($newClientVer) {
        if ($content -match 'data\.fallback_version\s*=\s*"SteamClient[0-9]+";') {
            $updated = $content -replace 'data\.fallback_version\s*=\s*"SteamClient[0-9]+";', "data.fallback_version = `"$newClientVer`";"
            if ($updated -ne $content) {
                $content = $updated
                $modified = $true
                Write-Host "[+] Обновлена fallback-версия SteamClient -> $newClientVer" -ForegroundColor Green
            }
        }
    }

    if ($modified) {
        Set-Content -Path $interfacesCpp -Value $content -NoNewline
    }
}

# 7. Проверка и обновление src/smoke_api/smoke_api.cpp
$smokeApiCpp = Join-Path $scriptDir "src\smoke_api\smoke_api.cpp"
if ((Test-Path $smokeApiCpp) -and $newFlatAppsFn -and $newAppsVer) {
    $content = Get-Content -Raw $smokeApiCpp
    if (-not ($content.Contains($newFlatAppsFn))) {
        Write-Host "[*] Добавление хука для $newFlatAppsFn в src\smoke_api\smoke_api.cpp..." -ForegroundColor Yellow

        $hookCode = @"
C_DECL(void*) $newFlatAppsFn() {
    static const auto original = KB_HOOK_GET_HOOKED_FN($newFlatAppsFn);
    const auto ptr = original();
    steam_interfaces::hook_virtuals(ptr, "$newAppsVer");
    return ptr;
}
"@
        # Вставляем перед другими Flat APIs
        $anchor = "// Flat APIs"
        if ($content.Contains($anchor)) {
            $content = $content.Replace($anchor, "$anchor`r`n$hookCode")
        }

        # Добавляем в hook_flat_apis
        $detourLine = "KB_HOOK_DETOUR_MODULE($newFlatAppsFn, steam_api_handle);"
        $detourAnchor = "KB_HOOK_DETOUR_MODULE(SteamAPI_SteamApps_"
        if ($content.Contains($detourAnchor)) {
            $firstDetour = $content.IndexOf($detourAnchor)
            $content = $content.Insert($firstDetour, "$detourLine`r`n        ")
        }

        Set-Content -Path $smokeApiCpp -Value $content -NoNewline
        Write-Host "[+] Хук для $newFlatAppsFn успешно добавлен в smoke_api.cpp!" -ForegroundColor Green
    }
}

# 8. Синхронизация с SmokeAPI_orginal (если существует)
$siblingRepo = "D:\Yes\repos\SmokeAPI_orginal"
if (Test-Path $siblingRepo) {
    Write-Host "`n[*] Синхронизация с $siblingRepo..." -ForegroundColor Yellow
    $destSibling = Join-Path $siblingRepo "res\steamworks\$Version"
    Copy-Item $destDir $destSibling -Recurse -Force
    Copy-Item (Join-Path $scriptDir "res\interface_lookup.json") (Join-Path $siblingRepo "res\interface_lookup.json") -Force
    if (Test-Path $interfacesCpp) {
        Copy-Item $interfacesCpp (Join-Path $siblingRepo "src\steam_api\steam_interfaces.cpp") -Force
    }
    if (Test-Path $smokeApiCpp) {
        Copy-Item $smokeApiCpp (Join-Path $siblingRepo "src\smoke_api\smoke_api.cpp") -Force
    }
    Write-Host "[+] Синхронизация с SmokeAPI_orginal завершена!" -ForegroundColor Green
}

Write-Host "`n==========================================================" -ForegroundColor Green
Write-Host "     Обновление на SDK $Version успешно завершено!        " -ForegroundColor Green
Write-Host "==========================================================" -ForegroundColor Green
