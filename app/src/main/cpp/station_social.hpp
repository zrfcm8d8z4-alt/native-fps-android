#pragma once
#include <algorithm>
#include <cmath>

namespace district {
constexpr float stationOfficerX=-42.9f, stationOfficerZ=54.1f;
enum class CheckStage { Idle, Greeting, Choice, Query, Clear, Wanted, Refused, Return };
// One interaction at a time. A completed check is remembered for a while.
struct StationCheck {
    CheckStage stage=CheckStage::Idle;
    float timer=0, cooldown=0;
    int event=0;
    void change(CheckStage next){stage=next;timer=0;++event;}
    void tick(float dt,float distance,bool eligible,bool wanted){
        cooldown=std::max(0.f,cooldown-dt);timer+=dt;
        if(stage==CheckStage::Idle){
            if(eligible && cooldown<=0 && distance<4.2f)change(CheckStage::Greeting);
        }else if(stage==CheckStage::Greeting && timer>1.f)change(CheckStage::Choice);
        else if(stage==CheckStage::Choice && (!eligible || distance>7.f || timer>35.f))finish();
        else if(stage==CheckStage::Query && timer>2.2f)change(wanted?CheckStage::Wanted:CheckStage::Clear);
        else if((stage==CheckStage::Clear||stage==CheckStage::Wanted||stage==CheckStage::Refused)&&timer>3.f)finish();
    }
    void finish(){cooldown=60.f;change(CheckStage::Idle);}
    bool answer(int answer){
        if(stage!=CheckStage::Choice)return false;
        if(answer==0)change(CheckStage::Query);
        else if(answer==1){timer=0;++event;}
        else if(answer==2)change(CheckStage::Refused);
        else finish();
        return true;
    }
};
enum class DriverEvent { None, Wait, Irritated, Yield, CloseCall, Detour };
// Per-driver state prevents honking cascades and repetitive speech.
struct DriverReaction {
    float patience=0,hornCooldown=5,voiceCooldown=0,signalMemory=0,signalWait=0;
    unsigned sequence=0;
    void hear(float distance){
        if(distance<18.f && signalMemory<=0){signalMemory=2.5f;signalWait=.35f+.035f*std::max(0.f,distance);}
    }
    struct Result {DriverEvent event=DriverEvent::None;bool horn=false,seekPass=false;};
    Result tick(float dt,bool stopped,bool red,bool danger,bool passAvailable,float temperament){
        hornCooldown=std::max(0.f,hornCooldown-dt);voiceCooldown=std::max(0.f,voiceCooldown-dt);
        signalMemory=std::max(0.f,signalMemory-dt);signalWait=std::max(0.f,signalWait-dt);
        patience=stopped&&!red?std::min(40.f,patience+dt):std::max(0.f,patience-dt*2);
        Result r;
        if(signalMemory>0 && signalWait<=0){
            signalMemory=0;
            r.event=danger?DriverEvent::CloseCall:red?DriverEvent::Wait:
                temperament>.65f?DriverEvent::Irritated:DriverEvent::Yield;
        }else if(danger)r.event=DriverEvent::CloseCall;
        else if(patience>4.f+8.f*(1.f-temperament)){
            r.event=passAvailable?DriverEvent::Detour:DriverEvent::Irritated;
        }
        r.seekPass=r.event==DriverEvent::Detour && passAvailable;
        if((r.event==DriverEvent::CloseCall || (r.event==DriverEvent::Irritated&&!red)) && hornCooldown<=0){
            r.horn=true;hornCooldown=12.f+4.f*(1.f-temperament);
        }
        if(r.event!=DriverEvent::None){
            if(voiceCooldown>0)r.event=DriverEvent::None;
            else {voiceCooldown=14.f+6.f*(1.f-temperament);++sequence;}
        }
        return r;
    }
};
// Track actual progress towards the incident over a bounded interval.
struct SupportWatch {
    float elapsed=0,anchor=0;bool requested=false;
    bool tick(float dt,float distance,bool active){
        if(!active||!std::isfinite(distance)){reset();return false;}
        if(elapsed==0)anchor=distance;
        elapsed+=dt;
        if(elapsed<12.f)return false;
        bool stuck=anchor-distance<3.f && distance>8.f && !requested;
        anchor=distance;elapsed=0;
        if(stuck)requested=true;
        return stuck;
    }
    void reset(){elapsed=anchor=0;requested=false;}
};

// Estimate arrival time in seconds. A nearby officer on foot can arrive
// before a distant vehicle; a vehicle remains useful across the district.
inline float responseArrival(float targetDistance,float footSpeed,bool hasCar,
                             bool onFoot,float distanceToCar){
    float walk=std::max(0.f,targetDistance)/std::max(1.f,footSpeed);
    if(!hasCar)return walk;
    float returnToCar=onFoot?std::max(0.f,distanceToCar)/2.8f+1.5f:0.f;
    float drive=returnToCar+2.5f+std::max(0.f,targetDistance)/5.2f;
    return std::min(walk,drive);
}

// Compare the foot approach with the directed road route and its final
// walking leg. A missing road route must never make a responder look closer.
inline float responseRouteArrival(float direct,float footSpeed,bool hasCar,bool onFoot,
                                  float toCar,float roadMetres,float roadAccess,float fromRoad){
    if(!std::isfinite(direct) || direct<0 || !std::isfinite(footSpeed) || footSpeed<=0)
        return INFINITY;
    float walk=direct/footSpeed+(hasCar&&!onFoot?1.5f:0.f);
    if(!hasCar || !std::isfinite(toCar) || !std::isfinite(roadMetres) ||
       !std::isfinite(roadAccess) || !std::isfinite(fromRoad) ||
       toCar<0 || roadMetres<0 || roadAccess<0 || fromRoad<0)return walk;
    float drive=(onFoot?toCar/2.8f+1.5f:0.f)+2.5f+
        (roadMetres+roadAccess)/5.2f+fromRoad/footSpeed;
    return std::min(walk,drive);
}

// Measure progress over time, including detours. A slow approach is not a stall.
struct ResponseRecovery {
    float elapsed=0, best=0, checkpoint=0, stalled=0, retry=0, unavailable=0;
    float sinceTransfer=0;
    unsigned attempted=0;
    bool initialized=false;
    float motionTime=0,officerX=0,officerZ=0,targetX=0,targetZ=0;
    bool motionSample=false;
    // A moving target can keep the distance above an old minimum even while
    // the officer is making progress. Rebase only after actual displacement.
    bool tickMoving(float dt,float distance,float ox,float oz,float tx,float tz){
        if(!std::isfinite(ox)||!std::isfinite(oz)||!std::isfinite(tx)||!std::isfinite(tz))
            return tick(dt,distance,true);
        if(!motionSample){officerX=ox;officerZ=oz;targetX=tx;targetZ=tz;motionSample=true;}
        motionTime+=std::max(0.f,dt);
        if(motionTime>=5.f){
            if(std::hypot(tx-targetX,tz-targetZ)>=2.f && std::hypot(ox-officerX,oz-officerZ)>=1.5f){
                initialized=true;best=checkpoint=distance;elapsed=stalled=0;
            }
            officerX=ox;officerZ=oz;targetX=tx;targetZ=tz;motionTime=0;
        }
        return tick(dt,distance,true);
    }
    bool tick(float dt,float distance,bool active){
        if(!active || !std::isfinite(distance)){reset();return false;}
        dt=std::max(0.f,dt);sinceTransfer+=dt;
        if(!initialized){initialized=true;best=checkpoint=distance;}
        best=std::min(best,distance);elapsed+=dt;retry=std::max(0.f,retry-dt);
        if(checkpoint-best>=3.f){checkpoint=best;stalled=elapsed=0;unavailable=0;attempted=0;}
        if(elapsed>=15.f){stalled+=elapsed;elapsed=0;}
        return stalled>=15.f && retry<=0;
    }
    void requested(bool sent,float dt){
        retry=sent?15.f:6.f;
        if(sent){stalled=elapsed=unavailable=0;initialized=false;}
        else unavailable+=std::max(0.f,dt);
    }
    void transferred(int from){
        if(from>=0&&from<4)attempted|=1u<<from;
        elapsed=stalled=unavailable=sinceTransfer=0;retry=15.f;initialized=false;
    }
    unsigned exclusions(){
        if(sinceTransfer>=60.f){attempted=0;sinceTransfer=0;}
        return attempted;
    }
    bool lastResort(bool anyoneCapable) const {return !anyoneCapable && unavailable>=180.f;}
    void reset(){*this=ResponseRecovery{};}
};
}
namespace district {
// Distances are measured to the outside of each door in vehicle-local space.
inline int nearestDoor(float x,float z,float cx,float cz,float yaw,float range=1.35f){
    float c=std::cos(yaw),s=std::sin(yaw),dx=x-cx,dz=z-cz;
    float side=dx*c+dz*s,back=-dx*s+dz*c;
    int best=-1;
    for(int seat=0;seat<4;seat++){
        float doorSide=(seat==0||seat==2)?-1.55f:1.55f;
        float doorBack=seat>=2?.98f:.22f;
        float d=std::hypot(side-doorSide,back-doorBack);
        if(d<range){range=d;best=seat;}
    }
    return best;
}
}
