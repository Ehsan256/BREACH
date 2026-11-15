param(
    [Parameter(Mandatory=$true)][string]$Build,
    [ValidateSet('Before','After')][string]$Phase='After',
    [string[]]$Only=@(),
    [ValidateRange(0,3)][int]$Quality=1,
    [ValidateRange(0.4,1.0)][double]$Scale=1.0
)
# Capture the installed original BSP on an inactive desktop. Native screenshots use a fixed simulation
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
if(-not ('BreachPoolCapture' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

public static class BreachPoolCapture {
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

# Free-camera values are x,y,z,yaw,pitch, with angles in radians. Every
# viewpoint is inside the original BSP bounds; no replacement scenery is added.
$cases=[ordered]@{
    'main-pool'='-3.2,9.6,-8,0,-0.16'
    'blue-lockers'='-8.5,9.6,3.2,0,-0.05'
    'red-lockers'='-7.2,9.6,-27,3.141593,-0.05'
    'shallow-pool'='9.9,9.6,-12.1,0,-0.38'
    'underwater'='-3.2,6.8,-13,-0.8,0.05'
    'overhead'='-3.2,14.8,-12.8,0,-1.4'
    'east-glass'='6,10.8,-12.5,-1.570796,0.18'
    'stall-doors'='4.5,9.6,1.8,-0.676,-0.13'
}
$requested=@($Only | ForEach-Object {$_ -split ','} | Where-Object {$_})
if(!$requested.Count){$requested=@($cases.Keys)}
foreach($name in $requested){if(!$cases.Contains($name)){throw "Unknown capture: $name. Available: $($cases.Keys -join ', ')"}}
$desktopName='BreachPool_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachPoolCapture]::Open($desktopName)
$results=@();$prefix='pool-'+$Phase.ToLowerInvariant()
$binaryHash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
$manifest=Join-Path $buildRoot "$prefix-captures.json"
if(Test-Path -LiteralPath $manifest){$results=@(Get-Content -LiteralPath $manifest -Raw|ConvertFrom-Json)}
try {
    foreach($name in $requested) {
        $shot="$prefix-$name.bmp";$log=Join-Path $buildRoot 'mw4.log'
        if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
        $settings='MW4_RES=1280x720;MW4_VMDBG=nofire'
        $scaleText=$Scale.ToString('0.00',[Globalization.CultureInfo]::InvariantCulture)
        $camera=$cases[$name]
        $arguments="--demo --static --noai --mode 2 --map 27 --weapon 0 --quality $Quality --noscale --scale $scaleText --frames 60 --freecam $camera --shot $shot --mute"
        $started=Get-Date;Write-Output "Capturing $Phase/$name on a private inactive desktop"
        $exitCode=[BreachPoolCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$settings)
        $resultLog=Join-Path $buildRoot "$prefix-$name.log"
        if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
        $shotPath=Join-Path $buildRoot $shot
        if($exitCode -ne 0){throw "$Phase/$name failed with native exit $exitCode"}
        if(!(Test-Path -LiteralPath $shotPath) -or (Get-Item -LiteralPath $shotPath).LastWriteTime -lt $started){throw "No fresh screenshot for $Phase/$name"}
        $saved=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "Screenshot saved: $shot" | ForEach-Object {$_.Line})
        $geometry=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern 'Pool Day classic: 9103 vertices' | ForEach-Object {$_.Line})
        $transparency=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern 'Pool Day classic: 202 original translucent surface groups' | ForEach-Object {$_.Line})
        if(!$saved.Count -or !$geometry.Count -or !$transparency.Count){throw "Original Pool Day geometry or translucent surfaces did not validate for $Phase/$name"}
        if((Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash -ne $binaryHash){throw 'Engine changed during native captures; rerun against one finished build.'}
        $results=@($results|Where-Object {$_.Name -ne $name})+@{
            Phase=$Phase;Name=$name;ExitCode=$exitCode;Screenshot=$shotPath;Log=$resultLog;
            Arguments=$arguments;Settings=$settings;Saved=$saved;Geometry=$geometry;
            Transparency=$transparency;EngineSHA256=$binaryHash;
            Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2)
        }
        $results|ConvertTo-Json -Depth 5|Set-Content -LiteralPath $manifest -Encoding UTF8
        Write-Output "$Phase/$name captured: $shotPath"
    }
} finally {[BreachPoolCapture]::Close($desktop)}
