#include "../app/src/main/cpp/person_collision.hpp"
#include <cassert>
#include <cmath>
int main(){
    using namespace district;
    assert(personTravel(0,0,10,0,5,0,.62f)>.4f);
    assert(personTravel(0,0,10,0,5,0,.62f)<.5f);
    assert(personTravel(0,0,-1,0,.2f,0,.62f)==1.f);
    assert(personTravel(0,0,1,0,.2f,0,.62f)==0.f);
    assert(personTravel(0,0,10,0,5,2,.62f)==1.f);
    assert(vehiclePersonTravel(0,0,0,0,-10,0,-6)<.5f);
    assert(vehiclePersonTravel(0,0,0,0,10,0,6)<.5f);
    assert(vehiclePersonTravel(0,0,0,10,0,6,0)<.5f);
    assert(vehiclePersonTravel(0,0,0,0,-10,4,-6)==1.f);
    assert(vehiclePersonTravel(0,0,0,0,-1,0,2.5f)==1.f);
    assert(vehiclePersonTravel(0,0,0,0,1,0,2.5f)==0.f);
    assert(vehiclePersonTravel(0,0,1.57079633f,10,0,6,0)<.5f);
    assert(vehicleVehicleTravel(0,0,0,0,-10,0,-8,0)>.3f);
    assert(vehicleVehicleTravel(0,0,0,0,-10,0,-8,0)<.4f);
    assert(vehicleVehicleTravel(0,0,0,0,10,0,8,0)<.4f);
    assert(vehicleVehicleTravel(0,0,0,10,0,8,0,1.57079633f)<.5f);
    assert(vehicleVehicleTravel(0,0,0,0,-10,8,-8,0)==1.f);
    assert(vehicleVehicleTravel(0,0,0,0,-1,0,4.7f,0)==1.f);
    assert(vehicleVehicleTravel(0,0,0,0,1,0,4.7f,0)==0.f);
}
