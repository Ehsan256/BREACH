#include "unity_presentation.h"
#include "models.h"
#include "mapdef.h"
#include "extraction_assets.h"
#include <mutex>
#include <sstream>
#include <map>

bool unityPoseHand(int,Mat4&);
bool unityHeldProp(int,Mat4&);
bool unityHandMesh(int,const Vertex*&,int&,const uint32_t*&,int&);
bool unityEnemyMesh(int,const Vertex*&,int&,const uint32_t*&,int&);
int unityEnemySurface(int);
#include "unity_preview.h"
#include "game.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace {
std::unique_ptr<Game> session;
double accumulator = 0;
uint32_t tick = 0;
std::string assetRoot;
std::mutex audioMutex;
struct CpuGeometry { std::vector<Vertex> vertices;std::vector<uint32_t> indices;uint32_t tick=~0u; };
std::map<int,CpuGeometry> dynamicGeometry;

constexpr double step = 1.0 / 120.0;
}

struct BreachPreviewBridge {
    static void init(Game& g, int map) {
        g_set = Settings();
        settingsDefaultKeys();
        g.mapIndex = map;
        g.gameMode = MODE_PRACTICE;
        g.mute = true;
        g.hostilesEnabled = false;
        g.buildLevel(); // headless Mesh::upload is a no-op; collision/nav use CPU data
        g.resetGame();
        g.applyDifficulty();
        g.state = ST_PLAY;
        g.fovNow = g_set.fov;
        g.clearGameplayInput();
        g.updateViewmodel(0);
        g.fx.groundFn=[](void* context,float x,float z,float y){return static_cast<Game*>(context)->groundHeightAt(x,z,.02f,y);};g.fx.groundCtx=&g;
        g.vmFx.groundFn=g.fx.groundFn;g.vmFx.groundCtx=&g;
    }
    static void input(Game& g, const BreachPreviewInput& in) {
        for (int i = 0; i < ACT_COUNT; ++i) {
            int vk = g_set.key[i];
            bool down = (in.buttons & (1u << i)) != 0;
            g.inputKey(vk, down, down && g.keys[vk]);
        }
        {bool down=(in.buttons&(1u<<19))!=0;g.inputKey('E',down,down&&g.keys['E']);}
        {bool down=(in.buttons&(1u<<20))!=0;g.inputKey('F',down,down&&g.keys['F']);}
        const int extraKeys[6]={'U','O',VK_UP,VK_DOWN,VK_RETURN,VK_TAB};
        for(int i=0;i<6;i++){bool down=(in.buttons&(1u<<(21+i)))!=0;g.inputKey(extraKeys[i],down,down&&g.keys[extraKeys[i]]);}
        g.mouseDX += in.mouse_dx;
        g.mouseDY += in.mouse_dy;
    }
    static void advance(Game& g) {
        g.frameTime=(float)step;
        if(g.netAutoDeploy&&g.net.status()==NET_READY){g.netAutoDeploy=false;g.deploy();}
        g.clicked=g.mousePressed[0];
        g.update((float)step);
        for(auto& e:g.enemies)enemyAnimUpdate(e,(float)step,g.gameTime);
        if(g.remoteGeneration!=g.net.generation){g.remoteAnimations.clear();g.remoteGeneration=g.net.generation;}
        for(auto it=g.remoteAnimations.begin();it!=g.remoteAnimations.end();)if(!g.net.findById(it->first))it=g.remoteAnimations.erase(it);else ++it;
        for(auto& p:g.net.players())if(!p.local){auto& actor=g.remoteAnimations[p.id];
            actor.pos=Vec3(p.rx,p.ry,p.rz);actor.yaw=p.rYaw;actor.alive=p.alive;actor.health=p.health;
            actor.deathTime=p.alive?0:actor.deathTime+(float)step;actor.operatorId=p.skin;actor.operatorWeapon=p.weapon;actor.passive=true;actor.seed=p.id+.37f;
            enemyAnimUpdate(actor,(float)step,g.gameTime);
            if(actor.animSteps!=actor.animStepsHeard){actor.animStepsHeard=actor.animSteps;if(p.alive&&length2(actor.pos-g.player.pos)<625)
                g.audio.playAt(SND_ENEMY_STEP,actor.pos+Vec3(0,.08f,0),g.cameraPos(),g.cameraRight(),.2f);}}


        ++g.frameNo;
        std::memset(g.pressed, 0, sizeof(g.pressed));
        std::memset(g.mousePressed, 0, sizeof(g.mousePressed));
        g.clicked=false;
        ++tick;
    }
    static bool select(Game& g, int weapon) {
        if (weapon < 0 || weapon >= WEAPON_COUNT) return false;
        // Visual inspection can exercise all four operator signature weapons.
        if(g.net.active()&&!operatorCanUseWeapon(weapon,g_set.skin))return false;
        if (isSignatureWeapon(weapon)) g_set.skin = weapon - W_SPECTRE;
        g.switchWeapon(weapon);
        return true;
    }
    static void weaponSnapshot(const Game& g, BreachPreviewWeapon& out) {
        out = {};
        out.abi = 1; out.weapon = g.curWeapon;
        const auto& w = g.weapons[g.curWeapon];
        out.magazine = w.mag; out.reserve = w.reserve;
        out.flags = (g.vm.drawMag ? 1u : 0u) | (w.reloading ? 2u : 0u);
        std::memcpy(out.model, g.vm.model.m, sizeof(out.model));
        std::memcpy(out.magazine_model, g.vm.magM.m, sizeof(out.magazine_model));
        Vec3 delta(0,0,g.vm.slideBack), rotation;
        if (g.curWeapon == 2) delta = Vec3();
        if (g.curWeapon == 3) { delta = Vec3(0,0,g.vm.boltBack*.10f); rotation.z = g.vm.boltRot*1.25f; }
        if (g.curWeapon == 5) delta = Vec3(0,0,g.vm.pumpBack*.14f);
        if (g.curWeapon == 6) { delta = Vec3(); rotation.x = -g.vm.boltRot*.55f; }
        out.action_delta[0]=delta.x;out.action_delta[1]=delta.y;out.action_delta[2]=delta.z;
        out.action_rotation[0]=rotation.x;out.action_rotation[1]=rotation.y;out.action_rotation[2]=rotation.z;
        out.muzzle[0]=g.vm.muzzleV.x;out.muzzle[1]=g.vm.muzzleV.y;out.muzzle[2]=g.vm.muzzleV.z;
        out.view_fov=g_set.vmFov;out.flash=g.vmFlash;out.ads=g.adsT;
    }
    static bool configure(Game& g,int mode,int difficulty,int skin) {
        if(mode<0||mode>=MODE_COUNT||difficulty<0||difficulty>=DIFF_COUNT||skin<0||skin>=SKIN_COUNT)return false;
        if(mode==MODE_EXTRACTION && std::string(mapDef(g.mapIndex).key)!="blackwater")return false;
        g.gameMode=(GameMode)mode;g.difficulty=(Difficulty)difficulty;g_set.skin=skin;
        g.hostilesEnabled=mode!=MODE_PRACTICE;g.deploy();dynamicGeometry.clear();return true;
    }
    static void frame(const Game& g,BreachFrame& f) {
        f={};f.abi=1;f.tick=tick;f.map=g.mapIndex;f.mode=g.gameMode;f.state=g.state;
        f.score=g.score;f.kills=g.kills;f.wave=g.wave;f.enemies=g.aliveEnemies();f.players=g.net.peerCount();
        f.netRole=g.net.role();f.netStatus=g.net.status();f.localId=g.net.myId();f.team=g.net.myTeam();
        f.health=g.player.health;f.armor=g.player.armor;f.time=g.gameTime;f.hitmarker=g.hitmarker;
        f.damageFlash=g.player.damageFlash;f.flashBlind=g.flashBlind;f.grenades=g.grenades;f.headshots=g.headshots;
    }
    static int draws(Game& g,BreachDraw* output,int capacity,int space) {
        std::vector<BreachDraw> draws;
        auto add=[&](int key,int mesh,int material,int flags,const Mat4& model,Vec3 color){
            BreachDraw d{};d.key=key;d.mesh=mesh;d.material=material;d.flags=flags;
            std::memcpy(d.model,model.m,64);d.color[0]=color.x;d.color[1]=color.y;d.color[2]=color.z;d.color[3]=1;draws.push_back(d);
        };
        if(space) {for(int side=0;side<2;side++){Mat4 glove;if(!unityPoseHand(side,glove))continue;
            add(side*2+1,-side*2-1,300,1,glove,Vec3(1));add(side*2+2,-side*2-2,301,1,Mat4(),Vec3(1));}
            Mat4 held;if(unityHeldProp(0,held))add(10,300100+clampInt(g.grenadeType,0,2),9,0,held,Vec3(1));
            if(unityHeldProp(1,held))add(11,300103,9,0,held,Vec3(1));
            if(g.vm.knifeVis>0)for(int slot=0;slot<VMM_COUNT;slot++)add(20+slot,300140+slot,slot<3?8:300,0,g.vm.knifeM,Vec3(1));
        }
        else {
            auto actor=[&](const Enemy& e,int key){
                if(!e.alive&&e.deathTime>8)return;
                if(e.creature>=0){add(key*1024,200000+key,200+e.creature,1,Mat4::translation(e.pos)*Mat4::rotationY(e.yaw)*Mat4::scaling(Vec3(e.scale)),e.alive?Vec3(1):Vec3(.72f));
                    auto& geometry=dynamicGeometry[200000+key];if(geometry.tick!=tick){extractionSampleImported(e,g.gameTime,geometry.vertices,&geometry.indices);geometry.tick=tick;}return;}
                auto look=enemyLookForEnemy(e);if(e.operatorId>=0)applySkinLook(look,e.operatorId);int part=0;
                enemyEmitParts(e,g.gameTime,true,[&](const Mat4& matrix,int id){if(id==ENEMY_FLASH_ID)return;int slot=enemyMeshSlot(id);
                    add(key*1024+(++part),id,unityEnemySurface(id),0,matrix,look.col[clampInt(slot,0,SL_COUNT-1)]);});
            };
            for(size_t i=0;i<g.enemies.size();i++)actor(g.enemies[i],(int)i+1);
            for(auto& pair:g.remoteAnimations)actor(pair.second,512+pair.first);
            for(size_t i=0;i<g.grenadesList.size();i++){auto& item=g.grenadesList[i];if(item.alive)add(9000000+(int)i,300100+clampInt(item.type,0,2),9,0,Mat4::translation(item.pos)*Mat4::rotationX(g.gameTime*5),Vec3(1));}
            for(size_t i=0;i<g.casings.size();i++){auto& item=g.casings[i];if(length2(item.pos-g.player.pos)<576)add(9100000+(int)i,300110+clampInt(item.kind,0,4),9,0,Mat4::translation(item.pos)*Mat4::rotationX(item.rot.x)*Mat4::rotationY(item.rot.y)*Mat4::rotationZ(item.rot.z),Vec3(1));}
            for(size_t i=0;i<g.pickups.size();i++){auto& item=g.pickups[i];add(9200000+(int)i,300120+clampInt(item.type,0,3),3,0,Mat4::translation(item.pos+Vec3(0,.15f+std::sin(item.phase)*.04f,0))*Mat4::rotationY(item.phase*.3f),Vec3(1));}
            for(size_t i=0;i<g.eProjs.size();i++){auto& item=g.eProjs[i];add(9300000+(int)i,300150,0,0,Mat4::translation(item.pos)*Mat4::scaling(Vec3(item.kind==1?1.6f:1)),item.kind==0?Vec3(.3f,1,.16f):Vec3(1,.4f,.1f));}

        }
        if(output&&capacity<(int)draws.size())return -(int)draws.size();
        if(output&&!draws.empty())std::memcpy(output,draws.data(),draws.size()*sizeof(BreachDraw));return (int)draws.size();
    }
    static int effects(Game& g,BreachFx* out,int capacity,int space) {
        int count=0;const auto& system=space?g.vmFx:g.fx;
        for(const auto& p:system.ps){if(p.life<=0||p.delay>0)continue;if(count>=capacity)break;
            auto& f=out[count++];std::memcpy(f.position,&p.pos,12);std::memcpy(f.velocity,&p.vel,12);
            f.color[0]=p.color.x;f.color[1]=p.color.y;f.color[2]=p.color.z;f.color[3]=p.alpha*clampf(p.life/std::max(.001f,p.maxLife),0,1);
            float age=1-p.life/std::max(.001f,p.maxLife);f.size=lerpf(p.size0,p.size1,age);f.rotation=p.rot;f.streak=p.streak;f.kind=p.texKind+(p.additive?256:0)+(p.orient?512:0);
        }
        if(!space)for(const auto& d:g.fx.decals){if(d.life<=0||count>=capacity)continue;auto& f=out[count++];
            Vec3 p=d.pos+d.normal*.006f;std::memcpy(f.position,&p,12);std::memcpy(f.velocity,&d.normal,12);
            f.color[0]=d.color.x;f.color[1]=d.color.y;f.color[2]=d.color.z;f.color[3]=d.alpha*clampf(d.life/2,0,1);
            f.size=d.size*2;f.rotation=d.rot;f.streak=0;f.kind=1024+d.kind;}
        return count;
    }
    static int room(Game& g,int role,int port,const char* ip,const char* name) {
        if(port<1024||port>65535||role<0||role>2)return 0;
        g.net.leave();if(role==0)return 1;
        if(role==1){if(g.gameMode==MODE_PRACTICE)g.gameMode=MODE_SURVIVAL;
            if(!g.net.host(port,g.gameMode!=MODE_DEATHMATCH,g.mapIndex,name?name:"PLAYER"))return 0;
            g.net.setZombieMode(g.gameMode==MODE_EXTRACTION?2:g.gameMode==MODE_ZOMBIE?1:0);g.net.setLocalSkin(g_set.skin);g.hostilesEnabled=true;g.deploy();}
        else{if(!ip||!ip[0])return 0;g.netAutoDeploy=true;g.net.beginJoin(port,ip,name?name:"PLAYER");g.net.setLocalSkin(g_set.skin);}
        return 1;
    }
    static std::string text(Game& g,int kind) {
        std::ostringstream out;
        if(kind==0){for(auto& entry:g.feeds)if(entry.t>0)out<<entry.text<<"\n";}
        else if(kind==1){out<<g.net.statusText()<<"\n";for(auto& p:g.net.players())out<<p.id<<"  "<<p.name<<"  K "<<p.kills<<" / D "<<p.deaths<<"  "<<p.ping<<" ms\n";}
        else if(kind==2&&g.gameMode==MODE_EXTRACTION)out<<EX_CHAPTERS[clampInt(g.ex.stage,0,6)].objective;
        else if(kind==3&&g.upg.open){out<<"WEAPON UPGRADES   POINTS "<<g.score<<"\n";
            for(int w=0;w<WEAPON_COUNT;w++)if(operatorCanUseWeapon(w,g_set.skin))out<<(g.upg.sel==w?"> ":"  ")<<WEAPON_SHORT[w]<<"  LEVEL "<<g_upgLocal.lvl[w]<<"  COST "<<upgCost(w,g_upgLocal.lvl[w]+1)<<"\n";
            out<<(g.upg.sel==WEAPON_COUNT?"> ":"  ")<<"REFILL AMMO  "<<upgAmmoCost()<<"\n";
            out<<(g.upg.sel==WEAPON_COUNT+1?"> ":"  ")<<"ARMOR  "<<upgArmorCost()<<"\n";
            out<<"AUTO-UPGRADE "<<(g_set.autoUpgrade?"ON":"OFF")<<"\n"<<g.upg.msg;
        }
        else if(kind==5){if(g.gameMode==MODE_EXTRACTION&&g.ex.result)out<<(g.ex.result==1?"EXTRACTION COMPLETE":"MISSION FAILED");
            else if(g.matchOver)out<<(g.matchWon?"VICTORY":"DEFEAT");else if(g.pvpm.active&&g.pvpm.over)out<<"MATCH COMPLETE";
            else if(g.bossHp>0)out<<g.bossName<<"   "<<(int)g.bossHp<<" / "<<(int)g.bossMaxHp;}
        else if(kind==6)out<<"SELECTED "<<(g.grenadeType==0?"FRAG":g.grenadeType==1?"FLASH":"SMOKE")<<"  |  FRAG "<<g.grenades<<"  FLASH "<<g.flashGren<<"  SMOKE "<<g.smokeGren;

        return out.str();
    }
    static void destroy(Game& g){g.net.leave();g.audio.shutdown();}
    static int audioStart(Game& g){if(!g.audio.ready())g.audio.initOffline(true,true);g.mute=false;return g.audio.sampleRateHz();}
    static int audio(Game& g,float* output,int count){if(!g.audio.ready())return 0;thread_local std::vector<short> pcm;pcm.resize(count);g.audio.renderOffline(pcm.data(),count/2);for(int i=0;i<count;i++)output[i]=pcm[i]/32768.f;return count;}
    static void settings(Game& g,float sensitivity,float fov,float master,float sfx,float music,float voice){g_set.sens=clampf(sensitivity,.1f,5);g_set.fov=clampf(fov,60,110);
        g.audio.setMasterVolume(clampf(master,0,1));g.audio.setSfxVolume(clampf(sfx,0,1));g.audio.setMusicVolume(clampf(music,0,1));g.audio.setVoiceVolume(clampf(voice,0,1));}
    static void snapshot(const Game& g, BreachPreviewSnapshot& out) {
        const Vec3 p = g.player.pos, c = g.cameraPos(), f = g.cameraForward(), u = g.cameraUp();
        out = {BREACH_PREVIEW_ABI, tick, p.x,p.y,p.z, c.x,c.y,c.z,
               f.x,f.y,f.z, u.x,u.y,u.z, g.fovNow,
               (g.player.onGround ? 1u : 0u) | (g.player.crouched ? 2u : 0u) | (g.player.sprinting ? 4u : 0u)};
    }
};

