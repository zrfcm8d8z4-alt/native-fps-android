#include "../app/src/main/cpp/world_debug.hpp"
#include <array>
#include <cassert>
int main(){
    std::array<float,district::DebugFrame::length> data{};
    district::DebugFrame f(data.data());
    float route[]={1,2,3,4,5,6,7,8};
    for(int i=0;i<100;i++)f.actor(i,1,1,2,0,3,4,-1,5,6,0,0,route,4);
    assert(data[0]==64 && data[21]==8);
    for(int i=0;i<300;i++)f.box(1,2,3,4,.5f,1);
    assert(data[district::DebugFrame::boxStart]==256);
    int k=district::DebugFrame::boxStart+1;
    assert(data[k+4]==.5f && data[k+5]==1);
}
