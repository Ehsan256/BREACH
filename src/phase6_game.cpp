// Phase 6 Game glue: BLACK BOX / CONVOY AMBUSH presentation, Mutation
// Draft UI + LAN requests, dynamic-event feed/effects. Pure rules and
// host match logic live in phase6.cpp (docs/PHASE6.md).
#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <map>
#include <vector>

const p6::MutationStacks& Game::p6Stacks(int playerId) const {
    static const p6::MutationStacks none;
    auto it = p6local.stacks.find(playerId);
    return it == p6local.stacks.end() ? none : it->second;
}
float Game::p6DraftDamageScale(bool melee) const {
    if (!matchApplied.mutationDraft) return 1.f;
    const auto& s = p6Stacks(pvpLocalId());
    return melee ? p6::mutMeleeScale(s) : p6::mutDamageScale(s);
}

void Game::p6DraftOpen(int wave) {
    if (!matchApplied.mutationDraft) return;
    if (gameMode != MODE_ZOMBIE && gameMode != MODE_GAUNTLET) return;
    p6local.draftWave = wave;
    p6local.draftSeed = 0x51ab3u ^ (unsigned)(mapIndex * 131u);
    p6local.draftUntil = gameTime + p6::DRAFT_SECONDS;
    p6local.draftPicked = false;
    addFeed("MUTATION DRAFT - PRESS 7 / 8 / 9", Vec3(.65f, 1, .5f));
    // Bots auto-pick immediately (deterministic weighted choice).
    for (const auto& slot : botRoster) {
        int offer[p6::DRAFT_CHOICES];
        p6::draftOffer(p6local.draftSeed, wave, slot.id, offer);
        p6DraftPick(slot.id, wave, offer[p6::draftBotPick(p6local.draftSeed, wave, slot.id)], false);
    }
}

bool Game::p6DraftPick(int playerId, int wave, int mut, bool fromNet) {
    if (!matchApplied.mutationDraft || mut < 0 || mut >= p6::MUT_COUNT) return false;
    if (wave != p6local.draftWave) return false;
    if (!p6::draftOfferContains(p6local.draftSeed, wave, playerId, mut)) return false;
    auto& stacks = p6local.stacks[playerId];
    if (stacks.total() >= wave) return false;   // one pick per wave, ever
    stacks.n[mut]++;
    if (playerId == pvpLocalId()) {
        p6local.draftPicked = true;
        if (mut == p6::MUT_HEALTH) player.health = std::min(p6::mutMaxHealth(stacks), player.health + 25.f);
        if (mut == p6::MUT_ARMOR) player.armor = std::min(100.f, player.armor + 25.f);
        if (mut == p6::MUT_AMMO)
            for (int w = 0; w < WEAPON_COUNT; w++)
                if (weapons[w].reserve >= 0) weapons[w].reserve = std::max(weapons[w].reserve, WEAPONS[w].magSize * 6);
        addFeed(std::string("MUTATION: ") + p6::mutationName(mut), Vec3(.65f, 1, .5f));
        audio.play(SND_UI, .5f);
    }
    (void)fromNet;
    return true;
}

namespace {
// BLACK BOX local carrier kit lock state (one local player per process).
struct BbKitLock {
    bool active = false;
    int pistol = -1;
    int grenades = 0, flash = 0, smoke = 0, shock = 0, emp = 0;
    float feedAt = -99.f;
};
BbKitLock g_bbKit;
bool bbIsPistol(int w) {
    if (w < 0 || w >= WEAPON_COUNT || WEAPONS[w].kind != 0) return false;
    const armory::WeaponMeta* meta = armory::weaponMeta(w);
    return meta && (int)meta->category == 5;   // PISTOL == 5
}
} // namespace

