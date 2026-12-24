#include "game.h"
#include "extraction_assets.h"
#include "extraction_sockets.h"
#include "gfx_perf.h"
#include <array>
#include <cstring>
#include <fstream>
#include <map>
#include <limits>

namespace {
constexpr size_t MAX_FILE=64u*1024u*1024u;
struct PackedPose { uint16_t p[3]; int16_t n[3]; };
static_assert(sizeof(PackedPose)==12,"baked animation record layout");
struct Clip {
    std::string name; float duration=1; uint32_t frames=0; bool loop=false;
    Vec3 low,span; std::vector<PackedPose> poses;
};
struct Asset {
    bool attempted=false,valid=false; std::vector<Vec2> uv;
    std::vector<uint32_t> indices,bodyIndices,glowIndices,headIndices; std::vector<Clip> clips;std::vector<float> restHeight,faceBlend,upperBodyBlend;
    int grappleHand=-1;
};
Asset assets[12];
const char* assetNames[]={"horror","thin","crawler","screamer","knightmare","harpy","teleporter","stalker","mind_controller","shape_shifter","swapper","leash"};
struct Reader {
    const std::vector<uint8_t>& data; size_t at=0; bool ok=true;
    bool bytes(void* p,size_t n) { if(!ok||n>data.size()-at){ok=false;return false;} std::memcpy(p,data.data()+at,n);at+=n;return true; }
    template<class T> T get(){T x{};bytes(&x,sizeof(x));return x;}
};
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool parse(const std::vector<uint8_t>& bytes,Asset& result,std::string* error) {
    auto fail=[&](const char* why){if(error)*error=why;return false;};
    if(bytes.size()<20||bytes.size()>MAX_FILE)return fail("file size outside the model budget");
    Reader r{bytes};char magic[8];r.bytes(magic,8);
    if(std::memcmp(magic,"BWMESH01",8))return fail("unsupported model version");
    uint32_t nv=r.get<uint32_t>(),ni=r.get<uint32_t>(),nc=r.get<uint32_t>();
    if(nv<100||nv>16384||ni<300||ni>98304||ni%3||nc<3||nc>12)return fail("invalid topology or clip count");
    Asset a;a.uv.resize(nv);a.indices.resize(ni);
    if(!r.bytes(a.uv.data(),nv*sizeof(Vec2))||!r.bytes(a.indices.data(),ni*sizeof(uint32_t)))return fail("truncated mesh");
    for(auto uv:a.uv)if(!std::isfinite(uv.x)||!std::isfinite(uv.y)||std::fabs(uv.x)>8||std::fabs(uv.y)>8)return fail("invalid texture coordinates");
    for(auto index:a.indices)if(index>=nv)return fail("vertex index outside mesh");
    for(uint32_t i=0;i<nc;i++) {
        Clip c;char name[16]{};r.bytes(name,16);if(!std::memchr(name,0,16))return fail("unterminated clip name");c.name=name;
        c.duration=r.get<float>();c.frames=r.get<uint32_t>();uint32_t loop=r.get<uint32_t>();c.loop=loop!=0;
        c.low=r.get<Vec3>();c.span=r.get<Vec3>();
        if(!r.ok||c.name.empty()||!std::isfinite(c.duration)||c.duration<=0||c.duration>20||c.frames<2||c.frames>240||loop>1||!finite(c.low)||!finite(c.span))return fail("invalid animation header");
        for(auto& existing:a.clips)if(existing.name==c.name)return fail("duplicate animation name");
        if(c.low.x < -8||c.low.y < -.1f||c.low.z < -8||c.span.x<=0||c.span.y<=0||c.span.z<=0||c.span.x>16||c.span.y>8||c.span.z>16||c.low.y+c.span.y>8||c.low.x+c.span.x>8||c.low.z+c.span.z>8)return fail("animation bounds outside creature budget");
        size_t count=size_t(nv)*c.frames;if(count>(bytes.size()-r.at)/sizeof(PackedPose))return fail("truncated animation");
        c.poses.resize(count);r.bytes(c.poses.data(),count*sizeof(PackedPose));
        for(auto& p:c.poses){float n=float(p.n[0])*p.n[0]+float(p.n[1])*p.n[1]+float(p.n[2])*p.n[2];if(n<.5f*32767.f*32767.f||n>1.5f*32767.f*32767.f)return fail("invalid vertex normal");}
        a.clips.push_back(std::move(c));
    }
    if(!r.ok||r.at!=bytes.size())return fail("trailing or truncated model bytes");
    for(const char* required:{"idle","walk","attack","death"}){
        bool found=false;for(auto& c:a.clips)found|=c.name==required;if(!found)return fail("required animation missing");
    }
    for(const auto& c:a.clips)if(c.name=="idle"){
        a.restHeight.resize(nv);for(size_t v=0;v<nv;v++)a.restHeight[v]=c.low.y+c.span.y*c.poses[v].p[1]/65535.f;break;
    }
    a.valid=a.attempted=true;result=std::move(a);return true;
}
int assetIndex(int k){return k==XC_STALKER||k==XC_LURKER?2:k==XC_SIREN||k==XC_HUNTER||k==XC_CHOIR?1:0;}
Asset* load(int k,bool screamForm=false,bool knightmare=false,bool harpy=false,bool teleport=false,bool stalker=false,bool mind=false,bool shifter=false,bool swapper=false,bool leash=false) {
    if(k<0||k>=XC_COUNT)return nullptr;
    int id=leash?11:swapper?10:shifter?9:mind?8:stalker?7:teleport?6:harpy?5:knightmare?4:screamForm?3:assetIndex(k);Asset& a=assets[id];if(a.attempted)return a.valid?&a:nullptr;a.attempted=true;
    std::string path=std::string("assets/extraction/creatures/")+assetNames[id]+".bwm";
    std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f){f.clear();f.open("../"+path,std::ios::binary|std::ios::ate);}
    if(!f){logLine("[creature] Missing authored mesh %s",path.c_str());return nullptr;}
    auto size=f.tellg();if(size<20||size>std::streamoff(MAX_FILE)){logLine("[creature] Invalid model size %s",path.c_str());return nullptr;}
    std::vector<uint8_t> bytes(static_cast<size_t>(size));f.seekg(0);f.read(reinterpret_cast<char*>(bytes.data()),size);
    std::string error;if(!f||!parse(bytes,a,&error)){logLine("[creature] Rejected %s: %s",path.c_str(),error.c_str());return nullptr;}
    if(mind||swapper||leash){
        // The Swapper's and Leash's hands hang lower than the Mind Controller's.
        const float handTop=mind?.82f:.74f;
        const auto& rest=a.clips.front();a.upperBodyBlend.resize(a.uv.size());
        for(size_t i=0;i<a.uv.size();++i){const auto& q=rest.poses[i];
            const float x=std::fabs(rest.low.x+rest.span.x*q.p[0]/65535.f),y=a.restHeight[i];
            a.upperBodyBlend[i]=std::max(smoothstepf(1.02f,1.36f,y),smoothstepf(.18f,.25f,x)*smoothstepf(.66f,handTop,y));
            // Baked chains use their own texture strip and hang below the hands; they must follow the arms.
            if(leash&&a.uv[i].x>.905f)a.upperBodyBlend[i]=1;
        }
    }
    const bool replacementHead=teleport||harpy||knightmare;
    if(replacementHead||mind||shifter)for(size_t i=0;i<a.indices.size();i+=3) {
        const auto uv=a.uv[a.indices[i]];
        auto& target=uv.x>3.5f?a.glowIndices:uv.x>1.5f?a.headIndices:a.bodyIndices;
        target.insert(target.end(),a.indices.begin()+i,a.indices.begin()+i+3);
    }
    if(replacementHead) {
        a.faceBlend.assign(a.uv.size(),1.f);
        const auto& rest=a.clips.front();
        for(size_t i=0;i<a.uv.size();++i)if(a.uv[i].x>1.5f&&a.uv[i].x<3.5f) {
            auto& uv=a.uv[i];uv.x-=2;
            const float z=rest.low.z+rest.span.z*rest.poses[i].p[2]/65535.f;
            const float centre=harpy?-.34f:knightmare?-.05f:-.115f;
            a.faceBlend[i]=(uv.x<.2f||uv.x>.8f)?1.f:smoothstepf(.01f,.075f,centre-z);
        }
    }
    if(knightmare)for(const auto& rest:a.clips)if(rest.name=="idle"){
        // Left wrist in build_bodies.py's authored idle pose. A stable surface
        // vertex follows every baked animation and transition exactly.
        float closest=.10f*.10f;
        for(size_t i=0;i<a.uv.size();++i){const auto& q=rest.poses[i];
            const Vec3 p(rest.low.x+rest.span.x*q.p[0]/65535.f,rest.low.y+rest.span.y*q.p[1]/65535.f,rest.low.z+rest.span.z*q.p[2]/65535.f);
            const float distance=length2(p-Vec3(.25f,.85f,-.10f));
            if(distance<closest){closest=distance;a.grappleHand=int(i);}
        }
        break;
    }
    logLine("[creature] Loaded %s: %d vertices, %d triangles, %d authored clips",assetNames[id],int(a.uv.size()),int(a.indices.size()/3),int(a.clips.size()));return &a;
}
const Clip& clip(const Asset& a,const char* name){for(auto& c:a.clips)if(c.name==name)return c;for(auto& c:a.clips)if(c.name=="attack")return c;return a.clips.front();}
void sample(const Asset& a,const Clip& c,float phase,std::vector<Vertex>& out) {
    phase=c.loop?fractf(phase):clampf(phase,0,1);float f=phase*(c.frames-1);uint32_t i=uint32_t(f),j=std::min(i+1,c.frames-1);float w=f-i;
    out.resize(a.uv.size());size_t count=a.uv.size();
    for(size_t v=0;v<count;v++) {
        auto& p=c.poses[size_t(i)*count+v];auto& q=c.poses[size_t(j)*count+v];
        Vec3 n(lerpf(p.n[0],q.n[0],w),lerpf(p.n[1],q.n[1],w),lerpf(p.n[2],q.n[2],w));
        out[v]={Vec3(c.low.x+c.span.x*lerpf(p.p[0],q.p[0],w)/65535.f,c.low.y+c.span.y*lerpf(p.p[1],q.p[1],w)/65535.f,c.low.z+c.span.z*lerpf(p.p[2],q.p[2],w)/65535.f),normalize(n),a.uv[v],Vec3(a.faceBlend.empty()?1.f:a.faceBlend[v],1,1)};
    }
}
void blend(std::vector<Vertex>& to,const std::vector<Vertex>& from,float w){if(w<=0)return;for(size_t i=0;i<to.size();i++){to[i].pos=lerp(to[i].pos,from[i].pos,w);to[i].normal=normalize(lerp(to[i].normal,from[i].normal,w));}}
template<class Vertices> void proportions(const Enemy& e,Vertices& v,const float* restHeight=nullptr) {
    // Continuous regional deformation of the original anatomical mesh. Heavy
    // torsos, long forelimbs and gaunt ribs keep silhouettes recognisable while
    // preserving the original UV surface, joints and collision-height budget.
    int k=e.creature;
    float chest=k==XC_BRUTE?1.55f:k==XC_WARDEN?1.75f:k==XC_SPITTER?1.23f:k==XC_HARROW?1.16f:k==XC_CHOIR?1.25f:k==XC_SIREN?.88f:k==XC_HUNTER?.91f:1;
    float depth=k==XC_WARDEN?1.30f:k==XC_BRUTE?1.22f:k==XC_SPITTER?1.35f:k==XC_LURKER?.90f:1;
    size_t index=0;
    for(auto& x:v){
        // Region membership belongs to the source anatomy, not its current
        // world height: crouching into a slam must not shrink a heavy chest.
        float regionY=restHeight?restHeight[index]:x.pos.y;index++;
        float upper=smoothstepf(.55f,1.25f,regionY);
        float torso=upper*(1-.85f*smoothstepf(1.42f,1.78f,regionY));
        float width=lerpf(k==XC_LURKER?.83f:1.f,chest,torso);
        float deep=lerpf(1.f,depth,torso);
        x.pos.x*=width;x.pos.z*=deep;
        x.normal=normalize(Vec3(x.normal.x/width,x.normal.y,x.normal.z/deep));
        if(assetIndex(k)==0){
            // The source ghoul carries its skull behind its sternum. Bring the
            // neck forward smoothly into the game's existing head-hit volume.
            float u=clampf((regionY-1.40f)/.38f,0,1);
            x.pos.z-=.18f*u*u*(3-2*u);
            float slope=-.18f*6*u*(1-u)/.38f;
            x.normal=normalize(Vec3(x.normal.x,x.normal.y-slope*x.normal.z,x.normal.z));
        }
        if(e.alive){
            // Small shoulder recoil follows the replicated hit timer and eases
            // through the same presentation channel as ordinary combat poses.
            float lean=(k==XC_HUNTER?.08f:k==XC_HARROW?.045f:k==XC_SIREN?-.025f:0)-clampf(e.animHitS,0,1)*.065f;
            Mat4 recoil=Mat4::rotationX(lean*upper);
            x.pos=Vec3(0,.85f,0)+recoil.transformDir(x.pos-Vec3(0,.85f,0));
            x.normal=recoil.transformDir(x.normal);
            if(k==XC_HARROW)x.pos.x+=torso*.055f;
        }
    }
}
const char* attackClip(const Enemy& e) {
    switch(e.atkKind){
        case 2:return "charge";
        case 3:return "spit";
        case 4:return "scream";
        case 5:return "slam";
        case 6:return "lunge";
        default:return e.creature==XC_BRUTE||e.creature==XC_WARDEN||e.creature==XC_HARROW?"heavy":"attack";
    }
}
float attackPhase(const Enemy& e) {
    if(e.chargeT>0)return .60f;
    if(e.tele>0||e.atkT>0)return .60f*clampf(e.tele,0,1);
    float duration=e.exRecoverMax>0?e.exRecoverMax:(e.atkKind==2||e.atkKind==6?2.8f:e.creature>=XC_WARDEN?2.2f:.65f);
    return .60f+.40f*(1-clampf(e.exRecover/duration,0,1));
}
ExSocketFrame socketFrame(int asset,const char* name,float phase) {
    const ExSocketTrack* track=nullptr;
    for(const auto& candidate:exSocketTracks)if(candidate.asset==asset&&std::strcmp(candidate.clip,name)==0){track=&candidate;break;}
    if(!track)for(const auto& candidate:exSocketTracks)if(candidate.asset==asset&&std::strcmp(candidate.clip,"rest")==0){track=&candidate;break;}
    if(!track)return {};
    float f=clampf(phase,0,1)*(track->count-1);int i=int(f),j=std::min(i+1,track->count-1);float w=f-i;
    return {lerp(track->frames[i].body,track->frames[j].body,w),lerp(track->frames[i].head,track->frames[j].head,w),lerp(track->frames[i].mouth,track->frames[j].mouth,w)};
}
ExSocketFrame deformSocket(const Enemy& e,ExSocketFrame pose) {
    std::array<Vertex,3> points{};points[0].pos=pose.body;points[1].pos=pose.head;points[2].pos=pose.mouth;
    auto rest=socketFrame(assetIndex(e.creature),"rest",0);
    float heights[]={rest.body.y,rest.head.y,rest.mouth.y};
    for(auto& p:points)p.normal={0,1,0};proportions(e,points,heights);
    return {points[0].pos,points[1].pos,points[2].pos};
}
bool evaluate(const Enemy& e,float time,Asset& a,std::vector<Vertex>& out,std::vector<Vertex>& secondary) {
    if(!e.alive){const Clip& c=clip(a,"death");sample(a,c,e.deathTime/c.duration,out);}
    else {
        const Clip& idle=clip(a,"idle");sample(a,idle,(time+e.seed)/idle.duration,out);
        float travel=clampf(e.animReach,0,1);
        bool rushContext=e.chargeT>0||((e.atkKind==2||e.atkKind==6)&&e.exRecover>0);
        const bool remoteBody=e.passive&&(e.flightForm||e.knightmareForm||e.teleportForm||e.stalkerForm||e.mindForm||e.shifterForm||e.swapperForm||e.leashForm);
        if(travel>.001f){const Clip& walk=clip(a,rushContext||e.animSpd>(remoteBody?.82f:3.8f)?"run":"walk");sample(a,walk,e.walkPhase/(2*PI),secondary);blend(out,secondary,travel);}
        float phase=0,attack=0,recoveryAge=0;
        bool rushing=e.chargeT>0;
        bool rushRecovery=false;
        if(rushing){phase=attackPhase(e);attack=1;}
        else if(e.tele>0||e.atkT>0){phase=attackPhase(e);attack=smoothstepf(0,.18f,e.tele);}
        else if(e.exRecover>0&&e.atkKind>0){
            float duration=e.exRecoverMax>0?e.exRecoverMax:(e.atkKind==2||e.atkKind==6?2.8f:e.creature>=XC_WARDEN?2.2f:.65f);
            phase=attackPhase(e);
            attack=smoothstepf(0,.18f,e.exRecover);
            recoveryAge=std::max(0.f,duration-e.exRecover);
            rushRecovery=e.atkKind==2||e.atkKind==6;
        }
        if(attack>.001f){
            sample(a,clip(a,attackClip(e)),phase,secondary);
            if(rushing||rushRecovery){
                // Keep the actual distance-driven leg cycle during a charge;
                // the authored brace/reach owns only shoulders, spine and head.
                for(size_t i=0;i<out.size();i++){
                    float upper=smoothstepf(e.creature==XC_LURKER?.22f:.55f,e.creature==XC_LURKER?.60f:1.1f,out[i].pos.y)*.85f;
                    float w=rushing?lerpf(1,upper,smoothstepf(0,.12f,.85f-e.chargeT)):
                        lerpf(upper,1,smoothstepf(0,.15f,recoveryAge))*attack;
                    out[i].pos=lerp(out[i].pos,secondary[i].pos,w);out[i].normal=normalize(lerp(out[i].normal,secondary[i].normal,w));
                }
            }else blend(out,secondary,attack);
        }
    }
    if(e.alive&&(e.flightForm||e.knightmareForm)&&e.flightPose>.001f) {
        // Reuse the rig-baked reach: shoulders, fingers and hair stay attached.
        // A real claw swing takes precedence over the airborne pose.
        const float action=e.atkKind>0?smoothstepf(0,.18f,std::max(e.tele,e.exRecover)):0.f;
        const float w=clampf(e.flightPose,0,1)*.9f*(1-action);
        sample(a,clip(a,"lunge"),.43f,secondary);blend(out,secondary,w);
    }
    if(e.alive&&e.knightmareForm&&e.windowPose>.001f){sample(a,clip(a,"vault"),.5f,secondary);blend(out,secondary,clampf(e.windowPose,0,1));}
    if(e.stalkerForm&&e.alive){
        if(e.stalkerPhase==IS_WINDUP)sample(a,clip(a,"inhale"),e.stalkerAge/INFECTION_STALKER_WARN,out);
        else if(e.stalkerPhase==IS_POUNCE)sample(a,clip(a,"pounce"),.45f+clampf((e.stalkerAge-INFECTION_STALKER_WARN)/1.15f,0,1)*.20f,out);
        else if(e.stalkerPhase==IS_RECOVERY){sample(a,clip(a,"recover"),e.stalkerAge,secondary);blend(out,secondary,1-smoothstepf(.7f,1,e.stalkerAge));}
        else if(e.stalkerPhase==IS_SURFACE&&e.animReach>.01f){sample(a,clip(a,"ceiling"),e.walkPhase/(2*PI),secondary);blend(out,secondary,e.animReach);}
    }
    if(e.mindForm&&e.alive&&e.mindAge>=0&&e.mindRemaining>0&&e.atkKind==0){
        const Clip& c=clip(a,e.mindAge<.38f?"cast":"channel");
        sample(a,c,e.mindAge<.38f?e.mindAge/.38f:(e.mindAge-.38f)/c.duration,secondary);
        const float fade=smoothstepf(0,.10f,e.mindAge)*smoothstepf(0,.3f,e.mindRemaining);
        for(size_t i=0;i<out.size();++i){const float w=fade*a.upperBodyBlend[i];out[i].pos=lerp(out[i].pos,secondary[i].pos,w);out[i].normal=normalize(lerp(out[i].normal,secondary[i].normal,w));}
    }
    if(e.shifterForm&&e.alive&&e.shifterAge>=0&&e.shifterAge<INFECTION_SHAPE_TRANSITION){
        const float phase=e.shifterAge/INFECTION_SHAPE_TRANSITION;
        sample(a,clip(a,"cast"),phase,secondary);blend(out,secondary,std::sin(phase*PI));
    }
    // Swapper wind-up and Leash throw, then the held chain, over the walking legs. A claw swing wins.
    if((e.swapperForm||e.leashForm)&&e.alive&&e.atkKind==0&&e.castAge>=0&&(e.castHold||e.castAge<1.f)){
        const bool casting=e.castAge<1.f;const Clip& c=clip(a,casting?"cast":"channel");
        sample(a,c,casting?e.castAge:(e.castAge-1.f)/c.duration,secondary);
        const float fade=smoothstepf(0,.10f,e.castAge)*(e.castHold?1.f:smoothstepf(0,.15f,1.f-e.castAge));
        for(size_t i=0;i<out.size();++i){const float w=fade*a.upperBodyBlend[i];out[i].pos=lerp(out[i].pos,secondary[i].pos,w);out[i].normal=normalize(lerp(out[i].normal,secondary[i].normal,w));}
    }
    // These complete characters have their own proportions, skeletons and
    // locomotion. Extraction's legacy torso warp would break their neck joins.
    if(e.flightForm||e.knightmareForm||e.teleportForm||e.stalkerForm||e.mindForm||e.shifterForm||e.swapperForm||e.leashForm) {
        if(e.alive&&e.animHitS>.001f)for(auto& v:out){
            const float w=smoothstepf(.35f,1.45f,v.pos.y);
            v.pos.z+=.045f*w*clampf(e.animHitS,0,1);
        }
    }else proportions(e,out,e.alive?a.restHeight.data():nullptr);
    return true;
}
struct TextureSet {GLuint color=0,normal=0,rough=0;bool attempted=false;};
TextureSet textures[16];
GLuint texture(const std::string& name,bool srgb) {
    std::vector<unsigned char> pixels;int w=0,h=0;std::string path="assets/extraction/creatures/textures/"+name+".png";
    if(!loadImagePixels(path.c_str(),pixels,w,h)&&!loadImagePixels(("../"+path).c_str(),pixels,w,h))return 0;
    return createTextureEx(w,h,pixels.data(),4,srgb);
}
TextureSet& material(int k,bool knightmare=false) {
    int n=knightmare?4:assetIndex(k)!=0?3:k==XC_SPITTER?2:k==XC_WARDEN?1:0;auto& t=textures[n];
    if(!t.attempted){t.attempted=true;std::string stem=n==4?"knightmare":n==3?"thin":n==2?"horror_olive":n==1?"horror_pale":"horror_red";t.color=texture(stem+"_albedo",true);if(n<3){t.normal=texture(stem+"_normal",false);t.rough=texture(stem+"_rough",false);}if(!t.color)logLine("[creature] Missing material %s",stem.c_str());}return t;
}
TextureSet& characterMaterial(const Enemy& e) {
    if(!e.flightForm&&!e.knightmareForm&&!e.teleportForm&&!e.stalkerForm&&!e.mindForm&&!e.shifterForm&&!e.swapperForm&&!e.leashForm)return material(e.creature);
    int index=e.leashForm?15:e.swapperForm?14:e.shifterForm?13:e.mindForm?12:e.stalkerForm?11:e.flightForm?8:e.knightmareForm?9:10;auto& t=textures[index];
    if(!t.attempted){t.attempted=true;t.color=texture(e.leashForm?"leash_body":e.swapperForm?"swapper_body":e.shifterForm?"shape_shifter_body":e.mindForm?"mind_controller_body":e.stalkerForm?"stalker_body":e.flightForm?"harpy_body":e.knightmareForm?"knightmare_body":"teleporter_body",true);}
    return t;
}
struct Instance {Mesh mesh,glow,head;std::vector<Vertex> vertices,glowVertices,secondary,deathStart,cancelStart;float time=-1e30f,lastSeen=-1e30f,cancelTime=-1e30f;int kind=-1,lastAttack=0;bool dead=false;};
std::map<uint64_t,Instance> instances;
uint64_t key(const Enemy& e){uint32_t seed=0;std::memcpy(&seed,&e.seed,4);return (uint64_t(uint32_t(e.netId))<<32)|(seed^uint32_t(e.creature*0x45d9f3b)^(e.screamForm?0x70000000u:0)^(e.flightForm?0x08000000u:0)^(e.teleportForm?0x04000000u:0)^(e.knightmareForm?0x02000000u:0)^(e.stalkerForm?0x01000000u:0)^(e.mindForm?0x00800000u:0)^(e.shifterForm?0x00400000u:0)^(e.swapperForm?0x00200000u:0)^(e.leashForm?0x00100000u:0));}
}

