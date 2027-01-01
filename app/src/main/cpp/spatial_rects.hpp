#pragma once
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>
#include <array>

namespace district {
// Static world rectangles are indexed once. A query only visits the cells
// around an actor instead of scanning every building in the city.
class SpatialRects {
    using Rect=std::array<float,5>; // centre X/Z, half-width/depth, optional value
    std::unordered_map<uint64_t,std::vector<size_t>> cells;
    std::vector<Rect> rects;
    static int cell(float v){return int(std::floor(v/8.f));}
    static uint64_t key(int x,int z){
        return (uint64_t(uint32_t(x))<<32)|uint32_t(z);
    }
public:
    void clear(){cells.clear();rects.clear();}
    void add(float x,float z,float w,float d,float value=0){
        if(!std::isfinite(x)||!std::isfinite(z)||!std::isfinite(w)||!std::isfinite(d)||w<0||d<0)return;
        size_t id=rects.size();rects.push_back({x,z,w,d,value});
        for(int a=cell(x-w);a<=cell(x+w);a++)
            for(int b=cell(z-d);b<=cell(z+d);b++)cells[key(a,b)].push_back(id);
    }
    // The predicate may see a rectangle more than once for multi-cell queries.
    // It must be free of side effects, or perform an idempotent accumulation.
    template<class Predicate> bool any(float x,float z,float w,float d,Predicate predicate)const{
        for(int a=cell(x-w);a<=cell(x+w);a++)for(int b=cell(z-d);b<=cell(z+d);b++){
            auto it=cells.find(key(a,b));if(it==cells.end())continue;
            for(size_t id:it->second){
                const auto &r=rects[id];
                if(std::abs(x-r[0])>w+r[2]||std::abs(z-r[1])>d+r[3])continue;
                if(predicate(r))return true;
            }
        }
        return false;
    }
};
}
