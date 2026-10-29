#pragma once
#include "render.h"

struct Enemy;
struct Shader;

// Authored, textured character meshes with baked skeletal animation. The same
// cached pose is submitted to the shadow and colour passes each frame.
bool extractionDrawImported(const Enemy& e, float time, Shader& shader, bool shadowPass);
void extractionDestroyAssets();
// CPU-only paths for asset validation and deterministic animation tests. Output
// vertices are local to the creature (before Enemy::scale and world transform).
bool extractionSampleImported(const Enemy& e, float time, std::vector<Vertex>& vertices,
                              std::vector<uint32_t>* indices=nullptr);
bool extractionValidateAssetBytes(const std::vector<uint8_t>& bytes, std::string* error=nullptr);
int runExtractionAssetTests();
