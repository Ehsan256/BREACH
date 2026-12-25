#include "game.h"
#include "infection_shape.h"
#include "models.h"
#include "classic_dust2.h"
#include "terrain.h"
#include "level_christmas.h"
#include "extraction_assets.h"
#include "interactive_world.h"

#include <cmath>
#include <cstring>
#include <algorithm>

// ===========================================================================
// Ramp (wedge) ray test
// ===========================================================================
bool rayRamp(const Vec3& ro, const Vec3& rd, const Ramp& r, float& tEnter, Vec3& normal) {
    float x0 = r.pos.x - r.size.x * 0.5f, x1 = r.pos.x + r.size.x * 0.5f;
    float z0 = r.pos.z - r.size.z * 0.5f, z1 = r.pos.z + r.size.z * 0.5f;
    float base = r.pos.y;
    float L = r.length();
    if (L < 1e-4f) return false;
    float k = r.rise / L;
    float dx, dz;
    r.ascent(dx, dz);
    float topD = base + k * (L * 0.5f - (dx * r.pos.x + dz * r.pos.z));

    struct Plane { Vec3 n; float d; };
    Plane planes[6] = {
        { Vec3(1, 0, 0), x1 }, { Vec3(-1, 0, 0), -x0 },
        { Vec3(0, 0, 1), z1 }, { Vec3(0, 0, -1), -z0 },
        { Vec3(0, -1, 0), -base },
        { Vec3(-k * dx, 1.0f, -k * dz), topD }
    };
    float tmin = 0.0f, tmax = 1e30f;
    Vec3 nIn(0, 0, 0);
    for (int i = 0; i < 6; i++) {
        const Plane& p = planes[i];
        float denom = dot(p.n, rd);
        float dist = dot(p.n, ro) - p.d;
        if (std::fabs(denom) < 1e-8f) {
            if (dist > 0.0f) return false;
            continue;
        }
        float t = -dist / denom;
        if (denom < 0.0f) {
            if (t > tmin) { tmin = t; nIn = p.n; }
        } else {
            if (t < tmax) tmax = t;
        }
        if (tmin > tmax) return false;
    }
    tEnter = tmin;
    normal = normalize(nIn);
    return true;
}

// ===========================================================================
// Grid
// ===========================================================================
static void itemBounds(const std::vector<AABB>& boxes, const std::vector<Ramp>& ramps, int nBoxes, int id,
                       float& x0, float& x1, float& z0, float& z1) {
    if (id < nBoxes) {
        const AABB& b = boxes[id];
        x0 = b.mn.x; x1 = b.mx.x; z0 = b.mn.z; z1 = b.mx.z;
    } else {
        AABB b = ramps[id - nBoxes].bounds();
        x0 = b.mn.x; x1 = b.mx.x; z0 = b.mn.z; z1 = b.mx.z;
    }
}

void Game::buildCollisionGrid() {
    ballisticWorld.clear(); // a synthetic/new collision scene must not retain old map triangles
    CollisionGrid& g = colGrid;
    g = CollisionGrid();
    int nb = (int)colliders.size(), nr = (int)ramps.size();
    int total = nb + nr;
    g.nBoxes = nb;
    if(nightCity.map==mapIndex&&nightCity.firstCollider>=0)
        for(int i=0;i<NC_LIFTS*NC_PARTS&&nightCity.firstCollider+i<nb;++i)g.dynamic.push_back(nightCity.firstCollider+i);
    { std::vector<int> iw; iwColliderIndices(iw);   // glass panes + door leaves move/break at runtime
      for(int id:iw) if(id>=0&&id<nb) g.dynamic.push_back(id); }
    if (total == 0) return;

    float minX = 1e30f, minZ = 1e30f, maxX = -1e30f, maxZ = -1e30f;
    for (int i = 0; i < total; i++) {
        float a, b, c, d;
        itemBounds(colliders, ramps, nb, i, a, b, c, d);
        minX = std::min(minX, a); maxX = std::max(maxX, b);
        minZ = std::min(minZ, c); maxZ = std::max(maxZ, d);
    }
    minX -= 0.5f; minZ -= 0.5f; maxX += 0.5f; maxZ += 0.5f;
    float cell = 2.0f;
    while (((maxX - minX) / cell) * ((maxZ - minZ) / cell) > 40000.0f) cell *= 1.5f;
    g.cell = cell;
    g.inv = 1.0f / cell;
    g.minX = minX; g.minZ = minZ;
    g.nx = std::max(1, (int)std::ceil((maxX - minX) * g.inv));
    g.nz = std::max(1, (int)std::ceil((maxZ - minZ) * g.inv));
    g.maxX = minX + g.nx * cell;
    g.maxZ = minZ + g.nz * cell;

    const float eps = 0.01f;
    auto cellRange = [&](float x0, float x1, float z0, float z1, int& ix0, int& ix1, int& iz0, int& iz1) {
        ix0 = clampInt((int)std::floor((x0 - eps - g.minX) * g.inv), 0, g.nx - 1);
        ix1 = clampInt((int)std::floor((x1 + eps - g.minX) * g.inv), 0, g.nx - 1);
        iz0 = clampInt((int)std::floor((z0 - eps - g.minZ) * g.inv), 0, g.nz - 1);
        iz1 = clampInt((int)std::floor((z1 + eps - g.minZ) * g.inv), 0, g.nz - 1);
    };

    std::vector<int> counts((size_t)g.nx * g.nz + 1, 0);
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            g.cellStart.assign((size_t)g.nx * g.nz + 1, 0);
            for (size_t i = 0; i < counts.size() - 1; i++) g.cellStart[i + 1] = g.cellStart[i] + counts[i];
            g.items.assign(g.cellStart.back(), 0);
            std::fill(counts.begin(), counts.end(), 0);
        }
        for (int id = 0; id < total; id++) {
            float a, b, c, d;
            itemBounds(colliders, ramps, nb, id, a, b, c, d);
            int ix0, ix1, iz0, iz1;
            cellRange(a, b, c, d, ix0, ix1, iz0, iz1);
            for (int iz = iz0; iz <= iz1; iz++)
                for (int ix = ix0; ix <= ix1; ix++) {
                    size_t ci = (size_t)iz * g.nx + ix;
                    if (pass == 0) counts[ci]++;
                    else g.items[g.cellStart[ci] + counts[ci]++] = id;
                }
        }
    }
    g.mark.assign(total, 0);
    g.stamp = 0;
    g.valid = true;
}

// Collects unique item ids overlapping the xz rectangle into out (capacity cap). Returns count.
static int gatherItems(const CollisionGrid& g, float x0, float x1, float z0, float z1, int* out, int cap) {
    if (!g.valid) return 0;
    if (x1 < g.minX || x0 > g.maxX || z1 < g.minZ || z0 > g.maxZ) return 0;
    int ix0 = clampInt((int)std::floor((x0 - g.minX) * g.inv), 0, g.nx - 1);
    int ix1 = clampInt((int)std::floor((x1 - g.minX) * g.inv), 0, g.nx - 1);
    int iz0 = clampInt((int)std::floor((z0 - g.minZ) * g.inv), 0, g.nz - 1);
    int iz1 = clampInt((int)std::floor((z1 - g.minZ) * g.inv), 0, g.nz - 1);
    if (++g.stamp == 0) { std::fill(g.mark.begin(), g.mark.end(), 0u); g.stamp = 1; }
    int n = 0;
    for(int id:g.dynamic)if(id>=0&&id<(int)g.mark.size()){
        g.mark[id]=g.stamp;if(n<cap)out[n++]=id;
    }
    for (int iz = iz0; iz <= iz1; iz++)
        for (int ix = ix0; ix <= ix1; ix++) {
            size_t ci = (size_t)iz * g.nx + ix;
            for (int k = g.cellStart[ci]; k < g.cellStart[ci + 1]; k++) {
                int id = g.items[k];
                if (g.mark[id] == g.stamp) continue;
                g.mark[id] = g.stamp;
                if (n < cap) out[n++] = id;
            }
        }
    return n;
}

static const int GATHER_CAP = 384;

// Choose the entering face from the ray, not the closest normalized box edge.
// A vertical ray on the seam of two roof tiles still hits an upward surface.
static Vec3 enteringNormal(const AABB& b,const Vec3& origin,const Vec3& direction,float distance) {
    const float o[]={origin.x,origin.y,origin.z},d[]={direction.x,direction.y,direction.z};
    const float low[]={b.mn.x,b.mn.y,b.mn.z},high[]={b.mx.x,b.mx.y,b.mx.z};
    int selected=0;float best=-1;
    for(int i=0;i<3;i++)if(std::fabs(d[i])>1e-8f) {
        const float t=((d[i]>0?low[i]:high[i])-o[i])/d[i];
        if(std::fabs(t-distance)<.005f&&std::fabs(d[i])>best){selected=i;best=std::fabs(d[i]);}
    }
    const float sign=d[selected]>0?-1.f:1.f;
    return selected==0?Vec3(sign,0,0):selected==1?Vec3(0,sign,0):Vec3(0,0,sign);
}

