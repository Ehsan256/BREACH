// Game glue for the extra PvP modes (modes.h): input, host-authoritative replication, damage, HUD, world markers, perk multipliers.
// Host/solo: tick (PvpMatch::tick -> ModeState), apply sentry hits, broadcast "PM" state + reliable "PE" events.
// Client: sends "MI U <0|1>" (hold E) and "MI Z <type> x y z yaw" (streak key, support_systems.cpp); mirrors PM / PE lines.
#include "game.h"
#include "armory_game.h"
#include "pvp.h"
#include "hud_layout.h"
#include "pvp_visibility.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

static Vec4 teamC(int t) { return pvpTeamColor(t); }

float Game::modesReloadMul() const {
    if(rocketArenaOn()) {
        const auto& reload=weapons[RIOT_WEAPON].rl;
        return reload.total>0?reload.total/RIOT_RELOAD_TIME:3.f;
    }
    if(huntOn())return 1.f;
    if(pvpEvolutionOn())return std::min(1.5f,evolutionChaosReloadMul()/pvpm.evolutionReloadScale(pvpLocalId()));
    return hasPerk(PERK_QUICK_RELOAD) ? 1.0f / perkReloadScale(PERK_QUICK_RELOAD) : 1.0f;
}
float Game::modesSprintMul() const { return hasPerk(PERK_FAST_SPRINT) ? perkSprintScale(PERK_FAST_SPRINT) : 1.0f; }
float Game::modesRegenMul() const { return hasPerk(PERK_REGEN) ? perkRegenScale(PERK_REGEN) : 1.0f; }
float Game::modesStepMul() const { return hasPerk(PERK_SILENT) ? perkStepScale(PERK_SILENT) : 1.0f; }

void Game::modesScavenge() {
    if(infectionOn()||gameMode==MODE_EXTRACTION||!hasPerk(PERK_SCAVENGER))return;
    const float f = perkScavengeAmmo(PERK_SCAVENGER);
    WeaponState& w = weapons[curWeapon];
    w.reserve = std::min(weaponMaxReserve(w, curWeapon), w.reserve + std::max(1, (int)(weaponMagSize(w, curWeapon) * f)));
}