static_assert(sizeof(BreachPreviewInput) == 12, "input ABI changed");
static_assert(sizeof(BreachPreviewSnapshot) == 64, "snapshot ABI changed");

uint32_t breach_preview_abi() { return BREACH_PREVIEW_ABI; }
int breach_preview_create(int32_t map) {
    if (session || map < 0 || map >= mapDefCount()) return 0;
    try {
        auto g = std::make_unique<Game>();
        BreachPreviewBridge::init(*g, map);
        session = std::move(g);
        accumulator = 0; tick = 0;
        return 1;
    } catch (...) { return 0; }
}
void breach_preview_destroy() { std::lock_guard<std::mutex> guard(audioMutex);if(session)BreachPreviewBridge::destroy(*session);session.reset();dynamicGeometry.clear();accumulator=0;tick=0; }
int breach_preview_step(float dt, const BreachPreviewInput* in, BreachPreviewSnapshot* out) {
    if (!session || !in || !out || !std::isfinite(dt) || dt < 0 ||
        !std::isfinite(in->mouse_dx) || !std::isfinite(in->mouse_dy)) return 0;
    try {
        BreachPreviewBridge::input(*session, *in);
        accumulator += std::min((double)dt, 0.25);
        while (accumulator + 1e-9 >= step) {
            BreachPreviewBridge::advance(*session);
            accumulator -= step;
        }
        BreachPreviewBridge::snapshot(*session, *out);
        return 1;
    } catch (...) { return 0; }
}

