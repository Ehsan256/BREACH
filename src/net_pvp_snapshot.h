#pragma once
#include <map>
#include <string>
#include <vector>
// Bounded, authenticated by Net before entry. Missing snapshots are replaced by
// the next periodic update, never partially applied to the live match.
std::vector<std::string> netPvpPackets(const std::string&);
struct NetPvpAssembly {
    struct Pending { float at=0;std::vector<std::string> pieces; };
    std::map<std::pair<int,int>,Pending> pending;
    bool push(const char*,float now,std::string& complete);
};
