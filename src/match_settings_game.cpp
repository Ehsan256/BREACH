// Game glue for the in-match settings modal: bot roster management, match rule overrides and the quick match actions.
// Everything here runs on the single-player / offline PvP simulation; LAN matches keep the host-owned rules (see msSettingsEditable).
#include "game.h"
#include "mapdef.h"
#include "menu_internal.h"
#include "level_rocket_riot.h"
#include <algorithm>
#include <cmath>

using namespace matchset;

namespace {
bool fixedMapMode(int mode) { return mode == PVP_HUNT || mode == PVP_TRAIN || mode == PVP_CASTEL || pvpFixedArenaMode(mode); }
void applyRuleOverrides(PvpRules& r, const Config& s, int mode) {
    if (s.roundSeconds > 0) {
        if (mode == PVP_SND) r.sndRound = (float)s.roundSeconds;
        else if (!fixedMapMode(mode) && mode != PVP_EVOLUTION && r.timeLimit[mode] > 0) r.timeLimit[mode] = (float)s.roundSeconds;
    }
    if (s.freezeSeconds >= 0 && mode == PVP_SND) r.sndFreeze = (float)s.freezeSeconds;
}
}
void msApplyRuleOverrides(PvpRules& r, const Config& s, int mode) { applyRuleOverrides(r, s, mode); }

void Game::msNotice(const std::string& text, bool good) { msUi.notice = text; msUi.noticeGood = good; msUi.noticeT = 4.0f; }

bool Game::msSettingsEditable(std::string* why) const {
    if (net.active()&&!net.isHost()) { if (why) *why = "ONLY THE HOST CAN CHANGE MATCH RULES"; return false; }
    return true;
}
bool Game::msBotsAvailable(std::string* why) const {
    if (net.active()&&!net.isHost()) { if (why) *why = "ONLY THE HOST CAN MANAGE BOTS"; return false; }
    if(gameMode==MODE_ZOMBIE)return true;
    if (!pvpOn()) { if (why) *why = "THIS MODE HAS NO TEAM BOTS - ITS ENEMIES COME FROM THE WAVE DIRECTOR"; return false; }
    if (huntOn()) { if (why) *why = "HUNT IS A HUMAN-ONLY MODE"; return false; }
    if (!pvpm.rules) return false;
    return true;
}
// Infection snapshots carry at most eight participants, Death Race has four seats.
static int participantBotCap(bool infection,int maxPlayers,int humans,bool race=false) {
    if(race)return std::max(0,4-humans);                                          // four seats, whatever the lobby allows
    return matchset::botCap(infection?std::min(maxPlayers,8):maxPlayers,humans);
}
int Game::msHumanCount() const { return net.active()?std::max(1,net.peerCount()):1; }
int Game::msBotCount() const {
    int n = 0;
    for (const auto& b : botRoster) if (gameMode==MODE_ZOMBIE||pvpm.find(b.id)) ++n;
    return n;
}
bool Game::msRoundBased() const { return pvpOn()?pvpm.mode==PVP_SND:gameMode==MODE_DEATHMATCH&&pvpSel==PVP_SND; }
bool Game::msHasTimeLimit() const {
    const auto* r=pvpOn()?pvpm.rules:gameMode==MODE_DEATHMATCH?pvpRulesForMap(mapIndex):nullptr;
    if(!r)return false;
    const int m=pvpOn()?pvpm.mode:pvpSel;
    return m==PVP_SND||(!fixedMapMode(m)&&m!=PVP_EVOLUTION&&r->timeLimit[m]>0);
}

const PvpRules* Game::msRulesFor(const PvpRules& base, int mode) {
    if (matchApplied.roundSeconds <= 0 && matchApplied.freezeSeconds < 0) return &base;
    matchRules = base;
    applyRuleOverrides(matchRules, matchApplied, mode);
    return &matchRules;
}

