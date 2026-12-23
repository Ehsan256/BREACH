#include "net.h"
#include "weapon_logic.h"
#include "weapon_roster.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <iomanip>
#include <cmath>

namespace {
std::string randomToken(){using RandomFn=BOOLEAN (WINAPI*)(void*,ULONG);HMODULE library=LoadLibraryA("advapi32.dll");if(!library)return {};auto random=reinterpret_cast<RandomFn>(GetProcAddress(library,"SystemFunction036"));unsigned char bytes[24];const bool okay=random&&random(bytes,sizeof bytes);FreeLibrary(library);if(!okay)return {};static const char* digits="0123456789abcdef";std::string out;for(unsigned char byte:bytes){out+=digits[byte>>4];out+=digits[byte&15];}return out;}
bool same(const sockaddr_in&a,const sockaddr_in&b){return a.sin_addr.s_addr==b.sin_addr.s_addr&&a.sin_port==b.sin_port;}
bool token(const std::string&s){return s.size()==48&&s.find_first_not_of("0123456789abcdef")==std::string::npos;}
std::string hex(const std::string&s){static const char*d="0123456789abcdef";std::string out;for(unsigned char c:s){out+=d[c>>4];out+=d[c&15];}return out;}
bool unhex(const std::string&s,std::string&out){if(s.size()%2||s.find_first_not_of("0123456789abcdef")!=std::string::npos)return false;out.clear();auto n=[](char c){return c<='9'?c-'0':c-'a'+10;};for(size_t i=0;i<s.size();i+=2)out+=(char)(n(s[i])*16+n(s[i+1]));return true;}
sockaddr_in address(unsigned ip,unsigned port){sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=ip;a.sin_port=htons((u_short)port);return a;}
}

bool Net::beginHandoff(int target,const std::string&payload) {
    if(m_role!=NET_HOST||!m_coop||m_zombie==2||pvpHealth||handoffBusy()||payload.empty()||payload.size()>8192||m_players.size()<2)return false;
    for(const auto&r:m_rel)if(r.tx.pending()) {handoffStatus="WAIT FOR NETWORK REQUESTS TO SETTLE";return false;}
    NetPlayer* candidate=find(target);if(!candidate||candidate->local||candidate->disconnected||!candidate->alive)return false;
    NetHandoffState next;next.coordinator=true;next.phase=1;next.target=target;next.oldId=m_id;next.candidate=candidate->addr;next.payload=payload;next.parts=(int)((payload.size()+299)/300);next.digest=netxSha256Hex(payload);next.nextId=m_nextId;next.botTick=m_botTick;next.matchSeq=m_matchSeq;next.deadline=m_lastNow+7;
    next.transaction=randomToken();if(next.transaction.empty())return false;
    for(const auto&p:m_players)if(!p.local){if(p.disconnected||!p.alive)return false;NetHandoffMember member;member.player=p;member.token=randomToken();if(member.token.empty())return false;next.members[p.id]=member;}
    next.count=(int)next.members.size();m_handoff=next;handoffStatus="PREPARING HOST TRANSFER / GAME PAUSED";
    for(const auto&entry:next.members) {
        const auto&member=entry.second;
        std::ostringstream out;out<<"NHB "<<next.transaction<<' '<<next.target<<' '<<next.oldId<<' '<<next.count<<' '<<next.parts<<' '<<next.digest<<' '<<next.candidate.sin_addr.s_addr<<' '<<ntohs(next.candidate.sin_port)<<' '<<member.token<<' '<<next.nextId<<' '<<next.botTick<<' '<<next.matchSeq;
        sendRel(member.player.addr,out.str());
    }
    for(const auto&entry:next.members) {
        const auto&member=entry.second;const auto&p=member.player;
        std::ostringstream out;out<<std::setprecision(8)<<"NHR "<<next.transaction<<' '<<p.id<<' '<<p.team<<' '<<p.addr.sin_addr.s_addr<<' '<<ntohs(p.addr.sin_port)<<' '<<member.token<<' '<<p.x<<' '<<p.y<<' '<<p.z<<' '<<p.yaw<<' '<<p.health<<' '<<(p.alive?1:0)<<' '<<p.pvpLife<<' '<<p.weapon<<' '<<p.skin<<' '<<p.kills<<' '<<p.deaths;
        sendRel(next.candidate,out.str());
    }
    for(int part=0;part<next.parts;part++)sendRel(next.candidate,"NHS "+next.transaction+" "+std::to_string(part)+" "+hex(payload.substr(part*300,300)));
    sendRel(next.candidate,"NHT "+next.transaction+" "+(m_password.empty()?std::string("-"):hex(m_password)));
    return true;
}

