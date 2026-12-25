#include "game.h"
#include "death_race_cockpit.h"
#include "extraction_assets.h"
#include "extraction_animation.h"
#include "infection_animation.h"
#include "models.h"
#include "extraction_assets.h"
#include "gfx_perf.h"
#include "hunt_props.h"

#include <algorithm>
#include <sstream>
#include <cmath>
#include <cstdio>
#include <unordered_set>

static const Vec4 C_WHITE(0.94f, 0.95f, 0.92f, 1.0f);
static const Vec4 C_DIM(0.60f, 0.66f, 0.62f, 1.0f);

namespace {
struct RemoteActorView {
    float plane[6][4];
    explicit RemoteActorView(const Mat4& vp) {
        for(int axis=0;axis<3;axis++)for(int side=0;side<2;side++) {
            float* p=plane[axis*2+side];
            for(int col=0;col<4;col++)p[col]=vp.m[col*4+3]+(side?-1.f:1.f)*vp.m[col*4+axis];
            const float length=std::sqrt(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]);
            if(length>1e-8f)for(int col=0;col<4;col++)p[col]/=length;
        }
    }
    bool visible(const Enemy& actor) const {
        // Death rolls, RPG tumbling and rescue poses have moving roots. Keep
        // those exceptional poses rather than risk clipping a displaced limb.
        if(!actor.alive||actor.rescuePose>0||actor.launch.active||
           std::fabs(actor.launch.roll)>1e-4f||std::fabs(actor.launch.pitch)>1e-4f)return true;
        const float scale=std::max(1.f,actor.scale);
        const Vec3 center=actor.pos+Vec3(0,.95f*scale,0);
        // Includes extended arms, the longest rifle/launcher, crouching and
        // seated controls. This is only a view cull, never a distance/LOD cut.
        const float radius=4.f*scale+std::fabs(actor.deathLift);
        for(const auto& p:plane)if(p[0]*center.x+p[1]*center.y+p[2]*center.z+p[3]<-radius)return false;
        return true;
    }
};
}

static std::string num(int v) {
    char b[32];
    sprintf(b, "%d", v);
    return std::string(b);
}

// The owner asks, the host answers with what it accepts, and everyone learns it from "LD".
bool Game::loadoutNetAccept(int sender,int epoch,int life,unsigned req,bool grace,int op,const std::string& token) {
    NetPlayer* peer=net.findById(sender);
    armory::Loadout wanted;
    if(!net.isHost()||!peer||epoch!=net.pvpEpoch||!req||op<0||op>=SKIN_COUNT||!netLoadoutDecode(token,wanted))return false;
    if(pvpOn()){const auto* p=pvpm.find(sender);if(!p||life!=p->life)return false;}
    if(req<=peer->loadoutReq) { // duplicate or reordered: repeat the newest answer
        if(req==peer->loadoutReq&&!peer->loadout.empty())net.hostSetLoadout(sender,peer->loadoutLife,req,peer->loadout);
        return false;
    }
    // One class per PvP life; anything after it is a swap and only the spawn window allows it (slack covers latency).
    const bool swap=!peer->loadout.empty()&&(pvpOn()?peer->loadoutLife==life&&peer->loadoutEpoch==epoch:grace);
    if(swap&&Net::steadyNow()-peer->loadoutSpawnAt>8.f){net.hostSetLoadout(sender,life,req,peer->loadout);return false;}
    const bool legal=netLoadoutValidate(wanted,loadoutPolicyFor(sender),op,peer->team)==0;
    if(!swap)peer->loadoutSpawnAt=Net::steadyNow();
    net.hostSetLoadout(sender,life,req,netLoadoutEncode(wanted));
    return legal;
}

void Game::loadoutNetPump() {
    if(!net.active())return;
    if(net.isHost())for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();) {
        if(it->line.rfind("MI LD ",0)!=0){++it;continue;}
        std::istringstream in(it->line);std::string mi,kind,token,extra;int epoch,life,grace,op;unsigned req;
        if((in>>mi>>kind>>epoch>>life>>req>>grace>>op>>token)&&!(in>>extra))loadoutNetAccept(it->player,epoch,life,req,grace!=0,op,token);
        it=net.evModeIn.erase(it);
    }
    const NetPlayer* me=net.findById(net.myId());
    if(net.status()!=NET_READY||!me||!loadoutNetHave)return;
    const int life=pvpOn()?pvpAppliedLife:me->pvpLife;
    if(pvpOn()&&life<=0)return;
    const bool fresh=loadoutNetDirty||life!=loadoutNetLife||net.pvpEpoch!=loadoutNetEpoch;
    if(fresh) {
        loadoutNetSent=netLoadoutEncode(liveLoadout);
        loadoutNetSentGrace=loadoutNetDirty&&loadoutNetGrace;
        loadoutNetLife=life;loadoutNetEpoch=net.pvpEpoch;loadoutNetDirty=false;
        ++loadoutNetReq;loadoutNetRetry=0;
    }
    if(me->loadoutReq<loadoutNetReq) { // unanswered
        loadoutNetRetry-=frameTime;
        if(!fresh&&loadoutNetRetry>0)return;
        loadoutNetRetry=2.f;
        if(net.isHost())loadoutNetAccept(net.myId(),loadoutNetEpoch,life,loadoutNetReq,loadoutNetSentGrace,g_set.skin,loadoutNetSent);
        else net.sendModeInput("MI LD "+std::to_string(loadoutNetEpoch)+" "+std::to_string(life)+" "+std::to_string(loadoutNetReq)+
            (loadoutNetSentGrace?" 1 ":" 0 ")+std::to_string(g_set.skin)+" "+loadoutNetSent);
    }
    me=net.findById(net.myId());
    if(!me||me->loadoutReq!=loadoutNetReq||loadoutNetAnswered==loadoutNetReq)return;
    loadoutNetAnswered=loadoutNetReq;
    armory::Loadout accepted;
    if(me->loadout==loadoutNetSent||!netLoadoutDecode(me->loadout,accepted))return;
    accepted.name=liveLoadout.name;
    loadoutApply(accepted,true);   // the host's answer replaces what it refused
    loadoutNetDirty=false;
}

void Game::respawnPlayer() {
    dshkReset();
    if(gameMode==MODE_EXTRACTION)return;
    if (!pvpLocalMayRespawn()) return;     // PvP: the match decides when and where (pvp.cpp)
    // Once the host grants a requested life, do not leave its owner behind in
    // a corpse/menu state while the other peers already see an alive player.
    if(pvpOn()&&!pauseMenuOpen())msUi.open=false;
    if(pvpOn()) {
        clearGameplayInput();crouchLatch=false;aiming=false;adsT=scopeFade=0;
        cooking=false;cookT=throwTimer=meleeTimer=lungeT=lungeLeft=0;
        katanaChain=0;katanaChainT=0;bloom=vmKick=vmFlash=0;
        player.mantleT=player.mantleCd=0;
        player.crouched=player.sprinting=player.walking=false;player.onGround=true;
        player.stamina=1;player.staminaDelay=player.shake=player.landDip=player.landDipV=0;
        player.eyeV=player.camRoll=player.camBob=player.camStep=player.bobAmt=player.stepDist=0;
        vmSwayX=vmSwayY=0;wpnMenuOpen=wpnMenuSticky=false;
        prt.kc.skip();prt.kcPending.clear();prt.kcOffered=false;prt.camOn=false;
        for(auto& w:weapons){w.switchTimer=0;w.cooldown=0;w.rl=ReloadState();w.emptyT=0;}
    }
    player.health = 100;
    player.launch=rpg::Launch();flintFallProtectT=0;   // no tumble carries into a new life
    air.charges=pvpEvolutionOn()?0:1;
    katanaDashT=katanaDashCooldown=0;katanaDashDir={};katanaDashHits.clear();
    spawnShield = 5.0f;
    player.armor = 0;
    player.lastDamage = 99;
    hfx.streak = 0;
    hfx.combo = 0;
    player.damageFlash = 0;
    player.deathTimer = 0;
    player.slideT=player.slideCooldown=player.slidePose=player.slideBuffer=0;
    player.loco=LocoState();player.motion=LocoControl();
    classEditorDrop();gadgetPickOpen=false; // no death-screen modal survives a spawn
    player.eye = 1.7f;
    player.eyeTarget = 1.7f;
    player.vel = Vec3(0, 0, 0);
    player.rootT = 0.0f;
    player.rootImmuneT = 0.0f;
    player.recoilPitch = player.recoilYaw = 0;
    player.pos = playerSpawn;
    if (net.active() && !net.coop()) {
        int t = net.myTeam();
        player.pos = t == 0 ? spawnPoints[0] : spawnPoints[1];       // per-map team spawns (applyMapSettings fills spawnPoints)
    }
    if (pvpOn()) pvpApplyLocalSpawn();
    progSpawnApply();        // issues ammunition, equipment and the selected class (loadout.cpp)
    prt.camOn = false;
    leaveDeadState(true);
    audio.play(SND_UI, 0.5f);
}

