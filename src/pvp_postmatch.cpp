#include "game.h"
#include "phase4.h"
#include "hud_layout.h"
#include "pad.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

namespace {
bool available(int map,int mode,int current) {
    if(map<0||map>=mapDefCount())return false;
    if(mode==PVP_HUNT)return huntMapFor(map)!=nullptr;
    if (mode == PVP_INFECTION) return infectionMapSupported(map);
    const auto* rules=pvpRulesForMap(map);
    return (map==current||!mapDef(map).hidden)&&((rules&&rules->supports(mode))||(!rules&&map==current&&(mode==PVP_TDM||mode==PVP_FFA||mode==PVP_EVOLUTION||mode==PVP_KNIVES)));
}
const NetLobbyPlayer* localEntry(const PvpPostMatch& post,int id) {
    for(const auto& p:post.lobby.p)if(p.id==id)return &p;
    return nullptr;
}
}

PvpPostLayout pvpPostLayout(int w,int h) {
    PvpPostLayout l;l.ui=std::min(w/1280.f,h/720.f);
    l.w=1140*l.ui;l.h=650*l.ui;l.x=(w-l.w)*.5f;l.y=(h-l.h)*.5f;
    l.row=20*l.ui;l.tableY=l.y+152*l.ui;l.progY=l.y+316*l.ui;l.voteY=l.y+428*l.ui;   // Phase 4: superlative card strip between progress and vote
    l.teamY=l.y+512*l.ui;l.readyY=l.y+567*l.ui;return l;
}

std::string pvpEncodePost(const PvpPostMatch& p) {
    std::ostringstream out;out<<"PL "<<p.epoch<<' '<<p.sequence<<' '<<(p.lobby.countdown<0?-1:(int)std::ceil(p.lobby.countdown*10))<<' '<<p.lobby.rotIndex<<' '<<p.lobby.maps.size();
    for(int map:p.lobby.maps)out<<' '<<map;
    out<<' '<<p.lobby.p.size();for(const auto& row:p.lobby.p)out<<' '<<row.id<<' '<<row.team<<' '<<(row.ready?1:0)<<' '<<row.vote;
    out<<" P4 "<<p.queuedMode<<' '<<p.queueVotes.size();
    for(const auto& q:p.queueVotes)out<<' '<<q.first<<' '<<q.second;
    out<<' '<<p.handicaps.size();
    for(const auto& h:p.handicaps)out<<' '<<h.id<<' '<<(int)std::lround(h.hp*100)<<' '<<(int)std::lround(h.dmg*100)<<' '<<(int)std::lround(h.respawn*100);
    return out.str();
}
bool pvpDecodePost(const char* line,PvpPostMatch& result) {
    if(!line||std::strncmp(line,"PL ",3)||std::strlen(line)>1000)return false;
    std::istringstream in(line+3);PvpPostMatch p;int countdown,n;
    if(!(in>>p.epoch>>p.sequence>>countdown>>p.lobby.rotIndex>>n)||p.epoch<=0||p.sequence<=0||countdown< -1||countdown>50||n<1||n>3||p.lobby.rotIndex<0||p.lobby.rotIndex>=n)return false;
    for(int i=0;i<n;i++){int map;if(!(in>>map)||map<0||map>=mapDefCount()||std::find(p.lobby.maps.begin(),p.lobby.maps.end(),map)!=p.lobby.maps.end())return false;p.lobby.maps.push_back(map);}
    if(!(in>>n)||n<1||n>PVP_MAX_PLAYERS)return false;
    for(int i=0;i<n;i++) {
        NetLobbyPlayer row;int ready;
        if(!(in>>row.id>>row.team>>ready>>row.vote)||row.id<=0||row.team<0||row.team>1||ready<0||ready>1||row.vote< -1||row.vote>=(int)p.lobby.maps.size()||localEntry(p,row.id))return false;
        row.ready=ready!=0;p.lobby.p.push_back(row);
    }
    { std::string ext; int qn=0,hn=0;
      if(!(in>>ext>>p.queuedMode>>qn)||ext!="P4"||p.queuedMode<-1||p.queuedMode>=PVP_COUNT||qn<0||qn>PVP_MAX_PLAYERS)return false;
      for(int i=0;i<qn;i++){int id,mode;if(!(in>>id>>mode)||id<=0||mode<0||mode>=PVP_COUNT)return false;p.queueVotes.push_back({id,mode});}
      if(!(in>>hn)||hn<0||hn>PVP_MAX_PLAYERS)return false;
      for(int i=0;i<hn;i++){PvpPostMatch::PartyHandicap h;int hp,dmg,rs;
        if(!(in>>h.id>>hp>>dmg>>rs)||h.id<=0||hp<50||hp>200||dmg<50||dmg>200||rs<50||rs>200)return false;
        h.hp=hp/100.f;h.dmg=dmg/100.f;h.respawn=rs/100.f;p.handicaps.push_back(h);} }
    std::string extra;if(in>>extra)return false;
    p.open=true;p.lobby.countdown=countdown<0?-1:countdown*.1f;result=p;return true;
}