void Game::modesOnEvent(const ModeEvent& e) {
    if(huntOn()||gameMode==MODE_EXTRACTION)return;
    int me = pvpLocalId();
    const Vec3 gold(0.95f, 0.85f, 0.35f), white(0.9f, 0.9f, 0.9f);
    auto nameOf = [&](int id) { const PvpPlayer* p = pvpm.find(id); return p ? p->name : std::string("PLAYER"); };
    switch (e.type) {
        case ModeEvent::PLANT: addFeed(std::string("BOMB PLANTED AT ") + (char)('A' + e.a), gold); audio.play(SND_UI_CLICK, 0.6f); break;
        case ModeEvent::DEFUSE: addFeed("BOMB DEFUSED", gold); break;
        case ModeEvent::EXPLODE: addFeed("BOMB DETONATED", Vec3(1.0f, 0.4f, 0.2f)); break;
        case ModeEvent::ROUND_END: {
            const char* why[] = { "", "BOMB DETONATED", "BOMB DEFUSED", "ELIMINATION", "TIME EXPIRED" };
            addFeed(std::string(pvpTeamName(e.a,pvpm.mode)) + " WIN THE ROUND - " + why[clampInt(e.b, 0, 4)], gold);
            break;
        }
        case ModeEvent::ROUND_START:
            addFeed(std::string("ROUND ") + std::to_string(e.a + 1) + (e.b == (net.active() ? net.myTeam() : 0) ? " - ATTACK" : " - DEFEND"), white);
            if (state == ST_PLAY && pvpm.mode == PVP_SND) pvpApplyLocalSpawn();
            break;
        case ModeEvent::SWAP: addFeed("SIDES SWAPPED", gold); break;
        case ModeEvent::TAG_CONFIRM: addFeed(e.a == me ? "KILL CONFIRMED" : nameOf(e.a) + " CONFIRMED A KILL", gold); break;
        case ModeEvent::TAG_DENY: addFeed(e.a == me ? "KILL DENIED" : nameOf(e.a) + " DENIED A TAG", white); break;
        case ModeEvent::STREAK_EARNED: if (e.a == me) addFeed(std::string(STREAK_NAMES[clampInt(e.b, 0, STK_COUNT - 1)]) + " READY - PRESS " + keyName(g_set.key[ACT_STREAK]), gold); break;
        case ModeEvent::STREAK_USED: addFeed(nameOf(e.a) + " CALLED IN " + STREAK_NAMES[clampInt(e.b, 0, STK_COUNT - 1)], white); break;
        case ModeEvent::CRATE_CLAIMED:
            if(e.a==CR_HEALTH&&(!net.active()||net.isHost())) {
                if(auto* recipient=pvpm.find(e.b))if(recipient->alive&&recipient->health>0){recipient->health=pvpMaxHealth(e.b);pvpSyncVitals(e.b);}
            }
            if (e.b == me) {
                addFeed(std::string("CARE PACKAGE: ") + CRATE_NAMES[clampInt(e.a, 0, CR_COUNT - 1)], gold);
                if (e.a == CR_AMMO) for (int i = 0; i < WEAPON_COUNT; i++) weapons[i].reserve = std::min(weaponMaxReserve(weapons[i], i), weapons[i].reserve + WEAPONS[i].startReserve / 2);
            }
            break;
        case ModeEvent::SENTRY_DOWN: addFeed("SENTRY DOWN", white); break;
        case ModeEvent::HP_MOVE: addFeed(std::string("HARDPOINT MOVED TO ") + (char)('A' + e.b), gold); break;
        case ModeEvent::BOMB_DROP: addFeed("BOMB DROPPED", white); break;
        case ModeEvent::BOMB_PICKUP: addFeed(e.a == me ? "YOU HAVE THE BOMB" : "BOMB PICKED UP", white); break;
    }
}

void Game::modesHostHit(const ModeHit& h) {
    pvpDamage(h.attacker,h.victim,h.dmg,false,pvpm.find(h.attacker)?pvpm.find(h.attacker)->pos:player.pos);
}

void Game::modesUpdate(float dt, bool authority) {
    if(christmasOn()){net.evModeIn.clear();return;}
    if (huntOn()||!pvpm.active) return;
    ModeState& ms = pvpm.ms;
    int me = pvpLocalId();
    const PvpPlayer* lp = pvpm.find(me);
    bool alive = lp && lp->alive && state == ST_PLAY && !pvpm.over;
    bool useHeld = alive && keys['E'];
    // Tracker: remember where living enemies have walked for a few seconds.
    for (auto& print : trackerPrints) print.second -= dt;
    trackerPrints.erase(std::remove_if(trackerPrints.begin(), trackerPrints.end(), [](const std::pair<Vec3,float>& p) { return p.second <= 0; }), trackerPrints.end());
    if (alive && hasPerk(PERK_TRACKER) && (trackerT -= dt) <= 0) {
        trackerT = .35f;
        for (const auto& c : pvpRadarContacts(pvpm, net.players(), me, lp->team, net.active(), net.ffa()))
            if (!c.friendly && trackerPrints.size() < 160 && length2(c.pos - player.pos) < 35.f * 35.f) trackerPrints.push_back({c.pos, 4.f});
    }
    if (authority) {
        ms.setUse(me, useHeld);
        for (auto& in : net.evModeIn) {
            if (in.line.rfind("MI U ", 0) == 0) ms.setUse(in.player, in.line.size() > 5 && in.line[5] == '1');
            else if (in.line.rfind("MI K ", 0) == 0) knifeNetReceive(in.line.c_str(), in.player);   // a client threw a blade: show it to everyone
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
    }
}

// ------------------------------------------------------------------------------------------------------------------ HUD
void Game::modesDrawHud() {
    if (huntOn()||rocketArenaOn()||!pvpm.active) return;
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
        C(oy + 15.0f * ui, 0.4f, ms.hpOwner >= 0 ? teamC(ms.hpOwner) : dim, ms.hpContested ? "CONTESTED" : (ms.hpOwner >= 0 ? std::string(pvpTeamName(ms.hpOwner,pvpm.mode)) + " HOLD THE HILL" : std::string("UNCLAIMED")));
    }
    supportDrawHud();
}

