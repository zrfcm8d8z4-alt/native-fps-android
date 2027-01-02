#include "../app/src/main/cpp/world_debug.hpp"
#include <array>
#include <cassert>
int main(){
    std::array<float,district::DebugFrame::length> data{};
    district::DebugFrame f(data.data());
    float route[]={1,2,3,4,5,6,7,8};
    for(int i=0;i<100;i++)f.actor(i,1,1,2,0,3,4,-1,5,6,0,0,route,4);
    assert(data[0]==64 && data[21]==8);
    district::DebugFrame vehicles(data.data());
    vehicles.vehicle(99,5,1,2,0,3,0,27,1,2,0,0,nullptr,0,2);
    assert(data[1+21]==2 && data[1+7]==27);
    district::DebugFrame walker(data.data());
    walker.actor(100,0,1,2,0,0,0,-1,3,4,5,2,route,2,2);
    assert(data[1+22]==2 && data[1+10]==5 && data[1+11]==2);
    for(int i=0;i<300;i++)f.box(1,2,3,4,.5f,1,2,3);
    assert(data[district::DebugFrame::boxStart]==256);
    int k=district::DebugFrame::boxStart+1;
    assert(data[k+4]==.5f && data[k+5]==1 && data[k+6]==2 && data[k+7]==3);
}
