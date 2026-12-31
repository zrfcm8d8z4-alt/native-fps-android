#pragma once
#include <algorithm>
#include <cmath>

namespace district {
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
    bool onFoot()const{return active && outside()>=.45f;}
};
// Stop steering towards a point once the inspector reaches the window.
// The wider release radius prevents alternating between walking and stopping.
struct ApproachHold {
    bool held=false;
    bool stop(float distance){
        if(held && distance>1.3f)held=false;
        if(!held && distance<=.82f)held=true;
        return held;
    }
    void reset(){held=false;}
};
inline int seatDoorIndex(int seat){return std::clamp(seat,0,3);}
}
