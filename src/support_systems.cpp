// What the class gives the player at runtime: perks, scorestreaks, and the lethal / tactical / field upgrade keys.
// PvP streaks live in ModeState (host-authoritative, replicated in "PM"). Co-op and solo earn air support and the C130
// from kills, which the host already counts per player, so no extra message is needed.
#include "game.h"
#include "dshk.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
bool assignedKit(const loadout::LoadoutPolicy& p) {
    using namespace loadout;
    return p.kit == KIT_EVOLUTION || p.kit == KIT_ROCKET || p.kit == KIT_KNIVES || p.kit == KIT_CHRISTMAS ||
           p.kit == KIT_HUNT || p.kit == KIT_INFECTED;
}
float rechargeSeconds(int type) {
    return type == GT_DRONE ? 40.f : type == GT_SENTRY ? 75.f : type == GT_DSHK ? 90.f : type == GT_ANTIAIR ? 60.f : 45.f;
}
constexpr float HOST_LEAD = .92f;   // the host recharges slightly early so a client's full ring is never refused
}

bool Game::openKit() const { return prog::g_prof.inventory.active < 0; }

int Game::equipmentType(int slot) const {
    if (slot == 0) return liveLoadout.lethal;
    if (slot == 1) return worldWarOn() ? GT_SMOKE : liveLoadout.tactical;
    int field = liveLoadout.fieldUpgrade;
    if (worldWarOn()) return GT_ANTIAIR;
    if (juggernautOn()) return field;
    if (field == GT_DECOY) field = GT_DRONE;                                   // the decoy only exists in Juggernaut / Evolution
    if (!pvpOn() && (field == GT_DRONE || field == GT_SENTRY)) field = GT_DSHK;   // PvP-only devices
    return field;
}

// ---------------------------------------------------------------------------------------------------- perks
unsigned Game::perkMask() const {
    const auto policy = loadoutPolicyNow();
    if (assignedKit(policy) || policy.slot[loadout::SLOT_PERKS] == loadout::HIDDEN) return 0;
    unsigned mask = 0;
    for (int p : liveLoadout.perks) if (p > PERK_NONE && p < PERK_COUNT) mask |= 1u << p;
    return mask;
}
bool Game::hasPerk(int perk) const { return perkIn(perkMask(), perk); }

// ---------------------------------------------------------------------------------------------------- scorestreaks
std::vector<int> Game::streakChoices() const {
    std::vector<int> out;
    if (assignedKit(loadoutPolicyNow()) || infectionOn() || deathRaceOn()) return out;
    if (!mutators::grantsAllowed(matchApplied, mutatorMode())) return out;   // weapon mutators zero streaks
    if (pvpOn()) {
        for (int s : liveLoadout.streaks)
            if (s > armory::SS_NONE && s < armory::SS_COUNT && (pvpm.teamMode() || (s != armory::SS_UAV && s != armory::SS_COUNTER_UAV))) out.push_back(s);
    } else {   // radar, crates and match sentries are PvP systems
        if (airAvailable()) out.push_back(armory::SS_AIR_SUPPORT);
        if (gunshipAvailable()) out.push_back(armory::SS_GUNSHIP);
    }
    return out;
}
int Game::streakAvailable(int owner, int streak) const {
    if (pvpOn()) return pvpm.ms.readyCount(owner, streak);
    if (streak != armory::SS_AIR_SUPPORT && streak != armory::SS_GUNSHIP) return 0;
    int total = 0;
    if (owner == gunshipLocalId()) total = net.active() ? netKills : kills;
    else if (const auto* peer = net.findById(owner)) total = peer->kills;
    const auto& spent = streak == armory::SS_AIR_SUPPORT ? air.streakSpent : gunship.streakSpent;
    const auto it = spent.find(owner);
    return std::max(0, total / (STREAK_COST[streak] / STREAK_KILL_SCORE) - (it == spent.end() ? 0 : it->second));
}
bool Game::streakConsume(int owner, int streak) {
    if ((net.active() && !net.isHost()) || streakAvailable(owner, streak) <= 0) return false;
    if (pvpOn()) return pvpm.ms.consumeStreak(owner, streak);
    ++(streak == armory::SS_AIR_SUPPORT ? air.streakSpent : gunship.streakSpent)[owner];
    return true;
}
std::vector<int> Game::streakReady() const {
    if (pvpOn()) {
        const auto* s = pvpm.ms.find(pvpLocalId());
        return s ? s->ready : std::vector<int>();
    }
    std::vector<int> out;
    for (int s : streakChoices()) out.insert(out.end(), streakAvailable(gunshipLocalId(), s), s);
    return out;
}
bool Game::streakProgress(int streak, int& have, int& need) const {
    if (streak <= armory::SS_NONE || streak >= armory::SS_COUNT) return false;
    need = STREAK_COST[streak];
    if (pvpOn()) {
        const auto* s = pvpm.ms.find(pvpLocalId());
        have = std::min(need, s ? s->score : 0);
    } else have = (net.active() ? netKills : kills) * STREAK_KILL_SCORE % need;
    return true;
}
void Game::streakActivate() {
    if (state != ST_PLAY || player.health <= 0 || streakLockT > 0) return;
    const bool client = net.active() && !net.isHost();
    for (int type : streakReady()) {
        if (type == armory::SS_AIR_SUPPORT) {
            if (!airAvailable() || throwTimer > 0 || meleeTimer > 0 || cooking) return;
            streakHandType = grenadeType; grenadeType = GT_AIR;
            throwGrenade();
            if (throwTimer <= 0) { grenadeType = streakHandType; streakHandType = -1; return; }
            if (client && !pvpOn()) ++air.streakSpent[gunshipLocalId()];
        } else if (type == armory::SS_GUNSHIP) {
            if (grenadeCount(GT_GUNSHIP) <= 0) continue;   // no sortie left this life: offer the next streak
            gunshipLaunch();
            if (client && !pvpOn() && gunship.pending) ++gunship.streakSpent[gunshipLocalId()];
        } else {
            if (!pvpOn()) continue;
            const float yaw = player.yaw;
            const Vec3 at = player.pos + Vec3(-std::sin(yaw), 0, -std::cos(yaw)) * 2.0f;
            if (!client) pvpm.ms.useStreak(pvpm, pvpLocalId(), type, at, yaw);
            else {
                char line[120];
                snprintf(line, sizeof line, "MI Z %d %.2f %.2f %.2f %.3f", type, at.x, at.y, at.z, yaw);
                net.sendModeInput(line);
            }
        }
        streakLockT = client ? 1.5f : .35f;   // a client waits for the host to take the streak away
        return;
    }
}
void Game::streakInput(float dt) {
    streakLockT = std::max(0.f, streakLockT - dt);
    if (streakHandType >= 0 && throwTimer <= 0) { grenadeType = streakHandType; streakHandType = -1; }
    if (actPressed(ACT_STREAK)) streakActivate();
}

