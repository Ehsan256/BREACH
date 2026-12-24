#include "game.h"
#include <cstring>
#include "hud_layout.h"
#include "mapdef.h"
#include "extraction_assets.h"
#include "infection_shifter_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

// Any gun of the class except explosives.
static bool survivorGun(int weapon) {
    return armory::loadoutGun(weapon) && !armory::explosive(weapon);
}
static bool pistol(int weapon) {
    const auto* meta = armory::weaponMeta(weapon);
    return meta && meta->category == armory::PISTOL;
}
int Game::infectionSidearm() const {
    for (int weapon : infectionGuns) if (pistol(weapon)) return weapon;
    return infectionGuns[1];
}
int Game::infectionSpareAmmo() const {
    int mask = 0;
    for (int weapon : infectionGuns)
        if (weapons[weapon].reserve >= weaponMagSize(weapons[weapon], weapon)) mask |= pistol(weapon) ? 2 : 1;
    return mask;
}

void Game::infectionBuildMaterials() {
    constexpr int size = 128;
    std::vector<unsigned char> pixels(size * size * 4);
    auto noise = [](int x, int y, int cell, unsigned salt) {
        const float u = smoothstepf(0, 1, float(x % cell) / cell);
        const float v = smoothstepf(0, 1, float(y % cell) / cell);
        const int count = size / cell;
        auto sample = [&](int dx, int dy) {
            return hashf(salt + unsigned(((x/cell+dx)%count) + ((y/cell+dy)%count)*count));
        };
        return lerpf(lerpf(sample(0,0), sample(1,0), u), lerpf(sample(0,1), sample(1,1), u), v);
    };
    for (bool skin : {true,false}) {
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
            const float mottling = noise(x,y,16,71)*.6f + noise(x,y,8,107)*.25f + noise(x,y,4,153)*.15f;
            const float stain = smoothstepf(.47f,.77f,mottling);
            const float grain = hashf(unsigned(y*size+x)+211)-.5f;
            const float thread = ((x%4 == 0) != (y%4 == 0)) ? .11f : 0.f;
            const Vec3 tint = skin ? lerp(Vec3(.94f,.95f,.91f),Vec3(.42f,.24f,.35f),stain) + Vec3(grain*.13f) :
                lerp(Vec3(.93f,.92f,.89f),Vec3(.34f,.24f,.22f),stain) + Vec3(grain*.16f + thread);
            const int index = (y*size+x)*4;
            pixels[index] = (unsigned char)(255*clampf(tint.x,0,1));
            pixels[index+1] = (unsigned char)(255*clampf(tint.y,0,1));
            pixels[index+2] = (unsigned char)(255*clampf(tint.z,0,1));
            pixels[index+3] = 255;
        }
        (skin ? infectionSkinTex : infectionClothTex) = makeTexBytes(size, pixels);
    }
}

bool Game::infectionInfected(int id) const {
    const auto* playerState = infectionOn() ? pvpm.find(id) : nullptr;
    return playerState && playerState->team == INFECTION_INFECTED;
}

float Game::worldBlackoutBlend() const {
    return infectionOn() ? infectionLightingForLocal().darkness : rocketRiotBlackoutBlend();
}

InfectionLighting Game::infectionLightingForLocal() const {
    if(infectionMindVision())return {.4f,infectionMindSight(),.001f,.18f};
    if(infectionNightVisionActive())return {.78f,20.f,.11f,.18f};
    // Room lighting is local, never a global exposure boost for campers.
    const bool infected=infectionInfected(pvpLocalId()),cut=pvpm.infection.powers.blackoutUntil>pvpm.t;
    if(nightCityOn())return {1.f,infected?38.f:cut?11.f:25.f,.038f,cut?.15f:.6f};
    auto light=infectionLighting(infected, pvpm.infection.event == INFECTION_BLACKOUT||cut);
    if(cut&&!infected)light.sight*=.6f;
    return light;
}

float Game::infectionSight() const {
    return infectionLightingForLocal().sight;
}

float Game::infectionFlashlightIntensity() const {
    const auto* local = pvpm.find(pvpLocalId());
    return local && local->alive && !pvpm.over && !infectionInfected(local->id) && player.health > 0 ? flashLevel * 1.12f : 0;
}

float Game::infectionFlashlightTarget(float dt) {
    const int me = pvpLocalId();
    const auto* local = pvpm.find(me);
    if (!local || !local->alive || local->team == INFECTION_INFECTED || pvpm.over) return 0;
    if (pvpm.infection.phase != INFECTION_ACTIVE) return flashOn ? 1.f : 0.f;
    if (pvpm.infectionBoosted(me)) { infectionFlashlight.outage = 0; return flashOn ? 1.f : 0.f; } // nothing puts out the last survivor's light
    if (pvpm.infection.powers.blackoutUntil > pvpm.t) return 0; // the horde cut the power

    const auto& round = pvpm.infection;
    if (round.breakerSite >= 0 && round.breakerUntil > pvpm.t) {
        const Vec3 panel = infectionBreakerPos(round.breakerSite);
        if (length2(panel-player.pos) < 25 && lineOfSight(cameraPos(),panel)) {
            infectionFlashlight.outage = 0;
            infectionFlashlight.used = std::max(0.f,infectionFlashlight.used-dt*2);
            return flashOn ? 1.f : 0.f;
        }
    }

    const auto cycle = infectionFlashlight.cycle;
    const unsigned seed = unsigned(pvpm.epoch)*31u + unsigned(me)*101u;
    const float target = infectionFlashlight.advance(flashOn, dt, seed, infectionCampLights(me) ? INFECTION_CAMP_DRAIN : 1.f);
    if (infectionFlashlight.cycle != cycle) audio.play(SND_ENERGY, .16f, .14f, .7f);
    return target;
}

