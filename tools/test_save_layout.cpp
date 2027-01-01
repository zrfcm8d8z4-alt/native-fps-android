#include "../app/src/main/cpp/save_layout.hpp"
#include <cassert>
#include <limits>
#include <array>
int main(){
    using namespace district::save;
    std::array<float,count> data{};
    for(int i=0;i<spawnSlots;i++){
        int b=spawn(i);
        assert(b>=spawnData && b+spawnStride<=vehicleExtra);
        data[b+7]=float(i+1);
        assert(validPose(-69.f,69.f,6.28f)&&validFuel(45));
    }
    for(int i=0;i<vehicleSlots;i++){
        int b=extra(i);
        assert(b>=vehicleExtra && b+extraStride<=spawnEquipment);
        data[b+2]=.5f;
    }
    assert(version==11 && trafficData==298 && count==328);
    for(int i=0;i<trafficSlots;i++){
        int b=traffic(i);
        assert(b>=trafficData && b+trafficStride<=count);
        data[b+9]=float(i);
    }
    assert(!validPose(71,0,0)&&!validPose(0,0,101));
    assert(!validPose(0,std::numeric_limits<float>::quiet_NaN(),0));
    assert(!validFuel(-1)&&!validFuel(46)&&!validFuel(std::numeric_limits<float>::infinity()));
}