// ===========================================================================
// World rays
// ===========================================================================
float infectionStalkerExtent(const Vec3& n) {
    return INFECTION_STALKER_RADIUS*std::sqrt(n.x*n.x+n.z*n.z)+INFECTION_STALKER_HEIGHT*.5f*std::fabs(n.y)+.045f;
}
Vec3 infectionStalkerFeet(const Vec3& contact,const Vec3& n) {
    return contact+n*infectionStalkerExtent(n)-Vec3(0,INFECTION_STALKER_HEIGHT*.5f,0);
}
bool Game::infectionStalkerSurfaceRay(const Vec3& ro,const Vec3& rd,float limit,float& hit,Vec3& normal) const {
    // Grip follows player collision, including glass/metal/wood that bullets
    // pass through. Non-solid scenery must never become an invisible ladder.
    bool found=rayWorldGrid(ro,rd,limit,hit,normal,false,CF_NO_PLAYER);
    float best=found?hit:limit;
    if(trainEnvironmentRay(ro,rd,best,best,normal))found=true;
    float build=best;if(coopBuildRay(ro,rd,best,build)>=0){best=build;normal=-rd;found=true;}
    if(found)hit=best;return found;
}
bool Game::infectionStalkerHullRay(const Vec3& feet,const Vec3& rd,float limit,float& hit,Vec3& normal) const {
    // Cast the compact upright body, not a point or a bullet. Expanding solid
    // faces gives a continuous walking surface around roof lips and corners.
    // The real swept player hull remains the final authority on every move.
    const Vec3 ro=feet+Vec3(0,INFECTION_STALKER_HEIGHT*.5f,0);
    float best=limit;bool found=false;
    auto solid=[&](const AABB& box,const Ramp* ramp=nullptr){
        if(box.flags&CF_NO_PLAYER)return;
        struct Plane{Vec3 n;float d;};
        Plane planes[7]={{{1,0,0},box.mx.x},{{-1,0,0},-box.mn.x},{{0,1,0},box.mx.y},
            {{0,-1,0},-box.mn.y},{{0,0,1},box.mx.z},{{0,0,-1},-box.mn.z}};
        int count=6;
        if(ramp){
            float dx,dz;ramp->ascent(dx,dz);const float k=ramp->rise/std::max(.001f,ramp->length());
            const Vec3 n(-k*dx,1,-k*dz);const float len=length(n);
            planes[count++]={n/len,(ramp->pos.y+k*(ramp->length()*.5f-dx*ramp->pos.x-dz*ramp->pos.z))/len};
        }
        float enter=-1e9f,leave=best;Vec3 face;
        for(int i=0;i<count;++i){
            const auto& p=planes[i];const float distance=dot(p.n,ro)-p.d-infectionStalkerExtent(p.n),denom=dot(p.n,rd);
            if(std::fabs(denom)<1e-7f){if(distance>.0002f)return;continue;}
            const float t=-distance/denom;
            if(denom<0){if(t>enter){enter=t;face=p.n;}}else leave=std::min(leave,t);
            if(enter>leave+.0001f)return;
        }
        if(enter<-.002f||enter>best||dot(rd,face)>-.0001f)return;
        best=std::max(0.f,enter);normal=face;found=true;
    };
    if(!dust2Active()){
        const Vec3 end=ro+rd*limit;const float margin=INFECTION_STALKER_RADIUS+.05f;
        int ids[GATHER_CAP];const int count=gatherItems(colGrid,std::min(ro.x,end.x)-margin,std::max(ro.x,end.x)+margin,
            std::min(ro.z,end.z)-margin,std::max(ro.z,end.z)+margin,ids,GATHER_CAP);
        auto item=[&](int id){if(id<(int)colliders.size())solid(colliders[id]);else {const auto& r=ramps[id-colliders.size()];solid(r.bounds(),&r);}};
        // Never silently omit geometry in an unusually dense cell.
        if(!colGrid.valid||count==GATHER_CAP)for(int id=0;id<int(colliders.size()+ramps.size());++id)item(id);
        else for(int i=0;i<count;++i)item(ids[i]);
        for(const auto& b:coopTactics.builds)if(b.kind==0&&b.hp>0&&b.expires>coopTactics.clock)solid(tactics::bounds(b));
        if(!terrainEnabledForMap(mapIndex)&&rd.y<-.0001f){
            const float t=(.01f+infectionStalkerExtent({0,1,0})-ro.y)/rd.y;
            if(t>=-.002f&&t<best){best=std::max(0.f,t);normal={0,1,0};found=true;}
        }
    }
    // Imported BSP, terrain and moving scenery retain their own collision
    // queries. Translate their actual hit plane by this body's support extent.
    // Axis probes also find floors/ceilings when the requested cast is oblique.
    if(dust2Active()||terrainEnabledForMap(mapIndex)||christmasSnowMap(mapIndex)||mapIndex==trainMapId()){
        for(const Vec3& probe:{rd,Vec3(0,-1,0),Vec3(0,1,0)}){
            float distance;Vec3 n;
            if(!infectionStalkerSurfaceRay(ro,probe,limit+1.1f,distance,n))continue;
            const float denom=dot(n,rd);if(denom>=-.0001f)continue;
            const Vec3 contact=ro+probe*distance;
            const float t=(dot(n,contact)+infectionStalkerExtent(n)-dot(n,ro))/denom;
            if(t<-.002f||t>best)continue;
            const Vec3 at=feet+rd*std::max(0.f,t);
            if(!infectionStalkerClear(feet,at))continue;
            // Do not extend a finite triangle into a floating plane.
            float verify;Vec3 face;
            if(!infectionStalkerSurfaceRay(at+Vec3(0,INFECTION_STALKER_HEIGHT*.5f,0),-n,infectionStalkerExtent(n)+.12f,verify,face)||dot(face,n)<.7f)continue;
            best=std::max(0.f,t);normal=n;found=true;
        }
    }
    if(found)hit=best;return found;
}

bool Game::rayWorldBrute(const Vec3& ro, const Vec3& rd, float maxT, float& tHit, Vec3& normal) const {
    if(dust2Active())return dust2Ray(ro,rd,maxT,tHit,normal);
    float best = maxT;
    bool hit = false;
    if(christmasSnowMap(mapIndex)&&christmasMountainRay(ro,rd,best,best,normal))hit=true;
    for (auto& b : colliders) {
        float t0, t1;
        if (!(b.flags & CF_NO_BULLET) && rayAABB(ro, rd, b, t0, t1)) {
            if (t0 > 0.001f && t0 < best) {
                best = t0;
                hit = true;
                normal = enteringNormal(b,ro,rd,t0);
            }
        }
    }
    for (auto& r : ramps) {
        float t; Vec3 n;
        if (rayRamp(ro, rd, r, t, n) && t > 0.001f && t < best) {
            best = t; hit = true; normal = n;
        }
    }
    if(terrainEnabledForMap(mapIndex)) {
        float groundT;Vec3 groundNormal;
        if(terrainRayForMap(mapIndex,ro,rd,best,groundT,groundNormal,.01f)&&groundT<best){best=groundT;normal=groundNormal;hit=true;}
    } else if (rd.y < -0.00001f) {
        float tg = (0.01f - ro.y) / rd.y;
        if (tg > 0.001f && tg < best) {
            best = tg;
            hit = true;
            normal = Vec3(0, 1, 0);
        }
    }
    if (hit) tHit = best;
    return hit;
}