void Net::handoffAbort() {
    auto previous=m_handoff;
    if(previous.coordinator)for(const auto&entry:previous.members)sendTo(entry.second.player.addr,"NHE "+previous.transaction+" "+entry.second.token);
    m_handoff=NetHandoffState();handoffStatus="TRANSFER ABORTED / ORIGINAL HOST RETAINED";
}

void Net::handoffAdopt() {
    auto&s=m_handoff;
    m_rel.clear();m_hist.clear();m_cleave.clear();m_voiceRate.clear();m_probeTicks[0]=0;m_probes.clear();
    evModeIn.clear();evThrowable.clear();evUpg.clear();evExtraction.clear();evDamage.clear();evHitBots.clear();evHitPlayers.clear();
    m_players.erase(std::remove_if(m_players.begin(),m_players.end(),[&](const NetPlayer&p){return p.id==s.oldId;}),m_players.end());
    m_localKills=find(m_id)?find(m_id)->kills:m_localKills;m_localDeaths=find(m_id)?find(m_id)->deaths:m_localDeaths;
    if(m_id==s.target) {
        std::vector<NetPlayer> roster;for(const auto&entry:s.members){NetPlayer p=entry.second.player;if(const auto*existing=find(p.id)){NetPlayer preserved=*existing;preserved.addr=p.addr;preserved.x=p.x;preserved.y=p.y;preserved.z=p.z;preserved.health=p.health;preserved.alive=p.alive;preserved.pvpLife=p.pvpLife;preserved.disconnected=false;p=preserved;}p.local=p.id==m_id;p.lastHeard=m_lastNow;roster.push_back(p);}
        m_players=roster;m_role=NET_HOST;m_haveHost=false;m_peers.clear();m_resumeKeys.clear();
        for(const auto&entry:s.members)if(entry.first!=m_id){m_peers.push_back(entry.second.player.addr);m_resumeKeys[entry.first]=entry.second.token;}
        m_nextId=s.nextId;m_botTick=s.botTick;m_matchSeq=s.matchSeq;m_password=s.password;m_maxPlayers=sessionRules.maxPlayers;m_secret=netxSha256Hex(s.transaction+s.token);m_joinedTotal++;m_sessionJoined=-1;
        lobbyCtl.p.clear();lobbyCtl.countdown=-1;lobbyCtl.started=sessionStarted;for(const auto&p:m_players)lobbyCtl.add(p.id,p.team);
        sockaddr_in local{};int size=sizeof(local);getsockname(m_sock,(sockaddr*)&local,&size);m_bcast.sin_port=local.sin_port;m_joinPort=ntohs(local.sin_port);
    } else {m_hostAddr=s.candidate;m_haveHost=true;m_role=NET_CLIENT;m_resumeToken=s.token;m_joinTarget=s.candidate;m_joinPort=ntohs(s.candidate.sin_port);m_lastHost=m_lastNow;}
    m_status=NET_READY;m_reconnectStarted=m_reconnectNext=0;reconnectPending=false;m_sendT=0;m_lastHost=m_lastNow;m_handoff.phase=2;m_handoff.deadline=m_lastNow+15;
    handoffStatus="HOST TRANSFER COMMITTED / WAITING FOR CONFIRMATION";
}

