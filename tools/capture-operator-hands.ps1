param([Parameter(Mandatory=$true)][string]$Build,[string[]]$Only=@(),
      [double[]]$ReloadSteps=@(),[int[]]$SweepWeapons=@(8),
      [ValidateRange(0,4)][int]$SweepSkin=2,
      [ValidateSet('empty','tactical','both')][string]$Sweep='both',
      [switch]$Motion,[switch]$ArmReview,
      [ValidateRange(1,6)][int]$MotionStride=2,
      [ValidateRange(15,240)][int]$CaptureFps=60,
      [ValidatePattern('^[A-Za-z0-9_-]*$')][string]$Label='')
$ErrorActionPreference='Stop'
$buildRoot=(Resolve-Path -LiteralPath $Build).Path
$executable=Join-Path $buildRoot 'Breach.exe'
$engine=Join-Path $buildRoot 'mw4_engine.dll'
if(!(Test-Path -LiteralPath $executable) -or !(Test-Path -LiteralPath $engine)){throw 'Build is incomplete.'}
if(!$Label){$Label=(Get-Date).ToUniversalTime().ToString('yyyyMMdd-HHmmss-fff')}
$relativeOutput="operator-hands-captures/$Label"
$outputRoot=Join-Path $buildRoot $relativeOutput
if(Test-Path -LiteralPath $outputRoot){throw "Capture output already exists; choose a new Label to preserve prior evidence: $outputRoot"}
New-Item -ItemType Directory -Path $outputRoot | Out-Null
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

