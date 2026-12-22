// Phase 3 new fun modes: Game glue (host checks, kits, markers, HUD, bots).
#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>

bool Game::infectedFormOn(int id) const {
    // Narrow helper: creature body/claw presentation only. Infection
    // abilities stay gated on infectionOn() and never leak into EVOLVE!.
    if (infectionInfected(id)) return true;
    if (convoyAmbusher(id)) return true;   // Phase 6: ambushers are infected forms
    if (!evolveOn()) return false;
    const auto* p = pvpm.find(id);
    return p && p->present;
}

void Game::nmApplyKit() {
    if (skyfallOn()) {
        for (int w = 0; w < WEAPON_COUNT; w++) { weapons[w].mag = weapons[w].reserve = 0; }
        weapons[W_FLINTKNOCK].mag = WEAPONS[W_FLINTKNOCK].magSize;
        weapons[W_FLINTKNOCK].reserve = 999;   // the shove never runs dry
        curWeapon = lastWeapon = W_FLINTKNOCK;
        grenades = flashGren = smokeGren = 0;
        carry = {true, W_FLINTKNOCK, W_FLINTKNOCK, -1, {}};
        prt.spawnApplied = true;
    } else if (convoyOn() && convoyAmbusher(pvpLocalId())) {
        for (int w = 0; w < WEAPON_COUNT; w++) { weapons[w].mag = weapons[w].reserve = 0; }
        curWeapon = lastWeapon = W_DEAGLE;   // empty hands: melee is the claw
        grenades = flashGren = smokeGren = 0;
        carry = {true, W_DEAGLE, W_DEAGLE, -1, {}};
        prt.spawnApplied = true;
    } else if (evolveOn()) {
        for (int w = 0; w < WEAPON_COUNT; w++) { weapons[w].mag = weapons[w].reserve = 0; }
        curWeapon = lastWeapon = W_DEAGLE;   // empty hands: melee is the claw
        grenades = flashGren = smokeGren = 0;
        carry = {true, W_DEAGLE, W_DEAGLE, -1, {}};
        prt.spawnApplied = true;
    }
    // Loot Run keeps the normal kit (mutators included); Prop Panic and
    // Derby kits come from the Hunt / Death Race issue paths.
}