void Game::netPushLocal() {
    if (!net.active()) return;
    // Riot's doubled sprint exceeds the normal extrapolation cap. Keep the
    // exception local to the active event and retain bounded packet-loss motion.
    const bool fastMotion=rocketRiotEventActive(RIOT_EVENT_SPEED_DEMON) ||
        (infectionOn() && pvpm.infection.event==INFECTION_HUNT_SURGE);
    for(auto& peer:net.players()){
        const auto* actor=infectionOn()?pvpm.find(peer.id):nullptr;
        const bool runner=actor&&actor->team==INFECTION_INFECTED&&actor->infection.kind==INFECTION_RUNNER;
        peer.motion.maximumSpeed=deathRaceOn()?50.f:infectionStalkerActive(peer.id)?38.f:infectionGrappleActive(peer.id)?infectionRopeSpeedLimit(actor->infection.grapple)+3.f:runner?21.f:fastMotion||infectionFlying(peer.id)?24.f:15.f;
    }
    net.localArmory=[this](int weapon) {
        int w=weapon<0?curWeapon:clampInt(weapon,0,WEAPON_COUNT-1);
        armory::WeaponConfig c;c.weapon=w;
        if(loadoutPolicyNow().stockBuilds)return c;
        const auto& ws=weapons[w];
        c=armoryAppearance(ws,w);
        if(gameMode==MODE_EXTRACTION)for(int slot=armory::MUZZLE;slot<armory::SLOT_COUNT;++slot)c.attachments[slot]=armory::ATT_STOCK;
        return c;
    };
    net.armoryGate=[this](int shooter,const armory::WeaponConfig& c) {
        const auto* peer=net.findById(shooter);if(!peer)return false;
        if(huntOn())return huntWeaponAllowed(shooter,c.weapon)&&netArmoryAllowed(c,ARMORY_NET_EVOLUTION,peer->skin,peer->team,c.weapon);
        const auto rules=loadoutPolicyFor(shooter);
        const auto policy=rules.net;
        const auto* p=pvpm.find(shooter);
        if(rules.gunBlocked(c.weapon))return false;
        return netArmoryAllowed(c,policy,peer->skin,peer->team,p?pvpm.evolutionGun(*p):-1);
    };
    if(net.isHost())net.playerPoseGate=[this](int id){return infectionTeleportPoseAllowed(id)&&!infectionMindControlled(id);};
    if(net.isHost())net.meleeContact=[this](int s,int t,float yaw,float pitch){return meleePlayerContact(s,t,yaw,pitch);};
    if(net.isHost())net.meleeCover=[this](int shooter,int target){return katanaCover(shooter,target);};
    net.setLocalSkin(g_set.skin);       // keep the operator skin in sync (changed in Settings / the lobby)
    {   // B3: attachments of the current weapon ride on the P packet (optic / suppressor / grip, weapon_logic.h)
        const WeaponState& ws = weapons[curWeapon];
        const auto config=net.localArmory(curWeapon);
        net.setLocalArmory(config);
        WeaponPresentation pose;
        pose.configuration=config;pose.armoryConfigured=true;
        pose.flags=(aiming?WP_AIM:0)|(player.crouched?WP_CROUCH:0)|(player.sprinting?WP_SPRINT:0)|
            (ws.reloading?WP_RELOAD:0)|((ws.rl.empty||(curWeapon==W_DEAGLE&&!ws.reloading&&ws.mag==0))?WP_EMPTY:0)|(throwTimer>0?WP_THROW:0)|
            (meleeTimer>0?WP_MELEE:0)|(vm.inspectT>0?WP_INSPECT:0)|(ws.switchTimer>0?WP_EQUIP:0)|(ws.cooldown>0?WP_FIRE:0)|(player.launch.active&&!deathRaceOn()?WP_LAUNCHED:0);
        if (infectionOn()) {
            if (infectionFlashlightIntensity() > .25f) pose.flags |= WP_FLASHLIGHT;
            if (infectionLunge && (pose.flags & WP_MELEE) && infectionInfected(pvpLocalId())) pose.flags |= WP_CLAW_LUNGE;
            if (player.slideT > 0) pose.flags |= WP_SLIDE;
            if (infectionFlying(pvpLocalId()) && !player.onGround) pose.flags |= WP_HARPY_AIR;
            if (!infectionInfected(pvpLocalId())) {
                const int spare=infectionSpareAmmo();
                if (spare&1) pose.flags |= WP_SPARE_PRIMARY;
                if (spare&2) pose.flags |= WP_SPARE_SIDEARM;
            }
        }
        pose.phase=ws.reloading?ws.rl.phase:RP_NONE;
        if(pose.phase>RP_NONE)pose.phaseU=(int)(1000*clampf((ws.rl.t-reloadPhaseStart(ws.rl,pose.phase))/std::max(.001f,ws.rl.dur[pose.phase]),0,1));
        pose.shellCount=clampInt(ws.rl.shellN,0,64);
        pose.camo=config.skin;
        pose.shot=std::max(0,std::max(presentationShots,hfx.stats.shotsFired));
        const float shotInterval=std::max(.001f,60.f/WEAPONS[curWeapon].rpm);
        const float shotSpan=weaponShotSpan(curWeapon,ws.burstLeft,shotInterval);
        pose.actionU=(int)(1000*clampf(throwTimer>0?1-throwTimer/.62f:meleeTimer>0?1-meleeTimer/std::max(.001f,meleeDur):vm.inspectT>0?vm.inspectT/2.8f:ws.switchTimer>0?ws.switchTimer/.42f:(shotSpan-ws.cooldown)/shotInterval,0,1));
        if(gunshipActive()){pose.flags=WP_CROUCH;pose.phase=RP_NONE;pose.phaseU=pose.actionU=0;}
        if(antiAirHandsBusy()){const auto aa=antiAir.units.find(gunshipLocalId());pose.flags=(aa!=antiAir.units.end()&&aa->second.aiming?WP_AIM:0)|(player.crouched?WP_CROUCH:0);pose.phase=RP_NONE;pose.phaseU=pose.actionU=0;}
        if(infectionCarrying(pvpLocalId())){pose.flags&=WP_CROUCH;pose.phase=RP_NONE;pose.phaseU=pose.actionU=0;}
        if(infectionShapeHuman(pvpLocalId())){pose.flags&=WP_SPRINT|WP_CROUCH|WP_SLIDE;pose.phase=RP_NONE;pose.phaseU=pose.actionU=0;}
        net.setLocalPresentation(pose);
        LocoState loco=player.loco;     // movement truth observers animate from (locomotion.h)
        if(gunshipActive()||antiAirHandsBusy()){loco=LocoState();loco.state=Loco::Crouch;loco.stance=1;}
        net.setLocalLoco(loco);
    }
    net.pushLocal(player.pos.x, player.pos.y, player.pos.z, player.yaw, player.pitch,
                  player.health, player.health > 0.0f, curWeapon, netKills, netDeaths);
    net.setLocalStats(headshots, hfx.stats.shotsFired, hfx.stats.shotsHit, score);   // scoreboard columns for the other players
}

void Game::netReconnectApply() {
    if(!net.reconnectPending)return;
    net.reconnectPending=false;
    if(state==ST_MENU)return;   // link restored in the lobby: there is no body yet, the lobby page carries on
    const auto& body=net.reconnectState;
    clearGameplayInput();player.vel={};player.pos={body.x,body.y,body.z};player.yaw=body.yaw;
    prt.camOn=false;prt.kc.skip();prt.kcPending.clear();
    // No respawnPlayer/progSpawnApply: ammo, purchases, gadgets and configured guns stay exactly as carried.
    const float health=(pvpOn()||gameMode==MODE_EXTRACTION)?body.health:std::min(player.health,body.health);
    if(pvpOn())pvpApplyVitals(body.alive?health:0,player.armor,false,player.pos);
    else if(gameMode==MODE_EXTRACTION){player.health=health;state=body.alive&&health>0?ST_PLAY:ST_DEAD;}
    else if(!body.alive||health<=0){player.health=0;if(state!=ST_DEAD)killPlayer();}
    else {player.health=health;state=ST_PLAY;}
    addFeed("RECONNECTED / EXISTING LIFE AND EQUIPMENT RESTORED",Vec3(.55f,.9f,.65f));
}

