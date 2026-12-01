#include "game.h"
#include "extraction_assets.h"
#include "extraction_animation.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>

namespace {
std::vector<uint8_t> assetBytes(const char* name) {
    std::string path=std::string("assets/extraction/creatures/")+name+".bwm";
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file)file.open("../"+path,std::ios::binary|std::ios::ate);
    if(!file)return {};
    auto size=file.tellg();if(size<=0||size>64*1024*1024)return {};
    std::vector<uint8_t> bytes((size_t)size);file.seekg(0);
    if(!file.read((char*)bytes.data(),bytes.size()))return {};
    return bytes;
}
uint32_t read32(const std::vector<uint8_t>& bytes,size_t at) {
    if(at+4>bytes.size())return 0;
    return uint32_t(bytes[at])|(uint32_t(bytes[at+1])<<8)|(uint32_t(bytes[at+2])<<16)|(uint32_t(bytes[at+3])<<24);
}
void put32(std::vector<uint8_t>& bytes,size_t at,uint32_t value) {
    if(at+4>bytes.size())return;
    for(int i=0;i<4;i++)bytes[at+i]=uint8_t(value>>(i*8));
}
uint32_t floatBits(float value){uint32_t bits;std::memcpy(&bits,&value,4);return bits;}
bool finiteVertex(const Vertex& v) {
    return std::isfinite(v.pos.x)&&std::isfinite(v.pos.y)&&std::isfinite(v.pos.z)&&
        std::isfinite(v.normal.x)&&std::isfinite(v.normal.y)&&std::isfinite(v.normal.z)&&
        std::isfinite(v.uv.x)&&std::isfinite(v.uv.y)&&std::isfinite(v.color.x)&&std::isfinite(v.color.y)&&std::isfinite(v.color.z);
}
float meshTravel(const std::vector<Vertex>& a,const std::vector<Vertex>& b) {
    if(a.empty()||a.size()!=b.size())return std::numeric_limits<float>::infinity();
    float largest=0;for(size_t i=0;i<a.size();i++)largest=std::max(largest,length(a[i].pos-b[i].pos));return largest;
}
}

