#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
namespace RadarLine {
struct Point{float x,y;};
inline Point at(Point a,Point b,float t){return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t};}
// All distances in projected screen pixels, continuous phase across corners.
// The same sink API is used by the preview and overlay.
template<class Sink>
void draw(const std::vector<Point>& points,int style,float width,Sink& sink){
    if(points.size()<2)return;
    width=std::clamp(width,1.f,10.f);
    style=std::clamp(style,0,3);
    const double dash=std::max(9.f,width*3),gap=std::max(7.f,width*2);
    const double step=style==1?dash+gap:style==2?std::max(9.f,width*2.7f):std::max(48.f,width*8);
    double phase=0,marker=step/2;
    unsigned budget=4096;
    for(size_t i=1;i<points.size();++i){
        Point a=points[i-1],b=points[i];
        const double len=std::hypot(double(b.x)-a.x,double(b.y)-a.y);
        if(!std::isfinite(len)||len<.001)continue;
        if(style==0||style==3)sink.line(a,b,width);
        if(style==0)continue;
        if(style==1){
            double pos=0;
            while(pos<len&&budget){
                const bool on=phase<dash;
                const double run=std::min(len-pos,(on?dash:step)-phase);
                if(run<=1e-8){phase=on?dash:0;continue;}
                if(on){sink.line(at(a,b,float(pos/len)),at(a,b,float((pos+run)/len)),width);--budget;}
                pos+=run;phase+=run;if(phase>=step-1e-8)phase=0;
            }
            if(pos<len)phase=std::fmod(phase+len-pos,step);
        }else{
            while(marker<=len&&budget){
                Point p=at(a,b,float(marker/len));
                if(style==2)sink.dot(p,width*.5f);
                else{
                    const float ux=float((b.x-a.x)/len),uy=float((b.y-a.y)/len),sz=std::max(5.f,width*1.9f);
                    sink.triangle({p.x+ux*sz,p.y+uy*sz},{p.x-ux*sz-uy*sz*.8f,p.y-uy*sz+ux*sz*.8f},{p.x-ux*sz+uy*sz*.8f,p.y-uy*sz-ux*sz*.8f});
                }
                --budget;marker+=step;
            }
            marker-=len;
            if(marker<=0)marker=step-std::fmod(-marker,step);
        }
    }
}
}
