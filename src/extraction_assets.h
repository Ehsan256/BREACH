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

// Survival's plain shamblers and runners borrow Infection's authored zombie mesh.
// Enemy::creature is never set on them (it switches on Extraction combat rules):
// `view` is a render-only copy. Returns false for every other enemy.
bool zombieImportedView(const Enemy& e, Enemy& view);
// Joint centres of that drawn pose, in mesh space (before yaw and Enemy::scale),
// for hit tests. False when the enemy does not use the mesh or it is missing.
enum ZombieAnchor { ZA_HEAD, ZA_CHEST, ZA_BELLY,
    ZA_SHOULDER_R, ZA_ELBOW_R, ZA_HAND_R, ZA_HIP_R, ZA_KNEE_R, ZA_FOOT_R,
    ZA_SHOULDER_L, ZA_ELBOW_L, ZA_HAND_L, ZA_HIP_L, ZA_KNEE_L, ZA_FOOT_L, ZA_COUNT };
bool zombieImportedZones(const Enemy& e, float time, Vec3 (&anchors)[ZA_COUNT]);
