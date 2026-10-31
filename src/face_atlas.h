#pragma once
#include <vector>

// The supplied 5x4 contact sheet includes helmets, captions and rotated portraits.
// Coordinates refer to a single source card, before rotation, with Y down.
struct EnemyFaceCrop { float cx, cy, width, height, angle; };
EnemyFaceCrop enemyFaceCrop(int id);
bool buildEnemyFaceAtlas(const std::vector<unsigned char>& source, int width, int height,
                        std::vector<unsigned char>& atlas);
constexpr int ENEMY_FACE_COLS=5, ENEMY_FACE_ROWS=4, ENEMY_FACE_TILE=256;
