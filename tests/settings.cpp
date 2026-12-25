#include "RadarSettings.h"
#include "SettingsFile.h"
#include <cassert>
#include <chrono>
#include <iostream>
namespace fs=std::filesystem;
static std::string read(const fs::path& p) {
    std::ifstream in(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),{}};
}
int main(){
    const auto dir=fs::temp_directory_path()/("radar-settings-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    struct Cleanup {fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{dir};
    const auto p=dir/"settings.json";
    RadarSettings s;
    SettingsFile file;
    auto load=[&](){return file.Load(p,[&](const std::string& str){return s.FromText(str);},[&]{return s.ToText();});};
    assert(load()==SettingsFile::State::Missing);
    s.DrawMonsters=false;s.WalkableColor=ImVec4(.1f,.2f,.3f,.4f);
    assert(file.Save(s.ToText()));
    s=RadarSettings{};
    assert(load()==SettingsFile::State::Loaded);
    assert(!s.DrawMonsters&&s.WalkableColor.x==.1f&&s.WalkableColor.w==.4f);
    const auto previous=read(p);
    assert(file.Save(s.ToText())&&read(p)==previous);
    // Migrate old toggle-only configuration; unspecified colors keep defaults.
    assert(FileIO::AtomicWrite(p,R"({"DrawWalkable":true,"DrawMonsters":false})"));
    s=RadarSettings{};
    assert(load()==SettingsFile::State::Loaded);
    assert(s.DrawWalkable&&!s.DrawMonsters&&s.WalkableColor.x==1.f);
    // A cut file is held intact until settings actually change.
    const std::string broken="{\"DrawMonsters\":";
    assert(FileIO::AtomicWrite(p,broken));s=RadarSettings{};
    assert(load()==SettingsFile::State::Corrupt);
    assert(!file.TakeProblem().empty());
    assert(file.Save(s.ToText())&&read(p)==broken);
    s.DrawMonsters=false;
    assert(file.Save(s.ToText()));
    assert(read(p.string()+".corrupt")==broken);
    assert(read(p)==s.ToText());
    // Arbitrary extended data (categories, rules, colors) is preserved byte for byte.
    const auto ext=dir/"extended.json";
    const std::string custom=R"({"items":[{"name":"Supply Chest","source":2,"path":true,"color":[0.2,0.3,1]}],"groups":{"a":"Renamed"}})";
    SettingsFile extended;
    std::string value=custom;
    assert(extended.Load(ext,[&](const std::string& t){value=t;return true;},[&]{return value;})==SettingsFile::State::Missing);
    assert(extended.Save(value));value.clear();
    assert(extended.Load(ext,[&](const std::string& t){value=t;return true;},[&]{return value;})==SettingsFile::State::Loaded);
    assert(value==custom&&read(ext)==custom);
    std::cout<<"Settings persistence, migration, corrupt file protection and extended roundtrip passed\n";
}