void Game::netHandleEvents() {
    if (!net.active()) return;
    squadNetPump(); // Consume only squad extensions before mode handlers drain their queues.
    sentryNetPump();
    pveNetPump();
    runProgressTick(0);
    playerRecoveryNetPump();
    netReconnectApply();
    if(!net.isHost() && net.sessionFresh && state!=ST_MENU) {
        matchApplied=matchDraft=net.sessionRules;
        if(pvpOn()) {
            pvpm.friendlyFire=matchApplied.friendlyFire;pvpm.infiniteWarmup=matchApplied.infiniteWarmup;
            const auto* base=pvpRulesForMap(mapIndex);
            if(base){matchRules=*base;if(matchApplied.roundSeconds>0){if(pvpm.mode==PVP_SND)matchRules.sndRound=(float)matchApplied.roundSeconds;else matchRules.timeLimit[pvpm.mode]=(float)matchApplied.roundSeconds;}
                if(matchApplied.freezeSeconds>=0)matchRules.sndFreeze=(float)matchApplied.freezeSeconds;pvpm.rules=&matchRules;}
        }
        net.sessionFresh=false;
    }
    netxGamePump(*this);              // voice chat / map-change rejoin (netx_game.cpp)
    if (!net.active()) return;
    loadoutNetPump();
    waveSupportNet();
    dshkNetPump(); // Host-owned emplacements and finite mounted fire, before shared mode queues drain.
    upgNetPump();                     // weapon upgrades (upgrade.cpp): host validates purchases, client applies answers
    throwPump();
    if (net.isHost()) reviveNetHost(frameTime); else reviveNetClient();     // co-op revive sync (revive.cpp)

    for (auto& hb : net.evHitBots) {
        if(gunshipOperator(hb.shooter)||antiAirOperator(hb.shooter))continue;
        const auto* source=net.findById(hb.shooter);
        if(!source||!source->alive||hb.epoch!=net.pvpEpoch||hb.life!=source->pvpLife||
           (net.armoryGate&&!net.armoryGate(hb.shooter,hb.armoryConfig)))continue;
        if(gameMode==MODE_EXTRACTION&&!extractionActive(hb.shooter))continue;
        int idx = -1;
        for (size_t i = 0; i < enemies.size(); i++) {
            if (enemies[i].netId == hb.bot) { idx = (int)i; break; }
        }
        if (idx >= 0 && enemies[idx].alive) {
            // Bots of a PvP match take the plain damage. Wave damage is scaled by upgrades, so there only the shortest charge is checked.
            const bool duel=enemies[idx].pvpBotId&&pvpOn();
            if(!chargeHitAccept(hb.shooter,hb.life,hb.weapon,duel?hb.dmg/(WEAPONS[std::max(0,hb.weapon)].damage*(hb.head?WEAPONS[std::max(0,hb.weapon)].headMul:1.f)):0.f))continue;
            if(!duel&&isBurstWeapon(hb.weapon)&&!burstGateAccept(burstGates[hb.shooter],hb.life,hb.weapon,gameTime))continue;
            if(duel) {
                const auto def=armory::resolveWeapon(hb.armoryConfig);
                const float cap=hb.cleave?220.f:hb.weapon<0?170.f:def.damage*std::max(1,def.pellets)*std::max(1.f,def.headMul);
                if(christmasOn())christmasRemoteHit(hb.shooter,enemies[idx].pvpBotId,std::min(hb.dmg,cap),hb.head,hb.weapon);
                else pvpDamage(hb.shooter,enemies[idx].pvpBotId,std::min(hb.dmg,cap),hb.head,{source->x,source->y,source->z},hb.weapon);
                if(const auto* bot=pvpm.find(enemies[idx].pvpBotId)){enemies[idx].health=bot->health;enemies[idx].alive=bot->alive;}
                if (hb.weapon == W_FLINTKNOCK && enemies[idx].alive) {
                    // Flint-Knock shove: host launches the bot body it owns.
                    const Vec3 to = enemies[idx].pos - Vec3(source->x, source->y, source->z);
                    flintKnockEnemy(enemies[idx], to, length(to), hb.shooter);
                }
                continue;
            }
            if(hb.cleave&&(hb.head||!net.katanaBotAccept(hb.shooter,hb.bot,enemies[idx].pos,hb.dmg)))continue;
            Vec3 hp = enemies[idx].pos + Vec3(0, 1.2f, 0);
            bool wasAlive = enemies[idx].alive;
            bool mine = hb.shooter == net.myId();
            int scoreBefore = score;
            creditKill = mine;
            NetPlayer* shooterP = net.findById(hb.shooter);
            hfx.shooter = shooterP ? shooterP->name : std::string();       // kill feed credit (hud_fx.cpp)
            hfx.shooterWeapon = hb.weapon;
            float damage=hb.dmg;
            if(hb.cleave&&gameMode!=MODE_EXTRACTION) {
                auto levels=upg.table.find(hb.shooter);int level=levels==upg.table.end()?0:levels->second.lvl[W_KATANA];
                damage=220.f*upgEffect(level,1).damage*powerupDamageMul();
            }
            if(gameMode==MODE_EXTRACTION) {
                int w=hb.armoryConfig.weapon;
                // Existing hit transport carries predicted damage. Cap it to fixed
                // campaign stats so stale wave upgrades cannot cross a mode boundary.
                const auto def=armory::resolveWeapon(hb.armoryConfig);
                float ceiling=std::max(55.f,def.damage*(hb.head?def.headMul:1.5f));
                if(w==W_KATANA)ceiling=hb.cleave?220:170;
                damage=std::min(damage,ceiling);
            }
            damageEnemy(enemies[idx], damage, hb.head, hp, hb.cleave, hb.weapon);
            if (hb.weapon == W_FLINTKNOCK && enemies[idx].alive) {
                const Vec3 to = enemies[idx].pos - Vec3(source->x, source->y, source->z);
                flintKnockEnemy(enemies[idx], to, length(to));
            }
            hfx.shooter.clear();
            hfx.shooterWeapon = -1;
            creditKill = true;
            if (!mine) score = scoreBefore;                 // a client's kill never changes the host's score
            if (wasAlive && !enemies[idx].alive && !mine) {
                NetPlayer* sp = net.findById(hb.shooter);
                if (sp) sp->kills++;
                kills--;  // local counters stay the host's own
                if (hb.head && headshots > 0) headshots--;
            }
        }
    }
    iwNetPump();   // glass/door requests (host) + state events (client), before the drain below
    for (auto& ev : net.evReliable) {          // J4: reliable events (clients). Consumers can read net.evReliable before this; here we only log + drain
        if (ev.type == NETEV_WAVE) logLine("net: reliable event wave %d", ev.a);
        else if (ev.type == NETEV_DEATH) logLine("net: reliable event player %d died", ev.a);
        else logLine("net: reliable event %d", ev.type);
    }
    net.evReliable.clear();
    net.evHitBots.clear();
    net.evHitPlayers.clear();
    for (auto& d : net.evDamage) {
        if(gameMode!=MODE_EXTRACTION&&!pvpOn())damagePlayer(d.dmg, Vec3(d.sx, 0, d.sz));
    }
    net.evDamage.clear();
}

// ---- J9: armor / health / ammo pickups are host-owned. The host numbers them, sends spawn + removal reliably and a 1 Hz refresh;
// clients mirror them, ask the host before taking one (pickupNetGate) and apply the effect only after the grant.
static int s_pkNext = 1;
static std::vector<int> s_pkKnown;
static float s_pkT = 0;
static int s_lastWaveSent = -1;

bool Game::pickupNetGate(Pickup& p) {
    if (!net.active() || net.isHost() || p.netId <= 0) return true;      // offline / host / local-only pickup: take it directly
    if (p.claimT <= 0.0f) { p.claimT = 0.4f; net.claimPickup(p.netId); }
    return false;
}

void Game::netPickupHost() {
    if(huntOn()){net.evPickupClaims.clear();return;}
    if (!net.active() || !net.isHost()) { s_pkKnown.clear(); return; }
    for (auto& p : pickups) p.claimT = std::max(0.0f, p.claimT - frameTime);
    // claims from clients: validated against the replicated position
    for (auto& c : net.evPickupClaims) {
        NetPlayer* np = net.findById(c.player);
        bool found = false;
        for (auto& p : pickups) {
            if (p.netId != c.id || p.life <= 0.0f) continue;
            found = true;
            if (!np || !np->alive || length(Vec3(np->x, np->y + 0.9f, np->z) - p.pos) > 3.2f) break;
            if(pvpOn()&&!pvpPickupVitals(c.player,p.type,p.armor))break;
            if (infectionOn()) {
                if (p.infectionDrop) infectionDropCollected(c.player);
                infectionCacheCollected(p.infectionCacheSite,c.player);
            }
            p.life = 0.0f;
            s_pkKnown.erase(std::remove(s_pkKnown.begin(), s_pkKnown.end(), p.netId), s_pkKnown.end());
            net.sendPickupGrant(c.player, p.netId);
            net.sendPickupGone(p.netId, c.player);
            break;
        }
        if (!found) net.sendPickupGone(c.id, -1);     // already gone: tell everyone (reliable) so the claimer drops it
    }
    net.evPickupClaims.clear();
    s_pkT -= frameTime;
    bool refresh = s_pkT <= 0.0f;
    if (refresh) s_pkT = 1.0f;
    for (auto& p : pickups) {
        if (p.life <= 0.0f) continue;
        bool isNew = p.netId == 0;
        if (isNew) {
            p.netId = s_pkNext;
            s_pkNext = s_pkNext >= 60000 ? 1 : s_pkNext + 1;
            s_pkKnown.push_back(p.netId);
        }
        if (isNew || refresh) {
            NetPickup np; np.id = p.netId; np.type = p.type; np.x = p.pos.x; np.y = p.pos.y; np.z = p.pos.z;
            np.life = std::max(1, (int)(p.life * 10.0f)); np.armor = (int)p.armor;
            net.sendPickup(np, isNew);
        }
    }
    for (size_t i = 0; i < s_pkKnown.size();) {      // taken by the host / expired / run reset
        bool alive = false;
        for (auto& p : pickups) if (p.netId == s_pkKnown[i] && p.life > 0.0f) { alive = true; break; }
        if (!alive) { net.sendPickupGone(s_pkKnown[i], -1); s_pkKnown.erase(s_pkKnown.begin() + i); }
        else i++;
    }
    if (gameMode == MODE_ZOMBIE || wave > 0) {      // J4: wave start as a reliable event
        if (wave != s_lastWaveSent) {
            if (s_lastWaveSent >= 0 && wave > 0) { NetEvent e; e.type = NETEV_WAVE; e.a = wave; net.sendEvent(e); }
            s_lastWaveSent = wave;
        }
    }
}

void Game::netPickupClient() {
    if(huntOn()){net.evPickupGrants.clear();net.evPickupStates.clear();return;}
    if (!net.active() || net.isHost()) return;
    for (auto& p : pickups) p.claimT = std::max(0.0f, p.claimT - frameTime);
    pickups.erase(std::remove_if(pickups.begin(), pickups.end(), [](const Pickup& p) { return p.netId == 0; }), pickups.end());   // only the host spawns drops
    for (auto& st : net.evPickupStates) {
        Pickup* f = nullptr;
        for (auto& p : pickups) if (p.netId == st.id) { f = &p; break; }
        if (!f) {
            if (pickups.size() >= 64) continue;
            Pickup np; np.netId = st.id; np.phase = rnd01() * 6.28f;
            pickups.push_back(np);
            f = &pickups.back();
        }
        f->type = clampInt(st.type, 0, 3);
        f->pos = Vec3(st.x, st.y, st.z);
        f->life = (float)st.life / 10.0f;
        f->armor = (float)st.armor;
    }
    net.evPickupStates.clear();
    for (int id : net.evPickupGrants) for (auto& p : pickups) if (p.netId == id) p.granted = true;
    net.evPickupGrants.clear();
    for (int id : net.evPickupGone) for (auto& p : pickups) if (p.netId == id && !p.granted) p.life = 0.0f;
    net.evPickupGone.clear();
}

// Kill notices ride the reliable channel: the 10 Hz snapshots are lossy, and a corpse is only listed for ~3 s, so a client could otherwise
// keep a zombie it never learned was dead (ghost / frozen zombie). Each death is announced exactly once.
static std::unordered_set<int> s_deadAnnounced;

