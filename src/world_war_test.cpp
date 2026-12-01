#include "game.h"
#include "models.h"
#include "mapdef.h"
#include <memory>
#include <set>
#include <cmath>
#include <cstring>

namespace {
// Intersect the actual triangles, not just the sight dimensions. This catches a
// capped aperture, a receiver crossing the aim line or a front post above it.
bool weaponMeshRay(const MeshBuilder& mesh,Vec3 origin,Vec3 direction,float range) {
    for(size_t i=0;i+2<mesh.indices.size();i+=3) {
        Vec3 a=mesh.vertices[mesh.indices[i]].pos;
        Vec3 e=mesh.vertices[mesh.indices[i+1]].pos-a,f=mesh.vertices[mesh.indices[i+2]].pos-a;
        Vec3 p=cross(direction,f);float determinant=dot(e,p);
        if(std::fabs(determinant)<1e-10f)continue;
        Vec3 t=origin-a;float u=dot(t,p)/determinant;if(u<0||u>1)continue;
        Vec3 q=cross(t,e);float v=dot(direction,q)/determinant;if(v<0||u+v>1)continue;
        float hit=dot(f,q)/determinant;if(hit>=0&&hit<range)return true;
    }
    return false;
}
}

int runWorldWarTests(Game& g){
    int pass=0,fail=0;
    auto ck=[&](const std::string& n,bool ok){(ok?pass:fail)++;logLine("[ww2] %s %s",ok?"PASS":"FAIL",n.c_str());};
    const auto savedSettings=g_set;const auto profile=prog::g_prof;bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;
    const auto* d=mapDefByKey("saint_martin");ck("visible 1944 map registered",d&&!d->hidden&&d->id==24);
    if(!d)return fail;
    g.mapIndex=d->id;g.gameMode=MODE_PRACTICE;g.hostilesEnabled=false;g.buildLevel();g.resetGame();g.state=ST_PLAY;
    const auto* r=pvpRulesForMap(d->id);std::string why;
    ck("authored spawns and mode rules valid",r&&r->supports(PVP_WW2)&&pvpValidateRules(*r,why));
    bool free=true,paths=true;std::vector<Vec3> positions=d->teamA;positions.insert(positions.end(),d->teamB.begin(),d->teamB.end());positions.insert(positions.end(),d->domPoints.begin(),d->domPoints.end());
    for(auto p:positions){std::vector<Vec3> path;free&=!g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,0);paths&=g.nav.findPath(d->teamA[0],p,path)&&!g.nav.lastPathPartial();}
    ck("all spawn and objective hulls clear",free);ck("navigation reaches all spawns and objectives",paths);
    std::vector<Vec3> balconyPath;
    ck("church balcony joins the navigation graph",g.nav.findPath(d->teamA[0],{-33,3.14f,3.2f},balconyPath)&&!g.nav.lastPathPartial());
    g.clearGameplayInput();g.player=PlayerState();g.player.pos={-24.6f,0,3.2f};g.keys['W']=true;g.player.yaw=PI*.5f;
    for(int i=0;i<180&&g.player.pos.x>-32.6f;i++)g.updatePlayer(1.f/60.f);
    g.keys['W']=false;for(int i=0;i<30;i++)g.updatePlayer(1.f/60.f);
    logLine("[ww2] balcony walk ended (%.2f,%.2f,%.2f)",g.player.pos.x,g.player.pos.y,g.player.pos.z);
    ck("real player hull can walk onto the choir balcony",g.player.pos.x<-32.3f&&std::fabs(g.player.pos.y-3.14f)<.05f&&g.player.onGround);
    ck("faction names retain blue=Allies / red=Axis",!strcmp(pvpTeamName(0,PVP_WW2),"ALLIES")&&!strcmp(pvpTeamName(1,PVP_WW2),"AXIS")&&!strcmp(pvpTeamName(0,PVP_TDM),"BLUE"));
    bool exclusive=true;
    for(int w=0;w<WEAPON_COUNT;w++)for(int t=0;t<2;t++)exclusive&=worldWarCanUseWeapon(w,t)==(w>=W_GARAND+t*3&&w<W_GARAND+t*3+3);
    for(int w=W_GARAND;w<W_GARAND+WW2_WEAPON_COUNT;w++)for(int skin=0;skin<SIGNATURE_COUNT;skin++)exclusive&=!operatorCanUseWeapon(w,skin);
    ck("faction arsenals are disjoint and hidden in modern modes",exclusive);
    for(int w=W_GARAND;w<W_GARAND+WW2_WEAPON_COUNT;w++){
        MeshBuilder b[VMM_COUNT],mag,action;buildWorldWarWeapon(w,b);buildWorldWarMagazine(mag,w);buildWorldWarAction(action,w);
        size_t verts=0;bool finite=true;for(auto& mesh:b){verts+=mesh.vertices.size();for(auto& v:mesh.vertices)finite&=std::isfinite(v.pos.x+v.pos.y+v.pos.z);}
        ck(std::string(WEAPONS[w].name)+" full 3D gun, moving action and reload mesh",verts>1000&&finite&&mag.indices.size()>30&&action.indices.size()>30);
        const auto sight=worldWarSight(w);
        Vec3 eye(0,sight.height+.0008f,sight.rearZ+sight.eyeRelief);
        Vec3 post(0,sight.height-.0015f,sight.frontZ+.020f);
        bool clear=true,front=false;
        for(auto* mesh:{&b[0],&b[1],&b[2],&action}) {
            clear&=!weaponMeshRay(*mesh,eye,{0,0,-1},eye.z-sight.frontZ+.025f);
            front|=weaponMeshRay(*mesh,post,{0,0,-1},.040f);
        }
        ck(std::string(WEAPONS[w].name)+" clear aim line with front post directly below it",clear&&front);
        const float muzzle=w==W_GARAND?-1.29f:w==W_KAR98?-1.34f:w==W_THOMPSON?-1.13f:w==W_MP40?-1.08f:w==W_P38?-.53f:-.466f;
        Vec3 bore(0,w==W_P38?.032f:w==W_M1911?.031f:.012f,muzzle-.005f);
        bool hollow=true;for(auto* mesh:{&b[0],&b[1],&b[2],&action})hollow&=!weaponMeshRay(*mesh,bore,{0,0,1},.021f);
        ck(std::string(WEAPONS[w].name)+" muzzle has an open recessed bore",hollow);
        ck(std::string(WEAPONS[w].name)+" presentation mesh stays within vertex budget",verts+action.vertices.size()+mag.vertices.size()<60000);
        auto aimGame=std::make_unique<Game>();auto& aim=*aimGame;
        aim.curWeapon=w;aim.adsT=1;aim.aiming=true;aim.freecam=true;aim.gameTime=0;
        aim.weapons[w]=WeaponState();aim.weapons[w].mag=WEAPONS[w].magSize;
        bool aligned=true;
        for(int preset=0;preset<VMPRESET_COUNT;preset++) {
            g_set.vmPreset=preset;aim.vm=ViewmodelState();aim.updateViewmodel(0);
            Vec3 rear=aim.vm.model.transformPoint({0,sight.height,sight.rearZ});
            Vec3 front=aim.vm.model.transformPoint({0,sight.height,sight.frontZ});
            aligned&=std::fabs(rear.x)+std::fabs(rear.y)+std::fabs(front.x)+std::fabs(front.y)<.00001f&&std::fabs(rear.z+sight.eyeRelief)<.00001f;
        }
        g_set=savedSettings;
        ck(std::string(WEAPONS[w].name)+" actual ADS pose aligns both sights in every framing preset",aligned);
        WeaponState state;state.mag=0;state.reserve=WEAPONS[w].magSize*2;reloadStart(state,w);int commits=0;
        for(int i=0;i<1000&&state.reloading;i++)if(reloadAdvance(state,w,.016f)&RE_COMMIT)commits++;
        ck(std::string(WEAPONS[w].name)+" reload commits exactly once and conserves rounds",commits==1&&state.mag==WEAPONS[w].magSize&&state.reserve==WEAPONS[w].magSize&&!state.reloading);
        ck(std::string(WEAPONS[w].name)+" iron sights reject modern attachments",weaponStockOptic(w)==OPT_IRON&&weaponOpticOf(w,OPT_SCOPE)==OPT_IRON&&!weaponCanSuppress(w)&&!weaponCanGrip(w));
    }
    for(int t=0;t<2;t++){
        MeshBuilder b[SL_COUNT];buildWorldWarHead(b,t);buildWorldWarBody(b,1);
        ck(t?"Axis helmet, anatomical head and field tunic":"Allies helmet, anatomical head and field tunic",b[SL_SKIN].vertices.size()>1000&&b[SL_HELM].vertices.size()>100&&b[SL_GEAR].vertices.size()>100);
        g.pvpStop();g.net.setPreferredTeam(t);ck("start faction match",g.pvpStart(PVP_WW2));
        ck("spawn issues only the chosen faction's weapons",[&](){for(int w=0;w<WEAPON_COUNT;w++){bool own=worldWarCanUseWeapon(w,t);if(g.weapons[w].mag!=(own?WEAPONS[w].magSize:0)||g.weapons[w].reserve!=(own?WEAPONS[w].startReserve:0))return false;}return true;}());
        ck("WWII receives two frags and one smoke, no drone or flash",g.grenadeCount(GT_FRAG)==2&&g.grenadeCount(GT_SMOKE)==1&&!g.grenadeCount(GT_DRONE)&&!g.grenadeCount(GT_FLASH));
        g.switchWeapon(worldWarWeapon(t,1));ck("faction SMG equips",g.curWeapon==worldWarWeapon(t,1));
        g.weapons[g.curWeapon].switchTimer=0;g.switchWeapon(worldWarWeapon(1-t,0));g.switchWeapon(0);ck("modern and enemy weapons cannot equip",g.curWeapon==worldWarWeapon(t,1));
        g.weapons[g.curWeapon].mag--;int rounds=g.weapons[g.curWeapon].mag;g.worldWarLoadout();g.worldWarLoadout();ck("sync never refills a living soldier",g.weapons[g.curWeapon].mag==rounds);
        g.pvpDroneRelease();ck("drone request rejected at authority",!g.pvpDroneActivate(g.pvpLocalId(),g.pvpAppliedLife,1)&&!g.pvpDroneScanning());
        const int id=g.pvpLocalId();g.pvpm.addPlayer(30,1-t,"OPPONENT");g.pvpm.find(30)->protectUntil=0;
        g.pvpm.find(id)->protectUntil=0;g.pvpm.setPos(30,g.player.pos+Vec3(0,0,-5));
        ck("host rejects enemy-faction or modern damage",!g.pvpDamage(id,30,30,false,g.player.pos,worldWarWeapon(1-t,0))&&!g.pvpDamage(id,30,30,false,g.player.pos,0)&&g.pvpm.find(30)->health==100);
        for(int i=0;i<3;i++)g.pvpDamage(id,30,48,false,g.player.pos,worldWarWeapon(t,0));
        ck("period weapon kill adds exactly one team score",!g.pvpm.find(30)->alive&&g.pvpm.teamScore[t]==1&&g.pvpm.find(id)->kills==1);
        g.pvpm.tick(1.99f,{});ck("respawn waits two seconds",!g.pvpm.find(30)->alive);
        g.pvpm.tick(.02f,{});ck("opponent waits for its manual respawn request",!g.pvpm.find(30)->alive);
        g.pvpm.find(30)->respawnRequested=true;g.pvpm.tick(.01f,{});
        ck("requested respawn restores opponent health",g.pvpm.find(30)->alive&&g.pvpm.find(30)->health==100);
        g.pvpm.teamScore[t]=74;g.pvpm.find(30)->protectUntil=0;g.pvpDamage(id,30,120,false,g.player.pos,worldWarWeapon(t,0));
        ck("75th team kill ends match with faction winner",g.pvpm.over&&g.pvpm.winnerTeam==t&&g.pvpm.summary().headline==std::string(t?"AXIS":"ALLIES")+" WINS");
        g.pvpStart(PVP_WW2);ck("new round resets kills and team totals",!g.pvpm.over&&g.pvpm.find(id)->kills==0&&g.pvpm.teamScore[0]==0&&g.pvpm.teamScore[1]==0);
    }
    g.pvpStop();g.pvpStart(PVP_TDM);ck("leaving WWII restores modern arsenal and drones",g.pvpEvolutionAllowedWeapon(0)&&!g.pvpEvolutionAllowedWeapon(W_GARAND)&&g.pvpDroneCharges==3);
    g.pvpStop();g.pvpStart(PVP_EVOLUTION);ck("Evolution keeps two full weapon rotations and finishes with katana",g.pvpm.evolutionStageCount()==41&&g.curWeapon==g.pvpm.evolutionWeapon(0)&&g.pvpm.evolutionWeapon(g.pvpm.evolutionStageCount()-1)==4);g.pvpStop();
    g_set=savedSettings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;
    logLine("[ww2] ---- %d pass, %d fail ----",pass,fail);return fail;
}

