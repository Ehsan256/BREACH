#include "game.h"
#include "mapdef.h"
#include "extraction_assets.h"
#include <memory>
#include <cmath>
#include <cstdio>

int runInfectionScreamerTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[infection-screamer] %s %s",ok?"PASS":"FAIL",name);};
    auto fixture=std::make_unique<Game>();auto& g=*fixture;const auto saved=g_set;
    const auto* map=mapDefByKey("foundry");if(!map)return 1;
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;
    if(!g.net.host(0,false,map->id,"SCREAM_TEST"))return 1;
    for(int id=2;id<=4;++id){NetPlayer p;p.id=id;p.name="PEER";p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
    g.pvpStart(PVP_INFECTION);g.pvpm.infectionStarters={1,3,4};g.pvpUpdate(10);
    g.clearGameplayInput();g.player.pos={};g.player.yaw=g.player.pitch=0;g.colliders.clear();g.ballisticWorld.clear();g.buildCollisionGrid();
    for(auto& p:g.pvpm.pl){p.protectUntil=0;p.pos={float(p.id*4),0,0};}
    auto* owner=g.pvpm.find(2);owner->infection.kind=owner->infection.selected=INFECTION_SCREAMER;
    const int epoch=g.pvpm.epoch,life=owner->life;
    check("fourth form has a distinct model and balanced melee stats",INFECTION_CLASS_COUNT==12 && infectionClassDef(3).creature==XC_SIREN && infectionClassDef(3).health==140);
    check("only living current-life Screamers can activate",!g.infectionScream(1,epoch,g.pvpm.find(1)->life) && !g.infectionScream(2,epoch-1,life) && !g.infectionScream(2,epoch,life-1));
    owner->protectUntil=g.pvpm.t+1;check("spawn protection cannot be used to scream safely",!g.infectionScream(2,epoch,life));owner->protectUntil=0;
    check("host accepts the first of three screams per life",g.infectionScream(2,epoch,life) && owner->infection.screamUsed==1 && owner->infection.screamSerial==1 && g.infectionScreamRemaining()==3);
    check("repeated and duplicated requests cannot extend reveal",!g.infectionScream(2,epoch,life) && owner->infection.screamSerial==1);
    check("cue reaches humans and is consumed once",g.infectionTakeScreamCue(*owner) && !g.infectionTakeScreamCue(*owner));
    check("humans cannot see scream target markers",!g.infectionScreamReveals(3));
    auto* local=g.pvpm.find(1);local->team=INFECTION_INFECTED;
    check("every infected ally sees living human targets only",g.infectionScreamReveals(3) && g.infectionScreamReveals(4) && !g.infectionScreamReveals(2));
    g.pvpm.find(3)->alive=false;g.pvpm.find(4)->team=INFECTION_INFECTED;
    check("dead and newly converted targets immediately disappear",!g.infectionScreamReveals(3) && !g.infectionScreamReveals(4));
    g.pvpm.find(3)->alive=true;g.pvpm.find(4)->team=INFECTION_SURVIVOR;
    g.pvpm.t+=2.99f;check("reveal remains active just before deadline",g.infectionScreamReveals(3));
    g.pvpm.t+=.02f;check("reveal expires at three seconds",!g.infectionScreamReveals(3) && g.infectionScreamRemaining()==0);
    g.infectionHeardScreams.clear();check("expired snapshots do not replay old audio",!g.infectionTakeScreamCue(*owner));
    for(int charge=2;charge<=3;++charge){
        check("next charge starts a fresh three-second reveal",g.infectionScream(2,epoch,life)&&owner->infection.screamUsed==charge&&g.infectionScreamRemaining()==3);
        check("repeated input during reveal consumes no extra charge",!g.infectionScream(2,epoch,life)&&owner->infection.screamUsed==charge);
        g.pvpm.t+=3.1f;
    }
    check("fourth scream is rejected even after reveal expires",!g.infectionScream(2,epoch,life)&&owner->infection.screamSerial==3);
    g.pvpm.spawnNow(2,{});owner=g.pvpm.find(2);owner->protectUntil=0;
    check("respawn refills three screams and rejects previous-life input",owner->infection.screamUsed==0 && !g.infectionScream(2,epoch,life) && g.infectionScream(2,epoch,owner->life) && owner->infection.screamSerial==4);
    check("new-life cue plays once",g.infectionTakeScreamCue(*owner) && !g.infectionTakeScreamCue(*owner));
    auto snap=g.pvpm.snapshot();snap.seq=555;PvpSnapshot decoded;
    check("fourth form, charge, cue and timestamp survive snapshot",pvpDecodeState(pvpEncodeState(snap).c_str(),decoded) && decoded.pl[1].infection.kind==3 && decoded.pl[1].infection.screamUsed==1 && decoded.pl[1].infection.screamSerial==4 && std::fabs(decoded.pl[1].infection.screamAt-owner->infection.screamAt)<.06f);
    snap.pl[1].infection.screamUsed=4;check("invalid charges rejected",!pvpDecodeState(pvpEncodeState(snap).c_str(),decoded));
    snap.pl[1].infection.screamUsed=1;snap.pl[1].infection.screamAt=g.pvpm.t+4;check("forged future scream rejected",!pvpDecodeState(pvpEncodeState(snap).c_str(),decoded));
    g_set.infectedClass=3;settingsSaveTo("screamer-settings-test.cfg");g_set.infectedClass=0;settingsLoadFrom("screamer-settings-test.cfg");std::remove("screamer-settings-test.cfg");
    check("Screamer selection persists in settings",g_set.infectedClass==3);
    local->infection.kind=local->infection.selected=INFECTION_SPITTER;local->protectUntil=0;g.infectionPreference=INFECTION_SPITTER;g.player.health=125;g.pvpAppliedLife=local->life;g.meleeTimer=0;g.gameTime=50;
    g.mousePressed[1]=true;g.infectionClassInput();g.clearGameplayInput();
    check("right click no longer throws poison",g.pvpm.infection.spit.empty());
    g.keys[VK_SHIFT]=true;g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionClassInput();g.infectionFieldInput();g.clearGameplayInput();
    check("G throws one poison projectile while sprinting without also howling",g.pvpm.infection.spit.size()==1 && local->infection.device!=INFECTION_DEVICE_HOWL);
    const Vec3 before=g.pvpm.infection.spit.empty()?Vec3():g.pvpm.infection.spit[0].pos;
    g.infectionClassUpdate(.05f);
    check("poison waits for the release portion of the animation",!g.pvpm.infection.spit.empty() && length(g.pvpm.infection.spit[0].pos-before)<.001f);
    g.pvpm.t+=INFECTION_SPIT_WINDUP;g.infectionClassUpdate(.05f);
    g.pvpm.t+=.05f;g.infectionClassUpdate(.05f);
    check("poison moves after wind-up",!g.pvpm.infection.spit.empty() && length(g.pvpm.infection.spit[0].pos-before)>.1f);
    local->infection.kind=local->infection.selected=INFECTION_SCREAMER;local->infection.screamUsed=0;
    g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionFieldInput();g.clearGameplayInput();
    check("G routes to Screamer ability and does not howl",local->infection.screamUsed==1 && local->infection.device!=INFECTION_DEVICE_HOWL);
    check("special classes cannot invoke the old howl over LAN",!g.infectionFieldAction(1,epoch,local->life,'H'));
    Enemy e;e.creature=XC_SIREN;e.screamForm=true;e.alive=true;e.scale=.92f;e.atkKind=4;
    bool valid=true;size_t count=0;std::vector<Vertex> vertices;
    for(int phase=0;phase<=20;++phase){e.tele=phase/20.f;e.atkT=.1f;valid&=extractionSampleImported(e,1,vertices);count=vertices.size();
        for(const auto& v:vertices)valid&=std::isfinite(v.pos.x+v.pos.y+v.pos.z) && v.pos.y>=0 && v.pos.y<3;}
    check("long-haired mesh evaluates through the full scream clip",valid && count>4000);
    e.alive=false;valid=true;for(int f=0;f<20;++f){e.deathTime=f*.1f;valid&=extractionSampleImported(e,1,vertices);for(const auto& v:vertices)valid&=v.pos.y>=0;}
    check("hair and gown remain above ground throughout death",valid);
    check("recorded scream bank loads",g.audio.initOffline(false,false) && g.audio.isSampled(SND_INFECTION_SCREAM));
    check("global scream takes precedence over the merged zombie voice channel",g.infectionScreamRemaining()>0 && !g.infectionVoiceSpeak(2,owner->pos,0,40,1,4));
    g.infectionFieldAudio();std::vector<short> pcm(44100*3*2);g.audio.renderOffline(pcm.data(),44100*3);
    int peak=0;double energy=0;for(short s:pcm){peak=std::max(peak,std::abs(int(s)));energy+=double(s)*s;}
    check("actual scream mix is audible and unclipped",peak>5000 && peak<32767 && energy>1e9);
    g.pvpm.start(*g.pvpm.rules,PVP_INFECTION);bool fresh=true;for(const auto& p:g.pvpm.pl)fresh&=!p.infection.screamUsed && !p.infection.screamSerial;
    check("rematch clears all scream events and charges",fresh && g.infectionScreamRemaining()==0);
    g.pvpStop();g.net.leave();g_set=saved;
    logLine("[infection-screamer] summary %d passed %d failed",passed,failed);return failed;
}
