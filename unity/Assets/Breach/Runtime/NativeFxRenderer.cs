using System;
using System.Collections.Generic;
using UnityEngine;
namespace Breach
{
 public sealed class NativeFxRenderer:MonoBehaviour
 {
  readonly NativePresentation.Fx[] native=new NativePresentation.Fx[4096];readonly ParticleSystem.Particle[] particles=new ParticleSystem.Particle[4096];
  ParticleSystem[] systems;int space;Mesh quad;Material lineMaterial;readonly List<LineRenderer> lines=new();
  public int ParticleCount{get;private set;}
  public void Initialize(Material[] materials,int viewSpace)
  {
   if(materials==null||materials.Length!=17)throw new InvalidOperationException("Particle materials missing; re-import map data");
   space=viewSpace;lineMaterial=materials[7];systems=new ParticleSystem[31];quad=new Mesh();quad.vertices=new[]{new Vector3(-.5f,-.5f,0),new Vector3(.5f,-.5f,0),new Vector3(.5f,.5f,0),new Vector3(-.5f,.5f,0)};
   quad.uv=new[]{Vector2.zero,Vector2.right,Vector2.one,Vector2.up};quad.triangles=new[]{0,1,2,0,2,3};quad.RecalculateNormals();
   for(int i=0;i<systems.Length;i++)
   {
    var go=new GameObject("Native FX "+i,typeof(ParticleSystem));go.transform.SetParent(transform,false);go.layer=LayerMask.NameToLayer(space==1?"Viewmodel":"VFX");
    var ps=go.GetComponent<ParticleSystem>();var main=ps.main;main.playOnAwake=false;main.loop=false;main.maxParticles=4096;main.simulationSpace=ParticleSystemSimulationSpace.Local;main.simulationSpeed=0;main.startSpeed=0;
    var emission=ps.emission;emission.enabled=false;var shape=ps.shape;shape.enabled=false;
    var renderer=ps.GetComponent<ParticleSystemRenderer>();renderer.sharedMaterial=materials[i>=28?14+i-28:i%14];renderer.shadowCastingMode=UnityEngine.Rendering.ShadowCastingMode.Off;
    renderer.localBounds=new Bounds(Vector3.zero,Vector3.one*(space==1?10:1000));
    if(i>=14){renderer.renderMode=ParticleSystemRenderMode.Mesh;renderer.mesh=quad;renderer.alignment=ParticleSystemRenderSpace.World;main.startRotation3D=true;}
    ps.Play();ps.Pause();systems[i]=ps;
   }
  }
  public void Present()
  {
   int count=NativePresentation.breach_effects(native,native.Length,space);ParticleCount=count;
   int lineCount=0;
   for(int i=0;i<count;i++)if((native[i].kind&1024)==0&&native[i].streak>0)
   {
    var p=native[i];if(lineCount>=128)break;
    if(lineCount==lines.Count){var go=new GameObject("Native tracer",typeof(LineRenderer));go.transform.SetParent(transform,false);go.layer=LayerMask.NameToLayer(space==1?"Viewmodel":"VFX");var line=go.GetComponent<LineRenderer>();line.useWorldSpace=false;line.sharedMaterial=lineMaterial;line.positionCount=2;line.shadowCastingMode=UnityEngine.Rendering.ShadowCastingMode.Off;lines.Add(line);}
    var renderer=lines[lineCount++];renderer.enabled=true;Vector3 position=NativeSpace.ToUnity(p.position),velocity=NativeSpace.ToUnity(p.velocity);
    renderer.SetPosition(0,position);renderer.SetPosition(1,position-velocity.normalized*p.streak);renderer.startWidth=Mathf.Max(.002f,p.size*.3f);renderer.endWidth=renderer.startWidth*.3f;renderer.startColor=renderer.endColor=p.color;
   }
   for(int i=lineCount;i<lines.Count;i++)lines[i].enabled=false;
   for(int group=0;group<systems.Length;group++)
   {
    int n=0;
    for(int i=0;i<count;i++)
    {
     var p=native[i];bool decal=(p.kind&1024)!=0;int kind=decal?28+(p.kind&255):(p.kind&255)+((p.kind&256)!=0?7:0)+((p.kind&512)!=0?14:0);if(kind!=group||(!decal&&p.streak>0))continue;
     var particle=new ParticleSystem.Particle{position=NativeSpace.ToUnity(p.position),startColor=p.color,startSize=Mathf.Max(.002f,p.size),remainingLifetime=1,startLifetime=1,rotation=p.rotation*Mathf.Rad2Deg};
     if((p.kind&512)!=0&&!decal)particle.rotation3D=(Quaternion.LookRotation(Vector3.up)*Quaternion.Euler(0,0,p.rotation*Mathf.Rad2Deg)).eulerAngles;
     if(decal){Vector3 normal=NativeSpace.ToUnity(p.velocity);particle.rotation3D=(Quaternion.LookRotation(normal)*Quaternion.Euler(0,0,p.rotation*Mathf.Rad2Deg)).eulerAngles;}
     particles[n++]=particle;
    }
    systems[group].SetParticles(particles,n);
   }
  }
  void OnDestroy(){if(quad!=null)Destroy(quad);}
 }
}
