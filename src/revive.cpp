// C15 co-op revive: the local player's side (hold F near a downed teammate) + the network layer. Data model + tick: revive.h.
// Net: the host owns every slot (Game::revive[id], id = net player id). It marks a player downed when they die while a teammate is still
// alive, ticks the bleed-out / hold progress, and broadcasts "VR" lines (see revive.h). Clients only mirror them and report their F hold ("VH").
#include "game.h"

int Game::reviveNearIdx() const {
    if(gameMode==MODE_EXTRACTION) {
        int best=-1;float distance=2.2f;
        for(int id=1;id<32;id++){const auto& s=exLife.slots[id];if(!s.present||s.status!=XL_DOWN||id==extractionLocalId())continue;
            float d=length(s.pos-player.pos);if(d<distance&&const_cast<Game*>(this)->lineOfSight(player.pos+Vec3(0,.6f,0),s.pos+Vec3(0,.4f,0))){best=id;distance=d;}}
        return best;
    }
    const Game& g = *this;
    int nearIdx = -1;
    float best = REVIVE_RANGE * REVIVE_RANGE;
    const int me = g.net.active() ? g.net.myId() : -1;
    for (int i = 0; i < REVIVE_SLOTS; i++) {
        if (!g.revive[i].downed || i == me) continue;
        float dx = g.revivePos[i].x - g.player.pos.x, dz = g.revivePos[i].z - g.player.pos.z, dy = g.revivePos[i].y - g.player.pos.y;
        float d2 = dx * dx + dz * dz;
        if (d2 <= best && std::fabs(dy) < 1.2f) { best = d2; nearIdx = i; }
    }
    return nearIdx;
}

void Game::updateRevive(float dt) {
    if(gameMode==MODE_EXTRACTION){if(reviveNearIdx()>=0)pressed['F']=false;return;}
    const bool netOn = net.active();
    const bool canRevive = state == ST_PLAY && player.health > 0.0f && !wpnMenuOpen && !gunshipOperator(gunshipLocalId())&&!antiAirHandsBusy();
    int nearIdx = reviveNearIdx();
    if (nearIdx >= 0 && canRevive) pressed['F'] = false;          // F revives instead of toggling the flashlight while a teammate is down in reach
    const bool holdingNow = canRevive && nearIdx >= 0 && keys['F'];
    if (netOn) {
        ReviveNet& R = reviveNet;
        if (net.isHost()) { R.localHold = holdingNow ? nearIdx : -1; return; }     // reviveNetHost (netHandleEvents) ticks everything
        R.holdSendT -= dt;                                                          // client: report the hold, the host decides
        int tgt = holdingNow ? nearIdx : -1;
        if (tgt != R.lastHoldTarget || (tgt >= 0 && R.holdSendT <= 0.0f)) {
            if (tgt >= 0) net.sendReviveHold(tgt, true);
            else if (R.lastHoldTarget >= 0) net.sendReviveHold(R.lastHoldTarget, false);
            R.lastHoldTarget = tgt;
            R.holdSendT = 0.1f;
        }
        return;
    }
    for (int i = 0; i < REVIVE_SLOTS; i++) {
        if (!revive[i].downed) continue;
        bool holding = canRevive && i == nearIdx && keys['F'];
        int ev = reviveTick(revive[i], dt, holding, -1);
        if (ev == REV_REVIVED) logLine("revive: teammate %d revived (+%.0f hp)", i, REVIVE_HEALTH);
        else if (ev == REV_BLED_OUT) logLine("revive: teammate %d bled out", i);
    }
}

bool Game::reviveBlocksRespawn() const {
    if(gameMode==MODE_EXTRACTION)return true;
    if (!net.active() || !net.coop()) return false;
    int me = net.myId();
    return me >= 0 && me < REVIVE_SLOTS && revive[me].downed && revive[me].bleed > REVIVE_BLEED - REVIVE_RESPAWN_LOCK;   // respawn unlocks 3 s after going down
}

void Game::reviveLocalRevived(const Vec3& at) {
    if(gameMode==MODE_EXTRACTION)return;
    WeaponState kept[WEAPON_COUNT];for(int i=0;i<WEAPON_COUNT;i++)kept[i]=weapons[i];int keptGrenades=grenades;
    respawnPlayer();
    if(gameMode==MODE_EXTRACTION) {for(int i=0;i<WEAPON_COUNT;i++){weapons[i]=kept[i];weapons[i].reloading=false;}grenades=keptGrenades;}
    player.pos = at;
    player.health = REVIVE_HEALTH;
    player.vel = Vec3(0, 0, 0);
    logLine("revive: you were revived (+%.0f hp)", REVIVE_HEALTH);
}

