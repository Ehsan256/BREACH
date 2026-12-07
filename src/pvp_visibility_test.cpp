#include "game.h"
#include "pvp_visibility.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

int runPvpVisibilityTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){ok?passed++:failed++;logLine("[pvpvisibility] %s %s",ok?"PASS":"FAIL",name);};
    check("PvP visibility policy excludes ordinary co-op and Blackwater",pvpHudEnabled(true,false,true,false)&&pvpHudEnabled(false,true,false,false)&&!pvpHudEnabled(false,true,true,false)&&!pvpHudEnabled(true,true,false,true));
    check("FFA never labels another player friendly even when numeric teams match",!pvpHudFriendly(true,0,0)&&pvpHudFriendly(false,1,1)&&!pvpHudFriendly(false,1,0));
    check("only present living allies retain projected markers in PvP",pvpWorldMarkerVisible(true,true,true)&&!pvpWorldMarkerVisible(true,false,true)&&!pvpWorldMarkerVisible(true,true,false)&&!pvpWorldMarkerVisible(true,true,true,false));
    check("ordinary-mode projected marker policy is preserved",pvpWorldMarkerVisible(false,false,true)&&pvpWorldMarkerVisible(false,true,false));
    WorldBounds bounds;bounds.minX=-20;bounds.maxX=60;bounds.minZ=-10;bounds.maxZ=30;
    auto map=pvpMapTransform(bounds,10,20,200);Vec2 middle=map.project({20,0,10},false),corner=map.project({-20,0,-10},false);
    check("north-up mapping preserves scale and centers rectangular maps",std::fabs(middle.x-110)<.001f&&std::fabs(middle.y-120)<.001f&&corner.x==10&&corner.y==70);
    auto clipped=map.project({500,0,-500},true,8);
    check("off-map contacts remain inside marker-safe edges",clipped.x==202&&clipped.y==28);
    auto bad=map.project({std::numeric_limits<float>::quiet_NaN(),0,std::numeric_limits<float>::infinity()});
    check("invalid coordinates never produce nonfinite HUD geometry",std::isfinite(bad.x)&&std::isfinite(bad.y));
    auto north=pvpMapForward(0),west=pvpMapForward(PI*.5f),south=pvpMapForward(PI);
    check("map orientation matches real camera north west and south",std::fabs(north.x)<.001f&&north.y<-.999f&&west.x<-.999f&&std::fabs(west.y)<.001f&&south.y>.999f);
    check("elevation distinguishes floors without flickering on ordinary steps",pvpMapElevation(2.19f,0)==0&&pvpMapElevation(3,0)==1&&pvpMapElevation(-3,0)==-1&&pvpMapElevation(4,4)==0);

    PvpMatch match;match.active=true;match.mode=PVP_TDM;
    match.addPlayer(1,0,"LOCAL");match.addPlayer(2,1,"ENEMY");match.addPlayer(3,0,"DEAD ALLY");match.addPlayer(4,1,"LEFT");match.addPlayer(5,1,"STALE ROSTER");
    match.find(4)->present=false;
    std::vector<NetPlayer> peers(3);
    for(int i=0;i<3;i++){peers[i].id=i+2;peers[i].team=i==1?0:1;peers[i].health=100;peers[i].alive=true;}
    peers[0].x=40;peers[0].rx=12;peers[0].ry=4;peers[0].rz=-8;peers[0].rYaw=PI*.5f;peers[0].motion.accepted=1;peers[1].alive=false;
    auto contacts=pvpRadarContacts(match,peers,1,0,true,false);
    check("radar candidates include living humans without UAV and exclude missing/dead peers",contacts.size()==1&&contacts[0].id==2&&!contacts[0].friendly&&match.ms.uavUntil[0]==0);
    check("radar uses interpolated human movement and facing rather than old match positions",contacts.size()==1&&contacts[0].pos.x==12&&contacts[0].pos.y==4&&contacts[0].yaw==PI*.5f&&contacts[0].heading);
    match.find(2)->team=0;contacts=pvpRadarContacts(match,peers,1,0,true,false);
    check("authoritative team changes override stale peer team tags",contacts.size()==1&&contacts[0].friendly);
    match.mode=PVP_FFA;contacts=pvpRadarContacts(match,peers,1,0,true,false);
    check("same-team human contacts remain hostile in FFA",contacts.size()==1&&!contacts[0].friendly);
    match.mode=PVP_JUGGERNAUT;match.juggernautId=3;contacts=pvpRadarContacts(match,peers,1,0,true,true);
    check("relay challengers remain friendly despite individual score semantics",contacts.size()==1&&contacts[0].friendly);
    match.juggernautId=2;contacts=pvpRadarContacts(match,peers,1,0,true,true);
    check("relay ownership immediately turns the new armored target hostile",contacts.size()==1&&!contacts[0].friendly);
    match.juggernautId=1;contacts=pvpRadarContacts(match,peers,1,0,true,true);
    check("the armored player's radar treats every challenger as hostile",contacts.size()==1&&!contacts[0].friendly);
    match.mode=PVP_FFA;
    match.active=false;peers[0].team=0;contacts=pvpRadarContacts(match,peers,1,0,true,true);
    check("raw non-cooperative FFA retains hostile human contacts",contacts.size()==2&&!contacts[0].friendly&&!contacts[1].friendly);
    match.active=true;peers.clear();contacts=pvpRadarContacts(match,peers,1,0,true,false);
    check("a stale match roster cannot resurrect disconnected human contacts",contacts.empty());

    {
        PvpRadarContact distantContact;distantContact.id=2;distantContact.pos={26,7,28};distantContact.heading=true;distantContact.yaw=1;
        auto intel=pvpRadarIntel({distantContact},{},{});
        check("distant enemies become broad floorless world regions without exact contacts",intel.exact.empty()&&!intel.nearby&&intel.regions.size()==1&&length(intel.regions[0]-Vec3(36,0,36))<.001f);
        auto moved=distantContact;moved.pos={45,2,47};moved.yaw=-2;
        auto changed=pvpRadarIntel({moved},{3,0,-2},{});
        check("movement inside one region cannot reveal the enemy's path heading or floor",changed.exact.empty()&&!changed.nearby&&changed.regions.size()==1&&length(changed.regions[0]-intel.regions[0])<.001f);
        moved.id=3;changed=pvpRadarIntel({distantContact,moved},{},{});
        check("several enemies in one region share a single anonymous patch",changed.regions.size()==1&&changed.exact.empty());
        moved.pos={-1,0,-25};changed=pvpRadarIntel({moved},{},{});
        check("negative map coordinates quantize into the correct stable region",changed.regions.size()==1&&length(changed.regions[0]-Vec3(-12,0,-36))<.001f);
        for(Vec3 position:{Vec3(4,0,0),Vec3(0,8,-17),Vec3(-18,0,0)}) {
            moved.pos=position;auto nearbyIntel=pvpRadarIntel({moved},{},{});
            check("a nearby enemy reveals neither bearing exact range nor floor",nearbyIntel.nearby&&nearbyIntel.exact.empty()&&nearbyIntel.regions.empty());
        }
        moved.pos={0,0,18.01f};changed=pvpRadarIntel({moved},{},{});
        check("outside the proximity radius the broad area replaces the close warning",!changed.nearby&&changed.regions.size()==1&&changed.exact.empty());
        moved.pos={0,0,3};changed=pvpRadarIntel({distantContact,moved},{},{distantContact.id});
        check("a drone precisely reveals only its authorized targets while other threats stay vague",changed.exact.size()==1&&changed.exact[0].id==distantContact.id&&length(changed.exact[0].pos-distantContact.pos)<.001f&&changed.regions.empty()&&changed.nearby);
        changed=pvpRadarIntel({moved},{},{moved.id});
        check("authorized nearby drone targets receive an exact marker instead of an anonymous ring",changed.exact.size()==1&&!changed.nearby&&changed.regions.empty());
        moved.friendly=true;changed=pvpRadarIntel({moved},{},{});
        check("teammates retain exact positions and never trigger proximity warnings",changed.exact.size()==1&&changed.exact[0].friendly&&!changed.nearby&&changed.regions.empty());
        moved.pos.x=std::numeric_limits<float>::infinity();changed=pvpRadarIntel({moved},{},{});
        check("nonfinite radar input cannot generate an uncertain marker",changed.exact.empty()&&changed.regions.empty()&&!changed.nearby);
    }

    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    const bool savedNorthUp=g_set.minimapNorthUp;g_set.minimapNorthUp=true;   // fixed projection for the exact vertex checks
    g.width=1280;g.height=720;g.state=ST_PLAY;g.gameMode=MODE_PRACTICE;g.gameTime=30;g.player.health=100;g.player.pos={0,0,0};
    g.bounds.minX=-40;g.bounds.maxX=40;g.bounds.minZ=-20;g.bounds.maxZ=20;
    PvpRules rules;rules.points={{{-20,0,-5},4.5f,'A'},{{10,4,12},4.5f,'B'},{{25,0,-14},4.5f,'C'}};
    g.pvpm.active=true;g.pvpm.mode=PVP_TDM;g.pvpm.rules=&rules;g.pvpm.addPlayer(1,0,"LOCAL");g.pvpm.addPlayer(2,1,"ENEMY");g.pvpm.addPlayer(3,0,"ALLY");
    bool hosted=g.net.host(0,false,0,"VISIBILITY_FIXTURE");check("headless render fixture opens an actual PvP host",hosted);
    if(hosted) {
        NetPlayer enemy;enemy.id=2;enemy.team=1;enemy.name="ENEMY";enemy.x=enemy.rx=-10;enemy.z=enemy.rz=-8;enemy.health=100;
        NetPlayer ally=enemy;ally.id=3;ally.team=0;ally.name="ALLY";ally.x=ally.rx=10;
        g.net.players().push_back(enemy);g.net.players().push_back(ally);
        Mat4 vp=Mat4::ortho(-20,20,-20,20,-100,100);
        auto overheadRect=[&](const NetPlayer& peer,float expectedWidth=52.f){float sx,sy;bool visible;g.projectToScreen(vp,{peer.rx,peer.ry+2.02f,peer.rz},sx,sy,visible);if(!visible)return false;
            const float u=hudUi(1280,720);
            for(size_t i=0;i+3<g.hud.verts.size();i+=4){const auto& a=g.hud.verts[i];const auto& b=g.hud.verts[i+2];if(std::fabs(a.x-(sx-26*u))<.01f&&std::fabs(a.y-(sy+19*u))<.01f&&std::fabs(b.x-a.x-expectedWidth*u)<.01f&&std::fabs(b.y-a.y-4*u)<.01f)return true;}return false;};
        g.hud.verts.clear();g.drawHUD(vp);
        check("actual PvP HUD omits hostile projected health rectangles and preserves friendly ones",!overheadRect(enemy)&&overheadRect(ally));
        g.pvpm.find(3)->health=40;g.hud.verts.clear();g.drawHUD(vp);
        check("friendly health markers display authoritative vitals over stale peer health",overheadRect(ally,20.8f));g.pvpm.find(3)->health=100;
        g.pvpm.mode=PVP_FFA;g.hud.verts.clear();g.drawHUD(vp);
        check("actual FFA HUD has no friendly-looking opponent health rectangle",!overheadRect(enemy)&&!overheadRect(ally));
        g.pvpm.mode=PVP_TDM;g.pvpm.find(3)->alive=false;g.hud.verts.clear();g.drawHUD(vp);
        check("actual HUD removes a teammate's world marker immediately on authoritative death",!overheadRect(ally));
        g.pvpm.find(3)->alive=true;
        const HudLayout layout=hudLayout((float)g.width,(float)g.height);const auto& r=layout[HE_MINIMAP];float ui=layout.ui;
        auto radar=pvpMapTransform(g.bounds,r.x+17*ui,r.y+17*ui,r.w-34*ui);
        auto coloredNear=[&](Vec2 q,float red,float green,float blue,float radius){for(const auto& v:g.hud.verts)if(std::fabs(v.r-red)<.001f&&std::fabs(v.g-green)<.001f&&std::fabs(v.b-blue)<.001f&&std::fabs(v.x-q.x)<radius&&std::fabs(v.y-q.y)<radius)return true;return false;};
        auto exactMarkerAt=[&](Vec2 q) {
            for(size_t i=0;i+3<g.hud.verts.size();i+=4) {
                const auto& a=g.hud.verts[i];const auto& b=g.hud.verts[i+2];
                if(std::fabs(a.r-.015f)<.001f&&std::fabs(a.g-.025f)<.001f&&std::fabs(a.b-.03f)<.001f&&
                   std::fabs(a.x-q.x+4.5f*ui)<.01f&&std::fabs(a.y-q.y+4.5f*ui)<.01f&&std::fabs(b.x-a.x-9*ui)<.01f&&std::fabs(b.y-a.y-9*ui)<.01f)return true;
            }
            return false;
        };
        auto redGeometry=[&](){std::vector<Vec3> out;for(const auto& v:g.hud.verts)
            if(std::fabs(v.r-1)<.001f&&std::fabs(v.g-.24f)<.001f&&std::fabs(v.b-.20f)<.001f&&v.x>=radar.x&&v.x<=radar.x+radar.size&&v.y>=radar.y&&v.y<=radar.y+radar.size)out.push_back({v.x,v.y,v.a});return out;};
        auto sameGeometry=[](const std::vector<Vec3>& a,const std::vector<Vec3>& b){if(a.size()!=b.size())return false;for(size_t i=0;i<a.size();i++)if(length(a[i]-b[i])>.001f)return false;return true;};
        Vec2 enemyPoint=radar.project({enemy.x,0,enemy.z},true,10*ui),localPoint=radar.project(g.player.pos,true,10*ui);
        g.hud.verts.clear();g.drawMinimap();
        const auto nearShape=redGeometry();
        check("actual minimap replaces a close enemy dot with a red circle around the local player",!exactMarkerAt(enemyPoint)&&!nearShape.empty()&&coloredNear({localPoint.x+11*ui,localPoint.y},1,.24f,.20f,2*ui));
        g.net.findById(2)->x=2;g.net.findById(2)->z=3;g.net.findById(2)->y=4;g.hud.verts.clear();g.drawMinimap();
        check("nearby motion and upper floors leave the anonymous proximity shape unchanged",sameGeometry(nearShape,redGeometry()));
        g.pvpm.find(2)->alive=false;g.hud.verts.clear();g.drawMinimap();
        check("actual minimap removes the proximity alert when its final enemy dies",redGeometry().empty());
        g.pvpm.find(2)->alive=true;g.net.findById(2)->x=26;g.net.findById(2)->z=10;g.net.findById(2)->y=4;
        enemyPoint=radar.project({26,4,10},true,10*ui);g.hud.verts.clear();g.drawMinimap();const auto farShape=redGeometry();
        check("actual distant radar paints a region without an enemy dot or floor chevron",!farShape.empty()&&!exactMarkerAt(enemyPoint));
        g.net.findById(2)->x=39;g.net.findById(2)->z=20;g.net.findById(2)->y=-4;g.net.findById(2)->yaw=2;g.hud.verts.clear();g.drawMinimap();
        check("actual distant motion inside a region does not move or reshape its patch",sameGeometry(farShape,redGeometry()));
        g.pvpm.ms.uavUntil[0]=100;g.hud.verts.clear();g.drawMinimap();
        check("a team UAV puts an exact dot on the spotted enemy",exactMarkerAt(radar.project({39,-4,20},true,10*ui)));
        g.pvpm.ms.uavUntil[0]=0;g.hud.verts.clear();g.drawMinimap();
        check("an expired UAV returns to the anonymous region",sameGeometry(farShape,redGeometry()));
        g.pvpm.epoch=900;g.pvpAppliedLife=1;for(auto& participant:g.pvpm.pl)participant.life=1;
        const bool scanning=g.pvpDroneActivate(g.pvpLocalId(),1,1);g.pvpDroneUpdate(0);
        enemyPoint=radar.project({39,-4,20},true,10*ui);g.hud.verts.clear();g.drawMinimap();
        check("an approved drone replaces the actual broad region with an exact target marker",scanning&&exactMarkerAt(enemyPoint));
        g.pvpm.find(2)->life=2;g.hud.verts.clear();g.drawMinimap();
        check("an old drone cannot precisely locate a respawned enemy on the actual minimap",!exactMarkerAt(enemyPoint)&&sameGeometry(farShape,redGeometry()));
        g.pvpm.t=10;g.pvpDroneUpdate(0);g.net.findById(2)->y=0;g.pvpm.mode=PVP_DOM;g.pvpm.pts.resize(3);g.pvpm.pts[0].owner=1;g.pvpm.pts[1].owner=0;
        g.hud.verts.clear();g.drawMinimap();
        check("domination objectives are legible and colored relative to the local team",coloredNear(radar.project(rules.points[0].pos,true,10*ui),1,.24f,.20f,9*ui)&&coloredNear(radar.project(rules.points[1].pos,true,10*ui),.28f,.78f,1,9*ui));
        bool finite=true,inside=true;for(const auto& v:g.hud.verts){finite&=std::isfinite(v.x)&&std::isfinite(v.y);inside&=v.x>=r.x-4&&v.x<=r.r()+4&&v.y>=r.y-4&&v.y<=r.b()+4;}
        check("tactical radar geometry stays finite and within its assigned HUD panel",finite&&inside);
        g.pvpm.mode=PVP_TDM;g.player.pos={39,0,19};g.net.findById(2)->x=38;g.net.findById(2)->z=18;
        g.hud.verts.clear();g.modesMinimap(5,7,24,80,0,6);
        inside=true;for(const auto& v:g.hud.verts)inside&=std::isfinite(v.x)&&std::isfinite(v.y)&&v.x>=5&&v.x<=29&&v.y>=7&&v.y<=31;
        check("a proximity circle at the map edge stays clipped even on a tiny minimap",inside&&!g.hud.verts.empty());
        g.net.findById(2)->x=-39;g.net.findById(2)->z=-19;g.hud.verts.clear();g.modesMinimap(5,7,24,80,0,6);
        inside=true;for(const auto& v:g.hud.verts)inside&=std::isfinite(v.x)&&std::isfinite(v.y)&&v.x>=5&&v.x<=29&&v.y>=7&&v.y<=31;
        check("partly off-map uncertainty regions stay clipped to a tiny minimap",inside&&!g.hud.verts.empty());
        g.pvpm.active=false;g.net.setFfa(true);g.hud.verts.clear();g.drawHUD(vp);
        check("raw FFA also suppresses opponent projected rectangles",!overheadRect(enemy)&&!overheadRect(ally));
        g.net.leave();bool coop=g.net.host(0,true,0,"COOP_FIXTURE");g.gameMode=MODE_SURVIVAL;g.net.players().push_back(enemy);g.hud.verts.clear();g.drawHUD(vp);
        check("ordinary co-op keeps its prior projected player markers",coop&&overheadRect(enemy));
        g.net.leave();
    }
    {   // player-up view: what is ahead of the player is drawn above the centre
        PvpMapTransform t{0,0,100,50,0,0,0,0};t.rotate=true;const float yaw=1.1f;t.c=std::cos(yaw);t.s=std::sin(yaw);
        const Vec2 ahead=t.project({-std::sin(yaw)*10,0,-std::cos(yaw)*10},false);
        check("rotating minimap keeps the view direction up",std::fabs(ahead.x-50)<.01f&&std::fabs(ahead.y-30)<.01f);
        g.hud.verts.clear();const Vec2 big[4]={{-20,-20},{40,-20},{40,40},{-20,40}};hudClipQuad(g.hud,big,{1,1,1,1},0,0,10,10);
        bool within=!g.hud.verts.empty();for(const auto& v:g.hud.verts)within&=v.x>=-.01f&&v.x<=10.01f&&v.y>=-.01f&&v.y<=10.01f;
        check("rotated map geometry is clipped to its panel",within);
    }
    g_set.minimapNorthUp=savedNorthUp;
    logLine("[pvpvisibility] end: %d pass, %d fail",passed,failed);return failed;
}
