using System.Collections.Generic;
using UnityEditor;
using UnityEngine;
namespace Breach.EditorTools
{
 public static class BuildingVisualUpgrades
 {
  public static void Build(MapRoot map,Transform root,IReadOnlyDictionary<string,Material> materials)
  {
   if(map.buildings==null||map.buildings.Length==0)return;
   var skin=new SurfaceGeometryDetails.Builder();var frames=new SurfaceGeometryDetails.Builder();var glass=new SurfaceGeometryDetails.Builder();var litGlass=new SurfaceGeometryDetails.Builder();var roofs=new SurfaceGeometryDetails.Builder();
   int windows=0;
   foreach(var building in map.buildings)
   {
    Vector3 center=NativeSpace.ToUnity(new Vector3(building.center[0],building.center[1],building.center[2]));
    Vector3 size=new Vector3(building.size[0],building.size[1],building.size[2]);
    int rows=Mathf.Clamp(Mathf.FloorToInt(size.y/3.1f),1,10);
    for(int side=0;side<4;side++)
    {
     bool alongX=side<2;float sign=side%2==0?1:-1,width=alongX?size.x:size.z;
     Vector3 face=center+new Vector3(alongX?0:sign*(size.x*.5f+.045f),0,alongX?sign*(size.z*.5f+.045f):0);
     var tint=new Color(building.color[0],building.color[1],building.color[2]);
     skin.Box(face,alongX?new Vector3(width,size.y,.02f):new Vector3(.02f,size.y,width),tint);
     int columns=Mathf.Clamp(Mathf.FloorToInt(width/2.5f),1,12);
     for(int row=0;row<rows;row++)
     {
      float y=center.y-size.y*.5f+(row+.5f)*size.y/rows;
      for(int col=0;col<columns;col++)
      {
       if(windows>=1600)break;
       float across=-width*.5f+(col+.5f)*width/columns;
       Vector3 pos=center+new Vector3(alongX?across:sign*(size.x*.5f+.055f),y-center.y,alongX?sign*(size.z*.5f+.055f):across);
       Vector3 dimensions=alongX?new Vector3(width/columns*.68f,1.6f,.065f):new Vector3(.065f,1.6f,width/columns*.68f);
       if((windows*17+row*7+col*3)%11<2)litGlass.Box(pos,dimensions,Color.white);else glass.Box(pos,dimensions,new Color(.68f,.77f,.83f));
       Vector3 sill=pos-Vector3.up*.84f;
       frames.Box(sill,alongX?new Vector3(dimensions.x+.18f,.12f,.2f):new Vector3(.2f,.12f,dimensions.z+.18f),new Color(.65f,.66f,.64f));windows++;
      }
      Vector3 band=center+new Vector3(alongX?0:sign*(size.x*.5f+.06f),y-center.y-1.15f,alongX?sign*(size.z*.5f+.06f):0);
      frames.Box(band,alongX?new Vector3(width+.15f,.14f,.15f):new Vector3(.15f,.14f,width+.15f),new Color(.75f,.75f,.72f));
     }
    }
    Vector3 roof=center+Vector3.up*(size.y*.5f+.35f);
    roofs.Box(roof,new Vector3(Mathf.Min(size.x*.45f,3),.7f,Mathf.Min(size.z*.4f,2)),new Color(.5f,.53f,.53f));
    frames.Box(center+Vector3.up*(size.y*.5f+.08f),new Vector3(size.x+.16f,.16f,size.z+.16f),new Color(.75f,.75f,.72f));
   }
   string path="Assets/Breach/Art/Materials/FacadeGlass.mat";var material=AssetDatabase.LoadAssetAtPath<Material>(path);
   if(material==null){material=new Material(Shader.Find("Universal Render Pipeline/Lit"));AssetDatabase.CreateAsset(material,path);}
   material.SetColor("_BaseColor",new Color(.13f,.21f,.26f));material.SetFloat("_Metallic",.35f);material.SetFloat("_Smoothness",.85f);EditorUtility.SetDirty(material);
   string litPath="Assets/Breach/Art/Materials/FacadeLitGlass.mat";var lit=AssetDatabase.LoadAssetAtPath<Material>(litPath);
   if(lit==null){lit=new Material(Shader.Find("Universal Render Pipeline/Lit"));AssetDatabase.CreateAsset(lit,litPath);}
   lit.SetColor("_BaseColor",new Color(.3f,.24f,.15f));lit.SetFloat("_Smoothness",.7f);lit.SetColor("_EmissionColor",new Color(.6f,.42f,.19f));lit.EnableKeyword("_EMISSION");EditorUtility.SetDirty(lit);
   var parent=new GameObject("BuildingUpgrades");parent.transform.SetParent(root,false);
   SurfaceGeometryDetails.Save(map.key,parent.transform,"FacadeSurface",skin,materials["concrete"]);
   SurfaceGeometryDetails.Save(map.key,parent.transform,"FacadeFrames",frames,materials["concrete"]);
   SurfaceGeometryDetails.Save(map.key,parent.transform,"FacadeWindows",glass,material);
   SurfaceGeometryDetails.Save(map.key,parent.transform,"LitFacadeWindows",litGlass,lit);
   SurfaceGeometryDetails.Save(map.key,parent.transform,"RoofServices",roofs,materials["metal"]);
   Debug.Log($"BREACH building upgrade: {map.key}, {map.buildings.Length} buildings, {windows} modeled window/sill assemblies.");
  }
 }
}
