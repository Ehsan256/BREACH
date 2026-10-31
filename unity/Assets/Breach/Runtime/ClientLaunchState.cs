using System;
using System.IO;
using UnityEngine;
namespace Breach
{
 public static class ClientLaunchState
 {
  public static int Mode=2,Difficulty=1,Skin;public static bool AutoDeploy,KeepSession;
  [Serializable]public class MapEntry{public int id;public string key,name;}
  [Serializable]class MapIndex{public MapEntry[] maps;}
  [Serializable]class WeaponEntry{public int id;public string name;}
  [Serializable]class WeaponIndex{public WeaponEntry[] weapons;}
  static WeaponEntry[] weapons;
  public static string WeaponName(int id)
  {
   weapons??=JsonUtility.FromJson<WeaponIndex>(File.ReadAllText(Application.streamingAssetsPath+"/maps/weapons/index.json")).weapons;
   foreach(var weapon in weapons)if(weapon.id==id)return weapon.name;return "WEAPON";
  }
  static MapEntry[] maps;
  public static MapEntry[] Maps=>maps??=JsonUtility.FromJson<MapIndex>(File.ReadAllText(Application.streamingAssetsPath+"/maps/index.json")).maps;
  public static string Scene(int id){foreach(var map in Maps)if(map.id==id)return "Assets/Breach/Scenes/Maps/"+map.key+".unity";throw new InvalidOperationException("Unknown native map "+id);}
 }
}
