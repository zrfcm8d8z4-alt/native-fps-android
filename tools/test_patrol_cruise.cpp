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
}