bool Game::pvpPostRequest(int id,int epoch,int request,int action,int value) {
    if(!pvpOn()||!pvpm.over||!pvpPost.open||epoch!=pvpm.epoch||(net.active()&&!net.isHost())||request<=0||request>10000000)return false;
    auto& post=pvpPost;auto& lobby=post.lobby;
    auto row=std::find_if(lobby.p.begin(),lobby.p.end(),[&](const auto& p){return p.id==id;});
    if(row==lobby.p.end()||(net.active()&&!net.findById(id)))return false;
    if(action<0||action>5||(action==0&&(value<0||value>1))||(action==1&&(value<0||value>=(int)lobby.maps.size()))||
       (action==2&&(!pvpm.teamMode()||huntOn()||infectionOn()||value<0||value>1))||
       (action>=3&&!matchApplied.partyLobby)||
       (action==3&&(value<0||value>=PVP_COUNT||pvpModeRemoved(value)))||
       (action==4&&net.active()&&id!=pvpLocalId())||   // shuffle is host-only
       (action==5&&(value<0||value>2)))return false;
    auto old=std::find_if(post.requests.begin(),post.requests.end(),[&](const auto& pair){return pair.first==id;});
    if(old!=post.requests.end()){if(request<=old->second)return false;old->second=request;}
    else post.requests.push_back({id,request});
    if(action==0)lobby.setReady(id,value!=0);
    else if(action==3){   // queue next mode
        bool found=false;for(auto& q:post.queueVotes)if(q.first==id){q.second=value;found=true;}
        if(!found)post.queueVotes.push_back({id,value});
        std::vector<int> votes,allowed;
        for(const auto& q:post.queueVotes)votes.push_back(q.second);
        for(int m=0;m<PVP_COUNT;m++)if(!pvpModeRemoved(m))allowed.push_back(m);
        post.queuedMode=p4::queueWinner(votes,allowed);
        lobby.setReady(id,false);lobby.countdown=-1;
    }
    else if(action==4){   // host team shuffle
        std::vector<int> ids;for(const auto& row:lobby.p)ids.push_back(row.id);
        const auto teams=p4::shuffleTeams((int)ids.size(),(unsigned)(pvpm.epoch*2654435761u+request));
        for(size_t i=0;i<lobby.p.size();i++)lobby.p[i].team=teams[i];
        for(auto& row:lobby.p)lobby.setReady(row.id,false);
        lobby.countdown=-1;
    }
    else if(action==5){   // handicap preset for the requester: 0 neutral, 1 weak, 2 strong
        static const float presets[3][3]={{1,1,1},{0.75f,0.75f,1.5f},{1.5f,1.25f,0.75f}};
        bool found=false;
        for(auto& h:post.handicaps)if(h.id==id){h.hp=presets[value][0];h.dmg=presets[value][1];h.respawn=presets[value][2];found=true;}
        if(!found)post.handicaps.push_back({id,presets[value][0],presets[value][1],presets[value][2]});
        lobby.setReady(id,false);lobby.countdown=-1;
    }
    else {
        if(action==1)lobby.vote(id,value);else row->team=value;
        // A changed choice must be confirmed again; a ready player can cancel.
        lobby.setReady(id,false);lobby.countdown=-1;
    }
    if(!value&&action==0)lobby.countdown=-1;
    post.sync=0;return true;
}
void Game::pvpPostAction(int action,int value) {
    if(!pvpPost.open)return;
    int request=++pvpPost.request;
    if(net.active()&&!net.isHost())net.sendModeInput("MI L "+std::to_string(pvpm.epoch)+" "+std::to_string(request)+" "+std::to_string(action)+" "+std::to_string(value));
    else pvpPostRequest(pvpLocalId(),pvpm.epoch,request,action,value);
    audio.play(SND_UI,.3f);
}

