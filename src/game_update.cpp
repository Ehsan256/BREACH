#include "game.h"
#include "skyfall.h"
#include "melee_contact.h"
#include "infection_shape.h"
#include "hunt_props.h"
#include "models.h"
#include "armory_game.h"
#include "dshk.h"
#include "hud_layout.h"
#include "handling_graph.h"
#include "interactive_world.h"
int fieldWeaponHit(int,int,const std::vector<int>&,int,float,float);

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>
void infectionNativeProbe(Game&,float);
void airstrikeNativeProbe(Game&,float);
void thermalNativeProbe(Game&,float);
void evolutionChaosNativeProbe(Game&,float);
void evoReplayNativeProbe(Game&,float);
void stepHandlingSpring(float&,float&,float,float,float,float);
bool refinedMotionEnabled() {
    static const bool enabled=getenv("MW4_LEGACY_MOTION")==nullptr;
    return enabled;
}

static const float LAUNCHER_DMG = 1512.0f;       // M320 blast damage
static const float LAUNCHER_RADIUS = 7.2f;
static const float LAUNCHER_SELF_BASE = 225.0f;   // un-boosted launcher blast damage for the player's own self damage

static bool disguiseBlocksCombat(const HuntState& hunt,int id) {
    const auto* p=hunt.find(id);
    return p&&(p->prop>=0||(p->propChangedAt>0&&hunt.clock<p->propChangedAt+.3f));
}

void Game::resetGame() {
    deadPause=false;
    msUi.open=false;
    sentryRuntime=SentryRuntime();
    pveBalance=pve::State();
    runProgress=RunProgress();
    playerRecovery=PlayerRecovery();
    squadReset();
    dshkReset();
    thermalEnabled=false;
    deployFade = 0;
    armoryMelee = 0;
    throwReset();
    adsLatch = crouchLatch = sprintLatch = false; sprintAge = 0; for (int i = 0; i < REVIVE_SLOTS; i++) reviveClear(revive[i]); reviveNet.reset();   // C12 / C15
    enemies.clear();
    pendingSpawns.clear();
    if (!keepGunTier) { gunsUpgraded = false; gunUpgradeTier = 0; gunScoreCarry = 0; }   // dying keeps the earned gun upgrades for the rest of the run
    keepGunTier = false;
    spawnShield = 0.0f;
    upgReset();                       // weapon levels (upgrade.cpp) start again at 0 with every run
    acidTickT = 0.0f;
    enemyResetStatics();
    casings.clear();
    droppedMags.clear();
    {   // viewmodel springs back to rest (keep the debug flags / built meshes)
        bool built = vm.extrasBuilt, di = vm.dbgInit; float dr = vm.dbgReload; int df = vm.dbgFlags;
        vm = ViewmodelState();
        vm.extrasBuilt = built; vm.dbgInit = di; vm.dbgReload = dr; vm.dbgFlags = df;
    }
    grenadesList.clear();
    pickups.clear();
    eProjs.clear(); acidPools.clear(); powerupDrops.clear(); activePowerups.clear();      // enemy specials (enemy_types.cpp)
    bossPending = false; bossHp = bossMaxHp = 0; bossName.clear();
    dmgInds.clear();
    feeds.clear();
    lightFx.clear();
    fx.clear();
    vmFx.clear();

    player = PlayerState();
    player.pos = playerSpawn;
    player.eye = 1.7f;
    player.eyeTarget = 1.7f;
    player.health = 100;

    for (int i = 0; i < WEAPON_COUNT; i++) {
        weapons[i] = WeaponState();
        weapons[i].mag = WEAPONS[i].magSize;
        weapons[i].reserve = i == W_RPG ? std::max(0, rpg::config().maxAmmo - 1) : WEAPONS[i].startReserve;
    }
    curWeapon = W_M4;
    grenades = 3;
    flashGren = smokeGren = GRENADE_START_COUNT; grenadeType = 0; cooking = false; cookT = 0;
    refillGadgetCharges();
    equipAction = ACT_GRENADE; streakLockT = 0; streakHandType = -1; fieldTimers.clear(); trackerPrints.clear();
    knifeRefill(); knifeList.clear();                    // new run: full blade inventory, nothing lying in the world
    gadgetKit[0] = 0; gadgetKit[1] = 1; gadgetKit[2] = 2; gadgetPickOpen = false;
    carry = loadout::Carry(); liveLoadout = armory::Loadout();
    smokes.clear(); flashBlind = flashBlindTotal = 0; bloom = 0; actQueue = ActionQueue(); lungeT = lungeLeft = 0;
    adsT = 0;
    aiming = false;
    vmKick = vmSwayX = vmSwayY = vmFlash = 0;
    throwTimer = meleeTimer = 0;
    meleeStruck = false;
    wave = 0;
    zombieEvent=zombieEventWave=zombieRewardWave=0;zombieEventProgress=zombieEventTime=0;
    waveSupportReset();
    coopTacticsReset();
    toSpawn = 0;
    score = 0;
    kills = 0;
    headshots = 0;
    bossSpawns = 0;
    spawnTimer = 0;
    bannerTimer = 0;
    waveClearTimer = 0;
    waveClear = false;
    hitmarker = 0;
    pointCount = 0;
    muzzleLightT = 0;presentationShots=0;
    fovNow = 80;
    matchWon = false;
    matchOver = false;
    supplyTimer = 10.0f;
    hudFxReset();       // hud_fx.cpp: kill feed, damage numbers, combo, stats (player.armor is reset with PlayerState above)
    experience=ExperienceState();
    katanaDashT=katanaDashCooldown=0;katanaDashDir={};katanaDashHits.clear();
}

void Game::applyDifficulty() {
    static const float hp[4] = {0.80f, 1.00f, 1.30f, 1.45f};
    static const float gun[4] = {1.10f, 1.00f, 0.95f, 0.90f};    // gun damage
    static const float tierPace[4] = {0.85f, 1.00f, 1.10f, 1.20f};   // score needed per upgrade tier (x)
    static const float dm[4] = {0.60f, 1.00f, 1.35f, 1.75f};
    static const float sp[4] = {1.50f, 1.00f, 0.72f, 0.52f};
    static const float rc[4] = {1.70f, 1.00f, 0.68f, 0.48f};
    static const float mv[4] = {0.90f, 1.00f, 1.10f, 1.22f};
    static const int goal[4] = {20, 30, 40, 50};
    static const float aimRate[4] = {3.5f, 6.0f, 9.0f, 13.0f};   // aim tracking speed (1/s)
    static const float tactics[4] = {0.35f, 0.8f, 1.1f, 1.4f};   // cover / flank usage
    int d = (int)difficulty;
    if (d < 0) d = 0;
    if (d > 3) d = 3;
    difficultyHealth = hp[d];
    difficultyGun = gun[d];
    difficultyTierPace = tierPace[d];
    difficultyDamage = dm[d];
    difficultySpread = sp[d];
    difficultyReaction = rc[d];
    difficultySpeed = mv[d];
    killGoal = goal[d];
    difficultyAim = aimRate[d];
    difficultyTactics = tactics[d];
}

void Game::deploy() {
    if (gameMode == MODE_DEATHMATCH && pvpSel == PVP_INFECTION && (!net.active() || net.isHost())) {
        netMode = 1;
        if (!infectionMapSupported(mapIndex)) mapIndex = MAP_NIGHT;
        if (!net.active() && netChoice == 0 && pvpBotCount > 0) { menuSetRole(1); if (!net.isHost()) return; }   // solo vs bots hosts itself
        if (net.isHost() && (net.coop() || net.netMap() != mapIndex)) { menuSetRole(1); if (!net.isHost()) return; }
    }
    if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_TRAIN&&(!net.active()||net.isHost())){
        netMode=1;mapIndex=trainMapId();
        if(net.isHost()&&(net.coop()||net.netMap()!=mapIndex)){menuSetRole(1);if(!net.isHost())return;}
    }
    if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_HUNT&&(!net.active()||net.isHost())){
        netMode=1;pvpBotCount=0;if(!huntMapFor(mapIndex))mapIndex=(MapId)huntDefaultMap();
        if(net.isHost()&&(net.coop()||net.netMap()!=mapIndex)){
            menuSetRole(1);
            if(!net.isHost())return;
        }
    }
    // Castel is a team contest even if an earlier setup left LAN co-op selected.
    // A host whose lobby still advertises old settings must reopen it correctly
    // before deployment; joining clients continue to honor their chosen host.
    if(gameMode==MODE_DEATHMATCH&&pvpSel==PVP_CASTEL&&(!net.active()||net.isHost())) {
        netMode=1;mapIndex=woodenPalaceMapId();
        if(net.isHost()&&(net.coop()||net.netMap()!=mapIndex)) {
            menuSetRole(1);
            if(!net.isHost())return;
        }
    }
    if(gameMode==MODE_EXTRACTION && (!net.active() || net.isHost())) { extern int extractionMapId(); mapIndex=extractionMapId(); hostilesEnabled=true; netMode=0; }
    net.setLocalSkin(g_set.skin);
    if (netChoice != 0 && !net.active()) {
        if (netChoice == 1) {
            bool coop = (gameMode == MODE_ZOMBIE || gameMode == MODE_EXTRACTION) || netMode == 0;
            if (!net.host(25900, coop, mapIndex, playerName)) {
                menuNotice = net.statusText();
                menuNoticeT = 4.0f;
                audio.play(SND_UI, 0.3f);
                return;
            }
            net.setZombieMode(gameMode == MODE_EXTRACTION ? 2 : gameMode == MODE_ZOMBIE ? 1 : 0);
        } else {
            state = ST_MENU;
            if (joinIp.empty()) { lobbyOpen(); return; }   // never auto-join: the player picks a host in the lobby browser
            net.beginJoin(25900, joinIp.c_str(), playerName);   // an explicit address (--ip)
            netAutoDeploy = true;
            menuNotice = "CONNECTING TO " + joinIp + "...";
            menuNoticeT = 6.0f;
            audio.play(SND_UI, 0.3f);
            return;
        }
    }
    if (net.active()) {
        gameMode = net.zombieMode()==2 ? MODE_EXTRACTION : net.zombieMode() ? MODE_ZOMBIE : (net.coop() ? MODE_SURVIVAL : MODE_DEATHMATCH);
        mapIndex = (MapId)clampInt(net.netMap(), 0, mapDefCount() - 1);
        hostilesEnabled = net.coop();
    }
    if(state==ST_MENU&&!net.active()){
        // the rules picked in setup are the rules of this match; only the previous match's bots are forgotten
        botRoster.clear();botRosterCustom=false;msPendingLocalRespawn=false;
        matchDraft=matchApplied;msUi=MatchUi();
    }
    pvpStop();                 // Retire the previous match before resetting and applying this deployment's loadout.
    applyDifficulty();
    const int loadingPvp = gameMode == MODE_DEATHMATCH && pvpRulesForMap(mapIndex) ? pvpSel : -1;
    showLoading(mapDisplayName((int)mapIndex), .1f, loadingPvp);   // menu.cpp: loading card; progress marks real stages
    buildLevel();
    showLoading(mapDisplayName((int)mapIndex), .7f, loadingPvp);
    resetGame();
    spawnShield = 5.0f;                                // 5 s spawn immunity at the start of every run
    flashOn = getenv("MW4_FLASH") != nullptr;          // flashlight starts off (MW4_FLASH=1: on, for screenshots)
    flashLevel = flashOn ? 1.0f : 0.0f;
    for (auto& mp : mapPickups) { spawnPickup(mp.pos, mp.type); pickups.back().life = 900.0f; }       // map-placed ammo / medkits / armor (night + indoor maps)
    if (net.active()) {
        int idx = (net.myId() - 1) % 9;
        if (!net.coop()) {
            int t = net.myTeam();
            playerSpawn = t == 0 ? spawnPoints[0] : spawnPoints[1];       // per-map team spawns (applyMapSettings fills spawnPoints)
        } else {
            playerSpawn = spawnPoints[clampInt(idx, 0, 8)];
        }
        player.pos = playerSpawn;
    }
    if (operatorCanUseWeapon(startWeapon, g_set.skin)) curWeapon = startWeapon;
    std::fill(std::begin(prt.xpEvent), std::end(prt.xpEvent), 0); prt.xpBonus = 0;   // post-match XP breakdown
    progSpawnApply();        // active Armory loadout: primary / secondary, attachments, grenade (prog_game.cpp)
    state = ST_PLAY;
    const bool offlinePvp = !net.active() && gameMode == MODE_DEATHMATCH && pvpRulesForMap(mapIndex);
    const bool lanPvpHost = net.active() && !net.coop() && net.isHost();
    if (gameMode != MODE_EXTRACTION && (offlinePvp || lanPvpHost) && pvpStart(pvpSel)) { gameMode = MODE_PRACTICE; hostilesEnabled = false; }   // PvP match: no waves
    if(pvpOn()&&!christmasOn()&&(!net.active()||net.isHost())&&!demo){showLoading(mapDisplayName((int)mapIndex), .9f, loadingPvp);startPvpBots();}
    if (gameMode == MODE_EXTRACTION) { extractionStart(); }
    else if (gameMode == MODE_PRACTICE || !hostilesEnabled) {
        wave = 0;
        toSpawn = 0;
        bannerTimer = 4.0f;
        if (!pvpOn()) addFeed(hostilesEnabled ? "FREE ROAM - PRACTICE" : "HOSTILES DISABLED", Vec3(0.45f, 0.9f, 1.0f));
    } else if (gameMode == MODE_DEATHMATCH) {
        wave = 1;
        toSpawn = 0;
        bannerTimer = 3.6f;
        spawnTimer = 0.5f;
        if (net.active()) {
            addFeed(std::string("LAN TEAM DEATHMATCH - ") + (net.myTeam() == 0 ? "ALPHA" : "BRAVO"), Vec3(0.45f, 0.82f, 1.0f));
        } else {
            addFeed(std::string("DEATHMATCH - FIRST TO ") + std::to_string(killGoal) + " KILLS", Vec3(1.0f, 0.6f, 0.25f));
        }
    } else if (gameMode == MODE_ZOMBIE) {
        wave = 0;
        toSpawn = 0;
        bannerTimer = 4.6f;
        if (net.active()) addFeed(net.isHost() ? "ZOMBIE CO-OP - YOU ARE THE HOST" : "ZOMBIE CO-OP - JOINED HOST", Vec3(0.55f, 0.95f, 0.45f));
        else addFeed("ZOMBIE SURVIVAL - STAY ALIVE", Vec3(0.55f, 0.95f, 0.45f));
        startWave();
    } else {
        if (net.active()) addFeed(net.isHost() ? "LAN CO-OP - YOU ARE THE HOST" : "LAN CO-OP - JOINED HOST", Vec3(0.5f, 0.9f, 1.0f));
        startWave();
    }
    captureMouse(true);
    clearGameplayInput();
    deployFade = .55f;
    // Loading is not a simulation frame. Avoid a long first step after a map rebuild.
    if (hdc) QueryPerformanceCounter(&perfLast);
    audio.play(SND_UI, 0.6f);
    audio.setAmbientVolume(0.11f);
}

void Game::startWave() {
    {   // MW4_WAVE=n: start at wave n (testing the boss wave / unlock schedule)
        static bool first = true;
        char b[16] = {0};
        if (first && GetEnvironmentVariableA("MW4_WAVE", b, sizeof(b)) > 0) wave = std::max(0, atoi(b) - 1);
        first = false;
    }
    wave++;
    pveWaveStart();
    hudFxWaveStart();   // snapshot for the end-of-wave summary card
    if (gameMode == MODE_ZOMBIE) {
        toSpawn = 8 + (int)std::lround(8.0 * (std::pow((double)ZOMBIE_COUNT_GROWTH, (double)std::min(wave - 1, 11)) - 1.0)) + 3 * std::max(0, wave - 12);   // x1.15 a wave to wave 12 (~37), then +3 a wave
        toSpawn = std::min(100, std::max(8, toSpawn));   // never more than 100 zombies in one wave
        toSpawn = pveAdaptiveOn()?pveBalance.total:std::min(toSpawn,600);
        spawnTimer = 0.15f;
        bannerTimer = 4.2f;
        waveClear = false;
        waveClearTimer = 0;
        audio.play(SND_UI, 0.45f);
        addFeed(std::string("ROUND ") + std::to_string(wave) + " - HOLD THE LINE", Vec3(0.55f, 0.95f, 0.45f));
        bossPending = false;
        if (hostilesEnabled && wave % 5 == 0) {      // boss round: one slow boss with an escort ring, 60% of the normal zombies
            bossPending = true;
            toSpawn = std::max(2, toSpawn * 6 / 10);
            spawnTimer = 2.5f;
            bannerTimer = 4.8f;
            addFeed("BOSS ROUND - STAY ALIVE", Vec3(1.0f, 0.35f, 0.25f));
        }
        zombieDirectorStart();
        return;
    }
    toSpawn = std::min(3 + wave * 2, 30);
    if(pveAdaptiveOn())toSpawn=pveBalance.total;
    spawnTimer = 0.5f;
    bannerTimer = 3.6f;
    waveClear = false;
    waveClearTimer = 0;
    audio.play(SND_UI, 0.45f);
    bossPending = false;
    if (gameMode == MODE_SURVIVAL && hostilesEnabled && wave % 5 == 0) {     // boss wave (every 5th): the boss first, plus 60% of the usual escorts
        bossPending = true;
        toSpawn = std::max(2, toSpawn * 6 / 10);
        spawnTimer = 2.5f;
        bannerTimer = 4.4f;
    }
}

void Game::update(float dt) {
    if(hostHandoffTick())return; // Explicit transfer freezes simulation, never equipment or life state.
    if(net.status()==NET_LOST||net.status()==NET_FAILED) {
        if(demo)christmasLifecycleProbe(*this,dt);
        if(net.status()==NET_LOST){net.update(gameTime);if(net.handoffBusy()){clearGameplayInput();return;}netHandleEvents();}
        if(sessionLostTick(dt))return;       // host gone: results screen input and the way back to the menu
        if(pauseMenuOpen())updatePause(dt);else if(state==ST_MENU)updateMenu(dt);
        clearGameplayInput();
        return;
    }
    sessionEndT=0;
    if(state==ST_DEAD||(state==ST_PAUSE&&net.active()))dshkTick(dt);
    gameTime += dt;
    deployFade = std::max(0.0f, deployFade - dt);
    progTick(dt);          // profile XP / save / killcam lines (prog_game.cpp)
    squadUpdate(dt);
    sentryUpdate(dt);
    pveUpdate(dt);
    playerRecoveryUpdate(dt);
    if(demo)pvpNativeProbe(*this,dt);
    if(demo)infectionNativeProbe(*this,dt);
    if(demo)deagleNativeProbe(*this,dt);
    if(demo)classicAkNativeProbe(*this,dt);
    if(demo)operatorHandsNativeProbe(*this,dt);
    if(demo)palaceNativeProbe(*this,dt);
    if(demo)trainNativeProbe(*this,dt);
    if(demo||!shotPath.empty())deathRaceNativeProbe(*this,dt);
    trainPresentationUpdate(dt);
    if(demo)palaceStructureNativeProbe(*this,dt);
    if(demo)rocketRiotNativeProbe(*this,dt);
    if(demo)knockoutNativeProbe(*this,dt);
    if(demo)christmasNativeProbe(*this,dt);
    christmasAudioUpdate(dt);
    if(demo)airstrikeNativeProbe(*this,dt);
    if(demo)thermalNativeProbe(*this,dt);
    if(demo)evolutionDecoyNativeProbe(*this,dt);
    if(demo)evolutionArcadeNativeProbe(*this,dt);
    if(demo)evolutionChaosNativeProbe(*this,dt);
    if(demo)evolutionDogProbe(*this,dt);
    if(demo)evoReplayNativeProbe(*this,dt);
    if(demo)evolutionFunNativeProbe(*this,dt);
    gunshipUpdate(dt);
    antiAirUpdate(dt);
    fieldUpgradeTick(dt);
    updateGadgets(dt);

    if (audio.ready()) {   // music director (audio.h setMusicMode / setMusicIntensity) + wave stingers
        static int s_mode = -99, s_wave = 0; static bool s_clear = false; static float s_int = -1.0f;
        int m; float ti = 0.0f;
        if (state == ST_MENU) m = 0;
        else if (infectionOn()) {
            if (pvpm.infection.phase == INFECTION_ACTIVE && gameTime >= infectionOutbreakAudioAt) {
                m = MUSIC_INFECTION;
                ti = infectionMusicPressure();
            } else m = MUSIC_OFF;
        }
        else if (christmasOn()) m = MUSIC_OFF;
        else if (deathRaceOn()&&race.phase==DR_RACING){
            const auto* car=deathRaceVehicle(pvpLocalId());
            const bool finale=car&&car->rush.finalLap;
            m=finale?MUSIC_BOSS:MUSIC_COMBAT;
            ti=finale?1.f:race.potato.carrier>=0?.80f:.35f;
            if(state==ST_PAUSE)ti*=.3f;
        }
        else if (evoFunOn() && state != ST_DEAD && evoFunFx(pvpLocalId(), EFX_DISCO)) m = MUSIC_OFF;      // the disco brings its own band
        else if (evoFunOn() && std::any_of(pvpm.pl.begin(), pvpm.pl.end(), [&](const PvpPlayer& p) { return evoFunGolden(p.id); })) {
            m = MUSIC_BOSS; ti = state == ST_PAUSE ? .25f : .85f;                                         // the golden katana chase
        }
        else if (gameMode == MODE_EXTRACTION) {
            float danger = 0;
            for (const auto& e : enemies) if (e.alive && e.creature >= 0) {
                float proximity = 1 - clampf(length(e.pos - player.pos) / 32.f, 0, 1);
                danger += proximity * (e.creature >= XC_WARDEN ? .35f : .17f);
            }
            ti = clampf(.08f + danger + (player.lastDamage < 3 ? .24f : 0), 0, 1);
            if (ex.result || state == ST_DEAD) m = 2;
            else if (ex.stage >= 7) { m = MUSIC_EVACUATION; ti = std::max(ti, .55f); }
            else if (bossHp > 0) { m = MUSIC_CONTAINMENT; ti = std::max(ti, .65f); }
            else {
                // Hysteresis prevents the music switching on every borderline encounter frame.
                bool threatened = ti > (s_mode == MUSIC_THREAT ? .18f : .30f);
                m = threatened ? MUSIC_THREAT : MUSIC_EXPLORATION;
            }
            if (state == ST_PAUSE) ti *= .3f;
        }
        else if (state == ST_DEAD || gameMode == MODE_PRACTICE || waveClear) m = 2;
        else {
            m = 1;
            // tension: grows with the wave number, enemies alive and recent damage taken
            ti = 0.08f + 0.30f * std::min(wave, 10) / 10.0f + 0.45f * std::min(aliveEnemies(), 8) / 8.0f + (player.lastDamage < 2.5f ? 0.15f : 0.0f);
            if (state == ST_PAUSE) ti *= 0.3f;
        }
        if (m != s_mode) { s_mode = m; audio.setMusicMode(m); }
        ti = std::min(ti, 1.0f);
        if (std::fabs(ti - s_int) > 0.01f) { s_int = ti; audio.setMusicIntensity(ti); }
        if (state == ST_PLAY && gameMode != MODE_EXTRACTION) {
            if (wave > s_wave && wave > 0) audio.play(SND_WAVE_START, 0.55f);
            if (waveClear && !s_clear) audio.play(SND_WAVE_CLEAR, 0.5f);
        }
        s_wave = wave; s_clear = waveClear;
    }

    if (state == ST_MENU) {
        // Read a client's socket before the menu does: a lobby whose host left ends the session, it is not a failed join.
        if(net.role()==NET_CLIENT){net.update(gameTime);if(net.sessionEnded()&&sessionLostTick(dt))return;}
        updateMenu(dt);
        updateFX(dt);
        return;
    }
    if(gameMode==MODE_EXTRACTION && ex.result) {
        if(net.active()) { netPushLocal(); net.update(gameTime);if(net.handoffBusy()){clearGameplayInput();return;} netHandleEvents(); if(!net.isHost()) syncNetBots(); }
        extractionUpdate(dt); updateFX(dt);
        if(exEndT > .8f && pressed[VK_RETURN] && (!net.active() || net.isHost())) deploy();
        return;
    }
    if(pvpOn()&&pvpm.over) {
        classEditorDrop();
        if(net.active()){netPushLocal();net.update(gameTime);if(net.handoffBusy()){clearGameplayInput();return;}netHandleEvents();lobbyHostSync();}   // someone may join on the results screen
        pvpUpdate(dt);if(pvpPost.loadouts)arsenalFrame(dt);else pvpPostInput();updateFX(dt);hudFxUpdate(dt);
        return;
    }
    if (state == ST_PAUSE) {
        updatePause(dt);
        if(state==ST_MENU)return;
        if(net.handoffBusy()){clearGameplayInput();return;}
        if (net.active()) {
            // Opening the pause menu cannot anchor a live Riot player against
            // a blast. Resolve its existing airborne velocity without input.
            const bool fallingInfected=infectionNoFallDamage()&&!player.onGround;
            if(state==ST_PAUSE&&(fallingInfected||(rocketArenaOn()&&(!player.onGround||player.vel.x*player.vel.x+player.vel.z*player.vel.z>.1f||rocketRiotEventActive(RIOT_EVENT_BOUNCY_WORLD)||rocketRiotEventActive(RIOT_EVENT_EARTHQUAKE))))){clearGameplayInput();updatePlayer(dt);}
            netPushLocal();
            net.update(gameTime);if(net.handoffBusy()){clearGameplayInput();return;}
            netHandleEvents();updateGrenades(dt);flashBlind=std::max(0.0f,flashBlind-dt);updateFX(dt);updateTimers(dt);
            if(gameMode==MODE_EXTRACTION) { if(!net.isHost()) syncNetBots(); extractionUpdate(dt); extractionEnemies(dt); }
            if (net.isHost()) netSendBots();     // keep the snapshots coming: silence made every client delete the whole wave as ghosts
        }
        return;
    }
    if (state == ST_DEAD) {
        player.deathTimer += dt;
        if(gameMode==MODE_EXTRACTION) { aiming=false;adsLatch=false;updateAds(dt);fovNow=currentFov(); }
        if(gameMode!=MODE_EXTRACTION) {
            player.eye = lerpf(player.eye, 0.35f, std::min(1.0f, dt * 3.0f));
            player.pitch = lerpf(player.pitch, -0.55f, std::min(1.0f, dt * 2.0f));
        }
        player.landDip = lerpf(player.landDip, 0.0f, dt * 2.0f);
        updateLocoState(dt);
        classRowInput();   // class cards on the death / deploy card (class_flow.cpp)
        if(!deathLoadoutOpen&&!deadPause) { if(huntOn())huntSpectate(dt);else if(gameMode==MODE_EXTRACTION)extractionLifeCamera(dt);else if(!infectionOn())progDeadUpdate(dt); }      // killcam / spectate / free cam camera (prog_game.cpp)
        updateFX(dt);
        if (net.active()) {   // keep syncing while dead: otherwise a dead host freezes every client's world
            netPushLocal();
            net.update(gameTime);if(net.handoffBusy()){clearGameplayInput();return;}
            netHandleEvents();
            updateGrenades(dt);updateKnives(dt);flashBlind=std::max(0.0f,flashBlind-dt);
            if (net.isHost()) netSendBots();
            else syncNetBots();
        }
        if(!net.active()&&pvpOn())updateGrenades(dt);
        if(!net.active())updateKnives(dt);
        if(gameMode==MODE_EXTRACTION) extractionUpdate(dt);
        updateEnemies(dt);
        updateTimers(dt);
        if(state!=ST_DEAD) { classEditorDrop();return; }
        if(deadPause) { updatePause(dt); return; }
        if(!deathLoadoutOpen&&pressed['L']&&loadoutPolicyNow().anyEditable()&&!(pvpOn()&&pvpm.over)) {
            armoryOpen();return;
        }
        if(deathLoadoutOpen) { arsenalFrame(dt); return; }
        if (!huntOn() && gameMode!=MODE_EXTRACTION && pressed[VK_SPACE] && player.deathTimer > RESPAWN_WAIT && !reviveBlocksRespawn()) {
            if (net.active()) respawnPlayer();
            else if (!pvpOn()) { gunScoreCarry += score; keepGunTier = true; deploy(); }
        }
        return;
    }

    // playing
    classEditorDrop();
    if (demo && !demoStatic) {
        keys[g_set.key[ACT_FORWARD]] = true;
        if (vm.dbgFlags & 2) keys[g_set.key[ACT_SPRINT]] = true;
        mouseDown[0] = true;
        if (demoAds) mouseDown[1] = true;
    }

    thermalInput();
    huntLocalControls(dt);
    updatePlayer(dt);
    christmasControls(dt);
    if (huntOn()&&(!net.active()||net.isHost())) { int flags=(player.crouched?WP_CROUCH:0)|(player.sprinting?WP_SPRINT:0);huntMoveAccept(pvpLocalId(),player.pos,player.yaw,player.pitch,flags); }
    if (demo && !demoStatic) {
        player.yaw = 0.04f + std::sin(gameTime * 0.3f) * 0.012f;
        player.pitch = 0.005f;
    }
    const bool triggerEdge = mousePressed[0];
    const int triggerWeapon = curWeapon, triggerShots = presentationShots, triggerMag = weapons[curWeapon].mag;
    iwUpdate(dt);   // doors animate; E opens/closes nearest door
    updateWeapons(dt);
    {   // Playtest log: why a trigger pull gave no shot (mw4.log, at most one line per second)
        static double nextLog = 0; static float heldT = 0;
        const WeaponState& w = weapons[curWeapon];
        const bool gun = WEAPONS[curWeapon].kind != 1 && !christmasOn() && !dshk.on && !antiAirHandsBusy() && !gunshipOperator(gunshipLocalId()) &&
                         !(infectionOn() && infectionInfected(pvpLocalId())) && !wpnMenuOpen && !upg.open && !waveSupport.open;
        const bool fired = presentationShots != triggerShots || curWeapon != triggerWeapon || w.mag < triggerMag;
        const bool held = mouseDown[0] && WEAPONS[curWeapon].automatic;
        heldT = gun && held && !fired ? heldT + dt : 0.0f;
        if (gun && !demo && !fired && fireBufT <= 0.0f && (triggerEdge || heldT > 0.5f) && Net::steadyNow() >= nextLog) {
            nextLog = Net::steadyNow() + 1.0;
            const char* why = state != ST_PLAY ? "not playing" : w.reloading ? "reloading" : w.mag <= 0 ? (w.reserve > 0 ? "empty magazine" : "OUT OF AMMO") :
                w.switchTimer > 0 ? "raising weapon" : meleeTimer > 0 ? "melee" : throwTimer > 0 ? "throwing" : sprintOutT > 0 ? "sprint-out" :
                w.cooldown > 0 ? "cooldown" : cooking ? "gadget in hand" : knifeBusy() ? "knife in hand" : gunship.blockFire ? "C130 trigger lock" :
                antiAir.blockFire || antiAir.equipBlend > .02f ? "anti-air trigger lock" : !pvpEvolutionAllowedWeapon(curWeapon) ? "weapon not allowed" : "mode rule / unknown";
            logLine("[trigger] no shot: %s | %s ammo %d/%d %s %s mode %d t %.1f life %d stage %d | cd %.3f raise %.3f reload %.2f phase %d sprint %d/%.3f melee %.2f throw %.2f cook %d ads %d dt %.1fms",
                    why, WEAPONS[curWeapon].name, w.mag, w.reserve, triggerEdge ? "click" : "hold", !net.active() ? "offline" : net.isHost() ? "host" : "client",
                    pvpOn() ? (int)pvpm.mode : -1, gameTime, pvpAppliedLife, evolutionStageApplied, w.cooldown, w.switchTimer, w.reloadTimer, (int)w.rl.phase,
                    player.sprinting ? 1 : 0, sprintOutT, meleeTimer, throwTimer, cooking ? 1 : 0, aiming ? 1 : 0, dt * 1000.0f);
        }
    }
    if (net.active()) {
        netPushLocal();
        net.update(gameTime);if(net.handoffBusy()){clearGameplayInput();return;}
        netHandleEvents();
        if (net.isHost()) netSendBots();
        else syncNetBots();
    }
    if(gameMode==MODE_EXTRACTION) extractionUpdate(dt);
    updateEnemies(dt);
    if(gameMode!=MODE_EXTRACTION) updateSpecials(dt);          // enemy projectiles, acid pools, zombie power-ups, boss tracking (enemy_types.cpp)
    updateGrenades(dt);
    updateKnives(dt);
    updateCasings(dt);
    updatePickups(dt);
    updateFX(dt);
    updateWaves(dt);
    runProgressTick(dt);
    experienceUpdate(dt);
    updateTimers(dt);

    fovNow = currentFov();      // already smoothed in updateAds so zoom stays in sync with the gun

    if (gameMode!=MODE_EXTRACTION && !infectionOn() && (!net.active() || net.isHost())) {
        supplyTimer -= dt;
        if (supplyTimer <= 0.0f) {
            spawnSupplyDrop();
            supplyTimer = 24.0f;
        }
    }

    if (demo && !shotPath.empty() && frameNo == shotFrame) {
        if (!(vm.dbgReload >= 0.0f || (vm.dbgFlags & 1))) {
            Vec3 mpos = cameraPos() + cameraForward() * 0.9f + cameraRight() * 0.13f - cameraUp() * 0.08f;
            Vec3 mdir = cameraForward();
            if (vm.poseValid) {
                mpos = vmToWorld(vm.muzzleV);
                mdir = normalize(vmDirToWorld(vm.model.transformDir(Vec3(0, 0, -1))));
            }
            vmFlash = 0.5f;
            muzzleLightT = 0.16f;
            muzzleLightPos = mpos;
            addWeaponFlash(mpos, mdir, curWeapon);
            addTracer(mpos, mpos + cameraForward() * 30.0f);
        }
    }
}

