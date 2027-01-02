#pragma once
#include <algorithm>
#include <cmath>
namespace district {
struct DebugFrame {
    static constexpr int actors=64, stride=21, boxes=256;
    static constexpr int boxStart=actors*stride+1, length=boxStart+1+boxes*6;
    float *out; int count=0, boxCount=0;
    explicit DebugFrame(float *p):out(p){out[0]=0;out[boxStart]=0;}
    void actor(int id,int type,float x,float z,float yaw,float speed,int state,int car,
               float gx,float gz,float stalled,int attempts,const float *route=nullptr,int points=0){
        if(count>=actors || !std::isfinite(x) || !std::isfinite(z))return;
        float *r=out+1+stride*count++;
        r[0]=id;r[1]=type;r[2]=x;r[3]=z;r[4]=yaw;r[5]=speed;r[6]=state;r[7]=car;
        r[8]=gx;r[9]=gz;r[10]=stalled;r[11]=attempts;
        int n=std::clamp(points,0,4);r[12]=n;
        for(int i=0;i<n*2;i++)r[13+i]=route[i];
        out[0]=count;
    }
    void box(float x,float z,float hx,float hz,float yaw=0,int type=0){
        if(boxCount>=boxes || hx<=0 || hz<=0)return;
        float *r=out+boxStart+1+6*boxCount++;
        r[0]=x;r[1]=z;r[2]=hx;r[3]=hz;r[4]=yaw;r[5]=type;out[boxStart]=boxCount;
    }
};
}
