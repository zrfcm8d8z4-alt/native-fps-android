#pragma once
#include <cmath>
#include <algorithm>
namespace district {
struct Motion { float x,z; };
inline Motion stick(float yaw,float side,float forward,float speed) {
    float magnitude=std::hypot(side,forward);
    if(magnitude>1){side/=magnitude;forward/=magnitude;}
    return {(std::cos(yaw)*side+std::sin(yaw)*forward)*speed,
            (std::sin(yaw)*side-std::cos(yaw)*forward)*speed};
}
}