void extractionPrepareInfectionAssets(){
    load(XC_CHOIR,false,false,false,false,false,false,false,true);Enemy swapper;swapper.swapperForm=true;characterMaterial(swapper);
    load(XC_CHOIR,false,false,false,false,false,false,false,false,true);Enemy leash;leash.leashForm=true;characterMaterial(leash);
    load(XC_CHOIR,false,false,false,false,false,false,true);Enemy shifter;shifter.shifterForm=true;characterMaterial(shifter);
    for(int kind:{XC_SPITTER,XC_BRUTE,XC_SIREN}){load(kind);material(kind);}
    load(XC_SIREN,true);load(XC_HUNTER,false,true);load(XC_HUNTER,false,false,true);load(XC_CHOIR,false,false,false,true);
    load(XC_CHOIR,false,false,false,false,false,true);Enemy mind;mind.mindForm=true;characterMaterial(mind);
    load(XC_HUNTER,false,false,false,false,true);Enemy stalker;stalker.stalkerForm=true;characterMaterial(stalker);
    for(int form=0;form<3;++form){
        Enemy actor;actor.flightForm=form==0;actor.knightmareForm=form==1;actor.teleportForm=form==2;
        characterMaterial(actor);
        auto& face=textures[form==0?6:form==1?7:5];
        if(!face.attempted){face.attempted=true;face.color=texture(form==0?"harpy_face":form==1?"knightmare_face":"teleporter_face",true);}
    }
}