void Game::msScopeReset() {
    matchApplied = matchDraft = Config();
    botRoster.clear(); botRosterCustom = false;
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
    if (msBotCount() >= participantBotCap(infectionOn(), matchApplied.maxPlayers, msHumanCount(), deathRaceOn())) return refuse("PLAYER LIMIT REACHED - RAISE MAXIMUM PLAYERS UNDER RULES");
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
    botRosterCustom = true; if (!deathRaceOn()) pvpBotCount = (int)botRoster.size();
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
    botRosterCustom = true; if (!deathRaceOn()) pvpBotCount = (int)botRoster.size();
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
    const int cap=participantBotCap(infectionOn(),matchApplied.maxPlayers,msHumanCount(),deathRaceOn());
    const bool balance=matchApplied.autoBalance;matchApplied.autoBalance=false;
    int removed=0;
    if(deathRaceOn())return 0;                                                    // the race picks the seat itself (death_race_bots.cpp)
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
    if (!msBotsAvailable() || !pvpm.teamMode() || infectionOn()) return false;   // infection roles are not teams to pick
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
    if (!msBotsAvailable() || !pvpm.teamMode() || infectionOn()) return 0;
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
    if(state!=ST_MENU){const bool box=d.evolutionBox;d.setEvolutionFun(matchApplied.evolutionFun());d.evolutionBox=box;d.evolutionDogs=matchApplied.evolutionDogs;d.evolutionChaos=matchApplied.evolutionChaos;d.evolutionGunsPerRotation=matchApplied.evolutionGunsPerRotation;}
    if(net.active()){
        d.cheats=d.godMode=false;
        d.maxPlayers=std::max(d.maxPlayers,msHumanCount());
    }
    const Config old = matchApplied;
    if (d == old) { msNotice("NO CHANGES TO APPLY", false); return; }
    matchApplied = d; matchDraft = d;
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
            while (msBotCount() > participantBotCap(infectionOn(), d.maxPlayers, msHumanCount()) && !botRoster.empty()) {
                // drop the newest bot first
                int newest = botRoster.front().id;
                for (const auto& b : botRoster) newest = std::max(newest, b.id);
                if (!msRemoveBot(newest)) break;
            }
        }
        if (d.autoBalance && !old.autoBalance && pvpm.teamMode()) msBalanceBots();
        if (pvpEvolutionOn() && d.evolutionBox != old.evolutionBox) {   // switched in mid-match
            pvpm.evolutionFun = evoFun.rules = d.evolutionFun();
            if (d.evolutionBox) { if (evoFun.spots.empty()) evoFunBuildSpots(); evoFun.nextBox = pvpm.t + 10.f; }
            else { const int serial = evoFun.box.serial; evoFun.box = EvoBox(); evoFun.box.serial = serial; }   // a box already out leaves
            ++evoFun.rev; evoFun.dirty = true;
        }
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
    if (d.evolutionSlap != old.evolutionSlap) note(d.evolutionSlap ? "SLAP OF SHAME ON" : "SLAP OF SHAME OFF");
    if (d.evolutionGold != old.evolutionGold) note(d.evolutionGold ? "GOLDEN KATANA ON" : "GOLDEN KATANA OFF");
    if (d.evolutionBox != old.evolutionBox) note(d.evolutionBox ? "MYSTERY BOX ON" : "MYSTERY BOX OFF");
    if (d.evolutionBoost != old.evolutionBoost) note(d.evolutionBoost ? "UNDERDOG BOOSTS ON" : "UNDERDOG BOOSTS OFF");
    if(d.christmasStageSelection!=old.christmasStageSelection)note("CHRISTMAS STAGES ON RESTART");
    if(d.infectionRespawns!=old.infectionRespawns)note("ZOMBIE RESPAWNS NEXT ROUND");
    if(d.infectionRescue!=old.infectionRescue)note(d.infectionRescue?"RESCUE ENDING NEXT ROUND":"STANDARD ENDING NEXT ROUND");
    if(d.infectionPowers!=old.infectionPowers)note("INFECTION POWERS");
    if(d.infectionExtras!=old.infectionExtras)note("INFECTION EXTRA RULES");
    if (d.infiniteWarmup != old.infiniteWarmup) note(d.infiniteWarmup ? "INFINITE WARMUP ON" : "INFINITE WARMUP OFF");
    if (d.autoBalance != old.autoBalance) note(d.autoBalance ? "AUTO BALANCE ON" : "AUTO BALANCE OFF");
    if (d.allowTeamSwitch != old.allowTeamSwitch) note(d.allowTeamSwitch ? "TEAM SWITCH ALLOWED" : "TEAM SWITCH LOCKED");
    if (d.cheats != old.cheats) note(d.cheats ? "CHEATS ON" : "CHEATS OFF");
    if (d.godActive() != old.godActive()) note(d.godActive() ? "GOD MODE ON" : "GOD MODE OFF");
    if(!pvpOn())pvpBotCount=std::min(pvpBotCount,botCap(d.maxPlayers,msHumanCount()));
    if(net.isHost()) {
        if(!pvpOn())pvpBotCount=std::min(pvpBotCount,botCap(d.maxPlayers,msHumanCount()));
        net.setMaxPlayers(std::min(d.maxPlayers,NET_MAX_PLAYERS));
        net.configureSession(mapIndex,net.coop(),gameMode==MODE_EXTRACTION?2:gameMode==MODE_ZOMBIE?1:0,gameMode,pvpSel,difficulty,pvpBotCount,state!=ST_MENU,matchApplied);
    }
    msNotice("APPLIED: " + changes, true);
    if(state!=ST_MENU)addFeed("MATCH SETTINGS UPDATED", Vec3(.95f, .62f, .24f));
}
void Game::msResetDraft() {
    matchDraft = Config();
    if(state!=ST_MENU){const bool box=matchDraft.evolutionBox;matchDraft.setEvolutionFun(matchApplied.evolutionFun());matchDraft.evolutionBox=box;matchDraft.evolutionDogs=matchApplied.evolutionDogs;matchDraft.evolutionChaos=matchApplied.evolutionChaos;matchDraft.evolutionGunsPerRotation=matchApplied.evolutionGunsPerRotation;}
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

bool Game::msChangeMap(int map) { return msChangeMatch(pvpOn() ? pvpm.mode : gameMode == MODE_DEATHMATCH ? pvpSel : -1, gameMode, map); }

// One way into another match, from a running one, from its results and offline. Online a running match counts down first.
bool Game::msChangeMatch(int pvpMode, int pveMode, int map) {
    if (map < 0 || map >= mapDefCount() || (net.active() && (!net.isHost() || !pvpOn() || pvpMode < 0))) return false;
    const bool over = pvpOn() && pvpm.over;
    if (net.active() && !over) {
        if (!scheduleMatchChange(map, pvpMode, msUi.changeDelay)) return false;
        msUi.open = false;
        if (pauseMenuOpen()) resumeFromPause();
        return true;
    }
    if (net.active() && !canScheduleMatchChange(map, pvpMode)) return false;
    if (!menuMapAllowed(map, pvpMode >= 0 ? MODE_DEATHMATCH : pveMode, pvpMode)) return false;
    const bool soloInfection = !net.active() && pvpMode == PVP_INFECTION;      // deploy() opens the local session it runs in
    if (soloInfection) { netChoice = 0; if (pvpBotCount < 1) pvpBotCount = 3; }
    if (pvpMode >= 0 && pvpOn() && !soloInfection) {
        const auto roster = over ? pvpPost.lobby.p : std::vector<NetLobbyPlayer>();
        if (!pvpLaunchRematch(map, pvpMode, roster)) return false;
        pvpSel = pvpMode;
        return true;
    }
    if (pvpOn()) pvpStop();
    msUi.open = false;
    gameMode = (GameMode)(pvpMode >= 0 ? MODE_DEATHMATCH : pveMode);
    if (pvpMode >= 0) { pvpSel = pvpMode; netMode = 1; } else { hostilesEnabled = true; netMode = 0; }
    mapIndex = (MapId)map;
    state = ST_PLAY;
    deploy();
    if (soloInfection && !pvpOn()) { state = ST_MENU; return false; }
    return true;
}
