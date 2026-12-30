#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace district {
struct Pole {
    float x,z,height,angle=0,dx=0,dz=1;
    bool falling=false;
};
inline std::array<Pole,17> streetPoles(){
    return {{{-11.25f,-45,5.1f},{-5.75f,-20,5.1f},{-5.75f,9,5.1f},
             {-5.75f,30,5.1f},{-5.75f,44,5.1f},
             {11.25f,-45,5.1f},{5.75f,-20,5.1f},{5.75f,9,5.1f},
             {5.75f,30,5.1f},{5.75f,44,5.1f},
             {-44,55,5.2f},{-12,55,5.2f},{12,55,5.2f},{44,55,5.2f},
             {7.15f,6.5f,5.1f},{5.7f,-9.5f,3.8f},{-5.7f,-18.5f,3.8f}}};
}
// Continuous circle sweep; an actor already touching a pole can move away.
inline float circleTravel(float x,float z,float dx,float dz,float cx,float cz,float radius){
    const float len=std::hypot(dx,dz);
    if(len<.000001f)return 1;
    float px=x-cx,pz=z-cz,dot=(px*dx+pz*dz)/len;
    if(dot>=0)return 1;
    float c=px*px+pz*pz-radius*radius;
    if(c<=0)return 0;
    float disc=dot*dot-c;
    return disc<0?1:std::clamp((-dot-std::sqrt(disc)-.01f)/len,0.f,1.f);
}
inline float poleTravel(const Pole& p,float x,float z,float dx,float dz,float radius){
    if(p.falling)return 1.f;
    float reach=radius+.12f+std::hypot(dx,dz);
    if(std::hypot(x-p.x,z-p.z)>reach)return 1;
    // Overlapping circles cover the fallen shaft, including its endpoint.
    int samples=p.angle>1.3f?int(std::ceil(p.height/.10f)):0;
    float fraction=1;
    for(int i=0;i<=samples;i++){
        float distance=samples?p.height*float(i)/samples:0;
        fraction=std::min(fraction,circleTravel(x,z,dx,dz,p.x+p.dx*distance,p.z+p.dz*distance,radius+.12f));
    }
    return fraction;
}
}
