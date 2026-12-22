// Game glue for the in-match settings modal: bot roster management, match rule overrides and the quick match actions.
// Everything here runs on the single-player / offline PvP simulation; LAN matches keep the host-owned rules (see msSettingsEditable).
#include "game.h"
#include "mapdef.h"
#include "level_rocket_riot.h"
#include "host_config.h"
#include <algorithm>
#include <cmath>

using namespace matchset;

namespace {
bool fixedMapMode(int mode) { return mode == PVP_HUNT || mode == PVP_PROP || mode == PVP_JUGGERNAUT || pvpFixedArenaMode(mode); }
void applyRuleOverrides(PvpRules& r, const Config& s, int mode) {
    if (s.roundSeconds > 0) {
        if (mode == PVP_SND) r.sndRound = (float)s.roundSeconds;
        else if (!fixedMapMode(mode) && mode != PVP_EVOLUTION && r.timeLimit[mode] > 0) r.timeLimit[mode] = (float)s.roundSeconds;
    }
    if (s.freezeSeconds >= 0 && mode == PVP_SND) r.sndFreeze = (float)s.freezeSeconds;
}
}

void Game::msNotice(const std::string& text, bool good) { msUi.notice = text; msUi.noticeGood = good; msUi.noticeT = 4.0f; msUi.flash = .35f; }

bool Game::msSettingsEditable(std::string* why) const {
    if (net.active()&&!net.isHost()) { if (why) *why = "ONLY THE HOST CAN CHANGE MATCH RULES"; return false; }
    return true;
}
bool Game::msBotsAvailable(std::string* why) const {
    if (net.active()&&!net.isHost()) { if (why) *why = "ONLY THE HOST CAN MANAGE BOTS"; return false; }
    if(gameMode==MODE_ZOMBIE)return true;
    if (!pvpOn()) { if (why) *why = "THIS MODE HAS NO TEAM BOTS - ITS ENEMIES COME FROM THE WAVE DIRECTOR"; return false; }
    if (deathRaceOn() && !derbyOn()) { if (why) *why = "DEATH RACE REQUIRES HUMAN CREWS"; return false; }
    if (infectionOn()) { if (why) *why = "INFECTION REQUIRES HUMAN PLAYERS"; return false; }
    if (huntOn() && !propPanicOn()) { if (why) *why = "HUNT IS A HUMAN-ONLY MODE"; return false; }
    if (!pvpm.rules) return false;
    return true;
}
int Game::msHumanCount() const { return net.active()?std::max(1,net.peerCount()):1; }
int Game::msBotCount() const {
    int n = 0;
    for (const auto& b : botRoster) if (gameMode==MODE_ZOMBIE||pvpm.find(b.id)) ++n;
    return n;
}
bool Game::msRoundBased() const { return false; }   // the only round-based mode (Search & Destroy) was removed in Phase 1
bool Game::msHasTimeLimit() const {
    const auto* r=pvpOn()?pvpm.rules:gameMode==MODE_DEATHMATCH?pvpRulesForMap(mapIndex):nullptr;
    if(!r)return false;
    const int m=pvpOn()?pvpm.mode:pvpSel;
    return !fixedMapMode(m)&&m!=PVP_EVOLUTION&&r->timeLimit[m]>0;
}

const PvpRules* Game::msRulesFor(const PvpRules& base, int mode) {
    if (matchApplied.roundSeconds <= 0 && matchApplied.freezeSeconds < 0) return &base;
    matchRules = base;
    applyRuleOverrides(matchRules, matchApplied, mode);
    return &matchRules;
}

void Game::msScopeReset() {
    matchApplied = matchDraft = Config();
    // Host-config toggles start from the host's persisted preference (registry defaults
    // are ON); a LAN client's copy is overwritten by the host's LCFG sync on join.
    hostcfg::applyPrefs(g_set.hostTogglePrefs, matchApplied);
    matchDraft = matchApplied;
    botRoster.clear(); botRosterCustom = false;
    p5 = P5Local();   // grapple/evolve cooldowns + POTM state never carry between matches
    p7 = P7Local();   // photo/emote/editor state + cooldowns never carry between matches
    msUi = MatchUi();
    msPendingLocalRespawn = false;
}

