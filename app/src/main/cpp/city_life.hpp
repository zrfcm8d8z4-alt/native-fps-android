#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <cstdint>
#include <type_traits>
#include "patrol_dispatch.hpp"
#include "world_layout.hpp"

namespace district {
struct CityPoint { float x=0,z=0; };
inline CityPoint operator+(CityPoint a,CityPoint b){return {a.x+b.x,a.z+b.z};}
inline CityPoint operator-(CityPoint a,CityPoint b){return {a.x-b.x,a.z-b.z};}
inline CityPoint operator*(CityPoint a,float k){return {a.x*k,a.z*k};}
inline float cityLength(CityPoint a){return std::hypot(a.x,a.z);}
inline CityPoint cityUnit(CityPoint a){float n=cityLength(a);return n>.0001f?a*(1/n):CityPoint{0,-1};}
inline float cityYaw(CityPoint a){return std::atan2(a.x,-a.z);}
inline CityPoint cityForward(float a){return {std::sin(a),-std::cos(a)};}
inline CityPoint cityBezier(CityPoint a,CityPoint b,CityPoint c,CityPoint d,float t){
    float u=1-t;return a*(u*u*u)+b*(3*u*u*t)+c*(3*u*t*t)+d*(t*t*t);
}
// Rounded, closed right-hand road circuit. Distances are in metres.
struct CityRoad {
    std::vector<CityPoint> p;std::vector<float> s;
    void add(CityPoint q){if(!p.empty()&&cityLength(q-p.back())<.001f)return;
        s.push_back(p.empty()?0:s.back()+cityLength(q-p.back()));p.push_back(q);}
    CityRoad(){
        std::vector<CityPoint> corners={{2.35f,43},{2.35f,-16.35f},{-48,-16.35f},{-53,-14},
            {-48,-11.65f},{-2.35f,-11.65f},{-2.35f,53.35f},{48,53.35f},
            {53,51},{48,48.65f},{2.35f,48.65f}};
        int n=int(corners.size());
        for(int i=0;i<n;i++){
            CityPoint prev=corners[(i+n-1)%n],cur=corners[i],next=corners[(i+1)%n];
            float r=std::min({4.2f,cityLength(cur-prev)*.42f,cityLength(next-cur)*.42f});
            CityPoint a=cur+cityUnit(prev-cur)*r,b=cur+cityUnit(next-cur)*r;
            for(int j=0;j<=16;j++){float t=j/16.f,u=1-t;add(a*(u*u)+cur*(2*u*t)+b*(t*t));}
        }
        add(p.front());
    }
    float total()const{return s.back();}
    float wrap(float d)const{d=std::fmod(d,total());return d<0?d+total():d;}
    CityPoint at(float d)const{d=wrap(d);auto it=std::upper_bound(s.begin(),s.end(),d);
        int i=std::clamp(int(it-s.begin()),1,int(p.size())-1);
        float t=(d-s[i-1])/(s[i]-s[i-1]);return p[i-1]+(p[i]-p[i-1])*t;}
    CityPoint tangent(float d)const{return cityUnit(at(d+.4f)-at(d-.4f));}
    float nearest(CityPoint q)const{
        float best=1e20f,d=0;
        for(size_t i=1;i<p.size();i++){
            CityPoint v=p[i]-p[i-1],w=q-p[i-1];float l=v.x*v.x+v.z*v.z;
            float t=std::clamp((w.x*v.x+w.z*v.z)/l,0.f,1.f);
            float e=cityLength(q-(p[i-1]+v*t));if(e<best){best=e;d=s[i-1]+t*(s[i]-s[i-1]);}
        }return d;
    }
    float ahead(float from,float to)const{return wrap(to-from);}
};
// A bounded lateral manoeuvre. All positions, including the return to the
// lane centre, are checked against the caller's full vehicle footprint.
// Passing is restricted to straight carriageways away from junctions.
inline bool passingAllowed(CityPoint p,CityPoint forward){
    if(std::abs(p.x)<15 && std::abs(p.z+14)<9)return false;
    if(std::hypot(p.x,p.z+45)<17 || std::abs(p.z-51)<8)return false;
 bool main=std::abs(p.x)<3.2f && p.z>-33.5f && p.z<48.65f && std::abs(forward.z)>.98f;
 bool cross=std::abs(p.z+14)<3.2f && std::abs(p.x)<48.f && std::abs(forward.x)>.98f;
 bool south=std::abs(p.z-51)<3.2f && std::abs(p.x)<48.f && std::abs(forward.x)>.98f;
 if(main||cross||south)return true;
 // Only use the opposing lane on a connected, straight district road.
 // Leave the junction approaches clear and never pass through an unbuilt edge.
 for(int i=0;i<int(worldTiles.size());i++)for(int j=i+1;j<int(worldTiles.size());j++){
     auto a=worldTiles[i],b=worldTiles[j];
     if(std::abs(a.x-b.x)+std::abs(a.z-b.z)!=1 || (i==0 && j!=1))continue;
     float ux=float(b.x-a.x),uz=float(b.z-a.z);
     if(std::abs(forward.x*ux+forward.z*uz)<.98f)continue;
     float dx=p.x-a.x*140.f,dz=p.z-(a.z*140.f-14.f);
     float along=dx*ux+dz*uz,side=-dx*uz+dz*ux;
     if(along>18.f && along<122.f && std::abs(side)<3.2f)return true;
 }
 return false;
}
struct RoadAvoidance {
    float offset=0,side=0,clearTime=0,blockedTime=0,scanTimer=0,planTimer=0,speedCap=100;
    static constexpr float lateralRate=.42f;
    template<class Path> static CityPoint point(Path path,float s,float lateral){
        CityPoint f=cityUnit(path(s+.3f)-path(s-.3f));
        return path(s)+CityPoint{-f.z,f.x}*lateral;
    }
    template<class Clear> static bool clearAt(Clear clear,CityPoint q,float a,float seconds){
        if constexpr(std::is_invocable_v<Clear,CityPoint,float,float>)return clear(q,a,seconds);
        else return clear(q,a);
    }
    template<class Path,class Clear>
    float safeSpeed(Path path,Clear clear,float s,float desired,float dt,float horizon=INFINITY){
        planTimer-=dt;
        if(planTimer<=0){planTimer=.12f;plan(path,clear,s,.12f,horizon);}
        scanTimer-=dt;
        if(scanTimer<=0){
            scanTimer=.12f;speedCap=100;
            for(float probe:{.5f,1.f,2.f,3.f,4.f,6.f,8.f,11.f,15.f,20.f,24.f}){
                if(horizon<=.001f)break;
                float d=std::min(probe,horizon);
                float off=offset+std::clamp(side-offset,-lateralRate*d,lateralRate*d);
                auto q=point(path,s+d,off);
                float before=offset+std::clamp(side-offset,-lateralRate*std::max(0.f,d-.3f),lateralRate*std::max(0.f,d-.3f));
                float after=offset+std::clamp(side-offset,-lateralRate*(d+.3f),lateralRate*(d+.3f));
                float a=cityYaw(point(path,s+d+.3f,after)-point(path,s+d-.3f,before));
                if(!clearAt(clear,q,a,d/std::max(3.5f,desired))){
                    // Leave room to steer around a stopped obstruction when
                    // the adjacent lane becomes available.
                    auto forward=cityUnit(path(s+.3f)-path(s-.3f));
                    float reserve=passingAllowed(path(s),forward)?6.f:.75f;
                    speedCap=std::sqrt(7.f*std::max(0.f,d-reserve));break;
                }
            }
        }
        return std::min(desired,speedCap);
    }
    template<class Path,class Clear>
    void plan(Path path,Clear clear,float s,float dt,float horizon=INFINITY){
        auto lateral=[&](float d,float target){
            return offset+std::clamp(target-offset,-lateralRate*d,lateralRate*d);
        };
        auto fits=[&](float d,float target){
            float off=lateral(d,target);
            float a=cityYaw(point(path,s+d+.25f,lateral(d+.25f,target))-
                            point(path,s+std::max(0.f,d-.25f),lateral(std::max(0.f,d-.25f),target)));
            return clearAt(clear,point(path,s+d,off),a,d/5.5f);
        };
        bool blocked=false;
        for(float d=4.f;d<=std::min(22.f,horizon);d+=2.f)if(!fits(d,0)){blocked=true;break;}
        if(blocked){
            clearTime=0;blockedTime+=dt;
            auto f=cityUnit(path(s+.4f)-path(s-.4f));
            auto far=cityUnit(path(s+18)-path(s+17));
            if(side==0 && blockedTime>=.24f && passingAllowed(path(s),f)
               && f.x*far.x+f.z*far.z>.985f){
                // Start planning well before braking distance. Check the
                // entire swept lane change, including the angled footprint.
                bool ok=true;
                for(float d=.75f;d<=std::min(20.f,horizon);d+=.75f){
                    if(!passingAllowed(path(s+d),f) || !fits(d,-3.1f)){ok=false;break;}
                }
                if(ok)side=-3.1f;
            }
        }else{
            blockedTime=0;
            if(side!=0 && (clearTime+=dt)>1.2f){
                bool ok=true;
                for(float d=.75f;d<=std::min(12.f,horizon);d+=.75f){
                    if(!fits(d,0)){ok=false;break;}
                }
                if(ok)side=0;
            }
        }
    }
    // Return the distance actually travelled. Offset changes with distance so
    // stopped cars never slide sideways or teleport into the opposite lane.
    template<class Path,class Clear>
    float advance(Path path,Clear clear,float s,float distance,float dt,CityPoint &pos,float &yaw){
        // Also supports callers which advance without a speed scan.
        if(scanTimer==0 && planTimer==0)plan(path,clear,s,dt);
        if(distance<=0)return 0;
        int n=std::max(1,int(std::ceil(distance/.12f)));
        float moved=0,step=distance/n;
        for(int k=0;k<n;k++){
            float next=offset+std::clamp(side-offset,-lateralRate*step,lateralRate*step);
            auto q=point(path,s+moved+step,next);
            float a=cityYaw(q-pos);
            if(!clearAt(clear,q,a,0))break;
            pos=q;yaw=a;offset=next;moved+=step;
        }
        return moved;
    }
};
struct CityLife {
    static constexpr int N=3,People=6,Slots=7;
    enum Mode {ToCar,Board,Merge,Drive,Park,Unboard,ToShop,Shop,FromShop,StopWait,Escort,InPatrol,StationWalk,Processing,ReturnWalk,TowWait,Towed,Impound,NpcHeld};
    enum PoliceMode {Patrol,Chase,Approach,EscortBack,Transport,Station,ReturnPatrol};
    struct Car {CityPoint pos;float yaw=0,s=0,speed=0,progress=0,phase=0,timer=0,join=0,exit=0,blocked=0;
        float driveStalled=0,footImmobile=0,backRemaining=0,backCooldown=0;int driveAttempts=0,driveStopReason=0,footSide=0,footAttempts=0;
        float bend=2.f;int slot=0,dest=0;Mode mode=ToCar;bool offender=false,damaged=false,bag=false,passenger=false,taken=false,yielding=false,external=false,retreat=false;double fuel=35;
        std::vector<CityPoint> foot;int footNext=0;RoadAvoidance avoidance;
        std::vector<CityPoint> companionRoute;int companionNext=0;bool companionActive=false;};
    struct Person {CityPoint pos;float yaw=0,phase=0,blend=0;int visible=1,seat=0;bool injured=false;}; // 4 is crossing the door
    CityRoad road;
    std::array<CityPoint,Slots> slots={CityPoint{9.5f,5}, {9.5f,24},{9.5f,44},
                                      {-9.5f,5},{-9.5f,20},{-9.5f,34},{30,45}};
    std::array<Car,N> cars;
    RoadAvoidance policeAvoidance;
    bool externalPatrol=false, patrolOnRoad=false;
    std::array<int,2> managedPatrolSlots{{-1,-1}};
    std::array<Person,People> people;
    CityPoint policePos{},officer{};float policeYaw=0,officerYaw=0,policeS=0,policeSpeed=0,
        policeTimer=0,officerPhase=0,policeDoor=0,policeJoin=0,policeExit=0;
    PoliceMode policeMode=Patrol;bool playerControl=false;int caseCar=-1;uint32_t seed=92841;
    bool officerVisible=false,patrolTrunkOpen=false;int officerVisibleMode=0,chaseOutcome=0,escortStage=0;
    float clock=0,reportCooldown=0;
    // Patrol alternates between driving and waiting in a free parking space.
    // 0 cruising, 1 approaching, 2 entering, 3 waiting, 4 backing out.
    int patrolRestState=0,patrolRestSlot=-1;
    float patrolDriveTime=0,patrolRestTime=0,patrolRestProgress=0,patrolRestRoad=0,patrolRestBlocked=0;
    enum TowMode {TowIdle,TowApproach,TowLoad,TowHaul,TowUnload};
    TowMode towMode=TowIdle;int towCar=-1;float towS=0,towYaw=0,towTimer=0,towProgress=0;
    CityPoint towPos{},impound{30,45};
    float impoundRoad(){return road.nearest({30,48.65f});}
    CityPoint stationRoad{-46,53.35f},stationDoor{-46,55.7f};
    float random(){seed=1664525u*seed+1013904223u;return float((seed>>8)&0xffffff)/16777216.f;}
    CityLife(){
        for(int i=0;i<N;i++){auto &c=cars[i];c.slot=i;c.dest=i;c.pos=slotPos(i);
            c.yaw=slotYaw(i);c.passenger=i!=1;c.timer=1.f+i*3;
            people[2*i].pos={150.f+float(i),0};people[2*i].visible=2;
            people[2*i].seat=0;people[2*i+1].seat=i==0?2:1;
            c.mode=FromShop;c.timer=2.f+i*16.f;c.foot={{150,3}};c.footNext=0;}
        towS=impoundRoad();towPos=road.at(towS);towYaw=cityYaw(road.tangent(towS));
        policeS=road.nearest({2.35f,30});policePos=road.at(policeS);policeYaw=cityYaw(road.tangent(policeS));
    }
    bool canTake(int i)const{
        const auto &c=cars[i];
        return c.taken || c.mode==ToCar || c.mode==Board || c.mode==StopWait ||
            c.mode==Unboard || c.mode==ToShop || c.mode==Shop || c.mode==FromShop ||
            c.mode==ReturnWalk || c.mode==Impound;
    }
    void take(int i,bool defer=false){
        auto &c=cars[i];if(c.taken)return;c.companionActive=false;
        c.taken=true;c.offender=false;c.speed=0;
        if(caseCar==i){caseCar=-1;policeMode=ReturnPatrol;}
        auto &person=people[2*i];
        if(defer){c.external=true;person.visible=0;people[2*i+1].visible=0;return;}
        if(person.visible==2){c.mode=Shop;c.timer=0;return;}
        if(person.visible==3||person.visible==0){
            auto offset=driverDoorOffset(c.yaw);
            person.pos=c.pos+CityPoint{offset.x,offset.z};person.visible=1;
        }
        c.mode=ToShop;c.timer=0;shopRoute(i,false);
    }
    // Fixed offsets keep each parking space slightly different on every visit.
    float slotYaw(int slot)const{
        constexpr float skew[Slots]={-.13f,.08f,-.17f,.11f,-.15f,.06f,0.f};
        return (slot==6?-1.57079633f:slot<3?0.f:3.14159265f)+skew[slot];
    }
    CityPoint slotPos(int slot)const{
        constexpr float lateral[Slots]={.12f,-.18f,.09f,-.12f,.16f,-.08f,0.f};
        constexpr float longitudinal[Slots]={-.30f,.22f,-.16f,.34f,-.25f,.18f,0.f};
        float a=slotYaw(slot);
        return slots[slot]+CityPoint{std::cos(a),std::sin(a)}*lateral[slot]
            +cityForward(a)*longitudinal[slot];
    }
    float slotRoad(int slot)const{
        if(slot==6)return road.nearest({30,48.65f});
        auto q=slots[slot];return road.nearest({slot<3?2.35f:-2.35f,q.z});
    }
    CityPoint door(int slot)const{
        auto p=slotPos(slot);float a=slotYaw(slot);
        return p-CityPoint{std::cos(a),std::sin(a)}*1.8f;
    }
    void setFootToCar(int i){auto &c=cars[i];c.foot={door(c.slot)};c.footNext=0;}
    void shopRoute(int i,bool back){
        auto &c=cars[i];int sl=c.slot;
        std::vector<CityPoint> r={door(sl),{sl<3?6.2f:-6.2f,slotPos(sl).z}};
        if(sl>=3){r.push_back({-6.2f,-7.f});r.push_back({6.2f,-7.f});}
        r.push_back({6.2f,-6.8f});r.push_back({13,-6.8f});
        r.push_back({13,5.5f});r.push_back({25,5.1f});
        if(back)std::reverse(r.begin(),r.end());
        c.foot=r;c.footNext=0;
    }
    bool freeSlot(int slot,int except)const{
        if(slot<0 || slot>=Slots)return false;
        if(patrolRestState>=1 && slot==patrolRestSlot)return false;
        if(externalPatrol && (managedPatrolSlots[0]==slot || managedPatrolSlots[1]==slot))return false;
        for(int i=0;i<N;i++)if(i!=except){
            const auto &c=cars[i];
            // Once a car has left its space, its old slot is available again.
            bool onRoad=c.mode==Drive || c.mode==Park || c.mode==NpcHeld;
            if((!onRoad && c.slot==slot) || (onRoad && c.dest==slot) ||
               (c.mode==Merge && c.dest==slot))return false;
        }
        return true;
    }
    int chooseSlot(int i,int excluded=-1){
        int best=-1;float score=1e9f;
        for(int s=0;s<6;s++)if(s!=cars[i].slot&&s!=excluded&&freeSlot(s,i)){
            float d=road.ahead(cars[i].s,slotRoad(s)-8);
            float v=d+random()*30;if(v<score){score=v;best=s;}
        }return best;
    }
    // Test the complete manoeuvre, including its endpoint, before leaving the lane.
    template<class Clear> bool parkingClear(int slot,int id,Clear clear)const{
        if(slot<0 || slot>=6)return false;
        float start=road.wrap(slotRoad(slot)-8.f);
        CityPoint prev=spur(slot,start,0,false);
        for(int j=0;j<=32;j++){
            float t=float(j)/32.f;
            CityPoint q=spur(slot,start,t,false);
            float a=j==0?cityYaw(road.tangent(start)):j==32?slotYaw(slot):cityYaw(q-prev);
            if(!clear(q,id,true,a))return false;
            prev=q;
        }
        return true;
    }
    template<class Clear> int chooseParkingSlot(int i,int excluded,Clear clear){
        int best=-1;float score=1e9f;
        for(int s=0;s<6;s++)if(s!=cars[i].slot&&s!=excluded&&freeSlot(s,i)&&parkingClear(s,i,clear)){
            float d=road.ahead(cars[i].s,road.wrap(slotRoad(s)-8.f));
            float v=d+random()*30.f;if(v<score){score=v;best=s;}
        }
        return best;
    }
    static bool move(CityPoint &p,CityPoint target,float step,float &yaw){
        CityPoint d=target-p;float n=cityLength(d);if(n<.001f)return true;
        yaw=cityYaw(d);if(n<=step){p=target;return true;}p=p+d*(step/n);return false;
    }
    template<class Clear> bool footStep(int i,float dt,Clear clear){
        auto &c=cars[i];if(c.footNext>=int(c.foot.size()))return true;
        Person &p=people[2*i];CityPoint dest=c.foot[c.footNext],q=p.pos;float a=p.yaw;
        bool done=move(q,dest,dt*1.55f,a);
        if(clear(q,i,false,a)){
            float moved=cityLength(q-p.pos);
            p.pos=q;p.yaw=a;p.phase+=moved*5.2f;c.blocked=0;c.footImmobile=0;c.footSide=0;if(done)c.footNext++;
        }else if(cityLength(dest-p.pos)<.30f){c.footNext++;c.blocked=0;}
        else {
            c.blocked+=dt;
            CityPoint d=cityUnit(dest-p.pos);
            if(c.footSide==0)c.footSide=i%2?-1:1;
            bool moved=false;
            for(float angle:{.785398f,1.570796f,2.35619f}){
                float co=std::cos(angle),si=std::sin(angle)*c.footSide;
                CityPoint v={d.x*co-d.z*si,d.x*si+d.z*co};
                CityPoint trial=p.pos+v*(dt*1.35f);float heading=cityYaw(v);
                if(clear(trial,i,false,heading)){p.pos=trial;p.yaw=heading;p.phase+=dt*7;moved=true;break;}
            }
            // Keep the chosen side while walking along a wall. Switch only
            // when the side itself cannot be traversed.
            if(moved)c.footImmobile=0;
            else if((c.footImmobile+=dt)>=.8f){c.footSide=-c.footSide;c.footImmobile=0;++c.footAttempts;}
        }
        return c.footNext>=int(c.foot.size());
    }
    CityPoint seatDoor(int slot,int seat)const{
        auto p=slotPos(slot);float a=slotYaw(slot);
        return p+CityPoint{std::cos(a),std::sin(a)}*(seatDoorSide(seat)*1.8f)
            -cityForward(a)*seatDoorBack(seat);
    }
    void placeCompanion(int i){
        auto &a=people[2*i];auto &b=people[2*i+1];int seat=b.seat;
        if(b.injured)return;
        if(!cars[i].passenger){b.visible=0;return;}
        if(cars[i].companionActive || cars[i].mode==Board || cars[i].mode==Unboard)return;
        b=a;b.seat=seat;
        if(a.visible==1||a.visible==2){CityPoint right={std::cos(a.yaw),std::sin(a.yaw)};b.pos=a.pos+right*.78f;}
    }
    template<class Clear> bool companionDoorStep(int i,bool boarding,float dt,Clear clear){
        auto &c=cars[i];auto &b=people[2*i+1];int seat=b.seat;
        if(!boarding && b.blend>0){
            b.blend=std::max(0.f,b.blend-dt/.75f);
            b.visible=b.blend>0?4:1;
            if(b.blend>0)return false;
        }
        if(!c.companionActive){
            c.companionActive=true;c.companionNext=0;
            CityPoint center=slotPos(c.slot),right={std::cos(slotYaw(c.slot)),std::sin(slotYaw(c.slot))};
            CityPoint front=cityForward(slotYaw(c.slot));
            auto from=seatDoor(c.slot,0),to=seatDoor(c.slot,seat);
            c.companionRoute={from};
            // Cross behind the car, with clearance for the bumper.
            if(seatDoorSide(seat)>0){
                c.companionRoute.push_back(center-right*1.8f-front*2.9f);
                c.companionRoute.push_back(center+right*1.8f-front*2.9f);
            }
            c.companionRoute.push_back(to);
            if(!boarding)std::reverse(c.companionRoute.begin(),c.companionRoute.end());
            b.pos=c.companionRoute.front();b.visible=1;
        }
        if(c.companionNext>=int(c.companionRoute.size())){
            if(!boarding)return true;
            b.blend=std::min(1.f,b.blend+dt/.75f);b.visible=b.blend>=1?3:4;
            return b.blend>=1;
        }
        CityPoint q=b.pos;float a=b.yaw;
        bool done=move(q,c.companionRoute[c.companionNext],dt*1.55f,a);
        if(clear(q,i,false,a)){b.pos=q;b.yaw=a;b.phase+=dt*8;if(done)c.companionNext++;}
        return c.companionNext>=int(c.companionRoute.size());
    }
    template<class Clear> bool startMerge(int i,Clear clear){
        auto &c=cars[i];
        // Test the whole swept departure before committing to a parking exit.
        for(float lead:{8.f,13.f,19.f,5.f})for(float bend:{2.f,1.f,3.5f}){
            float join=road.wrap(slotRoad(c.slot)+lead);
            CityPoint prev=c.pos;bool ok=true;
            for(int k=1;k<=32;k++){
                float t=k/32.f;CityPoint q=spur(c.slot,join,t,true,bend);
                float a=cityYaw(q-prev);
                if(!clear(q,i,true,a)){ok=false;break;}prev=q;
            }
            if(ok){c.join=join;c.bend=bend;c.progress=0;c.mode=Merge;c.timer=0;c.s=join;c.blocked=0;return true;}
        }
        return false;
    }
    CityPoint spur(int slot,float s0,float t,bool leaving,float bend=2.f)const{
        CityPoint a=slotPos(slot),b=road.at(s0),f=road.tangent(s0);
        CityPoint q=cityBezier(a,a+cityForward(slotYaw(slot))*bend,b-f*bend,b,t);
        return leaving?q:cityBezier(b,b+f*bend,a-cityForward(slotYaw(slot))*bend,a,t);
    }
    template<class Clear,class Signal,class Witness>
    void step(float dt,Clear clear,Signal signal,[[maybe_unused]] Witness witness,bool night=false){
        clock+=dt;reportCooldown=std::max(0.f,reportCooldown-dt);
        for(int i=0;i<N;i++){
            auto &c=cars[i];auto &p=people[2*i];
            if(c.external || p.injured)continue;
            if(c.taken){
                if(c.mode==ToShop){
                    p.visible=1;
                    if(footStep(i,dt,clear)){c.mode=Shop;p.pos={150,3};p.visible=2;c.foot={{150,3},{150,0}};c.footNext=0;}
                }else{p.visible=2;if(c.footNext<int(c.foot.size()))footStep(i,dt,[](CityPoint,int,bool,float){return true;});}
                placeCompanion(i);continue;
            }
            switch(c.mode){
            case ToCar:
                p.visible=1;
                if(c.timer>0){c.timer-=dt;p.pos=door(c.slot);p.yaw=0;break;}
                if(footStep(i,dt,clear)){c.mode=Board;c.timer=0;}break;
            case Board:
                p.visible=1;
                p.pos=door(c.slot);p.yaw=c.yaw;
                if(c.passenger && !companionDoorStep(i,true,dt,clear))break;
                c.timer+=dt;
                p.blend=std::clamp((c.timer-.32f)/.53f,0.f,1.f);
                if(p.blend>0)p.visible=4;
                if(c.timer>1.39f){c.timer=1.39f;
                    c.blocked+=dt;
                    if(c.blocked>=.5f){
                        c.blocked=0;
                        if(c.dest==c.slot || c.dest<0 || !freeSlot(c.dest,i) || !parkingClear(c.dest,i,clear))
                            c.dest=chooseParkingSlot(i,-1,clear);
                        if(c.dest<0){c.mode=Unboard;c.timer=0;}
                        else {
                            if(startMerge(i,clear)){p.visible=3;p.blend=1;c.offender=random()<.22f;c.bag=false;
                                c.companionActive=false;}
                        }
                    }
                }
                break;
            case Merge:case Park:{
                bool leave=c.mode==Merge;float t=std::min(1.f,c.progress+dt/2.5f);
                float rs=leave?c.join:road.wrap(slotRoad(c.dest)-8.f);
                if(c.retreat){
                    float back=std::max(0.f,c.progress-dt/2.5f);
                    auto q=spur(leave?c.slot:c.dest,rs,back,leave,leave?c.bend:2.f);
                    auto next=spur(leave?c.slot:c.dest,rs,std::min(1.f,back+.001f),leave,leave?c.bend:2.f);
                    float heading=cityYaw(next-q);
                    if(clear(q,i,true,heading)){c.pos=q;c.yaw=heading;c.progress=back;c.blocked=0;c.speed=0;}
                    p.visible=3;
                    if(c.progress<=0){
                        if(leave){c.mode=Board;c.timer=.85f;c.retreat=false;}
                        else {
                            int alt=chooseParkingSlot(i,c.dest,clear);
                            if(alt>=0)c.dest=alt;
                            // Even with no alternative, release the lane and try again next lap.
                            c.s=rs;c.mode=Drive;c.retreat=false;c.blocked=0;c.avoidance=RoadAvoidance{};
                        }
                    }
                    break;
                }
                CityPoint q=spur(leave?c.slot:c.dest,rs,t,leave,leave?c.bend:2.f);
                CityPoint ahead=spur(leave?c.slot:c.dest,rs,std::min(1.f,t+.01f),leave,leave?c.bend:2.f);
                float heading=cityYaw(ahead-c.pos);
                if(!leave&&t>=1)heading=slotYaw(c.dest);
                if(clear(q,i,true,heading)){c.yaw=heading;c.pos=q;c.progress=t;c.speed=2.5f;c.blocked=0;}
                else {c.speed=0;c.blocked+=dt;
                    if(c.blocked>6.f && c.progress>0){c.retreat=true;break;}
                    if(c.blocked>4.f && leave && c.progress==0){c.mode=Board;c.timer=.85f;c.blocked=0;}
                    if(c.blocked>6.f && !leave && c.progress==0){
                        int alt=chooseParkingSlot(i,c.dest,clear);if(alt>=0){c.dest=alt;c.mode=Drive;c.blocked=0;c.avoidance=RoadAvoidance{};}
                        else {c.retreat=true;c.blocked=0;}
                    }
                }
                p.visible=3;
                if(t>=1&&c.progress>=1){
                    c.progress=0;
                    if(leave){c.mode=Drive;c.s=c.join;c.avoidance=RoadAvoidance{};}
                    else{c.slot=c.dest;c.mode=StopWait;c.speed=0;c.timer=0;}
                }break;}
            case Drive:{
                p.visible=3;
                float speed=c.offender?10.f:6.f+float(i)*.45f;
                float target=road.wrap(slotRoad(c.dest)-8.f);
                float remain=road.ahead(c.s,target);
                float stop=signal(road.at(c.s),cityYaw(road.tangent(c.s)));
                if(night && i==2 && clock<90)speed*=.75f;
                if((policeMode==Chase||policeMode==Transport)&&caseCar!=i){
                    CityPoint d=policePos-c.pos,f=cityForward(c.yaw);
                    float ahead=d.x*f.x+d.z*f.z,side=std::abs(d.x*f.z-d.z*f.x);
                    if(ahead>0&&ahead<16&&side<2.5f)speed=std::min(speed,std::max(0.f,(ahead-5)*.8f));
                }
                if(c.yielding)speed=0;
                else if(std::isfinite(stop)&&!c.offender)speed=std::min(speed,std::sqrt(std::max(0.f,7*stop)));
                auto path=[&](float s){return road.at(s);};
                auto free=[&](CityPoint q,float a,float t=0.f){
                    if constexpr(std::is_invocable_v<Clear,CityPoint,int,bool,float,float>)return clear(q,i,true,a,t);
                    else return clear(q,i,true,a);
                };
                c.backCooldown=std::max(0.f,c.backCooldown-dt);
                if(c.backRemaining>0){
                    float distance=std::min({1.5f*dt,c.backRemaining,.5f}),moved=0;
                    while(moved+0.00001f<distance){
                        float d=std::min(.10f,distance-moved),s=road.wrap(c.s-d);
                        auto q=RoadAvoidance::point(path,s,c.avoidance.offset);
                        float a=cityYaw(c.pos-q);
                        if(!passingAllowed(q,road.tangent(s)) || !free(q,a,0))break;
                        c.pos=q;c.yaw=a;c.s=s;moved+=d;
                    }
                    c.speed=dt>0?moved/dt:0;c.backRemaining-=moved;
                    c.driveStopReason=moved>0?0:2;
                    if(c.backRemaining<.01f || moved+0.00001f<distance){
                        c.backRemaining=0;c.backCooldown=15.f;c.driveStalled=0;
                        float off=c.avoidance.offset;c.avoidance=RoadAvoidance{};
                        c.avoidance.offset=c.avoidance.side=off;
                    }
                    break;
                }
                speed=c.avoidance.safeSpeed(path,free,c.s,speed,dt);
                c.speed+=std::clamp(speed-c.speed,-5*dt,2*dt);
                if(c.yielding && c.speed<=.05f){c.speed=0;c.mode=NpcHeld;break;}
                bool passTarget=false;
                if(remain<.12f && (std::abs(c.avoidance.offset)>.10f || !freeSlot(c.dest,i) || !parkingClear(c.dest,i,clear))){
                    int alt=chooseParkingSlot(i,c.dest,clear);
                    if(alt>=0){c.dest=alt;target=road.wrap(slotRoad(alt)-8.f);remain=road.ahead(c.s,target);}
                    else passTarget=true;
                }
                float d=passTarget?std::max(0.f,c.speed)*dt:std::min(std::max(0.f,c.speed)*dt,remain);
                float moved=c.avoidance.advance(path,free,c.s,d,dt,c.pos,c.yaw);
                c.s=road.wrap(c.s+moved);
                if(moved+0.00001f<d)c.speed=0;
                bool intentional=c.yielding || (!c.offender && std::isfinite(stop) && stop<1.f);
                c.driveStopReason=moved>.00001f?0:c.yielding?10:intentional?8:2;
                if(moved>.00001f || intentional)c.driveStalled=0;
                else c.driveStalled+=dt;
                if(remain<.03f && !passTarget){c.mode=Park;c.progress=0;c.speed=0;c.blocked=0;c.driveStalled=0;}
                else if(c.driveStalled>=8.f){
                    int alt=chooseParkingSlot(i,c.dest,clear);
                    if(alt>=0)c.dest=alt;
                    if(c.backCooldown<=0 && !c.yielding && std::abs(c.avoidance.offset)<.2f &&
                       passingAllowed(road.at(c.s),road.tangent(c.s))){
                        c.backRemaining=4.f;c.speed=0;
                    }
                    ++c.driveAttempts;c.driveStalled=0;
                }
                break;}
            case NpcHeld:
                p.visible=3;c.speed=0;break;
            case StopWait:
                p.visible=3;c.timer+=dt;
                if(caseCar!=i && c.timer>1){c.mode=Unboard;c.timer=0;}break;
            case Unboard:
                p.blend=std::clamp(1.f-std::max(0.f,c.timer-.32f)/.75f,0.f,1.f);
                p.visible=p.blend>0?4:1;
                p.pos=door(c.slot);p.yaw=cityYaw(CityPoint{25-p.pos.x,5.1f-p.pos.z});
                c.timer+=dt;
                if(c.passenger && !companionDoorStep(i,false,dt,clear))break;
                if(c.timer>1.39f){c.mode=ToShop;c.timer=0;c.companionActive=false;shopRoute(i,false);}break;
            case ToShop:
                p.visible=1;
                if(footStep(i,dt,clear)){c.mode=Shop;c.timer=0;p.pos={150,3};p.visible=2;c.foot={{150,3},{150,0}};c.footNext=0;}break;
            case Shop:
                p.visible=2; if(c.footNext<int(c.foot.size()))footStep(i,dt,[](CityPoint,int,bool,float){return true;});
                c.timer+=dt;if(c.timer>5.f+i*2){c.bag=true;c.foot={{150,3}};c.footNext=0;c.mode=FromShop;}break;
            case FromShop:
                if(c.timer>0){c.timer-=dt;break;}
                if(p.visible==2){p.visible=2;if(footStep(i,dt,[](CityPoint,int,bool,float){return true;})){
                    p.visible=1;p.pos={25,5.1f};shopRoute(i,true);}}
                else if(footStep(i,dt,clear)){c.mode=ToCar;c.timer=1;setFootToCar(i);}
                break;
            case ReturnWalk:
                p.visible=1;
                if(footStep(i,dt,clear)){c.mode=Unboard;c.timer=0;
                    // The owner has returned to the car and will start a new trip.
                    c.mode=ToCar;c.timer=0;setFootToCar(i);}
                break;
            case TowWait:case Towed:case Impound:
                p.visible=0;break;
            case Escort:case InPatrol:case StationWalk:
                p.visible=0;break;
            case Processing:p.visible=2;break;
            }
            placeCompanion(i);
            if(caseCar==i && c.mode==StopWait)people[2*i+1].visible=0;
        }
        if(!playerControl && (!externalPatrol || policeMode!=Patrol))stepPolice(dt,clear,signal);
        stepTow(dt,clear,signal);
    }
    template<class Clear,class Signal> void stepTow(float dt,Clear clear,Signal signal){
        if(towMode==TowIdle){
            for(int i=0;i<N;i++)if(cars[i].damaged && caseCar!=i && cars[i].mode==Processing){
                towCar=i;cars[i].mode=TowWait;towMode=TowApproach;towTimer=0;towProgress=0;
                towS=impoundRoad();towPos=road.at(towS);towYaw=cityYaw(road.tangent(towS));break;
            }
            return;
        }
        if(towCar<0)return;
        auto &c=cars[towCar];
        if(towMode==TowApproach||towMode==TowHaul){
            float target=towMode==TowApproach?road.wrap(slotRoad(c.slot)-6):impoundRoad();
            float left=road.ahead(towS,target),v=6.f;
            float stop=signal(towPos,towYaw);if(std::isfinite(stop))v=std::min(v,std::sqrt(std::max(0.f,7*stop)));
            float d=std::min(left,v*dt);CityPoint q=road.at(towS+d);
            float a=cityYaw(road.tangent(towS+d));
            if(clear(q,-3,true,a)){towS=road.wrap(towS+d);towPos=q;towYaw=a;
                if(towMode==TowHaul){c.pos=towPos+CityPoint{-std::sin(a),std::cos(a)}*2.f;c.yaw=a;}}

            if(left<.15f){towMode=towMode==TowApproach?TowLoad:TowUnload;towTimer=0;}
        }else{
            towTimer+=dt;towProgress=std::min(1.f,towTimer/3.f);
            if(towMode==TowLoad){
                CityPoint bed=towPos+CityPoint{-std::sin(towYaw),std::cos(towYaw)}*2.0f;
                CityPoint start=slotPos(c.slot);c.pos=start+(bed-start)*towProgress;
                c.yaw+=std::remainder(towYaw-c.yaw,6.2831853f)*std::min(1.f,dt*2);
                if(towProgress>=1){c.mode=Towed;towMode=TowHaul;towProgress=0;}
            }else{
                CityPoint bed=towPos+CityPoint{-std::sin(towYaw),std::cos(towYaw)}*2.0f;
                c.pos=bed+(impound-bed)*towProgress;c.yaw=towYaw;
                if(towProgress>=1){
                    c.mode=Impound;c.pos=impound;c.damaged=false;
                    auto &p=people[2*towCar];p.visible=1;p.pos=stationDoor;
                    c.foot={stationDoor,{-6.2f,56.f},{-6.2f,-7.f},{6.2f,-7.f},{13,-6.8f},{13,45},door(6)};
                    c.footNext=0;c.mode=ReturnWalk;c.slot=6;c.dest=6;c.yaw=slotYaw(6);
                    towMode=TowIdle;towCar=-1;towProgress=0;
                }
            }
        }
    }
    template<class Clear,class Signal> void stepPolice(float dt,Clear clear,Signal signal){
        // Keep the patrol car stationary while its trunk is being used.
        if(patrolTrunkOpen && (policeMode==Patrol||policeMode==ReturnPatrol)){
            policeSpeed=0;return;
        }
        // Finish a parking manoeuvre before responding to a new case.
        // On interruption the patrol reverses the same checked path to the
        // road, so it never jumps to a distant point on its route.
        if(patrolRestState>=2){
            if(policeMode!=Patrol && patrolRestState!=4)patrolRestState=4;
            if(patrolRestState==3){
                policeSpeed=0;
                patrolRestTime-=dt;
                if(patrolRestTime<=0)patrolRestState=4;
                return;
            }
            bool entering=patrolRestState==2;
            float t=std::clamp(patrolRestProgress+(entering?dt:-dt)/3.f,0.f,1.f);
            CityPoint q=spur(patrolRestSlot,patrolRestRoad,t,false);
            CityPoint ahead=spur(patrolRestSlot,patrolRestRoad,std::min(1.f,t+.01f),false);
            float a=cityYaw(ahead-q);
            if(t>=.999f)a=slotYaw(patrolRestSlot);
            if(clear(q,-1,true,a)){
                float moved=cityLength(q-policePos);
                policePos=q;policeYaw=a;patrolRestProgress=t;
                policeSpeed=dt>0?moved/dt:0;
                if(entering && t>=1.f){
                    patrolRestState=3;patrolRestTime=22.f+random()*14.f;policeSpeed=0;
                }else if(!entering && t<=0.f){
                    policeS=patrolRestRoad;policeAvoidance=RoadAvoidance{};
                    patrolRestState=0;patrolRestSlot=-1;patrolDriveTime=0;policeSpeed=0;
                }
                patrolRestBlocked=0;
            }else {
                policeSpeed=0;patrolRestBlocked+=dt;
                // Abort an obstructed entry and retrace the checked spur.
                if(entering && patrolRestBlocked>1.5f){patrolRestState=4;patrolRestBlocked=0;}
            }
            return;
        }
        if(policeMode!=Patrol && patrolRestState==1){
            patrolRestState=0;patrolRestSlot=-1;
        }
        if(policeMode==Patrol){
            patrolDriveTime+=dt;
            if(patrolRestState==0 && patrolDriveTime>=25.f){
                float best=1e9f;int slot=-1;
                for(int i=0;i<6;i++)if(freeSlot(i,-1)){
                    float start=road.wrap(slotRoad(i)-8.f),d=road.ahead(policeS,start);
                    if(d>8.f && d<best){best=d;slot=i;}
                }
                if(slot>=0){
                    patrolRestSlot=slot;patrolRestRoad=road.wrap(slotRoad(slot)-8.f);
                    patrolRestState=1;
                }
            }
        }
        if(caseCar>=0 && policeMode==Chase){
            auto &c=cars[caseCar];c.timer+=dt;
            // Outcomes are selected once when the chase starts.
            if(c.timer>(chaseOutcome==1?8.f:12.f)){
                c.offender=false;c.timer=0;
                if(chaseOutcome==2){caseCar=-1;policeMode=ReturnPatrol;}
                else {c.damaged=chaseOutcome==1;policeMode=Approach;}
            }
        }
        // After a player pursuit the patrol may be far from its route.
        // Rejoin with checked short movements instead of snapping to it.
        if(policeMode==ReturnPatrol){
            auto route=[&](float d){return road.at(d);};
            CityPoint target=RoadAvoidance::point(route,policeS,policeAvoidance.offset);
            CityPoint delta=target-policePos;
            float distance=cityLength(delta);
            if(distance>.02f){
                CityPoint direction=cityUnit(delta);bool moved=false;
                for(float angle:{0.f,.45f,-.45f,.85f,-.85f}){
                    float co=std::cos(angle),si=std::sin(angle);
                    CityPoint v={direction.x*co-direction.z*si,direction.x*si+direction.z*co};
                    float pace=std::min(distance,2.4f*dt);
                    CityPoint q=policePos+v*pace;float a=cityYaw(v);
                    if(clear(q,-1,true,a)){
                        policePos=q;policeYaw=a;policeSpeed=dt>0?pace/dt:0;moved=true;break;
                    }
                }
                if(!moved)policeSpeed=0;
                return;
            }
        }
        if(policeMode!=Patrol && policeMode!=Chase && policeMode!=Approach &&
           policeMode!=Transport && policeMode!=ReturnPatrol)policeSpeed=0;
        if(policeMode==Patrol || policeMode==Chase || policeMode==Approach ||
           policeMode==Transport || policeMode==ReturnPatrol){
            float targetS=policeS;
            if(policeMode==Transport)targetS=road.nearest(stationRoad);
            if(policeMode==ReturnPatrol)targetS=road.nearest({2.35f,30});
            if(caseCar>=0&&(policeMode==Chase||policeMode==Approach)){
                auto &c=cars[caseCar];
                if(c.mode==StopWait)targetS=road.wrap(slotRoad(c.slot)-6);
                else targetS=road.wrap(c.s-10);
            }
            float distance=road.ahead(policeS,targetS);
            float v=policeMode==Chase?11.f:policeMode==Transport?7.f:5.8f;
            if(policeMode==Patrol && patrolRestState==1){
                distance=road.ahead(policeS,patrolRestRoad);
                v=std::min(v,distance/std::max(dt,.001f));
            }else if(policeMode==Patrol)targetS=road.wrap(policeS+v*dt);
            else v=std::min(v,std::max(0.f,distance/std::max(dt,.001f)));
            float stop=signal(road.at(policeS),cityYaw(road.tangent(policeS)));
            if(std::isfinite(stop)&&policeMode!=Chase)v=std::min(v,std::sqrt(std::max(0.f,7*stop)));
            float d=std::min(v*dt,11.f*dt);
            auto path=[&](float s){return road.at(s);};
            auto free=[&](CityPoint q,float a,float t=0.f){
                if constexpr(std::is_invocable_v<Clear,CityPoint,int,bool,float,float>)return clear(q,-1,true,a,t);
                else return clear(q,-1,true,a);
            };
            v=policeAvoidance.safeSpeed(path,free,policeS,v,dt);
            d=std::min(d,v*dt);
            float moved=policeAvoidance.advance(path,free,policeS,d,dt,policePos,policeYaw);
            policeS=road.wrap(policeS+moved);
            policeSpeed=dt>0?moved/dt:0;
            if(policeMode==Patrol && patrolRestState==1 && road.ahead(policeS,patrolRestRoad)<.05f){
                bool ok=std::abs(policeAvoidance.offset)<.10f;
                CityPoint previous=policePos;
                for(int i=1;i<=32 && ok;i++){
                    float t=float(i)/32;
                    CityPoint q=spur(patrolRestSlot,patrolRestRoad,t,false);
                    float a=cityYaw(q-previous);
                    if(i==32)a=slotYaw(patrolRestSlot);
                    if(!clear(q,-1,true,a))ok=false;
                    previous=q;
                }
                if(ok){patrolRestState=2;patrolRestProgress=patrolRestBlocked=0;policeSpeed=0;}
                else{patrolRestState=0;patrolRestSlot=-1;patrolDriveTime=15.f;}
            }
            if(policeMode==Approach&&caseCar>=0&&cars[caseCar].mode==StopWait&&distance<.25f){
                policeMode=EscortBack;policeTimer=0;escortStage=0;officer=policePos;officerVisible=true;
                officerVisibleMode=1;policeDoor=1;
            }
            if(policeMode==Transport&&distance<.25f){policeMode=Station;policeTimer=0;
                officer=policePos;officerVisible=true;officerVisibleMode=1;policeDoor=1;}
            if(policeMode==ReturnPatrol&&distance<.25f)policeMode=Patrol;
        }
        if(policeMode==EscortBack&&caseCar>=0){
            auto &c=cars[caseCar];auto &p=people[caseCar*2];policeTimer+=dt;
            CityPoint patrolDoor=policePos+CityPoint{std::cos(policeYaw),std::sin(policeYaw)}*1.35f;
            if(escortStage==0){
                auto offset=driverDoorOffset(c.yaw);
                if(move(officer,c.pos+CityPoint{offset.x,offset.z},dt*2,officerYaw)){escortStage=1;policeTimer=0;}
            }else if(escortStage==1){
                p.visible=1;
                bool arrived=move(officer,patrolDoor,dt*1.65f,officerYaw);
                float a=p.yaw;move(p.pos,officer,dt*1.65f,a);p.yaw=a;
                if(arrived&&cityLength(p.pos-patrolDoor)<.65f){escortStage=2;policeTimer=0;}
            }else if(policeTimer>.9f){
                p.visible=3;officerVisible=false;policeDoor=0;policeMode=Transport;policeTimer=0;
            }
        }else if(policeMode==Station && caseCar>=0){
            auto &c=cars[caseCar];auto &p=people[caseCar*2];policeTimer+=dt;
            if(policeTimer<4){
                move(officer,stationDoor,dt*2,officerYaw);p.visible=1;
                float a=p.yaw;move(p.pos,officer,dt*1.7f,a);p.yaw=a;
            }else if(policeTimer<9){p.visible=2;p.pos={190,2.7f};officerVisible=false;policeDoor=0;}
            else {
                if(c.damaged){
                    p.visible=2;p.pos={190,2.7f};c.mode=Processing;
                    caseCar=-1;policeMode=ReturnPatrol;officerVisible=false;policeDoor=0;policeTimer=0;return;
                }
                p.visible=1;p.pos=stationDoor;c.mode=ReturnWalk;c.footNext=0;
                c.foot={stationDoor,{-6.2f,56.f},{-6.2f,-7.f},{6.2f,-7.f},{6.2f,5.5f},{13,5.5f}, {25,5.1f}};
                // Return to the parked vehicle using the sidewalk network.
                auto tail=std::vector<CityPoint>{ {6.2f,5.5f},door(c.slot) };
                if(c.slot>=3)tail={{6.2f,-7.f},{-6.2f,-7.f},{-6.2f,slots[c.slot].z},door(c.slot)};
                c.foot={stationDoor,{-6.2f,56.f}};
                if(c.slot>=3)c.foot.push_back({-6.2f,slots[c.slot].z});
                else {c.foot.push_back({-6.2f,-7.f});c.foot.push_back({6.2f,-7.f});c.foot.push_back({6.2f,slots[c.slot].z});}
                c.foot.push_back(door(c.slot));
                caseCar=-1;policeMode=ReturnPatrol;officerVisible=false;policeDoor=0;policeTimer=0;
            }
        }
    }
    bool overlap(CityPoint q,bool car,float yaw,int ignore,float future=0)const{
        auto hit=[&](CityPoint p,bool otherCar,float a){
            CityPoint d=p-q;
            if(!car&&!otherCar)return cityLength(d)<.62f;
            if(car&&otherCar){
                CityPoint r{std::cos(yaw),std::sin(yaw)},f=cityForward(yaw);
                CityPoint rr{std::cos(a),std::sin(a)},ff=cityForward(a);
                auto dot=[](CityPoint x,CityPoint y){return x.x*y.x+x.z*y.z;};
                for(auto axis:{r,f,rr,ff})if(std::abs(dot(d,axis))>=
                    1.08f*std::abs(dot(r,axis))+2.4f*std::abs(dot(f,axis))+
                    1.08f*std::abs(dot(rr,axis))+2.4f*std::abs(dot(ff,axis)))return false;
                return true;
            }
            CityPoint cp=car?q:p,pp=car?p:q;float angle=car?yaw:a;
            float dx=pp.x-cp.x,dz=pp.z-cp.z;
            return std::abs(dx*std::cos(angle)+dz*std::sin(angle))<1.38f &&
                   std::abs(dx*std::sin(angle)-dz*std::cos(angle))<2.70f;
        };
        auto projected=[&](CityPoint pos,float s,float speed,const RoadAvoidance &avoid){
            if(future<=0 || speed<=0)return pos;
            auto path=[&](float d){return road.at(d);};
            return RoadAvoidance::point(path,s+speed*std::min(future,4.f),avoid.offset);
        };
        for(int i=0;i<N;i++)if(i!=ignore && !(ignore==-3&&i==towCar&&towMode>=TowLoad)){
            const auto &c=cars[i];
            CityPoint p=c.mode==Drive?projected(c.pos,c.s,c.speed,c.avoidance):c.pos;
            if(hit(p,true,c.yaw))return true;
        }
        CityPoint pp=projected(policePos,policeS,(playerControl || (externalPatrol && !patrolOnRoad))?0.f:policeSpeed,policeAvoidance);
        if(ignore!=-1 && hit(pp,true,policeYaw))return true;
        for(int i=0;i<People;i++)if(i/2!=ignore && people[i].visible==1 && hit(people[i].pos,false,0))return true;
        if(ignore!=-1 && officerVisible && hit(officer,false,0))return true;
        if(towMode!=TowIdle&&ignore!=-3){
            CityPoint f=cityForward(towYaw);
            if(hit(towPos+f*1.1f,true,towYaw)||hit(towPos-f*1.3f,true,towYaw))return true;
        }
        return false;
    }
};
}
