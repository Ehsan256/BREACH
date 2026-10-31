// One-time project wiring for the BREACH Unity project (URP, layers, quality, colour space).
// Menu: BREACH > Project Setup. Safe to re-run; only missing pieces are created.
//
// URP types are reached through reflection so this file still compiles before the
// Universal RP package has been added on first open.
using System;
using System.IO;
using System.Linq;
using System.Reflection;
using UnityEditor;
using UnityEditor.PackageManager;
using UnityEditor.PackageManager.Requests;
using UnityEngine;

namespace Breach.EditorTools
{
    public static class BreachProjectSetup
    {
        static AddRequest _add;
        static string[] _addQueue = Array.Empty<string>();

        [MenuItem("BREACH/Project Setup")]
        public static void Setup()
        {
            PlayerSettings.colorSpace = ColorSpace.Linear;
            PlayerSettings.companyName = "BREACH";
            PlayerSettings.productName = "BREACH";
            PlayerSettings.SetScriptingBackend(BuildTargetGroup.Standalone, ScriptingImplementation.IL2CPP);

            EnsureLayer("GameplayCollision", 9);
            EnsureLayer("Environment", 10);
            EnsureLayer("Actors", 11);
            EnsureLayer("VFX", 12);

            EnsureFolders();
            CreateUrpAssets();
            ConfigureQuality();

            AddPackages();
            AssetDatabase.SaveAssets();
            Debug.Log("BREACH: project setup done (URP assets, layers, quality tiers, packages).");
        }

        static void AddPackages()
        {
            string manifest = File.ReadAllText("Packages/manifest.json");
            var missing = new[] { "com.unity.render-pipelines.universal", "com.unity.inputsystem", "com.unity.addressables" }
                .Where(p => !manifest.Contains($"\"{p}\"")).ToArray();
            if (missing.Length == 0) return;

            _addQueue = missing;
            _add = Client.Add(_addQueue[0]);
            EditorApplication.update -= OnAddProgress;
            EditorApplication.update += OnAddProgress;
        }

        static void OnAddProgress()
        {
            if (_add == null || !_add.IsCompleted) return;
            if (_add.Status != StatusCode.Success) Debug.LogError("BREACH: package add failed: " + _add.Error.message);

            _add = null;
            _addQueue = _addQueue.Skip(1).ToArray();
            if (_addQueue.Length > 0) { _add = Client.Add(_addQueue[0]); return; }
            EditorApplication.update -= OnAddProgress;
            Debug.Log("BREACH: packages resolved, re-run BREACH > Project Setup to build URP assets.");
        }

        static void EnsureFolders()
        {
            string[] dirs =
            {
                "Assets/Breach/Art/Materials", "Assets/Breach/Art/Textures", "Assets/Breach/Prefabs/Kit",
                "Assets/Breach/Rendering/URP", "Assets/Breach/Scenes", "Assets/Breach/Scenes/Maps",
                "Assets/Breach/Runtime", "Assets/Breach/Runtime/Bridge", "Assets/Breach/Settings",
                "Assets/StreamingAssets/maps"
            };
            foreach (var d in dirs)
            {
                string cur = "Assets";
                foreach (var part in d.Split('/').Skip(1))
                {
                    string next = cur + "/" + part;
                    if (!AssetDatabase.IsValidFolder(next)) AssetDatabase.CreateFolder(cur, part);
                    cur = next;
                }
            }
        }

