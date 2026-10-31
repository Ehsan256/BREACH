using System;
using System.Runtime.InteropServices;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;

namespace Breach
{
    // Renders the existing native viewmodel pose in an overlay camera. It never
    // advances ammo, cooldowns, ADS or reload state; all of those remain native.
    public sealed class NativeWeaponPresenter : MonoBehaviour
    {
        [StructLayout(LayoutKind.Sequential)]
        public struct WeaponSnapshot
        {
            public uint abi, weapon;
            public int magazine, reserve;
            public uint flags;
            public Matrix4x4 model, magazineModel;
            public Vector3 actionDelta, actionRotation, muzzle;
            public float viewFov, flash, ads;
        }
        [DllImport("mw4_engine",CallingConvention=CallingConvention.Cdecl)]
        public static extern int breach_preview_weapon(out WeaponSnapshot snapshot,uint size);
        [DllImport("mw4_engine",CallingConvention=CallingConvention.Cdecl)]
        public static extern int breach_preview_select_weapon(int weapon);
        readonly static Matrix4x4 Reflection=Matrix4x4.Scale(new Vector3(1,1,-1));
        GameObject[] prefabs;
        GameObject instance;
        Transform action,magazine;
        Vector3 actionRest;
        Camera overlay;
        int equipped=-1;
        public int Equipped => equipped;
        public WeaponSnapshot State { get; private set; }
        public void Initialize(Camera world,GameObject[] assets)
        {
            if(Marshal.SizeOf<WeaponSnapshot>()!=196)throw new InvalidOperationException("Weapon snapshot ABI mismatch");
            prefabs=assets;
            int layer=LayerMask.NameToLayer("Viewmodel");
            if(layer<0)throw new InvalidOperationException("Run BREACH > Project Setup for the Viewmodel layer");
            world.cullingMask&=~(1<<layer);
            var go=new GameObject("Weapon Camera",typeof(Camera));
            go.transform.SetParent(world.transform,false);
            overlay=go.GetComponent<Camera>();
            overlay.cullingMask=1<<layer;overlay.nearClipPlane=0.01f;overlay.farClipPlane=10;
            overlay.GetUniversalAdditionalCameraData().renderType=CameraRenderType.Overlay;
            // Overlay cameras clear depth by default in URP 17.
            var worldData = world.GetUniversalAdditionalCameraData();
            worldData.antialiasing = AntialiasingMode.FastApproximateAntialiasing;
            worldData.renderPostProcessing = true;
            var overlayData = overlay.GetUniversalAdditionalCameraData();
            overlayData.antialiasing = AntialiasingMode.FastApproximateAntialiasing;
            overlayData.renderPostProcessing = true;
            worldData.cameraStack.Add(overlay);
        }
        public void Present()
        {
            if(breach_preview_weapon(out var state,196)!=1||state.abi!=1)throw new InvalidOperationException("Native weapon snapshot failed");
            State=state;
            int weapon=(int)state.weapon;
            if(weapon!=equipped)
            {
                if(instance!=null)Destroy(instance);
                if(prefabs==null||weapon<0||weapon>=prefabs.Length||prefabs[weapon]==null)
                    throw new InvalidOperationException("Weapon prefab missing: "+weapon);
                instance=Instantiate(prefabs[weapon],transform);
                int layer=LayerMask.NameToLayer("Viewmodel");
                foreach(var child in instance.GetComponentsInChildren<Transform>(true))child.gameObject.layer=layer;
                foreach(var renderer in instance.GetComponentsInChildren<Renderer>())renderer.shadowCastingMode=ShadowCastingMode.Off;
                action=instance.transform.Find("action");magazine=instance.transform.Find("magazine");
                actionRest=action!=null?action.localPosition:Vector3.zero;
                equipped=weapon;
            }
            Matrix4x4 model=Reflection*state.model*Reflection;
            Pose(instance.transform,model);
            overlay.fieldOfView=state.viewFov;
            if(action!=null)
            {
                action.localPosition=actionRest+NativeSpace.ToUnity(state.actionDelta);
                var r=state.actionRotation*Mathf.Rad2Deg;
                action.localRotation=Quaternion.Euler(-r.x,-r.y,r.z);
            }
            if(magazine!=null)
            {
                magazine.gameObject.SetActive((state.flags&1)!=0);
                if(magazine.gameObject.activeSelf)
                    Pose(magazine,model.inverse*Reflection*state.magazineModel*Reflection);
            }
        }
        static void Pose(Transform target,Matrix4x4 matrix)
        {
            target.localPosition=matrix.GetColumn(3);
            target.localRotation=matrix.rotation;
            target.localScale=new Vector3(matrix.GetColumn(0).magnitude,matrix.GetColumn(1).magnitude,matrix.GetColumn(2).magnitude);
        }
    }
}
