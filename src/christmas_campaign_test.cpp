#include "game.h"
#include <algorithm>
#include <cmath>
#include <sstream>

int runChristmasCampaignTests(Game& g){
    int pass=0,fail=0;auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[christmascampaign] %s %s",ok?"PASS":"FAIL",name);};
    g.pvpBotCount=1;g.botRoster.clear();g.pvpStart(PVP_CHRISTMAS);
    const int local=g.pvpLocalId();int santa=-1;for(const auto& p:g.christmas.players)if(p.id!=local)santa=p.id;
    if(santa<0){check("two-player campaign fixture",false);return fail;}
    auto setup=[&](){
        for(unsigned seed=1;seed<1000;++seed){ChristmasState s;s.reset(g.pvpm.epoch,seed);s.start({local,santa});if(s.santaId==santa){g.christmas=s;break;}}
        g.christmasRt=ChristmasRuntime();g.pvpAppliedLife=0;g.state=ST_PLAY;
        for(auto& p:g.pvpm.pl){p.life=0;p.vitalSeq=0;p.health=100;p.alive=true;p.protectUntil=0;}
        g.christmasReconcile();g.christmas.phase=CHRISTMAS_ACTIVE;g.christmas.phaseLeft=300;
        for(auto& p:g.pvpm.pl)p.protectUntil=0;g.spawnShield=0;
    };
    auto pose=[&](int id,Vec3 position){g.christmas.pose(id,position);if(auto* p=g.pvpm.find(id))p->pos=position;if(id==local)g.player.pos=position;};
    auto tick=[&](float seconds){while(seconds>0){float step=std::min(.025f,seconds);g.christmas.tick(step,[&](const Vec3& a,const Vec3& b){return g.lineOfSight(a,b);});g.christmasReconcile();g.christmasCombatUpdate(step);seconds-=step;}};
    auto request=[&](int kind,int index,Vec3 direction=Vec3(0,0,1)){const auto* cp=g.christmas.find(local);std::ostringstream line;line<<"MI CG "<<g.christmas.epoch<<' '<<cp->life<<' '<<g.christmas.stageSerial<<' '<<cp->lastRequest+1<<' '<<kind<<' '<<index<<' '<<direction.x<<' '<<direction.y<<' '<<direction.z;g.christmasRequest(local,line.str());return line.str();};
    auto siege=[&](){g.christmas.phaseLeft=.01f;tick(.025f);};
    setup();g.player.health=g.pvpm.find(local)->health=73;const int life=g.christmas.find(local)->life;
    siege();const auto* cookie=g.christmas.find(local);
    check("five-minute timeout transfers an unarrived survivor into the house",g.christmas.stage==CHRISTMAS_SIEGE&&christmasHouseContains(g.player.pos)&&!cookie->arrived&&cookie->score==0);
    check("stage transfer preserves identity health and life",cookie->id==local&&cookie->life==life&&g.pvpAppliedLife==life&&g.player.health==73&&g.pvpm.find(local)->health==73);
    check("Santa lands outside the front entrance with one indoor weapon",g.christmas.find(santa)->pos.y<1&&g.christmas.find(santa)->pos.z<CHRISTMAS_FINISH_Z&&g.pvpm.find(santa)->health==1000&&g.christmasWeaponAllowed(santa,0)&&!g.christmasWeaponAllowed(santa,W_RPG));
    check("preparation allows cookie movement and rejects damage",g.christmas.prepLeft>0&&!g.christmasMoveLocal(.025f)&&!g.pvpDamage(santa,local,22,false,g.christmas.find(santa)->pos,0));
    bool defensesBuilt=true;
    for(const auto& barrier:g.christmasStructures.barriers)
        defensesBuilt&=!barrier.empty()&&g.christmasStructures.items[barrier.front()].health>0;
    check("Siege starts with an armed Cookie, timber and all three defenses built",cookie->cookieGun==1&&cookie->materials>=2&&defensesBuilt);
    const float siegeClock=g.christmas.phaseLeft;tick(4);check("protected preparation does not consume the siege combat timer",std::fabs(g.christmas.phaseLeft-siegeClock)<.03f);
    for(int i=0;i<6;++i){pose(local,christmasGunPickups()[i].pos);const auto line=request(2,i);const int stock=g.christmas.find(local)->cookieReserve[christmasGunPickups()[i].gun-1];g.christmasRequest(local,line);check("a weapon station is collectible exactly once per cookie",(g.christmas.find(local)->lootMask&(1<<i))&&g.christmas.find(local)->cookieReserve[christmasGunPickups()[i].gun-1]==stock);}
    check("all three distinct guns have usable finite ammunition",g.christmas.find(local)->cookieOwned==7&&g.christmas.find(local)->cookieMag[0]==10&&g.christmas.find(local)->cookieMag[1]==16&&g.christmas.find(local)->cookieMag[2]==4);
    tick(4.1f);for(auto& p:g.pvpm.pl)p.protectUntil=0;pose(local,{0,0,546});pose(santa,{0,0,550});request(3,1);tick(.21f);
    pose(santa,{16,0,546});const bool covered=!g.lineOfSight({0,1.4f,546},{16,1.4f,546});request(0,0,{1,0,0});
    check("a cookie bullet cannot damage Santa through an intact house wall",covered&&g.pvpm.find(santa)->health==1000);
    tick(.35f);pose(santa,{0,0,550});
    const auto first=request(0,0);const float firstHp=g.pvpm.find(santa)->health;g.christmasRequest(local,first);
    check("a host-traced blaster bullet removes exactly sixty Santa health",firstHp==940&&g.pvpm.find(santa)->health==940);
    const int mag=g.christmas.find(local)->cookieMag[0];request(0,0);check("cooldown rejects another shot before recovery",g.christmas.find(local)->cookieMag[0]==mag&&g.pvpm.find(santa)->health==940);
    for(int hit=1;hit<16;++hit){tick(.35f);if(g.christmas.find(local)->cookieMag[0]==0){request(1,0);tick(1.51f);}request(0,0);}
    check("sixteen actual hits leave Santa alive on forty health",g.pvpm.find(santa)->health==40&&g.christmas.phase==CHRISTMAS_ACTIVE);
    tick(.35f);if(g.christmas.find(local)->cookieMag[0]==0){request(1,0);tick(1.51f);}request(0,0);
    check("seventeenth hit kills Santa for points without ending Siege",g.pvpm.find(santa)->health==0&&g.christmas.roundWinner==-1&&g.christmas.find(santa)->status==CHRISTMAS_RESPAWNING&&g.christmas.find(local)->kills==1);
    int killerId=0,victimId=0,method=0;bool headshot=false;
    const auto kill=pvpEncodeKill(local,santa,false,g.pvpm.epoch,1,true,CHRISTMAS_COOKIE_WEAPON);
    check("cookie gun final kill remains valid on the existing kill-feed wire",pvpDecodeKill(kill.c_str(),killerId,victimId,headshot,nullptr,nullptr,nullptr,&method)&&killerId==local&&victimId==santa&&method==CHRISTMAS_COOKIE_WEAPON);
    const int slainLife=g.christmas.find(santa)->life;tick(1.9f);
    check("Santa remains dead during the respawn countdown",!g.pvpm.find(santa)->alive);
    tick(.2f);check("Santa respawns outside while Siege keeps running",g.christmas.stage==CHRISTMAS_SIEGE&&g.christmas.find(santa)->life==slainLife+1&&g.pvpm.find(santa)->health==1000&&g.pvpm.find(santa)->alive&&length(g.pvpm.find(santa)->pos-christmasSantaGroundSpawn())<.01f);

    setup();siege();tick(8.1f);pose(local,{0,0,546});pose(santa,{0,0,550});for(auto& p:g.pvpm.pl)p.protectUntil=0;
    auto* cp=g.christmas.find(local);cp->arrived=true;cp->cookieOwned=7;cp->cookieGun=3;cp->cookieMag[2]=4;cp->cookieReserve[2]=12;
    request(0,0);check("marshmallow trigger creates a real projectile",g.christmas.marshmallows.size()==1&&g.pvpm.find(santa)->health==1000);tick(.2f);
    check("swept marshmallow direct impact deals sixty damage exactly once",g.christmas.marshmallows.empty()&&g.pvpm.find(santa)->health==940);tick(.2f);check("spent projectile cannot hit again",g.pvpm.find(santa)->health==940);
    ChristmasMarshmallow highShot;highShot.id=g.christmas.nextBall++;highShot.owner=local;highShot.life=g.christmas.find(local)->life;highShot.stageSerial=g.christmas.stageSerial;highShot.pos={0,64.9f,550};highShot.vel={0,38,0};g.christmas.marshmallows.push_back(highShot);
    tick(.025f);ChristmasState afterHighShot;g.christmas.seq=std::max(1,g.christmas.seq+1);
    check("upward marshmallows expire at map bounds without invalidating campaign snapshots",g.christmas.marshmallows.empty()&&christmasDecode(christmasEncode(g.christmas),g.christmas.epoch,afterHighShot));
    cp=g.christmas.find(local);cp->cookieMag[1]=16;request(3,2);tick(1.11f);request(0,0);
    check("repeater uses its own magazine and sixty-point damage path",cp->cookieMag[1]==15&&g.pvpm.find(santa)->health==880);
    g.player.health=g.pvpm.find(local)->health=61;g.christmas.phaseLeft=.01f;tick(.025f);
    check("siege timeout preserves both teams' health into the kingdom",g.christmas.stage==CHRISTMAS_KINGDOM&&g.player.health==61&&g.pvpm.find(santa)->health==880&&g.christmas.roundWinner==-1);
    check("kingdom strips cookie firearms and gives Santa only a pistol",g.christmas.find(local)->cookieGun==0&&g.christmas.marshmallows.empty()&&g.christmasWeaponAllowed(santa,W_DEAGLE)&&!g.christmasWeaponAllowed(santa,W_M4)&&!g.christmasWeaponAllowed(local,W_DEAGLE));
    check("wrong-stage powerful weapon reports cannot damage cookies",!g.pvpDamage(santa,local,999,false,{0,0,550},W_RPG)&&g.player.health==61);
    check("kingdom pistol has bounded twelve-point damage",g.pvpDamage(santa,local,999,false,{0,0,550},W_DEAGLE)&&g.player.health==49);
    pose(local,{0,0,960});tick(.025f);
    check("honey lake escape wins and prevents subsequent damage",g.christmas.escaped(local)&&g.christmas.roundWinner==0&&!g.pvpDamage(santa,local,999,false,{0,0,950},1));
    setup();siege();tick(8.1f);pose(local,{0,0,546});for(auto& p:g.pvpm.pl)p.protectUntil=0;
    for(int i=0;i<5;++i)g.pvpDamage(santa,local,22,false,{0,0,550},0);
    check("cookie death preserves the active timed Siege",g.christmas.find(local)->status==CHRISTMAS_RESPAWNING&&g.state==ST_DEAD&&g.christmas.roundWinner==-1&&g.christmas.phase==CHRISTMAS_ACTIVE);
    const int deadCookieLife=g.christmas.find(local)->life;tick(2.1f);
    check("cookie respawns inside on a new synchronized life",g.christmas.find(local)->life==deadCookieLife+1&&g.state==ST_PLAY&&g.player.health==100&&christmasHouseContains(g.player.pos)&&g.christmas.find(local)->cookieMag[0]==10);
    for(float defenderX:{0.f,-7.f,7.f}){
        setup();siege();tick(8.1f);pose(local,{defenderX,0,550});g.pvpm.find(local)->protectUntil=100000;
        for(int i=0;i<600&&g.christmas.find(santa)->pos.z<542;++i){g.gameTime+=.05f;g.christmasGroundBots(.05f);tick(.05f);}
        const auto at=g.christmas.find(santa)->pos;
        check(defenderX<0?"offline Santa enters through the real doorway when a cookie hides on the left":defenderX>0?"offline Santa enters through the real doorway when a cookie hides on the right":"offline Santa physically breaches the front door and enters on foot",at.z>541&&at.y<1&&std::fabs(at.x)<3);
    }
    pose(local,{0,0,522});
    for(int i=0;i<160&&g.christmas.find(santa)->pos.z>526;++i){g.gameTime+=.05f;g.christmasGroundBots(.05f);tick(.05f);}
    check("Santa can leave the breached doorway to pursue a courtyard cookie",g.christmas.find(santa)->pos.z<526&&g.christmas.find(santa)->pos.y<1);
    setup();
    bool botsAdded=true;
    auto addBot=[&](){
        const int id=g.msAddBot(matchset::PICK_RANDOM,matchset::SKILL_NORMAL);
        const auto* bot=g.christmas.find(id);
        const bool admitted=id>0&&bot&&bot->bot&&g.christmas.alive(id)&&g.pvpm.find(id);
        if(id>0)g.msRemoveBot(id);
        return admitted;
    };
    botsAdded &= addBot();
    siege();botsAdded &= addBot();tick(8.1f);
    g.pvpm.find(local)->protectUntil=100000;
    auto checkRegen=[&](const char* name){
        auto* body=g.pvpm.find(local);body->health=g.player.health=40;body->lastDamage=0;
        for(int i=0;i<150;++i)g.christmasUpdate(.025f);
        const bool delayed=g.player.health==40;
        for(int i=0;i<80;++i)g.christmasUpdate(.025f);
        check(name,delayed&&g.player.health>55&&g.player.health<68&&g.player.health==body->health);
    };
    checkRegen("Siege Cookies regenerate after four seconds without damage");
    g.christmas.phaseLeft=.01f;tick(.025f);botsAdded &= addBot();
    checkRegen("Cookie Land continues the same host-authoritative Cookie regeneration");
    check("Match Settings can add a living bot in each Christmas stage",botsAdded);
    g.pvpStop();logLine("[christmascampaign] ---- %d pass, %d fail ----",pass,fail);return fail;
}
