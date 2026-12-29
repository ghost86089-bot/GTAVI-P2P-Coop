param(
    [string]$TargetDir = '',
    [switch]$Silent
)

$ErrorActionPreference = 'Stop'

$pkgRoot = Split-Path -Parent $PSScriptRoot
$asiSource = $null
foreach ($candidate in @(
    (Join-Path $pkgRoot 'mod\story_probe.asi'),
    (Join-Path $pkgRoot 'runtime\shvi\plugins\story_probe.asi'),
    (Join-Path $pkgRoot 'plugin\Release\story_probe.asi')
)) {
    if (Test-Path -LiteralPath $candidate -PathType Leaf) {
        $asiSource = $candidate
        break
    }
}

$iniSource = $null
foreach ($candidate in @(
    (Join-Path $pkgRoot 'mod\coop.ini'),
    (Join-Path $pkgRoot 'runtime\shvi\coop.ini')
)) {
    if (Test-Path -LiteralPath $candidate -PathType Leaf) {
        $iniSource = $candidate
        break
    }
}

Write-Host "=============================================" -ForegroundColor Cyan
Write-Host "   GTAVI-P2P-Coop (2-4 Players) Installer    " -ForegroundColor Cyan
Write-Host "=============================================" -ForegroundColor Cyan
Write-Host ""

if (-not $asiSource) {
    throw "Could not find compiled story_probe.asi in this package. Download the compiled ZIP from the GitHub Releases or Actions page."
}

if (-not $TargetDir) {
    # Open native Windows folder picker dialog so the user can just click their GTA VI folder.
    try {
        Add-Type -AssemblyName System.Windows.Forms | Out-Null
        $dialog = New-Object System.Windows.Forms.FolderBrowserDialog
        $dialog.Description = "Select your GTA VI game or runtime folder (where your plugins or ScriptHook VI folder is located)"
        $dialog.ShowNewFolderButton = $false
        if ($dialog.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) {
            $TargetDir = $dialog.SelectedPath
        }
    } catch {
        # Fallback to console prompt if WinForms isn't available.
    }
}

if (-not $TargetDir) {
    $TargetDir = Read-Host "Paste the full path to your GTA VI game/runtime folder"
}
$TargetDir = $TargetDir.Trim().Trim('"')
if (-not $TargetDir -or -not (Test-Path -LiteralPath $TargetDir -PathType Container)) {
    throw "Invalid target folder: $TargetDir"
}

# Detect the right plugins folder layout universally for any GTA VI port/runtime.
$pluginDir = $null
$iniDir = $null
if (Test-Path -LiteralPath (Join-Path $TargetDir 'runtime\shvi\plugins') -PathType Container) {
    $pluginDir = Join-Path $TargetDir 'runtime\shvi\plugins'
    $iniDir = Join-Path $TargetDir 'runtime\shvi'
} elseif (Test-Path -LiteralPath (Join-Path $TargetDir 'runtime\shvi') -PathType Container) {
    $pluginDir = Join-Path $TargetDir 'runtime\shvi\plugins'
    $iniDir = Join-Path $TargetDir 'runtime\shvi'
} elseif (Test-Path -LiteralPath (Join-Path $TargetDir 'shvi\plugins') -PathType Container) {
    $pluginDir = Join-Path $TargetDir 'shvi\plugins'
    $iniDir = Join-Path $TargetDir 'shvi'
} elseif (Test-Path -LiteralPath (Join-Path $TargetDir 'plugins') -PathType Container) {
    $pluginDir = Join-Path $TargetDir 'plugins'
    $iniDir = $pluginDir
} elseif ((Split-Path -Leaf $TargetDir) -ieq 'plugins') {
    $pluginDir = $TargetDir
    $iniDir = $TargetDir
} else {
    $pluginDir = Join-Path $TargetDir 'plugins'
    $iniDir = $pluginDir
}

New-Item -ItemType Directory -Force -Path $pluginDir, $iniDir | Out-Null

$asiDest = Join-Path $pluginDir 'story_probe.asi'
Copy-Item -LiteralPath $asiSource -Destination $asiDest -Force
Write-Host "[OK] Installed plugin  -> $asiDest" -ForegroundColor Green

$iniDest = Join-Path $iniDir 'coop.ini'
if ($iniSource) {
    if (-not (Test-Path -LiteralPath $iniDest -PathType Leaf)) {
        Copy-Item -LiteralPath $iniSource -Destination $iniDest -Force
        Write-Host "[OK] Installed config  -> $iniDest" -ForegroundColor Green
    } else {
        # Preserve existing coop.ini settings and only append missing P2P keys.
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
            Write-Host "[OK] Added P2P settings -> $iniDest" -ForegroundColor Green
        } else {
            Write-Host "[OK] Kept existing config -> $iniDest" -ForegroundColor Green
        }
    }
}

foreach ($helper in @('Configure-P2P.ps1', 'Play-Coop-P2P.cmd')) {
    $srcHelper = Join-Path $pkgRoot $helper
    if (Test-Path -LiteralPath $srcHelper -PathType Leaf) {
        Copy-Item -LiteralPath $srcHelper -Destination (Join-Path $TargetDir $helper) -Force
    }
}

# If the target folder uses SHA256SUMS.txt, automatically refresh the story_probe.asi hash.
$sumsPath = Join-Path $TargetDir 'SHA256SUMS.txt'
if (Test-Path -LiteralPath $sumsPath -PathType Leaf) {
    $newHash = (Get-FileHash -LiteralPath $asiDest -Algorithm SHA256).Hash.ToLowerInvariant()
    $sums = Get-Content -LiteralPath $sumsPath -Raw
    $updated = [regex]::Replace($sums, '(?m)^[0-9a-fA-F]{64}(\s+runtime/shvi/plugins/story_probe\.asi)\s*$', "$newHash`$1")
    if ($updated -ne $sums) {
        Set-Content -LiteralPath $sumsPath -Value $updated -NoNewline
        Write-Host "[OK] Updated SHA256SUMS.txt for story_probe.asi" -ForegroundColor Green
    }
}

Write-Host ""
Write-Host "Installation complete!" -ForegroundColor Green

if (-not $Silent) {
    $setupNow = Read-Host "Configure your P2P Name / Host / Join settings now? [Y/n]"
    if (-not $setupNow -or $setupNow -match '^[Yy]') {
        $cfgScript = Join-Path $TargetDir 'Configure-P2P.ps1'
        if (Test-Path -LiteralPath $cfgScript -PathType Leaf) {
            & $cfgScript
        }
    }
}

Write-Host ""
Write-Host "How to play:" -ForegroundColor Cyan
Write-Host "  1. Launch GTA VI normally."
Write-Host "  2. Press F8 (or LB/L1 + D-pad Left) -> Peer-to-Peer (P2P)."
Write-Host "  3. Host clicks 'Host P2P Session'. Friends click 'Scan for LAN Hosts' or 'Join P2P Session'."
