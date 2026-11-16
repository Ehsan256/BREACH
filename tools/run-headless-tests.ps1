[CmdletBinding(DefaultParameterSetName='Suites')]
param(
    [string]$Build=(Join-Path $PSScriptRoot '../build_perf_review'),
    [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$Label='tests',
    [Parameter(ParameterSetName='Suites')][string[]]$Suites=@('alltests'),
    [Parameter(Mandatory=$true,ParameterSetName='Command')][string]$Arguments,
    [Parameter(ParameterSetName='Suites')][string]$ExtraArguments='',
    [Alias('ExtraEnvironment')][hashtable]$Environment=@{},
    [ValidateRange(10,3600)][int]$TimeoutSeconds=900,
    [ValidateSet('Normal','AboveNormal')][string]$Priority='Normal'
)
# Default to the isolated review build, never the user's playable build/config.
# --alltests includes collision checks; standalone --coltest opens a graphical
# fixture and is deliberately excluded here. No screenshots or input injection.
$ErrorActionPreference='Stop'
# A misspelled suite otherwise starts the ordinary game and waits until timeout.
# Derive the accepted names from native early-return dispatch, before initApp.
$dispatchSource=[IO.File]::ReadAllText((Join-Path $PSScriptRoot '../src/game_setup.cpp'))
$dispatchStart=$dispatchSource.IndexOf('int Game::run(')
$dispatchEnd=$dispatchSource.IndexOf('if (!initApp(inst, cmdline))',$dispatchStart)
if($dispatchStart -lt 0 -or $dispatchEnd -lt 0){throw 'Native headless dispatch could not be identified.'}
$dispatchSource=$dispatchSource.Substring($dispatchStart,$dispatchEnd-$dispatchStart)
$nativeSuites=@([regex]::Matches($dispatchSource,'strstr\(cmdline,\s*"--([a-zA-Z0-9-]+)"')|ForEach-Object {$_.Groups[1].Value}|Select-Object -Unique)
$resolved=(Resolve-Path -LiteralPath $Build).Path
$buildRoot=if(Test-Path -LiteralPath $resolved -PathType Container){$resolved}else{Split-Path -Parent $resolved}
$executable=Join-Path $buildRoot 'Breach.exe'
$engine=Join-Path $buildRoot 'mw4_engine.dll'
if(!(Test-Path -LiteralPath $executable) -or !(Test-Path -LiteralPath $engine)){throw 'Build must contain Breach.exe and mw4_engine.dll.'}
$playBuild=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../build'))
if($buildRoot.TrimEnd([char]92) -eq $playBuild.TrimEnd([char]92)){throw 'Use an isolated review build folder so the normal player configuration and log stay untouched.'}
$cases=@()
if($PSCmdlet.ParameterSetName -eq 'Command'){
    if([string]::IsNullOrWhiteSpace($Arguments)){throw 'Arguments must select a native headless test or benchmark.'}
    $cases+=@{Name='command';Arguments="$Arguments --mute"}
}else{
    if(!$Suites.Count){throw 'Select at least one suite.'}
    foreach($suite in $Suites){
        if($suite -notmatch '^[a-zA-Z0-9-]+$'){throw "Invalid suite name: $suite"}
        if($suite -notin $nativeSuites){throw "Unknown native headless suite: $suite. Check Game::run dispatch in src/game_setup.cpp."}
        $cases+=@{Name=$suite;Arguments="--$suite --mute $ExtraArguments"}
    }
}
foreach($case in $cases){if($case.Arguments -match '(?i)--(?:shot|coltest|demo|menu)(?:\s|$)'){throw 'Graphical fixture flags are not allowed in the headless runner; use --alltests for collision checks.'}}
$settings=''
foreach($key in $Environment.Keys){
    $value=[string]$Environment[$key]
    if($key -notmatch '^MW4_[A-Z0-9_]+$' -or $value.Contains(';') -or $value.Contains([char]0)){throw "Invalid test environment key/value: $key"}
    $settings+="$key=$value;"
}
$binaryHash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
$configPath=Join-Path $buildRoot 'breach.cfg'
$configBefore=if(Test-Path -LiteralPath $configPath){[IO.File]::ReadAllText($configPath)}else{$null}
$manifest=Join-Path $buildRoot "headless-$Label.json"
$record=[ordered]@{EngineSHA256=$binaryHash;Executable=$executable;Environment=$settings;Priority=$Priority;ConfigBefore=$configBefore;Results=@()}

# The desktop is never activated. The helper cannot switch desktops, raise
# windows, or inject keyboard/mouse input. Only processes it owns can time out.
if(-not ('BreachHeadlessTest' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

public static class BreachHeadlessTest {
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
    public static int Run(string desktopName,string executable,string args,string directory,string settings,int timeoutSeconds,bool aboveNormal) {
        STARTUPINFO si=new STARTUPINFO();si.cb=Marshal.SizeOf(typeof(STARTUPINFO));si.desktop="winsta0\\"+desktopName;si.flags=1;si.show=0;
        PROCESS_INFORMATION pi;IntPtr environment=EnvironmentBlock(settings);
        bool started=false;
        try {started=CreateProcess(executable,new StringBuilder("\""+executable+"\" "+args),IntPtr.Zero,IntPtr.Zero,false,0x08000400u|(aboveNormal?0x8000u:0u),environment,directory,ref si,out pi);}
        finally {Marshal.FreeHGlobal(environment);}
        if(!started)throw new Win32Exception(Marshal.GetLastWin32Error(),"Private test launch failed");
        CloseHandle(pi.thread);
        try {
            var elapsed=Stopwatch.StartNew();
            while(true) {
                uint state=WaitForSingleObject(pi.process,100);
                if(state==0)break;
                if(state!=258)throw new Win32Exception(Marshal.GetLastWin32Error(),"Native process wait failed");
                if(elapsed.ElapsedMilliseconds>=timeoutSeconds*1000L) {
                    TerminateProcess(pi.process,124);WaitForSingleObject(pi.process,1000);
                    throw new TimeoutException("Native test exceeded its configured time limit");
                }
            }
            uint code;if(!GetExitCodeProcess(pi.process,out code))throw new Win32Exception(Marshal.GetLastWin32Error());
            return unchecked((int)code);
        } finally {CloseHandle(pi.process);}
    }
}
'@
}

$desktopName='BreachHeadless_'+[guid]::NewGuid().ToString('N')
$runtimeLock=[IO.File]::Open((Join-Path $buildRoot '.qa.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$desktop=[BreachHeadlessTest]::Open($desktopName)
$bad=0
try{
    foreach($case in $cases){
        $log=Join-Path $buildRoot 'mw4.log'
        $saved=Join-Path $buildRoot ("headless-$Label-"+$case.Name+'.log')
        if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
        if(Test-Path -LiteralPath $saved){Clear-Content -LiteralPath $saved}
        $started=[DateTime]::UtcNow;$exitCode=$null;$failure=$null;$timedOut=$false
        Write-Output ("Running "+$case.Arguments+" on a private inactive desktop")
        try{$exitCode=[BreachHeadlessTest]::Run($desktopName,$executable,$case.Arguments,$buildRoot,$settings,$TimeoutSeconds,$Priority -eq 'AboveNormal')}
        catch{$failure=$_.Exception.Message;$timedOut=$_.Exception.ToString().Contains('TimeoutException')}
        finally{if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $saved -Force}}
        # Provider-decorated Get-Content strings recursively serialize filesystem
        # metadata inside failure/performance arrays. Plain CLR strings keep the
        # report bounded even for the long alltests log.
        $lines=if(Test-Path -LiteralPath $saved){@([IO.File]::ReadAllLines($saved))}else{@()}
        $passes=@($lines|Where-Object {$_ -cmatch '\] PASS(?:\s|$)'}).Count
        $failures=@($lines|Where-Object {$_ -cmatch '\] FAIL(?:\s|$)|\[alltests\].*FAILED'})
        $success=$exitCode -eq 0 -and !$failure -and $lines.Count -gt 0 -and $failures.Count -eq 0
        if($case.Arguments -match '--alltests(?:\s|$)'){$success=$success -and @($lines|Where-Object {$_ -match '\[alltests\].*ALL PASSED'}).Count -eq 1}
        $result=[ordered]@{
            Suite=$case.Name;Arguments=$case.Arguments;StartedUtc=$started.ToString('o')
            ElapsedSeconds=[Math]::Round(([DateTime]::UtcNow-$started).TotalSeconds,2)
            ExitCode=$exitCode;TimedOut=$timedOut;Success=$success;Failure=$failure
            Pass=$passes;Fail=$failures.Count;FailureLines=$failures;Log=$saved
            CpuPerfLines=@($lines|Where-Object {$_ -match '^cpu-perf:|^pvp-cpu|^\[pvp-cpu|^\[pvpperf\] RESULT'})
        }
        $record.Results+=@($result)
        $record|ConvertTo-Json -Depth 7|Set-Content -LiteralPath $manifest -Encoding UTF8
        Write-Output ("{0}: exit={1}, PASS={2}, FAIL={3}, {4}s" -f $case.Name,$exitCode,$passes,$failures.Count,$result.ElapsedSeconds)
        foreach($line in $failures){Write-Output $line}
        if(!$success){$bad++}
    }
}finally{[BreachHeadlessTest]::Close($desktop);$runtimeLock.Dispose()}
Write-Output "Headless test manifest: $manifest"
if($bad){throw "$bad native test invocation(s) failed; see $manifest"}