bool Game::pvpLaunchRematch(int map,int mode,const std::vector<NetLobbyPlayer>& roster) {
    // Chaos Playlist rematch: the host re-rolls. Offline Quick Play also
    // re-rolls mode+map from the ticked pool; on LAN the voted map/mode stand
    // and only the mutators re-roll, synced to clients before the PN launch.
    if(chaosMatch&&matchApplied.chaosPlaylist&&matchApplied.mutatorsEnabled&&(!net.active()||net.isHost())){
        if(!net.active()){int m2=mode,map2=map;if(menuQuickPick((unsigned)GetTickCount()^0x5EEDu,m2,map2)){mode=m2;map=map2;}}
        matchApplied.mutatorMask=mutators::rollChaosMask((unsigned)GetTickCount()^0xCA05u,mode,true);
        mutators::applyDerived(matchApplied,mode);
        matchDraft=matchApplied;
        if(net.isHost())net.configureSession(map,net.coop(),0,MODE_DEATHMATCH,mode,difficulty,pvpBotCount,true,matchApplied);
    }
    if(!available(map,mode,mapIndex))return false;
    if(!net.applyPvpRematch(map,roster))return false;
    pvpStop();
    if(!net.active())for(const auto& row:roster)if(row.id==pvpLocalId())net.setPreferredTeam(row.team);
    pvpSel=mode;mapIndex=(MapId)map;gameMode=MODE_PRACTICE;hostilesEnabled=false;
    if(hwnd)showLoading(mapDisplayName(map),.1f,mode);
    buildLevel();if(hwnd)showLoading(mapDisplayName(map),.7f,mode);
    resetGame();state=ST_PLAY;
    for(const auto& pick:mapPickups){spawnPickup(pick.pos,pick.type);pickups.back().life=900;}
    prt=prog::Runtime(); // new match awards and spectator camera start fresh
    if(operatorCanUseWeapon(startWeapon,g_set.skin))curWeapon=startWeapon;
    progSpawnApply();
    if(!pvpStart(mode))return false;
    if((!net.active()||net.isHost())&&!demo&&!christmasOn())startPvpBots();
    mutatorBanner();
    net.evModeIn.clear();clearGameplayInput();
    deployFade=.65f;captureMouse(!demo&&!serverEnabled());
    lobbyHostSync();
    if(net.isHost()) {
        std::ostringstream launch;launch<<"PN "<<pvpm.epoch<<' '<<map<<' '<<mode<<' '<<net.players().size();
        for(const auto& player:net.players())launch<<' '<<player.id<<' '<<player.team;
        net.sendPvp(launch.str(),true);
    }
    return true;
}

bool Game::canScheduleMatchChange(int map,int mode) const {
    return mode>=0&&mode<PVP_COUNT&&(mode!=PVP_DEATH_RACE||net.peerCount()<=4)&&available(map,mode,mapIndex)&&!netMapError(map);
}

bool Game::scheduleMatchChange(int map,int mode,int seconds) {
    if(!net.active()||!net.isHost()||!pvpOn()||pvpm.over||matchChange.active()||
       !canScheduleMatchChange(map,mode)||(map==mapIndex&&mode==pvpm.mode))return false;
    matchChange.map=map;
    matchChange.mode=mode;
    matchChange.remaining=float(clampInt(seconds,5,30));
    matchChange.sync=0;
    return true;
}

