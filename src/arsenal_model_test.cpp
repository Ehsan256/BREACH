#include "arsenal_model.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <stdexcept>

void logLine(const char*,...);
namespace {
// HG-01..06 (37..42) and RV-02 (44) were removed from the game; catalog numbers keep their authored values.
bool removedSpec(int number){return (number>=37&&number<=42)||number==44;}
bool rayHits(const ArsenalModel& model,Vec3 origin,Vec3 direction,float maximum,bool includeGlass=true) {
    for(const auto& part:model.parts)if(includeGlass||part.material!=ARS_GLASS)for(size_t i=0;i+2<part.mesh.indices.size();i+=3) {
        Vec3 a=part.local.transformPoint(part.mesh.vertices[part.mesh.indices[i]].pos),
             b=part.local.transformPoint(part.mesh.vertices[part.mesh.indices[i+1]].pos),
             c=part.local.transformPoint(part.mesh.vertices[part.mesh.indices[i+2]].pos);
        Vec3 e1=b-a,e2=c-a,h=cross(direction,e2);float determinant=dot(e1,h);
        if(std::fabs(determinant)<1e-10f)continue;
        float inverse=1/determinant;Vec3 s=origin-a;float u=inverse*dot(s,h);if(u<0||u>1)continue;
        Vec3 q=cross(s,e1);float v=inverse*dot(direction,q);if(v<0||u+v>1)continue;
        float t=inverse*dot(e2,q);if(t>1e-6f&&t<maximum)return true;
    }
    return false;
}
void exportModels(const std::filesystem::path& root) {
    std::filesystem::create_directories(root);
    for(int number=1;number<=ARSENAL_AUTHORED_COUNT;number++)for(int lod=0;lod<3;lod++) {
        if(removedSpec(number))continue;
        std::string stem=arsenalGeometry(number).code;for(auto& c:stem){if(c=='-')c='_';else if(c>='A'&&c<='Z')c+=char('a'-'A');}
        char name[80];snprintf(name,sizeof(name),"%s_lod%d.obj",stem.c_str(),lod);auto path=root/name;
        FILE* file=fopen(path.string().c_str(),"w");if(!file)throw std::runtime_error("Cannot export arsenal geometry");
        fputs("# Original BREACH arsenal geometry; metres, +Y up, muzzle -Z\n",file);unsigned base=1;
        const auto& model=arsenalModel(number,lod);
        for(const auto& part:model.parts) {
            fprintf(file,"o %s\n",part.name.c_str());
            for(const auto& vertex:part.mesh.vertices) {Vec3 p=part.local.transformPoint(vertex.pos);fprintf(file,"v %.9g %.9g %.9g %.9g %.9g %.9g\n",p.x,p.y,p.z,vertex.color.x,vertex.color.y,vertex.color.z);}
            for(const auto& vertex:part.mesh.vertices)fprintf(file,"vt %.9g %.9g\n",vertex.uv.x,vertex.uv.y);
            for(const auto& vertex:part.mesh.vertices) {Vec3 n=normalize(part.local.transformDir(vertex.normal));fprintf(file,"vn %.9g %.9g %.9g\n",n.x,n.y,n.z);}
            for(size_t i=0;i+2<part.mesh.indices.size();i+=3){unsigned a=base+part.mesh.indices[i],b=base+part.mesh.indices[i+1],c=base+part.mesh.indices[i+2];fprintf(file,"f %u/%u/%u %u/%u/%u %u/%u/%u\n",a,a,a,b,b,b,c,c,c);}
            base+=unsigned(part.mesh.vertices.size());
        }
        fclose(file);
        if(lod==0) {
            const auto& g=arsenalGeometry(number);
            snprintf(name,sizeof(name),"%s.json",stem.c_str());file=fopen((root/name).string().c_str(),"w");
            if(!file)throw std::runtime_error("Cannot export arsenal metadata");
            fprintf(file,"{\n  \"schema_version\": 1, \"units\": \"metres\", \"spec_number\": %d, \"weapon_id\": %d,\n  \"code\": \"%s\", \"anchors\": {\n",number,26+number,g.code);
            auto anchor=[&](const char* label,Vec3 p,bool last=false){fprintf(file,"    \"%s\": [%.9g, %.9g, %.9g]%s\n",label,p.x,p.y,p.z,last?"":",");};
            anchor("primary_grip",g.primaryGrip);anchor("support_grip",g.supportGrip);
            anchor("Socket_Optic",g.opticRail);anchor("Socket_Muzzle",g.muzzle);
            anchor("Socket_Underbarrel",{0,-.035f,g.supportGrip.z});anchor("Socket_Side",arsenalSideSocket(number));
            anchor("Socket_Stock",{0,0,g.stockJoint});anchor("Socket_Magazine",g.magazineSeat);
            anchor("optic_axis",g.opticRail+Vec3(0,g.opticAxisHeight,0));
            anchor("optic_eye",g.opticRail+Vec3(0,g.opticAxisHeight,number==8?.070f:g.opticRearOffset));
            anchor("action",g.charge);anchor("eject",g.eject,true);
            fputs("  },\n  \"parts\": [\n",file);
            for(size_t i=0;i<model.parts.size();i++) {
                const auto& part=model.parts[i];const Vec3 pivot=part.local.transformPoint({});
                const char* material=part.material==ARS_GLASS?"M_Glass":part.material==ARS_RUBBER?"M_Rubber":part.material==ARS_POLYMER?((number==6||number==19||number==25||number==27||number==41||number==43||number==46)?"M_Wood":"M_Polymer_Black"):number==2||number==5||number==6||number==8||number==19||number==25||number==27||number==39||number==41||number==43||number==46?"M_Metal_Blued":"M_Metal_Black";
                fprintf(file,"    {\"name\": \"%s\", \"material\": \"%s\", \"pivot\": [%.9g, %.9g, %.9g]}%s\n",part.name.c_str(),material,pivot.x,pivot.y,pivot.z,i+1<model.parts.size()?",":"");
            }
            fputs("  ]\n}\n",file);fclose(file);
        }
    }
}
}
int runArsenalModelTests() {
    int failed=0;auto check=[&](bool ok,const char* text){logLine("[arsenal-art] %s %s",ok?"PASS":"FAIL",text);if(!ok)failed++;};
    bool valid=true,parts=true,lods=true,anchors=true,connected=true,openScopes=true;
    const std::set<std::string> required={"Body_Main","Handguard","Barrel_Outer","Muzzle_Device","Top_Rail","Stock","Stock_Pad","Grip","Trigger_Group","Magazine","Action","Sights"};
    bool removedRejected=true;
    for(int number=1;number<=ARSENAL_AUTHORED_COUNT;number++) {
        if(removedSpec(number)){try{arsenalGeometry(number);removedRejected=false;}catch(const std::out_of_range&){}continue;}
        const auto& geometry=arsenalGeometry(number);size_t previous=size_t(-1);
        for(int lod=0;lod<3;lod++) {
            const auto& model=arsenalModel(number,lod);std::set<std::string> names;size_t triangles=0;
            std::vector<AABB> bounds;std::vector<std::string> boundNames;
            Vec3 low(1e9f),high(-1e9f);
            for(const auto& part:model.parts) {
                const bool before=valid;
                AABB bound;bound.mn=Vec3(1e9f);bound.mx=Vec3(-1e9f);
                parts&=names.insert(part.name).second&&part.material>=0&&part.material<=ARS_GLASS&&!part.mesh.indices.empty()&&part.mesh.indices.size()%3==0;
                for(const auto& vertex:part.mesh.vertices) {
                    Vec3 p=part.local.transformPoint(vertex.pos);low=minv(low,p);high=maxv(high,p);
                    bound.mn=minv(bound.mn,p);bound.mx=maxv(bound.mx,p);
                    valid&=std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::isfinite(vertex.uv.x)&&std::isfinite(vertex.uv.y)&&
                           std::isfinite(length2(vertex.normal))&&std::fabs(length2(vertex.normal)-1)<.02f;
                }
                for(auto index:part.mesh.indices)valid&=index<part.mesh.vertices.size();
                for(size_t i=0;i+2<part.mesh.indices.size();i+=3) {
                    if(part.mesh.indices[i]>=part.mesh.vertices.size()||part.mesh.indices[i+1]>=part.mesh.vertices.size()||part.mesh.indices[i+2]>=part.mesh.vertices.size()){valid=false;continue;}
                    const auto& a=part.mesh.vertices[part.mesh.indices[i]];const auto& b=part.mesh.vertices[part.mesh.indices[i+1]];const auto& c=part.mesh.vertices[part.mesh.indices[i+2]];
                    Vec3 face=cross(b.pos-a.pos,c.pos-a.pos);valid&=length2(face)>1e-20f&&dot(face,a.normal+b.normal+c.normal)>=-1e-10f;
                }
                if(part.name=="Magazine"||part.name=="Cylinder_Crane"){const bool seat=length2(part.local.transformPoint({})-geometry.magazineSeat)<1e-10f;if(!seat)logLine("[arsenal-art] magazine off its seat: %s LOD%d",geometry.code,lod);anchors&=seat;}
                triangles+=part.mesh.indices.size()/3;
                if(!(part.name=="Magazine"&&number>=19&&number<=24&&number!=22))bounds.push_back(bound),boundNames.push_back(part.name);   // the loose shell of a tube gun is only drawn in the loading hand
                if(before&&!valid)logLine("[arsenal-art] invalid geometry: %s LOD%d %s",geometry.code,lod,part.name.c_str());
            }
            std::vector<bool> reached(bounds.size(),false);reached[0]=true;
            for(size_t pass=0;pass<bounds.size();pass++)for(size_t i=0;i<bounds.size();i++)if(reached[i])for(size_t j=0;j<bounds.size();j++)
                if(bounds[i].mn.x<=bounds[j].mx.x+.002f&&bounds[i].mx.x>=bounds[j].mn.x-.002f&&
                   bounds[i].mn.y<=bounds[j].mx.y+.002f&&bounds[i].mx.y>=bounds[j].mn.y-.002f&&
                   bounds[i].mn.z<=bounds[j].mx.z+.002f&&bounds[i].mx.z>=bounds[j].mn.z-.002f)reached[j]=true;
            for(size_t i=0;i<reached.size();i++)if(!reached[i]){
                float gap=1e9f;
                for(size_t j=0;j<bounds.size();j++)if(reached[j]){
                    const auto axis=[](float a0,float a1,float b0,float b1){return std::max(0.f,std::max(a0-b1,b0-a1));};
                    const auto &a=bounds[i],&b=bounds[j];
                    gap=std::min(gap,length(Vec3(axis(a.mn.x,a.mx.x,b.mn.x,b.mx.x),axis(a.mn.y,a.mx.y,b.mn.y,b.mx.y),axis(a.mn.z,a.mx.z,b.mn.z,b.mx.z))));
                }
                connected=false;logLine("[arsenal-art] disconnected bounds: %s LOD%d %s, %.1f mm from the rest",geometry.code,lod,boundNames[i].c_str(),gap*1000);
            }
            auto expected=required;if((number!=2&&number!=6&&number!=11&&number!=13&&number!=16&&number!=19&&number!=20&&number!=23&&number<37)||number==42||number>=47){expected.insert("Optic");if(lod==0)expected.insert("Optic_Lens");}
            if(number==6){expected.erase("Top_Rail");expected.insert("Retaining_Bands");}
            if(number==14&&lod==0)expected.insert("Magazine_Window");
            if(number==28||number==30)expected.insert("Carry_Handle");
            if(number==30)expected.insert("Stock_Foot");
            if(number==21)expected.insert("Foregrip");
            if(number==31||number==34)expected.insert("Carry_Handle");
            if(number==32||number==36)expected.insert("Support_Legs");
            if(number>=37&&number<=46){expected.erase("Stock");expected.erase("Stock_Pad");expected.erase("Handguard");}
            if(number==39||number==41)expected.insert("Hammer");
            if(number>=43&&number<=46)expected.insert("Cylinder_Crane");
            if(number>=47&&number<=50)expected.insert("Foregrip");
            if(number==71){for(const char* name:{"Stock","Stock_Pad","Handguard","Optic","Optic_Lens"})expected.erase(name);}
            if(number==73)expected.insert("Indicators");
            if(number==74)expected.insert("Foregrip");
            if(number>=51){
                if(number==60||number==62){expected.erase("Optic");expected.erase("Optic_Lens");}
                if(number==64||(number>=66&&number<=68))expected.insert("Support_Legs");
                if(number==67||number==69||number==70)expected.insert("Foregrip");
            }
            if(names.count("Body_Panels")&&number>=51)expected.insert("Body_Panels");   // gunmetal panels of the SM-12 and SG-08
            if(number==47||number==48)expected.insert("Carry_Handle");
            if(number==50)expected.insert("Indicators");
            if(names!=expected){std::string list;for(const auto& n:names)if(!expected.count(n))list+=" +"+std::string(n);for(const auto& n:expected)if(!names.count(n))list+=" -"+std::string(n);logLine("[arsenal-art] part list: %s LOD%d%s",geometry.code,lod,list.c_str());}
            parts&=names==expected;lods&=triangles<previous&&triangles>500;previous=triangles;
            const bool precision=number>=25&&number<=30;
            const bool support=number>=31&&number<=36;
            const bool pistol=(number>=37&&number<=46)||number==71;
            const bool heavy=number>=47&&!pistol;
            valid&=low.z>(precision?-2.f:support||heavy?-1.8f:pistol?-.65f:-1.45f)&&low.z<(pistol?-.22f:-.35f)&&high.z<.1f&&high.z>-.15f&&high.x-low.x<(heavy?.45f:precision||support?.30f:pistol?.15f:.20f)&&high.y-low.y<(heavy?.85f:support?.75f:pistol?.40f:.65f);
            if(std::fabs(low.z-geometry.muzzle.z)>=.012f)logLine("[arsenal-art] muzzle off the barrel end: %s LOD%d by %.1f mm",geometry.code,lod,1000*std::fabs(low.z-geometry.muzzle.z));
            anchors&=std::fabs(low.z-geometry.muzzle.z)<.012f;
            logLine("[arsenal-art] %s LOD%d: %zu triangles, %zu named parts",geometry.code,lod,triangles,model.parts.size());
        }
        if(rayHits(arsenalModel(number,0),geometry.muzzle-Vec3(0,0,.015f),{0,0,1},.025f))logLine("[arsenal-art] closed muzzle: %s",geometry.code);
        anchors&=!rayHits(arsenalModel(number,0),geometry.muzzle-Vec3(0,0,.015f),{0,0,1},.025f);
        if((number>=25&&number<=30)||(number>=51&&number!=60&&number!=62&&number!=71))openScopes&=!rayHits(arsenalModel(number,0),geometry.opticRail+Vec3(0,geometry.opticAxisHeight,geometry.opticRearOffset+.02f),{0,0,-1},number>=51?2.f:geometry.opticRearOffset+.35f,false);
    }
    check(removedRejected,"removed pistol and revolver catalog numbers stay unbuilt");
    check(valid,"all authored LODs have finite normalized geometry, valid winding/indices and handheld bounds");
    check(parts&&anchors,"named material parts, detachable magazine origins and open muzzle crowns match handling anchors");
    check(lods,"each authored weapon reduces triangle count across three nonempty LODs");
    check(connected,"all major assembly bounds connect to the receiver within a two-millimetre tolerance");
    check(openScopes,"precision scopes and expansion optics keep a clear optical axis through housings, feeds and mounting hardware");
    check(!rayHits(arsenalModel(2,0),{-.2f,-.015f,-.18f},{1,0,0},.4f)&&
          rayHits(arsenalModel(3,0),{-.2f,-.015f,-.18f},{1,0,0},.4f)&&
          arsenalGeometry(4).magazineSeat.z>arsenalGeometry(4).primaryGrip.z+.15f,
          "Morrow keeps an open stock window, Bastion a solid stock, and Kestrel a rear bullpup magazine");
    bool rejected=false;try{arsenalModel(ARSENAL_AUTHORED_COUNT+1,0);}catch(...){rejected=true;}
    check(rejected,"out-of-range arsenal model IDs are rejected instead of silently aliasing an existing weapon");
    if(const char* path=getenv("MW4_ARSENAL_EXPORT"))try{exportModels(path);logLine("[arsenal-art] exported all %d OBJ LODs to %s",ARSENAL_AUTHORED_COUNT*3,path);}catch(const std::exception& e){check(false,e.what());}
    return failed;
}
