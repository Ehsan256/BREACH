using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Rendering;
namespace Breach
{
 public sealed class NativeSceneRenderer:MonoBehaviour
 {
  sealed class Geometry
  {
   public Mesh mesh;public NativePresentation.Vertex[] native;public uint[] indices;public Vector3[] positions,normals;public Vector2[] uv;public Color[] colors;public int[] triangles;
   public Geometry(int id,int nv,int ni)
   {
    mesh=new Mesh{name="Native mesh "+id,indexFormat=IndexFormat.UInt32};mesh.MarkDynamic();
    native=new NativePresentation.Vertex[nv];indices=new uint[ni];positions=new Vector3[nv];normals=new Vector3[nv];uv=new Vector2[nv];colors=new Color[nv];triangles=new int[ni];
   }
   public void Refresh(int id,bool first)
   {
    if(NativePresentation.breach_mesh_data(id,native,native.Length,indices,indices.Length,out int nv,out int ni)!=1)throw new InvalidOperationException("Native geometry copy failed: "+id);
    for(int i=0;i<nv;i++){positions[i]=NativeSpace.ToUnity(native[i].position);normals[i]=NativeSpace.ToUnity(native[i].normal);if(first){uv[i]=native[i].uv;var c=native[i].color;colors[i]=new Color(c.x,c.y,c.z,1);}}
    mesh.vertices=positions;mesh.normals=normals;
    if(first){mesh.uv=uv;mesh.colors=colors;for(int i=0;i<ni;i+=3){triangles[i]=(int)indices[i];triangles[i+1]=(int)indices[i+2];triangles[i+2]=(int)indices[i+1];}mesh.triangles=triangles;}
    mesh.RecalculateBounds();mesh.RecalculateTangents();
   }
  }
  readonly NativePresentation.Draw[] draws=new NativePresentation.Draw[8192];
  readonly Dictionary<int,Geometry> meshes=new();readonly Dictionary<int,MeshRenderer> renderers=new();
  readonly HashSet<int> used=new();MaterialPropertyBlock properties;
  Material[] materials;int space,layer;
  public int DrawCount{get;private set;}
  public void Initialize(Material[] assets,int viewSpace){properties=new MaterialPropertyBlock();materials=assets;space=viewSpace;layer=LayerMask.NameToLayer(viewSpace==1?"Viewmodel":"Actors");}
  public void Present()
  {
   int count=NativePresentation.breach_scene_draws(draws,draws.Length,space);if(count<0)throw new InvalidOperationException("Native draw capacity/error: "+count);
   used.Clear();DrawCount=count;
   for(int i=0;i<count;i++)
   {
    var draw=draws[i];bool dynamic=(draw.flags&1)!=0;
    if(!meshes.TryGetValue(draw.mesh,out var geometry))
    {
     if(NativePresentation.breach_mesh_data(draw.mesh,null,0,null,0,out int nv,out int ni)!=1)continue;
     if(nv<=0||nv>262144||ni<=0||ni>1500000)throw new InvalidOperationException("Native mesh budget: "+draw.mesh);
     geometry=new Geometry(draw.mesh,nv,ni);geometry.Refresh(draw.mesh,true);meshes.Add(draw.mesh,geometry);
    }
    else if(dynamic)
    {
     if(NativePresentation.breach_mesh_data(draw.mesh,null,0,null,0,out int nv,out int ni)!=1)continue;
     if(nv!=geometry.native.Length||ni!=geometry.indices.Length){Destroy(geometry.mesh);geometry=new Geometry(draw.mesh,nv,ni);geometry.Refresh(draw.mesh,true);meshes[draw.mesh]=geometry;}
     else geometry.Refresh(draw.mesh,false);
    }
    if(!renderers.TryGetValue(draw.key,out var renderer))
    {
     var go=new GameObject("Native "+draw.key,typeof(MeshFilter),typeof(MeshRenderer)){layer=layer};go.transform.SetParent(transform,false);
     renderer=go.GetComponent<MeshRenderer>();renderer.shadowCastingMode=space==1?ShadowCastingMode.Off:ShadowCastingMode.On;
     renderers.Add(draw.key,renderer);
    }
    renderer.gameObject.SetActive(true);renderer.GetComponent<MeshFilter>().sharedMesh=geometry.mesh;
    renderer.sharedMaterial=materials!=null&&draw.material>=0&&draw.material<materials.Length&&materials[draw.material]!=null?materials[draw.material]:materials[0];
    properties.SetColor("_BaseColor",draw.color);renderer.SetPropertyBlock(properties);NativePresentation.Pose(renderer.transform,draw.model);used.Add(draw.key);
   }
   foreach(var pair in renderers)if(!used.Contains(pair.Key))pair.Value.gameObject.SetActive(false);
  }
  void OnDestroy(){foreach(var mesh in meshes.Values)if(mesh.mesh!=null)Destroy(mesh.mesh);}
 }
}
