// Dropkick glue (rules and numbers in dropkick.h, design in docs/DROPKICK.md).
// The kick reuses the melee swing state (meleeStage 4), so fire/ADS/switch
// blocking, the contact frame and WP_MELEE replication all come for free;
// WP_DROPKICK on top of it tells observers to play the both-feet pose.
// Victims are launched through the RPG launch system (rpg_game.cpp): AI and
// offline bots fly on the host/offline machine, remote players get one
// reliable "RK" impulse and integrate their own body, exactly like a blast.
// A player/bot victim is also thrown to the ground: the host arms the
// knockdown at the kick (reliable "DK" to a remote victim, direct state for
// bots and the host), it starts on the victim's touchdown, locks fire /
// move / sprint / melee for ~1 s with a fallen WP_KNOCKDOWN pose everyone
// sees, then grants 2 s of knockdown immunity. The host match setting
// (OFF / NORMAL 35 / HEAVY 55) is enforced here and in the host gates.
#include "game.h"
#include "melee_contact.h"
#include "infection_shape.h"   // infectionHarpyHeight (harpy capsule height)
#include <algorithm>
#include <cmath>
#include <cstdio>

bool Game::dropkickReady() const {
    if (state != ST_PLAY || player.health <= 0 || meleeTimer > 0 || throwTimer > 0) return false;
    if (infectionInfected(pvpLocalId())) return false;   // claws keep their own lunge
    if (knockLocal.down()) return false;                 // on the ground: no kick, no melee
    if (player.mantleT > 0 || player.launch.active || player.rootT > 0 || player.crouched) return false;
    if (trav.onLadder >= 0 || trav.waterAt(player.pos)) return false;
    dropkick::Facts f;
    f.airborne = !player.onGround;
    f.usedThisAir = dropkickUsedAir;
    f.exhausted = dropkickExhausted;
    const Vec3 fwd(-std::sin(player.yaw), 0, -std::cos(player.yaw));
    f.forwardSpeed = dot(Vec3(player.vel.x, 0, player.vel.z), fwd);
    f.stamina = player.stamina;
    f.cooldownT = dropkickCdT;
    f.recoveryT = dropkickRecoveryT;
    f.setting = (skyfallOn() || evolveOn()) ? dropkick::SETTING_NORMAL : matchApplied.dropkick;   // forced in Skyfall/Evolve!
    return dropkick::canTrigger(f);
}

void Game::dropkickStart() {
    // Pay first, whiff or not: that is the anti-spam contract. The host
    // stamina rule scales the cost the same way it scales the slide cost.
    const float scale = matchApplied.staminaScale();
    bool exhausted = dropkickExhausted;
    if (scale > 0) {
        const float cost = std::min(1.0f, dropkick::STAMINA_COST * scale);
        player.stamina = std::max(0.0f, player.stamina - cost);
        if (player.stamina < dropkick::EXHAUST_BELOW) exhausted = true;
    }
    dropkickExhausted = exhausted;
    player.staminaDelay = 1.0f;   // same regen delay as sprinting/sliding
    dropkickUsedAir = true;
    dropkickCdT = dropkick::COOLDOWN;
    meleeStage = 4;
    meleeDur = dropkick::DURATION;
    meleeTimer = meleeDur;
    meleeStruck = false;
    sprintLatch = false;
    player.sprinting = false;
    player.landDipV += 1.6f;                       // camera dip into the kick
    player.shake = std::min(1.2f, player.shake + 0.10f * g_set.fxScale);
    if (audio.ready()) audio.play(SND_BASH_SWING, 0.7f, 0, 0.8f);   // whoosh, pitched down
    netPushLocal();   // publish WP_DROPKICK + airborne loco at once, not at the next tick
}

bool Game::dropkickHostKnocked(int id) const {
    const auto it = knockHost.find(id);
    return it != knockHost.end() && it->second.down();
}

void Game::dropkickArmBot(Enemy& e) {
    // Host/offline bot victim: the Enemy state drives its AI lock and pose;
    // the host map mirrors it for immunity and damage-report refusal.
    if (!e.alive || !e.pvpBotId) return;
    if (e.knock.arm()) knockHost[e.pvpBotId].arm();
}

