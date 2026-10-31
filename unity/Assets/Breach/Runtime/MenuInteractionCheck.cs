#if DEVELOPMENT_BUILD || UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using UnityEngine;
using UnityEngine.EventSystems;
using UnityEngine.InputSystem;
using UnityEngine.InputSystem.LowLevel;
using UnityEngine.UI;

namespace Breach
{
 // Exercise pointer events through the real input module, without invoking UI callbacks.
 public static class MenuInteractionCheck
 {
  static Vector2 Point(Selectable control,float fraction=.5f)
  {
   var rect=(RectTransform)control.transform;
   var local=new Vector2(Mathf.Lerp(rect.rect.xMin,rect.rect.xMax,fraction),rect.rect.center.y);
   return RectTransformUtility.WorldToScreenPoint(control.GetComponentInParent<Canvas>().worldCamera,rect.TransformPoint(local));
  }
  static void MouseEvent(Mouse mouse,Vector2 position,bool pressed)
  {InputSystem.QueueStateEvent(mouse,new MouseState{position=position}.WithButton(MouseButton.Left,pressed));}
  static IEnumerator Click(Mouse mouse,Selectable control,Action<string> fail)
  {
   Canvas.ForceUpdateCanvases();var position=Point(control);
   var hits=new List<RaycastResult>();EventSystem.current.RaycastAll(new PointerEventData(EventSystem.current){position=position},hits);
   if(hits.Count==0||hits[0].gameObject.GetComponentInParent<Selectable>()!=control)
   {
    fail("Pointer cannot reach "+control.name+" at "+position+"; hits: "+string.Join(", ",hits.Select(h=>h.gameObject.name)));yield break;
   }
   MouseEvent(mouse,position,false);yield return null;yield return null;
   MouseEvent(mouse,position,true);yield return null;yield return null;
   MouseEvent(mouse,position,false);yield return null;yield return null;
  }
  public static IEnumerator Run(NativeWalkthrough client,Action<string> fail)
  {
   #if !ENABLE_INPUT_SYSTEM
   fail("Player was compiled without the new Input System backend");yield break;
   #endif
   Debug.Log("BREACH input devices: "+string.Join(", ",InputSystem.devices.Select(d=>d.layout)));
   var ui=client.GetComponent<NativeGameUI>();var mode=ui.GetComponentsInChildren<Dropdown>().First(d=>d.options.Any(o=>o.text=="Survival"));
   var slider=ui.GetComponentsInChildren<Slider>().First();float oldValue=slider.value;
   var mouse=InputSystem.AddDevice<Mouse>("Menu validation mouse");var keyboard=InputSystem.AddDevice<Keyboard>("Menu validation keyboard");
   try
   {
    yield return Click(mouse,mode,fail);yield return new WaitForSecondsRealtime(.2f);
    var option=ui.GetComponentsInChildren<Toggle>().FirstOrDefault(t=>t.gameObject.activeInHierarchy&&t.GetComponentInChildren<Text>().text=="Survival");
    if(option==null){fail("Mode dropdown did not open from pointer input");yield break;}
    yield return Click(mouse,option,fail);yield return new WaitForSecondsRealtime(.2f);
    if(mode.value!=0){fail("Mode dropdown did not select Survival");yield break;}
    var deploy=ui.GetComponentsInChildren<Button>().First(b=>b.name=="DEPLOY / RESTART");
    yield return Click(mouse,deploy,fail);yield return null;
    if(client.Paused||client.Frame.mode!=0){fail("Deploy click did not start native survival gameplay");yield break;}
    InputSystem.QueueStateEvent(keyboard,new KeyboardState(Key.Escape));yield return null;yield return null;
    InputSystem.QueueStateEvent(keyboard,new KeyboardState());yield return null;yield return null;
    if(!client.Paused){fail("Escape did not reopen the menu");yield break;}
    MouseEvent(mouse,Point(slider,.2f),false);yield return null;
    MouseEvent(mouse,Point(slider,.2f),true);yield return null;yield return null;
    MouseEvent(mouse,Point(slider,.8f),true);yield return null;yield return null;
    MouseEvent(mouse,Point(slider,.8f),false);yield return null;yield return null;
    if(slider.normalizedValue<.6f){fail("Settings slider did not respond to pointer dragging");yield break;}
    Debug.Log("BREACH menu interaction PASS: pointer dropdown/select/deploy, native Survival start, Escape, slider drag");
   }
   finally{slider.value=oldValue;InputSystem.RemoveDevice(mouse);InputSystem.RemoveDevice(keyboard);}
  }
 }
}
#endif
