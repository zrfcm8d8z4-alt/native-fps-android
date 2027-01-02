#pragma once
#include "world_layout.hpp"
#include <array>
#include <algorithm>
#include <cmath>

namespace district {
// Short sidewalk routes in the streamed districts. Each walker owns its progress,
// so a blocked route can be reversed without moving the actor through an obstacle.
struct DistrictWalkers {
    static constexpr int count=18;
    struct Walker {
        float x=0,z=0,yaw=0,phase=0,speed=0,progress=0,wait=0,blocked=0,fall=0;
        float cx=0,cz=0,dx=0,dz=0,lateral=0,pace=0;
        int direction=1,mode=0;
    };
    std::array<Walker,count> people{};
    static float turn(float from,float to,float amount){
        float delta=std::remainder(to-from,6.28318530718f);
        return from+std::clamp(delta,-amount,amount);
    }
    static void place(Walker &p){
        p.x=p.cx+p.dx*p.progress-p.dz*p.lateral;
        p.z=p.cz+p.dz*p.progress+p.dx*p.lateral;
    }
    DistrictWalkers(){
        for(int tile=1;tile<10;tile++){
            auto t=worldTiles[tile];std::array<int,4> links{};int n=0;
            for(int j=0;j<10;j++){
                auto u=worldTiles[j];
                if(std::abs(t.x-u.x)+std::abs(t.z-u.z)!=1)continue;
                if((tile==0&&j!=1)||(j==0&&tile!=1))continue;
                links[n++]=j;
            }
            if(!n)continue;
            for(int slot=0;slot<2;slot++){
                int id=(tile-1)*2+slot;auto &p=people[id];auto u=worldTiles[links[(tile+slot)%n]];
                p.cx=t.x*140.f;p.cz=t.z*140.f-14.f;
                p.dx=float(u.x-t.x);p.dz=float(u.z-t.z);
                p.lateral=slot?5.7f:-5.7f;p.progress=15.f+float((id*17)%40);
                p.direction=slot?-1:1;p.pace=1.05f+float((id*5)%8)*.075f;
                p.yaw=std::atan2(p.dx*p.direction,-p.dz*p.direction);
                p.wait=float(id%5)*.24f;place(p);
            }
        }
    }
    bool blocks(float x,float z,int except=-1)const{
        for(int i=0;i<count;i++)if(i!=except){
            const auto &p=people[i];
            float dx=x-p.x,dz=z-p.z;
            if(std::abs(dx)<.64f && std::abs(dz)<.64f && dx*dx+dz*dz<.64f*.64f)return true;
        }
        return false;
    }
    template<class Clear> void step(float dt,Clear clear){
        dt=std::clamp(dt,0.f,.05f);
        if(dt<=0)return;
        for(int i=0;i<count;i++){
            auto &p=people[i];p.speed=0;
            if(p.fall>0){p.fall=std::max(0.f,p.fall-dt);p.mode=p.fall>0?2:0;continue;}
            if(p.wait>0){p.wait=std::max(0.f,p.wait-dt);p.mode=0;continue;}
            float targetYaw=std::atan2(p.dx*p.direction,-p.dz*p.direction);
            p.yaw=turn(p.yaw,targetYaw,4.f*dt);
            float next=std::clamp(p.progress+p.direction*p.pace*dt,10.f,60.f);
            float x=p.cx+p.dx*next-p.dz*p.lateral,z=p.cz+p.dz*next+p.dx*p.lateral;
            if(next==p.progress){
                p.direction=-p.direction;p.wait=1.5f+float(i%4)*.7f;p.mode=0;p.blocked=0;continue;
            }
            if(!clear(x,z,i)||blocks(x,z,i)){
                p.blocked+=dt;p.mode=0;
                if(p.blocked>=1.2f){p.direction=-p.direction;p.wait=.35f+float(i%3)*.2f;p.blocked=0;}
                continue;
            }
            p.progress=next;p.blocked=0;p.x=x;p.z=z;p.mode=1;p.speed=p.pace;
            p.phase=std::fmod(p.phase+dt*p.pace*.8f,1.f);
        }
    }
    void stagger(int i,float seconds){
        if(i<0||i>=count)return;
        auto &p=people[i];p.fall=std::max(p.fall,seconds);p.mode=2;p.speed=0;
        p.direction=-p.direction;p.blocked=0;
    }
    void write(float *out)const{
        for(int i=0;i<count;i++){
            const auto &p=people[i];int k=896+6*i;
            out[k]=p.x;out[k+1]=p.z;out[k+2]=p.yaw;out[k+3]=p.phase;
            out[k+4]=float(p.mode);out[k+5]=p.speed;
        }
    }
};
}
