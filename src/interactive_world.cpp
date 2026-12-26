#include "game.h"
#include "interactive_world.h"
#include <cmath>
#include <algorithm>
#include <sstream>

// ===========================================================================
// Registry (rebuilt per map by buildManifest; see mapdef.cpp GK_WINDOW/DOOR)
// ===========================================================================
static std::vector<IwPane> g_panes;
static std::vector<IwDoor> g_doors;
std::vector<IwPane>& iwPanes() { return g_panes; }
std::vector<IwDoor>& iwDoors() { return g_doors; }
void iwReset() { g_panes.clear(); g_doors.clear(); }

static Vec3 dirFromYaw(float yawDeg) {
    float r = yawDeg * 3.14159265f / 180.0f;
    return Vec3(std::cos(r), 0, std::sin(r));
}
int iwAddWindow(const Vec3& base, float yawDeg, float w, float h, const Vec3& tint, int colliderIndex) {
    IwPane p; p.base = base; p.dir = dirFromYaw(yawDeg);
    p.nrm = Vec3(-p.dir.z, 0, p.dir.x);
    p.w = std::max(0.3f, w); p.h = std::max(0.3f, h); p.tint = tint; p.collider = colliderIndex;
    g_panes.push_back(p);
    return (int)g_panes.size() - 1;
}
int iwAddDoor(const Vec3& base, float yawDeg, float w, float h, const Vec3& tint, int mat, int colliderIndex) {
    IwDoor d; d.base = base; d.dir = dirFromYaw(yawDeg);
    d.nrm = Vec3(-d.dir.z, 0, d.dir.x);
    d.w = std::clamp(w, 0.7f, 3.2f); d.h = std::clamp(h, 1.6f, 3.4f);
    d.tint = tint; d.mat = mat; d.collider = colliderIndex;
    g_doors.push_back(d);
    return (int)g_doors.size() - 1;
}
void iwColliderIndices(std::vector<int>& out) {
    for (auto& p : g_panes) if (p.collider >= 0) out.push_back(p.collider);
    for (auto& d : g_doors) if (d.collider >= 0) out.push_back(d.collider);
}
AABB iwPaneBox(const IwPane& p) {
    Vec3 c = p.base + Vec3(0, p.h * 0.5f, 0);
    Vec3 e = Vec3(std::fabs(p.dir.x) * p.w * 0.5f + std::fabs(p.nrm.x) * 0.04f, p.h * 0.5f,
                  std::fabs(p.dir.z) * p.w * 0.5f + std::fabs(p.nrm.z) * 0.04f);
    AABB b; b.mn = c - e; b.mx = c + e; return b;
}
static Vec3 doorHinge(const IwDoor& d) { return d.base - d.dir * (d.w * 0.5f); }
static Vec3 doorLeafDir(const IwDoor& d) {
    float a = d.angle * d.swing;
    return d.dir * std::cos(a) + d.nrm * std::sin(a);
}
AABB iwDoorBox(const IwDoor& d) {
    Vec3 hinge = doorHinge(d);
    Vec3 leaf = doorLeafDir(d);
    Vec3 end = hinge + leaf * d.w;
    float pad = 0.06f;
    AABB b;
    b.mn = Vec3(std::min(hinge.x, end.x) - pad, d.base.y, std::min(hinge.z, end.z) - pad);
    b.mx = Vec3(std::max(hinge.x, end.x) + pad, d.base.y + d.h, std::max(hinge.z, end.z) + pad);
    return b;
}
static bool rayQuad(const Vec3& ro, const Vec3& rd, const Vec3& base, const Vec3& dir, const Vec3& nrm,
                    float w, float h, float maxT, float& tOut, Vec3& hitOut) {
    float denom = dot(rd, nrm);
    if (std::fabs(denom) < 1e-6f) return false;
    Vec3 c = base + Vec3(0, h * 0.5f, 0);
    float t = dot(c - ro, nrm) / denom;
    if (t < 0.02f || t > maxT) return false;
    Vec3 hit = ro + rd * t;
    float u = dot(hit - base, dir);
    float v = hit.y - base.y;
    if (std::fabs(u) > w * 0.5f || v < 0 || v > h) return false;
    tOut = t; hitOut = hit; return true;
}
int iwRayPane(const Vec3& ro, const Vec3& rd, float maxT, float& tOut, Vec3& hitOut) {
    int best = -1; float bt = maxT;
    for (int i = 0; i < (int)g_panes.size(); i++) {
        if (g_panes[i].broken) continue;
        float t; Vec3 hit;
        if (rayQuad(ro, rd, g_panes[i].base, g_panes[i].dir, g_panes[i].nrm, g_panes[i].w, g_panes[i].h, bt, t, hit)) {
            bt = t; best = i; hitOut = hit;
        }
    }
    if (best >= 0) tOut = bt;
    return best;
}
int iwRayDoor(const Vec3& ro, const Vec3& rd, float maxT, float& tOut) {
    int best = -1; float bt = maxT;
    for (int i = 0; i < (int)g_doors.size(); i++) {
        const IwDoor& d = g_doors[i];
        Vec3 leaf = doorLeafDir(d);
        Vec3 nrm(-leaf.z, 0, leaf.x);
        Vec3 mid = doorHinge(d) + leaf * (d.w * 0.5f);
        float t; Vec3 hit;
        if (rayQuad(ro, rd, Vec3(mid.x, d.base.y, mid.z), leaf, nrm, d.w, d.h, bt, t, hit)) { bt = t; best = i; }
    }
    if (best >= 0) tOut = bt;
    return best;
}
int iwNearestDoor(const Vec3& feet, float maxDist) {
    int best = -1; float bd = maxDist;
    for (int i = 0; i < (int)g_doors.size(); i++) {
        Vec3 c = g_doors[i].base + Vec3(0, 1.0f, 0);
        float d = length(Vec3(feet.x - c.x, 0, feet.z - c.z));
        if (std::fabs(feet.y - g_doors[i].base.y) > 2.2f) continue;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}
bool iwDamagePane(IwPane& p, float dmg, const Vec3& hit) {
    if (p.broken) return false;
    if (p.crack <= 0.0f) {
        float u = dot(hit - p.base, p.dir) / std::max(0.01f, p.w) + 0.5f;
        float v = (hit.y - p.base.y) / std::max(0.01f, p.h);
        p.crackAt = Vec3(std::clamp(u, 0.05f, 0.95f), std::clamp(v, 0.05f, 0.95f), 0);
    }
    p.hp -= dmg;
    p.crack = std::clamp(1.0f - p.hp / 25.0f, 0.15f, 1.0f);
    if (p.hp <= 0.0f) { p.broken = true; p.crack = 1.0f; return true; }
    return false;
}
void iwSetDoor(IwDoor& d, bool open, const Vec3& openerPos) {
    d.open = open;
    if (open) {
        // swing away from whoever opened it, like a real door pushed open
        float side = dot(openerPos - d.base, d.nrm);
        d.swing = side >= 0 ? -1.0f : 1.0f;
        d.target = 1.75f;   // ~100 degrees
    } else d.target = 0.0f;
}
void iwStepDoor(IwDoor& d, float dt) {
    float speed = 2.4f;   // rad/s, eased below
    float diff = d.target - d.angle;
    if (std::fabs(diff) < 0.001f) { d.angle = d.target; return; }
    float step = std::clamp(diff, -speed * dt, speed * dt);
    // ease-out near the ends so it does not slam visually
    float ease = 0.35f + 0.65f * std::min(1.0f, std::fabs(diff) / 0.9f);
    d.angle += step * ease;
    if ((diff > 0 && d.angle > d.target) || (diff < 0 && d.angle < d.target)) d.angle = d.target;
}

// ===========================================================================
// Game integration: update / interact / damage / net / render
// ===========================================================================
static float iwRnd(){ static unsigned seed=0x9e3779b9u; seed^=seed<<13; seed^=seed>>17; seed^=seed<<5; return (seed&0xFFFFFFu)/16777216.0f; }
static const unsigned char IW_PASS_ALL = CF_NO_PLAYER | CF_NO_BULLET | CF_NO_VISION | CF_NO_NAV;

void Game::iwSyncColliderPane(int i) {
    if (i < 0 || i >= (int)g_panes.size()) return;
    IwPane& p = g_panes[i];
    if (p.collider < 0 || p.collider >= (int)colliders.size()) return;
    AABB& b = colliders[p.collider];
    AABB box = iwPaneBox(p); b.mn = box.mn; b.mx = box.mx;
    // glass: blocks walker + bullets, see-through for AI vision, nav ignores it
    b.flags = p.broken ? IW_PASS_ALL : (unsigned char)(CF_NO_VISION | CF_NO_BULLET | CF_NO_NAV); // shoot-through glass: iw ray cracks/breaks it, bullet continues
    b.mat = MAT_WHITE;
}
void Game::iwSyncColliderDoor(int i) {
    if (i < 0 || i >= (int)g_doors.size()) return;
    IwDoor& d = g_doors[i];
    if (d.collider < 0 || d.collider >= (int)colliders.size()) return;
    AABB& b = colliders[d.collider];
    AABB box = iwDoorBox(d); b.mn = box.mn; b.mx = box.mx;
    b.flags = CF_NO_NAV;   // bots route through doorways and open doors on approach
    b.mat = d.mat;
}
void Game::iwBreakPaneFx(int i, const Vec3& hit, const Vec3& dir) {
    if (i < 0 || i >= (int)g_panes.size()) return;
    IwPane& p = g_panes[i];
    Vec3 c = p.base + Vec3(0, p.h * 0.5f, 0);
    audio.playAt(SND_GLASS_BREAK, c, cameraPos(), cameraRight(), 1.0f, 0.95f + iwRnd() * 0.15f);
    int shards = gfxQuality <= 0 ? 14 : 30;
    for (int s = 0; s < shards; s++) {
        Particle pt;
        float u = (iwRnd() - 0.5f) * p.w, v = iwRnd() * p.h;
        pt.pos = p.base + p.dir * u + Vec3(0, v, 0);
        pt.vel = dir * (1.5f + iwRnd() * 3.0f) + p.nrm * (iwRnd() - 0.5f) * 1.5f +
                 Vec3((iwRnd() - 0.5f) * 1.6f, iwRnd() * 1.2f, (iwRnd() - 0.5f) * 1.6f);
        pt.color = Vec3(0.75f, 0.88f, 0.95f);
        pt.life = pt.maxLife = 0.7f + iwRnd() * 0.7f;
        pt.size0 = 0.03f + iwRnd() * 0.05f; pt.size1 = pt.size0 * 0.6f;
        pt.alpha = 0.85f; pt.gravity = 9.0f; pt.additive = 0; pt.bounce = 1;
        fx.ps.push_back(pt);
    }
    (void)hit;
}
void Game::iwApplyPaneBroken(int i, const Vec3& hit, const Vec3& dir, bool fxOn) {
    if (i < 0 || i >= (int)g_panes.size() || g_panes[i].broken) return;
    g_panes[i].broken = true; g_panes[i].hp = 0; g_panes[i].crack = 1.0f;
    iwSyncColliderPane(i);
    if (fxOn) iwBreakPaneFx(i, hit, dir);
}
void Game::iwApplyDoor(int i, bool open, const Vec3& openerPos, bool sound) {
    if (i < 0 || i >= (int)g_doors.size()) return;
    IwDoor& d = g_doors[i];
    if (d.open == open && std::fabs(d.target - (open ? 1.75f : 0.0f)) < 0.01f) return;
    iwSetDoor(d, open, openerPos);
    if (sound) audio.playAt(open ? SND_DOOR_OPEN : SND_DOOR_CLOSE, d.base + Vec3(0, 1.1f, 0),
                            cameraPos(), cameraRight(), 0.9f, 0.95f + iwRnd() * 0.1f);
}
// Local player shot/melee/explosion hit a pane. Host/offline applies + broadcasts;
// client predicts the crack and asks the host (MI WD), host answer comes back as EV.
void Game::iwHitPane(int i, float dmg, const Vec3& hit, const Vec3& dir) {
    if (i < 0 || i >= (int)g_panes.size() || g_panes[i].broken) return;
    if (net.active() && !net.isHost()) {
        // local crack feedback only; host decides the break
        IwPane& p = g_panes[i];
        if (p.crack <= 0.0f) iwDamagePane(p, 1.0f, hit);
        net.sendModeInput("MI WD G " + std::to_string(i) + " " + std::to_string((int)std::lround(dmg)));
        return;
    }
    bool broke = iwDamagePane(g_panes[i], dmg, hit);
    if (broke) {
        iwSyncColliderPane(i);
        iwBreakPaneFx(i, hit, dir);
        if (net.active() && net.isHost()) { NetEvent e; e.type = NETEV_GLASS; e.a = i; e.b = 1; net.sendEvent(e); }
    } else {
        audio.playAt(SND_GLASS_CRACK, hit, cameraPos(), cameraRight(), 0.8f, 1.0f);
    }
}
void Game::iwToggleDoorLocal(int i) {
    if (i < 0 || i >= (int)g_doors.size()) return;
    bool want = !g_doors[i].open;
    if (net.active() && !net.isHost()) {
        net.sendModeInput("MI WD D " + std::to_string(i) + " " + (want ? "1" : "0"));
        return;
    }
    iwApplyDoor(i, want, player.pos, true);
    if (net.active() && net.isHost()) { NetEvent e; e.type = NETEV_DOOR; e.a = i; e.b = want ? 1 : 0; net.sendEvent(e); }
}
// Host: validate client requests (distance to the requesting peer), apply, broadcast.
// Client: apply host EV state. Called from netHandleEvents.
void Game::iwNetPump() {
    if (!net.active()) return;
    if (net.isHost()) {
        for (auto it = net.evModeIn.begin(); it != net.evModeIn.end();) {
            if (it->line.rfind("MI WD ", 0) != 0) { ++it; continue; }
            std::istringstream in(it->line);
            std::string mi, wd, kind; int idx = -1, val = 0;
            if (in >> mi >> wd >> kind >> idx >> val) {
                const NetPlayer* peer = net.findById(it->player);
                Vec3 pp = peer ? Vec3(peer->x, peer->y, peer->z) : player.pos;
                if (kind == "G" && idx >= 0 && idx < (int)g_panes.size() && !g_panes[idx].broken) {
                    Vec3 c = g_panes[idx].base + Vec3(0, g_panes[idx].h * 0.5f, 0);
                    if (length(c - pp) < 90.0f) {   // shots can be long; sanity cap only
                        float dmg = std::clamp((float)val, 1.0f, 200.0f);
                        if (iwDamagePane(g_panes[idx], dmg, c)) {
                            iwSyncColliderPane(idx);
                            iwBreakPaneFx(idx, c, normalize(c - pp));
                            NetEvent e; e.type = NETEV_GLASS; e.a = idx; e.b = 1; net.sendEvent(e);
                        }
                    }
                } else if (kind == "D" && idx >= 0 && idx < (int)g_doors.size()) {
                    if (length(g_doors[idx].base - pp) < 4.0f) {
                        iwApplyDoor(idx, val != 0, pp, true);
                        NetEvent e; e.type = NETEV_DOOR; e.a = idx; e.b = val ? 1 : 0; net.sendEvent(e);
                    }
                }
            }
            it = net.evModeIn.erase(it);
        }
        // late-join / drift repair: rebroadcast changed state every 10 s
        static float resyncT = 0;
        resyncT -= frameTime;
        if (resyncT <= 0) {
            resyncT = 10.0f;
            for (int i = 0; i < (int)g_panes.size(); i++) if (g_panes[i].broken) {
                NetEvent e; e.type = NETEV_GLASS; e.a = i; e.b = 1; net.sendEvent(e);
            }
            for (int i = 0; i < (int)g_doors.size(); i++) if (g_doors[i].open) {
                NetEvent e; e.type = NETEV_DOOR; e.a = i; e.b = 1; net.sendEvent(e);
            }
        }
    } else {
        for (auto& ev : net.evReliable) {
            if (ev.type == NETEV_GLASS && ev.a >= 0 && ev.a < (int)g_panes.size() && !g_panes[ev.a].broken) {
                Vec3 c = g_panes[ev.a].base + Vec3(0, g_panes[ev.a].h * 0.5f, 0);
                iwApplyPaneBroken(ev.a, c, g_panes[ev.a].nrm, true);
            } else if (ev.type == NETEV_DOOR && ev.a >= 0 && ev.a < (int)g_doors.size()) {
                iwApplyDoor(ev.a, ev.b != 0, player.pos, true);
            }
        }
    }
}
void Game::iwUpdate(float dt) {
    if (g_panes.empty() && g_doors.empty()) return;
    // animate doors + keep colliders on the leaf
    for (int i = 0; i < (int)g_doors.size(); i++) {
        IwDoor& d = g_doors[i];
        float before = d.angle;
        iwStepDoor(d, dt);
        if (std::fabs(d.angle - before) > 0.0001f) iwSyncColliderDoor(i);
    }
    if (state != ST_PLAY) return;
    // E opens/closes the nearest door (consumed so mode E-actions don't also fire)
    int nearDoor = iwNearestDoor(player.pos, 2.6f);
    if (nearDoor >= 0 && pressed['E']) {
        pressed['E'] = false;
        iwToggleDoorLocal(nearDoor);
    }
    // bots / enemies push doors open instead of getting stuck on them (host/offline sim)
    if (!net.active() || net.isHost()) {
        for (auto& e : enemies) {
            if (!e.alive) continue;
            int di = iwNearestDoor(e.pos, 1.5f);
            if (di >= 0 && !g_doors[di].open) {
                iwApplyDoor(di, true, e.pos, true);
                if (net.active()) { NetEvent ev; ev.type = NETEV_DOOR; ev.a = di; ev.b = 1; net.sendEvent(ev); }
            }
        }
    }
}
// Explosion: shatter panes in radius, blow doors open.
void Game::iwBlast(const Vec3& pos, float radius) {
    for (int i = 0; i < (int)g_panes.size(); i++) {
        if (g_panes[i].broken) continue;
        Vec3 c = g_panes[i].base + Vec3(0, g_panes[i].h * 0.5f, 0);
        if (length(c - pos) < radius + 1.5f) iwHitPane(i, 500.0f, c, normalize(c - pos));
    }
    for (int i = 0; i < (int)g_doors.size(); i++) {
        if (!g_doors[i].open && length(g_doors[i].base - pos) < radius) {
            if (net.active() && !net.isHost()) continue;
            iwApplyDoor(i, true, pos, true);
            if (net.active() && net.isHost()) { NetEvent e; e.type = NETEV_DOOR; e.a = i; e.b = 1; net.sendEvent(e); }
        }
    }
}
const char* Game::iwPrompt() const {
    if (state != ST_PLAY) return nullptr;
    int di = iwNearestDoor(player.pos, 2.6f);
    if (di < 0) return nullptr;
    return g_doors[di].open ? "E  CLOSE DOOR" : "E  OPEN DOOR";
}

// ===========================================================================
// Render: one dynamic mesh, own shader. Glass = transparent fresnel panes with
// mullions + crack web; broken panes keep jagged rim shards. Doors = paneled
// leaf with handle, kick plate and a small glass lite (also transparent).
// Drawn in the transparent pass (after opaque + sky), depth-test on, no depth write.
// ===========================================================================
namespace {
struct IwVert { float x, y, z, nx, ny, nz, u, v, kind, crack, cu, cv; };
Shader g_iwShader; GLuint g_iwVao = 0, g_iwVbo = 0; bool g_iwInit = false;
const char* IW_VS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec3 aNrm;
layout(location=2) in vec2 aUV; layout(location=3) in vec4 aData;
uniform mat4 uVP;
out vec3 vWorld; out vec3 vNrm; out vec2 vUV; out vec4 vData;
void main(){ vWorld=aPos; vNrm=aNrm; vUV=aUV; vData=aData;
  gl_Position=uVP*vec4(aPos,1.0); })";
const char* IW_FS = R"(#version 330 core
in vec3 vWorld; in vec3 vNrm; in vec2 vUV; in vec4 vData;
uniform vec3 uViewPos; uniform vec3 uSunDir; uniform vec3 uSunColor;
uniform vec3 uAmbient; uniform vec3 uFogColor; uniform float uFogDensity; uniform float uTime;
out vec4 frag;
float hash(vec2 p){ return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453); }
void main(){
  vec3 V=normalize(uViewPos-vWorld);
  vec3 N=normalize(vNrm); if(dot(N,V)<0.0) N=-N;
  float dist=length(uViewPos-vWorld);
  float fog=1.0-exp(-uFogDensity*uFogDensity*dist*dist);
  float kind=vData.x;
  vec3 col; float alpha;
  if(kind<0.5){ // glass pane
    float fres=pow(1.0-max(dot(N,V),0.0),3.0);
    vec3 R=reflect(-V,N);
    float skyRef=clamp(R.y*0.5+0.5,0.0,1.0);
    vec3 refl=mix(vec3(0.10,0.14,0.18),vec3(0.55,0.68,0.80),skyRef);
    float sunGlint=pow(max(dot(R,uSunDir),0.0),180.0)*2.2;
    // faint dirt streaks + edge darkening so the pane reads as real glass
    float streak=0.92+0.08*sin(vUV.x*90.0+hash(floor(vUV*vec2(24.0,3.0)))*6.0);
    vec2 e=min(vUV,1.0-vUV); float edge=smoothstep(0.0,0.045,min(e.x,e.y));
    col=refl*streak+uSunColor*sunGlint+uAmbient*0.12;
    alpha=mix(0.34,0.10,edge)+fres*0.55+sunGlint*0.4;
    // crack web from the impact point
    float crack=vData.y;
    if(crack>0.01){
      vec2 d=vUV-vData.zw; d.x*=1.4;
      float r=length(d); float ang=atan(d.y,d.x);
      float spokes=smoothstep(0.035,0.0,abs(sin(ang*7.0+hash(vec2(floor(ang*2.2),1.0))*2.0))*r);
      float rings=smoothstep(0.012,0.0,abs(fract(r*9.0)-0.5)*0.11);
      float web=max(spokes,rings*0.7)*smoothstep(crack*0.55,0.02,r);
      col=mix(col,vec3(0.9,0.95,1.0),web*0.85);
      alpha=max(alpha,web*0.9);
    }
  } else if(kind<1.5){ // door leaf: paneled, wood/metal grain from uv
    float grain=0.9+0.1*sin(vUV.x*140.0+sin(vUV.y*22.0)*2.0);
    vec2 p=vUV;
    float panel=1.0;
    // two recessed panels
    vec2 q1=abs(p-vec2(0.5,0.72))-vec2(0.30,0.17);
    vec2 q2=abs(p-vec2(0.5,0.30))-vec2(0.30,0.20);
    float d1=max(q1.x,q1.y), d2=max(q2.x,q2.y);
    panel*=0.82+0.18*smoothstep(-0.02,0.03,min(d1,d2));
    panel*=0.75+0.25*smoothstep(0.0,0.03,abs(min(d1,d2)));
    float kick=smoothstep(0.16,0.14,p.y)*0.35;      // scuffed kick plate
    float grime=0.7+0.3*smoothstep(0.0,0.25,p.y);   // dirt at the base
    vec3 base=vec3(0.42,0.34,0.26);
    float ndl=max(dot(N,uSunDir),0.0);
    col=base*grain*panel*grime*(uAmbient*1.6+uSunColor*ndl)+vec3(kick*0.12);
    alpha=1.0;
  } else { // dark metal: mullions, handle, hinges, frame trim
    float ndl=max(dot(N,uSunDir),0.0);
    col=vec3(0.16,0.17,0.19)*(uAmbient*1.8+uSunColor*ndl)
        +uSunColor*pow(max(dot(reflect(-V,N),uSunDir),0.0),60.0)*0.6;
    alpha=1.0;
  }
  col=mix(col,uFogColor,clamp(fog,0.0,0.92));
  frag=vec4(col,clamp(alpha,0.0,1.0));
})";
void iwQuad(std::vector<IwVert>& vs, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
            const Vec3& n, float kind, float crack, float cu, float cv) {
    // a=bottom-left b=bottom-right c=top-right d=top-left (uv 0..1)
    IwVert v[4] = {
        {a.x,a.y,a.z,n.x,n.y,n.z,0,0,kind,crack,cu,cv},
        {b.x,b.y,b.z,n.x,n.y,n.z,1,0,kind,crack,cu,cv},
        {c.x,c.y,c.z,n.x,n.y,n.z,1,1,kind,crack,cu,cv},
        {d.x,d.y,d.z,n.x,n.y,n.z,0,1,kind,crack,cu,cv}};
    vs.push_back(v[0]); vs.push_back(v[1]); vs.push_back(v[2]);
    vs.push_back(v[0]); vs.push_back(v[2]); vs.push_back(v[3]);
}
void iwBox(std::vector<IwVert>& vs, const Vec3& c, const Vec3& dir, const Vec3& nrm,
           float w, float h, float t, float kind) {
    Vec3 up(0,1,0);
    Vec3 f = c + nrm * (t*0.5f), bk = c - nrm * (t*0.5f);
    auto P = [&](const Vec3& o,float du,float dv){ return o + dir*du + up*dv; };
    iwQuad(vs,P(f,-w/2,-h/2),P(f,w/2,-h/2),P(f,w/2,h/2),P(f,-w/2,h/2),nrm,kind,0,0,0);
    iwQuad(vs,P(bk,w/2,-h/2),P(bk,-w/2,-h/2),P(bk,-w/2,h/2),P(bk,w/2,h/2),nrm*-1.0f,kind,0,0,0);
    iwQuad(vs,P(bk,-w/2,-h/2),P(f,-w/2,-h/2),P(f,-w/2,h/2),P(bk,-w/2,h/2),dir*-1.0f,kind,0,0,0);
    iwQuad(vs,P(f,w/2,-h/2),P(bk,w/2,-h/2),P(bk,w/2,h/2),P(f,w/2,h/2),dir,kind,0,0,0);
    iwQuad(vs,P(bk,-w/2,h/2),P(f,-w/2,h/2),P(f,w/2,h/2),P(bk,w/2,h/2),up,kind,0,0,0);
    iwQuad(vs,P(f,-w/2,-h/2),P(bk,-w/2,-h/2),P(bk,w/2,-h/2),P(f,w/2,-h/2),up*-1.0f,kind,0,0,0);
}
} // namespace

