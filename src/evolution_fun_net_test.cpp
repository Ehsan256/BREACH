// Evolution fun rules over real UDP sockets. The remote player sits behind a relay that loses, repeats and delays packets,
// so everything the host decides has to arrive through the game's own reliability and repetition.
#include <winsock2.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"

namespace {
// One UDP link: whatever arrives at `port` goes to the host, the answers go back.
struct BadLink {
    SOCKET s=INVALID_SOCKET;sockaddr_in host{},peer{};bool known=false;unsigned rng=77;
    int lose=0,twice=0,late=0,lost=0,repeated=0,delayed=0;                  // percentages, and what really happened
    struct Held{std::string data;bool toHost;DWORD at;};std::vector<Held> held;
    bool open(int port,int hostPort){
        s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(s==INVALID_SOCKET)return false;
        sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons((u_short)port);
        if(bind(s,(sockaddr*)&a,sizeof a)!=0)return false;
        host=a;host.sin_port=htons((u_short)hostPort);u_long nb=1;ioctlsocket(s,FIONBIO,&nb);return true;
    }
    int roll(){rng=rng*1664525u+1013904223u;return (int)((rng>>9)%100);}
    void send(const std::string& d,bool toHost){const auto& to=toHost?host:peer;sendto(s,d.data(),(int)d.size(),0,(const sockaddr*)&to,sizeof to);}
    void pump(){
        char buf[65536];sockaddr_in from{};int len=sizeof from;
        for(int n;(n=recvfrom(s,buf,sizeof buf,0,(sockaddr*)&from,&len))!=0;len=sizeof from){
            if(n<0){if(WSAGetLastError()==WSAECONNRESET)continue;break;}
            const bool toHost=from.sin_port!=host.sin_port;if(toHost){peer=from;known=true;}else if(!known)continue;
            const std::string d(buf,n);
            if(roll()<lose){lost++;continue;}
            if(roll()<late){delayed++;held.push_back({d,toHost,GetTickCount()+20+(DWORD)roll()});}else send(d,toHost);
            if(roll()<twice){repeated++;held.push_back({d,toHost,GetTickCount()+5+(DWORD)roll()/2});}
        }
        const DWORD now=GetTickCount();
        for(size_t i=0;i<held.size();)if((int)(now-held[i].at)>=0){send(held[i].data,held[i].toHost);held.erase(held.begin()+i);}else i++;
    }
    ~BadLink(){if(s!=INVALID_SOCKET)closesocket(s);}
};
}

