#pragma once
#include "json.hpp"
#include <array>
#include <map>
#include <vector>
#include <string>
#include <algorithm>
#include <numeric>
#include <climits>
#include <iterator>
#include <string_view>
using Json=nlohmann::json;
struct Style {
    std::string group,name,match,file,originalName;
    int sourceType=-1,source=0; // 0 entity metadata/name, 1 terrain TGT, 2 room, 3 entity TGT
    int x=0,y=0,size=30,width=3,displayOrder=-1;
    bool visible=true,path=false,overview=true,exact=false,byName=false;
    std::array<float,3> color{1,.84f,.22f};
    NLOHMANN_DEFINE_TYPE_INTRUSIVE_WITH_DEFAULT(Style,group,name,match,file,x,y,size,width,visible,path,overview,exact,byName,color,sourceType,originalName,source,displayOrder)
};
struct Options {
    bool all=false,walk=true,town=true,foreground=true,pause=true,overlay=true,opened=false,wideScan=false,hideCompleted=true,supplyPresetAdded=false;
    int limit=512,targetStorage=0;
    std::vector<std::string> groupOrder;
    std::vector<Style> items;
    std::map<std::string,std::string> groups;
    NLOHMANN_DEFINE_TYPE_INTRUSIVE_WITH_DEFAULT(Options,all,walk,town,foreground,pause,overlay,opened,limit,items,groups,wideScan,hideCompleted,supplyPresetAdded,groupOrder,targetStorage)
};

namespace RadarTargets {
inline std::string lower(std::string s){
    for(auto& c:s)if(c>='A'&&c<='Z')c+='a'-'A';
    return s;
}
inline std::vector<std::string> terms(std::string_view input){
    std::vector<std::string> out;
    while(true){
        const auto sep=input.find(';');
        auto part=input.substr(0,sep);
        const auto first=part.find_first_not_of(" \t\r\n");
        if(first!=std::string_view::npos)
            out.push_back(lower(std::string(part.substr(first,part.find_last_not_of(" \t\r\n")-first+1))));
        if(sep==std::string_view::npos)break;
        input.remove_prefix(sep+1);
    }
    return out;
}
inline bool matches(const std::vector<std::string>& parts,const std::string& value,bool exact){
    return std::any_of(parts.begin(),parts.end(),[&](const auto& t){
        return exact?value==t:value.find(t)!=std::string::npos;
    });
}
inline bool matches(const Style& s,const std::string& value){
    return matches(terms(s.match),lower(value),s.exact);
}
inline std::vector<size_t> members(const Options& o,const std::string& group){
    std::vector<size_t> result;
    for(size_t i=0;i<o.items.size();++i)if(o.items[i].group==group)result.push_back(i);
    std::stable_sort(result.begin(),result.end(),[&](size_t a,size_t b){
        const int x=o.items[a].displayOrder,y=o.items[b].displayOrder;
        return (x<0?INT_MAX:x)<(y<0?INT_MAX:y);
    });
    return result;
}
inline void normalizeOrder(Options& o){
    std::vector<std::string> groups;
    auto add=[&](const std::string& k){
        if(o.groups.count(k)&&std::find(groups.begin(),groups.end(),k)==groups.end())groups.push_back(k);
    };
    for(const auto& k:o.groupOrder)add(k);
    for(const auto& s:o.items)add(s.group);
    for(const auto& [k,v]:o.groups)add(k);
    o.groupOrder=std::move(groups);
    for(const auto& k:o.groupOrder){
        auto ids=members(o,k);
        for(size_t i=0;i<ids.size();++i)o.items[ids[i]].displayOrder=int(i);
    }
}
template<class T> inline bool reorder(std::vector<T>& list,const T& moving,const T& anchor,bool after){
    if(moving==anchor||std::find(list.begin(),list.end(),moving)==list.end()||
        std::find(list.begin(),list.end(),anchor)==list.end())return false;
    list.erase(std::find(list.begin(),list.end(),moving));
    auto dest=std::find(list.begin(),list.end(),anchor);
    list.insert(after?std::next(dest):dest,moving);
    return true;
}
inline bool reorderMember(Options& o,size_t moving,size_t anchor,bool after){
    if(moving>=o.items.size()||anchor>=o.items.size()||o.items[moving].group!=o.items[anchor].group)return false;
    auto ids=members(o,o.items[moving].group);
    if(!reorder(ids,moving,anchor,after))return false;
    for(size_t i=0;i<ids.size();++i)o.items[ids[i]].displayOrder=int(i);
    return true;
}
inline bool moveMember(Options& o,size_t i,const std::string& group){
    if(i>=o.items.size()||!o.groups.count(group)||o.items[i].group==group)return false;
    o.items[i].group=group;o.items[i].displayOrder=-1;normalizeOrder(o);return true;
}
}