void Game::updatePlayer(float dt) {
    updatePlayerMotion(dt);
    infectionChainPull(dt);
    flintFallProtectT = std::max(0.0f, flintFallProtectT - dt);   // Flint-Knock self-launch fall protection
    updateLocoState(dt);
}

void Game::updatePlayerMotion(float dt) {
    if(infectionMindMove()){updateHealthRegen(dt);return;}
    rpgUpdateLocal(dt, player.onGround);      // RPG launch tumble / recovery bookkeeping (rpg_game.cpp)
    if(gunshipOperator(gunshipLocalId())) {
        const auto* f=gunshipLocalFlight();player.pos=f->body;player.vel={};player.yaw=f->bodyYaw;player.pitch=-.55f;
        player.crouched=true;player.sprinting=player.walking=false;player.onGround=true;
        player.eye=player.eyeTarget=1.1f;player.eyeV=0;player.camRoll=player.camBob=0;
        mouseDX=mouseDY=0;return;
    }
    const bool dashing=katanaDashT>0;
    updateKatanaDash(dt);
    if(dashing){mouseDX=mouseDY=0;return;} // The power attack owns its short, collision-checked movement.
    if (audio.ready()) {   // indoor / outdoor reverb: roof within 6 m and walls around -> indoor wet mix, else outdoor (checked 4x per second)
        static float rvT = 0.0f;
        rvT -= dt;
        if (rvT <= 0.0f) {
            rvT = 0.25f;
            Vec3 eyeP = player.pos + Vec3(0, 1.2f, 0), nn; float tt = 0;
            bool roof = rayWorld(eyeP, Vec3(0, 1, 0), 6.0f, tt, nn);
            int walls = 0;
            static const Vec3 dirs[4] = { Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 0, 1), Vec3(0, 0, -1) };
            for (int i = 0; i < 4; i++) if (rayWorld(eyeP, dirs[i], 7.0f, tt, nn)) walls++;
            audio.setReverbAmount(roof && walls >= 2 ? 0.6f : (roof ? 0.35f : 0.15f));
        }
    }
    float sens = 0.0022f * sensScale() * g_set.sens * (aiming ? g_set.scopeSens : 1.0f);       // FOV ratio (viewmodel.cpp, ADS stays multiplicative) x user sensitivity (settings)
    player.yaw -= mouseDX * sens;
    player.pitch -= mouseDY * sens * (g_set.invertY ? -1.0f : 1.0f);
    player.pitch = clampf(player.pitch, -1.52f, 1.52f);

    if(huntOn())huntRotateLocal(-mouseDX*sens,dt);
    if(christmasMoveLocal(dt)||deathRaceMoveLocal(dt)){mouseDX=mouseDY=0;return;}

    const bool refined=refinedMotionEnabled();
    const float lookStep=refined?(dt>0?1.f/(60.f*std::max(dt,1.f/240.f)):0.f):1.f;
    float swayTX = clampf(-mouseDX * lookStep * 0.0011f, -0.055f, 0.055f);
    float swayTY = clampf(mouseDY * lookStep * 0.0008f, -0.04f, 0.04f);
    const float swayBlend=refined?1-std::exp(-14.f*std::max(0.f,dt)):std::min(1.0f, dt * 14.0f);
    vmSwayX = lerpf(vmSwayX, swayTX, swayBlend);
    vmSwayY = lerpf(vmSwayY, swayTY, swayBlend);

    mouseDX = mouseDY = 0;

    if(dshk.on&&(actDown(ACT_FORWARD)||actDown(ACT_BACK)||actDown(ACT_LEFT)||actDown(ACT_RIGHT)||actPressed(ACT_JUMP)))dshkDismount(true);
    if (dshk.on) {      // movement deliberately leaves the mount; looking traverses its 180-degree sector
        dshkClampLook();
        player.vel = Vec3(0, 0, 0);
        player.sprinting = player.walking = false;
        player.crouched = true;
        player.eyeTarget = dshk::EYE; player.eyeV = 0;
        player.eye += (dshk::EYE - player.eye) * std::min(1.0f, dt * 12.0f);
        player.camBob = player.bobAmt = 0;
        updateHealthRegen(dt);
        return;
    }

    const auto* huntPlayer=huntOn()?hunt.find(pvpLocalId()):nullptr;
    const bool disguised=huntPlayer&&huntPlayer->prop>=0;
    // Keep full standing clearance while disguised, including the real prop's
    // wider corners, so returning to human cannot strand the player in a wall.
    const float PR = disguised?.53f:.36f;
    const bool stalker=infectionStalker(pvpLocalId());
    const float HULL_STAND = stalker?INFECTION_STALKER_HEIGHT:1.80f, HULL_CROUCH = stalker?INFECTION_STALKER_HEIGHT:1.25f;
    float ix = float(actDown(ACT_RIGHT))-float(actDown(ACT_LEFT));
    float iz = float(actDown(ACT_FORWARD))-float(actDown(ACT_BACK));
    // Reverse only movement intent during Riot's shared event.
    if(rocketRiotEventActive(RIOT_EVENT_REVERSE_CONTROLS)){ix=-ix;iz=-iz;}
    if(wpnMenuOpen)ix=iz=0;
    if(gameMode==MODE_EXTRACTION)player.rootT=std::max(0.f,exLife.slots[extractionLocalId()].recovery);
    if(player.rootT>0){ix=iz=0;player.vel.x=player.vel.z=0;}
    const bool harpy=infectionFlying(pvpLocalId());
    // Modern controller (M2-M4). Riot / Knockout, infected bodies and MW4_LEGACY_MOTION keep the previous rules.
    const bool modern=modernMotion();
    const bool creature=infectionOn()&&infectionInfected(pvpLocalId())&&!infectionShapeHuman(pvpLocalId());
    const LocoTuning& tune=locoTuning();
    const LocoProfile& gait=locoProfile(curWeapon);
    LocoControl& motion=player.motion;
    const bool jumpHeld=actDown(ACT_JUMP);
    const bool jumpEdge=actPressed(ACT_JUMP)||(jumpHeld&&!motion.jumpWas);
    motion.jumpWas=jumpHeld;
    motion.jumpBuffer=jumpEdge?tune.jumpBuffer+dt:std::max(0.f,motion.jumpBuffer-dt);
    // Holding jump requests the next grounded takeoff; a short tap still uses
    // the modern landing buffer. The grounded gate below prevents air jumps.
    const bool heavy=infectionCarrying(pvpLocalId()); // the Music Box: no sprint, slide, jump or climb
    const bool jump=!heavy&&(jumpHeld||(modern&&motion.jumpBuffer>0));
    const bool sprintDown=actDown(ACT_SPRINT);
    const bool sprintEdge=actPressed(ACT_SPRINT)||(sprintDown&&!motion.sprintWas);
    motion.sprintWas=sprintDown;
    motion.sprintPressAge+=dt;
    bool sprintPress=actPressed(ACT_SPRINT);
    bool tacAsk=false;
    if(modern&&sprintEdge) {
        if(g_set.adsToggle)adsLatch=false;                      // sprinting drops a latched sight
        tacAsk=g_set.autoTacSprint||motion.sprintPressAge<=tune.tacDoubleTap;
        motion.sprintPressAge=0;
        // Toggle sprint: a second press while running upgrades to tactical instead of stopping.
        if(g_set.sprintToggle&&sprintLatch&&player.sprinting&&!motion.tacActive&&motion.tacCharge>=tune.tacMinStart&&gait.tacTime>0) {
            tacAsk=true;sprintPress=false;
        }
    }
    const bool sprintIn=harpy||inputToggled(g_set.sprintToggle,sprintLatch,sprintDown,sprintPress);
    if(tacAsk)motion.tacWanted=true;
    if(!sprintIn&&!g_set.sprintToggle&&motion.sprintPressAge>tune.tacDoubleTap)motion.tacWanted=false;
    if(g_set.sprintToggle&&!sprintIn)motion.tacWanted=false;
    // Fire / ADS intent ends the sprint; the weapon still needs its sprint-out time (updateWeapons).
    bool combat=false;
    if(modern&&!disguised&&state==ST_PLAY&&!wpnMenuOpen&&!upg.open&&!waveSupport.open) {
        const bool adsWanted=g_set.adsToggle?adsLatch!=mousePressed[1]:mouseDown[1];
        combat=adsWanted||mouseDown[0]||mousePressed[0]||fireBufT>0;
    }
    motion.sprintBlockT=combat?tune.sprintResume:std::max(0.f,motion.sprintBlockT-dt);
    if(combat){motion.tacWanted=false;if(g_set.sprintToggle)sprintLatch=false;}
    // Speed multipliers shared by every gait (weapon, mode, water).
    const float weaponMove = weaponMovementMul(weapons[curWeapon], curWeapon);
    const float riotSpeed=rocketRiotMoveScale();
    float moveScale = antiAirHandsBusy() ? .8f : weaponMove;
    if(huntOn())moveScale*=huntMoveScale(pvpLocalId());
    if(infectionOn())moveScale*=pvpm.infectionSpeed(pvpLocalId());
    if(stimT>0)moveScale*=1.14f;
    if(christmasOn())moveScale*=christmas.moveScale(pvpLocalId());
    moveScale*=evoFunSpeed(pvpLocalId())*riotSpeed*trav.speedMul;     // trav: shallow water slowdown (1.0 elsewhere)
    const float sprintTop=gait.sprint*modesSprintMul()*moveScale;
    player.slideCooldown=std::max(0.f,player.slideCooldown-dt);
    player.slideT=std::max(0.f,player.slideT-dt);
    player.slideBuffer=std::max(0.f,player.slideBuffer-dt);
    const float flatSpeed=length(Vec3(player.vel.x,0,player.vel.z));
    const bool slideAllowed=!heavy&&state==ST_PLAY&&player.health>0&&player.onGround&&!huntOn()&&!disguised&&
        !(huntPlayer&&huntPlayer->status==HUNT_DOWNED)&&!player.launch.active&&
        player.rootT<=0&&player.mantleT<=0&&trav.onLadder<0&&!trav.waterAt(player.pos)&&!antiAirHandsBusy()&&!wpnMenuOpen&&(modern||!jump);
    // host stamina rule (match settings): none = always empty, infinite = always full, else a tank of that percent
    const bool endlessStamina=christmasOn()||infectionEndlessStamina(); // overrides the host stamina rule
    if(endlessStamina)player.stamina=1;
    else if(matchApplied.staminaNone()){player.stamina=0;player.staminaDelay=1.f;}
    else if(matchApplied.staminaInfinite())player.stamina=1;
    const float staminaScale=matchApplied.staminaScale();
    const float slideCost=std::min(1.f,.12f*staminaScale);
    if(!slideAllowed||flatSpeed<2.6f)player.slideT=0;
    // Slide cancel: press again, hold-and-release, or jump (the slide-jump keeps the momentum).
    bool slideCancelled=false;
    if(modern&&player.slideT>0) {
        motion.slideAge+=dt;
        const bool held=actDown(ACT_SLIDE);
        if(motion.slideKeyHeld&&held)motion.slideHold+=dt;
        else if(motion.slideKeyHeld){motion.slideKeyHeld=false;slideCancelled=motion.slideHold>=tune.slideCancelHold;}
        if(motion.slideAge>.1f&&(actPressed(ACT_SLIDE)||actPressed(ACT_CROUCH)))slideCancelled=true;
        if(jumpEdge){slideCancelled=true;motion.slideJump=true;}
        if(slideCancelled){player.slideT=0;crouchLatch=false;}
    }
    const bool canBufferSlide=slideAllowed&&iz>.1f&&(modern||!aiming)&&(endlessStamina||!matchApplied.staminaNone());
    if(!canBufferSlide)player.slideBuffer=0;
    else if(actPressed(ACT_SLIDE)&&!player.crouched&&player.slideCooldown<=0&&!slideCancelled)player.slideBuffer=.22f;
    const float slideEntry=modern?sprintTop*tune.slideMinSpeed:4.5f;
    if(player.slideBuffer>0&&sprintIn&&flatSpeed>=slideEntry&&player.stamina>=slideCost&&(!modern||motion.sprintBlockT<=0)) {
        player.slideT=modern?tune.slideTime:.70f;
        player.slideCooldown=modern?tune.slideCooldown:1.15f;
        player.slideBuffer=0;
        player.stamina=std::max(0.f,player.stamina-slideCost);
        player.staminaDelay=1.f;
        if(!mute)audio.play(SND_BODY_SLIDE,.55f*modesStepMul(),0,slideSoundPitch(stepSoundAt(player.pos))*rndRange(.95f,1.05f));
        if(modern) {
            motion.slideAge=motion.slideHold=0;motion.slideKeyHeld=true;
            // Entry boost, never stacking past sprint speed plus the boost.
            const float boosted=std::max(flatSpeed,std::min(flatSpeed+tune.slideBoost,sprintTop+tune.slideBoost));
            player.vel.x*=boosted/flatSpeed;player.vel.z*=boosted/flatSpeed;
        }
    }
    player.slidePose+=(float(player.slideT>0)-player.slidePose)*(1-std::exp(-16.f*dt));
    // The default C binding also serves as a legacy crouch alias. Keep it
    // from dropping the player to crouch speed while a sprint slide builds.
    const int crouchKey=g_set.key[ACT_CROUCH];
    const bool slideOwnsAlias=g_set.key[ACT_SLIDE]==settingsAltKey(ACT_CROUCH)&&
        ((canBufferSlide&&sprintIn)||player.slideT>0||slideCancelled);
    const bool crouchDown=slideOwnsAlias?keys[crouchKey]:actDown(ACT_CROUCH);
    const bool crouchPressed=slideOwnsAlias?pressed[crouchKey]:actPressed(ACT_CROUCH);
    bool wantCrouch=inputToggled(g_set.crouchToggle,crouchLatch,crouchDown,crouchPressed&&!slideCancelled);
    if(motion.slideJump){wantCrouch=false;crouchLatch=false;}
    if(player.slideT>0||infectionGrappleTucked(pvpLocalId()))wantCrouch=true;
    if (!wantCrouch && player.crouched) {
        // only stand up when there is headroom for the standing hull
        float ceil = ceilingHeightAt(player.pos.x, player.pos.z, PR, player.pos.y + 0.05f);
        if (ceil - player.pos.y < HULL_STAND) wantCrouch = true;
    }
    if(huntOn()){const auto* p=hunt.find(pvpLocalId());if(p&&p->status==HUNT_DOWNED)wantCrouch=true;}
    if(disguised)wantCrouch=false;
    player.crouched = wantCrouch;
    const float hull = wantCrouch ? HULL_CROUCH : HULL_STAND;
    player.eyeTarget = disguised ? huntPropHeight(huntPlayer->prop)+.12f : wantCrouch ? (player.slideT>0?.86f:1.12f) : 1.70f;
    if(infectionFlying(pvpLocalId()))player.eyeTarget=infectionHarpyEye(!player.onGround);
    if(stalker)player.eyeTarget=INFECTION_STALKER_EYE;
    if(huntOn()){const auto* p=hunt.find(pvpLocalId());if(p&&p->status==HUNT_DOWNED)player.eyeTarget=.56f;}
    if(evoFunBodyScale(pvpLocalId())<1)player.eyeTarget=std::max(.82f,player.eyeTarget*.62f);   // pocket size: a lower view, the walking body stays the same
    // M5: standing, crouching and sliding take a fixed time. Other eye targets (downed, flying) keep the spring.
    if(modern&&!disguised&&!(huntOn()&&hunt.find(pvpLocalId())&&hunt.find(pvpLocalId())->status==HUNT_DOWNED)) {
        if(player.eyeTarget!=motion.eyeGoal){motion.eyeGoal=player.eyeTarget;motion.eyeFrom=player.eye;motion.eyeAge=0;}
        motion.eyeAge+=dt;
        const float u=clampf(motion.eyeAge/tune.crouchTime,0.f,1.f),before=player.eye;
        player.eye=lerpf(motion.eyeFrom,player.eyeTarget,u*u*(3-2*u));
        player.eyeV=u<1&&dt>0?(player.eye-before)/dt:0.f;
    } else {   // critically damped spring: eases in and out of the crouch instead of an exponential snap
        motion.eyeGoal=-1;
        if(refined)stepHandlingSpring(player.eye,player.eyeV,player.eyeTarget,15.f,dt,1.f);
        else {
        const float w = 15.0f;
        float h = std::min(dt, 0.033f);
        float acc = w * w * (player.eyeTarget - player.eye) - 2.0f * w * player.eyeV;
        player.eyeV += acc * h;
        player.eye += player.eyeV * h;
        }
        if (std::fabs(player.eyeTarget - player.eye) < 0.0005f && std::fabs(player.eyeV) < 0.01f) { player.eye = player.eyeTarget; player.eyeV = 0.0f; }
    }

    Vec3 fwd(-std::sin(player.yaw), 0, -std::cos(player.yaw));
    Vec3 right(std::cos(player.yaw), 0, -std::sin(player.yaw));
    Vec3 wish = fwd * iz + right * ix;
    if (length2(wish) > 1.0f) wish = normalize(wish);

    if (g_set.sprintToggle && (iz <= 0.1f && player.onGround && length2(Vec3(player.vel.x, 0, player.vel.z)) < 0.25f && sprintAge > 0.25f)) sprintLatch = false;   // stopped: the latch ends (a press while standing waits for forward)
    sprintAge = sprintLatch ? (iz > 0.1f ? sprintAge + dt : sprintAge) : 0.0f;
    bool wantSprint = sprintIn && !heavy && !antiAirHandsBusy() && iz > 0.1f && !aiming && !wantCrouch && player.stamina > 0.04f && player.rootT <= 0.0f &&
        (!modern || motion.sprintBlockT <= 0.0f);
    if (g_set.sprintToggle && (aiming || (wantCrouch&&player.slideT<=0) || player.stamina <= 0.04f)) sprintLatch = false;
    const bool wasSprinting = player.sprinting;
    player.sprinting = wantSprint && length2(wish) > 0.01f;
    if (g_set.autoTacSprint && player.sprinting && !wasSprinting) motion.tacWanted = true;
    // Tactical sprint: limited charge; a reload (or pressing reload) drops back to a normal sprint.
    if (actPressed(ACT_RELOAD)) motion.tacWanted = false;
    const bool tac = locoTacStep(motion, modern && player.sprinting && !weapons[curWeapon].reloading && !disguised && !trav.waterAt(player.pos),
                                 gait.tacTime, dt, tune);

    if (player.sprinting) {
        player.stamina = std::max(0.0f, player.stamina - dt * 0.115f * staminaScale);
        player.staminaDelay = 1.0f;
    } else {
        player.staminaDelay = std::max(0.0f, player.staminaDelay - dt);
        if (player.staminaDelay <= 0) player.stamina = std::min(1.0f, player.stamina + dt * 0.16f * staminaScale);
    }
    if (endlessStamina) player.stamina = 1;
    else if (matchApplied.staminaNone()) player.stamina = 0;
    else if (matchApplied.staminaInfinite()) player.stamina = 1;

    // ---- Source/CS-style movement (metres, seconds) ----
    bool walk = (keys[VK_MENU] || (actDown(ACT_SPRINT) && iz <= 0.1f)) && !wantCrouch && !player.sprinting;
    player.walking = walk;
    float maxSpeed;
    if (modern) {
        const float dir = locoDirScale(ix, iz, tune);
        if (wantCrouch) maxSpeed = (aiming ? std::min(gait.crouch, gait.ads) : gait.crouch) * dir;
        else if (player.sprinting) maxSpeed = (tac ? gait.tac : gait.sprint) * modesSprintMul();
        else if (aiming) maxSpeed = gait.ads * dir;
        else if (walk) maxSpeed = gait.walk * tune.slowWalk * dir;
        else maxSpeed = gait.walk * dir;
    } else {
        maxSpeed = creature ? tune.infectedWalk : 5.3f;
        if (wantCrouch) maxSpeed = creature ? tune.infectedCrouch : 2.6f;
        else if (player.sprinting) maxSpeed = (creature ? tune.infectedSprint : 7.9f) * modesSprintMul();
        else if (aiming) maxSpeed = creature ? tune.infectedAds : 3.2f;
        else if (walk) maxSpeed = creature ? tune.infectedSlowWalk : 2.9f;
    }
    maxSpeed *= moveScale;
    motion.landSlowT = std::max(0.f, motion.landSlowT - dt);
    if (modern && motion.landSlowT > 0) maxSpeed *= 1 - motion.landPenalty * motion.landSlowT / tune.landTime;      // M5: landing slowdown
    if (infectionOn()) {
        if(stalker&&pvpm.find(pvpLocalId())->infection.stalker.phase==IS_RECOVERY)maxSpeed*=.35f;
        if (infectionBraced()) maxSpeed=0;
        if (infectionInfected(pvpLocalId()) && meleeTimer > 0)
            maxSpeed *= infectionLunge ? (meleeStruck ? .50f : .57f) : (meleeStruck ? .84f : .68f);
    }
    if(nightCityVaultMove(dt,wish)){updateLocomotion(dt);updateHealthRegen(dt);return;}
    if(infectionStalkerMove(dt,wish)){updateLocomotion(dt);updateHealthRegen(dt);return;}
    if (updateTraversal(dt, iz, wantCrouch, actPressed(ACT_JUMP))) {   // ladders, kill volumes, water
        if (player.launch.active) rpg::launchLand(player.launch, 0.0f, rpg::config());
        updateLocomotion(dt);
        updateHealthRegen(dt);
        return;
    }

    if(infectionGrappleMove(dt,wish)){updateLocomotion(dt);updateHealthRegen(dt);return;}

    // ---- C2 / M5: mantle (up to 2.0 m, high ledges in two stages) and sprint vault of low cover (findMantle in collision.cpp)
    player.mantleCd = std::max(0.0f, player.mantleCd - dt);
    if (!harpy && !disguised && !heavy && player.mantleT <= 0.0f && player.mantleCd <= 0.0f && !player.launch.active && iz > 0.1f && !wantCrouch && player.rootT <= 0.0f && state == ST_PLAY &&
        ((player.onGround && actPressed(ACT_JUMP)) || (!player.onGround && actDown(ACT_JUMP) && player.vel.y > -4.0f))) {
        Vec3 mTo; float mTop = 0.0f;
        int kind = -1;
        // A sprinter reaches further for low cover and clears it without stopping.
        if (modern && player.sprinting && player.onGround) {
            for (int reach = 0; reach <= 7; reach++) {      // 0.1 m steps: the window beside a wall is narrow
                const float ahead = reach * .10f;
                const Vec3 probe = player.pos + fwd * ahead;
                if (ahead > 0 && circleBlocked(probe.x, probe.z, probe.y, PR, 1.8f, STEP_HEIGHT)) break;
                if (findMantle(probe, player.yaw, mTo, mTop) && mTo.y <= player.pos.y + STEP_HEIGHT && mTop - player.pos.y <= MANTLE_MAX_H) { kind = MK_VAULT; break; }
            }
        }
        if (kind < 0 && findMantle(player.pos, player.yaw, mTo, mTop)) kind = mTop - player.pos.y > MANTLE_MAX_H ? MK_HIGH : MK_CLIMB;
        if (kind >= 0) {
            const Vec3 across(mTo.x - player.pos.x, 0, mTo.z - player.pos.z);
            player.mantleDur = kind == MK_HIGH ? tune.mantleHighTime
                             : kind == MK_VAULT ? clampf(length(across) / std::max(1.f, sprintTop), tune.vaultMinTime, tune.vaultMaxTime)
                             : mantleDuration(mTop - player.pos.y);     // 0.36 s for a low ledge .. 0.52 s for a 1.25 m one
            player.mantleT = player.mantleDur;
            player.mantleFrom = player.pos; player.mantleTo = mTo;
            motion.mantleKind = kind; motion.mantleTop = mTop;
            player.vel = Vec3(0, 0, 0); player.onGround = false;
            motion.jumpBuffer = 0; motion.slideJump = false;
            audio.play(SND_MANTLE, 0.55f*modesStepMul(), rndRange(-0.05f, 0.05f), kind==MK_VAULT?1.15f:kind==MK_HIGH?.9f:1.f);
        }
    }
    if (player.mantleT > 0.0f) {
        player.mantleT = std::max(0.0f, player.mantleT - dt);
        float t = 1.0f - player.mantleT / player.mantleDur;
        float yv, hv;
        locoMantleCurve(motion.mantleKind, t, yv, hv);
        player.pos.x = lerpf(player.mantleFrom.x, player.mantleTo.x, hv);
        player.pos.z = lerpf(player.mantleFrom.z, player.mantleTo.z, hv);
        player.pos.y = motion.mantleKind == MK_VAULT
            ? lerpf(player.mantleFrom.y, player.mantleTo.y, hv) + std::max(0.f, motion.mantleTop + .06f - player.mantleFrom.y) * yv
            : lerpf(player.mantleFrom.y, player.mantleTo.y, yv);
        player.vel = Vec3(0, 0, 0);
        if (player.mantleT <= 0.0f) {
            player.pos = player.mantleTo;
            player.onGround = true;
            player.mantleCd = 0.35f;
            if (motion.mantleKind == MK_VAULT) {          // keep running out of a vault
                const Vec3 across(player.mantleTo.x - player.mantleFrom.x, 0, player.mantleTo.z - player.mantleFrom.z);
                if (length2(across) > .01f) player.vel = normalize(across) * sprintTop;
                player.landDipV += 1.2f;
            } else player.landDipV += 2.5f;
            if (!mute) audio.play((SoundId)stepSoundAt(player.pos), 0.30f, 0.0f, rndRange(0.85f, 0.95f));
        }
        updateLocomotion(dt);
        updateHealthRegen(dt);
        return;
    }

    const float GRAVITY = 20.0f*evoFunGravity(pvpLocalId())*rocketRiotGravityScale()*(harpy?INFECTION_HARPY_GRAVITY:1.f), JUMP_SPEED = harpy?INFECTION_HARPY_JUMP*(pvpm.infectionSilenced(pvpLocalId())?.42f:1.f):modern?tune.jumpSpeed:rocketRiotJumpSpeed();
    const float grip = evoFunGrip(pvpLocalId());          // ice shoes, slippery floor
    const float GROUND_ACCEL = (modern?tune.accel:refined?10.0f:6.0f)*(grip<1?.28f:1.f), AIR_ACCEL = harpy?3.8f:12.0f, AIR_WISH_CAP = harpy?maxSpeed:0.76f;
    const auto* movementActor=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    const bool runner=movementActor&&movementActor->team==INFECTION_INFECTED&&movementActor->infection.kind==INFECTION_RUNNER;
    const float FRICTION = (modern?tune.friction:refined?8.5f:6.0f)*grip, STOP_SPEED = modern?tune.stopSpeed:1.9f*riotSpeed, MAX_AIR_SPEED = (runner?16.1f:knockoutOn()?16.f:11.5f)*riotSpeed;
    // fall damage: fallDamage() in collision.h (C6)

    float wishLen = std::min(1.0f, length(wish));
    Vec3 wishDir = wishLen > 0.001f ? wish / length(wish) : Vec3(0, 0, 0);
    float wishSpeed = wishLen * maxSpeed * rpg::controlScale(player.launch, rpg::config());   // RPG launch: reduced air control, recovery ramp

    const auto* chaosPlayer=pvpm.find(pvpLocalId());
    const float padImpulse=player.rootT<=0?evolutionChaosPadImpulse(pvpLocalId(),chaosPlayer?chaosPlayer->life:0,player.pos,player.onGround):0;
    if(padImpulse>0){player.vel.y=padImpulse;player.onGround=false;}
    const float bounce=rocketRiotBounceImpulse(pvpLocalId(),chaosPlayer?chaosPlayer->life:0,player.pos,player.onGround);
    if(bounce>0) {
        player.vel.y=bounce;player.onGround=false;player.mantleCd=std::max(player.mantleCd,.22f);
        audio.play(SND_JUMP,.30f,0,1.1f);
    }
    evoFunMove(dt,jumpEdge,jumpHeld,JUMP_SPEED);
    // jump (before friction so chained hops keep their speed, like Source)
    if (jump && player.onGround && player.rootT <= 0.0f) {
        float hs = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
        // take-off speed cap (anti-bhop runaway); a slide-jump carries its momentum
        float cap = !modern ? std::max(maxSpeed, 5.3f) * 1.12f : motion.slideJump ? sprintTop + tune.slideBoost : std::max(maxSpeed, gait.walk) * 1.05f;
        if (hs > cap) { player.vel.x *= cap / hs; player.vel.z *= cap / hs; }
        player.vel.y = JUMP_SPEED;
        player.onGround = false;
        motion.jumpBuffer = 0;
        audio.play(SND_JUMP, 0.34f, rndRange(-0.05f, 0.05f), rndRange(0.96f, 1.05f));
    }

    motion.slideJump = false;

    // Jump/traversal input was consumed once above. Substep only locomotion and
    // collision; blast flight retains its existing dedicated substep solver.
    const int motionSteps=refined&&!player.launch.active?clampInt(int(std::ceil(std::max(0.f,dt)*120.f)),1,12):1;
    const float motionDt=dt/motionSteps;
    for(int motionStep=0;motionStep<motionSteps;motionStep++) {
    const float dt=motionDt;
    if (player.onGround) {
        float spd = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
        if (spd < 0.05f) {
            player.vel.x = player.vel.z = 0;
        } else {
            // Modern: never let the stop floor out-brake a slow wish speed (LMG backpedal while aiming).
            const float floorSpeed = modern && wishSpeed > 0 ? std::min(STOP_SPEED, wishSpeed) : STOP_SPEED;
            const float drop = std::max(spd, floorSpeed) * (player.slideT>0?1.45f:FRICTION) * dt;
            float speed=std::max(0.f,spd-drop);
            if(modern&&player.slideT>0) {
                const Vec3 along=Vec3(player.vel.x,0,player.vel.z)/spd;
                const auto floorAt=[&](float d){return groundHeightAt(player.pos.x+along.x*d,player.pos.z+along.z*d,.05f,player.pos.y,STEP_HEIGHT);};
                const float slope=(floorAt(.35f)-floorAt(-.35f))/.7f;
                speed=locoSlideSpeed(spd,slope,dt,tune);
                if(slope<-.08f&&motion.slideAge<tune.slideMaxTime)player.slideT+=dt;      // downhill keeps the slide alive
            }
            if(player.slideT>0) {
                Vec3 direction=Vec3(player.vel.x,0,player.vel.z)/spd;
                if(dot(direction,wishDir)>0)
                    direction=normalize(lerp(direction,wishDir,std::min(.10f,1.5f*dt)));
                player.vel.x=direction.x*speed;
                player.vel.z=direction.z*speed;
            } else {
                player.vel.x*=speed/spd;
                player.vel.z*=speed/spd;
            }
        }
        float cur = player.vel.x * wishDir.x + player.vel.z * wishDir.z;
        float add = wishSpeed - cur;
        if (add > 0.0f && player.slideT<=0) {
            // The selected speed already includes weapon, mode and water
            // modifiers. Driving sprint from the walk speed made friction
            // prevent it from reaching its intended top speed.
            const float drive=refined?wishSpeed:5.3f*weaponMove*evoFunSpeed(pvpLocalId())*riotSpeed;
            float a = std::min(add, GROUND_ACCEL * drive * dt);
            player.vel.x += wishDir.x * a;
            player.vel.z += wishDir.z * a;
        }
    } else if (modern && !player.launch.active) {
        locoAirControl(player.vel, wishDir, wishSpeed, dt, tune);      // steering only, no air-strafe gain
        float spd = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
        if (spd > MAX_AIR_SPEED) { player.vel.x *= MAX_AIR_SPEED / spd; player.vel.z *= MAX_AIR_SPEED / spd; }
    } else {
        float cur = player.vel.x * wishDir.x + player.vel.z * wishDir.z;
        float add = std::min(wishSpeed, AIR_WISH_CAP) - cur;
        if (add > 0.0f) {
            float a = std::min(add, AIR_ACCEL * wishSpeed * dt);
            player.vel.x += wishDir.x * a;
            player.vel.z += wishDir.z * a;
        }
        float spd = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
        if (spd > MAX_AIR_SPEED && !player.launch.active) { player.vel.x *= MAX_AIR_SPEED / spd; player.vel.z *= MAX_AIR_SPEED / spd; }
    }

    if (player.launch.active) {
        rpgMoveLaunched(dt, hull, PR);    // blast launch: substepped flight, wall bounce, landing (rpg_game.cpp)
    } else {
    // horizontal collision (steps up to STEP_HEIGHT on the ground, almost none in the air)
    Vec3 delta(player.vel.x * dt, 0, player.vel.z * dt);
    Vec3 before = player.pos;
    moveCircle(player.pos, PR, delta, hull, player.onGround ? STEP_HEIGHT : AIR_STEP_HEIGHT);
    clampToWorld(player.pos);
    if (dt > 0.0f) {
        // lose velocity that was absorbed by walls
        if (std::fabs(player.pos.x - before.x) < std::fabs(delta.x) - 1e-4f) player.vel.x = (player.pos.x - before.x) / dt;
        if (std::fabs(player.pos.z - before.z) < std::fabs(delta.z) - 1e-4f) player.vel.z = (player.pos.z - before.z) / dt;
    }
    if(player.onGround&&player.health>0&&player.rootT<=0) {
        const Vec3 quake=rocketRiotQuakeVelocity();
        if(length2(quake)>0){moveCircle(player.pos,PR,quake*dt,hull,STEP_HEIGHT);clampToWorld(player.pos);}
    }

    // vertical: stick to stairs/ramps on the ground, gravity/landing in the air
    if (player.onGround) {
        float g = groundHeightAt(player.pos.x, player.pos.z, PR, player.pos.y, STEP_HEIGHT);
        float diff = g - player.pos.y;
        if (diff >= -STEP_HEIGHT) {
            if (std::fabs(diff) > 0.06f) player.camStep = clampf(player.camStep - diff, -0.7f, 0.7f);
            player.pos.y = g;
            player.vel.y = 0.0f;
        } else {
            player.onGround = false;   // walked off a ledge
            player.vel.y = 0.0f;
        }
    }
    if (!player.onGround) {
        player.vel.y = std::max(rocketRiotGravityScale()<1?-8.5f:-40.f, player.vel.y - GRAVITY * dt);
        float newY = player.pos.y + player.vel.y * dt;
        if (player.vel.y > 0.0f) {
            float ceil = ceilingHeightAt(player.pos.x, player.pos.z, PR, player.pos.y + 0.05f);
            if (newY + hull > ceil) {
                newY = std::max(player.pos.y, ceil - hull);
                player.vel.y = 0.0f;
            }
        }
        float gA = groundHeightAt(player.pos.x, player.pos.z, PR, player.pos.y, AIR_STEP_HEIGHT);
        if (player.vel.y <= 0.0f && newY <= gA) {
            float impact = -player.vel.y;
            if (impact > 3.0f) player.landDipV += std::min(0.22f, impact * 0.013f) * 22.0f;     // kicks the camera spring (smooth dip)
            if (impact > 2.5f) {
                float lv = clampf(0.16f + impact * 0.045f, 0.2f, 0.95f);              // louder the harder you land
                audio.play(SND_LAND, lv, 0.0f, rndRange(0.94f, 1.06f));
                audio.play((SoundId)stepSoundAt(player.pos), lv * 0.55f, 0.0f, rndRange(0.85f, 0.95f));
            }
            if (impact > FALL_SAFE_SPEED && !rocketArenaOn() && !infectionNoFallDamage() && !evoFunSoftLanding(pvpLocalId()) && !flint::fallProtected(flintFallProtectT, impact))
                damagePlayer(fallDamage(impact), player.pos + Vec3(0, 0.1f, 0));
            if (modern) {
                const float penalty = locoLandPenalty(impact, tune);
                if (penalty > motion.landPenalty * motion.landSlowT / tune.landTime) { motion.landPenalty = penalty; motion.landSlowT = tune.landTime; }
            }
            newY = gA;
            player.vel.y = 0.0f;
            player.onGround = true;
        }
        player.pos.y = newY;
    }
    }
    if(player.slideT>0&&(!player.onGround||player.vel.x*player.vel.x+player.vel.z*player.vel.z<2.6f*2.6f))
        player.slideT=0;
    if(player.health<=0)break;
    }
    player.camStep *= std::exp(-14.0f * dt);
    if (std::fabs(player.camStep) < 0.001f) player.camStep = 0.0f;
    {   // landing dip: a slightly under-damped spring, so the camera sinks and recovers smoothly instead of snapping
        if(refined) {
            stepHandlingSpring(player.landDip,player.landDipV,0.f,16.f,dt,.62f);
            player.landDip=clampf(player.landDip,-.06f,.26f);
        } else {
        const float w = 16.0f, z = 0.62f;
        float h = std::min(dt, 0.033f);
        float acc = -w * w * player.landDip - 2.0f * z * w * player.landDipV;
        player.landDipV += acc * h;
        player.landDip = clampf(player.landDip + player.landDipV * h, -0.06f, 0.26f);
        }
        if (std::fabs(player.landDip) < 0.0004f && std::fabs(player.landDipV) < 0.01f) { player.landDip = 0.0f; player.landDipV = 0.0f; }
    }

    updateLocomotion(dt);
    updateHealthRegen(dt);      // hud_fx.cpp: per-mode regen rule
}

