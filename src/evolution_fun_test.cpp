// Slap of shame, golden katana, mystery box, underdog boosts and message cards: rules and the running game (offline).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#define private public
#include "game.h"
#undef private
#include "models.h"
#include "mapdef.h"

int runEvolutionFunTests(Game&) {
    int passed=0,failed=0;auto check=[&](const std::string& name,bool ok){(ok?passed:failed)++;logLine("[evolutionfun] %s %s",ok?"PASS":"FAIL",name.c_str());};
    PvpRules r;r.modeMask=1u<<PVP_EVOLUTION;r.protectTime=2;r.respawnDelay=2;
    for(int i=0;i<10;i++){PvpSpawn s;s.pos={float(i*8-36),0,float(i%2?20:-20)};r.ffa.push_back(s);r.fallback.push_back(s);}
    auto los=[](const Vec3&,const Vec3&){return false;};
    PvpMatch m;
    auto begin=[&](int players,int rules){
        m=PvpMatch();for(int id=1;id<=players;id++)m.addPlayer(id,0,"RACER "+std::to_string(id));
        m.start(r,PVP_EVOLUTION);m.epoch=7;m.evolutionFun=rules;for(int id=1;id<=players;id++)m.spawnNow(id,los);m.t=60;
        for(auto& p:m.pl){p.connected=true;p.protectUntil=0;p.evolution.spawnAt=0;}
    };
    auto up=[&](int id){auto* p=m.find(id);p->alive=true;p->health=100;p->protectUntil=0;p->evolution.spawnAt=m.t-10;};
    const int last=PVP_EVOLUTION_STAGES-1;

    // ---- slap ----
    begin(3,EVO_RULE_ALL);m.find(1)->evolutionStage=m.find(1)->score=4;m.find(2)->evolutionStage=m.find(2)->score=3;m.find(1)->health=30;
    auto kr=m.kill(1,2,false,-2);
    check("a melee kill counts, sends the victim back one gun and never promotes the killer",kr.credited&&kr.slap&&kr.gunLost&&m.find(1)->evolutionStage==4&&m.find(1)->kills==1&&
        m.find(2)->evolutionStage==2&&m.find(2)->score==2&&m.find(2)->evolution.rev==1&&m.find(1)->evolution.event==0);
    check("the slap reward is fifty health",m.find(1)->health==80);
    up(2);m.t+=5;kr=m.kill(1,2,false,-2);
    check("the same victim cannot be milked for guns",kr.credited&&!kr.gunLost&&m.find(2)->evolutionStage==2);
    up(2);m.t+=6;kr=m.kill(3,2,false,-2);check("another slapper may take a gun once ten seconds have passed",kr.gunLost&&m.find(2)->evolutionStage==1);
    up(2);m.t+=40;m.find(2)->evolution.spawnAt=m.t-2;kr=m.kill(1,2,false,-2);check("a fresh respawn is never robbed",kr.credited&&!kr.gunLost);
    up(2);m.find(2)->evolutionStage=0;m.t+=40;kr=m.kill(1,2,false,-2);check("nobody drops below the first gun",kr.credited&&!kr.gunLost&&m.find(2)->evolutionStage==0);
    bool kept=true;
    for(int i=0;i<14;i++){up(2);m.find(2)->evolutionStage=last;m.t+=40;const int by=1+2*(i%2);kr=m.kill(by,2,false,i%3?-2:m.evolutionWeapon(m.find(by)->evolutionStage));kept&=kr.credited&&kr.holder&&!kr.gunLost&&m.find(2)->evolutionStage==last;}
    check("a katana holder killed fourteen times, mostly by slaps, always keeps the katana",kept&&!m.over);
    up(1);m.find(1)->evolutionStage=last;up(3);check("a katana holder has no gun to slap with",!m.kill(1,3,false,-2).valid);
    begin(2,0);m.find(2)->evolutionStage=3;check("with the switch off a melee kill is no Evolution weapon, as before",!m.kill(1,2,false,-2).valid&&m.find(2)->evolutionStage==3&&m.find(2)->alive);
    // Replication of a step down.
    begin(2,EVO_RULE_ALL);m.find(2)->evolutionStage=m.find(2)->score=5;m.find(2)->evolution.rev=5;
    auto wire=[&](int seq){auto s=m.snapshot();s.seq=seq;PvpSnapshot d;const bool ok=pvpDecodeState(pvpEncodeState(s).c_str(),d);return std::pair<bool,PvpSnapshot>(ok,d);};
    PvpMatch mirror;mirror.active=true;mirror.rules=&r;const auto older=wire(1);mirror.apply(older.second);m.kill(1,2,false,-2);const auto lost=wire(2);mirror.apply(lost.second);
    check("clients follow a lost gun",older.first&&lost.first&&mirror.find(2)->evolutionStage==4&&mirror.find(2)->evolution.rev==6);
    auto stale=older.second;stale.seq=3;mirror.apply(stale);check("an old packet cannot hand the gun back",mirror.find(2)->evolutionStage==4);
    auto forged=lost.second;forged.seq=4;for(auto& p:forged.pl)if(p.id==2)p.evolutionStage=1;mirror.apply(forged);check("a lower gun without a new revision is ignored",mirror.find(2)->evolutionStage==4);
    PvpMatch late;late.active=true;late.rules=&r;late.apply(lost.second);check("a late joiner starts with the correct gun",late.find(2)&&late.find(2)->evolutionStage==4);

    // ---- katana ----
    bool cap=true;for(float d:{85.f,113.4f,170.f,220.f,50000.f}){PvpEvolutionRun v;cap&=pvpEvolutionKatanaDamage(v,1,1,5,d)==60&&pvpEvolutionKatanaDamage(v,1,1,5.1f,d)==0&&pvpEvolutionKatanaDamage(v,1,1,5.3f,d)==60&&pvpEvolutionKatanaDamage(v,2,1,5.3f,d)==60;}
    check("every katana attack is capped at 60 and one swing lands once per victim",cap);

    // ---- box ----
    int kinds[4]={};bool table=true;std::set<std::string> names;
    for(int i=0;i<EVI_COUNT;i++){const auto& it=evoItem(i);kinds[it.kind]++;table&=it.weight>0&&std::strlen(it.name)>2&&std::strlen(it.line)>4&&names.insert(it.name).second;}
    check("the box holds "+std::to_string(EVI_COUNT)+" different items of every kind",EVI_COUNT>=16&&table&&kinds[0]>=6&&kinds[1]>=3&&kinds[2]>=3&&kinds[3]>=5);
    begin(4,EVO_RULE_ALL);EvoFunState s;evoFunBegin(s,7,99,EVO_RULE_ALL,m.t);
    std::set<int> seen;std::vector<int> history;bool repeats=false;
    for(int i=0;i<6000;i++){const int it=evoBoxPick(s,m,1);seen.insert(it);for(int n=1;n<=3&&n<=(int)history.size();n++)repeats|=history[history.size()-n]==it;history.push_back(it);}
    check("the roulette reaches every item and never repeats one of the last three",(int)seen.size()==EVI_COUNT&&!repeats);
    bool never=true;m.find(1)->evolutionStage=last-1;for(int i=0;i<1500;i++)never&=evoBoxPick(s,m,1)!=EVI_GUN_SKIP;m.find(1)->evolutionStage=0;
    check("the box never hands out the katana",never);
    auto hop=[](const Vec3& from,const Vec3& away,Vec3& out){out=from+normalize(from-away)*5;out.y=from.y;return true;};
    evoFunBegin(s,7,5,EVO_RULE_ALL,m.t);s.spots={{0,0,0},{20,0,0}};for(auto& p:m.pl)p.pos={100,0,(float)p.id*10};
    auto run=[&](float seconds){int got=-1;for(float t=0;t<seconds;t+=.05f){m.t+=.05f;const int i=evoBoxTick(s,m,hop);if(i>=0)got=i;}return got;};
    run(34);const bool quiet=s.box.phase==EVB_NONE;run(12);const bool came=s.box.phase==EVB_FALLING||s.box.phase==EVB_LANDED;
    check("the first box arrives after 35 to 45 seconds, announced four seconds before it lands",quiet&&came);
    run(5);s.box.shy=false;m.find(3)->pos=s.box.pos+Vec3(1,0,0);m.find(2)->pos=s.box.pos+Vec3(.4f,0,0);
    run(.1f);check("the nearest player opens the landed box",s.box.phase==EVB_ROLL&&s.box.opener==2&&s.box.item>=0);
    const int got=run(2.3f);check("the roulette runs a little over two seconds and pays out once",got>=0&&s.box.phase==EVB_RESULT&&run(1)==-1);
    run(4);check("the box leaves afterwards and the next one is scheduled",s.box.phase==EVB_NONE&&s.nextBox>m.t+25);
    m.find(2)->pos=m.find(3)->pos={100,0,0};run(s.nextBox-m.t+4.5f);const bool lying=s.box.phase==EVB_LANDED;run(26);
    check("an unwanted box flies home after 25 seconds",lying&&s.box.phase==EVB_NONE);
    run(s.nextBox-m.t+4.5f);s.box.shy=true;const Vec3 before=s.box.pos;m.find(2)->pos=before+Vec3(3,0,0);run(2);
    check("a shy box hops away, at most three times",s.box.phase==EVB_LANDED&&s.box.hops==1&&length(s.box.pos-before)>4);
    for(int i=0;i<200&&s.box.phase==EVB_LANDED;i++){m.find(2)->pos=s.box.pos+Vec3(1.0f,0,0);run(.05f);if(s.box.phase!=EVB_LANDED)break;run(.8f);}
    check("a patient player catches it",s.box.phase>=EVB_ROLL&&s.box.hops<=3);
    m.find(2)->alive=false;run(2.4f);check("a dead opener gets nothing personal",s.box.phase==EVB_RESULT&&s.box.openerLife==0);
    evoFunBegin(s,7,5,EVO_RULE_ALL&~EVO_RULE_BOX,m.t);s.spots={{0,0,0}};run(120);check("no box falls with the switch off",s.box.serial==0);

    // ---- what the items do, and that they all stop ----
    bool bounded=true,ends=true,ladder=true,dies=true;
    for(int it=0;it<EVI_COUNT;it++){
        begin(4,EVO_RULE_ALL);evoFunBegin(s,7,it+1,EVO_RULE_ALL,m.t);for(auto& p:m.pl){p.evolutionStage=3;p.health=60;}
        s.box.opener=1;s.box.openerLife=m.find(1)->life;s.box.item=it;evoItemGive(s,m,it,1);
        for(auto& p:m.pl)ladder&=p.evolutionStage==(it==EVI_GUN_SKIP&&p.id==1?4:3);
        const auto& def=evoItem(it);if(def.fx>=0){bounded&=evoFxLeft(s,m,1,def.fx)<=15.01f;bounded&=evoFx(s,m,3,def.fx)==(def.kind==EVK_PARTY);}
        bounded&=s.shuffleUntil<=m.t+10.01f&&s.chicken.until<=m.t+12.01f;
        auto copy=s;PvpMatch dead=m;dead.find(1)->alive=false;evoFunPlayersTick(copy,dead);dead.find(1)->alive=true;dead.find(1)->life++;
        for(int fx=0;fx<EFX_COUNT;fx++)if(copy.until[fx]<=0)dies&=!evoFx(copy,dead,1,fx);
        m.t+=16;evoFunPlayersTick(s,m);for(int fx=0;fx<EFX_COUNT;fx++)for(auto& p:m.pl)ends&=!evoFx(s,m,p.id,fx);
        ends&=s.shuffleUntil<=m.t&&s.chicken.until<=m.t;
    }
    check("items last at most fifteen seconds and only party items touch everybody",bounded);check("every effect is gone after its time",ends);
    check("only the elevator moves anybody on the ladder, by one gun",ladder);check("death ends every personal effect and the next life starts clean",dies);
    begin(2,EVO_RULE_ALL);evoFunBegin(s,7,1,EVO_RULE_ALL,m.t);m.find(1)->evolutionStage=last-1;s.box.opener=1;s.box.openerLife=m.find(1)->life;evoItemGive(s,m,EVI_GUN_SKIP,1);
    check("the elevator stops one floor below the katana",m.find(1)->evolutionStage==last-1);
    evoFxGive(s,m,1,EFX_BUBBLE,10);check("the bubble takes sixty damage and then pops",evoBubbleAbsorb(s,m,1,45)==0&&evoBubbleAbsorb(s,m,1,45)==30&&evoBubbleAbsorb(s,m,1,45)==45);
    evoFxGive(s,m,1,EFX_JETPACK,8);m.over=true;check("the end of the match ends every effect",!evoFx(s,m,1,EFX_JETPACK));

    // ---- underdog ----
    begin(6,EVO_RULE_ALL);evoFunBegin(s,7,3,EVO_RULE_ALL,m.t);int gap=0;
    for(auto& p:m.pl){p.evolutionStage=10+p.id;}m.find(1)->evolutionStage=12;check("four guns behind is still a race",!evoUnderdog(m,1,gap)&&gap==4);
    m.find(1)->evolutionStage=11;m.find(2)->evolutionStage=11;check("five behind in the bottom third gets help",evoUnderdog(m,1,gap)&&evoUnderdog(m,2,gap)&&!evoUnderdog(m,3,gap)&&!evoUnderdog(m,6,gap));
    m.find(2)->evolutionStage=16;
    auto boost=[&](float seconds){int n=0;for(float t=0;t<seconds;t+=.1f){m.t+=.1f;n+=(int)evoBoostTick(s,m).size();evoFunPlayersTick(s,m);}return n;};
    check("help waits three steady seconds",boost(2.7f)==0&&boost(.6f)==1&&s.find(1)->boost>=0);
    check("the next boost needs another forty seconds",boost(38)==0&&boost(3)==1);
    m.find(1)->evolutionStage=13;check("help continues until the gap is two guns",boost(41)==1);m.find(1)->evolutionStage=14;check("and stops there",boost(60)==0);
    m.find(1)->evolutionStage=5;std::set<int> types;for(int i=0;i<60;i++){boost(41);types.insert(s.find(1)->boost);m.find(1)->evolution.skipReady=false;}check("all six boosts come up",(int)types.size()==EVU_COUNT);
    begin(2,EVO_RULE_ALL);m.find(2)->evolutionStage=9;m.find(1)->evolution.skipReady=true;kr=m.kill(1,2,false,m.evolutionWeapon(0));
    check("two for one: the next gun kill is worth two guns, once",kr.skipped&&m.find(1)->evolutionStage==2&&!m.find(1)->evolution.skipReady);
    m.find(1)->evolutionStage=last-1;m.find(1)->evolution.skipReady=true;up(2);kr=m.kill(1,2,false,m.evolutionWeapon(last-1));check("a double step cannot jump past the last gun",m.find(1)->evolutionStage==last&&!m.over);
    begin(6,0);evoFunBegin(s,7,3,0,m.t);m.find(6)->evolutionStage=20;check("no boosts with the switch off",boost(120)==0);

    // ---- wire ----
    begin(4,EVO_RULE_ALL);evoFunBegin(s,7,3,EVO_RULE_ALL,m.t);s.rev=4;s.box={3,EVB_ROLL,2,1,EVI_DISCO,1,true,61,60.5f,{1,2,3},{4,5,6}};s.until[EFX_MOON]=70;s.shuffle=2;s.shuffleFrom=60;s.shuffleUntil=70;
    evoFxGive(s,m,2,EFX_TINY,9);evoFxGive(s,m,2,EFX_BUBBLE,9);s.get(2).warp=3;s.get(2).warpAt={7,8,9};s.chicken.serial=1;s.chicken.target=1;s.chicken.owner=2;s.chicken.until=70;s.chicken.at=60;
    EvoFunState c;c.epoch=7;const auto S1=evoFunEncodeWorld(s),P1=evoFunEncodePlayer(s,*s.find(2)),C1=evoFunEncodeChicken(s);
    check("every line survives the wire",evoFunDecode(c,S1)&&evoFunDecode(c,P1)&&evoFunDecode(c,C1)&&c.box.item==EVI_DISCO&&c.box.opener==2&&evoFx(c,m,4,EFX_MOON)&&evoFx(c,m,2,EFX_TINY)&&!evoFx(c,m,1,EFX_TINY)&&c.find(2)->warp==3&&c.chicken.target==1&&c.shuffle==2);
    s.box.phase=EVB_RESULT;++s.rev;const auto S2=evoFunEncodeWorld(s);evoFxGive(s,m,2,EFX_ICE,9);const auto P2=evoFunEncodePlayer(s,*s.find(2));
    const bool fresh=evoFunDecode(c,S2)&&evoFunDecode(c,P2);const bool old=evoFunDecode(c,S1)||evoFunDecode(c,P1);
    check("repeated lines are harmless and older ones are refused",fresh&&!old&&evoFunDecode(c,S2)&&evoFunDecode(c,P2)&&c.box.phase==EVB_RESULT&&evoFx(c,m,2,EFX_ICE));
    c.epoch=8;check("another round's lines are refused",!evoFunDecode(c,S2)&&!evoFunDecode(c,P2));c.epoch=7;
    EvoKillFact f;f.event=9;f.killer=1;f.victim=2;f.weapon=-2;f.flags=EVF_SLAP|EVF_LOST;f.streak=3;f.multi=2;f.pair=1;f.at=61;EvoKillFact g2;
    check("a kill fact survives the wire",evoFunDecode(c,evoFunEncodeKill(7,f),&g2)&&g2.event==9&&g2.flags==f.flags&&g2.weapon==-2);
    bool junk=true;for(const char* bad:{"EF S 7","EF S 7 9 99 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0","EF P 7 2 1 99 nan 0 0 0 0 0 0 0 0 0 0","EF P 7 2 1 99 0 9 0 0 0 0 0 0 0 0 0","EF K 7 1 1 0 0 0 0 0 0 0 0","EF C 7 5 1 1 inf 0 0 0 0 0","EF Q 7 1","EF P 7 2 1 99 0 0 0 0 0 0 0 0 0 0 1"})junk&=!evoFunDecode(c,bad,&g2);
    junk&=!evoFunDecode(c,S2+" 1")&&!evoFunDecode(c,P2+" 1");check("malformed lines are refused as a whole",junk);

    // ---- facts and messages ----
    begin(3,EVO_RULE_ALL);evoFunBegin(s,7,3,EVO_RULE_ALL,m.t);PvpKillResult ok;ok.valid=ok.credited=true;
    auto fact=[&](int k,int v,int w,bool head=false,float dist=10,bool rel=false){static int ev=0;m.t+=1;return evoFunFact(s,m,ok,++ev,k,v,w,head,dist,rel);};
    auto a=fact(1,2,W_AK);check("first kill is noticed once",(a.flags&EVF_FIRST)&&evoMsgForKill(a,1)==EVM_FIRST_BLOOD&&evoMsgFeedForKill(a,3)==EVM_F_FIRST&&!(fact(1,3,W_AK).flags&EVF_FIRST));
    a=fact(1,2,W_AK);check("three quick kills are a triple",a.multi==3&&evoMsgForKill(a,1)==EVM_TRIPLE);
    m.t+=9;a=fact(2,1,W_AK);check("paying back the last killer is revenge",(a.flags&EVF_REVENGE)&&evoMsgForKill(a,2)==EVM_REVENGE);
    m.t+=9;a=fact(3,2,W_M24,true,63);check("distance and aim are named",(a.flags&EVF_LONG)&&(a.flags&EVF_HEAD)&&a.metres==63&&evoMsgForKill(a,3)==EVM_LONG_SHOT);
    m.t+=9;a=fact(3,2,W_SPAS,false,1.6f,true);check("point blank and a reloading victim are named",(a.flags&EVF_POINT)&&evoMsgForKill(a,3)==EVM_POINT_BLANK&&evoMsgForKill(a,2)==EVM_RELOADING);
    m.t+=9;a=fact(3,2,W_AK);check("the third time is a habit",(a.flags&EVF_REPEAT)&&evoMsgForKill(a,3)==EVM_REPEAT&&evoMsgForKill(a,2)==EVM_KILLED_AGAIN);
    PvpKillResult slap=ok;slap.slap=slap.gunLost=true;m.t+=9;a=evoFunFact(s,m,slap,90,1,3,-2,false,1,false);
    check("slaps talk to both sides and the crowd",evoMsgForKill(a,1)==EVM_SLAP&&evoMsgForKill(a,3)==EVM_SLAPPED&&evoMsgFeedForKill(a,2)==EVM_F_SLAP);
    PvpKillResult own;own.valid=own.suicide=true;a=evoFunFact(s,m,own,91,2,2,-1,false,0,false);check("own explosions are owned",evoMsgForKill(a,2)==EVM_SELF&&evoMsgForKill(a,1)==-1);
    bool pools=true,plain=true,varied=true;int texts=0;EvoMsgBoard b;
    for(int k=0;k<EVM_COUNT;k++){
        const auto& d=evoMsgDef(k);pools&=d.count>=(k<EVM_CARDS?5:3);texts+=d.count;std::set<std::string> uniq;std::string before2;
        for(int i=0;i<200;i++){
            EvoMsgVars v;v.name="Someone";v.gun="THING";v.n=7;const auto msg=evoMsgMake(b,k,v);const std::string all=msg.head+"|"+msg.line;
            varied&=all!=before2;before2=all;uniq.insert(all);
            plain&=all.find('{')==std::string::npos&&msg.head.size()<=46&&msg.line.size()<=54;for(unsigned char ch:all)plain&=ch>=32&&ch<127;
            for(const char* gone:{"NEMESIS","DOMINATION","RIVAL"})plain&=all.find(gone)==std::string::npos;
        }
        varied&=(int)uniq.size()==d.count;
    }
    check(std::to_string(texts)+" texts in "+std::to_string((int)EVM_COUNT)+" pools: five or more per card, three or more per feed line",pools);
    check("no text comes twice in a row and all of them are used",varied);check("texts are plain, short and complete",plain);
    b=EvoMsgBoard();EvoMsgVars v;v.name="A";evoMsgPush(b,evoMsgMake(b,EVM_PROMOTED,v),10);const bool first=evoMsgTick(b,10)&&b.showing(10.1f);
    for(int i=0;i<12;i++)evoMsgPush(b,evoMsgMake(b,i%EVM_CARDS,v),10.1f);for(int i=0;i<9;i++)evoMsgFeed(b,evoMsgMake(b,EVM_F_BOX_DROP,v),10.1f);
    evoMsgPush(b,evoMsgMake(b,EVM_GOLD_OTHER,v),10.1f);const bool held=!evoMsgTick(b,10.2f);const bool cut=evoMsgTick(b,10.9f)&&b.card.kind==EVM_GOLD_OTHER;
    check("one card at a time: an important one cuts in, the rest waits in a short queue",first&&held&&cut&&b.queue.size()<=3&&b.feed.size()==3);
    evoMsgTick(b,30);check("old news is dropped, not shown late",!b.showing(30)&&b.queue.empty()&&b.feed.empty());
    bool sound=true;for(int i=0;i<EVS_COUNT;i++){const auto& pcm=evoSoundPcm(i);int peak=0;for(short x:pcm)peak=std::max(peak,std::abs((int)x));sound&=pcm.size()>500&&pcm.size()<EVO_SOUND_RATE*5u&&peak>2500&&peak<32700;}check("all "+std::to_string((int)EVS_COUNT)+" sounds are built and clean",sound);
    // ladder news
    begin(3,EVO_RULE_ALL);EvoStageWatch w;evoMsgStages(w,m,1);auto has=[](const EvoStageNews& n,int k){return std::find(n.mine.begin(),n.mine.end(),k)!=n.mine.end();};
    m.find(2)->evolutionStage=5;auto n=evoMsgStages(w,m,1);m.find(1)->evolutionStage=6;n=evoMsgStages(w,m,1);check("last to first is a comeback",has(n,EVM_COMEBACK));
    m.find(2)->evolutionStage=7;n=evoMsgStages(w,m,1);check("losing the lead names who took it",has(n,EVM_LEAD_LOST)&&n.passedBy==2);
    m.find(1)->evolutionStage=8;n=evoMsgStages(w,m,1);check("taking it back is news",has(n,EVM_LEAD));m.find(1)->evolution.deathsAtStage=3;n=evoMsgStages(w,m,1);check("three deaths on one gun is stuck",has(n,EVM_STUCK));
    m.find(1)->evolutionStage=last-1;n=evoMsgStages(w,m,1);check("one kill before the katana is announced",has(n,EVM_ONE_AWAY));m.find(1)->evolutionStage=last;n=evoMsgStages(w,m,1);check("reaching the katana is announced once",has(n,EVM_GOLD_ME)&&evoMsgStages(w,m,1).mine.empty());
    m.find(3)->evolutionStage=last;check("everybody else hears about it",evoMsgStages(w,m,1).goldOther==3);

    // ==== the running game ====
    const auto settings=g_set;const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,ro=prog::g_profReadOnly;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto owned=std::make_unique<Game>();auto& g=*owned;const auto* map=mapDefByKey("foundry");
    if(!map){check("arena exists",false);return failed;}
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.hostilesEnabled=false;g.pvpBotCount=1;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.demo=false;
    g.matchApplied=matchset::Config();g.pvpStart(PVP_EVOLUTION);if(g.enemies.empty())g.startPvpBots();
    const int me=g.pvpLocalId();const int bid=g.enemies.empty()?0:g.enemies.back().pvpBotId;check("offline Evolution with a bot and all four rules on",bid>0&&g.pvpm.evolutionFun==EVO_RULE_ALL);
    if(!bid){g.pvpStop();return failed;}
    check("the arena offers several box places",g.evoFun.spots.size()>=4);
    g.evoFun.nextBox=1e6f;                                             // the tests below place their own
    bool walkable=true;for(const auto& p:g.evoFun.spots)walkable&=!g.circleBlocked(p.x,p.z,p.y,.38f,1.9f,0)&&!g.trav.waterAt(p)&&std::fabs(g.groundHeightAt(p.x,p.z,.38f,p.y,.2f)-p.y)<.1f;
    check("every place is open, dry floor",walkable);
    const Vec3 open=g.evoFun.spots.empty()?g.player.pos:g.evoFun.spots[0];
    auto body=[&]()->Enemy&{for(auto& e:g.enemies)if(e.pvpBotId==bid)return e;return g.enemies.back();};
    auto ready=[&](float armor=0){
        for(int id:{me,bid}){auto* p=g.pvpm.find(id);if(p->life<=0)p->life=1;p->alive=p->present=p->connected=true;p->health=100;p->armor=armor;p->protectUntil=0;p->respawnAt=-1;}
        g.state=ST_PLAY;g.player.health=100;g.player.armor=armor;g.spawnShield=0;g.player.pos=open;g.player.vel={};g.player.onGround=true;g.player.yaw=0;g.player.pitch=0;g.pvpm.setPos(me,open);
        auto& e=body();e.alive=true;e.health=100;e.pos=open+Vec3(0,0,-1.5f);e.vel={};g.pvpm.setPos(bid,e.pos);
    };
    auto stage=[&](int id,int st){g.pvpm.find(id)->evolutionStage=g.pvpm.find(id)->score=st;if(id==me)g.pvpEvolutionSyncLoadout(true);};
    g.pvpm.t=20;stage(me,last);
    bool survives=true,second=true,armoured=true;
    for(int rules:{(int)EVO_RULE_ALL,0})for(float dmg:{85.f,113.334f,170.f,220.f})for(bool head:{false,true}){
        g.pvpm.over=false;g.pvpm.evolutionFun=rules;ready();g.pvpm.t+=1;
        survives&=g.pvpDamage(me,bid,dmg,head,open,W_KATANA)&&g.pvpm.find(bid)->alive&&g.pvpm.find(bid)->health==40;
        survives&=!g.pvpDamage(me,bid,dmg,head,open,W_KATANA)&&g.pvpm.find(bid)->health==40;                     // the same swing again
        g.pvpm.t+=.35f;g.pvpDamage(me,bid,dmg,head,open,W_KATANA);second&=!g.pvpm.find(bid)->alive&&g.pvpm.over&&g.pvpm.winnerPlayer==me;
        g.pvpm.over=false;stage(me,last);ready(100);g.pvpm.t+=1;armoured&=g.pvpDamage(me,bid,dmg,head,open,W_KATANA)&&g.pvpm.find(bid)->health==76;
    }
    check("slash, back slash, finisher and dash all leave a healthy player at 40, with the switches on or off",survives);check("the second clean hit kills and wins",second);check("armour helps on top",armoured);
    g.pvpm.over=false;g.pvpm.evolutionFun=EVO_RULE_ALL;stage(bid,last);ready();g.pvpm.t+=1;const bool one=g.pvpDamage(bid,me,170,true,body().pos,W_KATANA);
    check("a bot's katana follows the same rule",one&&g.pvpm.find(me)->alive&&g.pvpm.find(me)->health==40);stage(bid,0);
    // real inputs
    stage(me,last);ready();g.pvpm.t+=1;g.meleeTimer=0;g.katanaChain=2;g.katanaChainT=.7f;g.melee();g.meleeStrike();
    check("the real finisher swing obeys it",g.pvpm.find(bid)->alive&&g.pvpm.find(bid)->health==40);
    ready();g.pvpm.t+=1;g.meleeTimer=g.throwTimer=0;g.katanaDashCooldown=g.katanaDashT=0;g.weapons[W_KATANA].switchTimer=g.weapons[W_KATANA].cooldown=0;g.player.stamina=1;
    const bool dash=g.katanaPowerAttack();for(int i=0;i<12;i++)g.updateKatanaDash(.02f);check("the real dash obeys it",dash&&g.pvpm.find(bid)->alive&&g.pvpm.find(bid)->health==40);
    // golden katana
    ready();check("the holder is golden, ten percent faster",g.evoFunGolden(me)&&g.evoFunSpeed(me)>=1.10f-.001f&&!g.evoFunGolden(bid));
    g.pvpm.evolutionFun=EVO_RULE_ALL&~EVO_RULE_GOLD;g.evoFun.rules=g.pvpm.evolutionFun;check("without the switch there is only the old warning drone",!g.evoFunGolden(me)&&pvpEvolutionKatanaMarked(g.pvpm,*g.pvpm.find(me))&&g.evoFunSpeed(me)==g.pvpm.evolutionRushScale(me));
    g.pvpm.evolutionFun=g.evoFun.rules=EVO_RULE_ALL;stage(bid,last);stage(me,0);check("a golden rival is marked through walls",g.evoFunMark(bid)==0);g.pvpm.find(bid)->protectUntil=g.pvpm.t+2;check("but not while protected after a respawn",g.evoFunMark(bid)==-1);
    stage(bid,0);
    // slap with real input
    stage(me,2);stage(bid,3);ready();g.pvpm.t+=30;g.pvpm.find(bid)->evolution.spawnAt=0;g.meleeTimer=0;g.weapons[g.curWeapon].mag=1;g.player.health=g.pvpm.find(me)->health=40;
    g.melee();const bool swung=g.meleeTimer>0;g.meleeStrike();g.meleeTimer=0;g.pvpm.t+=.6f;g.melee();g.meleeStrike();
    check("two real gun butts slap a bot back one gun, for fifty health and a full magazine",swung&&!g.pvpm.find(bid)->alive&&g.pvpm.find(bid)->evolutionStage==2&&g.pvpm.find(me)->evolutionStage==2&&g.pvpm.find(me)->health==90&&g.weapons[g.curWeapon].mag==WEAPONS[g.curWeapon].magSize);
    ready();g.pvpm.t+=30;g.pvpm.evolutionFun=0;g.meleeTimer=0;g.melee();check("with the switch off the gun butt stays down",g.meleeTimer==0&&!g.pvpDamage(me,bid,55,false,open,-2));g.pvpm.evolutionFun=EVO_RULE_ALL;
    // bot slap
    auto dbg=[&](){logLine("[evolutionfun] DBG%d on=%d over=%d epoch=%d/%d mode=%d active=%d me(alive%d hp%.0f life%d pres%d conn%d stage%d) bot(alive%d hp%.0f life%d stage%d) enemies=%d t=%.1f state=%d",__LINE__,g.evoFunOn(),g.pvpm.over,g.evoFun.epoch,g.pvpm.epoch,g.pvpm.mode,g.pvpm.active,g.pvpm.find(me)->alive,g.pvpm.find(me)->health,g.pvpm.find(me)->life,g.pvpm.find(me)->present,g.pvpm.find(me)->connected,g.pvpm.find(me)->evolutionStage,g.pvpm.find(bid)->alive,g.pvpm.find(bid)->health,g.pvpm.find(bid)->life,g.pvpm.find(bid)->evolutionStage,(int)g.enemies.size(),g.pvpm.t,(int)g.state);};dbg();
    stage(me,3);bool botSlap=false;for(int i=0;i<400&&!botSlap;i++){ready();g.pvpm.t+=.05f;g.gameTime+=.05f;const float hp=g.pvpm.find(me)->health;auto& e=body();e.yaw=PI;g.evoFunBotSlap(e,*g.pvpm.find(bid),g.pvpm.find(me),1.5f,true,.8f,.05f);e.reaction=std::max(0.f,e.reaction-.05f);botSlap=g.pvpm.find(me)->health<hp;}
    check("bots slap people who stand too close",botSlap);
    dbg();
    // shapes
    ready();auto shoot=[&](float y,float& mult){float t;int idx;const Vec3 from=open+Vec3(0,y,2.5f);mult=0;return g.rayEnemy(from,Vec3(0,0,-1),20,t,idx,mult)&&idx>=0;};
    auto& e=body();e.yaw=PI;e.operatorWeapon=W_M4;enemyAnimUpdate(e,.016f,g.gameTime);
    float mult=0;const float top=g.actorTop(bid);const bool normalHead=shoot(top-.12f,mult)&&mult>1.5f;const bool above=shoot(top+.12f,mult);
    evoFxGive(g.evoFun,g.pvpm,bid,EFX_BIGHEAD,30);const float bigTop=g.actorTop(bid);const bool big=shoot(top+.12f,mult)&&mult>1.5f;
    check("a big head is as easy to hit as it looks",normalHead&&!above&&big&&bigTop>top+.2f);
    g.evoFun.find(bid)->until[EFX_BIGHEAD]=0;evoFxGive(g.evoFun,g.pvpm,bid,EFX_TINY,30);e.scale=1;e.funScale=1;g.updatePvpBots(.0001f);
    const float tinyTop=g.actorTop(bid);check("a pocket sized body is a pocket sized target",std::fabs(tinyTop-top*.6f)<.12f&&!shoot(top-.12f,mult)&&shoot(tinyTop-.08f,mult)&&std::fabs(body().scale-.6f)<.01f);
    g.evoFun.find(bid)->until[EFX_TINY]=0;g.updatePvpBots(.0001f);check("and grows back exactly",std::fabs(body().scale-1)<.001f&&std::fabs(g.actorTop(bid)-top)<.06f);
    dbg();logLine("[evolutionfun] DBG tops %.2f big %.2f tiny %.2f scale %.2f heads %d/%d/%d",top,bigTop,tinyTop,body().scale,normalHead,above,big);
    // movement
    auto still=[&](){for(auto& p:g.evoFun.players)for(float& u:p.until)u=0;for(float& u:g.evoFun.until)u=0;ready();g.pvpm.setPos(bid,open+Vec3(30,0,30));g.clearGameplayInput();g.player.stamina=1;};
    auto peak=[&](bool hold,int taps){float best=0;g.keys[g_set.key[ACT_JUMP]]=true;g.pressed[g_set.key[ACT_JUMP]]=true;
        for(int i=0;i<200;i++){g.gameTime+=.01f;g.updatePlayer(.01f);g.pressed[g_set.key[ACT_JUMP]]=false;if(!hold)g.keys[g_set.key[ACT_JUMP]]=false;
            if(taps>0&&g.player.vel.y<0&&!g.player.onGround){taps--;g.keys[g_set.key[ACT_JUMP]]=true;g.pressed[g_set.key[ACT_JUMP]]=true;}best=std::max(best,g.player.pos.y-open.y);}
        return best;};
    still();const float plainJump=peak(false,3);still();evoFxGive(g.evoFun,g.pvpm,me,EFX_JUMPS,30);const float triple=peak(false,5);
    still();evoFxGive(g.evoFun,g.pvpm,me,EFX_MOON,30);const float moon=peak(false,0);still();evoFxGive(g.evoFun,g.pvpm,me,EFX_JETPACK,30);const float jet=peak(true,0);
    logLine("[evolutionfun] jump heights: normal %.2f triple %.2f moon %.2f jetpack %.2f",plainJump,triple,moon,jet);
    check("triple jump, moon boots and jetpack lift real bodies, inside the arena",plainJump>.5f&&triple>plainJump*2.2f&&triple<plainJump*3.4f&&moon>plainJump*1.6f&&jet>3&&jet<9.5f);
    auto glide=[&](){g.player.vel=Vec3(5,0,0);g.player.onGround=true;const Vec3 at=g.player.pos;for(int i=0;i<60;i++)g.updatePlayer(.01f);return length(g.player.pos-at);};
    still();const float grip=glide();still();evoFxGive(g.evoFun,g.pvpm,me,EFX_ICE,30);const float ice=glide();check("ice shoes slide",ice>grip*1.8f&&ice<4);
    still();check("everything is normal again afterwards",std::fabs(peak(false,3)-plainJump)<.05f&&g.evoFunSpeed(me)==g.pvpm.evolutionRushScale(me));
    still();evoFxGive(g.evoFun,g.pvpm,me,EFX_TINY,30);for(int i=0;i<60;i++)g.updatePlayer(.01f);const float lowEye=g.player.eye;still();for(int i=0;i<60;i++)g.updatePlayer(.01f);
    check("a pocket sized player looks from lower down and stands up where they were",lowEye<1.2f&&lowEye>.8f&&g.player.eye>1.6f&&!g.circleBlocked(g.player.pos.x,g.player.pos.z,g.player.pos.y,.36f,1.8f,.1f));
    dbg();
    // endless ammo, bubble, shuffle, swap, chicken
    still();stage(me,1);g.pvpm.find(bid)->health=100;evoFxGive(g.evoFun,g.pvpm,me,EFX_BUBBLE,10);g.pvpm.t+=1;g.pvpDamage(bid,me,40,false,open,g.pvpm.evolutionGun(*g.pvpm.find(bid)));check("the bubble saves real health",g.pvpm.find(me)->health==100&&g.evoFun.find(me)->bubble==20);
    still();stage(me,1);g.pvpm.find(bid)->evolutionStage=last;g.pvpm.evolutionShuffle=3;g.pvpm.evolutionShuffleFrom=g.pvpm.t;g.pvpm.evolutionShuffleUntil=g.pvpm.t+10;g.pvpEvolutionSyncLoadout();
    const int borrowed=g.curWeapon;check("a shuffle lends a real gun and leaves the katana alone",borrowed==g.pvpm.evolutionGun(*g.pvpm.find(me))&&WEAPONS[borrowed].kind==0&&g.weapons[borrowed].mag>0&&g.pvpm.evolutionGun(*g.pvpm.find(bid))==W_KATANA&&g.pvpm.find(me)->evolutionStage==1);
    ready();g.pvpm.t+=1;g.pvpDamage(me,bid,5000,false,open,borrowed);check("kills with the borrowed gun climb the ladder",g.pvpm.find(me)->evolutionStage==2&&g.pvpm.find(bid)->evolutionStage==last);
    g.pvpm.t+=11;g.pvpEvolutionSyncLoadout();check("the own gun comes back",g.curWeapon==g.pvpm.evolutionWeapon(2));g.pvpm.evolutionShuffle=0;
    still();stage(bid,0);auto& mover=body();const Vec3 there=g.evoFun.spots.size()>1?g.evoFun.spots[1]:open+Vec3(2,0,0);mover.pos=there;g.pvpm.setPos(bid,there);g.evoFun.epoch=g.pvpm.epoch;g.evoFunSwap(me);g.evoFunPresent(.01f);
    check("a place swap puts both on proven ground",length(g.player.pos-there)<.6f&&length(body().pos-open)<.6f);
    still();g.pvpm.setPos(bid,body().pos=open+Vec3(3,0,0));g.pvpm.find(me)->evolutionStage=5;evoItemGive(g.evoFun,g.pvpm,EVI_CHICKEN,(g.evoFun.box.opener=bid,g.evoFun.box.openerLife=g.pvpm.find(bid)->life,bid));
    for(int i=0;i<600;i++){g.pvpm.t+=.02f;g.gameTime+=.02f;g.evoFunChickenTick(.02f);}check("the chicken finds the leader, pecks, and never kills",g.evoFun.chicken.serial>0&&g.pvpm.find(me)->health<100&&g.pvpm.find(me)->health>=25&&g.pvpm.find(me)->alive);
    // a long, wild match: nothing sticks, nothing leaves the ladder
    still();g.evoFun.nextBox=g.pvpm.t;bool sane=true;int boxes=0;
    for(int i=0;i<16000&&!g.pvpm.over;i++){
        g.pvpm.t+=.02f;g.gameTime+=.02f;g.frameTime=.02f;const auto& box=g.evoFun.box;
        if(box.phase==EVB_LANDED&&i%200==0){g.player.pos=box.pos;g.player.vel={};g.pvpm.setPos(me,box.pos);}
        if(box.phase==EVB_RESULT)boxes=std::max(boxes,box.serial);
        if(g.pvpm.find(me)->health<=0||!g.pvpm.find(me)->alive){ready();g.pvpm.find(me)->life++;}
        g.evoFunUpdate(.02f);g.pvpEvolutionSyncLoadout();
        for(const auto& p:g.pvpm.pl)sane&=p.evolutionStage>=0&&p.evolutionStage<=last&&std::isfinite(p.health)&&p.health<=100;
        sane&=std::isfinite(length(g.player.pos))&&g.curWeapon==g.pvpm.evolutionGun(*g.pvpm.find(me));
    }
    check("five minutes of boxes ("+std::to_string(boxes)+") keep the ladder, the guns and the bodies sane",sane&&boxes>=4);
    const int oldEpoch=g.pvpm.epoch;g.pvpStop();check("leaving clears everything",g.evoFun.epoch==0&&g.evoFun.players.empty()&&g.evoMsg.queue.empty()&&!g.evoFunOn());
    g.matchApplied.setEvolutionFun(EVO_RULE_GOLD);g.pvpStart(PVP_EVOLUTION);check("a rematch keeps the host's choices",g.pvpm.epoch!=oldEpoch&&g.pvpm.evolutionFun==EVO_RULE_GOLD&&g.evoFun.box.serial==0);
    g.pvpStop();g.matchApplied=matchset::Config();g.pvpStart(PVP_FFA);g.pvpm.addPlayer(77,1,"OTHER");for(auto& p:g.pvpm.pl){p.alive=p.present=p.connected=true;p.life=std::max(1,p.life);p.health=100;p.armor=0;p.protectUntil=0;}
    g.pvpm.t=20;g.pvpDamage(me,77,170,false,g.player.pos,W_KATANA);check("in other modes the katana finisher still kills at once and no fun rule runs",!g.pvpm.find(77)->alive&&!g.evoFunOn()&&g.evoFunSpeed(me)==1&&g.evoFunGravity(me)==1);
    g.pvpStop();
    if(std::getenv("MW4_EVO_FUN_ALLMAPS"))for(int i=0;i<mapDefCount();i++){const auto* d=&mapDef(i);const auto* rules=pvpRulesForMap(i);if(!rules||!rules->supports(PVP_EVOLUTION))continue;
        g.mapIndex=i;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.pvpBotCount=0;g.pvpStart(PVP_EVOLUTION);check("box places on "+std::string(d->key)+": "+std::to_string(g.evoFun.spots.size()),g.evoFun.spots.size()>=2);g.pvpStop();}
    g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=ro;
    logLine("[evolutionfun] %d passed, %d failed",passed,failed);return failed;
}
