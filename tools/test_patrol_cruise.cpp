#include "../app/src/main/cpp/patrol_cruise.hpp"
#include <cassert>
#include <cmath>
using namespace district;
int main(){
    CityLife city;
    auto clear=[](CityPoint,float,float){return true;};
    auto noSignal=[](CityPoint,float){return INFINITY;};
    auto available=[](int){return true;};
    auto join=[](CityPoint,CityPoint&,float&,float&){assert(false);};
    PatrolCruise a,b;
    float s=city.road.nearest({2.35f,30.f});
    CityPoint x=city.road.at(s),y=x;
    float ax=cityYaw(city.road.tangent(s)),ay=ax,vx=0,vy=0;
    stepPatrolCruise(a,city,.05f,x,ax,vx,clear,noSignal,available,join);
    stepPatrolCruise(b,city,.05f,y,ay,vy,clear,noSignal,available,join);
    assert(a.phase==PatrolCruise::Cruise && b.phase==a.phase);
    bool parked=false,departed=false;
    for(int i=0;i<5000;i++){
        stepPatrolCruise(a,city,.05f,x,ax,vx,clear,noSignal,available,join);
        stepPatrolCruise(b,city,.05f,y,ay,vy,clear,noSignal,available,join);
        assert(a.phase==b.phase && cityLength(x-y)<.001f);
        if(a.phase==PatrolCruise::Rest){parked=true;assert(vx==0);}
        if(a.phase==PatrolCruise::ReturnOfficer){
            a.phase=PatrolCruise::AwaitSeat;b.phase=PatrolCruise::AwaitSeat;
            a.seated();b.seated();
        }
        if(parked && a.phase==PatrolCruise::Cruise){departed=true;break;}
    }
    assert(parked && departed);
    PatrolCruise stopped;CityPoint z=city.road.at(s);
    float az=cityYaw(city.road.tangent(s)),vz=0;
    stepPatrolCruise(stopped,city,.05f,z,az,vz,clear,noSignal,available,join);
    auto red=[](CityPoint,float){return 0.f;};
    auto before=z;
    for(int i=0;i<40;i++)stepPatrolCruise(stopped,city,.05f,z,az,vz,clear,red,available,join);
    assert(cityLength(z-before)<.001f && stopped.reason==8);
    RoadAvoidance avoid;
    auto path=[&](float d){return city.road.at(s+d);};
    auto obstacle=[&](CityPoint p,float,float){return cityLength(p-path(0))<10.f;};
    assert(avoid.safeSpeed(path,obstacle,0,5.f,.05f)>0);
    auto steeringClear=[](CityPoint,float){return true;};
    PatrolSteering steerA,steerB;
    CityPoint pa{0,0},pb=pa,goal{0,-30};
    float ha=0,hb=0;
    auto recovery=[](CityPoint p,float,CityPoint,int){return p+CityPoint{4,0};};
    for(int i=0;i<100;i++){
        float va=steerA.step(pa,ha,goal,5.f,.05f,steeringClear,recovery);
        float vb=steerB.step(pb,hb,goal,5.f,.05f,steeringClear,recovery);
        assert(std::abs(va-vb)<.001f && cityLength(pa-pb)<.001f);
    }
    assert(pa.z< -20.f);
    auto blocked=[](CityPoint,float){return false;};
    auto old=pa;
    for(int i=0;i<100;i++)assert(steerA.step(pa,ha,goal,5.f,.05f,blocked,recovery)==0);
    assert(cityLength(pa-old)<.001f && steerA.attempts>0);
    city.externalPatrol=true;city.managedPatrolSlots[0]=1;
    assert(!city.freeSlot(1,-1));

    // An entry blocked before the first movement must release the slot.
    PatrolCruise entry;
    entry.phase=PatrolCruise::Enter;entry.slot=2;entry.progress=0;
    float start=city.road.wrap(city.slotRoad(2)-8.f);
    CityPoint ep=city.road.at(start);float ea=cityYaw(city.road.tangent(start)),ev=0;
    auto closed=[](CityPoint,float,float){return false;};
    for(int i=0;i<60;i++)stepPatrolCruise(entry,city,.05f,ep,ea,ev,closed,noSignal,available,join);
    assert(entry.phase==PatrolCruise::Cruise && entry.slot==-1);
    assert(cityLength(ep-city.road.at(start))<.001f);

    // A long obstruction permits a checked reverse on a straight road.
    PatrolCruise stuck;stuck.phase=PatrolCruise::Cruise;
    stuck.s=city.road.nearest({2.35f,30.f});
    CityPoint bp=city.road.at(stuck.s),initial=bp;
    float ba=cityYaw(city.road.tangent(stuck.s)),bv=0;
    auto barrier=[&](CityPoint p,float,float){return p.z>=initial.z-.25f;};
    bool backed=false;float farthest=0;
    for(int i=0;i<400;i++){
        stepPatrolCruise(stuck,city,.05f,bp,ba,bv,barrier,noSignal,available,join);
        backed|=stuck.phase==PatrolCruise::Backtrack;
        farthest=std::max(farthest,bp.z-initial.z);
        assert(bp.z>=initial.z-.25f);
    }
    assert(backed && farthest>3.f);

    // A blocked parking path is rejected even if the destination is empty.
    int slotToCheck=0;
    auto middle=city.spur(slotToCheck,city.road.wrap(city.slotRoad(slotToCheck)-8.f),.5f,false);
    auto midBlock=[&](CityPoint p,int,bool,float){return cityLength(p-middle)>.35f;};
    assert(!city.parkingClear(slotToCheck,-1,midBlock));
}
