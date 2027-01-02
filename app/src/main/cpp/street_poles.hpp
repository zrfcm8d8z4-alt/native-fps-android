#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace district {
struct Pole {
    float x,z,height,angle=0,dx=0,dz=1;
    bool falling=false;
};
inline std::array<Pole,19> streetPoles(){
    return {{{-11.25f,-45,5.1f},{-5.75f,-20,5.1f},{-5.75f,9,5.1f},
             {-5.75f,30,5.1f},{-5.75f,44,5.1f},
             {11.25f,-45,5.1f},{5.75f,-20,5.1f},{5.75f,9,5.1f},
             {5.75f,30,5.1f},{5.75f,44,5.1f},
             {-44,55,5.2f},{-12,55,5.2f},{12,55,5.2f},{44,55,5.2f},
             {7.15f,6.5f,5.1f},{5.7f,-6.1f,3.8f},{-5.7f,-22.5f,3.8f},{-8.4f,-9.7f,3.8f},{8.4f,-18.3f,3.8f}}};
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
    if(p.falling && p.angle<1.3f)return 1.f;
    float length=p.falling?p.height*std::sin(p.angle):0.f;
    float reach=radius+.12f+length+std::hypot(dx,dz);
    if(std::hypot(x-p.x,z-p.z)>reach)return 1;
    int samples=int(std::ceil(length/.10f));
    float fraction=1;
    for(int i=0;i<=samples;i++){
        float distance=samples?length*float(i)/samples:0;
        fraction=std::min(fraction,circleTravel(x,z,dx,dz,p.x+p.dx*distance,p.z+p.dz*distance,radius+.12f));
    }
    return fraction;
}
// Lowest point of the rotated shaft and its attached housing, in pivot space.
inline float poleLowPoint(const Pole& p,int index){
    float c=std::cos(p.angle),s=std::sin(p.angle);
    float low=-.09f*s;
    auto corner=[&](float x,float y,float z){
        low=std::min(low,y*c-(x*p.dx+z*p.dz)*s);
    };
    float hx=0,hz=0,w=.25f,d=.16f,bottom=p.height-.20f;
    if(index<10){hx=index<5?.98f:-.98f;w=.56f;}
    else if(index>=15){w=.34f;d=.34f;bottom=2.86f;}
    for(float x:{hx-w,hx+w})for(float z:{hz-d,hz+d})corner(x,bottom,z);
    return low;
}
// Match the static Jolt body. During the fall it is temporarily removed from
// the playable area, and must not be shown at the original upright position.
struct PoleBounds { float x,z,hx,hz,yaw,y,hy; };
inline bool poleCollisionBounds(const Pole& p,int index,float floor,PoleBounds& b){
    if(!p.falling){b={p.x,p.z,.09f,.09f,0,p.height*.5f,p.height*.5f};return true;}
    if(p.angle<1.5707963f)return false;
    float half=p.height*.5f;
    b={p.x+p.dx*half,p.z+p.dz*half,.09f,half,std::atan2(-p.dx,p.dz),
       floor+std::max(0.f,-poleLowPoint(p,index)),.09f};
    return true;
}
}
