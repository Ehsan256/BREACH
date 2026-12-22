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
    // ---- CONVOY AMBUSH glue: world knowledge the pure rules cannot
    // see -- LOS contest, ground snap, route-block probe, truck/car
    // push-out -- plus ambusher class select / G ability / swing claw
    // requests. The truck follows the authored AMBUSH PASS centreline
    // (level_convoy.cpp, clearance-tested); the probe is the backstop
    // that halts it instead of ghosting through anything unexpected.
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
            // Blocked probe over the truck footprint (nose + flanks):
            // on the authored route this never fires, but if anything
            // ever intrudes the truck stops instead of clipping through.
            pvpm.p6.routeBlocked = false;
            for (float along : {3.2f, 5.6f}) for (float lat : {-1.05f, 0.f, 1.05f}) {
                const Vec3 at = pvpm.p6.truckPos + fwd * along + side * lat;
                if (circleBlocked(at.x, at.z, pvpm.p6.truckPos.y, .62f, 2.9f, .7f))
                    pvpm.p6.routeBlocked = true;
            }
        }
        // Push bodies out of the truck box (mobile cover, no standing
        // inside the cargo). Local body on every peer; bots on host.
        auto pushOutBox = [&](Vec3& pos, const Vec3& centre, float yaw,
                              float alongMin, float alongMax, float latMax, float topY) {
            const Vec3 fwd(-std::sin(yaw), 0, -std::cos(yaw));
            const Vec3 side(std::cos(yaw), 0, -std::sin(yaw));
            Vec3 rel = pos - centre;
            if (rel.y < -.5f || rel.y > topY) return;
            const float along = rel.x * fwd.x + rel.z * fwd.z;
            const float lat = rel.x * side.x + rel.z * side.z;
            if (along < alongMin || along > alongMax || std::fabs(lat) > latMax) return;
            const float penLat = latMax - std::fabs(lat);
            const float penAlong = std::min(along - alongMin, alongMax - along);
            if (penLat <= penAlong) pos = pos + side * ((lat >= 0 ? penLat : -penLat));
            else pos = pos + fwd * (along < (alongMin + alongMax) * .5f ? -penAlong : penAlong);
        };
        auto pushOut = [&](Vec3& pos) {
            // Truck cargo+cab box (matches the model: -3.6..5.1 long).
            pushOutBox(pos, pvpm.p6.truckPos, pvpm.p6.truckYaw, -3.85f, 5.35f, 1.55f, 3.1f);
            for (const auto& car : pvpm.p6.cars)
                if (car.health > 0)
                    pushOutBox(pos, car.pos, car.yaw, -2.7f, 2.7f, 1.25f, 2.2f);   // DR model at .92 scale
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
        // --- the truck, built ONLY from Death Race car parts: same
        // MeshBuilder primitives, palette[2] green + accent, metal /
        // black / silver / cloth constants, grille slats, round
        // headlights with guard tubes, bull bar, mirrors, mudguards,
        // lathe tire + rim + bolts, scar decals and the exact shader
        // roughness/specular/emissive values from deathRaceDraw --
        // scaled up to an 8.7 m cargo truck. Local frame matches the
        // DR model: nose at -z, rear doors at +z. Escort cars below
        // are the literal DR model (drawDeathRaceCarModel).
        struct TruckModel { Mesh body, trim, rubber, lights, tail, wheel, rim, scars; bool ready = false; };
        static TruckModel tm;
        if (!tm.ready) {
            MeshBuilder paint, steel, dark, light, tail, wheel, rim, scars;
            const Vec3 color(.05f, .30f, .12f);              // DR palette[2]
            const Vec3 accent(.72f, .80f, .86f);             // DR blue accent
            const Vec3 metal(.25f, .28f, .30f), black(.055f, .065f, .07f);
            const Vec3 silver(.57f, .61f, .63f), cloth(.23f, .25f, .26f);
            auto tube = [](MeshBuilder& b, Vec3 a, Vec3 e, float r, Vec3 c) {
                b.addCapsule(a, e, r, 10, c);
            };
            // Chassis + side rails (DR chassis, lengthened).
            steel.addRoundedBox({0, .52f, .65f}, {2.10f, .30f, 8.6f}, .08f, metal);
            for (int side : {-1, 1}) {
                tube(steel, {side * .78f, .55f, -4.4f}, {side * .78f, .55f, 3.4f}, .10f, metal);
                // Cargo side panels + accent strips (DR side panel part).
                for (float z : {-.55f, 1.0f, 2.55f}) {
                    paint.addRoundedBox({side * 1.24f, 2.02f, z}, {.08f, 1.72f, 1.42f}, .06f, color * .92f);
                    paint.addBox({side * 1.29f, 2.62f, z}, {.02f, .07f, 1.34f}, accent);
                }
                // Mudguards (DR part, verbatim size) over each axle.
                for (float z : {-3.55f, 1.15f, 2.65f})
                    paint.addRoundedBox({side * 1.04f, 1.20f, z}, {.45f, .14f, 1.35f}, .06f, color);
                // Mirrors (DR part, verbatim).
                tube(steel, {side * 1.08f, 2.28f, -4.05f}, {side * 1.42f, 2.24f, -4.2f}, .035f, metal);
                dark.addRoundedBox({side * 1.42f, 2.26f, -4.2f}, {.15f, .27f, .22f}, .04f, black);
                steel.addBox({side * 1.43f, 2.26f, -4.07f}, {.12f, .20f, .025f}, silver);
                // Tail / reverse lights (DR part, verbatim colours).
                tail.addBox({side * .75f, .89f, 3.68f}, {.27f, .12f, .04f}, {.85f, .025f, .015f});
                light.addBox({side * .45f, .89f, 3.685f}, {.16f, .05f, .02f}, {.9f, .95f, 1});
            }
            // Cargo box + roof + accent stripe (DR roof part, scaled).
            paint.addRoundedBox({0, 2.02f, 1.0f}, {2.5f, 2.0f, 5.2f}, .09f, color);
            paint.addRoundedBox({0, 3.08f, 1.0f}, {2.58f, .14f, 5.35f}, .05f, color);
            paint.addBox({0, 3.16f, 1.0f}, {.34f, .02f, 5.3f}, accent);
            // Rear doors (DR front-face treatment: color*.85).
            for (int side : {-1, 1}) {
                paint.addRoundedBox({side * .62f, 2.02f, 3.62f}, {1.2f, 1.94f, .07f}, .04f, color * .85f);
                for (float y : {1.35f, 2.7f})
                    dark.addBox({side * 1.18f, y, 3.67f}, {.12f, .3f, .05f}, black);
            }
            dark.addBox({0, .89f, 3.66f}, {1.80f, .16f, .05f}, black);
            tail.addBox({0, .89f, 3.69f}, {1.23f, .07f, .04f}, {.85f, .025f, .015f});
            // Cab: DR front panel + open glasshouse pillars + roof.
            paint.addRoundedBox({0, 1.12f, -3.25f}, {2.34f, 1.15f, 2.6f}, .09f, color);
            paint.addBox({0, 2.62f, -3.15f}, {.34f, .02f, 2.3f}, accent);
            paint.addRoundedBox({0, 2.64f, -3.15f}, {2.34f, .13f, 2.4f}, .05f, color);
            for (int side : {-1, 1}) {
                tube(steel, {side * 1.08f, 1.55f, -4.28f}, {side * 1.08f, 2.60f, -4.18f}, .065f, metal);
                tube(steel, {side * 1.08f, 1.55f, -2.05f}, {side * 1.08f, 2.60f, -2.08f}, .07f, metal);
                paint.addRoundedBox({side * 1.14f, 1.85f, -2.6f}, {.12f, .44f, 1.1f}, .04f, color);
            }
            tube(steel, {0, 1.60f, -4.30f}, {0, 2.58f, -4.20f}, .034f, metal);   // split windshield rail
            // Seats (DR cloth seat + headrest, verbatim sizes).
            for (float x : {-.45f, .45f}) {
                dark.addRoundedBox({x, 1.07f, -3.35f}, {.57f, .17f, .57f}, .07f, cloth);
                dark.addRoundedBox({x, 1.36f, -3.02f}, {.56f, .56f, .15f}, .07f, cloth);
                dark.addRoundedBox({x, 1.64f, -3.01f}, {.36f, .18f, .15f}, .06f, cloth);
            }
            // Nose: DR blue face, grille slats, round lamps, bull bar.
            paint.addBox({0, .98f, -4.58f}, {2.2f, .70f, .14f}, color * .85f);
            for (int n = 0; n < 13; n++)
                dark.addRoundedBox({-.81f + n * .135f, 1.02f, -4.67f}, {.065f, .40f, .055f}, .02f, black);
            for (int side : {-1, 1}) {
                light.addCylinderMat(Mat4::translation({side * .88f, 1.12f, -4.70f}) *
                                     Mat4::rotationX(PI * .5f), .16f, .05f, 24, {1, .88f, .62f});
                for (int n = -1; n < 2; n++)
                    tube(steel, {side * .88f - .16f, 1.12f + n * .08f, -4.76f},
                         {side * .88f + .16f, 1.12f + n * .08f, -4.76f}, .013f, black);
            }
            steel.addRoundedBox({0, .65f, -4.84f}, {2.35f, .25f, .30f}, .055f, metal);
            tube(steel, {-.95f, .7f, -4.95f}, {-.95f, 1.48f, -4.95f}, .065f, black);
            tube(steel, {.95f, .7f, -4.95f}, {.95f, 1.48f, -4.95f}, .065f, black);
            tube(steel, {-.95f, 1.48f, -4.95f}, {.95f, 1.48f, -4.95f}, .065f, black);
            // Fuel tank + exhaust stack (DR steel cylinder parts).
            steel.addRoundedBox({1.18f, .72f, -1.2f}, {.42f, .62f, 1.5f}, .08f, metal);
            steel.addCylinder({-1.28f, .25f, -1.78f}, .085f, 2.5f, 16, metal);
            // Tire lathe + lugs + rim + bolts: DR profile at 0.82 scale.
            const float ts = .82f;
            std::vector<Vec2> prof;
            for (Vec2 p : {Vec2{.28f, -.24f}, Vec2{.51f, -.25f}, Vec2{.62f, -.15f}, Vec2{.64f, 0},
                           Vec2{.62f, .15f}, Vec2{.51f, .25f}, Vec2{.28f, .24f}})
                prof.push_back(p * ts);
            wheel.addLathe(prof, 36, black);
            for (int n = 0; n < 32; n++) for (int side : {-1, 1}) {
                const float a = n * 2 * PI / 32 + side * .025f;
                wheel.addBoxMat(Mat4::rotationY(a) * Mat4::translation({.635f * ts, side * .12f * ts, 0}) *
                                Mat4::rotationX(side * .30f),
                                {.055f * ts, .19f * ts, .105f * ts}, {.08f, .09f, .10f});
            }
            rim.addCylinder({0, -.255f * ts, 0}, .29f * ts, .51f * ts, 24, metal);
            for (int side : {-1, 1}) for (int n = 0; n < 6; n++) {
                const float a = n * PI / 3;
                rim.addSphere({.19f * ts * std::cos(a), side * .27f * ts, .19f * ts * std::sin(a)},
                              {.025f, .018f, .025f}, silver, 8, 4);
            }
            // Scar decals (DR part/colour) across both cargo sides.
            for (int side : {-1, 1}) for (int i = 0; i < 16; i++) {
                const float z = -.9f + i * .26f;
                scars.addBoxMat(Mat4::translation({side * 1.29f, 1.7f + (i % 4) * .28f, z}) *
                                Mat4::rotationZ(.2f + i * .11f),
                                {.012f, .025f, .17f}, {.47f, .43f, .37f});
            }
            tm.body = paint.build(); tm.trim = steel.build(); tm.rubber = dark.build();
            tm.lights = light.build(); tm.tail = tail.build();
            tm.wheel = wheel.build(); tm.rim = rim.build(); tm.scars = scars.build();
            tm.ready = true;
        }
        const Vec3 t = pvpm.p6.truckPos;
        const float yaw = pvpm.p6.truckYaw;
        const float hpFrac = std::max(0.f, pvpm.p6.truckHp / p6::CV_TRUCK_HP);
        const float damage = 1.f - hpFrac;
        const Vec3 fwd(-std::sin(yaw), 0, -std::cos(yaw));
        const Vec3 side(std::cos(yaw), 0, -std::sin(yaw));
        const Mat4 root = Mat4::translation(t) * Mat4::rotationY(yaw);
        sceneShader.setMat4("uModel", root);
        sceneShader.set1f("uRoughness", .56f); sceneShader.set1f("uSpecular", .10f);
        sceneShader.set3f("uBaseColor", Vec3(1 - damage * .32f));   // DR panel damage tint
        tm.body.draw();
        if (damage > .08f) { sceneShader.set3f("uBaseColor", Vec3(.5f + damage * .5f)); tm.scars.draw(); }
        sceneShader.set3f("uBaseColor", 1, 1, 1);
        sceneShader.set1f("uRoughness", .43f); sceneShader.set1f("uSpecular", .20f); tm.trim.draw();
        sceneShader.set1f("uRoughness", .96f); sceneShader.set1f("uSpecular", 0); tm.rubber.draw();
        sceneShader.set1f("uEmissive", 1.1f); tm.lights.draw();
        sceneShader.set1f("uEmissive", .25f); sceneShader.set3f("uBaseColor", Vec3(.55f)); tm.tail.draw();
        sceneShader.set3f("uBaseColor", 1, 1, 1); sceneShader.set1f("uEmissive", 0);
        const float spin = pvpm.p6.truckProg * 1112.f / .525f;
        for (float z : {-3.55f, 1.15f, 2.65f}) for (int s = -1; s <= 1; s += 2) {
            const Mat4 at = root * Mat4::translation({s * 1.06f, .525f, z}) *
                            Mat4::rotationZ(PI * .5f) * Mat4::rotationY(spin);
            sceneShader.setMat4("uModel", at);
            sceneShader.set1f("uRoughness", .98f); sceneShader.set1f("uSpecular", 0); tm.wheel.draw();
            sceneShader.set1f("uRoughness", .48f); sceneShader.set1f("uSpecular", .16f); tm.rim.draw();
        }
        // Spare wheel on the rear doors (same DR tire/rim).
        {
            const Mat4 at = root * Mat4::translation({0, 2.0f, 3.82f}) * Mat4::rotationX(PI * .5f);
            sceneShader.setMat4("uModel", at);
            sceneShader.set1f("uRoughness", .98f); sceneShader.set1f("uSpecular", 0); tm.wheel.draw();
            sceneShader.set1f("uRoughness", .48f); sceneShader.set1f("uSpecular", .16f); tm.rim.draw();
        }
        sceneShader.set1f("uRoughness", .48f); sceneShader.set1f("uSpecular", .45f);
        // HP bar above the cargo roof.
        box(t + fwd * -1.f + Vec3(0, 3.42f, 0), Vec3(2.5f, .15f, .26f), Vec3(.08f, .09f, .10f), yaw);
        box(t + fwd * -1.f + side * (1.25f * (hpFrac - 1.f)) + Vec3(0, 3.43f, 0),
            Vec3(2.5f * hpFrac, .16f, .28f),
            Vec3(1.9f * (1 - hpFrac), 1.8f * hpFrac, .28f), yaw);
        // Escort cars: the literal Death Race model (Warden blue /
        // green palette), scaled .92, damage from car health.
        for (int i = 0; i < 2; i++) {
            const DeathRaceCar& car = pvpm.p6.cars[i];
            if (car.health <= 0) continue;
            drawDeathRaceCarModel(sceneShader, car.pos, car.yaw, i == 0 ? 0 : 2, .92f,
                                  car.wheels, 1.f - car.health / p6::CV_CAR_HP);
        }
        sceneShader.set1f("uRoughness", .48f); sceneShader.set1f("uSpecular", .45f);
        // Truck beacon + scream-revealed escorts.
        box(t + Vec3(0, 4.6f + bob, 0), Vec3(.5f, .5f, .5f), Vec3(2.6f, 1.9f, .35f));
        box(t + Vec3(0, 7.f, 0), Vec3(.14f, 4.4f, .14f), Vec3(2.6f, 1.9f, .35f));
        for (const auto& q : pvpm.pl) {
            if (!q.present || !q.alive || q.team != 0 || q.id == pvpLocalId() || !pvpm.nmRevealed(q.id)) continue;
            box(q.pos + Vec3(0, 2.6f + bob, 0), Vec3(.34f, .34f, .34f), Vec3(2.8f, .4f, 2.2f));
        }
        // Next checkpoint marker.
        if (pvpm.rules && pvpm.p6.checkpoint < 3 &&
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
