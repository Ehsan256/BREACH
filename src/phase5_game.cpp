// Phase 5 Game glue: Skyfall shrink enforcement, grapple-for-all,
// Evolve! abilities, Prop Panic decoys, Play-of-the-Match ghost replay,
// Big-Head presentation. Pure rules live in phase5.cpp (docs/PHASE5.md).
#include "game.h"
#include "phase5.h"
#include "hunt_props.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>

using namespace prog;

float Game::p5HeadScale() const {
    return mutators::headScale(matchApplied, mutatorMode());
}

bool Game::p5Authority() const { return !net.active() || net.isHost(); }

// ---- #2 grapple-for-all (host validation) ----------------------------------
// The host raycasts the anchor from the requester's authoritative body and
// owns the cooldown; stamina is enforced on the owner's body (it is not
// replicated) and the host cooldown is the anti-spam backstop. Granted
// anchors replicate in the PV P5 extension so everyone sees the rope.
bool Game::p5GrappleRequest(int id, int epoch, int life, int yaw, int pitch) {
    if (!p5Authority() || !pvpOn() || pvpm.over || epoch != pvpm.epoch) return false;
    auto* p = pvpm.find(id);
    if (!p || !p->present || !p->alive || p->life != life) return false;
    if (std::abs(yaw) > 3142 || std::abs(pitch) > 1521) return false;
    const float ready = p5.grappleReady.count(id) ? p5.grappleReady[id] : 0.f;
    const Vec3 feet = id == pvpLocalId() ? player.pos : p->pos;
    const Vec3 eye = feet + Vec3(0, 1.55f, 0);
    const float y = yaw * .001f, a = pitch * .001f;
    const Vec3 dir(-std::sin(y) * std::cos(a), std::sin(a), -std::cos(y) * std::cos(a));
    float hit = 0; Vec3 normal;
    const bool solid = rayWorld(eye, dir, p5::GRAPPLE_RANGE, hit, normal);
    const auto gate = p5::grappleGate(matchApplied.grappleAll,
        p5::grappleModeAllowed(pvpm.mode), 100.f, ready - pvpm.t,
        solid ? hit : 999.f, solid);
    if (!gate.ok) return false;
    // Carriers may not hook away with the objective (Black Box case /
    // Loot Run loot), even though their modes allow grapple for others.
    if (p5::grappleCarrierSealed(pvpm.p6Carrier(id) || pvpm.nmCarry(id) > 0))
        return false;
    const Vec3 anchor = eye + dir * hit;
    pvpm.p5.grapples.erase(std::remove_if(pvpm.p5.grapples.begin(), pvpm.p5.grapples.end(),
        [&](const P5Grapple& g) { return g.id == id; }), pvpm.p5.grapples.end());
    pvpm.p5.grapples.push_back({id, anchor, pvpm.t + p5::GRAPPLE_DURATION});
    p5.grappleReady[id] = pvpm.t + p5::GRAPPLE_COOLDOWN;
    if (id == pvpLocalId()) {
        p5.grappling = true; p5.anchor = anchor;
        p5.grappleUntil = pvpm.t + p5::GRAPPLE_DURATION;
    }
    return true;
}

