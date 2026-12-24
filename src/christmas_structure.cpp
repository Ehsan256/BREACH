#include "game.h"
#include "christmas_structure.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>
#include <tuple>

namespace {
constexpr unsigned char goneFlags=CF_NO_PLAYER|CF_NO_BULLET|CF_NO_VISION|CF_NO_NAV;
bool finite(Vec3 p){return std::isfinite(p.x+p.y+p.z)&&length2(p)<100000000.f;}
unsigned char durability(float health,float maximum){return (unsigned char)clampInt((int)std::lround(health/std::max(1.f,maximum)*255),0,255);}
float restored(unsigned char byte,float maximum){return maximum*(byte/255.f);}
void extend(AABB& a,const AABB& b){a.mn=minv(a.mn,b.mn);a.mx=maxv(a.mx,b.mx);}
unsigned fingerprint(const std::vector<ChristmasStructureDef>& defs){
    unsigned h=2166136261u;auto add=[&](unsigned v){for(int j=0;j<4;j++){h^=(v>>(j*8))&255;h*=16777619u;}};add((unsigned)defs.size());
    for(const auto& d:defs){for(float x:{d.bounds.mn.x,d.bounds.mn.y,d.bounds.mn.z,d.bounds.mx.x,d.bounds.mx.y,d.bounds.mx.z,d.health})add((unsigned)(int)std::lround(x*1000));add(d.shelter);add(d.layer);add(d.material);add(d.kind);add(d.defense);}
    return h?h:1;
}
void hex(std::string& out,unsigned x,int digits){const char* chars="0123456789abcdef";for(int i=digits-1;i>=0;i--)out+=chars[(x>>(i*4))&15];}
bool unhex(const std::string& in,size_t at,int digits,unsigned& value){value=0;if(at+digits>in.size())return false;for(int i=0;i<digits;i++){char c=in[at+i];unsigned n=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:99;if(n>15)return false;value=value*16+n;}return true;}
}

std::string christmasStructureEncode(const std::vector<unsigned char>& bytes){
    if(bytes.size()>CHRISTMAS_STRUCTURE_LIMIT)return {};std::string runs="R",raw="H";raw.reserve(1+bytes.size()*2);
    for(auto b:bytes)hex(raw,b,2);
    for(size_t i=0;i<bytes.size();){size_t j=i+1;while(j<bytes.size()&&bytes[j]==bytes[i]&&j-i<65535)++j;hex(runs,(unsigned)(j-i),4);hex(runs,bytes[i],2);i=j;}
    return runs.size()<raw.size()?runs:raw;
}
bool christmasStructureDecode(const std::string& text,size_t count,std::vector<unsigned char>& out){
    if(count>CHRISTMAS_STRUCTURE_LIMIT||text.empty()||text.size()>1+CHRISTMAS_STRUCTURE_LIMIT*2)return false;
    std::vector<unsigned char> result;result.reserve(count);
    if(text[0]=='H'){
        if(text.size()!=1+count*2)return false;for(size_t i=1;i<text.size();i+=2){unsigned b;if(!unhex(text,i,2,b))return false;result.push_back((unsigned char)b);}
    }else if(text[0]=='R'){
        if((text.size()-1)%6)return false;for(size_t i=1;i<text.size();i+=6){unsigned n,b;if(!unhex(text,i,4,n)||!n||!unhex(text,i+4,2,b)||n>count-result.size())return false;result.insert(result.end(),n,(unsigned char)b);}
    }else return false;
    if(result.size()!=count)return false;out=std::move(result);return true;
}

