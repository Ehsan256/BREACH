// Game glue for the extra PvP modes (modes.h): input, host-authoritative replication, damage, HUD, world markers, perk multipliers.
// Host/solo: tick (PvpMatch::tick -> ModeState), apply sentry hits, broadcast "PM" state + reliable "PE" events.
// Client: sends "MI U <0|1>" (hold E) and "MI Z <type> x y z yaw" (streak key Z); mirrors PM / PE lines.
#include "game.h"
#include "pvp.h"
#include "hud_layout.h"
#include <cmath>
#include <cstdio>
#include <cstring>

static Vec4 teamC(int t) { return pvpTeamColor(t); }

float Game::modesReloadMul() const { return gameMode!=MODE_EXTRACTION && pvpm.active ? 1.0f / perkReloadScale(perk) : 1.0f; }
float Game::modesSprintMul() const { return pvpm.active ? perkSprintScale(perk) : 1.0f; }
float Game::modesRegenMul() const { return pvpm.active ? perkRegenScale(perk) : 1.0f; }
float Game::modesStepMul() const { return pvpm.active ? perkStepScale(perk) : 1.0f; }

void Game::modesScavenge() {
    if(gameMode==MODE_EXTRACTION)return;
    float f = perkScavengeAmmo(perk);
    if (!pvpm.active || f <= 0) return;
    WeaponState& w = weapons[curWeapon];
    w.reserve = std::min(upgMaxReserve(curWeapon), w.reserve + std::max(1, (int)(WEAPONS[curWeapon].magSize * f)));
}

static int firstReady(const PvpMatch& m, int id) {
    for (auto& p : m.ms.pls) if (p.id == id && !p.ready.empty()) return p.ready.front();
    return 0;
}

void Game::modesOnEvent(const ModeEvent& e) {
    if(gameMode==MODE_EXTRACTION)return;
    int me = pvpLocalId();
    const Vec3 gold(0.95f, 0.85f, 0.35f), white(0.9f, 0.9f, 0.9f);
    auto nameOf = [&](int id) { const PvpPlayer* p = pvpm.find(id); return p ? p->name : std::string("PLAYER"); };
    switch (e.type) {
        case ModeEvent::PLANT: addFeed(std::string("BOMB PLANTED AT ") + (char)('A' + e.a), gold); audio.play(SND_UI_CLICK, 0.6f); break;
        case ModeEvent::DEFUSE: addFeed("BOMB DEFUSED", gold); break;
        case ModeEvent::EXPLODE: addFeed("BOMB DETONATED", Vec3(1.0f, 0.4f, 0.2f)); break;
        case ModeEvent::ROUND_END: {
            const char* why[] = { "", "BOMB DETONATED", "BOMB DEFUSED", "ELIMINATION", "TIME EXPIRED" };
            addFeed(std::string(pvpTeamName(e.a)) + " WIN THE ROUND - " + why[clampInt(e.b, 0, 4)], gold);
            break;
        }
        case ModeEvent::ROUND_START:
            addFeed(std::string("ROUND ") + std::to_string(e.a + 1) + (e.b == (net.active() ? net.myTeam() : 0) ? " - ATTACK" : " - DEFEND"), white);
            if (state == ST_PLAY && pvpm.mode == PVP_SND) { player.health = 100; pvpApplyLocalSpawn(); }
            break;
        case ModeEvent::SWAP: addFeed("SIDES SWAPPED", gold); break;
        case ModeEvent::TAG_CONFIRM: addFeed(e.a == me ? "KILL CONFIRMED" : nameOf(e.a) + " CONFIRMED A KILL", gold); break;
        case ModeEvent::TAG_DENY: addFeed(e.a == me ? "KILL DENIED" : nameOf(e.a) + " DENIED A TAG", white); break;
        case ModeEvent::STREAK_EARNED: if (e.a == me) addFeed(std::string(STREAK_NAMES[clampInt(e.b, 0, STK_COUNT - 1)]) + " READY - PRESS Z", gold); break;
        case ModeEvent::STREAK_USED: addFeed(nameOf(e.a) + " CALLED IN " + STREAK_NAMES[clampInt(e.b, 0, STK_COUNT - 1)], white); break;
        case ModeEvent::CRATE_CLAIMED:
            if (e.b == me) {
                addFeed(std::string("CARE PACKAGE: ") + CRATE_NAMES[clampInt(e.a, 0, CR_COUNT - 1)], gold);
                if (e.a == CR_HEALTH) player.health = 100;
                else if (e.a == CR_AMMO) for (int i = 0; i < WEAPON_COUNT; i++) weapons[i].reserve = std::min(upgMaxReserve(i), weapons[i].reserve + WEAPONS[i].startReserve / 2);
            }
            break;
        case ModeEvent::SENTRY_DOWN: addFeed("SENTRY DOWN", white); break;
        case ModeEvent::HP_MOVE: addFeed(std::string("HARDPOINT MOVED TO ") + (char)('A' + e.b), gold); break;
        case ModeEvent::BOMB_DROP: addFeed("BOMB DROPPED", white); break;
        case ModeEvent::BOMB_PICKUP: addFeed(e.a == me ? "YOU HAVE THE BOMB" : "BOMB PICKED UP", white); break;
    }
}

