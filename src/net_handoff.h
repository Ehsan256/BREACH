#pragma once
// Included by net.h after NetPlayer. Existing members retain their sockets and
// IDs; a retiring coordinator never resumes simulation after committing.
struct NetHandoffMember { NetPlayer player;std::string token;bool ready=false,committed=false,finished=false; };
struct NetHandoffState {
    int phase=0,target=0,oldId=0,count=0,parts=0,nextId=0,botTick=0,matchSeq=0;
    bool coordinator=false,ready=false,reachable=false,validated=false,credentials=false;
    float deadline=0,nextSend=0;
    sockaddr_in oldAddress{},candidate{};
    std::string transaction,token,digest,payload,password;
    std::map<int,NetHandoffMember> members;
    std::map<int,std::string> chunks;
};
class Game;
int runHostHandoffTests(Game&);
