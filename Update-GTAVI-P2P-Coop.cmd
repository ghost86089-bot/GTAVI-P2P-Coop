<# :
@echo off
setlocal
title GTAVI-P2P-Coop 1-Click Installer and Auto-Updater
powershell -NoProfile -ExecutionPolicy Bypass -Command "iex ((Get-Content -LiteralPath '%~f0' -Raw))"
set "EC=%ERRORLEVEL%"
echo.
if "%EC%"=="0" (
    echo Press any key to close...
) else (
    echo [FAILED] Update did not complete. Press any key to close...
)
pause >nul
exit /b %EC%
#>

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$Repo = 'ghost86089-bot/GTAVI-P2P-Coop'
$ApiUrl = "https://api.github.com/repos/$Repo/releases/latest"

function Resolve-SuspectModsDir {
    if ($env:SUSPECT_HOME -and (Test-Path -LiteralPath $env:SUSPECT_HOME -PathType Container)) {
        return (Join-Path $env:SUSPECT_HOME 'mods')
    }
    if ($env:VICTORY_SUSPECT_HOME -and (Test-Path -LiteralPath $env:VICTORY_SUSPECT_HOME -PathType Container)) {
        return (Join-Path $env:VICTORY_SUSPECT_HOME 'mods')
    }
    if ($env:LOCALAPPDATA) {
        $suspectRoot = Join-Path $env:LOCALAPPDATA 'Suspect'
        $homeTxt = Join-Path $suspectRoot 'home.txt'
        if (Test-Path -LiteralPath $homeTxt -PathType Leaf) {
            $chosen = (Get-Content -LiteralPath $homeTxt -TotalCount 1 -ErrorAction SilentlyContinue)
            if ($chosen) {
                $chosen = $chosen.Trim()
                if ($chosen -and (Test-Path -LiteralPath $chosen -PathType Container)) {
                    return (Join-Path $chosen 'mods')
                }
            }
        }
        if (Test-Path -LiteralPath $suspectRoot -PathType Container) {
            return (Join-Path $suspectRoot 'mods')
        }
        $legacyRoot = Join-Path $env:LOCALAPPDATA 'VIctorySuspect'
        if (Test-Path -LiteralPath $legacyRoot -PathType Container) {
            return (Join-Path $legacyRoot 'mods')
        }
        # Default Suspect Launcher location if not created yet
        return (Join-Path $suspectRoot 'mods')
    }
    throw 'Could not determine LOCALAPPDATA path.'
}