// ---- #6 Evolve! stage abilities (host validation) ---------------------------
bool Game::p5EvolveAbility(int id, int epoch, int life, int yaw, int pitch) {
    if (!p5Authority() || !evolveOn() || pvpm.over || epoch != pvpm.epoch) return false;
    if (!matchApplied.evolveAbilities) return false;
    auto* p = pvpm.find(id);
    if (!p || !p->present || !p->alive || p->life != life) return false;
    const auto& def = p5::evolveAbility(p->evolutionStage);
    const float ready = p5.evolveReady.count(id) ? p5.evolveReady[id] : 0.f;
    if (!p5::evolveAbilityReady(pvpm.t, ready)) return false;
    p5.evolveReady[id] = pvpm.t + def.cooldown;
    const Vec3 at = id == pvpLocalId() ? player.pos : p->pos;
    if (def.radius > 0) {
        // Scream / slam: host-applied AoE around the form.
        for (auto& v : pvpm.pl) {
            if (!v.present || !v.alive || v.id == id) continue;
            const Vec3 vp = v.id == pvpLocalId() ? player.pos : v.pos;
            const float d = length(vp - at);
            if (d > def.radius) continue;
            if (!lineOfSight(at + Vec3(0, 1.f, 0), vp + Vec3(0, 1.f, 0))) continue;
            Vec3 away = vp - at; away.y = 0;
            if (length2(away) > .01f) away = normalize(away);
            if (v.id == pvpLocalId()) {
                player.vel.x += away.x * def.knock;
                player.vel.z += away.z * def.knock;
                player.vel.y = std::max(player.vel.y, def.knock * .35f);
            }
            for (auto& e : enemies) if (e.pvpBotId == v.id && e.alive) {
                e.vel.x += away.x * def.knock;
                e.vel.z += away.z * def.knock;
                e.vel.y = std::max(e.vel.y, def.knock * .35f);
            }
            if (def.kind == p5::EA_SCREAM) pvpm.nm.ensure(v.id).revealUntil = pvpm.t + 3.f;
            if (def.damage > 0) pvpDamage(id, v.id, def.damage * (1.f - d / (def.radius * 1.6f)), false, at, newmodes::EVOLVE_SLAM_WEAPON);   // own id: not eaten by claw cooldown
        }
        audio.playAt(SND_EXPLOSION, at, cameraPos(), cameraRight(), .5f, 1.4f);
    }
    if (id == pvpLocalId())
        addFeed(def.name, Vec3(.65f, 1, .5f));
    (void)yaw; (void)pitch;
    return true;
}

// ---- #7 Prop Panic decoy (host) ---------------------------------------------
bool Game::p5PropDecoy(int id) {
    if (!p5Authority() || !propPanicOn()) return false;
    auto* hp = hunt.find(id);
    auto* p = pvpm.find(id);
    if (!hp || !p || !p->alive || hp->prop < 0) return false;
    auto& q = pvpm.nm.ensure(id);
    if (!p5::propDecoyAllowed(pvpm.nm.hidePhase, q.decoys, true)) return false;
    if ((int)pvpm.p5.decoys.size() >= 16) return false;
    const Vec3 at = id == pvpLocalId() ? player.pos : p->pos;
    pvpm.p5.decoys.push_back({hp->prop, at, hp->propYaw, id});
    q.decoys--;
    if (id == pvpLocalId()) addFeed("DECOY PLACED", Vec3(.7f, .95f, .75f));
    return true;
}

// ---- #8 Play of the Match moment scoring (host) ------------------------------
void Game::p5NoteKill(int killer, int victim, bool head, int weapon) {
    if (!p5Authority() || !matchApplied.potmReplay || !matchApplied.playOfMatch) return;
    if (killer < 0 || killer == victim || !pvpm.active) return;
    if (p5.potmEpoch != pvpm.epoch) {
        p5.potmEpoch = pvpm.epoch; p5.potmScore = 0;
        p5.potmSamples.clear(); p5.potmSent = false; p5.potmPlaying = false;
    }
    p5::MomentInput in;
    in.headshot = head;
    in.melee = weapon == -2;
    in.dropkick = weapon == dropkick::WEAPON;
    in.ringOut = skyfallOn();
    in.carWreck = derbyOn();
    const auto* k = pvpm.find(killer);
    const auto* v = pvpm.find(victim);
    in.finalForm = evolveOn() && k && k->evolutionStage >= newmodes::EVOLVE_STAGES - 1;
    in.victimStage = v ? (float)v->evolutionStage : 0.f;
    const int score = p5::momentScore(in);
    if (!p5::momentBeats(score, p5.potmScore)) return;
    auto it = prt.rings.find(killer);
    if (it == prt.rings.end()) return;
    std::vector<KcSample> s = it->second.extract(prt.clock, KC_DURATION);
    if (s.size() < 4) return;
    p5.potmScore = score; p5.potmKiller = killer; p5.potmVictim = victim;
    p5.potmSamples = s;
    p5.potmName = k ? k->name : "PLAYER";
}