bool Net::handoffHandle(const char*line,const sockaddr_in&from,float now) {
    if(std::strncmp(line,"NH",2)!=0)return false;
    if(strlen(line)>1000)return true;
    auto&s=m_handoff;std::istringstream in(line);std::string tag,transaction,proof;in>>tag>>transaction;
    const bool currentHost=m_role==NET_CLIENT&&m_haveHost&&same(from,m_hostAddr);
    if(tag=="NHB") {
        if(!currentHost||handoffBusy())return true;
        NetHandoffState next;unsigned ip,port;std::string extra;
        if(!(in>>next.target>>next.oldId>>next.count>>next.parts>>next.digest>>ip>>port>>next.token>>next.nextId>>next.botTick>>next.matchSeq)||in>>extra||!token(transaction)||!token(next.token)||next.digest.size()!=64||next.count<1||next.count>7||next.parts<1||next.parts>28||port<1||port>65535||next.target==next.oldId)return true;
        next.phase=1;next.transaction=transaction;next.oldAddress=from;next.candidate=address(ip,port);next.deadline=now+8;next.nextSend=0;
        s=next;handoffStatus="PREPARING HOST TRANSFER / GAME PAUSED";return true;
    }
    if(transaction!=s.transaction||transaction.empty())return true;
    const bool coordinatorSource=same(from,s.oldAddress);
    if(tag=="NHR") {
        if(s.coordinator||s.phase!=1||m_id!=s.target||!coordinatorSource)return true;
        NetHandoffMember member;auto&p=member.player;unsigned ip,port;int alive;std::string extra;
        if(!(in>>p.id>>p.team>>ip>>port>>member.token>>p.x>>p.y>>p.z>>p.yaw>>p.health>>alive>>p.pvpLife>>p.weapon>>p.skin>>p.kills>>p.deaths)||in>>extra||p.id<=0||p.id==s.oldId||p.team<0||p.team>1||port<1||port>65535||!token(member.token)||p.weapon<0||p.weapon>=WEAPON_COUNT||p.health<=0||p.health>100||alive!=1||s.members.size()>=7)return true;
        for(float value:{p.x,p.y,p.z,p.yaw,p.health})if(!std::isfinite(value)||std::fabs(value)>1000000)return true;
        p.addr=address(ip,port);p.alive=true;s.members[p.id]=member;return true;
    }
    if(tag=="NHT") {std::string encoded;if(!s.coordinator&&s.phase==1&&m_id==s.target&&coordinatorSource&&in>>encoded&&encoded.size()<=256){if(encoded=="-"){s.password.clear();s.credentials=true;}else s.credentials=unhex(encoded,s.password);}return true;}
    if(tag=="NHS") {
        int part;std::string data,decoded,extra;if(s.coordinator||s.phase!=1||m_id!=s.target||!coordinatorSource||!(in>>part>>data)||in>>extra||part<0||part>=s.parts||data.size()>600||!unhex(data,decoded))return true;
        s.chunks[part]=decoded;return true;
    }
    if(tag=="NHP") {
        int id;if(s.coordinator||m_id!=s.target||!(in>>id>>proof))return true;auto member=s.members.find(id);
        if(member!=s.members.end()&&same(from,member->second.player.addr)&&proof==member->second.token)sendTo(from,"NHO "+transaction+" "+proof);
        return true;
    }
    if(tag=="NHO") {if(!s.coordinator&&same(from,s.candidate)&&in>>proof&&proof==s.token)s.reachable=true;return true;}
    if(tag=="NHA"||tag=="NHD"||tag=="NHK"||tag=="NHG") {
        int id;if(!s.coordinator||!(in>>id>>proof))return true;auto member=s.members.find(id);if(member==s.members.end()||!same(from,member->second.player.addr)||proof!=member->second.token)return true;
        if(tag=="NHD"&&s.phase==1){handoffAbort();return true;}
        if(tag=="NHA"&&s.phase==1)member->second.ready=true;
        if(tag=="NHK"&&s.phase==2)member->second.committed=true;
        if(tag=="NHG"&&s.phase==3)member->second.finished=true;
        return true;
    }
    if(tag=="NHE") {if(!s.coordinator&&s.phase==1&&coordinatorSource&&in>>proof&&proof==s.token)handoffAbort();return true;}
    if(tag=="NHC") {
        if(s.coordinator||!coordinatorSource||!(in>>proof)||proof!=s.token||!s.ready)return true;
        if(s.phase==1)handoffAdopt();
        if(s.phase==2||s.phase==0)sendTo(from,"NHK "+transaction+" "+std::to_string(m_id)+" "+s.token);
        return true;
    }
    if(tag=="NHF") {
        if(s.coordinator||!coordinatorSource||!(in>>proof)||proof!=s.token||s.phase==1)return true;
        if(s.phase==2){s.phase=0;handoffPayload=s.payload;handoffPromoted=m_id==s.target;handoffChanged=true;handoffStatus=handoffPromoted?"YOU ARE NOW HOST":"HOST TRANSFER COMPLETE";}
        sendTo(from,"NHG "+transaction+" "+std::to_string(m_id)+" "+s.token);return true;
    }
    return true;
}

