using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UI;
using UnityEngine.InputSystem;
using UnityEngine.EventSystems;
using UnityEngine.InputSystem.UI;
using UnityEngine.SceneManagement;
using UnityEngine.Rendering.Universal;
namespace Breach
{
 public sealed class NativeGameUI:MonoBehaviour
 {
  static readonly string[] ModeNames={"SURVIVAL","DEATHMATCH","PRACTICE","ZOMBIE","EXTRACTION"};
  Camera interfaceCamera;RectTransform canvasRect;
  NativeWalkthrough owner;Font font;GameObject menu,shade;Text health,ammo,mode,feed,objective,status,crosshair,death;
  Image damage,blind;Dropdown maps,modes,difficulty,skin,quality;InputField playerName,ip,port;Slider sensitivity,fov,master,sfx,music,voice;
  GameObject shop;Text shopText,scoreboard,grenadeText;string bannerCache;
  public bool ShopVisible=>shop!=null&&shop.activeSelf;
  bool initialized;
  float nextText;string feedCache,objectiveCache,roomCache;
  public bool MenuVisible=>menu!=null&&menu.activeSelf;
  public void Initialize(NativeWalkthrough client,Camera world)
  {
   owner=client;font=Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf");
   if(EventSystem.current==null){var events=new GameObject("UI Events",typeof(EventSystem),typeof(InputSystemUIInputModule));events.GetComponent<InputSystemUIInputModule>().AssignDefaultActions();events.transform.SetParent(transform,false);}
   var go=new GameObject("BREACH Interface",typeof(RectTransform),typeof(Canvas),typeof(GraphicRaycaster));go.layer=5;go.transform.SetParent(transform,false);
   var canvas=go.GetComponent<Canvas>();canvas.renderMode=RenderMode.WorldSpace;
   var uiCamera=new GameObject("UI Camera",typeof(Camera)).GetComponent<Camera>();uiCamera.transform.SetParent(world.transform,false);uiCamera.cullingMask=1<<5;uiCamera.nearClipPlane=.01f;uiCamera.farClipPlane=10;uiCamera.orthographic=true;interfaceCamera=uiCamera;
   var data=uiCamera.GetUniversalAdditionalCameraData();data.renderType=CameraRenderType.Overlay;data.antialiasing=AntialiasingMode.FastApproximateAntialiasing;data.renderPostProcessing=true;
   world.cullingMask&=~(1<<5);world.GetUniversalAdditionalCameraData().cameraStack.Add(uiCamera);canvas.worldCamera=uiCamera;
   // A separate orthographic projection keeps HUD coordinates independent of native FOV/ADS.
   canvasRect=go.GetComponent<RectTransform>();canvasRect.SetParent(uiCamera.transform,false);canvasRect.localPosition=Vector3.forward;canvasRect.localScale=Vector3.one;canvasRect.sizeDelta=new Vector2(1366,768);
   var content=new GameObject("Interface layout",typeof(RectTransform)){layer=5};var root=content.GetComponent<RectTransform>();root.SetParent(canvasRect,false);root.anchorMin=root.anchorMax=new Vector2(.5f,.5f);root.sizeDelta=new Vector2(1366,768);root.anchoredPosition=Vector2.zero;
   Layout(world.aspect);
   damage=FullImage(canvasRect,"Damage",new Color(.65f,.015f,.01f,0));damage.raycastTarget=false;
   blind=FullImage(canvasRect,"Flash",Color.clear);blind.raycastTarget=false;
   health=Label(root,"",24,690,400,60,22);ammo=Label(root,"",980,680,360,70,30);ammo.alignment=TextAnchor.UpperRight;
   mode=Label(root,"",24,18,900,40,20);feed=Label(root,"",24,70,700,160,18);objective=Label(root,"",330,710,700,40,17);objective.alignment=TextAnchor.MiddleCenter;
   crosshair=Label(root,"+",668,367,30,32,25);crosshair.alignment=TextAnchor.MiddleCenter;
   death=Label(root,"",350,280,666,100,30);death.alignment=TextAnchor.MiddleCenter;
   shade=FullImage(canvasRect,"Pause shade",new Color(.025f,.035f,.042f,.88f)).gameObject;
   content.transform.SetAsLastSibling();
   menu=Widget(root,"Menu",323,24,720,720).gameObject;var panel=menu.AddComponent<Image>();panel.color=new Color(.07f,.09f,.1f,.97f);
   var parent=menu.GetComponent<RectTransform>();Label(parent,"BREACH",24,18,400,42,32);Label(parent,"DEPLOY / SESSION",24,63,500,28,16);
   Label(parent,"MAP",24,110,100,28,15);maps=Drop(parent,140,106,550,30,Array.ConvertAll(ClientLaunchState.Maps,m=>m.key.Replace('_',' ')));maps.value=Array.FindIndex(ClientLaunchState.Maps,m=>m.id==owner.mapId);
   Label(parent,"MODE",24,150,100,28,15);modes=Drop(parent,140,146,550,30,new[]{"Survival","Deathmatch","Practice","Zombie","Blackwater Extraction"});modes.value=ClientLaunchState.Mode;
   Label(parent,"DIFFICULTY",24,190,110,28,15);difficulty=Drop(parent,140,186,230,30,new[]{"Recruit","Regular","Veteran","Elite"});difficulty.value=ClientLaunchState.Difficulty;
   skin=Drop(parent,390,186,300,30,new[]{"Ghost","Price","Soap","Farah"});skin.value=ClientLaunchState.Skin;
   Label(parent,"PLAYER",24,230,100,28,15);playerName=Input(parent,140,226,230,"PLAYER");ip=Input(parent,390,226,190,"127.0.0.1");port=Input(parent,592,226,98,"25900");
   Button(parent,"DEPLOY / RESTART",24,273,325,36,Deploy);Button(parent,"RESUME",365,273,325,36,Resume);
   Button(parent,"HOST LAN",24,321,210,34,()=>Room(1));Button(parent,"JOIN LAN",252,321,210,34,()=>Room(2));Button(parent,"LEAVE LAN",480,321,210,34,()=>{NativePresentation.breach_room(0,25900,"","");status.text="Left LAN session";});
   quality=Drop(parent,24,368,210,30,new[]{"Low","Medium","High"});quality.value=QualitySettings.GetQualityLevel();quality.onValueChanged.AddListener(i=>{QualitySettings.SetQualityLevel(i,true);PlayerPrefs.SetInt("quality",i);});
   Button(parent,"CREDITS",252,368,210,30,()=>{status.text="Car Concept: Eric Chadwick / Darmstadt Graphics Group, 2024 (CC BY 4.0).\nCreature, material and audio credits: ThirdPartyNotices.txt beside the player.";});
   Button(parent,"QUIT",480,368,210,30,Quit);
   sensitivity=Setting(parent,"Sensitivity",413,.1f,3,PlayerPrefs.GetFloat("sensitivity",1));fov=Setting(parent,"Field of view",449,60,110,PlayerPrefs.GetFloat("fov",80));
   master=Setting(parent,"Master",485,0,1,PlayerPrefs.GetFloat("master",.85f));sfx=Setting(parent,"Effects",521,0,1,PlayerPrefs.GetFloat("sfx",.9f));music=Setting(parent,"Music",557,0,1,PlayerPrefs.GetFloat("music",.5f));voice=Setting(parent,"Voice",593,0,1,PlayerPrefs.GetFloat("voice",.8f));
   status=Label(parent,"",24,638,666,65,14);status.supportRichText=false;
   shop=Widget(root,"Upgrade shop",393,90,580,590).gameObject;shop.AddComponent<Image>().color=new Color(.07f,.1f,.11f,.98f);
   var shopParent=shop.GetComponent<RectTransform>();shopText=Label(shopParent,"",24,20,530,460,18);
   Button(shopParent,"UP",24,490,90,34,()=>owner.Command(1u<<23));Button(shopParent,"DOWN",128,490,90,34,()=>owner.Command(1u<<24));
   Button(shopParent,"BUY",232,490,140,34,()=>owner.Command(1u<<25));Button(shopParent,"CLOSE",386,490,168,34,()=>owner.Command(1u<<19));
   Button(shopParent,"AUTO-UPGRADE",24,538,530,30,()=>owner.Command(1u<<22));shop.SetActive(false);
   scoreboard=Label(root,"",393,180,580,380,22);scoreboard.alignment=TextAnchor.MiddleCenter;
   grenadeText=Label(root,"",24,736,900,26,14);
   foreach(var slider in new[]{sensitivity,fov,master,sfx,music,voice})slider.onValueChanged.AddListener(_=>ApplySettings());ApplySettings();initialized=true;
  }
  public void Layout(float aspect)
  {
   if(interfaceCamera==null)return;aspect=Mathf.Max(.5f,aspect);interfaceCamera.aspect=aspect;interfaceCamera.orthographicSize=Mathf.Max(384,683/aspect);canvasRect.sizeDelta=new Vector2(interfaceCamera.orthographicSize*2*aspect,interfaceCamera.orthographicSize*2);
  }
  void LateUpdate(){if(Camera.main!=null)Layout(Camera.main.aspect);}
  public void ShowPause(bool paused){if(menu!=null){menu.SetActive(paused);shade.SetActive(paused);}}
  public void Resume(){owner.Pause(false);}
  void Update()
  {
   if(!initialized||owner==null||owner.Weapons==null)return;var f=owner.Frame;var w=owner.Weapons.State;
   health.text=$"HEALTH {Mathf.CeilToInt(f.health)}   ARMOR {Mathf.CeilToInt(f.armor)}";
   ammo.text=$"{ClientLaunchState.WeaponName((int)w.weapon)}   {w.magazine:00} / {w.reserve:000}";
   mode.text=$"{ModeNames[Mathf.Clamp(f.mode,0,4)]}   WAVE {f.wave}   HOSTILES {f.enemies}   SCORE {f.score}   KILLS {f.kills}";
   crosshair.enabled=!owner.Paused&&w.ads<.4f;crosshair.color=f.hitmarker>0?new Color(1,.3f,.2f):Color.white;
   damage.color=new Color(.65f,.015f,.01f,Mathf.Clamp01(f.damageFlash)*.35f);blind.color=new Color(1,1,1,Mathf.Clamp01(f.flashBlind));
   death.text=f.state==3?(f.mode==4?"DOWN\nAwait rescue or restart from the session menu":"YOU DIED\nClick to respawn or restart from the session menu"):bannerCache;
   if(Time.unscaledTime>=nextText)
   {
    nextText=Time.unscaledTime+.15f;feedCache=NativePresentation.Text(0);objectiveCache=NativePresentation.Text(2);roomCache=NativePresentation.Text(1);bannerCache=NativePresentation.Text(5);
    feed.text=feedCache;objective.text=objectiveCache;grenadeText.text=NativePresentation.Text(6);if(f.netRole!=0&&status!=null)status.text=roomCache;
    string upgrade=NativePresentation.Text(3);bool show=upgrade.Length>0&&!owner.Paused;
    if(show!=shop.activeSelf){shop.SetActive(show);Cursor.lockState=show||owner.Paused?CursorLockMode.None:CursorLockMode.Locked;Cursor.visible=show||owner.Paused;}
    shopText.text=upgrade;
   }
   scoreboard.text=Keyboard.current!=null&&Keyboard.current.tabKey.isPressed?(f.netRole!=0?roomCache:$"SOLO   KILLS {f.kills}   HEADSHOTS {f.headshots}   SCORE {f.score}"):"";
  }
  void Deploy()
  {
   try
   {
    var map=ClientLaunchState.Maps[maps.value];ClientLaunchState.Mode=modes.value;ClientLaunchState.Difficulty=difficulty.value;ClientLaunchState.Skin=skin.value;
    if(modes.value==4&&map.key!="blackwater"){status.text="Select Blackwater for Extraction mode.";return;}
    if(owner.Frame.netRole!=0&&map.id!=owner.mapId){status.text="Leave the LAN session before selecting another map.";return;}
    if(map.id!=owner.mapId){ClientLaunchState.AutoDeploy=true;SceneManager.LoadScene(ClientLaunchState.Scene(map.id));return;}
    if(NativePresentation.breach_game_configure(modes.value,difficulty.value,skin.value)!=1)throw new InvalidOperationException("Mode could not start");Resume();
   }catch(Exception e){status.text=e.Message;}
  }
  void Room(int role)
  {
   if(!int.TryParse(port.text,out int number)||number<1024||number>65535){status.text="Enter a UDP port between 1024 and 65535.";return;}
   if(role==1&&NativePresentation.breach_game_configure(modes.value==2?0:modes.value,difficulty.value,skin.value)!=1){status.text="Mode/map combination unavailable.";return;}
   if(NativePresentation.breach_room(role,number,ip.text,playerName.text)!=1){status.text="Could not open the LAN session. Check the address and port.";return;}Resume();
  }
  void ApplySettings()
  {
   if(voice==null)return;NativePresentation.breach_settings(sensitivity.value,fov.value,master.value,sfx.value,music.value,voice.value);
   PlayerPrefs.SetFloat("sensitivity",sensitivity.value);PlayerPrefs.SetFloat("fov",fov.value);PlayerPrefs.SetFloat("master",master.value);PlayerPrefs.SetFloat("sfx",sfx.value);PlayerPrefs.SetFloat("music",music.value);PlayerPrefs.SetFloat("voice",voice.value);
  }
  void Quit()
  {
   #if UNITY_EDITOR
   UnityEditor.EditorApplication.isPlaying=false;
   #else
   Application.Quit();
   #endif
  }
  RectTransform Widget(Transform parent,string name,float x,float y,float width,float height)
  {
   var go=new GameObject(name,typeof(RectTransform)){layer=5};var r=go.GetComponent<RectTransform>();r.SetParent(parent,false);r.anchorMin=r.anchorMax=new Vector2(0,1);r.pivot=new Vector2(0,1);r.anchoredPosition=new Vector2(x,-y);r.sizeDelta=new Vector2(width,height);return r;
  }
  Text Label(Transform parent,string value,float x,float y,float width,float height,int size)
  {
   var r=Widget(parent,"Text",x,y,width,height);var text=r.gameObject.AddComponent<Text>();text.font=font;text.fontSize=size;text.color=new Color(.92f,.94f,.9f);text.text=value;text.supportRichText=false;text.raycastTarget=false;return text;
  }
  Image FullImage(Transform parent,string name,Color color)
  {
   var r=Widget(parent,name,0,0,0,0);r.anchorMin=Vector2.zero;r.anchorMax=Vector2.one;r.offsetMin=r.offsetMax=Vector2.zero;var image=r.gameObject.AddComponent<Image>();image.color=color;return image;
  }
  void Button(Transform parent,string value,float x,float y,float width,float height,UnityEngine.Events.UnityAction click)
  {
   var r=Widget(parent,value,x,y,width,height);var image=r.gameObject.AddComponent<Image>();image.color=new Color(.18f,.24f,.25f);var button=r.gameObject.AddComponent<Button>();button.targetGraphic=image;button.onClick.AddListener(click);
   var text=Label(r,value,0,0,width,height,16);text.alignment=TextAnchor.MiddleCenter;
  }
  InputField Input(Transform parent,float x,float y,float width,string value)
  {
   var r=Widget(parent,"Input",x,y,width,30);var bg=r.gameObject.AddComponent<Image>();bg.color=new Color(.12f,.15f,.16f);var input=r.gameObject.AddComponent<InputField>();input.targetGraphic=bg;input.textComponent=Label(r,"",8,2,width-16,27,16);input.text=value;input.characterLimit=48;return input;
  }
  Dropdown Drop(Transform parent,float x,float y,float width,float height,string[] options)
  {
   var r=Widget(parent,"Dropdown",x,y,width,height);var bg=r.gameObject.AddComponent<Image>();bg.color=new Color(.13f,.17f,.18f);var drop=r.gameObject.AddComponent<Dropdown>();drop.captionText=Label(r,"",8,2,width-16,height-2,16);
   var template=Widget(r,"Template",0,height,width,180);template.gameObject.AddComponent<Image>().color=new Color(.1f,.14f,.15f);
   var scroll=template.gameObject.AddComponent<ScrollRect>();scroll.horizontal=false;
   var viewport=Widget(template,"Viewport",0,0,width,180);viewport.gameObject.AddComponent<RectMask2D>();scroll.viewport=viewport;
   var content=Widget(viewport,"Content",0,0,width,30);scroll.content=content;
   var item=Widget(content,"Item",0,0,width,30);var toggle=item.gameObject.AddComponent<Toggle>();var highlight=item.gameObject.AddComponent<Image>();highlight.color=new Color(.24f,.32f,.33f);toggle.targetGraphic=highlight;
   var text=Label(item,"",8,2,width-16,28,16);drop.template=template;drop.itemText=text;drop.AddOptions(new List<string>(options));template.gameObject.SetActive(false);return drop;
  }
  Slider Setting(Transform parent,string name,float y,float min,float max,float value)
  {
   Label(parent,name,24,y,180,28,15);var r=Widget(parent,name,210,y+4,480,22);var bg=r.gameObject.AddComponent<Image>();bg.color=new Color(.15f,.2f,.21f);var slider=r.gameObject.AddComponent<Slider>();slider.minValue=min;slider.maxValue=max;
   var fill=Widget(r,"Fill",0,0,480,22);fill.gameObject.AddComponent<Image>().color=new Color(.45f,.6f,.56f);fill.offsetMin=fill.offsetMax=Vector2.zero;slider.fillRect=fill;
   var handle=Widget(r,"Handle",0,0,14,26);handle.sizeDelta=new Vector2(14,4);handle.pivot=new Vector2(.5f,.5f);handle.anchoredPosition=Vector2.zero;handle.gameObject.AddComponent<Image>().color=new Color(.9f,.94f,.86f);slider.handleRect=handle;slider.targetGraphic=handle.GetComponent<Image>();slider.value=value;return slider;
  }
 }
}