bool Game::updateMatchChange(float dt) {
    if(!net.active())return false;
    if(matchChange.active())matchChange.remaining=std::max(0.f,matchChange.remaining-dt);
    if(net.isHost()) {
        if(!matchChange.active())return false;
        if(matchChange.remaining<=0) {
            if(canScheduleMatchChange(matchChange.map,matchChange.mode)&&
               pvpLaunchRematch(matchChange.map,matchChange.mode,{}))return true;
            matchChange.map=matchChange.mode=-1;
            net.sendPvp("PCG "+std::to_string(pvpm.epoch)+" "+std::to_string(++matchChange.sequence)+" -1 -1 0",true);
            msNotice("UNABLE TO START THE SELECTED MATCH",false);
            return false;
        }
        const bool first=matchChange.sync==0;
        matchChange.sync-=dt;
        if(matchChange.sync<=0) {
            matchChange.sync=.25f;
            std::ostringstream out;
            out<<"PCG "<<pvpm.epoch<<' '<<++matchChange.sequence<<' '<<matchChange.map<<' '
               <<matchChange.mode<<' '<<int(std::ceil(matchChange.remaining*1000));
            net.sendPvp(out.str(),first);
        }
    } else {
        for(const auto& line:net.evPvp) {
            if(line.rfind("PCG ",0)!=0)continue;
            std::istringstream in(line.substr(4));
            int epoch,sequence,map,mode,ms;
            std::string extra;
            if(!(in>>epoch>>sequence>>map>>mode>>ms)||(in>>extra)||epoch!=pvpm.epoch||
               sequence<=matchChange.sequence)continue;
            const bool cancelled=map==-1&&mode==-1&&ms==0;
            if(!cancelled&&(ms<1||ms>30000||mode<0||mode>=PVP_COUNT||!available(map,mode,mapIndex)))continue;
            matchChange.map=map;
            matchChange.mode=mode;
            matchChange.sequence=sequence;
            matchChange.remaining=ms*.001f;
        }
    }
    return false;
}

void Game::drawMatchChange() {
    if(!net.active()||!pvpOn()||!matchChange.active()||state==ST_MENU)return;
    const float ui=hudLayout(float(width),float(height)).ui;
    std::string label=std::string(PVP_MODE_NAMES[matchChange.mode])+" / "+mapDisplayName(matchChange.map);
    const int seconds=int(std::ceil(matchChange.remaining));
    label+=seconds>0?" IN "+std::to_string(seconds)+"S":" / STARTING";
    const float scale=hudFit(.52f*ui,fontSmall.measure(label,.52f*ui),width*.85f);
    const float w=fontSmall.measure(label,scale)+28*ui;
    const float y=pauseMenuOpen()?height-40*ui:height*.19f;
    hud.rect((width-w)*.5f,y,w,30*ui,{.02f,.04f,.05f,.93f});
    hud.centered(fontSmall,width*.5f,y+6*ui,scale,{1.f,.83f,.52f,1.f},label);
}

bool Game::pvpPostReceiveLaunch() {
    if(!net.active()||net.isHost()||net.coop())return false;
    int epoch=0,map=-1,mode=0;std::vector<NetLobbyPlayer> roster;
    // Reliable launch plus repeated map-bearing snapshots survive reordering,
    // packet loss and joins while the next map is loading.
    for(const auto& line:net.evPvp) {
        if(line.rfind("PN ",0)==0) {
            std::istringstream in(line.substr(3));int ep,mp,md,n;std::string extra;std::vector<NetLobbyPlayer> rows;
            if(!(in>>ep>>mp>>md>>n)||ep<=0||ep<=pvpm.epoch||md<0||md>=PVP_COUNT||n<1||n>PVP_MAX_PLAYERS||!available(mp,md,mapIndex))continue;
            bool valid=true;for(int i=0;i<n;i++){NetLobbyPlayer p;if(!(in>>p.id>>p.team)||p.id<=0||p.team<0||p.team>1){valid=false;break;}for(const auto& q:rows)if(p.id==q.id)valid=false;rows.push_back(p);}
            if(in>>extra)valid=false;
            bool self=false;for(const auto& p:rows)if(p.id==pvpLocalId())self=true;
            if(valid&&self&&ep>epoch){epoch=ep;map=mp;mode=md;roster=rows;}
        } else {
            PvpSnapshot s;
            if(pvpDecodeState(line.c_str(),s)&&pvpm.epoch>0&&s.epoch>pvpm.epoch&&s.epoch>epoch&&available(s.map,s.mode,mapIndex)) {
                epoch=s.epoch;map=s.map;mode=s.mode;roster.clear();for(const auto& p:s.pl)roster.push_back({p.id,false,-1,p.team});
            }
        }
    }
    if(!epoch)return false;
    auto pending=std::move(net.evPvp);
    if(!pvpLaunchRematch(map,mode,roster)){net.evPvp=std::move(pending);return false;}
    pvpm.epoch=epoch;net.pvpEpoch=epoch;net.evPvp=std::move(pending);
    return true;
}

