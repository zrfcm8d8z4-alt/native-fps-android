#pragma once
#include <algorithm>
#include <cmath>
#include <utility>

namespace district {
// Continuous separating-axis test for two oriented vehicle footprints.
// The second vehicle is stationary during this simulation step.
inline float vehicleVehicleTravel(float x,float z,float yaw,float dx,float dz,
                                  float bx,float bz,float byaw,
                                  float hw=1.05f,float hl=2.35f){
    float c=std::cos(yaw),s=std::sin(yaw),bc=std::cos(byaw),bs=std::sin(byaw);
    float rx=x-bx,rz=z-bz,enter=0,leave=1;
    bool overlap=true;
    for(auto axis : {std::pair<float,float>{c,s},{s,-c},{bc,bs},{bs,-bc}}){
        float ax=axis.first,az=axis.second;
        float radius=hw*std::abs(c*ax+s*az)+hl*std::abs(s*ax-c*az)
                    +1.08f*std::abs(bc*ax+bs*az)+2.42f*std::abs(bs*ax-bc*az);
        float origin=rx*ax+rz*az,velocity=dx*ax+dz*az;
        if(std::abs(origin)>radius)overlap=false;
        if(std::abs(velocity)<1e-7f){if(std::abs(origin)>radius)return 1.f;continue;}
        float a=(-radius-origin)/velocity,b=(radius-origin)/velocity;
        if(a>b)std::swap(a,b);
        enter=std::max(enter,a);leave=std::min(leave,b);
        if(enter>leave)return 1.f;
    }
    if(leave<0 || enter>=1 || (overlap && rx*dx+rz*dz>=0))return 1.f;
    return std::max(0.f,enter-.02f);
}
// Fraction of a movement before a pedestrian circle is touched.
inline float personTravel(float x,float z,float dx,float dz,float px,float pz,float radius){
    float ax=x-px,az=z-pz,a=dx*dx+dz*dz;
    if(a<1e-10f)return 1.f;
    float b=ax*dx+az*dz,c=ax*ax+az*az-radius*radius;
    if(b>=0)return 1.f; // Already touching: permit separation.
    if(c<=0)return 0.f;
    float disc=b*b-a*c;
    if(disc<0)return 1.f;
    return std::clamp((-b-std::sqrt(disc))/a-.001f,0.f,1.f);
}
// Sweep a vehicle's oriented footprint against a pedestrian, including
// reversing and lateral approaches. The expanded box is conservative.
inline float vehiclePersonTravel(float x,float z,float yaw,float dx,float dz,float px,float pz){
    float c=std::cos(yaw),s=std::sin(yaw);
    float ax=(px-x)*c+(pz-z)*s,az=-(px-x)*s+(pz-z)*c;
    float vx=-(dx*c+dz*s),vz=dx*s-dz*c;
    constexpr float hw=1.05f+.32f,hl=2.42f+.32f;
    if(std::abs(ax)<hw && std::abs(az)<hl){
        // Permit movement away from an existing overlap.
        if(ax*vx/(hw*hw)+az*vz/(hl*hl)>=0)return 1.f;
        return 0.f;
    }
    float enter=0,leave=1;
    auto slab=[&](float a,float v,float half){
        if(std::abs(v)<1e-7f)return std::abs(a)<=half;
        float l=(-half-a)/v,r=(half-a)/v;if(l>r)std::swap(l,r);
        enter=std::max(enter,l);leave=std::min(leave,r);return enter<=leave;
    };
    if(!slab(ax,vx,hw)||!slab(az,vz,hl)||leave<0||enter>1)return 1.f;
    return std::clamp(enter-.001f,0.f,1.f);
}
// Static overlap tests for traffic planning, including zero displacement.
inline bool vehicleFootprintsOverlap(float x,float z,float a,float bx,float bz,float b){
    float c=std::cos(a),s=std::sin(a),bc=std::cos(b),bs=std::sin(b);
    for(auto axis : {std::pair<float,float>{c,s},{s,-c},{bc,bs},{bs,-bc}}){
        float u=axis.first,v=axis.second;
        float r=1.05f*std::abs(c*u+s*v)+2.35f*std::abs(s*u-c*v)
               +1.08f*std::abs(bc*u+bs*v)+2.42f*std::abs(bs*u-bc*v);
        if(std::abs((x-bx)*u+(z-bz)*v)>r)return false;
    }
    return true;
}
inline bool vehicleContainsPerson(float x,float z,float a,float px,float pz){
    float c=std::cos(a),s=std::sin(a),dx=px-x,dz=pz-z;
    return std::abs(dx*c+dz*s)<=1.37f && std::abs(-dx*s+dz*c)<=2.74f;
}

}
