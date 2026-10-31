using System;
using System.Collections.Generic;
using UnityEditor;
using UnityEngine;
using UnityEngine.Rendering;

namespace Breach.EditorTools
{
    // Shallow, decorative geometry only. Native collision silhouettes stay authoritative.
    public static class SurfaceGeometryDetails
    {
        internal sealed class Builder
        {
            public readonly List<Vector3> vertices = new();
            public readonly List<Vector3> normals = new();
            public readonly List<Vector2> uv = new();
            public readonly List<Color> colors = new();
            public readonly List<int> indices = new();
            public void Triangle(Vector3 a, Vector3 b, Vector3 c, Color color)
            {
                Vector3 n = Vector3.Cross(b - a, c - a).normalized;
                int start = vertices.Count;
                foreach (var p in new[] { a, b, c })
                {
                    vertices.Add(p); normals.Add(n); colors.Add(color);
                    Vector3 abs = new Vector3(Mathf.Abs(n.x), Mathf.Abs(n.y), Mathf.Abs(n.z));
                    uv.Add(abs.y > abs.x && abs.y > abs.z ? new Vector2(p.x, p.z) :
                        abs.x > abs.z ? new Vector2(p.z, p.y) : new Vector2(p.x, p.y));
                }
                indices.Add(start); indices.Add(start + 1); indices.Add(start + 2);
            }
            public void Quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color color)
            { Triangle(a, b, c, color); Triangle(a, c, d, color); }
            public void Box(Vector3 center, Vector3 size, Color color)
            {
                Vector3 lo = center - size * 0.5f, hi = center + size * 0.5f;
                var a = new Vector3(lo.x, lo.y, lo.z); var b = new Vector3(hi.x, lo.y, lo.z);
                var c = new Vector3(hi.x, lo.y, hi.z); var d = new Vector3(lo.x, lo.y, hi.z);
                var e = new Vector3(lo.x, hi.y, lo.z); var f = new Vector3(hi.x, hi.y, lo.z);
                var g = new Vector3(hi.x, hi.y, hi.z); var h = new Vector3(lo.x, hi.y, hi.z);
                Quad(a,b,c,d,color); Quad(e,h,g,f,color);
                Quad(a,e,f,b,color); Quad(b,f,g,c,color);
                Quad(c,g,h,d,color); Quad(d,h,e,a,color);
            }
            public void Stone(Vector3 p, float radius, float height, float angle, Color color)
            {
                var rim = new Vector3[4];
                for (int i = 0; i < 4; i++)
                {
                    float a = angle + i * Mathf.PI * 0.5f;
                    rim[i] = p + new Vector3(Mathf.Cos(a) * radius, height * 0.2f, Mathf.Sin(a) * radius * 0.7f);
                }
                Vector3 top = p + Vector3.up * height, bottom = p - Vector3.up * 0.006f;
                for (int i = 0; i < 4; i++)
                {
                    Triangle(top, rim[(i+1)%4], rim[i], color);
                    Triangle(bottom, rim[i], rim[(i+1)%4], color);
                }
            }
            public Mesh Build(string name)
            {
                var mesh = new Mesh { name = name, indexFormat = IndexFormat.UInt32 };
                mesh.SetVertices(vertices); mesh.SetNormals(normals); mesh.SetUVs(0, uv);
                mesh.SetColors(colors); mesh.SetTriangles(indices, 0);
                mesh.RecalculateBounds(); mesh.RecalculateTangents();
                return mesh;
            }
        }
        public static void Build(MapRoot map, Transform root, IReadOnlyDictionary<string, Material> materials)
        {
            var facade = new Builder();
            int walls = 0;
            if (map.colliders != null)
            foreach (var collider in map.colliders)
            {
                if (walls >= 140 || collider.mat != "concrete") continue;
                Vector3 a = Convert(collider.mn), b = Convert(collider.mx);
                Vector3 lo = Vector3.Min(a,b), hi = Vector3.Max(a,b), size = hi - lo;
                bool alongX = size.x >= 2.4f && size.z >= 0.12f && size.z <= 0.8f;
                bool alongZ = size.z >= 2.4f && size.x >= 0.12f && size.x <= 0.8f;
                if (size.y < 2.6f || size.y > 10f || (!alongX && !alongZ)) continue;
                if (lo.y > 1f) continue; // avoid window lintels and elevated walkways
                var center = (lo + hi) * 0.5f;
                // Plinth and coping follow actual solid wall pieces; openings stay open.
                facade.Box(new Vector3(center.x, lo.y + 0.10f, center.z),
                    new Vector3(size.x + 0.055f, 0.20f, size.z + 0.055f), new Color(0.66f,0.65f,0.62f));
                facade.Box(new Vector3(center.x, hi.y - 0.05f, center.z),
                    new Vector3(size.x + 0.075f, 0.10f, size.z + 0.075f), new Color(0.9f,0.88f,0.84f));
                float length = alongX ? size.x : size.z;
                int posts = Mathf.Min(12, Mathf.FloorToInt(length / 3f) + 1);
                for (int i = 0; i < posts; i++)
                {
                    float offset = posts == 1 ? 0 : Mathf.Lerp(-length * 0.5f + 0.1f, length * 0.5f - 0.1f, i / (float)(posts - 1));
                    Vector3 position = center + (alongX ? Vector3.right : Vector3.forward) * offset;
                    Vector3 dimensions = alongX ? new Vector3(0.12f, size.y, size.z + 0.06f) : new Vector3(size.x + 0.06f, size.y, 0.12f);
                    facade.Box(position, dimensions, new Color(0.78f,0.77f,0.74f));
                }
                walls++;
            }
            var ground = new Builder();
            ScatterGround(map, root, ground);
            if (facade.indices.Count == 0 && ground.indices.Count == 0) return;
            var parent = new GameObject("SurfaceDetails");
            parent.transform.SetParent(root, false);
            Save(map.key, parent.transform, "FacadeTrim", facade, materials["concrete"]);
            Save(map.key, parent.transform, "GroundAggregate", ground, materials["ground"]);
            Debug.Log($"BREACH surface detail: {map.key}, {walls} wall sections, {(facade.indices.Count + ground.indices.Count)/3} extra triangles");
        }
        static Vector3 Convert(float[] v) => NativeSpace.ToUnity(new Vector3(v[0],v[1],v[2]));
        static bool Obstructed(MapRoot map, Vector3 point)
        {
            if (map.colliders == null) return false;
            foreach (var c in map.colliders)
            {
                Vector3 a = Convert(c.mn), b = Convert(c.mx);
                Vector3 lo = Vector3.Min(a,b), hi = Vector3.Max(a,b);
                if (point.x > lo.x - 0.15f && point.x < hi.x + 0.15f &&
                    point.z > lo.z - 0.15f && point.z < hi.z + 0.15f && hi.y > point.y + 0.035f)
                    return true;
            }
            return false;
        }
        static void ScatterGround(MapRoot map, Transform root, Builder output)
        {
            var visual = root.Find("VisualMesh");
            if (visual == null) return;
            var floor = visual.Find("ground");
            if (floor == null) return;
            var mesh = floor.GetComponent<MeshFilter>().sharedMesh;
            var vertices = mesh.vertices;
            var indices = mesh.triangles;
            var candidates = new List<int>();
            var areas = new List<float>();
            float total = 0;
            for (int i = 0; i < indices.Length; i += 3)
            {
                var a = vertices[indices[i]]; var b = vertices[indices[i+1]]; var c = vertices[indices[i+2]];
                var cross = Vector3.Cross(b-a,c-a);
                if (cross.y <= 0 || cross.normalized.y < 0.95f || Mathf.Max(a.y,b.y,c.y) > 1f) continue;
                total += cross.magnitude * 0.5f;
                candidates.Add(i); areas.Add(total);
            }
            if (total <= 0) return;
            var random = new System.Random(map.id * 104729 + 971);
            int added = 0;
            for (int attempt = 0; attempt < 6000 && added < 450; attempt++)
            {
                float value = (float)random.NextDouble() * total;
                int index = areas.BinarySearch(value); if (index < 0) index = ~index;
                index = Mathf.Min(index, candidates.Count - 1);
                int t = candidates[index];
                float u = Mathf.Sqrt((float)random.NextDouble()), v = (float)random.NextDouble();
                Vector3 point = vertices[indices[t]] * (1-u) + vertices[indices[t+1]] * (u*(1-v)) + vertices[indices[t+2]] * (u*v);
                if (point.x < map.bounds[0]+1 || point.x > map.bounds[2]-1 ||
                    -point.z < map.bounds[1]+1 || -point.z > map.bounds[3]-1 || Obstructed(map,point)) continue;
                // Keep traversal volumes and water visually clear.
                if (map.waters != null && Array.Exists(map.waters, w => point.x >= w.x0 && point.x <= w.x1 && -point.z >= w.z0 && -point.z <= w.z1)) continue;
                float radius = Mathf.Lerp(0.025f,0.085f,(float)random.NextDouble());
                float shade = Mathf.Lerp(0.48f,0.85f,(float)random.NextDouble());
                output.Stone(point, radius, radius * 0.45f, (float)random.NextDouble()*Mathf.PI*2, new Color(shade,shade*0.96f,shade*0.9f));
                added++;
            }
        }
        internal static void Save(string key, Transform parent, string name, Builder builder, Material material)
        {
            if (builder.indices.Count == 0) return;
            string directory = BMeshImporter.MeshAssetFolder + "/" + key;
            if (!AssetDatabase.IsValidFolder(directory)) AssetDatabase.CreateFolder(BMeshImporter.MeshAssetFolder, key);
            string path = directory + "/" + name + ".asset";
            var mesh = builder.Build(name);
            var existing = AssetDatabase.LoadAssetAtPath<Mesh>(path);
            if (existing != null)
            {
                EditorUtility.CopySerialized(mesh, existing); UnityEngine.Object.DestroyImmediate(mesh);
                mesh = existing; EditorUtility.SetDirty(mesh);
            }
            else AssetDatabase.CreateAsset(mesh,path);
            var go = new GameObject(name) { isStatic = true };
            go.transform.SetParent(parent,false);
            go.AddComponent<MeshFilter>().sharedMesh = mesh;
            go.AddComponent<MeshRenderer>().sharedMaterial = material;
            // Every detail is decorative; no Unity collider is created.
        }
    }
}
