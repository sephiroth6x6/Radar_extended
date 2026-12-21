#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <set>
#include <utility>
#include <vector>

// Portable path solver: coordinates are grid cells, packed two per byte.
// The original marker never moves. Routes end on a reachable cell nearby.
namespace RadarPath {
struct Target { float x,y; int radius; };
struct Result {
    int cell=-1, distance=-1;
    std::vector<std::pair<int,int>> points; // target -> player
};
inline std::vector<Result> Solve(const uint8_t* data,size_t bytes,int w,int h,
                                float px,float py,const std::vector<Target>& targets){
    std::vector<Result> result(targets.size());
    const int64_t count64=int64_t(w)*h;
    if(!data||w<2||h<2||w%2||count64>12000000||bytes<size_t(count64/2)||targets.empty())return result;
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
    if(start<0)return result;
    std::vector<int> preferred(targets.size(),-1);
    std::set<int> remaining;
    for(size_t i=0;i<targets.size();++i){
        const auto& t=targets[i];
        preferred[i]=nearest(t.x,t.y,std::clamp(t.radius,1,69),walkable);
        if(preferred[i]>=0)remaining.insert(preferred[i]);
    }
    if(remaining.empty())return result;
    // parent stores the direction back to the predecessor. 0 = unseen, 5 = start.
    std::vector<uint8_t> parent(count,0);
    std::vector<int> distance(count,0),queue{start};
    parent[start]=5;
    for(size_t i=0;i<queue.size()&&!remaining.empty();++i){
        const int n=queue[i];remaining.erase(n);
        auto visit=[&](int k,uint8_t back){
            if(!parent[k]&&walkable(k)){
                parent[k]=back;distance[k]=distance[n]+1;queue.push_back(k);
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
        if(n<0)continue;
        if(!visited(n))n=nearest(t.x,t.y,std::clamp(t.radius,1,69),visited);
        if(n<0)continue;
        auto& r=result[i];r.cell=n;r.distance=distance[n];r.points.emplace_back(n%w,n/w);
        for(;n!=start;){
            const int k=previous(n);
            if(k==n)break;
            if(k==start||n-k!=k-previous(k)||distance[k]%16==0)r.points.emplace_back(k%w,k/w);
            n=k;
        }
    }
    return result;
}
}