// ---------------------------------------------------------------------------------------------------------------- bots
int Game::msAddBot(int teamPick, int skill, std::string* why) {
    auto refuse = [&](const char* text) { if (why) *why = text; return -1; };
    std::string reason;
    if (!msBotsAvailable(&reason)) return refuse(reason.c_str());
    if(gameMode==MODE_ZOMBIE) {
        if(msBotCount()>=botCap(matchApplied.maxPlayers,msHumanCount()))return refuse("PLAYER LIMIT REACHED - RAISE MAXIMUM PLAYERS");
        const int id=nextBotId(botRoster);if(id<0)return refuse("NO FREE BOT SLOT");
        BotSlot slot;slot.id=id;slot.team=0;slot.skill=clampSkill(skill);botRoster.push_back(slot);botRosterCustom=true;
        zombieCompanionSpawn(slot);addFeed("ALLY "+std::to_string(id-19)+" JOINED THE SQUAD",{.45f,1,.65f});return id;
    }
    if (pvpm.over) return refuse("THE MATCH IS OVER");
    if (msBotCount() >= botCap(matchApplied.maxPlayers, msHumanCount())) return refuse("PLAYER LIMIT REACHED - RAISE MAXIMUM PLAYERS IN THE MATCH TAB");
    // Only live roster slots count as used ids, so a removed bot's id and netId are free again.
    std::vector<BotSlot> live;
    for (const auto& b : botRoster) if (pvpm.find(b.id)) live.push_back(b);
    botRoster = live;
    const int id = nextBotId(botRoster);
    if (id < 0) return refuse("NO FREE BOT SLOT");
    if(christmasOn()&&christmas.started){
        if(!christmas.admit(id,0,true))return refuse("NO FREE CHRISTMAS SLOT");
        botRoster.push_back({id,0,clampSkill(skill)});
        botRosterCustom=true;pvpBotCount=(int)botRoster.size();
        christmasReconcile();christmasRt.send=0;
        addFeed("BOT "+std::to_string(id-BOT_ID_BASE+1)+" JOINED THE COOKIES",Vec3(.55f,.9f,.6f));
        return id;
    }
    int n[2] = { 0, 0 };
    for (const auto& p : pvpm.pl) if (p.present) n[p.team ? 1 : 0]++;
    BotSlot slot; slot.id = id; slot.skill = clampSkill(skill);
    slot.team = pvpm.teamMode() ? pickTeam(teamPick, n[0], n[1], matchApplied.autoBalance, botRng) : 0;
    pvpm.addPlayer(id, slot.team, "BOT " + std::to_string(id - BOT_ID_BASE + 1));
    spawnPvpBot(slot);
    if (!pvpm.find(id)) return refuse("NO SAFE SPAWN POINT AVAILABLE");
    botRoster.push_back(slot);
    botRosterCustom = true; pvpBotCount = (int)botRoster.size();
    addFeed(pvpm.find(id)->name + " JOINED " + (pvpm.teamMode() ? pvpTeamName(slot.team, pvpm.mode) : "THE MATCH"), Vec3(.55f, .9f, .6f));
    if (pvpm.teamMode() && matchApplied.autoBalance) msBalanceBots();
    return id;
}

