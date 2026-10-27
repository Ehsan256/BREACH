// C15 co-op revive: the local player's side (hold F nearIdx a downed teammate). Data model + tick: revive.h.
#include "game.h"

void Game::updateRevive(float dt) {
    int nearIdx = -1;
    float best = REVIVE_RANGE * REVIVE_RANGE;
    for (int i = 0; i < REVIVE_SLOTS; i++) {
        if (!revive[i].downed) continue;
        float dx = revivePos[i].x - player.pos.x, dz = revivePos[i].z - player.pos.z, dy = revivePos[i].y - player.pos.y;
        float d2 = dx * dx + dz * dz;
        if (d2 <= best && std::fabs(dy) < 1.2f) { best = d2; nearIdx = i; }
    }
    const bool canRevive = state == ST_PLAY && player.health > 0.0f && !wpnMenuOpen;
    if (nearIdx >= 0 && canRevive) pressed['F'] = false;          // F revives instead of toggling the flashlight while a teammate is down in reach
    for (int i = 0; i < REVIVE_SLOTS; i++) {
        if (!revive[i].downed) continue;
        bool holding = canRevive && i == nearIdx && keys['F'];
        int ev = reviveTick(revive[i], dt, holding, -1 /* local player; TODO(net agent): local net id */);
        if (ev == REV_REVIVED) {
            logLine("revive: teammate %d revived (+%.0f hp)", i, REVIVE_HEALTH);
            // TODO(net agent): send the revive to that player (health = REVIVE_HEALTH), clear their downed flag on every peer
        } else if (ev == REV_BLED_OUT) {
            logLine("revive: teammate %d bled out", i);
            // TODO(net agent): kill that player on every peer
        }
    }
}
