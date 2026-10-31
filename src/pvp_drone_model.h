#pragma once
#include "render.h"

// Original hard-surface recon quadcopter; the same geometry is used in the
// deployment hand and the replicated world animation.
void pvpBuildDroneModel(MeshBuilder& body, MeshBuilder& rotor, MeshBuilder& lights);
void pvpDrawDroneModel(Shader& shader, const Mat4& model, float rotorAngle, float light = 1.0f);
