#include "game.h"
#include "phase4.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

namespace {
constexpr float KNIGHTMARE_HUMAN_DAMAGE_SCALE=.85f;
bool finiteSource(const Vec3& p) {
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::fabs(p.x)<100000&&std::fabs(p.y)<100000&&std::fabs(p.z)<100000;
}
}

void Game::pvpApplyVitals(float health,float armor,bool feedback,const Vec3& source) {
    const float lostHealth=std::max(0.f,player.health-health),lostArmor=std::max(0.f,player.armor-armor);
    if(feedback&&(lostHealth>0||lostArmor>0)) {
        player.lastDamage=0;player.damageFlash=std::min(1.f,player.damageFlash+.65f);
        player.shake=std::min(1.f,player.shake+.24f);
        if(lostArmor>0)hfx.armorFlash=std::max(hfx.armorFlash,.5f);
        audio.play(SND_HURT,.55f);hudFxPlayerHurt(lostHealth+lostArmor,source);
    }
    player.health=health;player.armor=armor;
    if(health<=0&&state!=ST_DEAD) {
        if(pvpm.mode!=PVP_SND&&!huntOn()&&!juggernautOn()&&!rocketArenaOn())if(auto* local=pvpm.find(pvpLocalId()))local->respawnRequested=false;
        const bool previous=pvpApplyingVitals;pvpApplyingVitals=true;
        killPlayer();pvpApplyingVitals=previous;
    }
}