void Game::modesHostHit(const ModeHit& h) {
    int me = pvpLocalId();
    if (h.victim == me) {
        if (state != ST_PLAY || !pvpm.canDamage(h.attacker, me)) return;
        pvpm.noteDamage(h.attacker, h.dmg);
        if (player.health - h.dmg <= 0.0f) pvpHandleKill(h.attacker, me, false);
        damagePlayer(h.dmg, pvpm.find(h.attacker) ? pvpm.find(h.attacker)->pos : player.pos);
    } else if (net.isHost()) {
        net.hostInjectHit(h.attacker, h.victim, h.dmg);
    }
}

void Game::modesUpdate(float dt, bool authority) {
    if (!pvpm.active) return;
    ModeState& ms = pvpm.ms;
    int me = pvpLocalId();
    const PvpPlayer* lp = pvpm.find(me);
    bool alive = lp && lp->alive && state == ST_PLAY && !pvpm.over;
    bool useHeld = alive && keys['E'];
    bool zp = alive && pressed['Z'];
    float yaw = player.yaw;
    Vec3 fwd(-std::sin(yaw), 0, -std::cos(yaw));
    Vec3 dropPos = player.pos + fwd * 2.0f;
    if (authority) {
        ms.setUse(me, useHeld);
        if (zp) { int t = firstReady(pvpm, me); if (t) ms.useStreak(pvpm, me, t, dropPos, yaw); }
        for (auto& in : net.evModeIn) {
            if (in.line.rfind("MI U ", 0) == 0) ms.setUse(in.player, in.line.size() > 5 && in.line[5] == '1');
            else if (in.line.rfind("MI Z ", 0) == 0) {
                int t; float x, y, z, ya;
                if (sscanf(in.line.c_str(), "MI Z %d %f %f %f %f", &t, &x, &y, &z, &ya) == 5) {
                    const PvpPlayer* rp = pvpm.find(in.player);
                    Vec3 p(x, y, z);
                    if (rp && std::sqrt((p.x - rp->pos.x) * (p.x - rp->pos.x) + (p.z - rp->pos.z) * (p.z - rp->pos.z)) < 6.0f) ms.useStreak(pvpm, in.player, t, p, ya);
                }
            }
        }
        net.evModeIn.clear();
        for (auto& h : ms.hits) modesHostHit(h);
        ms.hits.clear();
        ms.rewards.clear();
        bool sent = !ms.events.empty();
        for (auto& e : ms.events) { modesOnEvent(e); if (net.active()) net.sendPvp(modeEncodeEvent(e), true); }
        ms.events.clear();
        modeSyncT -= dt;
        size_t np = net.active() ? net.players().size() : 0;
        bool joined = np != modePlayers;
        modePlayers = np;
        if (net.active() && (sent || joined || modeSyncT <= 0)) { net.sendPvp(modeEncode(pvpm), sent || joined); modeSyncT = 0.5f; }
    } else {
        if (useHeld != modeUseSent) { modeUseSent = useHeld; net.sendModeInput(std::string("MI U ") + (useHeld ? "1" : "0")); }
        if (zp) {
            int t = firstReady(pvpm, me);
            if (t) { char b[120]; snprintf(b, sizeof b, "MI Z %d %.2f %.2f %.2f %.3f", t, dropPos.x, dropPos.y, dropPos.z, yaw); net.sendModeInput(b); }
        }
    }
}

