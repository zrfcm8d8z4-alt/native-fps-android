#include "../app/src/main/cpp/patrol_dispatch.hpp"
#include "../app/src/main/cpp/city_life.hpp"
#include "../app/src/main/cpp/traffic_rules.hpp"
#include <cassert>
#include <cstdio>
using namespace district;
int main(){
    assert(patrolCarResponder(6,true,false)==Responder::Street);
    assert(patrolCarResponder(27,false,true)==Responder::City);
    assert(patrolCarResponder(7,true,true)==Responder::None);
    assert(patrolCarResponder(6,false,true)==Responder::None);
    assert(contactedOfficer(4)==Responder::Street && contactedOfficer(13)==Responder::City);
    assert(contactedOfficer(5)==Responder::Booth && contactedOfficer(6)==Responder::Station);
    assert(contactedOfficer(2)==Responder::None);
    assert(nearbyFootOfficer(true,5.f));
    assert(!nearbyFootOfficer(false,5.f));
    assert(!nearbyFootOfficer(true,13.f));
    assert(!nearbyFootOfficer(true,NAN));
    assert(stationGuardWitnessRange(8.f) && stationGuardWitnessRange(12.f));
    assert(!stationGuardWitnessRange(20.f) && !stationGuardWitnessRange(NAN));
    assert(contactDialogueReady(true,true,false,1.4f,false,0));
    assert(!contactDialogueReady(true,false,false,1.f,false,0));
    assert(!contactDialogueReady(true,true,true,1.f,false,0));
    assert(!contactDialogueReady(false,true,false,1.f,false,0));
    assert(!contactDialogueReady(true,true,false,1.41f,true,0));
    assert(!contactDialogueReady(true,true,false,1.f,true,2.f));
    std::array<WitnessCandidate,3> c={{{true,true,12},{true,true,5},{true,true,8}}};
    assert(nearestResponder(c)==Responder::City);
    c[1].available=false;assert(nearestResponder(c)==Responder::Booth);
    c[2].witnessed=false;assert(nearestResponder(c)==Responder::Street);
    c[0].witnessed=false;assert(nearestResponder(c)==Responder::None);
    c={{{true,true,4},{true,true,4},{true,true,4}}};
    assert(nearestResponder(c)==Responder::Street);
    assert(patrolBeaconAllowed(true,true,false,false));
    assert(!patrolBeaconAllowed(false,true,false,false));
    assert(!patrolBeaconAllowed(false,true,false,true));
    assert(patrolBeaconAllowed(false,false,true,true));
    assert(!patrolBeaconAllowed(false,false,true,false));
    BeaconTiming b;b.update(.1f,true,true);assert(b.on()&&!b.ready());
    for(int i=0;i<8;i++)b.update(.1f,true,true);
    assert(b.ready());
    for(int i=0;i<50;i++)b.update(.1f,false,false);
    assert(b.on());
    for(int i=0;i<20;i++)b.update(.1f,false,false);
    assert(!b.on()&&!b.ready());
    assert(seatDoorSide(0)==-1 && seatDoorSide(1)==1);
    assert(seatDoorSide(2)==-1 && seatDoorSide(3)==1);
    assert(seatPosition(2).back>seatPosition(0).back);
    auto door=driverDoorOffset(0);
    assert(std::abs(door.x+1.72f)<.001f && std::abs(door.z-.22f)<.001f);
    door=driverDoorOffset(1.57079633f);
    assert(std::abs(door.x+.22f)<.001f && std::abs(door.z+1.72f)<.001f);
    assert(fuelBurn(100,1,1,0)>fuelBurn(100,0,0,0));
    assert(fuelBurn(100,1,1,1)>0.55);
    assert(fuelBurn(0,0,0,3600)>17.99);
    DriveRecovery recovery;
    for(int i=0;i<130;i++)recovery.update(0,0,.02f);
    assert(recovery.attempts==1 && recovery.reverse>0);
    recovery.reset();assert(!recovery.anchored && recovery.attempts==0);
    GoalProgressWatch watch;
    bool progressed=false,oscillating=false;
    for(int i=0;i<151;i++)progressed|=watch.tick(i*.02f,0,20,0,.02f)==GoalProgressWatch::Progress;
    assert(progressed);
    for(int i=0;i<151;i++)oscillating|=watch.tick(2.f*std::sin(i*.1f),0,20,0,.02f)==GoalProgressWatch::Stalled;
    assert(oscillating);
    watch.reset();assert(!watch.active);
    CityLife city;
    assert(city.people[1].seat==2 && city.people[3].seat==1);
    assert(cityLength(city.seatDoor(0,0)-city.seatDoor(0,2))>.7f);
    assert(cityLength(city.seatDoor(0,0)-city.seatDoor(0,1))>3.f);
    auto clear=[](CityPoint,int,bool,float){return true;};
    bool boarded=false;
    for(int i=0;i<1000&&!boarded;i++)boarded=city.companionDoorStep(0,true,.02f,clear);
    assert(boarded && cityLength(city.people[1].pos-city.seatDoor(0,2))<.001f);
    city.cars[0].companionActive=false;
    bool exited=false;
    for(int i=0;i<1000&&!exited;i++)exited=city.companionDoorStep(0,false,.02f,clear);
    assert(exited && cityLength(city.people[1].pos-city.seatDoor(0,0))<.001f);
    auto &car=city.cars[0];car.mode=CityLife::Drive;car.s=city.road.nearest(car.pos);
    car.speed=6;car.yielding=true;car.offender=false;
    for(int i=0;i<200 && car.mode!=CityLife::NpcHeld;i++)
        city.step(.02f,clear,[](CityPoint,float){return INFINITY;},[](CityPoint){return false;});
    assert(car.mode==CityLife::NpcHeld && car.speed==0);
    car.yielding=false;car.mode=CityLife::Drive;
    auto stopped=car.pos;
    for(int i=0;i<30;i++)city.step(.02f,clear,[](CityPoint,float){return INFINITY;},[](CityPoint){return false;});
    assert(cityLength(car.pos-stopped)>.05f);
    std::puts("Dispatch, beacon timing, seat doors and NPC yielding passed.");
}
