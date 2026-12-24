param(
    [Parameter(Mandatory=$true)][string]$Build,
    [ValidateSet('Before','After')][string]$Phase='After',
    [string[]]$Only=@(),
    [int]$Map=11,
    [ValidateRange(0,3)][int]$Quality=1,
    [ValidateRange(0.4,1.0)][double]$Scale=1.0
)
# Run against an isolated build copy. Native screenshots use a fixed simulation
# step, so their capture duration and log FPS are not performance benchmarks.
# Presets can be checked using a breach.cfg in that copy; this script never
# changes the configuration file.
$ErrorActionPreference='Stop'
$resolved=(Resolve-Path -LiteralPath $Build).Path
$buildRoot=if(Test-Path -LiteralPath $resolved -PathType Container){$resolved}else{Split-Path -Parent $resolved}
$executable=Join-Path $buildRoot 'Breach.exe'
$engine=Join-Path $buildRoot 'mw4_engine.dll'
if(!(Test-Path -LiteralPath $executable) -or !(Test-Path -LiteralPath $engine)){throw 'Build must contain Breach.exe and mw4_engine.dll.'}

# Every process belongs to a private desktop that is never activated. The helper
# has no desktop-switching, foreground-window or input-injection functionality.
if(-not ('BreachEvolutionCapture' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

public static class BreachEvolutionCapture {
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

# Scenarios use the native Evolution fixture and authoritative combat rules.
$cases=@('dogs','dogs-deploy','combo','comeback','bounty','bounty-kill','finalist','victory','katana-beacon','katana-thermal','katana-roof','rush','domination','revenge','awards','decoy-held','decoy-launch','decoy-run','decoy-shatter','chaos-warning','chaos-gravity','chaos-pads','chaos-overclock','replay',
    'fun-box','fun-falling','fun-roulette','fun-result_12','fun-golden','fun-gold-me','fun-bighead','fun-tiny','fun-chicken','fun-disco','fun-chips','fun-swarm','fun-victory','fun-card_9','fun-card_13','fun-card_24')
$requested=@($Only | ForEach-Object {$_ -split ','} | Where-Object {$_})
if(!$requested.Count){$requested=$cases}
foreach($name in $requested){if($name -notin $cases){throw "Unknown capture: $name. Available: $($cases -join ', ')"}}
$desktopName='BreachEvolution_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachEvolutionCapture]::Open($desktopName)
$results=@();$prefix='evolution-'+$Phase.ToLowerInvariant()
$binaryHash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
$manifest=Join-Path $buildRoot "$prefix-captures.json"
if(Test-Path -LiteralPath $manifest){$results=@(Get-Content -LiteralPath $manifest -Raw|ConvertFrom-Json)}
try {
    foreach($name in $requested) {
        $shot="$prefix-$name.bmp";$log=Join-Path $buildRoot 'mw4.log'
        if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
        $settings="MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_PVP_PROBE=evo-$name;MW4_PERF=1"
        $frameCount=120;$arcade=$false;$marker=''
        if($name -in @('rush','domination','revenge','awards')){$arcade=$true;$settings="MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_EVO_ARCADE_PROBE=$name";$marker='[evolution-arcade-probe]'}
        elseif($name -like 'decoy-*'){$arcade=$true;$scene=$name.Substring(6);$settings="MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_EVO_DECOY_PROBE=$scene";$marker='[evolution-decoy-probe]'}
        elseif($name -like 'chaos-*'){$arcade=$true;$scene=$name.Substring(6);$settings="MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_EVO_CHAOS_PROBE=$scene";$marker='[evolution-chaos-probe]'}
        elseif($name -in @('dogs','dogs-deploy')){$arcade=$true;$frameCount=75;$dogScene=if($name -eq 'dogs-deploy'){'deploy'}else{'1'};$settings="MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_DOG_PROBE=$dogScene";$marker='[evolution-dog-probe]'}
        elseif($name -like 'fun-*'){$arcade=$true;$scene=$name.Substring(4).Replace('_',':');$settings="MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_EVO_FUN_PROBE=$scene";$marker='[evolution-fun-probe]'}
        elseif($name -eq 'replay'){$arcade=$true;$frameCount=800;$settings='MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_EVO_REPLAY_PROBE=1';$marker='[evo-replay-probe]'}
        $scaleText=$Scale.ToString('0.00',[Globalization.CultureInfo]::InvariantCulture)
        $arguments="--demo --static --noai --mode 2 --map $Map --weapon 0 --quality $Quality --scale $scaleText --frames $frameCount --shot $shot --mute"
        $started=Get-Date;Write-Output "Capturing $Phase/$name on a private desktop"
        $exitCode=[BreachEvolutionCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$settings)
        $resultLog=Join-Path $buildRoot "$prefix-$name.log"
        if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
        $shotPath=Join-Path $buildRoot $shot
        if($exitCode -ne 0){throw "$Phase/$name failed with native exit $exitCode"}
        if(!(Test-Path -LiteralPath $shotPath) -or (Get-Item -LiteralPath $shotPath).LastWriteTime -lt $started){throw "No fresh screenshot for $Phase/$name"}
        # Enumerate actual matches: @($null).Count is 1 and must never count as
        # native validation when a scene failed to initialize.
        $saved=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "Screenshot saved: $shot" | ForEach-Object {$_.Line})
        $valid=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "[evolution-probe] mode=evo-$name capture=1" | ForEach-Object {$_.Line})
        $rules=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "[evolution-probe] initialized mode=evo-$name damageAccepted=1" | ForEach-Object {$_.Line})
        if($arcade){
            $valid=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern $marker | Where-Object {$_.Line -match 'capture=1'} | ForEach-Object {$_.Line})
            $rules=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern $marker | Where-Object {$_.Line -match 'initialized|recorded=1'} | ForEach-Object {$_.Line})
        }
        if(!$saved.Count -or !$valid.Count -or !$rules.Count){throw "Native Evolution fixture did not validate $Phase/$name"}
        if($name -like 'katana-*') {
            $actor=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern '[evolution-probe] katana actor=1 marked=1' | ForEach-Object {$_.Line})
            if(!$actor.Count){throw "Native Katana capture has no living modeled finalist: $Phase/$name"}
        }
        $results=@($results|Where-Object {$_.Name -ne $name})+@{Phase=$Phase;Name=$name;ExitCode=$exitCode;Screenshot=$shotPath;Log=$resultLog;Arguments=$arguments;Settings=$settings;Saved=$saved;Validation=$valid;Rules=$rules;EngineSHA256=$binaryHash;Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2)}
        $results|ConvertTo-Json -Depth 5|Set-Content -LiteralPath $manifest -Encoding UTF8
        Write-Output "$Phase/$name captured: $shotPath"
    }
} finally {[BreachEvolutionCapture]::Close($desktop)}