// ------------------------------------------------------------------------------------------------------------------ HUD
void Game::modesDrawHud() {
    if (!pvpm.active) return;
    const ModeState& ms = pvpm.ms;
    float W = (float)width, H = (float)height, cx = W * 0.5f, ui = hudUi(W, H);
    const HudLayout HL = hudLayout(W, H);
    int me = pvpLocalId();
    const PvpPlayer* lp = pvpm.find(me);
    int myTeam = lp ? lp->team : 0;
    Vec4 dim(0.75f, 0.78f, 0.75f, 0.95f), white(1, 1, 1, 1), gold(0.95f, 0.85f, 0.35f, 1);
    auto C = [&](float y, float s, const Vec4& c, const std::string& t) { hud.centered(fontSmall, cx, y, s * ui, c, t); };
    float oy = HL[HE_OBJECTIVE].y + 2.0f * ui;
    if (pvpm.mode == PVP_SND) {
        bool att = myTeam == ms.attackers;
        char b[96];
        if (ms.roundLive) snprintf(b, sizeof b, "ROUND %d   %s   %d:%02d", ms.round + 1, att ? "ATTACK" : "DEFEND", (int)(ms.planted ? ms.bombLeft : ms.roundLeft) / 60, (int)(ms.planted ? ms.bombLeft : ms.roundLeft) % 60);
        else snprintf(b, sizeof b, "ROUND %d COMPLETE   NEXT IN %d", ms.round, (int)std::ceil(std::max(0.0f, ms.interLeft)));
        C(oy, 0.5f, ms.planted ? Vec4(1.0f, 0.45f, 0.25f, 1) : white, b);
        std::string st;
        if (ms.planted) st = std::string("BOMB PLANTED AT ") + (char)('A' + std::max(0, ms.site)) + (att ? " - PROTECT IT" : " - DEFUSE (HOLD E)");
        else if (ms.carrier == me) st = "YOU HAVE THE BOMB - HOLD E AT A SITE TO PLANT";
        else if (att) st = ms.carrier >= 0 ? "PROTECT THE BOMB CARRIER" : "RECOVER THE BOMB";
        else st = "STOP THE PLANT AT A OR B";
        C(oy + 15.0f * ui, 0.4f, dim, st);
        float prog = ms.planter >= 0 ? ms.plantProg : (ms.defuser >= 0 ? ms.defuseProg : 0.0f);
        if (prog > 0) {
            float bw = 220.0f * ui, bx = cx - bw * 0.5f, by = HL[HE_PROMPT].y + 18.0f * ui;
            hud.rect(bx, by, bw, 8.0f * ui, Vec4(0, 0, 0, 0.6f));
            hud.rect(bx, by, bw * prog, 8.0f * ui, ms.planter >= 0 ? Vec4(1, 0.7f, 0.2f, 1) : Vec4(0.3f, 0.8f, 1, 1));
            C(by + 10.0f * ui, 0.4f, white, ms.planter >= 0 ? "PLANTING" : "DEFUSING");
        }
    } else if (pvpm.mode == PVP_KC) {
        C(oy, 0.45f, dim, "COLLECT ENEMY TAGS TO CONFIRM - GRAB YOURS TO DENY");
    } else if (pvpm.mode == PVP_HP) {
        std::vector<int> ord = modeHillOrder(*pvpm.rules);
        int zi = ord.empty() ? 0 : ord[ms.hpIndex % ord.size()];
        int nx = ord.empty() ? 0 : ord[(ms.hpIndex + 1) % ord.size()];
        char b[96];
        snprintf(b, sizeof b, "HILL %c   MOVES IN %d   NEXT %c", 'A' + zi, (int)std::ceil(std::max(0.0f, ms.hpLeft)), 'A' + nx);
        C(oy, 0.5f, ms.hpContested ? Vec4(1, 0.5f, 0.3f, 1) : white, b);
        C(oy + 15.0f * ui, 0.4f, ms.hpOwner >= 0 ? teamC(ms.hpOwner) : dim, ms.hpContested ? "CONTESTED" : (ms.hpOwner >= 0 ? std::string(pvpTeamName(ms.hpOwner)) + " HOLD THE HILL" : std::string("UNCLAIMED")));
    }
    // streak / perk column under the minimap (powerups zone)
    float px = HL[HE_POWERUPS].x, py = HL[HE_POWERUPS].y;
    float y = py;
    if (perk > 0) { hud.text(fontSmall, px, y, 0.4f * ui, dim, std::string("PERK  ") + PERK_NAMES[perk]); y += 14.0f * ui; }
    for (auto& p : ms.pls) {
        if (p.id != me) continue;
        for (size_t i = 0; i < p.ready.size(); i++) { hud.text(fontSmall, px, y, 0.45f * ui, i == 0 ? gold : dim, std::string(i == 0 ? "Z  " : "   ") + STREAK_NAMES[clampInt(p.ready[i], 0, STK_COUNT - 1)] + " READY"); y += 14.0f * ui; }
        int nxt = 0;
        for (int t = 1; t < STK_COUNT; t++) if (p.kills < STREAK_AT[t]) { nxt = t; break; }
        if (nxt) { hud.text(fontSmall, px, y, 0.38f * ui, dim, std::string("STREAK ") + std::to_string(p.kills) + "/" + std::to_string(STREAK_AT[nxt]) + " " + STREAK_NAMES[nxt]); y += 13.0f * ui; }
    }
    if (ms.teamSeesEnemies(pvpm, myTeam)) hud.text(fontSmall, px, y, 0.4f * ui, Vec4(0.4f, 0.9f, 1, 1), "UAV ONLINE " + std::to_string((int)std::ceil(ms.uavUntil[myTeam] - pvpm.t)));
}