void Game::updateLocomotion(float dt) {
    const float hspeed = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    if (player.onGround && hspeed > 0.6f && player.slideT<=0) {
        player.bobPhase += hspeed * dt * 1.45f;
        player.bobAmt = lerpf(player.bobAmt, player.sprinting ? 1.5f : 1.0f, refinedMotionEnabled()?1-std::exp(-8.f*std::max(0.f,dt)):std::min(1.0f, dt * 8.0f));
        // footsteps are locked to the bob: the head is lowest (foot plant) at bobPhase = 3pi/4 + k*pi
        int stepIdx = (int)std::floor((player.bobPhase - 2.3562f) / PI);
        if (stepIdx != player.bobStepIdx) {
            if (stepIdx > player.bobStepIdx && state == ST_PLAY && audio.ready()) {
                bool quiet = player.crouched || player.walking;
                float vol = (quiet ? 0.17f : player.motion.tacActive ? 0.60f : player.sprinting ? 0.50f : 0.36f) * modesStepMul();
                float pan = ((stepIdx & 1) ? 0.07f : -0.07f);                          // alternate feet
                float surfaceGain;
                const auto sound=(SoundId)infectionStepSound(player.pos,surfaceGain);
                audio.play(sound,vol*surfaceGain*infectionArenaMask(player.pos),pan,rndRange(0.94f,1.06f));
            }
            player.bobStepIdx = stepIdx;
        }
    } else {
        // in the air (or standing still) the bob dies away fast
        const float rate=player.onGround?6.f:12.f;
        player.bobAmt = lerpf(player.bobAmt, 0.0f, refinedMotionEnabled()?1-std::exp(-rate*std::max(0.f,dt)):std::min(1.0f,dt*rate));
    }
    {   // camera-only bob amplitude: follows speed smoothly, nothing in the air, calmer when aiming down sights / crouched
        float target = player.onGround&&player.slideT<=0 ? clampf(hspeed / 5.3f, 0.0f, 1.3f) : 0.0f;
        if (hspeed < 0.6f) target = 0.0f;
        if (player.crouched) target *= 0.7f;
        target *= 1.0f - 0.65f * adsT;
        player.camBob += (target - player.camBob) * (1.0f - std::exp(-dt * (target > player.camBob ? 7.0f : 12.0f)));
    }
    {   // subtle roll into strafing (zero while aiming / airborne ramps down)
        Vec3 rgt(std::cos(player.yaw), 0, -std::sin(player.yaw));
        float lat = player.vel.x * rgt.x + player.vel.z * rgt.z;
        float rt = clampf(lat / 5.3f, -1.2f, 1.2f) * 0.017f * (1.0f - 0.75f * adsT) * (player.onGround ? 1.0f : 0.5f);
        rt += std::cos(player.bobPhase) * (infectionCarrying(pvpLocalId()) ? .021f : .0025f) * player.camBob * (1.0f - adsCurve(adsT)); // a heavy load sways
        rt += rocketRiotQuakeRoll();
        rt *= g_set.fxScale;                                                         // C13
        player.camRoll += (rt - player.camRoll) * (1.0f - std::exp(-dt * 9.0f));
    }
}

void Game::updateWeapons(float dt) {
    // A charge lives from one frame to the next only while the trigger is read below. A frame that returns early
    // (command wheel, vehicle seat, healing ..) drops it, so it cannot go off by itself afterwards.
    const int chargedWeapon = curWeapon;
    const float heldCharge = weapons[curWeapon].charge;
    weapons[curWeapon].charge = 0.0f;
    if (infectionOn()) {
        if (pressed['F'] && state == ST_PLAY && !infectionInfected(pvpLocalId())) toggleFlashlight();
        infectionClassInput();
        infectionFieldInput();
        if (infectionBraced() || infectionCarrying(pvpLocalId())) {
            meleeTimer=0;
            reloadCancel(weapons[curWeapon]);
            aiming=adsLatch=false;
            adsT=scopeFade=0;
            updateViewmodel(dt);
            return;
        }
    }
    if(christmasOn()&&!christmasSanta()){
        const auto* cp=christmas.find(pvpLocalId());
        const bool usable=cp&&cp->connected&&cp->status==CHRISTMAS_ALIVE&&cp->cookieGun>0&&
            cp->gunReload<=0&&christmas.phase==CHRISTMAS_ACTIVE&&!christmas.paused&&state==ST_PLAY&&
            (!net.active()||net.isHost()||christmasStructures.ready);
        const bool adsIn=inputToggled(g_set.adsToggle,adsLatch,mouseDown[1],mousePressed[1]);
        aiming=usable&&adsIn;if(!usable)adsLatch=false;
        adsT+=(float(aiming)-adsT)*(1-std::exp(-dt*14));
        vm.fovBase+=(g_set.fov-vm.fovBase)*(1-std::exp(-dt*10));
        vm.zoomFov=std::max(45.f,g_set.fov-12.f);vm.scoped=false;scopeFade=0;
        player.recoilPitch*=std::exp(-dt*10);player.recoilYaw*=std::exp(-dt*10);
        vmKick*=std::exp(-dt*13);flashBlind=std::max(0.f,flashBlind-dt);
        vmFlash=muzzleLightT=0;wheelQueue=0;return;
    }
    if(christmasOn()){
        if(christmas.stage!=CHRISTMAS_HUNT&&!christmasWeaponAllowed(pvpLocalId(),curWeapon))curWeapon=lastWeapon=christmas.stage==CHRISTMAS_SIEGE?W_M4:W_DEAGLE;
        weapons[curWeapon].reserve=weaponMaxReserve(weapons[curWeapon],curWeapon);
    }
    rocketRiotUpdate(dt);
    if(coopTactics.wheel){aiming=adsLatch=false;updateAds(dt);return;}
    if(antiAirHandsBusy()) {
        antiAirInput(dt);adsLatch=cooking=false;adsT=scopeFade=0;vm.scoped=false;
        wheelQueue=0;return;
    }
    if(!antiAirHandsBusy()&&antiAir.equipBlend>.02f) {
        aiming=adsLatch=cooking=false;adsT=scopeFade=0;vm.scoped=false;
        flashBlind=std::max(0.f,flashBlind-dt);wheelQueue=0;return;
    }
    if(gunshipOperator(gunshipLocalId())) {
        aiming=adsLatch=cooking=false;updateAds(dt);flashBlind=std::max(0.f,flashBlind-dt);
        wheelQueue=0;return;
    }
    // Free-roam training keeps reload timing/magazines real without running out of reserve.
    // PvP uses MODE_PRACTICE internally; it must retain its finite combat ammunition.
    if(gameMode==MODE_PRACTICE&&!pvpm.active&&!net.active())for(int i=0;i<WEAPON_COUNT;i++)weapons[i].reserve=weaponMaxReserve(weapons[i], i);

    if(gameMode==MODE_EXTRACTION) {
        const auto& self=exLife.slots[extractionLocalId()];
        if(!extractionActive(extractionLocalId())||self.recovery>0||
           (keys['H']&&self.kits>0&&self.health<100)||(keys['F']&&reviveNearIdx()>=0)) {
            aiming=false;adsLatch=false;updateAds(dt);updateViewmodel(dt);return;
        }
    }
    if(gameMode==MODE_EXTRACTION) { g_upgLocal=UpgLevels(); for(auto& w:weapons) w.grip=false; }
    // Settings can change the operator while paused. Never keep another operator's signature equipped or queued.
    if(huntOn()&&(!huntCanAct(pvpLocalId())||disguiseBlocksCombat(hunt,pvpLocalId()))){
        aiming=false;adsLatch=false;adsT=scopeFade=0;wpnMenuOpen=false;actQueue=ActionQueue();
        mouseDown[0]=mousePressed[0]=mousePressed[1]=false;
        // A live prop uses held RMB to turn; it still cannot aim or fire.
        if(!huntCanAct(pvpLocalId())||!huntPlayerDisguised(hunt,pvpLocalId()))mouseDown[1]=false;
        vmFlash=muzzleLightT=0;updateAds(dt);updateViewmodel(dt);return;
    }
    if (infectionOn() && (!infectionCanFight() || infectionInfected(pvpLocalId()))) {
        aiming = adsLatch = false;
        adsT = scopeFade = 0;
        if (infectionCanFight()&&!infectionShapePacified(pvpLocalId())) {
            const bool teleportInput=infectionStalkerAttackInput()||infectionTeleportAttackInput()||infectionSpitHandsBusy();
            if (!teleportInput && (actPressed(ACT_KNIFE) || (mousePressed[0] && !mouseDown[0]))) {
                infectionLunge=false;
                melee();
            }
            if (!teleportInput && mousePressed[0] && mouseDown[0] && gameTime>=infectionAttackAt && meleeTimer<=0)
                infectionAttackCharge=std::max(dt,.001f);
            else if (!teleportInput && infectionAttackCharge>0) infectionAttackCharge+=dt;
            if (!teleportInput && infectionAttackCharge>0 && (!mouseDown[0] || infectionAttackCharge>=infectionConfig().lungeCharge)) {
                infectionLunge=mouseDown[0] && player.onGround;
                infectionAttackCharge=0;
                melee();
                if (infectionLunge && meleeTimer>0) audio.play(SND_ZOMBIE_GROWL,.62f,0,.82f);
            }
            if (meleeTimer > 0) {
                const float previous=meleeDur-meleeTimer;
                meleeTimer = std::max(0.f, meleeTimer - dt);
                const float age=meleeDur-meleeTimer;
                const float contact=infectionLocalClass().windup;
                const float moveAt=contact*.61f;
                if (infectionLunge && !meleeStruck && age>moveAt) {
                    const auto progress=[&](float t){return clampf((t-moveAt)/(contact-moveAt),0,1);};
                    const float advance=1.44f*(progress(age)-progress(previous));
                    const Vec3 jump(-std::sin(player.yaw),0,-std::cos(player.yaw));
                    const int steps=std::max(1,(int)std::ceil(advance/.24f));
                    for (int i=0;i<steps;++i) moveCircle(player.pos,.36f,jump*(advance/steps),1.75f);
                    if (previous<=moveAt && player.onGround) {
                        player.vel.y=2.55f;
                        player.onGround=false;
                    }
                }
                if (!meleeStruck && age >= contact) {
                    meleeStruck = true;
                    if (infectionLunge && net.active()) netPushLocal();
                    if (infectionDoorNear(player.pos)>=0) infectionWorldSend('J');
                    audio.play(SND_KNIFE, .55f, 0, .82f);
                    meleeStrike();
                }
            }
        }
        updateViewmodel(dt);
        return;
    }
    if (!pvpEvolutionAllowedWeapon(curWeapon)) {
        if(rocketArenaOn()){rocketRiotLoadout();}
        else if(worldWarOn()){worldWarLoadout();}
        else if(pvpEvolutionOn()){pvpEvolutionSyncLoadout();}
        else {
        if(curWeapon>=0 && curWeapon<WEAPON_COUNT) reloadCancel(weapons[curWeapon]);
        curWeapon = lastWeapon = loadoutCarryActive() ? carry.guns[0] : W_M4; actQueue = ActionQueue();
        aiming = false; adsT = scopeFade = 0; vm.poseValid = false;
        }
    }
    WeaponState& w = weapons[curWeapon];
    const WeaponDef& def = WEAPONS[curWeapon];
    // The Evolution launcher stage must remain playable after missed shots.
    // Replenish reserve only: the chamber, reload animation and fire rate stay real.
    // Death Race: nothing ever reloads; launchers are only limited by their two shots per lap.
    if(deathRaceOn()&&(def.kind==0||def.kind==2)){if(w.reloading)reloadCancel(w);w.mag=weaponMagSize(w,curWeapon);}
    if((infectionOn() && !infectionInfected(pvpLocalId()))||deathRaceOn())w.reserve=weaponMaxReserve(w,curWeapon);
    else if(rocketArenaOn())w.reserve=32;
    else if(pvpEvolutionOn()&&def.kind==2)w.reserve=weaponMaxReserve(w,curWeapon);
    // Evolution has no pickups and no second gun: a firearm that is completely dry gets one magazine to reload.
    else if(pvpEvolutionOn()&&def.kind==0&&w.mag<=0&&w.reserve<=0)w.reserve=weaponMagSize(w,curWeapon);

    if (!vm.dbgInit) {      // debug hooks: MW4_RELOADT=0..1 freezes the reload at that fraction, MW4_VMDBG=nofire,sprint
        vm.dbgInit = true;
        const char* e = getenv("MW4_RELOADT");
        if (e && *e) vm.dbgReload = clampf((float)atof(e), 0.0f, 1.0f);
        const char* ea = getenv("MW4_ADS");
        if (ea && *ea) vm.dbgAds = clampf((float)atof(ea), 0.0f, 1.0f);
        const char* vv = getenv("MW4_VMVIEW");
        if (vv && *vv) { float a = 0, dd = 1.2f; sscanf(vv, "%f,%f", &a, &dd); vm.dbgView = true; vm.dbgViewAng = deg2rad(a); vm.dbgViewDist = dd; }
        const char* f = getenv("MW4_VMDBG");
        if (f) {
            if (strstr(f, "nofire")) vm.dbgFlags |= 1;
            if (strstr(f, "sprint")) vm.dbgFlags |= 2;
            if (strstr(f, "wall")) vm.dbgFlags |= 4;
            if (strstr(f, "pull")) vm.dbgFlags |= 8;     // demo: also pull the trigger on semi-auto weapons
            if (strstr(f, "knife")) {
                vm.dbgFlags |= strstr(f, "knife2") ? 32 : 16;
                const char* c = strchr(strstr(f, "knife"), ':');
                if (c) vm.dbgMeleeF = clampf((float)atof(c + 1), 0.0f, 0.999f);
            }
        }
    }
    if (vm.dbgFlags & 1) mouseDown[0] = false;
    if (vm.dbgFlags & 8) mousePressed[0] = true;
    if (vm.dbgFlags & 2) player.sprinting = true;
    if (vm.dbgReload >= 0.0f && (def.kind == 0 || def.kind == 2)) reloadDebugFreeze(w, curWeapon, w.mag <= 0, vm.dbgReload);

    w.cooldown = std::max(0.0f, w.cooldown - dt);
    w.switchTimer = std::max(0.0f, w.switchTimer - dt * modesSwitchMul());
    if (throwTimer > 0) throwTimer = std::max(0.0f, throwTimer - dt);
    if (meleeTimer > 0) {
        meleeTimer = std::max(0.0f, meleeTimer - dt);
        if (!meleeStruck && meleeTimer <= meleeDur * 0.50f) {   // damage lands at the contact frame of the swing
            meleeStruck = true;
            meleeStrike();
        }
    }
    recoilIdleT += dt;
    bloom = bloomRelax(curWeapon, bloom, dt);            // B7 hip bloom settles
    if (flashBlind > 0.0f) flashBlind = std::max(0.0f, flashBlind - dt);
    updateMeleeLunge(dt);                                // B21
    lowAmmoPulse += dt;
    if (wpnSlotFlash > 0.0f) wpnSlotFlash = std::max(0.0f, wpnSlotFlash - dt);
    if (katanaChainT > 0.0f) {
        katanaChainT = std::max(0.0f, katanaChainT - dt);
        if (katanaChainT <= 0.0f) katanaChain = 0;      // combo window closed: the next swing is a cold slash
    }


    if (w.reloading) {const int mag=w.mag,reserve=w.reserve;handleReloadEvents(reloadAdvance(w, curWeapon, dt * modesReloadMul()));if(huntOn()){w.mag=mag;w.reserve=reserve;}}
    else if (w.rl.phase != RP_NONE) reloadCancel(w);
    if(rocketArenaOn())w.mag=std::min(w.mag,1); // One live round; refill only through the real reload action.

    bool adsIn = inputToggled(g_set.adsToggle, adsLatch, mouseDown[1], mousePressed[1]);   // C12: hold or toggle
    const bool droneHands=pvpOn()&&(pvpDroneLaunchT>0||evoDecoy.launchT>0||(cooking&&(grenadeType==GT_DRONE||grenadeType==GT_DECOY)));
    const bool modern = modernMotion();
    const bool sprintingOut = modern && !dshk.on && sprintOutT > 0.0f;   // a mounted gun has no sprint pose
    aiming = adsIn && !droneHands && !player.sprinting && !sprintingOut && !w.reloading && w.switchTimer <= 0 && meleeTimer <= 0 && (def.kind == 0 || def.kind == 2);
    if (g_set.adsToggle && !aiming && !sprintingOut) adsLatch = false;       // anything that ends the aim (sprint, reload, swap, melee) releases the latch
    updateAds(dt);            // viewmodel.cpp: fixed-time ADS progress, scope state, FOV, breathing

    const float recoilRecovery = dshk.on ? dshk::RECOVERY : curWeapon == W_DEAGLE ? 8.4f : 9.0f;
    player.recoilPitch *= std::exp(-dt * recoilRecovery);
    player.recoilYaw *= std::exp(-dt * recoilRecovery);
    vmKick *= std::exp(-dt * 13.0f);
    if (vmKick < 0.001f) vmKick = 0;

    if (dshkTick(dt)) return;                // mounted on the DShK 38: it owns the trigger, weapon switching and gadgets are suspended
    runActionQueue(dt);                      // B6: buffered switch / grenade / melee / reload
    upgUpdate(dt);                           // weapon upgrade menu (upgrade.cpp): opens between waves, U toggles; eats its own keys
    updateWeaponMenu(dt);                    // X quick menu: owns the wheel / W S / click while open (plan 1.6)
    for (int i = 0; i < (huntOn()?2:worldWarOn()?3:10); i++) if (!wpnMenuOpen&&pressed[i < 9 ? '1' + i : '0']) {
        if (infectionOn() && i == armory::GUN_SLOTS) { if (!infectionInfected(pvpLocalId())) melee(); }
        else if (!loadoutCarryActive()) switchWeapon(weaponSlot(i));
        else if (loadoutKeyWeapon(i) == loadout::KEY_KNIFE) melee();
        else switchWeapon(loadoutKeyWeapon(i));
    }
    if (actPressed(ACT_SIGNATURE) && !wpnMenuOpen && !upg.open) switchWeapon(signatureWeapon(g_set.skin));
    if (actPressed(ACT_RPG) && !wpnMenuOpen && !upg.open && !huntOn() && !worldWarOn()) switchWeapon(W_RPG);
    if (pressed['Q']&&!wpnMenuOpen&&!upg.open) {   // C11: quick swap back; a stale / out-of-range lastWeapon (new match, bad index) falls forward instead of doing nothing
        if (!pvpEvolutionAllowedWeapon(lastWeapon) || !loadoutCarries(lastWeapon)) lastWeapon = curWeapon;
        switchWeapon(lastWeapon != curWeapon ? lastWeapon : nextMatchWeapon(curWeapon, 1));
    }
    // Mouse wheel: one notch per frame, queued in the WndProc so a fast flick lands on the right slot.
    // Up = next, down = previous, wrapping. The scoreboard / a menu owns the wheel while open.
    if (wheelQueue != 0 && wpnMenuOpen) {
        wheelQueue = 0;                       // (updateWeaponMenu already took the notches)
    } else if (wheelQueue != 0 && !keys[VK_TAB] && state == ST_PLAY) {
        if (weapons[curWeapon].switchTimer <= 0.0f) {
            int step = wheelQueue > 0 ? 1 : -1;
            wheelQueue -= step;
            switchWeapon(nextMatchWeapon(curWeapon, step));
        }
    } else if (wheelQueue != 0 && state != ST_PLAY) {
        wheelQueue = 0;
    }
    if(!waveSupport.open) {
    if (actPressed(ACT_RELOAD)) startReload();          // ignored while a reload is running / mag full / no reserve
    updateGrenadeInput(dt);                              // G hold = cook / aim, release = throw; Y = gadget type
    if(!rocketArenaOn()&&!infectionOn()&&!deathRaceOn())updateKnifeInput(dt);              // Rocket Riot has only the launcher.
    if(gunshipOperator(gunshipLocalId())||antiAirHandsBusy())return; // Linking takes the hands before same-frame weapon actions.
    if (actPressed(ACT_KNIFE) && !deathRaceOn()) {   // seated: the melee key toggles the vehicle camera
        if (armoryMelee == 1 && curWeapon != W_KATANA && !infectionOn() && !worldWarOn() && !pvpEvolutionOn() && gameMode != MODE_EXTRACTION) switchWeapon(W_KATANA);
        else melee();
    }
    if (actPressed(ACT_INSPECT) && state == ST_PLAY && !wpnMenuOpen && !w.reloading && !aiming && !player.sprinting && vm.inspectT <= 0.0f &&
        w.switchTimer <= 0.0f && throwTimer <= 0.0f && meleeTimer <= 0.0f) vm.inspectT = 0.001f;     // I: inspect (idle rotate, no gameplay effect)
    if (actPressed(ACT_OPTIC)) cycleOptic();
    if (actPressed(ACT_SUPPRESSOR)) toggleSuppressor();
    if (actPressed(ACT_GRIP) && !deathRaceOn()) toggleGrip();   // seated: the grip key fires the grapple hook
    }
    updateRevive(dt);                                              // C15: hold F near a downed teammate (eats the F press)
    waveSupportInput();
    { extern void shopUpdate(Game&, float); shopUpdate(*this, dt); }   // zombie shop (shop.cpp): wall buys / mystery box / pack-a-punch on E
    if (!deathRaceOn() && !infectionOn() && pressed['F'] && state == ST_PLAY && !trainCanUseControl(pvpLocalId())) toggleFlashlight();      // flashlight (F, not rebindable; works on every map)

    WeaponState& cw = weapons[curWeapon];     // may have changed through switchWeapon
    if (curWeapon == chargedWeapon) cw.charge = heldCharge;
    const WeaponDef& cdef = WEAPONS[curWeapon];
    if(curWeapon==W_KATANA&&actPressed(ACT_AIM)&&!waveSupport.open)katanaPowerAttack();
    if(state!=ST_PLAY||cw.reloading||cw.switchTimer>0||meleeTimer>0||throwTimer>0||
       cooking||knifeBusy()||wpnMenuOpen||upg.open||waveSupport.open||pvpDroneLaunchT>0||evoDecoy.launchT>0)
        weaponBurstCancel(cw);
    // The press edge counts for automatics too: a tap that begins and ends inside one frame has no held state left.
    bool wantFire = mousePressed[0] || (cdef.automatic && mouseDown[0]) || (isBurstWeapon(curWeapon)&&cw.burstLeft>0);
    if(wpnMenuOpen||upg.open||waveSupport.open)wantFire=false; // menus own combat input
    // sprint-to-fire delay: the gun has to come out of the sprint pose first (SMG 0.08 s, rifle 0.12 s, sniper 0.3 s).
    // The delay is armed while sprinting; it only runs down once the trigger is held or the sprint has ended.
    if (cdef.kind == 0 || cdef.kind == 2) {
        const float sd = sprintOutDelay(cw, curWeapon, player.motion.tacActive);
        if (player.sprinting && (modern || !mouseDown[0])) sprintOutT = sd;
        else sprintOutT = std::max(0.0f, sprintOutT - dt);
        // A click the gun cannot answer yet is remembered instead of lost: during the sprint-out delay, and for firearms
        // during the last FIRE_BUFFER seconds of the shot cooldown / weapon raise. It still waits for all of them to run out.
        constexpr float FIRE_BUFFER = 0.25f;
        const bool menus = wpnMenuOpen || upg.open || waveSupport.open;
        float busy = cdef.kind == 0 && cw.mag > 0 && !cw.reloading ? std::max(cw.cooldown, cw.switchTimer) : 0.0f;
        if (busy > FIRE_BUFFER) busy = 0.0f;                     // too early (bolt actions): not a queued shot
        if (mousePressed[0] && !menus && (sprintOutT > 0.0f || busy > 0.0f)) fireBufT = std::max(sprintOutT, busy) + 0.1f;
        else fireBufT = std::max(0.0f, fireBufT - dt);
        if (fireBufT > 0.0f && sprintOutT <= 0.0f && cw.cooldown <= 0.0f && cw.switchTimer <= 0.0f && !menus) { wantFire = true; fireBufT = 0.0f; }
        if (sprintOutT > 0.0f) wantFire = false;
        // Charge guns: the trigger builds the shot and letting go fires it. Whatever makes the gun not ready drops the charge.
        if (isChargeWeapon(curWeapon)) {
            const bool ready = !menus && !player.sprinting && sprintOutT <= 0.0f && cw.cooldown <= 0.0f && cw.switchTimer <= 0.0f &&
                               !cw.reloading && meleeTimer <= 0.0f && throwTimer <= 0.0f && !cooking && !knifeBusy() && state == ST_PLAY;
            const bool pulled = mouseDown[0] || mousePressed[0] || wantFire;
            const bool empty = cw.mag <= 0;                          // a dry gun still clicks and starts its reload
            const bool release = weaponChargeStep(cw, pulled, ready, dt);
            wantFire = empty ? wantFire : release;
            chargeWeaponCues();
        }
    } else sprintOutT = 0.0f;
    // shell-by-shell guns: pulling the trigger stops the loading (shells already in the tube stay)
    if (wantFire && cw.reloading && reloadProfile(curWeapon).shell && cw.mag > 0 && !cw.rl.dbgFrozen && cw.switchTimer <= 0.0f) reloadCancel(cw);
    // AUTO RELOAD: an empty magazine with ammo in reserve starts a reload 0.25 s later, once per empty event
    {
        bool can = g_set.autoReload && vm.dbgReload < 0.0f && (cdef.kind == 0 || cdef.kind == 2) && cdef.magSize > 0 && cw.mag <= 0 && cw.reserve > 0 &&
                   !cw.reloading && cw.switchTimer <= 0.0f && throwTimer <= 0.0f && meleeTimer <= 0.0f && state == ST_PLAY;
        if (can) {
            cw.emptyT += dt;
            if (cw.emptyT >= 0.25f) { cw.emptyT = 0.0f; startReload(); }
        } else cw.emptyT = 0.0f;
    }
    if (wantFire && cw.cooldown <= 0 && !cw.reloading && cw.switchTimer <= 0 &&
        meleeTimer <= 0 && throwTimer <= 0 && state == ST_PLAY) {
        if (cdef.kind == 1) {
            melee();
            cw.cooldown = 60.0f / (cdef.rpm * upgRpmMul(curWeapon));
        } else {
            fireBufT = 0.0f;                   // this shot answers the remembered click
            tryFire();
            weapons[curWeapon].charge = 0.0f;  // also when a rule refused the shot: it must not go off later
        }
    }

    updateViewmodel(dt);
}

