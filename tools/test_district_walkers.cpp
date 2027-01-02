#include "../app/src/main/cpp/district_walkers.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
using district::DistrictWalkers;
int main(){
    DistrictWalkers w;w.active=w.count;
    for(const auto &p:w.people){
        assert(std::abs(p.dx)+std::abs(p.dz)==1);
        assert(std::abs(std::abs(p.lateral)-5.7f)<.001f);
        assert(p.progress>=10 && p.progress<=60);
        assert(district::worldInside(p.x,p.z,.5f));
    }
    auto before=w.people;
    w.step(0,[](float,float,int){return true;},10000,10000);
    for(int i=0;i<w.count;i++)assert(w.people[i].direction==before[i].direction);
    for(int i=0;i<200;i++)w.step(.02f,[](float,float,int){return false;},10000,10000);
    for(int i=0;i<w.count;i++){
        assert(w.people[i].x==before[i].x && w.people[i].z==before[i].z);
        assert(w.people[i].mode==0);
    }
    bool moved=false;
    for(int t=0;t<5000;t++){
        w.step(.02f,[](float x,float z,int){return district::worldInside(x,z,.5f);},10000,10000);
        for(int i=0;i<w.count;i++){
            const auto &p=w.people[i];
            assert(p.progress>=10 && p.progress<=60);
            assert(std::isfinite(p.yaw) && p.phase>=0 && p.phase<1);
            assert(district::worldInside(p.x,p.z,.5f));
            moved|=std::hypot(p.x-before[i].x,p.z-before[i].z)>1;
        }
    }
    assert(moved);
    // The diagnostic goal follows the active direction and crossing target.
    DistrictWalkers diagnostics;diagnostics.active=1;
    auto &subject=diagnostics.people[0];subject.wait=0;
    auto goal=DistrictWalkers::goal(subject);
    assert(std::abs(goal[0]-(subject.cx+subject.dx*60.f-subject.dz*subject.sideTarget))<.001f);
    diagnostics.step(.05f,[](float,float,int){return false;},10000,10000);
    assert(subject.stopReason==DistrictWalkers::Obstacle && subject.noProgress>0);
    subject.wait=0;
    for(int i=0;i<30;i++)diagnostics.step(.05f,[](float,float,int){return false;},10000,10000);
    assert(subject.attempts>0 && subject.noProgress>1);
    subject.crossing=true;subject.crossTarget=-subject.homeLateral;
    goal=DistrictWalkers::goal(subject);
    assert(std::abs(goal[1]-(subject.cz+subject.dz*subject.progress+subject.dx*subject.crossTarget))<.001f);
    // A narrow obstacle on the centre of a sidewalk can be passed laterally.
    DistrictWalkers detour;detour.active=1;auto start=detour.people[0];bool sidestepped=false;
    for(int tick=0;tick<300;tick++){
        detour.step(.02f,[&](float x,float z,int id){
            if(id!=0)return false;
            float dx=x-start.cx,dz=z-start.cz;
            float along=dx*start.dx+dz*start.dz,side=-dx*start.dz+dz*start.dx;
            return !(along>start.progress+.12f && along<start.progress+3.f &&
                     std::abs(side-start.homeLateral)<.34f);
        },10000,10000);
        sidestepped|=std::abs(detour.people[0].lateral-start.homeLateral)>.3f;
    }
    assert(sidestepped && detour.people[0].progress>start.progress+1.5f);
    // A walker can cross at a marked approach, and waits if the crossing is blocked.
    auto crossingCase=[](bool blocked){
        DistrictWalkers walkers;walkers.active=2;
        for(int i=0;i<walkers.count;i++)if(i!=1){walkers.people[i].x=10000+i;walkers.people[i].z=10000;}
        auto &p=walkers.people[1];p.progress=10;p.direction=-1;p.wait=0;DistrictWalkers::place(p);
        float original=p.homeLateral;bool entered=false,finished=false;
        for(int tick=0;tick<800;tick++){
            walkers.step(.02f,[&](float x,float z,int id){
                if(id!=1)return false;
                float side=-(x-p.cx)*p.dz+(z-p.cz)*p.dx;
                return !blocked || std::abs(side)>1.f;
            },10000,10000);
            entered|=p.crossing;
            finished|=p.homeLateral*original<0;
        }
        assert(entered==!blocked && finished==!blocked);
    };
    crossingCase(false);crossingCase(true);
    w.hit(0,8);assert(w.people[0].injury.fall==30);
    auto fallen=w.people[0];w.step(.05f,[](float,float,int){return true;},10000,10000);
    assert(w.people[0].x==fallen.x&&w.people[0].z==fallen.z);
    for(int i=0;i<601;i++)w.step(.05f,[](float,float,int){return true;},10000,10000);
    assert(!w.people[0].injury.down());
    w.hit(0,20);assert(w.people[0].injury.dead);
    for(int i=0;i<1201;i++)w.step(.05f,[](float,float,int){return true;},10000,10000);
    assert(!w.people[0].injury.down() && w.people[0].injury.generation==1);
    w.hit(-1,20);w.hit(w.count,20);
    float state[1344]{};w.write(state);
    for(int i=0;i<w.count;i++)assert(state[i<18?896+6*i:1100+6*(i-18)]==w.people[i].x);
    std::cout<<"District sidewalk routes, blockage and recovery passed\n";
}
