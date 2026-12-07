#include "net.h"
#include "pvp_visibility.h"
#include "pvp.h"
#include "nav.h"
#include <algorithm>
#include <cmath>

bool pvpHudEnabled(bool matchActive,bool networkActive,bool cooperative,bool extraction) {
    return !extraction&&(matchActive||(networkActive&&!cooperative));
}
bool pvpHudFriendly(bool freeForAll,int localTeam,int otherTeam) {
    return !freeForAll&&localTeam>=0&&otherTeam==localTeam;
}
bool pvpWorldMarkerVisible(bool pvp,bool friendly,bool alive,bool present) {
    return !pvp||(friendly&&alive&&present);
}
Vec2 pvpMapForward(float yaw) {
    if(!std::isfinite(yaw))yaw=0;
    return {-std::sin(yaw),-std::cos(yaw)};
}
int pvpMapElevation(float targetY,float localY) {
    float d=targetY-localY;
    return !std::isfinite(d)?0:d>2.2f?1:d< -2.2f?-1:0;
}
PvpMapTransform pvpMapTransform(const WorldBounds& bounds,float x,float y,float size) {
    PvpMapTransform m;m.x=x;m.y=y;m.size=std::max(1.f,size);m.span=std::max({1.f,bounds.width(),bounds.depth()});
    m.minX=bounds.minX;m.minZ=bounds.minZ;
    m.padX=(m.span-bounds.width())/m.span*m.size*.5f;m.padZ=(m.span-bounds.depth())/m.span*m.size*.5f;
    return m;
}
Vec2 PvpMapTransform::project(const Vec3& p,bool clip,float margin) const {
    float px=std::isfinite(p.x)?p.x:minX,pz=std::isfinite(p.z)?p.z:minZ;
    Vec2 q(x+(px-minX)/std::max(1.f,span)*size+padX,y+(pz-minZ)/std::max(1.f,span)*size+padZ);
    if(rotate) {
        const float k=size/std::max(1.f,span);const Vec2 d=dir(Vec2((px-focusX)*k,(pz-focusZ)*k));
        q=Vec2(x+size*.5f+d.x,y+size*.5f+d.y);
    }
    return clip?clampInside(q,margin):q;
}
Vec2 PvpMapTransform::clampInside(Vec2 q,float margin) const {
    const float edge=clampf(margin,0,size*.49f);
    if(!round)return {clampf(q.x,x+edge,x+size-edge),clampf(q.y,y+edge,y+size-edge)};
    const float cx=x+size*.5f,cy=y+size*.5f,r=size*.5f-edge,dx=q.x-cx,dy=q.y-cy,d=std::sqrt(dx*dx+dy*dy);
    return d>r?Vec2(cx+dx*r/d,cy+dy*r/d):q;
}
std::vector<PvpRadarContact> pvpRadarContacts(const PvpMatch& match,const std::vector<NetPlayer>& peers,int localId,int localTeam,bool networkActive,bool rawFfa) {
    std::vector<PvpRadarContact> contacts;contacts.reserve(networkActive?peers.size():match.pl.size());
    bool ffa=match.active?!match.teamMode():rawFfa;
    const auto* me=match.active?match.find(localId):nullptr;
    if(me)localTeam=me->team;
    auto finite=[](const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);};
    if(networkActive)for(const auto& peer:peers) {
        if(peer.local||peer.id==localId||!peer.alive||peer.health<=0)continue;
        const PvpPlayer* state=match.active?match.find(peer.id):nullptr;
        if(match.active&&(!state||!state->present||!state->alive||state->health<=0))continue;
        const bool interpolated=peer.motion.accepted>0;
        Vec3 pos=interpolated?Vec3(peer.rx,peer.ry,peer.rz):Vec3(peer.x,peer.y,peer.z);
        if(!finite(pos))continue;
        PvpRadarContact c;c.id=peer.id;c.pos=pos;c.friendly=me&&state?match.sameSide(*me,*state):pvpHudFriendly(ffa,localTeam,state?state->team:peer.team);
        c.yaw=interpolated?peer.rYaw:peer.yaw;c.heading=std::isfinite(c.yaw);contacts.push_back(c);
    } else if(match.active)for(const auto& player:match.pl) {
        if(player.id==localId||!player.present||!player.alive||player.health<=0||!finite(player.pos))continue;
        PvpRadarContact c;c.id=player.id;c.pos=player.pos;c.friendly=me?match.sameSide(*me,player):pvpHudFriendly(ffa,localTeam,player.team);contacts.push_back(c);
    }
    return contacts;
}

PvpRadarIntel pvpRadarIntel(const std::vector<PvpRadarContact>& contacts,const Vec3& localPosition,const std::vector<int>& revealedIds) {
    PvpRadarIntel intel;
    if(!std::isfinite(localPosition.x)||!std::isfinite(localPosition.z))return intel;
    for(const auto& contact:contacts) {
        if(!std::isfinite(contact.pos.x)||!std::isfinite(contact.pos.y)||!std::isfinite(contact.pos.z))continue;
        if(contact.friendly||std::find(revealedIds.begin(),revealedIds.end(),contact.id)!=revealedIds.end()) {
            intel.exact.push_back(contact);continue;
        }
        const float dx=contact.pos.x-localPosition.x,dz=contact.pos.z-localPosition.z;
        if(dx*dx+dz*dz<=PVP_RADAR_NEAR_METRES*PVP_RADAR_NEAR_METRES) {
            intel.nearby=true;continue;
        }
        // Region centres stay fixed as the viewer moves. Enemy identity,
        // count, height and heading are not included in this display data.
        Vec3 region((std::floor(contact.pos.x/PVP_RADAR_REGION_METRES)+.5f)*PVP_RADAR_REGION_METRES,0,
                    (std::floor(contact.pos.z/PVP_RADAR_REGION_METRES)+.5f)*PVP_RADAR_REGION_METRES);
        bool present=false;for(const auto& other:intel.regions)if(other.x==region.x&&other.z==region.z){present=true;break;}
        if(!present)intel.regions.push_back(region);
    }
    return intel;
}
