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
    assert(drive>100&&shop>100&&escort>0&&station>0&&patrol>0);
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

}