bool Game::pvpDamage(int attacker,int victim,float damage,bool head,const Vec3& source,int weapon) {
    if(!pvpOn()||pvpm.over||(net.active()&&!net.isHost())||!std::isfinite(damage)||damage<=0||damage>50000||!finiteSource(source))return false;
    if(knockoutOn()&&knockoutWaiting())return false;
    if(deathRaceOn()){const auto* car=deathRaceVehicle(victim);if(race.phase!=DR_RACING||!car||car->respawn>0||car->protect>0)return false;if(attacker>=0&&(!race.weaponsLive(race.teamOf(attacker))||!race.weaponsLive(race.teamOf(victim))))return false;if(weapon==W_RPG||weapon==W_M320||isArsenalLauncher(weapon)||weapon==-2)damage=deathRaceCrewBlastDamage(damage);}
    if(christmasOn()){
        const auto* cookie=christmas.find(victim);
        if(!christmas.fighting()||!cookie||!cookie->connected||cookie->status!=CHRISTMAS_ALIVE)return false;
        if(christmas.isSanta(victim)){
            // Only a validated, host-traced cookie firearm can hurt Santa.
            // No headshot multiplier, armor or client-reported damage alters
            // the configured cookie weapon damage.
            if(christmas.stage!=CHRISTMAS_SIEGE||weapon!=CHRISTMAS_COOKIE_WEAPON||!christmas.alive(attacker)||christmas.isSanta(attacker))return false;
            damage=CHRISTMAS_COOKIE_DAMAGE;head=false;
        }else{
            if(christmas.stage==CHRISTMAS_HUNT&&christmasHouseContains(cookie->pos))return false;
            if(attacker>=0&&!christmas.isSanta(attacker))return false;
            if(christmas.stage!=CHRISTMAS_HUNT&&attacker>=0){
                if(!christmasWeaponAllowed(attacker,weapon))return false;
                damage=christmas.stage==CHRISTMAS_SIEGE?CHRISTMAS_SIEGE_RIFLE_DAMAGE:12.f;head=false;
            }
        }
        // Freeze stops new direct gun hits; a rocket already in flight keeps
        // its host-owned impact and must not disappear when its owner is hit.
        if(christmas.santaFreeze>0&&attacker>=0&&weapon>=0&&weapon<WEAPON_COUNT&&WEAPONS[weapon].kind==0)return false;
    }
    if(rocketArenaOn()&&attacker>=0&&weapon!=RIOT_WEAPON)return false;
    // Phase 3 fixed kits, host-enforced.
    if(skyfallOn()&&attacker>=0&&attacker!=victim){
        if(weapon!=W_FLINTKNOCK&&weapon!=-2&&weapon!=dropkick::WEAPON)return false;
        if(weapon==W_FLINTKNOCK)damage=newmodes::SKY_GUN_DAMAGE;   // the shove is the weapon
        else damage=newmodes::SKY_CHIP_DAMAGE;   // melee/dropkick chip (health pool is 100)
    }
    if(evolveOn()&&attacker>=0&&attacker!=victim){
        if(weapon!=newmodes::EVOLVE_SLAM_WEAPON&&weapon!=-2&&weapon!=dropkick::WEAPON)return false;
        if(weapon==newmodes::EVOLVE_SLAM_WEAPON)damage=std::min(damage,60.f);   // slam: no claw cadence
        if(weapon==-2){
            const auto* shooter=pvpm.find(attacker);
            if(!shooter||!shooter->alive)return false;
            if(pvpm.t+.075f<shooter->infection.nextStrike)return false;
            const_cast<PvpPlayer*>(shooter)->infection.nextStrike=std::max(pvpm.t,shooter->infection.nextStrike)+newmodes::evolveClawCooldown(shooter->evolutionStage);
            damage=newmodes::evolveClawDamage(shooter->evolutionStage);head=false;
        }
    }
    // Phase 6 BLACK BOX: the carrier is pistol-only (case in the off
    // hand), host-enforced like the other fixed kits. Launchers (kind 2)
    // and streak weapons are sealed too, not just non-pistol firearms;
    // melee (-2) and the dropkick stay legal. The local kit lock in
    // phase6_game.cpp auto-equips the pistol so this never silently
    // zeroes a rifle the carrier can still see in hand.
    if(blackBoxOn()&&attacker>=0&&attacker!=victim&&pvpm.p6Carrier(attacker)){
        if(weapon==AIR_WEAPON||weapon==GUNSHIP_WEAPON)return false;   // no streaks while carrying
        if(weapon>=0&&weapon<WEAPON_COUNT){
            const armory::WeaponMeta* meta=armory::weaponMeta(weapon);
            if(WEAPONS[weapon].kind!=0||!meta||(int)meta->category!=5)return false;   // PISTOL == 5
        }
    }
    // Phase 6 CONVOY: ambushers are infected classes -- claw only,
    // class damage/cooldown host-owned (same authority as Evolve!).
    if(convoyOn()&&attacker>=0&&attacker!=victim){
        const auto* shooter=pvpm.find(attacker);
        if(shooter&&shooter->team==1){
            if(weapon!=newmodes::EVOLVE_SLAM_WEAPON&&weapon!=-2&&weapon!=dropkick::WEAPON)return false;
            if(weapon==newmodes::EVOLVE_SLAM_WEAPON)damage=std::min(damage,40.f);   // Brute slam
            if(weapon==-2){
                if(!shooter->alive)return false;
                if(pvpm.t+.075f<shooter->infection.nextStrike)return false;
                const_cast<PvpPlayer*>(shooter)->infection.nextStrike=std::max(pvpm.t,shooter->infection.nextStrike)+infectionClassDef(shooter->infection.kind).cooldown;
                damage=infectionClassDef(shooter->infection.kind).damage;head=false;
            }
        }
    }
    if(propPanicOn()&&attacker>=0&&attacker!=victim){
        const auto* shooter=pvpm.find(attacker);
        if(!shooter||shooter->team==0)return false;   // props are unarmed
    }
    if(lootRunOn()&&attacker>=0&&attacker!=victim&&weapon==-2)pvpm.nmSnatch(attacker,victim);   // melee snatch rides the bash
    // Weapon mutators, host-enforced: a firearm outside the mutator pool never
    // deals damage, whatever the client claims to carry. Melee (-2, katana)
    // and the dropkick stay legal; world damage (weapon -1) is untouched.
    if(attacker>=0&&attacker!=victim&&weapon>=0&&weapon<WEAPON_COUNT&&WEAPONS[weapon].kind==0&&
       mutators::weaponMutatorOn(matchApplied,pvpm.mode)&&!mutatorWeaponAllowed(weapon))return false;
    if (infectionOn() && pvpm.infection.phase != INFECTION_ACTIVE) return false;
    PvpPlayer* target=pvpm.find(victim);
    if(!target||!target->alive||target->health<=0||pvpm.isProtected(victim))return false;
    if(skyfallOn()&&attacker>=0&&attacker!=victim)pvpm.nmNoteKnock(attacker,victim,weapon);   // only an accepted hit earns ring-out credit
    // Phase 4 handicap damage multiplier (host choke point; special-health
    // modes capped). World/self damage and fixed-kit modes are untouched.
    if (matchApplied.partyLobby && attacker>=0 && attacker!=victim && !infectionOn() &&
        !skyfallOn() && !evolveOn() && !propPanicOn())
        if (const auto* atk = pvpm.find(attacker)) {
            const bool special = juggernautOn()||huntOn()||christmasOn()||deathRaceOn()||derbyOn();
            damage *= p4::handicapForMode({1,atk->handicapDmg,1}, special).dmg;
        }
    // Dropkick host rules: OFF refuses kick damage outright, NORMAL/HEAVY cap
    // it host-side (fall credit below re-labels world damage later and is
    // not capped). A knocked-down attacker cannot deal direct damage;
    // already-launched grenades/traps (other weapon ids) still resolve.
    if(weapon==dropkick::WEAPON&&attacker>=0&&attacker!=victim){
        if(!skyfallOn()&&!evolveOn()&&!dropkick::settingEnabled(matchApplied.dropkick))return false;   // forced in Skyfall/Evolve!
        damage=std::min(damage,dropkick::pvpDamage(skyfallOn()||evolveOn()?dropkick::SETTING_NORMAL:matchApplied.dropkick))*(matchApplied.mutationDraft?p6::mutDropkickScale(p6Stacks(pvpLocalId())):1.f);
    }
    if(attacker>=0&&attacker!=victim&&dropkickHostKnocked(attacker)&&
       (weapon==dropkick::WEAPON||weapon==-2||(weapon>=0&&weapon<WEAPON_COUNT&&WEAPONS[weapon].kind==0)))return false;
    if(victim==pvpLocalId()&&!net.active()&&matchApplied.godActive())return false;   // match settings cheat: god mode
    // Host-simulated traps and already-launched grenades survive their owner's
    // death. Direct shots/melee still require an active, living participant.
    if(huntOn()&&(!hunt.fighting()||!hunt.participant(victim)||(attacker>=0&&weapon!=-1&&weapon!=PVP_FRAG_WEAPON&&!huntCanAct(attacker))))return false;
    if(huntOn()){const auto* h=hunt.find(victim);if(h&&h->protectionUntil>hunt.clock)return false;}
    bool ambushStrike=false,swingArmor=false;
    if (infectionOn()) {
        if (!target->connected) return false;
        if (attacker >= 0) {
            if(infectionMindControlled(attacker)||infectionShapePacified(attacker)||pvpm.infectionStunned(attacker))return false;
            if (infectionField.bracer==attacker && infectionField.braceUntil>pvpm.t) return false;
            auto* shooter = pvpm.find(attacker);
            if (!shooter || !shooter->connected || !shooter->alive || pvpm.sameSide(*shooter, *target) || !infectionTeleportPoseAllowed(attacker)) return false;
            if(weapon==INFECTION_POUNCE_WEAPON) {
                if(!infectionApplyingPounce||!infectionStalker(attacker)||shooter->infection.stalker.phase!=IS_POUNCE||shooter->infection.stalker.hit)return false;
                damage=INFECTION_STALKER_POUNCE;head=false;
            } else if(weapon==INFECTION_POISON_WEAPON) {
                if(!infectionApplyingPoison||shooter->team!=INFECTION_INFECTED)return false;
            } else if (shooter->team == INFECTION_INFECTED || weapon == -2 || weapon == dropkick::WEAPON) {
                if(infectionStalkerActive(attacker))return false;
                if ((weapon != -2 && weapon != dropkick::WEAPON) || head || (shooter->team == INFECTION_INFECTED && weapon == dropkick::WEAPON) || !meleePlayerContact(attacker,victim,0,0,false)) return false;
                // Bound arrival jitter without allowing repeated early packets to speed up the cadence.
                if (pvpm.t+.075f < shooter->infection.nextStrike) return false;
                shooter->infection.nextStrike = std::max(pvpm.t,shooter->infection.nextStrike) + infectionClassDef(shooter->infection.kind).cooldown;
                pvpm.noteFire(attacker, false, false);
                if (shooter->team == INFECTION_INFECTED) {
                    ambushStrike=shooter->infection.kind==INFECTION_KNIGHTMARE&&shooter->infection.ambushUntil>pvpm.t&&shooter->infection.grapple.life==shooter->life;
                    damage=ambushStrike?INFECTION_AMBUSH_DAMAGE:infectionClassDef(shooter->infection.kind).damage;
                    if(attacker==pvpm.infection.powers.alpha)damage*=INFECTION_ALPHA_DAMAGE;
                }
            } else if (weapon < 0 || weapon >= WEAPON_COUNT || WEAPONS[weapon].kind != 0 || weapon == W_M134 || isArsenalLmg(weapon)) return false;
            // Passive durability applies to every accepted human attack, including
            // melee. Moving-rope bullet armor remains an additional multiplier.
            if(shooter->team==INFECTION_SURVIVOR&&target->team==INFECTION_INFECTED&&target->infection.kind==INFECTION_KNIGHTMARE)
                damage*=KNIGHTMARE_HUMAN_DAMAGE_SCALE;
            if(shooter->team==INFECTION_SURVIVOR&&weapon>=0&&weapon<WEAPON_COUNT&&WEAPONS[weapon].kind==0&&infectionGrappleArmor(victim)){
                damage*=INFECTION_SWING_DAMAGE_SCALE;swingArmor=true;
            }
        }
    }
    if(attacker>=0) {
        const auto* shooter=pvpm.find(attacker);
        // Raw player hit reports reject dead shooters in Net. This entry also
        // receives trusted, already-launched grenades and deployed sentries,
        // whose owner may have died before impact.
        if(!shooter||(attacker!=victim&&weapon!=GUNSHIP_WEAPON&&pvpm.sameSide(*shooter,*target)&&!pvpm.friendlyFire))return false;
        if(!deathRaceOn()&&!christmasOn()&&!juggernautOn()&&!pvpEvolutionOn()&&weapon>=0&&(worldWarOn()?!worldWarCanUseWeapon(weapon,shooter->team):isWorldWarWeapon(weapon)))return false;
        if((isEvolutionWeapon(weapon)||isExpansionWeapon(weapon))&&!pvpEvolutionOn()&&!juggernautOn()&&!christmasOn()&&!deathRaceOn())return false;
        // The assigned gun is the only firearm that counts. A gun-bash also
        // counts (it demotes, never advances; see PvpMatch::kill), except for
        // a finalist, who must win with the katana itself.
        if(pvpEvolutionOn() && attacker!=victim && weapon!=pvpm.evolutionWeapon(shooter->evolutionStage) &&
           !((weapon==PVP_EVOLUTION_MELEE_WEAPON||weapon==dropkick::WEAPON)&&pvpm.evolutionWeapon(shooter->evolutionStage)!=W_KATANA))return false;
    }
    if((pvpEvolutionOn()||juggernautOn()||deathRaceOn())&&weapon==W_TRIDENT&&attacker!=victim) {
        auto* shooter=pvpm.find(attacker);
        if(shooter&&!pvpEvolutionAcceptBurst(shooter->evolution,shooter->life,pvpm.t))return false;
    }
    if(pvpEvolutionOn()) {
        // Raw client damage keeps the normal weapon ceiling. This authority is
        // the sole multiplier for local shots, remote hits, bots and M320 blasts.
        auto* shooter=pvpm.find(attacker);
        const float distance=shooter?length(target->pos-shooter->pos):length(target->pos-source);
        damage*=pvpEvolutionDamageMultiplier(weapon,distance);
        if(weapon==PVP_EVOLUTION_MELEE_WEAPON)damage=std::min(damage,55.f);
        if(weapon==dropkick::WEAPON)damage=std::min(damage,dropkick::pvpDamage(matchApplied.dropkick));
        // Spawn protection is a shield for repositioning, not a free first
        // shot: dealing direct damage ends it at once. Launcher blasts are
        // exempt because the launch itself already ended protection and the
        // projectile may land after a respawn.
        if(shooter&&attacker!=victim&&weapon!=-1&&
           !(weapon>=0&&weapon<WEAPON_COUNT&&WEAPONS[weapon].kind==2))
            shooter->protectUntil=std::min(shooter->protectUntil,pvpm.t);
    }
    // Dropkick fall credit: a victim launched within the last 6 s who now
    // takes world/fall damage (attacker -1 or self, weapon -1) credits the
    // kicker, so kicking someone off a roof is a dropkick kill.
    if ((attacker < 0 || attacker == victim) && weapon == -1 && dropkickCredit.count(victim) &&
        gameTime - dropkickCreditAt[victim] <= 6.0f && dropkickCredit[victim] != victim &&
        pvpm.find(dropkickCredit[victim])) {
        attacker = dropkickCredit[victim];
        weapon = dropkick::WEAPON;
    }
    float icingAbsorbed=0;
    if(christmasOn()){
        const float remaining=christmas.absorbGuard(victim,damage);icingAbsorbed=damage-remaining;damage=remaining;
        if(icingAbsorbed>0&&victim==pvpLocalId()){hfx.armorFlash=std::max(hfx.armorFlash,.5f);audio.play(SND_HURT,.25f);}
    }
    const float soaked=(weapon==AIR_WEAPON||weapon==GUNSHIP_WEAPON)?0.f:std::min(target->armor,damage*(huntOn()&&hunt.hunter(victim)?.75f:ARMOR_ABSORB));
    const float healthLost=std::min(target->health,damage-soaked);
    target->armor=std::max(0.f,target->armor-soaked);target->health=std::max(0.f,target->health-healthLost);
    if(ambushStrike&&healthLost+soaked>0){
        auto& field=pvpm.find(attacker)->infection;
        // Only the host-confirmed first connected claw spends this reward.
        // An already-ready cable stays ready; no charge is banked for later.
        field.grapple.ready-=std::min(INFECTION_AMBUSH_REFUND,std::max(0.f,field.grapple.ready-pvpm.t));
        field.ambushUntil=0;pvpSyncT=0;
    }
    if(infectionOn()&&target->health<=0){infectionGrappleEnd(*target,false);infectionStalkerEnd(*target);target->infection.ambushUntil=0;}
    if(christmasOn()&&christmas.isSanta(victim))christmas.santaHealth=target->health;
    target->lastDamage=0;
    const auto* scorer=pvpm.find(attacker);const bool enemyHit=scorer&&attacker!=victim&&!pvpm.sameSide(*scorer,*target);
    if(enemyHit){pvpm.noteDamage(attacker,healthLost+soaked);pvpRecordContribution(pvpm,attacker,victim,healthLost+soaked);
        if(evolveOn()&&healthLost+soaked>0){auto& q=pvpm.nm.ensure(victim);
            if(q.lastHurtBy!=attacker){q.prevHurtBy=q.lastHurtBy;q.prevHurtAt=q.lastHurtAt;}
            q.lastHurtBy=attacker;q.lastHurtAt=pvpm.t;}}   // EVOLVE! assist ledger
    // Credit follows the armored result, never a raw-damage prediction.
    const bool downed=target->health<=0&&huntOn()&&huntOnFatal(victim);
    if(huntOn()){if(auto* h=hunt.find(victim))h->damageReceived+=healthLost+soaked;if(auto* h=hunt.find(attacker))h->damageDealt+=healthLost+soaked;hunt.dirty=true;}
    combatPeerImpact(victim,source,healthLost+soaked,head,target->health<=0&&!downed);
    if(target->health<=0&&!downed){if(huntOn())if(auto* h=hunt.find(attacker))h->eliminations++;pvpHandleKill(attacker,victim,head,weapon);dropkickCredit.erase(victim);dropkickCreditAt.erase(victim);}
    pvpSyncVitals(victim,true,source,healthLost+soaked,head);
    if(target->health>0&&enemyHit&&weapon!=INFECTION_POISON_WEAPON) {
        const bool armored=soaked>0||icingAbsorbed>0||swingArmor;
        if(attacker==pvpLocalId()) {
            target->hitFeedbackSeq=target->vitalSeq;hudFxBulletHit();hudFxHitmarker(head,false);
            if(soaked>0&&target->armor<=0)hudFxArmorBreak();else if(armored)hudFxArmorHit(victim);
            if(gameTime-hfx.lastHitSnd>.045f){hfx.lastHitSnd=gameTime;hudFxHitConfirm(head,false,armored);}
        }
        if(net.active()) {
            std::ostringstream out;out<<"PF "<<pvpm.epoch<<' '<<attacker<<' '<<victim<<' '<<target->life<<' '<<target->vitalSeq<<' '<<(head?1:0)<<' '<<(armored?1:0);
            net.sendPvp(out.str(),true);
        }
    }
    return true;
}