bool Game::rayWorldGrid(const Vec3& ro, const Vec3& rd, float maxT, float& tHit, Vec3& normal, bool anyHit, unsigned char skip) const {
    if(dust2Active())return dust2Ray(ro,rd,maxT,tHit,normal);
    const CollisionGrid& g = colGrid;
    float best = maxT;
    bool hit = false;
    if(christmasSnowMap(mapIndex)&&christmasMountainRay(ro,rd,best,best,normal)){
        hit=true;if(anyHit){tHit=best;return true;}
    }
    // An invalidated grid may describe an older collider array. The fallback
    // traverses the current arrays, so it must use their current partition.
    const int nb = g.valid ? g.nBoxes : (int)colliders.size();

    auto testItem = [&](int id) {
        if (id < nb) {
            const AABB& b = colliders[id];
            if (b.flags & skip) return;
            float t0, t1;
            if (rayAABB(ro, rd, b, t0, t1) && t0 > 0.001f && t0 < best) {
                best = t0;
                hit = true;
                if (!anyHit) normal = enteringNormal(b,ro,rd,t0);
            }
        } else {
            float t; Vec3 n;
            if (rayRamp(ro, rd, ramps[id - nb], t, n) && t > 0.001f && t < best) {
                best = t; hit = true; normal = n;
            }
        }
    };

    for(int id:g.dynamic)if(id>=0&&id<nb)testItem(id);

    if (g.valid && best > 0.0f) {
        float t0 = 0.0f, t1 = best;
        bool ok = true;
        const float o[2] = { ro.x, ro.z }, d[2] = { rd.x, rd.z };
        const float lo[2] = { g.minX, g.minZ }, hi[2] = { g.maxX, g.maxZ };
        for (int i = 0; i < 2; i++) {
            if (std::fabs(d[i]) < 1e-9f) {
                if (o[i] < lo[i] || o[i] > hi[i]) ok = false;
            } else {
                float ta = (lo[i] - o[i]) / d[i], tb = (hi[i] - o[i]) / d[i];
                if (ta > tb) std::swap(ta, tb);
                t0 = std::max(t0, ta);
                t1 = std::min(t1, tb);
            }
        }
        if (ok && t0 <= t1) {
            if (++g.stamp == 0) { std::fill(g.mark.begin(), g.mark.end(), 0u); g.stamp = 1; }
            float px = ro.x + rd.x * t0, pz = ro.z + rd.z * t0;
            int ix = clampInt((int)std::floor((px - g.minX) * g.inv), 0, g.nx - 1);
            int iz = clampInt((int)std::floor((pz - g.minZ) * g.inv), 0, g.nz - 1);
            const float INF = 1e30f;
            int stepX = 0, stepZ = 0;
            float tMaxX = INF, tMaxZ = INF, tDeltaX = INF, tDeltaZ = INF;
            if (std::fabs(rd.x) >= 1e-9f) {
                stepX = rd.x > 0 ? 1 : -1;
                tDeltaX = g.cell / std::fabs(rd.x);
                tMaxX = (g.minX + (ix + (rd.x > 0 ? 1 : 0)) * g.cell - ro.x) / rd.x;
            }
            if (std::fabs(rd.z) >= 1e-9f) {
                stepZ = rd.z > 0 ? 1 : -1;
                tDeltaZ = g.cell / std::fabs(rd.z);
                tMaxZ = (g.minZ + (iz + (rd.z > 0 ? 1 : 0)) * g.cell - ro.z) / rd.z;
            }
            while (true) {
                size_t ci = (size_t)iz * g.nx + ix;
                for (int k = g.cellStart[ci]; k < g.cellStart[ci + 1]; k++) {
                    int id = g.items[k];
                    if (g.mark[id] == g.stamp) continue;
                    g.mark[id] = g.stamp;
                    testItem(id);
                }
                if (anyHit && hit) { tHit = best; return true; }
                float tExit = std::min(tMaxX, tMaxZ);
                if (best <= tExit || tExit > t1) break;
                if (tMaxX < tMaxZ) {
                    ix += stepX; tMaxX += tDeltaX;
                    if (ix < 0 || ix >= g.nx) break;
                } else {
                    iz += stepZ; tMaxZ += tDeltaZ;
                    if (iz < 0 || iz >= g.nz) break;
                }
            }
        }
    } else if (!g.valid) {
        // no grid: brute force over everything
        for (int i = 0; i < (int)(colliders.size() + ramps.size()); i++) testItem(i);
    }

    if(terrainEnabledForMap(mapIndex)) {
        float groundT;Vec3 groundNormal;
        if(terrainRayForMap(mapIndex,ro,rd,best,groundT,groundNormal,.01f)&&groundT<best){best=groundT;normal=groundNormal;hit=true;}
    } else if (rd.y < -0.00001f) {
        float tg = (0.01f - ro.y) / rd.y;
        if (tg > 0.001f && tg < best) {
            best = tg;
            hit = true;
            normal = Vec3(0, 1, 0);
        }
    }
    if (hit) tHit = best;
    return hit;
}

bool Game::rayWorld(const Vec3& ro, const Vec3& rd, float maxT, float& tHit, Vec3& normal) const {
    bool hit=rayWorldGrid(ro, rd, maxT, tHit, normal, false, CF_NO_BULLET);
    float distance=hit?tHit:maxT;Vec3 n;
    if(trainEnvironmentRay(ro,rd,distance,distance,n)){tHit=distance;normal=n;hit=true;}
    float buildT=0;const int build=coopBuildRay(ro,rd,hit?tHit:maxT,buildT);if(build>=0){tHit=buildT;normal=-rd;hit=true;}
    return hit;
}

bool Game::rayBallistic(const Vec3& ro,const Vec3& rd,float maxT,float& tHit,Vec3& normal) const {
    if(!ballisticWorld.ready())return rayWorld(ro,rd,maxT,tHit,normal);
    float nearest=maxT;bool hit=ballisticWorld.ray(ro,rd,maxT,nearest,normal);
    for(int index:colGrid.dynamic)if(index>=0&&index<(int)colliders.size()){
        const auto& box=colliders[index];float enter,leave;
        if(!(box.flags&CF_NO_BULLET)&&rayAABB(ro,rd,box,enter,leave)&&enter>.001f&&enter<nearest){nearest=enter;normal=enteringNormal(box,ro,rd,enter);hit=true;}
    }
    if (infectionOn()) for (int index : infectionDoorColliders) {
        if (index<0 || index>=(int)colliders.size()) continue;
        const auto& door=colliders[index];
        float enter,leave;
        if (!(door.flags&CF_NO_BULLET) && rayAABB(ro,rd,door,enter,leave) && enter>.001f && enter<nearest) {
            nearest=enter;
            normal=enteringNormal(door,ro,rd,enter);
            hit=true;
        }
    }
    if(christmasSnowMap(mapIndex)&&christmasMountainRay(ro,rd,nearest,nearest,normal))hit=true;
    float groundT;Vec3 groundNormal;
    if(terrainRayForMap(mapIndex,ro,rd,nearest,groundT,groundNormal)&&groundT<nearest){nearest=groundT;normal=groundNormal;hit=true;}
    float partDistance=nearest;int part=structureRay(ro,rd,nearest,partDistance);
    if(part>=0){
        nearest=partDistance;
        if(mapIndex==christmasMapId())normal=enteringNormal(christmasStructureLayout()[part].bounds,ro,rd,nearest);
        else {const auto& d=palaceStructureLayout()[part];normal=enteringNormal({d.center-d.size*.5f,d.center+d.size*.5f},ro,rd,nearest);}
        hit=true;
    }
    if(trainEnvironmentRay(ro,rd,nearest,nearest,normal))hit=true;
    float buildT=0;if(coopBuildRay(ro,rd,nearest,buildT)>=0){nearest=buildT;normal=-rd;hit=true;}
    if(hit)tHit=nearest;return hit;
}

bool Game::lineOfSight(const Vec3& a, const Vec3& b) const {
    Vec3 d = b - a;
    float dist = length(d);
    if (dist < 0.001f) return true;
    if (dist > 2.5f && !smokes.empty() && smokeBlocks(a, b)) return false;     // B12: a smoke volume on the line hides the target (melee range stays clear)
    d = d / dist;
    // old behaviour: nearest hit t < dist blocks only if t < dist - 0.15  <=>  any hit in (0.001, dist-0.15)
    float lim = dist - 0.15f;
    if (lim <= 0.001f) return true;
    float buildT=0;if(coopBuildRay(a,d,lim,buildT)>=0)return false;
    float t;
    Vec3 n;
    if(deathRaceOn())return !rayBallistic(a,d,lim,t,n);
    return !trainEnvironmentRay(a,d,lim,t,n) && !rayWorldGrid(a, d, lim, t, n, true, CF_NO_VISION);
}

// Melee gate. The AI used to compare only flat distances, so a zombie standing at the foot of a
// building could claw a player on the roof "through" the slab, and a walker behind a thin wall
// could hit through it. A melee hit needs: horizontal reach, a sane height band (one storey of
// step/climb) and a clear chest-to-hip line.
bool Game::canMelee(const Vec3& from, float fromScale, const Vec3& target, float reach) const {
    float sc = fromScale > 0.05f ? fromScale : 1.0f;
    float dx = target.x - from.x, dz = target.z - from.z;
    if (std::sqrt(dx * dx + dz * dz) > reach) return false;
    Vec3 chest = from + Vec3(0, 1.1f * sc, 0);
    Vec3 aim = Vec3(target.x, target.y + 0.7f, target.z);
    if (std::fabs(aim.y - chest.y) > 1.35f) return false;
    return lineOfSight(chest, aim);
}    

Vec3 Game::hitNormal(const AABB& b, const Vec3& p) const {
    Vec3 c = b.center();
    Vec3 h = b.size() * 0.5f;
    float dx = std::fabs((p.x - c.x) / (h.x + 1e-5f));
    float dy = std::fabs((p.y - c.y) / (h.y + 1e-5f));
    float dz = std::fabs((p.z - c.z) / (h.z + 1e-5f));
    if (dx >= dy && dx >= dz) return Vec3(p.x > c.x ? 1.0f : -1.0f, 0, 0);
    if (dy >= dz) return Vec3(0, p.y > c.y ? 1.0f : -1.0f, 0);
    return Vec3(0, 0, p.z > c.z ? 1.0f : -1.0f);
}

// ===========================================================================
// Player / enemy hit tests
// ===========================================================================
namespace { bool nearBody(const Vec3& feet, float sc, const Vec3& ro, const Vec3& rd); }   // below