bool Game::msRemoveBot(int id) {
    if (!msBotsAvailable()) return false;
    if(gameMode==MODE_ZOMBIE) {
        auto slot=std::find_if(botRoster.begin(),botRoster.end(),[&](const BotSlot& b){return b.id==id;});
        if(slot==botRoster.end())return false;
        if(net.isHost())for(const auto& actor:enemies)if(actor.coopBotId==id)net.sendBotDead(actor.netId);
        enemies.erase(std::remove_if(enemies.begin(),enemies.end(),[&](const Enemy& e){return e.coopBotId==id;}),enemies.end());
        botRoster.erase(slot);botRosterCustom=true;return true;
    }
    auto* bot = pvpm.find(id);
    auto it = std::find_if(botRoster.begin(), botRoster.end(), [&](const BotSlot& b) { return b.id == id; });
    if (!bot || it == botRoster.end()) return false;
    const std::string name = bot->name;
    if(christmasOn()){christmas.disconnect(id);christmasRt.send=0;}
    auto& ms = pvpm.ms;
    // A leaving bot must not keep a bomb or an objective hostage.
    if (ms.carrier == id) { ms.carrier = -1; ms.bombPos = bot->pos; }
    if (ms.planter == id) { ms.planter = -1; ms.plantProg = 0; }
    if (ms.defuser == id) { ms.defuser = -1; ms.defuseProg = 0; }
    ms.setUse(id, false);
    pvpm.removePlayer(id);
    if(net.isHost())for(const auto& enemy:enemies)if(enemy.pvpBotId==id)net.sendBotDead(enemy.netId);
    enemies.erase(std::remove_if(enemies.begin(), enemies.end(), [&](const Enemy& e) { return e.pvpBotId == id; }), enemies.end());
    pvpBotWeapons.erase(id);
    botRoster.erase(it);
    botRosterCustom = true; pvpBotCount = (int)botRoster.size();
    addFeed(name + " REMOVED", Vec3(.95f, .62f, .24f));
    if (pvpm.teamMode() && matchApplied.autoBalance) msBalanceBots();
    return true;
}

int Game::msRemoveAllBots() {
    if (!msBotsAvailable()) return 0;
    std::vector<int> ids;
    for (const auto& b : botRoster) ids.push_back(b.id);
    const bool balance = matchApplied.autoBalance;
    matchApplied.autoBalance = false;   // do not shuffle bots we are about to remove
    int removed = 0;
    for (int id : ids) if (msRemoveBot(id)) ++removed;
    matchApplied.autoBalance = balance;
    return removed;
}

int Game::msReserveHumanSlots() {
    if(!net.isHost()||!msBotsAvailable())return 0;
    const int cap=botCap(matchApplied.maxPlayers,msHumanCount());
    const bool balance=matchApplied.autoBalance;matchApplied.autoBalance=false;
    int removed=0;
    while(msBotCount()>cap) {
        int newest=-1;for(const auto& slot:botRoster)if(gameMode==MODE_ZOMBIE||pvpm.find(slot.id))newest=std::max(newest,slot.id);
        if(newest<0||!msRemoveBot(newest))break;
        ++removed;
    }
    matchApplied.autoBalance=balance;
    if(removed&&balance)msBalanceBots();
    return removed;
}

bool Game::msSetBotTeam(int id, int team) {
    if (!msBotsAvailable() || !pvpm.teamMode()) return false;
    auto* bot = pvpm.find(id);
    auto it = std::find_if(botRoster.begin(), botRoster.end(), [&](const BotSlot& b) { return b.id == id; });
    if (!bot || it == botRoster.end()) return false;
    team = team ? 1 : 0;
    if (bot->team == team) return true;
    auto& ms = pvpm.ms;
    if (ms.carrier == id) { ms.carrier = -1; ms.bombPos = bot->pos; }
    if (ms.planter == id) { ms.planter = -1; ms.plantProg = 0; }
    if (ms.defuser == id) { ms.defuser = -1; ms.defuseProg = 0; }
    pvpm.castleRelease(id);
    bot->team = team; it->team = team;
    botRosterCustom = true;
    for (auto& e : enemies) if (e.pvpBotId == id && worldWarOn()) {
        const int idx = id - BOT_ID_BASE;
        e.worldWarFaction = team; e.operatorWeapon = worldWarWeapon(team, idx % WW2_SLOTS);
        auto& w = pvpBotWeapons[id]; w = WeaponState(); w.mag = WEAPONS[e.operatorWeapon].magSize; w.reserve = 1000;
    }
    // A living bot restarts its life at the new team's spawn (updatePvpBots notices the new life and moves the body).
    if (bot->alive && !pvpm.over) pvpm.spawnNow(id, [this](const Vec3& a, const Vec3& b) { return lineOfSight(a, b); });
    return true;
}