void Net::handoffTick(float now) {
    auto&s=m_handoff;if(!s.phase)return;
    if(s.phase>=2&&now>s.deadline){leave();handoffRetired=true;handoffStatus="HOST TRANSFER INTERRUPTED / SESSION CLOSED SAFELY";return;}
    if(s.phase==1&&now>s.deadline){if(s.coordinator)handoffAbort();else {sendTo(s.oldAddress,"NHD "+s.transaction+" "+std::to_string(m_id)+" "+s.token);handoffAbort();}return;}
    if(s.coordinator) {
        bool all=true;for(const auto&entry:s.members)all&=s.phase==1?entry.second.ready:s.phase==2?entry.second.committed:entry.second.finished;
        if(all&&s.phase<3){s.phase++;s.nextSend=0;s.deadline=now+15;}
        else if(all&&s.phase==3){leave();handoffRetired=true;handoffStatus="HOST TRANSFER COMPLETE / YOU LEFT THE SESSION";return;}
        if(s.phase>1&&now>=s.nextSend){s.nextSend=now+.10f;for(const auto&entry:s.members)sendTo(entry.second.player.addr,(s.phase==2?"NHC ":"NHF ")+s.transaction+" "+entry.second.token);}
        return;
    }
    if(s.phase!=1)return;
    if(!s.validated) {
        bool pending=false;for(const auto&r:m_rel)pending|=r.tx.pending()>0;
        if(pending)return;
        if(handoffReady&&!handoffReady()){sendTo(s.oldAddress,"NHD "+s.transaction+" "+std::to_string(m_id)+" "+s.token);handoffAbort();return;}
        if(m_id==s.target) {
            if((int)s.members.size()!=s.count||(int)s.chunks.size()!=s.parts||!s.credentials||!s.members.count(m_id)||s.members[m_id].token!=s.token)return;
            std::string payload;for(int i=0;i<s.parts;i++)payload+=s.chunks[i];
            if(payload.size()>8192||netxSha256Hex(payload)!=s.digest||(handoffValidate&&!handoffValidate(payload))){sendTo(s.oldAddress,"NHD "+s.transaction+" "+std::to_string(m_id)+" "+s.token);handoffAbort();return;}
            s.payload=payload;s.reachable=true;
        }
        s.validated=true;
    }
    // The others contact the next host on a port it never opened: greeting them first lets their packets through its Windows Firewall.
    if(m_id==s.target&&now>=s.nextSend)for(const auto&entry:s.members)if(entry.first!=m_id)sendTo(entry.second.player.addr,"PUNCH");
    if(now>=s.nextSend){s.nextSend=now+.10f;if(s.reachable){s.ready=true;sendTo(s.oldAddress,"NHA "+s.transaction+" "+std::to_string(m_id)+" "+s.token);}else sendTo(s.candidate,"NHP "+s.transaction+" "+std::to_string(m_id)+" "+s.token);}
}