void Game::pvpSyncVitals(int id,bool feedback,const Vec3& source,float impact,bool head,bool reliable) {
    if(!pvpOn()||(net.active()&&!net.isHost()))return;
    PvpPlayer* p=pvpm.find(id);if(!p)return;
    p->health=clampf(p->health,0,pvpMaxHealth(id));p->armor=clampf(p->armor,0,pvpMaxArmor(id));
    p->vitalSeq++;p->vitalRefresh=.5f;
    if(impact>0){p->impactSeq=p->vitalSeq;p->impactLife=p->life;p->impactDamage=impact;p->impactHead=head;p->impactSource=source;}
    if(auto* peer=net.findById(id)){peer->health=p->health;peer->alive=p->alive&&p->health>0;}
    if(id==pvpLocalId())pvpApplyVitals(p->health,p->armor,feedback,source);
    if(net.active()) {
        std::ostringstream out;out.setf(std::ios::fixed);out.precision(3);
        const bool recent=p->impactLife==p->life&&p->impactSeq>0;
        const Vec3 origin=recent?p->impactSource:source;
        out<<"PH "<<pvpm.epoch<<' '<<id<<' '<<p->life<<' '<<p->vitalSeq<<' '<<p->health<<' '<<p->armor<<' '<<origin.x<<' '<<origin.z
           <<' '<<(recent?p->impactDamage:0.f)<<' '<<(recent&&p->impactHead?1:0)<<' '<<(recent?p->impactSeq:0);
        if(infectionOn())out<<' '<<int(p->infection.redeploy);
        net.sendPvp(out.str(),reliable);
    }
}

