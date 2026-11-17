#pragma once
#include "render.h"
#include <cstdint>
#include <string>

int tacticalHandsVariant();
void tacticalHandsSetVariant(int variant);
bool tacticalHandsAssetsReady(int variant);
bool tacticalHandsMesh(int side,MeshBuilder& mesh,std::vector<uint8_t>& bone0,std::vector<uint8_t>& bone1,std::vector<float>& weights);
bool tacticalHandsValidate(const std::vector<uint8_t>& bytes,std::string* error=nullptr);
GLuint tacticalHandsTexture(int map); // 0 albedo, 1 normal, 2 roughness
void tacticalHandsDestroyTextures();