PlayerHit Game::rayPlayer(const Vec3& ro, const Vec3& rd, float maxT) const {
    PlayerHit h;
    if(infectionFlying(pvpLocalId())||infectionStalker(pvpLocalId())){
        AABB body,head;
        if(infectionStalker(pvpLocalId()))infectionStalkerBoxes(player.pos,player.yaw,pvpm.find(pvpLocalId())->infection.stalker.normal,body,head);
        else infectionHarpyBoxes(player.pos,player.yaw,!player.onGround,body,head);
        float enter,leave;
        if(rayAABB(ro,rd,body,enter,leave)&&enter>.001f&&enter<maxT){h.hit=true;h.t=enter;h.mult=1;}
        if(rayAABB(ro,rd,head,enter,leave)&&enter>.001f&&enter<maxT&&(!h.hit||enter<h.t)){h.hit=true;h.t=enter;h.mult=2;}
        return h;
    }
    PosedActor posed;
    if(!nearBody(player.pos,1.f,ro,rd))return h;
    if(posedActor(pvpLocalId(),posed)) {
        bool crown=false;
        if(rayActor(posed,ro,rd,maxT,h.t,crown)){h.hit=true;h.mult=crown?2.f:1.f;}
        return h;
    }
    AABB body{player.pos + Vec3(-0.35f, 0.05f, -0.35f),
              player.pos + Vec3(0.35f, player.eye + 0.10f, 0.35f)};
    float t0, t1;
    if (rayAABB(ro, rd, body, t0, t1) && t0 > 0.001f && t0 < maxT) {
        h.hit = true;
        h.t = t0;
        h.mult = 1.0f;
    }
    float th = 0;
    Vec3 head = player.pos + Vec3(0, player.eye - 0.03f, 0);
    if (raySphere(ro, rd, head, 0.23f, th) && th > 0.001f && th < maxT && (!h.hit || th < h.t)) {
        h.hit = true;
        h.t = th;
        h.mult = 2.0f;
    }
    return h;
}

// entry distance of a ray (unit direction) against a capsule; false if missed or origin inside
static bool rayCapsule(const Vec3& ro, const Vec3& rd, const Vec3& a, const Vec3& b, float r, float& tOut) {
    Vec3 ba = b - a, oa = ro - a;
    float baba = dot(ba, ba), bard = dot(ba, rd), baoa = dot(ba, oa);
    float rdoa = dot(rd, oa), oaoa = dot(oa, oa);
    float best = 1e30f;
    float aa = baba - bard * bard;
    if (aa > 1e-8f) {
        float bb = baba * rdoa - baoa * bard;
        float cc = baba * oaoa - baoa * baoa - r * r * baba;
        float h = bb * bb - aa * cc;
        if (h >= 0.0f) {
            float t = (-bb - std::sqrt(h)) / aa;
            float y = baoa + t * bard;
            if (t > 0.0f && y > 0.0f && y < baba) best = t;
        }
    }
    const Vec3 ends[2] = { a, b };
    for (int i = 0; i < 2; i++) {
        Vec3 oc = ro - ends[i];
        float b2 = dot(rd, oc);
        float c2 = dot(oc, oc) - r * r;
        float h2 = b2 * b2 - c2;
        if (h2 > 0.0f) {
            float t = -b2 - std::sqrt(h2);
            if (t > 0.0f && t < best) best = t;
        }
    }
    if (best >= 1e29f) return false;
    tOut = best;
    return true;
}

// Humanoid hit volumes in enemy-local space (feet at origin, forward = -z, +x = right),
// matching the geometry of drawEnemyParts (~1.82 m with the revised head proportions).
namespace {
struct HitCapsule { Vec3 a, b; float r; float mult; };
struct HitBox { Vec3 mn, mx; float mult; };

const float HB_HEAD_MULT = 2.6f, HB_NECK_MULT = 1.5f, HB_TORSO_MULT = 1.0f, HB_LIMB_MULT = 0.7f;
const Vec3 HB_HEAD_C(0.0f, 1.65f, 0.03f);
const float HB_HEAD_R = 0.195f;

const HitBox HB_BOXES[] = {
    { Vec3(-0.27f, 1.10f, -0.17f), Vec3(0.27f, 1.47f, 0.17f), HB_TORSO_MULT },   // chest
    { Vec3(-0.24f, 0.80f, -0.15f), Vec3(0.24f, 1.10f, 0.15f), HB_TORSO_MULT },   // abdomen
};
// arms of a posed operator, in its torso frame
const HitCapsule HB_ARMS[] = {
    { Vec3(0.30f, 0.445f, -0.02f),  Vec3(0.34f, 0.215f, -0.17f),  0.09f, HB_LIMB_MULT },
    { Vec3(0.34f, 0.215f, -0.17f),  Vec3(0.30f, 0.115f, -0.34f),  0.08f, HB_LIMB_MULT },
    { Vec3(-0.30f, 0.445f, -0.02f), Vec3(-0.33f, 0.225f, -0.20f), 0.09f, HB_LIMB_MULT },
    { Vec3(-0.33f, 0.225f, -0.20f), Vec3(-0.22f, 0.105f, -0.36f), 0.08f, HB_LIMB_MULT },
};
const HitCapsule HB_CAPS[] = {
    { Vec3(0.0f, 1.49f, 0.0f),    Vec3(0.0f, 1.58f, 0.0f),     0.095f, HB_NECK_MULT },   // neck
    { Vec3(0.30f, 1.38f, -0.02f), Vec3(0.34f, 1.15f, -0.17f),  0.09f,  HB_LIMB_MULT },   // R upper arm
    { Vec3(0.34f, 1.15f, -0.17f), Vec3(0.30f, 1.05f, -0.34f),  0.08f,  HB_LIMB_MULT },   // R forearm
    { Vec3(-0.30f, 1.38f, -0.02f), Vec3(-0.33f, 1.16f, -0.20f), 0.09f, HB_LIMB_MULT },   // L upper arm
    { Vec3(-0.33f, 1.16f, -0.20f), Vec3(-0.22f, 1.04f, -0.36f), 0.08f, HB_LIMB_MULT },   // L forearm
    { Vec3(0.14f, 0.80f, 0.0f),   Vec3(0.14f, 0.45f, 0.0f),    0.125f, HB_LIMB_MULT },   // R thigh
    { Vec3(-0.14f, 0.80f, 0.0f),  Vec3(-0.14f, 0.45f, 0.0f),   0.125f, HB_LIMB_MULT },   // L thigh
    { Vec3(0.14f, 0.45f, 0.0f),   Vec3(0.14f, 0.09f, -0.03f),  0.105f, HB_LIMB_MULT },   // R shin
    { Vec3(-0.14f, 0.45f, 0.0f),  Vec3(-0.14f, 0.09f, -0.03f), 0.105f, HB_LIMB_MULT },   // L shin
};
}

// ---- posed operators: the same volumes, hung on the joints of the body graph -------------------------
namespace {
Vec3 yawLocal(const Vec3& v, float s, float c) { return Vec3(c * v.x - s * v.z, v.y, s * v.x + c * v.z); }

// Ray in the body's model space. Returns the part's multiplier through `mult`.
bool rayPosed(const BodyHit& h, const Vec3& ro, const Vec3& rd, float maxT, float& best, float& mult) {
    best = maxT;
    bool hit = false;
    const auto take = [&](float t, float m) { if (t > 0.001f && t < best) { best = t; mult = m; hit = true; } };
    float t0, t1;
    if (raySphere(ro, rd, h.head, h.headR, t0)) take(t0, HB_HEAD_MULT);
    const auto box = [&](const BodyFrame& f, const Vec3& mn, const Vec3& mx) {
        const Vec3 d = ro - f.o;
        if (rayAABB(Vec3(dot(d, f.x), dot(d, f.y), dot(d, f.z)), Vec3(dot(rd, f.x), dot(rd, f.y), dot(rd, f.z)), AABB{mn, mx}, t0, t1))
            take(t0, HB_TORSO_MULT);
    };
    box(h.torso, {-0.27f, 0.165f, -0.17f}, {0.27f, 0.535f, 0.17f});     // chest
    box(h.pelvis, {-0.24f, -0.115f, -0.15f}, {0.24f, 0.185f, 0.15f});   // abdomen
    const auto capsule = [&](const Vec3& a, const Vec3& b, float r, float m) { if (rayCapsule(ro, rd, a, b, r, t0)) take(t0, m); };
    capsule(h.torso.at({0, 0.52f, 0}), h.head, 0.085f, HB_NECK_MULT);
    for (const HitCapsule& arm : HB_ARMS) capsule(h.torso.at(arm.a), h.torso.at(arm.b), arm.r, arm.mult);
    for (int side = 0; side < 2; side++) {
        capsule(h.hip[side], h.knee[side], 0.12f, HB_LIMB_MULT);
        capsule(h.knee[side], h.ankle[side], 0.10f, HB_LIMB_MULT);
    }
    return hit;
}
// Cheap reject before any pose is built: every stance (slide and swim included) fits in this sphere.
bool nearBody(const Vec3& feet, float sc, const Vec3& ro, const Vec3& rd) {
    const Vec3 oc = ro - (feet + Vec3(0, 0.9f * sc, 0));
    const float bq = dot(oc, rd), cq = dot(oc, oc) - 1.5f * 1.5f * sc * sc;
    return cq <= 0.0f || (bq <= 0.0f && bq * bq - cq >= 0.0f);
}
// World ray against a posed body standing at `feet`; sc is the model scale.
bool rayPosedAt(const BodyHit& h, const Vec3& feet, float yaw, float sc, const Vec3& ro, const Vec3& rd, float maxT, float& t, float& mult) {
    if (!nearBody(feet, sc, ro, rd)) return false;
    const float s = std::sin(yaw), c = std::cos(yaw);
    if (!rayPosed(h, yawLocal(ro - feet, s, c) * (1.0f / sc), yawLocal(rd, s, c), maxT / sc, t, mult)) return false;
    t *= sc;
    return true;
}
bool posedEnemy(const Enemy& e) {
    return e.body.init && !e.zombie && e.operatorId >= 0 && e.operatorWeapon >= 0 && !e.gunshipOperator && !e.launch.active;
}
}

