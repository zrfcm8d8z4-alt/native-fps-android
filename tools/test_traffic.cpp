#include "../app/src/main/cpp/city_life.hpp"
#include "../app/src/main/cpp/traffic_path.hpp"
#include "../app/src/main/cpp/traffic_rules.hpp"
#include <cassert>
#include <cstdio>
using namespace district;

static bool overlap(CityPoint p,float a,CityPoint q,float b){
    CityPoint r{std::cos(a),std::sin(a)},f=cityForward(a);
    CityPoint rr{std::cos(b),std::sin(b)},ff=cityForward(b),d=q-p;
    auto dot=[](CityPoint x,CityPoint y){return x.x*y.x+x.z*y.z;};
    for(auto axis:{r,f,rr,ff})
        if(std::abs(dot(d,axis))>=1.08f*(std::abs(dot(r,axis))+std::abs(dot(rr,axis)))
           +2.4f*(std::abs(dot(f,axis))+std::abs(dot(ff,axis))))return false;
    return true;
}
int main(){
    // Passing is available on actual district links, away from junctions.
    assert(passingAllowed({-70.f,-11.65f},{1,0}));
    assert(passingAllowed({-282.35f,-84.f},{0,-1}));
    assert(!passingAllowed({-140.f,-11.65f},{1,0}));
    assert(!passingAllowed({-70.f,-7.f},{1,0}));
    assert(!passingAllowed({-210.f,-84.f},{0,-1}));
    TrafficPath main,cross(true);CityRoad city;
    for(auto path:{&main,&cross}){
        for(float s=0;s<path->total();s+=.5f){
            auto a=path->at(s),b=path->at(s+path->total());
            assert(std::hypot(a.x-b.x,a.z-b.z)<.002f);
            assert(std::isfinite(a.yaw));
        }
    }
    auto straight=[](float d){return CityPoint{2.35f,40-d};};
    // A stationary car is passed with a full-size footprint.
    for(float dt:{1.f/30,1.f/60}){
        RoadAvoidance a;CityPoint p=straight(0);float yaw=0,s=0;
        auto clear=[](CityPoint q,float angle,float){
            return !overlap(q,angle,{2.35f,21.f},0);
        };
        for(int k=0;k<int(18/dt);k++){
            float v=a.safeSpeed(straight,clear,s,6,dt);
            s+=a.advance(straight,clear,s,v*dt,dt,p,yaw);
            assert(!overlap(p,yaw,{2.35f,21.f},0));
        }
        std::printf("pass dt %.4f distance %.2f offset %.2f\n",dt,s,a.offset);
        assert(s>65 && std::abs(a.offset)<.02f);
    }
    // Moving leaders are projected during planning; no unnecessary stop.
    {
        RoadAvoidance a;CityPoint p=straight(0);float yaw=0,s=0,dt=1.f/60,time=0;
        for(int k=0;k<600;k++,time+=dt){
            auto clear=[&](CityPoint q,float angle,float future){
                return !overlap(q,angle,{2.35f,32.f-6.f*(time+future)},0);
            };
            float v=a.safeSpeed(straight,clear,s,6,dt);
            s+=a.advance(straight,clear,s,v*dt,dt,p,yaw);
            assert(!overlap(p,yaw,{2.35f,32.f-6.f*time},0));
        }
        assert(s>55);
    }
    // If the opposite lane is occupied, wait and resume after it clears.
    {
        RoadAvoidance a;CityPoint p=straight(0);float yaw=0,s=0,dt=1.f/60,time=0;
        for(int k=0;k<1800;k++,time+=dt){
            auto clear=[&](CityPoint q,float angle,float future){
                return !overlap(q,angle,{2.35f,21.f},0)
                    && (time+future>8.f || !overlap(q,angle,{-2.35f,20.f},3.14159265f));
            };
            float v=a.safeSpeed(straight,clear,s,6,dt);
            s+=a.advance(straight,clear,s,v*dt,dt,p,yaw);
            assert(!overlap(p,yaw,{2.35f,21.f},0));
            if(time<8)assert(!overlap(p,yaw,{-2.35f,20.f},3.14159265f));
        }
        assert(s>55);
    }
    // Stop-line distance remains finite only on the approach.
    auto stop=stopApproach(2.35f,-2.f,0);
    assert(std::abs(stop.distance-1.85f)<.001f);
    assert(signalPhase(13,stop.cross)==0 && signalPhase(1,stop.cross)==2);
    // A streamed junction has a stop line before its crosswalk.
    auto ext=districtStop(-120.f,-11.65f,-1.57079632679f);
    assert(ext.tile==1 && std::abs(ext.distance-3.5f)<.01f);
    assert(districtStop(-140.f,-14.f,0).tile<0);
    StopHold hold;
    assert(hold.limit(.02f,ext,5,false)>0 && !hold.passed);
    DistrictStop atLine{1,0};
    for(int i=0;i<49;i++)assert(hold.limit(.02f,atLine,0,false)==0);
    assert(!hold.passed);
    for(int i=0;i<3;i++)hold.limit(.02f,atLine,0,false);
    assert(hold.passed && std::isinf(hold.limit(.02f,atLine,0,false)));
    assert(hold.limit(.02f,atLine,0,true)==0);
    assert(std::isinf(hold.limit(.02f,{},0,false)) && !hold.passed);

    // Conflicting approaches cannot enter together, and stalled owners yield.
    JunctionGates gates;
    assert(gates.acquire(1,15,-120,-11.65f));
    assert(gates.blocked(1,16) && !gates.acquire(1,16,-140,5));
    float xx=-120,zz=-11.65f;
    auto lookup=[&](int id,float &x,float &z){if(id!=15)return false;x=xx;z=zz;return true;};
    gates.update(1,lookup);
    xx=-140;zz=-14;gates.update(1,lookup);
    xx=-154;gates.update(1,lookup);
    assert(!gates.blocked(1,16) && gates.acquire(1,16,-140,5));
    gates.update(1,lookup); // owner no longer exists
    assert(!gates.blocked(1,15));
    assert(gates.acquire(1,15,-120,-11.65f));
    xx=-120;zz=-11.65f;
    gates.update(16,lookup);
    assert(gates.blocked(1,15) && gates.acquire(1,16,-140,5));
    gates.update(5,lookup);
    assert(!gates.blocked(1,15));

}
