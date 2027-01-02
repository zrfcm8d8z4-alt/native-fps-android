#include "../app/src/main/cpp/vehicle_people.hpp"
#include "../app/src/main/cpp/patrol_dispatch.hpp"
#include "../app/src/main/cpp/vehicle_surface.hpp"
#include <cassert>
#include <cmath>

int main() {
    using namespace district;
    using Access=TrafficBoarding;
    assert(!driverExitClear(true,2.f));
    assert(!driverExitClear(false,.4f));
    assert(driverExitClear(false,1.f));
    assert(!driverExitClear(false,std::nanf("")));
    assert(trafficBoarding(0,true,false,0)==Access::Take);
    assert(trafficBoarding(1.2f,true,false,1)==Access::Ride);
    assert(trafficBoarding(1.21f,true,false,0)==Access::Blocked);
    assert(trafficBoarding(-3,true,false,2)==Access::Blocked);
    assert(trafficBoarding(0,false,true,0)==Access::Take);
    assert(trafficBoarding(0,true,false,4)==Access::Blocked);
    assert(trafficBoarding(std::nanf(""),true,false,0)==Access::Blocked);
    DoorTransfer exit;
    exit.start(false);
    assert(exit.door()==0 && exit.outside()==0);
    assert(!exit.tick(.32f));
    assert(std::abs(exit.door()-1)<.001f && exit.outside()==0);
    assert(!exit.tick(.75f));
    assert(std::abs(exit.outside()-1)<.001f && exit.onFoot());
    assert(exit.tick(.33f) && exit.door()==0);
    assert(!exit.active && exit.onFoot()); // The officer must remain outside after tick completes.
    exit.cancel();
    assert(!exit.onFoot());
    DoorTransfer enter;
    enter.start(true);
    assert(enter.outside()==1);
    enter.tick(1.07f);
    assert(enter.outside()<.001f && enter.door()>.99f);
    enter.tick(.33f);
    assert(!enter.active && !enter.onFoot());
    for(float dt : {.016f,.033f,.05f,2.f}){
        DoorTransfer t;t.start(false);
        while(t.active)t.tick(dt);
        assert(t.onFoot());
        t.start(true);while(t.active)t.tick(dt);
        assert(!t.onFoot());
    }
    ApproachHold hold;
    assert(!hold.stop(1.f));
    assert(hold.stop(.8f));
    assert(hold.stop(1.2f));
    assert(!hold.stop(1.4f));
    auto p=conversationPoint(4,0,0,0);
    assert(std::abs(p.x-1.05f)<.001f && p.z==0);
    assert(conversationRange(1.4f) && !conversationRange(1.6f));
    assert(vehicleConversationReady(1.3f,0) && vehicleConversationReady(1.f,.4f));
    assert(!vehicleConversationReady(1.f,2.f) && !vehicleConversationReady(2.f,0));
    assert(seatDoorIndex(-1)==0 && seatDoorIndex(8)==3);
    assert(seatDoorSide(0)==seatDoorSide(2));
    assert(seatDoorSide(1)==seatDoorSide(3));
    assert(seatDoorSide(0)!=seatDoorSide(1));
}