int Game::msBalanceBots() {
    if (!msBotsAvailable() || !pvpm.teamMode()) return 0;
    int moved = 0;
    for (int guard = 0; guard < PLAYERS_MAX; guard++) {
        int n[2] = { 0, 0 };
        for (const auto& p : pvpm.pl) if (p.present) n[p.team ? 1 : 0]++;
        const int donor = balanceDonor(n[0], n[1]);
        if (donor < 0) break;
        int pick = -1; bool pickDead = false;
        for (const auto& b : botRoster) {                       // prefer a dead bot (no visible teleport), then the newest one
            const auto* p = pvpm.find(b.id);
            if (!p || (p->team ? 1 : 0) != donor) continue;
            const bool dead = !p->alive;
            if (pick < 0 || (dead && !pickDead) || (dead == pickDead && b.id > pick)) { pick = b.id; pickDead = dead; }
        }
        if (pick < 0) break;                                    // only humans left on the heavy side
        if (!msSetBotTeam(pick, 1 - donor)) break;
        ++moved;
    }
    if (moved) addFeed("TEAMS BALANCED (" + std::to_string(moved) + " BOT" + (moved > 1 ? "S" : "") + " MOVED)", Vec3(.45f, .82f, 1.f));
    return moved;
}

bool Game::msSwitchLocalTeam() {
    if (!pvpOn() || pvpm.over || huntOn() || infectionOn() || deathRaceOn() || !pvpm.teamMode() || !matchApplied.allowTeamSwitch || (pvpm.mode==PVP_SND&&pvpm.ms.roundLive)) return false;
    auto* me = pvpm.find(pvpLocalId());
    if (!me) return false;
    const int team = me->team ? 0 : 1;
    if(net.active()) {
        if(net.isHost())return msSwitchPlayerTeam(me->id,team);
        net.sendModeInput("MI TEAM "+std::to_string(pvpm.epoch)+" "+std::to_string(pvpAppliedLife)+" "+std::to_string(team));
        return true;
    }
    auto& ms = pvpm.ms;
    if (ms.carrier == me->id) { ms.carrier = -1; ms.bombPos = me->pos; }
    pvpm.castleRelease(me->id);
    me->team = team;
    net.setPreferredTeam(team);
    msPendingLocalRespawn = true;    // pvpUpdate re-spawns the player at the new side once the game resumes
    if (matchApplied.autoBalance) msBalanceBots();
    return true;
}

bool Game::msSwitchPlayerTeam(int id,int team) {
    if(!pvpOn()||!net.isHost()||pvpm.over||huntOn()||infectionOn()||deathRaceOn()||!pvpm.teamMode()||!matchApplied.allowTeamSwitch||team<0||team>1||
       (pvpm.mode==PVP_SND&&pvpm.ms.roundLive))return false;
    auto* p=pvpm.find(id);if(!p||!net.findById(id)||p->team==team)return false;
    auto& ms=pvpm.ms;
    if(ms.carrier==id){ms.carrier=-1;ms.bombPos=p->pos;}
    if(ms.planter==id){ms.planter=-1;ms.plantProg=0;}
    if(ms.defuser==id){ms.defuser=-1;ms.defuseProg=0;}
    ms.setUse(id,false);pvpm.castleRelease(id);p->team=team;net.applyPvpTeam(id,team);
    const bool spawn=p->alive&&pvpm.mode!=PVP_SND;
    PvpRespawn grant;if(spawn)grant=pvpm.spawnNow(id,[this](const Vec3& a,const Vec3& b){return lineOfSight(a,b);});
    // Publish the team with its life before the reliable spawn assignment. A
    // client adopts authoritative teams without accepting owner-side spoofing.
    auto snapshot=pvpm.snapshot();snapshot.map=mapIndex;snapshot.seq=++pvpSnapshotSeq;
    net.sendPvp(pvpEncodeState(snapshot),true);pvpSyncT=0;
    if(spawn&&grant.spawn.index>=0) {
        if(auto* peer=net.findById(id)){peer->pvpLife=p->life;peer->alive=true;peer->health=100;}
        if(id==pvpLocalId()){pvpSpawn=grant.spawn.spawn;pvpGrant=true;pvpGrantLife=p->life;respawnPlayer();}
        else {const auto line=pvpEncodeSpawn(id,grant.spawn.spawn,pvpm.rules->protectTime,pvpm.epoch,p->life);net.sendPvp(line,true);pvpQueueSpawnResend(id,p->life,line);}
        pvpSyncVitals(id);
    }
    if(matchApplied.autoBalance)msBalanceBots();
    addFeed(p->name+" SWITCHED TO "+pvpTeamName(team,pvpm.mode),{.95f,.7f,.3f});
    return true;
}