ReviveWire Game::reviveWireOf(int i, bool revived) const {
    const Game& g = *this;
    ReviveWire w;
    w.id = i; w.rev = g.reviveNet.rev[i]; w.downed = g.revive[i].downed ? 1 : 0; w.revived = revived ? 1 : 0;
    w.bleedDs = (int)(std::max(0.0f, g.revive[i].bleed) * 10.0f + 0.5f);
    w.progPct = (int)(clampf(g.revive[i].progress, 0.0f, 1.0f) * 100.0f + 0.5f);
    w.reviver = g.revive[i].reviver;
    w.x = g.revivePos[i].x; w.y = g.revivePos[i].y; w.z = g.revivePos[i].z;
    return w;
}

void Game::reviveNetHost(float dt) {
    if(gameMode==MODE_EXTRACTION){net.evReviveHold.clear();return;}
    if (!net.active() || !net.isHost()) return;
    ReviveNet& R = reviveNet;
    const int me = net.myId();
    struct P { int id; bool alive; Vec3 pos; };
    std::vector<P> ps;
    ps.push_back({me, state != ST_DEAD && player.health > 0.0f, player.pos});
    for (auto& np : net.players()) if (!np.local) ps.push_back({np.id, np.alive, Vec3(np.x, np.y, np.z)});
    bool changed[REVIVE_SLOTS] = {false}, revivedNow[REVIVE_SLOTS] = {false};
    auto othersAlive = [&](int id) { int n = 0; for (auto& p : ps) if (p.id != id && p.alive) n++; return n; };

    // 1. a death with a living teammate becomes "downed"; coming back alive (respawn / revive) ends it
    for (auto& p : ps) {
        if (p.id < 0 || p.id >= REVIVE_SLOTS) continue;
        if (!p.alive) {
            if (!R.died[p.id]) {
                R.died[p.id] = true;
                if (reviveEnabled && net.coop() && othersAlive(p.id) > 0 && !revive[p.id].downed) {
                    reviveDown(revive[p.id]); revivePos[p.id] = p.pos; R.revivedFlag[p.id] = false; R.rev[p.id]++; changed[p.id] = true;
                    logLine("revive: player %d is down (bleeds out in %.0f s)", p.id, REVIVE_BLEED);
                }
            }
        } else if (R.died[p.id]) {
            R.died[p.id] = false;
            if (revive[p.id].downed) { reviveClear(revive[p.id]); R.rev[p.id]++; changed[p.id] = true; R.clearT[p.id] = 3.0f; }
        }
    }
    // 2. hold reports from clients
    for (auto& h : net.evReviveHold) {
        if (h.target < 0 || h.target >= REVIVE_SLOTS) continue;
        if (h.on && !gunshipOperator(h.player)&&!antiAirOperator(h.player)) { R.holdBy[h.target] = h.player; R.holdT[h.target] = 0.45f; }
        else if (R.holdBy[h.target] == h.player) R.holdT[h.target] = 0.0f;
    }
    net.evReviveHold.clear();
    // 3. tick
    const bool localCan = state == ST_PLAY && player.health > 0.0f && !gunshipOperator(gunshipLocalId())&&!antiAirHandsBusy();
    for (int i = 0; i < REVIVE_SLOTS; i++) {
        if (!revive[i].downed) continue;
        bool holding = false; int by = -1;
        if (localCan && R.localHold == i && i != me) { holding = true; by = me; }
        else if (R.holdT[i] > 0.0f) {
            NetPlayer* np = net.findById(R.holdBy[i]);
            float dx = np ? np->x - revivePos[i].x : 99.0f, dz = np ? np->z - revivePos[i].z : 99.0f;
            if (np && np->alive && !gunshipOperator(np->id)&&!antiAirOperator(np->id) && R.holdBy[i] != i && std::sqrt(dx * dx + dz * dz) <= REVIVE_RANGE + 0.7f && std::fabs(np->y - revivePos[i].y) < 1.5f) { holding = true; by = R.holdBy[i]; }
        }
        R.holdT[i] = std::max(0.0f, R.holdT[i] - dt);
        int ev = reviveTick(revive[i], dt, holding, by);
        if (ev == REV_REVIVED) { if(gameMode==MODE_ZOMBIE||gameMode==MODE_SURVIVAL)runProgress.waveRescues++; R.revivedFlag[i] = true; R.rev[i]++; changed[i] = revivedNow[i] = true; R.clearT[i] = 3.0f; R.died[i] = true; logLine("revive: player %d revived by %d", i, by); }
        else if (ev == REV_BLED_OUT) { R.revivedFlag[i] = false; R.rev[i]++; changed[i] = true; R.clearT[i] = 3.0f; logLine("revive: player %d bled out", i); }
    }
    if (me >= 0 && me < REVIVE_SLOTS && revivedNow[me]) reviveLocalRevived(revivePos[me]);
    // 4. broadcast: reliable on change and for every downed slot when somebody joins, unreliable 5 Hz refresh (also of just-cleared slots)
    R.sendT -= dt;
    const bool refresh = R.sendT <= 0.0f;
    if (refresh) R.sendT = 0.2f;
    const bool burst = net.peersJoinedCount() != R.joined;
    R.joined = net.peersJoinedCount();
    for (int i = 0; i < REVIVE_SLOTS; i++) {
        bool live = revive[i].downed || R.clearT[i] > 0.0f;
        if (changed[i] || (burst && revive[i].downed)) net.sendRevive(reviveEncode(reviveWireOf(i, R.revivedFlag[i] && !revive[i].downed)), true);
        else if (refresh && live) net.sendRevive(reviveEncode(reviveWireOf(i, R.revivedFlag[i] && !revive[i].downed)), false);
        if (!revive[i].downed) R.clearT[i] = std::max(0.0f, R.clearT[i] - dt);
    }
}

