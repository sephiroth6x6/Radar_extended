#pragma once
#include "TargetModel.h"
#include "core/FileIO.h"
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <set>
namespace RadarTargets {
namespace fs=std::filesystem;
using Files=std::map<std::string,std::string>;
inline fs::path pathOf(const std::string& s){return fs::path(std::u8string(s.begin(),s.end()));}
inline std::string filename(const fs::path& p){
    const auto s=p.filename().u8string();return {s.begin(),s.end()};
}
inline std::string read(const fs::path& p){
    std::ifstream in(p,std::ios::binary);
    if(!in)throw std::runtime_error("Cannot read "+filename(p));
    std::string text{std::istreambuf_iterator<char>(in),{}};
    if(in.bad())throw std::runtime_error("Cannot read "+filename(p));
    return text;
}
inline std::string safeStem(std::string s) {
    for(char& c:s)if(static_cast<unsigned char>(c)<32||std::string_view("<>:\"/\\|?*").find(c)!=std::string_view::npos)c='_';
    while(!s.empty()&&(s.back()=='.'||s.back()==' '))s.pop_back();
    if(s.empty()||s.size()>160)s="Category";
    auto key=lower(s.substr(0,s.find('.')));
    if(key=="con"||key=="prn"||key=="aux"||key=="nul"||
        (key.size()==4&&(key.substr(0,3)=="com"||key.substr(0,3)=="lpt")&&key[3]>='0'&&key[3]<='9'))s="_"+s;
    return s;
}
inline bool safeName(const std::string& name){
    return name.size()>5&&lower(name.substr(name.size()-5))==".json"&&
        safeStem(name.substr(0,name.size()-5))==name.substr(0,name.size()-5);
}
inline Json general(const Options& o){
    Json j=o;j.erase("items");j.erase("groups");j.erase("groupOrder");j["targetStorage"]=1;return j;
}
inline Files encode(const Options& o){
    Files out;std::set<std::string> used;
    for(size_t n=0;n<o.groupOrder.size();++n){
        const auto& id=o.groupOrder[n];const auto& name=o.groups.at(id);
        const auto stem=safeStem(name);
        std::string file=stem+".json";
        for(int suffix=2;!used.insert(lower(file)).second;++suffix)file=stem+" ("+std::to_string(suffix)+").json";
        Json j={{"schema",1},{"id",id},{"name",name},{"order",n},{"targets",Json::array()}};
        for(auto i:members(o,id)){
            Json t=o.items[i];t.erase("group");t["priority"]=i;j["targets"].push_back(std::move(t));
        }
        out.emplace(file,j.dump(2)+"\n");
    }
    return out;
}
inline void decode(const Files& files,Options& o){
    struct Group{int order;std::string id,name;std::vector<std::pair<int,Style>> items;};
    std::vector<Group> groups;std::set<std::string> names,ids;
    for(const auto& [file,text]:files){
        if(!safeName(file)||!names.insert(lower(file)).second)throw std::runtime_error("Invalid category filename: "+file);
        const auto j=Json::parse(text);
        if(j.at("schema").get<int>()!=1||!j.at("targets").is_array())throw std::runtime_error("Unsupported category: "+file);
        Group g{j.at("order").get<int>(),j.at("id").get<std::string>(),j.at("name").get<std::string>(),{}};
        if(g.id.empty()||g.name.empty()||!ids.insert(g.id).second)throw std::runtime_error("Duplicate or invalid category ID: "+file);
        int rank=0;
        for(const auto& t:j.at("targets")){
            if(!t.is_object()||!t.contains("name"))throw std::runtime_error("Invalid target: "+file);
            Style s=t.get<Style>();s.group=g.id;
            if(s.name.empty())throw std::runtime_error("Unnamed target: "+file);
            // File array order is authoritative; priority stays independent.
            s.displayOrder=rank++;
            g.items.emplace_back(t.value("priority",INT_MAX),std::move(s));
        }
        groups.push_back(std::move(g));
    }
    std::stable_sort(groups.begin(),groups.end(),[](auto& a,auto& b){return a.order<b.order;});
    Options next=o;next.groups.clear();next.groupOrder.clear();next.items.clear();
    std::vector<std::pair<int,Style>> all;
    for(auto& g:groups){
        next.groups.emplace(g.id,g.name);next.groupOrder.push_back(g.id);
        for(auto& t:g.items)all.push_back(std::move(t));
    }
    std::stable_sort(all.begin(),all.end(),[](auto& a,auto& b){return a.first<b.first;});
    for(auto& t:all)next.items.push_back(std::move(t.second));
    o=std::move(next);
}
class Storage {
    fs::path home;
    Files baseline;
    bool ready=false;
    fs::path journal()const{return home/"config"/"targets.pending.json";}
    fs::path folder()const{return home/"targets";}
    static void write(const fs::path& p,const std::string& text){
        if(!FileIO::AtomicWrite(p,text))throw std::runtime_error("Cannot save "+filename(p));
    }
    Files scan()const{
        Files files;
        if(!fs::exists(folder()))return files;
        for(const auto& e:fs::directory_iterator(folder())){
            auto name=filename(e.path());
            if(lower(e.path().extension().string())!=".json")continue;
            if(!e.is_regular_file()||e.is_symlink()||!safeName(name))throw std::runtime_error("Invalid target file: "+name);
            files.emplace(name,read(e.path()));
        }
        return files;
    }
    static void checkFiles(const Files& f){
        std::set<std::string> seen;
        for(auto& [name,body]:f)if(!safeName(name)||!seen.insert(lower(name)).second)
            throw std::runtime_error("Invalid transaction filename");
    }
    void apply(const Files& before,const Files& after){
        checkFiles(before);checkFiles(after);
        fs::create_directories(folder());
        const auto current=scan();
        // Only overwrite files that are still in the transaction's old/new state.
        for(auto& [name,text]:current){
            auto a=before.find(name),b=after.find(name);
            if((a==before.end()||a->second!=text)&&(b==after.end()||b->second!=text))
                throw std::runtime_error("Target files changed externally; restart after resolving transaction");
        }
        for(const auto& [name,text]:after){
            const auto it=current.find(name);
            if(it==current.end()||it->second!=text)write(folder()/pathOf(name),text);
        }
        for(const auto& [name,text]:before){
            const auto key=lower(name);
            if(std::none_of(after.begin(),after.end(),[&](auto& p){return lower(p.first)==key;}))
                fs::remove(folder()/pathOf(name));
        }
        if(!fs::remove(journal()))throw std::runtime_error("Cannot remove target transaction");
    }
public:
    bool open(const fs::path& dir,Options& o){
        home=dir;ready=false;
        if(fs::exists(journal())){
            const auto j=Json::parse(read(journal()));
            apply(j.at("before").get<Files>(),j.at("after").get<Files>());
        }
        baseline=scan();
        if(!baseline.empty())decode(baseline,o);
        ready=true;
        return !baseline.empty();
    }
    void backupLegacy(){
        const auto file=home/"config"/"extended.json";
        const auto backup=home/"config"/"extended.v0.1.6.backup.json";
        if(fs::exists(file)&&!fs::exists(backup)){
            fs::create_directories(backup.parent_path());write(backup,read(file));
        }
    }
    void save(const Options& o){
        if(!ready)throw std::runtime_error("Targets not loaded");
        if(fs::exists(journal())){
            const auto j=Json::parse(read(journal()));
            apply(j.at("before").get<Files>(),j.at("after").get<Files>());
            baseline=scan();
        }
        if(scan()!=baseline)throw std::runtime_error("Target files changed externally; restart the plugin to reload");
        auto desired=encode(o);
        // Keep casing for case-only renames on Windows; content still carries the new name.
        Files next;
        for(auto& [name,text]:desired){
            auto it=std::find_if(baseline.begin(),baseline.end(),[&](auto& p){return lower(p.first)==lower(name);});
            next.emplace(it==baseline.end()?name:it->first,text);
        }
        if(next==baseline)return;
        fs::create_directories(journal().parent_path());
        write(journal(),Json{{"before",baseline},{"after",next}}.dump());
        apply(baseline,next);
        baseline=std::move(next);
    }
};
}