Vec3 Game::PosedActor::world(const Vec3& p) const {
    const float s = std::sin(yaw), c = std::cos(yaw);
    return feet + Vec3(c * p.x + s * p.z, p.y, -s * p.x + c * p.z) * scale;
}

bool Game::posedActor(int id, PosedActor& out, bool shown) const {
    if (id <= 0 || christmasOn() || (infectionOn() && (infectionInfected(id) || infectionFlying(id) || infectionStalker(id)))) return false;
    if (id == pvpLocalId()) {
        if (gunshipActive() || player.eye < 0.8f || player.launch.active) return false;     // seated, downed or tumbling
        BodyInput in;
        in.pos = player.pos; in.yaw = player.yaw; in.aimPitch = player.pitch; in.verticalSpeed = player.vel.y; in.weapon = curWeapon;
        in.flags = (aiming ? WP_AIM : 0) | (player.crouched ? WP_CROUCH : 0) | (player.sprinting ? WP_SPRINT : 0) | (player.slideT > 0 ? WP_SLIDE : 0);
        out.feet = player.pos; out.yaw = player.yaw;
        // many rays per frame ask for the same local pose: settle it once
        const LocoState& l = player.loco;
        const std::array<float, 12> key = {gameTime, in.yaw, in.aimPitch, in.verticalSpeed, (float)in.flags, (float)in.weapon,
                                           (float)l.state, l.stateT, l.moveDir, l.vel.x, l.vel.z, in.pos.y};
        if (key != localPoseKey) { localPoseKey = key; localPose = bodyHit(bodySettled(in, &l), in); }
        out.body = localPose; evoFunShape(id, out.body, out.scale);
        return true;
    }
    for (const auto& e : enemies) if (e.pvpBotId == id) {
        if (!pvpOn() || !posedEnemy(e)) return false;
        out.feet = e.pos; out.yaw = e.yaw;
        out.body = bodyHit(e.body, bodyInput(e)); evoFunShape(id, out.body, out.scale);
        return true;
    }
    const NetPlayer* p = net.findById(id);
    if (!p || gunshipOperator(id)) return false;
    if (huntOn()) { const auto* hp = hunt.find(id); if (hp && (hp->status == HUNT_DOWNED || hp->prop >= 0)) return false; }
    out.feet = shown ? Vec3(p->rx, p->ry, p->rz) : Vec3(p->x, p->y, p->z);
    out.yaw = shown ? p->rYaw : p->yaw;
    const auto gun = dshkRemotes.find(id);
    const bool mounted = gun != dshkRemotes.end() && gun->second.deployed && gun->second.on;
    const auto drawn = remoteAnimations.find(id);
    if (!mounted && drawn != remoteAnimations.end() && drawn->second.body.init && drawn->second.alive &&
        drawn->second.poseStamp >= 0 && std::fabs(gameTime - drawn->second.poseStamp) < 0.2f) {
        out.body = bodyHit(drawn->second.body, bodyInput(drawn->second));      // exactly the body on screen
        evoFunShape(id, out.body, out.scale);
        return true;
    }
    BodyInput in;
    in.pos = out.feet; in.yaw = out.yaw; in.aimPitch = clampf(p->motion.pitch, -1.4f, 1.4f); in.weapon = p->weapon;
    in.flags = mounted ? WP_CROUCH : p->presentation.flags;
    out.body = bodyHit(bodySettled(in, p->hasLoco && !mounted ? &p->loco : nullptr), in);
    evoFunShape(id, out.body, out.scale);
    return true;
}

bool Game::rayActor(const PosedActor& a, const Vec3& ro, const Vec3& rd, float maxT, float& t, bool& head) const {
    float mult = 1.0f;
    if (!rayPosedAt(a.body, a.feet, a.yaw, a.scale, ro, rd, maxT, t, mult)) return false;
    head = mult == HB_HEAD_MULT;
    return true;
}

bool Game::rayPeer(const NetPlayer& p, const Vec3& base, float yaw, const Vec3& ro, const Vec3& rd, float maxT, float& t, bool& head) const {
    if(deathRaceOn())return deathRaceRayPlayer(p.id,ro,rd,maxT,t,head);
    PosedActor posed;
    if (!nearBody(base, 1.0f, ro, rd) && !infectionFlying(p.id) && !infectionStalker(p.id)) return false;
    if (posedActor(p.id, posed, true)) { posed.feet = base; posed.yaw = yaw; return rayActor(posed, ro, rd, maxT, t, head); }
    // The wider torso ends at the head's lower boundary, or it would intercept face-height rays.
    AABB body{base + Vec3(-0.38f, 0.0f, -0.38f), base + Vec3(0.38f, 1.55f, 0.38f)};
    AABB crown{base + Vec3(-0.20f, 1.55f, -0.20f), base + Vec3(0.20f, 1.94f, 0.20f)};
    if (infectionFlying(p.id)) infectionHarpyBoxes(base, yaw, (p.presentation.flags & WP_HARPY_AIR) != 0, body, crown);
    if (infectionStalker(p.id)) infectionStalkerBoxes(base, yaw, pvpm.find(p.id)->infection.stalker.normal, body, crown);
    float best = maxT, t0 = 0, t1 = 0;
    bool hit = false;
    if (rayAABB(ro, rd, body, t0, t1) && t0 > 0.001f && t0 < best) { best = t0; hit = true; head = false; }
    if (rayAABB(ro, rd, crown, t0, t1) && t0 > 0.001f && t0 < best) { best = t0; hit = true; head = true; }
    if (hit) t = best;
    return hit;
}

Vec3 Game::actorPoint(int id, const Vec3& feet, ActorPoint point) const {
    PosedActor posed;
    if (posedActor(id, posed)) {
        posed.feet = feet;
        return posed.world(point == AP_HEAD ? posed.body.head : point == AP_CHEST ? posed.body.chest() :
                           point == AP_CENTRE ? posed.body.centre() : posed.body.legs());
    }
    static const float STANDING[] = {1.6f, 1.35f, 1.0f, 0.25f};
    return feet + Vec3(0, STANDING[point], 0);
}

float Game::actorTop(int id) const {
    PosedActor posed;
    return posedActor(id, posed) ? (posed.body.head.y + posed.body.headR) * posed.scale : 1.8f;
}

bool Game::botRay(int shooter, const Vec3& ro, const Vec3& rd, float maxT, int& victim, float& tOut, float& mult) const {
    const auto* me = pvpm.find(shooter);
    if (!me) return false;
    victim = 0; tOut = maxT;
    for (const auto& p : pvpm.pl) {
        if (!p.present || !p.alive || p.id == shooter || pvpm.sameSide(*me, p)) continue;
        float t = 0, m = 1;
        bool hit = false, crown = false;
        if (p.id == pvpLocalId()) { const PlayerHit h = rayPlayer(ro, rd, tOut); hit = h.hit; t = h.t; crown = h.mult > 1.5f; }
        else if (p.id < matchset::BOT_ID_BASE) { if (const auto* peer = net.findById(p.id)) hit = rayPeer(*peer, Vec3(peer->x, peer->y, peer->z), peer->yaw, ro, rd, tOut, t, crown); }
        else for (const auto& e : enemies) if (e.pvpBotId == p.id && e.alive) {
            PosedActor posed;
            if (e.creature >= 0) hit = extractionRay(e, ro, rd, tOut, t, m);
            else if (posedActor(p.id, posed)) hit = rayPosedAt(posed.body, posed.feet, posed.yaw, posed.scale, ro, rd, tOut, t, m);
            else { float leave; hit = rayAABB(ro, rd, AABB{e.pos + Vec3(-.35f, .05f, -.35f), e.pos + Vec3(.35f, 1.8f, .35f)}, t, leave) && t > 0 && t < tOut; }
            break;
        }
        if (hit && t < tOut) { victim = p.id; tOut = t; mult = crown ? HB_HEAD_MULT : m; }
    }
    return victim != 0;
}

