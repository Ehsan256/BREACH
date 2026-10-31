using System;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Breach.EditorTools
{
    public static class WorldVisualChecks
    {
        static void Check(bool value, string message)
        { if (!value) throw new InvalidOperationException("BREACH visual check: " + message); }
        public static void Run()
        {
            QualitySettings.SetQualityLevel(2,true);
            var shader = Shader.Find("Breach/World Surface");
            Check(shader != null && shader.isSupported, "world shader support");
            foreach (string key in BMeshImporter.MatKeys.Take(6))
            {
                string root = WorldMaterialLibrary.TextureRoot + "/" + key;
                var mat = AssetDatabase.LoadAssetAtPath<Material>($"Assets/Breach/Art/Materials/MAT_{key}.mat");
                Check(mat.shader == shader, key + ": expected vertex-tinted URP shader");
                foreach (string property in new[] { "_BaseMap", "_BumpMap", "_MetallicGlossMap", "_ParallaxMap" })
                    Check(mat.GetTexture(property) != null, key + ": missing " + property);
                var normal = (TextureImporter)AssetImporter.GetAtPath(root + "/normal.jpg");
                var color = (TextureImporter)AssetImporter.GetAtPath(root + "/color.jpg");
                Check(normal.textureType == TextureImporterType.NormalMap && !normal.sRGBTexture && normal.streamingMipmaps, key + ": normal import");
                Check(color.sRGBTexture && color.maxTextureSize == 2048, key + ": 2K color import");
                var rough = Read(root + "/rough.jpg");
                var mask = Read(root + "/metallic-smoothness.png");
                Check(rough.width == 2048 && mask.width == rough.width, key + ": mask dimensions");
                for (int i = 0; i < 16; i++)
                {
                    int x = (i * 137) % rough.width, y = (i * 251) % rough.height;
                    var r = rough.GetPixel(x,y); var p = mask.GetPixel(x,y);
                    Check(Mathf.Abs(p.a - (1-r.r)) <= 1.1f/255, key + ": inverted roughness packing");
                    if (key != "metal") Check(p.r == 0, key + ": dielectric incorrectly metallic");
                }
                UnityEngine.Object.DestroyImmediate(rough); UnityEngine.Object.DestroyImmediate(mask);
            }
            int scenes = 0, triangles = 0;
            foreach (var path in Directory.GetFiles("Assets/Breach/Scenes/Maps", "*.unity"))
            {
                var scene = EditorSceneManager.OpenScene(path);
                var root = scene.GetRootGameObjects().First(g => g.name.StartsWith("MAP_"));
                var details = root.transform.Find("SurfaceDetails");
                if (details != null)
                {
                    Check(details.GetComponentsInChildren<Collider>(true).Length == 0, path + ": decorative colliders");
                    int count = details.GetComponentsInChildren<MeshFilter>().Sum(m => m.sharedMesh.triangles.Length/3);
                    Check(count < 20000, path + ": geometry budget exceeded");
                    triangles += count;
                }
                foreach (var filter in root.GetComponentsInChildren<MeshFilter>())
                    if(!filter.transform.IsChildOf(root.transform.Find("AuthoredVehicles"))) Check(filter.sharedMesh.tangents.Length == filter.sharedMesh.vertexCount, path + ": missing tangent basis");
                foreach(var lod in root.GetComponentsInChildren<LODGroup>())
                {
                    var levels=lod.GetLODs();Check(levels.Length==2&&levels[0].renderers.Length>0&&levels[1].renderers.Length>0,path+": vehicle LODs missing");
                    int near=levels[0].renderers.Sum(r=>r.GetComponent<MeshFilter>().sharedMesh.triangles.Length/3);
                    int far=levels[1].renderers.Sum(r=>r.GetComponent<MeshFilter>().sharedMesh.triangles.Length/3);
                    Check(near>10000&&far<near/5,path+": vehicle distance triangle budget");
                    Check(lod.GetComponentsInChildren<Collider>(true).Length==0,path+": authored vehicle adds gameplay collider");
                }
                scenes++;
            }
            BatchShot.RenderMaterialReview();
            Check(!ShaderUtil.ShaderHasError(shader), "shader compilation error after rendering");
            Debug.Log($"BREACH visual checks PASS: six 2K PBR sets, color/normal import, smoothness packing, {scenes} maps, {triangles} decorative triangles total, rendered shader.");
        }
        static Texture2D Read(string path)
        {
            var tex = new Texture2D(2,2,TextureFormat.RGBA32,false,true);
            Check(tex.LoadImage(File.ReadAllBytes(path)), path);
            return tex;
        }
    }
}