void Game::p5Update(float dt) {
    const bool authority = p5Authority();
    // Host: consume grapple / evolve / decoy requests from clients.
    if (net.isHost()) {
        for (auto it = net.evModeIn.begin(); it != net.evModeIn.end();) {
            const std::string& line = it->line;
            bool handled = false;
            if (line.rfind("MI GR ", 0) == 0 || line.rfind("MI EV ", 0) == 0) {
                std::istringstream in(line.substr(6));
                int epoch, life, yaw, pitch; std::string extra;
                if (in >> epoch >> life >> yaw >> pitch && !(in >> extra)) {
                    if (line[3] == 'G') p5GrappleRequest(it->player, epoch, life, yaw, pitch);
                    else p5EvolveAbility(it->player, epoch, life, yaw, pitch);
                }
                handled = true;
            } else if (line.rfind("MI PD ", 0) == 0) {
                std::istringstream in(line.substr(6));
                int epoch; std::string extra;
                if (in >> epoch && !(in >> extra) && epoch == pvpm.epoch) p5PropDecoy(it->player);
                handled = true;
            }
            if (handled) it = net.evModeIn.erase(it); else ++it;
        }
    }
    if (!pvpOn()) { p5.grappling = false; return; }

    // Offline killcam rings (LAN host rings come from progHostKillcam) so
    // the POTM replay also works in bot matches.
    if (authority && !net.active() && state == ST_PLAY) {
        KcSample s; s.t = prt.clock;
        s.x = player.pos.x; s.y = player.pos.y; s.z = player.pos.z;
        s.yaw = player.yaw; s.pitch = player.pitch;
        prt.rings[pvpLocalId()].push(s);
        for (const auto& e : enemies) if (e.pvpBotId && e.alive) {
            s.x = e.pos.x; s.y = e.pos.y; s.z = e.pos.z; s.yaw = e.yaw; s.pitch = 0;
            prt.rings[e.pvpBotId].push(s);
        }
    }

    // ---- #1 Skyfall shrink
    if (skyfallOn()) {
        if (authority && !pvpm.over) {
            pvpm.p5.skyRadius = p5::skyRadiusAt(pvpm.t, matchApplied.skyfallShrink);
            const int stage = p5::skyStageAt(pvpm.t, matchApplied.skyfallShrink);
            if (stage > p5.skyStageSeen) {
                p5.skyStageSeen = stage;
                addFeed("PLATFORM SHRINKING", Vec3(1, .6f, .3f));
                audio.play(SND_WAVE_START, .5f, 0, .8f);
            }
            // The deck outside the ring is gone: short grace, then ring-out.
            if (matchApplied.skyfallShrink) {
                for (auto& p : pvpm.pl) {
                    if (!p.present || !p.alive) continue;
                    const Vec3 pos = p.id == pvpLocalId() ? player.pos : p.pos;
                    const bool outside = p5::skyOutside(pos, pvpm.p5.skyRadius + .3f) &&
                                         pos.y > newmodes::SKY_KILL_Y &&
                                         pos.y < newmodes::SKY_PLATFORM_Y + 2.5f;
                    if (!outside) { p5.skyOutside.erase(p.id); continue; }
                    auto it = p5.skyOutside.find(p.id);
                    if (it == p5.skyOutside.end()) { p5.skyOutside[p.id] = pvpm.t; continue; }
                    if (pvpm.t - it->second >= p5::SKY_OUTSIDE_GRACE) {
                        p5.skyOutside.erase(p.id);
                        const int credit = pvpm.nmRingOutCredit(p.id);
                        const NmPlayer* q = pvpm.nm.find(p.id);
                        p.health = 0;
                        pvpHandleKill(credit, p.id, false, credit >= 0 && q ? q->lastKnockWeapon : -1);
                        pvpSyncVitals(p.id, true, p.pos);
                    }
                }
            }
        }
    }

    // ---- #2 grapple input + local winch
    // Key-conflict fix: ACT_GRIP (H) is also the foregrip toggle, which
    // runs later in updateWeapons. While grapple is
    // enabled and allowed in this mode, the press is consumed here so it
    // fires/cancels the hook ONLY; with grapple off or sealed, H keeps
    // toggling the foregrip exactly as before.
    const auto* me = pvpm.find(pvpLocalId());
    const bool grappleUsable = matchApplied.grappleAll &&
        p5::grappleModeAllowed(pvpm.mode) && !deathRaceOn() && !huntOn();
    // Client refund bookkeeping: a client pays stamina + cooldown when it
    // sends MI GR, before the host decides. If no grant arrives in the
    // snapshot within the window, the host rejected it (bad anchor /
    // carrier / cooldown) and the payment is refunded.
    static float grapplePendingAt = -1.f;
    static int grapplePendingEpoch = -1, grapplePendingLife = -1;
    if (grapplePendingAt >= 0) {
        if (p5.grappling || grapplePendingEpoch != pvpm.epoch ||
            !me || me->life != grapplePendingLife) {
            grapplePendingAt = -1.f;   // granted (or life/match moved on)
        } else if (pvpm.t - grapplePendingAt > 0.6f) {
            grapplePendingAt = -1.f;
            player.stamina = std::min(1.f, player.stamina + p5::GRAPPLE_STAMINA / 100.f);
            if (p5.grappleReadyAt > pvpm.t) p5.grappleReadyAt = pvpm.t;
            addFeed("GRAPPLE REJECTED - STAMINA REFUNDED", Vec3(.8f, .6f, .35f));
        }
    }
    if (state == ST_PLAY && me && me->alive && !pvpm.over &&
        actPressed(ACT_GRIP) && grappleUsable) {
        pressed[g_set.key[ACT_GRIP]] = false;   // consumed: no foregrip toggle
        const int alt = settingsAltKey(ACT_GRIP);
        if (alt) pressed[alt] = false;
        if (p5.grappling) {
            // Press again to cancel the winch (jump also releases).
            p5.grappling = false;
            if (authority) pvpm.p5.grapples.erase(std::remove_if(
                pvpm.p5.grapples.begin(), pvpm.p5.grapples.end(),
                [&](const P5Grapple& g) { return g.id == pvpLocalId(); }), pvpm.p5.grapples.end());
        } else if (p5::grappleCarrierSealed(pvpm.p6Carrier(me->id) || pvpm.nmCarry(me->id) > 0)) {
            addFeed("GRAPPLE: NO HOOK WHILE CARRYING", Vec3(.8f, .35f, .3f));
        } else if (player.stamina * 100.f < p5::GRAPPLE_STAMINA) {
            addFeed("GRAPPLE: NOT ENOUGH STAMINA", Vec3(.8f, .35f, .3f));
        } else if (pvpm.t < p5.grappleReadyAt) {
            addFeed("GRAPPLE RECHARGING", Vec3(.8f, .35f, .3f));
        } else {
            const int yaw = (int)std::lround(std::remainder(player.yaw, 2 * PI) * 1000);
            const int pitch = (int)std::lround(clampf(player.pitch, -1.52f, 1.52f) * 1000);
            bool sent = false;
            if (authority) sent = p5GrappleRequest(me->id, pvpm.epoch, me->life, yaw, pitch);
            else {
                net.sendModeInput("MI GR " + std::to_string(pvpm.epoch) + " " +
                    std::to_string(me->life) + " " + std::to_string(yaw) + " " + std::to_string(pitch));
                sent = true;   // grant arrives via the P5 snapshot extension
                grapplePendingAt = pvpm.t;
                grapplePendingEpoch = pvpm.epoch;
                grapplePendingLife = me->life;
            }
            if (sent) {
                player.stamina = std::max(0.f, player.stamina - p5::GRAPPLE_STAMINA / 100.f);
                player.staminaDelay = std::max(player.staminaDelay, .8f);
                p5.grappleReadyAt = pvpm.t + p5::GRAPPLE_COOLDOWN;
                audio.play(SND_KNIFE, .4f, 0, 1.6f);
            } else addFeed("GRAPPLE: AIM AT A SOLID SURFACE", Vec3(.8f, .35f, .3f));
        }
    }
    // Adopt a granted anchor from the snapshot (client path).
    if (!p5.grappling) {
        for (const auto& g : pvpm.p5.grapples)
            if (g.id == pvpLocalId() && pvpm.t < g.until) {
                p5.grappling = true; p5.anchor = g.anchor; p5.grappleUntil = g.until;
            }
    }
    if (p5.grappling) {
        const float dist = length(p5.anchor - player.pos);
        const bool mantle = dist < 2.4f && p5.anchor.y > player.pos.y + 1.2f &&
                            state == ST_PLAY && player.health > 0;
        if (mantle) {
            // Mantle pop instead of a wall slam: arriving at a ledge
            // anchor boosts you up and over it, then releases.
            const Vec3 fwd(-std::sin(player.yaw), 0, -std::cos(player.yaw));
            player.vel.x = fwd.x * 3.5f; player.vel.z = fwd.z * 3.5f;
            player.vel.y = std::max(player.vel.y, 5.5f);
            player.onGround = false;
            p5.grappling = false;
            if (authority) pvpm.p5.grapples.erase(std::remove_if(
                pvpm.p5.grapples.begin(), pvpm.p5.grapples.end(),
                [&](const P5Grapple& g) { return g.id == pvpLocalId(); }), pvpm.p5.grapples.end());
        } else if (pvpm.t >= p5.grappleUntil || dist < p5::GRAPPLE_RELEASE_DIST ||
            state != ST_PLAY || player.health <= 0 || actPressed(ACT_JUMP)) {
            p5.grappling = false;
            if (authority) pvpm.p5.grapples.erase(std::remove_if(
                pvpm.p5.grapples.begin(), pvpm.p5.grapples.end(),
                [&](const P5Grapple& g) { return g.id == pvpLocalId(); }), pvpm.p5.grapples.end());
        } else {
            player.vel = p5::grapplePull(player.vel, player.pos, p5.anchor, dt,
                                         player.onGround);
            if (!player.onGround || p5.anchor.y > player.pos.y + 1.0f)
                player.onGround = false;
        }
    }
    if (authority)
        pvpm.p5.grapples.erase(std::remove_if(pvpm.p5.grapples.begin(), pvpm.p5.grapples.end(),
            [&](const P5Grapple& g) { return pvpm.t >= g.until; }), pvpm.p5.grapples.end());

    // ---- #6 Evolve! ability input (movement predicted locally, host
    // validates cooldown + AoE; see docs/PHASE5.md)
    if (evolveOn() && matchApplied.evolveAbilities && state == ST_PLAY &&
        me && me->alive && !pvpm.over && actPressed(ACT_GRENADE) &&
        pvpm.t >= p5.evolveReadyAt) {
        const auto& def = p5::evolveAbility(me->evolutionStage);
        p5.evolveReadyAt = pvpm.t + def.cooldown;
        const int yaw = (int)std::lround(std::remainder(player.yaw, 2 * PI) * 1000);
        const int pitch = (int)std::lround(clampf(player.pitch, -1.52f, 1.52f) * 1000);
        if (authority) p5EvolveAbility(me->id, pvpm.epoch, me->life, yaw, pitch);
        else net.sendModeInput("MI EV " + std::to_string(pvpm.epoch) + " " +
            std::to_string(me->life) + " " + std::to_string(yaw) + " " + std::to_string(pitch));
        // Self-movement forms apply to the local body at once.
        const Vec3 fwd(-std::sin(player.yaw), 0, -std::cos(player.yaw));
        if (def.kind == p5::EA_DASH) {
            player.vel.x = fwd.x * 13.f; player.vel.z = fwd.z * 13.f;
            player.vel.y = std::max(player.vel.y, 2.f);
        } else if (def.kind == p5::EA_LEAP) {
            player.vel.x = fwd.x * 8.f; player.vel.z = fwd.z * 8.f;
            player.vel.y = 10.5f; player.onGround = false;
        } else if (def.kind == p5::EA_LUNGE) {
            const Vec3 dir = cameraForward();
            player.vel = dir * 16.f; player.onGround = false;
        }
        audio.play(SND_KNIFE, .45f, 0, 1.2f);
    }

    // ---- #7 decoy input
    if (propPanicOn() && state == ST_PLAY && me && me->alive && !pvpm.over &&
        actPressed(ACT_GRENADE_TYPE)) {
        if (authority) p5PropDecoy(me->id);
        else net.sendModeInput("MI PD " + std::to_string(pvpm.epoch));
    }

    // ---- #8 Play of the Match replay
    if (pvpm.over && matchApplied.potmReplay && matchApplied.playOfMatch) {
        if (authority && !p5.potmSent && p5.potmSamples.size() >= 4) {
            p5.potmSent = true;
            if (net.isHost())
                for (const auto& p : net.players())
                    if (!p.local) net.sendToPlayer(p.id, kcEncode(p5.potmKiller, -7, p5.potmSamples));
            p5.potmPlayer.start(p5.potmSamples);
            p5.potmPlaying = true;
        }
        if (p5.potmPlaying) {
            if (pressed[VK_SPACE] || pressed[VK_RETURN] || pressed[VK_ESCAPE] || mousePressed[0])
                p5.potmPlayer.skip();
            else p5.potmPlayer.advance(dt);
            KcSample s;
            if (p5.potmPlayer.active && p5.potmPlayer.pose(s)) {
                prt.camOn = true;
                prt.camX = s.x; prt.camY = s.y + 1.6f; prt.camZ = s.z;
                prt.camYaw = s.yaw; prt.camPitch = s.pitch;
            } else p5.potmPlaying = false;
        }
    } else if (!pvpm.over) {
        p5.potmPlaying = false;
        if (p5.potmEpoch != pvpm.epoch) { p5.potmSent = false; p5.potmScore = 0; p5.potmSamples.clear(); }
    }
}

