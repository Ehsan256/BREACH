if(-not ('BreachGraphicsCapture' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

public static class BreachGraphicsCapture {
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
        return Run(desktopName,executable,args,directory,settings,120000);
    }
    public static int Run(string desktopName,string executable,string args,string directory,string settings,int timeoutMilliseconds) {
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
                if(elapsed.ElapsedMilliseconds>=timeoutMilliseconds) {
                    TerminateProcess(pi.process,124);WaitForSingleObject(pi.process,1000);
                    throw new TimeoutException("Native graphics run exceeded its "+timeoutMilliseconds+" ms limit");
                }
            }
            uint code;if(!GetExitCodeProcess(pi.process,out code))throw new Win32Exception(Marshal.GetLastWin32Error());
            return unchecked((int)code);
        } finally {CloseHandle(pi.process);}
    }
}
'@
}

# The engine forward vector is (-sin(yaw)*cos(pitch), sin(pitch), -cos(yaw)*cos(pitch)).
function Get-GraphicsAim([double[]]$Eye,[double[]]$Focus) {
    $dx=$Focus[0]-$Eye[0]; $dy=$Focus[1]-$Eye[1]; $dz=$Focus[2]-$Eye[2]
    $distance=[math]::Sqrt($dx*$dx+$dy*$dy+$dz*$dz)
    if($distance -le 0){throw 'Camera eye and focus must differ.'}
    $yaw=[math]::Atan2(-$dx,-$dz)
    # Double bounds select the floating-point overload; integer bounds round the pitch to zero.
    $pitch=[math]::Asin([math]::Max(-1.0,[math]::Min(1.0,$dy/$distance)))
    return [string]::Format([Globalization.CultureInfo]::InvariantCulture,'{0:F6},{1:F6}',$yaw,$pitch)
}

# External shader/material edits do not change the engine DLL hash. Record them
# alongside it, resolving loose assets in the same order as the runtime loader.
function Get-GraphicsAssetHashes([string]$BuildRoot) {
    $hashes=[ordered]@{}
    $roots=@((Join-Path $BuildRoot 'assets'),(Join-Path $BuildRoot '../assets'),(Join-Path $PSScriptRoot '../assets'))
    foreach($relative in @('shaders/screen_ao.glsl','shaders/ssao.frag.glsl','shaders/ssao_blur.frag.glsl')) {
        $hashes[$relative]='absent/disabled'
        foreach($root in $roots) {
            $path=Join-Path $root $relative
            if(Test-Path -LiteralPath $path -PathType Leaf){$hashes[$relative]=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash;break}
        }
    }
    foreach($relative in @('shaders/frame_constants.glsl','shaders/scene.frag.glsl','shaders/sky.frag.glsl','shaders/terrain.vert.glsl','shaders/terrain.frag.glsl','shaders/surface_sampling.glsl','shaders/rock.frag.glsl','shaders/local_lights.glsl','shaders/water.vert.glsl','shaders/water.frag.glsl','shaders/weather_dust.vert.glsl','shaders/weather_dust.frag.glsl','shaders/pbr.glsl','shaders/brdf.glsl','shaders/weapon.frag.glsl','weapons/materials/sources.json','shaders/shadow.glsl','shaders/ibl.glsl','shaders/fog.glsl','shaders/foliage.vert.glsl','shaders/foliage.frag.glsl','shaders/foliage_shadow.frag.glsl','shaders/foliage_alpha.glsl','shaders/foliage_brdf.glsl','shaders/foliage_shadow_filter.glsl','pbr/sources.json','foliage/sources.json','models/manifest.json')) {
        $hashes[$relative]='absent/embedded'
        foreach($root in $roots) {
            $path=Join-Path $root $relative
            if(Test-Path -LiteralPath $path -PathType Leaf){$hashes[$relative]=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash;break}
        }
    }
    # Main's optional local import changes the AK without changing the DLL.
    foreach($relative in @('weapons/cs16_ak47/pack.bin','weapons/cs16_ak47/atlas.png','weapons/cs16_ak47/provenance.json')) {
        $hashes[$relative]='absent/embedded'
        foreach($root in $roots) {
            $path=Join-Path $root $relative
            if(Test-Path -LiteralPath $path -PathType Leaf){$hashes[$relative]=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash;break}
        }
    }
    return $hashes
}