void Game::modesMinimap(float mx, float my, float msz, float span, float padX, float padZ) {
    if (!pvpm.active) return;
    const ModeState& ms = pvpm.ms;
    auto M = [&](const Vec3& p) { return Vec2(mx + (p.x - bounds.minX) / span * msz + padX, my + (p.z - bounds.minZ) / span * msz + padZ); };
    int me = pvpLocalId();
    const PvpPlayer* lp = pvpm.find(me);
    int myTeam = lp ? lp->team : 0;
    bool uav = ms.teamSeesEnemies(pvpm, myTeam);
    for (auto& p : pvpm.pl) {
        if (!p.present || !p.alive || p.id == me) continue;
        bool enemy = pvpm.teamMode() ? p.team != myTeam : true;
        if (enemy && !uav) continue;
        if (!enemy && !pvpm.teamMode()) continue;
        Vec2 q = M(p.pos);
        Vec4 c = enemy ? Vec4(1, 0.25f, 0.2f, 1) : Vec4(0.3f, 0.7f, 1, 1);
        hud.rect(q.x - 2.5f, q.y - 2.5f, 5, 5, c);
    }
    for (auto& t : ms.tags) { Vec2 q = M(t.pos); hud.rect(q.x - 2.0f, q.y - 2.0f, 4, 4, t.team == myTeam ? Vec4(0.3f, 0.8f, 1, 1) : Vec4(1, 0.7f, 0.2f, 1)); }
    for (auto& c : ms.crates) { Vec2 q = M(c.pos); hud.rect(q.x - 2.5f, q.y - 2.5f, 5, 5, Vec4(0.4f, 1, 0.4f, 1)); }
    for (auto& s : ms.sentries) { Vec2 q = M(s.pos); hud.rect(q.x - 2.5f, q.y - 2.5f, 5, 5, s.team == myTeam ? Vec4(0.3f, 0.8f, 1, 1) : Vec4(1, 0.3f, 0.2f, 1)); }
    if (pvpm.mode == PVP_SND && pvpm.rules) {
        std::vector<Vec3> sites = modeBombSites(*pvpm.rules);
        for (size_t i = 0; i < sites.size(); i++) {
            Vec2 q = M(sites[i]);
            hud.rect(q.x - 5, q.y - 5, 10, 10, (ms.planted && ms.site == (int)i) ? Vec4(1, 0.4f, 0.1f, 0.9f) : Vec4(1, 0.85f, 0.3f, 0.6f));
            hud.text(fontSmall, q.x - 3, q.y - 6, 0.4f, Vec4(0, 0, 0, 1), std::string(1, (char)('A' + i)));
        }
    }
    if (pvpm.mode == PVP_HP && pvpm.rules) {
        std::vector<int> ord = modeHillOrder(*pvpm.rules);
        if (!ord.empty()) {
            Vec2 q = M(pvpm.rules->points[ord[ms.hpIndex % ord.size()]].pos);
            hud.rect(q.x - 6, q.y - 6, 12, 12, ms.hpOwner >= 0 ? Vec4(teamC(ms.hpOwner).x, teamC(ms.hpOwner).y, teamC(ms.hpOwner).z, 0.8f) : Vec4(1, 1, 1, 0.6f));
        }
    }
}