// X quick menu (plan 1.6). Hold X: the strip opens on the current gun, wheel / W S / arrows move the highlight, releasing X equips it.
// A short tap keeps it open: click or Enter equips, X again equips, Esc (WndProc) closes. The game keeps running, equipping is a normal switchWeapon.
void Game::updateWeaponMenu(float dt) {
    if(pvpEvolutionOn()){wpnMenuOpen=wpnMenuSticky=false;return;}
    if (state != ST_PLAY) { wpnMenuOpen = false; wpnMenuSticky = false; return; }
    const bool xDown = actDown(ACT_WEAPON_MENU), xPress = actPressed(ACT_WEAPON_MENU);
    if (!wpnMenuOpen) {
        if (xPress && !keys[VK_TAB]) {
            wpnMenuOpen = true; wpnMenuSticky = false; wpnMenuHold = 0.0f; wpnMenuSel = curWeapon;wpnMenuCategory=-1;
            wheelQueue = 0;
            audio.play(SND_UI_HOVER, 0.35f);
        }
        return;
    }
    wpnMenuHold += dt;
    if(pressed['Q']||pressed['E']) {
        const int dir=pressed['E']?1:-1;
        for(int n=0;n<=armory::CATEGORY_COUNT;n++) {
            wpnMenuCategory=(wpnMenuCategory+1+dir+armory::CATEGORY_COUNT+1)%(armory::CATEGORY_COUNT+1)-1;
            const auto choices=quickWeaponList();
            if(!choices.empty()){wpnMenuSel=choices.front();break;}
        }
    }
    auto choices=quickWeaponList();
    if(std::find(choices.begin(),choices.end(),wpnMenuSel)==choices.end()&&!choices.empty())wpnMenuSel=choices.front();
    int step = 0;
    while (wheelQueue != 0) {                       // wheel up moves the highlight up the list, down moves it down
        step += wheelQueue > 0 ? -1 : 1;
        wheelQueue += wheelQueue > 0 ? -1 : 1;
    }
    if (pressed[VK_UP] || pressed['W']) step--;
    if (pressed[VK_DOWN] || pressed['S']) step++;
    if (step) {
        if(!choices.empty()) {
            auto it=std::find(choices.begin(),choices.end(),wpnMenuSel);
            int index=it==choices.end()?0:int(it-choices.begin());
            index=(index+step%(int)choices.size()+(int)choices.size())%(int)choices.size();
            wpnMenuSel=choices[index];
        }
        audio.play(SND_UI_HOVER, 0.30f);
    }
    for (int i = 0; i < (worldWarOn()?3:10); i++) if (pressed[i < 9 ? '1' + i : '0']) {
        const int pick = loadoutCarryActive() ? loadoutKeyWeapon(i) : weaponSlot(i);
        if (pick >= 0) {wpnMenuSel = pick;wpnMenuCategory=-1;}
    }
    if (!worldWarOn() && actPressed(ACT_SIGNATURE)) {wpnMenuSel = signatureWeapon(g_set.skin);wpnMenuCategory=-1;}
    if(wpnMenuSticky&&pressed[VK_LBUTTON]) {
        POINT cursor;
        if(hwnd&&GetCursorPos(&cursor)&&ScreenToClient(hwnd,&cursor)) {
            const int hit=fieldWeaponHit(width,height,choices,wpnMenuSel,float(cursor.x),float(cursor.y));
            if(hit>=0)wpnMenuSel=hit;
        }
    }
    bool equip = mousePressed[0] || pressed[VK_LBUTTON] || pressed[VK_RETURN] || pressed[VK_SPACE];
    if (!xDown && !wpnMenuSticky) {                 // X released
        if (wpnMenuHold < 0.22f) {wpnMenuSticky = true;captureMouse(false);}      // a tap keeps the menu open
        else equip = true;                                   // hold-and-release equips (wheel style)
    } else if (wpnMenuSticky && xPress && wpnMenuHold > 0.1f) equip = true;
    if (equip) {
        mousePressed[0] = false;
        if (wpnMenuSel != curWeapon) switchWeapon(wpnMenuSel);
        else weapons[curWeapon].cooldown = std::max(weapons[curWeapon].cooldown, 0.15f);   // don't fire the closing click
        wpnSlotFlash = 0.6f;
        const bool pointer=wpnMenuSticky;
        wpnMenuOpen = false; wpnMenuSticky = false;
        if(pointer)captureMouse(true);
    }
}

void Game::tryFire() {
    if(!deathRaceCanFire())return;
    if (infectionOn() && (!infectionCanFight() || infectionInfected(pvpLocalId()) || infectionCarrying(pvpLocalId()) || !infectionWeaponAllowed(curWeapon))) return;
    if (infectionCureEquipped()) { infectionFireCureInput(); return; } // fires antidote darts, never bullets
    if(christmasOn()&&!christmasCanFire())return;
    if(knockoutOn()&&knockoutWaiting())return;
    if(rocketArenaOn()&&(curWeapon!=RIOT_WEAPON||pvpm.over))return;
    if(huntOn()&&(!huntCanAct(pvpLocalId())||!hunt.fighting()||disguiseBlocksCombat(hunt,pvpLocalId())))return;
    if(gunshipOperator(gunshipLocalId())||gunship.blockFire||antiAirHandsBusy()||antiAir.equipBlend>.02f||antiAir.blockFire)return;
    if(pvpOn()&&(pvpDroneLaunchT>0||evoDecoy.launchT>0||(cooking&&(grenadeType==GT_DRONE||grenadeType==GT_DECOY))))return;
    if(gameMode==MODE_EXTRACTION && (ex.result || !exReceived)) return;
    if (!pvpEvolutionAllowedWeapon(curWeapon)) return;
    if (knifeModeOn() || knifeBusy()) return;              // throwing-knife duel has no firearms; the raised blade owns the hands
    const int shotWeapon=dshk.on?PVP_DSHK_WEAPON:curWeapon;
    WeaponState& w = weapons[curWeapon];
    if(isBurstWeapon(curWeapon)&&w.cooldown>0)return;
    if(rocketArenaOn()&&(w.cooldown>0||w.reloading))return;
    const bool mounted = dshk.on;                          // DShK 38 emplacement: own table, no magazine
    if(mounted&&(dshk.ammo<=0||dshk.overheated||dshk.fireCd>.0001f||(net.active()&&!net.isHost())))return;
    struct ShotTagRestore { HudFx& feedback;const char* tag;~ShotTagRestore(){feedback.srcTag=tag;} } restoreShotTag{hfx,hfx.srcTag};
    if(mounted)hfx.srcTag="DSHK";
    WeaponDef def = mounted ? dshkWeaponDef() : armoryWeaponDef(w, curWeapon);
    if (!mounted) def.damage *= versusDamageMul(curWeapon);

    if (!mounted && w.mag <= 0) {               // dry fire: one click, then the reload starts (instead of clicking forever)
        weaponBurstCancel(w);
        audio.play(SND_EMPTY, 0.55f);
        w.cooldown = 0.25f;
        if (w.reserve > 0 && g_set.autoReload) startReload();
        return;
    }
    if(deathRaceOn()&&def.kind==2&&!race.consumeLauncher(pvpLocalId())){   // two rockets per lap in Death Race
        deathRaceNotice("NO ROCKETS / REFILL NEXT LAP");audio.play(SND_EMPTY,.5f);w.cooldown=.25f;return;}
    if (!mounted && isChargeWeapon(curWeapon)) {
        chargeFired = w.charge;
        def.damage *= chargeDamageMul(chargeFired);
        def.recoil *= lerpf(0.45f, 1.0f, chargeFired / CHARGE_FULL_TIME);
        w.charge = 0.0f;
    }

    if(huntOn())huntShotIntent();
    float hspeed = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    const float spread = mounted ? dshk::SPREAD : skyfallOn() ? sky::GUN_SPREAD : weaponShotSpread(w, curWeapon, adsT, adsCurve(adsT), hspeed, player.bobAmt, bloom);

    Vec3 ro = cameraPos();
    Vec3 f = cameraForward();
    Vec3 r = cameraRight();
    Vec3 u = normalize(cross(r, f));
    // Hit reports carry aim at the instant of firing. Cache this frame's
    // mouse input before the normal end-of-frame network publication.
    if(net.active()&&!net.isHost()&&!net.coop()&&!huntOn())netPushLocal();
    auto randomDir = [&]() {
        float ang = rnd01() * 2.0f * PI;
        float rad = std::sqrt(rnd01()) * spread;
        return normalize(f + r * (std::cos(ang) * rad) + u * (std::sin(ang) * rad));
    };

    const bool supp = !mounted && (curWeapon == W_SPECTRE || (w.suppressor && weaponCanSuppress(curWeapon)));
    alertEnemies(ro, (mounted ? 120.0f : curWeapon == W_M24 ? 70.0f : (def.kind == 2 ? 85.0f : (def.pellets > 1 ? 62.0f : 52.0f))) * (curWeapon == W_SPECTRE ? 0.20f : 1.0f) * weaponNoiseMul(w, curWeapon));

    // flash + tracer start at the real muzzle (viewmodel matrix); the bullets themselves are traced from the camera centre
    Vec3 muzzle, mdir = f;
    if (mounted) {
        muzzle = ro + f * 1.9f - u * 0.20f;           // end of the DShK barrel, just below the sight line
    } else if (vm.poseValid) {
        muzzle = vmToWorld(vm.muzzleV);
        mdir = normalize(vmDirToWorld(vm.model.transformDir(Vec3(0, 0, -1))));
    } else if (adsT > 0.5f) {
        muzzle = ro + f * 0.72f + r * 0.02f - u * 0.075f;
    } else {
        muzzle = ro + f * 0.58f + r * 0.16f - u * 0.11f;
    }
    bool scoped = scopeFade >= 0.5f;       // nothing at the muzzle while looking through a scope lens

    bool splashDone = false; float splashR = 0.0f, splashF = 0.0f; int splashBudget = 40;     // SPAS-12 splash state for this trigger pull
    int structureHit=-1;Vec3 structureDirection; // One structural volley per trigger.
    const int emplacementRequest=++sentryRuntime.request;int emplacementPellet=0;
    // one hitscan ray (bullet or pellet): applies the hit, returns the end point
    auto shootRay = [&](const Vec3& dir) -> Vec3 {
        const int pellet=emplacementPellet++;
        float worldT = 0;
        Vec3 worldN;
        bool wh = rayBallistic(ro, dir, def.range, worldT, worldN);
        float maxT = wh ? worldT : def.range;

        float et = 0;
        int ei = -1;
        float mult = 1;
        bool eh = rayEnemy(ro, dir, maxT, et, ei, mult);
        { float paneT; Vec3 paneHit; int pane = iwRayPane(ro, dir, eh ? et : maxT, paneT, paneHit);
          if (pane >= 0) iwHitPane(pane, def.damage, paneHit, dir); }

        int pi = -1;
        float pt = 1.0e9f;
        bool phead = false;
        if (net.active() && !net.coop()) {
            for (auto& np : net.players()) {
                if (np.local || !np.alive || (!net.ffa() && np.team == net.myTeam() && !(deathRaceOn() && race.carCount==3))) continue;
                if(christmasOn()){const auto* cp=christmas.find(np.id);if(!cp||!cp->connected||cp->status!=CHRISTMAS_ALIVE)continue;}
                Vec3 base(np.rx, np.ry, np.rz);
                if(!gunshipOperator(np.id)) {
                    float t=0;bool head=false;
                    if(rayPeer(np,base,np.rYaw,ro,dir,pt,t,head)&&t>.05f){pt=t;pi=np.id;phead=head;}
                    continue;
                }
                AABB body,head,seatedLegs;
                {
                    // Use the same animated head transform the observer sees. A
                    // seated operator must not retain an invisible standing head
                    // box, and their boots extend forward beyond the torso.
                    Enemy pose;auto cached=remoteAnimations.find(np.id);
                    if(cached!=remoteAnimations.end()&&cached->second.animInit&&cached->second.gunshipOperator&&cached->second.pvpBotLife==airLife(np.id))pose=cached->second;
                    else {
                        auto flight=gunship.flights.find(np.id);
                        float age=flight!=gunship.flights.end()?flight->second.age:1.f;
                        pose.gunshipSit=smoothstepf(0,.65f,age);pose.animCrouch=pose.gunshipSit;
                    }
                    auto flight=gunship.flights.find(np.id);
                    if(flight!=gunship.flights.end()){base=flight->second.body;pose.yaw=flight->second.bodyYaw;}
                    else pose.yaw=np.rYaw;
                    pose.pos=base;pose.alive=true;pose.passive=true;pose.gunshipOperator=true;
                    pose.operatorId=worldWarOn()?2:np.skin;pose.operatorWeapon=np.weapon;
                    pose.worldWarFaction=worldWarOn()?np.team:-1;
                    auto box=[&](const Mat4& transform,Vec3 lo,Vec3 hi) {
                        AABB out{{1e9f,1e9f,1e9f},{-1e9f,-1e9f,-1e9f}};
                        for(int bits=0;bits<8;bits++) {
                            Vec3 p=transform.transformPoint({bits&1?hi.x:lo.x,bits&2?hi.y:lo.y,bits&4?hi.z:lo.z});
                            out.mn={std::min(out.mn.x,p.x),std::min(out.mn.y,p.y),std::min(out.mn.z,p.z)};
                            out.mx={std::max(out.mx.x,p.x),std::max(out.mx.y,p.y),std::max(out.mx.z,p.z)};
                        }
                        return out;
                    };
                    head=box(enemyHeadMatrix(pose,gameTime),{-.17f,.01f,-.21f},{.17f,.39f,.18f});
                    const Mat4 root=Mat4::translation(base)*Mat4::rotationY(pose.yaw);
                    body=box(root,{-.34f,.06f,-.29f},{.34f,std::max(.35f,head.mn.y-base.y),.29f});
                    const float sit=clampf(pose.gunshipSit,0,1);
                    seatedLegs=box(root,{-.36f,0,lerpf(-.36f,-.98f,sit)},{.36f,lerpf(.85f,.51f,sit),.18f});
                }
                float t0 = 0, t1 = 0;
                if (rayAABB(ro, dir, body, t0, t1) && t0 > 0.05f && t0 < pt) { pt = t0; pi = np.id; phead = false; }
                if (rayAABB(ro,dir,seatedLegs,t0,t1)&&t0>.05f&&t0<pt){pt=t0;pi=np.id;phead=false;}
                if (rayAABB(ro, dir, head, t0, t1) && t0 > 0.05f && t0 < pt) { pt = t0; pi = np.id; phead = true; }
            }
        }
        auto falloff = [&](float d) { return weaponFalloff(def, d); };
        float carT=0;int car=deathRaceRayCar(ro,dir,std::min(maxT,std::min(eh?et:1.e9f,pt)),carT,race.teamOf(pvpLocalId()),true);
        {   // red trap triggers sit beside the road: a shot at one must reach the host too
            float trapT=0;const float reach=std::min(maxT,std::min(eh?et:1.e9f,pt));
            if(deathRaceRayTrap(ro,dir,car>=0?carT:reach,trapT)>=0){deathRaceShoot(shotWeapon,emplacementRequest,pellet,ro,dir);addImpact(ro+dir*trapT,-dir,false);return ro+dir*trapT;}
        }
        if(deathRaceOn()){   // our own hot potato on the rear deck
            const int own=race.teamOf(pvpLocalId());float potatoT=0;
            if(own>=0&&raceRt.ready&&race.rayPotato(pvpLocalId(),raceRt.visual[own],ro,dir,car>=0?carT:std::min(maxT,std::min(eh?et:1.e9f,pt)),potatoT)){
                deathRaceShoot(shotWeapon,emplacementRequest,pellet,ro,dir);hitmarker=.18f;hitmarkerHead=false;hudFxHitConfirm(false,false,true);
                addImpact(ro+dir*potatoT,-dir,false);return ro+dir*potatoT;}
        }
        if(car>=0){deathRaceShoot(shotWeapon,emplacementRequest,pellet,ro,dir);addImpact(ro+dir*carT,-dir,false);return ro+dir*carT;}
        float buildT=0;int built=coopBuildRay(ro,dir,std::min(maxT+.002f,std::min(eh?et:1.e9f,pt)),buildT);
        if(built>=0){evoDecoyShot(ro,dir,buildT,shotWeapon,emplacementRequest,pellet);coopBuildShoot(built,dir);const Vec3 impact=ro+dir*buildT;addImpact(impact,-dir,false);return impact;}

        float propT=0;
        const int prop=palaceRay(ro,dir,std::min(maxT,std::min(eh?et:1.e9f,pt)),propT);
        float structureT=0;
        const int structure=structureRay(ro,dir,std::min(maxT+.002f,std::min(eh?et:1.e9f,pt)),structureT);
        float emplacementT=0;
        const int emplacement=sentryRay(ro,dir,std::min(maxT,std::min(eh?et:1.e9f,std::min(pt,std::min(prop>=0?propT:1.e9f,structure>=0?structureT:1.e9f)))),emplacementT);
        const float obstacle=std::min(maxT,std::min(eh?et:1.e9f,std::min(pt,std::min(prop>=0?propT:1.e9f,std::min(structure>=0?structureT:1.e9f,emplacement?emplacementT:1.e9f)))));
        float dogHit;if(evoDogsShot(ro,dir,obstacle,shotWeapon,emplacementRequest,pellet,dogHit))return ro+dir*dogHit;
        evoDecoyShot(ro,dir,obstacle,shotWeapon,emplacementRequest,pellet);
        if(infectionOn())infectionChainShot(ro,dir,obstacle);
        if(emplacement) {
            sentrySubmit(emplacement,shotWeapon,0,pellet,emplacementRequest,ro,dir);
            const Vec3 impact=ro+dir*emplacementT;addImpact(impact,-dir,false);return impact;
        }
        if(structure>=0&&(prop<0||structureT<=propT)) {
            if(structureHit<0){structureHit=structure;structureDirection=dir;}
            const Vec3 impact=ro+dir*structureT;addImpact(impact,-dir,false);
            return impact;
        }
        if(prop>=0) {
            palaceShoot(prop,shotWeapon,ro,dir);
            const Vec3 impact=ro+dir*propT;addImpact(impact,-dir,false);
            return impact;
        }

        Vec3 end;
        if(infectionOn()&&infectionPhantomShot(ro,dir,std::min(obstacle,wh?worldT:1.0e9f),end))return end;
        bool playerHit = pi >= 0 && pt < maxT && pt < (eh ? et : 1.0e9f) && pt < (wh ? worldT : 1.0e9f);
        if (playerHit) {
            end = ro + dir * pt;
            float dmg = def.damage * (phead ? def.headMul : 1.0f) * falloff(pt);
            if(!huntOn())net.hitPlayer(pi, dmg, phead, false, shotWeapon);
            if(!pvpOn()) {
                addImpact(end, normalize(ro - end), true);
                hitmarker = 0.18f;
                hitmarkerHead = phead;
                hudFxBulletHit();
            }
        } else if (eh && ei >= 0) {
            end = ro + dir * et;
            const bool isHead = mult > 2.0f, isLimb = mult < 0.9f;
            const bool zombieHit = enemies[ei].zombie || enemies[ei].type == ET_BOSS;     // the boss takes damage exactly like any other zombie
            float hitDmg = def.damage * weaponPartMul(def, mult) * falloff(et);            // head / limb scaling is per weapon (game.h table)
            hfx.nextLimb = isLimb;                                                         // damage number colour (hud_fx.cpp)
            const bool heavyShot = mounted || curWeapon == W_M24 || curWeapon == W_M320 || curWeapon == W_SANDSTORM;   // M24 / launcher / .50 are meant to kill in one hit
            const bool waveMode = gameMode == MODE_ZOMBIE || gameMode == MODE_SURVIVAL;
            float shotDmg = zbal::capBodyShot(hitDmg * (mounted?dshkDamageMul():gunDamageMul()), enemies[ei].maxHealth, isHead, heavyShot, enemies[ei].type == ET_BOSS, waveMode);
            damageEnemy(enemies[ei], shotDmg, isHead, end, false, shotWeapon);
            // Flint-Knock shove: the authority that owns the body launches it
            // (a LAN client's bot hit is launched by the host via HB instead).
            if (!mounted && curWeapon == W_FLINTKNOCK && enemies[ei].alive && (!net.active() || net.isHost()))
                flintKnockEnemy(enemies[ei], dir, et, pvpLocalId());
            hfx.nextLimb = false;
            if (!mounted && curWeapon == W_SPAS && !pvpOn() && !splashDone) {                                // Wave-only crowd splash; PvP pellets must connect.
                splashDone = true;
                int crowd = 0;
                for (auto& o : enemies) if (o.alive && length(o.pos - end) < 6.0f) crowd++;
                float sr, sf;
                shotgunSplash(crowd, et, sr, sf);
                if (sr > 0.0f) splashR = sr, splashF = sf;
            }
            if (curWeapon == W_SPAS && splashR > 0.0f && splashBudget > 0) {
                for (int k = 0; k < (int)enemies.size() && splashBudget > 0; k++) {
                    Enemy& o = enemies[k];
                    if (k == ei || !o.alive) continue;
                    float d = length((o.pos + Vec3(0, 1.0f, 0)) - end);
                    if (d >= splashR || !lineOfSight(end, o.pos + Vec3(0,1,0))) continue;
                    splashBudget--;
                    damageEnemy(o, def.damage * falloff(et) * splashF * (1.0f - d / splashR) * gunDamageMul(), false, o.pos + Vec3(0, 1.0f, 0), false, shotWeapon);
                }
            }
            hitmarker = 0.18f;
            hitmarkerHead = mult > 2.0f;
            hudFxBulletHit();
        } else if (wh) {
            end = ro + dir * worldT;
            addImpact(end, worldN, false);
            if (def.pellets <= 1) audio.playAt((SoundId)surfaceAt(end), end, cameraPos(), cameraRight(), 0.55f);
        } else {
            end = ro + dir * def.range;
        }
        return end;
    };

    if(!mounted)presentationShots=std::max(presentationShots,hfx.stats.shotsFired)+1;
    if (!mounted && curWeapon == W_RPG) {
        rpgFire(muzzle, f, ro);           // RPG-7: boosted rocket, rpg_game.cpp
    } else if (def.kind == 2) {
        // ---- 40mm grenade: leaves the muzzle toward the point under the crosshair and arcs with gravity, detonating on contact
        float tHit = 0; Vec3 n;
        bool wh = rayBallistic(ro, f, 90.0f, tHit, n);
        float dist = wh ? tHit : 70.0f;
        float et = 0, mult = 1; int ei = -1;
        if (rayEnemy(ro, f, dist, et, ei, mult)) dist = et;
        const auto launch=weaponLauncherProfile(curWeapon);
        const float speed = launch.speed, grav = launch.gravity;
        Vec3 target = ro + f * dist;
        Vec3 dirv = normalize(target - muzzle);
        Grenade g;
        g.pos = muzzle;
        g.vel = dirv * speed + Vec3(0.0f, 0.5f * grav * (dist / speed), 0.0f) + player.vel * 0.3f;   // lob so the arc lands on the crosshair
        g.fuse = launch.fuse;
        g.impact = true;g.sourceWeapon=curWeapon;
        g.radius = isArsenalLauncher(curWeapon)?launch.radius:LAUNCHER_RADIUS;
        g.dmg = (isArsenalLauncher(curWeapon)?launch.damage:LAUNCHER_DMG) * gunDamageMul();      // one blast budget, with wave progression only in wave modes
        g.origin = muzzle;
        g.armDist = isArsenalLauncher(curWeapon)?launch.armDistance:LAUNCHER_ARM_DIST;                                  // 3 m arming: a hit closer than that is a dud
        g.selfDmg = isArsenalLauncher(curWeapon)?launch.selfDamage:LAUNCHER_SELF_BASE * (58.0f / 165.0f);
        throwSubmit(g);
        grenadesList.push_back(g);
        if (!scoped && !supp) addWeaponFlash(muzzle, mdir, curWeapon);
        for (int i = 0; i < 6; i++) {       // breech smoke
            Particle p;
            p.pos = muzzle; p.vel = mdir * rndRange(1.0f, 3.0f) + Vec3(rndRange(-0.6f, 0.6f), rndRange(0.2f, 1.0f), rndRange(-0.6f, 0.6f));
            p.color = Vec3(0.6f, 0.6f, 0.6f);
            p.life = p.maxLife = rndRange(0.5f, 1.0f);
            p.size0 = 0.12f; p.size1 = 0.5f; p.alpha = 0.4f; p.additive = 0;
            fx.ps.push_back(p);
        }
        // backblast: a hot dust / smoke cloud thrown out behind the tube (stronger when a wall or the ground is close behind)
        {
            float tb = 0; Vec3 nb;
            bool wallBehind = rayWorld(ro, -f, 3.0f, tb, nb);
            int nd = fxCount(wallBehind ? 14 : 9);
            for (int i = 0; i < nd; i++) {
                Particle p;
                p.pos = ro - f * 0.35f - u * 0.12f + r * 0.14f;
                p.vel = -f * rndRange(2.0f, 6.5f) + Vec3(rndRange(-1.4f, 1.4f), rndRange(-0.2f, 1.1f), rndRange(-1.4f, 1.4f));
                p.color = Vec3(0.68f, 0.64f, 0.56f);
                p.life = p.maxLife = rndRange(0.5f, 1.1f);
                p.size0 = 0.14f; p.size1 = 0.75f; p.alpha = 0.42f; p.additive = 0; p.texKind = 3;
                fx.ps.push_back(p);
            }
        }
    } else {
        int n = std::max(1, def.pellets);
        hfx.stats.shotsFired++;         // one per trigger pull (accuracy counts a shotgun blast once)
        for (int i = 0; i < n; i++) {
            Vec3 end = shootRay(randomDir());
            const int beams = isChargeWeapon(curWeapon) ? 1 + (int)(3.0f * chargeFired / CHARGE_FULL_TIME) : 1;   // a full charge draws a solid beam
            if (!scoped) for (int k = 0; k < beams; k++) addTracer(muzzle, end, def.pellets > 1 ? 0.034f : 0.02f,curWeapon);     // buckshot: the nine pellet lines stay for two frames
        }
        // All pellets see the same pre-shot cover on host and client. Breaching
        // a door with the first pellet must not let the host's remaining pellets
        // hit a sheltered player while a remote shooter waits for its snapshot.
        if(structureHit>=0)structureShoot(structureHit,shotWeapon,ro,structureDirection);
        if (!scoped && !supp) addWeaponFlash(muzzle, mdir, curWeapon);
    }
    // Working a bolt takes the eye off the scope; a self-loading rifle keeps its sight picture.
    if (!mounted && isBoltActionWeapon(curWeapon) && opticNow() == OPT_SCOPE && adsT > 0.5f) vm.rechamberT = 0.72f;
    if (isPumpWeapon(curWeapon)) { vm.pumpSnd1 = vm.pumpSnd2 = false; }     // the pump rack that follows plays its own sounds

    if(mounted)dshkShot();
    else if (evoFunFx(pvpLocalId(), EFX_AMMO) || (deathRaceOn() && def.kind == 0)) {}
    else if (rocketArenaOn() || infectionOn() || !matchApplied.infiniteAmmo) w.mag--;
    w.cooldown = weaponShotCooldown(w,curWeapon,def.rpm * (mounted ? 1.0f : upgRpmMul(curWeapon)));
    if(christmasOn()&&christmas.stage!=CHRISTMAS_HUNT)w.cooldown=christmas.stage==CHRISTMAS_SIEGE?.25f:.42f;
    // Match the accelerated reload so local follow-ups pass host rate limits.
    if(rocketArenaOn())w.cooldown=rocketRiotFireInterval();
    if (!mounted && curWeapon == W_FLINTKNOCK) {
        // The signature: the shot throws the shooter opposite their aim
        // (flint_knock.cpp), under a cloud of black-powder smoke.
        flintSelfKnock(f);
        for (int i = 0; i < 10; i++) {
            Particle p;
            p.pos = muzzle; p.vel = mdir * rndRange(1.5f, 4.5f) + Vec3(rndRange(-0.7f, 0.7f), rndRange(0.3f, 1.2f), rndRange(-0.7f, 0.7f));
            p.color = Vec3(0.72f, 0.70f, 0.66f);
            p.life = p.maxLife = rndRange(0.8f, 1.6f);
            p.size0 = 0.15f; p.size1 = 0.85f; p.alpha = 0.45f; p.additive = 0; p.texKind = 3;
            fx.ps.push_back(p);
        }
    }
    vmKick = 1.0f;
    vmFlash = supp ? 0.0f : 0.055f;
    vmFire(def.recoil * upgRecoilMul(curWeapon));
    // learnable recoil pattern (weapon_logic.cpp): 4 vertical shots, then left / right drift. ADS keeps 65 %, a foregrip takes off 20 %
    {
        float kick = def.recoil * upgRecoilMul(curWeapon) * 0.012f, pm = 1.0f, ym = 0.0f;
        if (recoilIdleT >= RECOIL_RESET_T) recoilShot = 0;
        recoilPatternStep(curWeapon, recoilShot, pm, ym);
        float k = kick * lerpf(1.0f, RECOIL_ADS_MUL, adsCurve(adsT));
        if (mounted) { player.recoilPitch += dshk::KICK; player.recoilYaw += rndRange(-dshk::KICK_YAW, dshk::KICK_YAW); dshk.kick = 1.0f; }
        else { player.recoilPitch += k * pm; player.recoilYaw += k * ym; }
        recoilShot++;
        recoilIdleT = 0.0f;
    }
    player.shake = std::min(1.0f, player.shake + (mounted ? dshk::SHAKE : def.kind == 2 ? 0.20f : (def.pellets > 1 ? 0.12f : 0.045f)));

    {   // B23: per-weapon ejection (weapon_logic.cpp). Most guns throw the case as they fire; the bolt gun on the bolt cycle,
        // the pump on the rack, the launcher when the breech opens (those are driven from viewmodel.cpp).
        const EjectProfile ep = weaponEjectProfile(curWeapon);
        if (!mounted && ep.when == EJ_ON_FIRE) {
            Vec3 casPos = ro + f * 0.32f + r * 0.20f - u * 0.05f, gr = r, gu = u;
            if (vm.poseValid) {      // eject from the weapon's ejection port, relative to the gun's own axes
                casPos = vmToWorld(vm.ejectV);
                gr = normalize(vmDirToWorld(vm.model.transformDir(Vec3(1, 0, 0))));
                gu = normalize(vmDirToWorld(vm.model.transformDir(Vec3(0, 1, 0))));
            }
            Vec3 gf = normalize(cross(gu, gr)) ;
            spawnCasing(casPos, gr * (ep.right * rndRange(0.7f, 1.3f)) + gu * (ep.up * rndRange(0.6f, 1.4f)) + (gf * ep.fwd + f * rndRange(-0.3f, 0.4f)) + player.vel * 0.5f, curWeapon);
        }
        if (curWeapon == W_M24 || curWeapon==W_KAR98 || curWeapon==W_FRONTIER) vm.pumpSnd1 = vm.pumpSnd2 = false;     // bolt / lever cycle owns the case and sounds
        if (!mounted) bloom = bloomAfterShot(curWeapon, bloom);                   // B7
    }

    // a suppressed shot is much quieter and a little duller / higher (a different "report": no crack, just the action and a hiss)
    auto shot = [&](SoundId id, float vol, float pan, float pitch = 1.0f) {
        if (supp) audio.play(id, vol * 0.40f, pan, pitch * 1.22f);
        else audio.play(id, vol, pan, pitch);
    };
    if (mounted) {                                               // .50 class report: deep crack plus a heavy thump
        audio.play(SND_RIFLE, 1.0f, 0.0f, 0.50f);
        audio.play(SND_SHOTGUN, 0.60f, 0.0f, 0.55f);
        audio.play(SND_BOUNCE, 0.35f, 0.0f, 0.55f);
    } else switch (curWeapon) {
        case W_GARAND: shot(SND_RIFLE,.9f,.04f,.83f);if(w.mag==0)audio.play(SND_IMPACT_METAL,.6f,0,1.7f);break;
        case W_KAR98: shot(SND_RIFLE,1.f,.04f,.70f);break;
        case W_THOMPSON: shot(SND_SMG,.82f,.04f,.8f);break;
        case W_MP40: shot(SND_SMG,.76f,.04f,.95f);break;
        case W_SPECTRE: shot(SND_RIFLE,.64f,.04f,.94f); break;
        case W_BASTION: shot(SND_RIFLE,.92f,.04f,.72f); break;
        case W_THUNDER: shot(SND_SHOTGUN,.95f,.04f,.86f); break;
        case W_SANDSTORM: shot(SND_RIFLE,1.0f,.04f,.54f); audio.play(SND_BOUNCE,.24f,0,.65f); break;
        case W_KESTREL: shot(SND_SMG,.72f,.04f,.81f);break;
        case W_TRIDENT: shot(SND_RIFLE,.76f,.04f,1.08f);break;
        case W_VIPER9: shot(SND_PISTOL,.52f,.04f,1.22f);shot(SND_SMG,.34f,0,1.18f);break;                      // light 9 mm: sharp and dry
        case W_TRIAD: shot(SND_RIFLE,.74f,.04f,1.16f);audio.play(SND_SLIDE,.07f,.05f,1.25f);break;             // tight 5.56 burst
        case W_HELION: {                                                                                       // deeper and louder with the charge
            const float full=chargeFired/CHARGE_FULL_TIME;
            audio.play(SND_ENERGY,.46f+.40f*full,.04f,1.45f-.60f*full);
            if(full>.6f)audio.play(SND_BOUNCE,.26f*full,0,.55f);
            break; }
        case W_SKIPJACK: audio.play(SND_LAUNCHER,.62f,.04f,1.18f);audio.play(SND_BOUNCE,.22f,0,1.05f);break;   // lighter thump than the M320
        case W_ATLAS: shot(SND_RIFLE,.91f,.04f,.76f);audio.play(SND_BOUNCE,.10f,0,.80f);break;
        case W_FRONTIER: shot(SND_RIFLE,.94f,.04f,.66f);break;
        case W_COACH: shot(SND_SHOTGUN,1.f,.04f,.76f);audio.play(SND_BOUNCE,.15f,0,.60f);break;
        case W_MARSHAL: shot(SND_PISTOL,.96f,.04f,.78f);audio.play(SND_IMPACT_METAL,.08f,0,1.35f);break;
        case W_FLINTKNOCK: // black-powder boom: shotgun body pitched deep, pistol crack, low thump, pan click
            shot(SND_SHOTGUN, 1.0f, .04f, .62f); shot(SND_PISTOL, .50f, 0, .55f);
            audio.play(SND_BOUNCE, .18f, 0, .50f); audio.play(SND_IMPACT_METAL, .10f, .05f, 1.6f); break;
        case W_M134: shot(SND_RIFLE, 0.58f, 0.04f); break;
        case W_SPAS: shot(SND_SHOTGUN, 0.90f, 0.04f); break;                       // 12 gauge boom (real shotgun recordings, synth fallback)
        case W_M320: audio.play(SND_RIFLE, 0.70f, 0.04f, 0.45f); audio.play(SND_BOUNCE, 0.35f, 0.0f, 0.7f); break;   // launcher thump
        case W_MP7: shot(SND_SMG, 0.66f, 0.04f); break;                          // SMG (PPSh recordings, synth fallback)
        case W_AK: shot(SND_RIFLE, 0.80f, 0.04f, 0.86f); break;                  // AK: deeper crack
        case W_DEAGLE:
            shot(SND_PISTOL, .94f, .04f, .76f); // defined crack above a low pressure report
            shot(SND_RIFLE, .28f, 0, .57f);
            audio.play(SND_SLIDE, .16f, .06f, .83f);
            break;
        default: shot(weaponFireSound(curWeapon), isPumpWeapon(curWeapon)?.90f:.72f, 0.04f); break;
    }
}

