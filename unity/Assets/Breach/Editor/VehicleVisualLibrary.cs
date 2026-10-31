using System;
using System.IO;
using System.Collections.Generic;
using UnityEditor;
using UnityEngine;
namespace Breach.EditorTools
{
 public static class VehicleVisualLibrary
 {
  const string Source="Assets/Breach/Art/Vehicles/CarConcept/PatrolCar.glb";
  const string Prefab="Assets/Breach/Prefabs/Kit/PatrolCar.prefab";
  static GameObject car;
  public static void Prepare()
  {
   AssetDatabase.ImportAsset(Source,ImportAssetOptions.ForceSynchronousImport);
   var source=AssetDatabase.LoadAssetAtPath<GameObject>(Source);
   if(source==null)throw new InvalidDataException("Authored car import missing: "+Source);
   WeaponMaterialLibrary.EnsureFolder("Assets/Breach/Prefabs/Kit");
   var root=new GameObject("Authored patrol car");var instance=(GameObject)PrefabUtility.InstantiatePrefab(source);
   instance.transform.SetParent(root.transform,false);
   string glassPath="Assets/Breach/Art/Vehicles/CarConcept/PatrolGlass.mat";var glass=AssetDatabase.LoadAssetAtPath<Material>(glassPath);
   if(glass==null){glass=new Material(Shader.Find("Universal Render Pipeline/Lit"));AssetDatabase.CreateAsset(glass,glassPath);}
   // URP's baseline glTF importer does not provide the source transmission effect.
   // Use tinted transparent glass so the authored interior stays visible.
   glass.SetColor("_BaseColor",new Color(.08f,.13f,.15f,.45f));glass.SetFloat("_Surface",1);glass.SetFloat("_Blend",0);glass.SetFloat("_SrcBlend",5);glass.SetFloat("_DstBlend",10);glass.SetFloat("_ZWrite",0);glass.SetFloat("_Smoothness",.93f);glass.SetFloat("_Metallic",0);
   glass.SetOverrideTag("RenderType","Transparent");glass.EnableKeyword("_SURFACE_TYPE_TRANSPARENT");glass.renderQueue=3000;EditorUtility.SetDirty(glass);
   var renderers=instance.GetComponentsInChildren<Renderer>();
   foreach(var renderer in renderers){var materials=renderer.sharedMaterials;for(int i=0;i<materials.Length;i++)if(materials[i]!=null&&materials[i].name=="Glass")materials[i]=glass;renderer.sharedMaterials=materials;PrefabUtility.RecordPrefabInstancePropertyModifications(renderer);}
   var bounds=renderers[0].bounds;
   foreach(var renderer in renderers)bounds.Encapsulate(renderer.bounds);
   // Normalize to a native sedan's collision envelope; scale per placement below.
   instance.transform.localPosition=new Vector3(-bounds.center.x,-bounds.min.y,-bounds.center.z);
   root.transform.localScale=new Vector3(1/bounds.size.x,1/bounds.size.y,1/bounds.size.z);
   foreach(var collider in root.GetComponentsInChildren<Collider>())UnityEngine.Object.DestroyImmediate(collider);
   car=PrefabUtility.SaveAsPrefabAsset(root,Prefab);UnityEngine.Object.DestroyImmediate(root);
  }
  public static void Build(MapRoot map,Transform parent,IReadOnlyDictionary<string,Material> materials)
  {
   if(map.vehicles==null)return;
   var group=new GameObject("AuthoredVehicles");group.transform.SetParent(parent,false);int count=0;
   var sourceMeshes=new List<Mesh>();var sourceIds=new List<int>();
   BMeshImporter.Load(Path.Combine(Application.streamingAssetsPath,"maps",map.mesh),sourceMeshes,sourceIds);
   foreach(var v in map.vehicles)
   {
    // This source is a passenger car. Trucks/jeeps remain until suitable authored models exist.
    if(v.kind!=0)continue;
    var placement=new GameObject("Sedan "+count++);placement.transform.SetParent(group.transform,false);
    var go=(GameObject)PrefabUtility.InstantiatePrefab(car);go.name="Detailed sedan";go.transform.SetParent(placement.transform,false);
    go.transform.localPosition=NativeSpace.ToUnity(new Vector3(v.position[0],v.position[1],v.position[2]));
    go.transform.localRotation=Quaternion.Euler(0,-v.yaw*Mathf.Rad2Deg,0);
    go.transform.localScale=Vector3.Scale(car.transform.localScale,new Vector3(v.size[0],v.size[1],v.size[2]));
    var distant=new GameObject("Distant native sedan");distant.transform.SetParent(placement.transform,false);
    for(int m=0;m<sourceMeshes.Count;m++)
    {
     int id=sourceIds[m];if(id<0||id>=7||v.count[id]<=0)continue;
     var mesh=Compact(sourceMeshes[m],v.start[id],v.count[id]);
     string path=$"Assets/Breach/Art/Meshes/{map.key}/sedan_{count}_{id}_lod.asset";
     var existing=AssetDatabase.LoadAssetAtPath<Mesh>(path);
     if(existing!=null){EditorUtility.CopySerialized(mesh,existing);UnityEngine.Object.DestroyImmediate(mesh);EditorUtility.SetDirty(existing);mesh=existing;}else AssetDatabase.CreateAsset(mesh,path);
     var part=new GameObject(BMeshImporter.MatKeys[id],typeof(MeshFilter),typeof(MeshRenderer));part.transform.SetParent(distant.transform,false);
     part.GetComponent<MeshFilter>().sharedMesh=mesh;part.GetComponent<MeshRenderer>().sharedMaterial=materials[BMeshImporter.MatKeys[id]];
    }
    var lod=placement.AddComponent<LODGroup>();lod.SetLODs(new[]{new LOD(.035f,go.GetComponentsInChildren<Renderer>()),new LOD(.001f,distant.GetComponentsInChildren<Renderer>())});lod.RecalculateBounds();
    foreach(var t in placement.GetComponentsInChildren<Transform>())GameObjectUtility.SetStaticEditorFlags(t.gameObject,StaticEditorFlags.BatchingStatic|StaticEditorFlags.OccludeeStatic);
   }
   foreach(var mesh in sourceMeshes)UnityEngine.Object.DestroyImmediate(mesh);
   Debug.Log($"BREACH authored vehicles: {map.key}, {count} sedan replacements; native collider records retained.");
  }
  static Mesh Compact(Mesh source,int start,int count)
  {
   var old=source.triangles;var positions=source.vertices;var normals=source.normals;var uv=source.uv;var colors=source.colors;
   var remap=new Dictionary<int,int>();var vertices=new List<Vector3>();var ns=new List<Vector3>();var uvs=new List<Vector2>();var cs=new List<Color>();var triangles=new List<int>();
   for(int i=start;i<start+count;i++)
   {
    int index=old[i];if(!remap.TryGetValue(index,out int mapped)){mapped=vertices.Count;remap.Add(index,mapped);vertices.Add(positions[index]);ns.Add(normals[index]);uvs.Add(uv[index]);cs.Add(colors[index]);}triangles.Add(mapped);
   }
   var mesh=new Mesh{name="Distant sedan"};mesh.SetVertices(vertices);mesh.SetNormals(ns);mesh.SetUVs(0,uvs);mesh.SetColors(cs);mesh.SetTriangles(triangles,0);mesh.RecalculateBounds();mesh.RecalculateTangents();return mesh;
  }
 }
}