// ---------------------------------------------------------------------------------------------------------------- settings
void Game::msApplyDraft() {
    std::string why;
    if (!msSettingsEditable(&why)) { msNotice(why, false); return; }
    Config d = matchDraft; d.clamp();
    // Chaos is a pre-match choice. Applying another rule (or resetting the
    // draft) must never turn a live shared event on/off under clients' feet.
    if(state!=ST_MENU){d.evolutionDogs=matchApplied.evolutionDogs;d.evolutionChaos=matchApplied.evolutionChaos;d.evolutionGunsPerRotation=matchApplied.evolutionGunsPerRotation;d.mutatorsEnabled=matchApplied.mutatorsEnabled;d.mutatorMask=matchApplied.mutatorMask;}   // mutators lock after deploy
    if(net.active()){
        d.cheats=d.godMode=false;
        d.maxPlayers=std::max(d.maxPlayers,msHumanCount());
    }
    mutators::applyDerived(d, pvpOn() ? pvpm.mode : pvpSel);
    const Config old = matchApplied;
    if (d == old) { msNotice("NO CHANGES TO APPLY", false); return; }
    matchApplied = d; matchDraft = d;
    // Persist host-config choices as the host preference for the next match/session.
    hostcfg::capturePrefs(matchApplied, g_set.hostTogglePrefs); g_setDirty = true; settingsSave();
    if(gameMode==MODE_ZOMBIE)while(msBotCount()>botCap(d.maxPlayers,msHumanCount())&&!botRoster.empty())msRemoveBot(botRoster.back().id);
    if (pvpOn()) {
        pvpm.friendlyFire = (knockoutOn()||christmasOn()||infectionOn())?false:d.friendlyFire; pvpm.infiniteWarmup = d.infiniteWarmup;
        // Round / freeze overrides: rebuild the per-match rules copy and shift the running clock by the difference.
        const PvpRules* base = (pvpm.rules == &matchRules) ? pvpRulesForMap(mapIndex) : pvpm.rules;
        if (base && !huntOn() && (d.roundSeconds != old.roundSeconds || d.freezeSeconds != old.freezeSeconds)) {
            const int mode = pvpm.mode;
            const float before = mode == PVP_SND ? pvpm.rules->sndRound : pvpm.rules->timeLimit[mode];
            const PvpRules* use = msRulesFor(*base, mode);
            pvpm.rules = use;
            const float after = mode == PVP_SND ? use->sndRound : use->timeLimit[mode];
            if (mode == PVP_SND) { if (pvpm.ms.roundLive) pvpm.ms.roundLeft = std::max(5.f, pvpm.ms.roundLeft + (after - before)); }
            else if (!fixedMapMode(mode) && before > 0 && after > 0 && before != after) pvpm.timeLeft = std::max(1.f, pvpm.timeLeft + (after - before));
        }
        if (d.maxPlayers != old.maxPlayers) {
            while (msBotCount() > botCap(d.maxPlayers, msHumanCount()) && !botRoster.empty()) {
                // drop the newest bot first
                int newest = botRoster.front().id;
                for (const auto& b : botRoster) newest = std::max(newest, b.id);
                if (!msRemoveBot(newest)) break;
            }
        }
        if (d.autoBalance && !old.autoBalance && pvpm.teamMode()) msBalanceBots();
    }
    std::string changes;
    auto note = [&](const char* name) { if (!changes.empty()) changes += ", "; changes += name; };
    if (d.maxPlayers != old.maxPlayers) note("MAX PLAYERS");
    if (d.roundSeconds != old.roundSeconds) note("ROUND TIME");
    if (d.freezeSeconds != old.freezeSeconds) note("FREEZE TIME");
    if (d.friendlyFire != old.friendlyFire) note(d.friendlyFire ? "FRIENDLY FIRE ON" : "FRIENDLY FIRE OFF");
    if (d.infiniteAmmo != old.infiniteAmmo) note(d.infiniteAmmo ? "INFINITE AMMO ON" : "INFINITE AMMO OFF");
    if (d.stamina != old.stamina) note(d.stamina <= STAMINA_NONE ? "STAMINA OFF" : d.stamina >= STAMINA_INFINITE ? "INFINITE STAMINA" : ("STAMINA " + std::to_string(d.stamina) + "%").c_str());
    if(d.evolutionGunsPerRotation!=old.evolutionGunsPerRotation)note("EVOLUTION ROTATION SIZE");
    if(d.evolutionDogs!=old.evolutionDogs)note(d.evolutionDogs?"EVOLUTION TRACKER DOGS":"EVOLUTION RECON DRONES");
    if (d.evolutionChaos != old.evolutionChaos) note(d.evolutionChaos ? "ARENA CHAOS ON" : "ARENA CHAOS OFF");
    if(d.christmasStageSelection!=old.christmasStageSelection)note("CHRISTMAS STAGES ON RESTART");
    if(d.infectionRespawns!=old.infectionRespawns)note("ZOMBIE RESPAWNS NEXT ROUND");
    if(d.mutatorMask!=old.mutatorMask||d.mutatorsEnabled!=old.mutatorsEnabled)note(d.mutatorsEnabled&&d.mutatorMask?("MUTATORS: "+mutators::maskLabel(mutators::activeMask(d,pvpOn()?pvpm.mode:pvpSel))).c_str():"MUTATORS OFF");
    if(d.dropkick!=old.dropkick)note(d.dropkick<=DROPKICK_OFF?"DROPKICK OFF":d.dropkick>=DROPKICK_HEAVY?"DROPKICK HEAVY":"DROPKICK NORMAL");
    if(d.infectionRescue!=old.infectionRescue)note(d.infectionRescue?"RESCUE ENDING NEXT ROUND":"STANDARD ENDING NEXT ROUND");
    if (d.infiniteWarmup != old.infiniteWarmup) note(d.infiniteWarmup ? "INFINITE WARMUP ON" : "INFINITE WARMUP OFF");
    if (d.autoBalance != old.autoBalance) note(d.autoBalance ? "AUTO BALANCE ON" : "AUTO BALANCE OFF");
    if (d.allowTeamSwitch != old.allowTeamSwitch) note(d.allowTeamSwitch ? "TEAM SWITCH ALLOWED" : "TEAM SWITCH LOCKED");
    if (d.cheats != old.cheats) note(d.cheats ? "CHEATS ON" : "CHEATS OFF");
    if (d.godActive() != old.godActive()) note(d.godActive() ? "GOD MODE ON" : "GOD MODE OFF");
    if(net.isHost()) {
        if(!pvpOn())pvpBotCount=std::min(pvpBotCount,botCap(d.maxPlayers,msHumanCount()));
        net.setMaxPlayers(std::min(d.maxPlayers,NET_MAX_PLAYERS));
        net.configureSession(mapIndex,net.coop(),gameMode==MODE_EXTRACTION?2:gameMode==MODE_ZOMBIE?1:0,gameMode,pvpSel,difficulty,pvpBotCount,state!=ST_MENU,matchApplied);
    }
    msNotice("APPLIED: " + changes, true);
    addFeed("MATCH SETTINGS UPDATED", Vec3(.95f, .62f, .24f));
}
void Game::msResetDraft() {
    matchDraft = Config();
    if(state!=ST_MENU){matchDraft.evolutionDogs=matchApplied.evolutionDogs;matchDraft.evolutionChaos=matchApplied.evolutionChaos;matchDraft.evolutionGunsPerRotation=matchApplied.evolutionGunsPerRotation;matchDraft.mutatorsEnabled=matchApplied.mutatorsEnabled;matchDraft.mutatorMask=matchApplied.mutatorMask;}
    msNotice(matchDraft == matchApplied ? "ALREADY AT DEFAULTS" : "DEFAULTS LOADED - PRESS APPLY TO USE THEM", true);
}

