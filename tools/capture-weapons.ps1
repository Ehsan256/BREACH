param(
    [Parameter(Mandatory=$true)][string]$Build,
    [ValidateSet('Before','After')][string]$Phase='After',
    [string[]]$Only=@(),
    [ValidateRange(0,96)][int[]]$WeaponIds=@(),
    [ValidateRange(0,3)][int]$Quality=1,
    [ValidateRange(0,28)][int]$Map=0,
    [ValidatePattern('^[0-9]{3,4}x[0-9]{3,4}$')][string]$Resolution='1280x720',
    [ValidatePattern('^[a-zA-Z0-9_-]*$')][string]$Label='',
    [ValidateRange(15,600)][int]$FireFrames=60,
    [ValidateRange(30,600)][int]$PoseFrames=90,
    [string]$ExtraEnvironment='',
    [switch]$RequirePbr,
    [switch]$Preview,
    [switch]$World,
    [ValidateRange(1,70)][double]$WorldDistance=2.2
)
# Run against an isolated build copy. Native screenshots use a fixed simulation
# step, so their capture duration and log FPS are not performance benchmarks.
# Presets can be checked using a breach.cfg in that copy; this script never
# changes the configuration file.
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'graphics-common.ps1')
foreach($setting in @($ExtraEnvironment -split ';'|Where-Object {$_})){if($setting -notmatch '^MW4_[A-Z0-9_]+='){throw 'Capture overrides must use MW4_* environment variables.'}}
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
foreach($weapon in @($WeaponIds|Where-Object {$_ -ge 27}|Select-Object -Unique)) {
    $cases["w$weapon-idle"]=@{Weapon=$weapon;Ads=0;Reload=-1;Resolution=$Resolution}
    $cases["w$weapon-ads"]=@{Weapon=$weapon;Ads=1;Reload=-1;Resolution=$Resolution}
    $cases["w$weapon-reload"]=@{Weapon=$weapon;Ads=0;Reload=.42;Resolution=$Resolution}
    $cases["w$weapon-reload-late"]=@{Weapon=$weapon;Ads=0;Reload=.70;Resolution=$Resolution}
    $cases["w$weapon-fire"]=@{Weapon=$weapon;Ads=.6;Reload=-1;Resolution=$Resolution;Fire=$true}
}
$cases['w3-transition']=@{Weapon=3;Ads=.7;Reload=-1;Resolution='1280x720'}
$cases['w2-ads-small']=@{Weapon=2;Ads=1;Reload=-1;Resolution='1024x768'}
$cases['w2-ads-wide']=@{Weapon=2;Ads=1;Reload=-1;Resolution='1920x810'}
$cases['w2-fire']=@{Weapon=2;Ads=1;Reload=-1;Resolution='1280x720';Fire=$true}
$cases['w0-idle-small']=@{Weapon=0;Ads=0;Reload=-1;Resolution='1024x768'}
$cases['w0-idle-wide']=@{Weapon=0;Ads=0;Reload=-1;Resolution='1920x810'}
$cases['aa-lock']=@{Weapon=0;Ads=0;Reload=-1;Resolution='1280x720';Probe='aa-lock';Frames=400}
if($Preview -and $World){throw 'Select either preview or world captures.'}
if($Preview){
    if(!$WeaponIds.Count){throw 'Select explicit WeaponIds for preview captures.'}
    $cases=[ordered]@{}
    foreach($weapon in $WeaponIds){$variant=0;foreach($pose in @('stock','optic','modified','skin')){
        $cases["w$weapon-preview-$pose"]=@{Weapon=$weapon;Ads=0;Reload=-1;Resolution=$Resolution;Preview=$true;Variant=$variant++}
    }}
}
if($World){
    if(!$WeaponIds.Count){throw 'Select explicit WeaponIds for world-model captures.'}
    $cases=[ordered]@{}
    foreach($weapon in $WeaponIds){foreach($pose in @('idle','ads','reload')){
        $cases["w$weapon-world-$pose"]=@{Weapon=$weapon;Ads=0;Reload=-1;Resolution=$Resolution;World=$true;WorldPose=$(if($pose -eq 'ads'){1}elseif($pose -eq 'reload'){24}else{0})}
    }}
}
if($PSBoundParameters.ContainsKey('Resolution')){foreach($case in $cases.Values){$case.Resolution=$Resolution}}
$requested=@($Only | ForEach-Object {$_ -split ','} | Where-Object {$_})
if(!$requested.Count){$requested=@($cases.Keys|Where-Object {!$WeaponIds.Count -or $cases[$_].Weapon -in $WeaponIds})}
foreach($name in $requested){if(!$cases.Contains($name)){throw "Unknown capture: $name. Available: $($cases.Keys -join ', ')"}}
$desktopName='BreachWeapon_'+[guid]::NewGuid().ToString('N')
$runtimeLock=[IO.File]::Open((Join-Path $buildRoot '.qa.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$desktop=[BreachWeaponCapture]::Open($desktopName)
$results=@();$prefix='weapon-'+$(if($Label){$Label}else{$Phase.ToLowerInvariant()});$binaryHash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
$configPath=Join-Path $buildRoot 'breach.cfg'
$configHash=if(Test-Path -LiteralPath $configPath){(Get-FileHash -LiteralPath $configPath -Algorithm SHA256).Hash}else{'DEFAULTS: no breach.cfg'}
$viewmodelConfig=if(Test-Path -LiteralPath $configPath){@(Get-Content -LiteralPath $configPath|Where-Object {$_ -match '^\s*viewmodel_'})}else{@()}
$manifest=Join-Path $buildRoot "$prefix-captures.json"
if(Test-Path -LiteralPath $manifest){
    function Expand-CaptureRecords($records) {
        foreach($record in $records) {
            if($record.PSObject.Properties['Name']){$record}
            elseif($record.PSObject.Properties['value']){Expand-CaptureRecords $record.value}
            else{throw 'Stored capture manifest contains an invalid record.'}
        }
    }
    # Windows PowerShell can decorate an array emitted as one pipeline object
    # with value/Count when a later invocation appends to the same manifest.
    $loaded=ConvertFrom-Json -InputObject ([IO.File]::ReadAllText($manifest))
    $results=@(Expand-CaptureRecords $loaded)
}
try {
    foreach($name in $requested) {
        if((Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash -ne $binaryHash){throw 'Engine changed during capture; use a separate label and recapture.'}
        $caseAssets=Get-GraphicsAssetHashes $buildRoot
        $configHash=if(Test-Path -LiteralPath $configPath){(Get-FileHash -LiteralPath $configPath -Algorithm SHA256).Hash}else{'DEFAULTS: no breach.cfg'}
        $viewmodelConfig=if(Test-Path -LiteralPath $configPath){@(Get-Content -LiteralPath $configPath|Where-Object {$_ -match '^\s*viewmodel_'})}else{@()}
        $case=$cases[$name];$shot="$prefix-$name.bmp";$log=Join-Path $buildRoot 'mw4.log'
        if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
        $settings="MW4_RES=$($case.Resolution);MW4_VMDBG=$(if($case.Fire){'pull'}else{'nofire'});MW4_ADS=$($case.Ads)"
        if($case.Reload -ge 0){$settings+=";MW4_RELOADT=$($case.Reload)"}
        if($case.Probe){$settings+=";MW4_PVP_PROBE=$($case.Probe)"}
        if($ExtraEnvironment){$settings+=';'+$ExtraEnvironment}
        if($case.Preview){$settings+=";MW4_ARMORY_PREVIEW=$($case.Weapon);MW4_ARMORY_PREVIEW_VARIANT=$($case.Variant)"}
        if($case.World){$settings+=";MW4_FACEWEAPON=$($case.Weapon);MW4_FACEDIST=$($WorldDistance.ToString([Globalization.CultureInfo]::InvariantCulture));MW4_FACEYAW=1.2;MW4_FACEPOSE=$($case.WorldPose);MW4_VMHIDE=gun,left,right,sleeve"}
        $weapon=[int]$case.Weapon;$operator=if($weapon -ge 10 -and $weapon -le 13){$weapon-10}else{0}
        $modeArgs=if($case.Probe){'--mode 1 --map 20'}elseif($weapon -ge 14 -and $weapon -le 19){if($weapon -ge 17){'--mode 1 --pvp-mode 7 --map 24 --team red'}else{'--mode 1 --pvp-mode 7 --map 24 --team blue'}}else{"--mode 2 --map $Map"}
        if($case.World){$modeArgs="--mode 0 --map $Map"}
        $staticFlag=if($case.Fire){''}else{'--static'}
        $frames=if($case.Frames){$case.Frames}elseif($case.Fire){$FireFrames}else{$PoseFrames}
        $renderWeapon=if($case.World){4}else{$weapon}
        $worldArgs=if($case.World){'--face 0'}else{''}
        $arguments="--demo $staticFlag --noai $modeArgs --weapon $renderWeapon --operator $operator --quality $Quality --scale 1 --frames $frames --shot $shot --mute $worldArgs"
        $started=Get-Date;Write-Output "Capturing $Phase/$name on a private desktop"
        $exitCode=[BreachWeaponCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$settings)
        $resultLog=Join-Path $buildRoot "$prefix-$name.log"
        if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
        $shotPath=Join-Path $buildRoot $shot
        if($exitCode -ne 0){throw "$Phase/$name failed with native exit $exitCode"}
        if(($caseAssets|ConvertTo-Json -Compress) -ne ((Get-GraphicsAssetHashes $buildRoot)|ConvertTo-Json -Compress)){throw "Graphics assets changed during $name; recapture from a stable runtime."}
        if(!(Test-Path -LiteralPath $shotPath) -or (Get-Item -LiteralPath $shotPath).LastWriteTime -lt $started){throw "No fresh screenshot for $Phase/$name"}
        $saved=@((Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "Screenshot saved: $shot").Line)
        if(!$saved.Count){throw "Native renderer did not save $Phase/$name"}
        if($case.Preview){if(!(Select-String -LiteralPath $resultLog -SimpleMatch "[arsenal-preview] rendered=$weapon variant=$($case.Variant) checks=pass")){throw "Native preview fixture did not render weapon $weapon and pass live GL checks"}}
        elseif($case.World){if(!(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "[arsenal-world] weapon=$weapon actors=3 pose=$($case.WorldPose)") -or !(Select-String -LiteralPath $resultLog -SimpleMatch "[arsenal-world] rendered=$weapon actors=3") -or !(Select-String -LiteralPath $resultLog -SimpleMatch "[arsenal-world] pose-verified=3 flags=$($case.WorldPose)")){throw "Native world fixture did not retain weapon $weapon and its requested pose through rendering"}}
        elseif($weapon -ge 21 -and !(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "[weapon-capture] rendered=$weapon ")){throw "Native fixture did not render weapon $weapon for $Phase/$name"}
        if($case.Reload -ge 0){
            $poseProof=Select-String -LiteralPath $resultLog -Pattern '\[weapon-capture\] reload=1 frozen=1 phase=[1-9][0-9]* fraction=([0-9.]+)'
            if(!$poseProof -or [math]::Abs([double]::Parse($poseProof.Matches[0].Groups[1].Value,[Globalization.CultureInfo]::InvariantCulture)-$case.Reload) -gt .002){throw "Native reload did not retain its requested fraction for $name"}
        }
        if($weapon -ge 21 -and $case.Fire -and !(Select-String -LiteralPath $resultLog -Pattern "\[weapon-capture\] rendered=$weapon shots=[1-9][0-9]* ")){throw "Native fixture did not fire weapon $weapon for $Phase/$name"}
        if($RequirePbr -and (!(Select-String -LiteralPath $resultLog -SimpleMatch '[weapon-pbr] shader=physical') -or @(Select-String -LiteralPath $resultLog -Pattern '^\[weapon-pbr\] finish=').Count -lt 4)){throw "Physical weapon shader/finishes were not active for $name"}
        if($RequirePbr -and (Select-String -LiteralPath $resultLog -SimpleMatch '[frame-ubo] individual uniform fallback selected')){throw "Weapon shader caused a shared-frame fallback in $name; inspect the native compile diagnostics."}
        if($RequirePbr -and $case.World -and (Select-String -LiteralPath $resultLog -SimpleMatch '[weapon-pbr] world shader fallback')){throw "Physical world weapon shader was unavailable for $name"}
        if($case.Probe -and !(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "[antiair-probe] mode=$($case.Probe) capture=1")){throw "Native probe did not reach $($case.Probe)"}
        $results=@($results|Where-Object {$_.Name -ne $name})+@{Phase=$Phase;Name=$name;Weapon=$weapon;ADS=$case.Ads;Reload=$case.Reload;Resolution=$case.Resolution;Quality=$Quality;ExitCode=$exitCode;Screenshot=$shotPath;Log=$resultLog;Arguments=$arguments;Settings=$settings;Saved=$saved;EngineSHA256=$binaryHash;Assets=$caseAssets;ConfigSHA256=$configHash;ViewmodelConfig=$viewmodelConfig;Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2)}
        $results|ConvertTo-Json -Depth 5|Set-Content -LiteralPath $manifest -Encoding UTF8
        Write-Output "$Phase/$name captured: $shotPath"
    }
} finally {[BreachWeaponCapture]::Close($desktop);$runtimeLock.Dispose()}
