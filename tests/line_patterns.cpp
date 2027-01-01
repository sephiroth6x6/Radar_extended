#include "../src/LinePattern.h"
#include <array>
#include <cassert>
#include <iostream>
using namespace RadarLine;
struct Sink{
    std::vector<std::pair<Point,Point>> lines;std::vector<Point> dots;
    std::vector<std::array<Point,3>> arrows;
    void line(Point a,Point b,float){lines.push_back({a,b});}
    void dot(Point p,float){dots.push_back(p);}
    void triangle(Point a,Point b,Point c){arrows.push_back({a,b,c});}
};
int main(){
    std::vector<Point> p{{0,0},{25,0},{25,100},{125,100}};
    Sink solid;draw(p,0,3,solid);assert(solid.lines.size()==3);
    Sink dashed;draw(p,1,3,dashed);assert(dashed.lines.size()>3);
    // Dash phase crosses corners without restarting.
    assert(dashed.lines[0].first.x==0&&dashed.lines[0].second.x==9);
    assert(dashed.lines[1].first.x==16&&dashed.lines[1].second.x==25);
    assert(dashed.lines[2].first.y==7);
    Sink dotted;draw(p,2,3,dotted);assert(dotted.dots.size()>10);assert(dotted.dots[0].x==4.5f);
    Sink arrows;draw(p,3,3,arrows);assert(arrows.lines.size()==3&&arrows.arrows.size()>=4);
    assert(arrows.arrows[0][0].x>arrows.arrows[0][1].x);
    assert(arrows.arrows[1][0].y>arrows.arrows[1][1].y);
    Sink empty;draw({{0,0},{0,0}},3,2,empty);assert(empty.arrows.empty());
    Sink huge;draw({{0,0},{1e9f,0}},1,2,huge);assert(huge.lines.size()<=4096);
    std::cout<<"Line styles, continuous phase, filled arrow direction and bounded geometry passed\n";
}
