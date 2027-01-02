#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include "world_layout.hpp"
namespace district {
inline int signalPhase(float time,bool cross) {
    float t=std::fmod(std::max(0.f,time),24.f);
    return cross ? (t<12.f?0:t<22.f?2:1) : (t<10.f?2:t<12.f?1:0);
}
// Stop-controlled approaches in the streamed districts. Coordinates match
// the signs and crosswalks in build_extension.py.
struct DistrictStop {int tile=-1;float distance=INFINITY;};
inline DistrictStop districtStop(float x,float z,float yaw){
    float dx=std::sin(yaw),dz=-std::cos(yaw);
    if(std::max(std::abs(dx),std::abs(dz))<.97f)return {};
    for(int i=1;i<int(worldTiles.size());i++){
        auto t=worldTiles[i];float vx=t.x*140.f-x,vz=t.z*140.f-14.f-z;
        float along=vx*dx+vz*dz,side=-vx*dz+vz*dx;
        if(along>=7.f&&along<=36.f&&std::abs(side)<=4.8f)
            return {i,std::max(0.f,along-16.5f)};
    }
    return {};
}
// A single moving vehicle owns a stop-controlled crossing until it clears it.
// A stalled owner yields its reservation so another approach can proceed.
struct JunctionGates {
    struct Lease {
        int owner=-1, cooldownOwner=-1;
        float x=0,z=0,stalled=0,cooldown=0;
        bool entered=false;
    };
    std::array<Lease,worldTiles.size()> leases{};
    bool blocked(int tile,int id) const {
        if(tile<1 || tile>=int(leases.size()))return false;
        const auto &l=leases[tile];
        return (l.owner>=0 && l.owner!=id) || (l.cooldownOwner==id && l.cooldown>0);
    }
    bool acquire(int tile,int id,float x,float z) {
        if(tile<1 || tile>=int(leases.size()) || blocked(tile,id))return false;
        auto &l=leases[tile];
        if(l.owner==id)return true;
        l.owner=id;l.x=x;l.z=z;l.stalled=0;l.entered=false;
        return true;
    }
    template<class Lookup> void update(float dt,Lookup lookup) {
        dt=std::max(0.f,dt);
        for(int i=1;i<int(leases.size());i++){
            auto &l=leases[i];
            l.cooldown=std::max(0.f,l.cooldown-dt);
            if(l.cooldown==0)l.cooldownOwner=-1;
            if(l.owner<0)continue;
            float x=0,z=0;
            if(!lookup(l.owner,x,z)){l.owner=-1;continue;}
            auto t=worldTiles[i];
            float d=std::hypot(x-t.x*140.f,z-(t.z*140.f-14.f));
            if(d<8.5f)l.entered=true;
            if(d>26.f || (l.entered && d>11.5f)){l.owner=-1;continue;}
            if(std::hypot(x-l.x,z-l.z)>.35f){l.x=x;l.z=z;l.stalled=0;}
            else l.stalled+=dt;
            if(l.stalled>15.f){
                l.cooldownOwner=l.owner;l.cooldown=5.f;l.owner=-1;
            }
        }
    }
};
struct StopHold {
    int tile=-1;float stopped=0;bool passed=false;
    void reset(){*this=StopHold{};}
    float limit(float dt,DistrictStop approach,float speed,bool occupied){
        if(approach.tile<0){reset();return INFINITY;}
        if(tile!=approach.tile){reset();tile=approach.tile;}
        if(!passed){
            if(approach.distance<.16f && std::abs(speed)<.45f)stopped+=std::max(0.f,dt);
            else stopped=0;
            if(stopped>=1.f)passed=true;
        }
        if(passed)return occupied&&approach.distance<5.f?0.f:INFINITY;
        float cap=std::sqrt(std::max(0.f,7.f*approach.distance));
        if(dt>0)cap=std::min(cap,approach.distance/dt);
        return cap;
    }
};
struct StopApproach {float distance=std::numeric_limits<float>::infinity(); bool cross=false;};
inline StopApproach stopApproach(float x,float z,float yaw) {
    float dx=std::sin(yaw),dz=-std::cos(yaw);
    auto result=[](float d,bool cross)->StopApproach{
        if(d<0 || d>28)return {};
        return {std::max(0.f,d-2.25f),cross};
    };
    if(x>=0 && x<=5 && dz<-.75f && z>-6.1f)return result((z+6.1f)/-dz,false);
    if(x<=0 && x>=-5 && dz>.75f && z<-22.5f)return result((-22.5f-z)/dz,false);
    if(z>=-14 && z<=-10 && dx>.75f && x<-8.4f)return result((-8.4f-x)/dx,true);
    if(z>=-18 && z<=-14 && dx<-.75f && x>8.4f)return result((x-8.4f)/-dx,true);
    return {};
}
// Front-bumper sweep over the painted line. Only forward travel is penalized.
inline int crossedRedStop(float ox,float oz,float nx,float nz,float yaw,float time) {
    float dx=std::sin(yaw)*2.25f,dz=-std::cos(yaw)*2.25f;
    ox+=dx;nx+=dx;oz+=dz;nz+=dz;
    if(nx>=0&&nx<=5&&oz>-6.1f&&nz<=-6.1f&&signalPhase(time,false)==0)return 1;
    if(nx<=0&&nx>=-5&&oz<-22.5f&&nz>=-22.5f&&signalPhase(time,false)==0)return 1;
    if(nz>=-14&&nz<=-10&&ox<-8.4f&&nx>=-8.4f&&signalPhase(time,true)==0)return 1;
    if(nz>=-18&&nz<=-14&&ox>8.4f&&nx<=8.4f&&signalPhase(time,true)==0)return 1;
    return 0;
}
}

