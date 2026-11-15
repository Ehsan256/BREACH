#pragma once
#include "render.h"

// All geometry is authored in metres: +Y up, muzzle along -Z. These builders
// are shared by first person, remote operators, arsenal previews and icons.
void buildEvolutionWeapon(int weapon, MeshBuilder* slots);
void buildEvolutionAction(MeshBuilder& mesh, int weapon);
void buildEvolutionMagazine(MeshBuilder& mesh, int weapon);
void buildEvolutionComplete(int weapon, MeshBuilder* slots);
Vec3 evolutionMagazineSeat(int weapon);
