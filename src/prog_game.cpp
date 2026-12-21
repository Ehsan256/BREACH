// Game glue for progression.h: class loadout at spawn, XP awards, dead-player spectating, killcam, HUD banners.
// Rules (spectate / killcam) are pure and tested in prog_test.cpp; this file only feeds them live data.
#include "game.h"
#include "phase4.h"
#include "armory_game.h"
#include "hud_layout.h"
#include "pad.h"
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace prog;

static const Vec3 kToastCol(0.95f, 0.78f, 0.30f);

void Game::progInit(bool readOnly) {
    profileLoad();
    g_profReadOnly = readOnly || g_prof.storageReadOnly;
    if (!readOnly) { // A real run always deploys a class; tests and captures keep the open arsenal.
        auto& inv = g_prof.inventory;
        if (inv.active < 0) inv.active = 0;
        // breach.cfg's start weapon came from the same older build, so it uses the same ids. The profile is saved
        // first: once it is in current ids nothing converts the setting a second time.
        if (!g_prof.deletedWeaponIds.empty() && g_set.primary >= 0) {
            const int now = currentWeaponId(g_prof.deletedWeaponIds, g_set.primary);
            g_set.primary = now < 0 ? W_DEAGLE : now;
            profileSave();
            if (!g_prof.storageReadOnly) settingsSave();
        }
        // A migrated "start weapon" player keeps that gun as the primary of the class made for it.
        if (g_prof.startClass >= 0 && g_prof.startClass < (int)inv.loadouts.size() && g_set.primary >= 0) {
            auto& l = inv.loadouts[g_prof.startClass];
            l.build[0] = armory::WeaponConfig(); l.build[0].weapon = g_set.primary;
            armory::normalize(l, g_prof);
        }
    }
    prt = Runtime();
    net.setLocalIdent(g_prof.level(), g_prof.title, g_prof.emblem, g_prof.charm);
}

// ---------------------------------------------------------------------------------------------------- loadout
void Game::progSpawnApply() {
    armory::refreshUnlocks(g_prof);
    const auto* selected = armory::activeLoadout(g_prof.inventory);
    if (selected) applyLoadout(*this, *selected, ApplyWhen::Spawn);
    else loadoutIssue(nullptr, false); // No class: the start weapon with the open arsenal.
    classGraceStart();
}

void Game::progMatchBegin() {
    for (int& xp : prt.xpEvent) xp = 0;
    prt.xpBonus = 0;
    prt.match.begin(g_prof);
}

// ---------------------------------------------------------------------------------------------------- XP
struct ProgGameAccess {
static void levelToast(Game& g, const AwardResult& r) {
    if (r.levelAfter > r.levelBefore) {
        char b[64]; snprintf(b, sizeof b, "LEVEL UP - %d", r.levelAfter);
        g.addFeed(b, kToastCol);
    }
    if (r.challengesDone > 0) g.addFeed("CHALLENGE COMPLETE", kToastCol);
}
static void count(Game& g, int ev, const AwardResult& r) { g.prt.xpEvent[ev] += r.xp; g.prt.xpBonus += r.bonusXp; }
static std::string nameOfPlayer(Game& g, int id) {
    for (auto& p : g.net.players()) if (p.id == id) return p.name;
    return "PLAYER";
}
};
void Game::progKill(bool head, bool pvp, int weapon) {
    int w = weapon == -1 ? curWeapon : weapon;
    AwardResult a = award(g_prof, pvp ? XPE_PVP_KILL : XPE_KILL, w, wave, todayDay());
    AwardResult b;
    if (head) b = award(g_prof, XPE_HEADSHOT, w, wave, todayDay());
    ProgGameAccess::count(*this, pvp ? XPE_PVP_KILL : XPE_KILL, a);
    if (head) ProgGameAccess::count(*this, XPE_HEADSHOT, b);
    g_profDirty = true;
    if (pvp) {                     // PvE kills already pop their score (hudFxKillScore)
        hudFxXp(a.xp, "KILL");
        if (head) hudFxXp(b.xp, "HEADSHOT");
    }
    ProgGameAccess::levelToast(*this, a);
    if (head) ProgGameAccess::levelToast(*this, b);
}
void Game::progWaveClear() {
    AwardResult a = award(g_prof, XPE_WAVE, curWeapon, wave, todayDay());
    g_profDirty = true;
    ProgGameAccess::levelToast(*this, a);
}
void Game::progObjective() {
    AwardResult a = award(g_prof, XPE_OBJECTIVE, curWeapon, wave, todayDay());
    ProgGameAccess::count(*this, XPE_OBJECTIVE, a);
    g_profDirty = true;
    hudFxXp(a.xp, "OBJECTIVE");
    ProgGameAccess::levelToast(*this, a);
}
void Game::progDeath() {
    noteDeath(g_prof);
    prt.match.death();
    g_profDirty = true;
    prt.deadT = 0;
    prt.kcOffered = false;
    prt.spec = SpecState();
    prt.freeInit = false;
}