bool Game::pvpReadVitals(const char* line) {
    if(!pvpOn()||!net.active()||net.isHost()||!line)return false;
    if(std::strncmp(line,"PF ",3)==0) {
        std::istringstream in(line);std::string tag,extra;int epoch,attacker,victim,life,seq,head,armored;
        if(!(in>>tag>>epoch>>attacker>>victim>>life>>seq>>head>>armored)||in>>extra||epoch!=pvpm.epoch||attacker!=pvpLocalId()||victim==attacker||life<1||life>10000000||seq<1||seq>10000000||(head!=0&&head!=1)||(armored!=0&&armored!=1))return false;
        auto* p=pvpm.find(victim);const auto* me=pvpm.find(attacker);
        if(!p||!me||!p->alive||p->health<=0||pvpm.sameSide(*me,*p)||life!=p->life||seq<=p->hitFeedbackSeq)return false;
        p->hitFeedbackSeq=seq;hudFxBulletHit();hudFxHitmarker(head!=0,false);
        if(armored)hudFxArmorHit(victim);
        if(gameTime-hfx.lastHitSnd>.045f){hfx.lastHitSnd=gameTime;hudFxHitConfirm(head!=0,false,armored!=0);}
        return true;
    }
    std::istringstream in(line);std::string tag,extra;int epoch,id,life,seq;float health,armor,x,z;
    if(!(in>>tag>>epoch>>id>>life>>seq>>health>>armor>>x>>z)||tag!="PH")return false;
    float impact=0;int head=0,impactSeq=0,redeploy=0;
    in>>std::ws;
    if(!in.eof()) {
        if(!(in>>impact>>head)||!std::isfinite(impact)||impact<0||impact>50000||(head!=0&&head!=1))return false;
        impactSeq=impact>0?seq:0;in>>std::ws;
        if(!in.eof()) {
            if(!(in>>impactSeq))return false;
            in>>std::ws;
            if(!in.eof()&&(!infectionOn()||!(in>>redeploy)||redeploy<0||redeploy>1||in>>extra))return false;
        }
        if(impactSeq<0||impactSeq>seq||(impact>0&&impactSeq<=0)||(impact==0&&impactSeq!=0))return false;
    }
    if(epoch!=pvpm.epoch||id<=0||life<1||life>10000000||seq<1||seq>10000000||!std::isfinite(health)||!std::isfinite(armor)||health<0||health>(juggernautOn()?PVP_JUGGERNAUT_MAX_HEALTH:pvpMaxHealth(id))||armor<0||armor>(juggernautOn()?PVP_JUGGERNAUT_ARMOR:pvpMaxArmor(id))||!finiteSource({x,0,z}))return false;
    PvpPlayer* p=pvpm.find(id);
    if(!p||life!=p->life||seq<=p->vitalSeq||(id==pvpLocalId()&&life!=pvpAppliedLife))return false;
    if(!p->alive&&health>0)return false; // a spawn grant, never same-life health, revives
    if(redeploy&&(health>0||p->team!=INFECTION_INFECTED||impact>0))return false;
    if(impact>0&&(p->impactLife!=life||impactSeq>p->impactSeq)) {
        combatPeerImpact(id,{x,p->pos.y+1.2f,z},impact,head!=0,health<=0);
        p->impactSeq=impactSeq;p->impactLife=life;
    }
    if(infectionOn())p->infection.redeploy=redeploy!=0;
    p->vitalSeq=seq;p->health=health;p->armor=armor;
    if(health<=0)p->alive=false;
    if(auto* peer=net.findById(id)){peer->health=health;peer->alive=p->alive&&health>0;}
    if(id==pvpLocalId())pvpApplyVitals(health,armor,true,{x,0,z});
    return true;
}

