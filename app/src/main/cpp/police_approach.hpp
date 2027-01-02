#pragma once
#include "patrol_dispatch.hpp"
#include "vehicle_people.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace district {
struct ApproachPoint {float x=0,z=0;};
struct PatrolStop {float x=0,z=0,yaw=0;bool valid=false;};

// Select a stationary vehicle pose with a clear driver's exit. Candidates are
// tested against the caller's real collision geometry before being accepted.
template<class Clear> PatrolStop choosePatrolStop(ApproachPoint car, float yaw,
        ApproachPoint target, float targetYaw, Clear clear, PatrolStop avoid={}){
    PatrolStop best;float score=std::numeric_limits<float>::infinity();
    for(float radius:{5.5f,7.5f,9.5f,12.f})for(int i=0;i<8;i++)for(int dir=0;dir<4;dir++){
        float angle=i*0.7853981634f;
        float x=target.x+radius*std::cos(angle),z=target.z+radius*std::sin(angle);
        float a=targetYaw+dir*1.5707963268f;
        if(!clear(x,z,a))continue;
        auto door=driverDoorOffset(a);
        float cost=std::hypot(x-car.x,z-car.z)+.45f*std::hypot(x+door.x-target.x,z+door.z-target.z)
            +1.5f*std::abs(std::remainder(a-yaw,6.2831853072f));
        if(avoid.valid && std::hypot(x-avoid.x,z-avoid.z)<2.f)cost+=25.f;
        if(cost<score){score=cost;best={x,z,a,true};}
    }
    return best;
}
struct PatrolStopPlan {
    PatrolStop stop;ApproachPoint anchor;float retry=0,blocked=0;
    ApproachPoint checkpoint;bool measuring=false;float settled=0,window=0,windowDistance=0;
    void reset(){*this=PatrolStopPlan{};}
    bool needsPlan(float dt,ApproachPoint target){
        retry=std::max(0.f,retry-dt);
        return retry<=0 && (!stop.valid || blocked>=2.f ||
            std::hypot(target.x-anchor.x,target.z-anchor.z)>4.f);
    }
    void set(PatrolStop next,ApproachPoint target){
        stop=next;anchor=target;retry=1.f;blocked=0;measuring=false;settled=window=0;
    }
    void wait(float dt){blocked+=std::max(0.f,dt);}
    void observe(float dt,ApproachPoint position,bool movingExpected){
        if(!movingExpected){blocked=0;measuring=false;window=0;return;}
        float distance=std::hypot(position.x-stop.x,position.z-stop.z);
        if(!measuring){checkpoint=position;windowDistance=distance;measuring=true;}
        if(std::hypot(position.x-checkpoint.x,position.z-checkpoint.z)>=.5f){
            checkpoint=position;blocked=0;
        }else wait(dt);
        window+=std::max(0.f,dt);
        if(window>=4.f){
            if(windowDistance-distance<1.f)blocked=std::max(blocked,2.f);
            window=0;windowDistance=distance;
        }
    }
};
struct WalkDetour {ApproachPoint point;int side=0;};
template<class Clear> WalkDetour chooseWalkDetour(ApproachPoint from,ApproachPoint goal,
                                                  int lastSide,int repeats,Clear clear){
    WalkDetour best;float score=std::numeric_limits<float>::infinity();
    float heading=std::atan2(goal.x-from.x,-(goal.z-from.z));
    for(float angle:{.785398f,-.785398f,1.570796f,-1.570796f})for(float length:{1.2f,.75f}){
        float a=heading+angle;
        ApproachPoint p{from.x+std::sin(a)*length,from.z-std::cos(a)*length};
        if(!clear(p.x,p.z))continue;
        int side=angle>0?1:-1;
        float cost=std::hypot(p.x-goal.x,p.z-goal.z)-length*.35f+
            ((side==lastSide && repeats>=2)?1.5f:0.f);
        if(cost<score){score=cost;best={p,side};}
    }
    return best;
}
inline bool returnToPatrol(float elapsed,float targetDistance,float carDistance,
                           float targetToCar,bool targetInCar,float targetSpeed){
    if(elapsed<3.f || !std::isfinite(targetDistance) || !std::isfinite(carDistance) ||
       !std::isfinite(targetToCar))return false;
    bool separated=targetDistance>30.f || (targetInCar && std::abs(targetSpeed)>4.f && targetDistance>12.f);
    return separated && (carDistance<12.f || targetToCar+6.f<targetDistance);
}
// Prefer the normal driver's window. Nearby points on the same side allow a
// conversation when a wall blocks the exact door position.
template<class Clear> ConversationPoint accessibleDriverPoint(float ox,float oz,float x,float z,float yaw,Clear clear){
    auto door=driverDoorOffset(yaw);ConversationPoint base{x+door.x,z+door.z};
    if(clear(base.x,base.z))return base;
    ConversationPoint best=base;float score=std::numeric_limits<float>::infinity();
    for(float outward:{.25f,.5f})for(float along:{0.f,-.55f,.55f}){
        float px=base.x-outward*std::cos(yaw)+along*std::sin(yaw);
        float pz=base.z-outward*std::sin(yaw)-along*std::cos(yaw);
        if(!clear(px,pz))continue;
        float d=std::hypot(px-ox,pz-oz)+std::hypot(px-base.x,pz-base.z);
        if(d<score){score=d;best={px,pz};}
    }
    return best;
}
}