// startReload / finishReload / switchWeapon / cancelReload live in viewmodel.cpp (reload phase machine in weapon_logic.cpp)

// where a hand grenade leaves the hand (shared by the throw and the arc preview so they cannot drift apart)
void Game::grenadeThrowInit(Vec3& pos, Vec3& vel) const {
    Vec3 f = cameraForward();
    Vec3 r = cameraRight();
    pos = cameraPos() + f * 0.55f + r * 0.22f - Vec3(0, 0.12f, 0);
    vel = f * 13.5f + Vec3(0, 3.2f, 0) + player.vel * 0.35f;
}

int Game::grenadeCount(int type) const {
    if(rocketArenaOn()||christmasOn()||infectionOn()||deathRaceOn())return 0;
    if(knifeModeOn())return 0;                           // knife duel: blades only
    if(worldWarOn()&&(type==GT_DRONE||type==GT_FLASH))return 0;
    if(pvpEvolutionOn()&&type!=GT_DRONE&&type!=GT_DECOY)return 0;
    if(type==GT_DECOY)return evoDecoyCharges();
    if(type==GT_DRONE)return evoDogsOn()?evoDogsCharges():pvpOn()?pvpDroneCharges:0;
    if(type==GT_DSHK)return dshkAvailable()?dshk.charges:0;
    if(type==GT_SENTRY)return pvpOn()&&!huntOn()&&!worldWarOn()&&!pvpm.over?sentryCharges:0;
    if(type==GT_ANTIAIR)return antiAirAvailable()?antiAirCount():0;
    if(type==GT_AIR)return !airAvailable()?0:openKit()?air.charges:streakAvailable(gunshipLocalId(),armory::SS_AIR_SUPPORT);
    if(type==GT_GUNSHIP){
        if(!gunshipAvailable())return 0;
        const int sorties=gunshipRemaining(gunship,gunshipLocalId(),airLife(gunshipLocalId()));
        return openKit()?sorties:std::min(sorties,streakAvailable(gunshipLocalId(),armory::SS_GUNSHIP));
    }
    if(type==GT_SHOCK)return shockCharges;
    if(type==GT_EMP)return empCharges;
    if(type==GT_STIM)return stimCharges;
    if(type==GT_AMMO_CRATE)return ammoCrateCharges;
    return type == GT_FLASH ? flashGren : (type == GT_SMOKE ? smokeGren : grenades);
}

void Game::cycleGrenadeType() {
    if(gadgetSlots()<=0)return;
    int slot=0;for(int i=0;i<gadgetSlots();i++)if(gadgetSlot(i)==grenadeType){slot=(i+1)%gadgetSlots();break;}
    if(huntOn()){
        bool available=false;
        for(int i=0;i<gadgetSlots();i++){const int candidate=(slot+i)%gadgetSlots();if(grenadeCount(gadgetSlot(candidate))>0){slot=candidate;available=true;break;}}
        if(!available)return;
    }
    grenadeType=gadgetSlot(slot);
    audio.play(SND_UI_HOVER, 0.35f);
    char b[48]; snprintf(b, sizeof b, "%s: %s (%d)",pvpOn()?"GADGET":"GRENADE",(evoDogsOn()&&grenadeType==GT_DRONE?"TRACKER DOG":grenadeName(grenadeType)),grenadeCount(grenadeType));
    addFeed(b, Vec3(0.75f, 0.9f, 0.7f));
}

void Game::throwGrenade() {
    if(rocketArenaOn()||christmasOn()||infectionOn()||deathRaceOn())return;
    if(knifeModeOn()||knifeBusy())return;
    if(huntOn()&&(!huntCanAct(pvpLocalId())||grenadeType>GT_SMOKE||disguiseBlocksCombat(hunt,pvpLocalId())))return;
    if (meleeTimer > 0) { if (grenadeCount(grenadeType) > 0) queuePush(actQueue, QA_GRENADE); return; }
    if (throwTimer > 0) { if (grenadeCount(grenadeType) > 0) queuePush(actQueue, QA_GRENADE); return; }
    const int type = clampInt(grenadeType, 0, GT_COUNT - 1);
    if(type==GT_ANTIAIR){cooking=false;cookT=0;antiAirToggle();return;}
    if (grenadeCount(type) <= 0) { cooking = false; cookT = 0; return; }
    if(type==GT_DSHK){cooking=false;cookT=0;if(dshk.on)dshkDismount(true);else dshkDeploy();return;}
    if(type==GT_DECOY){evoDecoyRelease();return;}
    if(type==GT_DRONE){pvpDroneRelease();return;}
    if(type==GT_STIM){cooking=false;cookT=0;useCombatStim();return;}
    if(type==GT_AMMO_CRATE){cooking=false;cookT=0;deployAmmoCrate();return;}
    if(type==GT_GUNSHIP){cooking=false;cookT=0;gunshipLaunch();return;}
    if(type==GT_SENTRY){
        cooking=false;cookT=0;
        const float yaw=player.yaw;const Vec3 fwd(-std::sin(yaw),0,-std::cos(yaw));
        const Vec3 at=player.pos+fwd*1.6f;
        const int me=pvpLocalId();
        if(circleBlocked(at.x,at.z,at.y,.35f,1.6f,0)||!lineOfSight(cameraPos(),at+Vec3(0,1,0)))return;
        const int request=++sentryRuntime.request;
        if(!net.active()||net.isHost()){if(!sentryDeploy(me,throwEpoch,airLife(me),request,at,yaw))return;}
        else{std::string command="MI SD "+std::to_string(throwEpoch)+" "+std::to_string(airLife(me))+" "+std::to_string(request)+" "+std::to_string(at.x)+" "+std::to_string(at.y)+" "+std::to_string(at.z)+" "+std::to_string(yaw);net.sendModeInput(command);}
        sentryCharges--;throwTimer=.62f;audio.play(SND_KNIFE,.42f,-.25f);
        addFeed("SENTRY DEPLOYED - 60s",Vec3(.75f,.9f,.7f));
        return;
    }
    const int caller=net.active()?net.myId():pvpOn()?pvpLocalId():1;
    if(huntOn()&&(!net.active()||net.isHost())&&!huntConsumeGrenade(caller,type))return;
    if(type==GT_AIR&&(!net.active()||net.isHost())&&!airReserve(caller,airLife(caller)))return;
    cancelReload();
    if(type==GT_AIR)air.charges--; else if (type == GT_FLASH) flashGren--; else if (type == GT_SMOKE) smokeGren--; else if (type == GT_SHOCK) shockCharges--; else if (type == GT_EMP) empCharges--; else grenades--;
    throwTimer = 0.62f;
    Grenade g;
    grenadeThrowInit(g.pos, g.vel);
    g.type = type;g.airLife=type==GT_AIR?airLife(caller):0;
    g.fuse = grenadeFuseAfterCook(type, cookT);    // a cooked frag has less fuse left; 0 = it goes off in the hand
    if (g.fuse <= 0.0f) { g.fuse = 0.001f; g.vel = player.vel * 0.35f; }
    if (type == GT_FRAG) {
        g.dmg *= powerupDamageMul();
        g.selfDmg = 58.0f;                      // self damage stays un-boosted (old 165 * 58/165)
    } else if (type == GT_SHOCK) {
        g.dmg = 55.0f; g.radius = 6.2f; g.selfDmg = 12.0f;
    } else if (type == GT_EMP) {
        g.dmg = 18.0f; g.radius = 9.0f; g.selfDmg = 4.0f;
    } else {
        g.dmg = 0.0f; g.selfDmg = 0.0f;
    }
    throwSubmit(g);
    grenadesList.push_back(g);
    cooking = false; cookT = 0;
    audio.play(SND_KNIFE, 0.42f, -0.25f);
}

// G: hold = pin out (frag cooks), release = throw. A tap that begins and ends inside one frame throws at once.
void Game::updateGrenadeInput(float dt) {
    if(rocketArenaOn()||christmasOn()||infectionOn()||deathRaceOn()){cooking=false;cookT=0;return;}
    if (state != ST_PLAY) { cooking = false; cookT = 0; return; }
    streakInput(dt);
    const bool split = !openKit() && loadoutPolicyNow().splitEquipment && gadgetPoolSize() > 3;
    if (split) equipmentInput();                          // each equipment key puts its own item in hand
    const int key = split ? equipAction : (int)ACT_GRENADE;
    const bool press = actPressed(key), down = actDown(key);
    if (!split && actPressed(ACT_GRENADE_TYPE) && !cooking) cycleGrenadeType();
    // Out of the selected utility: G jumps to the next one that still has charges and uses it right away.
    if (!split && press && !cooking && grenadeCount(grenadeType) <= 0 && gadgetSlots() > 1 && !(grenadeType == GT_DSHK && dshk.on) && !antiAirHandsBusy()) {
        int cur = 0; for (int i = 0; i < gadgetSlots(); i++) if (gadgetSlot(i) == grenadeType) { cur = i; break; }
        for (int i = 1; i < gadgetSlots(); i++) {
            const int cand = gadgetSlot((cur + i) % gadgetSlots());
            if (grenadeCount(cand) > 0) {
                grenadeType = cand;
                char b[48]; snprintf(b, sizeof b, "%s: %s (%d)", pvpOn() ? "GADGET" : "GRENADE", (evoDogsOn()&&grenadeType==GT_DRONE?"TRACKER DOG":grenadeName(grenadeType)), grenadeCount(grenadeType));
                addFeed(b, Vec3(0.75f, 0.9f, 0.7f));
                break;
            }
        }
    }
    if(grenadeType==GT_ANTIAIR){cooking=false;cookT=0;if(press)antiAirToggle();return;}
    if(grenadeType==GT_GUNSHIP){cooking=false;cookT=0;if(press)gunshipLaunch();return;}
    if(grenadeType==GT_STIM){cooking=false;cookT=0;if(press)useCombatStim();return;}
    if(grenadeType==GT_AMMO_CRATE){cooking=false;cookT=0;if(press)deployAmmoCrate();return;}
    if (press && !cooking) {
        if (!down) { throwGrenade(); return; }
        if (grenadeCount(grenadeType) > 0 && throwTimer <= 0.0f && meleeTimer <= 0.0f) { cooking = true; cookT = 0; audio.play(SND_SLIDE, 0.25f, 0.0f, 1.5f); }
        else throwGrenade();                              // busy: queue it
        return;
    }
    if (cooking) {
        cookT += dt;
        const float fuse = grenadeFuse(grenadeType);
        if (!down || (grenadeCookable(grenadeType) && cookT >= std::min(fuse, GRENADE_COOK_MAX))) throwGrenade();
        else if (!grenadeCookable(grenadeType)) cookT = 0.0f;       // flash / smoke keep their full fuse
    }
}

int Game::grenadeArc(Vec3* out, int maxPts) const {
    if(grenadeType==GT_DECOY||grenadeType==GT_DRONE||grenadeType==GT_GUNSHIP||grenadeType==GT_ANTIAIR||grenadeType==GT_SENTRY||grenadeType==GT_DSHK||grenadeType==GT_STIM||grenadeType==GT_AMMO_CRATE)return 0;
    Vec3 p, v;
    grenadeThrowInit(p, v);
    int n = 0;
    const float dt = 1.0f / 30.0f;
    for (int i = 0; i < 90 && n < maxPts; i++) {
        Vec3 prev = p;
        v.y -= 15.0f * dt;
        p += v * dt;
        Vec3 d = p - prev;
        float len = length(d), tHit = 0; Vec3 nrm;
        if (len > 1e-5f && rayWorld(prev, d / len, len + 0.05f, tHit, nrm)) { out[n++] = prev + (d / len) * std::max(0.0f, tHit - 0.05f); break; }
        float floorY = groundHeightAt(p.x, p.z, 0.12f, p.y + 0.3f, 0.6f) + 0.12f;
        if (p.y < floorY) { p.y = floorY; out[n++] = p; break; }
        out[n++] = p;
    }
    return n;
}

void Game::flashBang(const Vec3& pos) {
    audio.playAt(SND_EXPLOSION, pos, cameraPos(), cameraRight(), 0.55f);
    audio.playAt(SND_HITMARKER_HEAD, pos, cameraPos(), cameraRight(), 0.6f, 0.45f);        // sharp crack on top of the bang
    LightFx lf;
    lf.pos = pos + Vec3(0, 0.3f, 0); lf.color = Vec3(1.0f, 1.0f, 1.0f); lf.radius = 26.0f; lf.t = lf.maxT = 0.35f;
    lightFx.push_back(lf);
    for (int i = 0; i < 10; i++) {
        Particle p;
        p.pos = pos + Vec3(0, 0.2f, 0); p.vel = Vec3(rndRange(-3, 3), rndRange(0.5f, 3.0f), rndRange(-3, 3));
        p.color = Vec3(1, 1, 0.95f); p.life = p.maxLife = rndRange(0.15f, 0.35f);
        p.size0 = 0.3f; p.size1 = 1.1f; p.alpha = 0.8f; p.additive = 1; p.texKind = 2;
        fx.ps.push_back(p);
    }
    alertEnemies(pos, 40.0f);
    if(throwEffectsOnly)return; // exposure and AI blindness are resolved once by the host
    // the player
    Vec3 eye = cameraPos();
    Vec3 to = eye - pos;
    float d = length(to);
    float facing = dot(normalize(pos - eye), cameraForward(false));
    bool los = d < 0.6f || lineOfSight(pos + Vec3(0, 0.15f, 0), eye);
    float blind = state == ST_PLAY ? flashPlayerBlind(d, facing, los) : 0.0f;
    if (blind > 0.0f) {
        blind *= perkFlashScale(hasPerk(PERK_HARDENED) ? PERK_HARDENED : 0);
        if (blind > flashBlind) { flashBlind = blind; flashBlindTotal = blind; }
        audio.playTinnitus(std::min(blind, 4.5f));
    }
    // the AI
    for (auto& e : enemies) {
        if (!e.alive) continue;
        Vec3 head = e.pos + Vec3(0, 1.6f, 0);
        float de = length(head - pos);
        bool vis = de < 0.6f || lineOfSight(pos + Vec3(0, 0.15f, 0), head);
        float b = flashEnemyBlind(de, vis);
        if (b > e.blindT) e.blindT = b;
    }
}

// ---- appended gadgets: shock charge, EMP charge, combat stim, supply crate
void Game::shockBlast(const Vec3& pos) {
    if(!throwEffectsOnly) {
        audio.playAt(SND_EXPLOSION, pos, cameraPos(), cameraRight(), 0.5f, 1.3f);
        audio.playAt(SND_HITMARKER_HEAD, pos, cameraPos(), cameraRight(), 0.35f, 0.8f);
    }
    LightFx lf;
    lf.pos = pos + Vec3(0, 0.4f, 0); lf.color = Vec3(0.35f, 0.65f, 1.0f); lf.radius = 18.0f; lf.t = lf.maxT = 0.24f;
    lightFx.push_back(lf);
    for (int i = 0; i < 16; i++) {
        Particle p;
        p.pos = pos + Vec3(0, 0.35f, 0);
        p.vel = Vec3(rndRange(-6, 6), rndRange(0.4f, 4.2f), rndRange(-6, 6));
        p.color = Vec3(0.42f, 0.72f, 1.0f);
        p.life = p.maxLife = rndRange(0.2f, 0.5f);
        p.size0 = 0.2f; p.size1 = 0.9f; p.alpha = 0.9f; p.additive = 1; p.texKind = 2;
        fx.ps.push_back(p);
    }
    alertEnemies(pos, 32.0f);
    if (throwEffectsOnly) return;
    for (auto& e : enemies) {
        if (!e.alive) continue;
        const float d = length(e.pos - pos);
        if (d > 6.4f) continue;
        if (d > 0.9f && !lineOfSight(pos + Vec3(0, 0.3f, 0), e.pos + Vec3(0, 1.2f, 0))) continue;
        e.stunT = std::max(e.stunT, 2.2f - d * 0.18f);
        if (e.blindT < 0.4f) e.blindT = 0.4f;
    }
    explode(pos, 6.2f, 55.0f, 12.0f);
}

void Game::empBlast(const Vec3& pos) {
    if(!throwEffectsOnly) {
        audio.playAt(SND_EXPLOSION, pos, cameraPos(), cameraRight(), 0.45f, 1.6f);
        audio.playAt(SND_UI_HOVER, pos, cameraPos(), cameraRight(), 0.5f, 0.5f);
    }
    LightFx lf;
    lf.pos = pos + Vec3(0, 0.5f, 0); lf.color = Vec3(0.55f, 0.35f, 1.0f); lf.radius = 26.0f; lf.t = lf.maxT = 0.45f;
    lightFx.push_back(lf);
    for (int i = 0; i < 24; i++) {
        Particle p;
        p.pos = pos + Vec3(0, 0.5f, 0);
        const float a = (float)i * (6.2831853f / 24.0f);
        p.vel = Vec3(std::cos(a) * rndRange(3, 6), rndRange(0.1f, 1.4f), std::sin(a) * rndRange(3, 6));
        p.color = Vec3(0.62f, 0.44f, 1.0f);
        p.life = p.maxLife = rndRange(0.25f, 0.6f);
        p.size0 = 0.24f; p.size1 = 1.1f; p.alpha = 0.85f; p.additive = 1; p.texKind = 2;
        fx.ps.push_back(p);
    }
    alertEnemies(pos, 28.0f);
    if (throwEffectsOnly) return;
    // Blinds optics: drones lose their feed and deployed hardware inside the ring goes down.
    pvpDroneScanUntil = 0;
    if (pvpm.active) sentryBlast(pos, 9.0f, 400.0f, pvpLocalId());
    explode(pos, 9.0f, 18.0f, 4.0f);
    for (auto& e : enemies) if (e.alive && length(e.pos - pos) < 9.0f) e.stunT = std::max(e.stunT, 1.2f);
}

void Game::useCombatStim() {
    if (stimCharges <= 0) return;
    stimCharges--;
    stimT = 8.0f;
    throwTimer = 0.35f;
    audio.play(SND_PICKUP_HEALTH, 0.5f);          // reuse the medkit sting
    addFeed("COMBAT STIM - HEAL + SPEED", Vec3(0.55f, 1.0f, 0.7f));
    if (!net.active() || net.isHost() || !pvpOn()) {
        if (pvpOn() && pvpm.active) {
            const int id = pvpLocalId();
            if (auto* p = pvpm.find(id)) {
                if (p->alive) {
                    p->health = std::min(pvpMaxHealth(id), p->health + 45.0f);
                    p->armor = std::min(pvpMaxArmor(id), p->armor + 15.0f);
                    player.health = p->health; player.armor = p->armor;
                    pvpSyncVitals(id);
                }
            }
        } else if (state == ST_PLAY) {
            player.health = std::min(100.0f, player.health + 45.0f);
        }
    }
}

void Game::deployAmmoCrate() {
    if (ammoCrateCharges <= 0) return;
    ammoCrateCharges--;
    ammoCrateT = 14.0f;
    ammoCrateAcc = 0.0f;
    ammoCratePos = player.pos + Vec3(0, 0.05f, 0);
    throwTimer = 0.45f;
    audio.play(SND_BOUNCE, 0.45f, 0.1f);
    addFeed("AMMO CRATE DEPLOYED - 14s", Vec3(0.8f, 0.9f, 0.6f));
}

void Game::updateGadgets(float dt) {
    if (stimT > 0.0f) stimT = std::max(0.0f, stimT - dt);
    if (ammoCrateT <= 0.0f) return;
    ammoCrateT = std::max(0.0f, ammoCrateT - dt);
    ammoCrateAcc += dt;
    if (ammoCrateAcc < 0.5f) return;
    ammoCrateAcc = 0.0f;
    if (state != ST_PLAY) return;
    const float reach = 3.6f;
    if (length(player.pos - ammoCratePos) > reach) return;
    for (int i = 0; i < WEAPON_COUNT; i++)
        if (weapons[i].reserve < WEAPONS[i].startReserve) weapons[i].reserve = std::min(WEAPONS[i].startReserve, weapons[i].reserve + std::max(1, WEAPONS[i].magSize));
    grenades = std::min(6, grenades + 1);
    if (flashGren < GRENADE_START_COUNT) flashGren++;
    if (smokeGren < GRENADE_START_COUNT) smokeGren++;
    if (shockCharges < SHOCK_START_COUNT) shockCharges++;
    if (empCharges < EMP_START_COUNT) empCharges++;
    if (stimCharges < STIM_START_COUNT) stimCharges++;
}

void Game::refillGadgetCharges() {
    shockCharges = SHOCK_START_COUNT;
    empCharges = EMP_START_COUNT;
    stimCharges = STIM_START_COUNT;
    ammoCrateCharges = AMMO_CRATE_START_COUNT;
    stimT = 0.0f;
    ammoCrateT = ammoCrateAcc = 0.0f;
}

bool Game::smokeBlocks(const Vec3& a, const Vec3& b) const {
    for (const auto& s : smokes) if (smokeBlocksSegment(s, a, b)) return true;
    return false;
}

void Game::updateSmoke(float dt) {
    for (auto& s : smokes) {
        s.age += dt;
        if (s.age < SMOKE_LIFE - SMOKE_FADE && fxRoom(40)) {      // lazy cloud: a few big grey puffs inside the volume
            s.radius = SMOKE_RADIUS;
            if (rnd01() < dt * 5.0f) {
                float r = smokeRadiusAt(s) * 0.7f;
                Particle p;
                p.pos = s.pos + Vec3(rndRange(-r, r), rndRange(0.0f, r * 0.8f), rndRange(-r, r));
                p.vel = Vec3(rndRange(-0.2f, 0.2f), rndRange(0.05f, 0.3f), rndRange(-0.2f, 0.2f));
                p.color = Vec3(0.62f, 0.63f, 0.64f);
                p.life = p.maxLife = rndRange(3.0f, 4.5f);
                p.size0 = 2.2f; p.size1 = 3.6f; p.alpha = 0.34f; p.additive = 0; p.texKind = 3;
                fx.ps.push_back(p);
            }
        }
    }
    smokes.erase(std::remove_if(smokes.begin(), smokes.end(), [](const SmokeVol& s) { return s.age >= SMOKE_LIFE; }), smokes.end());
}

void Game::detonateGrenade(Grenade& g) {
    if((net.active()||(pvpOn()&&!g.owner)) && !throwEffectsOnly){throwDetonate(g);return;}
    g.alive = false;
    if(g.type==GT_AIR){airBegin(g);return;}
    if (g.owner == 1) { extern void enemyGrenadeDetonate(Game&, Grenade&); enemyGrenadeDetonate(*this, g); return; }   // soldier grenade (enemy_grenade.cpp)
    if (g.type == GT_FLASH) { flashBang(g.pos); return; }
    if (g.type == GT_SMOKE) {
        SmokeVol s; s.pos = g.pos + Vec3(0, 0.9f, 0); s.age = 0.0f;
        smokes.push_back(s);
        if (smokes.size() > 6) smokes.erase(smokes.begin());
        audio.playAt(SND_EXPLODE_TAIL, g.pos, cameraPos(), cameraRight(), 0.35f, 1.6f);
        audio.playAt(SND_BOUNCE, g.pos, cameraPos(), cameraRight(), 0.5f, 0.6f);
        for (int i = 0; i < 14 && fxRoom(20); i++) {
            Particle p;
            p.pos = g.pos + Vec3(0, 0.4f, 0);
            p.vel = Vec3(rndRange(-2.5f, 2.5f), rndRange(0.2f, 1.6f), rndRange(-2.5f, 2.5f));
            p.color = Vec3(0.66f, 0.67f, 0.68f);
            p.life = p.maxLife = rndRange(2.5f, 4.0f);
            p.size0 = 0.8f; p.size1 = 3.2f; p.alpha = 0.40f; p.additive = 0; p.texKind = 3;
            fx.ps.push_back(p);
        }
        return;
    }
    if(g.type==GT_SHOCK){shockBlast(g.pos);return;}
    if(g.type==GT_EMP){empBlast(g.pos);return;}
    if(g.type==GT_DRONE||g.type==GT_DECOY)return;
    const float pvpFrag=pvpOn()&&g.type==GT_FRAG&&!g.impact&&!g.owner?PVP_FRAG_DAMAGE_MULTIPLIER:1.f;
    const float self=g.selfDmg>=0?g.selfDmg:g.dmg*(58.f/165.f);
    explode(g.pos, g.radius, g.dmg*pvpFrag, self*pvpFrag);
}

// B21: forward step + a small aim assist. Started by melee(); the step is eased over a short window and stops at walls.
void Game::updateMeleeLunge(float dt) {
    if (lungeLeft <= 0.0f || lungeT <= 0.0f) { lungeLeft = 0.0f; return; }
    float speed = lungeLeft / std::max(lungeT, 0.016f);
    float step = std::min(lungeLeft, speed * dt);
    Vec3 before = player.pos;
    moveCircle(player.pos, 0.36f, lungeDir * step, 1.8f, STEP_HEIGHT);
    float moved = std::sqrt((player.pos.x - before.x) * (player.pos.x - before.x) + (player.pos.z - before.z) * (player.pos.z - before.z));
    lungeLeft -= step;
    lungeT -= dt;
    if (moved < step * 0.5f) lungeLeft = 0.0f;                // blocked
    if (lungeT <= 0.0f) lungeLeft = 0.0f;
}

// B6: a press that arrived while the hands were busy runs as soon as they are free
void Game::runActionQueue(float dt) {
    if (state != ST_PLAY) { actQueue = ActionQueue(); return; }
    bool ready = false;
    switch (actQueue.kind) {
        case QA_SWITCH:  ready = meleeTimer <= 0.0f && weapons[curWeapon].switchTimer <= 0.28f; break;
        case QA_GRENADE: ready = meleeTimer <= 0.0f && throwTimer <= 0.0f; break;
        case QA_MELEE:   ready = meleeTimer <= 0.0f && throwTimer <= 0.0f; break;
        case QA_RELOAD:  ready = weapons[curWeapon].switchTimer <= 0.2f && throwTimer <= 0.0f && meleeTimer <= 0.0f; break;
        default: break;
    }
    int kind = 0, arg = 0;
    if (!queueTick(actQueue, dt, ready, kind, arg)) return;
    switch (kind) {
        case QA_SWITCH:  switchWeapon(arg); break;
        case QA_GRENADE: throwGrenade(); break;
        case QA_MELEE:   melee(); break;
        case QA_RELOAD:  startReload(); break;
    }
}

// Quick melee with a gun in hand strikes with the weapon (handling/<class>.json "gunBash"); katana and claws keep their own.
bool Game::gunBashWeapon() const {
    return curWeapon!=W_KATANA&&hg::enabled()&&hg::poses(curWeapon).gunBash>0&&!infectionInfected(pvpLocalId());
}

void Game::melee() {
    if(!deathRaceCanFire()||infectionCarrying(pvpLocalId()))return;
    if(infectionShapePacified(pvpLocalId()))return;
    if (infectionOn() && (!infectionCanFight() || (infectionInfected(pvpLocalId()) && gameTime < infectionAttackAt))) return;
    if(rocketArenaOn()||(christmasOn()&&(christmas.stage!=CHRISTMAS_HUNT||!christmasCanFire())))return;
    if(gunshipOperator(gunshipLocalId())||antiAirHandsBusy()||antiAir.equipBlend>.02f)return;
    if(pvpEvolutionOn()&&curWeapon!=W_KATANA&&!(pvpm.evolutionFun&EVO_RULE_SLAP))return;   // the slap of shame
    if(knifeModeOn()||knifeBusy())return;
    if(gameMode==MODE_EXTRACTION && (ex.result || !extractionActive(extractionLocalId())))return;
    if (state != ST_PLAY || player.health <= 0) return;
    if (meleeTimer > 0 || throwTimer > 0) { queuePush(actQueue, QA_MELEE); return; }    // B6: buffered, runs when the hands are free
    cancelReload();
    const bool katana0 = curWeapon == W_KATANA;
    // Katana chain: 0 slash -> 1 back-slash -> 2 overhead finisher, if the next swing is inside
    // KATANA_CHAIN_WIN and the previous one connected. Whiffing or waiting resets the chain.
    const int stage0 = katana0 ? clampInt(katanaChain, 0, 2) : 3;
    meleeStage = stage0;
    const bool claw = infectionInfected(pvpLocalId());
    meleeDur = claw ? infectionLocalClass().duration : (katana0 && stage0 > 0) ? .34f : .50f;
    meleeTimer = meleeDur;

    meleeStruck = false;
    if (infectionInfected(pvpLocalId()))
        infectionAttackAt = gameTime + (infectionLunge ? infectionLungeCooldown() : infectionLocalClass().cooldown);
    {   // B21: lunge + aim assist. A target inside a 10 degree cone pulls the swing onto it and the player steps toward it.
        // Reach, damage and timings are untouched (katana numbers stay): the step just brings the target into the existing reach.
        const float reach0 = katana0 ? (stage0 == 1 ? 3.9f : 3.3f) : 2.7f;
        const float maxL = meleeLungeMax(curWeapon, stage0);
        Vec3 ro = cameraPos(), fw = cameraForward(false);
        std::vector<Vec3> cen; std::vector<int> ids;
        for (int i = 0; i < (int)enemies.size(); i++) {
            if (!enemies[i].alive) continue;
            cen.push_back(enemies[i].pos + Vec3(0, 1.05f, 0)); ids.push_back(i);
        }
        int k = cen.empty() ? -1 : meleeAssistPick(ro, fw, cen.data(), (int)cen.size(), reach0 + maxL + 0.5f, MELEE_ASSIST_CONE_DEG);
        lungeLeft = 0.0f; lungeT = 0.0f;
        if (k >= 0 && canMelee(Vec3(ro.x, player.pos.y, ro.z), 1.0f, cen[k], reach0 + maxL + 0.6f)) {
            Vec3 to = cen[k] - ro;
            Vec3 flat(to.x, 0, to.z);
            float fd = length(flat);
            if (fd > 0.05f) {
                float wantYaw = std::atan2(-to.x, -to.z);          // forward = (-sin yaw, -cos yaw)
                float dy = wantYaw - player.yaw;
                while (dy > PI) dy -= 2.0f * PI;
                while (dy < -PI) dy += 2.0f * PI;
                player.yaw += dy * 0.5f;                            // half way: a nudge, not a snap
                float dist = meleeLungeDist(fd, reach0 * 0.45f, maxL);
                if (dist > 0.05f && player.onGround) { lungeLeft = dist; lungeT = 0.14f; lungeDir = flat / fd; }
            }
        }
    }
    vm.knifeSlash = !vm.knifeSlash;         // alternate straight stab / diagonal slash (commando knife viewmodel)
    if (claw) infectionVoiceAttack(pvpLocalId(), player.pos, infectionLunge);
    else if (audio.ready()) { const bool bash=gunBashWeapon(); audio.play(bash?SND_BASH_SWING:SND_KNIFE, bash?.6f:.45f, 0, bash?1.f:1.15f); }
}

