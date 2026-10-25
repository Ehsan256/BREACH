# Allows Breach LAN play through Windows Firewall. Run once as Administrator.
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$exe = Join-Path $root "build\Breach.exe"

$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host "This script must run as Administrator." -ForegroundColor Yellow
    Write-Host "Right-click it -> Run with PowerShell (as admin), or open an admin prompt and run it there."
    exit 1
}

foreach ($name in @("Breach LAN (UDP 25900)", "Breach LAN (UDP 25900 out)")) {
    Remove-NetFirewallRule -DisplayName $name -ErrorAction SilentlyContinue
}

New-NetFirewallRule -DisplayName "Breach LAN (UDP 25900)" -Direction Inbound -Action Allow `
    -Protocol UDP -LocalPort 25900 -Profile Private,Domain | Out-Null
New-NetFirewallRule -DisplayName "Breach LAN (UDP 25900 out)" -Direction Outbound -Action Allow `
    -Protocol UDP -RemotePort 25900 -Profile Private,Domain | Out-Null

if (Test-Path $exe) {
    foreach ($profile in @("Private", "Domain")) {
        New-NetFirewallRule -DisplayName "Breach ($profile)" -Direction Inbound -Action Allow `
            -Program $exe -Profile $profile | Out-Null
    }
}

Write-Host "Done. UDP 25900 is open for LAN play." -ForegroundColor Green
Write-Host "If the other PC still cannot see the host, pick NETWORK -> JOIN and type the host's IP."
