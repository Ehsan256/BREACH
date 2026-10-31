using System.IO;
using UnityEditor;
using UnityEngine;
using UnityEngine.Rendering;
namespace Breach.EditorTools
{
 public static class EffectMaterialLibrary
 {
  public static Material[] Materials;
  public static void Prepare()
  {
   string folder="Assets/Breach/Rendering/Effects";WeaponMaterialLibrary.EnsureFolder(folder);Materials=new Material[17];
   for(int i=0;i<17;i++)
   {
    bool additive=i>=7&&i<14,decal=i>=14;int kind=decal?i-14:i%7;string texPath=folder+"/"+(decal?"decal_":"sprite_")+kind+".png";
    if(!File.Exists(texPath))
    {
     const int size=128;var tex=new Texture2D(size,size,TextureFormat.RGBA32,false,true);var pixels=new Color32[size*size];
     for(int y=0;y<size;y++)for(int x=0;x<size;x++)
     {
      float u=(x+.5f)/size*2-1,v=(y+.5f)/size*2-1,r=Mathf.Sqrt(u*u+v*v),angle=Mathf.Atan2(v,u);
      float alpha=decal?Mathf.Clamp01((.85f-r)*4):Mathf.Pow(Mathf.Clamp01(1-r),2);
      if(!decal&&kind==1)alpha=Mathf.Clamp01((.12f/(Mathf.Abs(u)+.04f)+.12f/(Mathf.Abs(v)+.04f))*(1-r));
      if(!decal&&kind==4)alpha=Mathf.Clamp01(1-Mathf.Abs(r-.65f)*10);
      if((decal&&kind!=1)||(!decal&&(kind==2||kind==3||kind==5)))alpha*=Mathf.Clamp01(.65f+.25f*Mathf.Sin(angle*7+r*17)+.2f*Mathf.Sin(u*29+v*21));
      pixels[y*size+x]=new Color32(255,255,255,(byte)(Mathf.Clamp01(alpha)*255));
     }
     tex.SetPixels32(pixels);File.WriteAllBytes(texPath,tex.EncodeToPNG());UnityEngine.Object.DestroyImmediate(tex);AssetDatabase.ImportAsset(texPath);
     var importer=(TextureImporter)AssetImporter.GetAtPath(texPath);importer.alphaIsTransparency=true;importer.wrapMode=TextureWrapMode.Clamp;importer.mipmapEnabled=true;importer.SaveAndReimport();
    }
    string path=folder+"/FX_"+i+".mat";var mat=AssetDatabase.LoadAssetAtPath<Material>(path);
    if(mat==null){mat=new Material(Shader.Find("Universal Render Pipeline/Particles/Unlit"));AssetDatabase.CreateAsset(mat,path);}
    mat.SetTexture("_BaseMap",AssetDatabase.LoadAssetAtPath<Texture2D>(texPath));mat.SetColor("_BaseColor",Color.white);mat.SetFloat("_Surface",1);mat.SetFloat("_ZWrite",0);mat.SetFloat("_Cull",0);
    mat.SetFloat("_SrcBlend",(float)BlendMode.SrcAlpha);mat.SetFloat("_DstBlend",(float)(additive?BlendMode.One:BlendMode.OneMinusSrcAlpha));
    mat.EnableKeyword("_SURFACE_TYPE_TRANSPARENT");mat.renderQueue=decal?2990:3000;mat.SetOverrideTag("RenderType","Transparent");EditorUtility.SetDirty(mat);Materials[i]=mat;
   }
   AssetDatabase.SaveAssets();
  }
 }
}