// Perks, the three scorestreaks with their score, and radar state, in the column under the minimap.
void Game::supportDrawHud() {
    if (huntOn() || rocketArenaOn() || openKit()) return;
    const float W = (float)width, H = (float)height, ui = hudUi(W, H);
    const HudLayout HL = hudLayout(W, H);
    const Vec4 dim(0.75f, 0.78f, 0.75f, 0.95f), gold(0.95f, 0.85f, 0.35f, 1);
    const float px = HL[HE_POWERUPS].x;
    float y = HL[HE_POWERUPS].y;
    auto line = [&](float scale, const Vec4& color, const std::string& text) { hud.text(fontSmall, px, y, scale * ui, color, text); y += 14.0f * ui; };
    std::string perks;
    for (int p = 1; p < PERK_COUNT; p++) if (hasPerk(p)) perks += (perks.empty() ? "" : " / ") + std::string(PERK_NAMES[p]);
    if (!perks.empty()) line(0.34f, dim, perks);
    std::vector<int> ready = streakReady();
    const std::string key = keyName(g_set.key[ACT_STREAK]);
    for (size_t i = 0; i < ready.size(); i++) line(0.45f, i == 0 ? gold : dim, (i == 0 ? key + "  " : std::string("   ")) + STREAK_NAMES[clampInt(ready[i], 0, STK_COUNT - 1)] + " READY");
    for (int s : streakChoices()) {
        int have = 0, need = 0;
        if (std::find(ready.begin(), ready.end(), s) == ready.end() && streakProgress(s, have, need))
            line(0.38f, dim, std::string(STREAK_NAMES[s]) + "  " + std::to_string(have) + "/" + std::to_string(need));
    }
    if (!pvpOn()) return;
    const PvpPlayer* lp = pvpm.find(pvpLocalId());
    const int team = lp ? lp->team : 0;
    if (pvpm.ms.teamSeesEnemies(pvpm, team)) line(0.4f, Vec4(0.4f, 0.9f, 1, 1), "UAV ONLINE " + std::to_string((int)std::ceil(pvpm.ms.uavUntil[team] - pvpm.t)));
    if (pvpm.teamMode() && pvpm.ms.teamJammed(pvpm, team)) line(0.4f, Vec4(1, 0.45f, 0.3f, 1), "RADAR JAMMED");
}

