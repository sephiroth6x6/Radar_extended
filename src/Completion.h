#pragma once
#include <cmath>
#include <map>
#include <string>
#include <cstdint>

namespace RadarCompletion {
inline bool SupplyRoom(const std::string& path){
    return path.find("/conquerors/encounters/")!=std::string::npos&&
           path.find("_genericsupplies/")!=std::string::npos;
}
inline bool SupplyChest(const std::string& path){
    return path.find("metadata/chests/conquerors/supplieschest")==0;
}
struct Supply {float x,y;bool opened;};
struct AreaState {
    uint64_t area=0;
    std::map<uint32_t,Supply> supplies;
    std::map<uint32_t,std::string> completed;
    void reset(uint64_t a){area=a;supplies.clear();completed.clear();}
    void observeSupply(uint32_t id,float x,float y,bool opened){
        if(!std::isfinite(x)||!std::isfinite(y)||x<=0||y<=0)return;
        auto it=supplies.find(id);
        if(it!=supplies.end()&&it->second.opened)opened=true;
        supplies[id]={x,y,opened};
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
}
