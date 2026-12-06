#pragma once
struct Enemy;

// Consume the distance phase and normalized gait amplitude from the ordinary
// remote-player animator. Gameplay positions and network packets are unchanged.
void infectionAnimateRemoteBody(Enemy& actor,float dt);
