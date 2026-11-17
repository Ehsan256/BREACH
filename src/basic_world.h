#pragma once
#include "vegetation.h"

// Small forward material used by Very Low without changing world geometry.
bool basicWorldPrepare();
bool basicWorldBegin(const VegetationFrame& frame);
void basicWorldMaterial(const Vec3& tint,int textureKind=-1,float repeatMeters=2.f);
void basicWorldRelease();
