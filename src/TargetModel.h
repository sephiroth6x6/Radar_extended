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
#include <set>
#include <cstdint>
#include <cmath>
using Json=nlohmann::json;
struct Style {
    std::string group,name,match,file,originalName;
    int sourceType=-1,source=0; // 0 entity metadata/name, 1 terrain TGT, 2 room, 3 entity TGT
    int x=0,y=0,size=30,width=3,displayOrder=-1,lineStyle=0;
    uint64_t id=0;
    bool visible=true,path=false,overview=true,exact=false,byName=false;
    std::array<float,3> color{1,.84f,.22f};
    NLOHMANN_DEFINE_TYPE_INTRUSIVE_WITH_DEFAULT(Style,group,name,match,file,x,y,size,width,visible,path,overview,exact,byName,color,sourceType,originalName,source,displayOrder,lineStyle,id)
};
struct Options {
    bool all=false,walk=true,town=true,foreground=true,pause=true,overlay=true,opened=false,wideScan=false,hideCompleted=true,supplyPresetAdded=false;
    int limit=512,targetStorage=0;
    bool lockColumns=false,emptyCategories=false,showDistance=false;
    uint64_t nextTargetId=1;
    std::array<float,5> columnWidths{300,65,150,80,80};
    std::array<float,8> explorerWidths{86,128,200,600,200,210,400,360};
    std::map<std::string,bool> overviewOpen;
    std::vector<std::string> groupOrder;
    std::vector<Style> items;
    std::map<std::string,std::string> groups;
    NLOHMANN_DEFINE_TYPE_INTRUSIVE_WITH_DEFAULT(Options,all,walk,town,foreground,pause,overlay,opened,limit,items,groups,wideScan,hideCompleted,supplyPresetAdded,groupOrder,targetStorage,lockColumns,emptyCategories,nextTargetId,columnWidths,explorerWidths,overviewOpen,showDistance)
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
inline bool overviewMatches(const Style& s,const std::string& term,int filter){
    return s.overview&&lower(s.name).find(term)!=std::string::npos&&
        (filter==1?s.visible:filter==2?s.path:true);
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
inline constexpr std::array<float,5> defaultColumnWidths{300,65,150,80,80};
inline constexpr std::array<float,5> minColumnWidths{70,42,70,62,70};
inline void normalizeLayout(Options& o){
    for(size_t i=0;i<5;++i){
        auto& w=o.columnWidths[i];
        w=std::isfinite(w)?std::clamp(w,minColumnWidths[i],1200.f):defaultColumnWidths[i];
    }
    for(auto& w:o.explorerWidths)w=std::isfinite(w)?std::clamp(w,60.f,2400.f):160.f;
}
inline void assignIds(Options& o){
    std::set<uint64_t> used;
    for(auto& s:o.items){
        if(!s.id||!used.insert(s.id).second)s.id=0;
        else if(s.id<UINT64_MAX)o.nextTargetId=std::max(o.nextTargetId,s.id+1);
    }
    for(auto& s:o.items)if(!s.id){
        while(!o.nextTargetId||used.count(o.nextTargetId))++o.nextTargetId;
        s.id=o.nextTargetId++;used.insert(s.id);
    }
}
inline void normalizeOrder(Options& o){
    assignIds(o);normalizeLayout(o);o.emptyCategories=o.groups.empty()&&o.items.empty();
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
inline bool deleteEmptyGroup(Options& o,const std::string& group){
    if(!o.groups.count(group)||!members(o,group).empty())return false;
    o.groups.erase(group);o.overviewOpen.erase(group);normalizeOrder(o);return true;
}
inline Style duplicate(const Style& original){
    Style copy=original;copy.id=0;copy.displayOrder=-1;copy.originalName.clear();return copy;
}
inline bool moveMember(Options& o,size_t i,const std::string& group){
    if(i>=o.items.size()||!o.groups.count(group)||o.items[i].group==group)return false;
    o.items[i].group=group;o.items[i].displayOrder=-1;normalizeOrder(o);return true;
}
}
