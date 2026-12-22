#include "game.h"
#include "menu_layout.h"
#include "hunt_props.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <limits>
#include <sstream>
#include <set>

int runThermalTests(Game&);
void huntAdvancePropVisuals(HuntState&,int,bool,float);

int runHuntGameTests(Game&){
    int failed=0;auto check=[&](const char* name,bool ok){logLine("[hunt-game] %s %s",ok?"PASS":"FAIL",name);if(!ok)failed++;};
    auto fixture=std::make_unique<Game>();auto& g=*fixture;const auto savedProfile=prog::g_prof;const bool dirty=prog::g_profDirty;
    PvpRules rules;rules.huntAuthored=true;rules.modeMask|=1u<<PVP_HUNT;
    auto reset=[&](){
        g.pvpm=PvpMatch();g.pvpm.active=true;g.pvpm.mode=PVP_HUNT;g.pvpm.epoch=61;g.pvpm.rules=&rules;g.pvpm.pl.reserve(8);
        g.gameMode=MODE_DEATHMATCH;g.mapIndex=(MapId)huntDefaultMap();g.state=ST_PLAY;g.player.health=100;g.player.armor=0;g.player.pos={};g.player.vel={};g.player.mantleT=0;g.trav.onLadder=-1;g.player.deathTimer=0;g.spawnShield=0;g.pvpAppliedLife=1;g.pvpGrant=false;g.pvpLastEnd=false;g.pvpApplyingVitals=false;g.gameTime=20;g.hudFxReset();g.colliders.clear();g.buildCollisionGrid();
        g.hunt.reset(61,HuntRules());g.hunt.start({1,2,3},g.huntRotation,*huntMapFor(g.mapIndex));g.hunt.hunterId=2;g.hunt.clock=61;g.hunt.phase=HUNT_ACTIVE;g.hunt.phaseLeft=299;g.hunt.released=true;
        for(int id:{1,2,3}){auto& p=g.pvpm.addPlayer(id,id==2?1:0,"TEST");p.life=1;p.health=g.huntMaxHealth(id);p.armor=id==2?300:0;p.alive=true;p.protectUntil=0;p.pos={float(id-1),0,0};auto* h=g.hunt.find(id);h->pos=p.pos;h->status=HUNT_ALIVE;}
        g.thermalEnabled=false;g.huntNetReset();g.huntBindNet();for(int id:{1,2,3})g.huntWeaponReset(id);
    };
    for(int role=0;role<=HUNT_CLASS_COUNT;role++){
        reset();const bool hunter=role==HUNT_CLASS_COUNT;g.hunt.hunterId=hunter?1:2;g.hunt.find(1)->klass=hunter?HUNT_SCOUT:role;g.huntApplyLoadout(1);g.meleeTimer=0;
        const auto kit=huntKit(hunter,g.hunt.find(1)->klass);const std::string label=hunter?"Hunter":huntClassName(role);
        check((label+" exposes exactly its two assigned numbered slots").c_str(),g.weaponRows()==2&&g.weaponSlot(0)==kit.primary&&g.weaponSlot(1)==kit.secondary&&g.weaponSlot(2)==-1);
        check((label+" wheel in either direction cycles both kit weapons").c_str(),g.nextMatchWeapon(kit.primary,1)==kit.secondary&&g.nextMatchWeapon(kit.primary,-1)==kit.secondary&&g.nextMatchWeapon(kit.secondary,1)==kit.primary&&g.nextMatchWeapon(kit.secondary,-1)==kit.primary);
        for(int w:{kit.primary,kit.secondary}){g.weapons[w].mag-=1;g.weapons[w].reserve-=2;g.huntNet.shooters[1].ammo[w].mag=g.weapons[w].mag;g.huntNet.shooters[1].ammo[w].reserve=g.weapons[w].reserve;}
        g.switchWeapon(g.weaponSlot(1));bool secondary=g.curWeapon==kit.secondary;g.weapons[g.curWeapon].switchTimer=0;g.switchWeapon(g.weaponSlot(0));
        check((label+" can switch both kit weapons without replenishing ammunition").c_str(),secondary&&g.curWeapon==kit.primary&&g.weapons[kit.primary].mag==kit.primaryMag-1&&g.weapons[kit.primary].reserve==kit.primaryReserve-2&&g.weapons[kit.secondary].mag==kit.secondaryMag-1&&g.weapons[kit.secondary].reserve==kit.secondaryReserve-2);
        check((label+" initially selects available class equipment").c_str(),g.grenadeType==(kit.frag?GT_FRAG:kit.flash?GT_FLASH:kit.smoke?GT_SMOKE:GT_FRAG));
    }
    reset();g.hunt.find(3)->status=HUNT_DOWNED;g.huntNet.lease=.05f;g.clearGameplayInput();g.keys['F']=g.pressed['F']=true;g.huntLocalControls(.016f);
    check("valid rescue consumes flashlight key even between network hold leases",!g.pressed['F']);g.huntLocalControls(.1f);check("rescue input still reaches authoritative hold lease",g.hunt.find(1)->holdTarget==3);
    g.hunt.find(3)->pos={20,0,0};g.pressed['F']=true;g.huntLocalControls(.11f);check("leaving rescue range cancels hold and restores ordinary flashlight input",g.hunt.find(1)->holdTarget<0&&g.pressed['F']);g.clearGameplayInput();
    reset();g.armoryMelee=1;g.huntApplyLoadout(1);g.clearGameplayInput();g.player.yaw=-PI*.5f;g.player.pitch=0;g.meleeTimer=g.throwTimer=0;g.weapons[g.curWeapon].switchTimer=0;
    g.pressed[g_set.key[ACT_KNIFE]]=true;g.updateWeapons(.016f);g.clearGameplayInput();
    check("saved Katana preference starts Hunt's ordinary knife animation without an instant hit",g.armoryMelee==0&&g.meleeTimer>0&&g.curWeapon==huntKit(false,g.hunt.find(1)->klass).primary&&g.pvpm.find(2)->health==2000);
    for(int frame=0;frame<40;frame++){g.hunt.clock+=.016f;g.updateWeapons(.016f);}
    check("Hunt knife damages once at its real animation contact and retains the assigned gun",g.meleeStruck&&g.meleeTimer==0&&g.curWeapon==huntKit(false,g.hunt.find(1)->klass).primary&&std::fabs(g.pvpm.find(2)->health-1986.25f)<.001f&&std::fabs(g.pvpm.find(2)->armor-258.75f)<.001f);
    reset();g.hunt.hunterId=1;g.hunt.overdriveUntil=g.hunt.clock+8;check("obsolete Overdrive state cannot improve Hunter weapon handling",g.modesReloadMul()==1);g.hunt.hunterId=2;check("Overdrive does not improve Survivor handling",g.modesReloadMul()==1);g.hunt.hunterId=1;g.hunt.clock+=8;check("Hunter handling returns to normal when Overdrive expires",g.modesReloadMul()==1);
    reset();g.hunt.overdriveUntil=g.hunt.clock+8;auto& hunterAmmo=g.huntNet.shooters[2].ammo[W_BASTION];hunterAmmo.mag=0;g.huntCombatInput(2,("MI HW 61 1 1 1 "+std::to_string(W_BASTION)).c_str());g.huntNetUpdate(.1f);check("host-owned Hunter reload ignores obsolete Overdrive state",hunterAmmo.reloading&&std::fabs(hunterAmmo.reload.t-.1f)<.001f);
    reset();g.hunt.hunterId=1;g.thermalEnabled=true;const Vec3 visible=g.hunt.find(3)->pos;check("forced thermal flag cannot highlight a Hunt Survivor",g.huntHeat(3,visible)==0);g.hunt.find(3)->jamUntil=g.hunt.clock+2;check("Technician jam suppresses rendered thermal heat",g.huntHeat(3,visible)==0);g.hunt.clock+=2.1f;check("expired interference cannot restore removed Hunt thermal",g.huntHeat(3,visible)==0);
    reset();g.pvpSyncVitals(2);check("canonical PvP vitals preserve Hunter 2000HP and300armor",g.pvpm.find(2)->health==2000&&g.pvpm.find(2)->armor==300);
    check("Hunter damage absorbs75percent through armor",g.pvpDamage(1,2,100,false,{},0)&&std::fabs(g.pvpm.find(2)->health-1975)<.01f&&std::fabs(g.pvpm.find(2)->armor-225)<.01f);
    g.hunt.phase=HUNT_PREPARATION;float hp=g.pvpm.find(1)->health;check("preparation blocks enemy damage",!g.pvpDamage(2,1,90,false,{},11)&&g.pvpm.find(1)->health==hp);check("Hunter preparation disables actions and movement",!g.huntCanAct(2)&&g.huntMoveScale(2)==0);g.hunt.phase=HUNT_ACTIVE;
    check("first fatal real damage creates a damageable downed body",g.pvpDamage(2,1,150,false,{},11)&&g.hunt.find(1)->status==HUNT_DOWNED&&g.pvpm.find(1)->health==30&&g.pvpm.find(1)->alive&&g.pvpm.find(1)->deaths==0);
    check("downed actors cannot fire and crawl at bounded speed",!g.huntCanAct(1)&&g.huntMoveScale(1)==g.hunt.rules.crawlSpeed);
    check("finishing damage creates exactly one permanent death",g.pvpDamage(2,1,50,false,{},11)&&g.hunt.find(1)->status==HUNT_ELIMINATED&&!g.pvpm.find(1)->alive&&g.pvpm.find(1)->deaths==1&&g.pvpm.find(1)->respawnAt<0);
    check("duplicate finishing damage cannot add a second death",!g.pvpDamage(2,1,50,false,{},11)&&g.pvpm.find(1)->deaths==1);
    reset();g.hunt.find(1)->revivesUsed=1;g.pvpDamage(2,1,150,false,{},11);
    check("eliminated owner cannot fire a direct shot",g.hunt.find(1)->status==HUNT_ELIMINATED&&!g.pvpDamage(1,2,100,false,{},0));
    check("an already-launched host grenade still damages Hunter after its owner dies",g.pvpDamage(1,2,100,false,{},PVP_FRAG_WEAPON)&&g.pvpm.find(2)->health==1975&&g.pvpm.find(2)->armor==225);
    g.hunt.phase=HUNT_PREPARATION;check("delayed grenade damage still obeys Hunt phase protection",!g.pvpDamage(1,2,100,false,{},PVP_FRAG_WEAPON));
    reset();g.pvpm.find(1)->health=30;g.pvpTickVitals(60);check("Hunt does not inherit ordinaryPvP regeneration",g.pvpm.find(1)->health==30);check("ordinary healing pickups cannot bypass finite Hunt supplies",!g.pvpPickupVitals(1,1,0)&&g.pvpm.find(1)->health==30);
    reset();g.hunt.phase=HUNT_PREPARATION;auto input=[&](int id,int seq,int action,int target=-1){
        std::string request="MI U 61 1 "+std::to_string(seq)+" "+std::to_string(action)+" "+std::to_string(target);
        if(action==HUNT_ROTATE)if(const auto* actor=g.hunt.find(id))request+=' '+std::to_string(actor->propChangedAt);
        g.huntInput(id,request);
    };
    input(1,1,HUNT_SELECT_CLASS,HUNT_MEDIC);check("preparation class selection issues correct finite medical kit",g.hunt.find(1)->klass==HUNT_MEDIC&&g.hunt.find(1)->healCharges==2&&g.hunt.find(1)->classLocked);
    auto before=g.huntNet.shooters[1].ammo[7].reserve;input(1,2,HUNT_SELECT_CLASS,HUNT_ASSAULT);check("repeated class changes cannot replenish equipment",g.hunt.find(1)->klass==HUNT_MEDIC&&g.huntNet.shooters[1].ammo[7].reserve==before);
    g.hunt.phase=HUNT_ACTIVE;g.pvpm.find(3)->health=40;input(1,3,HUNT_HEAL,3);check("Medic spends one charge to heal nearby ally",g.hunt.find(1)->healCharges==1&&g.pvpm.find(3)->health==75);input(1,3,HUNT_HEAL,3);check("duplicate class input is rejected",g.hunt.find(1)->healCharges==1&&g.pvpm.find(3)->health==75);
    reset();const int legacyEvent=g.hunt.event;int request=1;
    for(int action:{HUNT_THERMAL,HUNT_EMP,HUNT_SHOCK,HUNT_OVERDRIVE,HUNT_CLASS_ABILITY,HUNT_DISGUISE})input(2,request++,action);
    check("forged removed Hunter abilities have no effect",g.hunt.thermalUntil==0&&g.hunt.thermalReady==0&&g.hunt.empReady==0&&g.hunt.shockReady==0&&g.hunt.overdriveUntil==0&&g.hunt.event==legacyEvent&&g.hunt.find(1)->empUntil==0&&g.hunt.find(1)->disorientedUntil==0&&g.hunt.find(2)->prop==-1&&g.huntMoveScale(2)==.75f);
    reset();g.hunt.find(1)->moving=true;g.hunt.find(3)->moving=false;g.hunt.find(1)->pos={3,7,-7};g.hunt.find(3)->pos={125,3,73};g.hunt.find(3)->prop=huntPropKinds(g.mapIndex).front();g.hunt.find(3)->jamUntil=200;input(2,1,HUNT_SCAN);
    auto areas=g.huntContacts(2);
    check("scan finds moving human and distant stationary jammed prop",areas.size()==2&&g.hunt.scanCharges==5&&g.hunt.scanUntil==67&&g.hunt.find(2)->scanAttempts==1&&g.hunt.find(2)->scanSuccesses==1);
    check("scan reveals only 24m area centers without exact altitude",areas.size()==2&&areas[0].radius==12&&length2(areas[0].pos-Vec3(12,0,-12))<.001f&&length2(areas[1].pos-Vec3(132,0,84))<.001f);
    g.hunt.find(1)->pos={70,0,70};g.hunt.find(3)->pos={190,0,190};g.hunt.evidenceAt(1,HUNT_NOISE_SHOT,{70,0,70});const auto frozen=g.huntContacts(2);
    check("area snapshot neither follows targets nor gains gunfire contacts",frozen.size()==areas.size()&&length2(frozen[0].pos-areas[0].pos)<.001f&&length2(frozen[1].pos-areas[1].pos)<.001f&&g.hunt.evidence.empty());
    input(2,1,HUNT_SCAN);input(2,2,HUNT_SCAN);check("duplicate or overlapping scan requests cannot spend another charge",g.hunt.scanCharges==5&&g.hunt.find(2)->scanAttempts==1);
    g.hunt.clock+=6;check("scanner hides snapshots exactly at their expiry",g.huntContacts(2).empty());
    for(int use=1;use<6;++use){input(2,use+2,HUNT_SCAN);g.hunt.clock+=HUNT_SCAN_SECONDS;}
    input(2,8,HUNT_SCAN);
    check("exactly six scans are accepted and a seventh is rejected",g.hunt.scanCharges==0&&g.hunt.find(2)->scanAttempts==6&&g.hunt.find(2)->scanSuccesses==6&&g.huntContacts(2).empty());
    g.hunt.tick(300,{});input(2,9,HUNT_SCAN);check("elapsed time and escalation never recharge scans",g.hunt.scanCharges==0&&g.hunt.find(2)->scanAttempts==6);
    reset();input(1,1,HUNT_SCAN);g.hunt.phase=HUNT_PREPARATION;input(2,1,HUNT_SCAN);check("non-Hunter and preparation scans cannot spend the fresh match budget",g.hunt.scanCharges==6&&g.hunt.find(1)->scanAttempts==0&&g.hunt.find(2)->scanAttempts==0);
    reset();g.huntApplyLoadout(1);auto& survivor=*g.hunt.find(1);auto& vital=*g.pvpm.find(1);const int primary=huntKit(false,survivor.klass).primary;g.weapons[primary].mag=7;g.weapons[primary].reserve=11;g.huntNet.shooters[1].ammo[primary].mag=7;g.huntNet.shooters[1].ammo[primary].reserve=11;vital.health=g.player.health=73;g.player.yaw=.73f;g.weapons[primary].reloading=true;g.huntNet.shooters[1].ammo[primary].reloading=true;g.cooking=true;g.cookT=.2f;g.throwTimer=.2f;queuePush(g.actQueue,QA_GRENADE);survivor.reconUntil=90;const int chargesBefore=survivor.abilityCharges;
    input(1,1,HUNT_DISGUISE);const int firstProp=survivor.prop;const float fixedYaw=survivor.propYaw;
    check("X gives an escaper a map-authored prop and fixed initial yaw",huntPropValid(g.mapIndex,firstProp)&&std::fabs(fixedYaw-.73f)<.001f&&survivor.propChangedAt==61&&std::fabs(survivor.propReady-61.8f)<.001f);
    check("transformation cancels reload and queued throws without changing ammunition",!g.weapons[primary].reloading&&!g.huntNet.shooters[1].ammo[primary].reloading&&!g.cooking&&g.cookT==0&&g.throwTimer==0&&g.actQueue.kind==QA_NONE&&g.weapons[primary].mag==7&&g.weapons[primary].reserve==11);
    check("disguising stows an active recon drone without refunding its charge",survivor.reconUntil==0&&survivor.abilityCharges==chargesBefore);
    input(1,1,HUNT_DISGUISE);input(1,2,HUNT_DISGUISE);check("duplicate and rapid disguise requests cannot bypass transform cooldown",survivor.prop==firstProp&&survivor.propChangedAt==61);
    g.player.yaw=2;survivor.pos={5,0,2};g.hunt.clock+=.81f;input(1,3,HUNT_DISGUISE);
    check("X returns a moving prop to a human without replenishing health or ammo",survivor.prop==-1&&survivor.lastProp==firstProp&&vital.health==73&&g.player.health==73&&g.weapons[primary].mag==7&&g.weapons[primary].reserve==11&&g.huntNet.shooters[1].ammo[primary].mag==7&&g.huntNet.shooters[1].ammo[primary].reserve==11&&survivor.propYaw==fixedYaw);
    g.hunt.clock+=.81f;input(1,4,HUNT_DISGUISE);check("the next prop is different from the previous disguise",huntPropValid(g.mapIndex,survivor.prop)&&survivor.prop!=firstProp&&std::fabs(survivor.propYaw-2)<.001f);
    const int currentProp=survivor.prop;g.hunt.clock+=.81f;g.huntInput(1,"MI U 60 1 5 10 -1");g.huntInput(1,"MI U 61 2 5 10 -1");input(1,5,HUNT_DISGUISE,999);
    check("wrong epoch life and forged requested prop cannot change disguise",survivor.prop==currentProp);
    const auto sameAngle=[](float a,float b){return std::fabs(std::remainder(a-b,2*PI))<.002f;};
    reset();g.clearGameplayInput();g.player.yaw=.73f;g.huntSendInput(HUNT_DISGUISE);
    const float turnStart=g.hunt.find(1)->propYaw,turnChanged=g.hunt.find(1)->propChangedAt,turnReady=g.hunt.find(1)->propReady;
    const int turnForm=g.hunt.find(1)->prop,turnEvent=g.hunt.event,turnAmmo=g.weapons[g.curWeapon].mag,turnScans=g.hunt.scanCharges;
    const float turnHealth=g.player.health;g.hunt.dirty=false;
    g.huntRotateLocal(1.25f,.016f);
    check("ordinary mouse look keeps a disguised object at its chosen heading",sameAngle(g.hunt.find(1)->propYaw,turnStart));
    g.mouseDown[1]=true;g.huntRotateLocal(0,.016f);
    check("holding aim without mouse movement never snaps the prop toward the camera",sameAngle(g.hunt.find(1)->propYaw,turnStart));
    float expectedTurn=turnStart;
    for(int frame=0;frame<40;++frame){g.hunt.clock+=.016f;g.huntRotateLocal(.41f,.016f);expectedTurn=std::remainder(expectedTurn+.41f,2*PI);}
    g.mouseDown[1]=false;g.huntRotateLocal(0,.016f);
    check("held aim rotates through multiple full turns and release retains an arbitrary angle",sameAngle(g.hunt.find(1)->propYaw,expectedTurn));
    g.mouseDown[1]=true;
    for(int frame=0;frame<43;++frame){g.hunt.clock+=.016f;g.huntRotateLocal(-.37f,.016f);expectedTurn=std::remainder(expectedTurn-.37f,2*PI);}
    g.mouseDown[1]=false;g.huntRotateLocal(0,.016f);
    check("reverse rotation crosses the angle wrap without a ninety-degree restriction",sameAngle(g.hunt.find(1)->propYaw,expectedTurn));
    const float lockedTurn=g.hunt.find(1)->propYaw;g.huntRotateLocal(-1.7f,.1f);
    check("releasing aim locks the prop while subsequent free look stays independent",sameAngle(g.hunt.find(1)->propYaw,lockedTurn));
    check("rotation preserves the disguise cooldown resources and event stream",g.hunt.find(1)->prop==turnForm&&g.hunt.find(1)->propChangedAt==turnChanged&&g.hunt.find(1)->propReady==turnReady&&g.hunt.event==turnEvent&&!g.hunt.dirty&&g.weapons[g.curWeapon].mag==turnAmmo&&g.player.health==turnHealth&&g.hunt.scanCharges==turnScans);
    g.mouseDown[0]=g.mouseDown[1]=true;g.aiming=true;g.adsT=.5f;g.updateWeapons(.016f);
    check("disguised weapon suppression preserves held rotation without allowing ADS or fire",g.mouseDown[1]&&!g.mouseDown[0]&&!g.aiming&&g.adsT==0&&g.weapons[g.curWeapon].mag==turnAmmo);
    g.clearGameplayInput();g.mouseDown[1]=true;g.mouseDX=120;const float cameraBefore=g.player.yaw,propBefore=g.hunt.find(1)->propYaw;g.updatePlayer(.016f);
    const float actualMouseTurn=g.player.yaw-cameraBefore;g.mouseDown[1]=false;g.huntRotateLocal(0,.016f);
    check("the real mouse-look update routes its relative yaw into held prop rotation",std::fabs(actualMouseTurn)>.01f&&sameAngle(g.hunt.find(1)->propYaw,propBefore+actualMouseTurn));
    reset();g.clearGameplayInput();g.player.yaw=0;input(1,1,HUNT_DISGUISE);g.hunt.dirty=false;const int authorityEvent=g.hunt.event;
    input(1,2,HUNT_ROTATE,1234);
    check("host accepts an arbitrary milliradian prop heading without a transform event",sameAngle(g.hunt.find(1)->propYaw,1.234f)&&g.hunt.event==authorityEvent&&!g.hunt.dirty);
    input(1,2,HUNT_ROTATE,-2000);g.huntInput(1,"MI U 60 1 99 11 2000 61");g.huntInput(1,"MI U 61 2 99 11 2000 61");
    input(1,3,HUNT_ROTATE,3143);input(1,4,HUNT_ROTATE,-3143);input(1,5,HUNT_ROTATE,999999);
    check("duplicate wrong-epoch wrong-life and out-of-range rotations leave authority unchanged",sameAngle(g.hunt.find(1)->propYaw,1.234f));
    input(1,6,HUNT_ROTATE,-3142);const float edgeTurn=g.hunt.find(1)->propYaw;
    check("rounded endpoints normalize to the snapshot-safe signed angle range",sameAngle(edgeTurn,-3.142f)&&std::fabs(edgeTurn)<=PI);
    g.hunt.clock+=1;input(1,7,HUNT_DISGUISE);input(1,8,HUNT_ROTATE,2500);
    check("human escapers cannot rotate a stowed disguise",g.hunt.find(1)->prop<0&&sameAngle(g.hunt.find(1)->propYaw,edgeTurn));
    g.hunt.clock+=1;input(1,9,HUNT_DISGUISE);const float newerTurn=g.hunt.find(1)->propYaw;input(1,8,HUNT_ROTATE,-1000);
    check("a delayed rotation from the previous form cannot rotate a newer disguise",sameAngle(g.hunt.find(1)->propYaw,newerTurn));
    input(2,1,HUNT_ROTATE,1000);input(3,1,HUNT_ROTATE,1000);
    check("Hunter and undisguised teammate rotation requests have no effect",g.hunt.find(2)->propYaw==0&&g.hunt.find(3)->propYaw==0);
    g.hunt.find(1)->connected=false;input(1,10,HUNT_ROTATE,1800);g.hunt.find(1)->connected=true;
    check("disconnected escapers cannot change their last accepted heading",sameAngle(g.hunt.find(1)->propYaw,newerTurn));
    g.hunt.fatal(1);input(1,11,HUNT_ROTATE,2000);
    check("downing clears orientation and rejects further rotation",g.hunt.find(1)->status==HUNT_DOWNED&&g.hunt.find(1)->prop<0&&g.hunt.find(1)->propYaw==0);
    g.hunt.fatal(1);input(1,12,HUNT_ROTATE,-2000);
    check("eliminated escapers cannot rotate or restore a disguise",g.hunt.find(1)->status==HUNT_ELIMINATED&&g.hunt.find(1)->prop<0&&g.hunt.find(1)->propYaw==0);
    reset();g.clearGameplayInput();g.player.yaw=0;input(1,1,HUNT_DISGUISE);const float firstFormToken=g.hunt.find(1)->propChangedAt;
    input(1,3,HUNT_ROTATE,1700);g.hunt.clock+=1;input(1,2,HUNT_DISGUISE);
    check("a newer angle packet cannot suppress an earlier reliable human-form request",g.hunt.find(1)->prop<0&&g.hunt.find(1)->request==2);
    g.hunt.clock+=1;input(1,4,HUNT_DISGUISE);const float laterFormYaw=g.hunt.find(1)->propYaw;
    g.huntInput(1,"MI U 61 1 5 11 -1900 "+std::to_string(firstFormToken));
    check("even a later-sequenced stale angle cannot rotate a different disguise generation",g.hunt.find(1)->prop>=0&&sameAngle(g.hunt.find(1)->propYaw,laterFormYaw));
    input(1,6,HUNT_ROTATE,-1900);
    check("the current disguise generation still accepts a valid angle after stale input",sameAngle(g.hunt.find(1)->propYaw,-1.9f));
    reset();auto& localTurn=*g.hunt.find(1);auto& remoteTurn=*g.hunt.find(3);
    localTurn.prop=remoteTurn.prop=HD_CHAIR;localTurn.propYaw=.2f;localTurn.propVisualYaw=-.9f;localTurn.propVisualValid=true;
    remoteTurn.propYaw=-3.1f;remoteTurn.propVisualYaw=3.1f;remoteTurn.propVisualValid=true;
    const float wrapDistance=std::fabs(std::remainder(remoteTurn.propYaw-remoteTurn.propVisualYaw,2*PI));
    huntAdvancePropVisuals(g.hunt,1,true,.016f);
    check("remote prop presentation takes the short path across the signed-angle boundary",remoteTurn.propVisualYaw>3.1f&&std::fabs(std::remainder(remoteTurn.propYaw-remoteTurn.propVisualYaw,2*PI))<wrapDistance&&remoteTurn.propYaw==-3.1f);
    check("remote interpolation leaves a locally predicted object heading untouched",localTurn.propVisualYaw==-.9f&&localTurn.propYaw==.2f);
    for(int frame=0;frame<64;++frame)huntAdvancePropVisuals(g.hunt,1,false,.016f);
    check("an observer without local prediction keeps both object headings up to date",sameAngle(localTurn.propVisualYaw,localTurn.propYaw)&&sameAngle(remoteTurn.propVisualYaw,remoteTurn.propYaw));
    remoteTurn.status=HUNT_DOWNED;huntAdvancePropVisuals(g.hunt,1,false,.016f);
    check("a removed disguise cannot retain a stale rendered rotation",!remoteTurn.propVisualValid&&localTurn.propVisualValid);
    for(int mapId:{4,11,22,24}){
        reset();g.mapIndex=mapId;g.huntRotation.random=0x1aceb00cu;const auto kinds=huntPropKinds(mapId);std::set<int> seen;
        bool transforms=true;int last=-1,seq=0;
        for(int turn=0;turn<512;++turn){
            g.hunt.clock+=HUNT_PROP_COOLDOWN+.01f;input(1,++seq,HUNT_DISGUISE);const auto* actor=g.hunt.find(1);
            transforms=transforms&&huntPropValid(mapId,actor->prop)&&actor->prop!=last;
            seen.insert(actor->prop);last=actor->prop;
            g.hunt.clock+=HUNT_PROP_COOLDOWN+.01f;input(1,++seq,HUNT_DISGUISE);
            transforms=transforms&&g.hunt.find(1)->prop==-1;
        }
        logLine("[hunt-game] map=%d random disguises reached=%u available=%u",mapId,(unsigned)seen.size(),(unsigned)kinds.size());
        check("real X requests reach every one of24 map props without an immediate repeat",transforms&&kinds.size()>=24&&seen.size()==kinds.size());
    }
    reset();g.colliders.push_back({{-2,1.4f,-2},{2,1.6f,2}});g.buildCollisionGrid();input(1,1,HUNT_DISGUISE);check("transform requires full standing headroom",g.hunt.find(1)->prop==-1&&g.hunt.find(1)->propReady==0);
    reset();g.colliders.push_back({{.15f,0,-2},{.25f,2,2}});g.buildCollisionGrid();input(1,1,HUNT_DISGUISE);check("transform refuses when even the smallest prop footprint overlaps nearby cover",g.hunt.find(1)->prop==-1);
    reset();g.player.mantleT=.2f;input(1,1,HUNT_DISGUISE);g.player.mantleT=0;g.trav.onLadder=0;input(1,2,HUNT_DISGUISE);g.trav.onLadder=-1;g.hunt.find(1)->pos.y=1;input(1,3,HUNT_DISGUISE);check("mantling climbing and airborne players cannot transform",g.hunt.find(1)->prop==-1);
    reset();g.hunt.phase=HUNT_PREPARATION;input(1,1,HUNT_DISGUISE);const int classBefore=g.hunt.find(1)->klass;input(1,2,HUNT_SELECT_CLASS,HUNT_MEDIC);check("forged class selection cannot replace a disguised escaper loadout",g.hunt.find(1)->prop>=0&&g.hunt.find(1)->klass==classBefore&&!g.hunt.find(1)->classLocked);
    reset();g.hunt.find(1)->klass=HUNT_MEDIC;g.hunt.find(1)->healCharges=2;g.pvpm.find(3)->health=40;input(1,1,HUNT_DISGUISE);input(1,2,HUNT_HEAL,3);g.hunt.find(3)->status=HUNT_DOWNED;input(1,3,HUNT_HOLD_REVIVE,3);check("disguised requests cannot heal or start a rescue",g.hunt.find(1)->healCharges==2&&g.pvpm.find(3)->health==40&&g.hunt.find(1)->holdTarget==-1);
    reset();input(1,1,HUNT_DISGUISE);const int classCharges=g.hunt.find(1)->abilityCharges;input(1,2,HUNT_CLASS_ABILITY);check("disguised requests cannot activate class equipment",g.hunt.find(1)->abilityCharges==classCharges&&g.hunt.find(1)->scoutUntil==0);
    reset();g.hunt.phase=HUNT_PREPARATION;input(1,1,HUNT_DISGUISE);check("escapers can disguise during the hiding phase",g.hunt.find(1)->prop>=0);g.hunt.fatal(1);g.hunt.clock+=1;input(1,2,HUNT_DISGUISE);check("downed escapers cannot transform or retain a disguise",g.hunt.find(1)->status==HUNT_DOWNED&&g.hunt.find(1)->prop==-1);
    reset();g.hunt.find(1)->klass=HUNT_RECON;g.hunt.find(1)->abilityCharges=2;input(1,1,HUNT_CLASS_ABILITY);
    auto reconVisible=[&](){const auto contacts=g.huntContacts(1);return std::any_of(contacts.begin(),contacts.end(),[](const HuntContact& c){return c.kind==7;});};
    check("Recon drone cannot scan before its physical launch finishes",!reconVisible());g.hunt.clock+=.8f;check("launched Recon drone detects Hunter with unobstructed sight",reconVisible());
    g.colliders.push_back({{-1,1.45f,-2},{3,1.65f,2}});g.buildCollisionGrid();check("Recon sensor stays below a low ceiling with its visible drone",reconVisible());
    g.colliders.push_back({{.4f,0,-2},{.6f,3,2}});g.buildCollisionGrid();check("Recon drone cannot scan through a solid wall",!reconVisible());
    reset();g.hunt.thermalUntil=80;g.colliders.push_back({{.4f,0,-2},{.6f,3,2}});g.buildCollisionGrid();const auto covered=g.huntContacts(2);check("Hunter thermal cannot observe Survivor through solid cover",std::none_of(covered.begin(),covered.end(),[](const HuntContact& c){return c.id==1&&c.kind==0;}));
    reset();g.hunt.sequence=7;for(int id=4;id<=8;id++){auto& q=g.pvpm.addPlayer(id,0,"SURVIVOR");q.life=1;g.hunt.admit(id);auto* h=g.hunt.find(id);h->status=HUNT_ALIVE;h->admitted=true;h->pos={float(id*29),0,float(id*-27)};}
    for(auto& p:g.hunt.players)if(!g.hunt.hunter(p.id)){p.prop=HD_PAINT_CANS;p.lastProp=p.prop;p.propYaw=3.141f;p.propChangedAt=60.99f;p.propReady=61.79f;p.reconUntil=p.jamUntil=7199.9f;}
    input(2,1,HUNT_SCAN);const auto snapshot=g.huntSnapshot(2);const auto survivorSnapshot=g.huntSnapshot(1);
    check("full eight-player private snapshots carry all seven area contacts within transport",g.huntContacts(2).size()==7&&snapshot.size()<=1000&&survivorSnapshot.size()<=1000);check("survivor snapshot does not inherit Hunter area contacts",survivorSnapshot.size()<snapshot.size());
    // Large legal identities, late clocks and coordinates must not silently
    // remove contacts or produce a packet rejected by the bounded transport.
    g.hunt.clock=3590;g.hunt.phaseLeft=10;g.hunt.rules.active=3300;g.hunt.scanCharges=0;g.hunt.scanUntil=3596;g.hunt.find(2)->scanAttempts=6;g.hunt.find(2)->scanSuccesses=6;
    for(auto& p:g.hunt.players){if(!g.hunt.hunter(p.id)){p.propChangedAt=3589.9f;p.propReady=3590.7f;p.propYaw=-3.141f;}p.id+=1000000;}
    g.hunt.hunterId+=1000000;for(auto& c:g.hunt.scanContacts){c.id+=1000000;c.pos.x=9996;c.pos.z=-9996;c.until=3596;}
    check("maximum-area packet retains seven contacts with large IDs and late-match times",g.huntContacts(g.hunt.hunterId).size()==7&&g.huntSnapshot(g.hunt.hunterId).size()<=1000);
    // Exercise the actual serializer at accepted field limits, including
    // roster identities much longer than those in an ordinary eight-peer LAN.
    g.hunt.players.clear();g.hunt.scanContacts.clear();g.hunt.epoch=g.hunt.sequence=g.hunt.event=std::numeric_limits<int>::max();g.hunt.hunterId=std::numeric_limits<int>::max();g.hunt.phase=HUNT_EXTRACTION;g.hunt.clock=3599.12f;g.hunt.phaseLeft=.88f;g.hunt.extractionPoint={999.123f,99.123f,-999.123f};g.hunt.scanUntil=g.hunt.clock+6;
    auto& maxRules=g.hunt.rules;maxRules.downedHealth=maxRules.bleedSeconds=maxRules.reviveSeconds=maxRules.medicReviveSeconds=maxRules.extractionRadius=maxRules.extractionVertical=maxRules.classCooldown=maxRules.medicHeal=maxRules.trapDamage=maxRules.trapRadius=3600;
    for(int i=0;i<8;i++){HuntPlayer p;p.id=g.hunt.hunterId-i;p.status=HUNT_ALIVE;p.admitted=true;p.klass=HUNT_RECON;p.revivesUsed=1;p.reconUntil=p.jamUntil=7199.9f;p.abilityCharges=p.healCharges=6;p.bleed=7200;p.reviveProgress=p.extractProgress=.9999f;p.reviver=g.hunt.hunterId-1;p.classReady=p.empUntil=p.disorientedUntil=p.scoutUntil=p.protectionUntil=7199.9f;p.classLocked=true;p.survival=p.undetected=p.damageDealt=p.damageReceived=10000000;p.revives=p.eliminations=p.traps=p.recon=p.extractions=10000;
        if(i){p.prop=HD_PAINT_CANS;p.propChangedAt=g.hunt.clock-.001f;p.propReady=p.propChangedAt+.8f;p.propYaw=-3.14159f;g.hunt.scanContacts.push_back({p.id,HUNT_NOISE_SCAN+1,{49980,0,-49980},g.hunt.scanUntil,12});}else p.scanAttempts=p.scanSuccesses=6;
        g.hunt.players.push_back(p);
    }
    const auto maxHunterPacket=g.huntSnapshot(g.hunt.hunterId),maxSurvivorPacket=g.huntSnapshot(g.hunt.hunterId-1);std::string maxRuleError;
    logLine("[hunt-game] maximum snapshot Hunter=%u Survivor=%u bytes",(unsigned)maxHunterPacket.size(),(unsigned)maxSurvivorPacket.size());
    check("maximum accepted identities configuration statistics and seven disguises fit complete HU packets",huntValidateRules(maxRules,maxRuleError)&&g.huntContacts(g.hunt.hunterId).size()==7&&maxHunterPacket.size()<=1000&&maxSurvivorPacket.size()<=1000);
    reset();auto kit=huntKit(false,g.hunt.find(1)->klass);g.huntNet.shooters[1].ammo[kit.primary].reserve=3;g.pvpm.find(1)->vitalSeq=900;g.huntTeleport(1,{{5,0,0},0},true);check("revive teleport increments life without refilling finite ammo",g.pvpm.find(1)->life==2&&g.huntNet.shooters[1].ammo[kit.primary].reserve==3);
    const bool keptVitalOrder=g.pvpm.find(1)->vitalSeq==900;const bool damageAfterLife=g.pvpDamage(2,1,10,false,{1,1,0},11);check("new-life damage remains newer than every previous-life health update",keptVitalOrder&&damageAfterLife&&g.pvpm.find(1)->vitalSeq==901&&g.pvpm.find(1)->health==90&&g.player.health==90);
    reset();g.pvpDamage(1,2,g.huntMaxHealth(2)+g.huntMaxArmor(2),false,{},0);check("actual Hunter damage death establishes Survivor outcome",g.hunt.outcome==HUNT_HUNTER_DEAD&&g.hunt.winner==0&&!g.pvpm.find(2)->alive);
    g.pvpm.over=true;g.pvpPost=PvpPostMatch();g.pvpPost.open=true;g.pvpPost.epoch=g.pvpm.epoch;g.pvpPost.age=1;g.pvpPost.lobby.maps={11,4};g.pvpPost.lobby.add(1,0);g.clearGameplayInput();g.pressed[VK_RETURN]=g.pressed['2']=true;g.pvpPostInput();
    check("Hunt result stage keeps ready usable and ignores hidden map votes",g.huntResultActive()&&g.pvpPost.lobby.p[0].ready&&g.pvpPost.lobby.p[0].vote==-1);
    g.clearGameplayInput();g.pvpPost.age=6;g.pressed['2']=true;g.pvpPostInput();g.clearGameplayInput();
    check("Hunt result stage restores map voting and ready confirmation afterward",!g.huntResultActive()&&g.pvpPost.lobby.p[0].vote==1&&!g.pvpPost.lobby.p[0].ready);
    g.pvpStop();g.state=ST_MENU;g.mu.page=PG_MODES;g.mu.modeReturn=PG_PLAY;g.menuActivate(500+PVP_HUNT);
    std::vector<MenuRow> rows;g.menuBuildRows(rows);auto row=[&](int id){return std::any_of(rows.begin(),rows.end(),[&](const MenuRow& r){return r.id==id;});};
    check("direct Hunt mode card opens the authored scenario setup",g.mu.page==PG_PLAY&&g.gameMode==MODE_DEATHMATCH&&g.pvpSel==PVP_HUNT&&g.mapIndex==huntDefaultMap());
    check("Hunt setup exposes class choice without manual teams, perks or bots",row(RID_HUNTCLASS)&&!row(RID_TEAM)&&!row(RID_PERK)&&!row(RID_BOTS));
    bool scenarios=true;g.mu.mapReturn=PG_PLAY;
    for(int map:{4,11,22,24}) {
        g.mu.page=PG_MAPS;rows.clear();g.menuBuildRows(rows);
        scenarios&=row(RID_MAP0+map);
        g.menuActivate(RID_MAP0+map);
        scenarios&=g.mapIndex==map&&g.mu.page==PG_PLAY&&huntMapFor(g.mapIndex)!=nullptr;
    }
    check("all four authored Hunt scenarios can be browsed and selected including campaign bunker",scenarios);
    g.pvpStop();g.mu.mapReturn=PG_PLAY;g.menuActivate(RID_MAP0+22);check("Hunt map selection opens its otherwise hidden Blackwater scenario",g.mapIndex==22&&g.mu.page==PG_PLAY);
    g.menuActivate(RID_MAP0);check("Hunt map selection rejects unauthored maps",g.mapIndex==22);
    g.pvpStop();g.mapIndex=0;check("unsupported maps cannot bypass the authored Hunt deployment gate",!g.pvpStart(PVP_HUNT)&&!g.huntOn());
    // PROP PANIC repair: aim-to-copy, direct swap, scan pool, prop radius, spectate.
    reset();
    {
        auto* actor=g.hunt.find(1);int seq=0;
        auto copyNear=[&](int avoidKind)->const HuntFixture*{
            for(const auto& f:huntFixtures(g.mapIndex)){
                if(f.kind<HD_CRATE||f.kind==avoidKind)continue;
                actor->pos=f.pos+Vec3(2,0,0);g.pvpm.find(1)->pos=actor->pos;
                g.hunt.clock+=HUNT_PROP_COOLDOWN+.01f;input(1,++seq,HUNT_DISGUISE,f.kind);
                if(actor->prop==f.kind)return &f;
            }
            return nullptr;
        };
        const HuntFixture* first=copyNear(-1);
        check("aim-to-copy disguises as the aimed fixture kind with its heading",
              first&&std::fabs(std::remainder(actor->propYaw-first->yaw,2*PI))<.001f);
        if(first){
            const float changedAt=actor->propChangedAt;g.hunt.clock+=HUNT_PROP_COOLDOWN+.01f;
            input(1,++seq,HUNT_DISGUISE,first->kind);
            check("copying the object you already are is a no-op",actor->prop==first->kind&&actor->propChangedAt==changedAt);
            const HuntFixture* second=copyNear(first->kind);
            check("aim-to-copy swaps disguise directly without a human step",second&&actor->prop==second->kind);
            if(second){
                actor->pos={500,0,500};g.pvpm.find(1)->pos=actor->pos;g.hunt.clock+=HUNT_PROP_COOLDOWN+.01f;
                input(1,++seq,HUNT_DISGUISE,first->kind);
                check("copying a kind with no example nearby is rejected",actor->prop==second->kind);
            }
        }
    }
    reset();check("plain Hunt scan pool is six",huntScanPool(g.hunt)==HUNT_SCAN_CHARGES);
    g.hunt.propPanic=true;check("Prop Panic scan pool scales with props, not the Hunt six",huntScanPool(g.hunt)==3);
    {
        bool bounded=true,small=false;
        for(int kind:huntPropKinds(g.mapIndex)){const float r=huntPropRadius(kind);bounded=bounded&&r>=.18f&&r<=.53f;small=small||r<.36f;}
        check("prop movement radius is prop-sized and bounded",bounded&&small);
    }
    reset();g.clearGameplayInput();g.prt.spec.target=-1;g.huntSpectate(.016f);
    check("spectate follows an authoritative body instead of falling under the world",
          g.prt.camY>-10.f&&std::fabs(g.prt.camX-g.hunt.find(3)->pos.x)<.01f);
    failed+=runThermalTests(g);
    prog::g_prof=savedProfile;prog::g_profDirty=dirty;logLine("[hunt-game] RESULT failures=%d",failed);return failed;
}
