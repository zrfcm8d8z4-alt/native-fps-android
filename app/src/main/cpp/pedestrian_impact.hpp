#pragma once
#include <algorithm>
#include <cmath>

namespace district {
// Durations are simulation seconds. A fatal injury never transitions to standing.
struct PedestrianImpact {
    static constexpr float knockdownSpeed=1.39f, moderateSpeed=5.56f, fatalSpeed=13.89f;
    static constexpr float respawnDelay=60.f, limpDuration=8.f;
    float fall=0, respawn=0, limp=0;
    bool dead=false;
    unsigned generation=0;
    bool down() const { return fall>0 || dead; }
    bool hit(float speed){
        if(!std::isfinite(speed) || down() || std::abs(speed)<knockdownSpeed)return false;
        speed=std::abs(speed);limp=0;
        if(speed>=fatalSpeed){dead=true;respawn=respawnDelay;fall=0;}
        else fall=speed>=moderateSpeed?30.f:4.f;
        return true;
    }
    // Returns true only when a replacement can safely be placed out of view.
    bool tick(float dt,bool replacementHidden){
        dt=std::max(0.f,dt);
        if(dead){
            respawn=std::max(0.f,respawn-dt);
            if(respawn<=0 && replacementHidden){dead=false;++generation;return true;}
            return false;
        }
        if(fall>0){
            fall=std::max(0.f,fall-dt);
            if(fall==0)limp=limpDuration;
        }else limp=std::max(0.f,limp-dt);
        return false;
    }
    float pose() const { return dead?-1.f:fall; }
};
}
