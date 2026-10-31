using System;
using System.IO;
using UnityEditor;
using UnityEngine;

namespace Breach.EditorTools
{
 public static class PresentationAssetLibrary
 {
  public static Material[] Materials;
  const string Root="Assets/Breach/Art/Characters";
  public static void Prepare()
  {
   string repo=Directory.GetParent(Application.dataPath).Parent.FullName;
   string source=Path.Combine(repo,"assets");
   CopyTree(source+"/sfx",Application.streamingAssetsPath+"/NativeAssets/sfx");
   CopyTree(source+"/operators/models",Application.streamingAssetsPath+"/NativeAssets/operators/models");
   foreach(string config in Directory.GetFiles(source+"/extraction","*.cfg"))Copy(config,Application.streamingAssetsPath+"/NativeAssets/extraction/"+Path.GetFileName(config));
   CopyTree(source+"/extraction/audio",Application.streamingAssetsPath+"/NativeAssets/extraction/audio");
   foreach(string file in Directory.GetFiles(source+"/extraction/creatures","*.bwm"))Copy(file,Application.streamingAssetsPath+"/NativeAssets/extraction/creatures/"+Path.GetFileName(file));
   Copy(source+"/extraction/creatures/combat_sockets.json",Application.streamingAssetsPath+"/NativeAssets/extraction/creatures/combat_sockets.json");
   CopyTree(source+"/extraction/creatures/licenses",Root+"/Creatures/licenses");
   CopyTree(source+"/operators/textures",Root+"/Operators");
   CopyTree(source+"/extraction/creatures/textures",Root+"/Creatures");
   foreach(string name in new[]{"LICENSES.txt","sources.json","models.json"})
    if(File.Exists(source+"/extraction/creatures/"+name))Copy(source+"/extraction/creatures/"+name,Root+"/Creatures/"+name);
   Copy(source+"/operators/ASSET_SOURCES.md",Root+"/Operators/ASSET_SOURCES.md");
   AssetDatabase.Refresh();
   WeaponMaterialLibrary.EnsureFolder(Root+"/Materials");
   foreach(string file in Directory.GetFiles(Root,"*.png",SearchOption.AllDirectories))
   {
    var importer=AssetImporter.GetAtPath(file.Replace('\\','/'))as TextureImporter;if(importer==null)continue;
    bool normal=file.Contains("_normal"),data=normal||file.Contains("_rough")||file.Contains("_mask");
    var type=normal?TextureImporterType.NormalMap:TextureImporterType.Default;
    if(importer.textureType==type&&importer.sRGBTexture==!data&&importer.maxTextureSize==2048&&importer.streamingMipmaps)continue;
    importer.textureType=type;importer.sRGBTexture=!data;importer.mipmapEnabled=true;importer.streamingMipmaps=true;
    importer.maxTextureSize=2048;importer.anisoLevel=4;importer.alphaIsTransparency=!data;
    importer.textureCompression=TextureImporterCompression.CompressedHQ;importer.isReadable=false;importer.SaveAndReimport();
   }
   Materials=new Material[302];
   for(int i=0;i<11;i++)Materials[i]=Make("Actor_"+i,null,null,null,i==8||i==9?.45f:0);
   string cloth=WorldMaterialLibrary.TextureRoot+"/sand";
   foreach(int slot in new[]{1,2,6,301})Materials[slot]=Make("Cloth_"+slot,cloth+"/color.jpg",cloth+"/normal.jpg",cloth+"/metallic-smoothness.png",0);
   Materials[3]=WeaponMaterialLibrary.ForSlot(1,1);Materials[4]=Materials[3];Materials[5]=Materials[3];Materials[7]=Materials[3];
   Materials[8]=WeaponMaterialLibrary.ForSlot(0,0);Materials[9]=WeaponMaterialLibrary.ForSlot(9,0);Materials[300]=Materials[3];
   string[] operators={"ghost_head","price_head","soap_head","farah_head","farah_wrap"};
   for(int i=0;i<operators.Length;i++)Materials[100+i]=Make(operators[i],Root+"/Operators/"+operators[i]+".png",null,null,0,true);
   string[] creatures={"thin","horror_red","thin","thin","horror_olive","thin","horror_pale","thin","horror_red"};
   for(int i=0;i<creatures.Length;i++)
   {
    string stem=Root+"/Creatures/"+creatures[i],rough=stem+"_rough.png",mask=stem+"_mask.png";
    if(File.Exists(rough)&&!File.Exists(mask))
    {
     var tex=new Texture2D(2,2,TextureFormat.RGBA32,false,true);tex.LoadImage(File.ReadAllBytes(rough));
     var pixels=tex.GetPixels32();for(int p=0;p<pixels.Length;p++)pixels[p]=new Color32(0,0,0,(byte)(255-pixels[p].r));
     tex.SetPixels32(pixels);File.WriteAllBytes(mask,tex.EncodeToPNG());UnityEngine.Object.DestroyImmediate(tex);AssetDatabase.ImportAsset(mask);
     var imp=(TextureImporter)AssetImporter.GetAtPath(mask);imp.sRGBTexture=false;imp.mipmapEnabled=true;imp.streamingMipmaps=true;imp.maxTextureSize=2048;imp.SaveAndReimport();
    }
    Materials[200+i]=Make("Creature_"+i,stem+"_albedo.png",File.Exists(stem+"_normal.png")?stem+"_normal.png":null,File.Exists(mask)?mask:null,0);
   }
   AssetDatabase.SaveAssets();
  }
  static Material Make(string name,string color,string normal,string mask,float metal,bool alpha=false)
  {
   string path=Root+"/Materials/"+name+".mat";var mat=AssetDatabase.LoadAssetAtPath<Material>(path);
   if(mat==null){mat=new Material(Shader.Find("Breach/World Surface"));AssetDatabase.CreateAsset(mat,path);}
   mat.SetColor("_BaseColor",Color.white);mat.SetFloat("_Smoothness",mask!=null?1:.35f);mat.SetFloat("_Metallic",metal);
   if(color!=null&&color.StartsWith(Root)){mat.SetTextureScale("_BaseMap",new Vector2(1,-1));mat.SetTextureOffset("_BaseMap",Vector2.up);}
   mat.SetTexture("_BaseMap",color!=null?AssetDatabase.LoadAssetAtPath<Texture2D>(color):Texture2D.whiteTexture);
   if(normal!=null){mat.SetTexture("_BumpMap",AssetDatabase.LoadAssetAtPath<Texture2D>(normal));mat.SetFloat("_BumpScale",.65f);mat.EnableKeyword("_NORMALMAP");}
   if(mask!=null){mat.SetTexture("_MetallicGlossMap",AssetDatabase.LoadAssetAtPath<Texture2D>(mask));mat.EnableKeyword("_METALLICSPECGLOSSMAP");}
   if(alpha){mat.SetFloat("_AlphaClip",1);mat.SetFloat("_Cutoff",.35f);mat.EnableKeyword("_ALPHATEST_ON");}
   EditorUtility.SetDirty(mat);return mat;
  }
  static void Copy(string source,string target)
  {
   Directory.CreateDirectory(Path.GetDirectoryName(target));
   if(!File.Exists(target)||File.GetLastWriteTimeUtc(target)<File.GetLastWriteTimeUtc(source))File.Copy(source,target,true);
  }
  static void CopyTree(string source,string target)
  {if(!Directory.Exists(source))return;foreach(string file in Directory.GetFiles(source,"*",SearchOption.AllDirectories))Copy(file,target+file.Substring(source.Length));}
 }
}
