#include "../app/src/main/cpp/station_social.hpp"
#include "../app/src/main/cpp/patrol_dispatch.hpp"
#include <cassert>
#include <cmath>
int main(){
    using namespace district;
    assert(nearestDoor(-1.55f,.22f,0,0,0)==0);
    assert(nearestDoor(1.55f,.22f,0,0,0)==1);
    assert(nearestDoor(-1.55f,.98f,0,0,0)==2);
    assert(nearestDoor(1.55f,.98f,0,0,0)==3);
    assert(nearestDoor(0,-3,0,0,0)==-1);
    assert(nearestDoor(-.22f,-1.55f,0,0,1.5707963f)==0);
    StationCheck check;
    check.tick(.1f,3,true,false);assert(check.stage==CheckStage::Greeting);
    check.tick(1.1f,3,true,false);assert(check.stage==CheckStage::Choice);
    assert(check.answer(1));assert(check.answer(0));
    check.tick(2.3f,3,true,false);assert(check.stage==CheckStage::Clear);
    check.tick(3.1f,3,true,false);assert(check.stage==CheckStage::Idle);
    check.tick(.1f,3,true,false);assert(check.stage==CheckStage::Idle);
    StationCheck wanted;wanted.tick(.1f,3,true,true);wanted.tick(1.1f,3,true,true);
    wanted.answer(0);wanted.tick(2.3f,3,true,true);assert(wanted.stage==CheckStage::Wanted);
    SupportWatch watch;assert(!watch.tick(6,30,true));assert(watch.tick(6,30,true));
    assert(!watch.tick(20,30,true));watch.tick(.1f,30,false);assert(!watch.requested);
    float nearPost=responseArrival(12,3.8f,false,true,0);
    float farPost=responseArrival(100,3.8f,false,true,0);
    float distantCar=responseArrival(90,3.8f,true,false,0);
    assert(nearPost<distantCar && distantCar<farPost);
    assert(responseArrival(90,3.8f,true,true,50)>distantCar);
    // A long one-way detour must not beat an available nearby foot unit.
    float shortRoad=responseRouteArrival(90,3.8f,true,false,0,90,0,2);
    float longRoad=responseRouteArrival(90,3.8f,true,false,0,900,0,2);
    assert(shortRoad<90.f/3.8f && longRoad>shortRoad);
    assert(std::abs(longRoad-(90.f/3.8f+1.5f))<.001f);
    assert(responseRouteArrival(90,3.8f,true,true,50,INFINITY,0,0)==90.f/3.8f);
    assert(!std::isfinite(responseRouteArrival(-1,3.8f,true,false,0,1,0,0)));
    ResponseRecovery recovery;
    bool stalled=false;
    for(int i=0;i<160;i++)stalled|=recovery.tick(.1f,20,true);
    assert(stalled);
    recovery.transferred(0);assert(recovery.exclusions()&1u);
    assert(!recovery.lastResort(false));
    for(int i=0;i<31;i++)recovery.requested(false,6);
    assert(recovery.lastResort(false) && !recovery.lastResort(true));
    recovery.reset();assert(recovery.exclusions()==0);
    for(int i=0;i<200;i++)assert(!recovery.tick(.1f,30-i*.03f,true));
    DriverReaction driver;driver.hear(5);
    bool reacted=false;
    for(int i=0;i<20;i++){auto r=driver.tick(.1f,true,false,false,false,.8f);
        reacted|=r.event!=DriverEvent::None;}
    assert(reacted);
    auto responders=nearestResponderFor<4>({{{true,true,9},{false,true,1},{true,true,7},{true,true,3}}});
    assert(responders==Responder::Station);
}
