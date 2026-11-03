#include "game.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace {
float durability(int kind){switch(kind){case HD_DOOR:return 140;case HD_GLASS:return 25;case HD_POWDER:return 40;case HD_LAMP:return 20;case HD_ALARM:return 35;case HD_GENERATOR:return 100;default:return 50;}}
bool electronic(int kind){return kind==HD_LAMP||kind==HD_ALARM||kind==HD_GENERATOR;}
Vec3 midpoint(const HuntFixture& f){return f.pos+Vec3(0,f.size.y*.5f,0);}
bool sane(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&length2(p)<1e8f;}
bool power(const std::vector<HuntFixture>& fixtures,const HuntWorld& world,int group,float time){
    for(size_t i=0;i<fixtures.size();i++)if(fixtures[i].group==group&&fixtures[i].kind==HD_GENERATOR){const auto& s=world.items[i];if(!s.on||s.broken||s.disabledUntil>time)return false;}return true;
}
}
void Game::huntWorldReset(){
    const auto previous=huntWorld;huntWorld=HuntWorld();huntWorld.map=mapIndex;huntWorld.epoch=hunt.epoch;
    if(!huntOn())return;
    const auto& fixtures=huntFixtures(mapIndex);huntWorld.items.resize(fixtures.size());
    for(size_t i=0;i<fixtures.size();i++){
        auto& item=huntWorld.items[i];const auto& f=fixtures[i];item.health=durability(f.kind);
        if(f.kind==HD_DOOR||f.kind==HD_GLASS){
            if(previous.map==mapIndex&&i<previous.items.size()&&previous.items[i].collider>=0&&previous.items[i].collider<(int)colliders.size())item.collider=previous.items[i].collider;
            else{item.collider=(int)colliders.size();colliders.push_back(huntFixtureBounds(f));}
        }
        if(f.kind==HD_LAMP){
            if(previous.map==mapIndex&&i<previous.items.size()&&previous.items[i].lamp>=0&&previous.items[i].lamp<(int)lamps.size())item.lamp=previous.items[i].lamp;
            else{item.lamp=(int)lamps.size();lamps.push_back({f.pos+Vec3(0,2.3f,0),{.6f,.85f,1.2f}});}
        }
    }
    huntWorldRefreshCollision();
}
void Game::huntWorldStop(){
    std::vector<int> boxes,lights;
    for(const auto& item:huntWorld.items){if(item.collider>=0&&item.collider<(int)colliders.size())boxes.push_back(item.collider);if(item.lamp>=0&&item.lamp<(int)lamps.size())lights.push_back(item.lamp);}
    std::sort(boxes.rbegin(),boxes.rend());boxes.erase(std::unique(boxes.begin(),boxes.end()),boxes.end());
    std::sort(lights.rbegin(),lights.rend());lights.erase(std::unique(lights.begin(),lights.end()),lights.end());
    for(int i:boxes)colliders.erase(colliders.begin()+i);for(int i:lights)lamps.erase(lamps.begin()+i);
    huntWorld=HuntWorld();if(!boxes.empty())buildCollisionGrid();
}
void Game::huntWorldRefreshCollision(){
    if(!huntOn())return;const auto& fixtures=huntFixtures(mapIndex);
    for(size_t i=0;i<fixtures.size()&&i<huntWorld.items.size();i++){
        const auto& f=fixtures[i];const auto& item=huntWorld.items[i];
        if(item.collider>=0&&item.collider<(int)colliders.size())colliders[item.collider]=huntFixtureSolid(f,item.open,item.broken)?huntFixtureBounds(f):AABB{f.pos+Vec3(-.01f,-50,-.01f),f.pos+Vec3(.01f,-49.99f,.01f)};
    }
    buildCollisionGrid();
}
int Game::huntWorldRay(const Vec3& origin,const Vec3& direction,float range,float& distance)const{
    distance=range;if(!huntOn()||!sane(origin)||!sane(direction)||!std::isfinite(range)||range<=0)return -1;
    const auto& fs=huntFixtures(mapIndex);int hit=-1;
    for(size_t i=0;i<fs.size()&&i<huntWorld.items.size();i++){
        const auto& s=huntWorld.items[i];if(s.broken||s.used||(fs[i].kind==HD_DOOR&&s.open))continue;
        if(fs[i].kind==HD_SUPPLY||fs[i].kind==HD_MEDICAL)continue;
        float t=0,end=0;if(rayAABB(origin,direction,huntFixtureBounds(fs[i]),t,end)&&t>=0&&t<distance){distance=t;hit=(int)i;}
    }
    for(size_t i=0;i<hunt.traps.size();i++)if(hunt.traps[i].armed){const auto& p=hunt.traps[i].pos;float t=0,end=0;if(rayAABB(origin,direction,{p+Vec3(-.28f,.02f,-.28f),p+Vec3(.28f,.22f,.28f)},t,end)&&t>=0&&t<distance){distance=t;hit=(int)fs.size()+(int)i;}}
    return hit;
}
bool Game::huntWorldUse(int id,int index,int request){
    if(!huntOn()||(net.active()&&!net.isHost())||!hunt.live(id)||hunt.phase==HUNT_FINISHED||request<=0||request>10000000||request<=huntWorld.requests[id])return false;
    const auto& fs=huntFixtures(mapIndex);if(index<0||index>=(int)fs.size()||index>=(int)huntWorld.items.size())return false;
    const auto* actor=hunt.find(id);if(!actor|| (hunt.hunter(id)&&hunt.phase==HUNT_PREPARATION))return false;
    const auto& f=fs[index];auto& item=huntWorld.items[index];const Vec3 eye=actor->pos+Vec3(0,1.5f,0),target=midpoint(f),delta=target-eye;float cover=0;Vec3 n;
    if(item.broken||item.used||length(actor->pos-f.pos)>2.7f||std::fabs(actor->pos.y-f.pos.y)>1.3f||
        (length(delta)>.3f&&rayWorld(eye,normalize(delta),length(delta)-.25f,cover,n)))return false;
    if(electronic(f.kind)&&(item.disabledUntil>hunt.clock||!power(fs,huntWorld,f.group,hunt.clock)&&f.kind!=HD_GENERATOR))return false;
    bool changed=false;
    if(f.kind==HD_SUPPLY||f.kind==HD_MEDICAL){if(hunt.hunter(id)||!huntAddSupply(id,f.kind==HD_MEDICAL?1:0))return false;item.used=true;changed=true;}
    else if(f.kind==HD_DOOR){
        // A closing door never shoves a capsule into a wall or damages its occupant.
        if(item.open){const AABB bounds=huntFixtureBounds(f);for(const auto& p:hunt.players)if(hunt.participant(p.id)&&p.pos.x>bounds.mn.x-.4f&&p.pos.x<bounds.mx.x+.4f&&p.pos.z>bounds.mn.z-.4f&&p.pos.z<bounds.mx.z+.4f&&p.pos.y<bounds.mx.y&&p.pos.y+1.8f>bounds.mn.y)return false;}
        item.open=!item.open;changed=true;hunt.evidenceAt(id,HUNT_NOISE_DEVICE,f.pos,8);
    }else if(f.kind==HD_GENERATOR){item.on=!item.on;changed=true;hunt.evidenceAt(id,HUNT_NOISE_DEVICE,f.pos,10);}
    else if(f.kind==HD_ALARM){if(!item.on||item.disabledUntil>hunt.clock)return false;item.disabledUntil=hunt.clock+18;changed=true;hunt.evidenceAt(id,HUNT_NOISE_DEVICE,f.pos,10);audio.playAt(SND_WAVE_START,f.pos,cameraPos(),cameraRight(),.45f,.85f);}
    if(!changed)return false;
    huntWorld.requests[id]=request;item.seq++;huntWorld.sequence++;hunt.dirty=true;
    if(f.kind==HD_DOOR)huntWorldRefreshCollision();
    huntWorldSync(true);return true;
}
bool Game::huntWorldUseNearby(){
    if(!huntOn()||!hunt.live(gunshipLocalId()))return false;
    const auto& fs=huntFixtures(mapIndex);int candidate=-1;float nearest=2.65f;
    for(size_t i=0;i<fs.size()&&i<huntWorld.items.size();i++){
        const auto& f=fs[i];const auto& s=huntWorld.items[i];if(s.used||s.broken||f.kind==HD_GLASS||f.kind==HD_LAMP||f.kind==HD_POWDER)continue;
        const Vec3 offset=midpoint(f)-cameraPos();float d=length(player.pos-f.pos);
        if(d<nearest&&dot(normalize(offset),cameraForward(false))>.4f){nearest=d;candidate=(int)i;}
    }
    if(candidate<0)return false;
    const int id=gunshipLocalId(),request=++huntNet.worldRequest;
    if(net.active()&&!net.isHost()){std::ostringstream out;out<<"MI HO "<<hunt.epoch<<' '<<airLife(id)<<' '<<request<<' '<<candidate;net.sendModeInput(out.str());return true;}
    return huntWorldUse(id,candidate,request);
}
bool Game::huntWorldHit(int owner,int index,float damage){
    if(!huntOn()||(net.active()&&!net.isHost())||!hunt.fighting()||!hunt.live(owner)||!std::isfinite(damage)||damage<=0)return false;
    const auto& fs=huntFixtures(mapIndex);
    if(index>=(int)fs.size()){
        int trap=index-(int)fs.size();if(trap<0||trap>=(int)hunt.traps.size()||!hunt.traps[trap].armed)return false;
        hunt.traps[trap].armed=false;hunt.dirty=true;return true;
    }
    if(index<0||index>=(int)huntWorld.items.size())return false;
    const auto& f=fs[index];auto& item=huntWorld.items[index];if(item.broken||item.used||f.kind==HD_SUPPLY||f.kind==HD_MEDICAL)return false;
    item.health=std::max(0.f,item.health-std::min(damage,500.f));item.seq++;huntWorld.sequence++;
    if(item.health<=0){
        item.broken=true;item.open=true;item.on=false;hunt.evidenceAt(owner,HUNT_NOISE_DEVICE,f.pos,10);
        if(f.kind==HD_DOOR||f.kind==HD_GLASS)huntWorldRefreshCollision();
        if(f.kind==HD_POWDER){
            const Vec3 at=f.pos+Vec3(0,.5f,0);explodeFx(at,4.5f);audio.playAt(SND_EXPLOSION,at,cameraPos(),cameraRight(),.7f,.9f);
            for(const auto& p:hunt.players)if(hunt.participant(p.id)){const Vec3 target=p.pos+Vec3(0,.8f,0),delta=target-at;const float d=length(delta);float t=0;Vec3 normal;
                if(d<4.5f&&(!rayWorld(at,normalize(delta),std::max(.01f,d-.1f),t,normal)))pvpDamage(-1,p.id,100*(1-d/4.5f),false,at,-2);}
        }else audio.playAt(f.kind==HD_GLASS?SND_IMPACT_CONCRETE:SND_IMPACT_METAL,midpoint(f),cameraPos(),cameraRight(),.65f,f.kind==HD_GLASS?1.7f:.8f);
    }
    huntWorldSync(true);return true;
}
void Game::huntWorldUpdate(float dt){
    if(!huntOn())return;if(huntWorld.map!=mapIndex||huntWorld.epoch!=hunt.epoch)huntWorldReset();
    if(!std::isfinite(dt)||dt<0)return;const bool authority=!net.active()||net.isHost();const auto& fs=huntFixtures(mapIndex);
    if(authority&&hunt.empReady>huntWorld.lastEmp&&hunt.empReady-hunt.clock>hunt.rules.empCooldown-.5f){
        huntWorld.lastEmp=hunt.empReady;const auto* h=hunt.find(hunt.hunterId);
        if(h)for(size_t i=0;i<fs.size();i++)if(electronic(fs[i].kind)&&length(fs[i].pos-h->pos)<=hunt.rules.empRadius){huntWorld.items[i].disabledUntil=hunt.clock+hunt.rules.empSeconds;huntWorld.items[i].seq++;huntWorld.sequence++;}
        huntWorldSync(true);
    }
    for(size_t i=0;i<fs.size()&&i<huntWorld.items.size();i++){
        const auto& s=huntWorld.items[i];if(s.lamp<0||s.lamp>=(int)lamps.size())continue;
        const bool enabled=!s.broken&&s.on&&s.disabledUntil<=hunt.clock&&power(fs,huntWorld,fs[i].group,hunt.clock);
        lamps[s.lamp].color=enabled?Vec3(.6f,.85f,1.2f):Vec3();
    }
    huntWorld.sync+=dt;if(authority)huntWorldSync(false);
    if(authority){unsigned signature=(unsigned)hunt.traps.size();for(const auto& trap:hunt.traps)signature=signature*16777619u^(unsigned)(trap.id*2+(trap.armed?1:0)+(int)trap.disabledUntil*31);if(signature!=huntWorld.trapSignature){huntWorld.trapSignature=signature;huntWorldSync(true);}}
    huntAudioUpdate(dt);
}
void Game::huntWorldSync(bool reliable,int recipient){
    if(!huntOn()||!net.active()||!net.isHost()||(!reliable&&huntWorld.sync<.65f))return;huntWorld.sync=0;
    const int sequence=++huntWorld.sequence;
    for(const auto& peer:net.players())if(!peer.local&&(!recipient||peer.id==recipient)){
        std::vector<HuntTrap> visible;
        const auto* viewer=hunt.find(peer.id);
        if(viewer)for(const auto& trap:hunt.traps){
            if(hunt.hunter(peer.id)&&(length(trap.pos-viewer->pos)>60||!lineOfSight(viewer->pos+Vec3(0,1.6f,0),trap.pos+Vec3(0,.15f,0))))continue;
            visible.push_back(trap);
        }
        for(const auto& line:huntWorldPackets(hunt.epoch,sequence,huntWorld,visible))net.sendHunt(line,reliable,peer.id);
    }
}
std::vector<std::string> huntWorldPackets(int epoch,int sequence,const HuntWorld& world,const std::vector<HuntTrap>& traps){
    std::vector<std::string> result;std::ostringstream out;out<<"HW "<<epoch<<' '<<sequence<<' '<<world.items.size();
    for(const auto& s:world.items)out<<' '<<s.seq<<' '<<(s.used?1:0)+(s.open?2:0)+(s.broken?4:0)+(s.on?8:0)<<' '<<(int)std::ceil(s.health)<<' '<<(int)std::ceil(s.disabledUntil*1000);
    result.push_back(out.str());const int count=std::min(32,(int)traps.size());
    for(int offset=0;offset<std::max(1,count);offset+=8){std::ostringstream part;const int size=std::min(8,count-offset);part<<"HJ "<<epoch<<' '<<sequence<<' '<<count<<' '<<offset<<' '<<size;
        for(int i=offset;i<offset+size;i++){const auto& t=traps[i];part<<' '<<t.id<<' '<<t.owner<<' '<<(int)std::round(t.pos.x*100)<<' '<<(int)std::round(t.pos.y*100)<<' '<<(int)std::round(t.pos.z*100)<<' '<<(t.armed?1:0)<<' '<<(int)std::ceil(t.disabledUntil*1000);}result.push_back(part.str());}
    return result;
}
bool huntWorldDecode(HuntWorld& world,std::vector<HuntTrap>& traps,int expectedEpoch,const std::string& line){
    if(line.size()>900)return false;
    std::istringstream in(line);std::string tag,extra;int epoch,sequence,count;
    if(!(in>>tag>>epoch>>sequence>>count)||epoch!=expectedEpoch||sequence<0||sequence>1000000)return false;
    if(tag=="HJ"){
        int offset,size;if(!(in>>offset>>size)||count<0||count>32||offset<0||offset>count||size<0||size>8||offset+size>count||sequence<=world.trapSeen||sequence<world.trapPending)return false;
        std::vector<HuntTrap> fragment(size);
        for(auto& t:fragment){int x,y,z,armed,disabled;if(!(in>>t.id>>t.owner>>x>>y>>z>>armed>>disabled)||t.id<=0||t.id>100000||t.owner<=0||t.owner>100000||x< -100000||x>100000||y< -1000||y>10000||z< -100000||z>100000||(armed!=0&&armed!=1)||disabled<0||disabled>7200000)return false;t.pos={x*.01f,y*.01f,z*.01f};t.armed=armed!=0;t.disabledUntil=disabled*.001f;}
        if(in>>extra)return false;
        if(sequence>world.trapPending){world.trapPending=sequence;world.incomingTraps.assign(count,HuntTrap());world.incomingPresent.assign(count,false);}
        if((int)world.incomingTraps.size()!=count)return false;
        // Duplicate/malformed fragments cannot partly overwrite the live world.
        auto candidate=world.incomingTraps;auto present=world.incomingPresent;
        for(int i=0;i<size;i++){candidate[offset+i]=fragment[i];present[offset+i]=true;}
        for(int i=0;i<count;i++)if(present[i])for(int j=0;j<i;j++)if(present[j]&&candidate[i].id==candidate[j].id)return false;
        world.incomingTraps=std::move(candidate);world.incomingPresent=std::move(present);
        if(std::find(world.incomingPresent.begin(),world.incomingPresent.end(),false)==world.incomingPresent.end()){traps=world.incomingTraps;world.trapSeen=sequence;}
        return true;
    }
    if(tag!="HW"||sequence<=world.seen||count!=(int)world.items.size()||count>16)return false;
    std::vector<HuntWorldItem> incoming(count);
    for(auto& s:incoming){int flags,health,disabled;if(!(in>>s.seq>>flags>>health>>disabled)||s.seq<0||s.seq>1000000||flags<0||flags>15||health<0||health>200||disabled<0||disabled>7200000)return false;s.used=(flags&1)!=0;s.open=(flags&2)!=0;s.broken=(flags&4)!=0;s.on=(flags&8)!=0;s.health=(float)health;s.disabledUntil=disabled*.001f;}
    if(in>>extra)return false;
    for(size_t i=0;i<incoming.size();i++){auto& old=world.items[i];auto& s=incoming[i];if(s.seq<old.seq)continue;s.collider=old.collider;s.lamp=old.lamp;old=s;}
    world.seen=sequence;world.sequence=sequence;return true;
}
bool Game::huntWorldRead(int sender,const std::string& line){
    if(!huntOn()||!net.active()||net.isHost()||sender!=0)return false;
    if(huntWorld.map!=mapIndex||huntWorld.epoch!=hunt.epoch)huntWorldReset();
    const auto previous=huntWorld.items;const bool seen=huntWorld.seen>=0;
    if(!huntWorldDecode(huntWorld,hunt.traps,hunt.epoch,line))return false;
    const auto& fs=huntFixtures(mapIndex);bool collision=false;
    for(size_t i=0;i<huntWorld.items.size();i++){const auto& old=previous[i];const auto& s=huntWorld.items[i];collision=collision||s.open!=old.open||s.broken!=old.broken;
        if(seen&&s.broken&&!old.broken){
            if(fs[i].kind==HD_POWDER){explodeFx(fs[i].pos+Vec3(0,.5f,0),4.5f);audio.playAt(SND_EXPLOSION,fs[i].pos,cameraPos(),cameraRight(),.7f,.9f);}
            else audio.playAt(fs[i].kind==HD_GLASS?SND_IMPACT_CONCRETE:SND_IMPACT_METAL,midpoint(fs[i]),cameraPos(),cameraRight(),.6f,1.1f);
        }
    }
    if(collision)huntWorldRefreshCollision();return true;
}
