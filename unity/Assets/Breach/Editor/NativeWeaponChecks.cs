using System;
using System.Runtime.InteropServices;
using UnityEngine;

namespace Breach.EditorTools
{
    public static class NativeWeaponChecks
    {
        static NativeWalkthrough.Snapshot camera;
        static NativeWeaponPresenter.WeaponSnapshot gun;
        static void Check(bool value,string message) { if(!value)throw new InvalidOperationException("Native weapon check: "+message); }
        static void Frames(int frames,uint buttons=0)
        {
            var input=new NativeWalkthrough.InputFrame{buttons=buttons};
            for(int i=0;i<frames;i++)Check(NativeWalkthrough.breach_preview_step(1f/120f,ref input,out camera)==1,"step");
            Check(NativeWeaponPresenter.breach_preview_weapon(out gun,196)==1,"snapshot");
            for(int i=0;i<16;i++)Check(!float.IsNaN(gun.model[i])&&!float.IsInfinity(gun.model[i]),"finite pose");
        }
        public static void RunVisualsAndPlay(){ WorldVisualChecks.Run();WeaponVisualChecks.Run();Run();RuntimeSmokeCheck.Run(); }
        public static void RunAndPlay() { BreachProjectSetup.Setup(); Run(); RuntimeSmokeCheck.Run(); }
        public static void Run()
        {
            Check(Marshal.SizeOf<NativeWeaponPresenter.WeaponSnapshot>()==196,"C# ABI size");
            for(int weapon=0;weapon<14;weapon++)
            {
                Check(NativeWalkthrough.breach_preview_create(0)==1,"start");
                try
                {
                    Check(NativeWeaponPresenter.breach_preview_select_weapon(weapon)==1,"select");
                    Frames(180);
                    Check(gun.weapon==weapon,"equipped weapon "+weapon);
                    int before=gun.magazine;
                    Frames(42,1u<<10);
                    if(weapon!=4)Check(gun.magazine<before,"firing consumes native ammo: "+weapon);
                }
                finally{NativeWalkthrough.breach_preview_destroy();}
            }
            Check(NativeWalkthrough.breach_preview_create(0)==1,"reload session");
            try
            {
                Frames(120);int total=gun.magazine+gun.reserve;
                Frames(45,1u<<10);int spent=total-gun.magazine-gun.reserve;
                Check(spent>0,"shots fired");Frames(1,1u<<7);Check((gun.flags&2)!=0,"native reload started");
                Frames(900);Check(gun.magazine==30&&gun.magazine+gun.reserve==total-spent,"reload ammo conservation");
                Frames(120,1u<<11);Check(gun.ads>.95f,"native ADS");
                Check(NativeWeaponPresenter.breach_preview_weapon(out gun,195)==0,"ABI bounds");
                Check(NativeWeaponPresenter.breach_preview_select_weapon(14)==0,"weapon bounds");
            }
            finally{NativeWalkthrough.breach_preview_destroy();}
            Debug.Log("BREACH native weapon checks PASS: C# ABI, all 14 weapons, firing/ammo, reload conservation, ADS, pose matrices and input bounds.");
        }
    }
}