void Game::meleeStrike() {
    if(!deathRaceCanFire()||infectionCarrying(pvpLocalId()))return;
    if(infectionShapePacified(pvpLocalId()))return;
    if (infectionOn() && !infectionCanFight()) return;
    if(rocketArenaOn()||(christmasOn()&&(christmas.stage!=CHRISTMAS_HUNT||!christmasCanFire())))return;
    if(huntOn()){if(huntCanAct(pvpLocalId())&&!disguiseBlocksCombat(hunt,pvpLocalId()))huntWeaponIntent(4,curWeapon);return;}
    if (player.health <= 0 || state != ST_PLAY) return;
    const bool katana = curWeapon == W_KATANA;
    const bool bash = gunBashWeapon();
    const int stage = meleeStage;
    Vec3 f = cameraForward();
    Vec3 ro = cameraPos();
    const float reach = infectionInfected(pvpLocalId())&&pvpm.find(pvpLocalId())->infection.kind==INFECTION_TELEPORTER ? INFECTION_TELEPORT_REACH : katana ? (stage == 1 ? 3.9f : 3.3f) : 2.7f;
    const float dmgMul = katana ? (stage == 0 ? 1.0f : (stage == 1 ? 320.0f / 240.0f : 2.0f)) : 1.0f;
    const float baseDmg = katana ? 85.0f : 55.0f;
    const float halfCos = std::cos(deg2rad(infectionInfected(pvpLocalId()) ? 44.f : stage == 2 ? 65.f : 55.f));

    { float paneT; Vec3 paneHit; int pane = iwRayPane(ro, f, reach, paneT, paneHit);
      if (pane >= 0) iwHitPane(pane, baseDmg, paneHit, f);
      float doorT; int door = iwRayDoor(ro, f, reach, doorT);
      if (door >= 0 && !iwDoors()[door].open) iwToggleDoorLocal(door); }
    float dogHit;if(katana&&evoDogsShot(ro,f,reach,W_KATANA,++sentryRuntime.request,0,dogHit)){katanaChain=0;return;}
    struct Hit { int idx; float dist; };
    Hit hits[4];
    float emplacementDistance=0;
    const int emplacement=sentryRay(ro,f,reach,emplacementDistance);
    int nHits = 0;
    Vec3 feet(ro.x, player.pos.y, ro.z);
    for (int i = 0; i < (int)enemies.size(); i++) {
        Enemy& e = enemies[i];
        if (!e.alive) continue;
        Vec3 to = e.pos + Vec3(0, 1.05f, 0) - ro;
        float d = length(to);
        if (d >= reach || dot(to / std::max(d, 0.001f), f) <= halfCos) continue;
        if (!canMelee(feet, 1.0f, e.pos + Vec3(0, 1.05f, 0), reach + 0.6f)) continue;   // no cutting through a wall/floor
        int slot = nHits;
        for (int k = 0; k < nHits; k++) if (hits[k].dist > d) { slot = k; break; }
        if (slot >= 4) continue;
        for (int k = std::min(nHits, 3); k > slot; k--) hits[k] = hits[k - 1];
        hits[slot] = { i, d };
        nHits = std::min(nHits + 1, 4);
    }

    if (net.active() && !net.coop()) {      // PvP: a melee swing also hurts the nearest enemy-team player in reach
        int peer = -1; float pd = reach;
        for (auto& np : net.players()) {
            if (np.local || !np.alive || (!net.ffa()&&np.team == net.myTeam())) continue;
            Vec3 contact;
            const float height=infectionStalker(np.id)?INFECTION_STALKER_HEIGHT:infectionFlying(np.id)?infectionHarpyHeight((np.presentation.flags&WP_HARPY_AIR)!=0):gunshipOperator(np.id)?1.1f:actorTop(np.id);
            if (!meleeCapsuleContact(ro,f,{np.rx,np.ry,np.rz},height,reach,halfCos,contact)) continue;
            const Vec3 delta=contact-ro;const float d=length(delta);float wall;Vec3 normal;
            if (d >= pd || (d>.01f && rayBallistic(ro,delta/d,std::max(0.f,d-.04f),wall,normal))) continue;
            pd = d; peer = np.id;
        }
        // A claw into a decoy: the host stuns and lights up whoever fell for it.
        float decoyAt = pd;   // a bot in front takes the claw, a fellow infected does not
        for (int k = 0; k < std::min(nHits, 4); ++k)
            if (const auto* own = pvpm.find(enemies[hits[k].idx].pvpBotId); !own || own->team != INFECTION_INFECTED) decoyAt = std::min(decoyAt, hits[k].dist);
        if (const int decoy = infectionInfected(pvpLocalId()) ? infectionHeartContact(ro, f, decoyAt, halfCos, decoyAt) : 0) {
            netPushLocal();
            infectionWorldSend('x', decoy);
            audio.play(SND_KNIFE, 0.65f, 0.0f, 1.0f);
            return;
        }
        if (peer < 0 && nHits == 0 && infectionParanoia()) {   // a blow on a phantom connects like any other, without damage
            Vec3 contact, normal; float wall = reach;
            if (!rayBallistic(ro, f, reach, wall, normal)) wall = reach;
            if (infectionPhantomShot(ro, f, wall, contact)) { audio.play(bash?SND_BASH_HIT:SND_KNIFE, bash?0.75f:0.65f, 0.0f, 1.0f); return; }
        }
        if (peer >= 0 && (nHits == 0 || pd < hits[0].dist)&&(!emplacement||pd<emplacementDistance)) {
            netPushLocal(); // Include current aim/life at contact, including ordinary (non-lunge) claws.
            net.hitPlayer(peer, baseDmg * dmgMul, false, false, katana?W_KATANA:-2);
            audio.play(bash?SND_BASH_HIT:SND_KNIFE, bash?0.75f:0.65f, 0.0f, 1.0f);
            if(!pvpOn()){hitmarker = 0.22f; hitmarkerHead = false;}
            if (katana) { katanaChain = (stage + 1) % 3; katanaChainT = 0.75f; }
            return;
        }
    }

    if(emplacement&&(nHits==0||emplacementDistance<hits[0].dist)) {
        sentrySubmit(emplacement,curWeapon,1,0,++sentryRuntime.request,ro,f);
        audio.play(SND_IMPACT_METAL,.6f);return;
    }
    if (bash) { if (nHits > 0) audio.play(SND_BASH_HIT, 0.75f); }      // a miss is only the swing
    else audio.play(SND_KNIFE, 0.65f, 0.0f, katana ? (stage == 2 ? 0.72f : (stage == 1 ? 1.10f : 1.0f)) : 1.0f);
    if (nHits > 0) {
        const int victims = stage == 2 ? nHits : 1;            // only the finisher cleaves
        hfx.srcTag = katana ? "KATANA" : bash ? "GUN BASH" : "KNIFE";        // kill feed label (the equipped gun is not what killed it)
        for (int k = 0; k < victims; k++) {
            Enemy& e = enemies[hits[k].idx];
            float fall = stage == 2 ? (k == 0 ? 1.0f : (k == 1 ? 0.8f : 0.6f)) : 1.0f;
            float dmg = baseDmg * dmgMul * fall;
            const bool big = e.zKind == ZK_BRUTE || e.zKind == ZK_TANK || e.zKind == ZK_HOST || (e.type == ET_BOSS && !e.zombie);
            if (katana && big) dmg *= 1.5f;                       // the blade is the answer to the big ones
            damageEnemy(e, dmg * powerupDamageMul() * (katana ? upgDamageMul(W_KATANA) : 1.0f), false, e.pos + Vec3(0, 1.2f, 0), true, katana?W_KATANA:-2);
            if (katana && stage == 2 && e.alive) {
                e.hurtT = std::max(e.hurtT, 0.35f);               // finisher stagger
                if (e.zKind == ZK_TANK && e.atkKind == 2) { e.atkKind = 3; e.atkT = 1.1f; e.tele = 0; }   // stop the charge
            }
        }
        hfx.srcTag = nullptr;
        hitmarker = 0.22f;
        hitmarkerHead = false;
        if (katana) {
            katanaChain = (stage + 1) % 3;                        // finisher loops back to the first slash
            katanaChainT = 0.75f;
        }
    } else if (katana) {
        katanaChain = 0;
        katanaChainT = 0;
    }
}

// effects use their own random stream so particles never change the gameplay sequence (pellet spread, AI) - keeps tests and netplay deterministic
static unsigned g_fxSeed = 0x9E3779B9u;
static float fxRnd01() { g_fxSeed ^= g_fxSeed << 13; g_fxSeed ^= g_fxSeed >> 17; g_fxSeed ^= g_fxSeed << 5; return (g_fxSeed & 0xFFFFFFu) / 16777216.0f; }
static float fxRndRange(float a, float b) { return a + (b - a) * fxRnd01(); }

// ===================================================================================================
//  Visual effects: muzzle flash + smoke, casings, per-surface impacts, blood, explosions
//  (sprites are alpha-only, tinted by Particle::color; texKind: 0 soft 1 star 2 flash 3 puff 4 ring 5 fire 6 cross)
// ===================================================================================================
static Particle fxP(const Vec3& pos, const Vec3& vel, const Vec3& col, float life, float s0, float s1, float alpha, int additive, int tex) {
    Particle p;
    p.pos = pos; p.vel = vel; p.color = col;
    p.life = p.maxLife = life;
    p.size0 = s0; p.size1 = s1; p.alpha = alpha;
    p.additive = additive; p.texKind = tex;
    return p;
}

static int g_fxForceSurf = -1;     // debug (MW4_FXTEST=impacts): force the surface kind used by addImpact

int Game::fxCount(int n) const {
    float k = gfxQuality <= 0 ? 0.4f : (gfxQuality == 1 ? 0.7f : 1.0f);
    k *= 0.5f + 0.5f * g_set.fxScale;                 // camera-effects slider also thins impact / flash particles (down to half)
    return std::max(1, (int)(n * k + 0.5f));
}

bool Game::fxRoom(int margin) const {
    int cap = gfxQuality <= 0 ? 150 : (gfxQuality == 1 ? 220 : 280);     // optional puffs are skipped above this
    return (int)fx.ps.size() + margin < cap;
}

void Game::addWeaponFlash(const Vec3& pos, const Vec3& dir, int weapon) {
    muzzleLightColor={1.f,.62f,.22f};
    if(isEnergyWeapon(weapon)) {
        const float size=isChargeWeapon(weapon)?.7f+.9f*chargeFired/CHARGE_FULL_TIME:1.f;
        for(int i=0;i<(gfxQuality>0?2:1);i++){
            Particle pulse=fxP(pos+dir*(.04f+i*.035f),dir*.6f,{.16f,.66f,1.f},.055f,(.09f+i*.045f)*size,(.16f+i*.05f)*size,.8f,1,i?6:0);
            pulse.rot=fxRnd01()*6.28f;fx.ps.push_back(pulse);
        }
        muzzleLightT=.055f;muzzleLightGain=.80f;muzzleLightRadius=5.f;muzzleLightPos=pos+dir*.10f;muzzleLightColor={.16f,.66f,1.f};return;
    }

    const bool enemy = weapon < 0;
    const bool supp = weapon == W_MP7 || weapon == W_SPECTRE;                  // MP7 is the suppressed gun: dim flash, no cross
    float big = 1.0f;
    switch (weapon) {
        case W_SPAS: big = 1.7f; break;                  // 12 gauge: big flash
        case W_M24: big = 1.6f; break;                  // sniper
        case W_DEAGLE: big = 1.5f; break;                  // hand cannon
        case W_FLINTKNOCK: big = 1.9f; break;              // black powder: the biggest flash of any pistol
        case W_M320: big = 1.5f; break;                  // launcher
        case W_SKIPJACK: big = 1.1f; break;
        case W_VIPER9: big = 0.75f; break;               // short barrel, small round
        case W_AK: big = 1.15f; break;
        case W_M134: big = 0.85f; break;                 // minigun strobes fast, keep each flash smaller
        case W_MP7: big = 0.4f; break;
        default: break;
    }
    if (enemy) big = 0.8f;
    else big *= lerpf(1.0f, 0.55f, adsT);          // keep the sight picture readable when aiming
    Vec3 up0 = std::fabs(dir.y) > 0.95f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
    Vec3 side = normalize(cross(dir, up0));
    Vec3 up2 = cross(side, dir);

    if (supp) {
        fx.ps.push_back(fxP(pos + dir * 0.04f, dir * 0.3f, Vec3(1.0f, 0.72f, 0.42f), 0.05f, 0.14f, 0.20f, 0.6f, 1, 0));
        Particle q = fxP(pos + dir * 0.03f, Vec3(), Vec3(1.0f, 0.78f, 0.5f), 0.04f, 0.20f, 0.28f, 0.45f, 1, 6);
        q.rot = fxRnd01() * 6.28f;
        fx.ps.push_back(q);
    } else {
        fx.ps.push_back(fxP(pos + dir * 0.04f, dir * 0.6f, Vec3(1.0f, 0.95f, 0.75f), 0.045f, 0.10f * big, 0.15f * big, 0.9f, 1, 0));   // hot core
        Particle a = fxP(pos + dir * 0.07f, dir * 0.4f, Vec3(1.0f, 0.78f, 0.38f), fxRndRange(0.045f, 0.06f), 0.40f * big, 0.52f * big, 0.9f, 1, 6);
        a.rot = fxRnd01() * 6.28f; a.rotVel = fxRndRange(-5.0f, 5.0f);
        fx.ps.push_back(a);
        Particle b = fxP(pos + dir * 0.10f, dir * 1.0f, Vec3(1.0f, 0.60f, 0.22f), fxRndRange(0.05f, 0.065f), 0.26f * big, 0.40f * big, 0.65f, 1, 1);
        b.rot = fxRnd01() * 6.28f; b.rotVel = fxRndRange(-8.0f, 8.0f);
        fx.ps.push_back(b);
        int tongues = (weapon == W_SPAS) ? 3 : 1;           // flame tongue(s) along the barrel (stretched sprite)
        for (int i = 0; i < tongues; i++) {
            float L = (0.30f + fxRnd01() * 0.14f) * big;
            Vec3 d = dir;
            if (tongues > 1) d = normalize(dir + side * fxRndRange(-0.14f, 0.14f) + up2 * fxRndRange(-0.14f, 0.14f));
            Particle t = fxP(pos + d * (L + 0.02f), d * 2.0f, Vec3(1.0f, 0.58f, 0.18f), 0.05f, 0.07f * big, 0.04f * big, 0.8f, 1, 0);
            t.streak = L;
            fx.ps.push_back(t);
        }
    }

    // burning-powder sparks
    int ns = fxCount(supp ? 1 : (weapon == W_SPAS || weapon == W_FLINTKNOCK ? 7 : 4));
    for (int i = 0; i < ns; i++) {
        Vec3 v = dir * fxRndRange(6.0f, 16.0f) + side * fxRndRange(-2.5f, 2.5f) + up2 * fxRndRange(-2.5f, 2.5f);
        Particle s = fxP(pos + dir * 0.05f, v, Vec3(1.0f, fxRndRange(0.55f, 0.85f), 0.22f), fxRndRange(0.09f, 0.2f), 0.018f, 0.012f, 1.0f, 1, 0);
        s.streak = 0.16f; s.gravity = 4.0f;
        fx.ps.push_back(s);
    }

    // barrel smoke: a few slow rising wisps (more from the big guns); skipped when the particle budget is spent
    if (fxRoom(30)) {
        bool heavy = weapon == W_SPAS || weapon == W_M24 || weapon == W_DEAGLE || weapon == W_M320 || weapon == W_FLINTKNOCK;
        int nw = supp ? (fxRnd01() < 0.6f ? 1 : 0) : (heavy ? 3 : (enemy ? (fxRnd01() < 0.25f ? 1 : 0) : (fxRnd01() < 0.55f ? 1 : 0)));
        nw = (int)(nw * (gfxQuality <= 0 ? 0.5f : 1.0f) + 0.5f);
        for (int i = 0; i < nw; i++) {
            Vec3 v = dir * fxRndRange(0.7f, 2.0f) + Vec3(0, fxRndRange(0.25f, 0.6f), 0) + side * fxRndRange(-0.18f, 0.18f);
            float g = fxRndRange(0.62f, 0.78f);
            Particle w = fxP(pos + dir * fxRndRange(0.02f, 0.14f), v, Vec3(g, g, g), fxRndRange(0.7f, 1.4f) * (heavy ? 1.3f : 1.0f),
                             0.05f, (heavy ? 0.42f : 0.26f), supp ? 0.10f : 0.15f, 0, 3);
            w.drag = 1.7f; w.gravity = -0.12f; w.rot = fxRnd01() * 6.28f; w.rotVel = fxRndRange(-1.0f, 1.0f);
            fx.ps.push_back(w);
        }
    }

    // short light pulse at the muzzle (point light slot 0)
    muzzleLightT = supp ? 0.04f : (weapon == W_SPAS ? 0.09f : 0.065f);
    muzzleLightGain = supp ? 0.28f : (weapon == W_SPAS ? 1.15f : (enemy ? 0.7f : (weapon == W_DEAGLE || weapon == W_M24 ? 1.1f : 1.0f)));
    muzzleLightRadius = supp ? 4.0f : (weapon == W_SPAS ? 9.0f : 7.0f);
    muzzleLightPos = pos + dir * 0.15f;
}

// generic flash (enemy rifles, scripted shots)
void Game::addMuzzleFlash(const Vec3& pos, const Vec3& dir) {
    addWeaponFlash(pos, dir, -1);
}

void Game::spawnCasing(const Vec3& pos, const Vec3& vel, int weapon) {
    Casing c;
    c.pos = pos;
    c.vel = vel;
    c.kind = casingKindFor(weapon);
    c.rot = Vec3(fxRnd01() * 6, fxRnd01() * 6, fxRnd01() * 6);
    c.rotVel = Vec3(fxRndRange(-20, 20), fxRndRange(-20, 20), fxRndRange(-20, 20));
    c.life = c.kind == CAS_SHOTGUN ? 12.0f : 8.0f;
    if (casings.size() > 90) casings.erase(casings.begin());
    casings.push_back(c);
}

void Game::addTracer(const Vec3& a, const Vec3& b, float spread,int weapon) {
    Vec3 d = b - a;
    float len = length(d);
    if (len < 0.1f) return;
    Vec3 n = d / len;
    int count = (int)clampf(len / 2.6f, 2.0f, 7.0f);
    for (int i = 0; i < count; i++) {
        float t = (float)i / count;
        Particle p;
        p.pos = lerp(a, b, t) + Vec3(rndRange(-spread, spread), rndRange(-spread, spread), rndRange(-spread, spread));
        p.vel = n * rndRange(10.0f, 24.0f);
        p.color = isEnergyWeapon(weapon)?Vec3(.16f,.66f,1.f):Vec3(1.0f, rndRange(0.72f, 0.9f), 0.48f);
        p.life = p.maxLife = rndRange(0.035f, 0.075f);
        p.size0 = 0.035f;
        p.size1 = 0.02f;
        p.alpha = 0.9f;
        p.additive = 1;
        fx.ps.push_back(p);
    }
}

// surface impact: particles + bullet-hole decal keyed by what was hit (concrete / metal / sand / wood / ground). flesh -> addBlood
void Game::addImpact(const Vec3& pos, const Vec3& normal, bool flesh, float dmg, bool head) {
    Vec3 n = normalize(normal);
    if (flesh) { addBlood(pos, n, dmg, head); return; }
    Vec3 up = std::fabs(n.y) > 0.9f ? Vec3(0, 0, 1) : Vec3(0, 1, 0);
    Vec3 t = normalize(cross(up, n));
    Vec3 b = cross(n, t);
    Vec3 inc = normalize(pos - cameraPos());                 // approximate incoming direction (player shots; good enough for enemy shots)
    Vec3 refl = inc - n * (2.0f * dot(inc, n));
    int sk = g_fxForceSurf >= 0 ? g_fxForceSurf : surfaceKindAt(pos);
    bool room = fxRoom(12);
    auto tang = [&](float a) { return t * fxRndRange(-a, a) + b * fxRndRange(-a, a); };
    auto puff = [&](const Vec3& col, float alpha, float s0, float s1, float life, float speed) {
        Particle p = fxP(pos + n * 0.04f, n * fxRndRange(0.2f, 1.0f) * speed + tang(0.5f * speed), col, fxRndRange(life * 0.6f, life), s0, s1, alpha, 0, 3);
        p.drag = 2.4f; p.rot = fxRnd01() * 6.28f; p.rotVel = fxRndRange(-1.5f, 1.5f);
        fx.ps.push_back(p);
    };
    auto grain = [&](const Vec3& col, float size, float speed, float life, int bounce) {      // small solid chip / clod / splinter
        Particle p = fxP(pos + n * 0.02f, n * fxRndRange(0.4f, 1.0f) * speed + tang(0.6f * speed), col, fxRndRange(life * 0.6f, life), size, size * 0.8f, 1.0f, 0, 0);
        p.gravity = 12.0f; p.bounce = bounce; p.rot = fxRnd01() * 6.28f; p.rotVel = fxRndRange(-12.0f, 12.0f);
        fx.ps.push_back(p);
    };
    auto spark = [&](const Vec3& dirv, float speed, float streak, float life, float grav) {
        Particle p = fxP(pos + n * 0.02f, dirv * speed, Vec3(1.0f, fxRndRange(0.78f, 0.95f), 0.5f), fxRndRange(life * 0.6f, life), 0.02f, 0.014f, 1.0f, 1, 0);
        p.streak = streak; p.gravity = grav;
        fx.ps.push_back(p);
    };

    Decal d;
    d.pos = pos; d.normal = n; d.rot = fxRnd01() * 6.28f;
    d.life = d.maxLife = 25.0f;
    switch (sk) {
        case SURF_METAL: {
            if (room) {
                int ns = fxCount(7);
                for (int i = 0; i < ns; i++) spark(normalize(n * fxRndRange(0.3f, 1.0f) + tang(0.9f) + refl * fxRndRange(0.0f, 0.8f)), fxRndRange(3.0f, 9.0f), 0.2f, 0.3f, 7.0f);
                int nr = fxCount(2);
                for (int i = 0; i < nr; i++) {           // ricochet streak: fast, thin, short-lived
                    Particle p = fxP(pos + n * 0.03f, normalize(refl + tang(0.18f)) * fxRndRange(16.0f, 28.0f), Vec3(1.0f, 0.92f, 0.70f), fxRndRange(0.10f, 0.17f), 0.012f, 0.008f, 1.0f, 1, 0);
                    p.streak = 0.55f;
                    fx.ps.push_back(p);
                }
                puff(Vec3(0.55f, 0.55f, 0.56f), 0.12f, 0.06f, 0.22f, 0.5f, 0.6f);
            }
            fx.ps.push_back(fxP(pos + n * 0.03f, Vec3(), Vec3(1.0f, 0.78f, 0.45f), 0.06f, 0.10f, 0.20f, 0.85f, 1, 0));   // hot glint
            d.color = Vec3(0.06f, 0.06f, 0.07f); d.size = fxRndRange(0.08f, 0.12f); d.sub = 1;
            break;
        }
        case SURF_WOOD: {
            if (room) {
                int ns = fxCount(6);
                for (int i = 0; i < ns; i++) {           // splinters: thin light-brown slivers
                    Particle p = fxP(pos + n * 0.02f, normalize(n * fxRndRange(0.4f, 1.0f) + tang(0.8f)) * fxRndRange(1.5f, 4.2f),
                                     Vec3(0.60f, 0.42f, 0.22f) * fxRndRange(0.7f, 1.1f), fxRndRange(0.3f, 0.6f), 0.014f, 0.01f, 1.0f, 0, 0);
                    p.streak = fxRndRange(0.08f, 0.16f); p.gravity = 9.0f; p.bounce = (i < 2) ? 1 : 0;
                    fx.ps.push_back(p);
                }
                puff(Vec3(0.52f, 0.40f, 0.27f), 0.22f, 0.08f, 0.32f, 0.7f, 0.7f);
            }
            d.color = Vec3(0.07f, 0.04f, 0.022f); d.size = fxRndRange(0.10f, 0.16f); d.sub = 2;
            break;
        }
        case SURF_SAND: {
            if (room) {
                int np = fxCount(3);
                for (int i = 0; i < np; i++) puff(Vec3(0.78f, 0.66f, 0.45f), 0.36f, 0.12f, fxRndRange(0.4f, 0.65f), 1.1f, 1.0f);
                int ng = fxCount(4);
                for (int i = 0; i < ng; i++) grain(Vec3(0.72f, 0.60f, 0.40f), 0.02f, 3.0f, 0.6f, i < 2 ? 1 : 0);
            }
            d.color = Vec3(0.30f, 0.24f, 0.16f); d.size = fxRndRange(0.12f, 0.20f); d.sub = 3;
            break;
        }
        case SURF_GROUND: {
            if (room) {
                int np = fxCount(2);
                for (int i = 0; i < np; i++) puff(Vec3(0.36f, 0.29f, 0.21f), 0.40f, 0.12f, fxRndRange(0.4f, 0.6f), 1.0f, 0.9f);
                int ng = fxCount(4);
                for (int i = 0; i < ng; i++) grain(Vec3(0.20f, 0.15f, 0.10f), fxRndRange(0.03f, 0.05f), 3.0f, 0.7f, i < 2 ? 1 : 0);
            }
            d.color = Vec3(0.08f, 0.06f, 0.04f); d.size = fxRndRange(0.14f, 0.22f); d.sub = 3;
            break;
        }
        default: {   // concrete / asphalt: grey dust, pale chips, a couple of weak sparks
            if (room) {
                int np = fxCount(2);
                for (int i = 0; i < np; i++) puff(Vec3(0.64f, 0.62f, 0.59f), 0.32f, 0.10f, fxRndRange(0.38f, 0.6f), 0.9f, 0.9f);
                int ng = fxCount(4);
                for (int i = 0; i < ng; i++) grain(Vec3(0.52f, 0.51f, 0.48f) * fxRndRange(0.7f, 1.1f), fxRndRange(0.018f, 0.03f), 3.5f, 0.55f, i < 2 ? 1 : 0);
                int ns = fxCount(2);
                for (int i = 0; i < ns; i++) spark(normalize(n + tang(0.9f)), fxRndRange(2.0f, 6.0f), 0.12f, 0.2f, 8.0f);
            }
            d.color = Vec3(0.045f, 0.045f, 0.045f); d.size = fxRndRange(0.12f, 0.20f); d.sub = 0;
            break;
        }
    }
    fx.decals.push_back(d);
}

// blood on an enemy hit: red mist + droplets scaled by damage (headshots bigger), a few short-lived splats on the ground / wall behind
void Game::addBlood(const Vec3& pos, const Vec3& normal, float dmg, bool head) {
    Vec3 camP = cameraPos();
    if (length(pos - camP) < 1.2f) return;                   // being hit yourself: no blood floating at the camera
    Vec3 n = normalize(normal);
    if (dot(n, camP - pos) < 0.0f) n = n * -1.0f;            // n faces the shooter (callers pass either sign)
    Vec3 bd = n * -1.0f;                                     // bullet direction
    Vec3 up = std::fabs(n.y) > 0.9f ? Vec3(0, 0, 1) : Vec3(0, 1, 0);
    Vec3 t = normalize(cross(up, n));
    Vec3 b = cross(n, t);
    float k = dmg > 0.0f ? clampf(dmg / 40.0f, 0.5f, 2.0f) : 0.8f;
    if (head) k *= 1.4f;

    int mist = fxCount(head ? 4 : 2);
    for (int i = 0; i < mist; i++) {
        Particle p = fxP(pos + n * 0.03f, n * fxRndRange(0.3f, 1.2f) + t * fxRndRange(-0.5f, 0.5f) + b * fxRndRange(-0.5f, 0.5f), Vec3(0.40f, 0.02f, 0.02f),
                         fxRndRange(0.25f, 0.5f), 0.05f * k, fxRndRange(0.18f, 0.26f) * k, 0.36f, 0, 3);
        p.drag = 3.0f; p.rot = fxRnd01() * 6.28f;
        fx.ps.push_back(p);
    }
    int nd = fxCount((int)(5.0f + 5.0f * k));
    for (int i = 0; i < nd; i++) {
        Vec3 v = n * fxRndRange(0.6f, 3.6f) * (0.7f + 0.4f * k) + t * fxRndRange(-1.6f, 1.6f) + b * fxRndRange(-1.2f, 1.8f) + bd * fxRndRange(0.0f, 0.8f);
        Particle p = fxP(pos, v, Vec3(fxRndRange(0.32f, 0.5f), 0.02f, 0.02f), fxRndRange(0.3f, 0.75f), fxRndRange(0.016f, 0.03f), 0.012f, 1.0f, 0, 0);
        p.streak = fxRndRange(0.06f, 0.13f); p.gravity = 10.0f; p.bounce = (i & 1) ? 1 : 0;
        fx.ps.push_back(p);
    }

    // splats: where the bullet would have carried on (wall / floor behind) and on the floor below
    float tt = 0; Vec3 wn;
    if (fxRnd01() < (head ? 0.9f : 0.55f) && rayWorld(pos, bd, 3.5f, tt, wn)) {
        Decal d; d.kind = 2; d.pos = pos + bd * tt; d.normal = wn; d.rot = fxRnd01() * 6.28f;
        d.size = fxRndRange(0.22f, 0.40f) * (0.8f + 0.3f * k); d.color = Vec3(0.30f, 0.02f, 0.02f); d.alpha = 0.85f;
        d.life = d.maxLife = 14.0f;
        fx.decals.push_back(d);
    }
    if (fxRnd01() < (head ? 0.8f : 0.45f) && rayWorld(pos, Vec3(0, -1, 0), 3.0f, tt, wn)) {
        Decal d; d.kind = 2; d.pos = pos + Vec3(0, -tt, 0); d.normal = wn; d.rot = fxRnd01() * 6.28f;
        d.size = fxRndRange(0.2f, 0.36f) * (0.8f + 0.3f * k); d.color = Vec3(0.26f, 0.015f, 0.015f); d.alpha = 0.8f;
        d.life = d.maxLife = 14.0f;
        fx.decals.push_back(d);
    }
}

