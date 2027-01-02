#include "../app/src/main/cpp/vehicle_proximity.hpp"
#include <cassert>
#include <cmath>
#include <random>
#include <iostream>
int main(){
    std::mt19937 rng(497);std::uniform_real_distribution<float> d(-50,50),a(-3.14f,3.14f);
    for(int i=0;i<200000;i++){
        float x=d(rng),z=d(rng),cx=d(rng),cz=d(rng),yaw=a(rng);
        // Include many nearby points as well as broad-phase misses.
        if(i%2==0){x=cx+d(rng)*.06f;z=cz+d(rng)*.06f;}
        float dx=x-cx,dz=z-cz,c=std::cos(yaw),s=std::sin(yaw);
        bool reference=std::abs(dx*c+dz*s)<1.25f && std::abs(dx*s-dz*c)<2.50f;
        assert(district::vehicleContains(x,z,cx,cz,yaw,1.25f,2.50f)==reference);
    }
    assert(district::vehicleContains(0,0,0,0,0,1.25f,2.50f));
    assert(!district::vehicleContains(1.25f,0,0,0,0,1.25f,2.50f));
    std::cout<<"Vehicle proximity matches oriented footprints\n";
}
