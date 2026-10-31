// BREACH map importer: rebuilds Unity scenes from the native engine's --exportgeo JSON.
//
// Menu: BREACH > Import Map Data (JSON)
// Source: Assets/StreamingAssets/maps/*.json (written by `Breach.exe --exportgeo <dir>`)
// Output: Assets/Breach/Scenes/Maps/<key>.unity + a prefab-palette friendly hierarchy.
//
// The JSON is engine-neutral (see src/mapdef.h GeoItem and src/geo_export.cpp). Geometry is
// built from shared block primitives so the first pass is about layout + lighting, not art;
// the prefab palette replaces the primitives map by map afterwards. Gameplay colliders are
// exported separately and live on the GameplayCollision layer: the native core owns gameplay,
// Unity only uses them for camera clipping and culling.
using System;
using System.Collections.Generic;
using Newtonsoft.Json;
using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Breach.EditorTools
{
    [Serializable]
    public class MapRoot
    {
        public string format;
        public int version;
        public int id;
        public string key;
        public string name;
        public bool hidden;
        public int modes;
        public float[] bounds;              // minX, minZ, maxX, maxZ
        public float[] playerSpawn;         // x, y, z
        public float[][] lanSpawns;
        public float[][] enemySpawns;
        public LightingData lighting;
        public GeoItemData[] geoItems;
        public ColliderData[] colliders;
        public RampData[] ramps;
        public LampData[] lamps;
        public LadderData[] ladders;
        public KillData[] killVolumes;
        public WaterData[] waters;
        public VehicleData[] vehicles;
        public BuildingData[] buildings;
        public string mesh;                 // "meshes/<key>.bmesh", present when the exporter captured the visual level mesh
        public int meshTris;                // total triangles in the bmesh (informational)
    }

    [Serializable] public class VehicleData { public float[] position,color,size;public float yaw;public int kind,wreck;public int[] start,count; }
    [Serializable] public class BuildingData { public float[] center,size,color; }
    [Serializable]
    public class LightingData
    {
        public float[] fog;
        public float fogDensity;
        public float[] sunDir;
        public float[] sunColor;
        public float[] ambient;
        public float skyNight;
        public bool noSun;
        public int pointLimit;
        public float lampRadius;
        public float lampGain;
    }

    [Serializable]
    public class GeoItemData
    {
        public string id;
        public string cat;
        public string kind;
        public float[] pos;
        public float yawDeg;
        public float[] dim;
        public string mat;
        public float[] color;
        public int flags;
        public int param;
        public OpeningData[] openings;
        public string notes;
    }

    [Serializable]
    public class OpeningData { public float a, b, y0, y1; public int side; }

    [Serializable]
    public class ColliderData { public float[] mn, mx; public string mat; public int flags; }

    [Serializable]
    public class RampData { public float[] pos, size; public int dir; public float rise; public string mat; }

    [Serializable]
    public class LampData { public float[] pos, color; }

    [Serializable]
    public class LadderData { public float[] pos; public float top; public int dir; public float width, lip; }

    [Serializable]
    public class KillData { public float[] mn, mx; public float dps; }

    [Serializable]
    public class WaterData { public float x0, z0, x1, z1, surfaceY, floorY, slow; public int stepSnd; }

    public static class GeoMapImporter
    {
        const string MapFolder = "Assets/Breach/Scenes/Maps";
        const string MatFolder = "Assets/Breach/Art/Materials";
        const string ColliderLayer = "GameplayCollision";

        static readonly Dictionary<string, Material> Mats = new Dictionary<string, Material>();

        [MenuItem("BREACH/Import Map Data (JSON)")]
        public static void ImportAll()
        {
            string src = Path.Combine(Application.streamingAssetsPath, "maps");
            if (!Directory.Exists(src)) { Debug.LogError("BREACH import: no map JSON in " + src + " (run Breach.exe --exportgeo)"); return; }

            EnsureLayer(ColliderLayer);
            EnsureFolders();
            BuildMaterials();
            WeaponAssetImporter.ImportAll();
            PresentationAssetLibrary.Prepare();
            VehicleVisualLibrary.Prepare();
            EffectMaterialLibrary.Prepare();

            string[] files = Directory.GetFiles(src, "map_*.json");
            Array.Sort(files, StringComparer.OrdinalIgnoreCase);
            int ok = 0;
            foreach (string file in files)
            {
                MapRoot map;
                try { map = JsonConvert.DeserializeObject<MapRoot>(File.ReadAllText(file)); }
                catch (Exception e) { Debug.LogError("BREACH import: " + Path.GetFileName(file) + " -> " + e.Message); continue; }
                if (map == null || map.format != "breach-map" || map.version != 1 || string.IsNullOrEmpty(map.key))
                    throw new InvalidDataException("Unsupported map data: " + file);
                try { BuildScene(map); ok++; }
                catch (Exception e) { Debug.LogError("BREACH import: scene " + map.key + " -> " + e); }
            }
            Array.Sort(files, (a,b) => { int ai=JsonConvert.DeserializeObject<MapRoot>(File.ReadAllText(a)).id; int bi=JsonConvert.DeserializeObject<MapRoot>(File.ReadAllText(b)).id; return ai.CompareTo(bi); });
            EditorBuildSettings.scenes = Array.ConvertAll(files, file => { var data=JsonConvert.DeserializeObject<MapRoot>(File.ReadAllText(file)); return new EditorBuildSettingsScene($"{MapFolder}/{data.key}.unity",true); });
            AssetDatabase.SaveAssets();
            Debug.Log($"BREACH import: {ok}/{files.Length} map scenes written to {MapFolder}");
            if (ok != files.Length || ok == 0)
                throw new InvalidDataException("BREACH map import was incomplete; see errors above.");
        }

        [MenuItem("BREACH/Open Map/Blackout Street")]
        static void OpenStreet() => Open("street");
        [MenuItem("BREACH/Open Map/Standoff")]
        static void OpenStandoff() => Open("standoff");
        [MenuItem("BREACH/Open Map/Greybox")]
        static void OpenGreybox() => Open("greybox");
        [MenuItem("BREACH/Open Map/Tower")]
        static void OpenTower() => Open("tower");

        static void Open(string key)
        {
            string path = $"{MapFolder}/{key}.unity";
            if (!File.Exists(path)) { Debug.LogWarning("BREACH: no scene for " + key + ", run BREACH > Import Map Data first."); return; }
            EditorSceneManager.OpenScene(path);
        }

        // ------------------------------------------------------------------ scene
        static void BuildScene(MapRoot m)
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var root = new GameObject($"MAP_{m.key.ToUpperInvariant()}");
            root.transform.position = Vector3.zero;
            var preview = root.AddComponent<NativeWalkthrough>();
            preview.mapId = m.id;
            preview.actorMaterials = PresentationAssetLibrary.Materials;
            preview.effectMaterials = EffectMaterialLibrary.Materials;
            preview.weaponPrefabs = new GameObject[14];
            for (int w = 0; w < preview.weaponPrefabs.Length; w++)
                preview.weaponPrefabs[w] = AssetDatabase.LoadAssetAtPath<GameObject>($"{WeaponAssetImporter.PrefabFolder}/weapon_{w:00}.prefab");

            ApplyLighting(m);
            BuildBounds(m, root.transform);
            BuildSpawns(m, root.transform);
            // The captured .bmesh is the exact geometry the native renderer draws, so it wins
            // over the JSON primitive rebuild; the primitives stay the fallback for maps whose
            // mesh capture is missing (and the reference for the prefab-palette art pass).
            bool capturedVisuals = BuildVisualMesh(m, root.transform);
            if (!capturedVisuals) BuildGeo(m, root.transform);
            BuildColliderProxies(m, root.transform);
            // Ramp visuals are already included in captured geometry.
            if (!capturedVisuals)
                BuildRamps(m, root.transform);
            BuildLamps(m, root.transform);
            BuildTraversal(m, root.transform);
            SurfaceGeometryDetails.Build(m, root.transform, Mats);
            VehicleVisualLibrary.Build(m,root.transform,Mats);
            BuildingVisualUpgrades.Build(m,root.transform,Mats);

            EditorSceneManager.SaveScene(scene, $"{MapFolder}/{m.key}.unity");
        }

        static void ApplyLighting(MapRoot m)
        {
            var L = m.lighting;
            if (L == null) return;
            RenderSettings.ambientMode = UnityEngine.Rendering.AmbientMode.Flat;
            RenderSettings.ambientLight = V3(L.ambient, new Color(0.3f, 0.3f, 0.3f));
            RenderSettings.fog = L.fogDensity > 0.0005f;
            RenderSettings.fogMode = FogMode.Exponential;
            RenderSettings.fogColor = V3(L.fog, Color.gray);
            RenderSettings.fogDensity = L.fogDensity;

            if (L.noSun) { RenderSettings.ambientLight = V3(L.ambient, new Color(0.15f, 0.15f, 0.16f)) * 1.4f; return; }

            var go = new GameObject("Sun");
            var sun = go.AddComponent<Light>();
            sun.type = LightType.Directional;
            sun.color = V3(L.sunColor, Color.white);
            sun.intensity = 1.15f;
            sun.shadows = LightShadows.Soft;
            Vector3 dir = -Position(L.sunDir, new Vector3(-0.4f, -0.7f, -0.5f)).normalized;
            go.transform.rotation = Quaternion.LookRotation(dir, Vector3.up);
        }

        static void BuildBounds(MapRoot m, Transform parent)
        {
            var go = new GameObject("Bounds");
            go.transform.SetParent(parent, false);
            var b = new Vector3[4];
            if (m.bounds != null && m.bounds.Length == 4)
            {
                b[0] = new Vector3(m.bounds[0], 0, -m.bounds[1]);
                b[1] = new Vector3(m.bounds[2], 0, -m.bounds[1]);
                b[2] = new Vector3(m.bounds[2], 0, -m.bounds[3]);
                b[3] = new Vector3(m.bounds[0], 0, -m.bounds[3]);
            }
            var lr = go.AddComponent<LineRenderer>();
            lr.useWorldSpace = false;
            lr.loop = true;
            lr.positionCount = 4;
            lr.startWidth = lr.endWidth = 0.15f;
            lr.material = Mats.TryGetValue("wire", out var w) ? w : null;
            lr.SetPositions(b);
            lr.enabled = false; // editor layout aid, never part of the rendered world
        }

        static void BuildSpawns(MapRoot m, Transform parent)
        {
            var g = new GameObject("Spawns");
            g.transform.SetParent(parent, false);
            Marker(g.transform, "PlayerSpawn", m.playerSpawn, Color.green);
            if (m.lanSpawns != null) for (int i = 0; i < m.lanSpawns.Length; i++) Marker(g.transform, $"Lan{i}", m.lanSpawns[i], Color.cyan);
            if (m.enemySpawns != null) for (int i = 0; i < m.enemySpawns.Length; i++) Marker(g.transform, $"Enemy{i}", m.enemySpawns[i], Color.red);
        }

        static void Marker(Transform parent, string name, float[] p, Color c)
        {
            var go = new GameObject(name);
            go.transform.SetParent(parent, false);
            go.transform.position = Position(p, Vector3.zero);
            var giz = go.AddComponent<GizmoMarker>();
            giz.color = c;
        }

        // ------------------------------------------------------------------ geometry
        static void BuildGeo(MapRoot m, Transform parent)
        {
            var g = new GameObject("Geometry");
            g.transform.SetParent(parent, false);
            if (m.geoItems == null) return;

            foreach (var it in m.geoItems)
            {
                if (it == null) continue;
                var go = new GameObject(string.IsNullOrEmpty(it.id) ? it.kind : it.id);
                go.transform.SetParent(g.transform, false);
                go.transform.position = Position(it.pos, Vector3.zero);
                go.transform.rotation = Quaternion.Euler(0, -it.yawDeg, 0);

                Vector3 dim = V3(it.dim, Vector3.one);
                Color col = V3(it.color, Color.white);
                Material mat = Mat(it.mat, col);

                switch (it.kind)
                {
                    case "wall":
                    case "fence":
                    case "chainlink":
                        BuildWall(go.transform, it, dim, mat);
                        break;
                    case "house":
                        BuildHouse(go.transform, it, dim, mat);
                        break;
                    case "stairs":
                        BuildStairs(go.transform, it, dim, mat);
                        break;
                    case "slab":
                        Block(go.transform, new Vector3(0, dim.y * 0.5f, 0), new Vector3(dim.x, Mathf.Max(dim.y, 0.06f), dim.z), mat);
                        break;
                    case "door":
                    case "window":
                        Block(go.transform, new Vector3(0, dim.y * 0.5f, 0), dim, mat);
                        break;
                    case "car":
                        BuildCar(go.transform, dim, mat);
                        break;
                    default:
                        Block(go.transform, new Vector3(0, dim.y * 0.5f, 0), dim, mat);
                        break;
                }
            }
        }

        static void BuildWall(Transform t, GeoItemData it, Vector3 dim, Material mat)
        {
            // Engine wall: runs along local +X (after yaw), dim = (length, height, thickness),
            // pos = centre at floor level. Openings are intervals along that length.
            float len = dim.x, h = dim.y, th = dim.z;
            if (it.openings == null || it.openings.Length == 0)
            {
                Block(t, new Vector3(0, h * 0.5f, 0), new Vector3(len, h, th), mat);
                return;
            }

            var ops = new List<OpeningData>(it.openings);
            ops.Sort((a, b) => a.a.CompareTo(b.a));

            float from = -len * 0.5f;
            foreach (var o in ops)
            {
                float a = Mathf.Clamp(o.a, 0, len) - len * 0.5f;
                float b = Mathf.Clamp(o.b, 0, len) - len * 0.5f;
                if (a > from + 0.01f) Segment(t, from, a, 0, h, th, mat);
                float y0 = Mathf.Clamp(o.y0, 0, h), y1 = Mathf.Clamp(o.y1, 0, h);
                if (y0 > 0.01f) Segment(t, a, b, 0, y0, th, mat);
                if (y1 < h - 0.01f) Segment(t, a, b, y1, h, th, mat);
                from = b;
            }
            if (from < len * 0.5f - 0.01f) Segment(t, from, len * 0.5f, 0, h, th, mat);
        }

        static void Segment(Transform t, float x0, float x1, float y0, float y1, float th, Material mat)
        {
            float w = Mathf.Max(x1 - x0, 0.02f);
            float hh = Mathf.Max(y1 - y0, 0.02f);
            Block(t, new Vector3((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 0), new Vector3(w, hh, th), mat);
        }

        static void BuildHouse(Transform t, GeoItemData it, Vector3 dim, Material mat)
        {
            // footprint w/d, wall height h, positioned at the min corner-ish centre. Kept as a shell
            // (four walls) so it reads as a building in the first pass.
            float w = dim.x, h = dim.y, d = dim.z, th = 0.25f;
            Block(t, new Vector3(0, h * 0.5f, -d * 0.5f), new Vector3(w, h, th), mat);
            Block(t, new Vector3(0, h * 0.5f, d * 0.5f), new Vector3(w, h, th), mat);
            Block(t, new Vector3(-w * 0.5f, h * 0.5f, 0), new Vector3(th, h, d), mat);
            Block(t, new Vector3(w * 0.5f, h * 0.5f, 0), new Vector3(th, h, d), mat);
            Block(t, new Vector3(0, 0.05f, 0), new Vector3(w, 0.1f, d), mat);
        }

        static void BuildStairs(Transform t, GeoItemData it, Vector3 dim, Material mat)
        {
            // dim = (width, rise, landing); pos = foot. Split rise into 0.3 m risers along local +Z.
            float width = dim.x, rise = dim.y;
            int n = Mathf.Max(1, Mathf.CeilToInt(rise / 0.3f));
            float run = 0.42f;
            for (int k = 1; k <= n; k++)
            {
                float top = rise * k / n;
                Block(t, new Vector3(0, top * 0.5f, run * (k - 0.5f)), new Vector3(width, top, run), mat);
            }
            float landing = Mathf.Max(dim.z, 1.2f);
            Block(t, new Vector3(0, rise - 0.12f, run * n + landing * 0.5f), new Vector3(width, 0.24f, landing), mat);
        }

        static void BuildCar(Transform t, Vector3 dim, Material mat)
        {
            var body = Block(t, new Vector3(0, dim.y * 0.42f, 0), new Vector3(dim.x, dim.y * 0.55f, dim.z), mat);
            if (body != null) body.name = "Body";
            var cabin = Block(t, new Vector3(0, dim.y * 0.82f, -dim.z * 0.1f), new Vector3(dim.x * 0.9f, dim.y * 0.42f, dim.z * 0.45f), mat);
            if (cabin != null) cabin.name = "Cabin";
        }

        static GameObject Block(Transform parent, Vector3 localCenter, Vector3 size, Material mat, string name = "Block")
        {
            var go = GameObject.CreatePrimitive(PrimitiveType.Cube);
            go.name = name;
            go.transform.SetParent(parent, false);
            go.transform.localPosition = localCenter;
            go.transform.localScale = new Vector3(Mathf.Max(size.x, 0.02f), Mathf.Max(size.y, 0.02f), Mathf.Max(size.z, 0.02f));
            var col = go.GetComponent<Collider>();
            if (col != null) UnityEngine.Object.DestroyImmediate(col);   // visuals only; gameplay AABBs are separate
            var mr = go.GetComponent<MeshRenderer>();
            if (mr != null) mr.sharedMaterial = mat;
            return go;
        }

        // ------------------------------------------------------------------ captured visual mesh
        static bool BuildVisualMesh(MapRoot m, Transform parent)
        {
            if (string.IsNullOrEmpty(m.mesh)) return false;
            string rel = m.mesh.Replace('/', Path.DirectorySeparatorChar);
            string path = Path.Combine(Application.streamingAssetsPath, "maps", rel);
            if (!File.Exists(path))
            {
                throw new FileNotFoundException("Missing captured geometry for " + m.key + ". Run Breach.exe --exportgeo before importing.", path);
            }

            var meshes = new List<Mesh>();
            var matIds = new List<int>();
            BMeshImporter.Load(path, meshes, matIds);

            var g = new GameObject("VisualMesh");
            g.transform.SetParent(parent, false);
            g.isStatic = true;

            for (int i = 0; i < meshes.Count; i++)
            {
                int id = matIds[i];
                if(m.vehicles != null && id >= 0 && id < 7)
                {
                    var triangles = meshes[i].triangles;
                    var kept = new List<int>(triangles.Length);
                    for(int t=0;t<triangles.Length;t+=3)
                    {
                        bool replace=false;
                        foreach(var vehicle in m.vehicles)
                            if(vehicle.kind==0&&vehicle.start!=null&&vehicle.count!=null&&t>=vehicle.start[id]&&t<vehicle.start[id]+vehicle.count[id]){replace=true;break;}
                        if(!replace){kept.Add(triangles[t]);kept.Add(triangles[t+1]);kept.Add(triangles[t+2]);}
                    }
                    meshes[i].SetTriangles(kept,0);
                }
                string key = (id >= 0 && id < BMeshImporter.MatKeys.Length) ? BMeshImporter.MatKeys[id] : "unknown";

                string dir = $"{BMeshImporter.MeshAssetFolder}/{m.key}";
                if (!AssetDatabase.IsValidFolder(BMeshImporter.MeshAssetFolder))
                    AssetDatabase.CreateFolder("Assets/Breach/Art", "Meshes");
                if (!AssetDatabase.IsValidFolder(dir))
                    AssetDatabase.CreateFolder(BMeshImporter.MeshAssetFolder, m.key);
                string assetPath = $"{dir}/{key}.asset";
                // Overwrite in place (no DeleteAsset): the .meta keeps its GUID, so committed
                // scene references survive a re-import after a clean clone.
                var existing = AssetDatabase.LoadAssetAtPath<Mesh>(assetPath);
                if (existing != null)
                {
                    EditorUtility.CopySerialized(meshes[i], existing);
                    UnityEngine.Object.DestroyImmediate(meshes[i]);
                    EditorUtility.SetDirty(existing);
                    meshes[i] = existing;
                }
                else AssetDatabase.CreateAsset(meshes[i], assetPath);

                var go = new GameObject(key);
                go.isStatic = true;
                go.transform.SetParent(g.transform, false);
                go.AddComponent<MeshFilter>().sharedMesh = meshes[i];
                go.AddComponent<MeshRenderer>().sharedMaterial = Mat(key, Color.white);
            }

            int tris = 0;
            foreach (var mesh in meshes) tris += mesh.triangles.Length / 3;
            Debug.Log($"BREACH import: {m.key} visual mesh {tris} tris in {meshes.Count} material group(s)");
            return meshes.Count > 0;
        }

        // ------------------------------------------------------------------ collision / traversal
        static void BuildColliderProxies(MapRoot m, Transform parent)
        {
            var g = new GameObject("GameplayCollision");
            g.transform.SetParent(parent, false);
            g.layer = LayerMask.NameToLayer(ColliderLayer);
            if (m.colliders == null) return;
            foreach (var c in m.colliders)
            {
                Vector3 a = Position(c.mn, Vector3.zero), b = Position(c.mx, Vector3.zero);
                Vector3 mn = Vector3.Min(a, b), mx = Vector3.Max(a, b);
                var go = new GameObject("C");
                go.transform.SetParent(g.transform, false);
                go.transform.position = (mn + mx) * 0.5f;
                var bc = go.AddComponent<BoxCollider>();
                bc.size = mx - mn;
                go.layer = g.layer;
                go.SetActive(false);   // native sim owns gameplay; enable when Unity needs camera clipping
            }
        }

        static void BuildRamps(MapRoot m, Transform parent)
        {
            var g = new GameObject("Ramps");
            g.transform.SetParent(parent, false);
            if (m.ramps == null) return;
            foreach (var r in m.ramps)
            {
                var go = new GameObject("Ramp");
                go.transform.SetParent(g.transform, false);
                go.transform.position = Position(r.pos, Vector3.zero);
                var mr = go.AddComponent<MeshFilter>();
                mr.sharedMesh = RampMesh(V3(r.size, Vector3.one), r.rise, r.dir);
                var rend = go.AddComponent<MeshRenderer>();
                rend.sharedMaterial = Mat(r.mat, new Color(0.55f, 0.55f, 0.55f));
            }
        }

        static Mesh RampMesh(Vector3 size, float rise, int dir)
        {
            // footprint is size.x by size.z; low edge at local y=0, high edge at y=rise
            float hx = size.x * 0.5f, hz = size.z * 0.5f;
            Vector3[] v =
            {
                new Vector3(-hx,0,-hz), new Vector3(hx,0,-hz), new Vector3(hx,0,hz), new Vector3(-hx,0,hz),
                new Vector3(-hx,rise,-hz), new Vector3(hx,rise,-hz), new Vector3(hx,rise,hz), new Vector3(-hx,rise,hz)
            };
            int[] tri = { 0,2,1, 0,3,2, 4,5,6, 4,6,7, 0,1,5, 0,5,4, 1,2,6, 1,6,5, 2,3,7, 2,7,6, 3,0,4, 3,4,7 };
            var mesh = new Mesh { vertices = v, triangles = tri };
            mesh.RecalculateNormals();
            mesh.RecalculateBounds();
            return mesh;
        }

        static void BuildLamps(MapRoot m, Transform parent)
        {
            var g = new GameObject("Lamps");
            g.transform.SetParent(parent, false);
            if (m.lamps == null) return;
            for (int i = 0; i < m.lamps.Length; i++)
            {
                var l = m.lamps[i];
                var go = new GameObject($"Lamp{i}");
                go.transform.SetParent(g.transform, false);
                go.transform.position = Position(l.pos, Vector3.zero);
                var light = go.AddComponent<Light>();
                light.type = LightType.Point;
                light.color = V3(l.color, Color.white);
                light.intensity = 2.0f;
                light.range = m.lighting != null ? m.lighting.lampRadius : 9f;
                light.shadows = LightShadows.None;                 // only the sun casts shadows by default
            }
        }

        static void BuildTraversal(MapRoot m, Transform parent)
        {
            var g = new GameObject("Traversal");
            g.transform.SetParent(parent, false);
            if (m.ladders != null)
                foreach (var l in m.ladders) Marker(g.transform, "Ladder", l.pos, Color.yellow);
            if (m.killVolumes != null)
                foreach (var k in m.killVolumes)
                {
                    Vector3 a = Position(k.mn, Vector3.zero), b = Position(k.mx, Vector3.zero);
                    Vector3 mn = Vector3.Min(a, b), mx = Vector3.Max(a, b);
                    var go = new GameObject("KillVolume");
                    go.transform.SetParent(g.transform, false);
                    go.transform.position = (mn + mx) * 0.5f;
                    var trigger = go.AddComponent<BoxCollider>();
                    trigger.size = mx - mn;
                    trigger.isTrigger = true;
                    trigger.enabled = false; // metadata only; native simulation applies damage
                    var giz = go.AddComponent<GizmoMarker>();
                    giz.color = new Color(1f, 0.2f, 0.2f, 0.35f);
                    giz.size = mx - mn;
                }
            if (m.waters != null)
                foreach (var w in m.waters)
                {
                    var go = GameObject.CreatePrimitive(PrimitiveType.Cube);
                    go.name = "Water";
                    go.transform.SetParent(g.transform, false);
                    go.transform.position = new Vector3((w.x0 + w.x1) * 0.5f, w.surfaceY - 0.05f, -(w.z0 + w.z1) * 0.5f);
                    go.transform.localScale = new Vector3(Mathf.Abs(w.x1 - w.x0), 0.1f, Mathf.Abs(w.z1 - w.z0));
                    UnityEngine.Object.DestroyImmediate(go.GetComponent<Collider>());
                    go.GetComponent<MeshRenderer>().sharedMaterial = Mat("water", new Color(0.12f, 0.25f, 0.3f, 0.8f));
                }
        }

        // ------------------------------------------------------------------ helpers
        static Vector3 Position(float[] a, Vector3 fallback) => NativeSpace.ToUnity(V3(a, fallback));

        static Vector3 V3(float[] a, Vector3 fallback)
        {
            if (a == null || a.Length < 3) return fallback;
            return new Vector3(a[0], a[1], a[2]);
        }

        static Color V3(float[] a, Color fallback)
        {
            if (a == null || a.Length < 3) return fallback;
            return new Color(a[0], a[1], a[2], a.Length > 3 ? a[3] : 1f);
        }

        static void EnsureFolders()
        {
            if (!AssetDatabase.IsValidFolder("Assets/Breach")) AssetDatabase.CreateFolder("Assets", "Breach");
            if (!AssetDatabase.IsValidFolder("Assets/Breach/Scenes")) AssetDatabase.CreateFolder("Assets/Breach", "Scenes");
            if (!AssetDatabase.IsValidFolder(MapFolder)) AssetDatabase.CreateFolder("Assets/Breach/Scenes", "Maps");
            if (!AssetDatabase.IsValidFolder("Assets/Breach/Art")) AssetDatabase.CreateFolder("Assets/Breach", "Art");
            if (!AssetDatabase.IsValidFolder(MatFolder)) AssetDatabase.CreateFolder("Assets/Breach/Art", "Materials");
            if (!AssetDatabase.IsValidFolder(BMeshImporter.MeshAssetFolder)) AssetDatabase.CreateFolder("Assets/Breach/Art", "Meshes");
        }

        static void BuildMaterials()
        {
            Mats.Clear();
            WorldMaterialLibrary.Prepare();
            Shader lit = Shader.Find("Universal Render Pipeline/Lit");
            if (lit == null) lit = Shader.Find("Standard");
            if (lit == null) lit = Shader.Find("Sprites/Default");

            (string key, Color c, float smooth)[] defs =
            {
                ("ground",   new Color(0.34f, 0.33f, 0.30f), 0.12f),
                ("asphalt",  new Color(0.13f, 0.13f, 0.14f), 0.35f),
                ("concrete", new Color(0.44f, 0.43f, 0.41f), 0.15f),
                ("metal",    new Color(0.38f, 0.40f, 0.42f), 0.60f),
                ("wood",     new Color(0.35f, 0.24f, 0.14f), 0.25f),
                ("sand",     new Color(0.66f, 0.56f, 0.40f), 0.05f),
                ("white",    new Color(0.85f, 0.85f, 0.85f), 0.10f),
                ("water",    new Color(0.10f, 0.22f, 0.28f), 0.90f),
                ("wire",     new Color(0.9f, 0.7f, 0.1f), 0.0f),
                ("unknown",  new Color(0.5f, 0.5f, 0.5f), 0.2f),
            };

            foreach (var d in defs)
            {
                string path = $"{MatFolder}/MAT_{d.key}.mat";
                var m = AssetDatabase.LoadAssetAtPath<Material>(path);
                if (m == null)
                {
                    m = new Material(lit);
                    AssetDatabase.CreateAsset(m, path);
                }
                if (m.HasProperty("_BaseColor")) m.SetColor("_BaseColor", d.c);
                if (m.HasProperty("_Color")) m.SetColor("_Color", d.c);
                if (m.HasProperty("_Smoothness")) m.SetFloat("_Smoothness", d.smooth);
                if (m.HasProperty("_Glossiness")) m.SetFloat("_Glossiness", d.smooth);
                if (Array.IndexOf(BMeshImporter.MatKeys, d.key) >= 0)
                    WorldMaterialLibrary.Configure(m, d.key);
                EditorUtility.SetDirty(m);
                Mats[d.key] = m;
            }
        }

        static Material Mat(string key, Color tint)
        {
            if (string.IsNullOrEmpty(key) || !Mats.TryGetValue(key, out var m))
                m = Mats.TryGetValue("unknown", out var u) ? u : null;
            return m;
        }

        static void EnsureLayer(string name)
        {
            var assets = AssetDatabase.LoadAllAssetsAtPath("ProjectSettings/TagManager.asset");
            if (assets == null || assets.Length == 0) return;
            var so = new SerializedObject(assets[0]);
            var layers = so.FindProperty("layers");
            for (int i = 9; i < layers.arraySize; i++)
                if (layers.GetArrayElementAtIndex(i).stringValue == name) return;
            for (int i = 9; i < layers.arraySize; i++)
            {
                if (string.IsNullOrEmpty(layers.GetArrayElementAtIndex(i).stringValue))
                {
                    layers.GetArrayElementAtIndex(i).stringValue = name;
                    so.ApplyModifiedProperties();
                    return;
                }
            }
            Debug.LogWarning("BREACH: no free user layer for " + name);
        }
    }

}
