param(
    [string]$TargetDir = '',
    [switch]$Silent
)

$ErrorActionPreference = 'Stop'

$pkgRoot = Split-Path -Parent $PSScriptRoot

function Find-FirstFile {
    param([string[]]$Candidates)
    foreach ($c in $Candidates) {
        if (Test-Path -LiteralPath $c -PathType Leaf) { return $c }
    }
    return $null
}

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

Write-Host "=============================================" -ForegroundColor Cyan
Write-Host "   GTAVI-P2P-Coop (2-4 Players) Installer    " -ForegroundColor Cyan
Write-Host "=============================================" -ForegroundColor Cyan
Write-Host ""

if (-not $asiSource) {
    throw "Could not find compiled story_probe.asi in this package. Download GTAVI-P2P-Coop-Windows-x64.zip from GitHub Releases."
}

# Auto-detect Suspect Launcher (%LOCALAPPDATA%\Suspect\mods) first!
$suspectMods = if ($env:LOCALAPPDATA) { Join-Path $env:LOCALAPPDATA 'Suspect\mods' } else { $null }
if (-not $TargetDir -and $suspectMods -and (Test-Path -LiteralPath (Split-Path -Parent $suspectMods) -PathType Container)) {
    Write-Host "Detected Suspect Launcher at: $(Split-Path -Parent $suspectMods)" -ForegroundColor Green
    if ($Silent) {
        $TargetDir = $suspectMods
    } else {
        $useSuspect = Read-Host "Install directly into Suspect Launcher ($suspectMods)? [Y/n]"
        if (-not $useSuspect -or $useSuspect -match '^[Yy]') {
            $TargetDir = $suspectMods
        }
    }
}

if (-not $TargetDir) {
    try {
        Add-Type -AssemblyName System.Windows.Forms | Out-Null
        $dialog = New-Object System.Windows.Forms.FolderBrowserDialog
        $dialog.Description = "Select your GTA VI mods, runtime, or game folder (e.g. %LOCALAPPDATA%\Suspect\mods)"
        $dialog.ShowNewFolderButton = $false
        if ($dialog.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) {
            $TargetDir = $dialog.SelectedPath
        }
    } catch {}
}

if (-not $TargetDir) {
    $TargetDir = Read-Host "Paste the full path to your GTA VI mods/runtime/game folder"
}
$TargetDir = $TargetDir.Trim().Trim('"')
if (-not $TargetDir) { throw "No target folder selected." }

# Resolve target layout universally:
# - Suspect Launcher: %LOCALAPPDATA%\Suspect\mods -> shvi_core.dll + coop.ini + plugins\story_probe.asi + natives\1794606036.json
# - VODKA / runtime\shvi layout: runtime\shvi -> shvi_core.dll + coop.ini + plugins\story_probe.asi + natives\1794606036.json
# - Generic folder: puts shvi_core.dll + coop.ini + plugins\story_probe.asi + natives\1794606036.json inside it.
$baseDir = $TargetDir
if (Test-Path -LiteralPath (Join-Path $TargetDir 'runtime\shvi') -PathType Container) {
    $baseDir = Join-Path $TargetDir 'runtime\shvi'
} elseif (Test-Path -LiteralPath (Join-Path $TargetDir 'mods') -PathType Container) {
    $baseDir = Join-Path $TargetDir 'mods'
}

$pluginDir = Join-Path $baseDir 'plugins'
$nativesDir = Join-Path $baseDir 'natives'
New-Item -ItemType Directory -Force -Path $baseDir, $pluginDir, $nativesDir | Out-Null

if ($coreSource) {
    $coreDest = Join-Path $baseDir 'shvi_core.dll'
    Copy-Item -LiteralPath $coreSource -Destination $coreDest -Force
    Write-Host "[OK] Installed ScriptHook VI core -> $coreDest" -ForegroundColor Green
}

$asiDest = Join-Path $pluginDir 'story_probe.asi'
Copy-Item -LiteralPath $asiSource -Destination $asiDest -Force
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

foreach ($helper in @('Configure-P2P.ps1', 'Play-Coop-P2P.cmd')) {
    $srcHelper = Join-Path $pkgRoot $helper
    if (Test-Path -LiteralPath $srcHelper -PathType Leaf) {
        Copy-Item -LiteralPath $srcHelper -Destination (Join-Path $baseDir $helper) -Force
    }
}

# If SHA256SUMS.txt exists in TargetDir, refresh hashes automatically.
$sumsPath = Join-Path $TargetDir 'SHA256SUMS.txt'
if (Test-Path -LiteralPath $sumsPath -PathType Leaf) {
    $sums = Get-Content -LiteralPath $sumsPath -Raw
    $newAsiHash = (Get-FileHash -LiteralPath $asiDest -Algorithm SHA256).Hash.ToLowerInvariant()
    $updated = [regex]::Replace($sums, '(?m)^[0-9a-fA-F]{64}(\s+runtime/shvi/plugins/story_probe\.asi)\s*$', "$newAsiHash`$1")
    if ($coreSource) {
        $newCoreHash = (Get-FileHash -LiteralPath (Join-Path $baseDir 'shvi_core.dll') -Algorithm SHA256).Hash.ToLowerInvariant()
        $updated = [regex]::Replace($updated, '(?m)^[0-9a-fA-F]{64}(\s+runtime/shvi/shvi_core\.dll)\s*$', "$newCoreHash`$1")
    }
    if ($updated -ne $sums) {
        Set-Content -LiteralPath $sumsPath -Value $updated -NoNewline
        Write-Host "[OK] Updated SHA256SUMS.txt" -ForegroundColor Green
    }
}

Write-Host ""
Write-Host "Installation complete!" -ForegroundColor Green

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
Write-Host "How to play:" -ForegroundColor Cyan
Write-Host "  1. Launch GTA VI from Suspect Launcher (or your GTA VI launcher)."
Write-Host "  2. In Story Mode, press F8 (or LB/L1 + D-pad Left) -> Peer-to-Peer (P2P)."
Write-Host "  3. Host clicks 'Host P2P Session'. Friends click 'Scan for LAN Hosts' or 'Join P2P Session'."