void Game::pvpPostUpdate(float dt) {
    if(!pvpOn()||!pvpm.over||matchChange.active())return;
    const bool authority=!net.active()||net.isHost();
    if(!pvpPost.open) {
        pvpPost.open=true;pvpPost.epoch=pvpm.epoch;
        infectionNextMode = infectionNextMap = -1;
        captureMouse(false);clearGameplayInput();aiming=false;adsLatch=false;adsT=scopeFade=0;wpnMenuOpen=false;upg.open=false;
        if(authority) {
            auto& lobby=pvpPost.lobby;
            lobby.maps.push_back(mapIndex);
            for(int i=1;i<mapDefCount()&&lobby.maps.size()<3;i++) {
                int next=(mapIndex+i)%mapDefCount();if(available(next,pvpm.mode,mapIndex))lobby.maps.push_back(next);
            }
        }
    }
    pvpPost.age+=dt;
    if(authority) {
        auto& lobby=pvpPost.lobby;
        const auto rosterSize=lobby.p.size();
        if(net.active()) {
            for(const auto& p:net.players())lobby.add(p.id,p.team);
            lobby.p.erase(std::remove_if(lobby.p.begin(),lobby.p.end(),[&](const auto& p){return !net.findById(p.id);}),lobby.p.end());
        } else if(const auto* p=pvpm.find(pvpLocalId()))lobby.add(p->id,p->team);
        if(rosterSize!=lobby.p.size())pvpPost.sync=0;
        if(serverEnabled())lobby.setReady(pvpLocalId(),true);
        for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();) {
            if(it->line.rfind("MI L ",0)!=0){++it;continue;}
            std::istringstream in(it->line.substr(5));int ep,req,action,value;std::string extra;
            if((in>>ep>>req>>action>>value)&&!(in>>extra))pvpPostRequest(it->player,ep,req,action,value);
            it=net.evModeIn.erase(it);
        }
        lobby.update(std::max(0.f,std::min(.1f,dt)));
        if(lobby.started) {
            int next=lobby.nextMap(),mode=pvpm.mode;const auto roster=lobby.p;
            // Phase 4 party queue: winning mode wins; pick a map that supports it.
            if(matchApplied.partyLobby&&pvpPost.queuedMode>=0&&pvpPost.queuedMode!=mode){
                for(int i=0;i<mapDefCount();i++){const int cand=(mapIndex+i)%mapDefCount();
                    if(available(cand,pvpPost.queuedMode,mapIndex)){next=cand;mode=pvpPost.queuedMode;break;}}
            }
            p4NextHandicaps.clear();
            if(matchApplied.partyLobby)for(const auto& h:pvpPost.handicaps)
                p4NextHandicaps[h.id]={h.hp,h.dmg,h.respawn};
            if(pvpLaunchRematch(next,mode,roster)&&net.isHost()) {
                std::ostringstream out;out<<"PN "<<pvpm.epoch<<' '<<next<<' '<<mode<<' '<<roster.size();for(const auto& p:roster)out<<' '<<p.id<<' '<<p.team;
                net.sendPvp(out.str(),true);
            }
            return;
        }
        const bool changed=pvpPost.sync<=0;
        pvpPost.sync-=dt;
        if(net.isHost()&&pvpPost.sync<=0){pvpPost.sync=.25f;++pvpPost.sequence;net.sendPvp(pvpEncodePost(pvpPost),changed);}
    } else for(const auto& line:net.evPvp) {
        PvpPostMatch incoming;
        if(pvpDecodePost(line.c_str(),incoming)&&incoming.epoch==pvpm.epoch&&incoming.sequence>pvpPost.seen) {
            pvpPost.seen=incoming.sequence;pvpPost.lobby=incoming.lobby;
            pvpPost.queueVotes=incoming.queueVotes;pvpPost.queuedMode=incoming.queuedMode;pvpPost.handicaps=incoming.handicaps;
        }
    }
}

void Game::infectionCycleResultMode() {
    for (int i = 0; i < PVP_COUNT; ++i) {
        infectionNextMode = (infectionNextMode < 0 ? 0 : (infectionNextMode+1)%PVP_COUNT);
        if (infectionNextMode == PVP_INFECTION) continue;
        for (int n = 0; n < mapDefCount(); ++n) {
            const int map = (mapIndex+n)%mapDefCount();
            if (canScheduleMatchChange(map, infectionNextMode)) { infectionNextMap = map; return; }
        }
    }
    infectionNextMode = infectionNextMap = -1;
}