// Client side of the POTM broadcast (CAM with victim sentinel -7), called
// from progTick's killcam line drain.
void Game::p5PotmReceive(int killer, const std::vector<KcSample>& samples) {
    if (!matchApplied.potmReplay || samples.size() < 4) return;
    p5.potmKiller = killer;
    p5.potmSamples = samples;
    const auto* k = pvpm.find(killer);
    p5.potmName = k ? k->name : "PLAYER";
    p5.potmPlayer.start(samples);
    p5.potmPlaying = true;
    p5.potmSent = true;
}

void Game::p5DrawWorld() {
    if (!pvpm.active) return;
    sceneShader.set1i("uUseTex", 0);
    auto box = [&](const Vec3& c, const Vec3& s, const Vec3& col) {
        sceneShader.setMat4("uModel", Mat4::translation(c) * Mat4::scaling(s));
        sceneShader.set3f("uBaseColor", col);
        cubeMesh.draw();
    };
    // #1 shrinking safe ring: amber pillars, red while the warning runs.
    if (skyfallOn() && matchApplied.skyfallShrink) {
        const float r = pvpm.p5.skyRadius;
        const bool warn = p5::skyWarnIn(pvpm.t, true) >= 0;
        const Vec3 col = warn ? Vec3(2.8f, .4f, .25f) : Vec3(2.2f, 1.4f, .3f);
        for (int i = 0; i < 36; i++) {
            const float a = i * PI / 18.f;
            box(Vec3(std::cos(a) * r, newmodes::SKY_PLATFORM_Y + 1.1f, std::sin(a) * r),
                Vec3(.16f, 2.2f, .16f), col);
        }
    }
    // #2 grapple ropes (segmented thin boxes from body to anchor).
    for (const auto& g : pvpm.p5.grapples) {
        if (pvpm.t >= g.until) continue;
        const auto* p = pvpm.find(g.id);
        if (!p || !p->alive) continue;
        const Vec3 from = (g.id == pvpLocalId() ? player.pos : p->pos) + Vec3(0, 1.4f, 0);
        const int segs = 14;
        for (int i = 0; i < segs; i++) {
            const float u = (i + .5f) / segs;
            box(lerp(from, g.anchor, u), Vec3(.045f, .045f, .045f), Vec3(2.4f, 2.0f, .6f));
        }
        box(g.anchor, Vec3(.18f, .18f, .18f), Vec3(2.6f, 1.2f, .3f));
    }
    // #3 Big-Head presentation: a head volume matching the scaled hitbox.
    if (p5HeadScale() > 1.f) {
        const float d = .19f * p5HeadScale() * 2.f;
        for (const auto& p : pvpm.pl) {
            if (!p.present || !p.alive || p.id == pvpLocalId()) continue;
            const Vec3 head = actorPoint(p.id, p.pos, AP_HEAD);
            box(head, Vec3(d, d, d), Vec3(.85f, .62f, .45f));
            box(head + Vec3(0, d * .32f, 0), Vec3(d * 1.02f, d * .3f, d * 1.02f),
                Vec3(.25f, .3f, .38f));   // helmet cap
        }
    }
    // #7 decoy props use the real prop geometry.
    if (propPanicOn()) {
        for (const auto& d : pvpm.p5.decoys) {
            HuntPlayer tmp;
            tmp.prop = d.kind; tmp.propYaw = d.yaw;
            huntDrawProp(sceneShader, tmp, d.pos, hunt.clock);
        }
    }
}

