#pragma once
#include <algorithm>
#include <cmath>

namespace district {
enum class TrafficBoarding { Blocked, Take, Ride };
inline bool driverExitClear(bool transferring,float distanceFromDoor){
    return !transferring && std::isfinite(distanceFromDoor) && distanceFromDoor>.85f;
}
inline TrafficBoarding trafficBoarding(float speed,bool hasDriver,bool detached,int seat){
    if(seat<0 || seat>3 || !std::isfinite(speed) || (!detached && std::abs(speed)>1.2f))
        return TrafficBoarding::Blocked;
    return hasDriver && seat!=0 ? TrafficBoarding::Ride : TrafficBoarding::Take;
}
// Seat numbers match the left-hand-drive seats used by the renderer.
struct DoorTransfer {
    static constexpr float opening=.32f, crossing=.75f, closing=.32f;
    static constexpr float duration=opening+crossing+closing;
    float elapsed=0;
    bool active=false, entering=false;
    void start(bool enter){elapsed=0;active=true;entering=enter;}
    void cancel(){active=false;elapsed=0;}
    bool tick(float dt){
        if(!active)return false;
        elapsed=std::min(duration,elapsed+std::max(0.f,dt));
        if(elapsed>=duration){active=false;return true;}return false;
    }
    static float smooth(float v){v=std::clamp(v,0.f,1.f);return v*v*(3-2*v);}
    float door()const{
        if(!active)return 0;
        return std::min(smooth(elapsed/opening),smooth((duration-elapsed)/closing));
    }
    // Position from the seat (0) to the outside of its door (1).
    float outside()const{
        float t=smooth((elapsed-opening)/crossing);
        return entering?1-t:t;
    }
    // tick() clears active on the final frame. An exited person remains on foot
    // at that endpoint until the transfer is restarted or cancelled.
    bool onFoot()const{return (active || (!entering && elapsed>=duration)) && outside()>=.45f;}
};
// Stop steering towards a point once the inspector reaches the window.
// The wider release radius prevents alternating between walking and stopping.
struct ApproachHold {
    bool held=false;
    bool stop(float distance,float enter=.82f){
        if(held && distance>1.3f)held=false;
        if(!held && distance<=enter)held=true;
        return held;
    }
    void reset(){held=false;}
};
// A pedestrian occupies space. Aim for a point beside them so pathfinding
// never has to reach the centre of their collision capsule.
struct ConversationPoint { float x,z; };
inline ConversationPoint conversationPoint(float officerX,float officerZ,float playerX,float playerZ){
    float dx=officerX-playerX,dz=officerZ-playerZ,d=std::hypot(dx,dz);
    if(d<.001f)return {playerX+1.05f,playerZ};
    return {playerX+dx/d*1.05f,playerZ+dz/d*1.05f};
}
inline bool conversationRange(float distance){return distance<=1.45f;}
inline bool vehicleConversationReady(float distance,float speed){
    return std::isfinite(distance)&&distance<1.4f&&std::abs(speed)<.55f;
}
inline int seatDoorIndex(int seat){return std::clamp(seat,0,3);}
}
