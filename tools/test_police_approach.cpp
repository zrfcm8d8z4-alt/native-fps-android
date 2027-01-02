#include "../app/src/main/cpp/police_approach.hpp"
#include "../app/src/main/cpp/station_social.hpp"
#include <cassert>
#include <cmath>

int main(){
    using namespace district;
    auto stop=choosePatrolStop({-20,0},0,{0,0},0,
        [](float x,float z,float a){
            auto d=driverDoorOffset(a);
            return x<0 && z>0 && std::hypot(x+d.x,z+d.z)>2;
        });
    assert(stop.valid && stop.x<0 && stop.z>0);
    assert(!choosePatrolStop({0,0},0,{0,0},0,[](float,float,float){return false;}).valid);
    PatrolStopPlan plan;
    assert(plan.needsPlan(.1f,{0,0}));
    plan.set(stop,{0,0});
    assert(!plan.needsPlan(.1f,{0,0}));
    assert(plan.needsPlan(1.f,{5,0}));
    plan.set(stop,{0,0});
    for(int i=0;i<30;i++)plan.observe(.1f,{20,20},true);
    assert(plan.needsPlan(1.f,{0,0}));
    plan.set(stop,{0,0});
    for(int i=0;i<41;i++)plan.observe(.1f,{20.f+std::sin(i*.4f),20},true);
    assert(plan.needsPlan(1.f,{0,0})); // Movement in circles is not progress.
    plan.set(stop,{0,0});plan.observe(5,{20,20},false);
    assert(!plan.needsPlan(1,{0,0})); // Waiting for traffic is not a stall.
    assert(!returnToPatrol(2,40,2,40,true,10));
    assert(returnToPatrol(4,40,2,40,false,0));
    assert(returnToPatrol(4,15,2,15,true,6));
    assert(!returnToPatrol(4,15,30,40,true,6));
    auto door=accessibleDriverPoint(0,0,0,0,0,[](float x,float){return x<-2.f;});
    assert(door.x<-2.f && std::hypot(door.x+1.72f,door.z-.22f)<.8f);
    ApproachHold hold;
    assert(!hold.stop(.7f,.55f));assert(hold.stop(.54f,.55f));
    assert(hold.stop(1.2f,.55f));assert(!hold.stop(1.31f,.55f));
    auto detour=chooseWalkDetour({0,0},{0,-10},0,0,[](float x,float){return x>0;});
    assert(detour.side==1 && detour.point.x>0);
    assert(chooseWalkDetour({0,0},{0,-10},0,0,[](float,float){return false;}).side==0);
    ResponseRecovery moving;
    for(int i=0;i<1000;i++){
        float t=i*.1f;
        assert(!moving.tickMoving(.1f,20,t,0,t+20,0));
    }
    ResponseRecovery stuck;bool detected=false;
    for(int i=0;i<400;i++)detected|=stuck.tickMoving(.1f,20,0,0,i*.1f+20,0);
    assert(detected);
}
