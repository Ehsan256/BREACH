param([Parameter(Mandatory=$true)][string]$Build,[string[]]$Only=@())
$ErrorActionPreference='Stop'
$buildRoot=(Resolve-Path -LiteralPath $Build).Path
$executable=Join-Path $buildRoot 'Breach.exe'
$engine=Join-Path $buildRoot 'mw4_engine.dll'
if(!(Test-Path -LiteralPath $executable) -or !(Test-Path -LiteralPath $engine)){throw 'Build is incomplete.'}
# Every process belongs to a private desktop that is never activated. The helper
# has no desktop-switching, foreground-window or input-injection functionality.
if(-not ('BreachWeaponCapture' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

public static class BreachWeaponCapture {
    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
    struct STARTUPINFO {
        public int cb; public string reserved,desktop,title;
        public int x,y,xSize,ySize,xChars,yChars,fill,flags;
        public short show,reservedCount; public IntPtr reservedData,input,output,error;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct PROCESS_INFORMATION { public IntPtr process,thread; public uint pid,tid; }
    [DllImport("user32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
    static extern IntPtr CreateDesktop(string name,IntPtr device,IntPtr mode,uint flags,uint access,IntPtr security);
    [DllImport("user32.dll",SetLastError=true)] static extern bool CloseDesktop(IntPtr desktop);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
    static extern bool CreateProcess(string app,StringBuilder command,IntPtr pa,IntPtr ta,bool inherit,uint flags,IntPtr environment,string directory,ref STARTUPINFO si,out PROCESS_INFORMATION pi);
    [DllImport("kernel32.dll",SetLastError=true)] static extern uint WaitForSingleObject(IntPtr process,uint milliseconds);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetExitCodeProcess(IntPtr process,out uint code);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool TerminateProcess(IntPtr process,uint code);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);

    static IntPtr EnvironmentBlock(string settings) {
        var values=new SortedDictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        foreach(DictionaryEntry entry in Environment.GetEnvironmentVariables()) {
            string key=(string)entry.Key;
            if(!key.StartsWith("MW4_",StringComparison.OrdinalIgnoreCase))values[key]=(string)entry.Value;
        }
        foreach(string setting in settings.Split(';')) {
            int split=setting.IndexOf('=');
            if(split>0)values[setting.Substring(0,split)]=setting.Substring(split+1);
        }
        var block=new StringBuilder();
        foreach(var entry in values)block.Append(entry.Key).Append('=').Append(entry.Value).Append('\0');
        block.Append('\0');return Marshal.StringToHGlobalUni(block.ToString());
    }
    public static IntPtr Open(string name) {
        IntPtr handle=CreateDesktop(name,IntPtr.Zero,IntPtr.Zero,0,0x01ff,IntPtr.Zero);
        if(handle==IntPtr.Zero)throw new Win32Exception(Marshal.GetLastWin32Error(),"Private desktop creation failed");
        return handle;
    }
    public static void Close(IntPtr desktop) {
        if(!CloseDesktop(desktop))throw new Win32Exception(Marshal.GetLastWin32Error(),"Private desktop cleanup failed");
    }
    public static int Run(string desktopName,string executable,string args,string directory,string settings) {
        STARTUPINFO si=new STARTUPINFO();si.cb=Marshal.SizeOf(typeof(STARTUPINFO));si.desktop="winsta0\\"+desktopName;si.flags=1;si.show=0;
        PROCESS_INFORMATION pi;IntPtr environment=EnvironmentBlock(settings);
        bool started=false;
        try {started=CreateProcess(executable,new StringBuilder("\""+executable+"\" "+args),IntPtr.Zero,IntPtr.Zero,false,0x08000400,environment,directory,ref si,out pi);}
        finally {Marshal.FreeHGlobal(environment);}
        if(!started)throw new Win32Exception(Marshal.GetLastWin32Error(),"Private capture launch failed");
        CloseHandle(pi.thread);
        try {
            var elapsed=Stopwatch.StartNew();
            while(true) {
                uint state=WaitForSingleObject(pi.process,100);
                if(state==0)break;
                if(state!=258)throw new Win32Exception(Marshal.GetLastWin32Error(),"Native process wait failed");
                if(elapsed.ElapsedMilliseconds>=120000) {
                    TerminateProcess(pi.process,124);WaitForSingleObject(pi.process,1000);
                    throw new TimeoutException("Native capture exceeded the 120-second limit");
                }
            }
            uint code;if(!GetExitCodeProcess(pi.process,out code))throw new Win32Exception(Marshal.GetLastWin32Error());
            return unchecked((int)code);
        } finally {CloseHandle(pi.process);}
    }
}
'@
}

# Frozen poses supplement actual input/animation tests; screenshots are not FPS benchmarks.
$cases=[ordered]@{
 'idle'=@{ADS=0;VM='nofire'}
 'ads'=@{ADS=0;VM='nofire'}
 'red-dot'=@{ADS=0;VM='nofire'}
 'inspect-left'=@{ADS=0;VM='nofire,inspect:0.32'}
 'inspect-right'=@{ADS=0;VM='nofire,inspect:0.70'}
 'reload-out'=@{ADS=0;VM='nofire';Reload=.154}
 'reload-seat'=@{ADS=0;VM='nofire';Reload=.658}
 'reload-charge'=@{ADS=0;VM='nofire';Reload=.78}
 'reload-release'=@{ADS=0;VM='nofire';Reload=.85}
 'tactical'=@{ADS=0;VM='nofire';Reload=.45}
 'suppressor'=@{ADS=0;VM='nofire'}
 'fallback'=@{ADS=0;VM='nofire';Fallback=$true}
 'fire'=@{ADS=0;VM='nofire'}
 'remote'=@{ADS=0;VM='nofire';Remote=$true}
}
$requested=@($Only | ForEach-Object {$_ -split ','} | Where-Object {$_})
if(!$requested.Count){$requested=@($cases.Keys)}
foreach($name in $requested){if(!$cases.Contains($name)){throw "Unknown capture: $name"}}
$desktopName='BreachClassicAk_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachWeaponCapture]::Open($desktopName)
$binaryHash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
$results=@();$manifest=Join-Path $buildRoot 'classic-ak-captures.json'
if(Test-Path -LiteralPath $manifest){$results=@(Get-Content -LiteralPath $manifest -Raw|ConvertFrom-Json)}
try {
 foreach($name in $requested) {
  $case=$cases[$name];$shot="classic-ak-$name.bmp";$log=Join-Path $buildRoot 'mw4.log'
  if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
  $settings="MW4_RES=1280x720;MW4_VMDBG=$($case.VM)"
  $mapArgs='--static --mode 2 --map 0';$frames=90
  if($case.Fallback){$settings+=';MW4_CLASSIC_AK_DISABLE=1'}
  if($case.ContainsKey('Reload')){$settings+=";MW4_RELOADT=$($case.Reload)"}
  if($case.Remote){$settings+=';MW4_PVP_PROBE=weapon;MW4_REMOTE_WEAPON=8;MW4_REMOTE_STOCK=1';$mapArgs='--mode 1 --map 20';$frames=180}
  else{$settings+=";MW4_CLASSIC_AK_PROBE=$name"}
  $arguments="--demo $mapArgs --noai --weapon 8 --quality 1 --scale 1 --frames $frames --shot $shot --mute"
  $started=Get-Date;Write-Output "Capturing $name on a private desktop"
  $code=[BreachWeaponCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$settings)
  $resultLog=Join-Path $buildRoot "classic-ak-$name.log"
  if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
  $shotPath=Join-Path $buildRoot $shot
  if($code -ne 0){throw "Capture $name exited $code"}
  if(!(Test-Path -LiteralPath $shotPath) -or (Get-Item -LiteralPath $shotPath).LastWriteTime -lt $started){throw "Missing fresh image for $name"}
  if(!(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "Screenshot saved: $shot")){throw "Renderer did not save $name"}
  $marker=if($case.Remote){'[weapon-probe] selected=8 received=8'}else{"[classicaknative] PASS scene=$name "}
  if(!(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern $marker)){throw "Capture did not reach $name state"}
  $results=@($results|Where-Object {$_.Name -ne $name})+@{Name=$name;ExitCode=$code;Screenshot=$shotPath;Log=$resultLog;Arguments=$arguments;Environment=$settings;EngineSHA256=$binaryHash;Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2)}
  $results|ConvertTo-Json -Depth 5|Set-Content -LiteralPath $manifest -Encoding UTF8
  Write-Output "Saved $shotPath"
 }
} finally {[BreachWeaponCapture]::Close($desktop)}
