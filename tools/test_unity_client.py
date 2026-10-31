"""Headless checks of the actual native Unity client ABI, including loopback peers."""
import ctypes as c
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import time
ROOT=Path(__file__).resolve().parents[1]
class Input(c.Structure):_fields_=[("buttons",c.c_uint32),("x",c.c_float),("y",c.c_float)]
class Camera(c.Structure):_fields_=[("abi",c.c_uint32),("tick",c.c_uint32),("values",c.c_float*13),("flags",c.c_uint32)]
class Draw(c.Structure):_fields_=[("key",c.c_int32),("mesh",c.c_int32),("material",c.c_int32),("flags",c.c_int32),("values",c.c_float*20)]
class Vertex(c.Structure):_fields_=[("values",c.c_float*11)]
class Fx(c.Structure):_fields_=[("values",c.c_float*13),("kind",c.c_int32)]
class Frame(c.Structure):
 _fields_=[("abi",c.c_uint32),("tick",c.c_uint32)]+[(name,c.c_int32)for name in ("map","mode","state","score","kills","wave","enemies","players","role","status","id","team")]+[(name,c.c_float)for name in ("health","armor","time","hitmarker","damage","blind","matchTime")]+[("grenades",c.c_int32),("headshots",c.c_int32)]
assert c.sizeof(Frame)==92 and c.sizeof(Draw)==96 and c.sizeof(Vertex)==44 and c.sizeof(Fx)==56

def library():
 d=c.CDLL(str(ROOT/"build_unity/mw4_engine.dll"))
 d.breach_asset_root.argtypes=[c.c_char_p]
 d.breach_preview_step.argtypes=[c.c_float,c.POINTER(Input),c.POINTER(Camera)]
 d.breach_scene_draws.argtypes=[c.POINTER(Draw),c.c_int,c.c_int]
 d.breach_mesh_data.argtypes=[c.c_int,c.POINTER(Vertex),c.c_int,c.POINTER(c.c_uint32),c.c_int,c.POINTER(c.c_int),c.POINTER(c.c_int)]
 d.breach_effects.argtypes=[c.POINTER(Fx),c.c_int,c.c_int]
 d.breach_audio_read.argtypes=[c.POINTER(c.c_float),c.c_int]
 d.breach_room.argtypes=[c.c_int,c.c_int,c.c_char_p,c.c_char_p]
 assert d.breach_asset_root(str(ROOT/"unity/Assets/StreamingAssets/NativeAssets").encode())==1
 return d

def frame(d):
 f=Frame();assert d.breach_game_frame(c.byref(f),92)==1;return f

def step(d,n,buttons=0):
 out=Camera()
 for _ in range(n):assert d.breach_preview_step(1/120,c.byref(Input(buttons,0,0)),c.byref(out))==1
 return out

def geometry(d,id):
 nv=c.c_int();ni=c.c_int();assert d.breach_mesh_data(id,None,0,None,0,c.byref(nv),c.byref(ni))==1, id
 assert 0<nv.value<=262144 and 0<ni.value<=1500000
 v=(Vertex*nv.value)();i=(c.c_uint32*ni.value)()
 assert d.breach_mesh_data(id,v,nv.value,i,ni.value,c.byref(nv),c.byref(ni))==1
 assert max(i)<nv.value
 assert all(math.isfinite(x)for p in v for x in p.values)
 return nv.value,ni.value

def peer(role,port):
 d=library();assert d.breach_preview_create(0)==1
 try:
  assert d.breach_game_configure(0 if role==1 else 2,1,role-1)==1
  assert d.breach_room(role,port,b"127.0.0.1",b"UNITY_HOST"if role==1 else b"UNITY_JOIN")==1
  maximum=0;remote=0;draws=(Draw*8192)()
  for _ in range(720):
   step(d,1);f=frame(d);maximum=max(maximum,f.players)
   count=d.breach_scene_draws(draws,8192,0)
   remote=max(remote,sum(512*1024<=x.key<600*1024 for x in draws[:max(0,count)]))
   time.sleep(1/120)
  assert maximum>=2,(role,"peer count",maximum)
  assert remote>0,(role,"remote animation channel")
  print(json.dumps({"role":role,"max_players":maximum,"remote_draws":remote,"status":frame(d).status}),flush=True)
 finally:d.breach_preview_destroy()

def main():
 d=library()
 assert d.breach_preview_create(0)==1
 try:
  for mode in (2,0,3):
   assert d.breach_game_configure(mode,1,0)==1
   step(d,360);draws=(Draw*8192)()
   count=d.breach_scene_draws(draws,8192,1);assert count==4
   for draw in draws[:count]:geometry(d,draw.mesh)
   count=d.breach_scene_draws(draws,8192,0);assert count>=0
   if mode!=2:assert frame(d).enemies>0 and count>0
   for draw in draws[:count]:assert all(math.isfinite(x)for x in draw.values)
   for id in set(x.mesh for x in draws[:count]):geometry(d,id)
   print("PASS modes/AI/actor geometry/hands",mode,flush=True)
  for creature in range(9):geometry(d,300000+creature)
  print("PASS nine authored creature variants",flush=True)
  assert d.breach_game_configure(2,1,0)==1
  assert d.breach_audio_start()==44100
  step(d,1,1<<10);data=(c.c_float*8192)();assert d.breach_audio_read(data,8192)==8192
  assert sum(abs(x)for x in data)>1
  assert all(math.isfinite(x)and abs(x)<=1.01 for x in data)
  effects=(Fx*4096)();assert d.breach_effects(effects,4096,0)+d.breach_effects(effects,4096,1)>0
  assert d.breach_audio_read(data,3)==0
  print("PASS native stereo audio, firing FX and PCM validation",flush=True)
 finally:d.breach_preview_destroy()
 with tempfile.TemporaryDirectory(prefix="breach-lan-")as temp:
  paths=[Path(temp)/"host.txt",Path(temp)/"join.txt"]
  with paths[0].open("w")as host,paths[1].open("w")as client:
   server=subprocess.Popen([sys.executable,__file__,"--peer","1","39417"],stdout=host,stderr=subprocess.STDOUT,cwd=ROOT)
   time.sleep(.4)
   join=subprocess.Popen([sys.executable,__file__,"--peer","2","39417"],stdout=client,stderr=subprocess.STDOUT,cwd=ROOT)
   try:
    codes=[server.wait(timeout=35),join.wait(timeout=35)]
   finally:
    if server.poll()is None:server.terminate()
    if join.poll()is None:join.terminate()
  for path in paths:print(path.read_text(),flush=True)
  assert codes==[0,0],codes
 print("PASS Unity client native ABI, geometry, animation, audio, FX and two-process LAN",flush=True)

if __name__=="__main__":
 if len(sys.argv)>1 and sys.argv[1]=="--peer":peer(int(sys.argv[2]),int(sys.argv[3]))
 else:main()