// ------------------------------------------------------------------------------------------------------------------ world markers
void Game::modesDrawWorld() {
    if (!pvpm.active) return;
    const ModeState& ms = pvpm.ms;
    int me = pvpLocalId();
    const PvpPlayer* lp = pvpm.find(me);
    int myTeam = lp ? lp->team : 0;
    sceneShader.set1i("uUseTex", 0);
    auto box = [&](const Vec3& c, const Vec3& s, const Vec3& col) {
        sceneShader.setMat4("uModel", Mat4::translation(c) * Mat4::scaling(s));
        sceneShader.set3f("uBaseColor", col);
        cubeMesh.draw();
    };
    float bob = std::sin(pvpm.t * 3.0f) * 0.08f;
    for (auto& t : ms.tags) box(t.pos + Vec3(0, 0.6f + bob, 0), Vec3(0.18f, 0.26f, 0.04f), t.team == myTeam ? Vec3(0.6f, 2.0f, 3.0f) : Vec3(3.0f, 1.8f, 0.5f));
    for (auto& c : ms.crates) {
        float fall = std::max(0.0f, c.landT - pvpm.t);
        box(c.pos + Vec3(0, 0.3f + fall * 12.0f, 0), Vec3(0.7f, 0.6f, 0.7f), Vec3(0.25f, 0.35f, 0.18f));
        box(c.pos + Vec3(0, 0.62f + fall * 12.0f, 0), Vec3(0.74f, 0.06f, 0.74f), Vec3(0.2f, 2.5f, 0.2f));
    }
    for (auto& s : ms.sentries) {
        Vec3 col = s.team == myTeam ? Vec3(0.2f, 0.45f, 0.7f) : Vec3(0.7f, 0.2f, 0.15f);
        box(s.pos + Vec3(0, 0.25f, 0), Vec3(0.5f, 0.5f, 0.5f), col);
        Vec3 d(std::cos(s.yaw), 0, std::sin(s.yaw));
        box(s.pos + Vec3(0, 0.75f, 0) + d * 0.35f, Vec3(0.12f, 0.12f, 0.7f) , Vec3(0.12f));
    }
    if (pvpm.mode == PVP_SND && (ms.planted || ms.carrier < 0) && ms.roundLive) {
        bool blink = !ms.planted || std::fmod(pvpm.t, std::max(0.2f, ms.bombLeft / 20.0f)) < 0.1f;
        box(ms.bombPos + Vec3(0, 0.12f, 0), Vec3(0.4f, 0.24f, 0.25f), blink ? Vec3(3.0f, 0.4f, 0.2f) : Vec3(0.3f, 0.1f, 0.1f));
    }
    if (pvpm.mode == PVP_HP && pvpm.rules) {
        std::vector<int> ord = modeHillOrder(*pvpm.rules);
        if (!ord.empty()) {
            const PvpPoint& z = pvpm.rules->points[ord[ms.hpIndex % ord.size()]];
            Vec3 col = ms.hpContested ? Vec3(3, 1.2f, 0.3f) : (ms.hpOwner >= 0 ? Vec3(teamC(ms.hpOwner).x, teamC(ms.hpOwner).y, teamC(ms.hpOwner).z) * 2.5f : Vec3(2, 2, 2));
            for (int i = 0; i < 4; i++) {   // four corner pillars + a ground ring of markers
                float a = i * 1.5708f + 0.785f;
                box(z.pos + Vec3(std::cos(a) * z.radius, 1.2f, std::sin(a) * z.radius), Vec3(0.12f, 2.4f, 0.12f), col);
            }
        }
    }
}
