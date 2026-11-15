param(
    [Parameter(Mandatory=$true)][string]$Build,
    [ValidateSet('Before','After')][string]$Phase='After',
    [string[]]$Only=@()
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

# Use the existing weapon/ADS/reload hooks. No new gameplay state is injected.
$cases=[ordered]@{}
foreach($weapon in 0..26) {
    $cases["w$weapon-idle"]=@{Weapon=$weapon;Ads=0;Reload=-1;Resolution='1280x720'}
    if($weapon -ne 4){$cases["w$weapon-ads"]=@{Weapon=$weapon;Ads=1;Reload=-1;Resolution='1280x720'}}
}
foreach($weapon in @(0,1,2,7,11,14)){$cases["w$weapon-reload"]=@{Weapon=$weapon;Ads=0;Reload=.42;Resolution='1280x720'}}
foreach($weapon in 21..26){
    $cases["w$weapon-reload"]=@{Weapon=$weapon;Ads=0;Reload=.42;Resolution='1280x720'}
    $cases["w$weapon-reload-late"]=@{Weapon=$weapon;Ads=0;Reload=.70;Resolution='1280x720'}
    $cases["w$weapon-fire"]=@{Weapon=$weapon;Ads=.6;Reload=-1;Resolution='1280x720';Fire=$true}
}
$cases['w3-transition']=@{Weapon=3;Ads=.7;Reload=-1;Resolution='1280x720'}
$cases['w2-ads-small']=@{Weapon=2;Ads=1;Reload=-1;Resolution='1024x768'}
$cases['w2-ads-wide']=@{Weapon=2;Ads=1;Reload=-1;Resolution='1920x810'}
$cases['w2-fire']=@{Weapon=2;Ads=1;Reload=-1;Resolution='1280x720';Fire=$true}
$cases['w0-idle-small']=@{Weapon=0;Ads=0;Reload=-1;Resolution='1024x768'}
$cases['w0-idle-wide']=@{Weapon=0;Ads=0;Reload=-1;Resolution='1920x810'}
$cases['aa-lock']=@{Weapon=0;Ads=0;Reload=-1;Resolution='1280x720';Probe='aa-lock';Frames=400}
$requested=@($Only | ForEach-Object {$_ -split ','} | Where-Object {$_})
if(!$requested.Count){$requested=@($cases.Keys)}
foreach($name in $requested){if(!$cases.Contains($name)){throw "Unknown capture: $name. Available: $($cases.Keys -join ', ')"}}
$desktopName='BreachWeapon_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachWeaponCapture]::Open($desktopName)
$results=@();$prefix='weapon-'+$Phase.ToLowerInvariant();$binaryHash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
$configPath=Join-Path $buildRoot 'breach.cfg'
$configHash=if(Test-Path -LiteralPath $configPath){(Get-FileHash -LiteralPath $configPath -Algorithm SHA256).Hash}else{'DEFAULTS: no breach.cfg'}
$viewmodelConfig=if(Test-Path -LiteralPath $configPath){@(Get-Content -LiteralPath $configPath|Where-Object {$_ -match '^\s*viewmodel_'})}else{@()}
$manifest=Join-Path $buildRoot "$prefix-captures.json"
if(Test-Path -LiteralPath $manifest){$results=@(Get-Content -LiteralPath $manifest -Raw|ConvertFrom-Json)}
try {
    foreach($name in $requested) {
        $case=$cases[$name];$shot="$prefix-$name.bmp";$log=Join-Path $buildRoot 'mw4.log'
        if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
        $settings="MW4_RES=$($case.Resolution);MW4_VMDBG=$(if($case.Fire){'pull'}else{'nofire'});MW4_ADS=$($case.Ads)"
        if($case.Reload -ge 0){$settings+=";MW4_RELOADT=$($case.Reload)"}
        if($case.Probe){$settings+=";MW4_PVP_PROBE=$($case.Probe)"}
        $weapon=[int]$case.Weapon;$operator=if($weapon -ge 10 -and $weapon -le 13){$weapon-10}else{0}
        $modeArgs=if($case.Probe){'--mode 1 --map 20'}elseif($weapon -ge 14 -and $weapon -le 19){if($weapon -ge 17){'--mode 1 --pvp-mode 7 --map 24 --team red'}else{'--mode 1 --pvp-mode 7 --map 24 --team blue'}}else{'--mode 2 --map 0'}
        $staticFlag=if($case.Fire){''}else{'--static'}
        $frames=if($case.Frames){$case.Frames}else{90}
        $arguments="--demo $staticFlag --noai $modeArgs --weapon $weapon --operator $operator --quality 1 --scale 1 --frames $frames --shot $shot --mute"
        $started=Get-Date;Write-Output "Capturing $Phase/$name on a private desktop"
        $exitCode=[BreachWeaponCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$settings)
        $resultLog=Join-Path $buildRoot "$prefix-$name.log"
        if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
        $shotPath=Join-Path $buildRoot $shot
        if($exitCode -ne 0){throw "$Phase/$name failed with native exit $exitCode"}
        if(!(Test-Path -LiteralPath $shotPath) -or (Get-Item -LiteralPath $shotPath).LastWriteTime -lt $started){throw "No fresh screenshot for $Phase/$name"}
        $saved=@((Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "Screenshot saved: $shot").Line)
        if(!$saved.Count){throw "Native renderer did not save $Phase/$name"}
        if($weapon -ge 21 -and !(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "[weapon-capture] rendered=$weapon ")){throw "Native fixture did not render weapon $weapon for $Phase/$name"}
        if($weapon -ge 21 -and $case.Fire -and !(Select-String -LiteralPath $resultLog -Pattern "\[weapon-capture\] rendered=$weapon shots=[1-9][0-9]* ")){throw "Native fixture did not fire weapon $weapon for $Phase/$name"}
        if($case.Probe -and !(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "[antiair-probe] mode=$($case.Probe) capture=1")){throw "Native probe did not reach $($case.Probe)"}
        $results=@($results|Where-Object {$_.Name -ne $name})+@{Phase=$Phase;Name=$name;Weapon=$weapon;ADS=$case.Ads;Reload=$case.Reload;Resolution=$case.Resolution;ExitCode=$exitCode;Screenshot=$shotPath;Log=$resultLog;Arguments=$arguments;Settings=$settings;Saved=$saved;EngineSHA256=$binaryHash;ConfigSHA256=$configHash;ViewmodelConfig=$viewmodelConfig;Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2)}
        $results|ConvertTo-Json -Depth 5|Set-Content -LiteralPath $manifest -Encoding UTF8
        Write-Output "$Phase/$name captured: $shotPath"
    }
} finally {[BreachWeaponCapture]::Close($desktop)}