void Game::nmUpdate(float dt) {
    if (!newModeOn() || pvpm.over) return;
    const bool authority = !net.active() || net.isHost();
    if (authority && skyfallOn()) {
        // Ring-out: host checks every living body against the kill height.
        for (auto& p : pvpm.pl) {
            if (!p.present || !p.alive) continue;
            // A granted respawn is applied later in the frame; until then the
            // local body is still down in the fog from the previous life.
            if (p.id == pvpLocalId() && p.life != pvpAppliedLife) continue;
            const float y = p.id == pvpLocalId() ? player.pos.y : p.pos.y;
            if (!newmodes::skyRingOut(Vec3(0, y, 0))) continue;
            const int credit = pvpm.nmRingOutCredit(p.id);
            const NmPlayer* q = pvpm.nm.find(p.id);
            const int weapon = credit >= 0 && q ? q->lastKnockWeapon : -1;
            p.health = 0;
            pvpHandleKill(credit, p.id, false, weapon);
            pvpSyncVitals(p.id, true, p.pos);
            // Ring-out feed (host/solo; LAN clients get the kill feed +
            // scoreboard leader line in nmHud).
            if (credit == pvpLocalId())
                addFeed("RING-OUT! " + std::to_string(pvpm.find(credit) ? pvpm.find(credit)->score : 0) +
                        "/" + std::to_string(newmodes::SKY_TARGET), {.45f, 1, .55f});
            else if (p.id == pvpLocalId())
                addFeed(credit >= 0 ? "KNOCKED OFF THE PLATFORM" : "YOU FELL OFF", {1, .5f, .35f});
            else if (credit >= 0) {
                const auto* k = pvpm.find(credit);
                if (k) addFeed(k->name + " RING-OUT - " + std::to_string(k->score) + "/" +
                               std::to_string(newmodes::SKY_TARGET), {.8f, .85f, .9f});
            }
        }
    }
    if (authority && propPanicOn()) {
        pvpm.nmTick(dt);   // hide timer + taunt schedule (Hunt owns the clock)
        // Wrong-shot penalty: every hunter's shots that hit nobody cost
        // health (Phase 5 multi-hunter tracks each hunter separately).
        // Shots/hits counters arrive asynchronously (client stats sync), so a
        // batch only settles PROP_WRONG_SETTLE after it was first seen: hits
        // landing in that window cancel their shots instead of being punished.
        // The first PROP_WRONG_GRACE settled misses per hunter are free.
        if (hunt.fighting()) {
            struct Pending { int shots = -1, hits = 0, graceLeft = 0; float settleAt = 0; };
            static std::map<int, Pending> pending;
            static int pendingEpoch = -1;
            if (pendingEpoch != pvpm.epoch) { pending.clear(); pendingEpoch = pvpm.epoch; }
            const std::vector<int> hunters = hunt.hunterIds.empty()
                ? std::vector<int>{hunt.hunterId} : hunt.hunterIds;
            for (int hunter : hunters) {
                const auto* hp = pvpm.find(hunter);
                if (!hp || !hp->alive) continue;
                Pending& batch = pending[hunter];
                if (batch.shots < 0) {   // baseline: pre-hunt shots never count
                    batch = {hp->shots, hp->hits, newmodes::PROP_WRONG_GRACE, 0};
                    continue;
                }
                if (hp->shots > batch.shots && batch.settleAt <= 0)
                    batch.settleAt = pvpm.t + newmodes::PROP_WRONG_SETTLE;
                if (batch.settleAt > 0 && pvpm.t >= batch.settleAt) {
                    int missed = (hp->shots - batch.shots) - (hp->hits - batch.hits);
                    batch.shots = hp->shots; batch.hits = hp->hits; batch.settleAt = 0;
                    if (missed > 0 && batch.graceLeft > 0) {
                        const int freeShots = std::min(missed, batch.graceLeft);
                        batch.graceLeft -= freeShots; missed -= freeShots;
                        if (hunter == pvpLocalId())
                            addFeed("WRONG SHOT - GRACE (" + std::to_string(batch.graceLeft) + " LEFT)", {1, .8f, .4f});
                    }
                    if (missed > 0) {
                        auto* target = pvpm.find(hunter);
                        target->health = std::max(0.f, target->health - missed * newmodes::PROP_WRONG_SHOT);
                        if (target->health <= 0) { huntOnFatal(hunter); pvpHandleKill(-1, hunter, false); }
                        pvpSyncVitals(hunter, true, target->pos);
                        if (hunter == pvpLocalId())
                            addFeed("WRONG SHOT -" + std::to_string(missed * (int)newmodes::PROP_WRONG_SHOT) + " HP", {1, .45f, .3f});
                    }
                }
            }
        }
    }
    // Mode events -> feed / progression (authority and clients both see the
    // host's events through the snapshot-driven state where replicated;
    // feed lines are local flavour, never authority).
    for (const auto& ev : pvpm.nm.events) {
        const int me = pvpLocalId();
        switch (ev.type) {
            case NmEvent::LOOT_BANK:
                if (ev.a == me) { addFeed("BANKED " + std::to_string(ev.b) + " LOOT", {.45f, 1, .55f}); progObjective(); }
                break;
            case NmEvent::LOOT_SNATCH:
                if (ev.a == me) addFeed("SNATCHED LOOT", {1, .85f, .4f});
                if (ev.b == me) addFeed("YOUR LOOT WAS SNATCHED", {1, .45f, .3f});
                break;
            case NmEvent::EVOLVE_PROMOTE:
                if (ev.a == me) {
                    addFeed(std::string("EVOLVED: ") + newmodes::evolveName(ev.b), {.65f, 1, .5f});
                    // Stat deltas so promotion reads as a reward, not a nerf.
                    addFeed("HP " + std::to_string((int)newmodes::evolveHealth(ev.b)) +
                            " - CLAW " + std::to_string((int)newmodes::evolveClawDamage(ev.b)) +
                            " - SPEED " + std::to_string((int)std::lround(newmodes::evolveSpeed(ev.b) * 100)) + "%",
                            {.8f, .95f, .8f});
                    audio.play(SND_WAVE_START, .45f, 0, 1.25f);
                }
                break;
            case NmEvent::EVOLVE_ASSIST:
                if (ev.a == me) addFeed("ASSIST - HEALED TO FULL", {.55f, .9f, 1});
                break;
            case NmEvent::EVOLVE_DEMOTE:
                if (ev.a == me) addFeed(std::string("DEMOTED: ") + newmodes::evolveName(ev.b), {1, .5f, .35f});
                break;
            case NmEvent::PROP_HIDE_END:
                addFeed("THE HUNTER IS LOOSE", {1, .6f, .3f});
                break;
            case NmEvent::PROP_TAUNT: {
                if (ev.a == me) addFeed("TAUNT! YOU ARE REVEALED", {1, .8f, .35f});
                else if (hunt.hunter(me)) {
                    // Positional honk + compass bearing: the taunt is a real
                    // clue, not just a beacon you must already be looking at.
                    if (const auto* prop = pvpm.find(ev.a)) {
                        audio.playAt(SND_RACE_HORN, prop->pos + Vec3(0, .6f, 0),
                                     cameraPos(), cameraRight(), .8f, 1.5f);
                        const Vec3 d = prop->pos - player.pos;
                        const float a = std::atan2(d.x, -d.z);
                        static const char* dirs[] = {"N","NE","E","SE","S","SW","W","NW"};
                        const int di = ((int)std::floor((a + PI / 8) / (PI / 4)) + 8) % 8;
                        addFeed(std::string("TAUNT - ") + dirs[di] + " ~" +
                                std::to_string(std::max(5, (int)length(d) / 5 * 5)) + "M",
                                {1, .8f, .35f});
                    }
                }
                break;
            }
            default: break;
        }
    }
    pvpm.nm.events.clear();
    if (!authority && propPanicOn() && hunt.hunter(pvpLocalId())) {
        // Prop positions are not replicated to a LAN hunter, so no bearing
        // here; the replicated reveal window still earns an audible cue.
        static std::map<int, float> seenReveal;
        static int seenEpoch = -1;
        if (seenEpoch != pvpm.epoch) { seenReveal.clear(); seenEpoch = pvpm.epoch; }
        for (const auto& q : pvpm.nm.players) {
            float& seen = seenReveal[q.id];
            if (q.revealUntil > seen + .01f && q.id != pvpLocalId()) {
                audio.play(SND_RACE_HORN, .45f, 0, 1.5f);
                addFeed("A PROP TAUNTED", {1, .8f, .35f});
            }
            seen = std::max(seen, q.revealUntil);
        }
    }
}

