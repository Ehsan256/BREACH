param(
    [Parameter(Mandatory = $true)][string]$Command,
    [string]$WorkingDirectory = (Get-Location).Path,
    [int]$TimeoutSec = 1800
)
# Runs a PowerShell command on a private, never-displayed Windows desktop, so nothing it starts (game windows,
# message boxes, cursor warps, focus changes) can reach the interactive screen. Child processes inherit the desktop.
# Runs below normal priority. Output is echoed after the command ends; exit code is passed through.
#   powershell -File tools\ghost-run.ps1 -Command "& .\run-tests.ps1 -Out build_ghost -Jobs 4"
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class Ghost {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct STARTUPINFO {
        public int cb; public string lpReserved; public string lpDesktop; public string lpTitle;
        public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
        public short wShowWindow, cbReserved2; public IntPtr lpReserved2, hStdInput, hStdOutput, hStdError;
    }
    [StructLayout(LayoutKind.Sequential)]
    public struct PROCESS_INFORMATION { public IntPtr hProcess, hThread; public int dwProcessId, dwThreadId; }
    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern IntPtr CreateDesktop(string name, IntPtr dev, IntPtr mode, int flags, uint access, IntPtr sa);
    [DllImport("user32.dll")] public static extern bool CloseDesktop(IntPtr h);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern bool CreateProcess(string app, string cmd, IntPtr pa, IntPtr ta, bool inherit, uint flags,
        IntPtr env, string cwd, ref STARTUPINFO si, out PROCESS_INFORMATION pi);
    [DllImport("kernel32.dll")] public static extern uint WaitForSingleObject(IntPtr h, uint ms);
    [DllImport("kernel32.dll")] public static extern bool GetExitCodeProcess(IntPtr h, out uint code);
    [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
}
'@
$name = "BreachGhost_$PID"
$desk = [Ghost]::CreateDesktop($name, [IntPtr]::Zero, [IntPtr]::Zero, 0, 0x10000000, [IntPtr]::Zero)
if ($desk -eq [IntPtr]::Zero) { throw "CreateDesktop failed ($([Runtime.InteropServices.Marshal]::GetLastWin32Error())); refusing to run on the visible desktop." }
$log = Join-Path ([IO.Path]::GetTempPath()) "$name.log"
try {
    $inner = "`$ProgressPreference='SilentlyContinue'; & { $Command } *> '$($log.Replace("'", "''"))'; exit `$LASTEXITCODE"
    $encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
    $si = New-Object Ghost+STARTUPINFO
    $si.cb = [Runtime.InteropServices.Marshal]::SizeOf($si)
    $si.lpDesktop = "winsta0\$name"
    $pi = New-Object Ghost+PROCESS_INFORMATION
    # CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS
    $ok = [Ghost]::CreateProcess([NullString]::Value, "powershell.exe -NoProfile -ExecutionPolicy Bypass -EncodedCommand $encoded",
        [IntPtr]::Zero, [IntPtr]::Zero, $false, 0x08004000, [IntPtr]::Zero, $WorkingDirectory, [ref]$si, [ref]$pi)
    if (!$ok) { throw "CreateProcess failed ($([Runtime.InteropServices.Marshal]::GetLastWin32Error()))" }
    $code = [uint32]0
    if ([Ghost]::WaitForSingleObject($pi.hProcess, [uint32]($TimeoutSec * 1000)) -ne 0) {
        & taskkill.exe /T /F /PID $pi.dwProcessId | Out-Null
        $code = 124
        Write-Host "ghost-run: timed out after $TimeoutSec s"
    } else { $null = [Ghost]::GetExitCodeProcess($pi.hProcess, [ref]$code) }
    [Ghost]::CloseHandle($pi.hThread) | Out-Null
    [Ghost]::CloseHandle($pi.hProcess) | Out-Null
    if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log; Remove-Item -LiteralPath $log -Force }
    exit [int]$code
} finally { [Ghost]::CloseDesktop($desk) | Out-Null }