// Client side of the host knockdown arm: "DK <epoch> <id> <victim> <kicker>".
// Only the host may send it (net.cpp routes DK host->client only, like RK);
// the id dedupes reliable resends. Arming is all it does: the knockdown
// itself starts on this body's touchdown in dropkickTick.
bool Game::dropkickRead(int sender, const std::string& line) {
    if (line.compare(0, 3, "DK ") != 0) return false;
    if (!net.active() || net.isHost() || sender != 0 || line.size() > 200) return true;
    int epoch = 0, id = 0, victim = 0, kicker = 0;
    if (sscanf(line.c_str() + 3, "%d %d %d %d", &epoch, &id, &victim, &kicker) != 4) return true;
    if (epoch != throwEpoch || id <= 0 || victim != pvpLocalId()) return true;
    if (knockSeen.count(id)) return true;
    knockSeen[id] = 1;
    while (knockSeen.size() > 256) knockSeen.erase(knockSeen.begin());
    if (player.health > 0 && state == ST_PLAY) knockLocal.arm();   // immunity/down rejection is in arm()
    return true;
}

void Game::dropkickTick(float dt) {
    dropkickCdT = std::max(0.0f, dropkickCdT - dt);
    dropkickRecoveryT = std::max(0.0f, dropkickRecoveryT - dt);
    dropkickExhausted = dropkick::clearExhaustion(player.stamina, dropkickExhausted);
    const bool air = !player.onGround;
    if (dropkickWasAir && !air && dropkickUsedAir) {
        // Touchdown after a kick: weapon down, no fire, no sprint. This plus
        // the stamina bill is what makes kick-spam a losing trade.
        dropkickRecoveryT = dropkick::RECOVERY;
        dropkickUsedAir = false;
        player.landDipV += 2.2f;
        if (audio.ready()) audio.play(SND_LAND, 0.5f, 0, 0.85f);
    } else if (!air) {
        dropkickUsedAir = false;
    }
    dropkickWasAir = air;
    if (player.health <= 0) { dropkickUsedAir = false; dropkickRecoveryT = 0; }

    // Local knockdown: starts on touchdown (immediately if the launch was
    // low), never if the kick or the fall killed. While down, rootT holds
    // movement/sprint/jump at zero (look stays free); fire/melee gates read
    // dropkickKnocked(). Eye height and camera roll follow the pose in
    // game_update.cpp.
    const bool grounded = player.onGround && !player.launch.active;
    if (knockLocal.tick(dt, grounded, player.health > 0 && state == ST_PLAY)) {
        player.sprinting = false; sprintLatch = false;
        player.landDipV += 3.0f;
        player.shake = std::min(1.4f, player.shake + 0.25f * g_set.fxScale);
        if (audio.ready()) audio.play(SND_LAND, 0.8f, 0, 0.7f);
        addFeed("KNOCKED DOWN", Vec3(1.0f, 0.55f, 0.30f));
        netPushLocal();   // publish WP_KNOCKDOWN at once, not at the next tick
    }
    if (knockLocal.down()) {
        player.rootT = std::max(player.rootT, knockLocal.downT);
        player.sprinting = false;
    }

    // Host/offline authority mirror: tick every armed player/bot so
    // immunity expires and damage reports from a downed attacker are
    // refused (pvp_health.cpp). Remote grounded truth is their replicated
    // loco + launch flag; bots read their own body.
    if (!net.active() || net.isHost()) {
        for (auto it = knockHost.begin(); it != knockHost.end();) {
            const int id = it->first;
            bool alive = false, down = false;
            if (id == pvpLocalId()) { alive = player.health > 0; down = grounded; }
            else if (const NetPlayer* np = net.findById(id)) {
                alive = np->alive;
                down = np->hasLoco && np->loco.grounded && !(np->presentation.flags & WP_LAUNCHED);
            } else if (const auto* p = pvpm.find(id)) {
                alive = p->alive;
                for (const auto& e : enemies) if (e.pvpBotId == id) {
                    down = !e.launch.active &&
                           e.pos.y <= groundHeightAt(e.pos.x, e.pos.z, 0.34f, e.pos.y, 0) + 0.08f;
                    break;
                }
            }
            it->second.tick(dt, down, alive);
            if (!alive) it = knockHost.erase(it); else ++it;
        }
        // Bots: the Enemy state is the one updatePvpBots and the renderer read.
        for (auto& e : enemies) {
            if (!e.pvpBotId || (!e.knock.down() && !e.knock.pending() && !e.knock.immune())) continue;
            const bool gnd = !e.launch.active &&
                             e.pos.y <= groundHeightAt(e.pos.x, e.pos.z, 0.34f, e.pos.y, 0) + 0.08f;
            if (e.knock.tick(dt, gnd, e.alive)) {
                e.launch = rpg::Launch(); e.flyVel = Vec3(); e.vel = Vec3();
                e.hurtT = std::max(e.hurtT, 0.6f);
                audio.playAt(SND_LAND, e.pos, cameraPos(), cameraRight(), 0.6f, 0.75f);
            }
            if (!e.alive) e.knock.clear();
        }
    }
}

