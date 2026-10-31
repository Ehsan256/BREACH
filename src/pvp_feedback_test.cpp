#include "pvp_feedback.h"
#include <cstdio>
#include <limits>

int runPvpFeedbackTests() {
    int checks=0,failed=0;
    auto check=[&](bool ok,const char* name){checks++;if(!ok){failed++;std::printf("[pvp-feedback] FAIL %s\n",name);}};
    PvpKillFeedback f;
    check(!f.active()&&f.visual().alpha==0,"fresh match has no elimination graphic");
    check(!f.confirm(1,"ALLY",true,false)&&!f.active()&&f.combo==0,"uncredited events cannot animate or advance a combo");
    check(!f.confirm(0,"BAD",false,true)&&!f.confirm(-7,"BAD",false,true),"nonpositive event ids rejected");
    check(f.confirm(1,"RIVAL",false,true)&&f.active()&&f.combo==1&&f.victim=="RIVAL","confirmed opponent kill creates one presentation");
    f.update(.12f);float age=f.age;
    check(!f.confirm(1,"REPLAY",true,true)&&f.age==age&&!f.head&&f.victim=="RIVAL","replay cannot restart animation or change its victim");
    check(f.visual().alpha>.99f&&f.visual().scale>1,"initial easing remains readable with a bounded scale pop");
    f.update(.5f);check(f.confirm(3,"SECOND",true,true)&&f.combo==2&&f.head&&f.duration>1.9f,"close confirmed kills upgrade to headshot multikill");
    check(f.confirm(2,"REORDERED",false,true)&&f.combo==3&&!f.confirm(2,"REPEAT",false,true),"unseen reordered confirmation accepted once");
    f.update(3.26f);check(!f.active()&&f.visual().alpha==0,"elapsed lifetime retires the entire graphic");
    check(f.confirm(4,"NEW",false,true)&&f.combo==1,"kill outside combo interval starts a fresh sequence");
    f.breakCombo();check(f.confirm(5,"AFTER DEATH",false,true)&&f.combo==1,"death breaks multikill sequence");
    f.update(.2f);auto before=f.visual();age=f.age;
    f.update(-1);f.update(std::numeric_limits<float>::quiet_NaN());f.update(std::numeric_limits<float>::infinity());
    check(f.age==age&&f.visual().alpha==before.alpha,"invalid elapsed time preserves finite state");
    bool bounded=true;
    for(int id=6;id<=600;id++)bounded&=f.confirm(id,std::string(300,'X'),id%2,true)&&f.combo<=16&&f.victim.size()<=24;
    check(bounded&&f.seen.size()==128,"event floods preserve fixed history bounded names and combo cap");
    check(!f.confirm(1,"ANCIENT",true,true)&&!f.confirm(471,"ANCIENT",true,true),"ancient delayed packets cannot revive retired feedback");
    check(f.confirm(601,"\n\r\t",false,true)&&f.victim=="OPPONENT","empty and control-only names use safe fallback");
    f.reset();check(f.newest==0&&f.combo==0&&f.victim.empty()&&!f.active()&&f.confirm(1,"NEXT MATCH",false,true),"new-match reset clears replay window and previous victim");
    bool envelope=true;float peak=0;
    for(int i=0;i<250;i++){auto v=f.visual();envelope&=std::isfinite(v.alpha)&&v.alpha>=0&&v.alpha<=1&&v.scale>=1&&v.scale<=1.181f&&v.slide>=0&&v.slide<=18.01f&&v.burst>=0&&v.burst<=1;peak=std::max(peak,v.alpha);f.update(.01f);}
    check(envelope&&peak>.99f&&!f.active(),"full animation envelope is finite bounded readable and ends");
    f.confirm(2,"HITCH",true,true);f.update(1000);
    check(!f.active()&&f.sinceKill==99&&f.visual().alpha==0,"long frame expires feedback without catch-up flashes");
    auto r=pvpRespawnVisual(false,false,true,false,2,2);
    check(r.status==PVP_RESPAWN_HIDDEN,"non-PvP modes never show the new respawn card");
    check(pvpRespawnVisual(true,true,true,false,1,2).status==PVP_RESPAWN_HIDDEN&&pvpRespawnVisual(true,false,false,false,1,2).status==PVP_RESPAWN_HIDDEN,"match end and living player hide respawn card");
    r=pvpRespawnVisual(true,false,true,false,2,2);
    check(r.status==PVP_RESPAWN_COUNTDOWN&&r.seconds==2&&r.progress==0,"host two-second deadline starts a two-second countdown");
    r=pvpRespawnVisual(true,false,true,false,.75f,2);
    check(r.seconds==1&&std::fabs(r.progress-.625f)<.001f,"fractional deadline rounds up while progress remains continuous");
    r=pvpRespawnVisual(true,false,true,false,0,2);
    check(r.status==PVP_RESPAWN_DEPLOYING&&r.seconds==0&&r.progress==1,"zero deadline waits for authoritative grant instead of another second");
    check(pvpRespawnVisual(true,false,true,true,0,2).status==PVP_RESPAWN_ROUND,"round modes retain waiting-for-round semantics");
    check(pvpRespawnVisual(true,false,true,false,-1,2).status==PVP_RESPAWN_WAIT&&pvpRespawnVisual(true,false,true,false,std::numeric_limits<float>::quiet_NaN(),2).status==PVP_RESPAWN_WAIT,"absent or malformed deadline does not fabricate a countdown");
    r=pvpRespawnVisual(true,false,true,false,10000,0);
    check(r.seconds==99&&r.progress==0,"extreme deadline and zero duration stay bounded");
    std::printf("[pvp-feedback] %d checks, %d failures\n",checks,failed);return failed;
}

#ifdef PVP_FEEDBACK_TEST_MAIN
int main(){return runPvpFeedbackTests();}
#endif
