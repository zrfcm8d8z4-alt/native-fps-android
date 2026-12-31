#include "../app/src/main/cpp/street_poles.hpp"
#include "../app/src/main/cpp/station.hpp"
#include "../app/src/main/cpp/walk_support.hpp"
#include "../app/src/main/cpp/traffic_rules.hpp"
#include "../app/src/main/cpp/vehicle_surface.hpp"
#include <cassert>
#include <iostream>
int main(){
    using Surface=district::VehicleSurface;
    assert(Surface::height(0,0)>1.39f && Surface::height(0,0)<1.42f);
    assert(Surface::height(0,-2)>0.75f && Surface::height(0,-2)<.95f);
    assert(Surface::height(1.2f,0)<0);
    assert(Surface::height(0,-.8f)>Surface::height(0,-1.05f));
    assert(Surface::blocks(0,0,1.0f,0));
    assert(!Surface::blocks(0,0,1.55f,0));
    // Walk both ways over both windscreens, with realistic frame distances.
    for(float start:{-2.15f,2.15f,0.f})for(float end:{-2.15f,0.f,2.15f}){
        float z=start,feet=Surface::height(0,z);
        for(int i=1;i<=180;i++){
            float next=start+(end-start)*i/180.f, h=feet;
            assert(Surface::follow(0,z,0,next,feet,0,true,h));
            feet=h;z=next;
        }
        assert(std::abs(feet-Surface::height(0,end))<.001f);
    }
    float step=0;
    assert(!Surface::follow(0,-2.5f,0,-2.2f,0,0,true,step));
    assert(!Surface::follow(0,-1.2f,0,-.9f,.2f,0,false,step));
    assert(Surface::blocks(0,-2.2f,0,0));
    assert(Surface::follow(0,2.28f,0,2.4f,Surface::height(0,2.28f),0,true,step));
    for(float a:{0.f,.7f,1.57f,3.14f}){
        float x=Surface::worldX(.7f,-1.2f,a),z=Surface::worldZ(.7f,-1.2f,a);
        assert(std::abs(Surface::localX(x,z,a)-.7f)<.001f);
        assert(std::abs(Surface::localZ(x,z,a)+1.2f)<.001f);
    }
    assert(std::abs(district::boothRampHeight(-64.85f,53.8f)-.1275f)<.0001f);
    assert(district::boothRampHeight(-64.85f,53.5f)==0);
    assert(std::abs(district::guardHomeX-district::boothLaneX)>.54f);
    using namespace district;
    assert(signalPhase(0,false)==2 && signalPhase(0,true)==0);
    assert(signalPhase(10,false)==1 && signalPhase(12,false)==0);
    assert(signalPhase(12,true)==2 && signalPhase(22,true)==1);
    auto north=stopApproach(2.35f,-1.6f,0.f);
    assert(!north.cross && std::abs(north.distance-2.25f)<.001f);
    auto east=stopApproach(-12.9f,-11.65f,1.5707963f);
    assert(east.cross && std::abs(east.distance-2.25f)<.001f);
    assert(crossedRedStop(2,-3.7f,2,-4.1f,0,13)==1);
    assert(crossedRedStop(2,-3.7f,2,-4.1f,0,3)==0);
    assert(crossedRedStop(-10.9f,-11.65f,-10.5f,-11.65f,1.5707963f,3)==1);
    assert(crossedRedStop(2,-12,2,-13,0,13)==0);
    auto poles=district::streetPoles();
    assert(poles.size()==19);
    auto p=poles[0];
    // Fast crossing cannot tunnel through a narrow standing pole.
    assert(district::poleTravel(p,p.x-5,p.z,10,0,.32f)<.5f);
    assert(district::poleTravel(p,p.x-5,p.z+2,10,0,.32f)==1);
    // Touching actors can back away, but cannot move deeper into the collider.
    assert(district::poleTravel(p,p.x-.3f,p.z,-1,0,.32f)==1);
    assert(district::poleTravel(p,p.x-.3f,p.z,1,0,.32f)==0);
    p.falling=true;p.angle=1.5707963f;p.dx=1;p.dz=0;
    assert(district::poleTravel(p,p.x+3,p.z-2,0,4,.32f)<1);
    assert(district::poleTravel(p,p.x+p.height,p.z-2,0,4,1.f)<1);
    assert(district::poleLowPoint(p,0)<=0);
    p.angle=.1f;
    assert(district::poleTravel(p,p.x-2,p.z,4,0,1.f)==1);
    assert(district::poleTravel(p,p.x-2,p.z-2,0,4,.32f)==1);
    assert(district::stationPrompt(190,-3,10)==0);
    assert(district::stationPrompt(190,3,1)==0);
    assert(district::stationPrompt(190,3,0)==11);
    assert(district::stationPrompt(193.5f,1.6f,0)==4);
    assert(district::stationPrompt(186,2,0)==0);
    assert(district::stationPrompt(193.75f,3.1f,0)==12);
    double money=1500;bool due=true;
    assert(!district::payStationFine(4,money,due) && money==1500 && due);
    money=999;
    assert(!district::payStationFine(11,money,due) && money==999 && due);
    money=1000;
    assert(district::payStationFine(11,money,due) && money==0 && !due);
    money=1500;
    assert(!district::payStationFine(11,money,due) && money==1500);
    std::cout<<"Pole sweeps and station payment checks passed.\n";
}