// ---------------------------------------------------------------------------------------------------------------- actions
bool Game::msRestartMatch() {
    if (net.active()&&(!net.isHost()||!pvpOn()||matchChange.active())) return false;
    msUi.open = false;
    if (pvpOn()) {
        const int mode = pvpm.mode;
        if (!pvpLaunchRematch((int)mapIndex, mode, {})) { state = ST_PLAY; captureMouse(true); return false; }
        return true;
    }
    state = ST_PLAY;
    deploy();
    return true;
}

bool Game::msRestartRound() {
    if (!pvpOn()||!msRoundBased() || pvpm.over || (net.active()&&!net.isHost())) return false;
    auto& ms = pvpm.ms;
    // Same path as a finished round without a result: the intermission timer expires next tick, sndStartRound re-deals everybody.
    ms.roundLive = false; ms.interLeft = 0.02f; ms.planted = false; ms.bombLeft = 0;
    ms.plantProg = ms.defuseProg = 0; ms.planter = ms.defuser = -1; ms.carrier = -1;
    return true;
}

bool Game::msEndMatch() {
    if (!pvpOn() || huntOn() || (net.active()&&!net.isHost()) || pvpm.over) return false;
    if(deathRaceOn()){race.time=race.config.seconds;race.phase=DR_RACING;deathRaceUpdate(0);}
    else if(christmasOn()){christmas.finish();christmasReconcile();christmasRt.send=0;}
    else pvpm.forceEnd();
    msUi.open = false;
    state = ST_PLAY; captureMouse(true); clearGameplayInput();   // the end-of-match card takes over from here
    return true;
}

