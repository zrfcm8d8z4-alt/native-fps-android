#pragma once
#include <algorithm>
#include <cmath>

namespace district {
// A local half-metre navigation window. Its coordinates stay in world space,
// so the search has the same cost in distant districts as at the station.
struct WalkGrid {
    static constexpr int side=161, count=side*side;
    static constexpr float step=.5f;
    int originX=0,originZ=0;
    WalkGrid(float x,float z) {
        originX=int(std::round(x/step))-side/2;
        originZ=int(std::round(z/step))-side/2;
    }
    bool contains(int x,int z) const {
        return x>=originX && z>=originZ && x<originX+side && z<originZ+side;
    }
    int index(int x,int z) const {return (z-originZ)*side+x-originX;}
    int cellX(int i) const {return originX+i%side;}
    int cellZ(int i) const {return originZ+i/side;}
    float x(int i) const {return cellX(i)*step;}
    float z(int i) const {return cellZ(i)*step;}
    int at(float x,float z) const {return index(int(std::round(x/step)),int(std::round(z/step)));}
};
}
