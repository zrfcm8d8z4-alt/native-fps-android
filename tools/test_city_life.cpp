#include "../app/src/main/cpp/city_life.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>
using namespace district;
int main(){
    CityLife city;
    assert(city.road.total()>280);
    for(float s=0;s<city.road.total();s+=.5f){
        auto p=city.road.at(s), q=city.road.at(s+city.road.total());
        assert(cityLength(p-q)<.001f);
        assert(std::isfinite(cityYaw(city.road.tangent(s))));
    }
    assert(city.overlap(city.cars[0].pos,true,0,-2));
    assert(!city.overlap(city.cars[0].pos,true,0,0));
    int drive=0,shop=0,escort=0,station=0,patrol=0;
    for(int tick=0;tick<60000;tick++){
        city.step(.02f,[&](CityPoint p,int id,bool car,float yaw){return !city.overlap(p,car,yaw,id);},
            [](CityPoint,float){return INFINITY;},[](CityPoint){return true;});
        for(auto &c:city.cars){assert(std::isfinite(c.pos.x)&&std::isfinite(c.pos.z));
            drive+=c.mode==CityLife::Drive;shop+=c.mode==CityLife::Shop;}
        escort+=city.policeMode==CityLife::EscortBack;
        station+=city.policeMode==CityLife::Station;patrol+=city.policeMode==CityLife::Patrol;
    }
    std::printf("drive=%d shop=%d escort=%d station=%d patrol=%d\n",drive,shop,escort,station,patrol);
    assert(drive>100&&shop>100&&patrol>0); // Stops are dispatched by the game controller.
    // A damaged car is recovered to the workshop and its owner can return.
    CityLife recovery;
    for(auto &c:recovery.cars)c.mode=CityLife::Processing;
    recovery.cars[0].damaged=true;
    bool dispatched=false,loaded=false,hauled=false,unloaded=false,returned=false;
    for(int tick=0;tick<60000;tick++){
        recovery.step(.02f,[](CityPoint,int,bool,float){return true;},
            [](CityPoint,float){return INFINITY;},[](CityPoint){return false;});
        dispatched|=recovery.towMode==CityLife::TowApproach;
        loaded|=recovery.towMode==CityLife::TowLoad;
        hauled|=recovery.towMode==CityLife::TowHaul;
        unloaded|=recovery.towMode==CityLife::TowUnload;
        returned|=recovery.cars[0].slot==6;
        if(returned)break;
    }
    assert(dispatched&&loaded&&hauled&&unloaded&&returned);

    // A parked obstacle is passed without overlap and the lane is recovered.
    RoadAvoidance avoid;
    auto straight=[](float d){return CityPoint{2.35f,40-d};};
    auto clear=[](CityPoint p,float){
        return std::abs(p.z-10)>5.1f || std::abs(p.x-2.35f)>2.25f;
    };
    CityPoint pos=straight(0);float yaw=0,dist=0;
    for(int tick=0;tick<600;tick++){
        dist+=avoid.advance(straight,clear,dist,.12f,.02f,pos,yaw);
        assert(clear(pos,yaw));
    }
    assert(dist>60 && std::abs(avoid.offset)<.02f);
    assert(!passingAllowed({2.35f,-14},{0,-1}));
    assert(passingAllowed({2.35f,25},{0,-1}));
    // A red light or blocked lane cannot move a stopped vehicle sideways.
    RoadAvoidance stopped;CityPoint still={0,0};float heading=0;
    for(int i=0;i<200;i++)assert(stopped.advance(straight,clear,0,0,.02f,still,heading)==0);
    assert(cityLength(still)<.001f&&stopped.offset==0);
    CityLife ownership;
    assert(ownership.canTake(0));
    auto original=ownership.cars[0].pos;
    ownership.take(0);assert(ownership.cars[0].taken);
    ownership.cars[0].pos={12,12};
    for(int tick=0;tick<2000;tick++)ownership.step(.02f,
        [](CityPoint,int,bool,float){return true;},[](CityPoint,float){return INFINITY;},
        [](CityPoint){return false;});
    assert(cityLength(ownership.cars[0].pos-CityPoint{12,12})<.001f);
    assert(cityLength(original-CityPoint{12,12})>1);

    // Parked cars retain their angled pose and the same door geometry.
    CityLife angled;
    for(int slot=0;slot<6;slot++){
        auto p=angled.slotPos(slot);
        auto end=angled.spur(slot,angled.slotRoad(slot),1.f,false);
        assert(cityLength(p-end)<.001f);
        assert(std::abs(cityLength(angled.door(slot)-p)-1.8f)<.001f);
        assert(std::abs(std::sin(angled.slotYaw(slot)))>.03f);
    }
    auto before=angled.policePos;
    angled.patrolTrunkOpen=true;
    for(int i=0;i<100;i++)angled.stepPolice(.02f,
        [](CityPoint,int,bool,float){return true;},[](CityPoint,float){return INFINITY;});
    assert(cityLength(angled.policePos-before)<.001f);
    angled.patrolTrunkOpen=false;
    for(int i=0;i<100;i++)angled.stepPolice(.02f,
        [](CityPoint,int,bool,float){return true;},[](CityPoint,float){return INFINITY;});
    assert(cityLength(angled.policePos-before)>1.f);
    // A patrol that has stopped must not be projected forward by other cars.
    angled.policeMode=CityLife::Station;angled.policeSpeed=6;
    angled.stepPolice(.02f,[](CityPoint,int,bool,float){return true;},
        [](CityPoint,float){return INFINITY;});
    assert(angled.policeSpeed==0);

    // Patrol parks outside the traffic lane, waits, and reverses the same
    // path back onto the road before resuming.
    CityLife park;
    for(auto &c:park.cars)c.mode=CityLife::Processing;
    bool entered=false,waited=false,backed=false,resumed=false;
    for(int tick=0;tick<15000;tick++){
        int previous=park.patrolRestState;
        CityPoint old=park.policePos;
        park.stepPolice(.02f,[](CityPoint,int,bool,float){return true;},[](CityPoint,float){return INFINITY;});
        entered|=park.patrolRestState==2;
        waited|=park.patrolRestState==3;
        backed|=park.patrolRestState==4;
        if(previous==4 && park.patrolRestState==0){
            assert(cityLength(park.policePos-old)<.2f);
            resumed=true;break;
        }
    }
    assert(entered&&waited&&backed&&resumed);
    // A call during the wait releases the parking slot without teleporting.
    CityLife interrupted;
    for(auto &c:interrupted.cars)c.mode=CityLife::Processing;
    for(int tick=0;tick<15000 && interrupted.patrolRestState!=3;tick++)
        interrupted.stepPolice(.02f,[](CityPoint,int,bool,float){return true;},[](CityPoint,float){return INFINITY;});
    assert(interrupted.patrolRestState==3);
    int slot=interrupted.patrolRestSlot;
    assert(!interrupted.freeSlot(slot,-1));
    interrupted.policeMode=CityLife::Approach;
    for(int tick=0;tick<1000 && interrupted.patrolRestState!=0;tick++){
        CityPoint old=interrupted.policePos;
        interrupted.stepPolice(.02f,[](CityPoint,int,bool,float){return true;},[](CityPoint,float){return INFINITY;});
        assert(cityLength(interrupted.policePos-old)<.2f);
    }
    assert(interrupted.patrolRestState==0);
    // Returning after a chase must not teleport the patrol to the route.
    CityLife rejoin;
    rejoin.policeMode=CityLife::ReturnPatrol;
    rejoin.policePos={20,20};
    rejoin.policeS=rejoin.road.nearest(rejoin.policePos);
    bool reached=false;
    for(int tick=0;tick<1500;tick++){
        auto old=rejoin.policePos;
        rejoin.stepPolice(.02f,[](CityPoint,int,bool,float){return true;},[](CityPoint,float){return INFINITY;});
        assert(cityLength(rejoin.policePos-old)<.15f);
        if(cityLength(rejoin.policePos-rejoin.road.at(rejoin.policeS))<.2f){reached=true;break;}
    }
    assert(reached);
    // A car blocking the manoeuvre keeps the patrol in place.
    CityLife blocked;
    blocked.patrolRestState=4;blocked.patrolRestSlot=3;blocked.patrolRestProgress=1;
    blocked.patrolRestRoad=blocked.road.wrap(blocked.slotRoad(3)-8);
    blocked.policePos=blocked.slotPos(3);
    CityPoint stoppedAt=blocked.policePos;
    for(int i=0;i<100;i++)blocked.stepPolice(.02f,
        [](CityPoint,int,bool,float){return false;},[](CityPoint,float){return INFINITY;});
    assert(blocked.patrolRestState==4 && cityLength(blocked.policePos-stoppedAt)<.001f);
    // A blocked exit must wait, then depart when the obstruction clears.
    CityLife departure;
    for(auto &c:departure.cars)c.mode=CityLife::Processing;
    departure.cars[0].mode=CityLife::Board;
    departure.cars[0].timer=1;
    auto clearExit=[](CityPoint,int,bool,float){return true;};
    for(int tick=0;tick<150;tick++)departure.step(.02f,
        [](CityPoint,int,bool,float){return false;},
        [](CityPoint,float){return INFINITY;},[](CityPoint){return false;});
    assert(departure.cars[0].mode==CityLife::Board);
    bool left=false;
    for(int tick=0;tick<500;tick++){
        departure.step(.02f,clearExit,[](CityPoint,float){return INFINITY;},[](CityPoint){return false;});
        left|=departure.cars[0].mode==CityLife::Drive;
    }
    assert(left);

}
