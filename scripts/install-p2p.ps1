param(
    [string]$TargetDir = '',
    [switch]$Silent
)

$ErrorActionPreference = 'Stop'

function Resolve-SuspectModsDir {
    # Exact resolution order matching Suspect Launcher (home/place.rs):
    # 1. SUSPECT_HOME env var
    if ($env:SUSPECT_HOME -and (Test-Path -LiteralPath $env:SUSPECT_HOME -PathType Container)) {
        return (Join-Path $env:SUSPECT_HOME 'mods')
    }
    # 2. VICTORY_SUSPECT_HOME env var (pre-3.0)
    if ($env:VICTORY_SUSPECT_HOME -and (Test-Path -LiteralPath $env:VICTORY_SUSPECT_HOME -PathType Container)) {
        return (Join-Path $env:VICTORY_SUSPECT_HOME 'mods')
    }
    if ($env:LOCALAPPDATA) {
        $suspectRoot = Join-Path $env:LOCALAPPDATA 'Suspect'
        # 3. Custom data folder chosen in Suspect Launcher (home.txt)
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
        # 4. Default Suspect 3.0+ folder
        if (Test-Path -LiteralPath $suspectRoot -PathType Container) {
            return (Join-Path $suspectRoot 'mods')
        }
        # 5. Legacy Suspect 2.x folder (VIctorySuspect)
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

    $coreSource = Find-FirstFile @(
        (Join-Path $pkgRoot 'shvi_core.dll'),
        (Join-Path $pkgRoot 'runtime\shvi\shvi_core.dll'),
        (Join-Path $pkgRoot 'plugin\shvi\Release\shvi_core.dll')
    )
    $asiSource = Find-FirstFile @(
        (Join-Path $pkgRoot 'plugins\story_probe.asi'),
        (Join-Path $pkgRoot 'mod\story_probe.asi'),
        (Join-Path $pkgRoot 'runtime\shvi\plugins\story_probe.asi'),
        (Join-Path $pkgRoot 'plugin\Release\story_probe.asi')
    )
    $nativesSource = Find-FirstFile @(
        (Join-Path $pkgRoot 'natives\1794606036.json'),
        (Join-Path $pkgRoot 'runtime\shvi\natives\1794606036.json')
    )
    $iniSource = Find-FirstFile @(
        (Join-Path $pkgRoot 'coop.ini'),
        (Join-Path $pkgRoot 'mod\coop.ini'),
        (Join-Path $pkgRoot 'runtime\shvi\coop.ini')
    )

    Write-Host "=====================================================" -ForegroundColor Cyan
    Write-Host "   GTAVI-P2P-Coop (2-4 Players) Suspect Installer    " -ForegroundColor Cyan
    Write-Host "=====================================================" -ForegroundColor Cyan
    Write-Host ""

    if (-not $coreSource -or -not $asiSource) {
        throw "Missing compiled mod files (shvi_core.dll / plugins\story_probe.asi). Make sure you extracted the FULL GTAVI-P2P-Coop-Windows-x64.zip before running this installer!"
    }

    if (-not $TargetDir) {
        $detected = Resolve-SuspectModsDir
        if ($detected) {
            Write-Host "[FOUND] Suspect Launcher mods folder: $detected" -ForegroundColor Green
            $TargetDir = $detected
        }
    }

    if (-not $TargetDir) {
        Write-Host "Suspect Launcher was not found in %LOCALAPPDATA%\Suspect or %LOCALAPPDATA%\VIctorySuspect." -ForegroundColor Yellow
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

    # Resolve target layout cleanly:
    $baseDir = $TargetDir
    if (Test-Path -LiteralPath (Join-Path $TargetDir 'runtime\shvi') -PathType Container) {
        $baseDir = Join-Path $TargetDir 'runtime\shvi'
    } elseif ((Split-Path -Leaf $TargetDir) -ine 'mods' -and (Test-Path -LiteralPath (Join-Path $TargetDir 'mods') -PathType Container)) {
        $baseDir = Join-Path $TargetDir 'mods'
    }

    $pluginDir = Join-Path $baseDir 'plugins'
    $nativesDir = Join-Path $baseDir 'natives'
    New-Item -ItemType Directory -Force -Path $baseDir, $pluginDir, $nativesDir | Out-Null

    # Remove any stray top-level story_probe.asi in mods\ so Suspect does not double-load it.
    $strayAsi = Join-Path $baseDir 'story_probe.asi'
    if (Test-Path -LiteralPath $strayAsi -PathType Leaf) {
        Remove-Item -LiteralPath $strayAsi -Force
        Write-Host "[CLEAN] Removed stray top-level $strayAsi" -ForegroundColor Yellow
    }

    $coreDest = Join-Path $baseDir 'shvi_core.dll'
    Copy-Item -LiteralPath $coreSource -Destination $coreDest -Force
    Unblock-File -LiteralPath $coreDest -ErrorAction SilentlyContinue
    Write-Host "[OK] Installed ScriptHook VI core -> $coreDest" -ForegroundColor Green

    $asiDest = Join-Path $pluginDir 'story_probe.asi'
    Copy-Item -LiteralPath $asiSource -Destination $asiDest -Force
    Unblock-File -LiteralPath $asiDest -ErrorAction SilentlyContinue
    Write-Host "[OK] Installed P2P Co-op plugin   -> $asiDest" -ForegroundColor Green

    if ($nativesSource) {
        $nativesDest = Join-Path $nativesDir '1794606036.json'
        Copy-Item -LiteralPath $nativesSource -Destination $nativesDest -Force
        Write-Host "[OK] Installed GTA VI NativeDB    -> $nativesDest" -ForegroundColor Green
    }

    $iniDest = Join-Path $baseDir 'coop.ini'
    if ($iniSource) {
        if (-not (Test-Path -LiteralPath $iniDest -PathType Leaf)) {
            Copy-Item -LiteralPath $iniSource -Destination $iniDest -Force
            Write-Host "[OK] Installed config             -> $iniDest" -ForegroundColor Green
        } else {
            $existing = Get-Content -LiteralPath $iniDest -Raw
            if ($existing -notmatch '(?m)^\s*p2p_mode\s*=') {
                $p2pBlock = @"

# Peer-to-Peer (P2P) 2-4 Players Co-Op Settings (UDP)
p2p_mode = off
p2p_host = 127.0.0.1
p2p_port = 7777
p2p_name = Player
p2p_sync_world = on
p2p_tick_hz = 30
"@
                Add-Content -LiteralPath $iniDest -Value $p2pBlock
                Write-Host "[OK] Added P2P settings           -> $iniDest" -ForegroundColor Green
            } else {
                Write-Host "[OK] Kept existing config         -> $iniDest" -ForegroundColor Green
            }
        }
    }

    $cfgSrc = Join-Path $pkgRoot 'Configure-P2P.ps1'
    if (Test-Path -LiteralPath $cfgSrc -PathType Leaf) {
        Copy-Item -LiteralPath $cfgSrc -Destination (Join-Path $baseDir 'Configure-P2P.ps1') -Force
    }

    Write-Host ""
    Write-Host "SUCCESS! GTAVI-P2P-Coop is installed into Suspect Launcher!" -ForegroundColor Green
    Write-Host "  Folder: $baseDir"
    Write-Host ""

    if (-not $Silent) {
        $setupNow = Read-Host "Configure your P2P Name / Host / Join settings now? [Y/n]"
        if (-not $setupNow -or $setupNow -match '^[Yy]') {
            $cfgScript = Join-Path $baseDir 'Configure-P2P.ps1'
            if (Test-Path -LiteralPath $cfgScript -PathType Leaf) {
                & $cfgScript
            }
        }
    }

    Write-Host ""
    Write-Host "Next steps:" -ForegroundColor Cyan
    Write-Host "  1. Open Suspect Launcher and click Play."
    Write-Host "  2. Once in Story Mode, press F8 (or LB/L1 + D-pad Left)."
    Write-Host "  3. Open 'Peer-to-Peer (P2P)' -> Host P2P Session (or Scan for LAN Hosts to join)."
} catch {
    Write-Host ""
    Write-Host "[ERROR] $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