        static void CreateUrpAssets()
        {
            var assetType = Type.GetType("UnityEngine.Rendering.Universal.UniversalRenderPipelineAsset, Unity.RenderPipelines.Universal.Runtime");
            var dataType = Type.GetType("UnityEngine.Rendering.Universal.UniversalRendererData, Unity.RenderPipelines.Universal.Runtime");
            if (assetType == null || dataType == null)
            {
                Debug.LogWarning("BREACH: URP package not resolved yet, skipping pipeline assets.");
                return;
            }
            if (File.Exists("Assets/Breach/Rendering/URP/BreachURP.asset")) return;

            var data = ScriptableObject.CreateInstance(dataType);
            data.name = "BreachRenderer";
            AssetDatabase.CreateAsset(data, "Assets/Breach/Rendering/URP/BreachRenderer.asset");

            var create = assetType.GetMethod("Create", BindingFlags.Public | BindingFlags.Static, null, new[] { dataType }, null);
            if (create == null) { Debug.LogWarning("BREACH: UniversalRenderPipelineAsset.Create not found."); return; }

            var asset = (ScriptableObject)create.Invoke(null, new object[] { data });
            asset.name = "BreachURP";
            AssetDatabase.CreateAsset(asset, "Assets/Breach/Rendering/URP/BreachURP.asset");

            SetProp(asset, "supportsHDR", true);
            SetProp(asset, "msaaSampleCount", 4);
            SetProp(asset, "renderScale", 1.0f);
            SetProp(asset, "shadowDistance", 45f);
            SetProp(asset, "supportsMainLightShadows", true);
            SetProp(asset, "mainLightShadowmapResolution", 2048);
            SetProp(asset, "supportsAdditionalLightShadows", false);
            SetProp(asset, "additionalLightsRenderingMode", 1);   // per-pixel
            SetProp(asset, "maxAdditionalLightsCount", 8);
            EditorUtility.SetDirty(asset);

            var rp = AssetDatabase.LoadAssetAtPath<UnityEngine.Rendering.RenderPipelineAsset>("Assets/Breach/Rendering/URP/BreachURP.asset");
            if (rp != null) GraphicsSettings.defaultRenderPipeline = rp;
            foreach (int level in QualitySettings.names.Select((_, i) => i).ToArray())
            {
                QualitySettings.SetQualityLevel(level, false);
                QualitySettings.renderPipeline = rp;
            }
            QualitySettings.SetQualityLevel(0, false);
        }

        static void ConfigureQuality()
        {
            string[] tiers = { "Low", "Medium", "High" };
            var levels = QualitySettings.names;
            for (int i = 0; i < Math.Min(tiers.Length, levels.Length); i++)
            {
                // Rebuild the three tiers the migration budget is written against:
                // Low  ~8 ms  : no shadows, 1080p, MSAA off
                // Med  ~11 ms : sun shadows 1024, MSAA 2x
                // High ~13 ms : sun shadows 2048, MSAA 4x
                QualitySettings.SetQualityLevel(i, false);
                QualitySettings.shadows = i == 0 ? ShadowQuality.Disable : ShadowQuality.HardOnly;
                QualitySettings.shadowResolution = i >= 2 ? ShadowResolution.High : ShadowResolution.Medium;
                QualitySettings.shadowDistance = i == 0 ? 0f : (i == 1 ? 35f : 50f);
                QualitySettings.antiAliasing = i == 0 ? 0 : (i == 1 ? 2 : 4);
                QualitySettings.vSyncCount = 1;
            }
            QualitySettings.SetQualityLevel(0, false);
        }

        static void SetProp(object target, string name, object value)
        {
            var p = target.GetType().GetProperty(name, BindingFlags.Public | BindingFlags.Instance);
            if (p != null && p.CanWrite) { p.SetValue(target, value); return; }
            var f = target.GetType().GetField(name, BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance);
            if (f != null) f.SetValue(target, value);
        }

        static void EnsureLayer(string name, int preferred)
        {
            var assets = AssetDatabase.LoadAllAssetsAtPath("ProjectSettings/TagManager.asset");
            if (assets == null || assets.Length == 0) return;
            var so = new SerializedObject(assets[0]);
            var layers = so.FindProperty("layers");
            for (int i = 0; i < layers.arraySize; i++)
                if (layers.GetArrayElementAtIndex(i).stringValue == name) return;
            for (int i = preferred; i < layers.arraySize; i++)
                if (string.IsNullOrEmpty(layers.GetArrayElementAtIndex(i).stringValue))
                {
                    layers.GetArrayElementAtIndex(i).stringValue = name;
                    so.ApplyModifiedProperties();
                    return;
                }
        }
    }
}
