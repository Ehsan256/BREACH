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

# "Any" profile: Windows marks new Wi-Fi networks as Public. LocalSubnet keeps the port closed to everything outside your own network.
New-NetFirewallRule -DisplayName "Breach LAN (UDP 25900)" -Direction Inbound -Action Allow -Protocol UDP -LocalPort 25900 -Profile Any -RemoteAddress LocalSubnet | Out-Null
New-NetFirewallRule -DisplayName "Breach LAN (UDP 25900 out)" -Direction Outbound -Action Allow -Protocol UDP -RemotePort 25900 -Profile Any -RemoteAddress LocalSubnet | Out-Null
# Pressing Cancel on the Windows question creates a block for the game that would win over the rules above.
Get-NetFirewallApplicationFilter | Where-Object { $_.Program -and (Split-Path $_.Program -Leaf) -eq "Breach.exe" } | Get-NetFirewallRule |
    Where-Object { $_.Direction -eq "Inbound" -and $_.Action -eq "Block" } | ForEach-Object { Write-Host "Removing block rule: $($_.DisplayName)"; $_ | Remove-NetFirewallRule }

foreach ($name in @("Breach (Private)", "Breach (Domain)", "Breach LAN (game)")) { Remove-NetFirewallRule -DisplayName $name -ErrorAction SilentlyContinue }
if (Test-Path $exe) {
    New-NetFirewallRule -DisplayName "Breach LAN (game)" -Direction Inbound -Action Allow -Protocol UDP -Program $exe -Profile Any -RemoteAddress LocalSubnet | Out-Null
}

Write-Host "Done. UDP 25900 is open for LAN play." -ForegroundColor Green
Write-Host "If the other PC still cannot see the host, pick NETWORK -> JOIN and type the host's IP."
