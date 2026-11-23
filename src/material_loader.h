#pragma once
#include "render.h"
#include <string>

bool gfxHasExtension(const char* name);
std::string graphicsAssetPath(const std::string& relative);
std::string loadSceneFragment(const char* fallback);
std::string loadGraphicsShader(const std::string& relative);
Shader& physicalSceneShader(int variant);
void releasePhysicalSceneShaders();
bool loadScannedMaterial(int material,int quality,MatMaps& result);
bool loadFoliageMaps(const std::string& atlas,int quality,MatMaps& result);
bool loadWeaponFinish(int finish,int quality,MatMaps& result);
bool compileWeaponShader(Shader&,const char* vertex,const char* legacy,std::string& error);
bool weaponPbrShaderReady();
extern long long gfxMaterialResidentBytes;
