param(
    [string]$TargetDir = '',
    [switch]$Silent
)

$ErrorActionPreference = 'Stop'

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
    }
    return $null
}

function Find-FirstFile {
    param([string[]]$Candidates)
    foreach ($c in $Candidates) {
        if (Test-Path -LiteralPath $c -PathType Leaf) { return $c }
    }
    return $null
}

try {
    $pkgRoot = Split-Path -Parent $PSScriptRoot

    $loaderSource = Find-FirstFile @(
        (Join-Path $pkgRoot 'p2p_loader.dll'),
        (Join-Path $pkgRoot 'plugin\Release\p2p_loader.dll')
    )
    $coreSource = Find-FirstFile @(
        (Join-Path $pkgRoot 'shvi\shvi_core.dll'),
        (Join-Path $pkgRoot 'shvi_core.dll'),
        (Join-Path $pkgRoot 'runtime\shvi\shvi_core.dll'),
        (Join-Path $pkgRoot 'plugin\shvi\Release\shvi_core.dll')
    )
    $serverSource = Find-FirstFile @(
        (Join-Path $pkgRoot 'shvi\p2p_server.exe'),
        (Join-Path $pkgRoot 'p2p_server.exe'),
        (Join-Path $pkgRoot 'plugin\Release\p2p_server.exe')
    )
    $asiSource = Find-FirstFile @(
        (Join-Path $pkgRoot 'shvi\plugins\story_probe.asi'),
        (Join-Path $pkgRoot 'plugins\story_probe.asi'),
        (Join-Path $pkgRoot 'runtime\shvi\plugins\story_probe.asi'),
        (Join-Path $pkgRoot 'plugin\Release\story_probe.asi')
    )
    $nativesSource = Find-FirstFile @(
        (Join-Path $pkgRoot 'shvi\natives\1794606036.json'),
        (Join-Path $pkgRoot 'natives\1794606036.json'),
        (Join-Path $pkgRoot 'runtime\shvi\natives\1794606036.json')
    )
    $iniSource = Find-FirstFile @(
        (Join-Path $pkgRoot 'shvi\coop.ini'),
        (Join-Path $pkgRoot 'coop.ini'),
        (Join-Path $pkgRoot 'runtime\shvi\coop.ini')
    )

    Write-Host "=====================================================" -ForegroundColor Cyan
    Write-Host "   GTAVI-P2P-Coop (2-4 Players) Suspect Installer    " -ForegroundColor Cyan
    Write-Host "=====================================================" -ForegroundColor Cyan
    Write-Host ""

    if (-not $loaderSource -or -not $coreSource -or -not $asiSource) {
        throw "Missing compiled mod files (p2p_loader.dll / shvi\shvi_core.dll / shvi\plugins\story_probe.asi). Extract the full GTAVI-P2P-Coop-Windows-x64.zip before running this installer!"
    }

    if (-not $TargetDir) {
        $detected = Resolve-SuspectModsDir
        if ($detected) {
            Write-Host "[FOUND] Suspect Launcher mods folder: $detected" -ForegroundColor Green
            $TargetDir = $detected
        }
    }

    if (-not $TargetDir) {
        try {
            Add-Type -AssemblyName System.Windows.Forms | Out-Null
            $dialog = New-Object System.Windows.Forms.FolderBrowserDialog
            $dialog.Description = "Select your Suspect mods folder (or GTA VI runtime/game folder)"
            $dialog.ShowNewFolderButton = $true
            if ($dialog.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) {
                $TargetDir = $dialog.SelectedPath
            }
        } catch {}
    }

    if (-not $TargetDir) {
        $TargetDir = Read-Host "Paste the path to your Suspect mods folder"
    }
    $TargetDir = $TargetDir.Trim().Trim('"')
    if (-not $TargetDir) { throw "No destination folder selected." }

    $modsRoot = $TargetDir
    if ((Split-Path -Leaf $TargetDir) -ine 'mods' -and (Test-Path -LiteralPath (Join-Path $TargetDir 'mods') -PathType Container)) {
        $modsRoot = Join-Path $TargetDir 'mods'
    }

    $shviDir = Join-Path $modsRoot 'shvi'
    $pluginDir = Join-Path $shviDir 'plugins'
    $nativesDir = Join-Path $shviDir 'natives'
    New-Item -ItemType Directory -Force -Path $modsRoot, $shviDir, $pluginDir, $nativesDir | Out-Null

    # Stop any lingering p2p_server.exe and remove old mod binaries cleanly before installing.
    $srvProc = Get-Process -Name 'p2p_server' -ErrorAction SilentlyContinue
    if ($srvProc) {
        Stop-Process -Name 'p2p_server' -Force -ErrorAction SilentlyContinue
        Start-Sleep -Milliseconds 350
    }
    foreach ($old in @(
        (Join-Path $modsRoot 'p2p_loader.dll'),
        (Join-Path $modsRoot 'shvi_core.dll'),
        (Join-Path $modsRoot 'story_probe.asi'),
        (Join-Path $modsRoot 'p2p_server.exe'),
        (Join-Path $shviDir 'shvi_core.dll'),
        (Join-Path $shviDir 'p2p_server.exe'),
        (Join-Path $pluginDir 'story_probe.asi'),
        (Join-Path $nativesDir '1794606036.json')
    )) {
        if (Test-Path -LiteralPath $old -PathType Leaf) {
            Remove-Item -LiteralPath $old -Force
            Write-Host "[CLEAN] Removed old $old" -ForegroundColor Yellow
        }
    }

    $loaderDest = Join-Path $modsRoot 'p2p_loader.dll'
    Copy-Item -LiteralPath $loaderSource -Destination $loaderDest -Force
    Unblock-File -LiteralPath $loaderDest -ErrorAction SilentlyContinue
    Write-Host "[OK] Installed universal loader   -> $loaderDest" -ForegroundColor Green

    $coreDest = Join-Path $shviDir 'shvi_core.dll'
    Copy-Item -LiteralPath $coreSource -Destination $coreDest -Force
    Unblock-File -LiteralPath $coreDest -ErrorAction SilentlyContinue
    Write-Host "[OK] Installed ScriptHook VI core -> $coreDest" -ForegroundColor Green

    $asiDest = Join-Path $pluginDir 'story_probe.asi'
    Copy-Item -LiteralPath $asiSource -Destination $asiDest -Force
    Unblock-File -LiteralPath $asiDest -ErrorAction SilentlyContinue
    Write-Host "[OK] Installed P2P Co-op plugin   -> $asiDest" -ForegroundColor Green

    if ($serverSource) {
        $serverDest = Join-Path $shviDir 'p2p_server.exe'
        Copy-Item -LiteralPath $serverSource -Destination $serverDest -Force
        Unblock-File -LiteralPath $serverDest -ErrorAction SilentlyContinue
        Write-Host "[OK] Installed dedicated server   -> $serverDest" -ForegroundColor Green
    }

    if ($nativesSource) {
        $nativesDest = Join-Path $nativesDir '1794606036.json'
        Copy-Item -LiteralPath $nativesSource -Destination $nativesDest -Force
        Write-Host "[OK] Installed GTA VI NativeDB    -> $nativesDest" -ForegroundColor Green
    }

    $iniDest = Join-Path $shviDir 'coop.ini'
    if ($iniSource) {
        if (-not (Test-Path -LiteralPath $iniDest -PathType Leaf)) {
            Copy-Item -LiteralPath $iniSource -Destination $iniDest -Force
            Write-Host "[OK] Installed config             -> $iniDest" -ForegroundColor Green
        } else {
            Write-Host "[OK] Kept existing config         -> $iniDest" -ForegroundColor Green
        }
    }

    foreach ($helper in @('Configure-P2P.ps1', 'Allow-P2P-Firewall.cmd', 'Update-GTAVI-P2P-Coop.cmd')) {
        $hSrc = Join-Path $pkgRoot $helper
        if (Test-Path -LiteralPath $hSrc -PathType Leaf) {
            Copy-Item -LiteralPath $hSrc -Destination (Join-Path $modsRoot $helper) -Force
        }
    }

    Write-Host ""
    Write-Host "SUCCESS! GTAVI-P2P-Coop is installed into Suspect Launcher!" -ForegroundColor Green
    Write-Host "  Folder: $modsRoot"
    Write-Host ""

    if (-not $Silent) {
        $fwNow = Read-Host "Allow UDP port 7777 in Windows Firewall so your brother/friends can connect? [Y/n]"
        if (-not $fwNow -or $fwNow -match '^[Yy]') {
            $fwScript = Join-Path $modsRoot 'Allow-P2P-Firewall.cmd'
            if (Test-Path -LiteralPath $fwScript -PathType Leaf) {
                Start-Process -FilePath $fwScript -Verb RunAs -Wait -ErrorAction SilentlyContinue
            }
        }
        $setupNow = Read-Host "Configure your P2P Name / Host / Join settings now? [Y/n]"
        if (-not $setupNow -or $setupNow -match '^[Yy]') {
            $cfgScript = Join-Path $modsRoot 'Configure-P2P.ps1'
            if (Test-Path -LiteralPath $cfgScript -PathType Leaf) {
                & $cfgScript
            }
        }
    }

    Write-Host ""
    Write-Host "Next steps:" -ForegroundColor Cyan
    Write-Host "  1. Open Suspect Launcher and click Play."
    Write-Host "  2. Once in Story Mode, press F8 (or LB/L1 + D-pad Left)."
    Write-Host "  3. Open 'Multiplayer' -> Host Session (Tailscale P2P) or Scan for Hosts to join."
} catch {
    Write-Host ""
    Write-Host "[ERROR] $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