void Game::nmDrawWorld() {
    if (!pvpm.active) return;
    sceneShader.set1i("uUseTex", 0);
    auto box = [&](const Vec3& c, const Vec3& s, const Vec3& col) {
        sceneShader.setMat4("uModel", Mat4::translation(c) * Mat4::scaling(s));
        sceneShader.set3f("uBaseColor", col);
        cubeMesh.draw();
    };
    const float bob = std::sin(pvpm.t * 3.0f) * 0.08f;
    if (skyfallOn() && pvpm.p5.skyRadius < newmodes::SKY_RADIUS - .1f) {
        // The deck outside the safe ring is gone: paint the annulus dead
        // (dark red) so the shrink reads on the floor itself, not only in
        // the phase-5 ring pillars. Host enforces after the 3 s grace.
        const float r = pvpm.p5.skyRadius, mid = (r + newmodes::SKY_RADIUS) * .5f;
        const float radial = newmodes::SKY_RADIUS - r;
        for (int i = 0; i < 48; i++) {
            const float a = 2 * PI * i / 48.f;
            const Vec3 at{std::sin(a) * mid, newmodes::SKY_PLATFORM_Y + .03f,
                          std::cos(a) * mid};
            sceneShader.setMat4("uModel", Mat4::translation(at) * Mat4::rotationY(a) *
                                Mat4::scaling(Vec3(2 * PI * mid / 48.f + .15f, .06f, radial + .2f)));
            sceneShader.set3f("uBaseColor", Vec3(.30f, .05f, .05f));
            cubeMesh.draw();
        }
    }
    if (lootRunOn() && pvpm.rules && !pvpm.rules->points.empty()) {
        // Tall thin beacons: loot/zone/carriers must read across the map,
        // the same information bot pathing already has.
        for (const auto& item : pvpm.nm.loot) {
            box(item.pos + Vec3(0, 0.55f + bob, 0), Vec3(0.42f, 0.42f, 0.42f), Vec3(2.6f, 1.9f, 0.35f));
            box(item.pos + Vec3(0, 0.55f + bob, 0), Vec3(0.5f, 0.1f, 0.5f), Vec3(0.4f, 0.3f, 0.1f));
            box(item.pos + Vec3(0, 3.4f, 0), Vec3(0.09f, 6.8f, 0.09f), Vec3(1.5f, 1.1f, 0.2f));
        }
        const PvpPoint& zone = pvpm.rules->points[pvpm.nm.extractPoint % (int)pvpm.rules->points.size()];
        const float r = std::max(3.f, zone.radius);
        for (int i = 0; i < 8; i++) {
            const float a = i * PI / 4 + pvpm.t * .4f;
            box(zone.pos + Vec3(std::cos(a) * r, 1.1f, std::sin(a) * r), Vec3(0.14f, 2.2f, 0.14f), Vec3(0.3f, 2.4f, 0.8f));
        }
        box(zone.pos + Vec3(0, 2.6f + bob, 0), Vec3(0.5f, 0.5f, 0.5f), Vec3(0.3f, 2.4f, 0.8f));
        box(zone.pos + Vec3(0, 5.f, 0), Vec3(0.13f, 10.f, 0.13f), Vec3(0.2f, 1.6f, 0.55f));
        // Revealed carriers get a beacon everyone can see.
        for (const auto& p : pvpm.pl) {
            if (!p.present || !p.alive || pvpm.nmCarry(p.id) <= 0 || !pvpm.nmRevealed(p.id)) continue;
            box(p.pos + Vec3(0, 2.4f, 0), Vec3(0.3f, 0.3f, 0.3f), Vec3(2.8f, 0.5f, 0.4f));
            box(p.pos + Vec3(0, 4.2f, 0), Vec3(0.09f, 5.4f, 0.09f), Vec3(1.8f, 0.35f, 0.25f));
        }
    }
    if (derbyOn()) {
        const int own = race.teamOf(pvpLocalId());
        for (int i = 0; i < newmodes::DERBY_NITRO_COUNT; i++) {
            if (own >= 0 && race.cars[own].pickupTimers[i] > 0) continue;
            box(newmodes::derbyNitro(i) + Vec3(0, 0.7f + bob, 0), Vec3(0.55f, 0.55f, 0.55f), Vec3(0.3f, 1.4f, 2.8f));
            box(newmodes::derbyNitro(i) + Vec3(0, 2.6f, 0), Vec3(0.09f, 5.2f, 0.09f), Vec3(0.2f, 0.8f, 1.6f));
        }
        for (int i = 0; i < newmodes::DERBY_REPAIR_COUNT; i++) {
            if (own >= 0 && race.cars[own].pickupTimers[newmodes::DERBY_NITRO_COUNT + i] > 0) continue;
            const Vec3 at = newmodes::derbyRepair(i);
            box(at + Vec3(0, 0.12f, 0), Vec3(3.2f, 0.24f, 3.2f), Vec3(0.15f, 0.9f, 0.4f));
            box(at + Vec3(0, 1.1f + bob, 0), Vec3(0.28f, 1.1f, 0.28f), Vec3(0.3f, 2.4f, 0.8f));
            box(at + Vec3(0, 1.1f + bob, 0), Vec3(1.1f, 0.28f, 0.28f), Vec3(0.3f, 2.4f, 0.8f));
            box(at + Vec3(0, 3.f, 0), Vec3(0.09f, 6.f, 0.09f), Vec3(0.2f, 1.5f, 0.5f));
        }
    }
    if (evolveOn()) {
        // Leader / finalist marking + Screamer reveal: tall beacons so
        // the hunt has a target on large gun maps (occluded boxes alone
        // were invisible). Finalist = red, leader = amber pulse,
        // scream-revealed = magenta.
        int lead = 0;
        for (const auto& p : pvpm.pl) if (p.present) lead = std::max(lead, p.evolutionStage);
        for (const auto& p : pvpm.pl) {
            if (!p.present || !p.alive || p.id == pvpLocalId()) continue;
            const Vec3 at = p.pos;
            if (pvpm.nmRevealed(p.id)) {
                box(at + Vec3(0, 2.6f + bob, 0), Vec3(.34f, .34f, .34f), Vec3(2.8f, .4f, 2.2f));
                box(at + Vec3(0, 4.2f, 0), Vec3(.12f, 3.2f, .12f), Vec3(2.8f, .4f, 2.2f));
            }
            if (p.evolutionStage >= newmodes::EVOLVE_STAGES - 1) {
                box(at + Vec3(0, 3.1f + bob, 0), Vec3(.44f, .44f, .44f), Vec3(3.0f, .3f, .25f));
                box(at + Vec3(0, 5.6f, 0), Vec3(.16f, 5.2f, .16f), Vec3(3.0f, .3f, .25f));
            } else if (lead > 0 && p.evolutionStage == lead) {
                const float pulse = 3.4f + std::sin(pvpm.t * 5.f) * .5f;
                box(at + Vec3(0, 2.8f + bob, 0), Vec3(.36f, .36f, .36f), Vec3(2.8f, 1.7f, .3f));
                box(at + Vec3(0, 2.8f + pulse * .5f, 0), Vec3(.12f, pulse, .12f), Vec3(2.8f, 1.7f, .3f));
            }
        }
    }
    if (propPanicOn() && hunt.hunter(pvpLocalId())) {
        // Taunt reveals: a beacon over props that just gave themselves away.
        for (const auto& p : pvpm.pl) {
            if (!p.present || !p.alive || p.team != 0 || !pvpm.nmRevealed(p.id)) continue;
            if (net.active() && !net.isHost()) {
                const auto* peer = net.findById(p.id);
                if (!peer || !peer->huntVisible) continue;   // pose not replicated to hunters; bearing cue instead
            }
            box(p.pos + Vec3(0, 2.2f, 0), Vec3(0.34f, 0.34f, 0.34f), Vec3(2.8f, 1.6f, 0.3f));
        }
    }
}

