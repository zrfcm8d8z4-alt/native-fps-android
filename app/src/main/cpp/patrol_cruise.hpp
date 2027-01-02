#pragma once
#include "city_life.hpp"

namespace district {
// Shared low-speed steering and recovery for patrols joining a route or responding.
struct PatrolSteering {
    GoalProgressWatch watch;
    float curve=0,reverse=0,recoveryLeft=0;
    CityPoint recoveryGoal;
    int attempts=0;
    void reset(){*this=PatrolSteering{};}
    static CityPoint advance(CityPoint p,float a,float curvature,float distance,float &heading){
        heading=a+curvature*distance;
        if(std::abs(curvature)<.0001f)
            return p+CityPoint{std::sin(a),-std::cos(a)}*distance;
        return {p.x+(std::cos(a)-std::cos(heading))/curvature,
                p.z-(std::sin(heading)-std::sin(a))/curvature};
    }
    template<class Clear,class Recovery>
    float step(CityPoint &p,float &yaw,CityPoint target,float pace,float dt,Clear clear,Recovery recover){
        if(pace<=0 || dt<=0){reset();return 0;}
        auto progress=watch.tick(p.x,p.z,target.x,target.z,dt);
        if(progress==GoalProgressWatch::Stalled && recoveryLeft<=0){
            attempts=std::min(6,attempts+1);reverse=1.5f;recoveryLeft=5.f;
            recoveryGoal=recover(p,yaw,target,attempts);
        }else if(progress==GoalProgressWatch::Progress && recoveryLeft<=0)attempts=0;
        if(recoveryLeft>0){
            if(cityLength(recoveryGoal-p)>2.f)target=recoveryGoal;
            recoveryLeft=std::max(0.f,recoveryLeft-dt);
        }
        float best=1e20f,chosen=0,direction=1;bool found=false;
        for(float dir:{1.f,-1.f}){
            if(dir>0 && reverse>0)continue;
            for(float c:{0.f,.12f,-.12f,.25f,-.25f,.36f,-.36f})for(float horizon:{3.5f,.65f}){
                bool ok=true;CityPoint end;float a=yaw;
                for(int j=1;j<=8;j++){
                    end=advance(p,yaw,c,dir*horizon*j/8.f,a);
                    if(!clear(end,a)){ok=false;break;}
                }
                if(!ok)continue;
                float aim=cityYaw(target-end);
                float score=cityLength(target-end)+.8f*std::abs(std::remainder(aim-a,6.283185307f))
                    +.8f*std::abs(c-curve)+(dir<0?1.4f:0.f)+(horizon<1.f?1.f:0.f)
                    +(reverse>0?3.f*std::abs(c-(attempts%2? .25f:-.25f)):0.f);
                if(score<best){best=score;chosen=c;direction=dir;found=true;}
            }
            if(found && dir>0)break;
        }
        if(!found){reverse=0;return 0;}
        if(direction<0 && reverse<=0)reverse=1.2f;
        reverse=std::max(0.f,reverse-dt);
        float next=curve+std::clamp(chosen-curve,-.9f*dt,.9f*dt),a=yaw;
        float distance=direction*std::min(pace*dt,1.f);
        auto q=advance(p,yaw,next,distance,a);
        if(!clear(q,a)){next=chosen;q=advance(p,yaw,next,distance,a);}
        if(!clear(q,a))return 0;
        float moved=cityLength(q-p);p=q;yaw=a;curve=next;return moved/dt;
    }
};

// Both staffed patrols use the same road, parking manoeuvres and duty timing.
struct PatrolCruise {
    enum Phase { Align, Cruise, Enter, Rest, ReturnOfficer, AwaitSeat, Leave, Backtrack };
    Phase phase=Align, afterSeat=Align;
    float s=0, elapsed=0, rest=0, progress=0, blocked=0, speed=0, retry=0;
    float stalled=0, backRemaining=0, recoveryCooldown=0;
    int slot=-1, reason=0, attempts=0;
    bool postStarted=false;
    RoadAvoidance avoidance;
    static constexpr float driveSeconds=25.f, restSeconds=30.f, cruiseSpeed=5.2f;
    void reset(){*this=PatrolCruise{};}
    void seatThen(Phase next){afterSeat=next;phase=ReturnOfficer;}
    void seated(){phase=afterSeat;progress=1;blocked=0;}
};

// clear checks the full vehicle footprint, including the other patrol.
// join drives toward the road without relocating the vehicle.
template<class Clear,class Signal,class Available,class Join>
void stepPatrolCruise(PatrolCruise &p,const CityLife &city,float dt,CityPoint &pos,
                      float &yaw,float &actualSpeed,Clear clear,Signal signal,
                      Available available,Join join){
    using P=PatrolCruise;
    actualSpeed=0;p.reason=0;
    if(dt<=0)return;
    const auto &road=city.road;
    auto path=[&](float s){return road.at(s);};
    if(p.phase==P::Align){
        float near=road.nearest(pos);
        auto q=road.at(near);
        float a=cityYaw(road.tangent(near));
        float angle=std::remainder(yaw-a,6.283185307f);
        if(cityLength(pos-q)<2.f && std::abs(angle)<.45f){
            p.s=near;
            p.avoidance=RoadAvoidance{};
            auto f=cityForward(a);
            p.avoidance.offset=(pos.x-q.x)*(-f.z)+(pos.z-q.z)*f.x;
            p.avoidance.side=p.avoidance.offset;
            p.phase=P::Cruise;p.elapsed=0;p.speed=0;
        }else {
            // A patrol already in a marked space leaves along its parking spur.
            for(int i=0;i<CityLife::Slots;i++)if(cityLength(pos-city.slotPos(i))<.65f &&
                std::abs(std::remainder(yaw-city.slotYaw(i),6.283185307f))<.3f){
                p.slot=i;p.progress=1;p.phase=P::Leave;return;
            }
            join(road.at(near+9.f),pos,yaw,actualSpeed);
            if(actualSpeed<.1f)p.reason=2;
        }
        return;
    }
    if(p.phase==P::Rest){
        p.reason=1;p.rest=std::max(0.f,p.rest-dt);
        if(p.rest<=0)p.seatThen(P::Leave);
        return;
    }
    if(p.phase==P::Enter || p.phase==P::Leave){
        bool entering=p.phase==P::Enter;
        if(!entering && p.progress<=0){
            p.s=road.nearest(pos);p.avoidance=RoadAvoidance{};
            auto q=road.at(p.s),f=road.tangent(p.s);
            p.avoidance.offset=(pos.x-q.x)*(-f.z)+(pos.z-q.z)*f.x;
            p.avoidance.side=p.avoidance.offset;
            p.slot=-1;p.phase=P::Cruise;p.elapsed=p.speed=0;p.retry=3.f;return;
        }
        float next=std::clamp(p.progress+(entering?dt:-dt)/3.f,0.f,1.f);
        auto q=city.spur(p.slot,road.wrap(city.slotRoad(p.slot)-8.f),next,false);
        auto ahead=city.spur(p.slot,road.wrap(city.slotRoad(p.slot)-8.f),
                            std::min(1.f,next+.01f),false);
        float a=next>=.999f?city.slotYaw(p.slot):cityYaw(ahead-q);
        if(clear(q,a,0.f)){
            actualSpeed=cityLength(q-pos)/dt;pos=q;yaw=a;p.progress=next;p.blocked=0;
            if(entering && next>=1.f){p.phase=P::Rest;p.rest=P::restSeconds;actualSpeed=0;}
            if(!entering && next<=0.f){
                p.s=road.wrap(city.slotRoad(p.slot)-8.f);p.avoidance=RoadAvoidance{};
                p.slot=-1;p.phase=P::Cruise;p.elapsed=p.speed=0;p.retry=3.f;
            }
        }else{
            p.reason=2;p.blocked+=dt;
            // Undo an obstructed entry along the same checked spur.
            if(entering && p.blocked>1.5f){p.phase=P::Leave;p.blocked=0;}
        }
        return;
    }
    if(p.phase==P::Backtrack){
        // Reverse along the checked lane, without moving through an obstruction.
        float distance=std::min({1.5f*dt,p.backRemaining,.5f});
        float moved=0;
        while(moved+0.00001f<distance){
            float d=std::min(.10f,distance-moved),s=road.wrap(p.s-d);
            auto q=RoadAvoidance::point(path,s,p.avoidance.offset);
            float a=cityYaw(pos-q);
            if(!passingAllowed(q,road.tangent(s)) || !clear(q,a,0.f))break;
            pos=q;yaw=a;p.s=s;moved+=d;
        }
        actualSpeed=moved/dt;p.backRemaining-=moved;p.reason=actualSpeed<.1f?2:0;
        if(p.backRemaining<.01f || moved+0.00001f<distance){
            p.phase=P::Cruise;p.speed=0;p.stalled=0;p.recoveryCooldown=15.f;
            p.avoidance=RoadAvoidance{};
            auto q=road.at(p.s),f=road.tangent(p.s);
            p.avoidance.offset=(pos.x-q.x)*(-f.z)+(pos.z-q.z)*f.x;
            p.avoidance.side=p.avoidance.offset;
        }
        return;
    }
    if(p.phase!=P::Cruise)return;
    p.elapsed+=dt;p.retry=std::max(0.f,p.retry-dt);
    // A selected slot is approached on the road before entering its spur.
    if(p.elapsed>=P::driveSeconds && p.slot<0 && p.retry<=0){
        float best=1e9f;
        auto spurClear=[&](CityPoint q,int,bool,float a){return clear(q,a,0.f);};
        std::array<int,6> slots{{0,1,2,3,4,5}};
        std::sort(slots.begin(),slots.end(),[&](int a,int b){
            return road.ahead(p.s,road.wrap(city.slotRoad(a)-8.f))<road.ahead(p.s,road.wrap(city.slotRoad(b)-8.f));
        });
        for(int i:slots)if(available(i)){
            float d=road.ahead(p.s,road.wrap(city.slotRoad(i)-8.f));
            if(d>8.f && d<best && city.parkingClear(i,-1,spurClear)){best=d;p.slot=i;break;}
        }
        if(p.slot<0)p.retry=1.f;
    }
    float desired=P::cruiseSpeed,remaining=INFINITY;
    if(p.slot>=0){
        remaining=road.ahead(p.s,road.wrap(city.slotRoad(p.slot)-8.f));
        desired=std::min(desired,remaining/std::max(dt,.001f));
        if(remaining<.05f){
            bool ok=std::abs(p.avoidance.offset)<.10f;
            CityPoint prev=pos;
            float rs=road.wrap(city.slotRoad(p.slot)-8.f);
            for(int j=1;j<=32 && ok;j++){
                auto q=city.spur(p.slot,rs,float(j)/32.f,false);
                float a=j==32?city.slotYaw(p.slot):cityYaw(q-prev);
                if(!clear(q,a,0.f))ok=false;
                prev=q;
            }
            if(ok){p.phase=P::Enter;p.progress=0;p.blocked=0;p.speed=0;return;}
            p.slot=-1;p.retry=3.f;desired=P::cruiseSpeed;
        }
    }
    float stop=signal(road.at(p.s),cityYaw(road.tangent(p.s)));
    if(std::isfinite(stop))desired=std::min(desired,std::sqrt(std::max(0.f,7.f*stop)));
    float cap=p.avoidance.safeSpeed(path,clear,p.s,desired,dt);
    p.speed+=std::clamp(cap-p.speed,-5.f*dt,2.f*dt);
    float travel=std::min(cap,std::max(0.f,p.speed))*dt;
    float moved=p.avoidance.advance(path,clear,p.s,travel,dt,pos,yaw);
    p.s=road.wrap(p.s+moved);
    actualSpeed=moved/dt;
    bool atSignal=std::isfinite(stop) && stop<1.f;
    if(actualSpeed<.1f)p.reason=atSignal?8:2;
    p.recoveryCooldown=std::max(0.f,p.recoveryCooldown-dt);
    if(actualSpeed>=.1f || atSignal)p.stalled=0;
    else p.stalled+=dt;
    if(p.stalled>5.f && p.slot>=0){p.slot=-1;p.retry=3.f;}
    if(p.stalled>8.f && p.recoveryCooldown<=0 && p.slot<0 && std::abs(p.avoidance.offset)<.2f &&
       passingAllowed(road.at(p.s),road.tangent(p.s))){
        p.phase=P::Backtrack;p.backRemaining=4.f;p.stalled=0;p.speed=0;++p.attempts;
    }
    if(moved+0.00001f<travel)p.speed=actualSpeed;
}
}
