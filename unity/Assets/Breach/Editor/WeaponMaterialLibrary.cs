using System;
using System.IO;
using UnityEditor;
using UnityEngine;

namespace Breach.EditorTools
{
    public static class WeaponMaterialLibrary
    {
        static readonly string[] Names = { "Nitride", "BrushedSteel", "Polymer", "Checkering", "Anodized", "BluedSteel", "Wood", "Blade" };
        static readonly float[] Roughness = { 0.48f,0.24f,0.78f,0.83f,0.4f,0.32f,0.42f,0.18f };
        static readonly float[] Metallic = { 0.65f,1f,0f,0f,0.75f,0.85f,0f,1f };
        static readonly int[,] Kinds = {
            {0,2,4},{0,2,2},{5,0,4},{5,2,0},{7,3,0},{5,2,0},{0,2,4},
            {0,2,2},{5,6,0},{5,3,3},{4,2,0},{0,2,0},{5,2,0},{4,2,0}
        };
        static readonly Material[] Materials = new Material[8];
        public static void Prepare()
        {
            EnsureFolder("Assets/Breach/Art/Textures/Weapons");
            EnsureFolder("Assets/Breach/Art/Materials/Weapons");
            for (int kind = 0; kind < Names.Length; kind++)
            {
                string prefix = "Assets/Breach/Art/Textures/Weapons/" + Names[kind];
                if (!File.Exists(prefix + "_color.png") || !File.Exists(prefix + "_normal.png") || !File.Exists(prefix + "_mask.png")) Generate(kind,prefix);
                foreach (string channel in new[] { "color", "normal", "mask" }) Configure(prefix + "_" + channel + ".png",channel);
                string path = "Assets/Breach/Art/Materials/Weapons/" + Names[kind] + ".mat";
                var material = AssetDatabase.LoadAssetAtPath<Material>(path);
                if (material == null) { material = new Material(Shader.Find("Breach/World Surface")); AssetDatabase.CreateAsset(material,path); }
                material.shader = Shader.Find("Breach/World Surface");
                material.SetColor("_BaseColor",Color.white);
                material.SetTexture("_BaseMap",AssetDatabase.LoadAssetAtPath<Texture2D>(prefix+"_color.png"));
                material.SetTexture("_BumpMap",AssetDatabase.LoadAssetAtPath<Texture2D>(prefix+"_normal.png"));
                material.SetTexture("_MetallicGlossMap",AssetDatabase.LoadAssetAtPath<Texture2D>(prefix+"_mask.png"));
                material.SetFloat("_Smoothness",1f); material.SetFloat("_BumpScale",0.7f);
                material.EnableKeyword("_NORMALMAP"); material.EnableKeyword("_METALLICSPECGLOSSMAP");
                material.DisableKeyword("_PARALLAXMAP"); material.DisableKeyword("_OCCLUSIONMAP");
                EditorUtility.SetDirty(material); Materials[kind] = material;
            }
        }
        public static Material ForSlot(int weapon, int slot, bool action = false)
        {
            if (action && weapon == 9) return Materials[1];
            return Materials[slot < 3 ? Kinds[weapon,slot] : 2];
        }
        static float Hash(int x,int y,int seed)
        {
            unchecked { uint h=(uint)(x*374761393+y*668265263+seed*104729); h=(h^(h>>13))*1274126177; return (h^(h>>16))/4294967295f; }
        }
        static float Height(int x,int y,int kind)
        {
            float grain = Hash(x&1023,y&1023,kind)*0.06f;
            float u=(x&1023)/1024f, v=(y&1023)/1024f;
            if(kind==2) { float a=Mathf.Sin(u*Mathf.PI*128),b=Mathf.Sin(v*Mathf.PI*128); return grain+0.55f*Mathf.Max(0,a*b); }
            if(kind==3) return grain+0.3f*Mathf.Abs(Mathf.Sin((u+v)*Mathf.PI*64))+0.3f*Mathf.Abs(Mathf.Sin((u-v)*Mathf.PI*64));
            if(kind==6) return grain+0.1f*Mathf.Sin(u*260+Mathf.Sin(v*18)*2);
            return grain+(kind==1||kind==7?0.08f:0.025f)*Mathf.Sin(v*Mathf.PI*512);
        }
        static byte Byte(float value) => (byte)Mathf.RoundToInt(Mathf.Clamp01(value)*255);
        static void Generate(int kind,string prefix)
        {
            const int size=1024;
            var color=new Color32[size*size];var normal=new Color32[color.Length];var mask=new Color32[color.Length];
            for(int y=0;y<size;y++) for(int x=0;x<size;x++)
            {
                int i=y*size+x;float h=Height(x,y,kind),noise=Hash(x,y,kind+13);
                float value=0.8f+0.18f*h;
                color[i]=new Color32(Byte(value),Byte(kind==6?value*0.88f:value),Byte(kind==6?value*0.72f:value),255);
                Vector3 n=new Vector3((Height(x-1,y,kind)-Height(x+1,y,kind))*2,
                    (Height(x,y-1,kind)-Height(x,y+1,kind))*2,1).normalized;
                normal[i]=new Color32(Byte(n.x*0.5f+0.5f),Byte(n.y*0.5f+0.5f),Byte(n.z*0.5f+0.5f),255);
                float rough=Roughness[kind]+(noise-0.5f)*0.12f+(0.25f-h)*0.08f;
                mask[i]=new Color32(Byte(Metallic[kind]),0,0,Byte(1-rough));
            }
            Write(prefix+"_color.png",color,false);Write(prefix+"_normal.png",normal,true);Write(prefix+"_mask.png",mask,true);
        }
        static void Write(string path,Color32[] pixels,bool linear)
        {
            var tex=new Texture2D(1024,1024,TextureFormat.RGBA32,false,linear);
            tex.SetPixels32(pixels); File.WriteAllBytes(path,tex.EncodeToPNG());UnityEngine.Object.DestroyImmediate(tex);
        }
        static void Configure(string path,string channel)
        {
            AssetDatabase.ImportAsset(path);
            var importer=(TextureImporter)AssetImporter.GetAtPath(path);
            bool normal=channel=="normal", srgb=channel=="color";
            var type=normal?TextureImporterType.NormalMap:TextureImporterType.Default;
            if(importer.textureType==type&&importer.sRGBTexture==srgb&&importer.maxTextureSize==1024&&importer.streamingMipmaps) return;
            importer.textureType=type;importer.sRGBTexture=srgb;importer.maxTextureSize=1024;
            importer.mipmapEnabled=true;importer.streamingMipmaps=true;importer.anisoLevel=8;
            importer.wrapMode=TextureWrapMode.Repeat;importer.textureCompression=TextureImporterCompression.CompressedHQ;
            importer.isReadable=false;importer.SaveAndReimport();
        }
        public static void EnsureFolder(string folder)
        {
            string current="Assets";
            foreach(string part in folder.Split('/'))
            {
                if(part=="Assets")continue;
                string next=current+"/"+part;
                if(!AssetDatabase.IsValidFolder(next))AssetDatabase.CreateFolder(current,part);
                current=next;
            }
        }
    }
}