void Game::nmHud() {
    if (!newModeOn() || pvpm.over) return;
    const auto* me = pvpm.find(pvpLocalId());
    if (!me) return;
    const float ui = hudUi((float)width, (float)height), cx = width * .5f;
    std::string line;
    if (skyfallOn()) {
        int leader = 0;
        for (const auto& p : pvpm.pl) if (p.present) leader = std::max(leader, p.score);
        line = "RING-OUTS " + std::to_string(me->score) + " / " + std::to_string(newmodes::SKY_TARGET) +
               " - LEADER " + std::to_string(leader) + " - FLINT-KNOCK + DROPKICK";
    }
    else if (lootRunOn() && pvpm.rules && !pvpm.rules->points.empty()) {
        const int carry = pvpm.nmCarry(me->id);
        const NmPlayer* q = pvpm.nm.find(me->id);
        // Leader, objective distance and extraction state: the information
        // bots path with, now on the human HUD too (markers in hud_gameplay).
        const PvpPlayer* leader = me;
        for (const auto& p : pvpm.pl)
            if (p.present && p.score > leader->score) leader = &p;
        const PvpPoint& zone = pvpm.rules->points[pvpm.nm.extractPoint % (int)pvpm.rules->points.size()];
        const float zoneR = std::max(3.f, zone.radius);
        auto flat = [](const Vec3& a, const Vec3& b) {
            const float dx = a.x - b.x, dz = a.z - b.z;
            return std::sqrt(dx * dx + dz * dz);
        };
        const bool inZone = flat(me->pos, zone.pos) <= zoneR && std::fabs(me->pos.y - zone.pos.y) < 2.5f;
        bool contested = false;
        if (inZone) for (const auto& p : pvpm.pl)
            if (p.present && p.alive && p.id != me->id && flat(p.pos, zone.pos) <= zoneR &&
                std::fabs(p.pos.y - zone.pos.y) < 2.5f) contested = true;
        float nearestLoot = -1;
        for (const auto& item : pvpm.nm.loot) {
            const float d = flat(me->pos, item.pos);
            if (nearestLoot < 0 || d < nearestLoot) nearestLoot = d;
        }
        line = "BANKED " + std::to_string(me->score) + "/" + std::to_string(newmodes::LOOT_TARGET) +
               " - CARRYING " + std::to_string(carry) + "/3 - LEADER " +
               (leader->id == me->id ? std::string("YOU") : leader->name) + " " +
               std::to_string(leader->score);
        if (carry > 0 && inZone && contested) line += " - ZONE CONTESTED!";
        else if (carry > 0 && inZone) line += " - EXTRACTING";
        else if (carry > 0)
            line += " - EXTRACT " + std::to_string((int)std::lround(flat(me->pos, zone.pos))) + "M";
        else if (nearestLoot >= 0)
            line += " - LOOT " + std::to_string((int)std::lround(nearestLoot)) + "M";
        else line += " - LOOT INCOMING";
        if (carry > 0 && pvpm.nmRevealed(me->id)) line += " - REVEALED!";
        // Extraction progress bar (decays, never resets, when you leave).
        if (q && q->extractProg > 0) {
            const float w = 260 * ui, x = cx - w * .5f, y = 88 * ui;
            hud.rect(x, y, w, 7 * ui, {.08f, .12f, .16f, .9f});
            hud.rect(x, y, w * clampf(q->extractProg / newmodes::LOOT_EXTRACT_HOLD, 0, 1), 7 * ui,
                     contested ? Vec4(1, .45f, .25f, 1) : Vec4(.3f, 1, .55f, 1));
        }
    } else if (evolveOn()) {
        const int stage = me->evolutionStage;
        const PvpPlayer* leader = nullptr;
        for (const auto& p : pvpm.pl)
            if (p.present && p.id != me->id && (!leader || p.evolutionStage > leader->evolutionStage)) leader = &p;
        line = std::string(newmodes::evolveName(stage)) + " - FORM " + std::to_string(stage + 1) + "/5" +
               (stage >= newmodes::EVOLVE_STAGES - 1 ? " - FINAL FORM: ONE KILL WINS"
                                                     : std::string(" - KILL TO BECOME ") + newmodes::evolveName(stage + 1)) +
               " - [LMB]/[" + keyName(g_set.key[ACT_KNIFE]) + "] CLAW " +
               std::to_string((int)newmodes::evolveClawDamage(stage));
        if (leader && leader->evolutionStage > stage)
            line += std::string(leader->evolutionStage >= newmodes::EVOLVE_STAGES - 1
                                    ? " - FINALIST MARKED: " : " - LEADER: ") +
                    leader->name + " (" + newmodes::evolveName(leader->evolutionStage) + ")";
    } else if (propPanicOn()) {
        int propsLeft = 0;
        for (const auto& p : pvpm.pl) if (p.present && p.alive && p.team == 0) propsLeft++;
        if (pvpm.nm.hidePhase)
            line = "HIDE! HUNTER RELEASED IN " + std::to_string((int)std::ceil(pvpm.nm.phaseLeft)) + "S";
        else if (hunt.hunter(me->id))
            line = "HUNT THE PROPS - " + std::to_string(propsLeft) + " LEFT - WRONG SHOTS COST HP";
        else {
            const NmPlayer* q = pvpm.nm.find(me->id);
            line = "SURVIVE - " + std::to_string(propsLeft) + " PROPS LEFT - DISGUISES " +
                   std::to_string(q ? q->charges : newmodes::PROP_DISGUISE_CHARGES);
        }
    }
    // Derby standings/clock/controls live in the derby branch of
    // deathRaceHud() (death_race_render.cpp); no duplicate line here.
    if (!line.empty())
        hud.centered(fontSmall, cx, 64 * ui, .34f * ui, {.92f, .95f, .9f, .95f}, line);
    if (skyfallOn() && me->alive) {
        // Edge warning: distance to the safe-ring edge (the shrink ring
        // when it has closed in, else the deck rim).
        const float r = std::sqrt(player.pos.x * player.pos.x + player.pos.z * player.pos.z);
        const float edge = pvpm.p5.skyRadius - r;
        if (edge < 2.5f) {
            const bool outside = edge < 0;
            hud.centered(fontSmall, cx, 92 * ui, .38f * ui,
                         outside ? Vec4(1, .35f, .25f, 1) : Vec4(1, .75f, .3f, 1),
                         outside ? "OUTSIDE THE RING - GET BACK IN!"
                                 : "EDGE " + std::to_string(std::max(0, (int)std::lround(edge))) + "M BEHIND YOU");
        }
    }
}
