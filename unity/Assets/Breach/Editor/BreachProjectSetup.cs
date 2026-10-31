// One-time project wiring for the BREACH Unity project (URP, layers, quality, colour space).
// Menu: BREACH > Project Setup. Safe to re-run; only missing pieces are created.
//
// URP is pinned in Packages/manifest.json; each quality tier owns a pipeline asset.
using System;
using System.IO;
using System.Linq;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;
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
            ConfigureInput();
            PlayerSettings.colorSpace = ColorSpace.Linear;
            PlayerSettings.companyName = "BREACH";
            PlayerSettings.productName = "BREACH";
            PlayerSettings.SetScriptingBackend(UnityEditor.Build.NamedBuildTarget.Standalone, ScriptingImplementation.IL2CPP);

            EnsureLayer("GameplayCollision", 9);
            EnsureLayer("Environment", 10);
            EnsureLayer("Actors", 11);
            EnsureLayer("VFX", 12);
            EnsureLayer("Viewmodel", 13);

            EnsureFolders();
            CreateUrpAssets();
            ConfigureQuality();

            AddPackages();
            AssetDatabase.SaveAssets();
            Debug.Log("BREACH: project setup done (URP assets, layers, quality tiers, packages).");
        }

        public static void ConfigureInput()
        {
            var settings = new SerializedObject(AssetDatabase.LoadAllAssetsAtPath("ProjectSettings/ProjectSettings.asset")[0]);
            var backend = settings.FindProperty("activeInputHandler");
            if (backend == null) throw new InvalidOperationException("Unity input backend setting is missing");
            // NativeWalkthrough and InputSystemUIInputModule both use the new Input System.
            backend.intValue = 1;
            settings.ApplyModifiedPropertiesWithoutUndo();
            AssetDatabase.SaveAssets();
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
            const string folder = "Assets/Breach/Rendering/URP";
            string rendererPath = $"{folder}/BreachRenderer.asset";
            var data = AssetDatabase.LoadAssetAtPath<UniversalRendererData>(rendererPath);
            if (data == null)
            {
                data = ScriptableObject.CreateInstance<UniversalRendererData>();
                AssetDatabase.CreateAsset(data, rendererPath);
            }

            string[] tiers = { "Low", "Medium", "High" };
            for (int i = 0; i < tiers.Length; i++)
            {
                string path = $"{folder}/BreachURP_{tiers[i]}.asset";
                var asset = AssetDatabase.LoadAssetAtPath<UniversalRenderPipelineAsset>(path);
                if (asset == null)
                {
                    asset = UniversalRenderPipelineAsset.Create(data);
                    AssetDatabase.CreateAsset(asset, path);
                }
                asset.supportsHDR = i > 0;
                asset.msaaSampleCount = i == 2 ? 2 : 1;
                asset.renderScale = i == 0 ? 0.75f : (i == 1 ? 0.85f : 1f);
                var serialized = new SerializedObject(asset);
                serialized.FindProperty("m_MainLightShadowsSupported").boolValue = true;
                serialized.FindProperty("m_AdditionalLightShadowsSupported").boolValue = false;
                serialized.FindProperty("m_AdditionalLightsRenderingMode").intValue = (int)LightRenderingMode.PerPixel;
                serialized.ApplyModifiedPropertiesWithoutUndo();
                asset.mainLightShadowmapResolution = i == 0 ? 1024 : 2048;
                asset.shadowDistance = i == 0 ? 25f : (i == 1 ? 45f : 70f);
                asset.shadowCascadeCount = i == 0 ? 1 : (i == 1 ? 3 : 4);
                asset.maxAdditionalLightsCount = i == 0 ? 2 : (i == 1 ? 4 : 8);
                asset.useSRPBatcher = true;
                EditorUtility.SetDirty(asset);
            }
            GraphicsSettings.defaultRenderPipeline = AssetDatabase.LoadAssetAtPath<UniversalRenderPipelineAsset>($"{folder}/BreachURP_Low.asset");
        }

        static void ConfigureQuality()
        {
            // URP reads render scale, shadows and AA from its pipeline assets.
            // Built-in QualitySettings alone do not configure those URP features.
            var settings = new SerializedObject(AssetDatabase.LoadAllAssetsAtPath("ProjectSettings/QualitySettings.asset")[0]);
            var levels = settings.FindProperty("m_QualitySettings");
            levels.arraySize = 3;
            string[] tiers = { "Low", "Medium", "High" };
            for (int i = 0; i < tiers.Length; i++)
                levels.GetArrayElementAtIndex(i).FindPropertyRelative("name").stringValue = tiers[i];
            settings.ApplyModifiedProperties();
            for (int i = 0; i < tiers.Length; i++)
            {
                QualitySettings.SetQualityLevel(i, false);
                QualitySettings.renderPipeline = AssetDatabase.LoadAssetAtPath<UniversalRenderPipelineAsset>($"Assets/Breach/Rendering/URP/BreachURP_{tiers[i]}.asset");
                QualitySettings.vSyncCount = 1;
                QualitySettings.anisotropicFiltering = AnisotropicFiltering.Enable;
                QualitySettings.lodBias = i == 0 ? 0.8f : (i == 1 ? 1.2f : 2f);
                QualitySettings.streamingMipmapsActive = true;
                QualitySettings.streamingMipmapsMemoryBudget = i == 0 ? 128 : (i == 1 ? 256 : 512);
            }
            QualitySettings.SetQualityLevel(0, false);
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
