#pragma once
#include "render.h"

struct Enemy;
struct Shader;

// Authored, textured character meshes with baked skeletal animation. The same
// cached pose is submitted to the shadow and colour passes each frame.
bool extractionDrawImported(const Enemy& e, float time, Shader& shader, bool shadowPass);
void extractionDestroyAssets();
// Called during Infection map loading, before either imported form enters view.
void extractionPrepareInfectionAssets();
// CPU-only paths for asset validation and deterministic animation tests. Output
// vertices are local to the creature (before Enemy::scale and world transform).
bool extractionSampleImported(const Enemy& e, float time, std::vector<Vertex>& vertices,
                              std::vector<uint32_t>* indices=nullptr);
bool extractionValidateAssetBytes(const std::vector<uint8_t>& bytes, std::string* error=nullptr);
// The toxic launch socket is matched to the authored spit clip at its impact
// pose, including creature proportions, world orientation and actor scale.
Vec3 extractionAttackMouth(const Enemy& e);
// Small baked socket tracks keep precision hits aligned during articulated
// attacks. Returns false outside living attack/recovery presentation.
bool extractionAttackHitCenters(const Enemy& e, Vec3& body, Vec3& head);
// Reads the already evaluated Knightmare mesh; no extra skinning or upload.
bool extractionGrappleHand(const Enemy& e,float time,Vec3& hand);
int runExtractionAssetTests();