void Game::reviveNetClient() {
    if(gameMode==MODE_EXTRACTION){net.evRevive.clear();return;}
    if (!net.active() || net.isHost()) return;
    ReviveNet& R = reviveNet;
    for (auto& l : net.evRevive) {
        ReviveWire w;
        if (!reviveDecode(l.c_str(), w)) continue;
        if (w.rev - R.seen[w.id] < 0) continue;                   // an older datagram than what we already applied
        R.seen[w.id] = w.rev;
        ReviveState& s = revive[w.id];
        s.downed = w.downed != 0; s.bleed = w.bleedDs / 10.0f; s.progress = w.progPct / 100.0f; s.reviver = w.reviver;
        revivePos[w.id] = Vec3(w.x, w.y, w.z);
        if (!s.downed) reviveClear(s);
        if (w.revived && !w.downed && w.id == net.myId() && R.handled[w.id] < w.rev) {
            R.handled[w.id] = w.rev;
            if (state == ST_DEAD) reviveLocalRevived(revivePos[w.id]);
        }
    }
    net.evRevive.clear();
}

void Game::reviveDrawPrompt(float W, float promptY, float ui) {
    if(gameMode==MODE_EXTRACTION)return;
    if (!net.active()) return;
    char b[96];
    const int me = net.myId();
    if (me >= 0 && me < REVIVE_SLOTS && revive[me].downed && state == ST_DEAD) {
        if (revive[me].progress > 0.0f) snprintf(b, sizeof b, "BEING REVIVED %d%%", (int)(revive[me].progress * 100.0f));
        else snprintf(b, sizeof b, "DOWNED - BLEEDING OUT %ds", (int)std::ceil(std::max(0.0f, revive[me].bleed)));
        hud.centered(fontSmall, W * 0.5f, promptY, 0.5f * ui, Vec4(1.0f, 0.45f, 0.35f, 1.0f), b);
        return;
    }
    if (state != ST_PLAY) return;
    int i = reviveNearIdx();
    for (int k = 0; k < REVIVE_SLOTS; k++) if (k != me && k != i && revive[k].downed) {
        NetPlayer* mate = const_cast<Net&>(net).findById(k);
        hudw::Waypoint w;
        w.pos = revivePos[k] + Vec3(0, 1.2f, 0); w.icon = ICON_HEALTH; w.color = uitheme::RED;
        w.label = (mate ? mate->name : std::string("TEAMMATE")) + " DOWN";
        if (revive[k].progress > 0) w.ring = revive[k].progress;
        hudWaypoint(sceneFrame.vp, w);
    }
    if (i < 0) return;
    NetPlayer* np = const_cast<Net&>(net).findById(i);
    snprintf(b, sizeof b, "REVIVE %s", np ? np->name.c_str() : "TEAMMATE");
    hudPrompt({"F", b, uitheme::GREEN, revive[i].progress, promptY});
    (void)ui;
}
