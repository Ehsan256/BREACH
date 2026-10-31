using System;
using UnityEngine;
namespace Breach
{
 [RequireComponent(typeof(AudioSource))]
 public sealed class NativeAudioOutput:MonoBehaviour
 {
  AudioSource output;AudioClip clip;volatile bool active;
  public void Initialize()
  {
   int rate=NativePresentation.breach_audio_start();if(rate<=0)throw new InvalidOperationException("Native audio initialization failed");
   active=true;clip=AudioClip.Create("Native game mix",rate*4,2,rate,true,Read);
   output=GetComponent<AudioSource>();output.clip=clip;output.loop=true;output.spatialBlend=0;output.volume=1;output.Play();
  }
  void Read(float[] data){if(!active||NativePresentation.breach_audio_read(data,data.Length)!=data.Length)Array.Clear(data,0,data.Length);}
  void OnDisable(){active=false;if(output!=null)output.Stop();if(clip!=null)Destroy(clip);}
 }
}
