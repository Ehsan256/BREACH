// Headless scene screenshot for CI/verification: renders one imported map scene from the
// player spawn looking at the map centre, writes a PNG. Not part of the game.
//
//   BREACH_SHOT_MAP=street  Unity.exe -batchmode -projectPath unity \
//     -executeMethod Breach.EditorTools.BatchShot.RenderMap -quit
using System;
using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Breach.EditorTools
{
    public static class BatchShot
    {
        public static void RenderMap()
        {
            string key = Environment.GetEnvironmentVariable("BREACH_SHOT_MAP") ?? "street";
            string scenePath = $"Assets/Breach/Scenes/Maps/{key}.unity";
            if (!File.Exists(scenePath)) { Debug.LogError($"BREACH shot: no scene {scenePath}"); EditorApplication.Exit(1); return; }
            EditorSceneManager.OpenScene(scenePath);

            var spawn = GameObject.Find("Spawns/PlayerSpawn");
            Vector3 pos = spawn ? spawn.transform.position : Vector3.zero;

            var camGo = new GameObject("ShotCam");
            var cam = camGo.AddComponent<Camera>();
            cam.transform.position = pos + Vector3.up * 1.7f;
            cam.transform.LookAt(new Vector3(0f, 1.2f, 0f));
            cam.fieldOfView = 75f;
            cam.nearClipPlane = 0.05f;
            cam.farClipPlane = 400f;

            const int w = 1280, h = 720;
            var rt = new RenderTexture(w, h, 24, RenderTextureFormat.ARGB32) { antiAliasing = 4 };
            cam.targetTexture = rt;
            cam.Render();
            RenderTexture.active = rt;
            var tex = new Texture2D(w, h, TextureFormat.RGB24, false);
            tex.ReadPixels(new Rect(0, 0, w, h), 0, 0);
            tex.Apply();
            RenderTexture.active = null;

            Directory.CreateDirectory("Shots");
            string outPath = $"Shots/{key}.png";
            File.WriteAllBytes(outPath, tex.EncodeToPNG());
            Debug.Log($"BREACH shot: {outPath} written ({key}, spawn {pos})");
        }

        public static void RenderMaterialReview()
        {
            EditorSceneManager.OpenScene("Assets/Breach/Scenes/Maps/street.unity");
            Capture("street-pbr", new Vector3(0,1.7f,-25), new Vector3(0,1.2f,0));
            Capture("street-ground-detail", new Vector3(1.1f,0.65f,-23), new Vector3(1.6f,0,-20.5f));
            Capture("street-wall-detail", new Vector3(9.5f,1.35f,10), new Vector3(11.25f,1.3f,10));
            var vehicles=GameObject.Find("AuthoredVehicles");
            if(vehicles!=null&&vehicles.transform.childCount>0)
            {
                var renderers=vehicles.transform.GetChild(0).GetComponentsInChildren<Renderer>();var bounds=renderers[0].bounds;
                foreach(var renderer in renderers)bounds.Encapsulate(renderer.bounds);
                Capture("street-authored-car",bounds.center+new Vector3(4,2.2f,-5),bounds.center);
            }
        }
        internal static void Capture(string name, Vector3 position, Vector3 target)
        {
            var go = new GameObject("ReviewCamera", typeof(Camera));
            var cam = go.GetComponent<Camera>();
            cam.transform.position = position;
            cam.transform.LookAt(target);
            cam.nearClipPlane = 0.025f;
            cam.fieldOfView = 65;
            cam.farClipPlane = 300;
            var rt = new RenderTexture(1600,900,24,RenderTextureFormat.ARGB32);
            var previous = RenderTexture.active;
            var image = new Texture2D(1600,900,TextureFormat.RGB24,false);
            try
            {
                cam.targetTexture = rt;
                cam.Render();
                RenderTexture.active = rt;
                image.ReadPixels(new Rect(0,0,1600,900),0,0);
                image.Apply();
                Directory.CreateDirectory("Shots");
                File.WriteAllBytes("Shots/" + name + ".png", image.EncodeToPNG());
                Debug.Log("BREACH material review: Shots/" + name + ".png");
            }
            finally
            {
                RenderTexture.active = previous;
                cam.targetTexture = null;
                rt.Release();
                UnityEngine.Object.DestroyImmediate(rt);
                UnityEngine.Object.DestroyImmediate(image);
                UnityEngine.Object.DestroyImmediate(go);
            }
        }

        // Dump every renderer's material + shader support in a scene, for pipeline debugging.
        public static void AuditMaterials()
        {
            string key = Environment.GetEnvironmentVariable("BREACH_SHOT_MAP") ?? "street";
            EditorSceneManager.OpenScene($"Assets/Breach/Scenes/Maps/{key}.unity");
            var seen = new System.Collections.Generic.HashSet<string>();
            foreach (var r in UnityEngine.Object.FindObjectsByType<Renderer>(FindObjectsSortMode.None))
            {
                if (r.sharedMaterial == null) continue;
                var m = r.sharedMaterial;
                string line = $"{m.name}  shader={m.shader.name}  supported={m.shader.isSupported}  passes={m.passCount}";
                if (seen.Add(line)) Debug.Log("BREACH audit: " + line);
            }
            Debug.Log("BREACH audit: render pipeline = " + (UnityEngine.Rendering.GraphicsSettings.currentRenderPipeline != null
                ? UnityEngine.Rendering.GraphicsSettings.currentRenderPipeline.name : "builtin"));
        }
    }
}