try {
    Write-Host '============================================================' -ForegroundColor Cyan
    Write-Host '    GTAVI-P2P-Coop 1-Click Clean Installer & Auto-Updater   ' -ForegroundColor Cyan
    Write-Host '============================================================' -ForegroundColor Cyan
    Write-Host ''

    # 1. Check if GTA VI is currently running
    $gameProc = Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match '^game_scarlett' }
    if ($gameProc) {
        throw 'GTA VI (game_scarlett_master.exe) is currently running. Please close the game first, then double-click this updater again.'
    }

    # Stop any lingering p2p_server.exe gracefully via UDP ServerShutdown (works even if elevated!), then fallback to Stop-Process.
    $srvProc = Get-Process -Name 'p2p_server' -ErrorAction SilentlyContinue
    if ($srvProc) {
        Write-Host '[CLEAN] Stopping running p2p_server.exe...' -ForegroundColor Yellow
        try {
            $udp = New-Object System.Net.Sockets.UdpClient
            foreach ($ver in @(3, 2, 1)) {
                [byte[]]$pkt = @(0x34, 0x50, 0x32, 0x50, [byte]$ver, 0x00, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00)
                $null = $udp.Send($pkt, $pkt.Length, '127.0.0.1', 7777)
            }
            $udp.Close()
        } catch {}
        Start-Sleep -Milliseconds 350
        Stop-Process -Name 'p2p_server' -Force -ErrorAction SilentlyContinue
        Start-Sleep -Milliseconds 350
    }

    # 2. Resolve Suspect mods folder & check installed version
    $modsRoot = Resolve-SuspectModsDir
    $shviDir = Join-Path $modsRoot 'shvi'
    $pluginDir = Join-Path $shviDir 'plugins'
    $nativesDir = Join-Path $shviDir 'natives'
    $versionFile = Join-Path $shviDir 'version.txt'
    $oldVersion = if (Test-Path -LiteralPath $versionFile -PathType Leaf) {
        (Get-Content -LiteralPath $versionFile -TotalCount 1 -ErrorAction SilentlyContinue).Trim()
    } else {
        'unknown/none'
    }
    Write-Host "[TARGET] Suspect mods folder: $modsRoot" -ForegroundColor Gray
    Write-Host "[INFO]   Installed version  : $oldVersion" -ForegroundColor Gray

    # 3. Query GitHub for the latest release
    Write-Host "[FETCH]  Checking GitHub for newest release ($Repo)..." -ForegroundColor Cyan
    $headers = @{ 'User-Agent' = 'GTAVI-P2P-Coop-Updater' }
    $release = Invoke-RestMethod -Uri $ApiUrl -Headers $headers -TimeoutSec 20
    $tag = $release.tag_name
    $zipAsset = $release.assets | Where-Object { $_.name -like 'GTAVI-P2P-Coop-*.zip' } | Select-Object -First 1
    if (-not $zipAsset) {
        $zipAsset = $release.assets | Where-Object { $_.name -like '*.zip' } | Select-Object -First 1
    }
    if (-not $zipAsset) {
        throw "Latest release ($tag) has no ZIP asset."
    }

    Write-Host "[FOUND]  Newest version     : $tag ($($zipAsset.name))" -ForegroundColor Green

    # 4. Download & extract newest release to temp folder
    $tempRoot = Join-Path $env:TEMP ('GTAVI-P2P-Coop-Update-' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
    $zipPath = Join-Path $tempRoot $zipAsset.name
    $extractDir = Join-Path $tempRoot 'extracted'
    New-Item -ItemType Directory -Force -Path $tempRoot, $extractDir | Out-Null

    try {
        Write-Host "[DOWN]   Downloading $($zipAsset.name)..." -ForegroundColor Cyan
        Invoke-WebRequest -Uri $zipAsset.browser_download_url -OutFile $zipPath -Headers $headers -UseBasicParsing -TimeoutSec 120
        Write-Host '[UNZIP]  Extracting package...' -ForegroundColor Cyan
        Expand-Archive -LiteralPath $zipPath -DestinationPath $extractDir -Force

        # 5. Back up existing coop.ini so user settings are preserved
        $iniDest = Join-Path $shviDir 'coop.ini'
        $savedIni = $null
        if (Test-Path -LiteralPath $iniDest -PathType Leaf) {
            $savedIni = Join-Path $tempRoot 'coop.ini.bak'
            Copy-Item -LiteralPath $iniDest -Destination $savedIni -Force
        }

        # 6. Remove ALL old mod files cleanly
        Write-Host '[CLEAN]  Removing old mod files...' -ForegroundColor Yellow
        $oldFiles = @(
            (Join-Path $modsRoot 'p2p_loader.dll'),
            (Join-Path $modsRoot 'p2p_loader.log'),
            (Join-Path $modsRoot 'shvi_core.dll'),
            (Join-Path $modsRoot 'story_probe.asi'),
            (Join-Path $modsRoot 'p2p_server.exe'),
            (Join-Path $modsRoot 'Allow-P2P-Firewall.cmd'),
            (Join-Path $modsRoot 'Configure-P2P.ps1'),
            (Join-Path $shviDir 'shvi_core.dll'),
            (Join-Path $shviDir 'p2p_server.exe'),
            (Join-Path $shviDir 'p2p_server.log'),
            (Join-Path $pluginDir 'story_probe.asi'),
            (Join-Path $nativesDir '1794606036.json')
        )
        foreach ($f in $oldFiles) {
            if (Test-Path -LiteralPath $f -PathType Leaf) {
                Remove-Item -LiteralPath $f -Force
            }
        }

        # 7. Install fresh files from newest release
        New-Item -ItemType Directory -Force -Path $modsRoot, $shviDir, $pluginDir, $nativesDir | Out-Null

        $installMap = @(
            @{ Src = 'p2p_loader.dll';                Dst = (Join-Path $modsRoot 'p2p_loader.dll');       Req = $true },
            @{ Src = 'shvi\shvi_core.dll';            Dst = (Join-Path $shviDir 'shvi_core.dll');         Req = $true },
            @{ Src = 'shvi\plugins\story_probe.asi';  Dst = (Join-Path $pluginDir 'story_probe.asi');     Req = $true },
            @{ Src = 'shvi\p2p_server.exe';           Dst = (Join-Path $shviDir 'p2p_server.exe');        Req = $true },
            @{ Src = 'shvi\natives\1794606036.json';  Dst = (Join-Path $nativesDir '1794606036.json');    Req = $true },
            @{ Src = 'Allow-P2P-Firewall.cmd';        Dst = (Join-Path $modsRoot 'Allow-P2P-Firewall.cmd'); Req = $false },
            @{ Src = 'Configure-P2P.ps1';             Dst = (Join-Path $modsRoot 'Configure-P2P.ps1');    Req = $false },
            @{ Src = 'Update-GTAVI-P2P-Coop.cmd';     Dst = (Join-Path $modsRoot 'Update-GTAVI-P2P-Coop.cmd'); Req = $false }
        )

        foreach ($item in $installMap) {
            $srcPath = Join-Path $extractDir $item.Src
            if (Test-Path -LiteralPath $srcPath -PathType Leaf) {
                Copy-Item -LiteralPath $srcPath -Destination $item.Dst -Force
                Unblock-File -LiteralPath $item.Dst -ErrorAction SilentlyContinue
            } elseif ($item.Req) {
                throw "Release archive is missing required file: $($item.Src)"
            }
        }

        # Restore saved coop.ini or copy default
        if ($savedIni -and (Test-Path -LiteralPath $savedIni -PathType Leaf)) {
            Copy-Item -LiteralPath $savedIni -Destination $iniDest -Force
            Write-Host "[OK]     Preserved your coop.ini settings" -ForegroundColor Green
        } elseif (Test-Path -LiteralPath (Join-Path $extractDir 'shvi\coop.ini') -PathType Leaf) {
            Copy-Item -LiteralPath (Join-Path $extractDir 'shvi\coop.ini') -Destination $iniDest -Force
        }

        Set-Content -LiteralPath $versionFile -Value $tag -Encoding ASCII

        Write-Host ''
        Write-Host '============================================================' -ForegroundColor Green
        Write-Host "  SUCCESS! Updated GTAVI-P2P-Coop: $oldVersion -> $tag" -ForegroundColor Green
        Write-Host "  Installed to: $modsRoot" -ForegroundColor Green
        Write-Host '============================================================' -ForegroundColor Green
        Write-Host ''
        Write-Host 'Launch GTA VI in Suspect Launcher and press F8 -> Multiplayer!' -ForegroundColor Cyan
    } finally {
        if (Test-Path -LiteralPath $tempRoot) {
            Remove-Item -LiteralPath $tempRoot -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
    exit 0
} catch {
    Write-Host ''
    Write-Host "[ERROR] $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