void Game::modesMinimap(float mx, float my, float msz, float span, float padX, float padZ) {
    if (!pvpHudEnabled(pvpm.active,net.active(),net.coop(),gameMode==MODE_EXTRACTION)) return;
    const ModeState& ms = pvpm.ms;
    const float ui=hudUi((float)width,(float)height);
    PvpMapTransform map{mx,my,msz,span,bounds.minX,bounds.minZ,padX,padZ};
    auto M = [&](const Vec3& p) { return map.project(p,true,10*ui); };
    int me = pvpLocalId();
    const PvpPlayer* lp = pvpm.find(me);
    int myTeam = lp ? lp->team : net.active()?net.myTeam():0;
    const Vec4 ally(.28f,.78f,1,1),hostile(1,.24f,.20f,1),gold(1,.80f,.30f,1),ink(.015f,.025f,.03f,.96f);
    auto sideColor=[&](int team){return team<0?Vec4(.78f,.84f,.82f,1):team==myTeam?ally:hostile;};
    auto diamond=[&](Vec2 q,float radius,const Vec4& color,float thickness=1.5f) {
        float r=radius*ui;
        hud.line(q.x-r,q.y,q.x,q.y-r,thickness*ui,color);hud.line(q.x,q.y-r,q.x+r,q.y,thickness*ui,color);
        hud.line(q.x+r,q.y,q.x,q.y+r,thickness*ui,color);hud.line(q.x,q.y+r,q.x-r,q.y,thickness*ui,color);
    };
    auto elevation=[&](Vec2 q,float y,const Vec4& color) {
        int level=pvpMapElevation(y,player.pos.y);if(!level)return;
        float cy=q.y-level*8*ui;
        hud.line(q.x-2.5f*ui,cy+level*1.5f*ui,q.x,cy-level*1.5f*ui,1.3f*ui,color);
        hud.line(q.x,cy-level*1.5f*ui,q.x+2.5f*ui,cy+level*1.5f*ui,1.3f*ui,color);
    };
    auto objective=[&](const Vec3& at,char letter,const Vec4& color,bool active) {
        Vec2 q=M(at);hud.rect(q.x-6*ui,q.y-6*ui,12*ui,12*ui,ink);diamond(q,7,color,active?2.f:1.2f);
        hud.centered(fontSmall,q.x,q.y-5*ui,.33f*ui,color,std::string(1,letter));elevation(q,at.y,color);
    };
    if(pvpm.active) {
        for(const auto& t:ms.tags){Vec2 q=M(t.pos);diamond(q,3,t.team==myTeam?ally:gold);}
        for(const auto& c:ms.crates){Vec2 q=M(c.pos);hud.rect(q.x-4*ui,q.y-1.5f*ui,8*ui,3*ui,{.4f,1,.4f,1});hud.rect(q.x-1.5f*ui,q.y-4*ui,3*ui,8*ui,{.4f,1,.4f,1});}
        for(const auto& s:ms.sentries){Vec2 q=M(s.pos);diamond(q,4,sideColor(s.team));hud.rect(q.x-1*ui,q.y-2*ui,2*ui,4*ui,sideColor(s.team));}
    }
    if (pvpm.active && pvpm.mode == PVP_DOM && pvpm.rules) {
        for(size_t i=0;i<pvpm.rules->points.size();i++) {
            const auto& point=pvpm.rules->points[i];const PvpPointState* state=i<pvpm.pts.size()?&pvpm.pts[i]:nullptr;
            bool contested=state&&state->present[0]&&state->present[1];Vec4 color=contested?gold:sideColor(state?state->owner:-1);
            objective(point.pos,point.name,color,state&&state->owner==myTeam);
            if(state&&std::fabs(state->progress)>.01f) {Vec2 q=M(point.pos);hud.rect(q.x-6*ui,q.y+8*ui,12*ui*clampf(std::fabs(state->progress),0,1),1.5f*ui,color);}
        }
    }
    if (pvpm.active && pvpm.mode == PVP_SND && pvpm.rules) {
        std::vector<Vec3> sites = modeBombSites(*pvpm.rules);
        for (size_t i = 0; i < sites.size(); i++) {
            bool planted=ms.planted&&ms.site==(int)i;
            objective(sites[i],char('A'+i),planted?hostile:gold,planted);
        }
        if(ms.roundLive&&!ms.planted&&ms.carrier<0){Vec2 q=M(ms.bombPos);hud.rect(q.x-3*ui,q.y-3*ui,6*ui,6*ui,gold);diamond(q,5,gold);}
    }
    if (pvpm.active && pvpm.mode == PVP_HP && pvpm.rules) {
        std::vector<int> ord = modeHillOrder(*pvpm.rules);
        if (!ord.empty()) {
            int active=ord[ms.hpIndex%ord.size()],next=ord[(ms.hpIndex+1)%ord.size()];
            objective(pvpm.rules->points[active].pos,pvpm.rules->points[active].name,ms.hpContested?gold:sideColor(ms.hpOwner),true);
            if(ms.hpLeft<=10&&next!=active){Vec2 q=M(pvpm.rules->points[next].pos);diamond(q,6,{.75f,.8f,.75f,.55f});}
        }
    }
    // Ordinary radar supplies area awareness. Scans, brief leader bounties,
    // and every living Katana finalist supply exact contacts. Raw contacts
    // also serve world boxes and must not be quantized at their source.
    auto contacts=pvpRadarContacts(pvpm,net.players(),me,myTeam,net.active(),net.ffa());
    // Ghost keeps an enemy off the minimap; a counter-UAV takes every enemy off it.
    const bool jammed=pvpm.active&&pvpm.teamMode()&&ms.teamJammed(pvpm,myTeam);
    contacts.erase(std::remove_if(contacts.begin(),contacts.end(),[&](const PvpRadarContact& c){
        const auto* s=ms.find(c.id);return !c.friendly&&(jammed||(s&&perkIn(s->perks,PERK_GHOST)));}),contacts.end());
    const bool droneScan=pvpDroneScanning();
    std::vector<int> revealed;
    if(droneScan)for(const auto& contact:contacts)if(!contact.friendly&&pvpDroneCanReveal(contact.id))revealed.push_back(contact.id);
    if(pvpm.active&&pvpm.teamMode()&&ms.teamSeesEnemies(pvpm,myTeam))for(const auto& contact:contacts)if(!contact.friendly)revealed.push_back(contact.id);   // UAV
    const int bounty=pvpEvolutionOn()&&pvpm.evolutionPulseActive()?pvpm.evolutionLeader():-1;
    if(bounty>0&&bounty!=me)revealed.push_back(bounty);
    for(const auto& p:pvpm.pl)if(p.id!=me&&pvpEvolutionKatanaMarked(pvpm,p))revealed.push_back(p.id);
    const auto intel=pvpRadarIntel(contacts,player.pos,revealed);
    const float pulse=.5f+.5f*std::sin((pvpm.active?pvpm.t:gameTime)*4.f);
    for(const auto& region:intel.regions) {
        const float half=PVP_RADAR_REGION_METRES*.5f;
        Vec2 a=map.project(region-Vec3(half,0,half),false),b=map.project(region+Vec3(half,0,half),false);
        a.x=clampf(a.x,mx+ui,mx+msz-ui);a.y=clampf(a.y,my+ui,my+msz-ui);
        b.x=clampf(b.x,mx+ui,mx+msz-ui);b.y=clampf(b.y,my+ui,my+msz-ui);
        if(b.x-a.x<ui||b.y-a.y<ui)continue;
        // Fill the whole uncertain region, with no precise central dot or
        // per-target pulse. Several enemies in one cell produce one patch.
        const Vec4 haze(1,.24f,.20f,.10f+.035f*pulse),rim(1,.24f,.20f,.20f+.05f*pulse);
        hud.rect(a.x,a.y,b.x-a.x,b.y-a.y,haze);
        hud.line(a.x,a.y,b.x,a.y,ui,rim);hud.line(a.x,b.y,b.x,b.y,ui,rim);
        hud.line(a.x,a.y,a.x,b.y,ui,rim);hud.line(b.x,a.y,b.x,b.y,ui,rim);
    }
    if(intel.nearby) {
        const Vec2 center=M(player.pos);
        const float radius=11*ui;
        const Vec4 warning(1,.24f,.20f,.60f+.28f*pulse);
        // One bearing-free ring conveys only that an enemy is close, not its
        // distance, floor, direction or the number of approaching players.
        for(int i=0;i<32;i++) {
            float aa=2*PI*i/32,bb=2*PI*(i+1)/32;
            Vec2 a(center.x+std::cos(aa)*radius,center.y+std::sin(aa)*radius);
            Vec2 b(center.x+std::cos(bb)*radius,center.y+std::sin(bb)*radius);
            a.x=clampf(a.x,mx+1.5f*ui,mx+msz-1.5f*ui);a.y=clampf(a.y,my+1.5f*ui,my+msz-1.5f*ui);
            b.x=clampf(b.x,mx+1.5f*ui,mx+msz-1.5f*ui);b.y=clampf(b.y,my+1.5f*ui,my+msz-1.5f*ui);
            hud.line(a.x,a.y,b.x,b.y,1.8f*ui,warning);
        }
    }
    if(droneScan) {
        const float phase=std::fmod(std::max(0.f,pvpm.t)*.65f,1.f),alpha=(1-phase)*.42f;
        // A bounded square wave reads as a tactical scan without escaping its map.
        const float radius=(msz*.5f-3*ui)*phase,cx=mx+msz*.5f,cy=my+msz*.5f;
        const Vec4 scan(.35f,.94f,1,alpha);
        hud.line(cx-radius,cy-radius,cx+radius,cy-radius,ui,scan);hud.line(cx-radius,cy+radius,cx+radius,cy+radius,ui,scan);
        hud.line(cx-radius,cy-radius,cx-radius,cy+radius,ui,scan);hud.line(cx+radius,cy-radius,cx+radius,cy+radius,ui,scan);
    }
    for(const auto& contact:intel.exact) {
        Vec2 q=M(contact.pos);Vec4 color=contact.friendly?ally:hostile;
        const auto* target=pvpm.find(contact.id);
        const bool katana=target&&pvpEvolutionKatanaMarked(pvpm,*target);
        if(katana) {
            color={1,.08f,.055f,1};
            const float beat=.5f+.5f*std::sin(gameTime*10.f+contact.id*.7f);
            diamond(q,8.f+beat*2.f,{1,.08f,.055f,.65f+.35f*beat},1.9f);
            hud.centered(fontSmall,q.x,q.y-19*ui,.25f*ui,color,"KATANA");
        } else if(contact.id==bounty) {
            color=gold;
            const float beat=.5f+.5f*std::sin(pvpm.t*9.f);
            diamond(q,8.f+beat*2.f,{1,.72f,.2f,.6f+.3f*beat},1.7f);
            hud.centered(fontSmall,q.x,q.y-19*ui,.25f*ui,gold,"BOUNTY");
        }
        if(!katana&&droneScan&&!contact.friendly&&pvpDroneCanReveal(contact.id)) {
            const float pulse=.5f+.5f*std::sin(pvpm.t*12+contact.id);
            diamond(q,6.5f+pulse*1.5f,{.35f,.94f,1,.55f+.4f*pulse},1.6f);
            const float tick=7*ui;
            hud.line(q.x-tick,q.y,q.x-4.5f*ui,q.y,ui,{.35f,.94f,1,1});
            hud.line(q.x+4.5f*ui,q.y,q.x+tick,q.y,ui,{.35f,.94f,1,1});
        }
        hud.rect(q.x-4.5f*ui,q.y-4.5f*ui,9*ui,9*ui,ink);
        if(contact.friendly&&contact.heading) {
            Vec2 f=pvpMapForward(contact.yaw),r(-f.y,f.x);
            hud.line(q.x+f.x*5*ui,q.y+f.y*5*ui,q.x-f.x*3*ui+r.x*3*ui,q.y-f.y*3*ui+r.y*3*ui,1.7f*ui,color);
            hud.line(q.x+f.x*5*ui,q.y+f.y*5*ui,q.x-f.x*3*ui-r.x*3*ui,q.y-f.y*3*ui-r.y*3*ui,1.7f*ui,color);
        } else {diamond(q,3.5f,color,1.7f);hud.rect(q.x-1.2f*ui,q.y-1.2f*ui,2.4f*ui,2.4f*ui,color);}
        if(!contact.friendly&&contact.heading&&droneScan) {
            Vec2 f=pvpMapForward(contact.yaw);hud.line(q.x+f.x*3.5f*ui,q.y+f.y*3.5f*ui,q.x+f.x*7*ui,q.y+f.y*7*ui,1.5f*ui,color);
        }
        elevation(q,contact.pos.y,color);
    }
}

// ------------------------------------------------------------------------------------------------------------------ world markers
void Game::modesDrawWorld() {
    if(christmasOn()){net.evModeIn.clear();return;}
    if (huntOn()||!pvpm.active) return;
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
    for (const auto& sentry : ms.sentries) sentryDraw(sentry,pvpm.t);
    if (hasPerk(PERK_TRACKER)) for (const auto& print : trackerPrints)
        box(print.first + Vec3(0, 0.03f, 0), Vec3(0.16f, 0.02f, 0.16f), Vec3(2.6f, 0.9f, 0.2f) * (print.second / 4.0f));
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
