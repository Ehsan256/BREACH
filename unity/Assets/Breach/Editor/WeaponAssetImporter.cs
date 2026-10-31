using System;
using System.Collections.Generic;
using System.IO;
using Newtonsoft.Json;
using UnityEditor;
using UnityEngine;

namespace Breach.EditorTools
{
    public static class WeaponAssetImporter
    {
        [Serializable] public class Index { public string format; public int version; public Entry[] weapons; }
        [Serializable] public class Entry { public int id; public string name,key; public float[] actionPos,magazinePos; public float magazineTilt; }
        public const string PrefabFolder="Assets/Breach/Prefabs/Weapons";
        [MenuItem("BREACH/Import Weapon Models")]
        public static void ImportAll()
        {
            string source=Application.streamingAssetsPath+"/maps/weapons";
            string indexPath=source+"/index.json";
            if(!File.Exists(indexPath))throw new FileNotFoundException("Rebuild native engine and run --exportgeo to export all weapons.",indexPath);
            var index=JsonConvert.DeserializeObject<Index>(File.ReadAllText(indexPath));
            if(index.format!="breach-weapons"||index.version!=1||index.weapons.Length!=14)throw new InvalidDataException("Invalid weapon index");
            WeaponMaterialLibrary.EnsureFolder(PrefabFolder);
            WeaponMaterialLibrary.EnsureFolder(BMeshImporter.MeshAssetFolder+"/Weapons");
            WeaponMaterialLibrary.Prepare();
            foreach(var weapon in index.weapons)
            {
                var root=new GameObject(weapon.name);
                try
                {
                    Part(source,root.transform,weapon,"body",Vector3.zero,0);
                    Part(source,root.transform,weapon,"action",Convert(weapon.actionPos),0);
                    Part(source,root.transform,weapon,"magazine",Convert(weapon.magazinePos),-weapon.magazineTilt*Mathf.Rad2Deg);
                    PrefabUtility.SaveAsPrefabAsset(root,PrefabFolder+"/"+weapon.key+".prefab");
                }
                finally { UnityEngine.Object.DestroyImmediate(root); }
            }
            AssetDatabase.SaveAssets();
            Debug.Log("BREACH weapon import: 14 native weapon prefabs with separate body/action/magazine and eight PBR surface finishes.");
        }
        static Vector3 Convert(float[] v)=>NativeSpace.ToUnity(new Vector3(v[0],v[1],v[2]));
        static void Part(string source,Transform root,Entry weapon,string part,Vector3 position,float tilt)
        {
            var meshes=new List<Mesh>();var ids=new List<int>();
            BMeshImporter.Load(source+"/"+weapon.key+"_"+part+".bmesh",meshes,ids);
            if(meshes.Count==0)return;
            var go=new GameObject(part);go.transform.SetParent(root,false);
            go.transform.localPosition=position;go.transform.localRotation=Quaternion.Euler(tilt,0,0);
            for(int i=0;i<meshes.Count;i++)
            {
                string path=BMeshImporter.MeshAssetFolder+"/Weapons/"+weapon.key+"_"+part+"_"+ids[i]+".asset";
                var mesh=meshes[i]; var old=AssetDatabase.LoadAssetAtPath<Mesh>(path);
                if(old!=null){EditorUtility.CopySerialized(mesh,old);UnityEngine.Object.DestroyImmediate(mesh);mesh=old;EditorUtility.SetDirty(mesh);}
                else AssetDatabase.CreateAsset(mesh,path);
                var child=new GameObject("slot_"+ids[i]);child.transform.SetParent(go.transform,false);
                child.AddComponent<MeshFilter>().sharedMesh=mesh;
                child.AddComponent<MeshRenderer>().sharedMaterial=WeaponMaterialLibrary.ForSlot(weapon.id,ids[i],part=="action");
            }
        }
    }
}
