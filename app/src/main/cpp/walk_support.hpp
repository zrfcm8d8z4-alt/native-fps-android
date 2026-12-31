#pragma once
#include <algorithm>
namespace district {
// Matches the sloped concrete apron in build_scene.py.
inline float boothRampHeight(float x,float z) {
    if(x < -65.85f || x > -63.75f || z < 53.65f || z > 53.95f)return 0.f;
    float t=std::clamp((z-53.65f)/.30f,0.f,1.f);
    return .015f+(.24f-.015f)*t;
}
constexpr float guardHomeX=-64.18f, guardHomeZ=55.8f, boothLaneX=-64.85f;
}
