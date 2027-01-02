#include "../app/src/main/cpp/pedestrian_impact.hpp"
#include "../app/src/main/cpp/person_collision.hpp"
#include "../app/src/main/cpp/district_walkers.hpp"
#include <cassert>
#include <limits>
using district::PedestrianImpact;
int main(){
    PedestrianImpact p;
    assert(!p.hit(1.f));assert(!p.hit(std::numeric_limits<float>::quiet_NaN()));
    assert(p.hit(3.f) && p.fall==4 && !p.dead);
    assert(!p.hit(20));p.tick(4,false);assert(!p.down() && p.limp==8);
    assert(p.hit(8) && p.fall==30);p.tick(29.9f,false);assert(p.down());
    p.tick(.2f,false);assert(!p.down());
    assert(p.hit(-20) && p.dead && p.pose()<0);
    assert(!p.tick(60,false) && p.dead);
    assert(p.tick(.1f,true) && !p.down() && p.generation==1);
    district::DistrictWalkers walkers;
    float frame[1344]{};
    walkers.active=1;walkers.hit(0,8);walkers.hit(1,20);
    assert(walkers.people[0].injury.fall==30 && !walkers.people[1].injury.dead);
    walkers.step(.05f,[](float,float,int){return true;},0,0);
    walkers.write(frame);assert(frame[900]==2 && frame[906]==-1 && frame[1208]>0);
    walkers.active=36;walkers.hit(1,20);
    for(int i=0;i<1201;i++)walkers.step(.05f,[](float,float,int){return true;},10000,10000);
    assert(!walkers.people[1].injury.dead && walkers.people[1].injury.generation==1);
    assert(district::vehicleFootprintsOverlap(0,0,0,0,1,0));
    assert(!district::vehicleFootprintsOverlap(0,0,0,10,0,0));
    assert(district::vehicleContainsPerson(0,0,0,0,1));
    assert(!district::vehicleContainsPerson(0,0,0,4,0));
}