bool Game::rayEnemy(const Vec3& ro, const Vec3& rd, float maxT, float& tOut, int& idxOut, float& multOut) const {
    float best = maxT;
    int bestIdx = -1;
    float bestMult = 1.0f;
    const AABB localBounds{ Vec3(-0.65f, -0.02f, -0.62f), Vec3(0.65f, 2.02f, 0.55f) };

    for (int i = 0; i < (int)enemies.size(); i++) {
        const Enemy& e = enemies[i];
        if (!e.alive) continue;
        if(e.coopBotId)continue;
        if(e.pvpBotId&&pvpOn()) {
            const auto* me=pvpm.find(pvpLocalId());const auto* bot=pvpm.find(e.pvpBotId);
            if(!bot||!bot->alive||(me&&pvpm.sameSide(*me,*bot)&&!pvpm.friendlyFire))continue;
            if(christmasOn()){const auto* cp=christmas.find(e.pvpBotId);if(!cp||!cp->connected||cp->status!=CHRISTMAS_ALIVE)continue;}
        }

        if(deathRaceOn()&&e.pvpBotId) {   // belted into a seat
            float t;bool head=false;if(deathRaceRayPlayer(e.pvpBotId,ro,rd,best,t,head)){best=t;bestIdx=i;bestMult=head?HB_HEAD_MULT:1.f;}
            continue;
        }
        if(e.creature>=0) { float t,m; if(extractionRay(e,ro,rd,best,t,m)) {best=t;bestIdx=i;bestMult=m;} continue; }
        const float sc = e.scale > 0.05f ? e.scale : 1.0f;      // big enemies (heavy / boss / tank) have scaled hit volumes
        // cheap world-space reject: bounding sphere
        Vec3 mid = e.pos + Vec3(0, 1.0f * sc, 0);
        {
            Vec3 oc = ro - mid;
            float bq = dot(oc, rd);
            float cq = dot(oc, oc) - 1.35f * 1.35f * sc * sc;
            if (cq > 0.0f && (bq > 0.0f || bq * bq - cq < 0.0f)) continue;
        }

        if (posedEnemy(e)) {                                      // PvP / co-op operators follow their drawn pose
            float t, m;
            BodyHit body = bodyHit(e.body, bodyInput(e)); float own = 1;
            if (e.pvpBotId) evoFunShape(e.pvpBotId, body, own);
            if (rayPosedAt(body, e.pos, e.yaw, sc, ro, rd, best, t, m)) { best = t; bestIdx = i; bestMult = m; }
            continue;
        }

        float s = std::sin(e.yaw), c = std::cos(e.yaw);
        Vec3 d = ro - e.pos;
        Vec3 lo(c * d.x - s * d.z, d.y, s * d.x + c * d.z);
        Vec3 ld(c * rd.x - s * rd.z, rd.y, s * rd.x + c * rd.z);
        lo = lo * (1.0f / sc);          // local space is unscaled: a distance t found there is t * sc in the world

        // Shamblers / runners drawn with the authored zombie mesh: the same sizes and
        // multipliers as below, hung on the joints of the drawn pose.
        Vec3 za[ZA_COUNT];
        if (zombieImportedZones(e, gameTime, za)) {
            float t;
            auto hit = [&](float local, float mult) {
                if (local * sc > 0.001f && local * sc < best) { best = local * sc; bestIdx = i; bestMult = mult; }
            };
            auto limb = [&](const Vec3& a, const Vec3& b, float r, float mult) { if (rayCapsule(lo, ld, a, b, r, t)) hit(t, mult); };
            if (raySphere(lo, ld, za[ZA_HEAD], HB_HEAD_R, t)) hit(t, HB_HEAD_MULT);
            limb(lerp(za[ZA_CHEST], za[ZA_HEAD], 0.45f), lerp(za[ZA_CHEST], za[ZA_HEAD], 0.65f), 0.095f, HB_NECK_MULT);
            limb(za[ZA_BELLY], za[ZA_CHEST], 0.23f, HB_TORSO_MULT);
            for (int side = 0; side <= ZA_SHOULDER_L - ZA_SHOULDER_R; side += ZA_SHOULDER_L - ZA_SHOULDER_R) {
                limb(za[ZA_SHOULDER_R + side], za[ZA_ELBOW_R + side], 0.09f, HB_LIMB_MULT);
                limb(za[ZA_ELBOW_R + side], za[ZA_HAND_R + side], 0.08f, HB_LIMB_MULT);
                limb(za[ZA_HIP_R + side], za[ZA_KNEE_R + side], 0.125f, HB_LIMB_MULT);
                limb(za[ZA_KNEE_R + side], za[ZA_FOOT_R + side], 0.105f, HB_LIMB_MULT);
            }
            continue;
        }

        float t0, t1;
        if (!rayAABB(lo, ld, localBounds, t0, t1) || t0 * sc >= best) continue;

        float th = 0;
        if (raySphere(lo, ld, HB_HEAD_C, HB_HEAD_R, th) && th * sc > 0.001f && th * sc < best) {
            best = th * sc; bestIdx = i; bestMult = HB_HEAD_MULT;
        }
        for (const HitBox& hb : HB_BOXES) {
            AABB bx{ hb.mn, hb.mx };
            if (rayAABB(lo, ld, bx, t0, t1) && t0 * sc > 0.001f && t0 * sc < best) {
                best = t0 * sc; bestIdx = i; bestMult = hb.mult;
            }
        }
        for (const HitCapsule& cp : HB_CAPS) {
            float t;
            if (rayCapsule(lo, ld, cp.a, cp.b, cp.r, t) && t * sc > 0.001f && t * sc < best) {
                best = t * sc; bestIdx = i; bestMult = cp.mult;
            }
        }
    }

    if (bestIdx >= 0) {
        tOut = best;
        idxOut = bestIdx;
        multOut = bestMult;
        return true;
    }
    return false;
}

// ===========================================================================
// Movement collision
// ===========================================================================
// ramp heights under a circle (assumes the circle overlaps the footprint)
static bool rampSurface(const Ramp& r, float x, float z, float radius, float& hHigh, float& hLow) {
    float L = r.length();
    if (L < 1e-4f) return false;
    float a = r.along(x, z);
    float sHi = std::min(a + radius, L), sLo = std::max(a - radius, 0.0f);
    if (sLo > sHi) return false;
    hHigh = r.heightAtAlong(sHi);
    hLow = r.heightAtAlong(sLo);
    return true;
}

void Game::moveCircle(Vec3& pos, float radius, const Vec3& deltaIn, float height, float stepH, int ignoreCollider) const {
    const Vec3 delta=coopBuildDelta(pos,deltaIn,radius,height,stepH);
    if(dust2Active()){dust2Move(pos,delta,height,stepH);return;}
    // Bound each sweep so a slow frame cannot jump through a thin fence.
    const float travel=std::max(std::fabs(delta.x),std::fabs(delta.z));
    const float maxStep=std::max(.03f,radius*.5f);
    if(travel>maxStep) {
        int steps=std::min(256,(int)std::ceil(travel/maxStep));
        Vec3 part=delta/(float)steps;
        for(int i=0;i<steps;i++)moveCircle(pos,radius,part,height,stepH,ignoreCollider);
        return;
    }
    int ids[GATHER_CAP];
    float margin = radius + std::fabs(delta.x) + std::fabs(delta.z) + 0.5f;
    int n = gatherItems(colGrid, pos.x - margin, pos.x + margin, pos.z - margin, pos.z + margin, ids, GATHER_CAP);
    std::sort(ids, ids + n);   // keep deterministic collider order like the old brute-force loop
    const int nb = colGrid.nBoxes;

    for (int axis = 0; axis < 2; axis++) {
        float& coord = axis == 0 ? pos.x : pos.z;
        float d = axis == 0 ? delta.x : delta.z;
        float oldCoord = coord;
        coord += d;
        if(christmasSnowMap(mapIndex)&&christmasMountainBlocked(pos.x,pos.z,pos.y,radius,stepH)){coord=oldCoord;continue;}
        if(terrainWalkBlocked(mapIndex,pos.x,pos.z,pos.y,radius,stepH)){coord=oldCoord;continue;}
        for (int k = 0; k < n; k++) {
            int id = ids[k];
            if(id==ignoreCollider)continue;
            float mnx, mxx, mnz, mxz, top, bottom, sh = stepH;
            if (id < nb) {
                const AABB& b = colliders[id];
                if (b.flags) { if (b.flags & CF_NO_PLAYER) continue; if ((b.flags & CF_DEBRIS) && b.mx.y - b.mn.y <= DEBRIS_MAX_H) sh = std::max(stepH, DEBRIS_STEP); }
                mnx = b.mn.x; mxx = b.mx.x; mnz = b.mn.z; mxz = b.mx.z; top = b.mx.y; bottom = b.mn.y;
            } else {
                const Ramp& r = ramps[id - nb];
                AABB b = r.bounds();
                mnx = b.mn.x; mxx = b.mx.x; mnz = b.mn.z; mxz = b.mx.z; bottom = r.pos.y;
                float hHi, hLo;
                if (!rampSurface(r, pos.x, pos.z, radius, hHi, hLo)) continue;
                top = hHi;
            }
            if (top <= pos.y + sh || bottom >= pos.y + height) continue;
            float cx = clampf(pos.x, mnx, mxx);
            float cz = clampf(pos.z, mnz, mxz);
            float dx = pos.x - cx;
            float dz = pos.z - cz;
            if (dx * dx + dz * dz < radius * radius) {
                // A circular hull can pass the rounded edge of a prop. Expanding
                // both box axes by a full radius creates an invisible square corner.
                const float other=axis==0?dz:dx;
                const float reach=std::sqrt(std::max(0.f,radius*radius-other*other))+.001f;
                if (axis == 0) {
                    if (d > 0.0f) pos.x = mnx - reach;
                    else if (d < 0.0f) pos.x = mxx + reach;
                    else if (dx > 0) pos.x = mxx + radius + 0.001f;
                    else pos.x = mnx - radius - 0.001f;
                } else {
                    if (d > 0.0f) pos.z = mnz - reach;
                    else if (d < 0.0f) pos.z = mxz + reach;
                    else if (dz > 0) pos.z = mxz + radius + 0.001f;
                    else pos.z = mnz - radius - 0.001f;
                }
            }
        }
        // do not step into a spot with a ceiling too low for the hull
        if (coord != oldCoord && !hasHeadroom(pos.x, pos.z, radius, pos.y, height, stepH,ignoreCollider)) coord = oldCoord;
    }
}

