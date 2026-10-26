# Allows Breach LAN play through Windows Firewall. Run once as Administrator (right-click -> Run with PowerShell).
$ErrorActionPreference = "Stop"
$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host "This script must run as Administrator." -ForegroundColor Yellow
    exit 1
}
foreach ($name in @("Breach LAN (UDP 25900)", "Breach LAN (UDP 25900 out)")) {
    Remove-NetFirewallRule -DisplayName $name -ErrorAction SilentlyContinue
}
New-NetFirewallRule -DisplayName "Breach LAN (UDP 25900)" -Direction Inbound -Action Allow -Protocol UDP -LocalPort 25900 -Profile Private,Domain | Out-Null
New-NetFirewallRule -DisplayName "Breach LAN (UDP 25900 out)" -Direction Outbound -Action Allow -Protocol UDP -RemotePort 25900 -Profile Private,Domain | Out-Null
Write-Host "Firewall rules added for UDP 25900 (Private and Domain networks)."
