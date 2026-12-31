#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
namespace district {
inline int signalPhase(float time,bool cross) {
    float t=std::fmod(std::max(0.f,time),24.f);
    return cross ? (t<12.f?0:t<22.f?2:1) : (t<10.f?2:t<12.f?1:0);
}
struct StopApproach {float distance=std::numeric_limits<float>::infinity(); bool cross=false;};
inline StopApproach stopApproach(float x,float z,float yaw) {
    float dx=std::sin(yaw),dz=-std::cos(yaw);
    auto result=[](float d,bool cross)->StopApproach{
        if(d<0 || d>28)return {};
        return {std::max(0.f,d-2.25f),cross};
    };
    if(x>=0 && x<=5 && dz<-.75f && z>-9.5f)return result((z+9.5f)/-dz,false);
    if(x<=0 && x>=-5 && dz>.75f && z<-18.5f)return result((-18.5f-z)/dz,false);
    if(z>=-14 && z<=-10 && dx>.75f && x<-5.5f)return result((-5.5f-x)/dx,true);
    if(z>=-18 && z<=-14 && dx<-.75f && x>5.5f)return result((x-5.5f)/-dx,true);
    return {};
}
// Front-bumper sweep over the painted line. Only forward travel is penalized.
inline int crossedRedStop(float ox,float oz,float nx,float nz,float yaw,float time) {
    float dx=std::sin(yaw)*2.25f,dz=-std::cos(yaw)*2.25f;
    ox+=dx;nx+=dx;oz+=dz;nz+=dz;
    if(nx>=0&&nx<=5&&oz>-9.5f&&nz<=-9.5f&&signalPhase(time,false)==0)return 1;
    if(nx<=0&&nx>=-5&&oz<-18.5f&&nz>=-18.5f&&signalPhase(time,false)==0)return 1;
    if(nz>=-14&&nz<=-10&&ox<-5.5f&&nx>=-5.5f&&signalPhase(time,true)==0)return 1;
    if(nz>=-18&&nz<=-14&&ox>5.5f&&nx<=5.5f&&signalPhase(time,true)==0)return 1;
    return 0;
}
}
