#include "net_pvp_snapshot.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>
std::vector<std::string> netPvpPackets(const std::string& line){
    if(line.size()<=900||line.rfind("PV ",0)!=0)return {line};
    if(line.size()>7200)return {};
    int epoch=0,seq=0;if(std::sscanf(line.c_str(),"PV %d %d",&epoch,&seq)!=2||epoch<1||seq<0)return {};
    std::vector<std::string> out;const int total=int((line.size()+899)/900);
    for(int i=0;i<total;++i)out.push_back("PVF "+std::to_string(epoch)+" "+std::to_string(seq)+" "+std::to_string(i)+" "+std::to_string(total)+"|"+line.substr(i*900,900));
    return out;
}
bool NetPvpAssembly::push(const char* text,float now,std::string& complete){
    complete.clear();if(!text||std::strlen(text)>990)return false;
    int epoch,seq,part,count,n=0;
    if(std::sscanf(text,"PVF %d %d %d %d|%n",&epoch,&seq,&part,&count,&n)!=4||n<=0||epoch<1||seq<0||part<0||count<2||count>8||part>=count)return false;
    std::string payload=text+n;if(payload.empty()||payload.size()>900||payload.find_first_of("\r\n")!=std::string::npos)return false;
    for(auto i=pending.begin();i!=pending.end();)if(now-i->second.at>2||i->first.first<epoch)i=pending.erase(i);else ++i;
    const auto key=std::make_pair(epoch,seq);
    if(!pending.count(key)&&pending.size()>=8)pending.erase(pending.begin());
    auto& state=pending[key];if(state.pieces.empty()){state.at=now;state.pieces.resize(count);}
    if(state.pieces.size()!=size_t(count))return false;
    auto& slot=state.pieces[part];if(!slot.empty()&&slot!=payload){pending.erase(key);return false;}slot=payload;
    for(const auto& piece:state.pieces)if(piece.empty())return false;
    for(const auto& piece:state.pieces)complete+=piece;
    pending.erase(key);int e=0,s=0;
    if(complete.size()>7200||std::sscanf(complete.c_str(),"PV %d %d",&e,&s)!=2||e!=epoch||s!=seq){complete.clear();return false;}
    return true;
}
