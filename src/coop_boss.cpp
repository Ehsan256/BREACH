#include "game.h"
#include <algorithm>

float Game::coopBossDamage(Enemy&e,float damage,bool head) {
    if(!waveSupportActive()||e.zombie||e.type!=ET_BOSS)return damage;
    auto&s=coopTactics;auto&b=s.bosses[e.netId];b.id=e.netId;
    const float applied=b.armor>0&&!head?damage*.8f:damage;
    if(net.active()&&!net.isHost())return applied;
    const float before=b.armor;
    b.armor=std::max(0.f,b.armor-damage*(head?2.f:1.f)/std::max(1.f,e.maxHealth*.10f));
    if(before>0&&b.armor<=0){b.phase=1;addFeed("BOSS PLATES BROKEN / HEADSHOTS INTERRUPT WINDUPS",{.5f,1,.75f});coopTacticsSync(true);}
    if(head&&b.armor<=0&&e.atkT>0) {
        b.interrupt+=damage/std::max(1.f,e.maxHealth);
        if(b.interrupt>=.025f){e.atkT=e.tele=e.chargeT=0;e.atkCd=3;b.interrupt=0;b.stagger=2;addFeed("BOSS ATTACK INTERRUPTED / PUSH NOW",{.5f,1,.75f});coopTacticsSync(true);}
    }
    return applied;
}
bool Game::coopBossThink(Enemy&e,float dt) {
    if(!waveSupportActive())return false;
    auto&s=coopTactics;auto&b=s.bosses[e.netId];b.id=e.netId;
    if(e.health<e.maxHealth*.5f)b.phase=2;
    if(e.atkT<=0)b.interrupt=0;
    if(b.source) {
        const auto source=std::find_if(s.builds.begin(),s.builds.end(),[&](const tactics::Build&o){return o.id==b.source&&o.hp>0&&o.expires>s.clock;});
        if(source==s.builds.end()){b.source=0;b.stagger=2.5f;e.atkT=e.tele=e.chargeT=0;e.atkCd=4;addFeed("SUMMON SOURCE DESTROYED / BOSS STAGGERED",{.5f,1,.75f});coopTacticsSync(true);}
    }
    if(b.stagger>0){b.stagger=std::max(0.f,b.stagger-dt);e.tele=0;e.vel={};e.curSpd=0;return true;}
    return false;
}
void Game::coopBossSource(Enemy&e) {
    if(!waveSupportActive()||(net.active()&&!net.isHost()))return;
    auto&s=coopTactics;auto&b=s.bosses[e.netId];b.id=e.netId;
    e.bossSummonCd=18;if(b.source||s.builds.size()>=8)return;
    tactics::Build source;source.id=s.nextId++;source.kind=2;source.boss=e.netId;source.pos=ringPoint(e.pos,5,8);
    source.hp=source.maximum=120.f*(waveScaling?zbal::gunWaveScale(wave):1.f);source.expires=s.clock+25;source.pulse=2;
    s.builds.push_back(source);b.source=source.id;b.phase=2;
    addFeed("SUMMON SOURCE OPEN / SHOOT THE ORANGE CONDUIT",{1,.6f,.3f});coopTacticsSync(true);
}
