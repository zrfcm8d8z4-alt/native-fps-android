#include "../app/src/main/cpp/spatial_rects.hpp"
#include <cassert>
#include <random>
#include <cstdio>
int main(){
    district::SpatialRects index;
    std::vector<std::array<float,5>> rects;
    std::mt19937 rng(173);
    std::uniform_real_distribution<float> pos(-500,500),size(.01f,22.f),radius(0,8);
    for(int i=0;i<1200;i++){
        std::array<float,5> r={pos(rng),pos(rng),size(rng),size(rng),float(i+1)};
        rects.push_back(r);index.add(r[0],r[1],r[2],r[3],r[4]);
    }
    for(int i=0;i<10000;i++){
        float x=pos(rng),z=pos(rng),w=radius(rng),d=radius(rng);
        bool expected=false;
        for(auto r:rects)if(std::abs(x-r[0])<=w+r[2]&&std::abs(z-r[1])<=d+r[3])expected=true;
        bool actual=index.any(x,z,w,d,[](const auto &){return true;});
        assert(actual==expected);
    }
    index.clear();
    assert(!index.any(0,0,100,100,[](const auto &){return true;}));
    index.add(-8,8,0,0,42);
    assert(index.any(-8,8,0,0,[](const auto &r){return r[4]==42;}));
    std::puts("Spatial queries match brute force");
}
