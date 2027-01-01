#include "../src/TargetStorage.h"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace RadarTargets;
static Style item(std::string group,std::string name,std::string match){
    Style s;s.group=group;s.name=name;s.match=match;s.path=true;s.color={.2f,.3f,.4f};return s;
}
int main(){
    const auto parts=terms(" Metadata/A ; ; metadata/B; \t ");
    assert(parts.size()==2&&matches(parts,"metadata/a",true)&&matches(parts,"metadata/b",true));
    assert(!matches(parts,"metadata/ab",true)&&matches(parts,"metadata/ab",false));
    assert(!matches(terms("; ;"),"anything",false));
    Style supply=item("league","Supply Chest"," Other; GenericSupplies/ ");
    supply.source=2;assert(matches(supply,"Metadata/X/GenericSupplies/act1.arm"));
    // Simulate v0.1.6 combined config, with no displayOrder, no groupOrder.
    Options legacy;legacy.groups={{"base","Base Icons"},{"league","League Mechanics"},{"empty","Empty Category"}};
    legacy.items={item("base","A","foo"),supply,item("base","B","foo")};
    legacy.items[0].visible=false;legacy.items[0].size=55;legacy.items[0].file="custom.png";
    Json old=legacy;old.erase("groupOrder");old.erase("targetStorage");
    for(auto& t:old["items"])t.erase("displayOrder");
    Options o=old.get<Options>();normalizeOrder(o);
    assert(o.groupOrder==std::vector<std::string>({"base","league","empty"}));
    assert(members(o,"base")==std::vector<size_t>({0,2}));
    assert(reorderMember(o,2,0,false));
    assert(members(o,"base")==std::vector<size_t>({2,0}));
    // Display order doesn't change the first-match vector.
    assert(o.items[0].name=="A"&&o.items[2].name=="B");
    assert(reorder(o.groupOrder,std::string("league"),std::string("base"),false));
    assert(moveMember(o,2,"league"));
    assert(members(o,"league")==std::vector<size_t>({1,2}));
    const auto dir=fs::temp_directory_path()/("radar-target-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir/"config");
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{dir};
    const auto oldtext=old.dump(2);
    assert(FileIO::AtomicWrite(dir/"config/extended.json",oldtext));
    Storage store;assert(!store.open(dir,o));store.backupLegacy();store.save(o);
    assert(read(dir/"config/extended.v0.1.6.backup.json")==oldtext);
    assert(fs::exists(dir/"targets/Base Icons.json")&&fs::exists(dir/"targets/Empty Category.json"));
    assert(!general(o).contains("items")&&!general(o).contains("groups"));
    Options roundtrip=general(o).get<Options>();Storage reopened;assert(reopened.open(dir,roundtrip));
    assert(roundtrip.groupOrder==o.groupOrder&&roundtrip.items.size()==3);
    for(size_t i=0;i<o.items.size();++i)assert(Json(roundtrip.items[i])==Json(o.items[i]));
    roundtrip.groups["base"]="Renamed";reopened.save(roundtrip);
    assert(fs::exists(dir/"targets/Renamed.json")&&!fs::exists(dir/"targets/Base Icons.json"));
    // Replaying an interrupted multi-file save finishes all category updates.
    auto before=encode(roundtrip);moveMember(roundtrip,0,"league");auto after=encode(roundtrip);
    assert(FileIO::AtomicWrite(dir/"config/targets.pending.json",Json{{"before",before},{"after",after}}.dump()));
    assert(FileIO::AtomicWrite(dir/"targets/League Mechanics.json",after.at("League Mechanics.json")));
    Storage recovery;Options recovered;assert(recovery.open(dir,recovered));
    assert(!fs::exists(dir/"config/targets.pending.json")&&recovered.items[0].group=="league");
    // Prevent accidental overwrite of an externally edited category.
    const auto target=dir/"targets/Renamed.json";
    assert(FileIO::AtomicWrite(target,"broken"));
    bool rejected=false;try{recovery.save(recovered);}catch(...){rejected=true;}
    assert(rejected&&read(target)=="broken");
    rejected=false;try{Storage invalid;invalid.open(dir,recovered);}catch(...){rejected=true;}
    assert(rejected&&read(target)=="broken");
    assert(safeStem("CON")=="_CON"&&safeStem("x/y")=="x_y");
    o.groups["base"]="A/B";o.groups["league"]="A_B";
    assert(encode(o).size()==3);
    // v0.1.8: old JSON defaults, identities, independent duplicate and layout persistence.
    Json prev=o.items.front();prev.erase("id");prev.erase("lineStyle");
    assert(prev.get<Style>().lineStyle==0&&prev.get<Style>().id==0);
    auto id=o.items.front().id;assert(id!=0);
    auto copy=duplicate(o.items.front());assert(copy.id==0&&copy.name==o.items.front().name&&copy.color==o.items.front().color);
    copy.match="New";copy.lineStyle=3;o.items.push_back(copy);normalizeOrder(o);
    assert(o.items.back().id!=0&&o.items.back().id!=id&&o.items.front().id==id);
    assert(o.items.front().match!="New");
    o.columnWidths[0]=240;o.lockColumns=true;o.overviewOpen["base"]=false;
    auto config=general(o).get<Options>();
    assert(config.columnWidths[0]==240&&config.lockColumns&&!config.overviewOpen.at("base"));
    decode(encode(o),config);assert(config.items.back().lineStyle==3&&config.items.back().id==o.items.back().id);
    assert(deleteEmptyGroup(o,"empty")&&!o.groups.count("empty"));
    assert(!deleteEmptyGroup(o,"base"));
    Options empty;empty.groups["custom"]="Custom Icons";normalizeOrder(empty);
    assert(deleteEmptyGroup(empty,"custom")&&empty.emptyCategories&&encode(empty).empty());
    assert(general(empty).get<Options>().emptyCategories);
    // v0.1.9: filter combines the query with overview/visibility/path flags.
    Style filtered;filtered.name="Supply Chest";filtered.visible=false;filtered.path=true;
    assert(overviewMatches(filtered,"supply",0)&&!overviewMatches(filtered,"supply",1)&&overviewMatches(filtered,"supply",2));
    assert(!overviewMatches(filtered,"shrine",2));
    filtered.overview=false;assert(!overviewMatches(filtered,"supply",0)&&!overviewMatches(filtered,"supply",2));
    Json oldConfig=general(o);oldConfig.erase("showDistance");
    assert(!oldConfig.get<Options>().showDistance);
    o.showDistance=true;assert(general(o).get<Options>().showDistance);
    std::cout<<"Target OR matching, independent sorting, migration, JSON roundtrip, rename, recovery and protection passed\n";
}
