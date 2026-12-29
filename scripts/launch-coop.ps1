param(
    [string]$ExePath = '',
    [switch]$Check,
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$ExtraArgs
)
$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$runtime = Join-Path $root 'runtime'
$shvi = Join-Path $runtime 'shvi'

if (Test-Path -LiteralPath $shvi -PathType Container) {
    $env:VICTORY_SCRIPTHOOK_DIR = $runtime
}

$targetExe = $ExePath
if (-not $targetExe) {
    $candidates = @(
        'GTAVI.exe',
        'GTA6.exe',
        'game_scarlett_master.exe',
        'vodka-coop.exe',
        'vodka-continued.exe',
        'vodka.exe',
        'larp-coop.exe',
        'larp.exe'
    )
    foreach ($name in $candidates) {
        $probe = Join-Path $root $name
        if (Test-Path -LiteralPath $probe -PathType Leaf) {
            $targetExe = $probe
            break
        }
    }
}

if (-not $targetExe -or -not (Test-Path -LiteralPath $targetExe -PathType Leaf)) {
    Write-Host "Universal GTA VI P2P Co-op Launcher" -ForegroundColor Cyan
    Write-Host "No GTA VI executable was auto-detected in: $root" -ForegroundColor Yellow
    Write-Host ""
    Write-Host "You can either:"
    Write-Host "  1) Drop runtime\shvi\plugins\story_probe.asi and runtime\shvi\coop.ini directly into your GTA VI ScriptHook VI plugins folder, OR"
    Write-Host "  2) Pass your game/runtime executable explicitly: .\Play-Coop.cmd -ExePath 'C:\Path\To\YourGTAVI.exe'"
    exit 1
}

if ($Check) {
    Write-Host "Universal P2P Co-op Check OK" -ForegroundColor Green
    Write-Host "  Executable : $targetExe"
    Write-Host "  Plugin Dir : $(if (Test-Path $shvi) { Join-Path $shvi 'plugins' } else { $root })"
    exit 0
}

Write-Host "Launching $targetExe with GTAVI-P2P-Coop..." -ForegroundColor Green
& $targetExe @ExtraArgs
exit $LASTEXITCODE