void Game::clampToWorld(Vec3& p) const {
    p.x = clampf(p.x, bounds.minX + 1.1f, bounds.maxX - 1.1f);   // default bounds +-36 -> +-34.9
    p.z = clampf(p.z, bounds.minZ + 1.1f, bounds.maxZ - 1.1f);
}

float Game::groundHeightAt(float x, float z, float radius, float currentY, float stepH, int ignoreCollider) const {
    if(dust2Active())return dust2Ground(x,z,currentY,stepH);
    float limit = currentY + stepH;
    float best = trav.waters.empty() ? 0.0f : trav.sunkenFloorAt(x, z);   // ground plane (sunk to the sea bed under deep water volumes)
    if(terrainEnabledForMap(mapIndex))best=terrainSupportHeight(mapIndex,x,z,radius);
    if(christmasSnowMap(mapIndex))best=std::max(best,christmasMountainSupport(x,z,radius));
    int ids[GATHER_CAP];
    int n = gatherItems(colGrid, x - radius, x + radius, z - radius, z + radius, ids, GATHER_CAP);
    const int nb = colGrid.nBoxes;
    float r2 = radius * radius;
    for (int k = 0; k < n; k++) {
        int id = ids[k];
        if(id==ignoreCollider)continue;
        if (id < nb) {
            const AABB& b = colliders[id];
            if (b.flags & CF_NO_PLAYER) continue;
            if (b.mx.y <= best || b.mx.y > limit) continue;
            float dx = x - clampf(x, b.mn.x, b.mx.x);
            float dz = z - clampf(z, b.mn.z, b.mx.z);
            if (dx * dx + dz * dz <= r2) best = b.mx.y;
        } else {
            const Ramp& r = ramps[id - nb];
            AABB b = r.bounds();
            float dx = x - clampf(x, b.mn.x, b.mx.x);
            float dz = z - clampf(z, b.mn.z, b.mx.z);
            if (dx * dx + dz * dz > r2) continue;
            float hHi, hLo;
            if (!rampSurface(r, x, z, radius, hHi, hLo)) continue;
            float h = hHi <= limit ? hHi : hLo;
            if (h <= limit && h > best) best = h;
        }
    }
    return best;
}

float Game::ceilingHeightAt(float x, float z, float radius, float y, int ignoreCollider) const {
    if(dust2Active())return dust2Ceiling(x,z,y);
    float best = 1.0e9f;
    int ids[GATHER_CAP];
    int n = gatherItems(colGrid, x - radius, x + radius, z - radius, z + radius, ids, GATHER_CAP);
    const int nb = colGrid.nBoxes;
    float r2 = radius * radius;
    for (int k = 0; k < n; k++) {
        int id = ids[k];
        if (id >= nb) continue;   // ramps have no underside
        if(id==ignoreCollider)continue;
        const AABB& b = colliders[id];
        if (b.flags & CF_NO_PLAYER) continue;
        if (b.mn.y < y + 0.02f || b.mn.y >= best) continue;
        float dx = x - clampf(x, b.mn.x, b.mx.x);
        float dz = z - clampf(z, b.mn.z, b.mx.z);
        if (dx * dx + dz * dz < r2) best = b.mn.y;
    }
    return best;
}

bool Game::hasHeadroom(float x, float z, float radius, float feetY, float height, float stepH, int ignoreCollider) const {
    float g = groundHeightAt(x, z, radius, feetY, stepH,ignoreCollider);
    if (g <= feetY + 0.001f) return true;
    float c = ceilingHeightAt(x, z, radius, g,ignoreCollider);
    return c - g >= height - 0.02f;
}

void Game::settleOnGround(Vec3& p, float radius, float dt) const {
    float g = groundHeightAt(p.x, p.z, radius, p.y);
    if (dt <= 0.0f) { p.y = g; return; }
    if (g > p.y) p.y = std::min(g, p.y + 8.0f * dt);
    else if (g < p.y) p.y = std::max(g, p.y - 14.0f * dt);
}

// ===========================================================================
// Surface lookup (footstep / bullet-impact sounds)
// ===========================================================================
namespace {
struct SurfZone { float x0, x1, z0, z1; int mat; float y; };
std::vector<SurfZone> g_surfZones;

int matToSurf(int mat, int map) {
    switch (mat) {
        case MAT_GROUND:   return map == MAP_DESERT ? SURF_SAND : SURF_GROUND;
        case MAT_ASPHALT:  return map == MAP_DESERT ? SURF_GROUND : SURF_ASPHALT;   // the desert "road" is packed dirt
        case MAT_METAL:    return SURF_METAL;
        case MAT_WOOD:     return SURF_WOOD;
        case MAT_SAND:     return SURF_SAND;
        case MAT_CONCRETE:
        default:           return SURF_CONCRETE;
    }
}
}

void surfZonesReset() { g_surfZones.clear(); }
void surfZoneAdd(float cx, float cz, float sx, float sz, int mat, float y) {
    g_surfZones.push_back({cx - sx * 0.5f, cx + sx * 0.5f, cz - sz * 0.5f, cz + sz * 0.5f, mat, y});
}

// Surface kind of the collider face at p (within ~14 cm), else the ground zone under p, else the map default.
int Game::surfaceKindAt(const Vec3& p) const {
    int ids[96];
    int n = gatherItems(colGrid, p.x - 0.2f, p.x + 0.2f, p.z - 0.2f, p.z + 0.2f, ids, 96);
    const int nb = colGrid.nBoxes;
    float bestD = 0.14f;
    int bestMat = -2;
    for (int k = 0; k < n; k++) {
        int id = ids[k];
        float d;
        int mat;
        if (id < nb) {
            const AABB& b = colliders[id];
            float dx = std::max(std::max(b.mn.x - p.x, 0.0f), p.x - b.mx.x);
            float dy = std::max(std::max(b.mn.y - p.y, 0.0f), p.y - b.mx.y);
            float dz = std::max(std::max(b.mn.z - p.z, 0.0f), p.z - b.mx.z);
            d = std::sqrt(dx * dx + dy * dy + dz * dz);
            mat = b.mat;
        } else {
            const Ramp& r = ramps[id - nb];
            AABB b = r.bounds();
            float dx = std::max(std::max(b.mn.x - p.x, 0.0f), p.x - b.mx.x);
            float dz = std::max(std::max(b.mn.z - p.z, 0.0f), p.z - b.mx.z);
            float s = clampf(r.along(clampf(p.x, b.mn.x, b.mx.x), clampf(p.z, b.mn.z, b.mx.z)), 0.0f, r.length());
            float surf = r.heightAtAlong(s);
            float dy = std::max(0.0f, p.y - surf);                // above the slope = distance to it; below it = inside the wedge
            if (p.y < r.pos.y - 0.05f) dy = r.pos.y - p.y;
            d = std::sqrt(dx * dx + dz * dz + dy * dy);
            mat = r.mat;
        }
        if (d < bestD) { bestD = d; bestMat = mat; }
    }
    if (bestMat >= -1 && bestMat != -2) return matToSurf(bestMat < 0 ? MAT_CONCRETE : bestMat, mapIndex);
    float bestY=-1e9f;int zoneMat=-1;
    for(const auto& z:g_surfZones)if(p.x>=z.x0&&p.x<=z.x1&&p.z>=z.z0&&p.z<=z.z1&&
        p.y>=z.y-.05f&&p.y<=z.y+.28f&&z.y>=bestY){bestY=z.y;zoneMat=z.mat;}
    if(zoneMat>=0)return matToSurf(zoneMat,mapIndex);
    return (mapIndex == MAP_DOCK || mapIndex == MAP_TOWER) ? SURF_CONCRETE : (mapIndex == MAP_DESERT ? SURF_SAND : SURF_GROUND);
}

int Game::surfaceAt(const Vec3& hitPos) const {
    switch (surfaceKindAt(hitPos)) {
        case SURF_METAL:   return SND_IMPACT_METAL;
        case SURF_WOOD:    return SND_IMPACT_WOOD;
        case SURF_SAND:    return SND_IMPACT_SAND;
        case SURF_GROUND:  return SND_IMPACT_GROUND;
        default:           return SND_IMPACT_CONCRETE;
    }
}

