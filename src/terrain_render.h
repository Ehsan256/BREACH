#pragma once
#include "vegetation.h"

using TerrainFrame=VegetationFrame;
void terrainBeginMap(int map,int quality);
void terrainBakeContactAO(int quality,const std::vector<AABB>& occluders);
bool terrainUseReplacement();
void terrainDrawDepth(const TerrainFrame& frame,Shader& depthShader,bool sunPass);
void terrainDraw(const TerrainFrame& frame);
void terrainRelease();
