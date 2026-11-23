#include "tactical_hands.h"
#include "viewhand.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>

void logLine(const char*,...);
unsigned tacticalHandsTextureUploadCount();
namespace {
std::vector<uint8_t> read(const std::string& path) {
    std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f)return {};const auto size=f.tellg();if(size<=0||size>8*1024*1024)return {};
    std::vector<uint8_t> bytes(static_cast<size_t>(size));f.seekg(0);f.read(reinterpret_cast<char*>(bytes.data()),size);return f?bytes:std::vector<uint8_t>();
}
template<class T>void set(std::vector<uint8_t>& b,size_t at,T value){std::memcpy(b.data()+at,&value,sizeof(value));}
bool topology(const MeshBuilder& mesh) {
    std::map<std::tuple<float,float,float>,uint32_t> points;std::vector<uint32_t> weld;
    for(const auto& v:mesh.vertices){auto key=std::make_tuple(v.pos.x,v.pos.y,v.pos.z);const auto at=uint32_t(points.size());auto result=points.emplace(key,at);weld.push_back(result.first->second);}
    std::unordered_map<uint64_t,int> edges;std::vector<std::vector<uint32_t>> graph(points.size());
    for(size_t i=0;i<mesh.indices.size();i+=3)for(int j=0;j<3;++j){const auto a=weld[mesh.indices[i+j]],b=weld[mesh.indices[i+(j+1)%3]];if(a==b)return false;edges[(uint64_t(std::min(a,b))<<32)|std::max(a,b)]++;graph[a].push_back(b);graph[b].push_back(a);}
    for(const auto& e:edges)if(e.second!=2)return false;
    std::vector<bool> seen(graph.size());std::vector<uint32_t> stack{0};seen[0]=true;size_t count=0;
    while(!stack.empty()){const auto v=stack.back();stack.pop_back();++count;for(auto next:graph[v])if(!seen[next]){seen[next]=true;stack.push_back(next);}}
    return count==graph.size();
}
}
int runOperatorHandsAssetTests() {
    int passed=0,failed=0;auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[operatorhandsassets] %s %s",ok?"PASS":"FAIL",name);};
    const int previous=viewHandSelected();const char* forced=std::getenv("MW4_TACTICAL_HANDS_EMBEDDED");const bool embedded=forced&&std::strcmp(forced,"1")==0;
    const char* names[]={"ghost","price","soap","farah","default"};std::vector<uint8_t> fixture;std::set<size_t> sizes;
    for(int variant=0;variant<5;++variant) {
        std::string path="assets/operators/hands/"+std::string(names[variant])+"/hand.bin";auto bytes=read(path);if(bytes.empty())bytes=read("../"+path);
        check((std::string(names[variant])+": valid baked anatomical asset").c_str(),tacticalHandsValidate(bytes));
        if(variant==4)fixture=bytes;sizes.insert(bytes.size());viewHandSelect(variant);
        check((std::string(names[variant])+": selected independently of weapon or multiplayer state").c_str(),viewHandSelected()==variant);
        if(!embedded)check((std::string(names[variant])+": actual albedo, normal and roughness maps decode").c_str(),viewHandAssetsReady(variant));
        bool closed=true,posed=true,seams=true,weights=true,anatomy=true,mirrored=true,arms=true,sleeveUv=true,cuff=true,volume=true;
        bool palmUnchanged=true,straight=true,sleeveFaces=true,sleeveNormals=true,cuffSurface=true;std::vector<Vertex> right;
        for(int side=0;side<2;++side) {
            MeshBuilder mesh;std::vector<uint8_t> a,b;std::vector<float> w;tacticalHandsMesh(side,mesh,a,b,w);closed&=topology(mesh);
            if(!side)right=mesh.vertices;else for(size_t i=0;i<right.size();++i)mirrored&=length(Vec3(right[i].pos.x,right[i].pos.y,-right[i].pos.z)-mesh.vertices[i].pos)<1.e-7f;
            for(size_t i=0;i<w.size();++i)weights&=a[i]<16&&b[i]<16&&w[i]>=0&&w[i]<=1;
            float cuffEnd=0;for(const auto& v:mesh.vertices)cuffEnd=std::max(cuffEnd,-v.pos.y);
            const float cuffLength=std::max(.025f,cuffEnd-.003f);
            std::map<std::tuple<float,float,float>,size_t> positions;std::vector<std::pair<size_t,size_t>> joins;
            for(size_t i=0;i<mesh.vertices.size();++i){const auto p=mesh.vertices[i].pos;auto found=positions.emplace(std::make_tuple(p.x,p.y,p.z),i);if(!found.second)joins.emplace_back(i,found.first->second);}
            for(int preset=0;preset<HP_COUNT;++preset) {
                const auto pose=handPreset(preset);std::vector<Vertex> skin;viewHandSkinCpu(side,pose,skin);posed&=skin.size()==mesh.vertices.size();if(skin.size()!=mesh.vertices.size())continue;
                for(const auto& v:skin)posed&=std::isfinite(v.pos.x)&&std::isfinite(v.pos.y)&&std::isfinite(v.pos.z)&&std::fabs(length(v.normal)-1)<.01f;
                for(const auto& join:joins)seams&=length2(skin[join.first].pos-skin[join.second].pos)<1.e-12f;
                const auto landmarks=viewHandLandmarks(side,pose);for(int d=0;d<5;++d)for(int j=0;j<3;++j)anatomy&=std::fabs(length(landmarks.joints[d][j+1]-landmarks.joints[d][j])-viewHandFingerLength(side,d,j))<1.e-5f;
                // Exercise practical extension and pronation around a forward
                // hand axis. Production reload tests separately inspect every
                // authored wrist; a palm facing backwards is not a valid
                // anatomical fixture to demand a non-folding cuff from.
                const Vec3 y=normalize(Vec3(side?-.14f:.14f,.30f,-.90f));
                const Vec3 x=normalize(cross(y,Vec3(0,1,0))),z=normalize(cross(x,y));
                Mat4 base;const Vec3 axes[]={x,y,z};for(int axis=0;axis<3;++axis){base.m[axis*4]=axes[axis].x;base.m[axis*4+1]=axes[axis].y;base.m[axis*4+2]=axes[axis].z;}
                const Mat4 hand=Mat4::translation({side?-.18f:.18f,-.18f,-.44f})*base*Mat4::rotationX((preset%3-1)*.24f)*Mat4::rotationY((preset%4-1.5f)*.45f)*Mat4::rotationZ(side?-.12f:.12f);
                const auto rig=solveViewArm(side,hand);const Vec3 fore=normalize(rig.wrist-rig.elbow),upper=normalize(rig.elbow-rig.shoulder);
                const Vec3 hx=hand.transformDir({1,0,0}),hy=hand.transformDir({0,1,0}),hz=hand.transformDir({0,0,1});
                const Vec3 localFore{dot(fore,hx),dot(fore,hy),dot(fore,hz)};
                const float wristAngle=std::acos(clampf(localFore.y,-1,1));
                Vec3 cuffAxis=cross(Vec3(0,1,0),localFore);cuffAxis=length2(cuffAxis)>.000001f?normalize(cuffAxis):Vec3(1,0,0);
                auto rotate=[&](const Vec3& p){return p*std::cos(wristAngle)+cross(cuffAxis,p)*std::sin(wristAngle)+cuffAxis*dot(cuffAxis,p)*(1-std::cos(wristAngle));};
                g_viewHands.poseArm(side,hand);std::vector<Vertex> fitted;viewHandSkinCpu(side,pose,fitted);
                size_t cuffSamples=0,palmSamples=0;float cuffX=0,cuffZ=0;
                for(size_t i=0;i<mesh.vertices.size();++i) {
                    const Vec3 rest=mesh.vertices[i].pos;
                    if(rest.y>=0) {palmUnchanged&=length2(fitted[i].pos-skin[i].pos)<1.e-14f;++palmSamples;}
                    else {
                        const float u=clampf(-rest.y/cuffLength,0,1),derivative=u>0&&u<1?-std::min(1.f,std::min(u,1-u)/.08f)/(.92f*cuffLength):0;
                        cuffSurface&=1+cross(cuffAxis,rest).y*wristAngle*derivative>.02f;
                        if(rest.y<=-cuffLength) {
                            cuff&=a[i]==0&&b[i]==0&&length(fitted[i].pos-rotate(rest))<1.e-5f;++cuffSamples;
                            cuffX=std::max(cuffX,std::fabs(rest.x));cuffZ=std::max(cuffZ,std::fabs(rest.z));
                        }
                    }
                }
                cuff&=cuffSamples>10;palmUnchanged&=palmSamples>500;
                MeshBuilder sleeve;buildPosedViewSleeve(sleeve,side,hand);bool intoBody=false;
                for(const auto& v:sleeve.vertices){arms&=std::isfinite(v.pos.x)&&std::isfinite(v.pos.y)&&std::isfinite(v.pos.z);intoBody|=v.pos.z>0;}arms&=intoBody;
                const size_t rows=viewArmSleeveRingCount(),ringWidth=sleeve.vertices.size()/rows;sleeveUv&=ringWidth>=4&&sleeve.vertices.size()%rows==0;
                if(ringWidth>=4)for(size_t ring=0;ring+ringWidth<=sleeve.vertices.size();ring+=ringWidth){sleeveUv&=sleeve.vertices[ring+ringWidth-1].uv.x-sleeve.vertices[ring].uv.x>.48f;for(size_t j=1;j<ringWidth;++j)sleeveUv&=sleeve.vertices[ring+j].uv.x-sleeve.vertices[ring+j-1].uv.x>.0001f;}
                if(ringWidth>=4) {
                    Vec3 hinge=cross(fore,upper);hinge=length2(hinge)>.000001f?normalize(hinge):hz;
                    std::vector<Vec3> centers(rows);int straightSamples=0,elbowSamples=0;
                    const Vec3 cuffFrameX=hand.transformDir(rotate({1,0,0})),cuffFrameZ=hand.transformDir(rotate({0,0,1}));
                    for(size_t row=0;row<rows;++row) {
                        const size_t first=row*ringWidth;Vec3& center=centers[row];
                        for(size_t j=0;j+1<ringWidth;++j)center+=sleeve.vertices[first+j].pos;center=center/float(ringWidth-1);
                        const float t=(sleeve.vertices[first].uv.y*1024-520.5f)/495*.64f;
                        // Evaluate rigid shafts beyond the elbow's local cloth
                        // folds rather than duplicating its skinning formula.
                        if(std::fabs(t-rig.forearm)>.13f) {
                            const Vec3 expected=t<rig.forearm?rig.wrist-fore*t:rig.elbow-upper*(t-rig.forearm);
                            straight&=length(center-expected)<.0015f;++straightSamples;
                        }
                        const auto& left=sleeve.vertices[first];const auto& right=sleeve.vertices[first+ringWidth-1];
                        seams&=length(left.pos-right.pos)<1.e-6f&&dot(left.normal,right.normal)>.999f;
                        float low=100,high=-100,outer=0;
                        for(size_t j=0;j+1<ringWidth;++j) {
                            const Vec3 radial=sleeve.vertices[first+j].pos-center;
                            const float lateral=dot(radial,hinge);low=std::min(low,lateral);high=std::max(high,lateral);outer=std::max(outer,length(radial));
                            if(t>cuffLength&&t<cuffEnd) {
                                cuff&=std::fabs(dot(radial,cuffFrameX))<cuffX+.0015f&&std::fabs(dot(radial,cuffFrameZ))<cuffZ+.0015f;
                            }
                        }
                        if(std::fabs(t-rig.forearm)<.04f){volume&=high-low>.048f&&outer>.027f;++elbowSamples;}
                    }
                    straight&=straightSamples>=20;volume&=elbowSamples>=4;
                    for(const auto& v:sleeve.vertices)sleeveNormals&=std::isfinite(v.normal.x+v.normal.y+v.normal.z)&&std::fabs(length(v.normal)-1)<.001f;
                    for(size_t i=0;i+2<sleeve.indices.size();i+=3) {
                        const auto ia=sleeve.indices[i],ib=sleeve.indices[i+1],ic=sleeve.indices[i+2];
                        const auto& va=sleeve.vertices[ia];const auto& vb=sleeve.vertices[ib];const auto& vc=sleeve.vertices[ic];
                        const Vec3 normal=cross(vb.pos-va.pos,vc.pos-va.pos),point=(va.pos+vb.pos+vc.pos)/3;
                        const Vec3 center=(centers[ia/ringWidth]+centers[ib/ringWidth]+centers[ic/ringWidth])/3;
                        sleeveFaces&=length2(normal)>1.e-14f&&dot(normal,point-center)>0;
                        sleeveNormals&=dot(normal,va.normal+vb.normal+vc.normal)>0;
                    }
                }
            }
        }
        check((std::string(names[variant])+": palm, web, all fingers and cuff form one closed manifold").c_str(),closed);
        check((std::string(names[variant])+": mirrored left hand and normalized two-bone weights").c_str(),mirrored&&weights);
        check((std::string(names[variant])+": every preset skins real geometry with finite unit normals").c_str(),posed);
        check((std::string(names[variant])+": all material-island seams stay joined in every preset").c_str(),seams);
        check((std::string(names[variant])+": exact shared anatomy and sleeves continue into the body").c_str(),anatomy&&arms);
        check((std::string(names[variant])+": sleeve material wraps around every ring without clamped stripes").c_str(),sleeveUv);
        check((std::string(names[variant])+": cuff follows the real forearm and overlaps its inner sleeve").c_str(),cuff);
        check((std::string(names[variant])+": cuff bending preserves every palm and finger vertex exactly").c_str(),palmUnchanged);
        check((std::string(names[variant])+": practical wrist bends keep the cuff deformation orientation positive").c_str(),cuffSurface);
        check((std::string(names[variant])+": forearm and upperarm remain straight outside the localized elbow").c_str(),straight);
        check((std::string(names[variant])+": elbow retains lateral width and outer cloth volume").c_str(),volume);
        check((std::string(names[variant])+": posed sleeve has no inverted or collapsed side triangles").c_str(),sleeveFaces);
        check((std::string(names[variant])+": sleeve normals agree with actual posed triangles").c_str(),sleeveNormals);
    }
    check("five separately authored silhouettes are present",sizes.size()==5);
    if(!fixture.empty()) {
        auto reject=[&](const char* name,const std::vector<uint8_t>& bytes){check(name,!tacticalHandsValidate(bytes));};std::vector<uint8_t> bytes;
        bytes=fixture;bytes[0]=0;reject("reject unknown mesh format",bytes);
        bytes=fixture;set<uint32_t>(bytes,8,1000000);reject("bound vertex allocation",bytes);
        bytes=fixture;set<uint32_t>(bytes,12,7);reject("require triangle topology",bytes);
        bytes=fixture;set<float>(bytes,16,std::numeric_limits<float>::quiet_NaN());reject("reject non-finite positions",bytes);
        bytes=fixture;set<float>(bytes,16,.7f);reject("reject anatomically excessive bounds",bytes);
        bytes=fixture;set<float>(bytes,28,2);reject("reject non-unit normals",bytes);
        bytes=fixture;set<float>(bytes,40,1.2f);reject("reject UV outside material atlas",bytes);
        bytes=fixture;bytes[48]=16;reject("reject nonexistent skin bone",bytes);
        bytes=fixture;set<float>(bytes,52,1.5f);reject("reject unnormalized skin blend",bytes);
        uint32_t vertexCount=0;std::memcpy(&vertexCount,fixture.data()+8,4);bytes=fixture;set<uint32_t>(bytes,16+size_t(vertexCount)*40,vertexCount);reject("reject index outside the vertex buffer",bytes);
        bytes=fixture;bytes.pop_back();reject("reject truncated asset",bytes);
        bytes=fixture;bytes.push_back(0);reject("reject trailing bytes",bytes);
    }
    if(wglGetCurrentContext()) {
        const bool wasBuilt=g_viewHands.built;viewHandSelect(0);g_viewHands.build();
        const GLuint first[]={viewHandGloveTex(),viewHandGloveNormal(),viewHandRoughTex()};
        viewHandSelect(1);viewHandGloveTex();viewHandGloveNormal();viewHandRoughTex();const auto uploads=tacticalHandsTextureUploadCount();viewHandSelect(0);
        const GLuint again[]={viewHandGloveTex(),viewHandGloveNormal(),viewHandRoughTex()};
        check("operator role switches retain all three GPU textures without decoding or uploading them again",first[0]&&first[1]&&first[2]&&first[0]==again[0]&&first[1]==again[1]&&first[2]==again[2]&&tacticalHandsTextureUploadCount()==uploads);
        if(!wasBuilt)g_viewHands.destroy();
    } else logLine("[operatorhandsassets] SKIP GPU texture identity check: no OpenGL context");
    viewHandSelect(previous);logLine("[operatorhandsassets] %d passed, %d failed",passed,failed);return failed?1:0;
}