void Game::p6Update(float dt) {
    const bool authority = !net.active() || net.isHost();
    // Convoy client requests collected here, applied in the convoy block
    // below (host validates epoch/life/team/cooldown there).
    struct CvReq { int player; char kind; int epoch, life, value, yaw; };
    std::vector<CvReq> cvReqs;
    if (net.isHost()) {
        for (auto it = net.evModeIn.begin(); it != net.evModeIn.end();) {
            const std::string& line = it->line;
            if (line.rfind("MI CV ", 0) == 0) {
                std::istringstream in(line.substr(6));
                char kind = 0; int epoch, life, value = 0, yaw = 0; std::string extra;
                if (in >> kind >> epoch >> life && (kind == 'C' || kind == 'K' || kind == 'A')) {
                    if (kind == 'K') in >> value;
                    if (kind == 'A') in >> yaw;
                    if (!(in >> extra)) cvReqs.push_back({it->player, kind, epoch, life, value, yaw});
                }
                it = net.evModeIn.erase(it);
            } else if (line.rfind("MI MD ", 0) == 0) {
                std::istringstream in(line.substr(6));
                int wave, mut; std::string extra;
                if (in >> wave >> mut && !(in >> extra))
                    p6DraftPick(it->player, wave, mut, true);   // host validates the offer
                it = net.evModeIn.erase(it);
            } else ++it;
        }
    }
    // Draft input (7/8/9) + timeout auto-pick so nobody stalls a wave.
    if (!p6local.draftPicked && p6local.draftWave > 0 &&
        (gameMode == MODE_ZOMBIE || gameMode == MODE_GAUNTLET)) {
        int offer[p6::DRAFT_CHOICES];
        p6::draftOffer(p6local.draftSeed, p6local.draftWave, pvpLocalId(), offer);
        for (int i = 0; i < p6::DRAFT_CHOICES; i++) {
            if (pressed['7' + i]) {
                pressed['7' + i] = false;
                if (authority) p6DraftPick(pvpLocalId(), p6local.draftWave, offer[i], false);
                else {
                    net.sendModeInput("MI MD " + std::to_string(p6local.draftWave) + " " + std::to_string(offer[i]));
                    p6DraftPick(pvpLocalId(), p6local.draftWave, offer[i], false);   // local apply; host validates same offer
                }
                break;
            }
        }
        if (!p6local.draftPicked && gameTime >= p6local.draftUntil)
            p6DraftPick(pvpLocalId(), p6local.draftWave,
                        offer[p6::draftBotPick(p6local.draftSeed, p6local.draftWave, pvpLocalId())], false);
    }
    // Regen mutation.
    if (state == ST_PLAY && player.health > 0 && matchApplied.mutationDraft) {
        const float regen = p6::mutRegenPerSec(p6Stacks(pvpLocalId()));
        if (regen > 0)
            player.health = std::min(p6::mutMaxHealth(p6Stacks(pvpLocalId())),
                                     player.health + regen * dt);
    }
    if (!pvpOn()) { g_bbKit.active = false; return; }
    // BLACK BOX carrier kit: auto-equip the pistol on pickup and lock
    // switching / grenades / streaks while carrying, with clear feedback
    // (the host seal in pvp_health.cpp is the backstop, never the UX).
    {
        const bool carrying = blackBoxOn() && pvpm.p6Carrier(pvpLocalId()) &&
                              state == ST_PLAY && player.health > 0;
        if (carrying && !g_bbKit.active) {
            g_bbKit.active = true;
            g_bbKit.pistol = bbIsPistol(carry.secondary) ? carry.secondary
                           : bbIsPistol(carry.primary) ? carry.primary : W_DEAGLE;
            if (weapons[g_bbKit.pistol].mag <= 0 && weapons[g_bbKit.pistol].reserve <= 0) {
                weapons[g_bbKit.pistol].mag = WEAPONS[g_bbKit.pistol].magSize;
                weapons[g_bbKit.pistol].reserve = WEAPONS[g_bbKit.pistol].magSize * 4;
            }
            g_bbKit.grenades = grenades; g_bbKit.flash = flashGren;
            g_bbKit.smoke = smokeGren; g_bbKit.shock = shockCharges; g_bbKit.emp = empCharges;
            grenades = flashGren = smokeGren = shockCharges = empCharges = 0;
            cancelReload();
            curWeapon = lastWeapon = g_bbKit.pistol;
            weapons[curWeapon].switchTimer = .42f;
            addFeed("BLACK BOX IN OFF HAND - PISTOL ONLY, NO GRENADES/STREAKS", Vec3(1, .8f, .35f));
            audio.play(SND_EQUIP, .5f);
        } else if (carrying) {
            grenades = flashGren = smokeGren = shockCharges = empCharges = 0;
            streakLockT = std::max(streakLockT, .5f);   // streak key sealed while carrying
            if (!bbIsPistol(curWeapon)) {
                cancelReload();
                curWeapon = lastWeapon = g_bbKit.pistol;
                weapons[curWeapon].switchTimer = .42f;
                if (gameTime - g_bbKit.feedAt > 2.f) {
                    g_bbKit.feedAt = gameTime;
                    addFeed("CARRYING THE BOX - PISTOL ONLY", Vec3(1, .65f, .3f));
                }
            }
        } else if (g_bbKit.active) {
            g_bbKit.active = false;
            // Restore the sealed grenades only if we lived to drop the
            // case; a death respawn refills them anyway.
            if (player.health > 0 && state == ST_PLAY) {
                grenades += g_bbKit.grenades; flashGren += g_bbKit.flash;
                smokeGren += g_bbKit.smoke; shockCharges += g_bbKit.shock;
                empCharges += g_bbKit.emp;
            }
        }
    }
    pvpm.eventsOn = matchApplied.dynamicEvents;
    // ---- CONVOY AMBUSH glue (experimental, default OFF): world knowledge
    // the pure rules cannot see -- LOS contest, ground snap, route-block
    // probe, truck push-out -- plus ambusher class select / G ability /
    // swing claw requests. Authored routes/colliders are still TODO, so
    // a blocked route halts the truck honestly instead of ghosting
    // through a building.
    if (convoyOn() && !pvpm.over) {
        static std::map<int, float> abilityReady;
        static int abilityEpoch = -1, classSentEpoch = -1, classSentKind = -1;
        if (abilityEpoch != pvpm.epoch) { abilityEpoch = pvpm.epoch; abilityReady.clear(); }
        auto convoyAbility = [&](int id, float yaw) {
            if (!authority) return;
            auto* who = pvpm.find(id);
            if (!who || !who->alive || who->team != 1) return;
            if (pvpm.t < abilityReady[id]) return;
            const int kind = who->infection.kind;
            const float cd = kind == INFECTION_SCREAMER ? 12.f : kind == INFECTION_BRUTE ? 10.f : 8.f;
            abilityReady[id] = pvpm.t + cd;
            const Vec3 at = id == pvpLocalId() ? player.pos : who->pos;
            const Vec3 fwd(-std::sin(yaw), 0, -std::cos(yaw));
            if (kind == INFECTION_SCREAMER) {
                for (auto& v : pvpm.pl) {
                    if (!v.present || !v.alive || v.team != 0) continue;
                    const Vec3 vp = v.id == pvpLocalId() ? player.pos : v.pos;
                    if (length(vp - at) <= 16.f &&
                        lineOfSight(at + Vec3(0, 1.2f, 0), vp + Vec3(0, 1.2f, 0)))
                        pvpm.nm.ensure(v.id).revealUntil = pvpm.t + 4.f;
                }
                audio.playAt(SND_ZOMBIE_GROWL, at, cameraPos(), cameraRight(), .7f, 1.5f);
            } else if (kind == INFECTION_BRUTE) {
                for (auto& v : pvpm.pl) {
                    if (!v.present || !v.alive || v.team != 0) continue;
                    const Vec3 vp = v.id == pvpLocalId() ? player.pos : v.pos;
                    const float d = length(vp - at);
                    if (d > 5.5f || !lineOfSight(at + Vec3(0, 1.f, 0), vp + Vec3(0, 1.f, 0))) continue;
                    Vec3 away = vp - at; away.y = 0;
                    if (length2(away) > .01f) away = normalize(away);
                    if (v.id == pvpLocalId()) {
                        player.vel.x += away.x * 9.f; player.vel.z += away.z * 9.f;
                        player.vel.y = std::max(player.vel.y, 3.f);
                    }
                    for (auto& e : enemies) if (e.pvpBotId == v.id && e.alive) {
                        e.vel.x += away.x * 9.f; e.vel.z += away.z * 9.f;
                        e.vel.y = std::max(e.vel.y, 3.f);
                    }
                    pvpDamage(id, v.id, 35.f * (1.f - d / 9.f), false, at, newmodes::EVOLVE_SLAM_WEAPON);
                }
                audio.playAt(SND_EXPLOSION, at, cameraPos(), cameraRight(), .5f, 1.4f);
            } else {
                // Lunge/leap for host-owned bodies (bots); remote humans
                // predict the same impulse on their own client.
                for (auto& e : enemies) if (e.pvpBotId == id && e.alive) {
                    const float power = kind == INFECTION_HARPY ? 8.f : 12.f;
                    e.vel.x = fwd.x * power; e.vel.z = fwd.z * power;
                    e.vel.y = std::max(e.vel.y, kind == INFECTION_HARPY ? 9.f : 2.5f);
                }
            }
            if (id == pvpLocalId())
                addFeed(std::string(infectionClassDef(kind).name) + " ABILITY", Vec3(.65f, 1, .5f));
        };
        for (const auto& req : cvReqs) {
            auto* who = pvpm.find(req.player);
            if (!who || req.epoch != pvpm.epoch || req.life != who->life || who->team != 1) continue;
            if (req.kind == 'C') p6::convoyTruckClaw(pvpm, req.player);
            else if (req.kind == 'K' && req.value >= 0 && req.value < INFECTION_CLASS_COUNT)
                who->infection.selected = req.value;   // applies next life (spawnNow)
            else if (req.kind == 'A' && std::abs(req.yaw) <= 3142)
                convoyAbility(req.player, req.yaw * .001f);
        }
        if (authority) {
            // LOS-verified contesters for the pure tick.
            pvpm.p6.contestKnown = true;
            pvpm.p6.contestIds.clear();
            for (const auto& q : pvpm.pl) {
                if (!q.present || !q.alive || q.team != 1) continue;
                const Vec3 qp = q.id == pvpLocalId() ? player.pos : q.pos;
                const float dx = qp.x - pvpm.p6.truckPos.x, dz = qp.z - pvpm.p6.truckPos.z;
                if (dx * dx + dz * dz <= p6::CV_CONTEST_R * p6::CV_CONTEST_R &&
                    std::fabs(qp.y - pvpm.p6.truckPos.y) < 3.f &&
                    lineOfSight(qp + Vec3(0, 1.2f, 0), pvpm.p6.truckPos + Vec3(0, 1.2f, 0)))
                    pvpm.p6.contestIds.push_back(q.id);
            }
            // Ground snap (centre + corners, eased) and blocked probe.
            const float yaw = pvpm.p6.truckYaw;
            const Vec3 fwd(-std::sin(yaw), 0, -std::cos(yaw));
            const Vec3 side(std::cos(yaw), 0, -std::sin(yaw));
            float lo = 1e9f, hi = -1e9f;
            for (float a : {-2.6f, 0.f, 3.4f}) for (float b : {-.9f, .9f}) {
                const Vec3 at = pvpm.p6.truckPos + fwd * a + side * b;
                const float g = groundHeightAt(at.x, at.z, .8f, pvpm.p6.truckPos.y, 1.4f);
                lo = std::min(lo, g); hi = std::max(hi, g);
            }
            const float targetY = (lo + hi) * .5f;
            const float step = std::max(dt, .001f) * 3.f;
            pvpm.p6.truckPos.y += clampf(targetY - pvpm.p6.truckPos.y, -step, step);
            const Vec3 ahead = pvpm.p6.truckPos + fwd * 5.4f;
            pvpm.p6.routeBlocked = circleBlocked(ahead.x, ahead.z, pvpm.p6.truckPos.y,
                                                 1.25f, 2.3f, .7f);
        }
        // Push bodies out of the truck box (mobile cover, no standing
        // inside the cargo). Local body on every peer; bots on host.
        auto pushOut = [&](Vec3& pos) {
            const float yaw = pvpm.p6.truckYaw;
            const Vec3 fwd(-std::sin(yaw), 0, -std::cos(yaw));
            const Vec3 side(std::cos(yaw), 0, -std::sin(yaw));
            Vec3 rel = pos - pvpm.p6.truckPos;
            if (rel.y < -.5f || rel.y > 2.3f) return;
            const float along = rel.x * fwd.x + rel.z * fwd.z;
            const float lat = rel.x * side.x + rel.z * side.z;
            if (along < -3.55f || along > 5.15f || std::fabs(lat) > 1.5f) return;
            const float penLat = 1.5f - std::fabs(lat);
            const float penAlong = std::min(along + 3.55f, 5.15f - along);
            if (penLat <= penAlong) pos = pos + side * ((lat >= 0 ? penLat : -penLat));
            else pos = pos + fwd * (along < .8f ? -penAlong : penAlong);
        };
        if (state == ST_PLAY && player.health > 0) pushOut(player.pos);
        if (authority) for (auto& e : enemies) if (e.pvpBotId && e.alive) {
            pushOut(e.pos);
            if (auto* bot = pvpm.find(e.pvpBotId)) bot->pos = e.pos;
        }
        // Local ambusher: class select (next life) + G ability.
        const auto* me = pvpm.find(pvpLocalId());
        if (me && me->team == 1 && state == ST_PLAY && me->alive) {
            auto sendClass = [&]() {
                if (authority) {
                    if (auto* self = pvpm.find(pvpLocalId()))
                        self->infection.selected = infectionPreference;
                } else net.sendModeInput("MI CV K " + std::to_string(pvpm.epoch) + " " +
                    std::to_string(me->life) + " " + std::to_string(infectionPreference));
                classSentEpoch = pvpm.epoch; classSentKind = infectionPreference;
            };
            if (classSentEpoch != pvpm.epoch || classSentKind != infectionPreference) sendClass();
            if (actPressed(ACT_GRENADE_TYPE)) {
                infectionPreference = (infectionPreference + 1) % INFECTION_CLASS_COUNT;
                sendClass();
                addFeed(std::string("NEXT FORM: ") + infectionClassDef(infectionPreference).name +
                        " (NEXT LIFE)", Vec3(.8f, .9f, 1));
                audio.play(SND_UI, .45f);
            }
            if (actPressed(ACT_GRENADE)) {
                const int yaw = (int)std::lround(std::remainder(player.yaw, 2 * PI) * 1000);
                if (authority) convoyAbility(me->id, player.yaw);
                else net.sendModeInput("MI CV A " + std::to_string(pvpm.epoch) + " " +
                    std::to_string(me->life) + " " + std::to_string(yaw));
                // Local prediction for movement forms.
                const Vec3 fwd(-std::sin(player.yaw), 0, -std::cos(player.yaw));
                if (me->infection.kind == INFECTION_HARPY) {
                    player.vel.x = fwd.x * 8.f; player.vel.z = fwd.z * 8.f;
                    player.vel.y = std::max(player.vel.y, 9.f); player.onGround = false;
                } else if (me->infection.kind != INFECTION_SCREAMER &&
                           me->infection.kind != INFECTION_BRUTE) {
                    player.vel.x = fwd.x * 12.f; player.vel.z = fwd.z * 12.f;
                    player.vel.y = std::max(player.vel.y, 2.5f);
                }
                audio.play(SND_KNIFE, .45f, 0, 1.2f);
            }
        }
    }

    // Host events -> feed (clients see the same state via PV P6; the
    // event banner below is snapshot-driven on every peer).
    for (const auto& ev : pvpm.p6.events) {
        const int me = pvpLocalId();
        switch (ev.type) {
            case P6Event::BB_PICKUP:
                addFeed(ev.a == me ? "YOU HAVE THE BLACK BOX - PISTOL ONLY, +50 ARMOR"
                                   : "BLACK BOX TAKEN - HUNT THE MARKER", Vec3(1, .8f, .35f));
                audio.play(SND_WAVE_START, .45f, 0, 1.2f);
                break;
            case P6Event::BB_DROP:
                addFeed(ev.b == me ? "CARRIER DOWN +" + std::to_string(p6::BB_KILL_BOUNTY) + " - GRAB THE BOX!"
                                   : "BLACK BOX DROPPED", Vec3(1, .6f, .3f));
                break;
            case P6Event::BB_RETURN: addFeed("BLACK BOX RETURNED TO MID", Vec3(.8f, .85f, .9f)); break;
            case P6Event::CV_CHECKPOINT:
                addFeed("CONVOY CHECKPOINT " + std::to_string(ev.a) + "/3 - TRUCK REPAIRED", Vec3(.45f, 1, .55f));
                audio.play(SND_WAVE_START, .5f);
                break;
            case P6Event::CV_CAR_DOWN: addFeed("ESCORT CAR WRECKED", Vec3(1, .45f, .3f)); break;
            case P6Event::CV_TRUCK_DOWN: addFeed("THE TRUCK IS DESTROYED", Vec3(1, .35f, .25f)); break;
            case P6Event::CV_TRUCK_CLAW:
                if (ev.a == me) { hitmarker = .22f; hitmarkerHead = false; audio.play(SND_BASH_HIT, .7f, 0, .8f); }
                break;
            case P6Event::EV_WARN:
                addFeed(std::string(p6::mapEventName(ev.a)) + " IN 10S", Vec3(.55f, .8f, 1));
                audio.play(SND_UI, .5f, 0, .8f);
                break;
            case P6Event::EV_START:
                addFeed(p6::mapEventName(ev.a), Vec3(.55f, .8f, 1));
                audio.play(SND_WAVE_START, .5f, 0, .9f);
                break;
            case P6Event::EV_END: addFeed("EVENT OVER", Vec3(.8f, .85f, .9f)); break;
            case P6Event::EV_AIRDROP_TAKEN:
                if (ev.a == me) { addFeed("AIRDROP CLAIMED +60 HP +50 ARMOR", Vec3(.45f, 1, .55f)); progObjective(); }
                else addFeed("AIRDROP CLAIMED", Vec3(.8f, .85f, .9f));
                break;
        }
    }
    pvpm.p6.events.clear();
    // Storm wind pushes the local body (host state, local physics).
    if (state == ST_PLAY && pvpm.p6.evKind == p6::EV_STORM && pvpm.t < pvpm.p6.evUntil) {
        const float push = p6::eventWindPush(p6::EV_STORM);
        player.vel.x += push * dt * 2.2f;
        player.vel.z += push * dt * .8f;
    }
    (void)authority;
}