int runEvolutionFunNetTests(Game&){
    int passed=0,failed=0;auto check=[&](const std::string& name,bool ok){(ok?passed:failed)++;logLine("[evolutionfunnet] %s %s",ok?"PASS":"FAIL",name.c_str());};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),late=std::make_unique<Game>();Game& h=*host;Game& c=*client;Game& l=*late;bool third=false;
    BadLink link,link2;
    auto cleanup=[&](){for(auto* g:{&h,&c,&l}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;};
    const auto* map=mapDefByKey("foundry");if(!map){check("arena exists",false);return failed;}
    for(auto* g:{&h,&c,&l}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->hostilesEnabled=false;g->pvpBotCount=0;g->demo=false;g->state=ST_PLAY;g->clearGameplayInput();}
    constexpr int port=26121,relay=26122,relay2=26123;
    if(!h.net.host(port,false,map->id,"HOST")||!link.open(relay,port)||!link2.open(relay2,port)){check("UDP host and relays bind",false);cleanup();return failed;}
    auto pump=[&](){link.pump();link2.pump();};
    // Match time runs with the wall clock: the reliable layer uses the wall clock, the match uses its own.
    DWORD last=GetTickCount();
    int steps=0;
    auto step=[&](){steps++;pump();const DWORD now=GetTickCount();const float dt=std::min(.05f,(now-last)*.001f);last=now;for(auto* g:{&h,&c}){g->frameTime=dt;g->update(dt);}if(third){l.frameTime=dt;l.update(dt);}pump();Sleep(4);};
    auto drain=[&](int ms){const DWORD end=GetTickCount()+ms;last=GetTickCount();do step();while((int)(end-GetTickCount())>0);};
    auto until=[&](int ms,const std::function<bool()>& f){const DWORD end=GetTickCount()+ms;last=GetTickCount();while((int)(end-GetTickCount())>0){if(f())return true;step();}return f();};
    c.net.beginJoin(relay,"127.0.0.1","REMOTE");
    check("the remote player joins through the relay",until(4000,[&]{return c.net.status()==NET_READY&&h.net.peerCount()==2;}));if(c.net.status()!=NET_READY){cleanup();return failed;}
    h.matchApplied=matchset::Config();h.matchApplied.setEvolutionFun(EVO_RULE_ALL&~EVO_RULE_BOOST);h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_EVOLUTION,0,0,false,h.matchApplied);
    check("the lobby carries each switch",until(1500,[&]{return c.net.sessionRules.evolutionFun()==(EVO_RULE_ALL&~EVO_RULE_BOOST);}));
    h.matchApplied=matchset::Config();h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_EVOLUTION,0,0,false,h.matchApplied);drain(200);
    check("host starts",h.pvpStart(PVP_EVOLUTION));const int hid=h.net.myId(),cid=c.net.myId();
    check("the remote player is in, with the host's four rules",until(3000,[&]{return c.pvpEvolutionOn()&&c.pvpAppliedLife>0&&c.evoFun.epoch==h.pvpm.epoch&&c.evoFun.rules==EVO_RULE_ALL;}));
    if(!c.pvpEvolutionOn()){cleanup();return failed;}
    h.evoFun.nextBox=1e6f;const auto spots=h.evoFun.spots;check("the host proved box places",spots.size()>=4);
    auto hurdle=[&](BadLink& k){k.lose=25;k.twice=25;k.late=25;};hurdle(link);
    // An empty lane: the fight itself is tested here, not the arena.
    for(auto* g:{&h,&c,&l}){g->colliders.clear();g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();g->buildCollisionGrid();}
    auto put=[&](Game& g,Vec3 at,float yaw){g.player.pos=at;g.player.vel={};g.player.yaw=yaw;g.player.pitch=0;g.player.onGround=true;g.player.crouched=false;g.clearGameplayInput();g.netPushLocal();};
    const int final=h.pvpm.evolutionStageCount()-1;
    auto stage=[&](int id,int st){auto* p=h.pvpm.find(id);p->evolutionStage=p->score=st;++p->evolution.rev;h.pvpEvolutionSyncLoadout();h.pvpSyncT=0;until(3000,[&]{const auto* q=c.pvpm.find(id);return q&&q->evolutionStage==st;});};
    auto line=[&](float dist){
        for(int id:{hid,cid}){auto* p=h.pvpm.find(id);p->protectUntil=0;p->armor=0;p->health=100;h.pvpSyncVitals(id);}
        put(c,{0,0,0},0);put(h,{0,0,-dist},PI);
        until(3000,[&]{const auto* a=h.net.findById(cid);return a&&std::fabs(a->x)<.02f&&std::fabs(a->z)<.02f&&c.pvpm.find(hid)&&c.pvpm.find(hid)->health==100&&c.player.health==100;});
        until(1500,[&]{const auto* a=c.net.findById(hid);return a&&std::fabs(a->rz+dist)<.05f&&std::fabs(a->rx)<.05f;});
        h.spawnShield=c.spawnShield=0;c.pvpm.find(hid)->protectUntil=0;
    };
    auto hp=[&](){return h.pvpm.find(hid)->health;};
    until(4000,[&]{return !h.pvpm.isProtected(hid)&&!h.pvpm.isProtected(cid);});

    // ---- two-hit katana, every attack, over a bad link ----
    stage(hid,final-2);                                                      // five guns behind would earn the last-place bubble
    stage(cid,final);check("the remote finalist holds the katana",until(1500,[&]{return c.curWeapon==W_KATANA;}));
    const char* names[]={"first slash","second slash","finisher","dash"};
    for(int attack=0;attack<4;attack++){
        line(2.f);c.weapons[W_KATANA].switchTimer=c.weapons[W_KATANA].cooldown=0;c.meleeTimer=c.throwTimer=0;c.pvpDroneLaunchT=0;h.pvpm.find(hid)->evolution.katanaAt=0;
        if(attack<3){c.katanaChain=attack;c.katanaChainT=.7f;c.melee();}else{c.katanaDashT=c.katanaDashCooldown=0;c.player.stamina=1;c.katanaPowerAttack();}
        until(2500,[&]{return hp()<100;});drain(900);                         // long enough for every repeat of the packet
        {const auto* s=h.net.findById(cid);const auto* v=c.net.findById(hid);logLine("[evolutionfunnet] %s: health %.1f stage %d chain %d melee %.2f clientstate %d weapon %d/%d hostsees %.2f,%.2f yaw %.2f clientsees %.2f,%.2f alive %d life %d/%d steps %d",names[attack],hp(),c.meleeStage,c.katanaChain,c.meleeTimer,(int)c.state,c.curWeapon,s?s->weapon:-1,s?s->x:0,s?s->z:0,s?s->yaw:0,v?v->rx:0,v?v->rz:0,v?v->alive:0,v?v->pvpLife:0,h.pvpm.find(hid)->life,steps);}
        check(std::string("a healthy host survives one ")+names[attack]+" at 40",h.pvpm.find(hid)->alive&&hp()==40&&!h.pvpm.over);
        check("and the attacker sees the same health",until(1500,[&]{return c.pvpm.find(hid)->health==40;}));
    }
    // The holder dies again and again, half of the time to a slap, and never loses the blade.
    stage(hid,2);bool stays=true;int slaps=0;
    for(int i=0;i<6;i++){
        until(6000,[&]{if(c.state==ST_DEAD&&c.player.deathTimer>2.1f)c.inputKey(VK_SPACE,true,false);const auto* p=h.pvpm.find(cid);return p->alive&&c.state==ST_PLAY&&c.pvpAppliedLife==p->life;});c.inputKey(VK_SPACE,false,false);
        auto* p=h.pvpm.find(cid);p->protectUntil=0;p->armor=0;p->health=30;p->evolution.spawnAt=0;h.pvpm.find(hid)->health=100;const bool slap=i%2==0;
        put(h,{p->pos.x,p->pos.y,p->pos.z+1.5f},0);h.pvpm.setPos(hid,h.player.pos);
        const int stageNow=h.pvpm.find(hid)->evolutionStage;h.pvpDamage(hid,cid,slap?55.f:5000.f,false,h.player.pos,slap?-2:h.pvpm.evolutionWeapon(stageNow));slaps+=slap&&!p->alive;
        stays&=!p->alive&&p->evolutionStage==final;stays&=until(2500,[&]{return c.state==ST_DEAD;})&&c.pvpm.find(cid)->evolutionStage==final;
    }
    check("a remote katana holder killed six times, three times by a slap, keeps the katana on both screens",stays&&slaps==3);
    until(6000,[&]{if(c.state==ST_DEAD&&c.player.deathTimer>2.1f)c.inputKey(VK_SPACE,true,false);return h.pvpm.find(cid)->alive&&c.state==ST_PLAY;});c.inputKey(VK_SPACE,false,false);
    check("and respawns with it",until(2000,[&]{return c.curWeapon==W_KATANA;}));

    // ---- a real slap over the wire ----
    stage(cid,3);stage(hid,5);check("weapons follow the ladder",until(2000,[&]{return c.curWeapon==h.pvpm.evolutionWeapon(3);}));
    line(1.6f);h.pvpm.find(hid)->evolution.spawnAt=0;h.pvpm.find(hid)->health=40;h.pvpSyncVitals(hid);c.player.health=h.pvpm.find(cid)->health=20;h.pvpSyncVitals(cid);
    for(auto* g:{&h,&c}){g->player.lastDamage=0;for(auto& p:g->pvpm.pl)p.lastDamage=0;}      // nobody heals before the blow lands
    until(1500,[&]{return c.pvpm.find(hid)->health==40;});c.weapons[c.curWeapon].mag=1;c.meleeTimer=0;c.weapons[c.curWeapon].switchTimer=0;float paid=0;const int kills=h.pvpm.find(cid)->kills;c.melee();
    logLine("[evolutionfunnet] slap: gun %s melee timer %.2f struck %d host health %.1f gap %.2f",WEAPONS[c.curWeapon].name,c.meleeTimer,int(c.meleeStruck),hp(),length(c.player.pos-h.player.pos));
    check("the slap sends the host back exactly one gun, once",until(3000,[&]{return !h.pvpm.find(hid)->alive;})&&(paid=h.pvpm.find(cid)->health,drain(700),h.pvpm.find(hid)->evolutionStage==4)&&h.pvpm.find(cid)->kills==kills+1&&h.pvpm.find(cid)->evolutionStage==3);
    logLine("[evolutionfunnet] after the slap: host health %.1f alive %d stage %d, client sees %.1f, melee timer %.2f struck %d weapon %d/%d",hp(),int(h.pvpm.find(hid)->alive),h.pvpm.find(hid)->evolutionStage,c.pvpm.find(hid)->health,c.meleeTimer,int(c.meleeStruck),c.curWeapon,h.net.findById(cid)?h.net.findById(cid)->weapon:-1);
    until(1500,[&]{return c.weapons[c.curWeapon].mag==WEAPONS[c.curWeapon].magSize;});logLine("[evolutionfunnet] slapper health %.1f/%.1f magazine %d",h.pvpm.find(cid)->health,c.player.health,c.weapons[c.curWeapon].mag);
    check("the slapper gets fifty health and a full magazine",paid>=70&&paid<=90&&c.weapons[c.curWeapon].mag==WEAPONS[c.curWeapon].magSize);
    check("both screens agree on the lost gun and tell the story",until(1500,[&]{return c.pvpm.find(hid)->evolutionStage==4;})&&std::count(c.evoMsg.heard.begin(),c.evoMsg.heard.end(),c.evoMsg.heard.empty()?0:c.evoMsg.heard.back())==1);
    until(6000,[&]{if(h.state==ST_DEAD&&h.player.deathTimer>2.1f)h.inputKey(VK_SPACE,true,false);return h.state==ST_PLAY;});h.inputKey(VK_SPACE,false,false);

    // ---- the box: opened by the remote player ----
    int agreed=0,rounds=0;
    for(int item:{EVI_BIG_HEAD,EVI_GUN_SKIP,EVI_ALL_TINY,EVI_SHUFFLE,EVI_BUBBLE}){
        rounds++;put(h,{20,0,20},0);put(c,{0,0,0},0);h.pvpm.find(cid)->health=c.player.health=60;h.pvpSyncVitals(cid);drain(150);const int before=h.pvpm.find(cid)->evolutionStage;
        h.evoFun.spots={{3,0,0}};h.evoFun.box=EvoBox{h.evoFun.box.serial+1,EVB_LANDED,0,0,-1,0,false,h.pvpm.t,-10,{3,0,0},{3,0,0}};++h.evoFun.rev;h.evoFun.dirty=true;h.evoFun.nextBox=1e6f;
        bool ok=until(2500,[&]{return c.evoFun.box.phase==EVB_LANDED&&c.evoFun.box.serial==h.evoFun.box.serial;});
        put(c,{3,0,.4f},0);ok&=until(2500,[&]{return h.evoFun.box.phase==EVB_ROLL;})&&h.evoFun.box.opener==cid;h.evoFun.box.item=item;++h.evoFun.rev;h.evoFun.dirty=true;
        ok&=until(1800,[&]{return c.evoFun.box.phase==EVB_ROLL&&c.evoFun.box.item==item;});
        ok&=until(4500,[&]{return h.evoFun.box.phase==EVB_RESULT&&c.evoFun.box.phase==EVB_RESULT;});
        auto same=[&]{for(int id:{hid,cid})for(int fx=0;fx<EFX_COUNT;fx++)if(c.evoFunFx(id,fx)!=h.evoFunFx(id,fx))return false;return true;};
        ok&=until(1500,same);
        if(item==EVI_BIG_HEAD)ok&=c.evoFunFx(cid,EFX_BIGHEAD)&&!c.evoFunFx(hid,EFX_BIGHEAD)&&h.evoFunHeadScale(cid)>2;
        if(item==EVI_GUN_SKIP)ok&=h.pvpm.find(cid)->evolutionStage==before+1&&until(2000,[&]{return c.curWeapon==h.pvpm.evolutionWeapon(before+1);});
        if(item==EVI_ALL_TINY)ok&=c.evoFunBodyScale(hid)<.7f&&h.evoFunBodyScale(cid)<.7f&&std::fabs(h.actorTop(cid)-c.actorTop(hid))<1.2f;
        if(item==EVI_SHUFFLE)ok&=until(2000,[&]{return c.curWeapon==h.pvpm.evolutionGun(*h.pvpm.find(cid))&&h.curWeapon==h.pvpm.evolutionGun(*h.pvpm.find(hid));});
        if(item==EVI_BUBBLE)ok&=h.evoFun.find(cid)->bubble==60&&until(1500,[&]{return c.evoFun.find(cid)&&c.evoFun.find(cid)->bubble==60;});
        logLine("[evolutionfunnet] item %s ok=%d phase %d/%d opener %d bubble %.0f/%.0f same %d stage %d>%d",evoItem(item).name,ok,h.evoFun.box.phase,c.evoFun.box.phase,h.evoFun.box.opener,h.evoFun.get(cid).bubble,c.evoFun.get(cid).bubble,same(),before,h.pvpm.find(cid)->evolutionStage);agreed+=ok;
        h.evoFun.box=EvoBox{h.evoFun.box.serial,EVB_NONE};for(auto& p:h.evoFun.players){for(float& u:p.until)u=0;p.bubble=0;++p.rev;p.dirty=true;}for(float& u:h.evoFun.until)u=0;h.evoFun.shuffleUntil=h.evoFun.shuffleFrom;++h.evoFun.rev;h.evoFun.dirty=true;
        ok=until(2500,[&]{return same()&&c.evoFun.box.phase==EVB_NONE;});drain(120);
    }
    check("box, roulette and "+std::to_string(rounds)+" different items agree on both screens through loss, repeats and delays",agreed==rounds);
    // Place swap, applied once.
    put(h,{8,0,8},0);put(c,{-6,0,-6},0);drain(500);h.pvpm.setPos(hid,h.player.pos);h.evoFunSwap(cid);
    check("a place swap moves both bodies",until(2000,[&]{return length(c.player.pos-Vec3(8,0,8))<1&&length(h.player.pos-Vec3(-6,0,-6))<1;}));
    put(c,{2,0,2},0);drain(900);check("and only once",length(c.player.pos-Vec3(2,0,2))<.5f);
    // Only the host decides.
    const auto rev=h.evoFun.rev;const auto world=evoFunEncodeWorld(h.evoFun);c.net.sendModeInput("EF S "+world.substr(5));c.net.sendModeInput("EF P "+std::to_string(h.pvpm.epoch)+" "+std::to_string(cid)+" 9 9");drain(300);
    check("a client cannot write effects or boxes",h.evoFun.rev==rev);
    // Boost.
    stage(hid,12);stage(cid,2);check("the underdog boost starts for the player far behind, on both screens",until(9000,[&]{return h.evoFun.find(cid)&&h.evoFun.find(cid)->boostSerial>0&&c.evoFun.find(cid)&&c.evoFun.find(cid)->boostSerial==h.evoFun.find(cid)->boostSerial;}));
    // ---- a late joiner, also on a bad line ----
    evoFxGive(h.evoFun,h.pvpm,cid,EFX_BIGHEAD,60);h.evoFun.until[EFX_DISCO]=h.pvpm.t+60;h.evoFun.box=EvoBox{h.evoFun.box.serial+1,EVB_LANDED,0,0,-1,0,false,h.pvpm.t,-10,{30,0,0},{30,0,0}};++h.evoFun.rev;h.evoFun.dirty=true;stage(hid,final);
    hurdle(link2);link2.lose=10;l.net.beginJoin(relay2,"127.0.0.1","LATE");third=true;
    check("a late joiner sees the running box, effects, the ladder and the golden katana",until(9000,[&]{return l.pvpEvolutionOn()&&l.evoFun.epoch==h.pvpm.epoch&&l.evoFun.box.phase==EVB_LANDED&&l.evoFun.box.serial==h.evoFun.box.serial&&l.evoFunFx(cid,EFX_BIGHEAD)&&
        l.evoFunFx(hid,EFX_DISCO)&&l.pvpm.find(cid)&&l.pvpm.find(cid)->evolutionStage==2&&l.evoFunGolden(hid);}));
    logLine("[evolutionfunnet] late: on %d epoch %d/%d box %d/%d %d/%d big %d host %d disco %d stage %d golden %d",l.pvpEvolutionOn(),l.evoFun.epoch,h.pvpm.epoch,l.evoFun.box.phase,h.evoFun.box.phase,l.evoFun.box.serial,h.evoFun.box.serial,l.evoFunFx(cid,EFX_BIGHEAD),h.evoFunFx(cid,EFX_BIGHEAD),l.evoFunFx(hid,EFX_DISCO),l.pvpm.find(cid)?l.pvpm.find(cid)->evolutionStage:-1,l.evoFunGolden(hid));
    link.lose=0;c.pvpStop();c.net.leave();check("a leaver's effects leave with them",until(3000,[&]{return !h.pvpm.find(cid);})&&until(3000,[&]{return !h.evoFun.find(cid)||!h.evoFunFx(cid,EFX_BIGHEAD);})&&!h.evoFunFx(cid,EFX_BIGHEAD));
    // ---- all switches off ----
    h.pvpStop();h.matchApplied.setEvolutionFun(0);h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_EVOLUTION,0,0,false,h.matchApplied);h.pvpStart(PVP_EVOLUTION);
    check("a rematch with everything off is plain Evolution for the remote screen too",until(6000,[&]{return l.pvpEvolutionOn()&&l.pvpm.epoch==h.pvpm.epoch&&l.evoFun.epoch==h.pvpm.epoch&&l.evoFun.rules==0&&l.pvpAppliedLife>0;})&&
        l.evoFun.box.phase==EVB_NONE&&!l.evoFunFx(hid,EFX_DISCO)&&h.evoFun.spots.empty());
    logLine("[evolutionfunnet] link one lost %d repeated %d delayed %d, link two lost %d repeated %d delayed %d",link.lost,link.repeated,link.delayed,link2.lost,link2.repeated,link2.delayed);
    check("the lines really were bad",link.lost>50&&link.repeated>50&&link.delayed>50&&link2.lost>2&&link2.repeated>2);
    cleanup();logLine("[evolutionfunnet] %d passed, %d failed",passed,failed);return failed;
}
