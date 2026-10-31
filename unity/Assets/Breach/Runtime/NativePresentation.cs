using System;
using System.Runtime.InteropServices;
using System.Text;
using UnityEngine;
namespace Breach
{
 public static class NativePresentation
 {
  const string Dll="mw4_engine";
  [StructLayout(LayoutKind.Sequential)]public struct Vertex{public Vector3 position,normal;public Vector2 uv;public Vector3 color;}
  [StructLayout(LayoutKind.Sequential)]public struct Draw{public int key,mesh,material,flags;public Matrix4x4 model;public Color color;}
  [StructLayout(LayoutKind.Sequential)]public struct Fx{public Vector3 position,velocity;public Color color;public float size,rotation,streak;public int kind;}
  [StructLayout(LayoutKind.Sequential)]public struct Frame
  {
   public uint abi,tick;public int map,mode,state,score,kills,wave,enemies,players,netRole,netStatus,localId,team;
   public float health,armor,time,hitmarker,damageFlash,flashBlind,matchTime;public int grenades,headshots;
  }
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl,CharSet=CharSet.Ansi)]public static extern int breach_asset_root(string path);
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern int breach_game_configure(int mode,int difficulty,int skin);
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern int breach_game_restart();
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern int breach_game_frame(out Frame frame,uint size);
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern int breach_scene_draws([Out]Draw[] draws,int capacity,int space);
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern int breach_mesh_data(int mesh,[Out]Vertex[] vertices,int vcap,[Out]uint[] indices,int icap,out int nv,out int ni);
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern int breach_effects([Out]Fx[] effects,int capacity,int space);
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl,CharSet=CharSet.Ansi)]public static extern int breach_room(int role,int port,string ip,string name);
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]static extern int breach_text(int kind,[Out]byte[] text,int capacity);
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern int breach_audio_start();
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern int breach_audio_read([Out]float[] samples,int count);
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern int breach_settings(float sensitivity,float fov,float master,float sfx,float music,float voice);
  static readonly byte[] TextBuffer=new byte[8192];
  public static string Text(int kind){int count=breach_text(kind,TextBuffer,TextBuffer.Length);return Encoding.UTF8.GetString(TextBuffer,0,Mathf.Max(0,count));}
  public static readonly Matrix4x4 Reflection=Matrix4x4.Scale(new Vector3(1,1,-1));
  public static void Pose(Transform target,Matrix4x4 native)
  {
   Matrix4x4 m=Reflection*native*Reflection;Vector3 x=m.GetColumn(0),y=m.GetColumn(1),z=m.GetColumn(2);
   float sx=x.magnitude,sy=y.magnitude,sz=z.magnitude;if(sx<.00001f||sy<.00001f||sz<.00001f)return;
   if(Vector3.Dot(Vector3.Cross(x,y),z)<0)sx=-sx;
   target.localPosition=m.GetColumn(3);target.localRotation=Quaternion.LookRotation(z/sz,y/sy);target.localScale=new Vector3(sx,sy,sz);
  }
 }
}
