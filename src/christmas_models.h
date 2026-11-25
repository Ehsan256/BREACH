#pragma once
#include "render.h"

// Original bevelled and lofted character geometry. Textures contain surfaces,
// never photographs of faces; all silhouettes, icing and anatomy are 3D.
void christmasCookieModel(Shader&,const Mat4&,float phase,float stride,float throwPose,int variant,bool shadow=false);
void christmasSantaRig(Shader&,const Mat4&,float time,float aimYaw,float aimPitch,bool body,bool shadow=false);
void christmasCookieHands(Shader&,float time,float speed,float throwPose,bool holding);
const Mesh& christmasSnowballMesh();
bool christmasValidateModels(int& vertices,int& triangles);
void christmasDestroyModels();
