using System;
using System.Linq;
using System.IO;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEngine;

namespace Breach.EditorTools
{
 public static class ClientBuild
 {
  public static void ValidateAndBuild()
  {
   VehicleVisualLibrary.Prepare();AssetDatabase.SaveAssets();
   WorldVisualChecks.Run();Windows();NativeWeaponChecks.RunAndPlay();
  }
  public static void Windows()
  {
   BreachProjectSetup.ConfigureInput();
   var target=NamedBuildTarget.Standalone;
   var previous=PlayerSettings.GetScriptingBackend(target);
   try
   {
    PlayerSettings.SetScriptingBackend(target,ScriptingImplementation.Mono2x);
    var scenes=EditorBuildSettings.scenes.Where(s=>s.enabled).OrderBy(s=>s.path.EndsWith("/street.unity")?0:1).Select(s=>s.path).ToArray();
    if(scenes.Length!=23)throw new InvalidOperationException("Import all 23 maps before building");
    var report=BuildPipeline.BuildPlayer(new BuildPlayerOptions{scenes=scenes,locationPathName="../build_unity_player/BreachUnity.exe",target=BuildTarget.StandaloneWindows64,options=BuildOptions.Development});
    if(report.summary.result!=BuildResult.Succeeded)throw new InvalidOperationException("Unity Windows build failed: "+report.summary.result);
    File.Copy("ThirdPartyNotices.txt","../build_unity_player/ThirdPartyNotices.txt",true);
    string licenses="../build_unity_player/Licenses";Directory.CreateDirectory(licenses);
    foreach(string license in Directory.GetFiles("../assets/extraction/creatures/licenses"))File.Copy(license,Path.Combine(licenses,Path.GetFileName(license)),true);
    Debug.Log("BREACH Windows client build PASS: "+report.summary.totalSize+" bytes");
   }
   finally{PlayerSettings.SetScriptingBackend(target,previous);}
  }
 }
}