// grenade / M320 explosion visuals: fireball, dark smoke column, dust, debris, sparks, shock ring, scorch marks, light flash.
// (damage, sound and camera shake stay in explode())
void Game::explodeFx(const Vec3& pos, float radius) {
    palaceBlast(pos,radius);
    combatBlast(pos,radius);
    float sc = clampf(radius / 5.5f, 0.7f, 1.6f);
    float tt = 0; Vec3 gn(0, 1, 0);
    Vec3 base = pos;
    bool onGround = false;
    if (rayWorld(pos + Vec3(0, 0.3f, 0), Vec3(0, -1, 0), 3.5f, tt, gn)) {
        base = pos + Vec3(0, 0.3f - tt, 0);
        onGround = true;
    }

    // --- fireball: bright core + staggered orange blobs
    fx.ps.push_back(fxP(pos + Vec3(0, 0.3f, 0), Vec3(0, 0.8f, 0), Vec3(1.0f, 0.90f, 0.62f), 0.40f, 1.3f * sc, 4.4f * sc, 1.0f, 1, 5));
    Particle fl = fxP(pos + Vec3(0, 0.4f, 0), Vec3(), Vec3(1.0f, 0.86f, 0.6f), 0.10f, 5.0f * sc, 8.0f * sc, 0.85f, 1, 2);
    fx.ps.push_back(fl);
    int nf = fxCount(10);
    for (int i = 0; i < nf; i++) {
        Vec3 d = normalize(Vec3(fxRndRange(-1, 1), fxRndRange(-0.1f, 1.0f), fxRndRange(-1, 1)));
        Particle p = fxP(pos + Vec3(0, 0.3f, 0) + d * fxRndRange(0.0f, 0.9f * sc), d * fxRndRange(2.0f, 5.5f) + Vec3(0, 1.2f, 0),
                         Vec3(1.0f, fxRndRange(0.34f, 0.58f), 0.08f), fxRndRange(0.45f, 0.85f), fxRndRange(0.8f, 1.3f) * sc, fxRndRange(2.2f, 3.4f) * sc, 0.85f, 1, 5);
        p.drag = 3.0f; p.delay = fxRndRange(0.0f, 0.14f); p.rot = fxRnd01() * 6.28f; p.rotVel = fxRndRange(-2.0f, 2.0f);
        fx.ps.push_back(p);
    }
    int na = fxCount(4);
    for (int i = 0; i < na; i++) {       // afterglow: dim red blobs that rise
        Particle p = fxP(pos + Vec3(fxRndRange(-0.7f, 0.7f), fxRndRange(0.3f, 1.2f), fxRndRange(-0.7f, 0.7f)), Vec3(fxRndRange(-0.5f, 0.5f), fxRndRange(1.0f, 2.2f), fxRndRange(-0.5f, 0.5f)),
                         Vec3(0.62f, 0.20f, 0.05f), fxRndRange(0.9f, 1.3f), 2.0f * sc, 4.0f * sc, 0.5f, 1, 5);
        p.delay = 0.12f + fxRnd01() * 0.1f; p.drag = 1.5f; p.rot = fxRnd01() * 6.28f;
        fx.ps.push_back(p);
    }

    // --- dark smoke column rising from the blast
    int ns = fxCount(12);
    for (int i = 0; i < ns; i++) {
        float g = fxRndRange(0.05f, 0.11f);
        Particle p = fxP(base + Vec3(fxRndRange(-0.5f, 0.5f), fxRndRange(0.3f, 1.0f), fxRndRange(-0.5f, 0.5f)), Vec3(fxRndRange(-0.8f, 0.8f), fxRndRange(2.0f, 4.6f), fxRndRange(-0.8f, 0.8f)),
                         Vec3(g, g, g * 0.95f), fxRndRange(2.6f, 4.4f), fxRndRange(1.0f, 1.5f) * sc, fxRndRange(3.2f, 4.6f) * sc, 0.92f, 0, 3);
        p.drag = 0.9f; p.gravity = -0.25f; p.delay = fxRndRange(0.0f, 0.5f); p.rot = fxRnd01() * 6.28f; p.rotVel = fxRndRange(-0.6f, 0.6f);
        fx.ps.push_back(p);
    }
    // ground dust cloud rolling outward
    int nd = fxCount(8);
    for (int i = 0; i < nd; i++) {
        float a = fxRnd01() * 6.2832f, sp = fxRndRange(3.0f, 7.0f);
        Particle p = fxP(base + Vec3(0, 0.4f, 0), Vec3(std::cos(a) * sp, fxRndRange(0.2f, 1.0f), std::sin(a) * sp), Vec3(0.36f, 0.31f, 0.26f),
                         fxRndRange(1.2f, 2.2f), 0.9f * sc, fxRndRange(2.4f, 3.4f) * sc, 0.40f, 0, 3);
        p.drag = 2.2f; p.delay = fxRndRange(0.0f, 0.1f); p.rot = fxRnd01() * 6.28f;
        fx.ps.push_back(p);
    }
    // --- debris chunks (collide with the real floor) and hot sparks
    int nc = fxCount(14);
    for (int i = 0; i < nc; i++) {
        float a = fxRnd01() * 6.2832f, sp = fxRndRange(4.0f, 12.0f);
        float g = fxRndRange(0.10f, 0.26f);
        Particle p = fxP(pos + Vec3(0, 0.3f, 0), Vec3(std::cos(a) * sp, fxRndRange(4.0f, 12.0f), std::sin(a) * sp), Vec3(g, g * 0.95f, g * 0.88f),
                         fxRndRange(1.2f, 2.2f), fxRndRange(0.07f, 0.13f), fxRndRange(0.06f, 0.10f), 1.0f, 0, 0);
        p.gravity = 16.0f; p.bounce = 1; p.rot = fxRnd01() * 6.28f; p.rotVel = fxRndRange(-10.0f, 10.0f);
        fx.ps.push_back(p);
    }
    int nsp = fxCount(18);
    for (int i = 0; i < nsp; i++) {
        Vec3 d = normalize(Vec3(fxRndRange(-1, 1), fxRndRange(-0.1f, 1.2f), fxRndRange(-1, 1)));
        Particle p = fxP(pos + Vec3(0, 0.3f, 0), d * fxRndRange(6.0f, 16.0f), Vec3(1.0f, fxRndRange(0.55f, 0.85f), 0.3f), fxRndRange(0.4f, 0.9f), 0.025f, 0.015f, 1.0f, 1, 0);
        p.streak = 0.35f; p.gravity = 9.0f;
        fx.ps.push_back(p);
    }
    // --- shock rings on the ground
    Vec3 rp = base + Vec3(0, 0.07f, 0);
    Particle r1 = fxP(rp, Vec3(), Vec3(0.88f, 0.82f, 0.72f), 0.55f, 0.6f, radius * 2.6f, 0.55f, 0, 4);
    r1.orient = 1; r1.rot = fxRnd01() * 6.28f;
    fx.ps.push_back(r1);
    Particle r2 = fxP(rp + Vec3(0, 0.02f, 0), Vec3(), Vec3(1.0f, 0.62f, 0.26f), 0.30f, 0.4f, radius * 1.6f, 0.7f, 1, 4);
    r2.orient = 1; r2.rot = fxRnd01() * 6.28f;
    fx.ps.push_back(r2);

    // --- scorch marks: ground below + the nearest wall within reach
    if (onGround) {
        Decal d; d.kind = 1; d.pos = base; d.normal = gn; d.rot = fxRnd01() * 6.28f;
        d.size = 2.6f * sc; d.color = Vec3(0.03f, 0.028f, 0.026f); d.alpha = 0.9f;
        d.life = d.maxLife = 45.0f;
        fx.decals.push_back(d);
    }
    float bestT = radius * 0.5f; Vec3 wn, bestN, bestDir; bool wall = false;
    static const Vec3 dirs[4] = {Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 0, 1), Vec3(0, 0, -1)};
    Vec3 wc = pos + Vec3(0, 0.4f, 0);
    for (int i = 0; i < 4; i++) {
        float t2 = 0;
        if (rayWorld(wc, dirs[i], bestT, t2, wn) && t2 < bestT && std::fabs(wn.y) < 0.5f) { bestT = t2; bestN = wn; bestDir = dirs[i]; wall = true; }
    }
    if (wall) {
        Decal d; d.kind = 1; d.pos = wc + bestDir * bestT; d.normal = bestN; d.rot = fxRnd01() * 6.28f;
        d.size = 1.9f * sc * (1.0f - bestT / radius * 0.6f); d.color = Vec3(0.03f, 0.028f, 0.026f); d.alpha = 0.85f;
        d.life = d.maxLife = 45.0f;
        fx.decals.push_back(d);
    }

    // --- light: an intense short flash on top of the lingering glow
    LightFx lf;
    lf.pos = pos + Vec3(0, 0.6f, 0);
    lf.color = Vec3(1.0f, 0.85f, 0.6f);
    lf.radius = 26.0f;
    lf.t = lf.maxT = 0.12f;
    lightFx.push_back(lf);
}

void Game::addFeed(const std::string& label, const Vec3& color) {
    FeedEntry f;
    f.text = label;       // notices only; kills use addKillFeed (hud_fx.cpp)
    f.color = Vec4(color, 1.0f);
    f.t = 6.0f;
    feeds.insert(feeds.begin(), f);
    if (feeds.size() > 6) feeds.pop_back();
}

void Game::spawnPickup(const Vec3& pos, int forceType) {
    Pickup p;
    p.pos = Vec3(pos.x, pos.y + 0.28f, pos.z);       // pos.y = the floor it drops on (upper floors / roofs on the multi-level maps)
    float r = rnd01();
    p.type = forceType >= 0 ? forceType : (r < 0.55f ? 0 : 1);
    if (p.type == 3) p.armor = ARMOR_VEST;          // armor vest
    p.life = 45.0f;
    p.phase = rnd01() * 6.28f;
    pickups.push_back(p);
}

bool Game::findSupplyPoint(const Vec3& from, Vec3& point, float radius) {
    if (!nav.ready()) return false;
    for (int attempt = 0; attempt < 24; attempt++) {
        Vec3 p;
        if (!nav.randomFreeNear(from, radius, p)) continue;
        Vec3 d = p - from; d.y = 0;
        if (length2(d) < 25 || length2(d) > radius * radius ||
            p.x < bounds.minX + 1.1f || p.x > bounds.maxX - 1.1f ||
            p.z < bounds.minZ + 1.1f || p.z > bounds.maxZ - 1.1f) continue;
        p.y = groundHeightAt(p.x, p.z, .36f, p.y, STEP_HEIGHT);
        if (circleBlocked(p.x, p.z, p.y, .36f, 1.82f, 0) || trav.deepAt(p.x, p.z, p.y)) continue;
        bool hazard = false;
        for (const auto& k : trav.kills)
            if (p.x + .36f > k.box.mn.x && p.x - .36f < k.box.mx.x &&
                p.z + .36f > k.box.mn.z && p.z - .36f < k.box.mx.z &&
                p.y + 1.82f > k.box.mn.y && p.y < k.box.mx.y) { hazard = true; break; }
        if (hazard) continue;
        std::vector<Vec3> path;
        if (!nav.findPath(from, p, path) || nav.lastPathPartial() || path.empty() ||
            length(path.back() - p) > 1 || nav.pathLength(from, path) > radius * 3) continue;
        point = p;
        return true;
    }
    return false;
}

void Game::spawnSupplyDrop() {
    Vec3 p;
    if (!findSupplyPoint(player.pos, p)) return;
    spawnPickup(p, 2);
    bool withArmor = rnd01() < 0.40f;              // supply drops sometimes carry a vest
    if (withArmor) pickups.back().armor = ARMOR_SUPPLY;
    addFeed(withArmor ? "SUPPLY DROP INBOUND - ARMOR INCLUDED" : "SUPPLY DROP INBOUND", Vec3(0.55f, 0.85f, 1.0f));
    audio.play(SND_UI, 0.4f, -0.2f);
}

void Game::explode(const Vec3& pos, float radius, float maxDmg, float playerMaxDmg) {
    if(waveSupportActive()&&(!net.active()||net.isHost())&&!throwEffectsOnly&&radius>0)for(auto&build:coopTactics.builds)if(build.hp>0) {
        const float distance=length(build.pos+Vec3(0,.6f,0)-pos);
        if(distance<radius){Vec3 direction=build.pos+Vec3(0,.6f,0)-pos;float wall;Vec3 normal;const float lengthTo=length(direction);if(lengthTo<.01f||!rayWorldGrid(pos,direction/lengthTo,std::max(0.f,lengthTo-.1f),wall,normal,true,CF_NO_VISION))build.hp=std::max(0.f,build.hp-maxDmg*(1-distance/radius));}
    }
    audio.playAt(SND_EXPLOSION, pos, cameraPos(), cameraRight(), 1.0f);
    alertEnemies(pos, 60.0f);
    iwBlast(pos, radius);   // shatter nearby glass, blow doors open

    explodeFx(pos, radius);       // fireball, smoke column, debris, shock ring, scorch decals (see above)

    LightFx lf;
    lf.pos = pos;
    lf.color = Vec3(1.0f, 0.52f, 0.18f);
    lf.radius = 18.0f;
    lf.t = lf.maxT = 0.55f;
    lightFx.push_back(lf);

    float pd = length(player.pos - pos);
    audio.playAt(SND_EXPLODE_TAIL, pos, cameraPos(), cameraRight(), 0.55f);     // low rumble tail
    if (pd < 8.0f && state == ST_PLAY) audio.playTinnitus(1.0f + 2.0f * (1.0f - pd / 8.0f));   // ear ringing after a close blast
    { float sk = clampf(1.0f - pd / 32.0f, 0.0f, 1.0f); player.shake = std::min(1.3f, player.shake + sk * (0.45f + 0.75f * sk)); }   // camera shake falls off with distance

    hfx.srcTag = explodeIsLauncher ? WEAPON_SHORT[explodeWeapon>=0?explodeWeapon:W_M320] : "FRAG";     // kill feed label
    for (auto& e : enemies) {
        if (!e.alive || !explodeHurtEnemies) continue;     // (boss rockets / acid do not hurt their own side)
        float d = length(e.pos - pos);
        if (d < radius) {
            float dmg = maxDmg * (1.0f - d / radius);
            damageEnemy(e, dmg, false, e.pos + Vec3(0, 1.0f, 0), false, explodeIsLauncher?(explodeWeapon>=0?explodeWeapon:W_M320):-2);
            if (e.alive) e.hurtT = std::max(e.hurtT, 0.5f);          // blast stagger (45% speed)
        }
    }
    hfx.srcTag = nullptr;
    float pr = radius * (7.0f / 8.0f);
    if (pd < pr && state == ST_PLAY && explodeHurtPlayer) {
        float pm = playerMaxDmg >= 0.0f ? playerMaxDmg : maxDmg * (58.0f / 165.0f);
        damagePlayer(pm * (1.0f - pd / pr), pos);
    }
    if (pd < pr && pd > 0.5f && state == ST_PLAY && !throwEffectsOnly) {                  // blast shove: away from the centre, a little up
        float k = 1.0f - pd / pr;
        Vec3 away = player.pos - pos;
        away.y = 0.0f;
        float al = length(away);
        if (al > 0.001f) {
            player.vel.x += away.x / al * 6.0f * k;
            player.vel.z += away.z / al * 6.0f * k;
            float sp = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
            if (sp > 9.0f) { player.vel.x *= 9.0f / sp; player.vel.z *= 9.0f / sp; }
        }
        player.vel.y += 2.0f * k;
    }
    // Apply actor damage against the intact cover before opening a breach. The
    // replicated visual-only explosion cannot damage the same panel again.
    if(!throwEffectsOnly){deathRaceBlast(pos,radius,maxDmg,gunshipLocalId());structureBlast(pos,radius,maxDmg,gunshipLocalId(),explodeIsLauncher?(explodeWeapon>=0?explodeWeapon:W_M320):-2);sentryBlast(pos,radius,maxDmg,explodeHurtEnemies?gunshipLocalId():-1);}
}

void Game::damageEnemy(Enemy& e, float dmg, bool head, const Vec3& hitPos, bool melee, int weapon) {
    if(e.coopBotId)return; // companions are always friendly, including splash and peer reports
    if(e.targetId==-77&&gameMode==MODE_PRACTICE&&!pvpOn()&&!net.active()) {
        if(!e.alive)return;
        dmg=enemyIncomingDamage(e,dmg,head,melee);e.health-=dmg;e.hitFlash=.12f;
        const bool killed=e.health<=0;e.alive=!killed;if(killed)e.deathTime=0;
        addImpact(hitPos,normalize(cameraPos()-hitPos),true,dmg,head);enemyHitReact(e,dmg,head,hitPos);
        hudFxBulletHit();hudFxHitmarker(head,killed);hudFxHitConfirm(head,killed,experience.armor&&!head);
        const int fireSerial=std::max(presentationShots,hfx.stats.shotsFired);
        if(!melee&&experience.lastHitShot!=fireSerial){experience.practiceHits++;experience.lastHitShot=fireSerial;}
        return; // Training never awards progression, kill rewards or loot.
    }
    if(e.pvpBotId&&pvpOn()) {
        if(net.active()&&!net.isHost()) { net.hitBot(e.netId,dmg,head,false,weapon);e.hitFlash=.12f;return; }
        if(pvpDamage(pvpLocalId(),e.pvpBotId,dmg,head,cameraPos(),weapon)){e.hitFlash=.12f;addImpact(hitPos,normalize(cameraPos()-hitPos),true,dmg,head);}
        if(const auto* p=pvpm.find(e.pvpBotId)){e.health=p->health;e.alive=p->alive;}
        return;
    }
    if(e.creature>=0) { extractionDamage(e,dmg,head,hitPos,weapon); return; }
    if (!e.alive) return;
    // LAN: the host applies armor / insta-kill to the raw hit. Melee ignores armor, so send the
    // pre-scaled number (armorMul is deterministic for a replicated enemy type) and the host's
    // multiplication lands on the blade damage exactly.
    float netDmg = (melee && e.armorMul > 0.001f) ? dmg / e.armorMul : dmg;
    if (net.active() && !net.isHost()) {
        bool power=melee&&hfx.srcTag&&std::strcmp(hfx.srcTag,"KATANA POWER")==0;
        net.hitBot(e.netId,power?220.f:netDmg,head,power,weapon);
    }
    dmg = enemyIncomingDamage(e, dmg, head, melee);      // armor / tank shrug / insta-kill (enemy_types.cpp; the host applies it to the raw LAN hit)
    dmg=coopBossDamage(e,dmg,head);
    if((gameMode==MODE_ZOMBIE||gameMode==MODE_SURVIVAL)&&(!net.active()||net.isHost()))runProgress.waveDamage+=std::min(std::max(0.f,e.health),std::max(0.f,dmg));
    e.health -= dmg;
    e.hitFlash = 0.12f;
    addImpact(hitPos, normalize(hitPos - cameraPos()), true, dmg, head);
    enemyHitReact(e, dmg, head, hitPos);                 // flinch direction / leg limp / headshot snap / pain voice (game_ai.cpp)
    if (e.health <= 0.0f) {
        e.alive = false;
        e.deathTime = 0;
        e.deathRoll = rndRange(-0.35f, 0.35f);
        enemyDeathReact(e, head, hitPos);                // death variant from hit direction, ground fit, death voice (game_ai.cpp)
        if (creditKill) {
            kills++;
            netKills++;
            if (head) headshots++;
            progKill(head, false, weapon);   // Attribute delayed hits to their firing weapon.
            score += hudFxKillScore(head);       // original kill score x combo multiplier (hud_fx.cpp)
        }
        hudFxEnemyHit(e, dmg, head, hitPos, true, creditKill);     // number, hitmarker, kill feed, kill sound (before the corpse face is swapped)
        static const int deadFaces[6] = {7, 8, 9, 10, 16, 19};
        e.faceId = deadFaces[(int)(rnd01() * 6.0f) % 6];
        audio.playAt(head ? SND_HEADSHOT : SND_HIT, e.pos, cameraPos(), cameraRight(), 0.75f);
        // pickup drops (unchanged rates) + a rarer armor vest
        float drop = rnd01();
        if (drop < 0.32f) spawnPickup(e.pos, 0);
        else if (drop < 0.42f) spawnPickup(e.pos, 1);
        else if (drop < 0.50f) spawnPickup(e.pos, 2);
        else if (drop < 0.62f) spawnPickup(e.pos, 3);   // armor vests drop more often (7%, was 5%)
        enemyKilledHook(e, head);                        // exploder blast, boss drops, zombie power-ups, double points (enemy_types.cpp)
    } else {
        hudFxEnemyHit(e, dmg, head, hitPos, false, creditKill);
        audio.playAt(head ? SND_HEADSHOT : SND_HIT, e.pos, cameraPos(), cameraRight(), 0.55f);
    }
}

void Game::damagePlayer(float dmg, const Vec3& source) {
    if(matchApplied.godActive()&&!net.active())return;   // match settings cheat: god mode (offline only)
    if(gameMode==MODE_EXTRACTION){extractionLifeDamage(extractionLocalId(),dmg,source);return;}
    if(pvpOn()&&!pvpApplyingVitals) {
        if(state!=ST_PLAY&&!(state==ST_PAUSE&&net.active()))return;
        if(!std::isfinite(dmg)||dmg<=0||player.health<=0)return;
        if(net.active()&&!net.isHost()) {
            const auto* me=pvpm.find(pvpLocalId());
            if(me&&me->alive&&me->life==pvpAppliedLife&&!pvpm.isProtected(me->id))
                net.sendModeInput("MI H "+std::to_string(pvpm.epoch)+" "+std::to_string(pvpAppliedLife)+" "+std::to_string(++pvpDamageRequest)+" "+std::to_string(std::min(dmg,1000.f)));
        } else pvpDamage(-1,pvpLocalId(),dmg,false,source);
        return;
    }
    if ((state != ST_PLAY && !(state==ST_PAUSE && net.active())) || player.health <= 0) return;
    if (spawnShield > 0.0f) return;     // 5 s spawn immunity
    const float raw = dmg;
    if (player.armor > 0.0f) {          // armor vest: soaks ARMOR_ABSORB of the hit, 1 vest point per damage point, until depleted
        float soak = std::min(player.armor, dmg * ARMOR_ABSORB);
        player.armor -= soak;
        dmg -= soak;
        hfx.armorFlash = std::max(hfx.armorFlash, 0.5f);
    }
    player.health -= dmg;
    player.lastDamage = 0;
    player.damageFlash = std::min(1.0f, player.damageFlash + 0.65f);
    player.shake = std::min(1.0f, player.shake + 0.24f);
    audio.play(SND_HURT, 0.55f);
    hudFxPlayerHurt(raw, source);       // direction arc + attacker bookkeeping (hud_fx.cpp)
    if (player.health <= 0) killPlayer();
}

void Game::killPlayer() {
    katanaDashT=0;katanaDashHits.clear();
    if(gameMode==MODE_EXTRACTION){extractionLifeDamage(extractionLocalId(),1000,player.pos);return;}
    if(pvpOn()&&!pvpApplyingVitals){
        // Kill volumes historically zeroed local health before this call. The
        // authority still needs that request and owns the eventual death state.
        if(const auto* me=pvpm.find(pvpLocalId()))player.health=me->health;
        damagePlayer(1000,player.pos);return;
    }
    if (state == ST_DEAD) return;
    for(auto& w:weapons)weaponBurstCancel(w);
    player.health = 0;
    player.rootT = 0.0f;
    player.rootImmuneT = 0.0f;
    const auto* redeploy=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(redeploy&&redeploy->infection.redeploy){enterDeadState();return;}
    netDeaths++;
    progDeath();
    hudFxPlayerDied(trav.takeCause());     // kill feed line + streak reset ("FELL" from a kill volume, else empty)
    enterDeadState();
    audio.play(SND_HURT, 0.9f);
    logLine("Player killed on wave %d, score %d", wave, score);
}

void Game::enterDeadState() {
    deadPause=state==ST_PAUSE&&net.active()&&gameMode!=MODE_EXTRACTION;
    player.deathTimer=0;
    state=ST_DEAD;
    captureMouse(false);
    for(auto& w:weapons)weaponBurstCancel(w);          // a held charge or a half burst dies with the player
    if(deadPause)clearGameplayInput();
    // Killed while Change Class was open over a live match: the same editor carries on as the death editor.
    if(deadPause&&mu.pausePage==2){deathLoadoutOpen=true;armoryUi.resumeOnClose=false;}
}

void Game::leaveDeadState(bool grabMouse) {
    classEditorDrop();
    state=deadPause?ST_PAUSE:ST_PLAY;
    deadPause=false;
    captureMouse(grabMouse&&state==ST_PLAY);
}

// squared distance between segments p1-q1 and p2-q2 (launcher swept hit test)
static float segSegDist2(const Vec3& p1, const Vec3& q1, const Vec3& p2, const Vec3& q2) {
    Vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    float a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r);
    float s, t;
    if (a <= 1e-8f && e <= 1e-8f) return dot(r, r);
    if (a <= 1e-8f) { s = 0.0f; t = clampf(f / e, 0.0f, 1.0f); }
    else {
        float c = dot(d1, r);
        if (e <= 1e-8f) { t = 0.0f; s = clampf(-c / a, 0.0f, 1.0f); }
        else {
            float b = dot(d1, d2), denom = a * e - b * b;
            s = denom > 1e-8f ? clampf((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) { t = 0.0f; s = clampf(-c / a, 0.0f, 1.0f); }
            else if (t > 1.0f) { t = 1.0f; s = clampf((b - c) / a, 0.0f, 1.0f); }
        }
    }
    Vec3 c1 = p1 + d1 * s, c2 = p2 + d2 * t;
    return length2(c1 - c2);
}

void Game::updateGrenadesStep(float dt) {
    for (auto& g : grenadesList) {
        if (!g.alive) continue;
        if (g.rocket) {      // RPG rocket (rpg_game.cpp): thrust, swept contact, blast exactly once on the authority
            if (rpgStepRocket(g, dt, true)) {
                const bool dud = g.armDist > 0.0f && length(g.pos - g.origin) < g.armDist;
                if (net.active() || pvpOn()) throwDetonate(g, dud);
                else if (dud) { g.alive = false; audio.playAt(SND_BOUNCE, g.pos, cameraPos(), cameraRight(), 0.6f, 0.6f); }
                else rpgBlast(g, g.pos);
            } else if (g.restT < 0.0f) rpgTrail(g, dt);
            continue;
        }
        g.netAge+=dt;
        auto bounce=[&](float gain){
            if(net.active() && g.netAge<.10f)return;g.netAge=0;
            audio.playAt(SND_BOUNCE,g.pos,cameraPos(),cameraRight(),gain);
            if(net.isHost()){char b[144];snprintf(b,sizeof b,"TB %d %d %d %.3f %.3f %.3f",throwEpoch,g.throwId,++g.throwSeq,g.pos.x,g.pos.y,g.pos.z);net.sendThrowable(b,false);}
        };
        g.fuse -= dt;
        Vec3 prev = g.pos;
        g.vel.y -= (g.impact ? weaponLauncherProfile(grenadeWeaponId(g)).gravity : 15.0f) * dt;
        g.pos += g.vel * dt;

        auto touchesBody=[&]() {      // swept: the round covers up to ~1 m per frame at 58 m/s
            for (auto& e : enemies) {
                if (!e.alive) continue;
                if(e.pvpBotId&&e.pvpBotId==g.throwOwner)continue;
                float sc = e.scale > 0.0f ? e.scale : 1.0f;
                float rr = 0.55f * sc;
                if (segSegDist2(prev, g.pos, e.pos, e.pos + Vec3(0, 1.9f * sc, 0)) < rr * rr) return true;
            }
            if(pvpOn()&&!net.active()&&g.throwOwner!=pvpLocalId()&&player.health>0)
                if(segSegDist2(prev,g.pos,player.pos,player.pos+Vec3(0,actorTop(pvpLocalId()),0))<.3f)return true;
            if(net.active())for(auto& p:net.players())if(p.alive && p.id!=g.throwOwner && net.blastEligible(g.throwOwner,p.id,g.throwTeam)) {
                Vec3 base(p.x,p.y,p.z);if(segSegDist2(prev,g.pos,base,base+Vec3(0,actorTop(p.id),0))<.3f)return true;
            }
            return false;
        };
        const bool bounces = g.impact && isBouncingLauncher(grenadeWeaponId(g));      // SKIPJACK rounds bounce off the world like a hand grenade
        if (bounces && touchesBody()) g.fuse = 0;                                      // .. but a direct hit goes off at once
        if (g.impact && !bounces) {      // 40mm launcher round: explodes on the first thing it touches (world, enemy, or its fuse)
            Vec3 d = g.pos - prev;
            float len = length(d);
            bool boom = false;
            Vec3 at = g.pos;
            if (len > 1e-5f) {
                float tHit = 0; Vec3 n;
                if (deathRaceOn()?rayBallistic(prev,d/len,len+.06f,tHit,n):rayWorld(prev, d / len, len + 0.06f, tHit, n)) { boom = true; at = prev + (d / len) * std::max(0.0f, tHit - 0.08f); }
            }
            if(deathRaceOn()&&len>.001f){
                float limit=boom?std::min(len,length(at-prev)):len,hit;
                if(deathRaceRayCar(prev,d/len,limit,hit,race.teamOf(g.throwOwner))>=0){boom=true;at=prev+d/len*std::max(0.f,hit-.04f);limit=hit;}
                if(deathRaceRayTrap(prev,d/len,limit,hit)>=0){boom=true;at=prev+d/len*std::max(0.f,hit-.04f);}
            }
            if(evoDogsOn()&&len>.001f){
                float limit=boom?std::min(len,length(at-prev)):len;
                for(const auto& pair:evoDogs.owners)if(pair.first!=g.throwOwner)for(const auto& dog:pair.second.dogs){float hit;if(evoDogRay(dog,prev,d/len,limit,hit)){limit=hit;boom=true;at=prev+d/len*std::max(0.f,hit-.04f);}}
            }
            if (!boom && touchesBody()) { boom = true; at = g.pos; }
            if (boom && g.armDist > 0.0f && length(at - g.origin) < g.armDist) {
                if(net.active()||pvpOn()){g.pos=at;throwDetonate(g,true);continue;}
                // not armed yet (M320: 3 m): the round thumps off and does nothing
                g.alive = false;
                audio.playAt(SND_BOUNCE, g.pos, cameraPos(), cameraRight(), 0.6f, 0.6f);
                for (int i = 0; i < 4; i++) {
                    Particle p;
                    p.pos = at; p.vel = Vec3(rndRange(-0.8f, 0.8f), rndRange(0.2f, 1.2f), rndRange(-0.8f, 0.8f));
                    p.color = Vec3(0.55f, 0.55f, 0.52f);
                    p.life = p.maxLife = rndRange(0.4f, 0.8f);
                    p.size0 = 0.10f; p.size1 = 0.38f; p.alpha = 0.40f; p.additive = 0;
                    fx.ps.push_back(p);
                }
                addFeed("40MM DUD - NOT ARMED INSIDE 3 M", Vec3(1.0f, 0.78f, 0.35f));
                continue;
            }
            if (boom || g.fuse <= 0.0f) {
                if(net.active()||pvpOn()){g.pos=boom?at:g.pos;throwDetonate(g);continue;}
                g.alive = false;
                explodeIsLauncher = true;explodeWeapon=grenadeWeaponId(g);
                explode(boom ? at : g.pos, g.radius, g.dmg, g.selfDmg);
                explodeIsLauncher = false;explodeWeapon=-1;
                continue;
            }
            if(net.active() && rnd01()>dt*60)continue; // keep LAN trail density independent of physics substeps
            Particle p;     // smoke trail
            p.pos = g.pos; p.vel = Vec3(rndRange(-0.2f, 0.2f), rndRange(0.0f, 0.4f), rndRange(-0.2f, 0.2f));
            p.color = Vec3(0.55f, 0.55f, 0.55f);
            p.life = p.maxLife = rndRange(0.35f, 0.7f);
            p.size0 = 0.10f; p.size1 = 0.35f; p.alpha = 0.35f; p.additive = 0;
            fx.ps.push_back(p);
            continue;
        }

        Vec3 sweep=g.pos-prev;float travel=length(sweep),hit=0;Vec3 normal;
        if(travel>.001f && rayWorld(prev,sweep/travel,travel+.12f,hit,normal) && dot(g.vel,normal)<-.1f) {
            g.pos=prev+sweep/travel*std::max(0.0f,hit-.13f);g.vel=(g.vel-normal*(1.45f*dot(g.vel,normal)))*.72f;
            if(length2(g.vel)>1)bounce(.35f);
        }
        float floorY = groundHeightAt(g.pos.x, g.pos.z, 0.12f, g.pos.y + 0.3f, 0.6f) + 0.12f;     // stairs, ramps and upper floors, not just y = 0
        if (g.pos.y < floorY) {
            g.pos.y = floorY;
            if (g.vel.y < -0.6f) {
                g.vel.y *= -0.38f;
                g.vel.x *= 0.62f;
                g.vel.z *= 0.62f;
                bounce(.55f);
            } else {
                g.vel.y = 0;
                g.vel.x *= std::exp(-2.2f * dt); g.vel.z *= std::exp(-2.2f * dt);      // rolls to a stop instead of skating
            }
        }

        for (auto& b : colliders) {
            bool vy = (g.pos.y + 0.12f > b.mn.y && g.pos.y - 0.12f < b.mx.y);
            if (!vy) continue;
            if (g.pos.x > b.mn.x - 0.12f && g.pos.x < b.mx.x + 0.12f &&
                g.pos.z > b.mn.z - 0.12f && g.pos.z < b.mx.z + 0.12f) {
                float px1 = g.pos.x - (b.mn.x - 0.12f);
                float px2 = (b.mx.x + 0.12f) - g.pos.x;
                float pz1 = g.pos.z - (b.mn.z - 0.12f);
                float pz2 = (b.mx.z + 0.12f) - g.pos.z;
                float m = std::min(std::min(px1, px2), std::min(pz1, pz2));
                if (m == px1) { g.pos.x = b.mn.x - 0.12f; g.vel.x *= -0.45f; }
                else if (m == px2) { g.pos.x = b.mx.x + 0.12f; g.vel.x *= -0.45f; }
                else if (m == pz1) { g.pos.z = b.mn.z - 0.12f; g.vel.z *= -0.45f; }
                else { g.pos.z = b.mx.z + 0.12f; g.vel.z *= -0.45f; }
                g.vel *= 0.72f;
                if (length2(g.vel) > 1.0f) bounce(.35f);
            }
        }

        if (bounces && g.fuse <= 0) {
            if (net.active() || pvpOn()) { throwDetonate(g); continue; }
            g.alive = false;
            explodeIsLauncher = true; explodeWeapon = grenadeWeaponId(g);
            explode(g.pos, g.radius, g.dmg, g.selfDmg);
            explodeIsLauncher = false; explodeWeapon = -1;
            continue;
        }
        if (g.fuse <= 0 && (g.type!=GT_AIR || g.pos.y<=floorY+.20f || g.fuse< -5.f)) {
            g.alive = false;
            detonateGrenade(g);                      // frag explodes, flash blinds, smoke deploys (B10)
        }
        (void)prev;
    }
    grenadesList.erase(std::remove_if(grenadesList.begin(), grenadesList.end(),
        [](const Grenade& g) { return !g.alive; }), grenadesList.end());
}

