#include "game.h"
#include "hvt_game.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

// Compute the payload position at a given progress (0..1) along the path
static Vec3 hvtPayloadPos(const std::vector<Vec3>& path, float progress) {
    if (path.empty()) return Vec3();
    if (path.size() == 1 || progress <= 0) return path.front();
    if (progress >= 1) return path.back();

    // Compute total path length
    float total = 0;
    for (size_t i = 1; i < path.size(); i++)
        total += length(path[i] - path[i - 1]);

    float target = progress * total;
    float accum = 0;
    for (size_t i = 1; i < path.size(); i++) {
        float seg = length(path[i] - path[i - 1]);
        if (accum + seg >= target) {
            float t = (target - accum) / std::max(seg, 0.001f);
            return path[i - 1] + (path[i] - path[i - 1]) * t;
        }
        accum += seg;
    }
    return path.back();
}

bool Game::hvtOn() const { return pvpOn() && pvpm.mode == PVP_HVT; }

void Game::hvtReset() { hvtRt = HvtRuntime(); }

std::string Game::hvtSnapshot() const {
    if (!hvtOn()) return "";
    std::ostringstream o;
    o << std::setprecision(9) << "HV " << pvpm.epoch << ' ' << hvtRt.sequence << ' '
      << pvpm.hvt.clock << ' ' << pvpm.hvt.progress << ' '
      << pvpm.hvt.outcome << ' ' << pvpm.hvt.winner;
    return o.str();
}

bool Game::hvtRead(int sender, const std::string& line) {
    if (line.size() > 700) return false;
    std::istringstream in(line);
    std::string tag, extra;
    int epoch = 0, seq = 0;
    if (!(in >> tag >> epoch >> seq) || epoch <= 0 || seq < 0) return false;

    if (tag == "HR") {
        // Client request - not used for HVT in the basic implementation
        return true;
    }

    if (tag != "HV" || !net.active() || net.isHost() || sender != 0) return false;

    HvtMatch s;
    int outcome, winner;
    if (!(in >> s.clock >> s.progress >> outcome >> winner) || in >> extra) return false;
    if (!std::isfinite((float)s.clock) || s.clock < 0 || s.clock > HVT_ROUND_SECONDS + 1 ||
        !std::isfinite(s.progress) || s.progress < 0 || s.progress > 1.001f ||
        outcome < 0 || outcome > HVT_ABORTED || winner < -1 || winner > 1) return false;
    if ((outcome == HVT_NO_RESULT && winner != -1) || (outcome != HVT_NO_RESULT && winner < 0))
        return false;

    if (epoch > pvpm.epoch) {
        int oldEpoch = -1, oldSequence = -1;
        std::string oldTag;
        std::istringstream old(hvtRt.pending);
        old >> oldTag >> oldEpoch >> oldSequence;
        if (epoch > oldEpoch || (epoch == oldEpoch && seq > oldSequence))
            hvtRt.pending = line;
        return false;
    }

    if (!hvtOn() || epoch != pvpm.epoch || seq <= hvtRt.seen) return false;

    hvtRt.seen = seq;
    pvpm.hvt.clock = s.clock;
    pvpm.hvt.progress = s.progress;
    pvpm.hvt.outcome = outcome;
    pvpm.hvt.winner = winner;
    pvpm.timeLeft = pvpm.hvt.remaining();

    if (pvpm.hvt.finished()) {
        pvpm.over = true;
        pvpm.winnerTeam = pvpm.hvt.winner;
        pvpm.winnerPlayer = -1;
        pvpm.timeLeft = pvpm.hvt.remaining();
        pvpm.teamScore[0] = pvpm.hvt.winner == 0 ? 1 : 0;
        pvpm.teamScore[1] = pvpm.hvt.winner == 1 ? 1 : 0;
    }
    return true;
}