int runWorldWarNetTests(Game&){
    int pass=0,fail=0;auto ck=[&](const std::string& n,bool ok){(ok?pass:fail)++;logLine("[ww2net] %s %s",ok?"PASS":"FAIL",n.c_str());};
    const auto profile=prog::g_prof;bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>();auto& h=*host;auto& c=*client;
    auto cleanup=[&](){for(auto* g:{&h,&c}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    for(auto* g:{&h,&c}){g->mapIndex=worldWarMapId();g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->demo=false;g->clearGameplayInput();}
    h.net.setPreferredTeam(0);c.net.setPreferredTeam(1);h.playerName="ALLIED_SOLDIER";c.playerName="AXIS_SOLDIER";
    constexpr int port=25981;if(!h.net.host(port,false,h.mapIndex,h.playerName.c_str())){ck("UDP host binds",false);cleanup();return fail;}
    c.net.beginJoin(port,"127.0.0.1",c.playerName.c_str());DWORD until=GetTickCount()+800;
    do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    ck("real LAN handshake honors both faction choices",c.net.status()==NET_READY&&h.net.myTeam()==0&&c.net.myTeam()==1);
    if(c.net.status()!=NET_READY){cleanup();return fail;}
    ck("host starts WWII",h.pvpStart(PVP_WW2));
    auto step=[&](float dt){for(auto* g:{&h,&c}){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float s){for(int i=0;i<(int)std::ceil(s/.02f);i++)step(.02f);drain(100);};
    auto requestRespawns=[&](){
        for(auto* g:{&h,&c})if(g->state==ST_DEAD)g->inputKey(VK_SPACE,true,false);
        step(.02f);
        for(auto* g:{&h,&c}){g->inputKey(VK_SPACE,false,false);g->pressed[VK_SPACE]=false;}
    };
    drain(700);ck("client adopts WWII and Axis loadout",c.worldWarOn()&&c.curWeapon==W_KAR98&&h.curWeapon==W_GARAND&&c.pvpAppliedLife>0);
    if(!c.worldWarOn()){cleanup();return fail;}
    Vec3 lane;bool found=false;
    for(int z=-30;z<=30&&!found;z+=3)for(int x=-30;x<=30&&!found;x+=3){Vec3 p((float)x,0,(float)z),q=p+Vec3(0,0,-6);if(!h.circleBlocked(p.x,p.z,0,.4f,1.9f,0)&&!h.circleBlocked(q.x,q.z,0,.4f,1.9f,0)&&h.lineOfSight(p+Vec3(0,1.6f,0),q+Vec3(0,1.6f,0))){lane=p;found=true;}}
    ck("actual village shooting lane found",found);if(!found){cleanup();return fail;}
    int hid=h.net.myId(),cid=c.net.myId();
    advance(2.1f);
    c.player.pos=lane;h.player.pos=lane+Vec3(0,0,-6);c.player.yaw=0;c.player.pitch=0;
    for(auto* g:{&h,&c}){g->player.vel={};g->netPushLocal();}drain(180);
    float hp=h.player.health;c.net.hitPlayer(hid,20,false,false,W_GARAND);drain(180);c.net.hitPlayer(hid,20,false,false,0);drain(180);
    ck("host rejects wrong-faction and modern weapon reports over UDP",h.player.health==hp&&c.pvpm.find(hid)->health==hp);
    for(int w=W_GARAND;w<=W_P38;w++){
        Game& shooter=w<W_KAR98?h:c;Game& victim=w<W_KAR98?c:h;
        requestRespawns();advance(4.2f);shooter.player.pos=lane;victim.player.pos=lane+Vec3(0,0,-6);
        shooter.player.yaw=0;shooter.player.pitch=.035f;victim.player.yaw=PI;victim.player.pitch=0;
        for(auto* g:{&h,&c}){g->clearGameplayInput();g->player.vel={};g->netPushLocal();}drain(180);
        shooter.switchWeapon(w);advance(.45f);shooter.netPushLocal();drain(140);
        int sid=shooter.net.myId(),vid=victim.net.myId(),before=h.pvpm.find(sid)->kills;
        int attacks=0;
        for(;attacks<9&&h.pvpm.find(vid)->alive;attacks++){
            shooter.player.yaw=0;shooter.player.pitch=.035f;shooter.player.recoilPitch=shooter.player.recoilYaw=0;
            shooter.aiming=true;shooter.adsT=1;shooter.bloom=0;shooter.netPushLocal();drain(60);
            shooter.tryFire();advance(.12f);
            if(h.pvpm.find(vid)->alive)advance(60.f/WEAPONS[w].rpm+.03f);
        }
        ck(std::string("real shots kill and credit both peers: ")+WEAPONS[w].name,h.pvpm.find(sid)->kills==before+1&&c.pvpm.find(sid)->kills==before+1&&!h.pvpm.find(vid)->alive&&victim.player.health==0);
        ck(std::string("death delay and remote weapon identity: ")+WEAPONS[w].name,victim.state==ST_DEAD&&h.net.findById(sid)->weapon==w&&c.net.findById(sid)->weapon==w);
        if(w==W_GARAND){advance(2.2f);ck("WWII waits for a manual respawn request after the cooldown",victim.state==ST_DEAD);}
    }
    requestRespawns();advance(4.2f);ck("manual respawns restore each faction's original loadout",h.curWeapon==W_GARAND&&c.curWeapon>=W_KAR98&&c.curWeapon<=W_P38&&h.weapons[W_GARAND].mag==8&&!h.grenadeCount(GT_DRONE)&&!c.grenadeCount(GT_DRONE));
    int epoch=h.pvpm.epoch;h.pvpStart(PVP_WW2);drain(500);
    ck("LAN rematch resets both teams and kills",c.pvpm.epoch==h.pvpm.epoch&&h.pvpm.epoch>epoch&&h.pvpm.teamScore[0]==0&&c.pvpm.teamScore[1]==0&&c.pvpm.find(cid)->kills==0);
    h.pvpStart(PVP_TDM);drain(500);ck("LAN can return to normal PvP without WWII loadout leaking",!c.worldWarOn()&&c.curWeapon<MODERN_WEAPON_COUNT&&h.curWeapon<MODERN_WEAPON_COUNT&&c.pvpDroneCharges==3);
    cleanup();logLine("[ww2net] ---- %d pass, %d fail ----",pass,fail);return fail;
}
