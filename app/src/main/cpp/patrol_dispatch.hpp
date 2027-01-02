#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <limits>
namespace district {
enum class Responder : int { None=-1, Street=0, City=1, Booth=2, Station=3 };
// An officer already on foot near a stopped car can approach directly.
inline bool nearbyFootOfficer(bool onFoot,float distance){
    return onFoot && std::isfinite(distance) && distance>=0.f && distance<=12.f;
}
// Station security normally stays by its post; explicit contact and backup
// calls have their own dispatch paths and are not restricted by this radius.
inline bool stationGuardWitnessRange(float distance){
    return std::isfinite(distance) && distance>=0.f && distance<=12.f;
}
// Only the two staffed patrol cars have a dedicated driver. Yard cars are parked.
inline Responder patrolCarResponder(int car,bool streetStaffed,bool cityStaffed){
    if(car==6 && streetStaffed)return Responder::Street;
    if(car==27 && cityStaffed)return Responder::City;
    return Responder::None;
}
inline Responder contactedOfficer(int person){
    switch(person){
        case 4:return Responder::Street;
        case 5:return Responder::Booth;
        case 6:return Responder::Station;
        case 13:return Responder::City;
        default:return Responder::None;
    }
}
inline bool contactDialogueReady(bool present,bool onFoot,bool fallen,float distance,
                                 bool inVehicle,float speed){
    return present && onFoot && !fallen && std::isfinite(distance) &&
        distance<=(inVehicle?1.4f:1.45f) && (!inVehicle || std::abs(speed)<.55f);
}
struct WitnessCandidate { bool available=false, witnessed=false; float distance=0; };
// A single incident is owned by exactly one available witness. Ties are stable.
template<size_t N> inline Responder nearestResponderFor(const std::array<WitnessCandidate,N>& candidates) {
    Responder result=Responder::None;
    float best=std::numeric_limits<float>::infinity();
    for(size_t i=0;i<N;i++){
        const auto &c=candidates[i];
        if(c.available && c.witnessed && std::isfinite(c.distance) && c.distance>=0 && c.distance<best){
            best=c.distance;result=static_cast<Responder>(i);
        }
    }
    return result;
}
inline Responder nearestResponder(const std::array<WitnessCandidate,3>& c){return nearestResponderFor(c);}
// A single officer cannot activate a moving patrol car while on foot.
// A staffed night post may keep its beacon on until the officer leaves.
inline bool patrolBeaconAllowed(bool driverSeated,bool responding,bool staffedPost,bool night){
    return (driverSeated && responding) || (night && (driverSeated || staffedPost));
}
// Emergency lights must be visible before a red-light manoeuvre and remain
// on briefly afterwards, even if the response ends immediately.
struct BeaconTiming {
    float onTime=0,hold=0;
    void update(float dt,bool responding,bool redAhead){
        hold=std::max(0.f,hold-dt);
        if(responding && redAhead)hold=6.f;
        if(responding || hold>0)onTime=std::min(1.f,onTime+dt);else onTime=0;
    }
    bool on()const{return onTime>0;}
    bool ready()const{return onTime>=.8f;}
};
struct DriverDoorOffset {float x,z;};
// Every car in the district is left-hand drive. Back is measured from the
// front seat towards the rear, in the vehicle's local coordinates.
inline DriverDoorOffset driverDoorOffset(float yaw){
    return {-1.72f*std::cos(yaw)-.22f*std::sin(yaw),
            -1.72f*std::sin(yaw)+.22f*std::cos(yaw)};
}
// Track displacement over time so a blocked patrol can reverse and try
// another steering direction without oscillating on every frame.
struct DriveRecovery {
    float elapsed=0,anchorX=0,anchorZ=0,reverse=0;
    int attempts=0;
    bool anchored=false;
    void update(float x,float z,float dt){
        if(!anchored){anchorX=x;anchorZ=z;anchored=true;}
        elapsed+=dt;reverse=std::max(0.f,reverse-dt);
        if(elapsed<2.5f)return;
        float moved=std::hypot(x-anchorX,z-anchorZ);
        if(moved<1.6f){attempts=std::min(6,attempts+1);reverse=1.5f;}
        else if(moved>4.f){attempts=0;}
        anchorX=x;anchorZ=z;elapsed=0;
    }
    void reset(){*this=DriveRecovery{};}
};
// Measure improvement toward a stable goal. A patrol moving back and forth
// can cover several metres without getting any closer to its destination.
struct GoalProgressWatch {
    enum Result { Pending, Progress, Stalled };
    float elapsed=0,best=0,checkpoint=0,goalX=0,goalZ=0;
    bool active=false;
    void reset(){*this=GoalProgressWatch{};}
    Result tick(float x,float z,float tx,float tz,float dt){
        if(!std::isfinite(x)||!std::isfinite(z)||!std::isfinite(tx)||!std::isfinite(tz)||dt<=0)return Pending;
        float distance=std::hypot(tx-x,tz-z);
        if(!active || std::hypot(tx-goalX,tz-goalZ)>8.f){
            active=true;elapsed=0;goalX=tx;goalZ=tz;best=checkpoint=distance;
        }
        best=std::min(best,distance);elapsed+=dt;
        if(elapsed<3.f)return Pending;
        Result result=checkpoint-best>=1.2f?Progress:Stalled;
        checkpoint=best;elapsed=0;return result;
    }
};
inline double fuelBurn(double metres,float throttle,float speedRatio,float seconds){
    return std::abs(metres)*(.0030+.0018*std::clamp(throttle,0.f,1.f)
        +.00075*std::clamp(speedRatio,0.f,1.f))+(18.0/3600.0)*std::max(0.f,seconds);
}
struct SeatPosition {float side,back;};
inline constexpr SeatPosition seatPosition(int seat){
    constexpr SeatPosition positions[]={{-.38f,.22f},{.38f,.22f},{-.38f,.98f},{.38f,.98f}};
    return positions[seat>=0&&seat<4?seat:0];
}
inline constexpr int seatDoorSide(int seat){return seat==0||seat==2?-1:1;}
inline constexpr float seatDoorBack(int seat){return seat>=2?.98f:.22f;}
}