# Every registry weapon is rendered with the new operator hands. Frozen
# reload/run poses supplement the normal-input and continuous-pose native tests.
$cases=[ordered]@{}
for($weapon=0;$weapon -lt 27;$weapon++){
    $prefix=('w{0:D2}' -f $weapon)
    $cases["$prefix-idle"]=@{Weapon=$weapon;Skin=($weapon%5);Scene='idle';VM='nofire'}
    $cases["$prefix-run"]=@{Weapon=$weapon;Skin=($weapon%5);Scene='run';VM='nofire,sprint'}
    if($weapon -ne 4){
        $cases["$prefix-ads"]=@{Weapon=$weapon;Skin=($weapon%5);Scene='ads';VM='nofire'}
        $cases["$prefix-reload"]=@{Weapon=$weapon;Skin=($weapon%5);Scene='reload';VM='nofire';Reload=.52}
    }
}
foreach($weapon in @(0,1,2,3,5,6,8,9,11,14,17,20,24,25)){
    $prefix=('w{0:D2}' -f $weapon)
    $cases["$prefix-seat"]=@{Weapon=$weapon;Skin=($weapon%5);Scene='reload-seat';VM='nofire';Reload=.69}
}
foreach($weapon in @(0,8,9)){
    $prefix=('w{0:D2}' -f $weapon)
    $cases["$prefix-inspect"]=@{Weapon=$weapon;Skin=($weapon%5);Scene='inspect';VM='nofire,inspect:0.32'}
}
$skins=@('ghost','price','soap','farah','default')
for($skin=0;$skin -lt 5;$skin++){
    $name=$skins[$skin]
    $cases["$name-idle"]=@{Weapon=8;Skin=$skin;Scene='idle';VM='nofire'}
    $cases["$name-reload"]=@{Weapon=8;Skin=$skin;Scene='reload';VM='nofire';Reload=.52}
    $cases["$name-reload-early"]=@{Weapon=8;Skin=$skin;Scene='reload-early';VM='nofire';Reload=.28}
    $cases["$name-reload-seat"]=@{Weapon=8;Skin=$skin;Scene='reload-seat';VM='nofire';Reload=.69}
    $cases["$name-reload-action"]=@{Weapon=8;Skin=$skin;Scene='reload-action';VM='nofire';Reload=.88}
    $cases["$name-ads"]=@{Weapon=8;Skin=$skin;Scene='ads';VM='nofire'}
    $cases["$name-run"]=@{Weapon=8;Skin=$skin;Scene='run';VM='nofire,sprint'}
    $cases["$name-inspect"]=@{Weapon=8;Skin=$skin;Scene='inspect';VM='nofire,inspect:0.32'}
    $cases["$name-knife"]=@{Weapon=0;Skin=$skin;Scene='knife';VM='nofire,knife:0.55'}
    $cases["$name-throw"]=@{Weapon=0;Skin=$skin;Scene='throw';VM='nofire,throw:0.38'}
}
$cases['anti-air']=@{Weapon=0;Scene='aa-lock';VM='nofire';PvpProbe='aa-lock'}
$cases['cache']=@{Weapon=0;Skin=0;Scene='cache';VM='nofire'}
$cases['m4-catch']=@{Weapon=0;Skin=1;Scene='reload-catch';VM='nofire';Reload=.77}
$cases['deagle-catch']=@{Weapon=9;Skin=3;Scene='reload-catch';VM='nofire';Reload=.78}
if($ReloadSteps.Count -or $Motion) {
    $cases=[ordered]@{}
    foreach($weapon in $SweepWeapons) {
        if($weapon -lt 0 -or $weapon -gt 26 -or $weapon -eq 4){throw 'Reload sweeps require an existing firearm.'}
        foreach($kind in @('empty','tactical')) {
            if($Sweep -ne 'both' -and $Sweep -ne $kind){continue}
            if($Motion) {
                $name=('motion-w{0:D2}-s{1}-{2}' -f $weapon,$SweepSkin,$kind)
                $cases[$name]=@{Weapon=$weapon;Skin=$SweepSkin;Scene=('motion-'+$kind);VM='nofire';Frames=420}
                continue
            }
            foreach($step in $ReloadSteps) {
                if($step -le 0 -or $step -ge 1){throw 'Reload fractions must be between zero and one.'}
                $name=('arm-w{0:D2}-s{1}-{2}-r{3:D3}' -f $weapon,$SweepSkin,$kind,[int][math]::Round($step*1000))
                $cases[$name]=@{Weapon=$weapon;Skin=$SweepSkin;Scene=$(if($kind -eq 'empty'){'reload'}else{'tactical'});VM='nofire';Reload=$step}
            }
        }
    }
}
$requested=@($Only | ForEach-Object {$_ -split ','} | Where-Object {$_})
if($ArmReview -and !$requested.Count -and !$Motion -and !$ReloadSteps.Count){
    $requested=@($cases.Keys | Where-Object {$_ -match '^(ghost|price|soap|farah|default)-(idle|ads|run|reload|reload-early|reload-seat|reload-action)$'})
}
if(!$requested.Count){$requested=@($cases.Keys)}
foreach($name in $requested){if(!$cases.Contains($name)){throw "Unknown capture: $name"}}
$desktopName='BreachOperatorHands_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachWeaponCapture]::Open($desktopName)
$binaryHash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
$results=@();$manifest=Join-Path $outputRoot 'operator-hands-captures.json'
try {
 foreach($name in $requested) {
  $case=$cases[$name];$shot="$relativeOutput/operator-hands-$name.bmp";$log=Join-Path $buildRoot 'mw4.log'
  if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
  $shotDt=(1.0/$CaptureFps).ToString('0.000000000',[Globalization.CultureInfo]::InvariantCulture)
  $settings="MW4_RES=1280x720;MW4_VMDBG=$($case.VM);MW4_SHOTDT=$shotDt;MW4_OPERATOR_HANDS_STRIDE=$MotionStride"
  if($case.PvpProbe){$settings+=";MW4_PVP_PROBE=$($case.PvpProbe)"}
  else {$settings+=";MW4_OPERATOR_HANDS_PROBE=$($case.Scene);MW4_OPERATOR_HANDS_WEAPON=$($case.Weapon);MW4_OPERATOR_HANDS_SKIN=$($case.Skin)"}
  if($case.ContainsKey('Reload')){$settings+=";MW4_RELOADT="+$case.Reload.ToString('0.000',[Globalization.CultureInfo]::InvariantCulture)}
  $frameLimit=90;if($case.ContainsKey('Frames')){$frameLimit=$case.Frames}
  $frameLimit=[math]::Ceiling($frameLimit*$CaptureFps/60)
  $arguments="--demo --static --mode 1 --pvp-mode 12 --map 0 --noai --weapon $($case.Weapon) --quality 1 --scale 1 --frames $frameLimit --shot $shot --mute"
  # The AA fixture needs registered PvP rules; Foundry Crossing is map 11.
  if($case.PvpProbe){$arguments="--demo --static --mode 2 --map 11 --noai --weapon 0 --quality 1 --scale 1 --frames 240 --shot $shot --mute"}
  $started=Get-Date;Write-Output "Capturing $name on a private inactive desktop"
  $exitCode=[BreachWeaponCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$settings)
  $resultLog=Join-Path $outputRoot "operator-hands-$name.log"
  if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
  $shotPath=Join-Path $buildRoot $shot
  if($exitCode -ne 0){throw "Capture $name failed with exit $exitCode"}
  if(!(Test-Path -LiteralPath $shotPath) -or (Get-Item -LiteralPath $shotPath).LastWriteTime -lt $started){throw "No fresh screenshot for $name"}
  $marker="[operatorhandsnative] PASS scene=$($case.Scene) weapon=$($case.Weapon) skin=$($case.Skin) "
  if($case.PvpProbe){$marker="[antiair-probe] mode=$($case.PvpProbe) capture=1 "}
  if(!(Select-String -LiteralPath $resultLog -SimpleMatch $marker)){throw "Native hand fixture failed for $name; see $resultLog"}
  if($case.PvpProbe -and !(Select-String -LiteralPath $resultLog -Pattern '\[operator-hands\] \w+: \d+ articulated vertices')){throw "Operator hand model was not loaded for $name; see $resultLog"}
  if(!(Select-String -LiteralPath $resultLog -SimpleMatch "Screenshot saved: $shot")){throw "Screenshot was not saved for $name"}
  $motionFrames=@()
  if($Motion) {
    $motionFrames=@(Get-ChildItem -LiteralPath $outputRoot -Filter ("operator-hands-$name-f*.bmp") | Where-Object {$_.LastWriteTime -ge $started} | Sort-Object Name | ForEach-Object {$_.FullName})
    $frameRecords=@(Select-String -LiteralPath $resultLog -Pattern '^\[operatorhandsmotion\] frame=')
    $minimumFrames=[math]::Max(4,[math]::Ceiling(1.05*$CaptureFps/$MotionStride))
    if($motionFrames.Count -lt $minimumFrames -or $motionFrames.Count -ne $frameRecords.Count){throw "Incomplete motion frames for $name"}
  }
  if((Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash -ne $binaryHash){throw 'Engine changed during captures'}
  $results+=@{Name=$name;Weapon=$case.Weapon;Skin=$case.Skin;Scene=$case.Scene;ExitCode=$exitCode;Screenshot=$shotPath;MotionFrames=$motionFrames;Log=$resultLog;Arguments=$arguments;Environment=$settings;EngineSHA256=$binaryHash;SimulationFPS=$CaptureFps;MotionStride=$MotionStride;Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2)}
  $results|ConvertTo-Json -Depth 5|Set-Content -LiteralPath $manifest -Encoding UTF8
  Write-Output "Saved $shotPath"
 }
} finally {[BreachWeaponCapture]::Close($desktop)}