// ---------------------------------------------------------------------------------------------------- equipment
void Game::equipmentInput() {
    if (cooking) return;
    const int actions[3] = { ACT_GRENADE, ACT_GRENADE_TYPE, ACT_FIELD_UPGRADE };
    for (int slot = 0; slot < 3; ++slot) if (actPressed(actions[slot])) {
        equipAction = actions[slot];
        grenadeType = equipmentType(slot);
        streakHandType = -1;
        return;
    }
}

// One charge, one active: a spent device recharges once nothing of it is still in the world.
void Game::fieldUpgradeTick(float dt) {
    if (dt <= 0 || openKit() || !loadoutPolicyNow().splitEquipment || gadgetPoolSize() <= 3) return;
    const bool authority = !net.active() || net.isHost();
    const int me = gunshipLocalId();
    // `key` -1 is this player's display counter; real ids are the host's own copy of each player's stock.
    auto step = [&](int key, int type, int& charges, bool busy, float seconds) {
        if (type != GT_ANTIAIR && charges > 1) charges = 1;
        float& t = fieldTimers[{key, type}];
        if (charges > 0 || busy) { t = 0; return false; }
        if ((t += dt) < seconds) return false;
        t = 0; charges = type == GT_ANTIAIR ? ANTIAIR_AMMO : 1;
        return true;
    };
    auto sentryOut = [&](int owner) {
        for (const auto& s : pvpm.ms.sentries) if (s.owner == owner) return true;
        return false;
    };
    switch (equipmentType(2)) {
        case GT_DRONE:
            if (step(-1, GT_DRONE, pvpDroneCharges, pvpDroneLaunchT > 0 || pvpDroneScanUntil > pvpm.t, rechargeSeconds(GT_DRONE)))
                if (auto* p = pvpm.find(me)) p->droneCharges = std::max(p->droneCharges, 1);
            break;
        case GT_SENTRY: step(-1, GT_SENTRY, sentryCharges, sentryOut(me), rechargeSeconds(GT_SENTRY)); break;
        case GT_DSHK: step(-1, GT_DSHK, dshk.charges, dshk.deployed, rechargeSeconds(GT_DSHK)); break;
        case GT_ANTIAIR: {
            auto it = antiAir.units.find(me);
            if (it != antiAir.units.end() && it->second.life == airLife(me))
                step(-1, GT_ANTIAIR, it->second.ammo, it->second.equipped, rechargeSeconds(GT_ANTIAIR));
            break;
        }
        default: break;
    }
    if (!authority) return;
    if (pvpOn()) for (auto& p : pvpm.pl) if (p.present && p.alive) {
        if (step(p.id, GT_DRONE, p.droneCharges, p.droneUntil > pvpm.t, rechargeSeconds(GT_DRONE) * HOST_LEAD)) {
            if (p.id == me) pvpDroneCharges = 1;
            else if (net.active()) {
                ++p.droneGrant;
                net.sendToPlayer(p.id, "PR " + std::to_string(pvpm.epoch) + " " + std::to_string(p.id) + " " + std::to_string(p.life) + " 1 " + std::to_string(p.droneGrant));
            }
        }
    }
    for (auto& d : sentryRuntime.deployments)
        step(d.first, GT_SENTRY, d.second.charges, sentryOut(d.first), rechargeSeconds(GT_SENTRY) * HOST_LEAD);
    for (auto& gun : dshkRemotes)
        if (step(gun.first, GT_DSHK, gun.second.charges, gun.second.deployed, rechargeSeconds(GT_DSHK) * HOST_LEAD)) dshkSync = 0;
    for (auto& unit : antiAir.units)
        if (unit.first != me && step(unit.first, GT_ANTIAIR, unit.second.ammo, unit.second.equipped, rechargeSeconds(GT_ANTIAIR) * HOST_LEAD)) antiAirSync(true);
}
float Game::fieldCharge() const {
    const int type = equipmentType(2);
    if (grenadeCount(type) > 0) return 1.f;
    const auto it = fieldTimers.find({-1, type});
    return it == fieldTimers.end() ? 0.f : clampf(it->second / rechargeSeconds(type), 0.f, 1.f);
}