void Game::progTick(float dt) {
    prt.clock += dt;
    if (state == ST_MENU) { prt.camOn = false; }
    // killcam lines from the host: keep the newest one for the death (it can arrive a moment before the client notices it died)
    if (!net.evKc.empty()) {
        for (auto& ln : net.evKc) {
            int k, v; std::vector<KcSample> s;
            if (kcDecode(ln.c_str(), k, v, s) && v == -7) p5PotmReceive(k, s);   // Phase 5 POTM replay
            else if (kcDecode(ln.c_str(), k, v, s) && v == pvpLocalId() && s.size() >= 2 && (!pvpOn() || (state==ST_DEAD&&player.deathTimer<.75f))) { prt.kcPending = s; prt.kcKiller = k; prt.kcRecvT = prt.clock; }
        }
        net.evKc.clear();
    }
    if (state == ST_PLAY) {
        prt.playAcc += dt;
        if (prt.playAcc >= 1.0f) { int s = (int)prt.playAcc; g_prof.playSec += s; prt.playAcc -= (float)s; g_profDirty = true; }
        prt.camOn = false;
    }
    bool clr = waveClear && state == ST_PLAY && hostilesEnabled && gameMode != MODE_PRACTICE && !pvpOn();
    if (clr && !prt.lastClear) progWaveClear();
    prt.lastClear = clr || (waveClear && state != ST_PLAY && prt.lastClear);
    // Phase 4: handicaps (like cheats) disable XP/challenge settlement.
    const bool p4Progression = [&]{ std::vector<p4::Handicap> hs;
        for (const auto& p : pvpm.pl) if (p.present) hs.push_back({p.handicapHp,p.handicapDmg,p.handicapRespawn});
        return p4::progressionAllowed(matchApplied.cheats, hs); }();
    if (pvpm.active && pvpm.over && !prt.matchAwarded && p4Progression && !(huntOn()&&hunt.outcome==HUNT_ABORTED)) {
        prt.matchAwarded = true;
        const PvpPlayer* me = pvpm.find(pvpLocalId());
        bool won = me && ((pvpm.teamMode() && pvpm.winnerTeam == me->team && pvpm.winnerTeam >= 0) || (!pvpm.teamMode() && pvpm.winnerPlayer == me->id));
        AwardResult a = award(g_prof, XPE_MATCH_END, curWeapon, 0, todayDay());
        ProgGameAccess::count(*this, XPE_MATCH_END, a);
        ProgGameAccess::levelToast(*this, a);
        if (won) {
            const AwardResult w = award(g_prof, XPE_MATCH_WIN, curWeapon, 0, todayDay());
            ProgGameAccess::count(*this, XPE_MATCH_WIN, w);
            ProgGameAccess::levelToast(*this, w);
        }
        // Fun-mode challenges settle once, at match end, from the local player's final line:
        // conversions credited and seconds survived as a human, or Evolution promotions
        // (stage 0 is the first gun, so the stage index is the promotion count) and the win.
        if (me && pvpm.mode == PVP_INFECTION) {
            const AwardResult c = noteChallenge(g_prof, CH_CONVERSIONS, 0, me->infection.infections, todayDay());
            const AwardResult s = noteChallenge(g_prof, CH_SURVIVE, 0, (int)me->infection.survived, todayDay());
            prt.xpBonus += c.bonusXp + s.bonusXp;
            ProgGameAccess::levelToast(*this, c);
            ProgGameAccess::levelToast(*this, s);
        } else if (me && (newmodes::isNewMode(pvpm.mode) || p6::isPhase6Mode(pvpm.mode))) {
            const int funParam = pvpm.mode == PVP_SKYFALL ? 2 : pvpm.mode == PVP_PROP ? 3 :
                                 pvpm.mode == PVP_DERBY ? 4 : pvpm.mode == PVP_LOOT ? 5 :
                                 pvpm.mode == PVP_BLACKBOX ? 7 : pvpm.mode == PVP_CONVOY ? 8 : 6;
            AwardResult c;
            if (pvpm.mode == PVP_SKYFALL) c = noteChallenge(g_prof, CH_RINGOUTS, 0, me->objective, todayDay());
            else if (pvpm.mode == PVP_LOOT) c = noteChallenge(g_prof, CH_LOOT_BANKED, 0, me->objective, todayDay());
            else if (pvpm.mode == PVP_EVOLVE) c = noteChallenge(g_prof, CH_EVOLVE_FORMS, 0, me->evolutionStage, todayDay());
            else if (pvpm.mode == PVP_PROP) c = noteChallenge(g_prof, CH_PROP_SURVIVE, 0, me->team == 0 && me->alive ? 1 : 0, todayDay());
            else if (pvpm.mode == PVP_DERBY) c = noteChallenge(g_prof, CH_DERBY_WRECKS, 0, pvpm.teamScore[me->team == 1 ? 1 : 0], todayDay());
            else if (pvpm.mode == PVP_BLACKBOX) c = noteChallenge(g_prof, CH_BLACKBOX_HOLD, 0, me->objective, todayDay());
            else if (pvpm.mode == PVP_CONVOY) c = noteChallenge(g_prof, CH_CONVOY_TRUCK, 0, me->objective, todayDay());
            prt.xpBonus += c.bonusXp;
            ProgGameAccess::levelToast(*this, c);
            if (won) {
                const AwardResult w = noteChallenge(g_prof, CH_FUN_WIN, funParam, 1, todayDay());
                prt.xpBonus += w.bonusXp;
                ProgGameAccess::levelToast(*this, w);
            }
        } else if (me && pvpm.mode == PVP_EVOLUTION) {
            const AwardResult e = noteChallenge(g_prof, CH_EVOLUTION, 0, me->evolutionStage, todayDay());
            prt.xpBonus += e.bonusXp;
            ProgGameAccess::levelToast(*this, e);
            if (won) {
                const AwardResult w = noteChallenge(g_prof, CH_FUN_WIN, 1, 1, todayDay());
                prt.xpBonus += w.bonusXp;
                ProgGameAccess::levelToast(*this, w);
            }
        }
        g_profDirty = true;
    }
    if (!pvpm.active || !pvpm.over) prt.matchAwarded = false;
    prt.identT -= dt;
    if (prt.identT <= 0) {
        prt.identT = 1.0f;
        net.setLocalIdent(g_prof.level(), g_prof.title, g_prof.emblem, g_prof.charm);
    }
    prt.saveT += dt;
    if (g_profDirty && (prt.saveT > 20.0f || state != ST_PLAY)) { prt.saveT = 0; profileSave(); }
}

