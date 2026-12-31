#pragma once
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>
namespace district {
struct TrafficPoint {float x,z,yaw;};
struct TrafficPath {
    std::vector<std::pair<float,float>> points;
    std::vector<float> length;
    TrafficPath(bool cross=false){
        auto add=[&](float x,float z){
            if(!points.empty()&&std::hypot(x-points.back().first,z-points.back().second)<.0001f)return;
            float d=points.empty()?0.f:length.back()+std::hypot(x-points.back().first,z-points.back().second);
            points.emplace_back(x,z);length.push_back(d);
        };
        auto line=[&](float x,float z,float u,float v){
            for(int i=0;i<=100;i++){float t=i/100.f;add(x+(u-x)*t,z+(v-z)*t);}
        };
        auto curve=[&](float x,float z,float a,float b,float c,float d,float u,float v){
            for(int i=0;i<=80;i++){float t=i/80.f,q=1-t;add(q*q*q*x+3*q*q*t*a+3*q*t*t*c+t*t*t*u,q*q*q*z+3*q*q*t*b+3*q*t*t*d+t*t*t*v);}
        };
        if(cross){
            // Two independent right-hand lanes on the cross street.
            line(-52,-11.65f,52,-11.65f);
            curve(52,-11.65f,55.15f,-11.65f,55.15f,-16.35f,52,-16.35f);
            line(52,-16.35f,-52,-16.35f);
            curve(-52,-16.35f,-55.15f,-16.35f,-55.15f,-11.65f,-52,-11.65f);
            return;
        }
        constexpr float r=8.2f, start=.34f, end=2.1f-6.283185307f;
        float ax=r*std::cos(start),az=-45+r*std::sin(start);
        float bx=r*std::cos(end),bz=-45+r*std::sin(end);
        line(2.35f,40,2.35f,-30);
        curve(2.35f,-30,2.35f,-35.4f,ax-.36f,az+.98f,ax,az);
        for(int i=1;i<=360;i++){float a=start+(end-start)*i/360.f;add(r*std::cos(a),-45+r*std::sin(a));}
        curve(bx,bz,bx+2.6f,bz+1.52f,-2.35f,-34.2f,-2.35f,-30);
        line(-2.35f,-30,-2.35f,40);
        curve(-2.35f,40,-2.35f,44.5f,2.35f,44.5f,2.35f,40);
    }
    float total()const{return length.back();}
    TrafficPoint at(float s)const{
        s=std::fmod(s,total());if(s<0)s+=total();
        auto it=std::upper_bound(length.begin(),length.end(),s);
        int i=std::clamp(int(it-length.begin()),1,int(points.size())-1);
        float t=(s-length[i-1])/(length[i]-length[i-1]);
        auto a=points[i-1],b=points[i];
        return {a.first+(b.first-a.first)*t,a.second+(b.second-a.second)*t,std::atan2(b.first-a.first,-(b.second-a.second))};
    }
    float nearest(float x,float z)const{
        float best=1e20f,dist=0;
        for(size_t i=0;i<points.size();i++){float d=std::hypot(x-points[i].first,z-points[i].second);if(d<best){best=d;dist=length[i];}}
        return dist;
    }
};
}
