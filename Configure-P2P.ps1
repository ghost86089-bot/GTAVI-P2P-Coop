param(
    [ValidateSet('host', 'join', 'off', '')]
    [string]$Mode = '',
    [string]$HostIp = '',
    [int]$Port = 0,
    [string]$PlayerName = '',
    [switch]$Launch
)

$ErrorActionPreference = 'Stop'
$iniPath = $null
foreach ($candidate in @(
    (Join-Path $PSScriptRoot 'shvi\coop.ini'),
    (Join-Path $PSScriptRoot 'coop.ini'),
    (Join-Path $PSScriptRoot 'plugins\coop.ini'),
    (Join-Path $PSScriptRoot 'runtime\shvi\coop.ini')
)) {
    if (Test-Path -LiteralPath $candidate -PathType Leaf) {
        $iniPath = $candidate
        break
    }
}
if (-not $iniPath) {
    $iniPath = Join-Path $PSScriptRoot 'runtime\shvi\coop.ini'
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $iniPath) | Out-Null
    Set-Content -LiteralPath $iniPath -Value "" -NoNewline
}

function Set-IniKey {
    param([string]$Path, [string]$Key, [string]$Value)
    $content = Get-Content -LiteralPath $Path -Raw
    $pattern = "(?m)^(\s*$([regex]::Escape($Key))\s*=\s*).*$"
    if ($content -match $pattern) {
        $content = [regex]::Replace($content, $pattern, "`${1}$Value")
    } else {
        if ($content.Length -gt 0 -and -not $content.EndsWith("`n")) { $content += "`r`n" }
        $content += "$Key = $Value`r`n"
    }
    Set-Content -LiteralPath $Path -Value $content -NoNewline
}

if (-not $Mode) {
    Write-Host "=== 4PlayersCoop Peer-to-Peer (2-4 Players) Setup ===" -ForegroundColor Cyan
    Write-Host "  1) Host a P2P session (P1, accepts up to 3 friends)"
    Write-Host "  2) Join a P2P session (P2-P4)"
    Write-Host "  3) Disable P2P auto-start (use in-game F8 menu)"
    $choice = Read-Host "Select mode [1/2/3]"
    switch ($choice) {
        '1' { $Mode = 'host' }
        '2' { $Mode = 'join' }
        default { $Mode = 'off' }
    }
}

if (-not $PlayerName) {
    $defaultName = $env:USERNAME
    $entered = Read-Host "Player name [$defaultName]"
    $PlayerName = if ($entered) { $entered } else { $defaultName }
}
if ($PlayerName.Length -gt 23) { $PlayerName = $PlayerName.Substring(0, 23) }

if ($Port -le 0) {
    $enteredPort = Read-Host "UDP Port [7777]"
    $Port = if ($enteredPort -match '^\d+$') { [int]$enteredPort } else { 7777 }
}

if ($Mode -eq 'join' -and -not $HostIp) {
    $enteredIp = Read-Host "Host IP address (LAN / Tailscale / ZeroTier / Public IP) [127.0.0.1]"
    $HostIp = if ($enteredIp) { $enteredIp } else { '127.0.0.1' }
}

Set-IniKey -Path $iniPath -Key 'p2p_mode' -Value $Mode
Set-IniKey -Path $iniPath -Key 'p2p_port' -Value $Port.ToString()
Set-IniKey -Path $iniPath -Key 'p2p_name' -Value $PlayerName
if ($HostIp) {
    Set-IniKey -Path $iniPath -Key 'p2p_host' -Value $HostIp
}

Write-Host ""
Write-Host "Saved P2P configuration to $iniPath" -ForegroundColor Green
Write-Host "  Mode: $Mode | Name: $PlayerName | Port: $Port" $(if ($HostIp) { "| Host: $HostIp" })
if ($Mode -eq 'host') {
    Write-Host "  Tip: Ensure Windows Firewall / router allows inbound UDP port $Port (or use Tailscale/ZeroTier)." -ForegroundColor Yellow
}

if ($Launch) {
    & (Join-Path $PSScriptRoot 'Play-Coop.cmd')
}