void Game::pvpTickVitals(float dt) {
    if(!pvpOn()||!std::isfinite(dt)||dt<=0)return;
    if(huntOn()||christmasOn())return; // Hunt healing is a finite, host-owned class/world resource.
    dt=std::min(dt,.1f);
    if(net.active()&&!net.isHost()) {
        if(auto* me=pvpm.find(pvpLocalId()))if(me->life==pvpAppliedLife&&me->life>0&&me->alive) {
            me->regenSendT-=dt;
            if(me->regenSendT<=0) {
                me->regenSendT=.5f;
                net.sendModeInput("MI R "+std::to_string(pvpm.epoch)+" "+std::to_string(me->life)+" "+std::to_string(perkMask())+" "+
                    std::to_string(liveLoadout.streaks[0])+" "+std::to_string(liveLoadout.streaks[1])+" "+std::to_string(liveLoadout.streaks[2]));
            }
        }
        return;
    }
    for(auto& p:pvpm.pl)if(p.present) {
        const float previous=p.health;
        if(p.id==pvpLocalId()){p.regenPerk=hasPerk(PERK_REGEN)?PERK_REGEN:0;p.perkLife=p.life;pvpm.ms.setLoadout(p.id,perkMask(),liveLoadout.streaks.data());}
        if(p.alive&&!pvpm.over&&!infectionOn()) {
            // Only the part of this frame after the five-second delay heals.
            const float before=p.lastDamage;p.lastDamage=std::min(99.f,p.lastDamage+dt);
            float healingTime=std::min(dt,std::max(0.f,p.lastDamage-5.f));
            if(before>=5)healingTime=dt;
            if(p.health>0&&p.health<100)p.health=std::min(100.f,p.health+16.f*healingTime*perkRegenScale(!pvpEvolutionOn()&&!rocketArenaOn()&&p.perkLife==p.life?p.regenPerk:0));
        }
        if(auto* peer=net.findById(p.id)){peer->health=p.health;peer->alive=p.alive&&p.health>0;}
        if(p.id==pvpLocalId())pvpApplyVitals(p.health,p.armor,false,p.pos);
        p.vitalRefresh-=dt;
        if(p.vitalRefresh<=0||(previous<100&&p.health>=100))pvpSyncVitals(p.id,false,Vec3(),0,false,!infectionOn());
    }
}

