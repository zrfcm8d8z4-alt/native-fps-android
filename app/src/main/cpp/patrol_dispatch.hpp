#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <limits>
namespace district {
enum class Responder : int { None=-1, Street=0, City=1, Booth=2 };
struct WitnessCandidate { bool available=false, witnessed=false; float distance=0; };
// A single incident is owned by exactly one available witness. Ties are stable.
inline Responder nearestResponder(const std::array<WitnessCandidate,3>& candidates) {
    Responder result=Responder::None;
    float best=std::numeric_limits<float>::infinity();
    for(int i=0;i<3;i++){
        const auto &c=candidates[i];
        if(c.available && c.witnessed && std::isfinite(c.distance) && c.distance>=0 && c.distance<best){
            best=c.distance;result=static_cast<Responder>(i);
        }
    }
    return result;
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
struct SeatPosition {float side,back;};
inline constexpr SeatPosition seatPosition(int seat){
    constexpr SeatPosition positions[]={{-.38f,.22f},{.38f,.22f},{-.38f,.98f},{.38f,.98f}};
    return positions[seat>=0&&seat<4?seat:0];
}
inline constexpr int seatDoorSide(int seat){return seat==0||seat==2?-1:1;}
inline constexpr float seatDoorBack(int seat){return seat>=2?.98f:.22f;}
}
