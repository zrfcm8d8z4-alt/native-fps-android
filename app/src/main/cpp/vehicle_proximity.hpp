#pragma once
#include <cmath>

namespace district {
// Broad-phase circle rejects distant vehicles before evaluating their rotation.
inline bool vehicleContains(float x,float z,float cx,float cz,float yaw,float halfWidth,float halfLength){
    float dx=x-cx,dz=z-cz;
    if(dx*dx+dz*dz>halfWidth*halfWidth+halfLength*halfLength+.0001f)return false;
    float c=std::cos(yaw),s=std::sin(yaw);
    return std::abs(dx*c+dz*s)<halfWidth && std::abs(dx*s-dz*c)<halfLength;
}
}
