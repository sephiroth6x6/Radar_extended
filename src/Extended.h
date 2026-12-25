#pragma once
#include <windows.h>
#include <d3d11.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <commdlg.h>
#include <map>
#include <set>
#include <queue>
#include <mutex>
#include <array>
#include "json.hpp"
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"comdlg32.lib")
#undef min
#undef max
#include "PathGrid.h"
#include "Completion.h"
using Microsoft::WRL::ComPtr;
using Json=nlohmann::json;
namespace fs=std::filesystem;
using E=PluginSDK::Entity;
using T=PluginSDK::EntityType;
using S=PluginSDK::EntitySubtype;
using State=PluginSDK::EntityState;
struct Style {
    std::string group,name,match,file,originalName;
    int sourceType=-1,source=0; // 0 entity metadata/name, 1 terrain TGT, 2 room, 3 entity TGT
    int x=0,y=0,size=30,width=3;
    bool visible=true,path=false,overview=true,exact=false,byName=false;
    std::array<float,3> color{1,.84f,.22f};
    NLOHMANN_DEFINE_TYPE_INTRUSIVE_WITH_DEFAULT(Style,group,name,match,file,x,y,size,width,visible,path,overview,exact,byName,color,sourceType,originalName,source)
};
struct Options {
    bool all=false,walk=true,town=true,foreground=true,pause=true,overlay=true,opened=false,wideScan=false,hideCompleted=true,supplyPresetAdded=false;
    int limit=512;
    std::vector<Style> items;
    std::map<std::string,std::string> groups;
    NLOHMANN_DEFINE_TYPE_INTRUSIVE_WITH_DEFAULT(Options,all,walk,town,foreground,pause,overlay,opened,limit,items,groups,wideScan,hideCompleted,supplyPresetAdded)
};
static std::string utf(const std::wstring& s){
    int len=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    std::string out(len,0);
    if(len)WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),len,nullptr,nullptr);
    return out;
}
static std::string lower(std::string s){
    for(auto& c:s)if(c>='A'&&c<='Z')c+='a'-'A';
    return s;
}
static ComPtr<ID3D11ShaderResourceView> loadTexture(void* ptr,const fs::path& file){
    ComPtr<ID3D11ShaderResourceView> view;
    auto d=static_cast<ID3D11Device*>(ptr);
    if(!d)return view;
    struct Init {HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);~Init(){if(SUCCEEDED(result))CoUninitialize();}} init;
    ComPtr<IWICImagingFactory> f;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> cv;
    UINT w=0,h=0;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(f.GetAddressOf())))||
       FAILED(f->CreateDecoderFromFilename(file.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder))||
       FAILED(decoder->GetFrame(0,&frame))||FAILED(frame->GetSize(&w,&h))||!w||!h||w>8192||h>8192||w*h>8000000||
       FAILED(f->CreateFormatConverter(&cv))||FAILED(cv->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return view;
    std::vector<BYTE> bytes(w*h*4);
    if(FAILED(cv->CopyPixels(nullptr,w*4,UINT(bytes.size()),bytes.data())))return view;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA raw{bytes.data(),w*4,0};
    ComPtr<ID3D11Texture2D> texture;
    if(SUCCEEDED(d->CreateTexture2D(&desc,&raw,&texture)))d->CreateShaderResourceView(texture.Get(),nullptr,&view);
    return view;
}
static std::string category(const E& e){
    // Friendly monsters must not fall through to hostile subtype/rarity icons.
    if(e.EntityType==T::Monster&&e.EntityState==State::MonsterFriendly)return "Friendly";
    switch(e.EntitySubtype){
    case S::BreachChest:return "Breach Chest";
    case S::Strongbox:return "Strongbox";
    case S::JewellerStrongbox:return "Jeweller's Strongbox";
    case S::ResearcherStrongbox:return "Researcher's Strongbox";
    case S::LargeStrongbox:return "Large Strongbox";
    case S::OmenChest:return "Omen Chest";
    case S::ChestMagic:return "Magic Chests";
    case S::ChestRare:return "Rare Chests";
    case S::SpecialNPC:return "Special NPC";
    case S::POIMonster:return "POI Monster";
    default:break;
    }
    switch(e.EntityType){
    case T::Monster:{
        if(e.EntityState==State::PinnacleBossHidden)return "Pinnacle Boss Not Attackable";
        static const char* rarity[]={"Normal Monster","Magic Monster","Rare Monster","Unique Monster"};
        return rarity[std::clamp(e.Rarity,0,3)];}
    case T::Chest:return "All Other Chest";
    case T::Player:return e.EntityState==State::PlayerLeader?"Leader":"Player";
    case T::Shrine:return "Shrine";
    case T::NPC:return "NPC";
    case T::DeliriumBomb:return "Delirium Bomb";
    case T::DeliriumSpawner:return "Delirium Spawner";
    case T::OtherImportant:return "Other Important";
    case T::AreaTransition:return "Transition";
    default:return "";
    }
}

