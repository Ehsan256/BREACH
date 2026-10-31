using System;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;

namespace Breach.EditorTools
{
    [InitializeOnLoad]
    public static class RuntimeSmokeCheck
    {
        const string Active = "Breach.RuntimeSmoke.Active";
        const string Failure = "Breach.RuntimeSmoke.Failure";
        static double deadline;
        static int captureFrame = -1;
        static int stage;
        static RuntimeSmokeCheck()
        {
            if (SessionState.GetBool(Active, false)) Subscribe();
        }
        public static void Run()
        {
            SessionState.SetBool(Active, true);
            SessionState.SetString(Failure, "");
            EditorSceneManager.OpenScene("Assets/Breach/Scenes/Maps/street.unity");
            Subscribe();
            EditorApplication.EnterPlaymode();
        }
        static void Subscribe()
        {
            deadline = EditorApplication.timeSinceStartup + 45;
            EditorApplication.playModeStateChanged -= OnState;
            EditorApplication.playModeStateChanged += OnState;
            Application.logMessageReceived -= OnLog;
            Application.logMessageReceived += OnLog;
            EditorApplication.update -= Check;
            EditorApplication.update += Check;
        }
        static void OnLog(string message, string stack, LogType type)
        {
            // Unity 6000.3 can throw while initializing its editor search index in
            // batch mode. That editor-only stack is unrelated to runtime startup.
            if (stack.Contains("UnityEditor.Search.SearchDatabase")) return;
            if (type == LogType.Error || type == LogType.Exception)
                SessionState.SetString(Failure, message);
        }
        static void Check()
        {
            if (EditorApplication.timeSinceStartup > deadline) { Finish(false, "play mode timed out"); return; }
            if (!EditorApplication.isPlaying || Time.frameCount < 8) return;
            try
            {
                string failure = SessionState.GetString(Failure, "");
                if (failure.Length > 0) throw new Exception(failure);
                if (Camera.main == null) throw new Exception("native camera was not created");
                var client=UnityEngine.Object.FindFirstObjectByType<NativeWalkthrough>();
                var gameUI=client.GetComponent<NativeGameUI>();
                if(gameUI==null)throw new Exception("Unity game interface missing");
                if(stage==0)
                {
                    var position = Camera.main.transform.position;
                    if(Vector3.Distance(position,new Vector3(0,1.7f,-25))>.2f)throw new Exception("native camera spawn mismatch: "+position);
                    if(NativeWalkthrough.breach_preview_create(0)!=0)throw new Exception("walkthrough does not own native session");
                    var weaponView=Camera.main.GetComponent<NativeWeaponPresenter>();
                    if(weaponView==null||weaponView.Equipped!=0||weaponView.State.magazine<=0)throw new Exception("native weapon missing");
                    gameUI.Resume();captureFrame=Time.frameCount;stage=1;return;
                }
                if(Time.frameCount<captureFrame+5)return;
                Canvas.ForceUpdateCanvases();
                System.IO.Directory.CreateDirectory("Shots");
                if(stage==1)
                {
                    CaptureCameraStack(Camera.main,"street-first-person");
                    var canvas=client.GetComponentInChildren<Canvas>();
                    Debug.Log("BREACH UI canvas: "+canvas.GetComponent<RectTransform>().rect+" camera "+canvas.worldCamera.pixelRect+" active "+canvas.isActiveAndEnabled);
                    if(NativePresentation.breach_game_configure(0,1,0)!=1)throw new Exception("survival start failed");
                    var input=new NativeWalkthrough.InputFrame();NativeWalkthrough.Snapshot snapshot=default;
                    for(int i=0;i<360;i++)if(NativeWalkthrough.breach_preview_step(1f/120,ref input,out snapshot)!=1)throw new Exception("survival step failed");
                    client.SendMessage("Apply",snapshot);
                    if(client.Frame.enemies<=0)throw new Exception("survival enemies did not spawn");
                    var actors=GameObject.Find("Native Actors").GetComponent<NativeSceneRenderer>();
                    var hands=GameObject.Find("Native Hands").GetComponent<NativeSceneRenderer>();
                    if(actors.DrawCount<=0||hands.DrawCount!=4)throw new Exception("actor/hand rendering missing");
                    Debug.Log("BREACH survival render: "+actors.DrawCount+" actor submissions, "+hands.DrawCount+" hand/sleeve submissions");
                    stage=2;captureFrame=Time.frameCount;return;
                }
                if(stage==2)
                {
                    CaptureCameraStack(Camera.main,"street-survival");client.Pause(true);stage=3;captureFrame=Time.frameCount;return;
                }
                CaptureCameraStack(Camera.main,"street-session-menu");
                EditorApplication.update -= Check;
                EditorApplication.ExitPlaymode();
            }
            catch (Exception e) { Finish(false, e.Message); }
        }
        static void CaptureCameraStack(Camera camera,string name)
        {
            var rt = new RenderTexture(1600,900,24,RenderTextureFormat.ARGB32);
            var image = new Texture2D(1600,900,TextureFormat.RGB24,false);
            var previous = RenderTexture.active;
            var previousTarget=camera.targetTexture;
            camera.targetTexture=rt;
            foreach(var overlay in camera.GetUniversalAdditionalCameraData().cameraStack)overlay.targetTexture=rt;
            UnityEngine.Object.FindFirstObjectByType<NativeGameUI>().Layout(1600f/900);
            Canvas.ForceUpdateCanvases();
            foreach(var overlay in camera.GetUniversalAdditionalCameraData().cameraStack)ScriptableRenderContext.EmitGeometryForCamera(overlay);
            ScriptableRenderContext.EmitGeometryForCamera(camera);
            try
            {
                RenderPipeline.SubmitRenderRequest(camera, new RenderPipeline.StandardRequest { destination = rt });
                RenderTexture.active = rt;
                image.ReadPixels(new Rect(0,0,1600,900),0,0); image.Apply();
                System.IO.File.WriteAllBytes("Shots/"+name+".png",image.EncodeToPNG());
            }
            finally
            {
                camera.targetTexture=previousTarget;
                foreach(var overlay in camera.GetUniversalAdditionalCameraData().cameraStack)overlay.targetTexture=null;
                RenderTexture.active = previous; rt.Release();
                UnityEngine.Object.DestroyImmediate(rt); UnityEngine.Object.DestroyImmediate(image);
            }
        }
        static void OnState(PlayModeStateChange state)
        {
            if (state != PlayModeStateChange.EnteredEditMode) return;
            try
            {
                if (NativeWalkthrough.breach_preview_create(0) != 1)
                    throw new Exception("native session leaked after leaving Play Mode");
                NativeWalkthrough.breach_preview_destroy();
                Finish(true, "runtime camera, native spawn, native weapon/ammo presentation, active session, Play Mode teardown");
            }
            catch (Exception e) { Finish(false, e.Message); }
        }
        static void Finish(bool success, string message)
        {
            SessionState.SetBool(Active, false);
            EditorApplication.update -= Check;
            EditorApplication.playModeStateChanged -= OnState;
            Application.logMessageReceived -= OnLog;
            if (success) Debug.Log("BREACH runtime smoke PASS: " + message);
            else Debug.LogError("BREACH runtime smoke FAIL: " + message);
            EditorApplication.Exit(success ? 0 : 1);
        }
    }
}