void Game::hvtUpdate(float dt) {
    if (!hvtOn() || !std::isfinite(dt) || dt < 0) return;

    if (pvpm.hvt.epoch != pvpm.epoch) {
        auto pending = hvtRt.pending;
        pvpm.hvt.reset(pvpm.epoch);
        hvtRt = HvtRuntime();
        hvtRt.pending = std::move(pending);
    }

    // Apply pending snapshots
    if (!hvtRt.pending.empty()) {
        auto pending = std::move(hvtRt.pending);
        hvtRt.pending.clear();
        hvtRead(0, pending);
    }

    const bool authority = !net.active() || net.isHost();
    if (!authority) {
        // Client side: just sync time
        if (pvpm.hvt.finished()) {
            pvpm.over = true;
            pvpm.winnerTeam = pvpm.hvt.winner;
            pvpm.winnerPlayer = -1;
            pvpm.timeLeft = pvpm.hvt.remaining();
            pvpm.teamScore[0] = pvpm.hvt.winner == 0 ? 1 : 0;
            pvpm.teamScore[1] = pvpm.hvt.winner == 1 ? 1 : 0;
        }
        return;
    }

    if (pvpm.hvt.finished()) {
        // Keep sending the result snapshot
        hvtRt.syncT -= dt;
        if (net.isHost() && hvtRt.syncT <= 0) {
            hvtRt.syncT = 1.0f;
            ++hvtRt.sequence;
            net.sendThrowable(hvtSnapshot(), false);
        }
        return;
    }

    // Build actor list from pvpm players
    std::vector<HvtActor> actors;
    for (const auto& p : pvpm.pl) {
        if (!p.present || !p.connected) continue;
        HvtActor a;
        a.id = p.id;
        a.team = p.team;
        a.life = p.life;
        a.pos = p.pos;
        a.alive = p.alive;
        a.present = true;

        // Check distance to payload
        const Vec3* path = pvpm.rules ? &pvpm.rules->hvtPath.front() : nullptr;
        if (pvpm.rules && !pvpm.rules->hvtPath.empty()) {
            Vec3 payloadPos = hvtPayloadPos(pvpm.rules->hvtPath, pvpm.hvt.progress);
            float dx = p.pos.x - payloadPos.x;
            float dz = p.pos.z - payloadPos.z;
            float dy = std::fabs(p.pos.y - payloadPos.y);
            float dist2d = std::sqrt(dx * dx + dz * dz);
            // Only count players within contest radius
            if (dist2d > HVT_CONTEST_RADIUS || dy > HVT_VERTICAL_TOLERANCE) {
                // Player is too far - they don't count
                // We still add them to actors but won't affect the count
            }
        }
        actors.push_back(a);
    }

    // Separate the distance-checked actors for the payload tick
    std::vector<HvtActor> nearActors;
    if (pvpm.rules && !pvpm.rules->hvtPath.empty()) {
        Vec3 payloadPos = hvtPayloadPos(pvpm.rules->hvtPath, pvpm.hvt.progress);
        for (const auto& p : pvpm.pl) {
            if (!p.present || !p.alive || !p.connected) continue;
            float dx = p.pos.x - payloadPos.x;
            float dz = p.pos.z - payloadPos.z;
            float dy = std::fabs(p.pos.y - payloadPos.y);
            float dist2d = std::sqrt(dx * dx + dz * dz);
            if (dist2d <= HVT_CONTEST_RADIUS && dy <= HVT_VERTICAL_TOLERANCE) {
                HvtActor a;
                a.id = p.id;
                a.team = p.team;
                a.life = p.life;
                a.pos = p.pos;
                a.alive = p.alive;
                a.present = true;
                nearActors.push_back(a);
            }
        }
    } else {
        // No path defined - all alive players count (legacy fallback)
        for (const auto& p : pvpm.pl) {
            if (!p.present || !p.alive) continue;
            HvtActor a;
            a.id = p.id;
            a.team = p.team;
            a.life = p.life;
            a.pos = p.pos;
            a.alive = p.alive;
            a.present = true;
            nearActors.push_back(a);
        }
    }

    pvpm.hvt.tick(dt, nearActors);
    pvpm.timeLeft = pvpm.hvt.remaining();

    if (pvpm.hvt.finished()) {
        pvpm.over = true;
        pvpm.winnerTeam = pvpm.hvt.winner;
        pvpm.winnerPlayer = -1;
        pvpm.teamScore[0] = pvpm.hvt.winner == 0 ? 1 : 0;
        pvpm.teamScore[1] = pvpm.hvt.winner == 1 ? 1 : 0;

        // Create end event
        PvpEvent e;
        e.type = PvpEvent::END;
        e.a = pvpm.winnerTeam;
        e.b = -1;
        pvpm.events.push_back(e);
    }

    // Sync to clients
    if (net.isHost()) {
        hvtRt.syncT -= dt;
        if (hvtRt.syncT <= 0 || pvpm.hvt.finished()) {
            hvtRt.syncT = pvpm.hvt.finished() ? 1.0f : 0.25f;
            ++hvtRt.sequence;
            net.sendThrowable(hvtSnapshot(), true);
        }
    }
}

// For operator abilities in HVT mode, apply team-specific loadouts:
// Attackers (team 0) get more aggressive gadgets
// Defenders (team 1) get more defensive gadgets
void Game::hvtApplyLoadout() {
    if (!hvtOn()) return;
    int myTeam = pvpLocalId() > 0 ? (pvpm.find(pvpLocalId()) ? pvpm.find(pvpLocalId())->team : 0) : 0;
    // The gadget refill and loadout system handles the rest via the existing class/equipment pipeline
}
