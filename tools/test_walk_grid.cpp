#include "../app/src/main/cpp/walk_grid.hpp"
#include <cassert>
#include <cstdio>
int main(){
    for(float x:{-800.f,-69.f,-.3f,0.f,69.f,435.f})
        for(float z:{-500.f,-1.f,0.f,80.f,900.f}){
            district::WalkGrid grid(x,z);
            int i=grid.at(x,z);
            assert(i>=0 && i<grid.count);
            assert(std::abs(grid.x(i)-x)<=.25f && std::abs(grid.z(i)-z)<=.25f);
            for(int j:{0,grid.side-1,grid.count-1}){
                assert(grid.index(grid.cellX(j),grid.cellZ(j))==j);
            }
            assert(!grid.contains(grid.originX-1,grid.originZ));
            assert(!grid.contains(grid.originX+grid.side,grid.originZ));
        }
    std::puts("World-space navigation windows OK");
}
