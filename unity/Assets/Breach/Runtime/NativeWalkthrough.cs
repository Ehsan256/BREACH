using System;
using System.IO;
using System.Runtime.InteropServices;
using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.SceneManagement;
namespace Breach
{
 public sealed class NativeWalkthrough:MonoBehaviour
 {
  static readonly int[] ShopKeys={19,21,22,23,24,25};
  static readonly Key[] WeaponKeys={Key.Digit1,Key.Digit2,Key.Digit3,Key.Digit4,Key.Digit5,Key.Digit6,Key.Digit7,Key.Digit8,Key.Digit9,Key.Digit0};
  static readonly Key[] Actions={Key.W,Key.S,Key.A,Key.D,Key.Space,Key.LeftCtrl,Key.LeftShift,Key.R,Key.G,Key.V,Key.None,Key.None,Key.None,Key.I,Key.B,Key.N,Key.H,Key.Y,Key.None,Key.E,Key.F,Key.U,Key.O,Key.UpArrow,Key.DownArrow,Key.Enter,Key.Tab};
  public int mapId;public GameObject[] weaponPrefabs;public Material[] actorMaterials,effectMaterials;
  NativeWeaponPresenter weapons;NativeSceneRenderer actors,hands;NativeFxRenderer worldFx,viewFx;NativeGameUI ui;NativeAudioOutput audio;
  uint pendingButtons;
  public void Command(uint buttons){pendingButtons|=buttons;}
  Camera view;Light torch;bool ownsSession;string error;public bool Paused{get;private set;}public NativePresentation.Frame Frame{get;private set;}
  public NativeWeaponPresenter Weapons=>weapons;
  [StructLayout(LayoutKind.Sequential)]public struct InputFrame{public uint buttons;public float mouseX,mouseY;}
  [StructLayout(LayoutKind.Sequential)]public struct Snapshot{public uint abi,tick;public Vector3 player,camera,forward,up;public float fov;public uint flags;}
  const string Dll="mw4_engine";
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern uint breach_preview_abi();
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern int breach_preview_create(int map);
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern void breach_preview_destroy();
  [DllImport(Dll,CallingConvention=CallingConvention.Cdecl)]public static extern int breach_preview_step(float dt,ref InputFrame input,out Snapshot snapshot);
  void Start()
  {
   try
   {
    QualitySettings.SetQualityLevel(Mathf.Clamp(PlayerPrefs.GetInt("quality",0),0,2),true);
    if(breach_preview_abi()!=1||Marshal.SizeOf<Snapshot>()!=64||Marshal.SizeOf<NativePresentation.Frame>()!=92)throw new InvalidOperationException("Native bridge ABI mismatch");
    string root=Application.streamingAssetsPath+"/NativeAssets";
    if(!Directory.Exists(root))throw new DirectoryNotFoundException("Native presentation assets missing; re-import map data.");
    if(NativePresentation.breach_asset_root(root)!=1)throw new InvalidOperationException("Native asset root unavailable");
    bool continuing=ClientLaunchState.KeepSession;ClientLaunchState.KeepSession=false;
    if(!continuing&&breach_preview_create(mapId)!=1)throw new InvalidOperationException("Native session could not start");ownsSession=true;
    if(!continuing&&ClientLaunchState.AutoDeploy&&NativePresentation.breach_game_configure(ClientLaunchState.Mode,ClientLaunchState.Difficulty,ClientLaunchState.Skin)!=1)throw new InvalidOperationException("Mode not supported on this map");
    var go=new GameObject("Native Player Camera",typeof(Camera),typeof(AudioListener));go.transform.SetParent(transform,false);
    view=go.GetComponent<Camera>();view.nearClipPlane=.05f;view.farClipPlane=400;view.tag="MainCamera";
    weapons=go.AddComponent<NativeWeaponPresenter>();weapons.Initialize(view,weaponPrefabs);
    var world=new GameObject("Native Actors");world.transform.SetParent(transform,false);actors=world.AddComponent<NativeSceneRenderer>();actors.Initialize(actorMaterials,0);
    var hand=new GameObject("Native Hands");hand.transform.SetParent(view.transform,false);hands=hand.AddComponent<NativeSceneRenderer>();hands.Initialize(actorMaterials,1);
    worldFx=world.AddComponent<NativeFxRenderer>();worldFx.Initialize(effectMaterials,0);
    viewFx=hand.AddComponent<NativeFxRenderer>();viewFx.Initialize(effectMaterials,1);
    audio=gameObject.AddComponent<NativeAudioOutput>();audio.Initialize();
    var light=new GameObject("Player Flashlight",typeof(Light));light.transform.SetParent(view.transform,false);torch=light.GetComponent<Light>();
    torch.type=LightType.Spot;torch.range=26;torch.spotAngle=55;torch.intensity=4;torch.shadows=UnityEngine.LightShadows.None;torch.enabled=false;
    var input=new InputFrame();if(breach_preview_step(0,ref input,out var initial)!=1)throw new InvalidOperationException("Native snapshot failed");Apply(initial);
    ui=gameObject.AddComponent<NativeGameUI>();ui.Initialize(this,view);
    Pause(!ClientLaunchState.AutoDeploy&&!continuing);ClientLaunchState.AutoDeploy=false;
   }catch(Exception e){Fail(e);}
  }
  void Update()
  {
   if(!ownsSession||view==null)return;
   var keyboard=Keyboard.current;var mouse=Mouse.current;
   if(keyboard!=null&&keyboard.escapeKey.wasPressedThisFrame)Pause(!Paused);
   bool controls=!Paused&&(ui==null||!ui.ShopVisible)&&Application.isFocused&&Cursor.lockState==CursorLockMode.Locked;
   if(!controls&&Frame.netRole==0&&Paused&&pendingButtons==0)return;
   var input=new InputFrame();
   try
   {
    if(controls)
    {
     if(keyboard!=null)
     {
      for(int i=0;i<Actions.Length;i++)if(Actions[i]!=Key.None&&keyboard[Actions[i]].isPressed)input.buttons|=1u<<i;
      if(keyboard.cKey.isPressed)input.buttons|=1u<<5;
      for(int i=0;i<WeaponKeys.Length;i++)if(keyboard[WeaponKeys[i]].wasPressedThisFrame)NativeWeaponPresenter.breach_preview_select_weapon(i);
      if(keyboard.qKey.wasPressedThisFrame)for(int i=1;i<=14;i++)if(NativeWeaponPresenter.breach_preview_select_weapon((weapons.Equipped+i)%14)==1)break;
      if(keyboard.fKey.wasPressedThisFrame)torch.enabled=!torch.enabled;
     }
     if(mouse!=null){if(mouse.leftButton.isPressed)input.buttons|=1u<<10;if(mouse.rightButton.isPressed)input.buttons|=1u<<11;var delta=mouse.delta.ReadValue();input.mouseX=delta.x;input.mouseY=-delta.y;}
    }
    if(ui!=null&&ui.ShopVisible&&keyboard!=null)foreach(int index in ShopKeys)if(keyboard[Actions[index]].isPressed)input.buttons|=1u<<index;
    input.buttons|=pendingButtons;pendingButtons=0;
    if(breach_preview_step(Time.unscaledDeltaTime,ref input,out var snapshot)!=1)throw new InvalidOperationException("Native simulation step failed");
    Apply(snapshot);
    if(Frame.map!=mapId&&Frame.netRole!=0){ClientLaunchState.KeepSession=true;SceneManager.LoadScene(ClientLaunchState.Scene(Frame.map));}
   }catch(Exception e){Fail(e);}
  }
  void Apply(Snapshot snapshot)
  {
   view.transform.SetPositionAndRotation(NativeSpace.ToUnity(snapshot.camera),Quaternion.LookRotation(NativeSpace.ToUnity(snapshot.forward),NativeSpace.ToUnity(snapshot.up)));
   view.fieldOfView=snapshot.fov;weapons.Present();actors.Present();hands.Present();worldFx.Present();viewFx.Present();
   if(NativePresentation.breach_game_frame(out var frame,92)!=1)throw new InvalidOperationException("Native HUD snapshot failed");Frame=frame;
  }
  public void Pause(bool paused){Paused=paused;Cursor.lockState=paused?CursorLockMode.None:CursorLockMode.Locked;Cursor.visible=paused;if(ui!=null)ui.ShowPause(paused);}
  void OnApplicationFocus(bool focus){if(!focus&&ownsSession)Pause(true);}
  void OnApplicationQuit(){ClientLaunchState.KeepSession=false;}
  void OnDisable(){if(audio!=null)audio.enabled=false;if(ownsSession){if(!ClientLaunchState.KeepSession)breach_preview_destroy();ownsSession=false;}Cursor.lockState=CursorLockMode.None;Cursor.visible=true;}
  void Fail(Exception e){error=e.Message;Debug.LogError("Native presentation: "+error,this);if(audio!=null)audio.enabled=false;if(ownsSession){breach_preview_destroy();ownsSession=false;}ClientLaunchState.KeepSession=false;Pause(true);}
  void OnGUI(){if(error!=null)GUI.Label(new Rect(16,16,Screen.width-32,100),error);}
 }
}