void Game::infectionPlaceSupplies() {
    if(hwnd)extractionPrepareInfectionAssets();
    int count;
    const auto* routes = infectionRoutes(mapIndex, count);
    mapPickups.clear();
    pickups.clear();
    infectionCacheReady.fill(0);
    infectionRestockEvent = 0;
    for (int i = 0; i < count; ++i) {
        const auto& route = routes[i];
        if (circleBlocked(route.pickup.x, route.pickup.z, route.pickup.y, .35f, 1.8f, 0)) {
            logLine("infection: blocked route supply at %s", route.name);
            continue;
        }
        mapPickups.push_back({route.pickup, route.pickupType});
        if (net.isHost()) {
            spawnPickup(route.pickup, route.pickupType);
            pickups.back().life = 900;
            pickups.back().infectionCacheSite = (int)mapPickups.size()-1;
        }
    }
}

void Game::infectionDrawLighting() {
    if (!infectionOn() || pvpm.over) return;
    const Vec3 eye = cameraPos();
    const bool infected = infectionInfected(pvpLocalId());
    const float sight = infectionSight();
    int count;
    const auto* routes = infectionRoutes(mapIndex, count);
    sceneShader.set1i("uUseTex", 0);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set1f("uEmissive", 1);
    const auto& round = pvpm.infection;
    for (const auto& p : pvpm.pl) for(int i=0;i<p.infection.flaresUsed;++i) {
        const auto& flare=p.infection.flares[i];const float remaining=flare.ends()-pvpm.t;
        const Vec3 position=flare.position(pvpm.t);
        if(remaining<=0 || length2(position-eye)>sight*sight)continue;
        sceneShader.set3f("uBaseColor",Vec3(3.4f,.96f,.24f)*INFECTION_FLARE_LIGHT_SCALE*clampf(remaining,0,1));
        sceneShader.setMat4("uModel",Mat4::translation(position)*Mat4::rotationZ(pvpm.t<flare.born+flare.flight?pvpm.t*12:1.2f)*Mat4::scaling({.065f,.25f,.065f}));
        cubeMesh.draw();
        sceneShader.setMat4("uModel",Mat4::translation(position+Vec3(0,.16f,0))*Mat4::scaling({.11f,.17f,.11f}));sphereMesh.draw();
    }
    for (int i = 0; i < count; ++i) {
        if (nightCityOn() || length2(routes[i].light-eye) > sight*sight) continue;
        const bool powered = round.breakerSite == i && pvpm.t < round.breakerUntil;
        const float flicker = !infected && !powered ? infectionEmergencyLamp(pvpm.t,i) : 1.f;
        sceneShader.set3f("uBaseColor", powered ? Vec3(3.4f,2.7f,1.44f) :
            infected ? (round.event == INFECTION_BLACKOUT ? Vec3(.68f,.27f,.055f) : Vec3(1.55f,.86f,.21f)) :
            (round.event == INFECTION_BLACKOUT ? Vec3(.22f,.10f,.025f) : Vec3(.56f,.32f,.075f))*flicker);
        sceneShader.setMat4("uModel", Mat4::translation(routes[i].light) * Mat4::scaling({.32f,.09f,.25f}));
        cubeMesh.draw();
    }
    for (int i = 0; i < std::min(2,count); ++i) {
        const Vec3 panel = infectionBreakerPos(i);
        if (length2(panel-eye)>sight*sight) continue;
        const bool powered = round.breakerSite == i && pvpm.t < round.breakerUntil;
        const float close = powered ? smoothstepf(0,.18f,pvpm.t-(round.breakerUntil-infectionConfig().breakerDuration)) : 0;
        sceneShader.set3f("uBaseColor",infected ? Vec3(.12f,.18f,.17f) : Vec3(.035f,.048f,.045f));
        sceneShader.setMat4("uModel",Mat4::translation(panel-Vec3(0,.46f,0))*Mat4::scaling({.075f,.76f,.08f}));
        cubeMesh.draw();
        sceneShader.setMat4("uModel",Mat4::translation(panel)*Mat4::scaling({.34f,.43f,.22f}));
        cubeMesh.draw();
        const Mat4 door = Mat4::translation(panel+Vec3(-.17f,0,.12f))*Mat4::rotationY(-1.05f*(1-close));
        sceneShader.set3f("uBaseColor",infected ? Vec3(.23f,.31f,.29f) : Vec3(.063f,.086f,.081f));
        sceneShader.setMat4("uModel",door*Mat4::translation({.17f,0,0})*Mat4::scaling({.34f,.43f,.025f}));
        cubeMesh.draw();
        sceneShader.set3f("uBaseColor",powered ? Vec3(.33f,1.3f,.54f) : Vec3(.9f,.32f,.10f));
        sceneShader.setMat4("uModel",door*Mat4::translation({.17f,.12f,.02f})*Mat4::scaling({.20f,.035f,.025f}));
        cubeMesh.draw();
    }
    if (infected) {
        const auto& config = infectionConfig();
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDepthMask(GL_FALSE);
        std::vector<NetPlayer> beams;
        infectionHeartActors(beams); // a decoy carries its thrower's light
        const size_t fakes = beams.size();
        for (const auto& peer : net.players()) if (!peer.local && peer.alive && (peer.presentation.flags & WP_FLASHLIGHT)) beams.push_back(peer);
        for (size_t i = 0; i < beams.size(); ++i) {
            const auto& peer = beams[i];
            if (!(peer.presentation.flags & WP_FLASHLIGHT)) continue;
            const auto* role = pvpm.find(i < fakes ? peer.id - INFECTION_HEART_ID : peer.id);
            if (i >= fakes) if (!role || !role->connected || !role->alive || role->team != INFECTION_SURVIVOR) continue;
            const Mat4 aim = Mat4::rotationY(peer.rYaw) *
                Mat4::rotationX(peer.motion.pitch-std::atan(config.flashlightDownTilt));
            const Vec3 forward = aim.transformPoint({0,0,-1});
            const bool crouched = (peer.presentation.flags & WP_CROUCH) != 0;
            const Vec3 lens = Vec3(peer.rx,peer.ry+(crouched ? .96f : 1.44f),peer.rz) + aim.transformPoint({.16f,-.06f,-.28f});
            const float distance = length(lens-eye);
            if (distance > config.flashlightVisibility) continue;
            float hitDistance = 0;
            Vec3 normal;
            const float range=config.flashlightRange;
            const bool hit = rayBallistic(lens, forward, range, hitDistance, normal);
            const float ray = hit ? std::max(0.f, hitDistance-.08f) : range;
            const float fade = 1-smoothstepf(config.flashlightVisibility*.68f, config.flashlightVisibility, distance);
            if (ray > .35f) {
                sceneShader.set3f("uBaseColor", Vec3(.16f,.18f,.18f)*fade);
                sceneShader.setMat4("uModel", Mat4::translation(lens+forward*(ray*.47f)) * aim * Mat4::scaling({.19f,.19f,ray*.91f}));
                sphereMesh.draw();
            }
            sceneShader.set3f("uBaseColor", Vec3(.74f,.78f,.69f)*fade);
            sceneShader.setMat4("uModel", Mat4::translation(lens) * Mat4::scaling({.11f,.11f,.11f}));
            sphereMesh.draw();
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    infectionWorldDraw();
    infectionPowersDraw();
    infectionExtrasDraw();
    sceneShader.set1f("uEmissive", 0);
    sceneShader.setMat4("uModel", Mat4());
}

bool Game::infectionCanFight() const {
    const auto* local = pvpm.find(pvpLocalId());
    return pvpm.infection.phase == INFECTION_ACTIVE && !pvpm.over && local && local->alive && local->life == pvpAppliedLife && !infectionMindControlled(local->id) && !pvpm.infectionStunned(local->id);
}

bool Game::infectionWeaponAllowed(int weapon) const {
    if(infectionShapeHuman(pvpLocalId()))return weapon==pvpm.find(pvpLocalId())->infection.shape.weapon.weapon;
    if (infectionInfected(pvpLocalId())) return weapon == W_M4;
    return std::find(infectionGuns.begin(), infectionGuns.end(), weapon) != infectionGuns.end();
}

void Game::infectionSpawnLoadout() {
    infectionShapeRestoreWeapon();infectionShapeControl={};
    const bool infected = infectionInfected(pvpLocalId());
    // Turning infected clears the held weapons: a cured player gets their own guns back.
    if (infectionKitEpoch != pvpm.epoch || (!infected && (!infectionKitInfected || prt.spawnApplied))) {
        armory::Loadout kit;                    // without a class: the held guns, then the default ones
        if (prt.spawnApplied) kit = liveLoadout;
        else { armory::equipGun(kit, 0, weapons[curWeapon].configuration); armory::equipGun(kit, 1, weapons[lastWeapon].configuration); }
        for (int g = 0; g < armory::GUN_SLOTS; ++g) {
            int gun = kit.build[g].weapon;
            if (!survivorGun(gun) || armory::gunSlot(kit, gun) < g) gun = armory::spareGun(kit, g, survivorGun);
            kit.build[g].weapon = infectionGuns[g] = gun;
        }
    }
    infectionKitEpoch = pvpm.epoch;
    infectionKitInfected = infected;
    curWeapon = infected ? W_M4 : infectionGuns[0];
    lastWeapon = infected ? W_M4 : infectionGuns[1];
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        auto& w = weapons[i];
        const bool issued = !infected && infectionWeaponAllowed(i);
        w.mag = issued ? weaponMagSize(w, i) : 0;
        w.reserve = 0;
        w.cooldown = w.switchTimer = 0;
    }
    if (!infected) infectionGiveAmmo(infectionConfig().primaryReserves,infectionConfig().secondaryReserves);
    grenades = flashGren = smokeGren = knives = 0;
    aiming = adsLatch = false;
    adsT = scopeFade = vmFlash = 0;
    wpnMenuOpen = gadgetPickOpen = false;
    meleeTimer = throwTimer = infectionAttackAt = 0;
    infectionLunge=false;
    infectionAttackCharge=infectionEHold=0;
    infectionTransfer={};
    if (infected) { flashOn = false; flashLevel = 0; }
    actQueue = ActionQueue();
    vm.poseValid = false;
    if (const auto* local = pvpm.find(pvpLocalId()); local && local->alive)
        player.health = net.isHost() ? local->health : pvpm.infectionHealth(local->id);
}

void Game::infectionGiveAmmo(int primaryMags, int secondaryMags) {
    if (infectionInfected(pvpLocalId())) return;
    for (const int weapon : infectionGuns) {
        auto& state = weapons[weapon];
        const int mag = weaponMagSize(state,weapon);
        const int mags = pistol(weapon) ? secondaryMags : primaryMags;
        const int capacity = std::max(weaponMaxReserve(state,weapon),mag*7);
        state.reserve = std::min(capacity,state.reserve + mags*mag);
    }
}

bool Game::infectionSupplyPosition(int index, Vec3& pos) const {
    if (index < 0 || !pvpm.rules) return false;
    if (!mapPickups.empty()) {
        if (index >= (int)mapPickups.size()) return false;
        pos = mapPickups[index].pos;
        return true;
    }
    const auto& sites = pvpm.rules->ffa.empty() ? pvpm.rules->fallback : pvpm.rules->ffa;
    if (index >= (int)sites.size()) return false;
    pos = sites[index].pos;
    return true;
}

void Game::infectionSupplyUpdate() {
    auto& round = pvpm.infection;
    if (round.event != INFECTION_SUPPLY_DROP) { round.supplySite = -1; return; }
    if (infectionSupplyEvent == round.eventSerial) return;
    infectionSupplyEvent = round.eventSerial;
    const int options = !mapPickups.empty() ? (int)mapPickups.size() :
        (int)(pvpm.rules->ffa.empty() ? pvpm.rules->fallback.size() : pvpm.rules->ffa.size());
    const int start = options ? (int)(rnd01() * options) % options : 0;
    float best = -1e9f;
    Vec3 drop;
    for (int i = 0; i < options; ++i) {
        const int index = (start+i) % options;
        Vec3 position;
        if (!infectionSupplyPosition(index, position) ||
            circleBlocked(position.x, position.z, position.y, .35f, 1.8f, 0) ||
            trav.deepAt(position.x, position.z, position.y)) continue;
        float infected = 40, survivor = 40;
        for (const auto& p : pvpm.pl) if (p.present && p.connected && p.alive) {
            auto& closest = p.team == INFECTION_INFECTED ? infected : survivor;
            closest = std::min(closest,length(p.pos-position));
        }
        const bool occupied = std::any_of(pickups.begin(),pickups.end(),[&](const Pickup& p) {
            return p.life > 0 && length2(p.pos-position) < 4.f;
        });
        const float score = infected - .6f*std::fabs(survivor-11.f) - (occupied ? 8.f : 0.f);
        if (score > best) { best = score; drop = position; round.supplySite = index; }
    }
    if (round.supplySite < 0) { round.event = INFECTION_NO_EVENT; return; }
    spawnPickup(drop,2);
    pickups.back().life = std::max(.1f,round.eventUntil-pvpm.t);
    pickups.back().infectionDrop = true;
}

void Game::infectionDropCollected(int id) {
    if (auto* p = pvpm.find(id)) {
        ++p->infection.supplies;
        pvpm.infectionAward(*p, 25);
    }
    pvpm.infection.supplySite = -1;
    pvpSyncT = 0;
}

void Game::infectionPresentation() {
    const auto& round = pvpm.infection;
    const int me = pvpLocalId();
    const auto* local = pvpm.find(me);
    const Vec3 alarm(.98f, .51f, .39f);
    if (infectionSeenEpoch != pvpm.epoch) {
        infectionSeenEpoch = pvpm.epoch;
        infectionSeenPhase = infectionSeenLast = infectionSeenSurvivors = -1;
        infectionSeenConversion = round.conversion;
        infectionSeenEvent = 0;
        infectionHeardBottles.clear();
        infectionHeardDevices.clear();
        infectionHeardBreakerUntil = 0;
        infectionNextHeartbeat = 0;
        infectionFlashlight = {};
        infectionAmmoSeen = 0;
        infectionEmergencyAmmoAt = 0;
        infectionRespawnsSeen = -1;
        infectionClockPhase = infectionClockCue = -1;
    }
    if (infectionSeenPhase != round.phase) {
        infectionSeenPhase = round.phase;
        if (round.phase == INFECTION_PREPARING) { addFeed("INFECTION STARTING / SCATTER", alarm); audio.play(SND_UI, .6f, 0, .7f); }
        if (round.phase == INFECTION_ACTIVE) {
            infectionOutbreakAudioAt = gameTime + .8f;
            addFeed(round.first == me ? "YOU ARE PATIENT ZERO" : "THE OUTBREAK HAS BEGUN", alarm);
            if (!infectionInfected(me)) addFeed("F / FLASHLIGHT", Vec3(.67f,.76f,.82f));
        }
        if (round.phase == INFECTION_FINISHED && net.isHost()) {
            const float chase = round.lastSurvivorAt < 0 ? -1.f : round.elapsed-round.lastSurvivorAt;
            int count;
            const auto* routes = infectionRoutes(mapIndex,count);
            const auto* finalist = pvpm.find(round.last);
            const int opening = round.firstConversion >= 0 ? infectionNearestRoute(mapIndex,round.firstClawPos) : -1;
            const int ending = finalist != nullptr ? infectionNearestRoute(mapIndex,finalist->pos) : -1;
            auto& results=infectionWinCounts[clampInt(round.playersAtStart,0,8)];
            if (pvpm.winnerTeam>=0 && pvpm.winnerTeam<=1) ++results[pvpm.winnerTeam];
            logLine("infection balance: map=%s players=%d firstClawSeconds=%.1f firstSector=%s lastSurvivorSeconds=%.1f finalSector=%s winner=%s outcome=%d ticketsUsed=%d",
                mapDisplayName(mapIndex), round.playersAtStart, round.firstConversion, opening>=0?routes[opening].name:"none",
                chase,ending>=0?routes[ending].name:"none",
                pvpTeamName(pvpm.winnerTeam,PVP_INFECTION),round.outcome,round.ticketsUsed);
            logLine("infection timeline: map=%s players=%d first=%.1f ended=%.1f outcome=%d sessionSurvivorWins=%d sessionHordeWins=%d",
                mapDisplayName(mapIndex),round.playersAtStart,round.firstConversion,
                round.elapsed,round.outcome,results[0],results[1]);
        }
    }
    if (infectionSeenConversion != round.conversion) {
        infectionSeenConversion = round.conversion;
        const auto* turned = pvpm.find(round.convertedId);
        addFeed(round.convertedId == me ? "YOU HAVE BEEN INFECTED" : (turned ? turned->name : "PLAYER") + std::string(" HAS BEEN INFECTED"), alarm);
        if (round.convertedId == me) player.damageFlash = .6f;
    }
    const int survivors = pvpm.infectionCount(INFECTION_SURVIVOR);
    if (round.phase == INFECTION_ACTIVE && survivors == 2 && infectionSeenSurvivors > 2) addFeed("ONLY TWO SURVIVORS LEFT", alarm);
    infectionSeenSurvivors = survivors;
    if (round.last < 0) infectionSeenLast = -1;
    if (round.last > 0 && infectionSeenLast != round.last) {
        infectionSeenLast = round.last;
        addFeed(round.last == me ? "YOU ARE THE LAST SURVIVOR" : "LAST SURVIVOR!", alarm);
        audio.play(SND_WAVE_START, .45f, 0, .75f);
        if (round.last == me && local && !infectionInfected(me) && round.playersAtStart > 2)
            infectionGiveAmmo(2,2);
    }
    if (infectionSeenEvent != round.eventSerial && round.event != INFECTION_NO_EVENT) {
        infectionSeenEvent = round.eventSerial;
        addFeed(infectionEventName(round.event), alarm);
        if (round.event == INFECTION_BLACKOUT) audio.play(SND_ENERGY, .43f, 0, .52f);
        else audio.play(SND_POWERUP, .4f);
    }
    if (local && local->team == INFECTION_INFECTED && round.phase == INFECTION_ACTIVE) {
        const int left = std::max(0, round.respawnLimit - local->infection.respawnsUsed);
        if (infectionRespawnsSeen != left) {
            if (infectionRespawnsSeen > 0 && left <= 1) {
                addFeed(left == 0 ? "NO RESPAWNS LEFT" : "ONE RESPAWN LEFT",alarm);
                audio.play(SND_UI_CLICK,.35f,0,.62f);
            }
            infectionRespawnsSeen = left;
        }
    }
    infectionPowersPresent();
    infectionFieldAudio();
}

void Game::infectionHud() {
    nightCityHud();
    infectionMindHud();
    infectionShapeHud();
    infectionScreamHud();
    infectionTeleportHud();
    infectionSpitHud();
    infectionGrappleHud();
    infectionStalkerHud();
    infectionGearHud();
    infectionPowersHud();
    infectionExtrasHud();
    const auto& round = pvpm.infection;
    const auto* local = pvpm.find(pvpLocalId());
    const bool infected = infectionInfected(pvpLocalId());
    const auto illusion=infectionShapeIllusion(pvpm,pvpLocalId());
    const float u = hudUi((float)width, (float)height);
    const float x = width * .5f, y = hudLayout((float)width, (float)height)[HE_STATUS].y;
    const Vec4 pale(.80f, .91f, .93f, 1), red(1, .47f, .37f, 1);
    const auto direction = [&](const Vec3& position) {
        const Vec3 delta = position-player.pos;
        const float relative = std::remainder(std::atan2(-delta.x,-delta.z)-player.yaw,2*PI);
        return std::fabs(relative) < .4f ? "AHEAD" : std::fabs(relative) > 2.5f ? "BEHIND" : relative > 0 ? "LEFT" : "RIGHT";
    };
    const int seconds = (int)std::ceil(pvpm.timeLeft);
    char timer[20];
    std::snprintf(timer, sizeof timer, "%02d:%02d", seconds / 60, seconds % 60);
    const char* phase = round.phase == INFECTION_WAITING ? "WAITING FOR 2 PLAYERS" :
        round.phase == INFECTION_PREPARING ? "FIND COVER" : round.last > 0&&!illusion ? "LAST SURVIVOR" : "OUTBREAK";
    ModeHud m;
    m.score.show = true;
    m.score.clock = round.phase == INFECTION_WAITING ? "--:--" : timer;
    m.score.clockColor = seconds <= 30 ? red : pale;
    m.score.caption = phase;
    m.score.left = {"SURVIVORS", std::to_string(pvpm.infectionCount(INFECTION_SURVIVOR)+(illusion?1:0)), pale};
    m.score.right = {"INFECTED", std::to_string(std::max(0,pvpm.infectionCount(INFECTION_INFECTED)-(illusion?1:0))), red};
    std::string status;
    if (round.phase == INFECTION_ACTIVE) {
        // Zombies see their own respawns; Survivors see what the horde has left in total.
        int reserves = 0;
        for (const auto& p : pvpm.pl) if (p.present && p.connected && p.team == INFECTION_INFECTED)
            reserves += std::max(0, round.respawnLimit - p.infection.respawnsUsed);
        if (infected && local) reserves = std::max(0, round.respawnLimit - local->infection.respawnsUsed);
        status = (infected ? "YOUR RESPAWNS " : "RESERVES ")+std::to_string(reserves);
        if (round.breakerSite >= 0 && round.breakerUntil > pvpm.t)
            status += " / PWR "+std::to_string((int)std::ceil(round.breakerUntil-pvpm.t))+"s";
    }
    const int sector = infectionNearestRoute(mapIndex,player.pos);
    if (sector >= 0) {
        int count;
        const auto* routes = infectionRoutes(mapIndex,count);
        status += (status.empty()?"":" / ")+std::string(routes[sector].name);
    }
    if (local) {
        const char* role = round.first == local->id ? "PATIENT ZERO" : infected ? "INFECTED" : round.last == local->id&&!illusion ? "LAST SURVIVOR" : "SURVIVOR";
        std::string action;
        if (infected && local->alive) {
            action = infectionListening()?" / LISTENING":infectionAttackCharge>0?" / HOLD TO LUNGE":
                meleeTimer > 0 && !meleeStruck ? (infectionLunge?" / LUNGE":" / WIND-UP") :
                gameTime < infectionAttackAt ? " / RECOVERING" : " / LMB CLAW";
            if(infectionShapeHuman(local->id))action=" / DISGUISED / ATTACKS DISABLED";
            const float ready = 1-clampf((infectionAttackAt-gameTime)/
                (infectionLunge?infectionLungeCooldown():infectionLocalClass().cooldown),0,1);
            m.objective.progress=ready;
            const auto& device = local->infection;
            const float nextHowl = device.device == INFECTION_DEVICE_HOWL ?
                device.deviceUntil+infectionConfig().howlCooldown-infectionConfig().howlDuration : device.deviceUntil;
            const int cooldown = (int)std::ceil(nextHowl-pvpm.t);
            std::string ability;
            if(device.kind==INFECTION_MIND_CONTROLLER)ability=pvpm.t<device.mind.ready?"MIND CONTROL RECHARGING / "+std::to_string(int(std::ceil(device.mind.ready-pvpm.t)))+"s":keyName(g_set.key[ACT_GRENADE])+" / AIM AND LOCK HUMAN / "+std::to_string(int(INFECTION_MIND_SECONDS))+"s";
            else if(device.kind==INFECTION_SHAPE_SHIFTER)ability=keyName(g_set.key[ACT_GRENADE])+(infectionShapeHuman(pvpLocalId())?" / REVEAL MONSTER / DECOY CANNOT ATTACK":" / COPY LIVING HUMAN / UNLIMITED");
            else if(device.kind==INFECTION_SWAPPER||device.kind==INFECTION_LEASH)ability=infectionCastLabel(*local);
            else if(device.kind==INFECTION_SCREAMER)ability=device.screamUsed>=INFECTION_SCREAM_CHARGES?"SCREAMS SPENT / REFILLS NEXT LIFE":keyName(g_set.key[ACT_GRENADE])+" / SCREAM / "+std::to_string(INFECTION_SCREAM_CHARGES-device.screamUsed)+" LEFT / REVEAL 3s";
            else if(device.kind==INFECTION_KNIGHTMARE)ability=device.grapple.clinging?"WALL CLING / RELEASE "+keyName(g_set.key[ACT_GRENADE])+" TO GRAPPLE":infectionGrappleActive(local->id)?(device.grapple.frame?"FRAME BREACH / AUTOMATIC / 4X SPEED":"SWING / HOLD "+keyName(g_set.key[ACT_GRENADE])+" AT WALL TO CLING"):pvpm.t<device.grapple.ready?"GRAPPLE RECHARGING / "+std::to_string(int(std::ceil(device.grapple.ready-pvpm.t)))+"s":keyName(g_set.key[ACT_GRENADE])+" / GRAPPLE / DOUBLE TAP: FRAME BREACH 80m";
            else if(device.kind==INFECTION_TELEPORTER)ability=device.teleportUsed>=INFECTION_TELEPORT_CHARGES?"TELEPORTS SPENT / REFILLS NEXT LIFE":keyName(g_set.key[ACT_GRENADE])+" / TELEPORT 8.125m / "+std::to_string(INFECTION_TELEPORT_CHARGES-device.teleportUsed)+" LEFT";
            else if(device.kind==INFECTION_HARPY)ability=keyName(g_set.key[ACT_JUMP])+" / SKY LEAP / NO FALL DAMAGE / LMB CLAW 42";
            else if(device.kind==INFECTION_STALKER)ability=keyName(g_set.key[ACT_GRENADE])+" / CEILING ENTRY / LMB POUNCE 65 / CLAW 40";
            else if(device.kind==INFECTION_SPITTER)ability=pvpm.t<device.nextSpit?"POISON READY IN "+std::to_string(int(std::ceil(device.nextSpit-pvpm.t)))+"s":keyName(g_set.key[ACT_GRENADE])+" / THROW POISON";
            else ability=cooldown>0?"HOWL READY IN "+std::to_string(cooldown)+"s":keyName(g_set.key[ACT_GRENADE])+" / RALLY HOWL";
            if(pvpm.infectionSilenced(local->id))ability="NO POWERS / THE BELL / "+std::to_string(int(std::ceil(round.bell.until-pvpm.t)))+"s";
            hud.centered(fontSmall,x,y+130*u,.33f*u,pvpm.infectionSilenced(local->id)?red:pale,ability);
        }
        if (!infected && local->alive && flashOn && infectionFlashlight.outage > 0)
            action = " / FLASHLIGHT FAULT";
        if (!local->alive && local->respawnAt >= 0 && !pvpm.over)
            action = std::string(local->infection.redeploy?" / CHANGING FORM ":" / RESPAWN ") + std::to_string(std::max(0, (int)std::ceil(local->respawnAt-pvpm.t))) + "s";
        else if (!local->alive && infected && !pvpm.over) action = " / ELIMINATED";
        m.objective.text = std::string(role)+" / "+std::to_string(local->score)+" PTS"+action;
        if (!local->alive && local->infection.reinforcement && !pvpm.over) {
            const auto entrances=pvpm.infectionEntrances(local->id,[this](const Vec3& a,const Vec3& b){return lineOfSight(a,b);});
            int count;
            const auto* routes=infectionRoutes(mapIndex,count);
            if (entrances.size()==2 && count>0) {
                const int a=infectionNearestRoute(mapIndex,entrances[0].pos);
                const int b=infectionNearestRoute(mapIndex,entrances[1].pos);
                std::string choices=std::string(local->infection.entrance!=2?"[1] ":"1 ")+routes[a].name+
                    "  /  "+(local->infection.entrance==2?"[2] ":"2 ")+routes[b].name;
                hud.centered(fontSmall,x,y+130*u,.32f*u,pale,choices);
            }
        }
        if (!infected && local->alive && round.phase==INFECTION_PREPARING && !infectionField.alarmUsed &&
            infectionDoorNear(player.pos)>=0)
            m.prompt={"E","HANG THE TEAM'S CAN ALARM",pale};
        if (!infected && local->alive && round.phase == INFECTION_ACTIVE) {
            const float revealIn = round.nextReveal - pvpm.t;
            const bool warning = round.last == local->id && revealIn > 0 && revealIn <= infectionConfig().revealWarning;
            const int breaker = infectionNearbyBreaker(player.pos);
            std::string prompt;
            int count;
            const auto* routes=infectionRoutes(mapIndex,count);
            const int rescue=infectionField.rescueSite;
            const bool nearRescue=rescue>=0 && rescue<count && length2(player.pos-routes[rescue].approach[1])<9;
            const bool dropped=std::any_of(infectionField.droppedAmmo.begin(),infectionField.droppedAmmo.end(),[&](const InfectionMark& mark){
                return mark.until>pvpm.t && length2(mark.pos-player.pos)<5 && lineOfSight(cameraPos(),mark.pos+Vec3(0,.65f,0));
            });
            if (warning) prompt = "LOCATION PULSE IN "+std::to_string((int)std::ceil(revealIn))+"s / MOVE";
            else if (infectionBraced()) prompt = "BRACING / "+std::to_string(infectionField.doorHealth)+" CLAW HITS LEFT";
            else if (dropped) prompt = "E / RECOVER TEAM AMMO";
            else if (nearRescue && round.last==local->id && infectionField.rescueAt<=0 &&
                pvpm.timeLeft>infectionConfig().rescueWait+infectionConfig().rescueBoard+1) prompt = "E / CALL RESCUE LIFT";
            else if (infectionDoorNear(player.pos)>=0 && infectionField.doorHealth>0) prompt = "HOLD E / BRACE SHUTTER";
            else if (breaker >= 0 && pvpm.t >= round.breakerReady) prompt = "E / POWER AND RESUPPLY";
            else if (breaker >= 0 && round.breakerSite != breaker) prompt = "BREAKER RESET "+std::to_string((int)std::ceil(round.breakerReady-pvpm.t))+"s";
            else prompt = "Y / EQUIPMENT    "+keyName(g_set.key[ACT_GRENADE])+" / USE    V / RADIO";
            std::string key;
            for (const char* lead : {"HOLD E / ", "E / "}) if (prompt.rfind(lead,0)==0) { prompt.erase(0,std::strlen(lead)); key="E"; break; }
            if (key.empty() && !warning && !infectionBraced()) hud.centered(fontSmall,x,y+130*u,.33f*u,pale,prompt);
            else m.prompt={key,prompt,warning?red:pale};
        }
    }
    if(local&&!infected&&local->alive&&!pvpm.over){
        // Flare counter: bottom right, above the weapon slots.
        const auto layout=hudLayout((float)width,(float)height);
        const auto& slots=layout[HE_SLOTS];
        const int left=INFECTION_FLARES-local->infection.flaresUsed;
        const float boxHeight=34*layout.ui, top=slots.y-boxHeight-6*layout.ui;
        hud.rect(slots.x,top,slots.w,boxHeight,{.015f,.027f,.037f,.9f});
        hud.centered(fontSmall,slots.x+slots.w*.5f,top+7*layout.ui,.42f*layout.ui,left>0?pale:red,
            "["+keyName(g_set.key[ACT_THROWKNIFE])+"] FLARES  "+std::to_string(left)+" / "+std::to_string(INFECTION_FLARES));
    }
    if(local&&infected&&!pvpm.over){
        // Bottom right: this zombie's remaining respawns.
        const auto layout=hudLayout((float)width,(float)height);
        const auto& panel=layout[HE_AMMO];
        const int left=std::max(0,round.respawnLimit-local->infection.respawnsUsed);
        hud.rect(panel.x,panel.y,panel.w,44*layout.ui,{.015f,.027f,.037f,.9f});
        hud.centered(fontSmall,panel.x+panel.w*.5f,panel.y+11*layout.ui,.46f*layout.ui,left>0?pale:red,
            "RESPAWNS LEFT  "+std::to_string(left)+" / "+std::to_string(round.respawnLimit));
    }
    if(local&&infected&&!pvpm.over){
        const auto& form=infectionClassDef(local->infection.kind);
        std::string label=std::string("SETTINGS / NEXT FORM: ")+infectionClassDef(infectionPreference).name;
        if(infected){label=std::string(form.name)+" / "+label;if(local->infection.kind==INFECTION_SPITTER)label+=" / G POISON "+std::to_string(std::max(0,int(std::ceil(local->infection.nextSpit-pvpm.t))))+"s";}
        hud.centered(fontSmall,x,height*.88f,.29f*u,pale,label);
    }
    if (round.event)
        status = std::string(infectionEventName(round.event))+" / "+std::to_string(std::max(0,(int)std::ceil(round.eventUntil-pvpm.t)))+"s";
    m.objective.detail = status;
    m.objective.color = infected ? red : pale;
    drawModeHud(m, sceneFrame.vp);
    if (round.phase==INFECTION_ACTIVE) {
        int count;
        const auto* routes=infectionRoutes(mapIndex,count);
        const auto cue=infectionArenaCue(mapIndex,round.elapsed);
        const int rescue=infectionField.rescueSite;
        if (rescue>=0 && rescue<count && (infectionField.rescueAt>0 || (!infected && round.last==pvpLocalId()))) {
            std::string message=infectionField.rescueAt<=0?"RESCUE CALL POINT":
                infectionField.rescueAt>pvpm.t?"LIFT ARRIVES IN "+std::to_string((int)std::ceil(infectionField.rescueAt-pvpm.t))+"s":
                infectionField.boardingSince>0?"BOARDING":"LIFT READY";
            hud.centered(fontSmall,x,y+153*u,.32f*u,pale,message+" / "+routes[rescue].name+" / "+direction(routes[rescue].approach[1]));
        } else if (cue.name && (cue.warning>0 || cue.active>0) && cue.site>=0 && cue.site<count &&
            length2(player.pos-routes[cue.site].light)<38.f*38.f) {
            hud.centered(fontSmall,x,y+153*u,.30f*u,pale,std::string(cue.name)+(cue.warning>0?" / INCOMING":""));
        }
        if (!infected && infectionRadioUntil>pvpm.t && infectionRadioSite>=0 && infectionRadioSite<count)
            hud.centered(fontSmall,x,y+174*u,.30f*u,pale,std::string("RADIO / ")+routes[infectionRadioSite].name+
                " / "+direction(routes[infectionRadioSite].pickup));
        if (infected && local && local->alive && round.first==local->id && !infectionField.spoilUsed &&
            sector>=0 && sector<count && routes[sector].pickupType==0 && length2(player.pos-routes[sector].pickup)<5.4f)
            hud.centered(fontSmall,x,y+174*u,.30f*u,red,"E / RIG THIS AMMO CACHE");
    }
    Vec3 objective;
    const bool reveal = infected && round.revealUntil > pvpm.t;
    if (reveal) objective = round.reveal;
    if (reveal || (round.event == INFECTION_SUPPLY_DROP && infectionSupplyPosition(round.supplySite, objective))) {
        hud.centered(fontSmall, x, y+108*u, .34f*u, red, std::string(reveal?"LAST KNOWN AREA / ":"SUPPLIES / ")+direction(objective));
    } else if (infected && local && local->alive) {
        const InfectionPlayer* howl = nullptr;
        for (const auto& p : pvpm.pl) if (p.id != local->id && p.present && p.alive && p.connected &&
            p.infection.device == INFECTION_DEVICE_HOWL && p.infection.deviceUntil > pvpm.t &&
            (!howl || p.infection.deviceUntil > howl->deviceUntil)) howl = &p.infection;
        if (howl) hud.centered(fontSmall,x,y+108*u,.34f*u,red,std::string("ALLY HOWL / ")+direction(howl->devicePos));
    }
}