static_assert(sizeof(BreachPreviewWeapon) == 196, "weapon ABI changed");
int breach_preview_weapon(BreachPreviewWeapon* out, uint32_t size) {
    if (!session || !out || size != sizeof(*out)) return 0;
    BreachPreviewBridge::weaponSnapshot(*session,*out);
    return 1;
}
int breach_preview_select_weapon(int32_t weapon) {
    if (!session) return 0;
    try { return BreachPreviewBridge::select(*session,weapon) ? 1 : 0; }
    catch (...) { return 0; }
}

static_assert(sizeof(BreachVertex)==sizeof(Vertex),"vertex ABI");
static_assert(sizeof(BreachDraw)==96,"draw ABI");static_assert(sizeof(BreachFx)==56,"FX ABI");static_assert(sizeof(BreachFrame)==92,"frame ABI");
std::string unityAssetPath(const char* relative){return assetRoot.empty()?std::string():assetRoot+"/"+relative;}
int breach_asset_root(const char* root){if(!root||!(GetFileAttributesA(root)&FILE_ATTRIBUTE_DIRECTORY)||GetFileAttributesA(root)==INVALID_FILE_ATTRIBUTES)return 0;assetRoot=root;return 1;}
int breach_game_configure(int mode,int difficulty,int skin){if(!session)return 0;try{return BreachPreviewBridge::configure(*session,mode,difficulty,skin);}catch(...){return 0;}}
int breach_game_restart(){if(!session)return 0;try{BreachFrame f;BreachPreviewBridge::frame(*session,f);return BreachPreviewBridge::configure(*session,f.mode,1,g_set.skin);}catch(...){return 0;}}
int breach_game_frame(BreachFrame* out,uint32_t size){if(!session||!out||size!=sizeof(*out))return 0;BreachPreviewBridge::frame(*session,*out);return 1;}
int breach_scene_draws(BreachDraw* draws,int capacity,int view){if(!session||capacity<0)return 0;try{return BreachPreviewBridge::draws(*session,draws,capacity,view);}catch(...){return -1;}}
int breach_mesh_data(int id,BreachVertex* vertices,int vcap,uint32_t* indices,int icap,int* nv,int* ni){
 if(!session||!nv||!ni||vcap<0||icap<0)return 0;*nv=*ni=0;
 try{const Vertex* source=nullptr;const uint32_t* triangles=nullptr;bool found=false;
 if(id<0)found=unityHandMesh(id,source,*nv,triangles,*ni);
 else if(id>=300000&&id<300009){auto& geometry=dynamicGeometry[id];if(geometry.tick!=tick){Enemy e;e.creature=id-300000;extractionSampleImported(e,0,geometry.vertices,&geometry.indices);geometry.tick=tick;}
  source=geometry.vertices.data();*nv=(int)geometry.vertices.size();triangles=geometry.indices.data();*ni=(int)geometry.indices.size();found=*nv>0;
 }
 else if(id>=300100&&id<=300150){auto& geometry=dynamicGeometry[id];if(geometry.vertices.empty()){
  MeshBuilder b;Vec3 green(.2f,.28f,.13f),metal(.5f,.52f,.54f),brass(1,.65f,.2f);
  if(id>=300140&&id<300145){MeshBuilder parts[VMM_COUNT];buildViewKnife(parts);b=std::move(parts[id-300140]);}
  else if(id==300150)b.addSphere(Vec3(),Vec3(.06f),Vec3(1),12,8);
  else if(id>=300120&&id<300124){int type=id-300120;
   if(type==3){b.addRoundedBox(Vec3(),Vec3(.32f,.42f,.12f),.04f,green,3);for(int side:{-1,1})b.addRoundedBox(Vec3(side*.11f,.23f,0),Vec3(.065f,.18f,.055f),.015f,green,2);}
   else{Vec3 size=type==2?Vec3(.58f,.3f,.36f):Vec3(.36f,.18f,.24f);b.addRoundedBox(Vec3(),size,.025f,type==1?Vec3(.9f):green,3);
    for(int side:{-1,1})b.addBox(Vec3(side*size.x*.3f,0,size.z*.51f),Vec3(.035f,.07f,.012f),metal);
    b.addCapsule(Vec3(-.09f,size.y*.5f+.04f,0),Vec3(.09f,size.y*.5f+.04f,0),.015f,10,metal);
    if(type==1){b.addBox(Vec3(0,.011f,-size.z*.51f),Vec3(.12f,.035f,.01f),Vec3(.8f,.04f,.02f));b.addBox(Vec3(0,.011f,-size.z*.52f),Vec3(.035f,.12f,.01f),Vec3(.8f,.04f,.02f));}}
  }
  else if(id>=300110&&id<300115){int kind=id-300110;float radius=kind==2?.006f:kind==3?.018f:.004f;float length=kind==3?.05f:kind==4?.045f:.027f;
   b.addCylinderSmooth(Vec3(0,-length*.5f,0),radius,length,12,brass,.03f);b.addCylinderSmooth(Vec3(0,-length*.5f,0),radius*1.15f,.002f,12,brass,.03f);}
  else if(id==300103){for(int i=0;i<16;i++){float a=i*2*PI/16,z=(i+1)*2*PI/16;b.addCapsule(Vec3(std::cos(a)*.013f,std::sin(a)*.013f,0),Vec3(std::cos(z)*.013f,std::sin(z)*.013f,0),.0017f,6,metal);}b.addCapsule(Vec3(-.013f,0,0),Vec3(-.05f,0,0),.0015f,6,metal);}
  else{if(id==300100)b.addSphere(Vec3(),Vec3(.03f,.04f,.03f),green,16,10);else b.addCylinderSmooth(Vec3(0,-.055f,0),.027f,.11f,16,id==300101?Vec3(.7f,.72f,.7f):green,.1f);
   b.addBox(Vec3(.025f,.026f,0),Vec3(.006f,.07f,.013f),metal);b.addCylinderSmooth(Vec3(0,.038f,0),.011f,.017f,12,metal,.1f);}
  geometry.vertices=std::move(b.vertices);geometry.indices=std::move(b.indices);
 }
 source=geometry.vertices.data();*nv=(int)geometry.vertices.size();triangles=geometry.indices.data();*ni=(int)geometry.indices.size();found=*nv>0;
 }
 else if(id>=200000){auto it=dynamicGeometry.find(id);if(it!=dynamicGeometry.end()){source=it->second.vertices.data();*nv=(int)it->second.vertices.size();triangles=it->second.indices.data();*ni=(int)it->second.indices.size();found=*nv>0;}}
 else found=unityEnemyMesh(id,source,*nv,triangles,*ni);
 if(!found)return 0;if(!vertices&&!indices)return 1;if(!vertices||!indices||vcap<*nv||icap<*ni)return 0;
 std::memcpy(vertices,source,*nv*sizeof(Vertex));std::memcpy(indices,triangles,*ni*4);return 1;}catch(...){return 0;}
}
int breach_effects(BreachFx* output,int capacity,int space){if(!session||!output||capacity<0||capacity>8192)return 0;return BreachPreviewBridge::effects(*session,output,capacity,space);}
int breach_room(int role,int port,const char* ip,const char* name){if(!session)return 0;try{return BreachPreviewBridge::room(*session,role,port,ip,name);}catch(...){return 0;}}
int breach_text(int kind,char* out,int capacity){if(!session||!out||capacity<1)return 0;auto text=BreachPreviewBridge::text(*session,kind);int n=std::min((int)text.size(),capacity-1);std::memcpy(out,text.data(),n);out[n]=0;return n;}
int breach_audio_start(){std::lock_guard<std::mutex> guard(audioMutex);if(!session)return 0;try{return BreachPreviewBridge::audioStart(*session);}catch(...){return 0;}}
int breach_audio_rate(){return 44100;}
int breach_audio_read(float* out,int count){if(!out||count<2||count>131072||count%2)return 0;std::lock_guard<std::mutex> guard(audioMutex);if(!session)return 0;return BreachPreviewBridge::audio(*session,out,count);}
int breach_settings(float sens,float fov,float master,float sfx,float music,float voice){if(!session||!std::isfinite(sens)||!std::isfinite(fov)||!std::isfinite(master)||!std::isfinite(sfx)||!std::isfinite(music)||!std::isfinite(voice))return 0;BreachPreviewBridge::settings(*session,sens,fov,master,sfx,music,voice);return 1;}
