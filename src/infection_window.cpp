#include "game.h"
#include <algorithm>
#include <cmath>

// Only the selected, transparent pane of a real opening may be crossed.
// Solid wall panels, bars, neighbouring windows and all other actors keep
// their normal collision. Resolve geometry locally instead of sharing indices.
int Game::infectionGrappleWindowPane(const InfectionGrapple& g) const {
    if(!g.window)return -1;
    const Vec3 mid=(g.entry+g.exit)*.5f;const int axis=std::fabs(g.normal.x)>.5f?0:2,along=axis==0?2:0;
    for(int i=0;i<int(colliders.size());++i){
        const auto& b=colliders[i];const Vec3 size=b.mx-b.mn;
        const bool glass=g.frame?((b.flags&CF_NO_VISION)&&!(b.flags&CF_NO_PLAYER)):
            (b.mat==MAT_WHITE&&(b.flags&(CF_NO_PLAYER|CF_NO_BULLET|CF_NO_VISION))==(CF_NO_BULLET|CF_NO_VISION));
        if(!glass||
           (&size.x)[axis]>.15f||(&size.x)[along]<.75f)continue;
        const float plane=((&b.mn.x)[axis]+(&b.mx.x)[axis])*.5f;
        if(std::fabs(plane-(&mid.x)[axis])>.18f||g.entry.y<b.mn.y+.025f||g.entry.y+1.18f>b.mx.y||
           (&mid.x)[along]<(&b.mn.x)[along]+.31f||(&mid.x)[along]>(&b.mx.x)[along]-.31f)continue;
        return i;
    }
    return -1;
}

// Discover real openings from collision geometry, including upper floors.
// Decorative glass on a solid wall never qualifies.
bool Game::infectionGrappleWindow(const Vec3& eye,const Vec3& dir,float range,InfectionGrapple& route) const {
    float nearest=std::min(range,INFECTION_GRAPPLE_RANGE);bool found=false;
    for(const auto& sill:colliders) {
        if(sill.flags&CF_NO_PLAYER)continue;
        const Vec3 size=sill.mx-sill.mn;
        const int axis=size.x<size.z?0:2,along=axis==0?2:0;
        const float thick=(&size.x)[axis],width=(&size.x)[along],d=(&dir.x)[axis];
        if(thick<.06f||thick>2.5f||width<.85f||std::fabs(d)<.12f||size.y<.2f)continue;
        const float plane=((&sill.mn.x)[axis]+(&sill.mx.x)[axis])*.5f;
        const float distance=(plane-(&eye.x)[axis])/d;
        if(distance<1.f||distance>=nearest)continue;
        Vec3 opening=eye+dir*distance;
        if((&opening.x)[along]<(&sill.mn.x)[along]+.32f||(&opening.x)[along]>(&sill.mx.x)[along]-.32f||
            opening.y<sill.mx.y+.18f||opening.y>sill.mx.y+4.7f)continue;
        opening.y=sill.mx.y+.12f;
        const float ceiling=ceilingHeightAt(opening.x,opening.z,.30f,opening.y+.02f);
        if(ceiling-opening.y<1.35f||ceiling-opening.y>5.f||eye.y+dir.y*distance>ceiling-.08f)continue;
        InfectionGrapple next=route;next.window=true;next.ledge=false;next.target=next.targetLife=0;next.targetHeight=0;
        next.normal={};(&next.normal.x)[axis]=d>0?-1.f:1.f;
        next.entry=opening+next.normal*(thick*.5f+.80f);
        next.exit=opening-next.normal*(thick*.5f+.85f);
        next.landing=next.exit;next.landing.y=groundHeightAt(next.exit.x,next.exit.z,.36f,opening.y+.03f,.03f)+.03f;
        // A sill above a real interior floor distinguishes windows from crates.
        if(opening.y-next.landing.y<-.08f||opening.y-next.landing.y>4.5f)continue;
        next.anchor=opening+next.normal*(thick*.5f+.08f);next.anchor.y=ceiling+.035f;
        Vec3 bounded=next.landing;clampToWorld(bounded);
        if(length2(bounded-next.landing)>.001f||trav.deepAt(next.landing.x,next.landing.z,next.landing.y))continue;
        bool unsafe=false;for(const auto& kill:trav.kills)unsafe|=kill.box.contains(next.landing+Vec3(0,.05f,0));
        // A window can land on furniture or a stair tread under a low ceiling.
        // Keep the normal crouched hull until walking into standing headroom.
        if(unsafe||circleBlocked(next.landing.x,next.landing.z,next.landing.y,.36f,1.25f,0))continue;
        if(!infectionGrappleWindowClear(next))continue;
        // The approach must be visible. The capsule solver owns the entire
        // ascent and traversal, ignoring only the selected transparent pane.
        float hit;Vec3 normal;const Vec3 aim=eye+dir*distance-eye;
        if(rayBallistic(eye,normalize(aim),std::max(0.f,distance-.15f),hit,normal))continue;
        nearest=distance;route=next;found=true;
    }
    return found;
}

bool Game::infectionGrappleWindowClear(const InfectionGrapple& g) const {
    if(!g.window)return false;
    const Vec3 span=g.exit-g.entry;const float distance=length(span);
    if(distance<1.f||distance>5.f)return false;
    const int pane=infectionGrappleWindowPane(g);
    const int steps=int(std::ceil(distance/.15f));
    for(int i=0;i<=steps;++i) {
        const Vec3 p=lerp(g.entry,g.exit,i/float(steps));
        if(circleBlocked(p.x,p.z,p.y,.30f,1.15f,0,pane)||ceilingHeightAt(p.x,p.z,.30f,p.y+.02f,pane)<p.y+1.18f)return false;
    }
    float hit;Vec3 normal;
    // Bullet-blocking glass, grilles and bars still seal an opening.
    for(float height:{.25f,.65f,1.05f})for(float side:{-.24f,0.f,.24f}) {
        const Vec3 across=cross(g.normal,Vec3(0,1,0))*side;
        const Vec3 from=g.entry+Vec3(0,height,0)+across;
        if(g.frame?infectionFrameRay(from,from+span,pane):rayBallistic(from,span/distance,distance,hit,normal))return false;
    }
    if(g.frame&&circleBlocked(g.landing.x,g.landing.z,g.landing.y,.36f,1.25f,0))return false;
    return true;
}

bool Game::infectionGrappleTucked(int id) const {
    if(!infectionGrappleActive(id))return false;
    const auto* p=pvpm.find(id);const auto& g=p->infection.grapple;
    if(!g.window)return false;
    if(g.frame)return true;
    if(id==pvpLocalId())return infectionGrappleApplied==g.serial&&(infectionGrappleWindowPhase>0||length2(player.pos-g.entry)<4.f);
    const auto* peer=net.findById(id);if(!peer)return false;
    const Vec3 pos(peer->rx,peer->ry,peer->rz),mid=(g.entry+g.exit)*.5f;
    return length2(pos-mid)<(length(g.exit-g.entry)*.5f+1.f)*(length(g.exit-g.entry)*.5f+1.f)&&
        (peer->presentation.flags&WP_CROUCH);
}