// ---- host-authoritative match state (wave, remaining zombies, score, kills, clock, difficulty, intermission)
static int s_mxLastWave = -1, s_mxLastClear = -1, s_mxLastOver = -1, s_mxJoined = -1;
static float s_mxT = 0;
void Game::netMatchHost() {
    lobbyHostSync();   // lobby.cpp: keep the info answered to the lobby browser current (throttled inside)
    s_mxT -= frameTime;
    bool change = wave != s_mxLastWave || (int)waveClear != s_mxLastClear || (int)matchOver != s_mxLastOver || net.peersJoinedCount() != s_mxJoined;
    if (!change && s_mxT > 0.0f) return;
    s_mxT = 0.25f;
    NetMatch m;
    m.wave = wave; m.toSpawn = toSpawn; m.score = score; m.kills = kills;
    m.clear = waveClear ? 1 : 0; m.clearT = (int)(std::max(0.0f, waveClearTimer) * 10.0f);
    m.diff = (int)difficulty; m.mode = (int)gameMode; m.killGoal = killGoal;
    m.elapsed = (int)(std::max(0.0f, gameTime - hfx.runT0) * 10.0f);
    m.alive = aliveEnemies(); m.boss = bossPending ? 1 : 0; m.over = matchOver ? 1 : 0;
    m.zEvent=zombieEvent;m.zProgress=(int)(clampf(zombieEventProgress,0,1)*1000);m.zTime=(int)(std::max(0.f,zombieEventTime)*10);m.zReward=zombieRewardWave;
    m.zx=zombieEventPos.x;m.zy=zombieEventPos.y;m.zz=zombieEventPos.z;
    net.sendMatch(m, change);              // reliable on a wave / intermission / join change, plain 4 Hz refresh otherwise (loss, late joiners)
    s_mxLastWave = wave; s_mxLastClear = waveClear ? 1 : 0; s_mxLastOver = matchOver ? 1 : 0; s_mxJoined = net.peersJoinedCount();
}

void Game::netMatchClient() {
    if (!net.repMatchFresh) return;
    const int prevWave=wave;
    const bool prevClear=waveClear;
    net.repMatchFresh = false;
    const NetMatch& m = net.repMatch;
    if (m.mode>=0 && m.mode<MODE_COUNT && m.mode != (int)gameMode) gameMode = m.mode;
    if (m.diff != (int)difficulty) { difficulty = m.diff; applyDifficulty(); }
    wave = m.wave; toSpawn = m.toSpawn; waveClear = m.clear != 0; waveClearTimer = m.clearT / 10.0f;
    zombieEvent=m.zEvent;zombieEventWave=m.wave;zombieEventProgress=m.zProgress/1000.f;zombieEventTime=m.zTime/10.f;zombieEventPos={m.zx,m.zy,m.zz};
    if(gameMode==MODE_ZOMBIE&&m.zReward>zombieRewardWave) {
        zombieRewardWave=m.zReward;
        if(player.health>0) {
            for(int i=0;i<WEAPON_COUNT;i++)weapons[i].reserve=std::min(weaponMaxReserve(weapons[i],i),weapons[i].reserve+WEAPONS[i].startReserve/2);
            player.health=std::min(100.f,player.health+35.f);
            addFeed("TEAM TRIAL COMPLETE / HEALTH + AMMO DELIVERED",{.5f,1,.65f});
        }
    }
    bossPending = m.boss != 0; matchOver = m.over != 0; killGoal = m.killGoal;
    if (net.coop() && gameMode!=MODE_EXTRACTION) { score = m.score; kills = m.kills; }          // team totals belong to the host
    hfx.runT0 = gameTime - m.elapsed / 10.0f;
    if (m.wave != prevWave && prevWave >= 0 && m.wave > 0) bannerTimer = 4.0f;
    if (m.clear && prevClear == 0) {
        bannerTimer = 4.0f;
        if(gameMode==MODE_ZOMBIE&&player.health>0) {
            for(int i=0;i<WEAPON_COUNT;i++)weapons[i].reserve=std::min(weaponMaxReserve(weapons[i],i),weapons[i].reserve+WEAPONS[i].startReserve/3);
            player.health=std::min(100.f,player.health+25.f);
        }
    }
}

void infectionBotPose(Enemy& e,const PvpPlayer& role,bool alpha,float progress,float now,float dt);   // pvp_bots.cpp

void Game::netSendBots() {
    if (!net.active() || !net.isHost()) { s_deadAnnounced.clear(); return; }
    netPickupHost();
    netMatchHost();
    for (auto& e : enemies) {
        if (e.alive) s_deadAnnounced.erase(e.netId);
        else if (s_deadAnnounced.insert(e.netId).second) net.sendBotDead(e.netId);
    }
    if (s_deadAnnounced.size() > 512) s_deadAnnounced.clear();
    netBotT -= frameTime;
    if (netBotT > 0.0f) return;
    netBotT = 0.1f;
    std::vector<NetBot> bs;
    bs.reserve(enemies.size());
    for (auto& e : enemies) {
        if (!e.alive && e.deathTime > 3.0f) continue;       // old corpses are no longer listed (clients age them out themselves)
        NetBot b;
        b.creature=e.creature;b.phase=e.exPhase;b.attack=e.atkKind;b.maxhp=e.maxHealth;b.tx=e.atkAim.x;b.tz=e.atkAim.z;b.recover=e.exRecover;b.armor=e.exArmor;b.charge=e.chargeT;b.recoverMax=e.exRecoverMax;
        b.id = e.netId;
        b.coopId=e.coopBotId;
        if(e.coopBotId){b.pvpWeapon=e.operatorWeapon;b.pvpSkin=e.operatorId;}
        if(e.pvpBotId)if(const auto* bot=pvpm.find(e.pvpBotId)){b.pvpId=bot->id;b.pvpTeam=bot->team;b.pvpWeapon=std::max(0,e.operatorWeapon);b.pvpSkin=e.operatorId;b.pvpLife=bot->life;}
        b.face = e.faceId;
        b.x = e.pos.x;
        b.y = e.pos.y;
        b.z = e.pos.z;
        b.yaw = e.yaw;
        b.hp = e.health;
        b.alive = e.alive;
        b.muzzle = e.muzzleFlash;
        b.zkind = e.zombie ? e.zKind : -1;
        b.type = e.zombie ? e.zVariant : e.type;          // zombies: the variant (screamer); soldiers: EnemyType
        b.tele = e.tele + ((!e.zombie && e.type == ET_BOSS && e.tele > 0.0f) ? (e.atkKind == 3 ? 2.0f : (e.atkKind == 4 ? 4.0f : 0.0f)) : 0.0f);   // boss floor telegraphs: +2 slam, +4 charge (old clients just see a bigger glow)
        if((b.pvpId||b.coopId)&&e.body.init) {
            b.hasLoco=true;b.loco=e.body.loco;b.pitch=e.operatorPitch;
            if(validWeaponPresentation(e.presentation))b.pose=e.presentation;
        }
        bs.push_back(b);
    }
    net.sendBots(bs);
}

