using System;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Rendering;

namespace Breach.EditorTools
{
    public static class WeaponVisualChecks
    {
        public static void Run()
        {
            string[] paths=Directory.GetFiles(WeaponAssetImporter.PrefabFolder,"*.prefab");
            Array.Sort(paths);
            if(paths.Length!=14)throw new InvalidOperationException("Expected 14 weapon prefabs");
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene,NewSceneMode.Single);
            RenderSettings.ambientMode=AmbientMode.Flat;
            RenderSettings.ambientLight=new Color(0.38f,0.4f,0.45f);
            RenderSettings.fog=false;
            var key=new GameObject("Key",typeof(Light)).GetComponent<Light>();
            key.type=LightType.Directional;key.intensity=2f;
            key.transform.rotation=Quaternion.Euler(35,-35,0);
            var fill=new GameObject("Fill",typeof(Light)).GetComponent<Light>();
            fill.type=LightType.Directional;fill.intensity=0.7f;
            fill.color=new Color(0.7f,0.8f,1f);fill.transform.rotation=Quaternion.Euler(20,140,0);
            foreach(string path in paths)
            {
                var prefab=AssetDatabase.LoadAssetAtPath<GameObject>(path);
                var instance=(GameObject)PrefabUtility.InstantiatePrefab(prefab);
                try
                {
                    var renderers=instance.GetComponentsInChildren<MeshRenderer>();
                    if(renderers.Length==0)throw new Exception(path+": no weapon geometry");
                    var bounds=renderers[0].bounds;
                    foreach(var r in renderers)
                    {
                        bounds.Encapsulate(r.bounds);
                        var mesh=r.GetComponent<MeshFilter>().sharedMesh;
                        if(mesh.tangents.Length!=mesh.vertexCount)throw new Exception(path+": missing tangent basis");
                        if(r.sharedMaterial.GetTexture("_BumpMap")==null||r.sharedMaterial.GetTexture("_MetallicGlossMap")==null)
                            throw new Exception(path+": missing PBR maps");
                    }
                    if(bounds.size.magnitude<0.1f||bounds.size.magnitude>4)throw new Exception(path+": invalid weapon scale");
                    string name=Path.GetFileNameWithoutExtension(path);
                    Vector3 direction=new Vector3(1,0.45f,0.55f).normalized;
                    BatchShot.Capture(name+"-pbr",bounds.center+direction*bounds.size.magnitude*1.15f,bounds.center);
                }
                finally{UnityEngine.Object.DestroyImmediate(instance);}
            }
            var shader=Shader.Find("Breach/World Surface");
            if(ShaderUtil.ShaderHasError(shader))throw new Exception("Weapon shader compilation failed");
            Debug.Log("BREACH weapon visual checks PASS: 14 scaled, tangent-ready PBR prefabs and 14 rendered images. Animation/combat hookup remains pending.");
        }
    }
}
