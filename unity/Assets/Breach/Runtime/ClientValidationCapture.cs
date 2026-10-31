#if DEVELOPMENT_BUILD || UNITY_EDITOR
using System;
using System.Collections;
using System.IO;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;

namespace Breach
{
 // Explicit development-player check of the complete offscreen camera stack, including uGUI.
 public sealed class ClientValidationCapture:MonoBehaviour
 {
  string failure;
  [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
  static void Install()
  {
   if(Array.IndexOf(Environment.GetCommandLineArgs(),"--capture-client")>=0)
    new GameObject("Client validation capture").AddComponent<ClientValidationCapture>();
  }
  void OnEnable(){Application.logMessageReceived+=Log;}
  void OnDisable(){Application.logMessageReceived-=Log;}
  void Log(string message,string stack,LogType type){if(type==LogType.Exception||type==LogType.Error)failure=message;}
  void Capture(string path)
  {
   var camera=Camera.main;if(camera==null){failure="Camera missing";return;}
   var rt=new RenderTexture(1600,900,24,RenderTextureFormat.ARGB32);var image=new Texture2D(1600,900,TextureFormat.RGB24,false);
   var previous=RenderTexture.active;var target=camera.targetTexture;
   try
   {
    camera.targetTexture=rt;
    foreach(var overlay in camera.GetUniversalAdditionalCameraData().cameraStack)overlay.targetTexture=rt;
    FindFirstObjectByType<NativeGameUI>().Layout(1600f/900);
    Canvas.ForceUpdateCanvases();
    foreach(var overlay in camera.GetUniversalAdditionalCameraData().cameraStack)ScriptableRenderContext.EmitGeometryForCamera(overlay);
    ScriptableRenderContext.EmitGeometryForCamera(camera);
    RenderPipeline.SubmitRenderRequest(camera,new RenderPipeline.StandardRequest{destination=rt});RenderTexture.active=rt;
    image.ReadPixels(new Rect(0,0,1600,900),0,0);image.Apply();File.WriteAllBytes(path,image.EncodeToPNG());
    var pixels=image.GetPixels32();int lit=0;for(int i=0;i<pixels.Length;i+=64)if(pixels[i].r+pixels[i].g+pixels[i].b>60)lit++;
    if(lit<100)failure="Empty/black camera-stack image";
   }
   finally{foreach(var overlay in camera.GetUniversalAdditionalCameraData().cameraStack)overlay.targetTexture=null;camera.targetTexture=target;RenderTexture.active=previous;rt.Release();Destroy(rt);Destroy(image);}
  }
  IEnumerator Start()
  {
   yield return new WaitForSecondsRealtime(2);
   var client=FindFirstObjectByType<NativeWalkthrough>();
   if(client==null||client.Weapons==null||!client.Paused)failure="Client did not start with session menu";
   if(client!=null)yield return MenuInteractionCheck.Run(client,message=>failure=message);
   string path=Path.Combine(Application.dataPath,"..","client-session.png");
   Capture(path);
   yield return new WaitForSecondsRealtime(1);
   if(client!=null)
   {
    client.Pause(false);
    yield return new WaitForSecondsRealtime(1);
    Capture(Path.Combine(Application.dataPath,"..","client-game.png"));
    yield return new WaitForSecondsRealtime(1);
   }
   if(!File.Exists(path))failure="Player screenshot was not saved";
   if(failure!=null)Debug.LogError("BREACH player check FAIL: "+failure);
   else Debug.Log("BREACH player check PASS: native session, menu, HUD and nonempty camera-stack captures");
   Application.Quit(failure==null?0:1);
  }
 }
}
#endif
