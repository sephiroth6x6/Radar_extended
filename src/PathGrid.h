#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <set>
#include <deque>
#include <new>
#include <utility>
#include <vector>

// Portable path solver: coordinates are grid cells, packed two per byte.
// The original marker never moves. Routes end on a reachable cell nearby.
namespace RadarPath {
struct Target { float x,y; int radius; };
inline constexpr int64_t MaxCells=32000000;
struct Diagnostics {
    const char* status="not_run";
    size_t visited=0;
};
struct Result {
    int cell=-1, distance=-1;
    const char* status="not_run";
    std::vector<std::pair<int,int>> points; // target -> player
};
inline std::vector<Result> Solve(const uint8_t* data,size_t bytes,int w,int h,
                                float px,float py,const std::vector<Target>& targets,Diagnostics* diagnostics=nullptr){
    std::vector<Result> result(targets.size());
    const int64_t count64=int64_t(w)*h;
    if(diagnostics)*diagnostics=Diagnostics{};
    auto abort=[&](const char* reason){
        if(diagnostics)diagnostics->status=reason;
        for(auto& r:result){r=Result{};r.status=reason;}
        return std::move(result);
    };
    if(targets.empty())return abort("no_targets");
    if(!data)return abort("grid_unavailable");
    if(w<2||h<2||w%2||bytes<size_t(count64/2))return abort("invalid_grid");
    if(count64>MaxCells)return abort("grid_cell_limit");
    try{
        const int count=int(count64);
        auto walkable=[&](int n){return ((data[n/2]>>((n%2)*4))&15)!=0;};
        auto nearest=[&](float x,float y,int radius,const auto& accept){
            if(!std::isfinite(x)||!std::isfinite(y)||x<0||y<0||x>=w||y>=h)return -1;
            const int ax=int(x),ay=int(y);
            float best=float(radius*radius)+1.f;int chosen=-1;
            for(int j=(std::max)(0,ay-radius);j<=(std::min)(h-1,ay+radius);++j)
                for(int i=(std::max)(0,ax-radius);i<=(std::min)(w-1,ax+radius);++i){
                    const int n=j*w+i;
                    const float d=(float(i)-x)*(float(i)-x)+(float(j)-y)*(float(j)-y);
                    if(d<best&&accept(n)){best=d;chosen=n;}
                }
            return chosen;
        };
        const int start=nearest(px,py,8,walkable);
        if(start<0)return abort("no_walkable_start");
        std::vector<int> preferred(targets.size(),-1);
        std::set<int> remaining;
        for(size_t i=0;i<targets.size();++i){
            const auto& t=targets[i];
            preferred[i]=nearest(t.x,t.y,std::clamp(t.radius,1,69),walkable);
            if(preferred[i]>=0)remaining.insert(preferred[i]);
        }
        if(remaining.empty())return abort("no_walkable_target");
        // parent stores the direction back to the predecessor. 0 = unseen, 5 = start.
        std::vector<uint8_t> parent(count,0);
        // Keep only the active BFS frontier, not a second full-size distance array
        // or a history of all visited cells. Distances are reconstructed from parents.
        std::deque<int> queue{start};
        size_t seen=1;
        parent[start]=5;
        while(!queue.empty()&&!remaining.empty()){
            const int n=queue.front();queue.pop_front();remaining.erase(n);
            auto visit=[&](int k,uint8_t back){
                if(!parent[k]&&walkable(k)){
                    parent[k]=back;++seen;queue.push_back(k);
                }
            };
            if(n%w>0)visit(n-1,2);
            if(n%w<w-1)visit(n+1,1);
            if(n>=w)visit(n-w,4);
            if(n<count-w)visit(n+w,3);
        }
        auto visited=[&](int n){return parent[n]!=0;};
        auto previous=[&](int n){
            switch(parent[n]){case 1:return n-1;case 2:return n+1;case 3:return n-w;case 4:return n+w;default:return n;}
        };
        for(size_t i=0;i<targets.size();++i){
            const auto& t=targets[i];int n=preferred[i];
            if(n<0){result[i].status="no_walkable_target";continue;}
            if(!visited(n))n=nearest(t.x,t.y,std::clamp(t.radius,1,69),visited);
            if(n<0){result[i].status="unreachable_target";continue;}
            auto& r=result[i];r.cell=n;r.distance=0;r.status="ok";r.points.emplace_back(n%w,n/w);
            for(;n!=start;){
                const int k=previous(n);
                if(k==n)break;
                ++r.distance;
                if(k==start||n-k!=k-previous(k)||r.distance%16==0)r.points.emplace_back(k%w,k/w);
                n=k;
            }
        }
        if(diagnostics){
            diagnostics->visited=seen;
            const auto successful=std::count_if(result.begin(),result.end(),[](const Result& r){return r.cell>=0;});
            diagnostics->status=successful==0?"no_route":size_t(successful)==result.size()?"ok":"partial";
        }
        return result;
    }catch(const std::bad_alloc&){return abort("allocation_failed");}
}
}