void Game::iwDraw(const Mat4& vp, const Vec3& camPos) {
    if (g_panes.empty() && g_doors.empty()) return;
    if (!g_iwInit) {
        std::string err;
        if (!g_iwShader.compile(IW_VS, IW_FS, err)) return;
        glGenVertexArrays(1, &g_iwVao); glGenBuffers(1, &g_iwVbo);
        glBindVertexArray(g_iwVao); glBindBuffer(GL_ARRAY_BUFFER, g_iwVbo);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(IwVert),(void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(IwVert),(void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(IwVert),(void*)24);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3,4,GL_FLOAT,GL_FALSE,sizeof(IwVert),(void*)32);
        glBindVertexArray(0);
        g_iwInit = true;
    }
    std::vector<IwVert> vs;
    vs.reserve((g_panes.size() + g_doors.size()) * 96);
    // far-to-near for correct glass blending
    std::vector<int> order;
    for (int i = 0; i < (int)g_panes.size(); i++) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](int a, int b){
        return length(g_panes[a].base - camPos) > length(g_panes[b].base - camPos); });
    for (int idx : order) {
        const IwPane& p = g_panes[idx];
        if (length(p.base - camPos) > 160.0f) continue;
        Vec3 up(0,1,0);
        if (!p.broken) {
            Vec3 a = p.base - p.dir*(p.w*0.5f), b = p.base + p.dir*(p.w*0.5f);
            iwQuad(vs, a, b, b + up*p.h, a + up*p.h, p.nrm, 0, p.crack, p.crackAt.x, p.crackAt.y);
            // mullions: centre cross bars, real window look
            Vec3 c = p.base + up*(p.h*0.5f);
            iwBox(vs, c, p.dir, p.nrm, 0.05f, p.h, 0.06f, 2);
            iwBox(vs, c, p.dir, p.nrm, p.w, 0.05f, 0.06f, 2);
        } else {
            // jagged rim shards left in the frame
            unsigned seed = (unsigned)(idx * 2654435761u + 97u);
            auto rnd = [&](){ seed = seed*1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
            int teeth = 7;
            for (int s = 0; s < teeth; s++) {
                float u0 = -p.w*0.5f + p.w*s/teeth, u1 = -p.w*0.5f + p.w*(s+1)/teeth;
                float h0 = 0.04f + rnd()*0.16f, h1 = 0.04f + rnd()*0.16f;
                Vec3 a = p.base + p.dir*u0, b = p.base + p.dir*u1;
                iwQuad(vs, a, b, b + up*h1, a + up*h0, p.nrm, 0, 1, 0.5f, 0);
                Vec3 a2 = a + up*p.h, b2 = b + up*p.h;
                iwQuad(vs, a2 - up*h0, b2 - up*h1, b2, a2, p.nrm, 0, 1, 0.5f, 1);
            }
        }
    }
    for (auto& d : g_doors) {
        if (length(d.base - camPos) > 160.0f) continue;
        Vec3 leaf = doorLeafDir(d);
        Vec3 nrm(-leaf.z, 0, leaf.x);
        Vec3 hinge = doorHinge(d);
        Vec3 c = hinge + leaf*(d.w*0.5f) + Vec3(0, d.h*0.5f, 0);
        iwBox(vs, c, leaf, nrm, d.w, d.h, 0.07f, 1);
        // handle near the free edge, both sides
        Vec3 hp = hinge + leaf*(d.w - 0.16f) + Vec3(0, 1.05f, 0);
        iwBox(vs, hp + nrm*0.07f, leaf, nrm, 0.16f, 0.035f, 0.035f, 2);
        iwBox(vs, hp - nrm*0.07f, leaf, nrm, 0.16f, 0.035f, 0.035f, 2);
        iwBox(vs, hp, leaf, nrm, 0.05f, 0.22f, 0.16f, 2);
        // hinges
        for (float hy : {0.35f, d.h - 0.35f})
            iwBox(vs, hinge + Vec3(0, hy, 0), leaf, nrm, 0.07f, 0.16f, 0.1f, 2);
    }
    if (vs.empty()) return;
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    g_iwShader.use();
    g_iwShader.setMat4("uVP", vp);
    g_iwShader.set3f("uViewPos", camPos);
    g_iwShader.set3f("uSunDir", normalize(sunDir));
    g_iwShader.set3f("uSunColor", sunColor);
    g_iwShader.set3f("uAmbient", ambient);
    g_iwShader.set3f("uFogColor", fogColor);
    g_iwShader.set1f("uFogDensity", fogDensity);
    g_iwShader.set1f("uTime", gameTime);
    glBindVertexArray(g_iwVao); glBindBuffer(GL_ARRAY_BUFFER, g_iwVbo);
    glBufferData(GL_ARRAY_BUFFER, vs.size()*sizeof(IwVert), vs.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)vs.size());
    glBindVertexArray(0);
    glDepthMask(GL_TRUE); glEnable(GL_CULL_FACE);
}
