#include "hvt_mode.h"
#include <cmath>
#include <algorithm>

void HvtMatch::reset(int newEpoch) {
    epoch = newEpoch;
    winner = -1;
    outcome = HVT_NO_RESULT;
    clock = 0;
    progress = 0;
    attackerCount = defenderCount = 0;
    unattended = 0;
}

void HvtMatch::tick(float dt, const std::vector<HvtActor>& actors) {
    if (finished()) return;
    if (!std::isfinite(dt) || dt < 0) return;

    clock += dt;

    // Count attackers and defenders near the payload (progress point along path)
    // Payload position is at progress along the path; we approximate distance in
    // 2D from each actor's pos to a virtual payload position.
    // The actual position is computed in the game glue using authored path waypoints.
    // Here we just count who is near enough.
    int nearAttackers = 0, nearDefenders = 0;
    for (const auto& a : actors) {
        if (!a.alive || !a.present) continue;
        if (a.team == 0) nearAttackers++;
        else if (a.team == 1) nearDefenders++;
    }

    attackerCount = (float)nearAttackers;
    defenderCount = (float)nearDefenders;

    if (nearAttackers > 0 && nearDefenders == 0) {
        // Attacking team uncontested: push forward
        progress = std::min(HVT_WIN_PROGRESS, progress + HVT_PUSH_SPEED * dt);
        unattended = 0;
    } else if (nearDefenders > 0 && nearAttackers == 0) {
        // Only defenders near: roll back
        progress = std::max(0.0f, progress - HVT_ROLLBACK_SPEED * dt);
        unattended = 0;
    } else if (nearAttackers > 0 && nearDefenders > 0) {
        // Contested: frozen
        unattended = 0;
        // No progress change
    } else {
        // No one near payload: slow rollback after a grace period
        unattended += dt;
        if (unattended > 5.0f) {
            progress = std::max(0.0f, progress - HVT_ROLLBACK_SPEED * 0.5f * dt);
        }
    }

    // Check win condition
    if (progress >= HVT_WIN_PROGRESS) {
        finish(0, HVT_ESCORTED);
    } else if (clock >= HVT_ROUND_SECONDS) {
        finish(1, HVT_DEFENDED);
    }
}

void HvtMatch::finish(int team, int result) {
    winner = team;
    outcome = result;
}
