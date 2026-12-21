#pragma once
#include <cmath>
#include <map>
#include <string>
#include <cstdint>
#include <algorithm>
#include <deque>
#include <utility>
#include <vector>

namespace RadarCompletion {
inline bool SupplyRoom(const std::string& path){
    return path.find("/conquerors/encounters/")!=std::string::npos&&
           path.find("_genericsupplies/")!=std::string::npos;
}
inline bool SupplyChest(const std::string& path){
    return path.find("metadata/chests/conquerors/supplieschest")==0;
}
struct Supply {float x,y;bool opened;};
using SupplyKey=std::pair<int,int>;
using Supplies=std::map<SupplyKey,Supply>;
struct AreaState {
    uint64_t area=0;
    Supplies supplies;
    std::map<uint32_t,std::string> completed;
    void reset(uint64_t a){area=a;supplies.clear();completed.clear();}
    void observeSupply(uint32_t /*id*/,float x,float y,bool opened){
        if(!std::isfinite(x)||!std::isfinite(y)||x<=0||y<=0||x>1000000||y>1000000)return;
        const SupplyKey key{int(std::lround(x*2.f)),int(std::lround(y*2.f))};
        auto it=supplies.find(key);
        if(it!=supplies.end()&&it->second.opened)opened=true;
        supplies[key]={x,y,opened};
    }
    bool roomOpened(float minX,float minY,float maxX,float maxY) const {
        bool opened=false;
        for(const auto& [id,s]:supplies){
            if(s.x<minX||s.x>=maxX||s.y<minY||s.y>=maxY)continue;
            if(!s.opened)return false;
            opened=true;
        }
        return opened;
    }
    void complete(uint32_t id,const std::string& path){completed[id]=path;}
    bool isComplete(uint32_t id,const std::string& path) const {
        auto it=completed.find(id);return it!=completed.end()&&it->second==path;
    }
};

// The SDK's load counter changes even when returning to the same map.
// Use the area hash AND the sorted generated-room layout, not the counter,
// room revision, entity IDs, or map name alone. Do not bind incomplete layouts.
inline std::string InstanceKey(uint32_t pid,const std::string& name,const std::string& hash,
                               std::vector<std::string> layout){
    if(!pid||name.empty()||layout.empty())return {};
    std::sort(layout.begin(),layout.end());
    std::string key=std::to_string(pid)+":";
    auto append=[&](const std::string& part){key+=std::to_string(part.size())+":"+part;};
    append(name);append(hash);
    for(const auto& part:layout)append(part);
    return key;
}
struct InstanceCache : AreaState {
    struct Entry {std::string key; Supplies supplies;};
    std::string active;
    std::deque<Entry> history;
    void clear(){AreaState::reset(0);active.clear();history.clear();}
    void archive(){
        if(active.empty()||supplies.empty())return;
        auto it=std::find_if(history.begin(),history.end(),[&](const Entry& e){return e.key==active;});
        if(it!=history.end())history.erase(it);
        history.push_front({active,supplies});
        while(history.size()>8)history.pop_back();
    }
    void activate(uint64_t counter,const std::string& key={}){
        if(area!=counter){archive();AreaState::reset(counter);active.clear();}
        if(key.empty()||key==active||!active.empty())return;
        active=key;
        auto it=std::find_if(history.begin(),history.end(),[&](const Entry& e){return e.key==key;});
        if(it==history.end())return;
        // Pending observations made while rooms were loading are not lost.
        for(const auto& [coord,s]:it->supplies){
            auto live=supplies.find(coord);
            if(live==supplies.end())supplies.emplace(coord,s);
            else live->second.opened|=s.opened;
        }
        history.erase(it);
    }
};
}