// Host/offline: send the victim flying. Remote players integrate their own
// body from one reliable RK impulse (the RPG blast path, rpgRead); the
// id comes from the shared throwable counter so the client's
// one-push-per-id guard never eats a second kick. Fall credit is remembered here and
// resolved in pvpDamage when the landing damage arrives.
void Game::dropkickLaunchVictim(int kicker, int victim, const Vec3& impulse, const Vec3& from) {
    dropkickCredit[victim] = kicker; dropkickCreditAt[victim] = gameTime;
    // Arm the knockdown (rejected while down/armed/immune). The victim must
    // still be alive: callers check, and tick() cancels on death, so a
    // lethal kick or fall never produces a knockdown.
    const bool armed = knockHost[victim].arm();
    if (victim == pvpLocalId()) {   // host is the victim
        if (armed) knockLocal.arm();
        rpgLaunchLocal(impulse, from);
        return;
    }
    if (net.active() && net.isHost()) {
        const int id = throwNext++;   // shared throwable id space: unique, positive, deduped by rpgRead
        char b[200];
        snprintf(b, sizeof b, "RK %d %d %d %.3f %.3f %.3f %.3f %.3f %.3f", throwEpoch,
                 id, id, impulse.x, impulse.y, impulse.z, from.x, from.y, from.z);
        net.sendThrowable(b, true, victim);
        if (armed) {
            const int dkId = throwNext++;
            snprintf(b, sizeof b, "DK %d %d %d %d", throwEpoch, dkId, victim, kicker);
            net.sendThrowable(b, true, victim);
        }
    }
}

