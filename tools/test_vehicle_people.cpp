#include "../app/src/main/cpp/vehicle_people.hpp"
#include "../app/src/main/cpp/patrol_dispatch.hpp"
#include "../app/src/main/cpp/vehicle_surface.hpp"
#include <cassert>
#include <cmath>

int main() {
    using namespace district;
    DoorTransfer exit;
    exit.start(false);
    assert(exit.door()==0 && exit.outside()==0);
    assert(!exit.tick(.32f));
    assert(std::abs(exit.door()-1)<.001f && exit.outside()==0);
    assert(!exit.tick(.75f));
    assert(std::abs(exit.outside()-1)<.001f && exit.onFoot());
    assert(exit.tick(.33f) && exit.door()==0);
    DoorTransfer enter;
    enter.start(true);
    assert(enter.outside()==1);
    enter.tick(1.07f);
    assert(enter.outside()<.001f && enter.door()>.99f);
    enter.tick(.33f);
    assert(!enter.active);
    ApproachHold hold;
    assert(!hold.stop(1.f));
    assert(hold.stop(.8f));
    assert(hold.stop(1.2f));
    assert(!hold.stop(1.4f));
    assert(seatDoorIndex(-1)==0 && seatDoorIndex(8)==3);
    assert(seatDoorSide(0)==seatDoorSide(2));
    assert(seatDoorSide(1)==seatDoorSide(3));
    assert(seatDoorSide(0)!=seatDoorSide(1));
}