void Game::pvpPostInput() {
    if(evoReplaySkip())return;
    if(!pvpPost.open||!pvpm.over||pvpPost.age<.4f||(trainOn()&&trainRt.resultAge<3.2f)||
        (pvpEvolutionOn()&&evolutionVictoryT>gameTime))return;
    if(net.active()&&net.status()!=NET_READY) {
        if(pressed[VK_ESCAPE]||pressed[VK_RETURN]){pvpStop();net.leave();netChoice=0;state=ST_MENU;menuGo(0);captureMouse(false);}
        return;
    }
    // The controller's B also arrives as Esc; backing out of Loadouts must not leave the session, so only START does.
    if(pressed[VK_ESCAPE]&&!(padPressedButtons()&0x2000)){pvpStop();net.leave();netChoice=0;netAutoDeploy=false;state=ST_MENU;menuGo(0);captureMouse(false);return;}
    const auto l=pvpPostLayout(width,height);POINT pt{};GetCursorPos(&pt);if(hwnd)ScreenToClient(hwnd,&pt);
    const auto inside=[&](float x,float y,float w,float h){return clicked&&pt.x>=x&&pt.x<x+w&&pt.y>=y&&pt.y<y+h;};
    if (infectionOn() && net.isHost()) {
        if (pressed['M'] || inside(l.x+20*l.ui,l.teamY+20*l.ui,395*l.ui,32*l.ui)) infectionCycleResultMode();
        if (infectionNextMode >= 0 && (pressed['G'] || inside(l.x+425*l.ui,l.teamY+20*l.ui,145*l.ui,32*l.ui))) {
            const auto roster = pvpPost.lobby.p;
            pvpLaunchRematch(infectionNextMap, infectionNextMode, roster);
            return;
        }
    }
    if(postLoadoutsAvailable()&&(pressed[g_set.key[ACT_CHANGE_CLASS]]||(padPressedButtons()&0x8000)||
        inside(l.x+700*l.ui,l.teamY+20*l.ui,230*l.ui,32*l.ui))){armoryOpen();return;}
    const auto* me=localEntry(pvpPost,pvpLocalId());
    if(pressed[VK_RETURN]||inside(l.x+20*l.ui,l.readyY,l.w-40*l.ui,43*l.ui))pvpPostAction(0,me&&!me->ready?1:0);
    if(huntResultActive())return; // Brief battlefield stage keeps ready/leave usable, but hides vote controls.
    for(int i=0;i<(int)pvpPost.lobby.maps.size();i++)if(pressed['1'+i]||pressed[VK_NUMPAD1+i]||inside(l.x+(20+i*370)*l.ui,l.voteY+24*l.ui,360*l.ui,69*l.ui))pvpPostAction(1,i);
    if(pvpm.teamMode()&&!infectionOn())for(int team=0;team<2;team++)if(pressed[team?'R':'B']||inside(l.x+(20+team*180)*l.ui,l.teamY+20*l.ui,170*l.ui,32*l.ui))pvpPostAction(2,team);
    // Phase 4 party lobby keys: Q queue next mode, S host shuffle, H handicap preset.
    if(matchApplied.partyLobby){
        if(pressed['Q']){int next=pvpm.mode;for(int i=1;i<=PVP_COUNT;i++){const int cand=(pvpm.mode+i)%PVP_COUNT;
            if(!pvpModeRemoved(cand)){next=cand;break;}}pvpPostAction(3,next);}
        if(pressed['S']&&(!net.active()||net.isHost()))pvpPostAction(4,0);
        if(pressed['H']){static int preset=0;preset=(preset+1)%3;pvpPostAction(5,preset);}
    }
    const int pages=std::max(1,((int)pvpm.summary().rows.size()+l.rows-1)/l.rows);
    if(pressed[VK_NEXT]||pressed[VK_RIGHT])pvpPost.page=(pvpPost.page+1)%pages;
    if(pressed[VK_PRIOR]||pressed[VK_LEFT])pvpPost.page=(pvpPost.page+pages-1)%pages;
}
