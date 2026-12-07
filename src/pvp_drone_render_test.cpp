// Inspect the actual CPU HUD draw stream; a native probe separately captures
// the same overlays, deployment gesture and named warning in OpenGL.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <windows.h>
#define private public
#include "game.h"
#undef private
#include "hud_layout.h"
#include "mapdef.h"

int runPvpDroneRenderTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[dronerender] %s %s",ok?"PASS":"FAIL",label);};
    const auto savedProfile=prog::g_prof;const bool savedDirty=prog::g_profDirty,savedReadOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    auto cleanup=[&](){g.pvpStop();g.net.leave();prog::g_prof=savedProfile;prog::g_profDirty=savedDirty;prog::g_profReadOnly=savedReadOnly;};
    const auto* arena=mapDefByKey("foundry");
    if(!arena){check("drone renderer has a real arena",false);cleanup();return failed;}
    g.width=1280;g.height=720;g.mapIndex=arena->id;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;
    const bool ready=g.net.host(0,false,g.mapIndex,"RENDER_SCOUT")&&g.pvpStart(PVP_TDM);
    check("drone renderer starts the managed PvP lifecycle",ready);
    if(!ready){cleanup();return failed;}
    const int me=g.net.myId();g.player.pos={0,0,0};g.netPushLocal();g.pvpm.t=10;
    auto addPeer=[&](int id,int team,const Vec3& position,const char* name) {
        auto& state=g.pvpm.addPlayer(id,team,name);state.life=1;state.pos=position;state.health=100;state.alive=true;
        NetPlayer peer;peer.id=id;peer.team=team;peer.name=name;peer.x=peer.rx=position.x;peer.y=peer.ry=position.y;peer.z=peer.rz=position.z;peer.pvpLife=1;peer.health=100;peer.alive=true;
        g.net.players().push_back(peer);
    };
    addPeer(2,1,{-7,0,-8},"ENEMY");addPeer(3,0,{7,0,-8},"ALLY");
    const Mat4 vp=Mat4::ortho(-20,20,-20,20,-100,100);
    auto amberNear=[&](int id) {
        const auto* peer=g.net.findById(id);if(!peer)return false;
        float sx,sy;bool visible;g.projectToScreen(vp,{peer->rx,peer->ry+1,peer->rz},sx,sy,visible);
        for(const auto& vertex:g.hud.verts)if(vertex.a>.05f&&std::fabs(vertex.r-1)<.001f&&std::fabs(vertex.g-.66f)<.001f&&std::fabs(vertex.b-.20f)<.001f&&std::fabs(vertex.x-sx)<45&&std::fabs(vertex.y-sy)<65)return true;
        return false;
    };
    auto draw=[&](){g.hud.verts.clear();g.pvpDrawDroneHud(vp);};
    draw();check("ordinary PvP still has no drone enemy box",!amberNear(2));
    bool launched=g.pvpDroneActivate(me,g.pvpAppliedLife,1);g.pvpm.t+=.3f;g.pvpDroneUpdate(0);
    draw();check("a host-approved scan adds the actual enemy corner box",launched&&amberNear(2));
    check("the owner's scan does not draw a teammate box",!amberNear(3));
    g.pvpm.t=g.pvpDroneScanUntil-.5f;g.pvpDroneUpdate(0);draw();
    check("enemy boxes remain visible during the scan's fourth second",amberNear(2));
    g.colliders.push_back({{-9,0,-5},{-5,3,-4}});draw();
    check("the recon box remains visible through occluding world geometry",amberNear(2));
    addPeer(4,1,{0,0,-16},"LATE_JOIN");draw();
    check("an opponent outside the approved launch roster is not revealed",!amberNear(4));
    g.pvpm.find(2)->alive=false;g.net.findById(2)->alive=false;draw();
    check("a defeated opponent immediately loses its recon box",!amberNear(2));
    g.pvpm.find(2)->alive=true;g.net.findById(2)->alive=true;g.pvpm.find(2)->life=2;g.net.findById(2)->pvpLife=2;draw();
    check("the previous scan does not expose a new opponent life",!amberNear(2));
    g.pvpm.find(2)->life=1;g.net.findById(2)->pvpLife=1;
    g.pvpDroneLaunchT=0;g.pvpm.t=g.pvpDroneScanUntil;draw();
    check("enemy boxes and the scan card expire at the exact host deadline",g.hud.verts.empty());

    g.pvpDroneExposedBy="RECON_SCOUT";g.pvpDroneExposedUntil=g.pvpm.t+PVP_DRONE_SECONDS-.3f;draw();
    bool warning=false;for(const auto& v:g.hud.verts)warning|=v.a>.1f&&std::fabs(v.r-.075f)<.001f&&std::fabs(v.g-.025f)<.001f&&std::fabs(v.b-.01f)<.001f;
    check("the named exposure panel is visible in the first second of a four-second scan",warning);
    g.pvpm.t=g.pvpDroneExposedUntil;draw();check("the exposure warning disappears at its deadline",g.hud.verts.empty());

    const auto layout=hudLayout((float)g.width,(float)g.height);const auto& panel=layout[HE_GRENADE];const float ui=layout.ui;
    auto slots=[&](int count) {
        const float expectedWidth=(panel.w-(count-1)*6*ui)/count,y=panel.y+15*ui,height=panel.h-15*ui;int found=0;
        for(size_t i=0;i+3<g.hud.verts.size();i+=4){const auto& a=g.hud.verts[i];const auto& b=g.hud.verts[i+2];if(std::fabs(a.y-y)<.01f&&std::fabs(b.x-a.x-expectedWidth)<.01f&&std::fabs(b.y-a.y-height)<.01f)found++;}
        return found;
    };
    g.gadgetKit[0]=GT_FRAG;g.gadgetKit[1]=GT_DRONE;g.gadgetKit[2]=GT_ANTIAIR;
    g.hud.verts.clear();g.drawHUD(vp);check("PvP gadget panel draws exactly the three equipped slots including anti-air",g.gadgetSlots()==3&&g.gadgetSlot(2)==GT_ANTIAIR&&slots(3)==3);
    g.pvpStop();g.net.leave();g.gadgetKit[0]=2;g.gadgetKit[1]=3;g.gadgetKit[2]=5;
    g.hud.verts.clear();g.drawHUD(vp);check("ordinary modes draw exactly the three equipped smoke and support gadgets",g.gadgetSlots()==3&&g.gadgetSlot(0)==GT_SMOKE&&g.gadgetSlot(1)==GT_AIR&&g.gadgetSlot(2)==GT_ANTIAIR&&slots(3)==3);
    cleanup();logLine("[dronerender] end: %d pass, %d fail",passed,failed);return failed;
}