int runExtractionAssetTests() {
    int failures=0;
    auto check=[&](const char* name,bool good){logLine("[extractionasset] %s %s",good?"PASS":"FAIL",name);if(!good)failures++;};
    std::vector<uint8_t> reference;
    for(const char* name:{"horror","thin","crawler","screamer"}) {
        auto bytes=assetBytes(name);std::string error;
        bool valid=!bytes.empty()&&extractionValidateAssetBytes(bytes,&error);
        logLine("[extractionasset] source=%s bytes=%llu valid=%d error=%s",name,(unsigned long long)bytes.size(),valid,error.c_str());
        check("authored creature source asset loads and validates within the memory budget",valid);
        if(valid&&reference.empty())reference=std::move(bytes);
    }
    for(const char* stem:{"horror_red","horror_pale","horror_olive","thin"}) {
        bool material=true;
        for(const char* channel:{"albedo","normal","rough"}) {
            if(std::strcmp(stem,"thin")==0&&std::strcmp(channel,"albedo")!=0)continue;
            std::string path=std::string("assets/extraction/creatures/textures/")+stem+"_"+channel+".png";
            std::vector<unsigned char> pixels;int width=0,height=0;
            bool loaded=loadImagePixels(path.c_str(),pixels,width,height)||loadImagePixels(("../"+path).c_str(),pixels,width,height);
            material&=loaded&&width>=256&&height>=256&&width<=4096&&height<=4096&&pixels.size()==size_t(width)*height*4;
        }
        logLine("[extractionasset] material=%s complete=%d",stem,material);
        check("imported creature material channels decode without missing texture fallbacks",material);
    }
    if(!reference.empty()) {
        auto bad=reference;bad[0]^=0xff;
        check("unrecognized imported mesh format is rejected",!extractionValidateAssetBytes(bad));
        bool truncated=true;
        for(size_t count:{size_t(0),size_t(7),size_t(19),reference.size()/2,reference.size()-1}) {
            bad.assign(reference.begin(),reference.begin()+count);truncated&=!extractionValidateAssetBytes(bad);
        }
        check("truncated headers and animation frames fail without partial acceptance",truncated);
        auto rejects=[&](size_t at,uint32_t value){auto changed=reference;put32(changed,at,value);return !extractionValidateAssetBytes(changed);};
        check("zero and oversized vertex index and clip counts are rejected before allocation",
            rejects(8,0)&&rejects(8,16385)&&rejects(8,0xffffffffu)&&rejects(12,0)&&rejects(12,98305)&&rejects(12,4)&&rejects(16,0)&&rejects(16,13));
        uint32_t vertices=read32(reference,8),indices=read32(reference,12);
        size_t indexAt=20+size_t(vertices)*8,clipAt=indexAt+size_t(indices)*4;
        check("indices outside the actual vertex buffer are rejected",rejects(indexAt,vertices));
        check("nonfinite texture coordinates cannot enter the renderer",rejects(20,floatBits(std::numeric_limits<float>::quiet_NaN())));
        check("invalid animation duration and frame counts are rejected",
            rejects(clipAt+16,floatBits(0))&&rejects(clipAt+16,floatBits(-1))&&rejects(clipAt+16,floatBits(std::numeric_limits<float>::infinity()))&&rejects(clipAt+20,0)&&rejects(clipAt+20,241));
        check("nonfinite or negative animation bounds cannot produce invalid geometry",
            rejects(clipAt+28,floatBits(std::numeric_limits<float>::quiet_NaN()))&&rejects(clipAt+40,floatBits(-1))&&rejects(clipAt+44,floatBits(std::numeric_limits<float>::infinity())));
        check("positive animation bounds cannot place creature geometry outside its asset budget",
            rejects(clipAt+28,floatBits(1000))&&rejects(clipAt+36,floatBits(1000)));
        bad=reference;std::fill(bad.begin()+clipAt+52+6,bad.begin()+clipAt+52+12,uint8_t(0));
        check("invalid loop flags and compressed normals are rejected",
            rejects(clipAt+24,2)&&!extractionValidateAssetBytes(bad));
        bad=reference;std::fill(bad.begin()+clipAt,bad.begin()+clipAt+16,uint8_t('x'));
        check("unterminated animation names are rejected",!extractionValidateAssetBytes(bad));
        bad=reference;bad.push_back(0);
        check("unaccounted trailing bytes cannot hide a corrupt animation payload",!extractionValidateAssetBytes(bad));
    }

    for(int kind=0;kind<XC_COUNT;kind++) {
        Enemy e;e.creature=kind;e.scale=EX_CREATURES[kind].scale;e.exArmor=100;e.seed=2.3f;
        std::vector<Vertex> vertices;std::vector<uint32_t> indices;
        bool loaded=extractionSampleImported(e,0,vertices,&indices);
        logLine("[extractionasset] creature=%d name=%s vertices=%llu triangles=%llu",kind,EX_CREATURES[kind].name,(unsigned long long)vertices.size(),(unsigned long long)indices.size()/3);
        bool topology=loaded&&vertices.size()>=300&&vertices.size()<=16384&&indices.size()>=900&&indices.size()<=98304&&indices.size()%3==0;
        for(auto index:indices)topology&=index<vertices.size();
        check("roster creature uses loaded authored triangle geometry rather than its fallback",topology);
        if(!loaded||vertices.empty())continue;
        bool finite=true,normals=true,grounded=true,bounded=true,stableTopology=true;
        size_t count=vertices.size();float lowest=1000,highest=-1000,widest=0;
        for(int mode=0;mode<6;mode++)for(int frame=0;frame<=24;frame++) {
            float t=frame/12.f;
            e.alive=mode!=5;e.animSpd=mode==1||mode==3?3.f:0;e.animReach=e.animSpd>0?1:0;
            e.walkPhase=t*4.5f;e.tele=mode==2?clampf(t,0,1):0;e.animAim=e.tele;
            e.chargeT=mode==3?.85f:0;e.animLeanF=mode==3?1:0;
            e.exRecover=mode==4?1:0;e.animLean=mode==4?1:0;e.deathTime=mode==5?t:0;
            bool sampled=extractionSampleImported(e,t,vertices);
            stableTopology&=sampled&&vertices.size()==count;
            if(!sampled)continue;
            float floor=1000;
            for(const auto& v:vertices) {
                finite&=finiteVertex(v);float n=length2(v.normal);normals&=n>.25f&&n<2.f;
                floor=std::min(floor,v.pos.y);lowest=std::min(lowest,v.pos.y);highest=std::max(highest,v.pos.y);widest=std::max(widest,std::fabs(v.pos.x));
                bounded&=std::fabs(v.pos.x)<4&&std::fabs(v.pos.z)<5&&v.pos.y<4;
            }
            grounded&=floor>=-.10f&&floor<=.35f;
        }
        logLine("[extractionasset] creature=%d animation minY=%.3f maxY=%.3f maxAbsX=%.3f",kind,lowest,highest,widest);
        check("authored animation preserves vertex topology and finite positions UVs and normals",stableTopology&&finite&&normals);
        check("animated creature stays near the floor and within a bounded local footprint",grounded&&bounded);
        // Idle body/head coverage must overlap the existing damage silhouette.
        // Limb tips may extend beyond it; collision remains authoritative gameplay.
        e.alive=true;e.animSpd=e.animReach=e.tele=e.animAim=e.chargeT=e.animLeanF=e.exRecover=e.animLean=e.deathTime=0;
        extractionSampleImported(e,0,vertices);
        bool low=kind==XC_STALKER||kind==XC_LURKER;
        int torso=0,head=0,headSamples=0;Vec3 headCenter;
        for(const auto& v:vertices) {
            if(std::fabs(v.pos.x)<.70f&&std::fabs(v.pos.z-(low?.04f:.12f))<(low?.8f:.65f)&&std::fabs(v.pos.y-(low?.65f:1.12f))<(low?.4f:.65f))torso++;
            if(std::fabs(v.pos.x)<.40f&&std::fabs(v.pos.z-(low?-.57f:-.24f))<.50f&&std::fabs(v.pos.y-(low?.79f:1.72f))<.40f)head++;
            if(std::fabs(v.pos.x)<.24f&&(low?(v.pos.y>.64f&&v.pos.z<-.40f):v.pos.y>1.55f)){headCenter+=v.pos;headSamples++;}
        }
        check("imported torso and head overlap their existing damage silhouettes",torso>25&&head>15);
        if(headSamples)headCenter=headCenter/float(headSamples);
        Vec3 damageHead(0,low?.79f:1.72f,low?-.57f:-.24f);
        logLine("[extractionasset] creature=%d idle head center=(%.3f,%.3f,%.3f) damage center distance=%.3f samples=%d",kind,headCenter.x,headCenter.y,headCenter.z,length(headCenter-damageHead),headSamples);
        check("actual idle head surface stays centered on the existing precision hit volume",headSamples>50&&length(headCenter-damageHead)<.18f);
        e.animSpd=3;e.animReach=1;e.walkPhase=0;std::vector<Vertex> first,last;
        extractionSampleImported(e,0,first);e.walkPhase=2.4f;extractionSampleImported(e,.53f,last);
        check("authored locomotion visibly changes the mesh pose",meshTravel(first,last)>.015f&&meshTravel(first,last)<2.f);
        e.walkPhase=2*PI-.0001f;extractionSampleImported(e,1,first);
        e.walkPhase=2*PI+.0001f;extractionSampleImported(e,1,last);
        check("authored locomotion crosses its loop seam without a visible pose jump",meshTravel(first,last)<.15f);
        e.passive=true;e.animReach=0;e.animSpd=3;
        for(int frame=0;frame<20;frame++)extractionAnimate(e,.05f);
        e.walkPhase=0;extractionSampleImported(e,1,first);
        e.walkPhase=2.4f;extractionSampleImported(e,1,last);
        check("passive LAN replicas animate their replicated movement with the imported rig",e.animReach>.9f&&meshTravel(first,last)>.015f);
        e.passive=false;e.animSpd=e.animReach=0;e.animHitS=0;extractionSampleImported(e,1,first);
        e.animHitS=1;extractionSampleImported(e,1,last);
        check("imported hit reaction changes the pose within a bounded recoil distance",meshTravel(first,last)>.001f&&meshTravel(first,last)<.25f);
        e.animHitS=0;
        e.animSpd=e.animReach=0;e.tele=.1f;e.animAim=1;extractionSampleImported(e,1,first);
        e.tele=.9f;extractionSampleImported(e,1,last);
        check("melee windup samples distinct authored attack poses",meshTravel(first,last)>.02f&&meshTravel(first,last)<3.f);
        e.tele=e.animAim=0;
        e.animSpd=e.animReach=0;e.alive=false;e.deathTime=4;extractionSampleImported(e,4,first);
        e.deathTime=6;extractionSampleImported(e,6,last);
        check("authored death reaches a settled pose without looping the corpse",meshTravel(first,last)<.002f);
    }
    Enemy invalid;invalid.creature=-1;std::vector<Vertex> unused;
    check("ordinary enemies do not accidentally acquire an Extraction imported mesh",!extractionSampleImported(invalid,0,unused));
    // Actual roster attacks, including every boss variation. The authoritative
    // release boundary must preserve the exact impact pose on host and client.
    const std::vector<std::vector<int>> attacks={{1},{1},{4},{6},{3},{1},{2,5},{5},{2,5,6}};
    bool timed=true,recovery=true,attackFinite=true,sockets=true,headHits=true;
    for(int kind=0;kind<XC_COUNT;kind++)for(int attack:attacks[kind]) {
        Enemy e;e.creature=kind;e.atkKind=attack;e.tele=1;e.seed=2.3f;
        std::vector<Vertex> before,after,half,other;
        extractionSampleImported(e,4,before);
        Vec3 body,head;bool active=extractionAttackHitCenters(e,body,head);
        float nearest=100;
        for(const auto& v:before)nearest=std::min(nearest,length(v.pos-head));
        sockets&=active&&nearest<.40f&&body.y>.10f&&head.y>.25f;
        float hit=0,mult=0;
        headHits&=extractionRay(e,head+Vec3(0,0,-3),{0,0,1},6,hit,mult)&&mult>2;
        e.tele=0;e.exRecover=e.exRecoverMax=attack==2||attack==6?2.8f:kind>=XC_WARDEN?2.2f:.65f;
        if(attack==2||attack==6)e.chargeT=.85f;
        extractionSampleImported(e,4,after);
        timed&=meshTravel(before,after)<.005f;
        e.chargeT=0;e.exRecover=e.exRecoverMax*.5f;
        extractionSampleImported(e,4,half);
        e.exRecoverMax*=.7f;e.exRecover=e.exRecoverMax*.5f;
        extractionSampleImported(e,4,other);
        recovery&=meshTravel(half,other)<.005f;
        for(const auto& v:half)attackFinite&=finiteVertex(v)&&v.pos.y>=-.1f&&v.pos.y<4;
    }
    check("all roster attacks meet their exact authored impact at authoritative release",timed);
    check("recovery pose follows normalized authoritative remaining time",recovery&&attackFinite);
    check("baked attack sockets stay close to the articulated head without per-hit skinning",sockets);
    check("precision hit volumes follow the animated head through every attack impact",headHits);
    Enemy variety;variety.creature=XC_HARROW;variety.tele=1;
    std::vector<std::vector<Vertex>> poses;
    for(int attack=1;attack<=6;attack++){variety.atkKind=attack;poses.emplace_back();extractionSampleImported(variety,2,poses.back());}
    bool distinct=true;
    for(size_t i=0;i<poses.size();i++)for(size_t j=i+1;j<poses.size();j++)distinct&=meshTravel(poses[i],poses[j])>.06f;
    check("melee charge spit scream slam and lunge use distinct articulated impact poses",distinct);
    Enemy spitter;spitter.creature=XC_SPITTER;spitter.atkKind=3;spitter.tele=1;spitter.scale=1;
    std::vector<Vertex> spit;extractionSampleImported(spitter,2,spit);
    Vec3 mouth=extractionAttackMouth(spitter);float nearest=100;
    for(const auto& v:spit)nearest=std::min(nearest,length(v.pos-mouth));
    check("toxic projectile launch socket touches the authored mouth release pose",nearest<.16f&&mouth.y>1.4f&&mouth.y<1.9f&&mouth.z<-.15f);
    Vec3 body(7),head(8);spitter.tele=0;spitter.atkKind=0;
    check("idle creatures retain their original collision centers",!extractionAttackHitCenters(spitter,body,head)&&length(body-Vec3(7))<.001f&&length(head-Vec3(8))<.001f);
    Enemy heavy,slim;heavy.creature=XC_WARDEN;slim.creature=XC_SPITTER;
    std::vector<Vertex> hi,si,hs,ss;
    extractionSampleImported(heavy,0,hi);extractionSampleImported(slim,0,si);
    heavy.atkKind=slim.atkKind=5;heavy.tele=slim.tele=1;
    extractionSampleImported(heavy,0,hs);extractionSampleImported(slim,0,ss);
    bool mass=true;int checked=0;
    for(size_t i=0;i<hi.size();i++)if(si[i].pos.y>1.05f&&si[i].pos.y<1.42f&&std::fabs(si[i].pos.x)>.12f&&std::fabs(ss[i].pos.x)>.03f){
        mass&=std::fabs(hi[i].pos.x/si[i].pos.x-hs[i].pos.x/ss[i].pos.x)<.002f;checked++;
    }
    check("heavy chest proportions remain consistent while the skeleton crouches into a slam",mass&&checked>15);
    logLine("[extractionasset] end: %d failures",failures);
    return failures;
}
