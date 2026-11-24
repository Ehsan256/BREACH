param(
    [Parameter(Mandatory=$true)][string]$Build,
    [string[]]$Only=@(),
    [switch]$HideViewmodel,
    [ValidateRange(0,3)][int]$Quality=1,
    [ValidateRange(0.4,1.0)][double]$Scale=1.0,
    [ValidateRange(120,300)][int]$Frames=120
)
# Capture explicit Knockout gameplay fixtures on an inactive desktop. Screenshot runs
# never save the account profile. Native captures use a fixed simulation step and
# are visual evidence, not frame-rate benchmarks or independent LAN tests.
$ErrorActionPreference='Stop'
$resolved=(Resolve-Path -LiteralPath $Build).Path
$buildRoot=if(Test-Path -LiteralPath $resolved -PathType Container){$resolved}else{Split-Path -Parent $resolved}
$executable=Join-Path $buildRoot 'Breach.exe'
$engine=Join-Path $buildRoot 'mw4_engine.dll'
if(!(Test-Path -LiteralPath $executable) -or !(Test-Path -LiteralPath $engine)){throw 'Build must contain Breach.exe and mw4_engine.dll.'}

function Get-KnockoutEngineHash([string]$Path) {
    # Large debug engines need sequential buffered reads. This computes the
    # same SHA256 digest as Get-FileHash without thousands of tiny disk reads.
    $stream=$null;$sha=$null
    try {
        $stream=[System.IO.FileStream]::new($Path,[System.IO.FileMode]::Open,[System.IO.FileAccess]::Read,[System.IO.FileShare]::Read,8MB,[System.IO.FileOptions]::SequentialScan)
        $sha=[System.Security.Cryptography.SHA256]::Create()
        return [System.BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','')
    } finally {
        if($sha){$sha.Dispose()}
        if($stream){$stream.Dispose()}
    }
}

# Every process belongs to a private desktop that is never activated. The helper
# has no desktop-switching, foreground-window or input-injection functionality.
if(-not ('BreachKnockoutCapture' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

public static class BreachKnockoutCapture {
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

# Each fixture exercises the real arena renderer, launcher, HUD and objectives.
# The goal fixture moves a ball through the real goal-detection pipeline.
# The scoreboard fixture is a display setup, not a scoring regression test.
$cases=@('stadium','ball-close','goal','scoreboard','blackout-day','blackout-dark','blackout-blast','blackout-recovered','event-warning','event-gravity','event-speed','event-quake','event-reverse','event-bouncy','event-double','event-rain','event-slow','event-instant')
$requested=@($Only | ForEach-Object {$_ -split ','} | Where-Object {$_})
if(!$requested.Count){$requested=$cases}
foreach($name in $requested){if($name -notin $cases){throw "Unknown capture: $name. Available: $($cases -join ', ')"}}

$desktopName='BreachKnockout_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachKnockoutCapture]::Open($desktopName)
$results=@()
$binaryHash=Get-KnockoutEngineHash $engine
$binaryStamp=Get-Item -LiteralPath $engine
$binaryLength=$binaryStamp.Length
$binaryWritten=$binaryStamp.LastWriteTimeUtc
$prefix=if($HideViewmodel){'knockout-clear'}else{'knockout'}
if($Quality -ne 1){$prefix+="-q$Quality"}
$frameSuffix=if($Frames -eq 120){''}else{"-f$Frames"}
$manifest=Join-Path $buildRoot "$prefix-captures$frameSuffix.json"
if(Test-Path -LiteralPath $manifest){$results=@(Get-Content -LiteralPath $manifest -Raw|ConvertFrom-Json)}
try {
    foreach($name in $requested) {
        $shot="$prefix-$name$frameSuffix.bmp";$log=Join-Path $buildRoot 'mw4.log'
        if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
        $settings="MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_KNOCKOUT_PROBE=$name;MW4_SHOTDT=0.016666667"
        if($HideViewmodel){$settings+=';MW4_DBG=32'} # Optional unobstructed arena inspection.
        $scaleText=$Scale.ToString('0.00',[Globalization.CultureInfo]::InvariantCulture)
        $arguments="--demo --static --noai --mode 2 --map 29 --weapon 20 --quality $Quality --noscale --scale $scaleText --frames $Frames --shot $shot --mute"
        $started=Get-Date;Write-Output "Capturing Knockout/$name on a private inactive desktop"
        $exitCode=[BreachKnockoutCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$settings)
        Write-Output "Knockout/$name native exit $exitCode; recording capture evidence"
        $resultLog=Join-Path $buildRoot "$prefix-$name$frameSuffix.log"
        if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
        $shotPath=Join-Path $buildRoot $shot
        if($exitCode -ne 0){throw "Knockout/$name failed with native exit $exitCode"}
        if(!(Test-Path -LiteralPath $shotPath) -or (Get-Item -LiteralPath $shotPath).LastWriteTime -lt $started){throw "No fresh screenshot for Knockout/$name"}
        $saved=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "Screenshot saved: $shot" | ForEach-Object {$_.Line})
        $evidence=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern '[knockoutnative]' | ForEach-Object {$_.Line})
        $failures=@($evidence | Where-Object {$_ -match '\bFAIL\b'})
        if(!$saved.Count -or $failures.Count -or !($evidence -match 'PASS final mode=')){throw "Knockout/$name did not complete its native fixture: $($evidence -join ' | ')"}
        # The debug engine can exceed 1 GB. Re-reading it after every picture
        # needlessly competes with asset reads and regression-test processes.
        # Check the file stamp per fixture, then verify the full hash again
        # after all captures. Do not rebuild this runtime during a batch.
        $currentBinary=Get-Item -LiteralPath $engine
        if($currentBinary.Length -ne $binaryLength -or $currentBinary.LastWriteTimeUtc -ne $binaryWritten){throw 'Engine changed during native captures; rerun against one finished build.'}
        $results=@($results|Where-Object {$_.Name -ne $name})+@{
            Name=$name;ExitCode=$exitCode;Screenshot=$shotPath;Log=$resultLog;
            Arguments=$arguments;Settings=$settings;Saved=$saved;Evidence=$evidence;
            EngineSHA256=$binaryHash;Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2)
        }
        $results|ConvertTo-Json -Depth 5|Set-Content -LiteralPath $manifest -Encoding UTF8
        Write-Output "Knockout/$name captured: $shotPath"
    }
} finally {[BreachKnockoutCapture]::Close($desktop)}
Write-Output 'Verifying completed capture batch against its initial engine hash'
if((Get-KnockoutEngineHash $engine) -ne $binaryHash){throw 'Engine changed during native captures; rerun against one finished build.'}

# Compare the same fixed camera at daylight, darkness, the ordinary RPG blast,
# and after the event. These side strips avoid the center fireball, crosshair,
# event card and first-person weapon. Keep the measurements as diagnostics:
# reviewing the actual screenshots remains required to identify lit geometry.
$blackoutCases=@('blackout-day','blackout-dark','blackout-blast','blackout-recovered')
if(!@($blackoutCases|Where-Object {$_ -notin $requested}).Count) {
    Add-Type -AssemblyName System.Drawing
    function Get-KnockoutRegionLuminance([Drawing.Bitmap]$Bitmap,[double[]]$Rect) {
        $sum=0.0;$samples=0
        for($y=[int]($Bitmap.Height*$Rect[1]);$y -lt [int]($Bitmap.Height*$Rect[3]);$y+=3) {
            for($x=[int]($Bitmap.Width*$Rect[0]);$x -lt [int]($Bitmap.Width*$Rect[2]);$x+=3) {
                $pixel=$Bitmap.GetPixel($x,$y)
                $sum+=(.2126*$pixel.R+.7152*$pixel.G+.0722*$pixel.B)/255.0
                $samples++
            }
        }
        return [math]::Round($sum/[math]::Max(1,$samples),5)
    }
    $regions=@{
        LeftGeometry=@(.18,.48,.32,.60)
        RightGeometry=@(.70,.48,.84,.60)
        Foreground=@(.32,.65,.45,.71)
    }
    $measurements=@{}
    foreach($name in $blackoutCases) {
        $entry=@($results|Where-Object {$_.Name -eq $name})[0]
        $bitmap=[Drawing.Bitmap]::FromFile($entry.Screenshot)
        try {
            $sample=@{}
            foreach($region in $regions.Keys){$sample[$region]=Get-KnockoutRegionLuminance $bitmap $regions[$region]}
            $measurements[$name]=$sample
        } finally {$bitmap.Dispose()}
    }
    $comparison=@{}
    foreach($region in $regions.Keys) {
        $day=$measurements['blackout-day'][$region];$dark=$measurements['blackout-dark'][$region]
        $blast=$measurements['blackout-blast'][$region];$restore=$measurements['blackout-recovered'][$region]
        $comparison[$region]=@{
            NormalizedRectangle=$regions[$region]
            Daylight=$day;Blackout=$dark;Explosion=$blast;Restored=$restore
            DarkToDayRatio=[math]::Round($dark/[math]::Max(.00001,$day),4)
            BlastIncrease=[math]::Round($blast-$dark,5)
            RestoreDifference=[math]::Round([math]::Abs($restore-$day),5)
        }
    }
    $lightingReport=Join-Path $buildRoot "$prefix-blackout-lighting$frameSuffix.json"
    @{
        EngineSHA256=$binaryHash;Quality=$Quality;HideViewmodel=[bool]$HideViewmodel
        Note='Screen-space measurements are diagnostics. Inspect the actual surfaces to distinguish lighting from particles and verify visual readability.'
        Regions=$comparison
    }|ConvertTo-Json -Depth 6|Set-Content -LiteralPath $lightingReport -Encoding UTF8
    Write-Output "Blackout lighting measurements: $lightingReport"
}
