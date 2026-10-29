#pragma once

struct Enemy;

// Presentation only: consumes replicated combat timers and measured travel.
// Called once per simulation frame on hosts and clients, including corpses.
void extractionAnimate(Enemy& e, float dt);
int runExtractionAnimationTests();
