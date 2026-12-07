param(
    [Parameter(Mandatory=$true)][string]$Build,
    [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$Label='baseline',
    [int[]]$Maps=@(11,23,25),
    [ValidateRange(0,3)][int]$Quality=1,
    [ValidateRange(0.4,1.0)][double]$Scale=1.0,
    [ValidateRange(320,7680)][int]$Width=1280,
    [ValidateRange(240,4320)][int]$Height=720,
    [ValidateRange(0,4)][int]$Mode=2,
    [string]$Arguments='',
    [Alias('ExtraEnvironment')][hashtable]$Environment=@{},
    [ValidateRange(30,3600)][int]$TimeoutSeconds=900
)
# Pass an isolated build copy: the engine may create first-run configuration
# beside its executable. This script never changes the user's normal build.
# --bench uses wall-clock timing, 90 warmup frames and 360 measured frames per
# map. Do not add --shot: screenshot captures force a synthetic timestep.
# Defaults: Foundry11, Sirocco23, Wooden Palace25. The existing benchmark places
# 14 passive actors and follows a deterministic camera orbit; it is not a LAN
# match or a frame-pacing guarantee on other hardware.
$ErrorActionPreference='Stop'
if(!$Maps.Count -or @($Maps|Where-Object {$_ -lt 0 -or $_ -gt 34}).Count){throw 'Provide one or more valid map IDs from 0 through 34.'}
if($Arguments -match '(?i)--(?:shot|frames|bench)(?:\s|$)'){throw 'Screenshot/frame overrides are incompatible with wall-clock benchmarks.'}
$resolved=(Resolve-Path -LiteralPath $Build).Path
$buildRoot=if(Test-Path -LiteralPath $resolved -PathType Container){$resolved}else{Split-Path -Parent $resolved}
$executable=Join-Path $buildRoot 'Breach.exe'
$engine=Join-Path $buildRoot 'mw4_engine.dll'
if(!(Test-Path -LiteralPath $executable) -or !(Test-Path -LiteralPath $engine)){throw 'Build must contain Breach.exe and mw4_engine.dll.'}
$scaleText=$Scale.ToString('0.00',[Globalization.CultureInfo]::InvariantCulture)
$nativeArguments="--bench $($Maps -join ',') --mode $Mode --quality $Quality --scale $scaleText --noscale --noai --static --mute $Arguments"
$settings="MW4_RES=${Width}x${Height};MW4_PERF=1;MW4_NOVSYNC=1"
foreach($key in $Environment.Keys){
    $value=[string]$Environment[$key]
    if($key -notmatch '^MW4_[A-Z0-9_]+$' -or $key -eq 'MW4_SHOTDT' -or $value.Contains(';') -or $value.Contains([char]0)){throw "Invalid benchmark environment key/value: $key"}
    $settings+=";$key=$value"
}
$prefix="benchmark-$Label"
$log=Join-Path $buildRoot 'mw4.log'
$resultLog=Join-Path $buildRoot "$prefix.log"
$manifest=Join-Path $buildRoot "$prefix.json"
$configPath=Join-Path $buildRoot 'breach.cfg'
$configBefore=if(Test-Path -LiteralPath $configPath){Get-Content -LiteralPath $configPath -Raw}else{$null}
$binaryHash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}

# Every process belongs to a private desktop that is never activated. The
# helper has no desktop-switching, foreground-window or input-injection API.
if(-not ('BreachPvpBenchmark' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

public static class BreachPvpBenchmark {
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
    public static int Run(string desktopName,string executable,string args,string directory,string settings,int timeoutSeconds) {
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
                if(elapsed.ElapsedMilliseconds>=timeoutSeconds*1000L) {
                    TerminateProcess(pi.process,124);WaitForSingleObject(pi.process,1000);
                    throw new TimeoutException("Native benchmark exceeded its configured time limit");
                }
            }
            uint code;if(!GetExitCodeProcess(pi.process,out code))throw new Win32Exception(Marshal.GetLastWin32Error());
            return unchecked((int)code);
        } finally {CloseHandle(pi.process);}
    }
}
'@
}