void Game::dropkickStrike() {
    if (player.health <= 0 || state != ST_PLAY) return;
    const Vec3 f = cameraForward();
    const Vec3 ro = cameraPos();
    const Vec3 flatFwd(-std::sin(player.yaw), 0, -std::cos(player.yaw));
    const float reach = dropkick::REACH;
    const float halfCos = std::cos(deg2rad(dropkick::CONE_DEG));
    const Vec3 feet(ro.x, player.pos.y, ro.z);
    bool connected = false;

    // Players first (LAN peers and, offline, nobody: bots are enemies below).
    if (net.active() && !net.coop()) {
        int peer = -1; float pd = reach;
        for (auto& np : net.players()) {
            if (np.local || !np.alive || (!net.ffa() && np.team == net.myTeam())) continue;
            Vec3 contact;
            const float height = infectionStalker(np.id) ? INFECTION_STALKER_HEIGHT
                : infectionFlying(np.id) ? infectionHarpyHeight((np.presentation.flags & WP_HARPY_AIR) != 0)
                : gunshipOperator(np.id) ? 1.1f : actorTop(np.id);
            if (!meleeCapsuleContact(ro, f, {np.rx, np.ry, np.rz}, height, reach, halfCos, contact)) continue;
            const Vec3 delta = contact - ro; const float d = length(delta); float wall; Vec3 normal;
            if (d >= pd || (d > .01f && rayBallistic(ro, delta / d, std::max(0.f, d - .04f), wall, normal))) continue;
            pd = d; peer = np.id;
        }
        if (peer >= 0) {
            netPushLocal();   // current aim/body before HP, like the melee strike
            net.hitPlayer(peer, dropkick::pvpDamage(matchApplied.dropkick), false, false, dropkick::WEAPON);
            // The host launches the victim after validating (dropkickHostGate
            // + hitGate); offline/host kicks launch here directly.
            if (net.isHost()) {
                const int eff = (skyfallOn() || evolveOn()) ? dropkick::SETTING_NORMAL : matchApplied.dropkick;
                dropkickLaunchVictim(pvpLocalId(), peer, dropkick::knockback(flatFwd, dropkick::knockScale(eff)), player.pos);
            }
            connected = true;
        }
    }

    // Enemies: zombies, AI soldiers and PvP bots. One victim, the nearest in
    // the cone -- a dropkick is a single-target launch, not a cleave.
    if (!connected) {
        int best = -1; float bd = reach;
        for (int i = 0; i < (int)enemies.size(); i++) {
            Enemy& e = enemies[i];
            if (!e.alive || e.coopBotId) continue;
            if (pvpOn() && e.pvpBotId) {
                const auto* p = pvpm.find(e.pvpBotId);
                const auto* me = pvpm.find(pvpLocalId());
                if (!p || !p->alive || (me && pvpm.sameSide(*me, *p))) continue;
            }
            Vec3 to = e.pos + Vec3(0, 1.05f, 0) - ro;
            float d = length(to);
            if (d >= bd || dot(to / std::max(d, 0.001f), f) <= halfCos) continue;
            if (!canMelee(feet, 1.0f, e.pos + Vec3(0, 1.05f, 0), reach + 0.6f)) continue;
            bd = d; best = i;
        }
        if (best >= 0) {
            Enemy& e = enemies[best];
            const bool bot = e.pvpBotId && pvpOn();
            const bool big = e.zKind == ZK_BRUTE || e.zKind == ZK_TANK || e.zKind == ZK_HOST ||
                             (e.type == ET_BOSS && !e.zombie);
            hfx.srcTag = "DROPKICK";
            damageEnemy(e, (bot ? dropkick::pvpDamage(matchApplied.dropkick) : dropkick::AI_DAMAGE) * powerupDamageMul(),
                        false, e.pos + Vec3(0, 1.2f, 0), true, dropkick::WEAPON);
            hfx.srcTag = nullptr;
            if (e.alive) {
                // Launched and knocked down: the RPG flight + recovery stagger
                // is the knockdown. Big bodies barely move. A LAN client does
                // not launch host-owned bodies; the host does it in hitGate
                // (HB) validation -- see dropkickHostGate callers in net.cpp.
                const int eff = (skyfallOn() || evolveOn()) ? dropkick::SETTING_NORMAL : matchApplied.dropkick;
                const float scale = (big ? dropkick::BIG_KNOCK_SCALE
                                   : bot ? 1.0f : dropkick::AI_KNOCK_SCALE) * dropkick::knockScale(eff);
                if (!net.active() || net.isHost()) {
                    rpg::Impulse imp; imp.v = dropkick::knockback(flatFwd, scale); imp.scale = 1;
                    e.hurtT = std::max(e.hurtT, 0.6f);
                    rpgLaunchEnemy(e, imp, player.pos);
                    if (bot) { dropkickCredit[e.pvpBotId] = pvpLocalId(); dropkickCreditAt[e.pvpBotId] = gameTime; dropkickArmBot(e); }
                }
            }
            connected = true;
        }
    }

    if (connected) {
        audio.play(SND_BASH_HIT, 0.85f, 0, 0.8f);          // thud
        player.shake = std::min(1.4f, player.shake + 0.22f * g_set.fxScale);   // hit-stop feel
        player.landDipV += 1.2f;
        hitmarker = 0.22f;
        hitmarkerHead = false;
        // Small recoil of the kicker's own momentum: you do not fly through
        // the victim, you drop where the kick landed.
        player.vel.x *= 0.35f; player.vel.z *= 0.35f;
        if (player.vel.y > 0) player.vel.y *= 0.4f;
    }
}

// LAN host validation for a client's dropkick report (weapon -6). Stamina is
// owner-simulated like sprint itself, so the host checks what it can see:
// the replicated kick pose, an airborne loco state with real forward speed,
// and a per-player cooldown floor. Cone/cover/damage are checked by the
// existing melee contact + ceiling path in net.cpp before this is called
// for players; for bots this gate runs from the HB handler.
bool Game::dropkickHostGate(int shooter) {
    if (!skyfallOn() && !evolveOn() && !dropkick::settingEnabled(matchApplied.dropkick)) return false;   // host setting OFF: no kick reports (forced in Skyfall/Evolve!)
    if (dropkickHostKnocked(shooter)) return false;                       // downed players cannot kick
    if (shooter == pvpLocalId()) return true;   // the host's own kick already paid locally
    const NetPlayer* sp = net.findById(shooter);
    if (!sp || !sp->alive) return false;
    if (!(sp->presentation.flags & WP_DROPKICK)) return false;
    if (!sp->hasLoco || sp->loco.grounded) return false;
    const Vec3 fwd(-std::sin(sp->yaw), 0, -std::cos(sp->yaw));
    const float forward = dot(Vec3(sp->loco.vel.x, 0, sp->loco.vel.z), fwd);
    // A little slack under the client threshold for snapshot timing; still
    // far above walk speed, so a standing/walking kick cannot pass.
    if (forward < dropkick::MIN_FORWARD_SPEED - 0.7f) return false;
    const float last = dropkickHostCd.count(shooter) ? dropkickHostCd[shooter] : -1e9f;
    if (gameTime - last < dropkick::COOLDOWN - 0.15f) return false;
    dropkickHostCd[shooter] = gameTime;
    return true;
}