void Game::christmasStructureBuild(){
    auto& s=christmasStructures;unsigned generation=s.generation+1;s=ChristmasStructures();s.generation=generation;s.map=mapIndex;
    if(mapIndex!=christmasMapId())return;const auto& defs=christmasStructureLayout();
    if(defs.empty()||defs.size()>CHRISTMAS_STRUCTURE_LIMIT){logLine("[christmas-structure] invalid layout count %zu",defs.size());return;}
    s.layout=fingerprint(defs);std::map<int,int> groupIds;std::map<std::tuple<int,int,int,int>,int> chunkIds;
    s.items.reserve(defs.size());
    for(size_t i=0;i<defs.size();i++){
        const auto& d=defs[i];ChristmasStructurePiece p;p.health=d.health;p.collider=(int)colliders.size();AABB box=d.bounds;box.mat=d.material;box.flags=0;colliders.push_back(box);
        if(d.kind==CHS_HOUSE){s.house.push_back((int)i);s.houseMaximum+=d.health;}
        else if(d.kind==CHS_DOOR)s.doors.push_back((int)i);
        else if(d.kind==CHS_PORTAL)s.portals.push_back((int)i);
        else if(d.kind==CHS_BARRICADE&&d.defense>=0&&d.defense<3)s.barriers[d.defense].push_back((int)i);
        auto group=groupIds.find(d.shelter);int g;
        if(group==groupIds.end()){g=(int)s.groups.size();groupIds[d.shelter]=g;s.groups.push_back({d.bounds,{}});}else g=group->second;
        s.groups[g].cells.push_back((int)i);extend(s.groups[g].bounds,d.bounds);
        Vec3 c=d.bounds.center();auto key=std::make_tuple(d.shelter,(int)std::floor(c.x/6),(int)std::floor(c.y/6),(int)std::floor(c.z/6));auto chunk=chunkIds.find(key);
        if(chunk==chunkIds.end()){p.chunk=(int)s.chunks.size();chunkIds[key]=p.chunk;s.chunks.push_back({d.bounds,{},1});}else p.chunk=chunk->second;
        s.chunks[p.chunk].cells.push_back((int)i);extend(s.chunks[p.chunk].bounds,d.bounds);
        for(const auto& light:d.lamps){p.lamps.push_back((int)lamps.size());lamps.push_back({light.pos,light.color});}
        s.items.push_back(std::move(p));
    }
    christmasStructureReset();logLine("[christmas-structure] %zu cells, %zu shelters, %zu mesh chunks",s.items.size(),s.groups.size(),s.chunks.size());
}
void Game::christmasStructureReset(){
    auto& s=christmasStructures;if(mapIndex!=christmasMapId()){s=ChristmasStructures();return;}
    const auto& defs=christmasStructureLayout();if(s.map!=mapIndex||s.items.size()!=defs.size())return;
    auto deferred=std::move(s.deferred);s.epoch=christmas.epoch;s.turn=christmas.turn;s.stageSerial=christmas.stageSerial;s.appliedStage=-1;s.request=0;s.revision=0;s.generation++;s.visualRevision++;
    s.ready=!net.active()||net.isHost();s.dirty.clear();s.shooters.clear();s.requests.clear();s.sync=s.repair=s.navDelay=0;
    s.assembly=ChristmasStructureAssembly();s.outgoing.clear();s.outgoingAt=0;s.fullQueued=false;
    s.defenseRequests.clear();s.defenseCooldown.clear();s.houseHealth=s.houseMaximum;
    for(size_t i=0;i<s.items.size();i++){
        auto& p=s.items[i];s.navDirty|=p.health<=0;p.health=(defs[i].kind==CHS_DOOR||defs[i].kind==CHS_BARRICADE)?0:defs[i].health;p.seq=0;
        if(p.collider>=0&&p.collider<(int)colliders.size())colliders[p.collider].flags=p.health>0?0:goneFlags;
        for(size_t j=0;j<p.lamps.size();j++)if(p.lamps[j]<(int)lamps.size())lamps[p.lamps[j]].color=defs[i].lamps[j].color;
    }
    for(auto& c:s.chunks)c.revision++;
    christmasSiegeWorldUpdate(0);
    for(const auto& line:deferred)christmasStructureRead(0,line);
    if(net.active())christmasStructureSync(true,true);
}
int Game::christmasStructureRay(const Vec3& ro,const Vec3& rd,float range,float& distance)const{
    distance=range;if(mapIndex!=christmasMapId()||!finite(ro)||!finite(rd)||!std::isfinite(range)||range<=0)return -1;
    const auto& s=christmasStructures;const auto& defs=christmasStructureLayout();int found=-1;
    for(const auto& group:s.groups){float enter,leave;if(!rayAABB(ro,rd,group.bounds,enter,leave)||enter>distance)continue;
        for(int i:group.cells)if(s.items[i].health>0&&rayAABB(ro,rd,defs[i].bounds,enter,leave)&&enter>=.00001f&&enter<=distance){distance=enter;found=i;}
    }return found;
}
void Game::christmasStructureApply(int index,float health,unsigned sequence,bool effects){
    auto& s=christmasStructures;const auto& defs=christmasStructureLayout();
    if(mapIndex!=christmasMapId()||index<0||index>=(int)s.items.size()||!std::isfinite(health)||health<0||health>defs[index].health)return;
    auto& p=s.items[index];if(sequence<=p.seq||(health>p.health+.001f&&defs[index].kind!=CHS_BARRICADE&&defs[index].kind!=CHS_DOOR))return;
    const bool gone=p.health>0&&health<=0,rebuilt=p.health<=0&&health>0;const int oldBand=(int)(p.health/std::max(1.f,defs[index].health)*3.99f);
    if(defs[index].kind==CHS_HOUSE)s.houseHealth+=health-p.health;
    p.health=health;p.seq=sequence;s.revision=std::max(s.revision,sequence);
    if(!net.active()||net.isHost())s.dirty.insert(index);
    if(gone||rebuilt||oldBand!=(int)(health/std::max(1.f,defs[index].health)*3.99f)){s.visualRevision++;s.chunks[p.chunk].revision++;}
    if(gone||rebuilt){
        const int base=index-defs[index].layer;
        if(base>=0&&base+2<(int)s.items.size())for(int layer=0;layer<3;layer++)s.chunks[s.items[base+layer].chunk].revision++;
        if(p.collider>=0&&p.collider<(int)colliders.size())colliders[p.collider].flags=gone?goneFlags:0;
        for(size_t j=0;j<p.lamps.size();j++)if(p.lamps[j]>=0&&p.lamps[j]<(int)lamps.size())lamps[p.lamps[j]].color=gone?Vec3(0):defs[index].lamps[j].color;
        s.navDirty|=defs[index].bounds.mn.y<3;
    }
    if(!effects||!gone||length2(defs[index].bounds.center()-cameraPos())>130.f*130.f)return;
    const Vec3 at=defs[index].bounds.center(),size=defs[index].bounds.size();
    if(gameTime-s.soundTime>.08f){s.soundTime=gameTime;audio.playAt(SND_AIR_DEBRIS,at,cameraPos(),cameraRight(),.40f,.95f);}
    for(int j=0;j<5&&fxRoom(6);j++){
        float a=(index*7+j*13)*2.39996f;Particle bit;bit.pos=at+Vec3(std::sin(a)*size.x*.35f,std::cos(a*.7f)*size.y*.35f,std::cos(a)*size.z*.35f);
        bit.vel={std::sin(a)*1.8f,.7f+(j%3)*.4f,std::cos(a)*1.8f};bit.color=j?defs[index].tint:Vec3(.78f,.86f,.93f);
        bit.life=bit.maxLife=.6f+j*.07f;bit.size0=j?.07f:.3f;bit.size1=j?.025f:1;bit.alpha=j?.9f:.18f;bit.texKind=j?0:3;bit.drag=.8f;bit.gravity=j?7.f:0;bit.bounce=j?1:0;fx.ps.push_back(bit);
    }
}
bool Game::christmasStructureDamage(int index,float damage,const Vec3& source){
    auto& s=christmasStructures;if(mapIndex!=christmasMapId()||(net.active()&&!net.isHost())||(pvpOn()&&pvpm.over)||(christmasOn()&&!christmas.fighting())||!finite(source)||!std::isfinite(damage)||damage<=0||damage>25000||index<0||index>=(int)s.items.size()||s.items[index].health<=0)return false;
    const auto& def=christmasStructureLayout()[index];
    if(def.kind==CHS_PORTAL||(def.kind!=CHS_NORMAL&&christmas.stage==CHRISTMAS_HUNT))return false;
    const float max=christmasStructureLayout()[index].health;float hp=std::max(0.f,s.items[index].health-damage);
    unsigned char byte=hp>0?(unsigned char)std::max(1,(int)durability(hp,max)):0;
    christmasStructureApply(index,restored(byte,max),s.revision+1,true);return true;
}
bool Game::christmasStructureShot(int owner,int life,int request,int index,int weapon,const Vec3& origin,const Vec3& direction){
    auto& s=christmasStructures;
    if(mapIndex!=christmasMapId()||(net.active()&&!net.isHost())||state==ST_MENU||(pvpOn()&&pvpm.over)||(christmasOn()&&(!christmasCanFire(owner)||!christmasWeaponAllowed(owner,weapon)))||weapon<0||weapon>=WEAPON_COUNT||WEAPONS[weapon].kind!=0||index<0||index>=(int)s.items.size()||life<=0||life!=airLife(owner)||request<=0||request>10000000||!finite(origin)||!finite(direction)||length(direction)<.98f||length(direction)>1.02f||s.items[index].health<=0)return false;
    Vec3 eye;int held;
    if(owner==gunshipLocalId()){
        if(player.health<=0||state!=ST_PLAY||gunshipActive()||antiAirHandsBusy())return false;eye=cameraPos();held=curWeapon;
    }else{
        auto* peer=net.findById(owner);if(!peer||!peer->alive||peer->health<=0||gunshipOperator(owner)||antiAirOperator(owner))return false;
        eye={peer->x,peer->y+1.6f,peer->z};held=peer->weapon;
    }
    // The request carries aim at the shot. A later 20Hz motion snapshot must
    // not invalidate a legitimate flick shot; origin/life/weapon stay owned by
    // the host, and the complete first-blocker ray is validated below.
    const Vec3 offset=origin-eye;const float offsetLength=length(offset);float obstruction=offsetLength;Vec3 obstructionNormal;
    if(held!=weapon||offsetLength>2.5f||(offsetLength>.015f&&rayWorld(eye,offset/offsetLength,offsetLength-.015f,obstruction,obstructionNormal)))return false;
    if(pvpOn()){const auto* body=pvpm.find(owner);if(!body||!body->alive||!body->present)return false;}
    const auto& w=WEAPONS[weapon];auto& shot=s.shooters[owner];
    const float interval=christmasOn()&&christmas.stage!=CHRISTMAS_HUNT?(christmas.stage==CHRISTMAS_SIEGE?.25f:.42f):60.f/std::max(60.f,w.rpm)*.68f;
    if(shot.life==life&&(request<=shot.request||gameTime-shot.firedAt<interval))return false;
    Vec3 dir=normalize(direction),normal;float world=w.range,at=0;rayBallistic(origin,dir,w.range,world,normal);
    if(christmasStructureRay(origin,dir,world+.004f,at)!=index||at>w.range)return false;
    if(pvpOn())for(const auto& p:pvpm.pl)if(p.id!=owner&&p.present&&p.alive){
        // Escaped cookies retain a PvP life for scores and snapshots, but no
        // longer have a visible or hittable body in the campaign.
        if(christmasOn()){const auto* cp=christmas.find(p.id);if(!cp||!cp->connected||cp->status!=CHRISTMAS_ALIVE)continue;}
        float a,b;if(rayAABB(origin,dir,{p.pos+Vec3(-.38f,0,-.38f),p.pos+Vec3(.38f,1.9f,.38f)},a,b)&&a>.001f&&a<at)return false;
    }
    shot={life,request,gameTime};float damage=std::min(110.f,w.damage)*chargeShotMul(owner,weapon)*weaponFalloff(w,at);
    if(w.pellets>1)damage*=std::min(10,w.pellets)*(at<12?1.4f:.65f);
    if(pvpOn())pvpm.noteFire(owner,false,false);
    // Structural chipping consumes the one intersected tile. Weapon health
    // damage remains unchanged; every deeper physical layer still needs its
    // own valid shot and an ordinary firearm cannot erase a whole roof.
    const bool chip=christmasStructureLayout()[index].kind==CHS_NORMAL;
    const bool changed=christmasStructureDamage(index,chip?std::max(damage,s.items[index].health):damage,origin);if(changed)christmasStructureSync(true);return changed;
}
bool Game::christmasStructureShoot(int index,int weapon,const Vec3& ro,const Vec3& rd){
    auto& s=christmasStructures;if(mapIndex!=christmasMapId())return false;const int owner=gunshipLocalId(),request=++s.request;
    if(net.active()&&!net.isHost()){
        std::ostringstream out;out<<std::fixed<<std::setprecision(5)<<"CR "<<s.epoch<<' '<<s.turn<<' '<<s.stageSerial<<' '<<s.layout<<' '<<airLife(owner)<<' '<<request<<' '<<index<<' '<<weapon<<' '<<ro.x<<' '<<ro.y<<' '<<ro.z<<' '<<rd.x<<' '<<rd.y<<' '<<rd.z;
        net.sendThrowable(out.str(),true);return true;
    }return christmasStructureShot(owner,airLife(owner),request,index,weapon,ro,rd);
}
void Game::christmasStructureBlast(const Vec3& pos,float radius,float damage,int owner,int weapon){
    auto& s=christmasStructures;if(mapIndex!=christmasMapId()||(net.active()&&!net.isHost())||(pvpOn()&&pvpm.over)||!finite(pos)||!std::isfinite(radius+damage)||radius<=0||radius>40||damage<=0||damage>10000)return;
    // A launched Hunt rocket can still land during a brief snow stun, but it
    // must never cross a phase/round boundary or become a cookie-owned attack.
    if(christmasOn()&&(!christmas.fighting()||christmas.stage!=CHRISTMAS_HUNT||!christmas.isSanta(owner)||!christmas.alive(owner)))return;
    const auto& defs=christmasStructureLayout();std::vector<int> targets;
    // Gather every exposed cell against the original collision scene before
    // changing anything. Each intact physical layer shields the next layer.
    for(const auto& group:s.groups){Vec3 closest{clampf(pos.x,group.bounds.mn.x,group.bounds.mx.x),clampf(pos.y,group.bounds.mn.y,group.bounds.mx.y),clampf(pos.z,group.bounds.mn.z,group.bounds.mx.z)};if(length2(closest-pos)>radius*radius)continue;
        for(int i:group.cells)if(s.items[i].health>0){const auto& box=defs[i].bounds;Vec3 nearestPoint{clampf(pos.x,box.mn.x,box.mx.x),clampf(pos.y,box.mn.y,box.mx.y),clampf(pos.z,box.mn.z,box.mx.z)};
            if(length(nearestPoint-pos)>radius)continue;
            bool exposed=box.contains(pos);const Vec3 size=box.size();
            // A closest corner lies on several neighbouring tile boundaries.
            // Grazing that corner can falsely treat the same exposed roof as
            // cover. Probe the outward side of each blast-facing facet instead,
            // inset from its edges; deeper physical layers still intersect the
            // intact layer in front of them in this unchanged pre-blast scene.
            for(int axis=0;axis<3&&!exposed;axis++){
                const float at=(&pos.x)[axis],low=(&box.mn.x)[axis],high=(&box.mx.x)[axis];
                const int side=at>high?1:at<low?-1:0;if(!side)continue;
                Vec3 sample;
                for(int j=0;j<3;j++){const float inset=std::min(.025f,(&size.x)[j]*.18f);(&sample.x)[j]=clampf((&pos.x)[j],(&box.mn.x)[j]+inset,(&box.mx.x)[j]-inset);}
                const float outside=clampf((&size.x)[axis]*.12f,.00002f,.015f);(&sample.x)[axis]=(side>0?high:low)+side*outside;
                const Vec3 delta=sample-pos;const float distance=length(delta);float hit;Vec3 normal;
                exposed=distance<.002f||!rayWorld(pos,delta/distance,std::max(0.f,distance-.001f),hit,normal);
            }
            if(exposed)targets.push_back(i);
        }
    }
    for(int i:targets){float dist=length(defs[i].bounds.center()-pos);float amount=damage*1.25f*(1-.55f*clampf(dist/radius,0,1));christmasStructureDamage(i,std::min(25000.f,amount),pos);}
    if(!targets.empty())christmasStructureSync(true);(void)owner;(void)weapon;
}
void Game::christmasStructureUpdate(float dt){
    auto& s=christmasStructures;if(mapIndex!=christmasMapId()||!std::isfinite(dt)||dt<0)return;dt=std::min(dt,.1f);s.sync+=dt;s.repair+=dt;s.assembly.age+=dt;s.navDelay=std::max(0.f,s.navDelay-dt);
    // Christmas bots follow their authored shelter route. Collision holes are
    // immediately visible to that movement, without baking a huge generic grid.
    s.navDirty=false;
    if(net.isHost()){
        christmasStructureSync(false,s.repair>=15.f);
        if(s.outgoingAt>=s.outgoing.size()&&s.fullQueued){s.fullQueued=false;christmasStructureSync(true,true);}
    }else if(net.active()&&!s.ready&&s.repair>=3.f&&(s.assembly.received==0||s.assembly.age>10))christmasStructureSync(true,true);
}
void Game::christmasStructureSync(bool reliable,bool full){
    auto& s=christmasStructures;if(mapIndex!=christmasMapId()||!net.active()||s.items.empty())return;
    if(!net.isHost()){
        if(full){net.sendThrowable("CQ "+std::to_string(s.epoch)+" "+std::to_string(s.turn)+" "+std::to_string(s.stageSerial)+" "+std::to_string(s.layout),true);s.repair=0;}return;
    }
    if(full){
        s.repair=0;
        if(s.outgoingAt<s.outgoing.size())s.fullQueued=true;
        else{
            std::vector<unsigned char> bytes;bytes.reserve(s.items.size());const auto& defs=christmasStructureLayout();for(size_t i=0;i<s.items.size();i++)bytes.push_back(durability(s.items[i].health,defs[i].health));
            std::string packed=christmasStructureEncode(bytes);const int parts=(int)((packed.size()+559)/560);s.outgoing.clear();s.outgoingAt=0;
            for(int n=0;n<parts;n++){std::ostringstream out;out<<"CB "<<s.epoch<<' '<<s.turn<<' '<<s.stageSerial<<' '<<s.layout<<' '<<s.revision<<' '<<s.items.size()<<' '<<parts<<' '<<n<<' '<<packed.substr(n*560,560);s.outgoing.push_back(out.str());}
        }
    }
    if(s.sync<.08f||net.reliablePendingMax()>24)return;s.sync=0;
    int budget=2;
    if(s.outgoingAt<s.outgoing.size()){net.sendThrowable(s.outgoing[s.outgoingAt++],true);--budget;}
    while(!s.dirty.empty()&&budget>0){
        --budget;
        std::ostringstream out;size_t count=std::min(size_t(48),s.dirty.size());out<<"CD "<<s.epoch<<' '<<s.turn<<' '<<s.stageSerial<<' '<<s.layout<<' '<<s.revision<<' '<<count;
        for(size_t j=0;j<count;j++){int i=*s.dirty.begin();s.dirty.erase(s.dirty.begin());out<<' '<<i<<' '<<(int)durability(s.items[i].health,christmasStructureLayout()[i].health);}net.sendThrowable(out.str(),true);
    }
    // Keep a complete large-world baseline below reliable-queue capacity.
    while(budget>0&&s.outgoingAt<s.outgoing.size()){--budget;net.sendThrowable(s.outgoing[s.outgoingAt++],true);}
    (void)reliable;
}
bool Game::christmasStructureRead(int sender,const std::string& line){
    auto& s=christmasStructures;if(mapIndex!=christmasMapId()||!net.active()||line.size()>700)return false;
    std::istringstream in(line);std::string tag,extra;int epoch,turn,stageSerial;unsigned layout;
    if(!(in>>tag>>epoch>>turn>>stageSerial>>layout)||layout!=s.layout||epoch<0||turn<0||turn>100000||stageSerial<0||stageSerial>1000000)return false;
    if(epoch!=s.epoch||turn!=s.turn||stageSerial!=s.stageSerial){
        if(!net.isHost()&&sender==0&&(tag=="CB"||tag=="CD")&&epoch>=s.epoch&&epoch<=std::max(s.epoch+1,pvpm.epoch)&&(epoch>s.epoch||turn>s.turn||(turn==s.turn&&stageSerial>s.stageSerial))&&s.deferred.size()<512){
            if(std::find(s.deferred.begin(),s.deferred.end(),line)==s.deferred.end())s.deferred.push_back(line);return true;
        }return false;
    }
    if(tag=="CQ"&&net.isHost()){
        if(in>>extra||!net.findById(sender))return false;auto found=s.requests.find(sender);if(found!=s.requests.end()&&gameTime-found->second<2)return true;s.requests[sender]=gameTime;christmasStructureSync(true,true);return true;
    }
    if(tag=="CR"&&net.isHost()){
        int life,request,index,weapon;Vec3 ro,rd;if(!(in>>life>>request>>index>>weapon>>ro.x>>ro.y>>ro.z>>rd.x>>rd.y>>rd.z)||in>>extra)return false;return christmasStructureShot(sender,life,request,index,weapon,ro,rd);
    }
    if(net.isHost()||sender!=0)return false;
    unsigned rev;if(!(in>>rev)||rev>100000000)return false;
    if(tag=="CD"){
        int count;if(!(in>>count)||count<1||count>48)return false;std::vector<std::pair<int,int>> updates;std::set<int> unique;
        for(int n=0;n<count;n++){int i,byte;if(!(in>>i>>byte)||i<0||i>=(int)s.items.size()||byte<0||byte>255||!unique.insert(i).second)return false;updates.push_back({i,byte});}
        if(in>>extra)return false;for(auto change:updates)christmasStructureApply(change.first,restored((unsigned char)change.second,christmasStructureLayout()[change.first].health),rev,s.ready);return true;
    }
    if(tag!="CB")return false;int total,parts,part;std::string packed;
    if(!(in>>total>>parts>>part>>packed)||in>>extra||total!=(int)s.items.size()||total<1||total>CHRISTMAS_STRUCTURE_LIMIT||parts<1||parts>256||part<0||part>=parts||packed.empty()||packed.size()>560)return false;
    auto& a=s.assembly;if(a.epoch==epoch&&a.turn==turn&&a.stageSerial==stageSerial&&rev<a.revision)return false;
    if(a.epoch!=epoch||a.turn!=turn||a.stageSerial!=stageSerial||rev>a.revision||a.text.empty()){
        a=ChristmasStructureAssembly();a.epoch=epoch;a.turn=turn;a.stageSerial=stageSerial;a.layout=layout;a.revision=rev;a.total=total;a.parts=parts;a.text.resize(parts);
    }
    if(a.parts!=parts||a.total!=total)return false;
    if(!a.text[part].empty()&&a.text[part]!=packed)return false;
    if(a.text[part].empty()){a.text[part]=packed;a.received++;}
    if(a.received<parts)return true;
    std::string complete;for(const auto& text:a.text)complete+=text;std::vector<unsigned char> bytes;
    if(!christmasStructureDecode(complete,s.items.size(),bytes))return false;
    // Commit only a complete, validated generation. Later cell deltas survive
    // an older baseline. Only authored doors and barricades can be rebuilt.
    const auto& defs=christmasStructureLayout();for(size_t i=0;i<bytes.size();i++)if(s.items[i].seq<=rev){
        float hp=restored(bytes[i],defs[i].health);if(hp<s.items[i].health-.001f||((defs[i].kind==CHS_BARRICADE||defs[i].kind==CHS_DOOR)&&hp>s.items[i].health+.001f))christmasStructureApply((int)i,hp,rev,false);
    }
    s.revision=std::max(s.revision,rev);s.ready=true;s.repair=0;return true;
}
