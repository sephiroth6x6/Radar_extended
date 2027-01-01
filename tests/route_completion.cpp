#include "../src/PathGrid.h"
#include "../src/Completion.h"
#include <cassert>
#include <iostream>
#include <string_view>

struct Grid {
    int w,h;
    std::vector<uint8_t> data;
    Grid(int width,int height):w(width),h(height),data(size_t(w*h/2),0){}
    void set(int x,int y){int n=y*w+x;data[n/2]|=uint8_t(1u<<((n%2)*4));}
    auto solve(float x,float y,std::vector<RadarPath::Target> targets){
        return RadarPath::Solve(data.data(),data.size(),w,h,x,y,targets);
    }
};
int main(){
    // Disconnected nearest walkable tile: choose the nearest reachable tile instead.
    Grid g(100,100);
    for(int x=1;x<50;++x)g.set(x,50);
    g.set(51,50);
    auto r=g.solve(1,50,{{51,50,24}});
    assert(r[0].cell==50*100+49&&r[0].distance==48);
    assert(r[0].points.front()==std::make_pair(49,50));
    // Target is on a blocked room centre more than six cells from the corridor.
    r=g.solve(1,50,{{35,70,46}});
    assert(r[0].cell==50*100+35);
    // Long, winding detour around a wall (not a straight line).
    Grid winding(100,100);
    for(int y=1;y<99;++y){winding.set(1,y);winding.set(98,y);}
    for(int x=1;x<99;++x)winding.set(x,98);
    r=winding.solve(1,1,{{98,1,1}});
    assert(r[0].distance==291);
    // More than the previous 900,000 explored cells (fully open map).
    Grid large(1000,1000);
    for(int y=0;y<1000;++y)for(int x=0;x<1000;++x)large.set(x,y);
    r=large.solve(0,0,{{999,999,1}});
    assert(r[0].distance==1998);
    // Alpine Ridge-sized grid: exceeds the old 12M-cell cap.
    {
        Grid tower(6004,3244);
        std::fill(tower.data.begin(),tower.data.end(),0x11);
        RadarPath::Diagnostics diag;
        auto routes=RadarPath::Solve(tower.data.data(),tower.data.size(),tower.w,tower.h,0,0,
            {{6003,3243,1},{100,100,1}},&diag);
        assert(routes[0].distance==9246&&routes[1].distance==200);
        assert(diag.visited>12000000&&std::string_view(diag.status)=="ok");
        assert(routes[0].points.back()==std::make_pair(0,0));
        int length=0;
        for(size_t i=1;i<routes[0].points.size();++i){
            auto [x,y]=routes[0].points[i-1];auto [u,v]=routes[0].points[i];
            assert(x==u||y==v);length+=std::abs(x-u)+std::abs(y-v);
        }
        assert(length==routes[0].distance);
        auto invalid=RadarPath::Solve(tower.data.data(),tower.data.size(),tower.w, tower.h, -1,0,{{10,10,1}},&diag);
        assert(invalid[0].cell<0&&std::string_view(diag.status)=="no_walkable_start");
        invalid=RadarPath::Solve(nullptr,0,tower.w,tower.h,0,0,{{10,10,1}},&diag);
        assert(std::string_view(diag.status)=="grid_unavailable");
        // Limit checked before reading any cells or allocating solver storage.
        invalid=RadarPath::Solve(tower.data.data(),size_t(33000000/2),6600,5000,0,0,{{10,10,1}},&diag);
        assert(std::string_view(diag.status)=="grid_cell_limit");
        invalid=RadarPath::Solve(tower.data.data(),1,tower.w,tower.h,0,0,{{10,10,1}},&diag);
        assert(std::string_view(diag.status)=="invalid_grid");
    }
    // No false route if no reachable tile near target.
    r=g.solve(1,50,{{98,98,24}});assert(r[0].cell<0&&std::string_view(r[0].status)=="no_walkable_target");
    g.set(98,98);
    RadarPath::Diagnostics diag;
    r=RadarPath::Solve(g.data.data(),g.data.size(),g.w,g.h,1,50,{{98,98,1},{2,50,1}},&diag);
    assert(r[0].cell<0&&std::string_view(r[0].status)=="unreachable_target"&&r[1].distance==1);
    assert(std::string_view(diag.status)=="partial");
    // Confirmed supply state persists until area reset, independent of live visibility.
    RadarCompletion::AreaState state;state.reset(2);
    assert(RadarCompletion::SupplyRoom("metadata/terrain/gallows/leagues/conquerors/encounters/act_1/act_1_genericsupplies/foo.arm"));
    assert(RadarCompletion::SupplyRoom("metadata/terrain/gallows/leagues/conquerors/encounters/act_4/act_4_genericsupplies/foo.arm"));
    assert(RadarCompletion::SupplyChest("metadata/chests/conquerors/supplieschestcampaign"));
    state.observeSupply(637,1190.5f,754.5f,false);
    assert(!state.roomOpened(1150,713,1219,782));
    state.observeSupply(637,1190.5f,754.5f,true);
    assert(state.roomOpened(1150,713,1219,782));
    assert(!state.roomOpened(0,0,100,100));
    state.observeSupply(638,1180,750,false);
    assert(!state.roomOpened(1150,713,1219,782));
    state.observeSupply(638,1180,750,true);
    assert(state.roomOpened(1150,713,1219,782));
    state.complete(637,"chest");assert(state.isComplete(637,"chest"));
    state.reset(3);assert(!state.roomOpened(1150,713,1219,782));
    assert(!state.isComplete(637,"chest"));
    // Same generated instance after hideout, even with a different load counter.
    auto map=RadarCompletion::InstanceKey(100,"MapTrail","instance_A",{"room2","room1"});
    auto same=RadarCompletion::InstanceKey(100,"MapTrail","instance_A",{"room1","room2"});
    auto fresh=RadarCompletion::InstanceKey(100,"MapTrail","instance_B",{"room1","room2"});
    auto newLayout=RadarCompletion::InstanceKey(100,"MapTrail","instance_A",{"room1","room3"});
    assert(map==same&&map!=fresh&&map!=newLayout);
    RadarCompletion::InstanceCache cache;
    cache.activate(10,map);cache.observeSupply(637,1190.5f,754.5f,true);
    cache.activate(11);assert(!cache.roomOpened(1150,713,1219,782));
    cache.activate(12);cache.observeSupply(999,1190.5f,754.5f,false);
    cache.activate(12,same);assert(cache.roomOpened(1150,713,1219,782));
    cache.observeSupply(1000,1180.f,750.f,false);
    assert(!cache.roomOpened(1150,713,1219,782));
    cache.observeSupply(1000,1180.f,750.f,true);
    cache.activate(13,fresh);assert(!cache.roomOpened(1150,713,1219,782));
    cache.activate(14,newLayout);assert(!cache.roomOpened(1150,713,1219,782));
    cache.activate(15,map);assert(cache.roomOpened(1150,713,1219,782));
    cache.clear();assert(!cache.roomOpened(1150,713,1219,782));
    std::cout<<"route/completion tests passed\n";
}