void Game::p6DrawWorld() {
    if (!pvpm.active) return;
    sceneShader.set1i("uUseTex", 0);
    auto box = [&](const Vec3& c, const Vec3& s, const Vec3& col, float yaw = 0) {
        sceneShader.setMat4("uModel", Mat4::translation(c) * Mat4::rotationY(yaw) * Mat4::scaling(s));
        sceneShader.set3f("uBaseColor", col);
        cubeMesh.draw();
    };
    const float bob = std::sin(pvpm.t * 3.0f) * 0.08f;
    if (blackBoxOn()) {
        const Vec3 at = pvpm.p6.carrier >= 0 ? pvpm.p6.casePos + Vec3(0, 2.5f + bob, 0)
                                             : pvpm.p6.casePos + Vec3(0, .55f + bob, 0);
        box(at, Vec3(.62f, .42f, .62f), Vec3(.12f, .12f, .14f));            // the case
        box(at + Vec3(0, .26f, 0), Vec3(.66f, .08f, .66f), Vec3(2.8f, .5f, .3f));
        if (pvpm.p6.carrier >= 0)   // permanent marker beacon
            box(at + Vec3(0, 2.2f, 0), Vec3(.16f, 4.4f, .16f), Vec3(2.8f, .45f, .3f));
        else
            box(at + Vec3(0, 1.6f, 0), Vec3(.12f, 3.2f, .12f), Vec3(2.6f, 1.9f, .35f));
    }
    if (convoyOn()) {
        const Vec3 t = pvpm.p6.truckPos;
        const float yaw = pvpm.p6.truckYaw;
        const float hpFrac = std::max(0.f, pvpm.p6.truckHp / p6::CV_TRUCK_HP);
        box(t + Vec3(0, 1.15f, 0), Vec3(2.3f, 2.3f, 6.4f), Vec3(.32f, .38f, .3f), yaw);       // cargo bed
        box(t + Vec3(-std::sin(yaw) * 3.9f, .95f, -std::cos(yaw) * 3.9f),
            Vec3(2.1f, 1.9f, 1.8f), Vec3(.22f, .3f, .34f), yaw);                              // cab
        box(t + Vec3(0, 2.75f, 0), Vec3(2.5f * hpFrac, .18f, .3f),
            Vec3(2.4f * (1 - hpFrac), 2.2f * hpFrac, .3f), yaw);                              // HP bar
        for (int i = 0; i < 2; i++) {   // escort cars (Death Race car state)
            const DeathRaceCar& car = pvpm.p6.cars[i];
            if (car.health <= 0) continue;
            box(car.pos + Vec3(0, .55f, 0), Vec3(1.8f, 1.1f, 4.2f), Vec3(.2f, .45f, .9f), car.yaw);
            box(car.pos + Vec3(0, 1.25f, 0), Vec3(1.6f, .5f, 2.0f), Vec3(.15f, .3f, .6f), car.yaw);
        }
        // Truck beacon + scream-revealed escorts.
        box(t + Vec3(0, 4.6f + bob, 0), Vec3(.5f, .5f, .5f), Vec3(2.6f, 1.9f, .35f));
        box(t + Vec3(0, 7.f, 0), Vec3(.14f, 4.4f, .14f), Vec3(2.6f, 1.9f, .35f));
        for (const auto& q : pvpm.pl) {
            if (!q.present || !q.alive || q.team != 0 || q.id == pvpLocalId() || !pvpm.nmRevealed(q.id)) continue;
            box(q.pos + Vec3(0, 2.6f + bob, 0), Vec3(.34f, .34f, .34f), Vec3(2.8f, .4f, 2.2f));
        }
        // Next checkpoint marker.
        if (pvpm.rules && pvpm.p6.checkpoint < 2 &&
            pvpm.p6.checkpoint < (int)pvpm.rules->points.size()) {
            const Vec3 cp = pvpm.rules->points[pvpm.p6.checkpoint].pos;
            box(cp + Vec3(0, 2.4f + bob, 0), Vec3(.5f, .5f, .5f), Vec3(.3f, 2.4f, .8f));
        }
    }
    if (pvpm.p6.evKind == p6::EV_AIRDROP && !pvpm.p6.evTaken && pvpm.t < pvpm.p6.evUntil) {
        box(pvpm.p6.evPos + Vec3(0, .6f + bob, 0), Vec3(.9f, .9f, .9f), Vec3(.35f, .5f, .25f));
        box(pvpm.p6.evPos + Vec3(0, 2.6f, 0), Vec3(.14f, 4.f, .14f), Vec3(.4f, 2.2f, 2.6f));
    }
}