void Game::updateCasings(float dt) {
    // resting radius per CAS_* kind (half the case diameter): the case lies on the REAL floor height (stairs, crates, ramps), not y = 0
    static const float kRad[CAS_COUNT] = {0.0085f, 0.0075f, 0.0150f, 0.0270f, 0.0120f};
    casingSoundT = std::max(0.0f, casingSoundT - dt);
    for (auto& c : casings) {
        c.life -= dt;
        if (c.rest) continue;
        c.vel.y -= 12.0f * dt;
        float previousY = c.pos.y;
        c.pos += c.vel * dt;
        float rad = kRad[clampInt(c.kind, 0, CAS_COUNT - 1)];
        float gy = groundHeightAt(c.pos.x, c.pos.z, 0.03f, previousY, 0.0f);
        if (c.pos.y < gy + rad) {
            c.pos.y = gy + rad;
            if (c.vel.y < -0.8f) {
                c.vel.y *= -0.38f;
                c.vel.x *= 0.62f;
                c.vel.z *= 0.62f;
                c.rotVel = c.rotVel * 0.6f;
                c.bounces++;
                if (casingSoundT <= 0.0f && c.bounces <= 2 && length2(c.pos - cameraPos()) < 22.0f * 22.0f) {
                    SoundId id = c.kind == CAS_SHOTGUN ? SND_SHELL_SHOTGUN : ((c.kind == CAS_PISTOL || c.kind == CAS_HEAVY) ? SND_SHELL_PISTOL : SND_SHELL_RIFLE);
                    audio.playAt(id, c.pos, cameraPos(), cameraRight(), c.bounces == 1 ? 0.5f : 0.3f, fxRndRange(0.9f, 1.15f));
                    casingSoundT = 0.045f;
                }
            } else {
                c.vel.y = 0;
                float f = std::max(0.0f, 1.0f - 9.0f * dt);
                c.vel.x *= f;
                c.vel.z *= f;
                c.rotVel = c.rotVel * f;
                if (c.vel.x * c.vel.x + c.vel.z * c.vel.z < 0.03f) { c.rest = true; c.vel = Vec3(0, 0, 0); }
            }
        }
        c.rot += c.rotVel * dt;
    }
    casings.erase(std::remove_if(casings.begin(), casings.end(), [](const Casing& c) { return c.life <= 0; }), casings.end());
}

void Game::updatePickups(float dt) {
    if(huntOn())return;
    if(pvpEvolutionOn()||worldWarOn()||christmasOn()){pickups.clear();return;}
    if(gameMode==MODE_EXTRACTION) { pickups.clear(); return; } // Campaign caches are authoritative and finite.
    for (auto& p : pickups) {
        p.life -= dt;
        p.phase += dt * 2.0f;
        if(pvpOn()&&p.life<=0)continue;
        if ((p.granted && state == ST_PLAY) || (length(player.pos - p.pos) < 1.5f && state == ST_PLAY && !(p.type == 3 && player.armor >= (pvpOn()?pvpMaxArmor(pvpLocalId()):ARMOR_MAX) - 0.5f) && pickupNetGate(p))) {
            if(pvpOn()&&(!net.active()||net.isHost())&&!pvpPickupVitals(pvpLocalId(),p.type,p.armor))continue;
            if (infectionOn() && net.isHost()) {
                if (p.infectionDrop) infectionDropCollected(pvpLocalId());
                infectionCacheCollected(p.infectionCacheSite,pvpLocalId());
            }
            if (p.type == 3) {
                if(!pvpOn())player.armor = std::min(ARMOR_MAX, player.armor + p.armor);
            } else if (infectionOn() && (p.type == 0 || p.type == 2)) {
                const int magazines = infectionConfig().cacheMagazines + (p.type == 2 ? 1 : 0);
                infectionGiveAmmo(magazines,magazines);
            } else if (p.type == 0) {
                for (int i = 0; i < WEAPON_COUNT; i++)
                    weapons[i].reserve = std::min(weaponMaxReserve(weapons[i], i), weapons[i].reserve + weaponMagSize(weapons[i], i) * 3);
            } else if (p.type == 1) {
                if(!pvpOn())player.health = std::min(100.0f, player.health + 35.0f);
            } else {
                for (int i = 0; i < WEAPON_COUNT; i++)
                    if (!infectionOn() || infectionWeaponAllowed(i))
                        weapons[i].reserve = std::min(weaponMaxReserve(weapons[i], i), weapons[i].reserve + WEAPONS[i].startReserve / 2);
                if(!pvpOn()) {
                    player.health = std::min(100.0f, player.health + 25.0f);
                    if (p.armor > 0.0f) player.armor = std::min(ARMOR_MAX, player.armor + p.armor);
                }
            }
            p.life = 0;
            hudFxPickup(p.type);
            addFeed(p.type == 0 ? "AMMO ACQUIRED" : (p.type == 1 ? "MEDKIT ACQUIRED" : (p.type == 3 ? "ARMOR VEST EQUIPPED" : (p.armor > 0.0f ? "SUPPLIES + ARMOR ACQUIRED" : "SUPPLIES ACQUIRED"))), Vec3(0.5f, 1.0f, 0.65f));
        }
    }
    pickups.erase(std::remove_if(pickups.begin(), pickups.end(), [](const Pickup& p) { return p.life <= 0; }), pickups.end());
}

void Game::updateFX(float dt) {
    // Presentation also advances on menus and match results, where gameplay
    // timers stop. A final-kill blast must not leave permanent light or shake.
    player.shake = std::max(0.0f, player.shake - dt * 1.35f);
    for (auto& l : lightFx) l.t -= dt;
    lightFx.erase(std::remove_if(lightFx.begin(), lightFx.end(), [](const LightFx& l) { return l.t <= 0; }), lightFx.end());
    if (!fx.groundFn) {      // debris / chips bounce on the real floor height (stairs, crates), not y = 0
        fx.groundCtx = this;
        fx.groundFn = [](void* c, float x, float z, float y) { return ((Game*)c)->groundHeightAt(x, z, 0.05f, y, 0.4f); };
    }
    // debug scenes for screenshots: MW4_FXTEST=impacts|explode|casings|fire|flash  (+ MW4_FXAT=n frames before the shot frame)
    static const char* fxTest = getenv("MW4_FXTEST");
    if (fxTest && demo && state == ST_PLAY) {
        static const char* atS = getenv("MW4_FXAT");
        int at = shotFrame - (atS ? atoi(atS) : 0);
        std::string ft = fxTest;
        if (ft == "fire" && frameNo >= 10) mouseDown[0] = true;
        if (ft == "explodeloop" && frameNo >= 20 && frameNo % 25 == 0) {      // perf test: a blast every 25 frames, ~9 m ahead
            float th2 = 0; Vec3 hn2, f2 = cameraForward();
            if (rayWorld(cameraPos(), f2, 80.0f, th2, hn2)) explode(cameraPos() + f2 * th2 + hn2 * 0.3f, 5.5f, 150.0f);
        }
        if (frameNo == shotFrame + 5) { int big = 0; for (auto& q : fx.ps) if (q.texKind == 3 && q.size1 > 2.0f) big++; logLine("FXTEST state: t=%.2f dt=%.4f particles=%d bigSmoke=%d decals=%d casings=%d", gameTime, dt, (int)fx.ps.size(), big, (int)fx.decals.size(), (int)casings.size()); }
        if (frameNo == at && ft != "fire") {
            Vec3 ro = cameraPos(), f = cameraForward(), r = cameraRight(), u = cameraUp();
            float th = 0; Vec3 hn;
            bool hit = rayWorld(ro, f, 80.0f, th, hn);
            Vec3 hp = ro + f * th;
            logLine("FXTEST %s hit=%d t=%.2f at (%.2f %.2f %.2f) n=(%.2f %.2f %.2f) surf=%d", fxTest, (int)hit, th, hp.x, hp.y, hp.z, hn.x, hn.y, hn.z, hit ? surfaceKindAt(hp) : -1);
            Vec3 tg = std::fabs(hn.y) > 0.9f ? Vec3(1, 0, 0) : normalize(cross(Vec3(0, 1, 0), hn));
            Vec3 bt = cross(hn, tg);
            if (ft == "impacts" && hit) {
                static const int surf[5] = {SURF_CONCRETE, SURF_METAL, SURF_SAND, SURF_WOOD, SURF_GROUND};
                for (int s = 0; s < 5; s++) for (int rep = 0; rep < 3; rep++) {
                    g_fxForceSurf = surf[s];
                    addImpact(hp + tg * ((s - 2) * 0.55f) + bt * (rep * 0.28f - 0.28f), hn, false);
                }
                g_fxForceSurf = -1;
            } else if (ft == "explode" && hit) {
                explode(hp + hn * 0.3f, 5.5f, 150.0f);
            } else if (ft == "blood") {
                Vec3 c = ro + f * 2.0f - u * 0.2f;
                addImpact(c + r * -0.9f, f * -1.0f, true, 20.0f, false);
                addImpact(c, f * -1.0f, true, 45.0f, false);
                addImpact(c + r * 0.9f, f * -1.0f, true, 110.0f, true);
            } else if (ft == "casings") {
                static const int ws[5] = {W_M4, W_SPAS, W_M320, W_DEAGLE, W_M24};
                for (int i = 0; i < 5; i++) for (int k = 0; k < 3; k++)
                    spawnCasing(ro + f * 1.4f + r * ((i - 2.0f) * 0.22f) + u * (0.45f + 0.1f * k), f * 0.6f + r * rndRange(-0.4f, 0.4f) + u * rndRange(0.0f, 0.5f), ws[i]);
            } else if (ft == "flash") {
                Vec3 mp = ro + f * 0.9f + r * 0.13f - u * 0.08f, md = f;
                if (vm.poseValid) { mp = vmToWorld(vm.muzzleV); md = normalize(vmDirToWorld(vm.model.transformDir(Vec3(0, 0, -1)))); }
                vmFlash = 0.055f;
                addWeaponFlash(mp, md, curWeapon);
            }
        }
    }
    airEffectsUpdate(dt);
    combatUpdate(dt);
    fx.update(dt);
    vmFx.update(dt);
    fx.updateDecals(dt);
}

void Game::updateWaves(float dt) {
    if(gameMode==MODE_EXTRACTION) return;
    if ((demo && gameMode != MODE_ZOMBIE) || !hostilesEnabled || gameMode == MODE_PRACTICE) return;
    if (net.active() && !net.isHost()) return;

    if (gameMode == MODE_DEATHMATCH) {
        if (kills >= killGoal) {
            if (!matchWon) { matchWon = true; matchOver = true; bannerTimer = 6.0f; }
            return;
        }
        spawnTimer -= dt;
        int cap = std::min(6 + (int)difficulty, 12);
        if (spawnTimer <= 0 && aliveEnemies() < cap) {
            spawnEnemy();
            spawnTimer = rndRange(0.85f, 1.9f) * difficultyReaction;
        }
        return;
    }

    if (gameMode == MODE_ZOMBIE) {
        if (wave <= 0) return;
        zombieDirectorUpdate(dt);
        if (bossPending) {
            spawnTimer -= dt;
            if (spawnTimer <= 0.0f) { spawnZombieBoss(); bossPending = false; spawnTimer = 1.0f; }
            return;                                   // the wave cannot clear and no normal zombie spawns before the boss is out
        }
        if (toSpawn > 0) {
            spawnTimer -= dt;
            int cap = pveAdaptiveOn()?pveBalance.aliveCap:std::min(9 + wave * 2,ZOMBIE_ALIVE_CAP_MAX);
            if (spawnTimer <= 0 && aliveEnemies() < cap) {
                spawnZombie();
                toSpawn--;
                spawnTimer = rndRange(0.22f, 0.75f);
            }
        } else if (aliveEnemies() == 0) {
            if (!waveClear) {
                waveClear = true;
                waveClearTimer = 6.0f;
                bannerTimer = 4.0f;
                score += 300 + wave * 100;
                for (int i = 0; i < WEAPON_COUNT; i++)
                    weapons[i].reserve = std::min(weaponMaxReserve(weapons[i], i), weapons[i].reserve + WEAPONS[i].startReserve / 3);
                player.health = std::min(100.0f, player.health + 25.0f);
                addFeed("ROUND SURVIVED - RESUPPLIED", Vec3(0.55f, 0.95f, 0.55f));
                audio.play(SND_WAVE_CLEAR, 0.8f);
                hudFxWaveClear();       // summary card data (after the clear bonus so it is included)
            }
            waveClearTimer -= dt;
            if (waveClearTimer <= 0) startWave();
        }
        return;
    }

    if (wave <= 0) return;
    if (bossPending) {                           // boss wave: the boss walks in first (enemy_types.cpp)
        spawnTimer -= dt;
        if (spawnTimer <= 0) { spawnBoss(); bossPending = false; spawnTimer = 1.5f; }
    } else if (toSpawn > 0) {
        spawnTimer -= dt;
        int cap = pveAdaptiveOn()?pveBalance.aliveCap:std::min(4+wave,10);
        if (spawnTimer <= 0 && aliveEnemies() < cap) {
            spawnEnemy();
            toSpawn--;
            spawnTimer = rndRange(0.65f, 1.45f);
        }
    } else if (aliveEnemies() == 0) {
        if (!waveClear) {
            waveClear = true;
            waveClearTimer = 3.2f;
            bannerTimer = 3.0f;
            score += 150 + wave * 50;
            for (int i = 0; i < WEAPON_COUNT; i++)
                weapons[i].reserve = std::min(weaponMaxReserve(weapons[i], i), weapons[i].reserve + WEAPONS[i].startReserve / 4);
            player.health = std::min(100.0f, player.health + 20.0f);
            addFeed("SECTOR CLEARED - RESUPPLIED", Vec3(0.45f, 0.9f, 1.0f));
            audio.play(SND_WAVE_CLEAR, 0.8f);
            hudFxWaveClear();
        }
        waveClearTimer -= dt;
        if (waveClearTimer <= 0) startWave();
    }
}

void Game::updateTimers(float dt) {
    // Mode-independent gameplay clock. Extraction skips updateSpecials, so a
    // spawn timer owned there never expired. Solo pause intentionally freezes it.
    if(state==ST_PLAY || (state==ST_PAUSE&&net.active()))
    {
        spawnShield=std::max(0.f,spawnShield-dt);
        classGraceTick(dt);
    }
    pvpUpdate(dt);                         // PvP match tick (pvp.cpp), returns at once when no match runs
    waveSupportUpdate(dt);
    coopTacticsUpdate(dt);
    player.lastDamage += dt;
    player.damageFlash = std::max(0.0f, player.damageFlash - dt * 1.7f);
    vmFlash = std::max(0.0f, vmFlash - dt);
    muzzleLightT = std::max(0.0f, muzzleLightT - dt);
    const float flashTarget = infectionOn() ? infectionFlashlightTarget(dt) : (flashOn ? 1.f : 0.f);
    if (infectionOn() && infectionFlashlight.outage > 0) flashLevel = 0;
    else flashLevel += (flashTarget-flashLevel)*std::min(1.f,dt*22.f);
    hitmarker = std::max(0.0f, hitmarker - dt);
    bannerTimer = std::max(0.0f, bannerTimer - dt);
    hudFxUpdate(dt);        // hud_fx.cpp: damage numbers, kill feed, banners, low-health, heartbeat

    for (auto& f : feeds) f.t -= dt;
    feeds.erase(std::remove_if(feeds.begin(), feeds.end(), [](const FeedEntry& f) { return f.t <= 0; }), feeds.end());
    for (auto& d : dmgInds) d.t -= dt;
    dmgInds.erase(std::remove_if(dmgInds.begin(), dmgInds.end(), [](const DamageInd& d) { return d.t <= 0; }), dmgInds.end());

    if (audio.ready()) {
        float ambientGain = state == ST_PLAY ? .12f : .075f;
        if (infectionOn() && pvpm.infection.phase == INFECTION_ACTIVE)
            ambientGain = gameTime < infectionOutbreakAudioAt ? 0.f : .06f;
        audio.setAmbientVolume(ambientGain);
    }
}

Vec3 Game::cameraPos() const {
    if(evoReplayActive()&&evoReplay.ready&&evoReplay.started)return evoReplay.camera;
    if (freecam) return freecamPos;
    if (prt.camOn) return Vec3(prt.camX, prt.camY, prt.camZ);     // spectate / killcam (prog_game.cpp)
    const float fx = g_set.fxScale;   // C13: camera effects slider (bob, shake, landing dip)
    float bob = (std::sin(player.bobPhase * 2.0f) * .016f - std::cos(player.bobPhase * 4.0f) * .002f) * player.camBob * fx;
    float side = std::cos(player.bobPhase) * .010f * player.camBob * fx;
    Vec3 right(std::cos(player.yaw), 0, -std::sin(player.yaw));
    Vec3 p = player.pos;
    p.y += player.eye + bob - player.landDip * fx + player.camStep;
    p += right * side;
    if(deathRaceOn()&&state==ST_PLAY)p+=raceRt.viewOffset;
    if (player.shake > 0.0f && fx > 0.0f) {
        p.x += std::sin(gameTime * 71.0f) * player.shake * 0.018f * fx;
        p.y += std::cos(gameTime * 83.0f) * player.shake * 0.014f * fx;
        p.z += std::sin(gameTime * 67.0f + 1.3f) * player.shake * 0.018f * fx;
    }
    return p;
}

Vec3 Game::cameraForward(bool includeShake) const {
    if(evoReplayActive()&&evoReplay.ready&&evoReplay.started)return evoReplay.forward;
    float yaw = player.yaw + player.recoilYaw;
    float pitch = player.pitch + player.recoilPitch;
    if (freecam) { yaw = freecamYaw; pitch = freecamPitch; }
    if (prt.camOn) { yaw = prt.camYaw; pitch = prt.camPitch; }
    if (includeShake && player.shake > 0.0f && g_set.fxScale > 0.0f) {
        yaw += std::sin(gameTime * 57.0f) * player.shake * 0.007f * g_set.fxScale;
        pitch += std::cos(gameTime * 63.0f) * player.shake * 0.006f * g_set.fxScale;
    }
    float cp = std::cos(pitch);
    return normalize(Vec3(-std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp));
}

Vec3 Game::cameraRight() const {
    if(evoReplayActive()&&evoReplay.ready&&evoReplay.started)return normalize(cross(evoReplay.forward,Vec3(0,1,0)));
    float yaw = player.yaw + player.recoilYaw;
    if (freecam) yaw = freecamYaw;
    if (prt.camOn) yaw = prt.camYaw;
    return Vec3(std::cos(yaw), 0, -std::sin(yaw));
}

Vec3 Game::cameraUp() const {
    Vec3 f = cameraForward(false);
    Vec3 r = cameraRight();
    return normalize(cross(r, f));
}

float Game::currentFov() const {
    if(evoReplayActive()&&evoReplay.ready&&evoReplay.started)return 58.f;
    if(antiAirHandsBusy()||antiAir.aimBlend>.01f)return lerpf(g_set.fov,55.f,antiAir.aimBlend);
    // world FOV: hip FOV (with the sprint kick) -> the weapon's zoom FOV, on the same eased ADS value as the gun pose
    return lerpf(vm.fovBase+(deathRaceOn()&&!freecam?raceRt.viewFov:0), vm.zoomFov, adsCurve(adsT));
}

void Game::updatePointLights() {
    pointCount = 0;
    static const bool unlimited=getenv("MW4_NOLIGHTCAPS")!=nullptr;
    const int caps[]={2,4,6,12};
    const bool infection = infectionOn(), infected = infectionInfected(pvpLocalId());
    const bool infectionBlackout = infection && pvpm.infection.event == INFECTION_BLACKOUT;
    const float blackout = infected ? (infectionBlackout ? .85f : 0.f) : worldBlackoutBlend();
    const int budget=unlimited?12:blackout>0?std::max(4,caps[clampInt(gfxQuality,0,3)]):caps[clampInt(gfxQuality,0,3)];
    auto add = [&](const Vec3& p, const Vec3& c, float radius) {
        if (pointCount >= budget) return;
        int i = pointCount++;
        pointPos[i * 4 + 0] = p.x;
        pointPos[i * 4 + 1] = p.y;
        pointPos[i * 4 + 2] = p.z;
        pointPos[i * 4 + 3] = radius;
        pointColor[i * 3 + 0] = c.x;
        pointColor[i * 3 + 1] = c.y;
        pointColor[i * 3 + 2] = c.z;
    };
    nightCityLights(budget,true);
    if(deathRaceOn()&&raceRt.ready){const int own=race.teamOf(pvpLocalId());const int first=own>=0?own:0;
        for(int k=0;k<race.carCount;++k){const int t=(first+k)%race.carCount;const auto& car=raceRt.visual[t];if(car.respawn>0||!car.driver||length2(car.pos-cameraPos())>70*70)continue;
            const Vec3 pool=deathRaceTransform(car).transformPoint({0,1.4f,-5.5f});
            add(pool,t==0?Vec3(2.1f,1.8f,1.25f):Vec3(1.55f,1.9f,2.3f),8.f);
        }}
    if (infection) {
        const Vec3 eye = cameraPos();
        int count;
        const auto* routes = infectionRoutes(mapIndex, count);
        const auto cue=infectionArenaCue(mapIndex,pvpm.infection.elapsed);
        if (!nightCityOn() && pvpm.infection.phase==INFECTION_ACTIVE && cue.active>0 && cue.site>=0 && cue.site<count && mapIndex!=MAP_NIGHT) {
            const Vec3 source=routes[cue.site].light;
            const float fade=clampf(cue.active*2,0,1);
            const float pulse=mapIndex==MAP_STREET?.55f+.45f*std::sin(pvpm.t*12):1.f;
            if (length2(source-eye)<18.f*18.f && lineOfSight(eye,source))
                add(source,Vec3(2.4f,1.18f,.54f)*fade*pulse,9.f);
        }
        const int powered = pvpm.infection.breakerSite;
        if (!nightCityOn() && powered >= 0 && powered < count && pvpm.t < pvpm.infection.breakerUntil) {
            const Vec3 source = routes[powered].pickup + Vec3(0,2.1f,0);
            if (length2(source-eye)<19.f*19.f && lineOfSight(eye,source))
                add(source,Vec3(3.4f,2.85f,1.72f),11.f);
        }
        // A bounded set of nearby flares; distant ones never consume light slots.
        std::vector<std::pair<float,const InfectionFlare*>> flares;
        for(const auto& p:pvpm.pl)for(int i=0;i<p.infection.flaresUsed;++i) {
            const auto& f=p.infection.flares[i];const Vec3 at=f.position(pvpm.t)+Vec3(0,.35f,0);
            const float d=length2(at-eye);
            if(f.ends()>pvpm.t && d<18.f*18.f)flares.push_back({d,&f});
        }
        std::sort(flares.begin(),flares.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        int flareLights=0;
        for(const auto& entry:flares) {
            const auto& f=*entry.second;const Vec3 at=f.position(pvpm.t)+Vec3(0,.35f,0);
            if(!lineOfSight(eye,at))continue;
            add(at,Vec3(2.9f,.96f,.37f)*INFECTION_FLARE_LIGHT_SCALE*clampf(f.ends()-pvpm.t,0,1),6.5f);
            if(++flareLights==3)break;
        }
        int boxLights=0;
        for(const auto& p:pvpm.pl)if(p.infection.box.live) {
            const Vec3 at=infectionBoxPos(p)+Vec3(0,.75f,0); // well above it: the room glows, the wood keeps its colour
            if(length2(at-eye)>16.f*16.f||!lineOfSight(eye,at))continue;
            add(at,Vec3(1.f,.55f,.22f)*(.2f+1.5f*infectionBoxGlow(p)),4.5f);
            if(++boxLights==2)break;
        }
        int litLights=0; // infected who are lit up shine on the walls around them
        for(const auto& p:pvpm.pl)if(p.id!=pvpLocalId()&&pvpm.infectionLit(p.id)) {
            const Vec3 at=infectionSeenBody(p.id)+Vec3(0,1.3f,0);
            if(length2(at-eye)>24.f*24.f||!lineOfSight(eye,at))continue;
            add(at,Vec3(2.6f,.75f,.12f),5.f);
            if(++litLights==2)break;
        }
        int knightLights=0;
        for(const auto& p:pvpm.pl)if(p.alive&&p.connected&&p.team==INFECTION_INFECTED&&p.infection.kind==INFECTION_KNIGHTMARE&&p.id!=pvpLocalId()) {
            const auto* peer=net.findById(p.id);if(!peer)continue;
            const Vec3 at=Vec3(peer->rx,peer->ry+1.65f,peer->rz)+Vec3(-std::sin(peer->rYaw),0,-std::cos(peer->rYaw))*.25f;
            const float d=length(at-eye);if(d>5.f||!lineOfSight(eye,at))continue;
            add(at,Vec3(.35f,.004f,.002f)*(1-smoothstepf(2.f,5.f,d)),.85f);
            if(++knightLights==2)break;
        }
        int poisonLights=0;
        for(const auto& shot:pvpm.infection.spit) {
            if(!shot.released||pvpm.t<shot.born || (shot.impact>=0 && pvpm.t-shot.impact>=INFECTION_POISON_SECONDS))continue;
            Vec3 at=infectionSpitDrawPosition(shot)+Vec3(0,.2f,0);
            if(length2(at-eye)>14.f*14.f || !lineOfSight(eye,at))continue;
            float pulse=(.85f+.15f*std::sin(pvpm.t*14+shot.id))*(shot.impact<0?1:infectionPoisonFade(pvpm.t-shot.impact));
            add(at,Vec3(.38f,2.1f,.055f)*pulse,shot.impact<0?3.8f:4.8f);
            if(++poisonLights==2)break;
        }
        int nearest = -1;
        float dist = 12.f*12.f;
        for (int i = 0; i < count; ++i) {
            const float d = length2(routes[i].light-eye);
            if (d < dist && lineOfSight(eye,routes[i].light)) { nearest = i; dist = d; }
        }
        if (nearest >= 0 && !nightCityOn()) {
            const float gain = infected ? (infectionBlackout ? .50f : .90f) :
                (infectionBlackout ? .18f : .28f)*infectionEmergencyLamp(pvpm.t,nearest);
            add(routes[nearest].light,Vec3(1.18f,.72f,.26f)*gain,infected ? 5.f : 3.4f);
        }
    }
    // During blackout the static power is out. Reserve the small light budget
    // for nearby visible blasts, even on the day map's cheapest preset. Rank
    // by influence rather than FIFO so a distant fireball cannot hide a local
    // one, and reject lights screened from the camera by solid geometry.
    if(blackout>0) {
        struct Candidate {Vec3 pos,color;float radius,score;};
        std::vector<Candidate> candidates;candidates.reserve(std::min(size_t(64),lightFx.size())+1);
        const Vec3 cp=cameraPos();
        auto candidate=[&](const Vec3& at,const Vec3& color,float radius) {
            if(radius<=0)return;
            const float k=clampf(1-length(at-cp)/(radius+8),0,1);
            const float score=k*k*std::max(color.x,std::max(color.y,color.z));
            if(score>.001f)candidates.push_back({at,color,radius,score});
        };
        if(muzzleLightT>0)candidate(muzzleLightPos,Vec3(1,.62f,.22f)*clampf(muzzleLightT/.065f,0,1.5f)*muzzleLightGain,muzzleLightRadius);
        // The effects list is normally short. Bound this presentation walk
        // under an extreme simultaneous barrage without altering gameplay FX.
        for(size_t n=0;n<std::min(size_t(64),lightFx.size());++n) {
            const auto& l=lightFx[lightFx.size()-1-n];
            candidate(l.pos,l.color*clampf(l.t/std::max(.001f,l.maxT),0,1),l.radius);
        }
        const size_t inspect=std::min(size_t(12),candidates.size());
        const int budget=std::min(12,std::max(4,pointLimit));
        std::partial_sort(candidates.begin(),candidates.begin()+inspect,candidates.end(),[](const Candidate&a,const Candidate&b){return a.score>b.score;});
        for(size_t i=0;i<inspect&&pointCount<budget;++i)if(lineOfSight(cp,candidates[i].pos))
            add(candidates[i].pos,candidates[i].color,candidates[i].radius);
        if(blackout>=.999f){nightCityLights(budget,false);return;}
    }
    // Transient lights first in ordinary lighting, then nearby map lamps.
    if (blackout<=0 && muzzleLightT > 0) {
        float k = clampf(muzzleLightT / 0.065f, 0.0f, 1.5f) * muzzleLightGain;
        add(muzzleLightPos, muzzleLightColor * (0.95f * k), muzzleLightRadius);
    }
    if(blackout<=0)for (auto& l : lightFx) {
        float k = clampf(l.t / l.maxT, 0.0f, 1.0f);
        add(l.pos, l.color * k, l.radius);
    }
    if(nightCityOn()){nightCityLights(budget,false);return;}
    if (pointLimit > 0) {
        Vec3 cp = cameraPos();
        int free = std::min(pointLimit, budget) - pointCount;
        if (free > 0 && !lamps.empty()) {
            const float gain = infection ? infectionLightingForLocal().mapLampGain : 1-blackout;
            std::vector<std::pair<float, int>> byDist;
            byDist.reserve(lamps.size());
            for (size_t i = 0; i < lamps.size(); i++) if(length2(lamps[i].color)>.000001f)byDist.push_back({length2(lamps[i].pos - cp), (int)i});
            int take = std::min(free, (int)byDist.size());
            std::partial_sort(byDist.begin(), byDist.begin() + take, byDist.end());
            for (int k = 0; k < take; k++) {
                int i = byDist[k].second;
                float flicker = 0.90f + 0.10f * std::sin(gameTime * 5.0f + (float)i * 2.7f);
                add(lamps[i].pos,lamps[i].color*(flicker*lampGain*gain),lampRadius);
            }
        }
    }
}

void Game::toggleFlashlight() {
    if (infectionInfected(pvpLocalId())) return;
    flashOn = !flashOn;
    audio.play(SND_UI_CLICK, 0.55f, flashOn ? 0.15f : -0.1f);       // battery-free: just a switch click
    addFeed(flashOn ? "FLASHLIGHT ON" : "FLASHLIGHT OFF", Vec3(1.0f, 0.92f, 0.65f));
}