void Game::syncNetBots() {
    if (!net.active() || net.isHost()) return;
    netPickupClient();
    netMatchClient();
    auto& rb = net.replBots();                      // the replica already dropped bots the host stopped mentioning (Net: NET_BOT_TIMEOUT)
    const float follow = 1.0f - std::exp(-std::min(frameTime, 0.1f) * 14.0f);     // frame-rate independent smoothing between 10 Hz snapshots
    for (auto& b : rb) {
        int idx = -1;
        for (size_t i = 0; i < enemies.size(); i++) {
            if (enemies[i].netId == b.id) { idx = (int)i; break; }
        }
        if (idx < 0) {
            if (!b.alive) continue;                 // never saw it alive (late joiner / pruned corpse): nothing to show
            Enemy e;
            e.netId = b.id;
            e.pos = Vec3(b.x, b.y, b.z);
            e.health = e.maxHealth = b.hp;
            e.alive = b.alive;
            e.faceId = b.face;
            e.yaw = b.yaw;
            e.seed = (float)(b.id % 7);
            e.passive = true;
            e.zombie = b.zkind >= 0;
            e.zKind = b.zkind >= 0 ? clampInt(b.zkind, 0, ZK_COUNT - 1) : 0;
            e.type = (!e.zombie && b.type >= 0 && b.type < ET_COUNT) ? b.type : ET_RIFLEMAN;     // unknown type from a newer host -> rifleman
            e.scale = enemyScaleFor(e.type, e.zombie, e.zKind);
            if (e.zombie) { e.zVariant = (b.type >= 0 && b.type <= 3) ? b.type : 0; extern void zombieVariantApply(Enemy&); zombieVariantApply(e); }
            e.reaction = 99.0f;
            enemies.push_back(e);
            idx = (int)enemies.size() - 1;
        }
        Enemy& e = enemies[idx];
        e.coopBotId=b.coopId;
        if(b.coopId){e.operatorId=b.pvpSkin;e.operatorWeapon=b.pvpWeapon;}
        e.creature=b.creature;
        if(b.pvpId>0) {
            e.pvpBotId=b.pvpId;e.pvpBotLife=b.pvpLife;e.operatorId=b.pvpSkin;e.operatorWeapon=b.pvpWeapon;e.worldWarFaction=b.pvpTeam;
            if(auto* bot=pvpm.find(b.pvpId)){bot->pos={b.x,b.y,b.z};bot->name="BOT "+std::to_string(b.pvpId-matchset::BOT_ID_BASE+1);}
        }
        // Infected bots: the wire carries zkind; the form comes from the replicated match state.
        const auto* infectionRole=infectionOn()&&b.pvpId>0?pvpm.find(b.pvpId):nullptr;
        const bool infectedBot=infectionRole&&b.zkind>=0;
        if(infectionRole) {
            e.zombie=infectedBot;
            if(infectedBot){const int creature=infectionClassDef(infectionRole->infection.kind).creature;e.creature=creature<0?XC_HUNTER:creature;e.operatorWeapon=-1;}
            else {e.scale=1;e.flightPose=0;e.knightmareForm=e.flightForm=e.swapperForm=e.leashForm=e.teleportForm=e.screamForm=e.mindForm=false;}
        }
        if(b.hasLoco) {
            const uint32_t stamp=(uint32_t)(b.seen*1000.f);
            if(!e.body.driven||e.body.seq!=stamp) {
                locoApplySnapshot(e.body.loco,b.loco);e.body.seq=stamp;e.body.driven=true;e.presentation=b.pose;
            }
            locoAdvance(e.body.loco,std::min(frameTime,.1f));
            e.operatorPitch=lerpf(e.operatorPitch,b.pitch,follow);
        }
        if(e.creature>=0) {
            // Animate between 10 Hz snapshots using their receive clock, never
            // frame accumulation (which would restart when this same B is read).
            // Extrapolation cannot release an attack or finish a charge: those
            // transitions, effects and damage still require the host's next B.
            float age=b.alive?std::min(.20f,netSnapshotAge(b.seen)):0.f;
            e.exPhase=b.phase;e.atkKind=b.attack;e.maxHealth=b.maxhp;e.atkAim={b.tx,0,b.tz};
            e.exRecover=b.recover>0?std::max(.001f,b.recover-age):0;
            e.exRecoverMax=b.recoverMax;e.exArmor=b.armor;
            e.chargeT=b.charge>0?std::max(.001f,b.charge-age):0;
            e.scale=EX_CREATURES[e.creature].scale;
            e.tele=b.alive&&b.attack>0&&b.tele>0?
                clampf(b.tele+age/std::max(.1f,EX_CREATURES[e.creature].windup),0,.985f):0;
            e.atkT=e.tele; // replica-only pose progress, never an AI countdown
        }
        float dx = b.x - e.pos.x, dz = b.z - e.pos.z;
        if (dx * dx + dz * dz > 9.0f) e.pos = Vec3(b.x, b.y, b.z);
        else {
            e.pos.x += dx * follow;
            e.pos.z += dz * follow;
            e.pos.y = b.y;
        }
        float dy = b.yaw - e.yaw;
        while (dy > PI) dy -= 2.0f * PI;
        while (dy < -PI) dy += 2.0f * PI;
        e.yaw += dy * std::min(1.0f, follow * 1.4f);
        e.health = b.hp;
        e.maxHealth = std::max(e.maxHealth, b.hp);           // (boss bar on clients: highest health seen)
        if(infectedBot) {
            const auto& form=infectionClassDef(infectionRole->infection.kind);
            e.maxHealth=std::max(1.f,pvpm.infectionHealth(b.pvpId));
            if(infectionRole->infection.kind==INFECTION_HARPY) {   // in a leap: the wings show it
                if(e.pos.y>groundHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y,.1f)+.3f)e.presentation.flags|=WP_HARPY_AIR;else e.presentation.flags&=~WP_HARPY_AIR;
            }
            infectionBotPose(e,*infectionRole,b.pvpId==pvpm.infection.powers.alpha,
                b.tele>0?b.tele*form.windup/form.duration:-1,pvpm.t,std::min(frameTime,.1f));
        }
        if(e.creature<0) {
            if (!e.zombie && e.type == ET_BOSS && b.tele >= 2.0f) { e.atkKind = b.tele >= 4.0f ? 4 : 3; e.tele = b.tele - (b.tele >= 4.0f ? 4.0f : 2.0f); }
            else { e.tele = b.tele; if (!e.zombie && e.type == ET_BOSS) e.atkKind = 0; }
        }
        if (!e.zombie && (e.type == ET_RIFLEMAN || e.type == ET_HEAVY || e.type == ET_MEDIC)) e.animThrowT = e.tele > 0.0f ? 0.95f * (1.0f - e.tele * 0.78f) : std::max(0.0f, e.animThrowT - std::min(frameTime, 0.1f));   // grenade throw pose (enemy_grenade.cpp): tele is the wind-up progress
        if (e.alive && !b.alive) { e.deathTime = 0.0f; e.deathLift = e.creature>=0 ? 0 : enemyRestSink(e); }     // (clients: lie on the gear instead of sinking in)
        e.alive = b.alive;
        e.faceId = b.face;
        e.muzzleFlash = b.muzzle;
        if (e.alive && e.creature<0) e.walkPhase += 0.35f;
        if (e.alive && e.zombie) {           // melee strikes are not in the 10 Hz snapshot: derive them from the synced position (close to the local player = swinging at the host cadence)
            e.attackT -= std::min(frameTime, 0.1f);
            e.swingT = std::max(0.0f, e.swingT - std::min(frameTime, 0.1f));
            float px = player.pos.x - e.pos.x, pz = player.pos.z - e.pos.z;
            if (e.attackT <= 0.0f && e.swingT <= 0.0f && px * px + pz * pz < 1.8f * 1.8f && std::fabs(player.pos.y - e.pos.y) < 1.6f) { e.swingT = 0.3f; e.attackT = 1.15f; }
        }
    }
    // Ghost cleanup. A live zombie the host no longer lists is gone there (killed + despawned while the snapshots saying so were lost):
    // remove it. Corpses are no longer listed after ~3 s, so they age out locally like on the host (10 s).
    for (size_t i = 0; i < enemies.size();) {
        bool found = false;
        for (auto& b : rb) if (b.id == enemies[i].netId) { found = true; break; }
        bool drop = (!found && enemies[i].alive) || (!enemies[i].alive && enemies[i].deathTime > 10.0f);
        if (drop) enemies.erase(enemies.begin() + i);
        else i++;
    }
}

// drawScoreboard lives in hud_fx.cpp

void Game::projectToScreen(const Mat4& vp, const Vec3& p, float& x, float& y, bool& visible) const {
    Vec4 clip = vp * Vec4(p.x, p.y, p.z, 1.0f);
    visible = clip.w > 0.001f;
    if (!visible) { x = y = 0; return; }
    float nx = clip.x / clip.w;
    float ny = clip.y / clip.w;
    x = (nx * 0.5f + 0.5f) * width;
    y = (1.0f - (ny * 0.5f + 0.5f)) * height;
    visible = nx > -1.15f && nx < 1.15f && ny > -1.15f && ny < 1.15f;
}