bool Game::pvpPickupVitals(int id,int type,float armor) {
    if(!pvpOn()||pvpm.over||(net.active()&&!net.isHost())||type<0||type>3||!std::isfinite(armor)||armor<0||armor>ARMOR_MAX)return false;
    if(huntOn())return false;
    auto* p=pvpm.find(id);if(!p||!p->alive||p->health<=0)return false;
    if (infectionOn() && (p->team == INFECTION_INFECTED || pvpm.infection.phase != INFECTION_ACTIVE || type == 3)) return false;
    const float maxHealth=pvpMaxHealth(id),maxArmor=pvpMaxArmor(id);
    if(type==1&&p->health>=maxHealth)return false;
    if(type==3&&(p->armor>=maxArmor-.5f||armor<=0))return false;
    if(type==1)p->health=std::min(maxHealth,p->health+35.f);
    if(type==2)p->health=std::min(maxHealth,p->health+(infectionOn()?40.f:25.f));
    if(type==2||type==3)p->armor=std::min(maxArmor,p->armor+armor);
    if(type!=0)pvpSyncVitals(id);
    return true;
}

void Game::pvpWorldRequests() {
    if(!pvpOn()||!net.isHost())return;
    if(huntOn()||christmasOn()){net.evModeIn.erase(std::remove_if(net.evModeIn.begin(),net.evModeIn.end(),[](const auto& e){return e.line.rfind("MI R ",0)==0||e.line.rfind("MI H ",0)==0;}),net.evModeIn.end());return;}
    for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();) {
        if(!infectionOn() && (it->line.rfind("MI IF ",0)==0||it->line.rfind("MI IC ",0)==0||it->line.rfind("MI IS ",0)==0)) { it=net.evModeIn.erase(it); continue; }
        if(it->line.rfind("MI TEAM ",0)==0) {
            std::istringstream in(it->line);std::string mi,kind,extra;int epoch,life,team;
            const auto* p=pvpm.find(it->player);
            if((in>>mi>>kind>>epoch>>life>>team)&&!(in>>extra)&&p&&epoch==pvpm.epoch&&life==p->life)
                msSwitchPlayerTeam(it->player,team);
            it=net.evModeIn.erase(it);continue;
        }
        if(it->line.rfind("MI RESP ",0)==0) {
            std::istringstream in(it->line);std::string mi,kind,extra;int epoch,life;
            auto* p=pvpm.find(it->player);
            // Queue a valid request even if the client's displayed countdown
            // leads ours. PvpMatch::tick still enforces respawnAt on the host.
            if((in>>mi>>kind>>epoch>>life)&&!(in>>extra)&&p&&p->present&&!p->alive&&p->respawnAt>=0&&epoch==pvpm.epoch&&life==p->life&&pvpm.mode!=PVP_SND)
                p->respawnRequested=true;
            it=net.evModeIn.erase(it);continue;
        }
        if(it->line.rfind("MI R ",0)==0) {
            std::istringstream in(it->line);std::string mi,kind,extra;int epoch,life,picks[3];unsigned mask;
            auto* p=pvpm.find(it->player);
            if((in>>mi>>kind>>epoch>>life>>mask>>picks[0]>>picks[1]>>picks[2])&&!(in>>extra)&&p&&p->alive&&epoch==pvpm.epoch&&life==p->life&&mask<(1u<<PERK_COUNT)) {
                // The accepted descriptor of this life outranks what the repeating report claims.
                armory::Loadout accepted;
                const auto* peer=net.findById(p->id);
                if(peer&&peer->loadoutLife==life&&peer->loadoutEpoch==epoch&&netLoadoutDecode(peer->loadout,accepted)) {
                    mask=0;
                    for(int perk:accepted.perks)if(perk>PERK_NONE&&perk<PERK_COUNT)mask|=1u<<perk;
                    for(int i=0;i<3;++i)picks[i]=accepted.streaks[i];
                }
                if(pvpEvolutionOn()||rocketArenaOn()||loadoutPolicyFor(p->id).slot[loadout::SLOT_PERKS]==loadout::HIDDEN)mask=0;
                pvpm.ms.setLoadout(p->id,mask,picks);
                if(p->perkLife!=life){p->regenPerk=perkIn(mask,PERK_REGEN)?PERK_REGEN:0;p->perkLife=life;}
            }
            it=net.evModeIn.erase(it);continue;
        }
        if(it->line.rfind("MI H ",0)!=0){++it;continue;}
        std::istringstream in(it->line);std::string mi,kind,extra;int epoch,life,request;float damage;
        auto* p=pvpm.find(it->player);
        if((in>>mi>>kind>>epoch>>life>>request>>damage)&&!(in>>extra)&&p&&epoch==pvpm.epoch&&life==p->life&&request>p->lastWorldRequest&&request<=10000000&&std::isfinite(damage)&&damage>0&&damage<=1000) {
            p->lastWorldRequest=request;pvpDamage(-1,p->id,damage,false,p->pos);
        }
        it=net.evModeIn.erase(it);
    }
}