// ---------------------------------------------------------------------------------------------------- killcam (host side)
void Game::progHostKillcam(float dt) {
    if (!net.active() || !net.isHost() || !pvpm.active || gameMode == MODE_ZOMBIE) return;
    KcSample k;
    k.t = prt.clock;
    if (state == ST_PLAY) {
        k.x = player.pos.x; k.y = player.pos.y; k.z = player.pos.z; k.yaw = player.yaw; k.pitch = player.pitch;
        prt.rings[pvpLocalId()].push(k);
    }
    for (auto& p : net.players()) {
        if (p.local || !p.alive) continue;
        k.x = p.x; k.y = p.y; k.z = p.z; k.yaw = p.yaw; k.pitch = p.pitch;
        prt.rings[p.id].push(k);
    }
}
void Game::progKillcamOnKill(int killer, int victim) {
    if (!net.active() || !net.isHost() || !pvpm.active || gameMode == MODE_ZOMBIE) return;
    if (killer < 0 || killer == victim) return;
    auto it = prt.rings.find(killer);
    if (it == prt.rings.end()) return;
    std::vector<KcSample> s = it->second.extract(prt.clock, KC_DURATION);
    if (s.size() < 4) return;
    if (victim == pvpLocalId()) { prt.kcPending = s; prt.kcKiller = killer; prt.kcRecvT = prt.clock; }
    else net.sendToPlayer(victim, kcEncode(killer, victim, s));
}

