param(
    [Parameter(Mandatory=$true)][string]$Build,
    [ValidateSet('Before','After')][string]$Phase='After',
    [string[]]$Only=@()
)
$ErrorActionPreference='Stop'
$resolved=(Resolve-Path -LiteralPath $Build).Path
$buildRoot=if(Test-Path -LiteralPath $resolved -PathType Container){$resolved}else{Split-Path -Parent $resolved}
$executable=Join-Path $buildRoot 'Breach.exe'
$engine=Join-Path $buildRoot 'mw4_engine.dll'
if(!(Test-Path -LiteralPath $executable) -or !(Test-Path -LiteralPath $engine)){throw 'Build must contain Breach.exe and mw4_engine.dll.'}

# Every process belongs to a private desktop that is never activated. The helper
# has no desktop-switching, foreground-window or input-injection functionality.
if(-not ('BreachAirstrikeCapture' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

public static class BreachAirstrikeCapture {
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

$cases=[ordered]@{}
if($Phase -eq 'Before') {
    # The preserved executable predates the dedicated fixture. Its original
    # actual-UDP probes cover aircraft and sensor impact, not all new phases.
    $cases['aircraft']=@{Probe='gunship-aircraft';Map=24;Mode=7;Resolution='1280x720'}
    $cases['impact']=@{Probe='gunship-impact';Map=24;Mode=7;Resolution='1280x720'}
} else {
    foreach($stage in @('acquire','release','separate','fall','imminent','impact','peak','aftermath','sensor-impact','roof','multi','ultrawide','small')) {
        $cases[$stage]=@{Probe=$stage;Map=24;Mode=7;Resolution='1280x720'}
    }
    $cases['night']=@{Probe='night';Map=24;Mode=7;Resolution='1280x720'}
    $cases['night-impact']=@{Probe='night-impact';Map=24;Mode=7;Resolution='1280x720'}
    $cases['ultrawide'].Resolution='1920x810'
    $cases['small'].Resolution='1024x768'
}
$requested=@($Only | ForEach-Object {$_ -split ','} | Where-Object {$_})
if(!$requested.Count){$requested=@($cases.Keys)}
foreach($name in $requested){if(!$cases.Contains($name)){throw "Unknown $Phase capture: $name. Available: $($cases.Keys -join ', ')"}}
$desktopName='BreachAirstrike_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachAirstrikeCapture]::Open($desktopName)
$results=@();$prefix='airstrike-'+$Phase.ToLowerInvariant();$binaryHash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
$manifest=Join-Path $buildRoot "$prefix-captures.json"
if(Test-Path -LiteralPath $manifest){$results=@(Get-Content -LiteralPath $manifest -Raw|ConvertFrom-Json)}
try {
    foreach($name in $requested) {
        $case=$cases[$name];$shot="$prefix-$name.bmp";$log=Join-Path $buildRoot 'mw4.log'
        if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
        $probeKey=if($Phase -eq 'Before'){'MW4_PVP_PROBE'}else{'MW4_AIRSTRIKE_PROBE'}
        $settings="MW4_RES=$($case.Resolution);MW4_VMDBG=nofire;MW4_PERF=1;$probeKey=$($case.Probe)"
        $arguments="--demo --static --noai --mode 1 --pvp-mode $($case.Mode) --map $($case.Map) --frames 180 --shot $shot --mute"
        $started=Get-Date;Write-Output "Capturing $Phase/$name on a private desktop"
        $exitCode=[BreachAirstrikeCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$settings)
        $resultLog=Join-Path $buildRoot "$prefix-$name.log"
        if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
        $shotPath=Join-Path $buildRoot $shot
        if($exitCode -ne 0){throw "$Phase/$name failed with native exit $exitCode"}
        if(!(Test-Path -LiteralPath $shotPath) -or (Get-Item -LiteralPath $shotPath).LastWriteTime -lt $started){throw "No fresh screenshot for $Phase/$name"}
        $pattern=if($Phase -eq 'Before'){'\[gunship-probe\] mode='}else{'\[airstrike-probe\] mode='}
        $state=@((Select-String -LiteralPath $resultLog -Pattern $pattern).Line)
        $valid=if($Phase -eq 'Before'){$state -match 'active=1'}else{$state -match 'capture=1'}
        if(!$valid -or (Select-String -LiteralPath $resultLog -Pattern '\[airstrike-probe\] FAILED|\[gunship-probe\] FAILED')){throw "Native fixture did not reach $Phase/$name; inspect $resultLog"}
        $results=@($results|Where-Object {$_.Name -ne $name})+@{Phase=$Phase;Name=$name;Map=$case.Map;Resolution=$case.Resolution;ExitCode=$exitCode;Screenshot=$shotPath;Log=$resultLog;State=$state;EngineSHA256=$binaryHash;Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2)}
        $results|ConvertTo-Json -Depth 5|Set-Content -LiteralPath $manifest -Encoding UTF8
        Write-Output "$Phase/$name captured: $shotPath"
    }
} finally {[BreachAirstrikeCapture]::Close($desktop)}
