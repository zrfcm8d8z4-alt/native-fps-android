#pragma once
#include "world_layout.hpp"
#include "pedestrian_impact.hpp"
#include <array>
#include <algorithm>
#include <cmath>

namespace district {
// Short sidewalk routes in the streamed districts. Each walker owns its progress,
// so a blocked route can be reversed without moving the actor through an obstacle.
struct DistrictWalkers {
    static constexpr int count=36;
    int active=24;
    enum StopReason { Unknown=0, Waiting=1, Obstacle=2, Fallen=3 };
    struct Walker {
        float x=0,z=0,yaw=0,phase=0,speed=0,progress=0,wait=0,blocked=0,fall=0;
        float noProgress=0;
        float cx=0,cz=0,dx=0,dz=0,lateral=0,homeLateral=0,sideTarget=0,pace=0;
        float crossTarget=0;
        int direction=1,mode=0,stopReason=Unknown,attempts=0;
        bool crossing=false;
        PedestrianImpact injury;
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
    // The same coordinates used by step(), including a crossing in progress.
    static std::array<float,2> goal(const Walker &p){
        float along=p.crossing?p.progress:(p.direction>0?60.f:10.f);
        float side=p.crossing?p.crossTarget:p.sideTarget;
        return {p.cx+p.dx*along-p.dz*side,p.cz+p.dz*along+p.dx*side};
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
            for(int slot=0;slot<4;slot++){
                int id=slot<2?(tile-1)*2+slot:18+(tile-1)*2+slot-2;auto &p=people[id];auto u=worldTiles[links[(tile+slot)%n]];
                p.cx=t.x*140.f;p.cz=t.z*140.f-14.f;
                p.dx=float(u.x-t.x);p.dz=float(u.z-t.z);
                p.lateral=(slot%2)?5.7f:-5.7f;p.homeLateral=p.sideTarget=p.lateral;
                p.progress=15.f+float((id*17)%40);
                p.direction=(slot%2)?-1:1;p.pace=1.05f+float((id*5)%8)*.075f;
                p.yaw=std::atan2(p.dx*p.direction,-p.dz*p.direction);
                p.wait=float(id%5)*.24f;place(p);
            }
        }
    }
    bool blocks(float x,float z,int except=-1)const{
        for(int i=0;i<count && i<active;i++)if(i!=except && !people[i].injury.down()){
            const auto &p=people[i];
            float dx=x-p.x,dz=z-p.z;
            if(std::abs(dx)<.64f && std::abs(dz)<.64f && dx*dx+dz*dz<.64f*.64f)return true;
        }
        return false;
    }
    template<class Clear> void step(float dt,Clear clear,float focusX,float focusZ){
        dt=std::clamp(dt,0.f,.05f);
        if(dt<=0)return;
        for(int i=0;i<count && i<active;i++){
            auto &p=people[i];p.speed=0;p.noProgress+=dt;p.stopReason=Unknown;
            bool hidden=std::hypot(p.x-focusX,p.z-focusZ)>115.f;
            if(p.injury.tick(dt,hidden)){
                p.progress=p.progress<35.f?56.f:14.f;
                p.direction=p.progress<35.f?1:-1;p.crossing=false;p.blocked=0;
                p.wait=.5f;place(p);
            }
            if(p.injury.down()){p.mode=2;p.stopReason=Fallen;continue;}
            float pace=p.pace*(p.injury.limp>0?.55f:1.f);
            if(p.wait>0){p.wait=std::max(0.f,p.wait-dt);p.mode=0;p.stopReason=Waiting;continue;}
            auto at=[&](float along,float side){
                return std::array<float,2>{p.cx+p.dx*along-p.dz*side,p.cz+p.dz*along+p.dx*side};
            };
            auto freeAt=[&](float along,float side){
                auto q=at(along,side);return clear(q[0],q[1],i)&&!blocks(q[0],q[1],i);
            };
            auto moveTo=[&](float along,float side){
                auto q=at(along,side);float mx=q[0]-p.x,mz=q[1]-p.z;
                float moved=std::hypot(mx,mz);
                if(moved>0){
                    p.yaw=turn(p.yaw,std::atan2(mx,-mz),4.f*dt);
                    p.progress=along;p.lateral=side;p.x=q[0];p.z=q[1];p.blocked=0;
                    p.mode=1;p.speed=moved/dt;p.noProgress=0;p.stopReason=Unknown;
                    p.phase=std::fmod(p.phase+moved*.8f,1.f);
                }else p.mode=0;
            };
            float targetYaw=std::atan2(p.dx*p.direction,-p.dz*p.direction);
            if(p.crossing){
                float side=p.lateral+std::clamp(p.crossTarget-p.lateral,-pace*dt,pace*dt);
                if(freeAt(p.progress,side))moveTo(p.progress,side);
                else {
                    p.mode=0;p.stopReason=Obstacle;p.blocked+=dt;
                    if(p.blocked>4.f){p.crossTarget=p.homeLateral;p.blocked=0;++p.attempts;}
                }
                if(std::abs(p.lateral-p.crossTarget)<.001f){
                    p.crossing=false;p.homeLateral=p.sideTarget=p.lateral;
                    p.direction=1;p.wait=.5f;p.blocked=0;
                }
                continue;
            }
            float next=std::clamp(p.progress+p.direction*pace*dt,10.f,60.f);
            if(next==p.progress){
                if(p.direction<0 && p.progress<=10.01f && i%3!=0){
                    bool safe=true;
                    for(int j=1;j<=16;j++){
                        float side=p.lateral+(-p.homeLateral-p.lateral)*j/16.f;
                        if(!freeAt(p.progress,side)){safe=false;break;}
                    }
                    if(safe){p.crossing=true;p.crossTarget=-p.homeLateral;p.blocked=0;continue;}
                    p.blocked+=dt;p.mode=0;p.stopReason=Obstacle;
                    if(p.blocked<4.f)continue;
                }
                p.direction=-p.direction;p.wait=1.5f+float(i%4)*.7f;p.mode=0;p.stopReason=Waiting;p.blocked=0;continue;
            }
            float side=p.lateral+std::clamp(p.sideTarget-p.lateral,-.85f*dt,.85f*dt);
            bool forwardFree=freeAt(next,side);
            if(!forwardFree){
                // Probe both sides within the sidewalk before reversing.
                bool found=false;
                for(float offset:{.52f,-.52f}){
                    float candidate=p.homeLateral+offset;
                    if(freeAt(next,candidate)){
                        float small=p.lateral+std::clamp(candidate-p.lateral,-.85f*dt,.85f*dt);
                        if(freeAt(p.progress,small)){
                            p.sideTarget=candidate;side=small;next=p.progress;found=true;++p.attempts;break;
                        }
                    }
                }
                if(!found){
                    p.blocked+=dt;p.mode=0;p.stopReason=Obstacle;p.yaw=turn(p.yaw,targetYaw,4.f*dt);
                    if(p.blocked>=1.2f){
                        p.direction=-p.direction;p.wait=.35f+float(i%3)*.2f;
                        p.sideTarget=p.homeLateral;p.blocked=0;++p.attempts;
                    }
                    continue;
                }
            }else if(std::abs(p.sideTarget-p.homeLateral)>.01f &&
                      freeAt(next,p.homeLateral) && freeAt(next+p.direction*.8f,p.homeLateral)){
                p.sideTarget=p.homeLateral;
            }
            moveTo(next,side);
            if(p.mode==0)p.yaw=turn(p.yaw,targetYaw,4.f*dt);
        }
    }
    void hit(int i,float speed){
        if(i<0||i>=count||i>=active)return;
        auto &p=people[i];if(!p.injury.hit(speed))return;
        p.mode=2;p.speed=0;p.direction=-p.direction;p.blocked=0;
    }
    void write(float *out)const{
        for(int i=0;i<count;i++){
            const auto &p=people[i];int k=i<18?896+6*i:1100+6*(i-18);
            out[k]=p.x;out[k+1]=p.z;out[k+2]=p.yaw;out[k+3]=p.phase;
            out[k+4]=i<active?float(p.mode):-1.f;out[k+5]=p.speed;
            out[1208+i]=p.injury.pose();
        }
    }
};
}