// ---------------------------------------------------------------------------------------------------- dead: killcam, spectate, free cam
void Game::progDeadUpdate(float dt) {
    if(huntOn()){huntSpectate(dt);return;}
    prt.camOn = false;
    // The deployment editor shares the same spectator background in solo and LAN.
    prt.deadT += dt;
    const int me = pvpLocalId();
    const bool pvp = pvpm.active && gameMode != MODE_ZOMBIE;
    // ---- killcam (PvP only, never in zombie mode)
    if (pvp && !prt.kcOffered && prt.deadT < 3.0f && !prt.kcPending.empty() && prt.clock - prt.kcRecvT < 8.0f) {
        prt.kc.start(prt.kcPending);
        prt.kcPending.clear();
        prt.kcOffered = true;
        prt.kcKillerName = ProgGameAccess::nameOfPlayer(*this, prt.kcKiller);
    }
    if (prt.kc.active) {
        if (pressed[VK_SPACE] || pressed[VK_RETURN] || pressed[VK_ESCAPE]) prt.kc.skip();
        else prt.kc.advance(dt);
        KcSample s;
        if (prt.kc.active && prt.kc.pose(s)) {
            prt.camOn = true; prt.camX = s.x; prt.camY = s.y + 1.6f; prt.camZ = s.z; prt.camYaw = s.yaw; prt.camPitch = s.pitch;
            return;
        }
    }
    // ---- spectate
    std::vector<SpecPlayer> all;
    for (auto& p : net.players()) {
        if (p.local) continue;
        SpecPlayer sp; sp.id = p.id; sp.team = p.team; sp.alive = p.alive;
        all.push_back(sp);
    }
    int mode = net.coop() ? SPM_COOP : ((pvpm.active && !pvpm.teamMode()) ? SPM_FFA : SPM_TEAM);
    std::vector<int> targets = specTargets(mode, me, net.myTeam(), all);
    bool over = pvpm.active && pvpm.over;
    if (pressed['Q']) { prt.spec.target = specCycle(targets, prt.spec.target, -1); prt.spec.free = false; }
    if (pressed['E']) { prt.spec.target = specCycle(targets, prt.spec.target, +1); prt.spec.free = false; }
    if (pressed['C']) specToggleFree(prt.spec, mode, over, targets);
    specUpdate(prt.spec, mode, over, targets);
    if (!prt.freeInit) {
        prt.freeInit = true;
        prt.freeX = player.pos.x; prt.freeY = player.pos.y + 1.7f; prt.freeZ = player.pos.z; prt.freeYaw = player.yaw; prt.freePitch = -0.1f;
    }
    if (prt.spec.free || prt.spec.target < 0) {
        // keyboard free cam (the mouse is released while dead): WASD fly, arrows look, SHIFT fast
        float turn = 1.6f * dt;
        if (keys[VK_LEFT]) prt.freeYaw += turn;
        if (keys[VK_RIGHT]) prt.freeYaw -= turn;
        if (keys[VK_UP]) prt.freePitch += turn;
        if (keys[VK_DOWN]) prt.freePitch -= turn;
        prt.freePitch = clampf(prt.freePitch, -1.4f, 1.4f);
        float cp = std::cos(prt.freePitch);
        Vec3 f(-std::sin(prt.freeYaw) * cp, std::sin(prt.freePitch), -std::cos(prt.freeYaw) * cp);
        Vec3 r(std::cos(prt.freeYaw), 0, -std::sin(prt.freeYaw));
        float sp = (keys[VK_SHIFT] ? 16.0f : 7.0f) * dt;
        Vec3 mv(0, 0, 0);
        if (keys[g_set.key[ACT_FORWARD]]) mv += f;
        if (keys[g_set.key[ACT_BACK]]) mv -= f;
        if (keys[g_set.key[ACT_RIGHT]]) mv += r;
        if (keys[g_set.key[ACT_LEFT]]) mv -= r;
        prt.freeX += mv.x * sp; prt.freeY += mv.y * sp; prt.freeZ += mv.z * sp;
        prt.camOn = true; prt.camX = prt.freeX; prt.camY = prt.freeY; prt.camZ = prt.freeZ; prt.camYaw = prt.freeYaw; prt.camPitch = prt.freePitch;
        return;
    }
    for (auto& p : net.players()) {
        if (p.id != prt.spec.target) continue;
        Vec3 eye(p.rx, p.ry + 1.6f, p.rz);
        float pitch = clampf(p.pitch, -0.6f, 0.6f);
        float cp = std::cos(pitch);
        Vec3 f(-std::sin(p.rYaw) * cp, std::sin(pitch), -std::cos(p.rYaw) * cp);
        float d = 2.6f;
        Vec3 cam = eye - f * d + Vec3(0, 0.35f, 0);
        while (d > 0.3f && !lineOfSight(eye, cam)) { d -= 0.4f; cam = eye - f * d + Vec3(0, 0.35f, 0); }   // pull the chase camera in front of walls
        prt.camOn = true; prt.camX = cam.x; prt.camY = cam.y; prt.camZ = cam.z; prt.camYaw = p.rYaw; prt.camPitch = pitch * 0.8f;
        return;
    }
}

