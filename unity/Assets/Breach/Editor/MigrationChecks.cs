using System;
using System.IO;
using System.Linq;
using Newtonsoft.Json;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Rendering.Universal;

namespace Breach.EditorTools
{
    // Batch-mode integration checks: real exported maps, serialized scenes, native DLL.
    public static class MigrationChecks
    {
        static void Require(bool condition, string message)
        {
            if (!condition) throw new InvalidOperationException("BREACH migration check: " + message);
        }
        public static void ImportAndValidate()
        {
            BreachProjectSetup.Setup();
            GeoMapImporter.ImportAll();
            ValidateScenes();
        }
        public static void ValidateScenes()
        {
            int count = 0;
            foreach (string path in Directory.GetFiles(Application.streamingAssetsPath + "/maps", "map_*.json"))
            {
                var map = JsonConvert.DeserializeObject<MapRoot>(File.ReadAllText(path));
                var scene = EditorSceneManager.OpenScene($"Assets/Breach/Scenes/Maps/{map.key}.unity");
                var root = scene.GetRootGameObjects().Single(g => g.name == "MAP_" + map.key.ToUpperInvariant());
                var spawns = root.transform.Find("Spawns");
                int lan = map.lanSpawns?.Length ?? 0, enemies = map.enemySpawns?.Length ?? 0;
                Require(lan == 9, map.key + ": exported LAN spawns were lost");
                Require(spawns.childCount == 1 + lan + enemies, map.key + ": scene spawn count mismatch");
                Vector3 nativeSpawn = new Vector3(map.playerSpawn[0], map.playerSpawn[1], map.playerSpawn[2]);
                Require(Vector3.Distance(spawns.Find("PlayerSpawn").position, NativeSpace.ToUnity(nativeSpawn)) < 0.001f, map.key + ": spawn coordinate conversion");
                Require(root.GetComponent<NativeWalkthrough>().mapId == map.id, map.key + ": native map identity");
                foreach (var go in root.GetComponentsInChildren<Transform>(true))
                    Require(GameObjectUtility.GetMonoBehavioursWithMissingScriptCount(go.gameObject) == 0, map.key + ": missing script on " + go.name);
                if (!string.IsNullOrEmpty(map.mesh))
                {
                    Require(root.transform.Find("Ramps") == null, map.key + ": duplicate captured ramps");
                    int tris = root.transform.Find("VisualMesh").GetComponentsInChildren<MeshFilter>().Sum(f => f.sharedMesh.triangles.Length / 3);
                    // Water is an extra presentation primitive, excluded from captured triangle count.
                    int waterTris = (map.waters?.Length ?? 0) * 12;
                    int replaced=map.vehicles==null?0:map.vehicles.Where(v=>v.kind==0).Sum(v=>v.count.Sum()/3);
                    Require(tris == map.meshTris-replaced, map.key + ": captured triangle count mismatch");
                }
                ++count;
            }
            Require(count == 23, "expected 23 exported maps");
            Require(QualitySettings.names.SequenceEqual(new[] { "Low", "Medium", "High" }), "quality tier names");
            for (int i = 0; i < 3; i++)
            {
                QualitySettings.SetQualityLevel(i, false);
                var rp = QualitySettings.renderPipeline as UniversalRenderPipelineAsset;
                Require(rp != null && rp.name.EndsWith(QualitySettings.names[i]), "quality pipeline assignment");
                Require(rp.msaaSampleCount == (i == 2 ? 2 : 1), "URP MSAA setting");
                Require(Math.Abs(rp.renderScale - (i == 0 ? 0.75f : i == 1 ? 0.85f : 1f)) < 0.001f, "URP render scale");
            }
            QualitySettings.SetQualityLevel(0, false);
            Debug.Log($"BREACH migration checks PASS: {count} serialized scenes, spawn arrays, meshes, runtime scripts, quality profiles.");
        }
        public static void ValidateNative()
        {
            Require(NativeWalkthrough.breach_preview_abi() == 1, "ABI version");
            var input = new NativeWalkthrough.InputFrame();
            Require(NativeWalkthrough.breach_preview_create(-1) == 0, "invalid map accepted");
            Require(NativeWalkthrough.breach_preview_create(0) == 1, "start native scene");
            try
            {
                Require(NativeWalkthrough.breach_preview_create(0) == 0, "second session accepted");
                Require(NativeWalkthrough.breach_preview_step(0, ref input, out var start) == 1, "initial snapshot");
                Require(NativeWalkthrough.breach_preview_step(float.NaN, ref input, out _) == 0, "NaN dt accepted");
                input.buttons = 1;
                NativeWalkthrough.Snapshot end = start;
                for (int i = 0; i < 12; i++)
                    Require(NativeWalkthrough.breach_preview_step(1f / 60f, ref input, out end) == 1, "native movement step");
                Require(end.tick == 24, "fixed 120 Hz tick count");
                var travel = end.player - start.player;
                Require(Vector3.Dot(travel, start.forward) > 0.1f, "forward movement");
                var unityRight = Vector3.Cross(NativeSpace.ToUnity(start.up), NativeSpace.ToUnity(start.forward));
                Require(Vector3.Dot(unityRight, NativeSpace.ToUnity(Vector3.right)) > 0.99f, "native/Unity camera handedness");
            }
            finally { NativeWalkthrough.breach_preview_destroy(); }
            Require(NativeWalkthrough.breach_preview_create(0) == 1, "session restart");
            NativeWalkthrough.breach_preview_destroy();
            Debug.Log("BREACH native checks PASS: C# P/Invoke ABI, lifecycle, validation, fixed ticks, native movement, camera handedness.");
        }
    }
}