void Game::drawNetPlayers() {
    if(christmasOn())return;
    if (!net.active()&&!gunshipActive()&&!benchActive()&&!deathRaceOn()) return;
    const RemoteActorView actorView(sceneFrame.vp);
    sceneShader.use();
    sceneShader.set1i("uUseTex", 0);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set1i("uUseRough", 0);
    if(remoteGeneration!=net.generation){remoteAnimations.clear();remoteGeneration=net.generation;}
    for(auto it=remoteAnimations.begin();it!=remoteAnimations.end();)if(!net.findById(it->first)&&!infectionHeartActor(it->first)&&!(gunshipActive()&&it->first==gunshipLocalId())&&!(deathRaceOn()&&pvpm.find(it->first)))it=remoteAnimations.erase(it);else ++it;
    std::vector<NetPlayer> actors=net.players();
    if(!net.active()&&gunshipActive()) {
        NetPlayer local;local.id=gunshipLocalId();local.local=true;local.skin=g_set.skin;local.weapon=curWeapon;
        local.team=pvpOn()&&pvpm.find(local.id)?pvpm.find(local.id)->team:0;
        actors.push_back(local);
    }
    if(deathRaceOn()) {
        // Offline there is no peer entry for the local driver.
        if(!net.active()&&!gunshipActive())for(const auto& member:pvpm.pl) {
            const int role=race.roleOf(member.id);const auto* car=deathRaceVehicle(member.id,true);
            if(member.id!=pvpLocalId()||!member.present||role<0||!car)continue;
            NetPlayer seat;seat.id=member.id;seat.local=true;seat.team=member.team;seat.alive=member.alive;
            seat.skin=g_set.skin;seat.weapon=curWeapon;
            const Vec3 at=deathRaceBody(member.id,true);seat.rx=at.x;seat.ry=at.y;seat.rz=at.z;seat.rYaw=car->yaw;
            actors.push_back(seat);
        }
        deathRaceBotSeats(actors);
    }
    infectionHeartActors(actors);
    for (auto& p : actors) {
        if(huntOn()&&!p.local&&(!p.huntVisible||(net.isHost()&&!huntCanObserve(pvpLocalId(),p.id))))continue;
        if (p.local&&!gunshipActive()&&!(deathRaceOn()&&deathRaceViewState().blend>.5f)) continue;
        if(p.local) {p.rx=player.pos.x;p.ry=player.pos.y;p.rz=player.pos.z;p.rYaw=player.yaw;p.alive=player.health>0;}
        // A first-person replay must not render the operator around its camera.
        if(pvpOn()&&state==ST_DEAD&&prt.camOn&&prt.kc.active&&p.id==prt.kcKiller)continue;
        bool freshActor=remoteAnimations.find(p.id)==remoteAnimations.end();
        Enemy& tmp = remoteAnimations[p.id];
        const int actorLife=airLife(p.id);
        if(tmp.pvpBotLife!=actorLife||length(tmp.pos-Vec3(p.rx,p.ry,p.rz))>8){tmp=Enemy();freshActor=true;}
        tmp.pvpBotLife=actorLife;
        tmp.pos = Vec3(p.rx, p.ry, p.rz);
        tmp.yaw = p.rYaw;
        tmp.alive = p.alive;
        if(huntOn()&&huntPlayerDisguised(hunt,p.id)) {
            // Never retain a human/weapon animation at an older position when
            // a player changes form. Props follow the same interpolated actor
            // root used by normal operators, with the replicated prop rotation.
            tmp.presentation=p.presentation;tmp.muzzleFlash=0;tmp.rescuePose=tmp.rescueHelp=0;
            tmp.animStepsHeard=tmp.animSteps;tmp.animInit=false;
            if(actorView.visible(tmp))huntDrawProp(sceneShader,*hunt.find(p.id),tmp.pos,hunt.clock);
            continue;
        }
        tmp.huntHunter=huntOn()&&hunt.hunter(p.id);
        if(huntOn()){const auto* hp=hunt.find(p.id);if(hp&&hp->status==HUNT_DOWNED){tmp.presentation.flags=WP_CROUCH;tmp.animCrouch=1;}}
        tmp.raceSeat=deathRaceOn()?race.roleOf(p.id):-1;
        if(tmp.raceSeat>=0){const auto* c=deathRaceVehicle(p.id,true);if(c->respawn>0)continue;tmp.pos=deathRaceBody(p.id,true);tmp.racePitch=c->pitch;tmp.raceRoll=c->roll;tmp.raceYaw=c->yaw;}
        tmp.gunshipOperator=gunshipOperator(p.id);
        if(tmp.gunshipOperator) {
            auto flight=gunship.flights.find(p.id);
            if(flight!=gunship.flights.end()){tmp.pos=flight->second.body;tmp.yaw=flight->second.bodyYaw;}
        }
        tmp.deathTime = p.alive ? 0.0f : tmp.deathTime + frameTime;
        tmp.flinch=std::max(0.f,tmp.flinch-frameTime*3.4f);
        tmp.hitFlash=std::max(0.f,tmp.hitFlash-frameTime);
        tmp.faceId = 0;
        const auto* infectionActor = infectionOn() ? pvpm.find(p.id) : nullptr;
        // Paranoia: the camper sees every teammate, and every disguised one, as a monster.
        const bool phantom=infectionActor&&!p.local&&infectionPhantom(p.id);
        const bool disguised=infectionShapeHuman(p.id)&&!phantom;
        const auto* disguise=disguised?&infectionActor->infection.shape:nullptr;
        const int shownSkin=disguised?disguise->skin:p.skin;
        const int shownWeapon=disguised?disguise->weapon.weapon:p.weapon;
        const int shownAttach=disguised?netArmoryAttach(disguise->weapon):p.attach;
        tmp.worldWarFaction=worldWarOn()?p.team:-1;
        tmp.operatorId = worldWarOn()?2:shownSkin;
        const bool launcher=antiAirOperator(p.id);
        const auto mountedGun=dshkRemotes.find(p.id);
        const bool mountedDshk=p.alive&&mountedGun!=dshkRemotes.end()&&mountedGun->second.deployed&&mountedGun->second.on;
        tmp.operatorWeapon = mountedDshk?PVP_DSHK_WEAPON:launcher?6:shownWeapon;
        tmp.stowedWeapon=tmp.stowedMelee=-1;
        armory::Loadout worn;
        float stepPerk=1.f;      // Dead Silence quiets the wearer for everyone who listens
        if(!launcher&&!mountedDshk&&(disguised||loadoutPolicyFor(p.id).kit==loadout::KIT_PLAYER)&&netLoadoutDecode(disguised?disguise->loadout:p.loadout,worn)) {
            for(int perk:worn.perks)if(perk==PERK_SILENT)stepPerk=perkStepScale(PERK_SILENT);
            // With a gun in hand the other one is carried; with anything else the primary is.
            tmp.stowedBuild=worn.build[shownWeapon==worn.build[0].weapon?1:0];
            tmp.stowedWeapon=tmp.stowedBuild.weapon;
            tmp.stowedMelee=shownWeapon==W_KATANA?-1:worn.melee;
        }
        if (infectionOn() && !infectionHeartActor(p.id) && (!infectionActor || !infectionActor->connected)) continue;
        const bool infected = (infectionInfected(p.id)&&!disguised)||phantom;
        InfectionPlayer borrowed;if(phantom)borrowed.kind=infectionPhantomKind(p.id,false); // the form only: no ability of its own
        const InfectionPlayer* role=phantom?&borrowed:infectionActor?&infectionActor->infection:nullptr;
        tmp.carriesBox=infectionCarrying(p.id)&&!infected;
        if(tmp.carriesBox)tmp.operatorWeapon=W_M4; // both arms forward; the gun itself is not drawn
        tmp.shifterForm=infected&&role->kind==INFECTION_SHAPE_SHIFTER;
        tmp.shifterAge=tmp.shifterForm&&role->shape.serial?pvpm.t-role->shape.at:-10;
        tmp.zombie = infected;tmp.creature=-1;tmp.scale=infectionOn()&&infected&&pvpm.infection.powers.alpha==p.id?INFECTION_ALPHA_SCALE:1;
        if(pvpEvolutionOn()){tmp.scale=evoFunBodyScale(p.id);tmp.headScale=evoFunHeadScale(p.id);}else tmp.headScale=1;
        if(infected){tmp.creature=infectionClassDef(role->kind).creature;tmp.netId=100000+p.id;}
        if (infected) {
            tmp.zKind = p.id == pvpm.infection.first ? ZK_SHAMBLER : ZK_RUNNER;
            tmp.operatorId = tmp.operatorWeapon = -1;
        }
        const bool suppressed=p.weapon==W_SPECTRE||(p.armoryConfigured?armory::resolve(p.armoryConfig).suppressed:(p.attach&4)!=0);
        const bool shot=!disguised&&!phantom&&!mountedDshk&&!tmp.gunshipOperator&&!launcher&&!freshActor&&p.presentation.shot>tmp.presentation.shot&&p.alive;
        if(!disguised&&!phantom&&!mountedDshk&&!tmp.gunshipOperator&&!launcher&&!freshActor&&p.alive&&p.presentation.phase!=tmp.presentation.phase&&p.presentation.phase>RP_NONE&&length2(tmp.pos-player.pos)<18*18) {
            SoundId sound=p.presentation.phase==RP_MAG_IN?SND_MAG_IN:p.presentation.phase==RP_CHARGE?SND_BOLT:SND_MAG_OUT;
            if(p.presentation.phase!=RP_RETURN) {
                const bool listening=infectionListening()&&!infected;
                const Vec3 source=tmp.pos+Vec3(0,1.2f,0);
                const float cover=listening&&!lineOfSight(cameraPos(),source)?.48f:0.f;
                audio.playAt(sound,source,cameraPos(),cameraRight(),
                    (listening?.73f:.28f)*infectionArenaMask(tmp.pos),1.f,cover);
            }
        }
        if(shot) {
            SoundId sound=weaponFireSound(p.weapon);
            const float pitch=p.weapon==W_ATLAS?.78f:p.weapon==W_FRONTIER?.68f:p.weapon==W_COACH?.80f:p.weapon==W_MARSHAL?.72f:p.weapon==W_KESTREL?.90f:p.weapon==W_TRIDENT?1.06f:p.weapon==W_VIPER9?1.22f:p.weapon==W_TRIAD?1.16f:p.weapon==W_SKIPJACK?1.18f:1.f;
            const Vec3 from=tmp.pos+Vec3(0,1.3f,0);
            const float cover=lineOfSight(cameraPos(),from)?0.f:.55f;
            if(p.weapon==W_RPG) {
                audio.playAt(SND_EXPLOSION,from,cameraPos(),cameraRight(),.42f,1.65f,cover);
                audio.playAt(SND_AIR_RELEASE,from,cameraPos(),cameraRight(),.55f,1.25f,cover);
            } else if(p.weapon==W_DEAGLE) {
                const float volume=suppressed?.4f:1.f,rate=suppressed?1.22f:1.f;
                audio.playAt(SND_PISTOL,from,cameraPos(),cameraRight(),.4f*volume,.76f*rate,cover);
                audio.playAt(SND_RIFLE,from,cameraPos(),cameraRight(),.12f*volume,.57f*rate,cover);
                audio.playAt(SND_SLIDE,from,cameraPos(),cameraRight(),.068f,.83f,cover);
            } else audio.playAt(sound,from,cameraPos(),cameraRight(),suppressed?.16f:.4f,suppressed?1.22f:pitch,cover);
        }
        if(shot&&!suppressed)hudNoteShot(p.id,true,tmp.pos);
        if(suppressed)tmp.muzzleFlash=0;
        else if(shot)tmp.muzzleFlash=.075f;
        else tmp.muzzleFlash=std::max(0.f,tmp.muzzleFlash-frameTime);
        tmp.operatorPitch=clampf(p.motion.pitch,-1.4f,1.4f);
        const bool wasStriking = (tmp.presentation.flags & WP_MELEE) != 0;
        const bool wasSliding = (tmp.presentation.flags & WP_SLIDE) != 0;
        tmp.presentation=p.presentation;
        if(disguised){
            tmp.presentation.configuration=disguise->weapon;tmp.presentation.armoryConfigured=true;
            tmp.presentation.camo=disguise->weapon.skin;
            tmp.presentation.flags&=WP_SPRINT|WP_CROUCH|WP_SLIDE;
            tmp.presentation.phase=RP_NONE;tmp.presentation.phaseU=tmp.presentation.actionU=0;
            tmp.muzzleFlash=tmp.swingT=0;
        }
        if (infected) {
            const bool striking = p.alive && (tmp.presentation.flags & WP_MELEE) != 0;
            const float progress = tmp.presentation.actionU / 1000.f;
            if (striking && !wasStriking && progress < .56f && !infectionInfected(pvpLocalId()))
                infectionVoiceAttack(p.id, tmp.pos, (tmp.presentation.flags & WP_CLAW_LUNGE) != 0);
            tmp.presentation.flags &= WP_SPRINT | WP_CROUCH | WP_MELEE | WP_CLAW_LUNGE;
            tmp.swingT = striking ? .5f * (1 - infectionClawPose(progress,.57f,role->kind)) : 0;
            if (striking) tmp.animSwMax = .5f;
            tmp.muzzleFlash = 0;
        }
        if(!infected&&!disguised&&!p.local&&!freshActor&&p.alive&&!wasStriking&&(p.presentation.flags&WP_MELEE)&&length2(tmp.pos-player.pos)<30*30) {
            const Vec3 source=tmp.pos+Vec3(0,1.2f,0);
            audio.playAt(p.weapon==W_KATANA?SND_KNIFE:SND_BASH_SWING,source,cameraPos(),cameraRight(),.65f,1.f,
                         lineOfSight(cameraPos(),source)?0.f:.55f);
        }
        if(tmp.raceSeat>=0){
            // A stale on-foot launch must never add another rotation to a seat.
            tmp.launch={};tmp.presentation.flags&=~WP_LAUNCHED;
        }else{   // The owner publishes WP_LAUNCHED, observers play the same on-foot tumble.
            const bool fly=(p.presentation.flags&WP_LAUNCHED)!=0&&p.alive;
            if(fly&&!tmp.launch.active)rpg::launchBegin(tmp.launch,Vec3(0,10,0),Vec3(0,1,0),(unsigned)p.id*7919u+(unsigned)tmp.launch.seq,rpg::config());
            if(skyfallOn())rpg::launchUpright(tmp.launch);
            else if(!fly&&tmp.launch.active)rpg::launchLand(tmp.launch,8,rpg::config());
            rpg::launchStep(tmp.launch,frameTime,!tmp.launch.active);
        }
        if(launcher){tmp.presentation.flags&=(WP_AIM|WP_CROUCH);tmp.presentation.phase=RP_NONE;tmp.presentation.actionU=0;tmp.muzzleFlash=0;}
        if(tmp.gunshipOperator){tmp.presentation.flags=WP_CROUCH;tmp.presentation.phase=RP_NONE;tmp.presentation.actionU=0;tmp.operatorPitch=0;tmp.muzzleFlash=0;}
        tmp.animThrowT=(tmp.presentation.flags&WP_THROW)?.95f*(1-tmp.presentation.actionU/1000.f):0;
        tmp.seed = (float)(p.id % 10) + 0.37f;
        tmp.passive = true;
        if(p.hasLoco&&!p.local) {   // the owner's movement state; footfalls stay on the owner's gait phase
            if(!tmp.body.driven||tmp.body.seq!=p.moveSeq){locoApplySnapshot(tmp.body.loco,p.loco);tmp.body.seq=p.moveSeq;tmp.body.driven=true;}
            locoAdvance(tmp.body.loco,frameTime);
        } else tmp.body.driven=false;
        enemyAnimUpdate(tmp, frameTime, gameTime);          // phase follows the distance the (interpolated) remote player travelled
        tmp.poseStamp=gameTime;                             // hit tests use this body while it is current
        if(tmp.raceSeat<0&&tmp.body.init&&length2(tmp.pos-cameraPos())<35*35)
            bodyGroundFeet(tmp.body,tmp.pos,tmp.yaw,[&](float x,float z){return groundHeightAt(x,z,.1f,tmp.pos.y,.45f);},frameTime);
        if(mountedDshk){tmp.animCrouch=1;tmp.presentation.flags=WP_CROUCH;tmp.muzzleFlash=0;tmp.operatorPitch=mountedGun->second.pitch;}
        const bool huntingListener = infectionOn() && p.alive && !infected && infectionInfected(pvpLocalId());
        const bool sliding = (p.presentation.flags & WP_SLIDE) != 0;
        const bool wet = huntingListener && sliding && (trav.waterAt(tmp.pos) || (mapIndex == MAP_NIGHT &&
            (length2(tmp.pos-Vec3(-4,0,-8)) < 1.6f*1.6f || length2(tmp.pos-Vec3(28,0,12)) < 2.f*2.f ||
             length2(tmp.pos-Vec3(-20,0,6)) < 2.2f*2.2f)));
        const bool rails = huntingListener && mapIndex == MAP_NIGHT && tmp.pos.y < .8f && tmp.pos.z < 17.f &&
            tmp.pos.x >= 7 && tmp.pos.x <= 24 && std::fabs(std::remainder(tmp.pos.x-8.f,5.f)) < 1.18f;
        if (huntingListener && sliding && !wasSliding && length2(tmp.pos-player.pos)<29.f*29.f) {
            const Vec3 source = tmp.pos + Vec3(0,.18f,0);
            const float cover = lineOfSight(cameraPos(),source) ? 0.f : .52f;
            audio.playAt(wet ? SND_EX_TOXIC_SPLASH : SND_BODY_SLIDE,source,cameraPos(),cameraRight(),wet ? .84f : .53f,.91f,cover);
        }
        const bool friendly=net.coop()||(!net.ffa()&&p.team==net.myTeam()&&!(deathRaceOn()&&race.carCount==3));
        const float sideGain=phantom?1.f:(friendly?.5f:1.f)*stepPerk; // a phantom walks as loudly as the horde
        if(tmp.raceSeat<0&&!p.local&&!infected)operatorMoveSounds(tmp,sideGain,!huntingListener);   // the infection hunter has its own slide cue above
        if(tmp.raceSeat>=0)tmp.animStepsHeard=tmp.animSteps; // moving seats do not make running footsteps
        if (tmp.animSteps != tmp.animStepsHeard) {          // remote footsteps (same sound as enemies, nearby only)
            tmp.animStepsHeard = tmp.animSteps;
            float surfaceGain;
            const SoundId footSound = (SoundId)infectionStepSound(tmp.pos,surfaceGain);
            const bool crouched=(p.presentation.flags&WP_CROUCH)!=0,sprint=(p.presentation.flags&WP_SPRINT)!=0;
            const bool metal=rails || footSound==SND_STEP_METAL;
            const float quiet = huntingListener && pvpm.infection.event == INFECTION_QUIET_STEPS ? .48f : 1.f;
            const float mask=infectionArenaMask(tmp.pos);
            const float listening=huntingListener&&infectionListening()?1.65f:1.f;
            const float range = (huntingListener ? (crouched ? 6.f : sprint ? (metal ? 34.f : 25.f) : 13.f)*quiet : 28.f)*
                surfaceGain*std::sqrt(mask)*listening;
            if (p.alive && (!huntingListener || !sliding) && length2(tmp.pos - player.pos) < range*range) {
                const Vec3 foot=tmp.pos+Vec3(0,.08f,0);
                const float gain=huntingListener ? (crouched ? .07f : sprint ? (metal ? .85f : .61f) : .19f) :
                    (crouched ? .13f : tmp.body.driven&&tmp.body.loco.state==Loco::TacSprint ? .90f : sprint ? .75f : .45f)*sideGain;
                const float cover=lineOfSight(cameraPos(),tmp.pos+Vec3(0,1.2f,0))?0.f:.7f;
                audio.playAt(rails ? SND_STEP_METAL : footSound,foot,cameraPos(),cameraRight(),gain*quiet*surfaceGain*mask*listening,
                    (.94f+.10f*hashf((unsigned)(tmp.animSteps*17+p.id)))*(tmp.scale<.8f?1.45f:1.f),cover);
                if(tmp.scale<.8f&&pvpEvolutionOn())evoFunSound(EVS_SQUEAK,.35f,&tmp.pos);
            }
        }
        if(gameMode==MODE_EXTRACTION&&p.id>0&&p.id<32) {
            auto& life=exLife.slots[p.id];if(!life.present)continue;
            tmp.rescuePose=life.status==XL_DOWN||life.status==XL_ELIMINATED?smoothstepf(0,1.15f,life.age):smoothstepf(0,1.1f,life.recovery);
            if(tmp.rescuePose>0){tmp.pos=life.pos;tmp.yaw=p.rYaw+std::atan2(std::sin(life.yaw-p.rYaw),std::cos(life.yaw-p.rYaw))*tmp.rescuePose;tmp.deathKind=0;tmp.deathTilt=life.tilt;tmp.deathLift=life.lift;}
            bool helping=false;Vec3 target;
            for(auto& other:exLife.slots)if(other.present&&other.status==XL_DOWN&&other.reviver==p.id){helping=true;target=other.pos;}
            tmp.rescueHelp=lerpf(tmp.rescueHelp,helping?1.f:0.f,1-std::exp(-frameTime*7));
            if(helping){tmp.atkAim=target+Vec3(0,.35f,0);Vec3 d=target-tmp.pos;float yaw=std::atan2(-d.x,-d.z);tmp.yaw+=std::atan2(std::sin(yaw-tmp.yaw),std::cos(yaw-tmp.yaw))*tmp.rescueHelp;}
            tmp.animCrouch=std::max(tmp.animCrouch,tmp.rescueHelp);tmp.animAim*=1-tmp.rescueHelp;
        }
        if(huntOn()) {
            const auto* helper=hunt.find(p.id);const auto* target=helper?hunt.find(helper->holdTarget):nullptr;
            const bool helping=helper&&target&&helper->status==HUNT_ALIVE&&target->status==HUNT_DOWNED;
            tmp.rescueHelp=lerpf(tmp.rescueHelp,helping?1.f:0.f,1-std::exp(-frameTime*7));
            const float down=helper&&helper->status==HUNT_DOWNED?1.f:0.f;
            tmp.rescuePose=lerpf(tmp.rescuePose,down*.75f,1-std::exp(-frameTime*7));
            if(helping){tmp.atkAim=target->pos+Vec3(0,.35f,0);Vec3 d=target->pos-tmp.pos;float yaw=std::atan2(-d.x,-d.z);tmp.yaw+=std::atan2(std::sin(yaw-tmp.yaw),std::cos(yaw-tmp.yaw))*tmp.rescueHelp;}
            tmp.animCrouch=std::max(tmp.animCrouch,std::max(down,tmp.rescueHelp));tmp.animAim*=1-tmp.rescueHelp;
        }
        // Animation, footsteps, remote shots and rescue state above must advance
        // for offscreen peers too. Only their draw submissions may be skipped.
        if(infected&&role->kind==INFECTION_KNIGHTMARE&&std::getenv("MW4_INFECTION_FORMS")&&frameNo==shotFrame-1)
            logLine("[infection-render] knight range=%.2f glow=%.3f visible=%d los=%d camera=%.1f %.1f %.1f actor=%.1f %.1f %.1f",length(tmp.pos+Vec3(0,1.65f,0)-cameraPos()),infectionKnightmareGlow(length(tmp.pos+Vec3(0,1.65f,0)-cameraPos())),actorView.visible(tmp),lineOfSight(cameraPos(),tmp.pos+Vec3(0,1.75f,0)),cameraPos().x,cameraPos().y,cameraPos().z,tmp.pos.x,tmp.pos.y,tmp.pos.z);
        if(!actorView.visible(tmp))continue;
        const bool knight=infected&&role->kind==INFECTION_KNIGHTMARE;
        if(infectionOn()&&length2(tmp.pos-cameraPos())>std::pow(knight?std::max(54.f,infectionDrawDistance()+4):infectionDrawDistance()+4,2))continue;
        if(infected){
            if (tmp.creature<0) tmp.creature=XC_HUNTER;
            tmp.scale = .92f;
            tmp.animReach = smoothstepf(.08f,2.5f,tmp.animSpd);
            const auto& form=infectionClassDef(role->kind);
            const bool striking=p.alive&&(p.presentation.flags&WP_MELEE);
            tmp.knightmareForm=role->kind==INFECTION_KNIGHTMARE;
            tmp.knightmareGlow=infectionKnightmareGlow(length(tmp.pos+Vec3(0,1.65f,0)-cameraPos()));
            tmp.knightmareDistant=knight&&length(tmp.pos-cameraPos())>infectionDrawDistance();
            if(tmp.knightmareDistant&&(dot(cameraPos()-tmp.pos,Vec3(-std::sin(tmp.yaw),0,-std::cos(tmp.yaw)))<=0||!lineOfSight(cameraPos(),tmp.pos+Vec3(0,1.75f,0))))tmp.knightmareGlow=0;
            tmp.teleportForm=role->kind==INFECTION_TELEPORTER;
            tmp.flightForm=role->kind==INFECTION_HARPY;
            tmp.screamForm=role->kind==INFECTION_SCREAMER;
            tmp.mindForm=role->kind==INFECTION_MIND_CONTROLLER;
            tmp.mindAge=pvpm.t-role->mind.at;tmp.mindRemaining=role->mind.until-pvpm.t;
            tmp.swapperForm=role->kind==INFECTION_SWAPPER;
            tmp.leashForm=role->kind==INFECTION_LEASH;
            tmp.castAge=-10;tmp.castHold=false;
            if(tmp.swapperForm){tmp.scale=1;const auto& s=role->swap;if(s.until>pvpm.t)tmp.castAge=pvpm.t-s.at;}
            if(tmp.leashForm){
                const auto& l=role->leash;
                if(l.life==infectionActor->life&&l.phase!=ILP_NONE){
                    // The chain is bolted to the world or to two humans: the Leash's own hands are free.
                    tmp.castAge=pvpm.t-l.at; // l.at stays at the start of the wind-up through flight and hold
                }
            }
            tmp.stalkerForm=role->kind==INFECTION_STALKER;
            if(tmp.stalkerForm){
                const auto& s=role->stalker;tmp.scale=1;tmp.stalkerNormal=s.normal;tmp.stalkerPhase=s.phase;
                tmp.stalkerAge=s.phase==IS_RECOVERY?clampf(1-(s.until-pvpm.t)/(s.hit?.28f:.7f),0,1):std::max(0.f,pvpm.t-s.at);
                // A killed ceiling crawler falls to the real floor; its corpse
                // must not remain suspended at its last live network position.
                if(!p.alive){
                    const float floor=groundHeightAt(tmp.pos.x,tmp.pos.z,.36f,tmp.pos.y,.1f);
                    tmp.pos.y=std::max(floor,tmp.pos.y-10.f*tmp.deathTime*tmp.deathTime);
                }
            }

            tmp.flightPose+=(((tmp.flightForm&&p.alive&&(p.presentation.flags&WP_HARPY_AIR))||(tmp.knightmareForm&&infectionGrappleActive(p.id))?1.f:0.f)-tmp.flightPose)*(1-std::exp(-12.f*frameTime));
            tmp.windowPose+=(float(tmp.knightmareForm&&infectionGrappleTucked(p.id))-tmp.windowPose)*(1-std::exp(-(role->grapple.frame?60.f:16.f)*frameTime));
            const float spitAge=pvpm.t-role->spitAt;
            const float screamAge=pvpm.t-role->screamAt;
            const bool spit=p.alive&&spitAge>=0&&spitAge<INFECTION_SPIT_WINDUP+.65f;
            const bool scream=p.alive&&!tmp.flightForm&&tmp.screamForm&&screamAge>=0&&screamAge<1.25f;
            const float progress=spit?(spitAge<INFECTION_SPIT_WINDUP?.6f*spitAge/INFECTION_SPIT_WINDUP:.6f+(spitAge-INFECTION_SPIT_WINDUP)/.65f*.4f):
                scream?(screamAge<.35f?.6f*screamAge/.35f:.6f+(screamAge-.35f)/.9f*.4f):p.presentation.actionU/1000.f;
            const float contact=spit||scream?.6f:form.windup/form.duration;
            tmp.atkKind=scream?4:spit?3:striking?1:0;tmp.tele=(striking||spit||scream)&&progress<contact?progress/contact:0;
            tmp.atkT=tmp.tele>0?.1f:0;tmp.exRecover=(striking||spit||scream)&&progress>=contact?(1-progress)/std::max(.01f,1-contact)*.65f:0;tmp.exRecoverMax=.65f;
            if (striking && (tmp.presentation.flags & WP_CLAW_LUNGE))
                tmp.animReach=std::max(tmp.animReach,smoothstepf(.3f,.62f,progress));
            sceneShader.set1f("uHeat",p.alive?1.f:0.f);
            if(tmp.flightForm||tmp.knightmareForm||tmp.teleportForm||tmp.stalkerForm||tmp.mindForm||tmp.shifterForm||tmp.swapperForm||tmp.leashForm){
                infectionAnimateRemoteBody(tmp,frameTime);
            }else extractionAnimate(tmp,frameTime);
            if(demo){extern void infectionPreviewPose(Enemy&);infectionPreviewPose(tmp);}
            if(extractionDrawImported(tmp,gameTime,sceneShader,false))continue;
        }
        EnemyLook look = enemyLookFor(0, tmp.seed);
        if(worldWarOn())worldWarLook(look,p.team);else applySkinLook(look, shownSkin);
        if(pvpEvolutionOn())evoFunLook(p.id,look);        // Same operator materials for a copied survivor.
        // Keep operator identity; team labels and name markers identify friendlies.
        if(huntOn()){const auto* hp=hunt.find(p.id);if(hp&&hp->status==HUNT_DOWNED){tmp.presentation.flags=WP_CROUCH;tmp.animCrouch=1;}}
        sceneShader.set1f("uHeat",huntOn()&&thermalActive()?huntHeat(p.id,tmp.pos):tmp.alive?1.f:0.f);
        int lastSlot=-1,lastSurface=-1;
        GLuint lastTexture=0;
        bool lastWhite=false;
        drawEnemyParts(tmp, [&](const Mat4& m, int id) {
            if(launcher&&id>=WORLD_WEAPON_ID+6*WORLD_WEAPON_STRIDE&&id<WORLD_WEAPON_ID+7*WORLD_WEAPON_STRIDE) {
                if(id==WORLD_WEAPON_ID+6*WORLD_WEAPON_STRIDE)antiAirDrawHeld(m,p.id);
                lastSlot=-1;
                return;
            }
            WeaponPresentation stowed;
            const bool onBack=tmp.stowedWeapon>=0&&id>=WORLD_WEAPON_ID&&(id-WORLD_WEAPON_ID)/WORLD_WEAPON_STRIDE==tmp.stowedWeapon;
            if(onBack){stowed.configuration=tmp.stowedBuild;stowed.armoryConfigured=true;stowed.camo=tmp.stowedBuild.skin;}
            if(drawHeldWeaponPart(m,id,onBack?stowed:tmp.presentation,shownAttach)){
                if(disguised&&!onBack&&id==WORLD_WEAPON_ID+shownWeapon*WORLD_WEAPON_STRIDE)infectionShapeVeins(sceneShader,m,shownWeapon);
                lastSlot=-1;return;
            }
            sceneShader.setMat4("uModel", m);
            if (id == ENEMY_FLASH_ID) {
                sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uOperatorSurface",0);
                sceneShader.set3f("uBaseColor", Vec3(4.0f, 2.8f, 1.2f));
                sphereMesh.draw();
                lastSlot=-1;
                return;
            }
            int slot = enemyMeshSlot(id);
            GLuint headTex = operatorHeadTextureForMesh(id);
            bool cloth = slot==SL_UNI || slot==SL_UNI2 || slot==SL_VEST || slot==SL_HELM;
            GLuint surfaceTex = headTex ? headTex : (cloth && !worldWarOn() ? texCamo.id : 0);
            const bool signature=id>=SIGNATURE_WORLD_ID&&id<SIGNATURE_WORLD_ID+SIGNATURE_COUNT*3;
            const int surfaceKind=signature?0:headTex&&slot==SL_HELM?3:slot==SL_ACCENT?0:slot==SL_SKIN?1:2;
            const bool white=headTex||signature;
            if(slot!=lastSlot||surfaceTex!=lastTexture||surfaceKind!=lastSurface||white!=lastWhite) {
                lastSlot=slot;lastTexture=surfaceTex;lastSurface=surfaceKind;lastWhite=white;
                sceneShader.set1i("uUseTex",surfaceTex ? 1 : 0);
                if(surfaceTex) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,surfaceTex); }
                sceneShader.set1i("uUseNormal",cloth && matMaps[MAT_SAND].normal.id ? 1 : 0);
                if(cloth) { glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D,matMaps[MAT_SAND].normal.id); }
                sceneShader.set1i("uOperatorSurface",surfaceKind);
                EnemySurface surface = enemySurfaceForSlot(slot);
                sceneShader.set1f("uRoughness", surface.roughness);
                sceneShader.set1f("uSpecular", surface.specular);
                sceneShader.set3f("uBaseColor",white?Vec3(1,1,1):look.col[slot]);
            }
            enemyDrawMesh(id);
        });
    }
    sceneShader.set1i("uOperatorSurface", 0);
    sceneShader.set1i("uUseTex", 0);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set1f("uHeat",0);
}