$desktopName='BreachBenchmark_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachPvpBenchmark]::Open($desktopName)
$started=[DateTime]::UtcNow
$exitCode=$null;$failure=$null
try {
    Write-Output "Benchmarking $Label on maps $($Maps -join ',') at ${Width}x${Height}, quality$Quality, scale$scaleText"
    $exitCode=[BreachPvpBenchmark]::Run($desktopName,$executable,$nativeArguments,$buildRoot,$settings,$TimeoutSeconds)
} catch {$failure=$_.Exception.Message}
finally {
    [BreachPvpBenchmark]::Close($desktop)
    if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
}
$lines=if(Test-Path -LiteralPath $resultLog){@(Get-Content -LiteralPath $resultLog)}else{@()}
$number='[0-9]+(?:\.[0-9]+)?'
$pattern='^bench: map=(?<Map>\d+)\s+(?<Name>.*?)\s+q=(?<Quality>\d+) scale=(?<Scale>'+ $number +') (?<Width>\d+)x(?<Height>\d+) avg (?<AverageMs>'+ $number +') ms \((?<FPS>'+ $number +') fps\) p95 (?<P95Ms>'+ $number +') p99 (?<P99Ms>'+ $number +') worst (?<WorstMs>'+ $number +') \| draws (?<Draws>\d+) tris (?<TrianglesK>\d+)K \| gpu (?<GpuMs>'+ $number +') ms \[shadow (?<ShadowMs>'+ $number +') world (?<WorldMs>'+ $number +') enemy (?<EnemyMs>'+ $number +') sky (?<SkyMs>'+ $number +') fx (?<FxMs>'+ $number +') vm (?<ViewmodelMs>'+ $number +') post (?<PostMs>'+ $number +')(?: depth [0-9.]+ ao [0-9.]+)?\]'
$results=@(foreach($line in $lines){
    if($line -match $pattern){
        $row=[ordered]@{Map=[int]$Matches.Map;Name=$Matches.Name.Trim();Quality=[int]$Matches.Quality;Width=[int]$Matches.Width;Height=[int]$Matches.Height;Draws=[int]$Matches.Draws;TrianglesK=[int]$Matches.TrianglesK}
        foreach($field in @('Scale','AverageMs','FPS','P95Ms','P99Ms','WorstMs','GpuMs','ShadowMs','WorldMs','EnemyMs','SkyMs','FxMs','ViewmodelMs','PostMs')){$row[$field]=[double]::Parse($Matches[$field],[Globalization.CultureInfo]::InvariantCulture)}
        [pscustomobject]$row
    }
})
$complete=$exitCode -eq 0 -and @($lines|Where-Object {$_ -eq 'bench: done'}).Count -gt 0 -and $results.Count -eq $Maps.Count
if($complete){for($i=0;$i -lt $Maps.Count;$i++){if($results[$i].Map -ne $Maps[$i]){$complete=$false}}}
$wallUnclamped=@($lines|Where-Object {$_ -match '^bench: timing=wall-unclamped(?:\s|$)'}).Count -gt 0
$timing=if($wallUnclamped){
    'Native benchmark uses uncapped QPC wall time; 90 warmup frames and 360 sample frames per map. No screenshot timestep.'
}else{
    'Legacy native benchmark uses game-loop wall time clamped to 0.5-100 ms; 90 warmup frames and 360 sample frames per map. No screenshot timestep.'
}
$record=[ordered]@{
    Label=$Label;StartedUtc=$started.ToString('o');ElapsedSeconds=[Math]::Round(([DateTime]::UtcNow-$started).TotalSeconds,2)
    Executable=$executable;EngineSHA256=$binaryHash;Arguments=$nativeArguments;Environment=$settings
    ConfigBefore=$configBefore;ExitCode=$exitCode;Complete=$complete;Failure=$failure;Log=$resultLog
    Renderer=@($lines|Where-Object {$_ -match '^GL_(?:RENDERER|VENDOR|VERSION):'})
    WallTimeUnclamped=$wallUnclamped;Timing=$timing
    CpuPerfLines=@($lines|Where-Object {$_ -match '^cpu-perf:'})
    RenderTargets=@($lines|Where-Object {$_ -match '^render-target:'})
    AssetPreparation=@($lines|Where-Object {$_ -match '^gun-material:|^actor-assets:'})
    CpuStalls=@($lines|Where-Object {$_ -match '^cpu-stall:'})
    Results=$results
}
$record|ConvertTo-Json -Depth 6|Set-Content -LiteralPath $manifest -Encoding UTF8
$results|Format-Table Map,Name,AverageMs,P95Ms,P99Ms,Draws,GpuMs -AutoSize
Write-Output "Benchmark manifest: $manifest"
if(!$complete){throw "Benchmark did not complete all maps (exit=$exitCode): $failure. See $resultLog"}