void Game::p6Hud() {
    const float ui = hudUi((float)width, (float)height), cx = width * .5f;
    // Mutation draft cards (Zombie/Gauntlet).
    if (!p6local.draftPicked && p6local.draftWave > 0 &&
        (gameMode == MODE_ZOMBIE || gameMode == MODE_GAUNTLET) && state == ST_PLAY) {
        int offer[p6::DRAFT_CHOICES];
        p6::draftOffer(p6local.draftSeed, p6local.draftWave, pvpLocalId(), offer);
        const float cardW = 230 * ui, cardH = 92 * ui, gap = 14 * ui;
        const float x0 = cx - (cardW * 3 + gap * 2) * .5f, y = height * .62f;
        hud.centered(fontSmall, cx, y - 34 * ui, .4f * ui, Vec4(.65f, 1, .5f, 1),
                     "MUTATION DRAFT - WAVE " + std::to_string(p6local.draftWave) +
                     " (" + std::to_string(std::max(0, (int)std::ceil(p6local.draftUntil - gameTime))) + "S)");
        for (int i = 0; i < p6::DRAFT_CHOICES; i++) {
            const float x = x0 + i * (cardW + gap);
            hud.rect(x, y, cardW, cardH, Vec4(.02f, .05f, .03f, .82f));
            hud.rect(x, y, cardW, 3 * ui, Vec4(.4f, .95f, .45f, .95f));
            hud.centered(fontSmall, x + cardW * .5f, y + 16 * ui, .36f * ui,
                         Vec4(.92f, .95f, .9f, 1),
                         "[" + std::to_string(7 + i) + "] " + p6::mutationName(offer[i]));
            hud.centered(fontSmall, x + cardW * .5f, y + 48 * ui, .3f * ui,
                         Vec4(.75f, .85f, .75f, 1), p6::mutationDesc(offer[i]));
            const int stacks = p6Stacks(pvpLocalId()).n[offer[i]];
            if (stacks > 0)
                hud.centered(fontSmall, x + cardW * .5f, y + 70 * ui, .28f * ui,
                             Vec4(.55f, .8f, 1, 1), "STACKS: " + std::to_string(stacks));
        }
    }
    if (!pvpOn() || pvpm.over) return;
    const auto* me = pvpm.find(pvpLocalId());
    if (!me) return;
    // Blackout: the world goes dark for everyone (bots lose sight too).
    if (pvpm.p6.evKind == p6::EV_BLACKOUT && pvpm.t < pvpm.p6.evUntil)
        hud.rectTex(0, 0, (float)width, (float)height, 0, 0, 1, 1, Vec4(0, 0, .02f, .55f));
    std::string line;
    Vec4 col(.92f, .95f, .9f, .95f);
    if (blackBoxOn()) {
        int leader = 0;
        for (const auto& p : pvpm.pl) if (p.present) leader = std::max(leader, p.score);
        line = pvpm.p6.carrier == me->id
            ? "YOU HOLD THE BOX " + std::to_string(me->score) + "/" + std::to_string(p6::BB_TARGET) + " - PISTOL ONLY, MARKED"
            : "BOX " + std::to_string(me->score) + "/" + std::to_string(p6::BB_TARGET) +
              " - LEADER " + std::to_string(leader) +
              (pvpm.p6.carrier >= 0 ? " - HUNT THE MARKER" : " - GRAB THE CASE AT MID");
        if (pvpm.p6.carrier == me->id) col = Vec4(1, .8f, .35f, 1);
    } else if (convoyOn()) {
        const int hpPct = (int)std::lround(100.f * pvpm.p6.truckHp / p6::CV_TRUCK_HP);
        const int progPct = (int)std::lround(pvpm.p6.truckProg * 100.f);
        const std::string state_ = pvpm.p6.routeBlocked ? "ROUTE BLOCKED"
            : pvpm.p6.truckMoving && pvpm.p6.truckContested ? "SLOWED 40% - CONTESTED"
            : pvpm.p6.truckMoving ? "ROLLING"
            : pvpm.p6.truckContested ? "STOPPED - 2+ INFECTED CONTESTING"
            : "STOPPED - ESCORT MUST STAY NEAR";
        if (!me->alive && me->respawnAt > pvpm.t)
            line = "RESPAWN WAVE IN " + std::to_string((int)std::ceil(me->respawnAt - pvpm.t)) +
                   "S - TRUCK " + std::to_string(progPct) + "% - HP " + std::to_string(hpPct) + "%";
        else if (me->team == 0)
            line = "ESCORT THE TRUCK " + std::to_string(progPct) + "% - HP " + std::to_string(hpPct) +
                   "% - CHECKPOINT " + std::to_string(pvpm.p6.checkpoint) + "/3 - " + state_;
        else
            line = std::string("INFECTED AMBUSH: ") + infectionClassDef(me->infection.kind).name +
                   " - TRUCK " + std::to_string(progPct) + "% HP " + std::to_string(hpPct) + "% - " + state_ +
                   " - [LMB] CLAW TRUCK/CARS - [" + keyName(g_set.key[ACT_GRENADE]) + "] ABILITY - [" +
                   keyName(g_set.key[ACT_GRENADE_TYPE]) + "] NEXT FORM: " +
                   infectionClassDef(infectionPreference).name;
        if (pvpm.p6.truckContested || pvpm.p6.routeBlocked) col = Vec4(1, .55f, .35f, 1);
        // Route progress bar under the objective line.
        const float barW = 340 * ui, barX = cx - barW * .5f, barY = 84 * ui;
        hud.rect(barX, barY, barW, 7 * ui, Vec4(.08f, .1f, .12f, .8f));
        hud.rect(barX, barY, barW * clampf(pvpm.p6.truckProg, 0.f, 1.f), 7 * ui,
                 Vec4(.35f, .9f, .45f, .95f));
        for (int i = 1; i < 3; i++)
            hud.rect(barX + barW * i / 3.f - ui, barY - 2 * ui, 2 * ui, 11 * ui,
                     Vec4(.92f, .95f, .9f, .9f));
    }
    if (!line.empty())
        hud.centered(fontSmall, cx, 64 * ui, .34f * ui, col, line);
    if (blackBoxOn() && pvpm.p6.carrier != me->id && me->alive) {
        // Edge/compass marker for the case (carrier or dropped): a diamond
        // that slides along the top of the screen with bearing + distance,
        // so the occluded world beacon is never the only cue.
        const Vec3 to = pvpm.p6.casePos - player.pos;
        const float dist = std::sqrt(to.x * to.x + to.z * to.z);
        float diff = std::atan2(-to.x, -to.z) - player.yaw;
        while (diff > PI) diff -= 2 * PI;
        while (diff < -PI) diff += 2 * PI;
        const float mx = cx + clampf(diff / 1.25f, -1.f, 1.f) * width * .42f;
        const float my = 104 * ui, r = 9 * ui;
        const Vec4 mark(1, .55f, .3f, 1);
        hud.line(mx - r, my, mx, my - r, 2 * ui, mark);
        hud.line(mx, my - r, mx + r, my, 2 * ui, mark);
        hud.line(mx + r, my, mx, my + r, 2 * ui, mark);
        hud.line(mx, my + r, mx - r, my, 2 * ui, mark);
        hud.centered(fontSmall, mx, my + r + 4 * ui, .3f * ui, mark,
                     "BOX " + std::to_string((int)std::lround(dist)) + "M");
    }
    if (pvpm.p6.evKind != p6::EV_NONE && pvpm.t < pvpm.p6.evUntil)
        hud.centered(fontSmall, cx, 112 * ui, .34f * ui, Vec4(.55f, .8f, 1, 1),
                     std::string(p6::mapEventName(pvpm.p6.evKind)) + " - " +
                     std::to_string(std::max(0, (int)std::ceil(pvpm.p6.evUntil - pvpm.t))) + "S");
}