void Game::p5Hud() {
    if (!pvpOn() || pvpm.over) return;
    const float ui = hudUi((float)width, (float)height), cx = width * .5f;
    std::string line;
    Vec4 col(.92f, .95f, .9f, .95f);
    if (skyfallOn() && matchApplied.skyfallShrink) {
        float next = 0;
        const float warn = p5::skyWarnIn(pvpm.t, true, &next);
        if (warn >= 0) {
            line = "PLATFORM SHRINKS IN " + std::to_string((int)std::ceil(warn)) + "S - GET INSIDE THE RING";
            col = Vec4(1, .55f, .35f, 1);
        } else if (pvpm.p5.skyRadius < p5::SKY_FULL_RADIUS - .1f)
            line = "SAFE RING " + std::to_string((int)std::lround(pvpm.p5.skyRadius)) + "M";
    } else if (evolveOn() && matchApplied.evolveAbilities) {
        const auto* me = pvpm.find(pvpLocalId());
        if (me && me->alive) {
            const auto& def = p5::evolveAbility(me->evolutionStage);
            line = std::string("[G] ") + def.name +
                   (pvpm.t >= p5.evolveReadyAt ? " READY"
                    : " " + std::to_string((int)std::ceil(p5.evolveReadyAt - pvpm.t)) + "S");
        }
    } else if (propPanicOn()) {
        const auto* me = pvpm.find(pvpLocalId());
        const NmPlayer* q = me ? pvpm.nm.find(me->id) : nullptr;
        if (me && me->team == 0 && q) {
            // Decoys left derives from the replicated P5 decoys (the NM
            // per-player count is host-local), so clients agree.
            int placed = 0;
            for (const auto& d : pvpm.p5.decoys) if (d.owner == me->id) placed++;
            line = std::string(pvpm.nm.hidePhase ? "CHANGES FREE WHILE HIDING" : "ONE CHANGE LEFT") +
                   " - DECOYS " + std::to_string(std::max(0, p5::PROP_DECOYS_PER_PROP - placed)) + " [Y]";
        }
    }
    if (!line.empty())
        hud.centered(fontSmall, cx, 88 * ui, .34f * ui, col, line);

    // Shared objective detail for the new modes (the mode line itself is
    // nmHud/p6Hud at 64u): distance to the thing you must reach, so bots
    // no longer know the map better than the human does.
    {
        std::string detail;
        const auto* me = pvpm.find(pvpLocalId());
        auto distTo = [&](const Vec3& at) {
            return std::to_string((int)std::lround(length(at - player.pos))) + "M";
        };
        if (me && lootRunOn() && pvpm.rules && !pvpm.rules->points.empty()) {
            if (pvpm.nmCarry(me->id) > 0) {
                const Vec3 zone = pvpm.rules->points[
                    pvpm.nm.extractPoint % (int)pvpm.rules->points.size()].pos;
                detail = "EXTRACTION ZONE " + distTo(zone);
            } else if (!pvpm.nm.loot.empty()) {
                float best = 1e9f;
                for (const auto& item : pvpm.nm.loot)
                    best = std::min(best, length(item.pos - player.pos));
                detail = "NEAREST LOOT " + std::to_string((int)std::lround(best)) + "M";
            }
        } else if (me && blackBoxOn() && pvpm.p6.carrier != me->id) {
            detail = std::string(pvpm.p6.carrier >= 0 ? "CASE CARRIER " : "CASE ") +
                     distTo(pvpm.p6.casePos);
        } else if (me && convoyOn()) {
            detail = "TRUCK " + distTo(pvpm.p6.truckPos);
            if (pvpm.rules && pvpm.p6.checkpoint < (int)pvpm.rules->points.size())
                detail += " - CHECKPOINT " +
                    distTo(pvpm.rules->points[pvpm.p6.checkpoint].pos);
        } else if (me && evolveOn()) {
            const PvpPlayer* leader = nullptr;
            for (const auto& q : pvpm.pl)
                if (q.present && q.id != me->id &&
                    (!leader || q.evolutionStage > leader->evolutionStage))
                    leader = &q;
            if (leader && leader->evolutionStage > me->evolutionStage)
                detail = "LEADER " + leader->name + " - FORM " +
                         std::to_string(leader->evolutionStage + 1) + "/5";
        }
        if (!detail.empty())
            hud.centered(fontSmall, cx, 112 * ui, .32f * ui,
                         Vec4(.85f, .9f, .85f, .9f), detail);
    }

    // Chaos roll, shown for the whole match (not just the transient feed
    // banner): the rolled mutators are the match rules, keep them visible.
    {
        const int mask = mutators::activeMask(matchApplied, mutatorMode());
        if (mask && chaosMatch)
            hud.centered(fontSmall, cx, 136 * ui, .30f * ui,
                         Vec4(.95f, .75f, .35f, .9f),
                         "CHAOS: " + mutators::maskLabel(mask));
    }

    // Grapple indicator: key + state + cooldown bar, bottom-right, plus a
    // crosshair anchor dot (green = solid anchor in range and ready).
    if (matchApplied.grappleAll && p5::grappleModeAllowed(pvpm.mode)) {
        const auto* me = pvpm.find(pvpLocalId());
        if (me && me->alive) {
            const bool carrying = pvpm.p6Carrier(me->id) || pvpm.nmCarry(me->id) > 0;
            const float left = std::max(0.f, p5.grappleReadyAt - pvpm.t);
            const bool ready = left <= 0 && !carrying &&
                               player.stamina * 100.f >= p5::GRAPPLE_STAMINA;
            std::string text = "[" + keyName(g_set.key[ACT_GRIP]) + "] GRAPPLE ";
            Vec4 c(.55f, .95f, .6f, .95f);
            if (p5.grappling) { text += "- WINCHING, PRESS AGAIN / JUMP TO RELEASE"; c = Vec4(.95f, .85f, .4f, 1); }
            else if (carrying) { text += "SEALED WHILE CARRYING"; c = Vec4(.8f, .5f, .4f, .9f); }
            else if (left > 0) { text += std::to_string((int)std::ceil(left)) + "S"; c = Vec4(.75f, .78f, .75f, .9f); }
            else if (!ready) { text += "NEEDS STAMINA"; c = Vec4(.8f, .6f, .4f, .9f); }
            else text += "READY";
            const float x = width - 24 * ui, y = height - 92 * ui;
            const float scale = .32f * ui;
            hud.text(fontSmall, x - fontSmall.measure(text, scale), y, scale, c, text);
            if (left > 0) {
                const float w = 120 * ui, frac = 1.f - left / p5::GRAPPLE_COOLDOWN;
                hud.rect(x - w, y + 20 * ui, w, 4 * ui, Vec4(0, 0, 0, .55f));
                hud.rect(x - w, y + 20 * ui, w * clampf(frac, 0, 1), 4 * ui, c);
            }
            if (ready && !p5.grappling) {
                float hit = 0; Vec3 normal;
                const Vec3 eye = player.pos + Vec3(0, 1.55f, 0);
                if (rayWorld(eye, cameraForward(), p5::GRAPPLE_RANGE, hit, normal) &&
                    hit >= p5::GRAPPLE_MIN_RANGE) {
                    const float cy = height * .5f;
                    hud.rect(cx - 3 * ui, cy + 14 * ui, 6 * ui, 6 * ui,
                             Vec4(.45f, 1, .55f, .95f));
                }
            }
        }
    }
}