bool Game::msChangeMap(int map) {
    if ((net.active()&&(!net.isHost()||!pvpOn())) || map < 0 || map >= mapDefCount()) return false;
    if(net.active())return scheduleMatchChange(map,pvpm.mode,msUi.changeDelay);
    if(!pvpOn()&&(map==rocketRiotMapId()||map==knockoutMapId()||map==christmasMapId())&&gameMode!=MODE_PRACTICE)return false;
    msUi.open = false;
    if (pvpOn()) {
        if (!pvpLaunchRematch(map, pvpm.mode, {})) { state = ST_PLAY; captureMouse(true); return false; }
        return true;
    }
    mapIndex = (MapId)map;
    state = ST_PLAY;
    deploy();
    return true;
}

bool Game::msChangeMode(int pvpMode, int pveMode) {
    if (net.active()&&(!net.isHost()||!pvpOn()||pvpMode<0)) return false;
    if(net.active())return scheduleMatchChange(mapIndex,pvpMode,msUi.changeDelay);
    msUi.open = false;
    if (pvpMode >= 0) {
        if (pvpOn()) {
            if (!pvpLaunchRematch((int)mapIndex, pvpMode, {})) { state = ST_PLAY; captureMouse(true); return false; }
            pvpSel = pvpMode;
            return true;
        }
        if(pvpFixedArenaMode(pvpMode))mapIndex=pvpMode==PVP_DEATH_RACE?(isDeathRaceMap(mapIndex)?(int)mapIndex:deathRaceMapId()):pvpMode==PVP_CHRISTMAS?(MapId)christmasMapId():pvpMode==PVP_KNOCKOUT||pvpMode==PVP_DERBY?knockoutMapId():pvpMode==PVP_SKYFALL?skyfallMapId():rocketRiotMapId();
        else if(mapIndex==rocketRiotMapId()||mapIndex==knockoutMapId()||mapIndex==christmasMapId())return false;
        gameMode = MODE_DEATHMATCH; pvpSel = pvpMode;
        state = ST_PLAY; deploy();
        return true;
    }
    if (pvpOn()) { pvpStop(); }
    gameMode = (GameMode)pveMode; hostilesEnabled = true;
    if((mapIndex==rocketRiotMapId()||mapIndex==knockoutMapId()||mapIndex==christmasMapId())&&gameMode!=MODE_PRACTICE)mapIndex=0;
    state = ST_PLAY; deploy();
    return true;
}