// ---------------------------------------------------------------------------------------------------- HUD (zones from hud_layout.h)
void Game::progOverlayDraw() {
    const HudLayout HL = hudLayout((float)width, (float)height);
    const float ui = HL.ui;
    if (state == ST_DEAD && prt.camOn) {
        const HudRect& BN = HL[HE_BANNER];
        const HudRect& HP = HL[HE_HELP];
        const HudRect& PR = HL[HE_PROMPT];
        std::string title, sub, help;
        if (prt.kc.active) {
            title = "KILLCAM";
            sub = prt.kcKillerName;
            help = padAvailable()?"A  SKIP":"SPACE  SKIP";
        } else {
            title = prt.spec.free || prt.spec.target < 0 ? "FREE CAMERA" : "SPECTATING";
            sub = (prt.spec.free || prt.spec.target < 0) ? std::string("WASD FLY   ARROWS LOOK   SHIFT FAST") : ProgGameAccess::nameOfPlayer(*this, prt.spec.target);
            help = "Q / E  CYCLE PLAYER     C  FREE CAMERA / FOLLOW";
        }
        hud.rect(BN.x, BN.y, BN.w, 62 * ui, Vec4(0.02f, 0.03f, 0.03f, 0.55f));
        hud.rect(BN.x, BN.y, BN.w, 2.5f * ui, Vec4(0.95f, 0.62f, 0.24f, 0.9f));
        hud.centered(fontBig, BN.cx(), BN.y + 4 * ui, 0.45f * ui, Vec4(0.96f, 0.94f, 0.88f, 1), title);
        float sc = hudFit(0.5f * ui, fontSmall.measure(sub, 0.5f * ui), BN.w - 16 * ui);
        hud.centered(fontSmall, BN.cx(), BN.y + 38 * ui, sc, Vec4(0.95f, 0.62f, 0.24f, 1), sub);
        float hs = hudFit(0.40f * ui, fontSmall.measure(help, 0.40f * ui), HP.w - 16 * ui);
        hud.rect(HP.cx() - fontSmall.measure(help, hs) * 0.5f - 8 * ui, HP.y, fontSmall.measure(help, hs) + 16 * ui, HP.h, Vec4(0.02f, 0.03f, 0.03f, 0.55f));
        hud.centered(fontSmall, HP.cx(), HP.y + 2 * ui, hs, Vec4(0.86f, 0.90f, 0.88f, 1), help);
        if (!prt.kc.active && player.deathTimer > RESPAWN_WAIT && !(pvpOn() && !pvpm.over)) {
            float a = 0.55f + 0.45f * std::sin(gameTime * 4.0f);
            hud.centered(fontSmall, PR.cx(), PR.y, 0.5f * ui, Vec4(0.98f, 0.78f, 0.32f, a), deathPrompt());
        }
    }
}
