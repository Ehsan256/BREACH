using System;
using System.IO;
using UnityEditor;
using UnityEngine;

namespace Breach.EditorTools
{
    public static class WorldMaterialLibrary
    {
        public const string TextureRoot = "Assets/Breach/Art/Textures/World";
        static readonly string[] Keys = { "ground", "asphalt", "concrete", "metal", "wood", "sand" };

        public static void Prepare()
        {
            foreach (string key in Keys)
            {
                string dir = TextureRoot + "/" + key;
                foreach (string channel in new[] { "color", "normal", "rough", "height", "ao", "metallic" })
                {
                    string path = dir + "/" + channel + ".jpg";
                    if (!File.Exists(path))
                    {
                        if (channel == "ao" || channel == "metallic") continue;
                        throw new FileNotFoundException("Run python tools/fetch_unity_materials.py before importing maps.", path);
                    }
                    ConfigureTexture(path, channel == "color", channel == "normal");
                }
                PackMask(dir, key == "metal");
            }
        }
        static void ConfigureTexture(string path, bool srgb, bool normal)
        {
            AssetDatabase.ImportAsset(path);
            var importer = (TextureImporter)AssetImporter.GetAtPath(path);
            var desiredType = normal ? TextureImporterType.NormalMap : TextureImporterType.Default;
            if (importer.textureType == desiredType && importer.sRGBTexture == srgb &&
                importer.maxTextureSize == 2048 && importer.streamingMipmaps && importer.anisoLevel == 8 &&
                !importer.isReadable && importer.textureCompression == TextureImporterCompression.CompressedHQ) return;
            importer.textureType = desiredType;
            importer.sRGBTexture = srgb;
            importer.maxTextureSize = 2048;
            importer.mipmapEnabled = true;
            importer.streamingMipmaps = true;
            importer.anisoLevel = 8;
            importer.wrapMode = TextureWrapMode.Repeat;
            importer.textureCompression = TextureImporterCompression.CompressedHQ;
            importer.isReadable = false;
            if (normal) importer.flipGreenChannel = false; // supplied source is OpenGL/+Y
            importer.SaveAndReimport();
        }
        static Texture2D ReadLinear(string path)
        {
            var tex = new Texture2D(2, 2, TextureFormat.RGBA32, false, true);
            if (!tex.LoadImage(File.ReadAllBytes(path))) throw new InvalidDataException(path);
            return tex;
        }
        static void PackMask(string dir, bool metal)
        {
            // URP Lit expects metallic in R and smoothness in A, not roughness.
            string path = dir + "/metallic-smoothness.png";
            string roughPath = dir + "/rough.jpg", metalPath = dir + "/metallic.jpg";
            if (!File.Exists(path) || File.GetLastWriteTimeUtc(path) < File.GetLastWriteTimeUtc(roughPath) ||
                (File.Exists(metalPath) && File.GetLastWriteTimeUtc(path) < File.GetLastWriteTimeUtc(metalPath)))
            {
                var rough = ReadLinear(roughPath);
                var metalMap = File.Exists(metalPath) ? ReadLinear(metalPath) : null;
                var pixels = rough.GetPixels32();
                var metallic = metalMap != null ? metalMap.GetPixels32() : null;
                if (metalMap != null && (metalMap.width != rough.width || metalMap.height != rough.height))
                    throw new InvalidDataException("Mask dimensions differ: " + dir);
                for (int i = 0; i < pixels.Length; i++)
                    pixels[i] = new Color32(metal ? (metallic != null ? metallic[i].r : (byte)170) : (byte)0,
                        0, 0, (byte)(255 - pixels[i].r));
                var packed = new Texture2D(rough.width, rough.height, TextureFormat.RGBA32, false, true);
                packed.SetPixels32(pixels);
                File.WriteAllBytes(path, packed.EncodeToPNG());
                UnityEngine.Object.DestroyImmediate(rough);
                if (metalMap != null) UnityEngine.Object.DestroyImmediate(metalMap);
                UnityEngine.Object.DestroyImmediate(packed);
            }
            ConfigureTexture(path, false, false);
        }
        public static void Configure(Material material, string key)
        {
            var shader = Shader.Find("Breach/World Surface");
            if (shader == null) throw new InvalidOperationException("BREACH world surface shader missing");
            material.shader = shader;
            material.SetColor("_BaseColor", Color.white); // native vertices already carry object tint + baked AO
            if (Array.IndexOf(Keys, key) < 0) return;
            string dir = TextureRoot + "/" + key;
            material.SetTexture("_BaseMap", AssetDatabase.LoadAssetAtPath<Texture2D>(dir + "/color.jpg"));
            material.SetTexture("_BumpMap", AssetDatabase.LoadAssetAtPath<Texture2D>(dir + "/normal.jpg"));
            material.SetTexture("_MetallicGlossMap", AssetDatabase.LoadAssetAtPath<Texture2D>(dir + "/metallic-smoothness.png"));
            material.SetTexture("_ParallaxMap", AssetDatabase.LoadAssetAtPath<Texture2D>(dir + "/height.jpg"));
            material.SetFloat("_Smoothness", 1f);
            material.SetFloat("_Metallic", 1f);
            material.SetFloat("_BumpScale", key == "concrete" ? 1.1f : 0.9f);
            material.SetFloat("_Parallax", key == "ground" ? 0.025f : key == "wood" ? 0.018f : 0.012f);
            material.EnableKeyword("_NORMALMAP");
            material.EnableKeyword("_PARALLAXMAP");
            material.EnableKeyword("_METALLICSPECGLOSSMAP");
            string aoPath = dir + "/ao.jpg";
            if (File.Exists(aoPath))
            {
                material.SetTexture("_OcclusionMap", AssetDatabase.LoadAssetAtPath<Texture2D>(aoPath));
                material.SetFloat("_OcclusionStrength", 0.65f);
                material.EnableKeyword("_OCCLUSIONMAP");
            }
            EditorUtility.SetDirty(material);
        }
    }
}