bool extractionValidateAssetBytes(const std::vector<uint8_t>& bytes,std::string* error){Asset a;return parse(bytes,a,error);}
bool extractionGrappleHand(const Enemy& e,float time,Vec3& hand){
    if(!e.knightmareForm||!e.alive)return false;
    const auto* a=load(e.creature,false,true);const auto it=instances.find(key(e));
    if(!a||a->grappleHand<0||it==instances.end()||it->second.time!=time||size_t(a->grappleHand)>=it->second.vertices.size())return false;
    hand=(Mat4::translation(e.pos)*Mat4::rotationY(e.yaw)*Mat4::scaling(Vec3(e.scale))).transformPoint(it->second.vertices[a->grappleHand].pos);
    return true;
}
bool extractionSampleImported(const Enemy& e,float time,std::vector<Vertex>& vertices,std::vector<uint32_t>* indices){Asset* a=load(e.creature,e.screamForm,e.knightmareForm,e.flightForm,e.teleportForm,e.stalkerForm,e.mindForm,e.shifterForm,e.swapperForm,e.leashForm);if(!a)return false;if(indices)*indices=a->indices;thread_local std::vector<Vertex> secondary;return evaluate(e,time,*a,vertices,secondary);}
bool zombieImportedView(const Enemy& e,Enemy& view){
    if(!e.zombie||e.creature>=0||e.operatorId>=0||e.pvpBotId||e.zVariant||(e.zKind!=ZK_SHAMBLER&&e.zKind!=ZK_RUNNER))return false;
    view=e;view.creature=XC_HUNTER; // the Infection Runner: the plainest walking corpse
    view.animReach=e.alive?smoothstepf(.08f,2.5f,std::max(0.f,e.animSpd)):0;
    view.walkPhase=e.animPhase; // distance-driven stride, so feet do not skate
    view.animHitS=e.alive?clampf(e.hitFlash/.18f,0,1):0;
    // A melee strike only exists as swingT (0.3 s): play it as the swipe's follow-through.
    view.tele=view.atkT=view.chargeT=0;view.atkKind=0;view.exRecover=view.exRecoverMax=0;
    if(e.alive&&e.swingT>0){view.atkKind=1;view.exRecover=std::min(e.swingT,.3f);view.exRecoverMax=.3f;}
    return true;
}
bool zombieImportedZones(const Enemy& e,float time,Vec3 (&anchors)[ZA_COUNT]){
    Enemy view;if(!zombieImportedView(e,view))return false;
    // Vertices belonging to each joint, chosen once from the first idle frame.
    static std::vector<int> groups[ZA_COUNT];
    thread_local std::vector<Vertex> pose;
    if(groups[ZA_HEAD].empty()){
        Enemy rest;rest.creature=XC_HUNTER;
        if(!extractionSampleImported(rest,-rest.seed,pose))return false;
        for(int i=0;i<int(pose.size());i++){
            const Vec3 p=pose[i].pos;const float x=std::fabs(p.x);const int side=p.x>0?0:ZA_SHOULDER_L-ZA_SHOULDER_R;
            auto add=[&](int g){groups[g].push_back(i);};
            if(p.y>1.72f&&x<.3f)add(ZA_HEAD);
            if(p.y>1.15f&&p.y<1.45f&&x<.2f)add(ZA_CHEST);
            if(p.y>.85f&&p.y<1.1f&&x<.2f)add(ZA_BELLY);
            if(x>.22f&&x<.34f&&p.y>1.3f&&p.y<1.6f)add(ZA_SHOULDER_R+side);
            if(x>.32f&&p.y>1.05f&&p.y<1.2f)add(ZA_ELBOW_R+side);
            if(x>.32f&&p.y>.6f&&p.y<.9f)add(ZA_HAND_R+side);
            if(x<.3f&&p.y>.75f&&p.y<.9f)add(ZA_HIP_R+side);
            if(x<.32f&&p.y>.45f&&p.y<.6f)add(ZA_KNEE_R+side);
            if(p.y<.15f)add(ZA_FOOT_R+side);
        }
    }
    if(!extractionSampleImported(view,time,pose))return false;
    for(int g=0;g<ZA_COUNT;g++){
        if(groups[g].empty())return false;
        Vec3 sum(0,0,0);for(int i:groups[g])sum+=pose[i].pos;
        anchors[g]=sum/float(groups[g].size());
    }
    return true;
}
Vec3 extractionAttackMouth(const Enemy& e){
    auto pose=deformSocket(e,socketFrame(assetIndex(e.creature),"spit",.60f));
    return (Mat4::translation(e.pos)*Mat4::rotationY(e.yaw)*Mat4::scaling(Vec3(e.scale))).transformPoint(pose.mouth);
}
bool extractionAttackHitCenters(const Enemy& e,Vec3& body,Vec3& head) {
    if(!e.alive||e.creature<0||e.creature>=XC_COUNT||e.atkKind<=0||(e.tele<=0&&e.atkT<=0&&e.chargeT<=0&&e.exRecover<=0))return false;
    int asset=assetIndex(e.creature);
    auto rest=deformSocket(e,socketFrame(asset,"rest",0));
    auto current=deformSocket(e,socketFrame(asset,attackClip(e),attackPhase(e)));
    float weight=e.chargeT>0?lerpf(1,.85f,smoothstepf(0,.12f,.85f-e.chargeT)):
        e.tele>0||e.atkT>0?smoothstepf(0,.18f,e.tele):smoothstepf(0,.18f,e.exRecover);
    if(e.chargeT<=0&&(e.atkKind==2||e.atkKind==6)&&e.exRecover>0&&e.tele<=0){
        float duration=e.exRecoverMax>0?e.exRecoverMax:2.8f;
        weight*=lerpf(.85f,1,smoothstepf(0,.15f,duration-e.exRecover));
    }
    bool low=e.creature==XC_STALKER||e.creature==XC_LURKER;
    body=(low?Vec3(0,.65f,.04f):Vec3(0,1.12f,.12f))+(current.body-rest.body)*weight;
    head=(low?Vec3(0,.79f,-.57f):Vec3(0,1.72f,-.24f))+(current.head-rest.head)*weight;
    return true;
}
bool extractionDrawImported(const Enemy& e,float time,Shader& shader,bool shadowPass) {
    Asset* a=load(e.creature,e.screamForm,e.knightmareForm,e.flightForm,e.teleportForm,e.stalkerForm,e.mindForm,e.shifterForm,e.swapperForm,e.leashForm);if(!a||!glGenVertexArrays)return false;
    // A bounded instance cache keeps CPU skinning and the VBO upload at one per
    // visible actor per frame, shared by shadow and main scene submissions.
    uint64_t id=key(e);if(instances.size()>128)for(auto it=instances.begin();it!=instances.end();){if(time-it->second.lastSeen>2||time<it->second.lastSeen){it->second.mesh.destroy();it->second.glow.destroy();it->second.head.destroy();it=instances.erase(it);}else ++it;}
    auto& in=instances[id];in.lastSeen=time;
    if(time<in.time||in.kind!=e.creature||(e.alive&&in.dead)){
        in.cancelStart.clear();in.deathStart.clear();in.lastAttack=0;
    }
    if(in.time!=time||in.kind!=e.creature||in.dead==e.alive) {
        if(!e.alive&&!in.dead&&!in.vertices.empty())in.deathStart=in.vertices;
        if(e.alive&&e.atkKind==0&&in.lastAttack>0&&e.exRecover>0&&!in.vertices.empty()){
            in.cancelStart=in.vertices;in.cancelTime=time;
        }
        if(e.atkKind>0||!e.alive)in.cancelStart.clear();
        evaluate(e,time,*a,in.vertices,in.secondary);
        if(!e.alive&&in.deathStart.size()==in.vertices.size())blend(in.vertices,in.deathStart,1-smoothstepf(0,.22f,e.deathTime));
        if(e.alive&&in.cancelStart.size()==in.vertices.size())blend(in.vertices,in.cancelStart,1-smoothstepf(0,.16f,time-in.cancelTime));
        if(!in.mesh.vao)in.mesh.upload(in.vertices,a->bodyIndices.empty()?a->indices:a->bodyIndices);
        else {glBindBuffer(GL_ARRAY_BUFFER,in.mesh.vbo);glBufferSubData(GL_ARRAY_BUFFER,0,GLsizeiptr(in.vertices.size()*sizeof(Vertex)),in.vertices.data());glBindBuffer(GL_ARRAY_BUFFER,0);}
        in.time=time;in.kind=e.creature;in.dead=!e.alive;in.lastAttack=e.atkKind;
    }
    shader.setMat4("uModel",e.stalkerForm?infectionStalkerRoot(e.pos,e.yaw,e.stalkerNormal)*Mat4::scaling(Vec3(e.scale)):Mat4::translation(e.pos)*Mat4::rotationY(e.yaw)*Mat4::scaling(Vec3(e.scale)));
    const bool authored=e.flightForm||e.knightmareForm||e.teleportForm||e.stalkerForm||e.mindForm||e.shifterForm||e.swapperForm||e.leashForm;
    if(!shadowPass){auto& t=characterMaterial(e);shader.set1i("uUseTex",t.color?1:0);shader.set1i("uUseNormal",t.normal?1:0);shader.set1i("uUseRough",t.rough?1:0);shader.set1i("uOperatorSurface",0);shader.set1f("uDetail",0);shader.set1f("uRoughness",authored?.96f:.76f);shader.set1f("uSpecular",authored?.008f:.035f);
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,t.color);glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,t.normal);glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,t.rough);glActiveTexture(GL_TEXTURE0);
        Vec3 tint=e.alive?Vec3(authored?.80f:1.f):Vec3(.72f);if(e.hitFlash>0)tint=lerp(tint,Vec3(.95f,.22f,.16f),clampf(e.hitFlash/.12f,0,1)*.5f);shader.set3f("uBaseColor",tint);
    }
    if(!shadowPass){shader.set1i("uClothAtlas",0);shader.set1i("uFaceProjection",authored?2:0);}
    if(!e.knightmareDistant||shadowPass)in.mesh.draw();
    if(!shadowPass)shader.set1i("uFaceProjection",0);
    if(!a->headIndices.empty()&&(!e.knightmareDistant||shadowPass)) {
        if(!in.head.vao)in.head.upload(in.vertices,a->headIndices);
        else {glBindBuffer(GL_ARRAY_BUFFER,in.head.vbo);glBufferSubData(GL_ARRAY_BUFFER,0,GLsizeiptr(in.vertices.size()*sizeof(Vertex)),in.vertices.data());glBindBuffer(GL_ARRAY_BUFFER,0);}
        if(!shadowPass){
            auto& face=textures[e.knightmareForm?7:e.flightForm?6:5];
            if(!face.attempted){face.attempted=true;face.color=texture(e.knightmareForm?"knightmare_face":e.flightForm?"harpy_face":"teleporter_face",true);}
            shader.set1i("uClothAtlas",0);shader.set1i("uUseTex",face.color?1:0);shader.set1i("uUseNormal",0);shader.set1i("uUseRough",0);
            shader.set3f("uBaseColor",Vec3(e.knightmareForm?1.f:.80f)*(e.alive?1.f:.72f));shader.set1f("uRoughness",.98f);
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,face.color);
        }
        if(!shadowPass)shader.set1i("uFaceProjection",1);
        in.head.draw();
        if(!shadowPass)shader.set1i("uFaceProjection",0);
    }
    if((e.knightmareForm||e.mindForm||e.shifterForm)&&!shadowPass&&e.alive&&(e.shifterForm||e.mindForm||e.knightmareGlow>.001f)&&!a->glowIndices.empty()) {
        // Keep thin eye/grin geometry from disappearing between pixels at
        // range. This is a small surface expansion, still depth tested, never
        // a screen marker; the close-up sculpt remains unchanged.
        in.glowVertices=in.vertices;
        const float spread=(e.shifterForm||e.mindForm)?0.f:(1-clampf(e.knightmareGlow,0,1))*.065f;
        for(auto& vertex:in.glowVertices)if(vertex.uv.x>3.5f)vertex.pos+=vertex.normal*spread;
        if(!in.glow.vao)in.glow.upload(in.glowVertices,a->glowIndices);
        else {glBindBuffer(GL_ARRAY_BUFFER,in.glow.vbo);glBufferSubData(GL_ARRAY_BUFFER,0,GLsizeiptr(in.glowVertices.size()*sizeof(Vertex)),in.glowVertices.data());glBindBuffer(GL_ARRAY_BUFFER,0);}
        shader.set1i("uUseTex",0);shader.set1i("uUseNormal",0);shader.set1i("uUseRough",0);
        shader.set3f("uBaseColor",e.shifterForm?Vec3(.6f,.008f,.025f):e.mindForm?Vec3(1.15f,.008f,.045f)*(e.mindRemaining>0?1.f:.60f):Vec3(1.7f,.012f,.006f)*e.knightmareGlow);shader.set1f("uEmissive",1.8f);shader.set1i("uFaceGlow",(e.shifterForm||e.mindForm)?0:1);
        in.glow.draw();shader.set1f("uEmissive",0);shader.set1i("uFaceGlow",0);
    }
    if(!shadowPass){shader.set1i("uClothAtlas",0);shader.set1i("uUseTex",0);shader.set1i("uUseNormal",0);shader.set1i("uUseRough",0);shader.set1i("uOperatorSurface",0);glActiveTexture(GL_TEXTURE0);}
    return true;
}
void extractionDestroyAssets(){for(auto& pair:instances){pair.second.mesh.destroy();pair.second.glow.destroy();pair.second.head.destroy();}instances.clear();for(auto& t:textures){if(t.color)glDeleteTextures(1,&t.color);if(t.normal)glDeleteTextures(1,&t.normal);if(t.rough)glDeleteTextures(1,&t.rough);t=TextureSet();}for(auto& a:assets)a=Asset();}
