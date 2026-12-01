#pragma once
#include "render.h"

// Original bevelled and lofted character geometry. Textures contain surfaces,
// never photographs of faces; all silhouettes, icing and anatomy are 3D.
void christmasDogModel(Shader&,const Mat4&,float age,bool airborne,bool shadow=false,float stride=1,bool tactical=false);
void christmasCookieModel(Shader&,const Mat4&,float phase,float stride,float throwPose,int variant,bool shadow=false);
void christmasSantaRig(Shader&,const Mat4&,float time,float aimYaw,float aimPitch,bool body,bool shadow=false);
void christmasSantaWalker(Shader&,const Mat4&,float phase,float stride,float aimPitch,bool shadow=false);
void christmasCookieGun(Shader&,const Mat4&,int gun,float reload=0,float recoil=0,bool shadow=false);
void christmasCookieGunHands(Shader&,int gun,float time,float speed,float reload,float recoil,bool aiming);
void christmasCookieHands(Shader&,float time,float speed,float throwPose,bool holding);
const Mesh& christmasSnowballMesh();
bool christmasValidateModels(int& vertices,int& triangles);
void christmasDestroyModels();
class Game;
void christmasReleasePresentation(Game* owner);