int Game::stepSoundAt(const Vec3& feet) const {
    { int ws; if (!trav.waters.empty() && trav.waterStepSound(feet, ws)) return ws; }   // traversal.h water plane with its own step sound
    // A nearby wall/crate is not the surface supporting the player's feet.
    float floorY=-1e9f;int material=-1;
    auto floor=[&](float y,int mat){if(y<=feet.y+.08f&&y>=feet.y-.28f&&y>=floorY){floorY=y;material=mat<0?MAT_CONCRETE:mat;}};
    int ids[GATHER_CAP];int n=gatherItems(colGrid,feet.x-.01f,feet.x+.01f,feet.z-.01f,feet.z+.01f,ids,GATHER_CAP);
    for(int k=0;k<n;k++)if(ids[k]<colGrid.nBoxes){const auto& b=colliders[ids[k]];
        if(!(b.flags&CF_NO_PLAYER)&&feet.x>=b.mn.x&&feet.x<=b.mx.x&&feet.z>=b.mn.z&&feet.z<=b.mx.z)floor(b.mx.y,b.mat);
    }else{const auto& r=ramps[ids[k]-colGrid.nBoxes];auto b=r.bounds();
        if(feet.x>=b.mn.x&&feet.x<=b.mx.x&&feet.z>=b.mn.z&&feet.z<=b.mx.z)floor(r.heightAtAlong(clampf(r.along(feet.x,feet.z),0,r.length())),r.mat);}
    for(const auto& z:g_surfZones)if(feet.x>=z.x0&&feet.x<=z.x1&&feet.z>=z.z0&&feet.z<=z.z1)floor(z.y,z.mat);
    int surface=material>=0?matToSurf(material,mapIndex):(mapIndex==MAP_DESERT?SURF_SAND:mapIndex==MAP_DOCK||mapIndex==MAP_TOWER?SURF_CONCRETE:SURF_GROUND);
    switch (surface) {
        case SURF_METAL:    return SND_STEP_METAL;
        case SURF_WOOD:     return SND_STEP_WOOD;
        case SURF_SAND:     return SND_STEP_SAND;
        case SURF_GROUND:   return SND_STEP_GROUND;
        case SURF_ASPHALT:  return SND_STEP_ASPHALT;
        default:            return SND_STEP_CONCRETE;
    }
}

// True if a walker (circle radius, feet at y, hull `height`) at (x,z) would be pushed out by the world -
// the same overlap test moveCircle applies. Used by the navigation graph to validate stair / ramp edges.
bool Game::circleBlocked(float x, float z, float y, float radius, float height, float stepH, int ignoreCollider) const {
    if(coopBuildBlocked({x,y,z},radius,height,stepH))return true;
    if(dust2Active())return dust2Blocked(x,z,y,height,stepH);
    if(christmasSnowMap(mapIndex)&&christmasMountainBlocked(x,z,y,radius,stepH))return true;
    if(terrainWalkBlocked(mapIndex,x,z,y,radius,stepH))return true;
    int ids[GATHER_CAP];
    int n = gatherItems(colGrid, x - radius, x + radius, z - radius, z + radius, ids, GATHER_CAP);
    const int nb = colGrid.nBoxes;
    for (int k = 0; k < n; k++) {
        int id = ids[k];
        if(id==ignoreCollider)continue;
        float mnx, mxx, mnz, mxz, top, bottom, sh = stepH;
        if (id < nb) {
            const AABB& b = colliders[id];
            if (b.flags) { if (b.flags & CF_NO_PLAYER) continue; if ((b.flags & CF_DEBRIS) && b.mx.y - b.mn.y <= DEBRIS_MAX_H) sh = std::max(stepH, DEBRIS_STEP); }
            mnx = b.mn.x; mxx = b.mx.x; mnz = b.mn.z; mxz = b.mx.z; top = b.mx.y; bottom = b.mn.y;
        } else {
            const Ramp& r = ramps[id - nb];
            AABB b = r.bounds();
            mnx = b.mn.x; mxx = b.mx.x; mnz = b.mn.z; mxz = b.mx.z; bottom = r.pos.y;
            float hHi, hLo;
            if (!rampSurface(r, x, z, radius, hHi, hLo)) continue;
            top = hHi;
        }
        if (top <= y + sh || bottom >= y + height) continue;
        float dx = x - clampf(x, mnx, mxx), dz = z - clampf(z, mnz, mxz);
        if (dx * dx + dz * dz < radius * radius) return true;
    }
    return false;
}

// ===========================================================================
// Mantle / vault (C2)
// ===========================================================================
// Looks ahead of a player standing at `pos` facing `yaw` for a ledge between STEP_HEIGHT and MANTLE_MAX_H above the feet that plain walking
// cannot climb. Returns the landing point (feet) and the ledge height. Prefers standing on top; thin cover (a low wall, a car body seen edge-on)
// that is too narrow to stand on is vaulted to the far side instead.
bool Game::findMantle(const Vec3& pos, float yaw, Vec3& to, float& top) const {
    const float PR = 0.36f, HULL = 1.8f;
    const WaterPlane* water=trav.waterAt(pos);
    // A swimmer keeps the old reach; so do Riot / Knockout / infected / legacy movement.
    const float maxH = modernMotion() && !water ? MANTLE_HIGH_H : MANTLE_MAX_H;
    Vec3 fwd(-std::sin(yaw), 0.0f, -std::cos(yaw));
    // the ledge directly in front of the body
    float ax = pos.x + fwd.x * (PR + 0.12f), az = pos.z + fwd.z * (PR + 0.12f);
    float ledge = groundHeightAt(ax, az, 0.1f, pos.y, maxH);
    float rise = ledge - pos.y;
    if (rise <= STEP_HEIGHT + 0.02f || rise > maxH + 0.001f) return false;
    // a jump never lifts the reach: the ledge may be at most MANTLE_MAX_H above the surface the player is standing on / jumped from
    float base = groundHeightAt(pos.x, pos.z, PR, pos.y, 0.02f);
    // A swimmer is supported by buoyancy, not the bottom of the pool. Retain
    // the normal reach and all ceiling/landing checks when climbing its rim.
    if(water&&water->surfaceY-water->floorY>=Traversal::SWIM_DEPTH+.3f&&
       water->surfaceY-pos.y<=1.55f)base=std::max(base,pos.y);
    if (ledge - base > maxH + 0.001f) return false;
    // something that tall must really be in the way, and the ledge must be hand-reachable: nothing above it at hull height right at the lip
    float c = ceilingHeightAt(ax, az, 0.1f, ledge);
    if (c - ledge < HULL - 0.02f) return false;
    // the body rises to the ledge height over its own spot first: a low ceiling / shelf above the player stops the climb (no mantling through ceilings)
    float c0 = ceilingHeightAt(pos.x, pos.z, PR, pos.y + 0.05f);
    if (c0 - ledge < HULL - 0.02f) return false;
    // Compiled BSP hulls include the floor's Minkowski expansion. Starting
    // below the detected rim begins inside that floor and reports a false
    // immediate ceiling. Probe just above its support, then still require a
    // complete standing hull at the landing; the source geometry stays intact.
    const float lipFeet=dust2Active()?ledge+.003f:ledge-.02f;
    float cm = ceilingHeightAt(pos.x + fwd.x * (PR + 0.30f), pos.z + fwd.z * (PR + 0.30f), PR, lipFeet);   // ... and over the lip while it pulls itself over
    if (cm - ledge < HULL - 0.02f) return false;
    // landing on top: a full body circle must fit on the same ledge height
    for (float d = PR + 0.30f; d <= PR + 0.62f; d += 0.16f) {
        float lx = pos.x + fwd.x * d, lz = pos.z + fwd.z * d;
        float g = groundHeightAt(lx, lz, PR, pos.y, maxH);
        if (std::fabs(g - ledge) > 0.05f) continue;
        if (std::fabs(groundHeightAt(lx, lz, 0.05f, pos.y, maxH) - ledge) > 0.05f) continue;   // the body centre must really be over the ledge (thin cover is vaulted instead)
        if (std::fabs(groundHeightAt(lx + fwd.x * 0.3f, lz + fwd.z * 0.3f, 0.05f, pos.y, maxH) - ledge) > 0.05f) continue;   // and keep going 0.3 m further: a ledge too narrow to stand on is vaulted
        if (!hasHeadroom(lx, lz, PR, g, HULL, 0.05f)) continue;
        if (circleBlocked(lx, lz, g, PR, HULL, STEP_HEIGHT)) continue;
        to = Vec3(lx, g, lz); top = ledge;
        return true;
    }
    // vault: land on the walkable ground behind it (about 1.3 m past the lip). Low cover only: a tall thin wall stays a wall.
    if (ledge - pos.y > MANTLE_MAX_H + 0.001f) return false;
    for (float d = PR + 0.9f; d <= PR + 1.5f; d += 0.2f) {
        float lx = pos.x + fwd.x * d, lz = pos.z + fwd.z * d;
        float g = groundHeightAt(lx, lz, PR, pos.y, STEP_HEIGHT);
        if (g > pos.y + STEP_HEIGHT || g < pos.y - STEP_HEIGHT) continue;
        if (!hasHeadroom(lx, lz, PR, g, HULL, 0.05f)) continue;
        if (circleBlocked(lx, lz, g, PR, HULL, STEP_HEIGHT)) continue;
        to = Vec3(lx, g, lz); top = ledge;
        return true;
    }
    return false;
}
