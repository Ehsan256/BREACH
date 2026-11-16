param(
    [Parameter(Mandatory=$true)][string]$Build,
    [string[]]$Only=@(),
    [switch]$HideViewmodel,
    [ValidateRange(0,3)][int]$Quality=1,
    [ValidateRange(0.4,1.0)][double]$Scale=1.0
)
# Capture explicit Hunt gameplay fixtures on an inactive desktop. Screenshot runs
# never save the account profile. Native captures use a fixed simulation step and
# are visual evidence, not frame-rate benchmarks or independent LAN tests.
$ErrorActionPreference='Stop'
$resolved=(Resolve-Path -LiteralPath $Build).Path
$buildRoot=if(Test-Path -LiteralPath $resolved -PathType Container){$resolved}else{Split-Path -Parent $resolved}
$executable=Join-Path $buildRoot 'Breach.exe'
$engine=Join-Path $buildRoot 'mw4_engine.dll'
if(!(Test-Path -LiteralPath $executable) -or !(Test-Path -LiteralPath $engine)){throw 'Build must contain Breach.exe and mw4_engine.dll.'}

# Every process belongs to a private desktop that is never activated. The helper
# has no desktop-switching, foreground-window or input-injection functionality.
if(-not ('BreachHuntCapture' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

public static class BreachHuntCapture {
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

# Each fixture exercises the ordinary NetPlayer renderer on an ephemeral locked
# host. Disguise and scanner changes go through the actual host action handler.
$cases=@(
    'prop_human','prop_case','prop_medical','prop_generator','prop_cylinder',
    'prop_crate','prop_drum','prop_bin','prop_jerrycan','prop_extinguisher',
    'prop_toolchest','prop_toolbox','prop_cartons','prop_pallets','prop_cable_reel',
    'prop_tires','prop_sandbags','prop_chair','prop_stool','prop_cabinet',
    'prop_filing_cabinet','prop_radiator','prop_vent','prop_cement_bags','prop_paint_cans',
    'prop_local','prop_rotate_left','prop_rotate_right','prop_rotate_wrap','scan_area','scan_expired'
)
$requested=@($Only | ForEach-Object {$_ -split ','} | Where-Object {$_})
if(!$requested.Count){$requested=if($HideViewmodel){@($cases|Where-Object {$_ -ne 'prop_local'})}else{$cases}}
foreach($name in $requested){if($name -notin $cases){throw "Unknown capture: $name. Available: $($cases -join ', ')"}}
if($HideViewmodel -and $requested -contains 'prop_local'){throw 'Local prop validation must capture the unmodified first-person view.'}
$desktopName='BreachHunt_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachHuntCapture]::Open($desktopName)
$results=@()
$binaryHash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
$prefix=if($HideViewmodel){'hunt-clear'}else{'hunt'}
$manifest=Join-Path $buildRoot "$prefix-prop-captures.json"
if(Test-Path -LiteralPath $manifest){$results=@(Get-Content -LiteralPath $manifest -Raw|ConvertFrom-Json)}
try {
    foreach($name in $requested) {
        $shot="$prefix-$name.bmp";$log=Join-Path $buildRoot 'mw4.log'
        if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
        $settings="MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_HUNT_PROBE=$name"
        if($HideViewmodel){$settings+=';MW4_DBG=32'} # Additional model inspection only; never local-hands validation.
        $scaleText=$Scale.ToString('0.00',[Globalization.CultureInfo]::InvariantCulture)
        $arguments="--demo --static --noai --mode 2 --map 11 --weapon 0 --quality $Quality --noscale --scale $scaleText --frames 120 --shot $shot --mute"
        $started=Get-Date;Write-Output "Capturing Hunt/$name on a private inactive desktop"
        $exitCode=[BreachHuntCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$settings)
        $resultLog=Join-Path $buildRoot "$prefix-$name.log"
        if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
        $shotPath=Join-Path $buildRoot $shot
        if($exitCode -ne 0){throw "Hunt/$name failed with native exit $exitCode"}
        if(!(Test-Path -LiteralPath $shotPath) -or (Get-Item -LiteralPath $shotPath).LastWriteTime -lt $started){throw "No fresh screenshot for Hunt/$name"}
        $saved=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "Screenshot saved: $shot" | ForEach-Object {$_.Line})
        $evidence=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern '[huntnative]' | ForEach-Object {$_.Line})
        $failures=@($evidence | Where-Object {$_ -match '\bFAIL\b'})
        if(!$saved.Count -or $failures.Count -or !($evidence -match 'final prop=')){throw "Hunt/$name did not complete its native fixture: $($evidence -join ' | ')"}
        if((Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash -ne $binaryHash){throw 'Engine changed during native captures; rerun against one finished build.'}
        $results=@($results|Where-Object {$_.Name -ne $name})+@{
            Name=$name;ExitCode=$exitCode;Screenshot=$shotPath;Log=$resultLog;
            Arguments=$arguments;Settings=$settings;Saved=$saved;Evidence=$evidence;
            EngineSHA256=$binaryHash;Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2)
        }
        $results|ConvertTo-Json -Depth 5|Set-Content -LiteralPath $manifest -Encoding UTF8
        Write-Output "Hunt/$name captured: $shotPath"
    }
} finally {[BreachHuntCapture]::Close($desktop)}
