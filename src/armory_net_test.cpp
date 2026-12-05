#include "game.h"
#include "armory_net.h"
#include <cmath>
#include <cstdio>

int runArmoryNetTests(Game&) {
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[armory-net-test] %s %s",ok?"PASS":"FAIL",name);};
    auto same=[](const armory::WeaponConfig& a,const armory::WeaponConfig& b){return netArmoryEncode(a)==netArmoryEncode(b);};
    armory::WeaponConfig stock,build;
    build.attachments={armory::ACOG,armory::SUPPRESSOR,armory::LONG_BARREL,armory::FOREGRIP,armory::EXTENDED_MAG,armory::STABLE_STOCK,armory::SOFT_POINT_AMMO};
    build.skin=2;build.charm=1;build.stickers={1,2,3,4};
    const std::string token=netArmoryEncode(build);
    armory::WeaponConfig decoded;
    check("all seven slots, skin, charm and four stickers round-trip in 28 characters",token.size()==ARMORY_NET_TOKEN_SIZE&&netArmoryDecode(token,decoded)&&same(build,decoded));
    const auto untouched=decoded;
    check("malformed lengths and non-hex tokens fail without changing output",!netArmoryDecode(token+"0",decoded)&&!netArmoryDecode(token.substr(1),decoded)&&!netArmoryDecode(std::string(28,'z'),decoded)&&same(decoded,untouched));
    std::string bad=token;bad.replace(2,2,"05");
    check("muzzle ID in optic slot is rejected",!netArmoryDecode(bad,decoded));
    bad=token;bad.replace(4,2,"ff");check("unknown attachment ID is rejected",!netArmoryDecode(bad,decoded));
    bad=token;bad.replace(0,2,"ff");check("unknown weapon ID is rejected",!netArmoryDecode(bad,decoded));
    bad=token;bad.replace(16,2,"ff");check("unknown cosmetic ID is rejected",!netArmoryDecode(bad,decoded));
    bad=token;bad.replace(0,2,"04");check("valid firearm slots cannot be used on katana",!netArmoryDecode(bad,decoded));
    check("stock retains base damage and magazine",armory::resolve(stock).damage==WEAPONS[W_M4].damage&&armory::resolve(stock).magazine==WEAPONS[W_M4].magSize);
    auto plain=build;plain.skin=0;plain.charm=-1;plain.stickers={};
    check("cosmetic selection cannot affect damage ceiling",netArmoryDamageCeiling(plain,true)==netArmoryDamageCeiling(build,true));
    check("resolved suppressor and foregrip populate the legacy appearance cache",(netArmoryAttach(build)&12)==12&&armory::resolve(build).suppressed);
    check("modern compatible build is accepted",netArmoryAllowed(build,ARMORY_NET_MODERN,0,0));
    check("Extraction rejects combat mods and Evolution rejects custom builds",!netArmoryAllowed(build,ARMORY_NET_EXTRACTION,0,0)&&!netArmoryAllowed(build,ARMORY_NET_EVOLUTION,0,0,W_M4));
    auto extraction=build;
    for(int slot=armory::MUZZLE;slot<armory::SLOT_COUNT;++slot)extraction.attachments[slot]=armory::ATT_STOCK;
    check("Extraction allows a compatible optic, skin, charm and stickers with stock combat stats",netArmoryAllowed(extraction,ARMORY_NET_EXTRACTION,0,0)&&armory::resolve(extraction).damage==WEAPONS[W_M4].damage&&armory::resolve(extraction).magazine==WEAPONS[W_M4].magSize);
    {
        bool campaign=true,modern=true;
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++){armory::WeaponConfig gun;gun.weapon=w;campaign&=!netArmoryAllowed(gun,ARMORY_NET_EXTRACTION,0,0);modern&=netArmoryAllowed(gun,ARMORY_NET_MODERN,0,0)==(!isRemovedWeapon(w)&&!isExpansionWeapon(w));}
        check("modern policy admits ordinary arsenal weapons, excludes Evolution-only and retired guns, and preserves campaign supply",campaign&&modern);
    }
    bool noCombatMods=true;
    for(const auto& attachment:armory::attachmentDefs())if(attachment.slot!=armory::OPTIC&&armory::compatible(W_M4,attachment.slot,attachment.id)) {
        auto modified=extraction;modified.attachments[attachment.slot]=attachment.id;
        noCombatMods&=!netArmoryAllowed(modified,ARMORY_NET_EXTRACTION,0,0);
    }
    check("Extraction rejects each compatible non-optic attachment independently",noCombatMods);
    check("non-head neck ceiling allows the actual 1.5 damage multiplier",std::fabs(netArmoryDamageCeiling(build,false)-armory::resolve(build).damage*1.5f)<.001f);
    check("Evolution accepts exactly the current stock stage",netArmoryAllowed(stock,ARMORY_NET_EVOLUTION,0,0,W_M4)&&!netArmoryAllowed(stock,ARMORY_NET_EVOLUTION,0,0,W_DEAGLE));
    bool newRoster=true;
    for(int w=W_KESTREL;w<W_KESTREL+EVOLUTION_EXTRA_COUNT;++w){
        armory::WeaponConfig gun;gun.weapon=w;armory::WeaponConfig back;
        newRoster &= netArmoryDecode(netArmoryEncode(gun),back)&&back.weapon==w;
        newRoster &= netArmoryAllowed(gun,ARMORY_NET_EVOLUTION,0,0,w)&&!netArmoryAllowed(gun,ARMORY_NET_EVOLUTION,0,0,W_M4);
        newRoster &= !netArmoryAllowed(gun,ARMORY_NET_MODERN,0,0)&&!netArmoryAllowed(gun,ARMORY_NET_EXTRACTION,0,0)&&!netArmoryAllowed(gun,ARMORY_NET_WW2,0,0);
    }
    check("all six new IDs round-trip and are allowed only at their assigned Evolution stage",newRoster);
    armory::WeaponConfig period;period.weapon=W_GARAND;
    check("WWII validates faction and rejects modern guns",netArmoryAllowed(period,ARMORY_NET_WW2,0,0)&&!netArmoryAllowed(period,ARMORY_NET_WW2,0,1)&&!netArmoryAllowed(stock,ARMORY_NET_WW2,0,0)&&!netArmoryAllowed(period,ARMORY_NET_MODERN,0,0));
    armory::WeaponConfig signature;signature.weapon=W_BASTION;
    check("signature weapon requires its operator except the Evolution stage",!netArmoryAllowed(signature,ARMORY_NET_MODERN,0,0)&&netArmoryAllowed(signature,ARMORY_NET_MODERN,1,0)&&netArmoryAllowed(signature,ARMORY_NET_EVOLUTION,0,0,W_BASTION));

    Net host,client;
    host.m_role=NET_HOST;host.m_id=1;host.m_coop=false;host.m_ffa=true;host.pvpHealth=true;host.pvpEpoch=7;host.m_lagComp=false;
    for(int id=1;id<=3;++id) {
        NetPlayer p;p.id=id;p.local=id==1;p.team=id==1?0:1;p.pvpLife=4;p.alive=true;
        p.addr.sin_family=AF_INET;p.addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);p.addr.sin_port=htons((u_short)(39000+id));
        host.m_players.push_back(p);if(id!=1)host.m_peers.push_back(p.addr);
    }
    host.armoryGate=[](int,const armory::WeaponConfig& c){return netArmoryAllowed(c,ARMORY_NET_MODERN,0,0);};
    const sockaddr_in owner=host.find(2)->addr,other=host.find(3)->addr;
    auto snapshot=[&](int id,unsigned seq,const armory::WeaponConfig& c,int epoch=7,int life=4){
        char line[384];
        snprintf(line,sizeof line,"P %d 1 0 0 -4 0 .2 100 1 %d 0 0 PEER 0 %u %.3f %d %d 9 0 2 500 3 500 19 %s",id,c.weapon,seq,seq*.05,epoch,life,netArmoryEncode(c).c_str());
        return std::string(line);
    };
    host.handle(snapshot(2,1,build).c_str(),owner,10);
    armory::WeaponConfig second;second.weapon=W_DEAGLE;second.skin=1;
    host.handle(snapshot(3,1,second).c_str(),other,10);
    check("two owners retain independent full builds and appearance",same(host.find(2)->armoryConfig,build)&&same(host.find(3)->armoryConfig,second)&&host.find(2)->presentation.camo==build.skin&&host.find(2)->attach==netArmoryAttach(build));
    host.handle(snapshot(2,2,stock).c_str(),other,11);
    check("an admitted peer cannot spoof another build owner",same(host.find(2)->armoryConfig,build));
    host.handle(snapshot(2,2,stock,6).c_str(),owner,11);
    host.handle(snapshot(2,2,stock,7,3).c_str(),owner,11);
    host.handle(snapshot(2,1,stock).c_str(),owner,11);
    check("stale epoch, life and reordered snapshots cannot replace a build",same(host.find(2)->armoryConfig,build));
    auto malformed=snapshot(2,2,build);malformed.replace(malformed.size()-28+2,2,"05");host.handle(malformed.c_str(),owner,11);
    host.handle((snapshot(2,2,stock)+" trailing").c_str(),owner,11);
    check("malformed build and extra fields cannot change the accepted actor",same(host.find(2)->armoryConfig,build));

    client.m_role=NET_CLIENT;client.m_id=2;client.m_haveHost=true;client.pvpHealth=true;client.pvpEpoch=7;
    client.m_hostAddr=host.find(1)->addr;client.m_players=host.m_players;
    for(auto& p:client.m_players)p.local=p.id==2;
    client.localArmory=[&](int w){return w==W_M4||w<0?build:second;};
    int hits=0,lastWeapon=-99;float lastDamage=0;
    host.hitGate=[&](int,int,float d,bool,int w){++hits;lastWeapon=w;lastDamage=d;return false;};
    auto queued=[&](){auto* rel=client.relFor(client.m_hostAddr,false);return rel&&!rel->tx.q.empty()?rel->tx.q.back().payload:std::string();};
    const float damage=std::floor(netArmoryDamageCeiling(build,false)*10)/10;
    client.hitPlayer(1,damage,false,false,W_M4);const std::string delayed=queued();
    host.handle(snapshot(2,2,second).c_str(),owner,11);
    host.handle(delayed.c_str(),owner,12);
    check("non-head neck hit carries its fired weapon/build across a later weapon switch",hits==1&&lastWeapon==W_M4&&std::fabs(lastDamage-damage)<.01f&&same(host.find(2)->armoryConfig,second));
    const int before=hits;
    client.hitPlayer(1,netArmoryDamageCeiling(build,false)+1,false,false,W_M4);host.handle(queued().c_str(),owner,12);
    client.hitPlayer(1,damage,false,false,AIR_WEAPON);host.handle(queued().c_str(),owner,12);
    host.handle(delayed.c_str(),other,12);
    client.pvpEpoch=6;client.hitPlayer(1,damage,false,false,W_M4);host.handle(queued().c_str(),owner,12);client.pvpEpoch=7;
    client.find(2)->pvpLife=3;client.hitPlayer(1,damage,false,false,W_M4);host.handle(queued().c_str(),owner,12);client.find(2)->pvpLife=4;
    client.find(1)->pvpLife=3;client.hitPlayer(1,damage,false,false,W_M4);host.handle(queued().c_str(),owner,12);client.find(1)->pvpLife=4;
    check("damage inflation, air-support spoofing, sender spoofing and stale hit lives fail",hits==before);
    armory::WeaponConfig shotgun;shotgun.weapon=W_SPAS;
    client.localArmory=[&](int){return shotgun;};
    for(int pellet=0;pellet<8;++pellet){client.hitPlayer(1,WEAPONS[W_SPAS].damage,false,false,W_SPAS);host.handle(queued().c_str(),owner,12);}
    check("separate same-shot pellet hits remain valid",hits==before+8);
    const int relBefore=hits;
    client.hitPlayer(1,WEAPONS[W_SPAS].damage,false,false,W_SPAS);
    const auto reliable=netEncodeR(1,1,queued());host.handle(reliable.c_str(),owner,12);host.handle(reliable.c_str(),owner,12);
    check("reliable retransmission applies one pellet only once",hits==relBefore+1);

    client.localArmory=[&](int w){return w==W_M4?build:second;};
    client.pushLocal(0,0,-4,0,.2f,100,true,W_DEAGLE,0,0);
    client.hitBot(90,1000,true,false,W_M4);const auto botHit=queued();
    host.handle(botHit.c_str(),owner,12);
    check("bot hit after a weapon switch keeps explicit firing weapon, build, epoch and life",host.evHitBots.size()==1&&host.evHitBots[0].weapon==W_M4&&same(host.evHitBots[0].armoryConfig,build)&&host.evHitBots[0].dmg==1000&&host.evHitBots[0].epoch==7&&host.evHitBots[0].life==4&&host.find(2)->weapon==W_DEAGLE&&client.find(2)->weapon==W_DEAGLE);
    host.find(2)->pvpLife=5;host.handle(botHit.c_str(),owner,12);host.find(2)->pvpLife=4;
    host.handle(botHit.c_str(),other,12);
    host.handle(("HB 2 90 1000 1 0 0 6 4 "+token).c_str(),owner,12);
    host.handle(("HB 2 90 1000 1 0 1 7 4 "+token).c_str(),owner,12);
    host.handle((botHit+" trailing").c_str(),owner,12);
    host.handle(botHit.substr(0,botHit.size()-1).c_str(),owner,12);
    check("bot reports reject stale epoch/lives, spoofed owners, mismatched weapons and malformed builds",host.evHitBots.size()==1);
    host.armoryGate=[](int,const armory::WeaponConfig& c){return netArmoryAllowed(c,ARMORY_NET_EXTRACTION,0,0);};
    host.handle(snapshot(2,3,build).c_str(),owner,13);host.handle(delayed.c_str(),owner,13);host.handle(botHit.c_str(),owner,13);
    check("host mode policy gates snapshots and both hit transports",same(host.find(2)->armoryConfig,second)&&hits==relBefore+1&&host.evHitBots.size()==1);
    host.handle(snapshot(2,3,extraction).c_str(),owner,13);
    client.localArmory=[&](int){return extraction;};
    client.hitPlayer(1,WEAPONS[W_M4].damage*1.5f,false,false,W_M4);host.handle(queued().c_str(),owner,13);
    client.hitBot(91,WEAPONS[W_M4].damage,false,false,W_M4);host.handle(queued().c_str(),owner,13);
    check("Extraction optic and cosmetics survive snapshots and both hit transports",same(host.find(2)->armoryConfig,extraction)&&host.find(2)->presentation.camo==extraction.skin&&hits==relBefore+2&&host.evHitBots.size()==2&&same(host.evHitBots.back().armoryConfig,extraction));

    Net observer;observer.m_role=NET_CLIENT;observer.m_id=3;observer.m_haveHost=true;observer.m_hostAddr=host.find(1)->addr;observer.pvpHealth=true;observer.pvpEpoch=7;
    observer.handle(snapshot(2,1,build).c_str(),owner,12);
    check("client refuses appearance from a non-host sender",observer.find(2)==nullptr);
    observer.handle(snapshot(2,1,build).c_str(),observer.m_hostAddr,12);
    check("host relay supplies complete remote appearance without local inventory",observer.find(2)&&same(observer.find(2)->armoryConfig,build)&&observer.find(2)->presentation.armoryConfigured&&same(observer.find(2)->presentation.configuration,build)&&observer.find(2)->presentation.phase==2&&observer.find(2)->presentation.shot==19);
    std::vector<std::string> roster;for(int id=1;id<=NET_MAX_PLAYERS;++id)roster.push_back(snapshot(id,999999,build));
    auto packets=netPackLines(roster,"");bool bounded=!packets.empty();size_t lines=0;
    for(const auto& packet:packets){bounded&=packet.size()<=1000;for(char c:packet)if(c=='\n')++lines;}
    check("eight fully configured actors fit the existing bounded packet packer",bounded&&packets.size()<NET_MAX_PLAYERS);
    host.m_role=client.m_role=observer.m_role=NET_OFF;
    logLine("[armory-net-test] ---- %d pass, %d fail ----",pass,fail);
    return fail;
}
