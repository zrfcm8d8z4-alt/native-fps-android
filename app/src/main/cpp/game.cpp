#include <jni.h>
#include <android/log.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <memory>
#include <random>
#include <chrono>
#include <queue>
#include <functional>
#include <limits>
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Recast.h>
#include "controls.hpp"
#include "world_layout.hpp"
#include "street_poles.hpp"
#include "station.hpp"
#include "walk_grid.hpp"
#include "spatial_rects.hpp"
#include "walk_support.hpp"
#include "traffic_rules.hpp"
#include "traffic_path.hpp"
#include "city_life.hpp"
#include "patrol_cruise.hpp"
#include "district_walkers.hpp"
#include "vehicle_proximity.hpp"
#include "vehicle_catalog.hpp"
#include "taxi.hpp"
#include "patrol_dispatch.hpp"
#include "vehicle_people.hpp"
#include "pedestrian_impact.hpp"
#include "police_approach.hpp"
#include "station_social.hpp"
#include "vehicle_surface.hpp"
#include "person_collision.hpp"
#include "save_layout.hpp"
#include "world_debug.hpp"

using namespace JPH;
struct Broad final: BroadPhaseLayerInterface {
    uint GetNumBroadPhaseLayers() const override { return 1; }
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer) const override { return BroadPhaseLayer(0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char *GetBroadPhaseLayerName(BroadPhaseLayer) const override { return "street"; }
#endif
};
struct Pair final: ObjectLayerPairFilter {
    bool ShouldCollide(ObjectLayer, ObjectLayer) const override {return true;}
};
struct Against final: ObjectVsBroadPhaseLayerFilter {
    bool ShouldCollide(ObjectLayer, BroadPhaseLayer) const override {return true;}
};

struct Game {
    district::CityLife city;
    district::DistrictWalkers districtWalkers;
    Broad broad;
    Pair pair;
    Against against;
    PhysicsSystem physics;
    std::vector<BodyID> bodies;
    std::vector<std::array<float,4>> policeObstacles;
    // Original static collision boxes, retained for optional debug drawing.
    std::vector<std::array<float,6>> debugStatic;
    std::vector<std::array<float,5>> walkSurfaces;
    district::SpatialRects obstacleIndex,surfaceIndex;
    float groundHeight(float px,float pz)const{float r=std::hypot(px,pz+45);
        float h=std::max(district::boothRampHeight(px,pz),(r>=10.3f&&r<=12.3f&&std::abs(px)>=7.1f&&pz>=-50.4f)?.15f:0.f);
        surfaceIndex.any(px,pz,0,0,[&](const auto &b){h=std::max(h,b[4]);return false;});return h;}
    std::array<district::Pole,19> poles=district::streetPoles();
    std::array<BodyID,19> poleBodies;
    float x=0, z=28, yaw=0, pitch=-0.08f, heading=0, walk=0, speed=0;
    int navPolys=0;
    BodyID parkedBody,policeBody; bool hasPoliceBody=false;
    static constexpr int carCount=6;
    struct ParkedCar {float x,z,yaw=0;double fuel=45;BodyID body;bool exists=false;};
    ParkedCar cars[carCount]={{9.4f,32},{-9.4f,26},{9.4f,18},{-9.4f,12},{9.4f,-1},{-9.4f,39}};
    ParkedCar spawned[6]{}; int spawnType[6]{};
    ParkedCar trafficCars[3]{};
    bool trafficBodyCreated[3]{},trafficBodyInWorld[3]{},trafficClaimed[3]{};
    bool taxiInitialized=false;
    float taxiRetry=0;
    BodyID cityBodies[3];bool cityBodyCreated[3]{},cityBodyInWorld[3]{};
    ParkedCar yardCars[2]={{-64,64},{-58,64}};
    int activeCar=0,playerSeat=0,requestedSeat=-1; double policeFuel=35; bool playerBeacon=false;
    bool carInWorld=false, inCar=false;
    float carX=9.4f,carZ=32.f,carYaw=0,carVelocity=0,fuel=45.f,carLook=0;
    float carCenterY=.68f;
    float jumpY=0,jumpV=0,policeX=-4.f,policeZ=6,policeYaw=3.14159265f,policeWait=0,checkTimer=105,violationCooldown=0,stopTimer=0;
    int trashMask=0; bool communityWork=false;
    bool weaponConfiscated=false; bool fineDue=false, falseOfficerCase=false; int fineAmount=1000; float patrolClock=0;
    int pendingFine=0,stopReason=0;
    int wanted=0,policeState=0; double money=10000;
    bool engineRunning=false; float starterTime=0;
    // Player-operated equipment belongs to the vehicle, including while parked.
    bool parkedEngine[28]{}, equipmentUsed[28]{};
    int vehicleLight[28]{}, vehicleSignal[28]{};
    bool vehicleBeacon[28]{};
    int equipment(int i) const {
        return (parkedEngine[i]?1:0)|(vehicleLight[i]<<1)|(vehicleSignal[i]<<3)
            |(vehicleBeacon[i]?32:0)|(equipmentUsed[i]?64:0);
    }
    double cityPoliceFuel=45;float cityPoliceLastYaw=0;
    double &vehicleFuel(int i){
        if(i==27)return cityPoliceFuel;
        if(i>=24)return city.cars[i-24].fuel;
        if(i>=15&&i<18)return trafficCars[i-15].fuel;
        if(i==6)return policeFuel;
        if(i>=9)return spawned[i-9].fuel;
        if(i>=7)return yardCars[i-7].fuel;
        return cars[i].fuel;
    }
    bool vehicleExists(int i) const {
        return i>=0 && i<28 && (i>=24 || i==6 || (i>=15?i<18:i>=9?spawned[i-9].exists:i>=7?yardCars[i-7].exists:cars[i].exists));
    }
    void idleParked(float dt){
        for(int i=0;i<28;i++){
            if(!parkedEngine[i] || (inCar&&activeCar==i) || !vehicleExists(i))continue;
            if(i==27 && (!city.officerVisible || city.playerControl))continue;
            double &f=vehicleFuel(i);
            f=std::max(0.0,f-(18.0/3600.0)*dt);
            if(f<=0){parkedEngine[i]=false;vehicleLight[i]=0;}
        }
    }

    bool doorLocked[28]{}; float lockForceTime=0;
    bool inspectionLockReady(float dt,float distance){
        if(!inCar || !district::vehicleConversationReady(distance,carVelocity)){lockForceTime=0;return false;}
        // The officer speaks through the window. Only the player can unlock
        // the vehicle; a routine check never opens its doors.
        lockForceTime=std::min(1.2f,lockForceTime+dt);
        return lockForceTime>=1.2f;
    }
    double preciseFuel=45; double prepaidFuel[2]{};
    bool lastJump=false; float worldTime=0; float crouchPose=0;
    district::StationCheck stationCheck;
    district::SupportWatch supportWatch;
    district::ResponseRecovery responseRecovery[7];
    district::DriverReaction driverReaction[6];
    float stationX=district::stationOfficerX,stationZ=district::stationOfficerZ,stationYaw=0;
    bool stationReturning=false,stationSupport=false,streetReturning=false,previousHorn=false;
    int stationNpc=-1,stationSupportNpc=-1,supportEvent=0,supportSequence=0;
    float stationPhase=8,stationNpcTime=0,stationNpcElapsed=0;bool npcSupportRequested[3]{};
    int driverEvent=0,driverSequence=0,driverEventId=-1;bool driverHorn=false;
    float driverEventX=0,driverEventZ=0,driverEventCooldown=0;
    int interior=0;float returnX=0,returnZ=0,health=100,brakeLevel=0;
    float damage[28]{},impact=0;
    float hiddenFromPolice=0;
    bool workshopRequested=false;float workshopHold=0;
    float evasion=0,cellTime=0,gateLift=0,officerX=-6.2f,officerZ=6.1f,officerYaw=0;
    BodyID gateBody,yardGateBody; bool hasGate=false,hasYardGate=false; float yardGateLift=0; bool uniformAccess=false;
    float yardGrace=5.f; bool yardReported=false;
    bool restrictedYard() const {
        float px=inCar?carX:x,pz=inCar?carZ:z;
        return insidePoliceYard() && (pz>57.4f || (px>-63.1f && pz>55.6f));
    }
    bool insidePoliceYard() const {float px=inCar?carX:x,pz=inCar?carZ:z;return !interior&&px>-68.4f&&px<-53.6f&&pz>54.15f&&pz<67.9f;}
    int paint[28]{};
    float noseDamage[28]{},tailDamage[28]{},pushVX[6]{},pushVZ[6]{};
    float lampDamage[28][2]{};
    void damageLamps(int car,float lateral,float impact){float amount=std::max(0.f,impact-1.8f)*.035f;for(int side=0;side<2;side++)if((side==0&&lateral<=.3f)||(side==1&&lateral>=-.3f))lampDamage[car][side]=std::min(1.f,lampDamage[car][side]+amount);}
    float impactCooldown=0;
    bool atPainter() const {
        return inCar && activeCar>=0 && activeCar<27 && std::abs(carX-30)<2.7f && std::abs(carZ-38)<2.7f && std::abs(carVelocity)<.55f;
    }
    void endCityPlayerCase(){
        if(!cityPlayerCase)return;
        cityPlayerCase=false;cityReturning=city.officerVisible;
        city.playerControl=cityReturning;city.policeMode=district::CityLife::ReturnPatrol;
        city.policeS=city.road.nearest(city.policePos);city.policeDoor=0;
        if(!cityReturning)city.officerVisible=false;
        cityOfficerPath=WalkRoute{};
    }
    void clearCase(){
        auto previous=playerResponder;
        endCityPlayerCase();
        falseOfficerCase=false;
        playerResponder=district::Responder::None;pendingFine=stopReason=0;wanted=policeState=0;stopTimer=evasion=violationCooldown=0;checkTimer=150;
        if(previous==district::Responder::Station || stationSupport)stationReturning=true;
        supportWatch.reset();stationSupport=false;stationSupportNpc=-1;
        if(previous==district::Responder::Street){
            streetReturning=officerVisible();policeState=0;
        }
        if(insidePoliceYard())yardReported=true;
        guardChasing=false;guardReturnStage=0;guardGoalX=district::guardHomeX;guardGoalZ=district::guardHomeZ;officerPath=WalkRoute{};guardPath=WalkRoute{};hiddenFromPolice=0;
    }
    void custody(bool bribe){
        if(policeState!=3 || (bribe && money<500))return;
        if(bribe){int price=falseOfficerCase?15000:500;if(money<price)return;
            money-=price;if(insidePoliceYard()){yardGrace=15.f;yardReported=true;}}
        else if(wanted>0){
            if(inCar)toggleVehicle(true);
            interior=5;returnX=-46;returnZ=54.8f;x=190;z=-3;
            trashMask=0;communityWork=false;weaponConfiscated=true;fineDue=true;fineAmount=falseOfficerCase?30000:1000;cellTime=10;footVX=footVZ=jumpY=jumpV=0;yaw=3.14159f;
        }
        clearCase();
    }
    void repairCar(){
        if(!atPainter())return;
        float severity=.30f*damage[activeCar]+.35f*noseDamage[activeCar]+.35f*tailDamage[activeCar];
        if(severity<=0)return;
        int cost=std::max(300,int(std::ceil(std::min(1.f,severity)*100))*100);
        if(money<cost)return;
        money-=cost;damage[activeCar]=noseDamage[activeCar]=tailDamage[activeCar]=0;lampDamage[activeCar][0]=lampDamage[activeCar][1]=0;
    }
    void repaint(int color){
        if(!atPainter() || (activeCar>=6&&activeCar<9) || color<1 || color>5 || color==paint[activeCar] || money<100)return;
        money-=100;paint[activeCar]=color;
        if(wanted>0){endCityPlayerCase();playerResponder=district::Responder::None;guardChasing=false;
            policeState=0;evasion=60;stopTimer=0;violationCooldown=0;checkTimer=150;}
    }
    void vehiclePose(int i,float &cx,float &cz,float &a) const {
        if(inCar&&activeCar==i){cx=carX;cz=carZ;a=carYaw;}
        else if(i>=32&&i<38){auto p=ambientCars[i-32].pose;cx=p.x;cz=p.z;a=p.yaw;}
        else if(i==27){cx=city.policePos.x;cz=city.policePos.z;a=city.policeYaw;}
        else if(i>=24){const auto &c=city.cars[i-24];cx=c.pos.x;cz=c.pos.z;a=c.yaw;}
        else if(i>=15&&i<18){auto p=trafficPose[i-15];cx=p.x;cz=p.z;a=p.yaw;}
        else if(i==6){cx=policeX;cz=policeZ;a=policeYaw;}
        else if(i>=9){cx=spawned[i-9].x;cz=spawned[i-9].z;a=spawned[i-9].yaw;}
        else if(i>=7){cx=yardCars[i-7].x;cz=yardCars[i-7].z;a=yardCars[i-7].yaw;}
        else{cx=cars[i].x;cz=cars[i].z;a=cars[i].yaw;}
    }
    int nearbyVehicle(bool front) const {
        if(interior||inCar)return -1;
        int best=-1;float range=1.65f;
        for(int i=0;i<28;i++){
            if(!vehicleExists(i)||(i>=24&&i<27&&!city.canTake(i-24)))continue;
            if(i==27 && (cityPlayerCase || (city.policeMode!=district::CityLife::Patrol && city.policeMode!=district::CityLife::ReturnPatrol)))continue;
            float cx,cz,a;vehiclePose(i,cx,cz,a);
            float offset=front?2.05f:-2.05f;
            float d=std::hypot(x-(cx+std::sin(a)*offset),z-(cz-std::cos(a)*offset));
            if(d<range && (!front || damage[i]>0 || noseDamage[i]>0 || tailDamage[i]>0 || lampDamage[i][0]>0 || lampDamage[i][1]>0)){range=d;best=i;}
        }
        return best;
    }
    int prompt() const{
        if(policeState==3)return 9;
        if(atPainter())return 8;
        if(interior==5){
            int p=district::stationPrompt(x,z,cellTime);if(p||cellTime>0||!communityWork||!fineDue)return p;
            for(int i=0;i<10;i++){float tx=186.6f+(i%5)*1.5f,tz=i<5?1.0f:2.15f;if(!(trashMask&(1<<i))&&std::hypot(x-tx,z-tz)<.65f)return 13+i;}
            return 0;
        }
        if(!interior && !inCar && x>26.5f && x<33.5f && z>=42.f && z<43.8f && gateLift<2.8f && !workshopRequested)return 27;
        if(!interior && !inCar && std::hypot(x-32.1f,z-37.f)<2.5f)return 26;
        if(!interior && !inCar && std::hypot(x+46,z-54.8f)<2.5f)return 10;
        if(inCar)return 0;
        if(interior==1)return z<0?3:4;
        if(interior==2)return z<0?5:4;
        if(interior==6)return z< -1.3f?23:z>2?4:0;
        if(interior>=3)return z<0?6:4;
        if(std::hypot(x-47,z+33.2f)<1.5f)return 24;
        if(std::hypot(x-25,z-4.5f)<3)return 1;
        if(std::hypot(x-27,z-29)<3)return 2;
        if(std::hypot(x+25,z-58)<3)return 7;
        return 0;
    }
    void interact(){
        int action=prompt();
        if(action==27){workshopRequested=true;workshopHold=20.f;return;}
        if(action==24){returnX=x;returnZ=z;interior=6;}
        else if(action==10){returnX=x;returnZ=z;interior=5;}
        else if(action==1||action==2||action==7){
            returnX=x;returnZ=z;interior=action==2?1:action==7?4:3;
        }else if(action==3)interior=2;
        else if(action==4){
            if(interior==5 && fineDue)return;
            if(interior==2)interior=1;
            else{if(interior==5&&wanted==0&&!fineDue)clearCase();interior=0;x=returnX;z=returnZ;jumpY=0;return;}
        }else if(action==11){
            if(fineDue && communityWork && trashMask==1023){fineDue=false;communityWork=false;clearCase();}
            else if(fineDue && money<fineAmount && fineAmount==1000)communityWork=true;
            else if(fineDue && money>=fineAmount){money-=fineAmount;fineDue=false;fineAmount=1000;communityWork=false;clearCase();}
            return;
        }else if(action>=13&&action<=22&&communityWork&&fineDue){trashMask|=1<<(action-13);return;
        }else return;
        x=90+interior*20;z=3;jumpY=0;yaw=0;
    }
    float npcPositions[8]{}, npcFall[6]{}; bool npcReady=false;
    bool officerVisible()const{return officerX>-900;}
    using TrafficPoint=district::TrafficPoint;
    struct AmbientCar {
        TrafficPoint pose{};
        district::RoadAvoidance avoidance;
        float distance=0,speed=0;
        bool placed=false;
    };
    std::array<AmbientCar,6> ambientCars{};
    int ambientCount=4;
    int pedestrianDensity=67;
    static bool ambientPolice(int i){return i%3==2;}
    void populationSettings(int traffic,int pedestrians){
        pedestrianDensity=std::clamp(pedestrians,0,100);
        ambientCount=(6*std::clamp(traffic,0,100)+99)/100;
        districtWalkers.active=(district::DistrictWalkers::count*pedestrianDensity+99)/100;
    }
    void ambientTrafficStep(float dt){
        const auto &path=trafficPathFor(0);
        auto point=[&](float d){auto q=path.at(d);return district::CityPoint{q.x,q.z};};
        for(int i=0;i<6;i++){
            auto &c=ambientCars[i];
            if(i>=ambientCount){c.placed=false;c.speed=0;c.avoidance={};continue;}
            if(!c.placed){
                // Only introduce a vehicle at a free point outside the player's view.
                for(int attempt=0;attempt<24;attempt++){
                    float d=path.total()*std::fmod(.137f+float(i)*.163f+float(attempt)*.071f,1.f);
                    auto q=path.at(d);
                    if(std::hypot(q.x-(inCar?carX:x),q.z-(inCar?carZ:z))<35.f)continue;
                    if(!trafficStaticClear(q)||city.overlap({q.x,q.z},true,q.yaw,-2))continue;
                    bool free=true;
                    eachVehicle([&](int id,float x,float z,float a){
                        if(id!=32+i && district::vehicleFootprintsOverlap(q.x,q.z,q.yaw,x,z,a))free=false;
                    });
                    if(!free)continue;
                    c.pose=q;c.distance=d;c.placed=true;c.speed=0;break;
                }
                if(!c.placed)continue;
            }
            auto clear=[&](district::CityPoint q,float a,float){
                TrafficPoint p{q.x,q.z,a};
                if(!trafficStaticClear(p))return false;
                bool free=true;
                eachVehicle([&](int id,float x,float z,float b){
                    if(id!=32+i && district::vehicleFootprintsOverlap(q.x,q.z,a,x,z,b))free=false;
                });
                if(inCar && district::vehicleFootprintsOverlap(q.x,q.z,a,carX,carZ,carYaw))free=false;
                eachPerson([&](float x,float z,int){
                    if(district::vehicleContainsPerson(q.x,q.z,a,x,z))free=false;
                });
                return free;
            };
            auto stop=district::stopApproach(c.pose.x,c.pose.z,c.pose.yaw);
            auto ds=district::districtStop(c.pose.x,c.pose.z,c.pose.yaw);
            float desired=5.f+float(i%3)*.65f;
            if(district::signalPhase(worldTime,stop.cross)==0 && std::isfinite(stop.distance))
                desired=std::min(desired,std::sqrt(7.f*std::max(0.f,stop.distance)));
            bool occupied=districtStopBlocked(ds,ambientStops[i],32+i,c.pose.x,c.pose.z);
            desired=std::min(desired,ambientStops[i].limit(dt,ds,c.speed,occupied));
            float cap=c.avoidance.safeSpeed(point,clear,c.distance,desired,dt);
            c.speed+=std::clamp(cap-c.speed,-5.f*dt,2.f*dt);
            district::CityPoint q{c.pose.x,c.pose.z};float yaw=c.pose.yaw;
            float moved=c.avoidance.advance(point,clear,c.distance,std::max(0.f,std::min(cap,c.speed))*dt,dt,q,yaw);
            c.distance=std::fmod(c.distance+moved,path.total());
            c.pose={q.x,q.z,yaw};
            if(dt>0 && moved+1e-5f<c.speed*dt)c.speed=moved/dt;
        }
    }
    std::array<district::StopHold,6> ambientStops{};
    template<class F> void eachVehicle(F f)const{
        for(int i=0;i<carCount;i++)if(cars[i].exists)f(i,cars[i].x,cars[i].z,cars[i].yaw);
        f(6,policeX,policeZ,policeYaw);
        for(int i=0;i<2;i++)if(yardCars[i].exists)f(7+i,yardCars[i].x,yardCars[i].z,yardCars[i].yaw);
        for(int i=0;i<6;i++)if(spawned[i].exists)f(9+i,spawned[i].x,spawned[i].z,spawned[i].yaw);
        for(int i=0;i<3;i++)f(15+i,trafficPose[i].x,trafficPose[i].z,trafficPose[i].yaw);
        for(int i=0;i<3;i++)f(24+i,city.cars[i].pos.x,city.cars[i].pos.z,city.cars[i].yaw);
        f(27,city.policePos.x,city.policePos.z,city.policeYaw);
        for(int i=0;i<ambientCount;i++)if(ambientCars[i].placed){
            auto p=ambientCars[i].pose;f(32+i,p.x,p.z,p.yaw);
        }
    }
    bool districtJunctionOccupied(int tile,int ignore)const{
        if(tile<1||tile>=int(district::worldTiles.size()))return false;
        auto t=district::worldTiles[tile];float cx=t.x*140.f,cz=t.z*140.f-14.f;
        bool occupied=false;
        eachVehicle([&](int id,float x0,float z0,float){
            if(id!=ignore&&std::abs(x0-cx)<7.f&&std::abs(z0-cz)<7.f)occupied=true;
        });
        if(inCar&&activeCar!=ignore&&std::abs(carX-cx)<7.f&&std::abs(carZ-cz)<7.f)occupied=true;
        return occupied;
    }
    bool districtStopBlocked(district::DistrictStop stop,const district::StopHold &hold,int id,float x0,float z0) {
        if(stop.tile<0 || stop.distance>=5.f)return false;
        if(districtJunctionOccupied(stop.tile,id) || junctionGates.blocked(stop.tile,id))return true;
        return hold.tile==stop.tile && hold.passed && !junctionGates.acquire(stop.tile,id,x0,z0);
    }
    void updateJunctionGates(float dt) {
        junctionGates.update(dt,[&](int id,float &xx,float &zz){
            if(inCar && activeCar==id){xx=carX;zz=carZ;return true;}
            bool found=false;
            eachVehicle([&](int v,float x0,float z0,float){if(v==id){xx=x0;zz=z0;found=true;}});
            return found;
        });
    }
    bool junctionBlocked(float px,float pz,float a,int ignore=-1)const{
        auto approach=district::stopApproach(px,pz,a);
        if(!std::isfinite(approach.distance) || approach.distance>12.f)return false;
        bool blocked=false;
        eachVehicle([&](int id,float x0,float z0,float){
            if(id!=ignore && std::abs(x0)<4.8f && z0>-17.7f && z0<-10.3f)blocked=true;
        });
        if(!inCar&&!interior && std::abs(x)<4.8f && z>-17.7f && z<-10.3f)blocked=true;
        if(inCar && ignore!=activeCar && std::abs(carX)<4.8f && carZ>-17.7f && carZ<-10.3f)blocked=true;
        return blocked;
    }
    float supportHeight(int *supportId=nullptr)const{
        float surface=groundHeight(x,z);
        if(supportId)*supportId=-1;
        if(interior)return surface;
        eachVehicle([&](int id,float cx,float cz,float a){
            float lx=district::VehicleSurface::localX(x-cx,z-cz,a);
            float lz=district::VehicleSurface::localZ(x-cx,z-cz,a);
            float h=district::VehicleSurface::height(lx,lz);
            if(h<0)return;
            float top=groundHeight(cx,cz)+h;
            if(jumpY>=top-.075f && top>surface){
                surface=top;if(supportId)*supportId=id;
            }
        });
        return surface;
    }
    void followVehicle(float oldX,float oldZ){
        if(interior || jumpV>0)return;
        eachVehicle([&](int,float cx,float cz,float a){
            using S=district::VehicleSurface;
            float next=jumpY;
            if(S::follow(S::localX(oldX-cx,oldZ-cz,a),S::localZ(oldX-cx,oldZ-cz,a),
                         S::localX(x-cx,z-cz,a),S::localZ(x-cx,z-cz,a),
                         jumpY,groundHeight(cx,cz),true,next)){
                jumpY=next;jumpV=0;
            }
        });
    }
    Game(const std::vector<float>& boxes) {
        // Avoid blocking or failing on device entropy initialization during startup.
        const auto seed=std::chrono::steady_clock::now().time_since_epoch().count();
        std::mt19937 rng(static_cast<std::mt19937::result_type>(seed));
        __android_log_print(ANDROID_LOG_INFO,"DistrictNative","Creating physics world");
        // Shuffle route assignments and starting positions without spawning overlapping cars.
        int firstRoute=std::uniform_int_distribution<int>(0,1)(rng);
        int minority=std::uniform_int_distribution<int>(0,2)(rng);
        for(int i=0;i<3;i++){
            trafficRoute[i]=(i==minority)?1-firstRoute:firstRoute;
            trafficSpeed[i]=std::uniform_real_distribution<float>(4.5f,7.f)(rng);
            const auto &path=trafficPathFor(i);
            trafficDistance[i]=path.total()*(i+std::uniform_real_distribution<float>(.10f,.75f)(rng))/3.f;
            for(int attempt=0;attempt<30;attempt++){
                auto candidate=path.at(trafficDistance[i]);bool clear=true;
                for(int j=0;j<i;j++)if(std::hypot(candidate.x-trafficPose[j].x,candidate.z-trafficPose[j].z)<8.f)clear=false;
                for(const auto &car:cars)if(std::hypot(candidate.x-car.x,candidate.z-car.z)<6.f)clear=false;
                if(clear)break;
                trafficDistance[i]=std::uniform_real_distribution<float>(0,path.total())(rng);
            }
            trafficPose[i]=path.at(trafficDistance[i]);
            trafficGap[i]=std::uniform_real_distribution<float>(6.2f,9.f)(rng);
            trafficVelocity[i]=trafficSpeed[i]*.7f;
        }
        std::uniform_real_distribution<double> initialFuel(5.0,45.0);
        for(auto &car:cars)car.fuel=initialFuel(rng);
        preciseFuel=cars[0].fuel;fuel=static_cast<float>(preciseFuel);
        const uint32_t maxBodies=static_cast<uint32_t>(std::max<size_t>(2048,boxes.size()/6+poles.size()+256));
        physics.Init(maxBodies,0,maxBodies,maxBodies,broad,against,pair);
        auto &bi=physics.GetBodyInterface();
        for(size_t i=0;i+5<boxes.size();i+=6) {
            bool valid=true;
            for(size_t j=0;j<6;j++) if(!std::isfinite(boxes[i+j])) valid=false;
            if(!valid || boxes[i+3]<=0 || boxes[i+4]<=0 || boxes[i+5]<=0) {
                __android_log_print(ANDROID_LOG_WARN,"District","Invalid collider at %zu",i/6);
                continue;
            }
            Vec3 half(std::max(.001f,boxes[i+3]*.5f),std::max(.001f,boxes[i+4]*.5f),std::max(.001f,boxes[i+5]*.5f));
            BodyCreationSettings bs(new BoxShape(half,std::min(.05f,.5f*std::min({half.GetX(),half.GetY(),half.GetZ()}))),RVec3(boxes[i],boxes[i+1],boxes[i+2]),Quat::sIdentity(),EMotionType::Static,0);
            BodyID id=bi.CreateAndAddBody(bs,EActivation::DontActivate);
            if(id.IsInvalid()) {
                __android_log_print(ANDROID_LOG_ERROR,"District","Failed collider at %zu",i/6);
                continue;
            }
            bodies.push_back(id);
            for(auto &c:yardCars)if(std::abs(boxes[i]-c.x)<.01f&&std::abs(boxes[i+2]-c.z)<.01f&&boxes[i+5]>3){c.body=id;c.exists=true;}
            bool vehicle=std::abs(boxes[i]+9.4f)<.01f && std::abs(boxes[i+2]-6.f)<.01f;
            for(const auto &car:cars)if(std::abs(boxes[i]-car.x)<.01f && std::abs(boxes[i+2]-car.z)<.01f)vehicle=true;
            if(!vehicle && boxes[i+1]+boxes[i+4]*.5f>0 && boxes[i+1]+boxes[i+4]*.5f<=.65f && boxes[i+1]-boxes[i+4]*.5f<.45f)walkSurfaces.push_back({boxes[i],boxes[i+2],boxes[i+3]*.5f,boxes[i+5]*.5f,boxes[i+1]+boxes[i+4]*.5f});
            bool movingPart=(boxes[i]==-61 && boxes[i+2]==54) ||
                (boxes[i]==30 && boxes[i+2]==42);
            for(const auto &c:yardCars)
                if(std::abs(boxes[i]-c.x)<.01f && std::abs(boxes[i+2]-c.z)<.01f && boxes[i+5]>3)vehicle=true;
            if(!vehicle && !movingPart && boxes[i+4]>.1f && boxes[i+1]+boxes[i+4]*.5f>.65f)
                debugStatic.push_back({boxes[i],boxes[i+1],boxes[i+2],boxes[i+3]*.5f,boxes[i+4]*.5f,boxes[i+5]*.5f});
            if(!(boxes[i]==-61 && boxes[i+2]==54 && boxes[i+4]<.3f) && !vehicle && boxes[i+1]+boxes[i+4]*.5f>.65f && boxes[i+1]-boxes[i+4]*.5f<1.6f && district::worldInside(boxes[i],boxes[i+2],0))policeObstacles.push_back({boxes[i],boxes[i+2],boxes[i+3]*.5f,boxes[i+5]*.5f});
            if(boxes[i]==-61 && boxes[i+2]==54 && boxes[i+3]>4 && boxes[i+4]<.3f){yardGateBody=id;hasYardGate=true;}
            if(boxes[i]==30 && boxes[i+2]==42 && boxes[i+4]>3){gateBody=id;hasGate=true;}
            for(int k=0;k<carCount;k++)if(std::abs(boxes[i]-cars[k].x)<.01f && std::abs(boxes[i+2]-cars[k].z)<.01f && boxes[i+3]>1.5f && boxes[i+5]>3.f){
                cars[k].body=id;cars[k].exists=true;
                if(k==0){parkedBody=id;carInWorld=true;carCenterY=boxes[i+1];}
            }
            if(std::abs(boxes[i]+9.4f)<.01f&&std::abs(boxes[i+2]-6.f)<.01f&&boxes[i+3]>1.5f&&boxes[i+5]>3.f){
                policeBody=id;hasPoliceBody=true;
                physics.GetBodyInterface().SetPositionAndRotation(id,RVec3(policeX,.68f,policeZ),Quat::sRotation(Vec3::sAxisY(),-policeYaw),EActivation::DontActivate);
            }
        }
        for(const auto &b:policeObstacles)obstacleIndex.add(b[0],b[1],b[2],b[3]);
        for(const auto &b:walkSurfaces)surfaceIndex.add(b[0],b[1],b[2],b[3],b[4]);
        for(size_t i=0;i<poles.size();i++){
            const auto &p=poles[i];
            BodyCreationSettings bs(new BoxShape(Vec3(.09f,p.height*.5f,.09f)),
                RVec3(p.x,p.height*.5f,p.z),Quat::sIdentity(),EMotionType::Static,0);
            poleBodies[i]=bi.CreateAndAddBody(bs,EActivation::DontActivate);
            if(!poleBodies[i].IsInvalid()) bodies.push_back(poleBodies[i]);
        }
        // The scene and city vehicles are available only after the static
        // colliders have been loaded. Reject those spawn positions as well.
        // Overlapping cars cannot safely make their first movement.
        for(int i=0;i<3;i++){
            const auto &path=trafficPathFor(i);
            for(int attempt=0;attempt<200;attempt++){
                auto q=path.at(trafficDistance[i]);
                bool clear=trafficStaticClear(q) && !city.overlap({q.x,q.z},true,q.yaw,-2)
                    && std::hypot(q.x-policeX,q.z-policeZ)>8.f;
                for(int j=0;j<i;j++)
                    if(std::hypot(q.x-trafficPose[j].x,q.z-trafficPose[j].z)<8.f)clear=false;
                for(const auto &car:cars)
                    if(std::hypot(q.x-car.x,q.z-car.z)<8.f)clear=false;
                trafficPose[i]=q;
                if(clear)break;
                trafficDistance[i]=std::uniform_real_distribution<float>(0,path.total())(rng);
            }
        }
        // The metered taxi follows the shared road circuit from its first spawn.
        float start=taxi.road.nearest({trafficPose[0].x,trafficPose[0].z});
        for(int k=0;k<40;k++){
            float s=taxi.road.wrap(start+k*9.f);auto p=taxi.road.at(s);
            float a=district::cityYaw(taxi.road.tangent(s));
            if(!policeClear(p.x,p.z,a,15))continue;
            taxi.managed=true;taxi.s=s;trafficPose[0]={p.x,p.z,a};trafficVelocity[0]=0;break;
        }
        physics.OptimizeBroadPhase();
        __android_log_print(ANDROID_LOG_INFO,"DistrictNative","Physics bodies ready; building navigation");
        makeNavGrid(boxes);
        __android_log_print(ANDROID_LOG_INFO,"DistrictNative","Navigation ready");
    }
    bool createSpawnedCar(int slot,int type,float cx,float cz,float a){
        if(slot<0||slot>=6||type<0||type>6||(type==6&&slot!=5)||spawned[slot].exists
           ||!district::save::validPose(cx,cz,a))return false;
        BodyCreationSettings bs(new BoxShape(Vec3(1.025f,.68f,2.275f)),
            RVec3(cx,.68f,cz),Quat::sRotation(Vec3::sAxisY(),-a),EMotionType::Static,0);
        auto &car=spawned[slot];
        BodyID id=physics.GetBodyInterface().CreateAndAddBody(bs,EActivation::DontActivate);
        if(id.IsInvalid())return false;
        car.x=cx;car.z=cz;car.yaw=a;car.fuel=45;car.body=id;car.exists=true;
        spawnType[slot]=type;bodies.push_back(id);return true;
    }
    void ensureTaxi(){
        if(taxiInitialized)return;
        if(taxiRetry>0)return;
        taxiRetry=2.f;
        if(spawned[5].exists){taxiInitialized=true;return;}
        // Keep a dedicated playable taxi near the original parking spaces.
        for(auto p: {std::pair{9.4f,25.f},std::pair{-9.4f,19.f},std::pair{9.4f,39.f},
                     std::pair{9.4f,11.f},std::pair{-9.4f,5.f},std::pair{-9.4f,-8.f},
                     std::pair{9.4f,-15.f},std::pair{-9.4f,-23.f},std::pair{9.4f,-34.f}}){
            float cx=p.first,cz=p.second;bool clear=true;
            if(std::hypot(cx-x,cz-z)<4.f || std::hypot(cx-policeX,cz-policeZ)<5.4f)clear=false;
            if(std::hypot(cx-city.policePos.x,cz-city.policePos.z)<5.4f)clear=false;
            for(const auto &c:cars)if(std::hypot(cx-c.x,cz-c.z)<5.4f)clear=false;
            for(const auto &c:yardCars)if(c.exists&&std::hypot(cx-c.x,cz-c.z)<5.4f)clear=false;
            for(const auto &c:spawned)if(c.exists&&std::hypot(cx-c.x,cz-c.z)<5.4f)clear=false;
            for(const auto &q:trafficPose)if(std::hypot(cx-q.x,cz-q.z)<5.4f)clear=false;
            for(const auto &c:city.cars)if(std::hypot(cx-c.pos.x,cz-c.pos.z)<5.4f)clear=false;
            for(const auto &b:policeObstacles)
                if(std::abs(cx-b[0])<b[2]+2.7f&&std::abs(cz-b[1])<b[3]+2.7f)clear=false;
            if(clear&&createSpawnedCar(5,6,cx,cz,0)){taxiInitialized=true;return;}
        }
    }
    int taxiCar() const {return 15+taxi.slot;}
    bool playerTaxi() const {
        return inCar && playerSeat==0 && ((activeCar==14 && spawnType[5]==6) ||
               (activeCar>=15 && activeCar<=16 && trafficClaimed[activeCar-15]) || activeCar==24);
    }
    bool makeTaxiRider(int slot,int car,float s){
        if(exitActors[slot].phase)return false;
        auto p=district::taxiCurb(taxi.road,s);
        bool found=false;
        for(float off:{0.f,2.f,-2.f,4.f,-4.f}){
            auto q=district::taxiCurb(taxi.road,s+off);
            if(walkClear(q.x,q.z) && std::hypot(q.x-x,q.z-z)>10.f){p=q;found=true;break;}
        }
        if(!found)return false;
        auto &e=exitActors[slot];e=ExitActor{};e.phase=5;e.car=car;e.seat=3;
        e.x=p.x;e.z=p.z;e.yaw=0;exitPaths[slot]=WalkRoute{};return true;
    }
    // Replan only actors actively attempting to walk, never intentional waits.
    void exitWalk(int slot,float tx,float tz,float speed,float dt){
        auto &e=exitActors[slot];
        e.goalX=tx;e.goalZ=tz;e.goalSet=true;
        float ox=e.x,oz=e.z;
        walkToward(exitPaths[slot],e.x,e.z,e.yaw,tx,tz,speed*dt,dt);
        if(std::hypot(e.x-tx,e.z-tz)>.22f && std::hypot(e.x-ox,e.z-oz)<.01f*dt)
            e.stuckTime+=dt;
        else e.stuckTime=0;
        if(e.stuckTime>=5.f){
            exitPaths[slot]=WalkRoute{};e.stuckTime=0;++e.goalAttempts;
        }
    }
    // Taxi riders use the same visible actors and door transfers as other occupants.
    bool taxiRiderStep(int slot,float cx,float cz,float a,bool board,bool leave,float dt){
        auto &e=exitActors[slot];if(!e.phase)return false;e.time+=dt;
        auto door=district::taxiDoor({cx,cz},a,e.seat);
        auto sp=district::seatPosition(e.seat);
        float sx=cx+std::cos(a)*sp.side-std::sin(a)*sp.back;
        float sz=cz+std::sin(a)*sp.side+std::cos(a)*sp.back;
        if(e.phase==5 && board){
            exitWalk(slot,door.x,door.z,1.55f,dt);
            if(std::hypot(e.x-door.x,e.z-door.z)<.22f){e.phase=6;e.transfer.start(true);}
        }else if(e.phase==6 || e.phase==8){
            bool done=e.transfer.tick(dt);float q=e.transfer.outside();
            e.x=sx+(door.x-sx)*q;e.z=sz+(door.z-sz)*q;e.yaw=a;
            if(done){e.phase=e.phase==6?7:9;e.time=0;exitPaths[slot]=WalkRoute{};
                auto goal=district::taxiCurb(taxi.road,taxi.road.nearest({cx,cz})+12.f);
                e.goalX=goal.x;e.goalZ=goal.z;}
        }else if(e.phase==7){
            e.x=sx;e.z=sz;e.yaw=a;
            if(leave){e.phase=8;e.transfer.start(false);}
        }else if(e.phase==9){
            if(e.time>8.f && std::hypot(e.x-x,e.z-z)>18.f){e=ExitActor{};return true;}
            if(std::hypot(e.x-e.goalX,e.z-e.goalZ)<.5f){
                auto goal=taxi.road.at(taxi.road.nearest({e.x,e.z})+30.f);
                goal=district::taxiCurb(taxi.road,taxi.road.nearest(goal));
                e.goalX=goal.x;e.goalZ=goal.z;exitPaths[slot]=WalkRoute{};
            }
            exitWalk(slot,e.goalX,e.goalZ,1.55f,dt);
        }
        return false;
    }
    void taxiPlan(float target,bool avoidBlocked=false){
        auto &t=taxi;auto p=trafficPose[taxi.slot];
        float from=t.road.nearest({p.x,p.z});
        auto penalty=[&](float start,float length,const district::TaxiPath *link){
            float blocked=0;
            for(float d=2.f;d<length-2.f;d+=3.f){
                auto q=link?link->at(d):t.road.at(start+d);
                auto tangent=link?link->tangent(d):t.road.tangent(start+d);
                if(!policeClear(q.x,q.z,district::cityYaw(tangent),taxiCar()))blocked+=12.f;
            }
            return std::min(250.f,blocked);
        };
        auto path=avoidBlocked?t.road.routeAvoiding(from,target,penalty):t.road.route(from,target);
        auto joined=district::taxiJoinPath({p.x,p.z},p.yaw,path,t.road.at(target));
        t.trip=std::move(joined);t.progress=0;t.target=t.road.wrap(target);t.avoid={};t.motion.reset();t.stop.reset();
    }
    void taxiRejoinTraffic(){
        auto p=trafficPose[taxi.slot];
        taxi.s=taxi.road.nearest({p.x,p.z});
        taxi.stage=district::TaxiStage::Idle;taxi.arrived=false;taxi.rejoining=true;
        taxi.recovery.reset();
        taxiPlan(district::taxiReturnTarget(taxi.road,{p.x,p.z}));
    }
    bool taxiQuotePoints(float tx,float tz,float &pickup,float &drop,float &distance)const{
        if(!std::isfinite(tx)||!std::isfinite(tz))return false;
        pickup=taxi.road.nearest({x,z});drop=taxi.road.nearest({tx,tz});
        float pickupDistance=district::cityLength(taxi.road.at(pickup)-district::CityPoint{x,z});
        if(pickupDistance>22.f || district::cityLength(taxi.road.at(drop)-district::CityPoint{tx,tz})>30.f)return false;
        if(pickupDistance<2.8f)pickup=taxi.road.wrap(pickup-5.5f);
        distance=taxi.road.route(pickup,drop).total();
        return distance>=12.f;
    }
    int taxiEstimate(float tx,float tz)const{
        if(taxiQuote(0,tx,tz)<0)return -1;
        float pickup,drop,distance;
        if(!taxiQuotePoints(tx,tz,pickup,drop,distance))return -1;
        auto p=trafficPose[taxi.slot];
        float from=taxi.road.nearest({p.x,p.z});
        return district::taxiEtaSeconds(taxi.road.route(from,pickup).total());
    }
    int taxiQuote(int command,float tx,float tz)const{
        if(!std::isfinite(tx)||!std::isfinite(tz))return -1;
        float pickup,drop,distance;
        if(command==0){
            if(interior || inCar || !taxi.managed || trafficDetached[taxi.slot] ||
               (!taxi.npcOrder && taxi.stage!=district::TaxiStage::Idle) ||
               (taxi.npcOrder && exitActors[5].phase!=5) ||
               !taxiQuotePoints(tx,tz,pickup,drop,distance))return -1;
            return district::taxiFare(distance);
        }
        if(command==9 && inCar && activeCar==taxiCar() && playerSeat!=0 && !taxi.npcOrder){
            drop=taxi.road.nearest({tx,tz});
            if(district::cityLength(taxi.road.at(drop)-district::CityPoint{tx,tz})>30.f)return -1;
            pickup=taxi.road.nearest({trafficPose[taxi.slot].x,trafficPose[taxi.slot].z});
            return district::taxiFare(taxi.rideMetres+taxi.road.route(pickup,drop).total());
        }
        return -1;
    }
    bool taxiCommand(int cmd,float tx,float tz){
        using S=district::TaxiStage;using J=district::TaxiJob;
        if(!std::isfinite(tx)||!std::isfinite(tz))return false;
        if(cmd==0){
            if(interior || inCar || !taxi.managed || trafficDetached[taxi.slot])return false;
            bool canRedirect=taxi.npcOrder && exitActors[5].phase==5;
            if(!canRedirect && (taxi.stage!=S::Idle || taxi.npcOrder))return false;
            float pickup,drop,fareDistance;
            if(!taxiQuotePoints(tx,tz,pickup,drop,fareDistance) || money<district::taxiFare(fareDistance))return false;
            if(canRedirect){
                auto &e=exitActors[5];e.phase=9;e.time=0;
                auto q=district::taxiCurb(taxi.road,taxi.road.nearest({e.x,e.z})+12.f);
                e.goalX=q.x;e.goalZ=q.z;exitPaths[5]=WalkRoute{};
                taxi.npcOrder=false;
            }
            taxi.pickup=pickup;taxi.drop=drop;taxi.stage=S::Pickup;taxi.rejoining=false;
            taxi.rideMetres=0;taxi.wait=0;taxi.arrived=false;taxi.recovery.reset();taxiPlan(pickup);taxiNotice(1);return true;
        }
        if(cmd==1){
            if(taxi.npcOrder || taxi.stage==S::Idle)return false;
            if(taxi.stage==S::Ride || taxi.stage==S::Drop){
                taxi.drop=taxi.road.wrap(taxi.road.nearest({trafficPose[taxi.slot].x,trafficPose[taxi.slot].z})+6);
                taxi.stage=S::Drop;taxi.arrived=false;taxiPlan(taxi.drop);
            }else{
                taxiRejoinTraffic();
            }
            taxiNotice(2);return true;
        }
        if(cmd==2 && !taxi.npcOrder && taxi.stage==S::Ride && inCar && activeCar==taxiCar() && playerSeat!=0){
            taxi.drop=taxi.road.wrap(taxi.road.nearest({trafficPose[taxi.slot].x,trafficPose[taxi.slot].z})+6);
            taxi.stage=S::Drop;taxi.arrived=false;taxiPlan(taxi.drop);return true;
        }
        if(cmd==3 && playerTaxi()){
            if(!taxi.shift && taxi.job==J::Off){taxi.shift=true;taxi.jobCar=activeCar;taxi.jobWait=0;}
            return true;
        }
        if(cmd==4 && taxi.shift){
            taxi.shift=false;taxi.finish=false;
            taxi.jobPayment.cancel();
            if(exitActors[4].phase==7 || exitActors[4].phase==6 || exitActors[4].phase==8){taxi.finish=false;taxi.job=J::Drop;}
            else {
                taxi.job=J::Off;
                if(exitActors[4].phase==5){
                    auto &e=exitActors[4];e.phase=9;e.time=0;
                    auto q=district::taxiCurb(taxi.road,taxi.road.nearest({e.x,e.z})+12.f);
                    e.goalX=q.x;e.goalZ=q.z;exitPaths[4]=WalkRoute{};
                }
            }
            return true;
        }
        if(cmd==5 && taxi.shift && taxi.job==J::Offer && playerTaxi()){
            if(!makeTaxiRider(4,taxi.jobCar,taxi.jobPickup))return false;
            taxi.jobPayment.accept(taxi.jobQuote);
            taxi.job=J::Pickup;taxi.jobMetres=0;taxi.finish=false;return true;
        }
        if(cmd==6 && taxi.job==J::Offer){taxi.job=J::Off;taxi.jobWait=-6;return true;}
        if(cmd==7 && taxi.stage==S::Waiting && !taxi.npcOrder && nearestCar()==taxiCar() && doorSeat(taxiCar())>0){
            requestedSeat=doorSeat(taxiCar());toggleVehicle();return inCar&&activeCar==taxiCar()&&playerSeat!=0;
        }
        if(cmd==8 && taxi.job==J::Ride && playerTaxi() && std::abs(carVelocity)<.55f){
            auto goal=taxi.road.at(taxi.jobDrop);
            if(std::hypot(carX-goal.x,carZ-goal.z)>7.f)return false;
            taxi.finish=true;taxi.job=J::Drop;return true;
        }
        if(cmd==9 && !taxi.npcOrder && inCar && activeCar==taxiCar() && playerSeat!=0 && (taxi.stage==S::Ride||taxi.stage==S::Drop)){
            float d=taxi.road.nearest({tx,tz});
            if(district::cityLength(taxi.road.at(d)-district::CityPoint{tx,tz})>30.f)return false;
            taxi.drop=d;taxi.stage=S::Ride;taxi.arrived=false;taxi.recovery.reset();taxiPlan(d);return true;
        }
        return false;
    }
    ~Game() {
        auto &bi=physics.GetBodyInterface();
        for(auto id:bodies){if(id!=parkedBody||carInWorld)bi.RemoveBody(id);bi.DestroyBody(id);}
    }
    void makeNavGrid(const std::vector<float>& boxes) {
        rcContext ctx(false);
        rcConfig cfg{};
        cfg.cs=.5f;cfg.ch=.25f;cfg.walkableHeight=8;cfg.walkableClimb=2;cfg.walkableRadius=1;
        cfg.maxEdgeLen=24;cfg.maxSimplificationError=1.3f;cfg.minRegionArea=8;cfg.mergeRegionArea=20;cfg.maxVertsPerPoly=6;
        cfg.bmin[0]=-49;cfg.bmin[1]=-1;cfg.bmin[2]=-49;cfg.bmax[0]=49;cfg.bmax[1]=30;cfg.bmax[2]=49;
        rcCalcGridSize(cfg.bmin,cfg.bmax,cfg.cs,&cfg.width,&cfg.height);
        auto h=std::unique_ptr<rcHeightfield,decltype(&rcFreeHeightField)>(rcAllocHeightfield(),rcFreeHeightField);
        if(!h || !rcCreateHeightfield(&ctx,*h,cfg.width,cfg.height,cfg.bmin,cfg.bmax,cfg.cs,cfg.ch))return;
        float verts[]={-49,0,-49,-49,0,49,49,0,49,49,0,-49};
        int tris[]={0,1,2,0,2,3}; unsigned char areas[]={RC_WALKABLE_AREA,RC_WALKABLE_AREA};
        if(!rcRasterizeTriangles(&ctx,verts,4,tris,areas,2,*h,cfg.walkableClimb))return;
        auto ch=std::unique_ptr<rcCompactHeightfield,decltype(&rcFreeCompactHeightfield)>(rcAllocCompactHeightfield(),rcFreeCompactHeightfield);
        if(!ch || !rcBuildCompactHeightfield(&ctx,cfg.walkableHeight,cfg.walkableClimb,*h,*ch))return;
        for(size_t i=0;i+5<boxes.size();i+=6){
            bool valid=true;
            for(size_t j=0;j<6;j++)if(!std::isfinite(boxes[i+j]))valid=false;
            if(!valid || boxes[i+3]<=0 || boxes[i+4]<=0 || boxes[i+5]<=0)continue;
            float bmin[]={boxes[i]-boxes[i+3]/2,-1,boxes[i+2]-boxes[i+5]/2};
            float bmax[]={boxes[i]+boxes[i+3]/2,30,boxes[i+2]+boxes[i+5]/2};
            if(boxes[i+1]+boxes[i+4]*.5f>.65f)rcMarkBoxArea(&ctx,bmin,bmax,RC_NULL_AREA,*ch);
        }
        if(!rcErodeWalkableArea(&ctx,cfg.walkableRadius,*ch) || !rcBuildDistanceField(&ctx,*ch) || !rcBuildRegions(&ctx,*ch,0,cfg.minRegionArea,cfg.mergeRegionArea))return;
        auto cs=std::unique_ptr<rcContourSet,decltype(&rcFreeContourSet)>(rcAllocContourSet(),rcFreeContourSet);
        if(!cs || !rcBuildContours(&ctx,*ch,cfg.maxSimplificationError,cfg.maxEdgeLen,*cs))return;
        auto mesh=std::unique_ptr<rcPolyMesh,decltype(&rcFreePolyMesh)>(rcAllocPolyMesh(),rcFreePolyMesh);
        if(mesh && rcBuildPolyMesh(&ctx,*cs,cfg.maxVertsPerPoly,*mesh))navPolys=mesh->npolys;
    }
    // IDs 0..14 are vehicles, 15..17 traffic, 18..21 pedestrians,
    // 22 the inspector and 23 the parking guard.
    int grabbed=-1;
    float grabX=0,grabY=0,grabZ=0,grabDepth=0,grabDX=0,grabDY=0,grabDZ=0;
    bool trafficDetached[3]{};
    bool trafficHasDriver[3]{true,true,true},streetPatrolDetached=false,cityPatrolDetached=false;
    struct ExitActor {
        int car=-1,seat=0,phase=0;
        bool officer=false,evicted=false,goalSet=false;
        float x=0,z=0,yaw=0,time=0,originX=0,originZ=0,originYaw=0;
        float goalX=0,goalZ=0,stuckTime=0,goalRetry=0;
        int goalAttempts=0;
        district::DoorTransfer transfer;
    };
    std::array<ExitActor,8> exitActors{};
    int evictionSequence=0,evictionSlot=-1;
    struct TaxiService {
        district::TaxiRoad road;
        district::TaxiStage stage=district::TaxiStage::Idle;
        district::TaxiJob job=district::TaxiJob::Off;
        bool shift=false,npcOrder=false,managed=false,finish=false,arrived=false,rejoining=false;
        district::TaxiPath trip,jobRoute;
        float progress=0,target=0,jobRouteTimer=0,jobRouteX=999,jobRouteZ=999;
        int jobRouteStage=-1,jobQuote=0;
        int jobCar=-1,notice=0,event=0,slot=0;
        float s=0,speed=0,pickup=0,drop=0,npcPickup=0,npcDrop=0;
        float jobPickup=0,jobDrop=0,rideMetres=0,jobMetres=0,idle=0,wait=0,jobWait=0,lastX=0,lastZ=0;
        district::RoadAvoidance avoid;
        district::TaxiProgress motion;
        district::TaxiRecovery recovery;
        district::TaxiRiderProgress serviceRider,jobRider;
        district::TaxiJobPayment jobPayment;
        district::StopHold stop;
    } taxi;
    void taxiNotice(int event){taxi.event=event;++taxi.notice;}
    BodyID grabBody(int id) const {
        if(id==6)return policeBody;
        if(id>=15&&id<18)return trafficCars[id-15].body;
        if(id>=9)return spawned[id-9].body;
        if(id>=7)return yardCars[id-7].body;
        return cars[id].body;
    }
    void placeGrabbedVehicle(int id,float xx,float yy,float zz){
        if(id==27){city.policePos={xx,zz};return;}
        if(id>=15&&id<18){
            int i=id-15;trafficPose[i].x=xx;trafficPose[i].z=zz;
            if(trafficBodyCreated[i])physics.GetBodyInterface().SetPositionAndRotation(
                trafficCars[i].body,RVec3(xx,yy,zz),Quat::sRotation(Vec3::sAxisY(),-trafficPose[i].yaw),EActivation::DontActivate);
            return;
        }
        if(id>=24&&id<27){
            auto &c=city.cars[id-24];c.pos={xx,zz};
            if(ensureCityBody(id-24))physics.GetBodyInterface().SetPositionAndRotation(cityBodies[id-24],
                RVec3(xx,yy,zz),Quat::sRotation(Vec3::sAxisY(),-c.yaw),EActivation::DontActivate);
            return;
        }
        if(id<0||id>=15)return;
        if(id==6){policeX=xx;policeZ=zz;}
        else if(id>=9){spawned[id-9].x=xx;spawned[id-9].z=zz;}
        else if(id>=7){yardCars[id-7].x=xx;yardCars[id-7].z=zz;}
        else{cars[id].x=xx;cars[id].z=zz;pushVX[id]=pushVZ[id]=0;}
        float a,z0,x0;vehiclePose(id,x0,z0,a);
        physics.GetBodyInterface().SetPositionAndRotation(grabBody(id),RVec3(xx,yy,zz),
            Quat::sRotation(Vec3::sAxisY(),-a),EActivation::DontActivate);
    }
    int startExitActor(int car,int seat,bool officer,float x,float z,float yaw,bool seated,bool evicted=false){
        int first=officer?6:0,last=officer?8:4;
        for(int i=first;i<last;i++)if(exitActors[i].phase==0){
            auto &e=exitActors[i];e=ExitActor{};e.car=car;e.seat=seat;e.officer=officer;e.evicted=evicted;
            e.originX=x;e.originZ=z;e.originYaw=yaw;e.yaw=yaw;
            auto sp=district::seatPosition(seat);
            e.x=x+std::cos(yaw)*sp.side-std::sin(yaw)*sp.back;
            e.z=z+std::sin(yaw)*sp.side+std::cos(yaw)*sp.back;
            e.phase=seated?1:2;
            if(seated)e.transfer.start(false);else{e.x=x;e.z=z;}
            if(evicted && seated && seat==0){++evictionSequence;evictionSlot=i;}
            exitPaths[i]=WalkRoute{};return i;
        }
        return -1;
    }
    int captureCityPeople(int car,int wantedPerson=-1,bool evicted=false){
        int ci=car-24;if(ci<0||ci>=3)return -1;
        auto &c=city.cars[ci];if(c.external)return -1;
        int needed=0,free=0;
        for(int j=0;j<2;j++){auto &p=city.people[ci*2+j];needed+=p.visible==1||p.visible==3||p.visible==4;}
        for(int j=0;j<4;j++)free+=exitActors[j].phase==0;
        if(needed>free)return -1;
        int selected=-1;
        for(int j=0;j<2;j++){
            auto &p=city.people[ci*2+j];
            if(p.visible!=1&&p.visible!=3&&p.visible!=4)continue;
            bool seated=p.visible>=3;
            int slot=startExitActor(car,p.seat,false,seated?c.pos.x:p.pos.x,
                seated?c.pos.z:p.pos.z,seated?c.yaw:p.yaw,seated,evicted);
            if(ci*2+j==wantedPerson)selected=slot;
        }
        if(needed){
            if(!c.taken)city.take(ci,true);
            c.external=true;c.taken=true;c.passenger=false;
            city.people[2*ci].visible=city.people[2*ci+1].visible=0;
        }else city.take(ci);
        return selected;
    }
    void updateExitActors(float dt){
        for(int i=0;i<8;i++){
            auto &e=exitActors[i];if(pedestrianInjuries[14+i].down()||!e.phase||e.phase>=5||grabbed==28+i)continue;
            e.time+=dt;
            if(e.phase==1||e.phase==4){
                bool done=e.transfer.tick(dt);
                float a=e.originYaw,x=e.originX,z=e.originZ;
                auto sp=district::seatPosition(e.seat);
                float sx=x+std::cos(a)*sp.side-std::sin(a)*sp.back;
                float sz=z+std::sin(a)*sp.side+std::cos(a)*sp.back;
                float side=district::seatDoorSide(e.seat)*1.8f,back=district::seatDoorBack(e.seat);
                float dx=x+std::cos(a)*side-std::sin(a)*back;
                float dz=z+std::sin(a)*side+std::cos(a)*back;
                float q=e.transfer.outside();e.x=sx+(dx-sx)*q;e.z=sz+(dz-sz)*q;
                if(done){
                    if(e.phase==1){e.phase=2;exitPaths[i]=WalkRoute{};}
                    else{
                        if(e.car>=15&&e.car<18){trafficHasDriver[e.car-15]=true;trafficDetached[e.car-15]=false;
                            auto &path=trafficPathFor(e.car-15);trafficDistance[e.car-15]=path.nearest(x,z);}
                        if(e.car==6){streetPatrolDetached=false;officerX=-1000;policeState=0;parkedPost=-2;}
                        if(e.car==27){cityPatrolDetached=false;city.officerVisible=false;city.playerControl=false;
                            city.policeMode=district::CityLife::ReturnPatrol;city.policeS=city.road.nearest(city.policePos);}
                        e=ExitActor{};
                    }
                }
                continue;
            }
            if(e.phase==2){
                if(e.evicted){
                    // Former occupants remain in the world and walk away from the door.
                    // Never reboard a car which now belongs to the player.
                    e.goalRetry=std::max(0.f,e.goalRetry-dt);
                    if(!e.goalSet && e.goalRetry<=0){
                        float best=-1e9f;
                        for(float radius:{4.f,7.f,11.f}){
                            for(int k=0;k<8;k++){
                                float a=e.originYaw+float(k+e.goalAttempts)*.78539816f;
                                float tx=e.originX+std::cos(a)*radius,tz=e.originZ+std::sin(a)*radius;
                                if(e.goalAttempts>0 && std::hypot(tx-e.goalX,tz-e.goalZ)<2.f)continue;
                                if(!walkClear(tx,tz))continue;
                                float score=groundHeight(tx,tz)*20.f-std::hypot(tx-e.x,tz-e.z);
                                if(score>best){best=score;e.goalX=tx;e.goalZ=tz;e.goalSet=true;}
                            }
                        }
                        e.goalRetry=1.f;
                    }
                    if(e.goalSet && std::hypot(e.x-e.goalX,e.z-e.goalZ)>.55f){
                        float oldX=e.x,oldZ=e.z;
                        walkToward(exitPaths[i],e.x,e.z,e.yaw,e.goalX,e.goalZ,1.55f*dt,dt);
                        if(std::hypot(e.x-oldX,e.z-oldZ)<.01f*dt)e.stuckTime+=dt;
                        else e.stuckTime=0;
                        if(e.stuckTime>5.f){
                            e.goalSet=false;e.stuckTime=0;e.goalRetry=0;++e.goalAttempts;
                            exitPaths[i]=WalkRoute{};
                        }
                    }
                    // Release the slot only outside the player's vicinity.
                    float px=inCar?carX:x,pz=inCar?carZ:z;
                    if(e.time>25.f && std::hypot(e.x-px,e.z-pz)>45.f)e=ExitActor{};
                    continue;
                }
                if(e.car>=24&&e.car<27){
                    float tx=25.f,tz=5.1f;
                    if(std::hypot(e.x-tx,e.z-tz)<1.f){
                        int ci=e.car-24;
                        bool others=false;
                        for(int j=0;j<6;j++)if(j!=i&&exitActors[j].phase&&exitActors[j].car==e.car)others=true;
                        if(!others){
                            auto &c=city.cars[ci];c.external=false;c.passenger=false;c.mode=district::CityLife::Shop;c.timer=0;
                            city.people[2*ci].pos={150,3};city.people[2*ci].visible=2;
                            c.foot={{150,3},{150,0}};c.footNext=0;
                        }
                        e=ExitActor{};continue;
                    }
                    exitWalk(i,tx,tz,1.55f,dt);
                }else if(grabbed==e.car || (inCar&&activeCar==e.car)){
                    float a=e.originYaw,tx=e.originX+std::cos(a)*district::seatDoorSide(e.seat)*3.f;
                    float tz=e.originZ+std::sin(a)*district::seatDoorSide(e.seat)*3.f;
                    // Clear the door before waiting for the car.
                    float d=std::hypot(tx-e.x,tz-e.z);
                    if(d>.15f){float q=std::min(d,1.55f*dt)/d;e.x+=(tx-e.x)*q;e.z+=(tz-e.z)*q;}
                }else{
                    float x,z,a;vehiclePose(e.car,x,z,a);
                    auto sp=district::seatPosition(e.seat);
                    float side=district::seatDoorSide(e.seat)*1.8f,back=district::seatDoorBack(e.seat);
                    float tx=x+std::cos(a)*side-std::sin(a)*back,tz=z+std::sin(a)*side+std::cos(a)*back;
                    exitWalk(i,tx,tz,1.7f,dt);
                    if(std::hypot(e.x-tx,e.z-tz)<.85f){
                        e.originX=x;e.originZ=z;e.originYaw=a;e.phase=4;e.transfer.start(true);
                    }
                }
            }
        }
    }
    bool grabSelect(float ox,float oy,float oz,float dx,float dy,float dz){
        if(grabbed>=0)return false;
        float limit=22.f,best=limit;
        float wall=ray(ox,oy,oz,dx*limit,dy*limit,dz*limit)*limit;
        int selected=-1;float cx=0,cy=0,cz=0;
        auto test=[&](int id,float x,float y,float z,float a,float hw,float hh,float hl){
            float c=std::cos(a),sn=std::sin(a);
            float o[3]={(ox-x)*c+(oz-z)*sn,oy-y,(ox-x)*sn-(oz-z)*c};
            float v[3]={dx*c+dz*sn,dy,dx*sn-dz*c},h[3]={hw,hh,hl};
            float lo=0,hi=limit;
            for(int j=0;j<3;j++){
                if(std::abs(v[j])<.00001f){if(std::abs(o[j])>h[j])return;continue;}
                float t1=(-h[j]-o[j])/v[j],t2=(h[j]-o[j])/v[j];
                if(t1>t2)std::swap(t1,t2);
                lo=std::max(lo,t1);hi=std::min(hi,t2);
                if(lo>hi)return;
            }
            if(hi<0||lo>=best||lo>wall+.45f)return;
            selected=id;best=lo;cx=x;cy=y;cz=z;
        };
        for(int i=0;i<15;i++){
            if(!vehicleExists(i)||(inCar&&activeCar==i))continue;
            float x0,z0,a;vehiclePose(i,x0,z0,a);
            test(i,x0,groundHeight(x0,z0)+.72f,z0,a,1.08f,.75f,2.4f);
        }
        for(int i=0;i<3;i++){auto q=trafficPose[i];test(15+i,q.x,groundHeight(q.x,q.z)+.72f,q.z,q.yaw,1.08f,.75f,2.4f);}
        if(npcReady)for(int i=0;i<4;i++){float x0=npcPositions[2*i],z0=npcPositions[2*i+1];test(18+i,x0,groundHeight(x0,z0)+.95f,z0,0,.32f,.92f,.32f);}
        if(officerX>-900)test(22,officerX,groundHeight(officerX,officerZ)+.95f,officerZ,0,.32f,.92f,.32f);
        test(23,guardX,groundHeight(guardX,guardZ)+.95f,guardZ,0,.32f,.92f,.32f);
        for(int i=0;i<3;i++)if(!(inCar&&activeCar==24+i)){
            const auto &c=city.cars[i];test(24+i,c.pos.x,groundHeight(c.pos.x,c.pos.z)+.72f,c.pos.z,c.yaw,1.08f,.75f,2.4f);
        }
        test(27,city.policePos.x,groundHeight(city.policePos.x,city.policePos.z)+.72f,
             city.policePos.z,city.policeYaw,1.08f,.75f,2.4f);
        for(int i=0;i<6;i++)if(city.people[i].visible==1&&!city.cars[i/2].external){
            auto p=city.people[i].pos;test(36+i,p.x,groundHeight(p.x,p.z)+.95f,p.z,0,.32f,.92f,.32f);
        }
        if(city.officerVisible)test(42,city.officer.x,groundHeight(city.officer.x,city.officer.z)+.95f,city.officer.z,0,.32f,.92f,.32f);
        test(43,stationX,groundHeight(stationX,stationZ)+.95f,stationZ,0,.32f,.92f,.32f);
        for(int i=0;i<8;i++)if(exitActors[i].phase){
            const auto &e=exitActors[i];test(28+i,e.x,groundHeight(e.x,e.z)+.95f,e.z,0,.32f,.92f,.32f);
        }
        if(selected<0)return false;
        if(selected>=36&&selected<42){
            int person=selected-36;int slot=captureCityPeople(24+person/2,person);
            if(slot<0)return false;selected=28+slot;
        }else if(selected>=24 && selected<27){
            captureCityPeople(selected);
            if(!city.cars[selected-24].taken)return false;
        }
        else if(selected>=15&&selected<18&&trafficHasDriver[selected-15]){
            auto p=trafficPose[selected-15];
            if(startExitActor(selected,0,false,p.x,p.z,p.yaw,true)<0)return false;
            trafficHasDriver[selected-15]=false;trafficDetached[selected-15]=true;
        }
        if(selected==6&&officerX<-900&&!streetPatrolDetached){
            if(startExitActor(6,0,true,policeX,policeZ,policeYaw,true)<0)return false;
            if(npcCases[0].subject>=0){
                releaseNpc(npcCases[0].subject);npcCases[0]=NpcCase{};
                npcOfficerPath[0]=WalkRoute{};
            }
            if(playerResponder==Responder::Street){
                playerResponder=Responder::None;pendingFine=0;
            }
            streetPatrolDetached=true;patrolTransfer[0].cancel();policeState=0;
        }
        if(selected==27){
            if(cityPlayerCase)endCityPlayerCase();
            if(npcCases[1].subject>=0){
                releaseNpc(npcCases[1].subject);npcCases[1]=NpcCase{};
                npcOfficerPath[1]=WalkRoute{};
            }
            city.playerControl=false;city.policeSpeed=0;
            if(!city.officerVisible&&!cityPatrolDetached){
                if(startExitActor(27,0,true,city.policePos.x,city.policePos.z,city.policeYaw,true)<0)return false;
                cityPatrolDetached=true;city.playerControl=true;patrolTransfer[1].cancel();
            }
        }
        if(selected==42){
            cityReturning=false;city.playerControl=true;patrolTransfer[1].cancel();
            if(cityPlayerCase)endCityPlayerCase();
            cityReturning=false;city.officerVisible=true;city.playerControl=true;
        }
        grabbed=selected;grabX=cx;grabY=cy;grabZ=cz;
        grabDepth=std::clamp((cx-ox)*dx+(cy-oy)*dy+(cz-oz)*dz,1.5f,20.f);
        grabDX=cx-(ox+dx*grabDepth);grabDY=cy-(oy+dy*grabDepth);grabDZ=cz-(oz+dz*grabDepth);
        if(selected==6||selected==22){patrolSteering[0].reset();officerPath=WalkRoute{};}
        return true;
    }
    void grabMove(float ox,float oy,float oz,float dx,float dy,float dz){
        if(grabbed<0)return;
        for(const auto &e:exitActors)if((e.phase==1||e.phase==4)&&e.car==grabbed)return;
        float xx=std::clamp(ox+dx*grabDepth+grabDX,-68.f,68.f);
        float zz=std::clamp(oz+dz*grabDepth+grabDZ,-68.f,68.f);
        bool person=(grabbed>=18&&grabbed<24)||grabbed>=28;
        float floor=groundHeight(xx,zz)+(person?.95f:.72f);
        float yy=std::clamp(oy+dy*grabDepth+grabDY,floor,60.f);
        grabX=xx;grabY=yy;grabZ=zz;
        if(grabbed>=28&&grabbed<36){auto &e=exitActors[grabbed-28];e.x=xx;e.z=zz;e.phase=2;e.transfer.cancel();exitPaths[grabbed-28]=WalkRoute{};}
        else if(grabbed==42){city.officer={xx,zz};}
        else if(grabbed==43){stationX=xx;stationZ=zz;}
        else if(grabbed>=24)placeGrabbedVehicle(grabbed,xx,yy,zz);
        else if(grabbed<15)placeGrabbedVehicle(grabbed,xx,yy,zz);
        else if(grabbed<18)placeGrabbedVehicle(grabbed,xx,yy,zz);
        else if(grabbed<22){npcPositions[(grabbed-18)*2]=xx;npcPositions[(grabbed-18)*2+1]=zz;}
        else if(grabbed==22){officerX=xx;officerZ=zz;}
        else{guardX=xx;guardZ=zz;}
    }
    void grabRelease(){
        if(grabbed<0)return;
        int id=grabbed;grabbed=-1;
        if(id>=28&&id<36){exitPaths[id-28]=WalkRoute{};return;}
        if(id==42){cityReturning=true;city.playerControl=true;return;}
        if(id==43){stationReturning=true;stationPath=WalkRoute{};return;}
        if(id==27){
            float xx=grabX,zz=grabZ,a=city.policeYaw;
            bool clear=policeClear(xx,zz,a,id);
            for(int ring=1;!clear&&ring<=12;ring++)for(int k=0;k<16&&!clear;k++){
                float angle=k*6.2831853f/16,px=grabX+ring*.5f*std::cos(angle),pz=grabZ+ring*.5f*std::sin(angle);
                if(policeClear(px,pz,a,id)){xx=px;zz=pz;clear=true;}
            }
            city.policePos={xx,zz};city.policeS=city.road.nearest(city.policePos);
            city.policeMode=district::CityLife::ReturnPatrol;city.patrolRestState=0;
            city.policeAvoidance={};city.policeSpeed=0;
            city.playerControl=cityPatrolDetached||cityReturning;
        }else if(id>=24){
            auto &c=city.cars[id-24];float xx=grabX,zz=grabZ;
            bool clear=policeClear(xx,zz,c.yaw,id);
            for(int ring=1;!clear&&ring<=12;ring++)for(int k=0;k<16&&!clear;k++){
                float a=k*6.2831853f/16,px=grabX+ring*.5f*std::cos(a),pz=grabZ+ring*.5f*std::sin(a);
                if(policeClear(px,pz,c.yaw,id)){xx=px;zz=pz;clear=true;}
            }
            placeGrabbedVehicle(id,xx,groundHeight(xx,zz)+.68f,zz);
        }else if(id<15){
            float vx,vz,a;vehiclePose(id,vx,vz,a);
            float xx=grabX,zz=grabZ;
            bool clear=policeClear(xx,zz,a,id);
            for(int ring=1;!clear&&ring<=12;ring++)for(int k=0;k<16&&!clear;k++){
                float angle=k*6.2831853f/16;
                float px=grabX+ring*.5f*std::cos(angle),pz=grabZ+ring*.5f*std::sin(angle);
                if(policeClear(px,pz,a,id)){xx=px;zz=pz;clear=true;}
            }
            placeGrabbedVehicle(id,xx,groundHeight(xx,zz)+.68f,zz);
        }
        else if(id<18){
            int i=id-15;const auto &path=trafficPathFor(i);
            if(!trafficHasDriver[i]){trafficDetached[i]=true;return;}
            float d=path.nearest(grabX,grabZ);auto q=trafficLanePose(path.at(d));
            if(std::hypot(q.x-grabX,q.z-grabZ)<1.f){trafficDistance[i]=d;trafficDetached[i]=false;}
            else trafficDetached[i]=true;
        }else if(id==22){officerPath=WalkRoute{};}
        else if(id==23){guardPath=WalkRoute{};guardReturnStage=0;}
    }
    float ray(float px,float py,float pz,float dx,float dy,float dz) const {
        RRayCast r(RVec3(px,py,pz),Vec3(dx,dy,dz));RayCastResult hit;
        if(physics.GetNarrowPhaseQuery().CastRay(r,hit))return hit.mFraction;
        return 1.f;
    }
    float trafficSweep(float px,float pz,float dx,float dz,float yaw,float hw,float hl)const{
        float fraction=1.f;
        if(hw>.5f)eachVehicle([&](int id,float x,float z,float a){
            if(inCar&&id==activeCar)return;
            fraction=std::min(fraction,district::vehicleVehicleTravel(px,pz,yaw,dx,dz,x,z,a,hw,hl));
        });
        // City cars are already included above. Sampling their overlap a
        // second time could stop the player a whole frame before contact.
        if(hw>.5f && city.towMode!=district::CityLife::TowIdle){
            auto f=district::cityForward(city.towYaw);
            for(float offset : {1.1f,-1.3f}){
                auto p=city.towPos+f*offset;
                fraction=std::min(fraction,district::vehicleVehicleTravel(
                    px,pz,yaw,dx,dz,p.x,p.z,city.towYaw,hw,hl));
            }
        }
        return fraction;
    }
    float stationFall=0;
    std::array<district::PedestrianImpact,22> pedestrianInjuries{};
    void hitPedestrian(int id,float speed){
        if(id>=50){districtWalkers.hit(id-50,speed);return;}
        if(id>=0 && id<22)pedestrianInjuries[id].hit(speed);
    }
    void updatePedestrianInjuries(float dt){
        for(int i=0;i<22;i++){
            float px=0,pz=0;
            if(i<4){px=npcPositions[2*i];pz=npcPositions[2*i+1];}
            else if(i==4){px=officerX;pz=officerZ;}
            else if(i==5){px=guardX;pz=guardZ;}
            else if(i==6){px=stationX;pz=stationZ;}
            else if(i<13){px=city.people[i-7].pos.x;pz=city.people[i-7].pos.z;}
            else if(i==13){px=city.officer.x;pz=city.officer.z;}
            else {px=exitActors[i-14].x;pz=exitActors[i-14].z;}
            auto &injury=pedestrianInjuries[i];
            injury.tick(dt,std::hypot(px-(inCar?carX:x),pz-(inCar?carZ:z))>115.f);
            if(i<6)npcFall[i]=injury.dead?1.f:injury.fall;
            if(i==6)stationFall=injury.dead?1.f:injury.fall;
            if(i>=7 && i<13)city.people[i-7].injured=injury.down();
        }
    }
    // All visible outdoor pedestrians share collision rules, regardless of
    // which subsystem created them. IDs 0..5 retain their existing fall state.
    template<class Visit> void eachPerson(Visit visit) const {
        if(npcReady)for(int i=0;i<4;i++)if(grabbed!=18+i && !pedestrianInjuries[i].down())
            visit(npcPositions[i*2],npcPositions[i*2+1],i);
        if(officerVisible()&&grabbed!=22&&!pedestrianInjuries[4].down())visit(officerX,officerZ,4);
        if(grabbed!=23&&!pedestrianInjuries[5].down())visit(guardX,guardZ,5);
        if(grabbed!=43&&!pedestrianInjuries[6].down())visit(stationX,stationZ,6);
        for(int i=0;i<6;i++)if(city.people[i].visible==1&&!pedestrianInjuries[7+i].down())
            visit(city.people[i].pos.x,city.people[i].pos.z,7+i);
        if(city.officerVisible&&!pedestrianInjuries[13].down())visit(city.officer.x,city.officer.z,13);
        for(int i=0;i<districtWalkers.active;i++){
            const auto &p=districtWalkers.people[i];if(!p.injury.down())visit(p.x,p.z,50+i);
        }
        for(int i=0;i<8;i++){
            const auto &e=exitActors[i];
            if(!pedestrianInjuries[14+i].down() && e.phase && e.phase!=7 && !((e.phase==1||e.phase==4||e.phase==6||e.phase==8)&&!e.transfer.onFoot()) && grabbed!=28+i)
                visit(e.x,e.z,14+i);
        }
    }
    float travel(float dx,float dz) const {
        float len=std::hypot(dx,dz);if(len<.00001f)return 1;
        float ux=dx/len,uz=dz/len,f=interior?1.f:trafficSweep(x,z,dx,dz,0,.27f,.27f),rad=.27f;
        if(!interior){
            int count=std::max(1,int(std::ceil(len/.06f)));
            eachVehicle([&](int,float cx,float cz,float a){
                float ground=groundHeight(cx,cz);
                using S=district::VehicleSurface;
                float next=jumpY;
                if(S::follow(S::localX(x-cx,z-cz,a),S::localZ(x-cx,z-cz,a),
                             S::localX(x+dx-cx,z+dz-cz,a),S::localZ(x+dx-cx,z+dz-cz,a),
                             jumpY,ground,jumpV<=0,next))return;
                for(int k=1;k<=count;k++){
                    float t=float(k)/count;
                    float lx=district::VehicleSurface::localX(x+dx*t-cx,z+dz*t-cz,a);
                    float lz=district::VehicleSurface::localZ(x+dx*t-cx,z+dz*t-cz,a);
                    if(district::VehicleSurface::blocks(lx,lz,jumpY,ground)){
                        // Allow an actor already touching a car to move away from it.
                        float ox=district::VehicleSurface::localX(x-cx,z-cz,a);
                        float oz=district::VehicleSurface::localZ(x-cx,z-cz,a);
                        if(k==1 && district::VehicleSurface::blocks(ox,oz,jumpY,ground) &&
                           lx*lx+lz*lz>ox*ox+oz*oz)continue;
                        f=std::min(f,float(k-1)/count);break;
                    }
                }
            });
        }
        for(float offset : {-rad,0.f,rad}){
            float t=ray(x-uz*offset,.85f+jumpY,z+ux*offset,ux*(len+rad),0,uz*(len+rad));
            // Thin raised barriers can pass above the waist ray; sample torso too.
            t=std::min(t,ray(x-uz*offset,(crouchPose>.5f?1.02f:1.05f)+jumpY,z+ux*offset,ux*(len+rad),0,uz*(len+rad)));
            if(!interior && hasYardGate && std::abs(x+61)<4.f && std::abs(z-54)<2.f){
                float angle=std::clamp(yardGateLift/2.8f,0.f,1.f)*1.48352986f;
                for(float h=.35f;h<=(crouchPose>.5f?1.1f:1.7f);h+=.12f){
                    if(h+jumpY<1.05f-.1f || h+jumpY>1.05f+4.7f*std::sin(angle)+.1f)continue;
                    t=std::min(t,ray(x-uz*offset,h+jumpY,z+ux*offset,ux*(len+rad),0,uz*(len+rad)));
                }
            }
            if(t<1) f=std::min(f,std::max(0.f,(t*(len+rad)-rad-.008f)/len));
        }
        if(!interior)for(const auto &p:poles){
            if((!p.falling || (p.angle>=1.3f && jumpY<.45f)) && jumpY<p.height)
                f=std::min(f,district::poleTravel(p,x,z,dx,dz,rad));
        }
        if(!interior && jumpY<1.65f)
            eachPerson([&](float px,float pz,int){
                f=std::min(f,district::personTravel(x,z,dx,dz,px,pz,.62f));
            });
        return f;
    }
    bool ensureCityBody(int i){
        auto &c=city.cars[i];auto &bi=physics.GetBodyInterface();
        if(!cityBodyCreated[i]){
            BodyCreationSettings bs(new BoxShape(Vec3(1.025f,.68f,2.275f)),
                RVec3(c.pos.x,.68f,c.pos.z),Quat::sRotation(Vec3::sAxisY(),-c.yaw),EMotionType::Static,0);
            cityBodies[i]=bi.CreateAndAddBody(bs,EActivation::DontActivate);
            if(cityBodies[i].IsInvalid())return false;
            cityBodyCreated[i]=cityBodyInWorld[i]=true;bodies.push_back(cityBodies[i]);
        }else{
            bi.SetPositionAndRotation(cityBodies[i],RVec3(c.pos.x,.68f,c.pos.z),
                Quat::sRotation(Vec3::sAxisY(),-c.yaw),EActivation::DontActivate);
            if(!cityBodyInWorld[i]){bi.AddBody(cityBodies[i],EActivation::DontActivate);cityBodyInWorld[i]=true;}
        }
        return true;
    }
    bool ensureTrafficBody(int i){
        auto &c=trafficCars[i];auto p=trafficPose[i];auto &bi=physics.GetBodyInterface();
        if(!trafficBodyCreated[i]){
            BodyCreationSettings bs(new BoxShape(Vec3(1.025f,.68f,2.275f)),
                RVec3(p.x,.68f,p.z),Quat::sRotation(Vec3::sAxisY(),-p.yaw),EMotionType::Static,0);
            c.body=bi.CreateAndAddBody(bs,EActivation::DontActivate);
            if(c.body.IsInvalid())return false;
            trafficBodyCreated[i]=trafficBodyInWorld[i]=true;bodies.push_back(c.body);
        }else{
            bi.SetPositionAndRotation(c.body,RVec3(p.x,.68f,p.z),Quat::sRotation(Vec3::sAxisY(),-p.yaw),EActivation::DontActivate);
            if(!trafficBodyInWorld[i]){bi.AddBody(c.body,EActivation::DontActivate);trafficBodyInWorld[i]=true;}
        }
        return true;
    }
    int doorSeat(int car) const {
        float cx,cz,a;vehiclePose(car,cx,cz,a);
        return district::nearestDoor(x,z,cx,cz,a);
    }
    int nearestCar() const {
        if(interior || inCar)return -1;
        int best=-1;float distance=1.36f;
        for(int i:district::interactionVehicleSlots()){
            if(!vehicleExists(i))continue;
            if(i>=24&&i<27 && !city.canTake(i-24) &&
               (city.cars[i-24].mode!=district::CityLife::Drive || std::abs(city.cars[i-24].speed)>1.2f))continue;
            if(i==6 && (!officerVisible() || policeState!=0))continue;
            if(i==27 && (!city.officerVisible || cityPlayerCase || npcCases[1].subject>=0 ||
                         cityPatrolDetached || patrolTransfer[1].active))continue;
            float cx,cz,a;vehiclePose(i,cx,cz,a);
            int seat=district::nearestDoor(x,z,cx,cz,a,distance);
            if(seat<0)continue;
            if(i>=15&&i<18 && district::trafficBoarding(trafficVelocity[i-15],trafficHasDriver[i-15],
                trafficDetached[i-15],seat)==district::TrafficBoarding::Blocked)continue;
            if(i>=24&&i<27 && !city.canTake(i-24) && seat!=0){
                const auto &p=city.people[2*(i-24)+1];
                if(p.visible>=3 && p.seat==seat)continue;
            }
            if(i>=15&&i<18 && seat==0 && trafficHasDriver[i-15]){
                bool free=false;for(int k=0;k<4;k++)free|=exitActors[k].phase==0;
                if(!free)continue;
            }
            float side=district::seatDoorSide(seat)*1.55f,back=district::seatDoorBack(seat);
            float dx=cx+std::cos(a)*side-std::sin(a)*back-x;
            float dz=cz+std::sin(a)*side+std::cos(a)*back-z;
            float d=std::hypot(dx,dz);
            // The ray ends outside the body so walls and other cars block access.
            if(d>.15f && ray(x,1.f,z,dx*(1.f-.12f/d),0,dz*(1.f-.12f/d))<.98f)continue;
            distance=d;best=i;
        }
        return best;
    }
    bool canEnter() const { return nearestCar()>=0; }
    // Initiate eviction before the player's boarding animation starts. The
    // occupied vehicle remains where it is while its driver uses the door.
    int prepareDriverExit(int index){
        if(inCar || nearestCar()!=index || doorSeat(index)!=0)return -1;
        if(index>=15&&index<18){
            int i=index-15;
            if(!trafficHasDriver[i])return 0;
            if(district::trafficBoarding(trafficVelocity[i],true,trafficDetached[i],0)==district::TrafficBoarding::Blocked)
                return -1;
            auto p=trafficPose[i];
            if(!ensureTrafficBody(i))return -1;
            if(startExitActor(index,0,false,p.x,p.z,p.yaw,true,true)<0)return -1;
            for(auto &e:exitActors)if(e.phase && !e.officer && e.car==index){
                e.evicted=true;e.goalSet=false;
                if(e.phase==4){e.phase=2;e.transfer.cancel();}
            }
            trafficHasDriver[i]=false;trafficDetached[i]=trafficClaimed[i]=true;trafficVelocity[i]=0;
            reportViolation(1);return 1;
        }
        if(index>=24&&index<27){
            int i=index-24;
            if(city.people[2*i].visible<3)return 0;
            if(!ensureCityBody(i))return -1;
            if(captureCityPeople(index,2*i,true)<0)return -1;
            reportViolation(1);return 1;
        }
        return 0;
    }
    bool driverExitReady(int car) const {
        for(const auto &e:exitActors)if(e.phase && e.evicted && e.car==car && e.seat==0){
            auto door=district::taxiDoor({e.originX,e.originZ},e.originYaw,0,1.55f);
            if(!district::driverExitClear(e.phase==1,std::hypot(e.x-door.x,e.z-door.z)))return false;
        }
        return true;
    }
    void toggleVehicle(bool remoteExit=false){
        auto &bi=physics.GetBodyInterface();
        if(!inCar){
            int index=nearestCar();if(index<0)return;
            int seat=doorSeat(index);if(seat<0 || (requestedSeat>=0&&requestedSeat!=seat)){requestedSeat=-1;return;}
            bool tookDriver=false;
            activeCar=index;playerSeat=seat;requestedSeat=-1;
            if(index==27){
                carX=city.policePos.x;carZ=city.policePos.z;carYaw=city.policeYaw;preciseFuel=cityPoliceFuel;
                // This patrol uses simulated poses, not the last parked Jolt
                // body. Never leave a stale body marked as removed on exit.
                parkedBody=BodyID();
                city.playerControl=true;cityReturning=false;
            }else if(index>=24){
                auto &c=city.cars[index-24];
                if(seat==0 || c.mode!=district::CityLife::Drive){
                    tookDriver=seat==0 && city.people[2*(index-24)].visible>=3;
                    captureCityPeople(index,-1,true);
                    if(!c.taken){activeCar=0;playerSeat=0;return;}
                }
                carX=c.pos.x;carZ=c.pos.z;carYaw=c.yaw;preciseFuel=c.fuel;
                parkedBody=BodyID();
                if(cityBodyCreated[index-24]&&cityBodyInWorld[index-24]){
                    parkedBody=cityBodies[index-24];bi.RemoveBody(parkedBody);cityBodyInWorld[index-24]=false;
                }
            }
            else if(index>=15&&index<18){
                int i=index-15;auto p=trafficPose[i];
                auto access=district::trafficBoarding(trafficVelocity[i],trafficHasDriver[i],trafficDetached[i],seat);
                if(access==district::TrafficBoarding::Blocked){activeCar=0;playerSeat=0;return;}
                bool take=access==district::TrafficBoarding::Take;
                if(take){
                    tookDriver=seat==0 && trafficHasDriver[i];
                    // Allocate the body before changing the driver's state.
                    if(!ensureTrafficBody(i)){activeCar=0;playerSeat=0;return;}
                    if(trafficHasDriver[i] && startExitActor(index,0,false,p.x,p.z,p.yaw,true,true)<0){
                        bi.RemoveBody(trafficCars[i].body);trafficBodyInWorld[i]=false;activeCar=0;playerSeat=0;return;
                    }
                    for(auto &e:exitActors)if(e.phase && !e.officer && e.car==index){
                        e.evicted=true;e.goalSet=false;
                        if(e.phase==4){e.phase=2;e.transfer.cancel();}
                    }
                    trafficHasDriver[i]=false;trafficDetached[i]=trafficClaimed[i]=true;
                    trafficVelocity[i]=0;
                    bi.RemoveBody(trafficCars[i].body);trafficBodyInWorld[i]=false;
                }
                carX=p.x;carZ=p.z;carYaw=p.yaw;preciseFuel=trafficCars[i].fuel;
                parkedBody=take?trafficCars[i].body:BodyID();
            }
            else if(index==6){carX=policeX;carZ=policeZ;carYaw=policeYaw;preciseFuel=policeFuel;parkedBody=policeBody;}
            else{auto &car=index>=9?spawned[index-9]:index>=7?yardCars[index-7]:cars[index];carX=car.x;carZ=car.z;carYaw=car.yaw;preciseFuel=car.fuel;parkedBody=car.body;}
            engineRunning=parkedEngine[activeCar];playerBeacon=vehicleBeacon[activeCar];
            equipmentUsed[activeCar]=true;starterTime=0;doorLocked[activeCar]=false;lockForceTime=0;
            if(index<15)bi.RemoveBody(parkedBody);carInWorld=false;inCar=true;
            if(tookDriver)reportViolation(1);
            steering=bodyRoll=bodyPitch=footVX=footVZ=0;motionYaw=carYaw;
            jumpY=jumpV=0;carLook=0;yaw=carYaw;pitch=-.09f;
        }else{
            if(!remoteExit && std::abs(carVelocity)>1.2f)return;
            float side=district::seatDoorSide(playerSeat);
            float back=district::seatDoorBack(playerSeat);
            float dx=side*std::cos(carYaw)*1.65f-std::sin(carYaw)*(back-.22f);
            float dz=side*std::sin(carYaw)*1.65f+std::cos(carYaw)*(back-.22f);
            if(!remoteExit){
                // Exit through the same door used for entry.
                if(ray(carX,.8f,carZ,dx,0,dz)<1.f)return;
                bool occupied=false;
                eachPerson([&](float px,float pz,int){
                    if(std::hypot(carX+dx-px,carZ+dz-pz)<.70f)occupied=true;
                });
                if(occupied)return;
            }
            parkedEngine[activeCar]=engineRunning;
            vehicleBeacon[activeCar]=playerBeacon;
            if(!engineRunning)vehicleLight[activeCar]=0;
            starterTime=0;
            doorLocked[activeCar]=false;lockForceTime=0;
            x=carX+dx;z=carZ+dz;yaw=carYaw;heading=yaw;inCar=false;carVelocity=0;playerSeat=0;
            if(activeCar<15){
                bi.SetPositionAndRotation(parkedBody,RVec3(carX,carCenterY,carZ),Quat::sRotation(Vec3::sAxisY(),-carYaw),EActivation::DontActivate);
                bi.AddBody(parkedBody,EActivation::DontActivate);
            }
            carInWorld=true;
            if(activeCar==27){
                city.policePos={carX,carZ};city.policeYaw=carYaw;cityPoliceFuel=preciseFuel;
                city.policeS=city.road.nearest(city.policePos);city.policeSpeed=0;
                cityReturning=city.officerVisible;city.playerControl=cityReturning;playerBeacon=false;
            }else if(activeCar>=24){auto &c=city.cars[activeCar-24];c.pos={carX,carZ};c.yaw=carYaw;c.fuel=preciseFuel;playerBeacon=false;
                if(c.taken && ensureCityBody(activeCar-24))parkedBody=cityBodies[activeCar-24];
            }
            else if(activeCar>=15&&activeCar<18){
                int i=activeCar-15;trafficPose[i]={carX,carZ,carYaw};trafficCars[i].fuel=preciseFuel;
                if(trafficClaimed[i])ensureTrafficBody(i);
                playerBeacon=false;
            }
            else if(activeCar==6){policeX=carX;policeZ=carZ;policeYaw=carYaw;policeFuel=preciseFuel;playerBeacon=false;if(policeState!=3)policeState=wanted>0?2:0;}else{auto &car=activeCar>=9?spawned[activeCar-9]:activeCar>=7?yardCars[activeCar-7]:cars[activeCar];playerBeacon=false;car.x=carX;car.z=carZ;car.yaw=carYaw;car.fuel=preciseFuel;}
        }
    }
    // Search near the camera's ground projection without placing the player in geometry.
    bool teleportStaffOpen=false,teleportLockerOpen=false;
    bool teleportSpot(float px,float pz,float &height) const {
        if(!std::isfinite(px)||!std::isfinite(pz))return false;
        if(interior){
            float center=90+interior*20;
            if(px<(interior==5?180.35f:center-4.7f)||px>center+4.7f||std::abs(pz)>4.7f)return false;
            if(interior==5){
                if((cellTime>0||fineDue) && ((z<0)!=(pz<0)))return false;
                if(!teleportLockerOpen && std::abs(pz-2.1f)<1.1f && ((x<185)!=(px<185)))return false;
                if(!teleportStaffOpen && x>185 && ((z<3.75f)!=(pz<3.75f)))return false;
            }
        }else{
            if(!district::worldInside(px,pz,.5f)||!pedestrianClear(px,pz))return false;
            if(std::hypot(px-policeX,pz-policeZ)<2.7f)return false;
            if(inCar&&std::hypot(px-carX,pz-carZ)<2.8f)return false;
            if(officerVisible()&&std::hypot(px-officerX,pz-officerZ)<.75f)return false;
            if(std::hypot(px-stationX,pz-stationZ)<.75f)return false;
            if(std::hypot(px-guardX,pz-guardZ)<.75f)return false;
            if(npcReady)for(int i=0;i<4;i++)if(std::hypot(px-npcPositions[2*i],pz-npcPositions[2*i+1])<.75f)return false;
            for(const auto &q:trafficPose)if(std::hypot(px-q.x,pz-q.z)<2.8f)return false;
        }
        height=groundHeight(px,pz);
        // Sample the capsule's waist, shoulders and head against static bodies.
        for(float h:{.30f,.95f,1.60f}){
            for(int i=0;i<8;i++){
                float a=i*.7853981634f;
                if(ray(px,height+h,pz,.30f*std::cos(a),0,.30f*std::sin(a))<.999f)return false;
            }
        }
        return ray(px,height+.20f,pz,0,1.45f,0)>.999f;
    }
    bool findTeleport(float tx,float tz,float &px,float &pz,float &height) const {
        if(policeState==3 || !std::isfinite(tx)||!std::isfinite(tz))return false;
        for(int ring=0;ring<=7;ring++){
            int count=ring==0?1:16;
            for(int j=0;j<count;j++){
                float a=j*6.283185307f/count,r=ring*.5f;
                float xx=tx+r*std::cos(a),zz=tz+r*std::sin(a);
                if(teleportSpot(xx,zz,height)){px=xx;pz=zz;return true;}
            }
        }
        return false;
    }
    bool atPump() const {
        return inCar && std::abs(carVelocity)<.55f &&
            std::min(std::hypot(carX-43.5f,carZ+26.f),std::hypot(carX-50.5f,carZ+26.f))<3.3f;
    }
    float guardX=district::guardHomeX,guardZ=district::guardHomeZ,guardYaw=0,guardGoalX=district::guardHomeX,guardGoalZ=district::guardHomeZ;
    bool cityPlayerCase=false;
    using Responder=district::Responder;
    Responder playerResponder=Responder::None;
    struct NpcCase {int subject=-1,stage=0;float timer=0,stuck=0;};
    
    float savedOfficerX=0,savedOfficerZ=0,savedOfficerYaw=0;
    bool guardChasing=false;
    int guardReturnStage=0, parkedPost=-1;
    float chaseFootTime=0;
    district::PatrolSteering patrolSteering[2];
    district::PatrolStopPlan pursuitParking[2];
    float pursuitSpeed[2]{};
    bool parkingApproach=false;
    float patrolWatchTime=0,patrolWatchDistance=-1,patrolPause=0,parkingWatch=0,parkingBest=1e9f;
    float patrolSampleTime=0,patrolNearest=0;
    int patrolRecovery=0;
    int parkingRejected=0,parkingCandidate=-1;
    float parkingPause=0;

    bool guardWitness(float tx,float tz)const{
        float dx=tx-guardX,dz=tz-guardZ,d=std::hypot(dx,dz);
        if(d>22.f)return false;if(d<1.f)return true;
        return ray(guardX+dx/d*.35f,1.65f,guardZ+dz/d*.35f,dx/d*(d-.8f),0,dz/d*(d-.8f))>.98f;
    }
    bool policeWitness(float tx,float tz)const{
        if(!interior&&guardWitness(tx,tz))return true;
        bool foot=officerVisible();
        float px=foot?officerX:policeX,pz=foot?officerZ:policeZ,a=foot?officerYaw:policeYaw;
        float dx=tx-px,dz=tz-pz,d=std::hypot(dx,dz);
        if(d>35.f)return false;
        if(d<.1f)return true;
        if(d>25.f && (dx*std::sin(a)-dz*std::cos(a))/d<.35f)return false;
        float skip=foot?.4f:2.5f;
        if(d<=skip+1.f)return true;
        return ray(px+dx/d*skip,1.65f,pz+dz/d*skip,dx/d*(d-skip-1.f),0,dz/d*(d-skip-1.f))>.98f;
    }
    bool cityWitness(float tx,float tz)const{
        if(city.policeMode!=district::CityLife::Patrol || city.caseCar>=0 || interior)return false;
        auto p=city.officerVisible?city.officer:city.policePos;
        float dx=tx-p.x,dz=tz-p.z,d=std::hypot(dx,dz);
        if(d>35)return false;if(d<3)return true;
        return ray(p.x+dx/d*2.7f,1.65f,p.z+dz/d*2.7f,dx/d*(d-3.5f),0,dz/d*(d-3.5f))>.98f;
    }
    bool primaryWitness(float tx,float tz)const{
        float px=officerVisible()?officerX:policeX,pz=officerVisible()?officerZ:policeZ;
        float a=officerVisible()?officerYaw:policeYaw;
        float dx=tx-px,dz=tz-pz,d=std::hypot(dx,dz);
        if(d>35.f)return false;
        if(d>12.f && (dx*std::sin(a)-dz*std::cos(a))/d<-.25f)return false;
        if(d<3.f)return true;
        float skip=officerVisible()?.4f:2.7f;
        return ray(px+dx/d*skip,1.65f,pz+dz/d*skip,dx/d*(d-skip-.8f),0,dz/d*(d-skip-.8f))>.98f;
    }
    Responder chooseResponder(float tx,float tz)const{
        auto distance=[&](float a,float b){return std::hypot(tx-a,tz-b);};
        float sx=officerVisible()?officerX:policeX,sz=officerVisible()?officerZ:policeZ;
        auto cp=city.officerVisible?city.officer:city.policePos;
    bool streetFree=!streetPatrolDetached && !streetReturning && playerResponder!=Responder::Street && npcCases[0].subject<0
            && !(inCar&&activeCar==6) && grabbed!=6 && grabbed!=22 && npcFall[4]<=0
            && (policeState==0 || playerResponder==Responder::City || playerResponder==Responder::Booth);
        bool cityFree=!pedestrianInjuries[13].down() && !cityPatrolDetached && !cityReturning && playerResponder!=Responder::City && !cityPlayerCase && npcCases[1].subject<0
            && !city.playerControl && city.policeMode==district::CityLife::Patrol && grabbed!=27;
        bool boothFree=playerResponder!=Responder::Booth && npcCases[2].subject<0 && npcFall[5]<=0 && grabbed!=23 && !guardChasing;
        float sd=distance(stationX,stationZ);
        bool stationFree=stationFall<=0 && grabbed!=43 && !stationReturning&&!stationSupport&&stationNpc<0&&playerResponder!=Responder::Station
            &&stationCheck.stage==district::CheckStage::Idle;
        bool stationSeen=!interior && district::stationGuardWitnessRange(sd) && (sd<3.f ||
            ray(stationX+(tx-stationX)/sd*.4f,1.65f,stationZ+(tz-stationZ)/sd*.4f,
                tx-stationX-(tx-stationX)/sd*1.1f,0,tz-stationZ-(tz-stationZ)/sd*1.1f)>.98f);
        return district::nearestResponderFor<4>({{{streetFree,primaryWitness(tx,tz),distance(sx,sz)},
            {cityFree,cityWitness(tx,tz),distance(cp.x,cp.z)},
            {boothFree,guardWitness(tx,tz),distance(guardX,guardZ)},
            {stationFree,stationSeen,sd}}});
    }
    void beginCityPlayerCase(){
        cityReturning=false;
        cityPlayerCase=true;city.playerControl=true;
        city.patrolRestState=0;city.patrolRestSlot=-1;city.patrolDriveTime=0;
        cityOfficerPath=WalkRoute{};
    }
    bool assignPlayerResponder(float px,float pz){
        if(playerResponder!=Responder::None)return true;
        auto r=chooseResponder(px,pz);
        if(r==Responder::None)return false;
        playerResponder=r;
        if(r==Responder::City)beginCityPlayerCase();
        if(r==Responder::Booth)guardChasing=true;
        if(policeState==0)policeState=1;
        stopTimer=0;
        return true;
    }
    // Contact itself is evidence for the officer involved, even when facing
    // away. Do not select a different witness or interrupt an existing case.
    bool claimContact(Responder r){
        if(r==Responder::None || interior)return false;
        if(playerResponder!=Responder::None)return playerResponder==r;
        int i=static_cast<int>(r);
        if(i<0||i>3||!operationalUnits()[i])return false;
        if((i==0&&npcCases[0].subject>=0)||(i==1&&npcCases[1].subject>=0)||
           (i==2&&npcCases[2].subject>=0)||(i==3&&(stationNpc>=0||stationCheck.stage!=district::CheckStage::Idle)))return false;
        playerResponder=r;stopTimer=0;lockForceTime=0;
        if(i==1){cityReturning=false;beginCityPlayerCase();policeState=city.officerVisible?2:1;}
        else if(i==2){guardReturnStage=0;guardChasing=true;policeState=2;}
        else if(i==3){stationReturning=false;policeState=2;}
        else{streetReturning=false;policeState=officerVisible()?2:1;}
        return true;
    }
    void validatePlayerDialogue(){
        if(policeState!=3)return;
        float ox=0,oz=0;bool present=false,onFoot=false,fallen=false;
        switch(playerResponder){
            case Responder::Street:
                ox=officerX;oz=officerZ;present=!streetPatrolDetached&&grabbed!=22;
                onFoot=officerVisible()&&!patrolTransfer[0].active;fallen=npcFall[4]>0;break;
            case Responder::City:
                ox=city.officer.x;oz=city.officer.z;present=cityPlayerCase&&!cityPatrolDetached&&grabbed!=42;
                onFoot=city.officerVisible&&!patrolTransfer[1].active;break;
            case Responder::Booth:
                ox=guardX;oz=guardZ;present=guardChasing&&grabbed!=23;onFoot=true;fallen=npcFall[5]>0;break;
            case Responder::Station:
                ox=stationX;oz=stationZ;present=grabbed!=43;onFoot=true;fallen=stationFall>0;break;
            default:break;
        }
        float distance=std::hypot(ox-x,oz-z);
        if(inCar){
            auto p=vehicleInspectionPoint(ox,oz,carX,carZ,carYaw,playerResponder==Responder::Station);
            distance=std::hypot(ox-p.x,oz-p.z);
        }
        if(!interior && district::contactDialogueReady(present,onFoot,fallen,distance,inCar,carVelocity))return;
        policeState=playerResponder==Responder::None?0:(onFoot?2:1);
        stopTimer=lockForceTime=0;playerApproach.reset();
    }
    void trafficFine(int reason,int amount){
        if(interior || wanted>0 || policeState==3 || pendingFine)return;
        float px=inCar?carX:x,pz=inCar?carZ:z;
        if(!assignPlayerResponder(px,pz))return;
        pendingFine=amount;stopReason=reason;stopTimer=0;
    }
    void reportViolation(int amount,Responder contact=Responder::None) {
        if(policeState==3 || interior==5)return;
        if(evasion>0){evasion=0;violationCooldown=0;}
        if(violationCooldown>0)return;
        float px=inCar?carX:x,pz=inCar?carZ:z;
        if(playerResponder==Responder::None && !claimContact(contact) && !assignPlayerResponder(px,pz))return;
        pendingFine=stopReason=0;
        wanted=std::min(12,wanted+amount);
        violationCooldown=7;stopTimer=0;
    }
    bool policeClear(float px,float pz,float angle,int ignore=6,bool includeCity=true,float future=0) const {
        if(includeCity && city.overlap({px,pz},true,angle,ignore==27?-1:ignore>=24?ignore-24:(inCar&&activeCar>=24)?activeCar-24:-2,future))return false;
        if(!district::worldInside(px,pz,3.f))return false;
        float sx=std::sin(angle),sz=-std::cos(angle),rx=std::cos(angle),rz=std::sin(angle);
        auto overlaps=[&](float bx,float bz,float hw,float hl){
            float dx=bx-px,dz=bz-pz;
            return std::abs(dx)<hw+2.42f*std::abs(sx)+1.08f*std::abs(rx)
                && std::abs(dz)<hl+2.42f*std::abs(sz)+1.08f*std::abs(rz)
                && std::abs(dx*sx+dz*sz)<2.42f+hw*std::abs(sx)+hl*std::abs(sz)
                && std::abs(dx*rx+dz*rz)<1.08f+hw*std::abs(rx)+hl*std::abs(rz);
        };
        if(obstacleIndex.any(px,pz,3.2f,3.2f,[&](const auto &b){return overlaps(b[0],b[1],b[2],b[3]);}))return false;
        for(const auto &p:poles){
            if(!p.falling && overlaps(p.x,p.z,.18f,.18f))return false;
            if(p.falling && p.angle>=1.3f)for(int j=0;j<=12;j++){
                float d=p.height*std::sin(p.angle)*j/12.f;
                if(overlaps(p.x+p.dx*d,p.z+p.dz*d,.14f,.14f))return false;
            }
        }
        // Use the rendered vehicle poses even if their static body was not registered.
        auto carOverlap=[&](float bx,float bz,float yaw){
            float dx=bx-px,dz=bz-pz;
            float brx=std::cos(yaw),brz=std::sin(yaw),bsx=std::sin(yaw),bsz=-std::cos(yaw);
            auto axis=[&](float ax,float az){
                float a=1.18f*std::abs(ax*rx+az*rz)+2.52f*std::abs(ax*sx+az*sz);
                float b=1.18f*std::abs(ax*brx+az*brz)+2.52f*std::abs(ax*bsx+az*bsz);
                return std::abs(dx*ax+dz*az)<a+b;
            };
            return axis(rx,rz)&&axis(sx,sz)&&axis(brx,brz)&&axis(bsx,bsz);
        };
        for(int i=0;i<carCount;i++){
            if(i==ignore || (inCar && i==activeCar))continue;
            if(carOverlap(cars[i].x,cars[i].z,cars[i].yaw))return false;
        }
        for(int i=0;i<6;i++)if(ignore!=9+i&&spawned[i].exists&&!(inCar&&activeCar==9+i)&&carOverlap(spawned[i].x,spawned[i].z,spawned[i].yaw))return false;
        for(int i=0;i<2;i++)if(ignore!=7+i&&!(inCar&&activeCar==7+i)&&carOverlap(yardCars[i].x,yardCars[i].z,yardCars[i].yaw))return false;
        if(ignore!=6 && !(inCar&&activeCar==6) && carOverlap(policeX,policeZ,policeYaw))return false;
        if(inCar && ignore!=activeCar && carOverlap(carX,carZ,carYaw))return false;
        if(npcReady)for(int i=0;i<4;i++)if(npcFall[i]<=0&&overlaps(npcPositions[i*2],npcPositions[i*2+1],.32f,.32f))return false;
        bool blockedPerson=false;eachPerson([&](float x,float z,int){blockedPerson|=overlaps(x,z,.32f,.32f);});
        if(blockedPerson)return false;
        for(int i=0;i<3;i++){if(ignore==15+i || (inCar&&activeCar==15+i))continue;
            auto q=trafficAt(i,future);if(carOverlap(q.x,q.z,q.yaw))return false;}
        if(!inCar&&!interior&&overlaps(x,z,.32f,.32f))return false;
        return true;
    }

    float emergencyPace(float px,float pz,float a,float pace,const district::BeaconTiming &beacon,float dt)const{
        auto stop=district::stopApproach(px,pz,a);
        if(std::isfinite(stop.distance) && district::signalPhase(worldTime,stop.cross)==0 && !beacon.ready())
            return std::min(pace,std::max(0.f,stop.distance-.15f)/std::max(dt,.001f));
        return pace;
    }
    float steerPatrol(int k,float tx,float tz,float pace,float dt,bool roadJoin=false){
        district::CityPoint pos=k==0?district::CityPoint{policeX,policeZ}:city.policePos;
        float &yaw=k==0?policeYaw:city.policeYaw;
        pace=emergencyPace(pos.x,pos.z,yaw,pace,k==0?streetBeacon:cityBeacon,dt);
        float roadDistance=roadJoin?district::cityLength(pos-city.road.at(city.road.nearest(pos))):0.f;
        auto clear=[&](district::CityPoint q,float a){
            if(roadJoin){
                float d=district::cityLength(q-city.road.at(city.road.nearest(q)));
                // Joining traffic stays in its lane. An off-road vehicle may
                // approach the lane gradually from its existing position.
                if(d>std::max(1.15f,roadDistance+.35f))return false;
            }
            return policeClear(q.x,q.z,a,k==0?6:27);
        };
        auto recover=[&](district::CityPoint q,float a,district::CityPoint goal,int attempts){
            auto next=district::patrolRecoveryWaypoint(taxi.road,q,a,goal,attempts);
            return district::CityPoint{next.x,next.z};
        };
        float speed=patrolSteering[k].step(pos,yaw,{tx,tz},pace,dt,clear,recover);
        if(k==0){
            policeX=pos.x;policeZ=pos.z;
            if(hasPoliceBody)physics.GetBodyInterface().SetPositionAndRotation(policeBody,
                RVec3(policeX,.68f,policeZ),Quat::sRotation(Vec3::sAxisY(),-policeYaw),EActivation::DontActivate);
        }else{city.policePos=pos;city.policeSpeed=speed;}
        return speed;
    }
    void policeDriveTo(float tx,float tz,float pace,float dt){steerPatrol(0,tx,tz,pace,dt);}
    bool pedestrianClear(float px,float pz) const {
        if(yardGateLift<.8f&&std::abs(px+61)<2.67f&&std::abs(pz-54)<.40f)return false;
        if(obstacleIndex.any(px,pz,.27f,.27f,[&](const auto &b){
            return std::abs(px-b[0])<b[2]+.27f && std::abs(pz-b[1])<b[3]+.27f;
        }))return false;
        auto blocked=[&](float cx,float cz,float yaw){return district::vehicleContains(px,pz,cx,cz,yaw,1.25f,2.50f);};
        for(int i=0;i<carCount;i++)if(!(inCar&&i==activeCar)&&blocked(cars[i].x,cars[i].z,cars[i].yaw))return false;
        for(int i=0;i<2;i++)if(!(inCar&&activeCar==7+i)&&blocked(yardCars[i].x,yardCars[i].z,yardCars[i].yaw))return false;
        for(int i=0;i<6;i++)if(spawned[i].exists&&!(inCar&&activeCar==9+i)&&blocked(spawned[i].x,spawned[i].z,spawned[i].yaw))return false;
        if(inCar&&blocked(carX,carZ,carYaw))return false;
        return true;
    }
    struct WalkRoute {
        std::vector<std::pair<float,float>> points;
        size_t next=0;
        float retry=0,goalX=999,goalZ=999;
        district::ApproachPoint detour;
        bool detouring=false;
        int detourSide=0,sideRepeats=0;
    };
    // At most this many expensive path searches run in a simulation frame.
    // Direct, unobstructed walks do not consume the budget.
    int walkSearchBudget=2;
    WalkRoute officerPath,cityOfficerPath,guardPath,npcOfficerPath[3],stationPath;
    WalkRoute exitPaths[8];
    district::DoorTransfer patrolTransfer[2];
    district::ApproachHold playerApproach,npcApproach[3];
    bool cityReturning=false;

    std::array<NpcCase,3> npcCases{};
    district::BeaconTiming streetBeacon,cityBeacon;
    bool walkClear(float xx,float zz,bool includeCity=true,bool skipStation=false,int skipWalker=-1,int ignorePatrol=-1) const {
        if(districtWalkers.blocks(xx,zz,skipWalker))return false;
        if(!skipStation && stationFall<=0 && grabbed!=43 && std::hypot(xx-stationX,zz-stationZ)<.64f)return false;
        if(includeCity && city.overlap({xx,zz},false,0,ignorePatrol==1?-1:-2))return false;
        if(!district::worldInside(xx,zz,.5f) || !pedestrianClear(xx,zz))return false;
        if(!inCar && !interior && std::hypot(xx-x,zz-z)<.62f)return false;
        if(ignorePatrol!=0 && district::vehicleContains(xx,zz,policeX,policeZ,policeYaw,1.25f,2.50f))return false;
        for(const auto &q:trafficPose)
            if(district::vehicleContains(xx,zz,q.x,q.z,q.yaw,1.4f,2.74f))return false;
        if(npcReady)for(int i=0;i<4;i++)if(npcFall[i]<=0&&std::hypot(xx-npcPositions[i*2],zz-npcPositions[i*2+1])<.64f)return false;
        return true;
    }
    bool walkSegment(float ax,float az,float bx,float bz,bool skipStation=false) const {
        int count=std::max(1,int(std::ceil(std::hypot(bx-ax,bz-az)/.25f)));
        for(int i=1;i<=count;i++){float t=float(i)/count;if(!walkClear(ax+(bx-ax)*t,az+(bz-az)*t,true,skipStation))return false;}
        return true;
    }
    // Checks always take place at the driver's door. A blocked door must be
    // resolved by routing/support, not by inspecting the passenger's window.
    district::ConversationPoint vehicleInspectionPoint(float,float,float cx,float cz,float a,
                                                       bool=false)const{
        auto door=district::driverDoorOffset(a);
        return {cx+door.x,cz+door.z};
    }
    void planWalk(WalkRoute &route,float x0,float z0,float tx,float tz,bool skipStation=false){
        route.points.clear();route.next=0;route.goalX=tx;route.goalZ=tz;route.retry=.8f;
        if(std::hypot(tx-x0,tz-z0)<100.f && walkSegment(x0,z0,tx,tz,skipStation)){
            route.points.emplace_back(tx,tz);return;
        }
        if(walkSearchBudget<=0){route.retry=.12f;return;}
        --walkSearchBudget;
        district::WalkGrid grid(x0,z0);
        std::vector<float> cost(grid.count,std::numeric_limits<float>::infinity());
        std::vector<int> parent(grid.count,-1);
        std::vector<unsigned char> closed(grid.count,0);
        using Node=std::pair<float,int>;
        std::priority_queue<Node,std::vector<Node>,std::greater<Node>> open;
        int start=grid.at(x0,z0);cost[start]=0;open.emplace(0,start);
        int best=-1;float bestDist=std::hypot(x0-tx,z0-tz);
        int expanded=0;
        while(!open.empty()&&expanded<4000){
            int cur=open.top().second;open.pop();
            if(closed[cur])continue;
            closed[cur]=1;++expanded;
            int x=grid.cellX(cur),z=grid.cellZ(cur);
            float wx=grid.x(cur),wz=grid.z(cur),dist=std::hypot(wx-tx,wz-tz);
            if(dist<bestDist && (cur!=start||walkSegment(x0,z0,wx,wz,skipStation))){bestDist=dist;best=cur;}
            if(cur!=start && dist<1.f && walkSegment(wx,wz,tx,tz,skipStation)){best=cur;break;}
            for(int dz=-1;dz<=1;dz++)for(int dx=-1;dx<=1;dx++){
                if(!dx&&!dz)continue;
                int nx=x+dx,nz=z+dz;if(!grid.contains(nx,nz))continue;
                float ax=cur==start?x0:wx,az=cur==start?z0:wz;
                float bx=nx*.5f,bz=nz*.5f;
                if(!walkSegment(ax,az,bx,bz,skipStation))continue;
                int ni=grid.index(nx,nz);float nc=cost[cur]+std::hypot(bx-ax,bz-az);
                if(nc>=cost[ni])continue;
                cost[ni]=nc;parent[ni]=cur;
                open.emplace(nc+std::hypot(bx-tx,bz-tz),ni);
            }
        }
        if(best<0||best==start)return;
        for(int cur=best;cur!=start&&cur>=0;cur=parent[cur])
            route.points.emplace_back(grid.x(cur),grid.z(cur));
        std::reverse(route.points.begin(),route.points.end());
        if(!route.points.empty()&&walkSegment(route.points.back().first,route.points.back().second,tx,tz,skipStation))
            route.points.emplace_back(tx,tz);
    }
    void walkToward(WalkRoute &route,float &xx,float &zz,float &yaw,float tx,float tz,float step,float dt){
        bool skipStation=&route==&stationPath;
        if(!walkClear(xx,zz,true,skipStation)){
            float ex=xx,ez=zz,best=1e9f;
            for(int r=1;r<=16;r++)for(int k=0;k<24;k++){
                float a=k*6.2831853f/24.f,nx=xx+std::cos(a)*r*.2f,nz=zz+std::sin(a)*r*.2f;
                if(walkClear(nx,nz,true,skipStation)){
                    float score=r*.2f+std::hypot(nx-tx,nz-tz)*.02f;
                    if(score<best){best=score;ex=nx;ez=nz;}
                }
            }
            float d=std::hypot(ex-xx,ez-zz);
            if(d>.001f){float k=std::min(step,d)/d;yaw=0;xx+=(ex-xx)*k;zz+=(ez-zz)*k;yaw=std::atan2(ex-xx,-(ez-zz));route=WalkRoute{};}
            return;
        }
        if(route.detouring){
            float dx=route.detour.x-xx,dz=route.detour.z-zz,d=std::hypot(dx,dz);
            if(d>.12f){
                float scale=std::min(step,d)/d,nx=xx+dx*scale,nz=zz+dz*scale;
                if(walkSegment(xx,zz,nx,nz,skipStation)){
                    xx=nx;zz=nz;yaw=std::atan2(dx,-dz);return;
                }
            }
            route.detouring=false;route.retry=0;
        }
        route.retry-=dt;
        if(route.retry<=0 && (std::hypot(tx-route.goalX,tz-route.goalZ)>1.5f ||
           route.next>=route.points.size()))
            planWalk(route,xx,zz,tx,tz,skipStation);
        while(route.next<route.points.size()){
            auto target=route.points[route.next];
            float dx=target.first-xx,dz=target.second-zz,d=std::hypot(dx,dz);
            if(d<.12f){route.next++;continue;}
            float k=std::min(step,d)/d,nx=xx+dx*k,nz=zz+dz*k;
            if(walkSegment(xx,zz,nx,nz,skipStation)){xx=nx;zz=nz;yaw=std::atan2(dx,-dz);}
            else {
                // Keep a checked detour for several frames so an inspector
                // does not alternate sides against the same obstacle.
                if(&route==&officerPath || &route==&cityOfficerPath){
                    auto detour=district::chooseWalkDetour({xx,zz},{tx,tz},route.detourSide,route.sideRepeats,
                        [&](float x,float z){return walkSegment(xx,zz,x,z,skipStation);});
                    if(detour.side){
                        route.sideRepeats=detour.side==route.detourSide?route.sideRepeats+1:1;
                        route.detourSide=detour.side;route.detour=detour.point;route.detouring=true;
                    }
                }else{
                    // Other walking actors retain their existing short-step recovery.
                    for(float angle:{.785398f,-.785398f,1.570796f,-1.570796f}){
                        float a=std::atan2(dx,-dz)+angle;
                        float bx=xx+std::sin(a)*step,bz=zz-std::cos(a)*step;
                        if(walkSegment(xx,zz,bx,bz,skipStation)){xx=bx;zz=bz;yaw=a;break;}
                    }
                }
                route.points.clear();route.next=0;route.retry=.35f;
            }
            break;
        }
    }
    void officerAvoidPatrol(float oldX,float oldZ){
        float stride=std::min(.25f,std::hypot(officerX-oldX,officerZ-oldZ));
        float tx=policeState==4?policeX+std::copysign(2.2f,policeX):inCar?carX-1.65f*std::cos(carYaw):x;
        float tz=policeState==4?policeZ:inCar?carZ-1.65f*std::sin(carYaw):z;
        officerX=oldX;officerZ=oldZ;
        walkToward(officerPath,officerX,officerZ,officerYaw,tx,tz,stride, std::max(.001f,stride/2.4f));
    }
    using TrafficPath=district::TrafficPath;
    district::RoadAvoidance primaryPatrolAvoidance;
    bool patrolJoined=false;
    district::PatrolCruise patrolCruise[2];
    float patrolMotionSpeed[2]{};
    int trafficStopReason[3]{};
    float trafficDistance[3]={12,78,144},trafficSpeed[3]={5.8f,6.4f,5.4f},policeRouteDistance=-1;
    float trafficVelocity[3]{},trafficGap[3]{7.f,7.f,7.f};
    bool trafficYield[3]{},trafficRunRed[3]{},trafficRedSeen[3]{};
    TrafficPoint trafficPose[3]{};
    district::RoadAvoidance trafficAvoid[3]{};
    district::StopHold trafficStop[3]{};
    district::JunctionGates junctionGates;
    int trafficRoute[3]{};
    const TrafficPath &trafficPath()const{static const TrafficPath path;return path;}
    const TrafficPath &trafficPathFor(int)const{
        static const TrafficPath wide=[this]{
            TrafficPath p;p.points.clear();p.length.clear();
            for(auto q:taxi.road.p){p.points.emplace_back(q.x,q.z);}
            p.length=taxi.road.s;return p;
        }();
        return wide;
    }
    TrafficPoint trafficLanePose(TrafficPoint p)const{return p;}
    TrafficPoint trafficAt(int i,float future)const{
        if(future<=0 || trafficDetached[i] || grabbed==15+i)return trafficPose[i];
        if(i==taxi.slot && taxi.managed){
            float advance=taxi.speed*std::min(future,4.f);
            bool planned=taxi.stage!=district::TaxiStage::Idle || taxi.rejoining;
            if(planned){
                auto p=taxi.trip.at(taxi.progress+advance);
                return {p.x,p.z,district::cityYaw(taxi.trip.tangent(taxi.progress+advance))};
            }
            float s=taxi.s+advance;auto p=taxi.road.at(s);
            return {p.x,p.z,district::cityYaw(taxi.road.tangent(s))};
        }
        const auto &path=trafficPathFor(i);
        float s=trafficDistance[i]+trafficVelocity[i]*std::min(future,4.f);
        auto p=path.at(s);
        auto point=[&](float d){auto q=path.at(d);return district::CityPoint{q.x,q.z};};
        auto q=district::RoadAvoidance::point(point,s,trafficAvoid[i].offset);
        return {q.x,q.z,p.yaw};
    }
    TrafficPoint primaryAt(float future)const{
        if(future<=0 || !patrolJoined || policeRouteDistance<0)return {policeX,policeZ,policeYaw};
        float s=policeRouteDistance+patrolMotionSpeed[0]*std::min(future,4.f);
        auto point=[&](float d){return city.road.at(d);};
        auto q=district::RoadAvoidance::point(point,s,primaryPatrolAvoidance.offset);
        return {q.x,q.z,district::cityYaw(city.road.tangent(s))};
    }
    bool trafficStaticClear(TrafficPoint p) const {
        const float sx=std::sin(p.yaw),sz=-std::cos(p.yaw);
        const float rx=std::cos(p.yaw),rz=std::sin(p.yaw);
        bool blocked=obstacleIndex.any(p.x,p.z,3.2f,3.2f,[&](const auto &b){
            float dx=b[0]-p.x,dz=b[1]-p.z;
            if(std::abs(dx)>=b[2]+2.4f*std::abs(sx)+1.08f*std::abs(rx))return false;
            if(std::abs(dz)>=b[3]+2.4f*std::abs(sz)+1.08f*std::abs(rz))return false;
            if(std::abs(dx*sx+dz*sz)>=2.4f+b[2]*std::abs(sx)+b[3]*std::abs(sz))return false;
            if(std::abs(dx*rx+dz*rz)>=1.08f+b[2]*std::abs(rx)+b[3]*std::abs(rz))return false;
            return true;
        });
        if(blocked)return false;
        for(const auto &pole:poles)if(!pole.falling){
            float dx=pole.x-p.x,dz=pole.z-p.z;
            if(std::abs(dx*rx+dz*rz)<1.25f && std::abs(dx*sx+dz*sz)<2.57f)return false;
        }
        return true;
    }
    void trafficStep(float dt){
        for(int i=0;i<3;i++){
            if(grabbed==15+i || trafficDetached[i] || !trafficHasDriver[i] || (i==taxi.slot&&taxi.managed))continue;
            const auto &path=trafficPathFor(i);
            auto p=trafficPose[i];float speed=trafficSpeed[i];
            auto slow=[&](float x,float z,float width=2.1f,float leadSpeed=0.f,float gap=-1.f){
                float dx=x-p.x,dz=z-p.z;
                float ahead=dx*std::sin(p.yaw)-dz*std::cos(p.yaw);
                float side=std::abs(dx*std::cos(p.yaw)+dz*std::sin(p.yaw));
                if(ahead>0&&side<width)speed=std::min(speed,std::max(0.f,leadSpeed+(ahead-(gap<0?trafficGap[i]:gap))*1.3f));
            };
            for(int j=0;j<3;j++)if(i!=j){auto q=trafficPose[j];
                if(std::cos(q.yaw-p.yaw)>.7f && std::abs(trafficAvoid[i].offset-trafficAvoid[j].offset)<1.9f)
                    slow(q.x,q.z,2.1f,trafficVelocity[j]);}
            for(int j=0;j<6;j++)if(cars[j].exists&&!(inCar&&activeCar==j))slow(cars[j].x,cars[j].z);
            for(int j=0;j<2;j++)if(yardCars[j].exists&&!(inCar&&activeCar==7+j))slow(yardCars[j].x,yardCars[j].z);
            for(int j=0;j<6;j++)if(spawned[j].exists&&!(inCar&&activeCar==9+j))slow(spawned[j].x,spawned[j].z);
            if(inCar){if(activeCar!=15+i)slow(carX,carZ);}
            else slow(x,z,1.65f,0,3.3f);
            if(npcReady)for(int j=0;j<4;j++)if(npcFall[j]<=0)slow(npcPositions[j*2],npcPositions[j*2+1],1.65f,0,3.3f);
            if(officerVisible()&&npcFall[4]<=0)slow(officerX,officerZ,1.65f,0,3.3f);
            if(npcFall[5]<=0)slow(guardX,guardZ,1.65f,0,3.3f);
            eachPerson([&](float px,float pz,int){slow(px,pz,1.65f,0,3.3f);});
            if(!patrolJoined)slow(policeX,policeZ,1.35f);
            else if(std::cos(policeYaw-p.yaw)>.7f)slow(policeX,policeZ,1.35f,5.2f);
            auto base=path.at(trafficDistance[i]);
            auto stop=district::stopApproach(base.x,base.z,base.yaw);
            bool red=district::signalPhase(worldTime,stop.cross)==0 && std::isfinite(stop.distance);
            if(!red){trafficRedSeen[i]=false;trafficRunRed[i]=false;}
            else if(stop.distance<13.f && !trafficRedSeen[i]){
                trafficRedSeen[i]=true;trafficRunRed[i]=city.random()<.20f;
            }
            if(trafficYield[i])speed=0;
            auto districtStop=district::districtStop(base.x,base.z,base.yaw);
            bool occupied=districtStopBlocked(districtStop,trafficStop[i],15+i,p.x,p.z);
            speed=std::min(speed,trafficStop[i].limit(dt,districtStop,trafficVelocity[i],occupied));
            if(((red&&!trafficRunRed[i]) || junctionBlocked(base.x,base.z,base.yaw,15+i)) && std::isfinite(stop.distance)){
                speed=std::min(speed,std::sqrt(2.f*3.5f*stop.distance));
                if(dt>0)speed=std::min(speed,stop.distance/dt);
            }
            // Smooth acceleration and braking while respecting the stopping distance.
            trafficVelocity[i]+=std::clamp(speed-trafficVelocity[i],-5.f*dt,2.f*dt);
            float travel=(trafficYield[i]?std::max(0.f,trafficVelocity[i]):std::min(speed,std::max(0.f,trafficVelocity[i])))*dt;
            auto pathPoint=[&](float s){
                auto q=trafficLanePose(path.at(s));return district::CityPoint{q.x,q.z};
            };
            auto clear=[&](district::CityPoint q,float a,float future=0.f){
                TrafficPoint test{q.x,q.z,a};
                if(!trafficStaticClear(test)||city.overlap(q,true,a,-2,future))return false;
                float c=std::cos(a),sn=std::sin(a);
                auto hit=[&](float x,float z,float b){
                    float bc=std::cos(b),bs=std::sin(b),dx=x-q.x,dz=z-q.z;
                    for(auto axis:{std::pair<float,float>{c,sn},{sn,-c},{bc,bs},{bs,-bc}}){
                        float u=axis.first,v=axis.second;
                        float r=1.08f*std::abs(c*u+sn*v)+2.4f*std::abs(sn*u-c*v)
                            +1.08f*std::abs(bc*u+bs*v)+2.4f*std::abs(bs*u-bc*v);
                        if(std::abs(dx*u+dz*v)>=r)return false;
                    }return true;
                };
                float lateral=std::abs((q.x-p.x)*std::cos(p.yaw)+(q.z-p.z)*std::sin(p.yaw));
                float ahead=(q.x-p.x)*std::sin(p.yaw)-(q.z-p.z)*std::cos(p.yaw);
                auto oncoming=[&](float x,float z,float b,float speed){
                    if(lateral<1.6f || ahead<2.f || ahead>28.f || std::cos(b-p.yaw)>-.65f)return false;
                    float t=std::clamp(ahead/std::max(3.5f,trafficVelocity[i]),0.f,6.f);
                    for(float extra:{0.f,1.f})if(hit(x+std::sin(b)*speed*(t+extra),z-std::cos(b)*speed*(t+extra),b))return true;
                    return false;
                };
                for(int j=0;j<3;j++)if(j!=i){
                    auto other=trafficAt(j,future);
                    if(hit(other.x,other.z,other.yaw) ||
                       (future<=0 && oncoming(other.x,other.z,other.yaw,trafficVelocity[j])))return false;
                }
                if(future<=0){
                    for(const auto &c:city.cars)if(oncoming(c.pos.x,c.pos.z,c.yaw,c.speed))return false;
                    if(oncoming(policeX,policeZ,policeYaw,patrolMotionSpeed[0]) ||
                       oncoming(city.policePos.x,city.policePos.z,city.policeYaw,city.policeSpeed))return false;
                }
                for(int j=0;j<6;j++)if(cars[j].exists&&hit(cars[j].x,cars[j].z,cars[j].yaw))return false;
                for(int j=0;j<2;j++)if(yardCars[j].exists&&hit(yardCars[j].x,yardCars[j].z,yardCars[j].yaw))return false;
                for(const auto &c:spawned)if(c.exists&&hit(c.x,c.z,c.yaw))return false;
                auto primary=primaryAt(future);
                if(hit(primary.x,primary.z,primary.yaw)||(inCar&&activeCar!=15+i&&hit(carX,carZ,carYaw)))return false;
                auto personHit=[&](float x,float z){
                    float dx=x-q.x,dz=z-q.z;
                    return std::abs(dx*c+dz*sn)<1.40f && std::abs(dx*sn-dz*c)<2.72f;
                };
                if(!inCar&&!interior&&personHit(x,z))return false;
                if(npcReady)for(int j=0;j<4;j++)if(npcFall[j]<=0&&personHit(npcPositions[j*2],npcPositions[j*2+1]))return false;
                if(officerVisible()&&npcFall[4]<=0&&personHit(officerX,officerZ))return false;
                if(npcFall[5]<=0&&personHit(guardX,guardZ))return false;
                bool blockedPerson=false;eachPerson([&](float px,float pz,int){blockedPerson|=personHit(px,pz);});
                if(blockedPerson)return false;
                return true;
            };
            district::CityPoint q{p.x,p.z};float a=p.yaw;
            float cap=trafficAvoid[i].safeSpeed(pathPoint,clear,trafficDistance[i],trafficYield[i]?trafficVelocity[i]:speed,dt);
            travel=std::min(travel,cap*dt);
            float moved=trafficAvoid[i].advance(pathPoint,clear,trafficDistance[i],travel,dt,q,a);
            trafficDistance[i]=std::fmod(trafficDistance[i]+moved,path.total());
            trafficPose[i]={q.x,q.z,a};
            vehicleSignal[15+i]=district::taxiTurnSignal(pathPoint,trafficDistance[i]);
            if(moved+0.00001f<travel || cap<=.1f || speed<=.1f)
                trafficVelocity[i]=dt>0?moved/dt:0;
            trafficStopReason[i]=trafficVelocity[i]>.1f?0:trafficYield[i]?10:
                red&&!trafficRunRed[i]&&stop.distance<1.f?8:districtStop.tile>=0&&districtStop.distance<1.f?9:2;
        }
    }
    void taxiStep(float dt){
        using S=district::TaxiStage;using J=district::TaxiJob;
        const auto &road=taxi.road;
        auto distanceTo=[&](float s,float xx,float zz){auto p=road.at(s);return std::hypot(p.x-xx,p.z-zz);};
        auto release=[&](int slot,float cx,float cz){
            auto &e=exitActors[slot];
            if(e.phase==5){e.phase=9;e.time=0;auto q=district::taxiCurb(road,road.nearest({cx,cz})+12);
                e.goalX=q.x;e.goalZ=q.z;exitPaths[slot]=WalkRoute{};}
        };
        if(taxi.managed && (trafficDetached[taxi.slot] || grabbed==taxiCar() || !trafficHasDriver[taxi.slot])){
            taxi.managed=false;
            bool notify=!taxi.npcOrder && taxi.stage!=S::Idle;
            taxi.stage=S::Idle;taxi.npcOrder=false;taxi.rejoining=false;
            if(notify)taxiNotice(3);
        }
        // Keep the original vehicle where the player left it. A different
        // staffed taxi can take service once the previous rider has left.
        if(!taxi.managed && !exitActors[5].phase){
            for(int i=0;i<2;i++){
                if(trafficDetached[i] || trafficClaimed[i] || !trafficHasDriver[i] || grabbed==15+i)continue;
                taxi.slot=i;taxi.managed=true;
                auto p=trafficPose[i];float s=taxi.road.nearest({p.x,p.z});
                taxi.stage=S::Idle;taxi.rejoining=true;
                taxiPlan(taxi.road.wrap(s+12.f));
                break;
            }
        }
        if(taxi.managed){
            bool moving=taxi.stage==S::Idle || taxi.stage==S::Pickup || taxi.stage==S::Ride ||
                        (taxi.stage==S::Drop && !taxi.arrived);
            bool planned=taxi.stage!=S::Idle || taxi.rejoining;
            float remaining=planned?std::max(0.f,taxi.trip.total()-taxi.progress):0.f;
            if(moving){
                auto path=[&](float s){return planned?taxi.trip.extend(s):road.at(s);};
                float cursor=planned?taxi.progress:taxi.s;
                vehicleSignal[taxiCar()]=district::taxiTurnSignal(path,cursor);
                auto clear=[&](district::CityPoint p,float a,float future=0.f){
                    return policeClear(p.x,p.z,a,taxiCar(),true,future);
                };
                float speed=5.5f;
                if(planned)speed=std::min(speed,std::sqrt(6.f*remaining));
                auto p=path(cursor);auto a=trafficPose[taxi.slot].yaw;
                auto stop=district::stopApproach(p.x,p.z,a);
                if((trafficYield[taxi.slot] || district::signalPhase(worldTime,stop.cross)==0) && std::isfinite(stop.distance)
                   && (!planned || stop.distance<=remaining))
                    speed=std::min(speed,std::sqrt(std::max(0.f,7.f*stop.distance)));
                if(trafficYield[taxi.slot])speed=0;
                auto districtStop=district::districtStop(p.x,p.z,planned?district::cityYaw(taxi.trip.tangent(cursor)):district::cityYaw(road.tangent(cursor)));
                bool occupied=districtStopBlocked(districtStop,taxi.stop,taxiCar(),p.x,p.z);
                speed=std::min(speed,taxi.stop.limit(dt,districtStop,taxi.speed,occupied));
                speed=taxi.avoid.safeSpeed(path,clear,cursor,speed,dt,planned?remaining:INFINITY);
                taxi.speed+=std::clamp(speed-taxi.speed,-5.f*dt,2.f*dt);
                float d=std::max(0.f,taxi.speed)*dt;
                if(planned)d=std::min(d,remaining);
                district::CityPoint q{trafficPose[taxi.slot].x,trafficPose[taxi.slot].z};float yaw=trafficPose[taxi.slot].yaw;
                float moved=taxi.avoid.advance(path,clear,cursor,d,dt,q,yaw);
                taxi.recovery.moved(moved);
                if(planned)taxi.progress+=moved;else taxi.s=road.wrap(taxi.s+moved);
                trafficPose[taxi.slot]={q.x,q.z,yaw};
                if(moved+.00001f<d)taxi.speed=dt>0?moved/dt:0;
                if(taxi.stage==S::Ride)taxi.rideMetres+=moved;
                bool waitingForSignal=std::isfinite(stop.distance) && stop.distance<1.f &&
                    district::signalPhase(worldTime,stop.cross)==0;
                trafficStopReason[taxi.slot]=taxi.speed>.1f?0:trafficYield[taxi.slot]?10:
                    waitingForSignal?8:districtStop.tile>=0 && districtStop.distance<1.f?9:2;
                bool replan=planned && remaining>1.f &&
                    taxi.motion.tick(dt,taxi.progress,trafficYield[taxi.slot]||waitingForSignal);
                if(replan){
                    int attempts=taxi.recovery.failed();
                    float target=taxi.target;
                    if(taxi.stage==S::Pickup && !taxi.npcOrder && attempts>=2 && !taxi.recovery.alternateTried){
                        taxi.recovery.alternateTried=true;
                        for(float offset:{10.f,-10.f,18.f,-18.f}){
                            float alternate=road.wrap(taxi.pickup+offset);
                            auto point=road.at(alternate),curb=district::taxiCurb(road,alternate);
                            float a=district::cityYaw(road.tangent(alternate));
                            if(std::hypot(curb.x-x,curb.z-z)>32.f || !walkClear(curb.x,curb.z) ||
                               !policeClear(point.x,point.z,a,taxiCar()))continue;
                            taxi.pickup=target=alternate;taxiNotice(12);break;
                        }
                    }
                    if(attempts>=4 && taxi.stage==S::Pickup){
                        bool npc=taxi.npcOrder;
                        if(npc)release(5,q.x,q.z);
                        taxi.npcOrder=false;taxiRejoinTraffic();
                        if(!npc)taxiNotice(3);
                    }else if(attempts>=4 && (taxi.stage==S::Ride || taxi.stage==S::Drop)){
                        taxi.drop=road.nearest(q);taxi.stage=S::Drop;taxi.arrived=true;taxi.speed=0;
                        if(!taxi.npcOrder)taxiNotice(11);
                    }else taxiPlan(target,true);
                }else if(planned && remaining-moved<.12f){
                    taxi.s=taxi.target;
                    if(taxi.rejoining){taxi.rejoining=false;taxi.avoid={};}
                    taxi.speed=0;taxi.arrived=true;
                    if(taxi.stage==S::Idle){taxi.arrived=false;}
                    else if(taxi.stage==S::Pickup){taxi.stage=S::Waiting;taxi.wait=0;taxi.serviceRider.reset();if(!taxi.npcOrder)taxiNotice(4);}
                    else {taxi.stage=S::Drop;if(!taxi.npcOrder)taxiNotice(5);}
                }
            }else {taxi.speed=0;vehicleSignal[taxiCar()]=0;trafficStopReason[taxi.slot]=1;}
            trafficVelocity[taxi.slot]=taxi.speed;
            if(taxi.stage==S::Idle && !taxi.npcOrder && !taxi.rejoining){
                taxi.idle+=dt;
                if(taxi.idle>35.f && !inCar && !interior && !exitActors[5].phase){
                    float pick=road.wrap(taxi.s+35.f+city.random()*30.f);
                    if(makeTaxiRider(5,taxiCar(),pick)){
                        taxi.npcOrder=true;taxi.pickup=pick;taxi.drop=road.wrap(pick+45.f+city.random()*80.f);
                        taxi.stage=S::Pickup;taxi.arrived=false;taxi.rideMetres=0;taxi.recovery.reset();taxiPlan(pick);
                    }
                    taxi.idle=0;
                }
            }else taxi.idle=0;
            if(taxi.stage==S::Waiting){
                taxi.wait+=dt;
                if(taxi.npcOrder){
                    taxiRiderStep(5,trafficPose[taxi.slot].x,trafficPose[taxi.slot].z,trafficPose[taxi.slot].yaw,true,false,dt);
                    if(exitActors[5].phase==7){taxi.stage=S::Ride;taxi.arrived=false;taxi.recovery.reset();taxiPlan(taxi.drop);}
                    else if(exitActors[5].phase==5){
                        auto p=trafficPose[taxi.slot];auto door=district::taxiDoor({p.x,p.z},p.yaw,exitActors[5].seat);
                        if(taxi.serviceRider.tick(dt,std::hypot(exitActors[5].x-door.x,exitActors[5].z-door.z))){
                            release(5,p.x,p.z);taxi.npcOrder=false;taxiRejoinTraffic();
                        }
                    }
                }else if(inCar&&activeCar==taxiCar()&&playerSeat!=0){
                    taxi.stage=S::Ride;taxi.arrived=false;taxi.rideMetres=0;taxi.recovery.reset();taxiPlan(taxi.drop);taxiNotice(6);
                }else if(taxi.wait>60.f){taxiRejoinTraffic();taxiNotice(2);}
            }
            if(taxi.npcOrder && (taxi.stage==S::Ride || taxi.stage==S::Drop) && !exitActors[5].phase){
                taxi.npcOrder=false;taxiRejoinTraffic();
            }
            if(taxi.npcOrder && (taxi.stage==S::Ride || taxi.stage==S::Drop)){
                taxiRiderStep(5,trafficPose[taxi.slot].x,trafficPose[taxi.slot].z,trafficPose[taxi.slot].yaw,false,
                              taxi.stage==S::Drop&&taxi.arrived,dt);
                if(exitActors[5].phase==9){taxi.npcOrder=false;taxiRejoinTraffic();}
            }
            if(!taxi.npcOrder && taxi.stage==S::Drop && taxi.arrived && !inCar){
                money=std::max(0.0,money-district::taxiFare(taxi.rideMetres));
                taxiRejoinTraffic();taxiNotice(7);
            }else if(!taxi.npcOrder && taxi.stage==S::Ride && !(inCar&&activeCar==taxiCar())){
                auto p=trafficPose[taxi.slot];
                taxi.drop=taxi.road.nearest({p.x,p.z});taxi.stage=S::Drop;taxi.arrived=true;
            }
        }
        // A rider in a seized taxi can leave once it stops.
        if(!taxi.managed && exitActors[5].phase>=5 && exitActors[5].phase!=9){
            float cx,cz,a;vehiclePose(taxiCar(),cx,cz,a);
            if(exitActors[5].phase==5)release(5,cx,cz);
            else taxiRiderStep(5,cx,cz,a,false,std::abs(carVelocity)<.55f || !inCar,dt);
            taxi.npcOrder=false;taxi.stage=exitActors[5].phase==7||exitActors[5].phase==6?S::Ride:exitActors[5].phase==8?S::Drop:S::Idle;
        }
        if(exitActors[5].phase==9)taxiRiderStep(5,0,0,0,false,false,dt);
        if(taxi.shift && (!playerTaxi() || activeCar!=taxi.jobCar)){
            taxi.shift=false;taxi.finish=false;
            taxi.jobPayment.cancel();
            if(exitActors[4].phase==5){float cx,cz,a;vehiclePose(taxi.jobCar,cx,cz,a);release(4,cx,cz);taxi.job=J::Off;}
            else if(exitActors[4].phase>=6)taxi.job=J::Drop;
            else taxi.job=J::Off;
        }
        if(taxi.shift && taxi.job==J::Off){
            taxi.jobWait+=dt;
            if(taxi.jobWait>2.f && !exitActors[4].phase){
                float s=road.nearest({carX,carZ});
                taxi.jobPickup=road.wrap(s+30.f+city.random()*30.f);
                taxi.jobDrop=road.wrap(taxi.jobPickup+45.f+city.random()*80.f);
                taxi.job=J::Offer;taxi.jobWait=0;
                taxi.jobQuote=district::taxiFare(road.route(taxi.jobPickup,taxi.jobDrop).total());taxiNotice(8);
            }
        }
        if(taxi.jobCar>=0){
            float cx,cz,a;vehiclePose(taxi.jobCar,cx,cz,a);
            if(taxi.job==J::Pickup && playerTaxi() && distanceTo(taxi.jobPickup,cx,cz)<4.f && std::abs(carVelocity)<.55f){
                taxi.job=J::Boarding;taxi.jobRider.reset();
            }
            if(taxi.job==J::Boarding){
                if(!playerTaxi() || distanceTo(taxi.jobPickup,cx,cz)>6.f){
                    if(exitActors[4].phase==5){release(4,cx,cz);taxi.job=J::Off;}
                    else {taxi.finish=false;taxi.job=J::Drop;}
                }else{
                    taxiRiderStep(4,cx,cz,a,true,false,dt);
                    if(exitActors[4].phase==7){taxi.job=J::Ride;taxi.lastX=cx;taxi.lastZ=cz;taxiNotice(9);}
                    else if(exitActors[4].phase==5){
                        auto door=district::taxiDoor({cx,cz},a,exitActors[4].seat);
                        if(taxi.jobRider.tick(dt,std::hypot(exitActors[4].x-door.x,exitActors[4].z-door.z))){
                            release(4,cx,cz);taxi.job=J::Off;taxi.jobWait=0;taxiNotice(13);
                        }
                    }
                }
            }
            if((taxi.job==J::Ride || taxi.job==J::Drop || taxi.job==J::Boarding) && !exitActors[4].phase){
                taxi.jobPayment.cancel();taxi.finish=false;taxi.job=J::Off;taxi.jobWait=0;
            }
            if(taxi.job==J::Ride){
                taxi.jobMetres+=std::min(std::hypot(cx-taxi.lastX,cz-taxi.lastZ),std::abs(carVelocity)*dt+.15f);
                taxi.lastX=cx;taxi.lastZ=cz;
            }
            if(taxi.job==J::Drop){
                if(exitActors[4].phase==5){release(4,cx,cz);taxi.job=J::Off;}
                else if(std::abs(carVelocity)<.55f || !playerTaxi()){
                    taxiRiderStep(4,cx,cz,a,false,true,dt);
                    if(exitActors[4].phase==9){
                        if(taxi.finish){money=std::min(10000000.0,money+taxi.jobPayment.complete());taxiNotice(10);}
                        else taxi.jobPayment.cancel();
                        taxi.finish=false;taxi.job=J::Off;taxi.jobWait=0;
                    }
                }
            }
            if(exitActors[4].phase==9)taxiRiderStep(4,cx,cz,a,false,false,dt);
        }
        bool jobRoute=taxi.job!=J::Off;
        if(jobRoute){
            float cx,cz,a;vehiclePose(taxi.jobCar,cx,cz,a);
            int stage=int(taxi.job);
            taxi.jobRouteTimer-=dt;
            if(stage!=taxi.jobRouteStage || (taxi.jobRouteTimer<=0 && std::hypot(cx-taxi.jobRouteX,cz-taxi.jobRouteZ)>2.f)){
                float from=road.nearest({cx,cz});
                float to=(taxi.job==J::Offer||taxi.job==J::Pickup||taxi.job==J::Boarding)?taxi.jobPickup:taxi.jobDrop;
                taxi.jobRoute=road.route(from,to);taxi.jobRouteX=cx;taxi.jobRouteZ=cz;
                taxi.jobRouteTimer=.5f;taxi.jobRouteStage=stage;
            }
        }else taxi.jobRouteStage=-1;
    }
    district::CityPoint npcCarPos(int id)const{
        if(id<3)return city.cars[id].pos;
        auto p=trafficPose[id-3];return {p.x,p.z};
    }
    float npcCarYaw(int id)const{return id<3?city.cars[id].yaw:trafficPose[id-3].yaw;}
    void releaseNpc(int id){
        if(id<0)return;
        if(id<3){
            auto &c=city.cars[id];c.yielding=false;c.offender=false;
            if(c.mode==district::CityLife::NpcHeld)c.mode=district::CityLife::Drive;
        }else trafficYield[id-3]=false;
    }
    void reportNpc(int id){
        auto pos=npcCarPos(id);auto r=chooseResponder(pos.x,pos.z);
        int k=static_cast<int>(r);if(k<0)return;
        if(r==Responder::Station){
            if(stationNpc>=0)return;
            stationNpc=id;stationPath=WalkRoute{};stationNpcTime=stationNpcElapsed=0;
            if(id<3)city.cars[id].yielding=true;else trafficYield[id-3]=true;
            return;
        }
        // Keep officers assigned to an active player case.
        if(r==Responder::City && cityPlayerCase)return;
        if(r==Responder::Street && playerResponder==Responder::Street && policeState!=0)return;
        if(npcCases[k].subject>=0)return;
        npcCases[k]={id,1,0,0};npcOfficerPath[k]=WalkRoute{};
        if(id<3)city.cars[id].yielding=true;else trafficYield[id-3]=true;
        if(r==Responder::City){
            city.playerControl=true;city.patrolRestState=0;city.patrolRestSlot=-1;
            city.patrolDriveTime=0;
        }
    }
    void driveCityTo(float tx,float tz,float dt,float requestedPace=4.5f){
        steerPatrol(1,tx,tz,requestedPace,dt);
    }
    bool patrolExitClear(int k,float cx,float cz,float yaw) const {
        auto door=district::driverDoorOffset(yaw);
        return policeClear(cx,cz,yaw,k==0?6:27) &&
            walkClear(cx+door.x,cz+door.z,true,false,-1,k);
    }
    // Both patrols use the same stopping and exit rules. Replan a blocked
    // parking pose instead of opening the door in traffic or against a wall.
    void pursuitDrive(int k,float tx,float tz,float targetYaw,float dt){
        auto &plan=pursuitParking[k];auto &speed=pursuitSpeed[k];
        float cx=k==0?policeX:city.policePos.x,cz=k==0?policeZ:city.policePos.z;
        float yaw=k==0?policeYaw:city.policeYaw;
        // Follow a moving vehicle instead of waiting at a pedestrian exit pose.
        if(inCar && std::abs(carVelocity)>1.8f){
            plan.reset();
            float desired=std::clamp(std::abs(carVelocity)+2.f,4.5f,13.f);
            float distance=std::hypot(tx-cx,tz-cz);
            desired=std::min(desired,std::sqrt(9.f*std::max(0.f,distance-5.f)));
            speed+=std::clamp(desired-speed,-4.5f*dt,2.5f*dt);
            if(distance>5.f && speed>.1f){
                if(k==0)policeDriveTo(tx,tz,speed,dt);
                else driveCityTo(tx,tz,dt,speed);
            }else if(k==1)city.policeSpeed=0;
            return;
        }
        if(plan.needsPlan(dt,{tx,tz})){
            auto avoid=plan.blocked>=2.f?plan.stop:district::PatrolStop{};
            auto stop=district::choosePatrolStop({cx,cz},yaw,{tx,tz},targetYaw,
                [&](float x,float z,float a){return patrolExitClear(k,x,z,a);},avoid);
            plan.set(stop,{tx,tz});
        }
        auto halt=[&](){if(k==1)city.policeSpeed=0;};
        if(!plan.stop.valid){speed=0;halt();return;}
        float distance=std::hypot(plan.stop.x-cx,plan.stop.z-cz);
        if(distance<=1.4f){
            speed=std::max(0.f,speed-4.5f*dt);halt();
            if((inCar && std::abs(carVelocity)>1.8f) || !patrolExitClear(k,cx,cz,yaw)){
                plan.wait(dt);plan.settled=0;return;
            }
            plan.observe(dt,{cx,cz},false);
            if(speed<=.55f)plan.settled+=dt;
            if(plan.settled>=.35f){
                policeState=2;startPatrolTransfer(k,false);chaseFootTime=stopTimer=0;
            }
            return;
        }
        float desired=std::min(8.f,std::sqrt(9.f*std::max(0.f,distance-1.f)));
        speed+=std::clamp(desired-speed,-4.5f*dt,2.5f*dt);
        if(k==0)policeDriveTo(plan.stop.x,plan.stop.z,speed,dt);
        else driveCityTo(plan.stop.x,plan.stop.z,dt,speed);
        plan.observe(dt,{k==0?policeX:city.policePos.x,k==0?policeZ:city.policePos.z},true);
    }
    district::ConversationPoint accessiblePlayerDoor(float ox,float oz) const {
        return district::accessibleDriverPoint(ox,oz,carX,carZ,carYaw,
            [&](float x,float z){return walkClear(x,z);});
    }
    float patrolReturnStuck[2]={};
    void patrolReturnWalk(int k,WalkRoute &route,float &ox,float &oz,float &yaw,float tx,float tz,float speed,float dt){
        float px=ox,pz=oz;
        walkToward(route,ox,oz,yaw,tx,tz,speed*dt,dt);
        if(std::hypot(tx-ox,tz-oz)>.85f && std::hypot(ox-px,oz-pz)<.01f*dt)
            patrolReturnStuck[k]+=dt;
        else patrolReturnStuck[k]=0;
        if(patrolReturnStuck[k]>=5.f){route=WalkRoute{};patrolReturnStuck[k]=0;}
    }
    float sinceExit[2]={1e9f,1e9f};
    bool startPatrolTransfer(int k,bool entering){
        if(patrolTransfer[k].active)return false;
        if(entering && sinceExit[k]<3.f)return false;
        if(entering && playerResponder==(k==0?Responder::Street:Responder::City) && policeState!=0 && (policeState!=4 || !inCar))return false;
        if(entering){
            auto door=district::driverDoorOffset(k==0?policeYaw:city.policeYaw);
            float dx=(k==0?policeX:city.policePos.x)+door.x;
            float dz=(k==0?policeZ:city.policePos.z)+door.z;
            if(k==0?!officerVisible():!city.officerVisible)return false;
            if(std::hypot(dx-(k==0?officerX:city.officer.x),dz-(k==0?officerZ:city.officer.z))>=.85f)return false;
        }
        patrolTransfer[k].start(entering);
        pursuitParking[k].reset();pursuitSpeed[k]=0;
        if(k==0)officerPath=WalkRoute{};else cityOfficerPath=WalkRoute{};
        if(playerResponder==(k==0?Responder::Street:Responder::City))playerApproach.reset();
        return true;
    }
    void updatePatrolTransfers(float dt){
        for(int k=0;k<2;k++)sinceExit[k]=std::min(1e9f,sinceExit[k]+dt);
        if(playerResponder==Responder::Street && policeState!=0)streetReturning=false;
        if(cityPlayerCase && playerResponder==Responder::City && policeState!=0)cityReturning=false;
        if(streetReturning && !patrolTransfer[0].active && !streetPatrolDetached){
            if(!officerVisible())streetReturning=false;
            else{
                auto d=district::driverDoorOffset(policeYaw);
                float tx=policeX+d.x,tz=policeZ+d.z;
                patrolReturnWalk(0,officerPath,officerX,officerZ,officerYaw,tx,tz,3.8f,dt);
                if(std::hypot(tx-officerX,tz-officerZ)<.85f)startPatrolTransfer(0,true);
            }
        }
        for(int k=0;k<2;k++){
            auto &t=patrolTransfer[k];
            if(t.active){
                bool done=t.tick(dt);
                float x=k==0?policeX:city.policePos.x,z=k==0?policeZ:city.policePos.z;
                float a=k==0?policeYaw:city.policeYaw;
                auto door=district::driverDoorOffset(a);
                float sx=x-.38f*std::cos(a)-.22f*std::sin(a);
                float sz=z-.38f*std::sin(a)+.22f*std::cos(a);
                float q=t.outside(),ox=sx+(x+door.x-sx)*q,oz=sz+(z+door.z-sz)*q;
                if(k==0){officerX=t.onFoot()?ox:-1000;officerZ=oz;officerYaw=a;}
                else{city.officerVisible=t.onFoot();city.officer={ox,oz};city.officerYaw=a;city.policeDoor=t.door();}
                if(done){
                    if(t.entering){
                        if(k==0){officerX=-1000;parkedPost=-2;streetReturning=false;
                            if(npcCases[k].stage==5)npcCases[k].stage=2;
                            else if(policeState==4)policeState=playerResponder==Responder::Street?1:0;
                        }else{
                            city.officerVisible=false;city.policeDoor=0;
                            if(npcCases[k].stage==5)npcCases[k].stage=2;
                            if(cityReturning){cityReturning=false;city.playerControl=false;}
                            else if(cityPlayerCase && policeState==4)policeState=1;
                        }
                        if(npcCases[k].stage==7){
                            npcCases[k]=NpcCase{};npcOfficerPath[k]=WalkRoute{};
                            if(k==1){city.playerControl=false;city.policeMode=district::CityLife::ReturnPatrol;
                                city.policeS=city.road.nearest(city.policePos);}
                            else{patrolJoined=false;policeRouteDistance=-1;}
                        }
                    }else{
                        sinceExit[k]=0.f;
                        if(npcCases[k].stage==6)npcCases[k].stage=3;
                        if(playerResponder==(k==0?Responder::Street:Responder::City) && policeState!=0){
                            policeState=2;chaseFootTime=0;stopTimer=0;
                            if(k==0)streetReturning=false;
                            else {cityReturning=false;city.playerControl=true;}
                        }
                    }
                }
                continue;
            }
            if(k==1&&cityReturning&&grabbed!=27&&grabbed!=42&&!cityPatrolDetached){
                auto door=district::driverDoorOffset(city.policeYaw);
                float x=city.policePos.x+door.x,z=city.policePos.z+door.z;
                bool visible=city.officerVisible;city.officerVisible=false;
                patrolReturnWalk(1,cityOfficerPath,city.officer.x,city.officer.z,city.officerYaw,x,z,3.8f,dt);
                city.officerVisible=visible;
                if(std::hypot(city.officer.x-x,city.officer.z-z)<.85f)startPatrolTransfer(1,true);
            }
        }
    }
    float inspectWalk(district::ApproachHold &hold,WalkRoute &route,float &x,float &z,float &yaw,
                      float tx,float tz,float faceX,float faceZ,float speed,float dt,float enter=.82f){
        float distance=std::hypot(tx-x,tz-z);
        if(!hold.stop(distance,enter))walkToward(route,x,z,yaw,tx,tz,speed*dt,dt);
        else{
            float target=std::atan2(faceX-x,-(faceZ-z));
            yaw+=std::remainder(target-yaw,6.2831853f)*std::min(1.f,dt*8.f);
        }
        return std::hypot(tx-x,tz-z);
    }
    // On foot the player is itself an obstacle. Stop outside its capsule and
    // complete the same conversation handshake used by every responder.
    bool approachPlayerOnFoot(WalkRoute &route,float &ox,float &oz,float &oa,float speed,float dt){
        float distance=std::hypot(x-ox,z-oz);
        if(district::conversationRange(distance)){
            float face=std::atan2(x-ox,-(z-oz));
            oa+=std::remainder(face-oa,6.2831853f)*std::min(1.f,dt*8.f);
            stopTimer+=dt;
            if(stopTimer>=.72f){
                policeState=3;footVX=footVZ=0;stopTimer=0;return true;
            }
        }else{
            stopTimer=0;
            auto point=district::conversationPoint(ox,oz,x,z);
            walkToward(route,ox,oz,oa,point.x,point.z,speed*dt,dt);
        }
        return false;
    }
    void npcStopsStep(float dt){
        for(int k=0;k<3;k++){
            auto &c=npcCases[k];if(c.subject<0)continue;
            if((k==0&&streetPatrolDetached)||(k==1&&cityPatrolDetached))continue;
            if(k<2&&patrolTransfer[k].active)continue;
            int id=c.subject;
            if((id<3 && city.cars[id].taken)||(id>=3 && trafficDetached[id-3])){
                releaseNpc(id);c=NpcCase{};npcOfficerPath[k]=WalkRoute{};
                if(k==1){city.playerControl=false;city.policeMode=district::CityLife::ReturnPatrol;city.policeS=city.road.nearest(city.policePos);}
                continue;
            }
            auto target=npcCarPos(id);float a=npcCarYaw(id);
            float px=k==0?policeX:k==1?city.policePos.x:guardX;
            float pz=k==0?policeZ:k==1?city.policePos.z:guardZ;
            float ox0=k==0?officerX:k==1?city.officer.x:guardX;
            float oz0=k==0?officerZ:k==1?city.officer.z:guardZ;
            auto point=vehicleInspectionPoint(ox0,oz0,target.x,target.z,a);
            float doorX=point.x,doorZ=point.z;
            float pa=k==0?policeYaw:city.policeYaw;
            auto &route=npcOfficerPath[k];
            c.timer+=dt;
            if(k==2){
                float gx=c.stage>=4?district::guardHomeX:doorX;
                float gz=c.stage>=4?district::guardHomeZ:doorZ;
                walkToward(route,guardX,guardZ,guardYaw,gx,gz,2.4f*dt,dt);
                if(c.stage<4 && std::hypot(guardX-doorX,guardZ-doorZ)<.9f){
                    if(c.stage!=3){c.stage=3;c.stuck=0;}
                    c.stuck+=dt;if(c.stuck>4.f){releaseNpc(id);c.stage=4;route=WalkRoute{};}
                }else if(c.stage>=4 && std::hypot(guardX-gx,guardZ-gz)<1.f){c=NpcCase{};route=WalkRoute{};}
                continue;
            }
            float &ox=k==0?officerX:city.officer.x;
            float &oz=k==0?officerZ:city.officer.z;
            float &oa=k==0?officerYaw:city.officerYaw;
            // The city officer is a separate rendered actor. Temporarily exclude
            // that actor from the walking collision query for its own route.
            auto walkOfficer=[&](float x,float z){
                bool visible=city.officerVisible;if(k==1)city.officerVisible=false;
                float beforeX=ox,beforeZ=oz;
                walkToward(route,ox,oz,oa,x,z,2.8f*dt,dt);
                if(k==1){city.officerVisible=visible;city.officerPhase+=std::hypot(ox-beforeX,oz-beforeZ)*5.f;}
            };
            if(c.stage==1){
                bool onFoot=k==1?city.officerVisible:officerVisible();
                if(district::nearbyFootOfficer(onFoot,std::hypot(ox-doorX,oz-doorZ))){
                    c.stage=3;c.stuck=0;route=WalkRoute{};
                }else if(onFoot){
                    auto own=district::driverDoorOffset(pa);
                    float gx=px+own.x,gz=pz+own.z;
                    walkOfficer(gx,gz);
                    if(std::hypot(ox-gx,oz-gz)<.85f && startPatrolTransfer(k,true)){c.stage=5;route=WalkRoute{};}
                }else c.stage=2;
            }else if(c.stage==2){
                if(std::hypot(px-target.x,pz-target.z)<9.f){
                    auto own=district::driverDoorOffset(pa);
                    if(walkClear(px+own.x,pz+own.z)){
                        c.stage=6;c.stuck=0;startPatrolTransfer(k,false);route=WalkRoute{};
                    }
                }else{
                    float gx=target.x-7.f*std::sin(a),gz=target.z+7.f*std::cos(a);
                    if(k==0)policeDriveTo(gx,gz,4.5f,dt);else driveCityTo(gx,gz,dt);
                }
            }else if(c.stage==3){
                bool visible=city.officerVisible;if(k==1)city.officerVisible=false;
                float bx=ox,bz=oz;
                float distance=inspectWalk(npcApproach[k],route,ox,oz,oa,doorX,doorZ,target.x,target.z,2.8f,dt);
                if(k==1){city.officerVisible=visible;city.officerPhase+=std::hypot(ox-bx,oz-bz)*5.f;}
                if(distance<1.f){
                    c.stuck+=dt;
                    if(c.stuck>4.f){releaseNpc(id);c.stage=4;route=WalkRoute{};}
                }
            }else{
                if(c.stage!=4)continue;
                auto own=district::driverDoorOffset(pa);
                float gx=px+own.x,gz=pz+own.z;
                walkOfficer(gx,gz);
                if(std::hypot(ox-gx,oz-gz)<.85f){
                    // Keep the case until the door has closed.
                    if(startPatrolTransfer(k,true)){c.stage=7;route=WalkRoute{};}
                }
            }
        }
    }
    void checkNpcViolations(const std::array<district::CityPoint,6>& before){
        for(int i=0;i<6;i++){
            if(i<3){const auto &c=city.cars[i];if(c.taken || c.mode!=district::CityLife::Drive || !c.offender)continue;}
            else if(!trafficRunRed[i-3] || trafficDetached[i-3] || grabbed==15+i-3 || (inCar&&activeCar==15+i-3))continue;
            auto p=npcCarPos(i);float a=npcCarYaw(i);
            if(district::crossedRedStop(before[i].x,before[i].z,p.x,p.z,a,worldTime)){
                if(i<3)city.cars[i].offender=false;else trafficRunRed[i-3]=false;
                reportNpc(i);
            }
        }
    }
    void cityPlayerStep(float dt){
        if(interior){endCityPlayerCase();return;}
        if(policeState==3)return;
        float tx=inCar?carX:x,tz=inCar?carZ:z;
        if(policeState==1){
            if(city.officerVisible){policeState=2;cityOfficerPath=WalkRoute{};chaseFootTime=0;}
            else {pursuitDrive(1,tx,tz,inCar?carYaw:0.f,dt);return;}
        }
        if(policeState==4){
            float d=std::hypot(tx-city.officer.x,tz-city.officer.z);
            if(!inCar || d<4.f){policeState=2;cityOfficerPath=WalkRoute{};chaseFootTime=0;return;}
            auto door=district::driverDoorOffset(city.policeYaw);
            float xx=city.policePos.x+door.x,zz=city.policePos.z+door.z;
            bool visible=city.officerVisible;city.officerVisible=false;
            patrolReturnWalk(1,cityOfficerPath,city.officer.x,city.officer.z,city.officerYaw,xx,zz,3.8f,dt);
            city.officerVisible=visible;
            if(std::hypot(xx-city.officer.x,zz-city.officer.z)<.85f)startPatrolTransfer(1,true);
            return;
        }
        if(policeState==2){
            float d=std::hypot(tx-city.officer.x,tz-city.officer.z);
            chaseFootTime+=dt;
            if(inCar && district::returnToPatrol(chaseFootTime,d,
                std::hypot(city.officer.x-city.policePos.x,city.officer.z-city.policePos.z),
                std::hypot(tx-city.policePos.x,tz-city.policePos.z),inCar,carVelocity)){
                policeState=4;cityOfficerPath=WalkRoute{};chaseFootTime=stopTimer=0;return;
            }
            if(!inCar){
                bool visible=city.officerVisible;city.officerVisible=false;
                auto before=city.officer;
                approachPlayerOnFoot(cityOfficerPath,city.officer.x,city.officer.z,city.officerYaw,3.8f,dt);
                city.officerPhase+=district::cityLength(city.officer-before)*5.f;
                city.officerVisible=visible;return;
            }
            bool visible=city.officerVisible;city.officerVisible=false;
            auto point=accessiblePlayerDoor(city.officer.x,city.officer.z);
            auto before=city.officer;
            inspectWalk(playerApproach,cityOfficerPath,city.officer.x,city.officer.z,city.officerYaw,
                point.x,point.z,tx,tz,3.8f,dt,.55f);
            city.officerPhase+=district::cityLength(city.officer-before)*5.f;
            city.officerVisible=visible;
            auto door=district::driverDoorOffset(carYaw);
            float dist=std::hypot(carX+door.x-city.officer.x,carZ+door.z-city.officer.z);
            if(inspectionLockReady(dt,dist)){policeState=3;footVX=footVZ=0;lockForceTime=0;}
        }
    }
    bool npcCarSpeedStopped(int id)const{
        return id<3?city.cars[id].speed<.2f:trafficVelocity[id-3]<.2f;
    }
    void supportNotice(int event){supportEvent=event;++supportSequence;}
    // Backup may come from anywhere on the map. Visibility is needed to
    // initiate a stop, never to accept an already assigned incident.
    std::array<bool,4> operationalUnits()const{
        return {{!streetPatrolDetached && !(inCar&&activeCar==6) && grabbed!=6 && grabbed!=22 && npcFall[4]<=0,
                 !cityPatrolDetached && !(inCar&&activeCar==27) && grabbed!=27 && grabbed!=42,
                 npcFall[5]<=0 && grabbed!=23, stationFall<=0 && grabbed!=43}};
    }
    int backupUnit(int owner,float tx,float tz,unsigned excluded)const{
        auto alive=operationalUnits();
        bool free[4]={!streetReturning&&!patrolTransfer[0].active&&playerResponder!=Responder::Street&&npcCases[0].subject<0
                         && !(policeState==4&&playerResponder==Responder::None),
                      !cityReturning&&!patrolTransfer[1].active&&!cityPlayerCase&&npcCases[1].subject<0
                         && !city.playerControl&&city.policeMode==district::CityLife::Patrol,
                      !guardChasing&&npcCases[2].subject<0&&playerResponder!=Responder::Booth,
                      !stationReturning&&!stationSupport&&stationNpc<0&&playerResponder!=Responder::Station
                         && stationCheck.stage==district::CheckStage::Idle};
        float ux[4]={officerVisible()?officerX:policeX,city.officerVisible?city.officer.x:city.policePos.x,guardX,stationX};
        float uz[4]={officerVisible()?officerZ:policeZ,city.officerVisible?city.officer.z:city.policePos.z,guardZ,stationZ};
        int best=-1;float score=std::numeric_limits<float>::infinity();
        for(int i=0;i<4;i++)if(i!=owner&&!(excluded&(1u<<i))&&alive[i]&&free[i]){
            bool mobile=i<2;
            bool onFoot=i==0?officerVisible():i==1?city.officerVisible:true;
            float carX0=i==0?policeX:city.policePos.x,carZ0=i==0?policeZ:city.policePos.z;
            float toCar=mobile?std::hypot(ux[i]-carX0,uz[i]-carZ0):0.f;
            float direct=std::hypot(tx-ux[i],tz-uz[i]);
            float roadMetres=INFINITY,roadAccess=0,fromRoad=0;
            if(mobile){
                // This runs only when a stalled response requests a replacement.
                // The taxi network contains the inter-district road connectors.
                const auto &road=taxi.road;
                float a=road.nearest({carX0,carZ0}),b=road.nearest({tx,tz});
                auto entry=road.at(a),exit=road.at(b);
                roadAccess=std::hypot(entry.x-carX0,entry.z-carZ0);
                fromRoad=std::hypot(exit.x-tx,exit.z-tz);
                if(roadAccess<20.f && fromRoad<30.f)roadMetres=road.route(a,b).total();
            }
            float s=district::responseRouteArrival(direct,i==2?3.5f:3.8f,mobile,onFoot,
                toCar,roadMetres,roadAccess,fromRoad);
            if(s<score){score=s;best=i;}
        }
        return best;
    }
    bool otherUnitOperational(int owner)const{
        auto alive=operationalUnits();
        for(int i=0;i<4;i++)if(i!=owner&&alive[i])return true;
        return false;
    }
    void returnReassignedUnit(int owner){
        if(owner==0){
            npcOfficerPath[0]=WalkRoute{};
            if(officerVisible()){streetReturning=true;officerPath=WalkRoute{};}
        }else if(owner==1){
            cityPlayerCase=false;cityReturning=city.officerVisible;city.playerControl=cityReturning;
            city.policeMode=district::CityLife::ReturnPatrol;city.policeS=city.road.nearest(city.policePos);
            cityOfficerPath=WalkRoute{};npcOfficerPath[1]=WalkRoute{};
        }else if(owner==2){
            guardChasing=false;guardReturnStage=0;guardPath=WalkRoute{};npcOfficerPath[2]=WalkRoute{};
        }else{stationReturning=true;stationPath=WalkRoute{};}
    }
    void transferResponse(int owner,int next,int npc){
        returnReassignedUnit(owner);
        if(npc<0){
            playerResponder=static_cast<Responder>(next);policeState=1;
            if(next==1)beginCityPlayerCase();
            if(next==2)guardChasing=true;
            if(next==0&&officerVisible())policeState=2;
        }else{
            if(owner==3){stationNpc=-1;stationNpcTime=stationNpcElapsed=0;}
            else npcCases[owner]=NpcCase{};
            if(next==3){stationNpc=npc;stationNpcTime=stationNpcElapsed=0;stationReturning=false;stationPath=WalkRoute{};}
            else{
                npcCases[next]={npc,1,0,0};npcOfficerPath[next]=WalkRoute{};
                if(next==1){city.playerControl=true;city.patrolRestState=0;city.patrolRestSlot=-1;city.patrolDriveTime=0;}
            }
        }
        supportNotice(2);
    }
    void recoverResponses(float dt){
        auto positionOf=[&](int owner)->district::ApproachPoint{
            if(owner==0)return {officerVisible()?officerX:policeX,officerVisible()?officerZ:policeZ};
            if(owner==1)return {city.officerVisible?city.officer.x:city.policePos.x,
                                city.officerVisible?city.officer.z:city.policePos.z};
            if(owner==2)return {guardX,guardZ};
            return {stationX,stationZ};
        };
        for(int slot=0;slot<7;slot++){
            bool player=slot==6;int owner=-1,npc=player?-1:slot;
            if(player){
                if(!interior&&(policeState==1||policeState==2||policeState==4))owner=static_cast<int>(playerResponder);
            }else{
                if(stationNpc==npc)owner=3;
                else for(int k=0;k<3;k++)if(npcCases[k].subject==npc &&
                    (npcCases[k].stage==1||npcCases[k].stage==2||npcCases[k].stage==3||
                     npcCases[k].stage==5||npcCases[k].stage==6)){owner=k;break;}
            }
            auto &watch=responseRecovery[slot];
            if(owner<0){watch.reset();continue;}
            // Let a door animation finish before transferring its actor.
            if(owner<2&&patrolTransfer[owner].active)continue;
            if((owner==0&&npcFall[4]>0)||(owner==2&&npcFall[5]>0)||(owner==3&&stationFall>0)){
                watch.reset();continue;
            }
            float tx=player?(inCar?carX:x):npcCarPos(npc).x;
            float tz=player?(inCar?carZ:z):npcCarPos(npc).z;
            float targetYaw=player?carYaw:npcCarYaw(npc);
            if(!player||inCar){auto door=district::driverDoorOffset(targetYaw);tx+=door.x;tz+=door.z;}
            auto pos=positionOf(owner);
            float distance=std::hypot(tx-pos.x,tz-pos.z);
            if(distance<1.15f){watch.reset();continue;}
            bool stalled=player?watch.tickMoving(dt,distance,pos.x,pos.z,tx,tz):watch.tick(dt,distance,true);
            if(!stalled)continue;
            // The incident keeps its owner while the route is retried. Never
            // dispatch a second officer merely because the owner walked a detour.
            if(owner==0)officerPath=WalkRoute{};
            else if(owner==1)cityOfficerPath=WalkRoute{};
            else if(owner==2)guardPath=WalkRoute{};
            else stationPath=WalkRoute{};
            auto alive=operationalUnits();
            if(alive[owner] && watch.stalled<30.f){
                watch.requested(false,6.f);
                continue;
            }
            int next=backupUnit(owner,tx,tz,watch.exclusions());
            if(next>=0){
                watch.transferred(owner);
                transferResponse(owner,next,npc);
            }else{
                watch.requested(false,6.f);
                // Busy or temporarily inaccessible units can still help later.
                // Cancel only an ordinary stop with no operational alternative.
                if(watch.lastResort(otherUnitOperational(owner)) && (!player || wanted==0)){
                    if(player){returnReassignedUnit(owner);clearCase();}
                    else{
                        releaseNpc(npc);returnReassignedUnit(owner);
                        if(owner==3)stationNpc=-1;else npcCases[owner]=NpcCase{};
                    }
                    watch.reset();supportNotice(4);
                }
            }
        }
    }
    void stationSocialStep(float dt,bool horn){
        using S=district::CheckStage;
        if(horn&&!previousHorn&&!interior){
            float hx=inCar?carX:x,hz=inCar?carZ:z;
            for(int i=0;i<6;i++){auto p=npcCarPos(i);driverReaction[i].hear(std::hypot(p.x-hx,p.z-hz));}
        }
        previousHorn=horn;
        bool eligible=!interior&&!inCar&&stationFall<=0&&grabbed!=43&&!stationReturning&&!stationSupport&&stationNpc<0
            && playerResponder==Responder::None && policeState==0;
        S before=stationCheck.stage;
        stationCheck.tick(dt,std::hypot(x-stationX,z-stationZ),eligible,wanted>0);
        if((before==S::Refused || before==S::Wanted)&&stationCheck.stage==S::Idle && eligible){
            if(before==S::Refused)wanted=std::max(wanted,4);
            playerResponder=Responder::Station;policeState=1;
        }
        float oldX=stationX,oldZ=stationZ;
        float px=inCar?carX:x,pz=inCar?carZ:z;
        bool playerCase=playerResponder==Responder::Station;
        if(stationFall>0 || grabbed==43){recoverResponses(dt);return;}
        bool moving=false;
        if(playerCase && !interior && policeState!=3){
            if(!inCar){
                approachPlayerOnFoot(stationPath,stationX,stationZ,stationYaw,3.8f,dt);
                moving=policeState!=3;
            }else{
            float tx=px,tz=pz;
            auto point=vehicleInspectionPoint(stationX,stationZ,carX,carZ,carYaw,true);
            tx=point.x;tz=point.z;
            walkToward(stationPath,stationX,stationZ,stationYaw,tx,tz,3.8f*dt,dt);
            moving=true;
            if(inspectionLockReady(dt,std::hypot(tx-stationX,tz-stationZ))){policeState=3;footVX=footVZ=0;}
            }
        }else if(stationNpc>=0){
            int id=stationNpc;auto p=npcCarPos(id);
            if((id<3 && city.cars[id].taken)||(id>=3 && trafficDetached[id-3])){releaseNpc(id);stationNpc=-1;stationReturning=true;}
            else {
                auto point=vehicleInspectionPoint(stationX,stationZ,p.x,p.z,npcCarYaw(id),true);
                float tx=point.x,tz=point.z;
                walkToward(stationPath,stationX,stationZ,stationYaw,tx,tz,2.8f*dt,dt);moving=true;
                if(std::hypot(tx-stationX,tz-stationZ)<1.1f){
                    stationNpcTime+=dt;
                    if(stationNpcTime>4.f){releaseNpc(id);stationNpc=-1;stationNpcTime=0;stationReturning=true;stationPath=WalkRoute{};}
                }
            }
        }else if(stationSupport){
            if(interior || policeState==0 || policeState==3 || (wanted==0&&pendingFine==0)){
                stationSupport=false;stationReturning=true;supportNotice(4);
            }else{
                float tx=px,tz=pz;
                if(inCar){auto d=district::driverDoorOffset(carYaw);tx+=d.x;tz+=d.z;}
                walkToward(stationPath,stationX,stationZ,stationYaw,tx,tz,3.6f*dt,dt);moving=true;
            }
        }else if(stationReturning){
            walkToward(stationPath,stationX,stationZ,stationYaw,district::stationOfficerX,district::stationOfficerZ,2.8f*dt,dt);
            moving=true;
            if(std::hypot(stationX-district::stationOfficerX,stationZ-district::stationOfficerZ)<.65f){
                stationReturning=false;stationPath=WalkRoute{};stationYaw=0;moving=false;
            }
        }else if(stationCheck.stage!=S::Idle){
            float a=std::atan2(x-stationX,-(z-stationZ));
            stationYaw+=std::remainder(a-stationYaw,6.2831853f)*std::min(1.f,dt*6.f);
        }
        float moved=std::hypot(stationX-oldX,stationZ-oldZ);
        stationPhase=moving&&moved>.001f?std::fmod(stationPhase+moved*7.f,8.f):8.f;
        recoverResponses(dt);
    }
    void driverSocialStep(float dt){
        driverEventCooldown=std::max(0.f,driverEventCooldown-dt);
        for(int i=0;i<6;i++){
            bool active=i<3?(!city.cars[i].taken && city.cars[i].mode==district::CityLife::Drive):
                (!trafficDetached[i-3] && !(inCar&&activeCar==15+i-3));
            auto p=npcCarPos(i);float a=npcCarYaw(i);
            float speed=i<3?city.cars[i].speed:trafficVelocity[i-3];
            auto stop=district::stopApproach(p.x,p.z,a);
            bool red=std::isfinite(stop.distance)&&stop.distance<8.f&&district::signalPhase(worldTime,stop.cross)==0;
            float dx=x-p.x,dz=z-p.z;
            float ahead=dx*std::sin(a)-dz*std::cos(a),side=std::abs(dx*std::cos(a)+dz*std::sin(a));
            bool danger=!interior && inCar && ahead>0 && ahead<5.8f && side<1.6f && std::abs(carVelocity)>2.f;
            bool passing=i<3?city.cars[i].avoidance.side!=0:trafficAvoid[i-3].side!=0;
            auto r=driverReaction[i].tick(dt,active&&speed<.35f,red,danger&&active,passing,.20f+.15f*(i%5));
            if(!active || driverEventCooldown>0 || (!r.horn&&r.event==district::DriverEvent::None))continue;
            driverEvent=static_cast<int>(r.event);driverHorn=r.horn;
            driverEventX=p.x;driverEventZ=p.z;driverEventId=i;
            ++driverSequence;driverEventCooldown=2.f;
            if(r.horn)for(int j=0;j<6;j++)if(i!=j){auto q=npcCarPos(j);
                driverReaction[j].hear(std::hypot(q.x-p.x,q.z-p.z));}
        }
    }
    void guardStep(float dt){
        if(grabbed==23)return;
        float px=inCar?carX:x,pz=inCar?carZ:z;
        if(patrolTransfer[0].active && playerResponder==Responder::Booth)return;
        if(npcCases[2].subject>=0)return;
        guardChasing=!interior && playerResponder==Responder::Booth && policeState!=0;
        if(guardChasing){
            guardReturnStage=0;
            if(inCar){
                auto point=vehicleInspectionPoint(guardX,guardZ,carX,carZ,carYaw);
                guardGoalX=point.x;guardGoalZ=point.z;
            }else{
                approachPlayerOnFoot(guardPath,guardX,guardZ,guardYaw,3.5f,dt);
                guardGoalX=guardX;guardGoalZ=guardZ;
                return;
            }
        }else{
            // Use the open side of the booth from the yard and the pedestrian
            // entrance from the street. Keep the chosen route until inside.
            if(guardReturnStage==0 && std::hypot(guardX-district::guardHomeX,guardZ-district::guardHomeZ)>.25f){
                guardReturnStage=guardZ<54.45f?1:2;
            }
            if(guardReturnStage==1){
                guardGoalX=district::boothLaneX;guardGoalZ=53.25f;
                if(std::hypot(guardX-guardGoalX,guardZ-guardGoalZ)<.30f)guardReturnStage=3;
            }
            if(guardReturnStage==2){
                guardGoalX=district::boothLaneX;guardGoalZ=58.f;
                if(std::hypot(guardX-guardGoalX,guardZ-guardGoalZ)<.30f)guardReturnStage=3;
            }
            if(guardReturnStage==3){
                guardGoalX=district::boothLaneX;guardGoalZ=56.1f;
                if(std::hypot(guardX-guardGoalX,guardZ-guardGoalZ)<.30f)guardReturnStage=4;
            }
            if(guardReturnStage==4 || guardReturnStage==0){
                guardGoalX=district::guardHomeX;guardGoalZ=district::guardHomeZ;
                if(std::hypot(guardX-guardGoalX,guardZ-guardGoalZ)<.20f)guardReturnStage=0;
            }
        }
        float gdx=guardGoalX-guardX,gdz=guardGoalZ-guardZ,gd=std::hypot(gdx,gdz);
        if(!guardChasing && gd<=.20f)guardYaw=0;
        if(npcFall[5]<=0&&gd>.20f&&policeState!=3){
            walkToward(guardPath,guardX,guardZ,guardYaw,guardGoalX,guardGoalZ,
                       std::min(gd,dt*(guardChasing?3.5f:1.6f)),dt);
        }
        if(npcFall[5]<=0&&policeState!=3&&guardChasing&&!interior){
            bool reached=inCar?(std::hypot(guardX-guardGoalX,guardZ-guardGoalZ)<.85f&&std::abs(carVelocity)<.55f)
                :std::hypot(px-guardX,pz-guardZ)<1.25f;
            if(reached){
                if(!inCar || inspectionLockReady(dt,std::hypot(guardX-guardGoalX,guardZ-guardGoalZ))){
                    policeState=3;footVX=footVZ=0;}
                return;
            }
        }
    }
    void updateIdlePatrols(float dt){
        using P=district::PatrolCruise;
        city.externalPatrol=true;
        for(int k=0;k<2;k++){
            auto &p=patrolCruise[k];
            bool busy=k==0?(streetReturning||streetPatrolDetached||grabbed==6||grabbed==22||
                (inCar&&activeCar==6)||playerResponder==Responder::Street||npcCases[0].subject>=0):
                (cityPlayerCase||cityReturning||cityPatrolDetached||grabbed==27||grabbed==42||
                (inCar&&activeCar==27)||npcCases[1].subject>=0||city.policeMode!=district::CityLife::Patrol);
            if(busy){
                p.reset();city.managedPatrolSlots[k]=-1;
                if(k==1)city.patrolOnRoad=false;
                if(k==0){patrolJoined=false;policeRouteDistance=-1;}
                continue;
            }
            if(patrolTransfer[k].active || pedestrianInjuries[k==0?4:13].down())continue;
            bool onFoot=k==0?officerVisible():city.officerVisible;
            float &ox=k==0?officerX:city.officer.x;
            float &oz=k==0?officerZ:city.officer.z;
            float &oa=k==0?officerYaw:city.officerYaw;
            float &yaw=k==0?policeYaw:city.policeYaw;
            district::CityPoint pos=k==0?district::CityPoint{policeX,policeZ}:city.policePos;
            if(p.phase==P::Align && onFoot)p.seatThen(P::Align);
            if(p.phase==P::ReturnOfficer){
                if(!onFoot)p.seated();
                else{
                    auto d=district::driverDoorOffset(yaw);
                    float tx=pos.x+d.x,tz=pos.z+d.z;
                    auto &route=k==0?officerPath:cityOfficerPath;
                    patrolReturnWalk(k,route,ox,oz,oa,tx,tz,3.8f,dt);
                    if(std::hypot(tx-ox,tz-oz)<.85f && startPatrolTransfer(k,true))p.phase=P::AwaitSeat;
                    continue;
                }
            }
            if(p.phase==P::AwaitSeat){
                if(onFoot)continue;
                p.seated();
            }
            if(p.phase==P::Rest && !p.postStarted){
                if(startPatrolTransfer(k,false))p.postStarted=true;
                continue;
            }
            auto clear=[&](district::CityPoint q,float a,float future){
                return policeClear(q.x,q.z,a,k==0?6:27,true,future);
            };
            auto signal=[&](district::CityPoint q,float a){
                auto stop=district::stopApproach(q.x,q.z,a);
                return (district::signalPhase(worldTime,stop.cross)==0 ||
                    junctionBlocked(q.x,q.z,a,k==0?6:27))?stop.distance:std::numeric_limits<float>::infinity();
            };
            auto available=[&](int slot){
                return city.freeSlot(slot,-1) && city.managedPatrolSlots[1-k]!=slot;
            };
            auto join=[&](district::CityPoint q,district::CityPoint &where,float &a,float &v){
                v=steerPatrol(k,q.x,q.z,P::cruiseSpeed,dt,true);
                if(k==0){
                    where={policeX,policeZ};a=policeYaw;
                }else{
                    where=city.policePos;a=city.policeYaw;
                }
            };
            float speed=0;
            district::stepPatrolCruise(p,city,dt,pos,yaw,speed,clear,signal,available,join);
            city.managedPatrolSlots[k]=p.slot;
            if(k==0){
                policeX=pos.x;policeZ=pos.z;
                patrolJoined=p.phase==P::Cruise;
                policeRouteDistance=patrolJoined?p.s:-1;
                primaryPatrolAvoidance=p.avoidance;
                if(hasPoliceBody)physics.GetBodyInterface().SetPositionAndRotation(policeBody,
                    RVec3(policeX,.68f,policeZ),Quat::sRotation(Vec3::sAxisY(),-policeYaw),EActivation::DontActivate);
            }else{
                city.policePos=pos;city.policeSpeed=speed;
                city.patrolOnRoad=p.phase==P::Cruise;
                if(city.patrolOnRoad){city.policeS=p.s;city.policeAvoidance=p.avoidance;}
            }
        }
    }
    bool playerInPoliceView(float px,float pz)const{
        if(interior)return false;
        auto visible=[&](float ox,float oz,bool seated){
            float dx=px-ox,dz=pz-oz,d=std::hypot(dx,dz);
            if(d>35.f)return false;
            float skip=seated?2.8f:.45f;
            if(d<skip+1.f)return true;
            return ray(ox+dx/d*skip,1.65f,oz+dz/d*skip,
                       dx/d*(d-skip-1.f),0,dz/d*(d-skip-1.f))>.98f;
        };
        switch(playerResponder){
            case Responder::Street:return visible(officerVisible()?officerX:policeX,officerVisible()?officerZ:policeZ,!officerVisible());
            case Responder::City:return visible(city.officerVisible?city.officer.x:city.policePos.x,
                                               city.officerVisible?city.officer.z:city.policePos.z,!city.officerVisible);
            case Responder::Booth:return visible(guardX,guardZ,false);
            case Responder::Station:return visible(stationX,stationZ,false);
            default:return policeWitness(px,pz)||cityWitness(px,pz);
        }
    }
    void policeStep(float dt) {
        if(policeState!=1 || (playerResponder!=Responder::Street && playerResponder!=Responder::City)){
            for(int k=0;k<2;k++){pursuitParking[k].reset();pursuitSpeed[k]=0;}
        }
        if((playerResponder==Responder::Street&&policeState!=0) ||
           (playerResponder==Responder::None&&policeState!=0) || (inCar&&activeCar==6) || npcCases[0].subject>=0){
            patrolJoined=false;primaryPatrolAvoidance={};policeRouteDistance=-1;
        }
        updateJunctionGates(dt);
        trafficStep(dt);
        float px=inCar?carX:x,pz=inCar?carZ:z;
        if(!interior && evasion<=0 && policeState==0 && (wanted>0||pendingFine>0))assignPlayerResponder(px,pz);
        if(wanted>0&&policeState!=3&&!playerInPoliceView(px,pz)){
            hiddenFromPolice=std::min(70.f,hiddenFromPolice+dt);
            if(hiddenFromPolice>=70.f){hiddenFromPolice=0;clearCase();}
        }else hiddenFromPolice=0;
        auto idleStreet=[](){};
        if(playerResponder==Responder::Station){idleStreet();return;}
        if(cityPlayerCase){idleStreet();if(!patrolTransfer[1].active)cityPlayerStep(dt);return;}
        if(patrolTransfer[0].active||streetPatrolDetached||grabbed==6||grabbed==22)return;
        // A booth officer handles this case on foot. Other officers keep
        // their own assignments and must not also chase the player.
        if(playerResponder==Responder::Booth){idleStreet();return;}
        if(npcCases[0].subject>=0)return;
        bool serviceVehicle=inCar&&((activeCar>=6&&activeCar<9)||activeCar==27);
        if(!insidePoliceYard()||uniformAccess||serviceVehicle){yardGrace=5.f;yardReported=false;}
        else if(!restrictedYard()){yardGrace=5.f;}
        else if(!yardReported&&policeState!=3){
            yardGrace=std::max(0.f,yardGrace-dt);
            if(yardGrace<=0 && assignPlayerResponder(px,pz)){yardReported=true;wanted=std::max(wanted,1);}
        }
        if(streetReturning && playerResponder!=Responder::Street)return;
        if(inCar&&activeCar==6){
            policeX=carX;policeZ=carZ;policeYaw=carYaw;
            float tx=carX-1.65f*std::cos(carYaw),tz=carZ-1.65f*std::sin(carYaw);
            float dx=tx-officerX,dz=tz-officerZ,d=std::hypot(dx,dz);
            float oldX=officerX,oldZ=officerZ;
            if(d>.05f){float stride=std::min(d,3.2f*dt);officerX+=dx/d*stride;officerZ+=dz/d*stride;officerYaw=std::atan2(dx,-dz);}
            officerAvoidPatrol(oldX,oldZ);
            if(inspectionLockReady(dt,std::hypot(tx-officerX,tz-officerZ))){
                policeState=3;footVX=footVZ=0;stopTimer=0;
            }
            return;
        }
        violationCooldown=std::max(0.f,violationCooldown-dt);
        cellTime=std::max(0.f,cellTime-dt);
        if(evasion>0){evasion=std::max(0.f,evasion-dt);if(evasion==0)clearCase();return;}
        if(policeState==3 || npcFall[4]>0)return;
        if(policeState==4){
            float d=std::hypot((inCar?carX:x)-officerX,(inCar?carZ:z)-officerZ);
            if(!inCar || d<4.f){policeState=2;officerPath=WalkRoute{};chaseFootTime=0;return;}
            auto door=district::driverDoorOffset(policeYaw);
            float tx=policeX+door.x,tz=policeZ+door.z;
            if(std::hypot(tx-officerX,tz-officerZ)<.85f){startPatrolTransfer(0,true);return;}
            patrolReturnWalk(0,officerPath,officerX,officerZ,officerYaw,tx,tz,3.8f,dt);
            return;
        }
        if(interior)return;
        if(policeState==2){
            float targetDistance=std::hypot((inCar?carX:x)-officerX,(inCar?carZ:z)-officerZ);
            chaseFootTime+=dt;
            if(inCar && district::returnToPatrol(chaseFootTime,targetDistance,
                std::hypot(officerX-policeX,officerZ-policeZ),
                std::hypot((inCar?carX:x)-policeX,(inCar?carZ:z)-policeZ),inCar,carVelocity)){
                policeState=4;officerPath=WalkRoute{};stopTimer=chaseFootTime=0;return;
            }
            if(!inCar){
                approachPlayerOnFoot(officerPath,officerX,officerZ,officerYaw,3.8f,dt);
                lockForceTime=0;return;
            }
            float tx=x,tz=z;
            if(inCar){
                auto point=accessiblePlayerDoor(officerX,officerZ);
                tx=point.x;tz=point.z;
            }
            inspectWalk(playerApproach,officerPath,officerX,officerZ,officerYaw,tx,tz,
                inCar?carX:x,inCar?carZ:z,3.8f,dt,.55f);
            auto door=district::driverDoorOffset(carYaw);
            float d=std::hypot(carX+door.x-officerX,carZ+door.z-officerZ);
            if(inspectionLockReady(dt,d)){
                policeState=3;footVX=footVZ=0;stopTimer=0;lockForceTime=0;
            }
            return;
        }

        if(!inCar && !policeState)return;
        checkTimer-=dt;
        if(inCar && checkTimer<=0 && policeState==0 && std::abs(carX)<12) {
            assignPlayerResponder(carX,carZ);checkTimer=120;
        }
        if(policeState!=1)return;
        float tx=inCar?carX:x,tz=inCar?carZ:z;
        bool onFoot=officerX>-900 && npcFall[4]<=0;
        if(onFoot){
            // The case already identifies the player. Walk to the door or
            // player using the pedestrian route, even around the patrol car.
            float d=std::hypot(tx-officerX,tz-officerZ);
            if(d<45.f || wanted>0 || pendingFine>0){
                policeState=2;chaseFootTime=0;stopTimer=0;officerPath=WalkRoute{};return;
            }
            policeState=4;return;
        }
        pursuitDrive(0,tx,tz,inCar?carYaw:0.f,dt);
    }
    float steering=0, motionYaw=0, bodyRoll=0, bodyPitch=0;
    float footVX=0,footVZ=0;
    void updatePoles(float dt){
        for(size_t i=0;i<poles.size();i++){
            auto &p=poles[i];
            if(!p.falling || p.angle>=1.5707963f)continue;
            p.angle=std::min(1.5707963f,p.angle+dt*(.8f+p.angle*2.5f));
            if(p.angle>=1.5707963f){
                float half=p.height*.5f, lift=std::max(0.f,-district::poleLowPoint(p,int(i)));
                float floor=groundHeight(p.x+p.dx*half,p.z+p.dz*half);
                Vec3 axis(p.dz,0,-p.dx);
                physics.GetBodyInterface().SetPositionAndRotation(poleBodies[i],
                    RVec3(p.x+p.dx*half,floor+lift,p.z+p.dz*half),
                    Quat::sRotation(axis,1.5707963f),EActivation::DontActivate);
            }
        }
    }
    void updatePushedCars(float dt){
        for(int i=0;i<6;i++){if(inCar&&i==activeCar){pushVX[i]=pushVZ[i]=0;continue;}auto &c=cars[i];float vx=pushVX[i],vz=pushVZ[i],v=std::hypot(vx,vz);if(v<.03f)continue;
            float dx=vx*dt,dz=vz*dt;bool clear=true;
            // Start obstacle rays just beyond the moving car's own footprint.
            float ux=vx/v,uz=vz/v;
            float extent=2.28f*std::abs(ux*std::sin(c.yaw)-uz*std::cos(c.yaw))+1.08f*std::abs(ux*std::cos(c.yaw)+uz*std::sin(c.yaw));
            for(float side:{-.65f,0.f,.65f}){float sx=c.x+ux*(extent+.08f)-uz*side,sz=c.z+uz*(extent+.08f)+ux*side;if(ray(sx,.65f,sz,ux*(v*dt+.08f),0,uz*(v*dt+.08f))<.98f)clear=false;}
            if(clear){c.x=std::clamp(c.x+dx,-67.f,67.f);c.z=std::clamp(c.z+dz,-67.f,67.f);if(c.exists)physics.GetBodyInterface().SetPositionAndRotation(c.body,RVec3(c.x,.68f,c.z),Quat::sRotation(Vec3::sAxisY(),-c.yaw),EActivation::DontActivate);}
            float decay=clear?std::exp(-1.6f*dt):0;pushVX[i]*=decay;pushVZ[i]*=decay;
        }
    }
    void drive(float dt,float steer,float throttle,bool handbrake){
        const float previousVelocity=carVelocity;
        // Reverse engages after stopping. Only the braking phase lights the
        // stop lamps, while the handbrake always lights them.
        brakeLevel=((throttle<-.1f&&previousVelocity>0)||handbrake)?1.f:0.f;
        if(handbrake)carVelocity=std::copysign(std::max(0.f,std::abs(carVelocity)-13.f*dt),carVelocity);
        else if(throttle>.1f&&preciseFuel>0&&engineRunning)carVelocity+=4.2f*dt;
        else if(throttle<-.1f){if(carVelocity>0)carVelocity=std::max(0.f,carVelocity-8.5f*dt);else if(engineRunning&&preciseFuel>0)carVelocity-=2.4f*dt;else carVelocity*=std::exp(-.25f*dt);}
        else carVelocity*=std::exp(-.25f*dt);
        carVelocity=std::clamp(carVelocity,-3.2f,16.5f);
        if(std::abs(carVelocity)<.035f && std::abs(throttle)<.1f)carVelocity=0;
        steering+=(steer-steering)*(1.f-std::exp(-7.f*dt));
        const float velocityRatio=std::abs(carVelocity)/16.5f;
        const float wheelAngle=steering*(.53f-.30f*velocityRatio);
        const float yawRate=carVelocity*std::tan(wheelAngle)/2.65f;
        carYaw=std::remainder(carYaw+yawRate*dt,6.2831853f);
        const float grip=handbrake?3.f:11.f;
        motionYaw+=std::remainder(carYaw-motionYaw,6.2831853f)*(1.f-std::exp(-grip*dt));
        motionYaw=std::remainder(motionYaw,6.2831853f);
        float forwardX=std::sin(motionYaw),forwardZ=-std::cos(motionYaw),distance=carVelocity*dt;
        float len=std::abs(distance),direction=distance>=0?1.f:-1.f;
        float fraction=1.f;float hitLeft=1.f,hitRight=1.f;
        int personContact=-1,vehicleContact=-1;
        float personFraction=1.f,vehicleFraction=1.f;
        // Sweep the complete car footprint so narrow poles cannot slip between rays.
        for(size_t i=0;i<poles.size();i++){
            auto &p=poles[i];
            if(p.falling && p.angle<1.3f)continue;
            float contact=1;
            for(float along : {-1.45f,-.72f,0.f,.72f,1.45f})
                contact=std::min(contact,district::poleTravel(p,carX+std::sin(carYaw)*along,
                    carZ-std::cos(carYaw)*along,forwardX*distance,forwardZ*distance,1.f));
            if(contact>=1)continue;
            if(!p.falling && std::abs(carVelocity)>=5.f){
                p.falling=true;p.dx=forwardX*direction;p.dz=forwardZ*direction;
                impact=std::abs(carVelocity);
                damage[activeCar]=std::min(1.f,damage[activeCar]+impact*.025f);
                float &end=direction>0?noseDamage[activeCar]:tailDamage[activeCar];
                end=std::min(1.f,end+impact*.04f);
                if(direction>0)damageLamps(activeCar,(p.x-carX)*std::cos(carYaw)+(p.z-carZ)*std::sin(carYaw),impact);
                carVelocity*=.45f;
                distance=carVelocity*dt;len=std::abs(distance);
                // Begin falling before the ordinary obstacle rays are evaluated.
                physics.GetBodyInterface().SetPosition(poleBodies[i],RVec3(p.x,-10,p.z),EActivation::DontActivate);
                trafficFine(2,500);
            }else fraction=std::min(fraction,contact);
        }
        if(len>.00001f){
            for(float offset : {-.90f,-.60f,-.30f,0.f,.30f,.60f,.90f}){
                float rx=carX+std::cos(carYaw)*offset,rz=carZ+std::sin(carYaw)*offset;
                float hit=ray(rx,.65f,rz,forwardX*direction*(len+2.42f),0,forwardZ*direction*(len+2.42f));
                // Sample the actual vehicle body at hood and cabin heights.
                // The rotating physical barrier is queried like any other collider.
                if(hasYardGate && std::abs(carX+61.f)<8.f && std::abs(carZ-54.f)<8.f){
                    for(float height : {.85f,1.05f,1.20f,1.35f,1.48f})
                        hit=std::min(hit,ray(rx,height,rz,forwardX*direction*(len+2.42f),0,forwardZ*direction*(len+2.42f)));
                }
                if(hit<1){float f=std::clamp((hit*(len+2.42f)-2.42f-.025f)/len,0.f,1.f);fraction=std::min(fraction,f);if(offset<=0)hitLeft=std::min(hitLeft,f);if(offset>=0)hitRight=std::min(hitRight,f);}
            }
        }
        if(len>.00001f && !interior)eachPerson([&](float px,float pz,int id){
            float contact=district::vehiclePersonTravel(carX,carZ,carYaw,
                forwardX*distance,forwardZ*distance,px,pz);
            if(contact<personFraction && contact<=fraction){personFraction=contact;personContact=id;}
        });
        if(len>.00001f && !interior)eachVehicle([&](int id,float vx,float vz,float a){
            if(id==activeCar)return;
            float contact=district::vehicleVehicleTravel(carX,carZ,carYaw,
                forwardX*distance,forwardZ*distance,vx,vz,a);
            if(contact<vehicleFraction){vehicleFraction=contact;vehicleContact=id;}
        });
        // A knocked-down pedestrian must not hold the vehicle in place.
        // Solid scenery and other cars still limit travel.
        bool canKnockDown=std::abs(carVelocity)>=district::PedestrianImpact::knockdownSpeed;
        if(!canKnockDown)fraction=std::min(fraction,personFraction);
        if(len>.00001f)
            fraction=std::min(fraction,trafficSweep(carX,carZ,forwardX*distance,forwardZ*distance,carYaw,1.05f,2.35f));
        // A ray may touch the body slightly before the footprint. Allow only
        // a small spatial tolerance, never a distant car behind an obstacle.
        float contactTolerance=std::min(.15f,.10f/std::max(len,.001f));
        bool hitPerson=personContact>=0 && personFraction<=fraction+contactTolerance
            && personFraction<=vehicleFraction+contactTolerance;
        bool hitVehicle=vehicleContact>=0 && vehicleFraction<=fraction+contactTolerance
            && vehicleFraction<personFraction;
        Responder contact=Responder::None;
        if(hitPerson)contact=district::contactedOfficer(personContact);
        else if(hitVehicle){
            bool streetStaffed=!streetPatrolDetached && !(inCar&&activeCar==6) && grabbed!=6 && grabbed!=22
                && !patrolTransfer[0].active && (!officerVisible() || std::hypot(officerX-policeX,officerZ-policeZ)<3.8f);
            bool cityStaffed=!cityPatrolDetached && !(inCar&&activeCar==27) && grabbed!=27 && grabbed!=42
                && !patrolTransfer[1].active && (!city.officerVisible ||
                    std::hypot(city.officer.x-city.policePos.x,city.officer.z-city.policePos.z)<3.8f);
            contact=district::patrolCarResponder(vehicleContact,streetStaffed,cityStaffed);
        }
        float oldX=carX,oldZ=carZ;
        float move= district::worldMove(carX,carZ,forwardX*distance*fraction,forwardZ*distance*fraction,2.7f);
        carX+=forwardX*distance*fraction*move;carZ+=forwardZ*distance*fraction*move;
        if(fraction<.6f||hitPerson||hitVehicle){
            impact=std::abs(carVelocity);
            if(contact!=Responder::None && impact>.5f && impactCooldown<=0)reportViolation(impact>5.f?2:1,contact);
            else if(impact>2.f && impactCooldown<=0)trafficFine(2,500);
            if(hitPerson && impact>=1.39f){
                hitPedestrian(personContact,impact);
            }
            if(impactCooldown<=0)damage[activeCar]=std::min(1.f,damage[activeCar]+std::max(0.f,impact-2.f)*.018f);
            float &end=distance>=0?noseDamage[activeCar]:tailDamage[activeCar];
            if(impactCooldown<=0){end=std::min(1.f,end+std::max(0.f,impact-1.8f)*.035f);if(direction>0){if(hitLeft<.6f&&hitLeft<=fraction+.15f)damageLamps(activeCar,-.7f,impact);if(hitRight<.6f&&hitRight<=fraction+.15f)damageLamps(activeCar,.7f,impact);}}
            {
                auto p=city.policePos;float dx=p.x-carX,dz=p.z-carZ;
                if(impactCooldown<=0 && std::hypot(dx,dz)<5.4f &&
                    (dx*forwardX+dz*forwardZ)*direction>=0 && std::abs(dx*forwardZ-dz*forwardX)<2.1f){
                    float &end=(dx*std::sin(city.policeYaw)-dz*std::cos(city.policeYaw)<0)?noseDamage[27]:tailDamage[27];
                    end=std::min(1.f,end+std::max(0.f,impact-1.8f)*.032f);
                    damage[27]=std::min(1.f,damage[27]+std::max(0.f,impact-2.f)*.035f);
                }
            }
            for(int i=6;i<9;i++){
                if(i==activeCar||impactCooldown>0)continue;
                float ox=i==6?policeX:yardCars[i-7].x,oz=i==6?policeZ:yardCars[i-7].z,oa=i==6?policeYaw:yardCars[i-7].yaw;
                float dx=ox-carX,dz=oz-carZ;
                if(std::hypot(dx,dz)>5.4f||(dx*forwardX+dz*forwardZ)*direction<0||std::abs(dx*forwardZ-dz*forwardX)>2.1f)continue;
                float &otherEnd=(dx*std::sin(oa)-dz*std::cos(oa)<0)?noseDamage[i]:tailDamage[i];
                otherEnd=std::min(1.f,otherEnd+std::max(0.f,impact-1.8f)*.032f);
                damage[i]=std::min(1.f,damage[i]+std::max(0.f,impact-2.f)*.035f);
                break;
            }
            for(int i=0;i<6;i++){
                if(i==activeCar)continue;
                float dx=cars[i].x-carX,dz=cars[i].z-carZ;
                if(std::hypot(dx,dz)>5.4f || (dx*forwardX+dz*forwardZ)*direction<0 || std::abs(dx*forwardZ-dz*forwardX)>2.1f)continue;
                float local=dx*std::sin(cars[i].yaw)-dz*std::cos(cars[i].yaw);
                float &otherEnd=local<0?noseDamage[i]:tailDamage[i];
                if(impactCooldown<=0)otherEnd=std::min(1.f,otherEnd+std::max(0.f,impact-1.8f)*.032f);
                if(impactCooldown<=0)damage[i]=std::min(1.f,damage[i]+std::max(0.f,impact-2.f)*.035f);
                float push=std::min(.65f,impact*.035f);
                float transfer=std::max(0.f,impact)*(.45f+.04f*(activeCar-i));
                pushVX[i]=forwardX*direction*transfer;pushVZ[i]=forwardZ*direction*transfer;
                float px=forwardX*direction*push,pz=forwardZ*direction*push;
                if(ray(cars[i].x,.65f,cars[i].z,px*4,0,pz*4)>.95f){
                    cars[i].x=std::clamp(cars[i].x+px,-67.f,67.f);cars[i].z=std::clamp(cars[i].z+pz,-67.f,67.f);
                    if(cars[i].exists)physics.GetBodyInterface().SetPositionAndRotation(cars[i].body,RVec3(cars[i].x,.68f,cars[i].z),Quat::sRotation(Vec3::sAxisY(),-cars[i].yaw),EActivation::DontActivate);
                }
                if(impact>2.f)trafficFine(2,500);
                break;
            }
            if(impact>2.f && impactCooldown<=0)impactCooldown=.45f;
            if(!hitPerson || !canKnockDown || fraction<.999f || hitVehicle)carVelocity*=.12f;
        }
        float damping=1.f-std::exp(-8.f*dt);
        float acceleration=(carVelocity-previousVelocity)/std::max(dt,.001f);
        bodyPitch+=(std::clamp(acceleration*.32f,-4.f,2.f)-bodyPitch)*damping;
        bodyRoll+=(std::clamp(yawRate*carVelocity*.43f,-4.5f,4.5f)-bodyRoll)*damping;
        // Accelerated fuel consumption applies to every player-driven vehicle.
        if(engineRunning)preciseFuel=std::max(0.0,preciseFuel-
            district::fuelBurn(distance*fraction,std::max(0.f,throttle),velocityRatio,dt));
        if(preciseFuel<=0 || noseDamage[activeCar]>=.85f)engineRunning=false;
        if(activeCar==27){city.policePos={carX,carZ};city.policeYaw=carYaw;cityPoliceFuel=preciseFuel;}
        else if(activeCar>=24){auto &c=city.cars[activeCar-24];c.pos={carX,carZ};c.yaw=carYaw;c.fuel=preciseFuel;}
        else if(activeCar>=15&&activeCar<18){trafficPose[activeCar-15]={carX,carZ,carYaw};trafficCars[activeCar-15].fuel=preciseFuel;}
        parkedEngine[activeCar]=engineRunning;
        if(preciseFuel<=0)vehicleLight[activeCar]=0;
        fuel=static_cast<float>(preciseFuel);
        if(carVelocity>0 && district::crossedRedStop(oldX,oldZ,carX,carZ,carYaw,worldTime)){
            const bool service=(activeCar>=6&&activeCar<9)||activeCar==27;
            if(service&&(playerBeacon||uniformAccess)){
                // Authorized service driving: no red-light stop or fine.
            }else if(service){
                // An occasional courtesy stop, without a penalty.
                if(std::fmod(worldTime,4.f)<2.f)trafficFine(3,1);
            }else if(uniformAccess){
                // The officer checks the service ID before deciding.
                trafficFine(4,1);
            }else trafficFine(1,1000);
        }
        // Routine speeding does not by itself trigger custody.
        if(std::abs(carX)<5 && std::abs(carVelocity)>2 && std::abs(carZ+14)>6){
            bool wrong=(carX>0 && forwardZ*direction>0)||(carX<0 && forwardZ*direction<0);
            (void)wrong;
        }
        x=carX;z=carZ;heading=carYaw;speed=std::abs(carVelocity);
    }
    void step(float dt,float side,float forward,float lookX,float lookY,bool sprint,bool third,bool enter,int flags,float* out){
        walkSearchBudget=2;
        taxiRetry=std::max(0.f,taxiRetry-std::clamp(dt,0.f,.05f));
        ensureTaxi();
        uniformAccess=(flags&16777216)!=0;
        bool staffOpen=(flags&33554432)!=0, lockerOpen=(flags&67108864)!=0;
        teleportStaffOpen=staffOpen;teleportLockerOpen=lockerOpen;
        dt=std::clamp(dt,0.f,.05f);
        int riding=-1;float rideX=0,rideZ=0,rideYaw=0;
        if(!inCar && !interior && jumpV<=0){
            int id=-1;float top=supportHeight(&id);
            if(id>=0 && std::abs(jumpY-top)<.075f){
                riding=id;
                eachVehicle([&](int v,float cx,float cz,float a){if(v==id){
                    rideX=cx;rideZ=cz;rideYaw=a;
                }});
            }
        }
        float patrolBeforeX[2]={policeX,city.policePos.x},patrolBeforeZ[2]={policeZ,city.policePos.z};
        worldTime+=dt;
        updatePedestrianInjuries(dt);
        idleParked(dt);
        if(!inCar || policeState==0 || policeState>=3)lockForceTime=0;
        updatePoles(dt);
        updatePushedCars(dt);impactCooldown=std::max(0.f,impactCooldown-dt);
        validatePlayerDialogue();
        bool crouch=(flags&1)!=0, jump=(flags&2)!=0, handbrake=(flags&4)!=0;
        if(flags&64)custody(true);
        if(flags&128)custody(false);
        if((flags&4096) && policeState==3){pendingFine=stopReason=0;wanted=std::max(wanted,4);policeState=2;stopTimer=0;violationCooldown=7;}
        if((flags&8192) && policeState==3 && wanted==0 && !pendingFine)clearCase();
        if((flags&16384) && policeState==3 && wanted==0 && pendingFine>0 && money>=pendingFine){money-=pendingFine;clearCase();}
        if(flags&8388608){
            bool seen=interior==5?(z>0&&std::hypot(x-190,z-4.35f)<8.f):policeWitness(x,z);
            if(seen && (interior==5 || assignPlayerResponder(x,z))){wanted=std::max(wanted,3);if(policeState==0)policeState=1;}
        }
        if(flags&32768)repairCar();
        if(flags&256)repaint((flags>>9)&7);
        if(policeState==3){side=forward=0;jump=enter=false;carVelocity=0;}
        float gx=inCar?carX:x,gz=inCar?carZ:z;
        bool nearWorkshop=!interior&&std::hypot(gx-30,gz-42)<11.f;
        workshopHold=std::max(0.f,workshopHold-dt);
        if(nearWorkshop&&inCar&&(flags&268435456)){workshopRequested=true;workshopHold=20.f;}
        // Keep the gate raised while anyone is crossing the opening.
        bool crossing=gateLift>.1f && !interior && std::abs(gx-30.f)<3.8f && std::abs(gz-42.f)<(inCar?3.4f:1.2f);
        if(!nearWorkshop || (workshopHold<=0 && !crossing))workshopRequested=false;
        float targetGate=(workshopRequested && nearWorkshop)||crossing?3.3f:0.f;
        float nextGate=gateLift+std::clamp(targetGate-gateLift,-dt*2.8f,dt*2.8f);
        if(hasGate && nextGate!=gateLift)
            physics.GetBodyInterface().SetPositionAndRotation(gateBody,RVec3(30,1.52f+nextGate,42),Quat::sIdentity(),EActivation::DontActivate);
        gateLift=nextGate;
        bool authorized=!(inCar&&activeCar==6)&&policeState==1&&std::hypot(policeX+61,policeZ-54)<4.0f;
        authorized=authorized||(guardChasing&&std::hypot(guardX+61,guardZ-54)<3.f);
        authorized=authorized||(officerVisible()&&std::hypot(officerX+61,officerZ-54)<1.6f);
        authorized=authorized||(insidePoliceYard()&&!yardReported&&yardGrace>0&&std::hypot((inCar?carX:x)+61,(inCar?carZ:z)-54)<3.5f);
        authorized=authorized||(uniformAccess&&!interior&&std::hypot((inCar?carX:x)+61,(inCar?carZ:z)-54)<3.5f);
        authorized=authorized||(inCar&&((activeCar>=6&&activeCar<9)||activeCar==27)&&std::hypot(carX+61,carZ-54)<5.f);
        authorized=authorized||(yardGateLift>0.1f&&inCar&&std::abs(carX+61)<3.2f&&std::abs(carZ-54)<3.1f);
        yardGateLift+=std::clamp((authorized?2.8f:0.f)-yardGateLift,-dt*2.f,dt*2.f);
        if(hasYardGate){float a=std::clamp(yardGateLift/2.8f,0.f,1.f)*1.48352986f;physics.GetBodyInterface().SetPositionAndRotation(yardGateBody,RVec3(-63.35f+2.35f*std::cos(a),1.05f+2.35f*std::sin(a),54),Quat::sRotation(Vec3(0,0,1),a),EActivation::DontActivate);}
        if(enter && interior==0)toggleVehicle();
        if((flags&16) && policeState!=3)interact();
        if((flags&32) && (interior==3||interior==4) && money>=150 && health<100){money-=150;health=std::min(100.f,health+25);}
        impact=0;
        if(interior==6&&prompt()==23){int order=(flags>>17)&7;if(order>=1&&order<=6){int pump=(order-1)/3;double liters=5.0*(1+(order-1)%3);if(money>=liters*70){money-=liters*70;prepaidFuel[pump]+=liters;}}}
        if((flags&8) && atPump() && std::abs(carVelocity)<.5f){
            int pump=carX<47?0:1;
            double liters=std::max(0.0,std::min({45.0-preciseFuel,double(dt)*5,prepaidFuel[pump]}));
            preciseFuel+=liters;prepaidFuel[pump]-=liters;
        }
        if(jump && !lastJump && !inCar && jumpY<=supportHeight()+.02f && !crouch)jumpV=6.2f;
        lastJump=jump;
        if(!inCar){jumpV-=12.f*dt;}
        if(inCar){
            if(playerSeat!=0){
                carVelocity=steering=0;x=carX;z=carZ;heading=carYaw;speed=0;
                if(engineRunning){preciseFuel=std::max(0.0,preciseFuel-(18.0/3600.0)*dt);if(preciseFuel<=0)engineRunning=false;}
                carLook=std::clamp(carLook+lookX*.0035f,-1.7f,1.7f);
                yaw=carYaw+carLook;
            }else{
            if(((activeCar>=6&&activeCar<9)||activeCar==27)&&(flags&2097152)){
                playerBeacon=!playerBeacon;vehicleBeacon[activeCar]=playerBeacon;
            }
            if(flags&536870912){doorLocked[activeCar]=!doorLocked[activeCar];lockForceTime=0;}
            if(flags&1048576){if(engineRunning){engineRunning=false;starterTime=0;parkedEngine[activeCar]=false;}else if(starterTime<=0)starterTime=1.65f;}
            if(starterTime>0){starterTime=std::max(0.f,starterTime-dt);if(starterTime==0&&preciseFuel>0&&noseDamage[activeCar]<.85f)engineRunning=true;}
            if(playerTaxi() && (taxi.job==district::TaxiJob::Boarding || taxi.job==district::TaxiJob::Drop)
               && std::abs(carVelocity)<.55f){carVelocity=0;drive(dt,0,0,true);}
            else drive(dt,side,forward,handbrake);
            carLook=std::clamp(carLook+lookX*.0035f,-1.7f,1.7f);
            if(std::abs(lookX)<.1f)carLook*=std::exp(-dt*.75f);
            yaw=carYaw+carLook;
            }
        }else{
            yaw=std::remainder(yaw+lookX*.0035f,6.2831853f);
            auto motion=district::stick(yaw,side,forward,crouch?1.35f:sprint?5.4f:2.9f);
            float response=1.f-std::exp(-dt*(motion.x==0 && motion.z==0?17.f:10.f));
            footVX+=(motion.x-footVX)*response;
            footVZ+=(motion.z-footVZ)*response;
            float vx=footVX,vz=footVZ;
            float oldX=x,oldZ=z;
            float dx=vx*dt,dz=vz*dt;
            float minX=interior==5?180.35f:90+interior*20-4.7f,maxX=90+interior*20+4.7f;
            float mx=dx*travel(dx,0);
            x=interior?std::clamp(x+mx,minX,maxX):x+mx*district::worldMove(x,z,mx,0,.4f);
            followVehicle(oldX,oldZ);
            float afterX=x,afterZ=z;
            float mz=dz*travel(0,dz);
            z=interior?std::clamp(z+mz,-4.7f,4.7f):z+mz*district::worldMove(x,z,0,mz,.4f);
            if(interior==5 && (cellTime>0 || std::abs(x-190)>1.0f)){
                if(oldZ<0 && z>-.28f)z=-.28f;
                if(oldZ>0 && z<.28f)z=.28f;
            }
            if(interior==5){
                if(!staffOpen && oldX>185 && oldZ<=3.45f && z>3.45f)z=3.45f;
                if(!staffOpen && oldX>185 && oldZ>=4.05f && z<4.05f)z=4.05f;
                if(!lockerOpen && std::abs(z-2.1f)<1.05f && ((oldX>=185.32f && x<185.32f)||(oldX<=184.68f && x>184.68f)))x=oldX;
            }
            followVehicle(afterX,afterZ);
            float surface=supportHeight();
            jumpY=std::max(surface,jumpY+jumpV*dt);if(jumpY<=surface)jumpV=0;
            speed=dt>0?std::hypot(x-oldX,z-oldZ)/dt:0;
            if(speed>.05f){heading+=std::remainder(std::atan2(vx,-vz)-heading,6.2831853f)*(1.f-std::exp(-14.f*dt));walk+=dt*speed*3.1f;}
            if(!third)heading=yaw;
        }
        pitch=std::clamp(pitch-lookY*.0035f,-.95f,.75f);
        const float sy=std::sin(yaw),cy=std::cos(yaw);
        auto redAhead=[&](float px,float pz,float a){
            auto stop=district::stopApproach(px,pz,a);
            return std::isfinite(stop.distance) && stop.distance<22.f && district::signalPhase(worldTime,stop.cross)==0;
        };
        bool streetEmergency=playerResponder==Responder::Street || npcCases[0].subject>=0;
        bool cityEmergency=cityPlayerCase || npcCases[1].subject>=0;
        bool streetDriver=!streetPatrolDetached && !officerVisible() && !patrolTransfer[0].active
            && grabbed!=6 && grabbed!=22 && !(inCar&&activeCar==6);
        bool cityDriver=!cityPatrolDetached && !city.officerVisible && !patrolTransfer[1].active
            && grabbed!=27 && grabbed!=42 && !(inCar&&activeCar==27);
        if(streetDriver)streetBeacon.update(dt,streetEmergency,redAhead(policeX,policeZ,policeYaw));
        else streetBeacon={};
        if(cityDriver)cityBeacon.update(dt,cityEmergency,redAhead(city.policePos.x,city.policePos.z,city.policeYaw));
        else cityBeacon={};
        if(!(inCar&&activeCar==6))vehicleBeacon[6]=streetBeacon.on();
        auto injuredCityPosition=city.officer;float injuredCityYaw=city.officerYaw;
        updateExitActors(dt);
        updatePatrolTransfers(dt);
        guardStep(dt);
        std::array<district::CityPoint,6> npcBefore{};
        for(int i=0;i<6;i++)npcBefore[i]=npcCarPos(i);
        // Grabbing one officer must not freeze the other patrols or traffic.
        policeStep(dt);
        updateIdlePatrols(dt);
        // The ambient patrol AI must never take ownership during a response or door transfer.
        if(cityPlayerCase || cityReturning || patrolTransfer[1].active || npcCases[1].subject>=0)
            city.playerControl=true;
        bool cityWasControlled=city.playerControl;
        // Rejoin the road with the same checked, steering-limited manoeuvre
        // used during a response. Avoid turning in place or snapping to a lane.
        if(!city.playerControl && !city.patrolTrunkOpen && grabbed!=27 && city.policeMode==district::CityLife::ReturnPatrol){
            float s=city.road.nearest(city.policePos);
            auto entry=city.road.at(s);
            float a=district::cityYaw(city.road.tangent(s));
            if(district::cityLength(entry-city.policePos)<.5f &&
               std::abs(std::remainder(a-city.policeYaw,6.2831853f))<.35f){
                city.policeS=s;city.policeMode=district::CityLife::Patrol;
                city.policeAvoidance={};patrolSteering[1].reset();
            }else{
                auto next=city.road.at(s+6.f+std::min(12,patrolSteering[1].attempts*2));
                driveCityTo(next.x,next.z,dt);city.playerControl=true;
            }
        }
        if(grabbed==27||(inCar&&activeCar==27))city.playerControl=true;
        city.step(dt,[&](district::CityPoint q,int id,bool car,float a,float future=0.f){
            if(city.overlap(q,car,a,id,future))return false;
            if(car){
                if(!policeClear(q.x,q.z,a,id>=0&&id<3?24+id:6,false,future))return false;
                auto primary=primaryAt(future);
                // Check pedestrian bodies as well as other vehicles. A person
                // already beside their own car may move away from its footprint.
                float ox=q.x,oz=q.z,oa=a;
                if(id>=0&&id<3){ox=city.cars[id].pos.x;oz=city.cars[id].pos.z;oa=city.cars[id].yaw;}
                else if(id==-1){ox=city.policePos.x;oz=city.policePos.z;oa=city.policeYaw;}
                bool hitPerson=false;
                eachPerson([&](float px,float pz,int){
                    if(district::vehiclePersonTravel(ox,oz,oa,q.x-ox,q.z-oz,px,pz)<1.f)hitPerson=true;
                });
                if(hitPerson)return false;
                float dx=q.x-primary.x,dz=q.z-primary.z;
                if(std::hypot(dx,dz)<4.9f && !(inCar&&activeCar==6))return false;
                return true;
            }
            return walkClear(q.x,q.z,false);
        },[&](district::CityPoint q,float a){
            auto stop=district::stopApproach(q.x,q.z,a);
            return (district::signalPhase(worldTime,stop.cross)==0 || junctionBlocked(q.x,q.z,a))?stop.distance:std::numeric_limits<float>::infinity();
        },[&](district::CityPoint q){
            return std::hypot(q.x-policeX,q.z-policeZ)<32.f ||
                std::hypot(q.x-city.policePos.x,q.z-city.policePos.z)<32.f;
        },(flags&134217728)!=0);
        if(pedestrianInjuries[13].down()){
            city.officer=injuredCityPosition;city.officerYaw=injuredCityYaw;city.officerVisible=true;
        }
        for(int k=0;k<2;k++)patrolMotionSpeed[k]=dt>0?std::hypot(
            (k==0?policeX:city.policePos.x)-patrolBeforeX[k],
            (k==0?policeZ:city.policePos.z)-patrolBeforeZ[k])/dt:0;
        ambientTrafficStep(dt);
        districtWalkers.step(dt,[&](float xx,float zz,int id){return walkClear(xx,zz,true,false,id);},inCar?carX:x,inCar?carZ:z);
        taxiStep(dt);
        if(!cityWasControlled && city.playerControl)city.playerControl=false;
        if(inCar && playerSeat!=0){
            // A passenger follows the NPC's car without taking over its route.
            if(activeCar>=15&&activeCar<18&&!trafficDetached[activeCar-15]){
                int i=activeCar-15;auto p=trafficPose[i];
                carX=p.x;carZ=p.z;carYaw=p.yaw;carVelocity=trafficVelocity[i];
            }else if(activeCar>=24&&activeCar<27&&!city.cars[activeCar-24].taken){
                const auto &c=city.cars[activeCar-24];
                carX=c.pos.x;carZ=c.pos.z;carYaw=c.yaw;carVelocity=c.speed;
            }
            x=carX;z=carZ;heading=carYaw;speed=std::abs(carVelocity);
        }
        checkNpcViolations(npcBefore);
        npcStopsStep(dt);
        stationSocialStep(dt,(flags&268435456)!=0);
        driverSocialStep(dt);
        validatePlayerDialogue();
        if(!(inCar&&activeCar==27)){
            float turn=std::remainder(city.policeYaw-cityPoliceLastYaw,6.2831853f);
            cityPoliceLastYaw=city.policeYaw;
            if(std::abs(turn)>.006f)vehicleSignal[27]=turn>0?2:1;
            else if(std::abs(turn)<.002f)vehicleSignal[27]=0;
            if(cityDriver){
                parkedEngine[27]=city.policeSpeed>0;
                vehicleLight[27]=(flags&134217728)?1:0;
                vehicleBeacon[27]=cityBeacon.on();
            }else vehicleBeacon[27]=false;
        }
        if(riding>=0 && !inCar && !interior && jumpV<=0){
            eachVehicle([&](int id,float cx,float cz,float a){
                if(id!=riding)return;
                float lx=district::VehicleSurface::localX(x-rideX,z-rideZ,rideYaw);
                float lz=district::VehicleSurface::localZ(x-rideX,z-rideZ,rideYaw);
                float nx=cx+district::VehicleSurface::worldX(lx,lz,a);
                float nz=cz+district::VehicleSurface::worldZ(lx,lz,a);
                float dx=nx-x,dz=nz-z;
                if(std::hypot(dx,dz)<1.f){
                    // Ignore the supporting vehicle during carry, but sweep static scenery.
                    float fx=ray(x,jumpY+.85f,z,dx,0,dz);
                    if(fx>=.999f){x=nx;z=nz;heading+=std::remainder(a-rideYaw,6.2831853f);}
                }
            });
        }
        if(policeState==3)carVelocity=0;
        crouchPose += ((crouch&&!inCar?1.f:0.f)-crouchPose)*(1.f-std::exp(-11.f*dt));
        float eyeX=x,eyeY=1.68f-.63f*crouchPose+jumpY,eyeZ=z;
        float fy=std::sin(pitch),fc=std::cos(pitch);
        if(third) {
            float bx=-sy*(inCar?6.6f:4.6f),bz=cy*(inCar?6.6f:4.6f),by=(inCar?1.9f:1.3f)-std::sin(pitch)*1.8f;
            float fraction=ray(x,1.52f,z,bx,by,bz);
            float f=std::clamp(fraction-.04f,.05f,1.f);
            eyeX=x+bx*f;eyeY=1.52f+by*f+jumpY-(.48f*crouchPose);eyeZ=z+bz*f;
        }else if(inCar){
            // Driver's seat, in vehicle-local coordinates.
            auto seat=district::seatPosition(playerSeat);
            float lx=seat.side,lz=seat.back;
            eyeX=carX+std::cos(carYaw)*lx-std::sin(carYaw)*lz;
            eyeZ=carZ+std::sin(carYaw)*lx+std::cos(carYaw)*lz;
            eyeY=groundHeight(carX,carZ)+((activeCar==14||activeCar==24)?1.38f:1.46f);
        }
        float viewYaw=yaw;
        if(flags&65536){viewYaw=inCar?carYaw+3.14159265f:yaw+3.14159265f;fy=0;fc=1;
            if(inCar){float bx=std::sin(carYaw)*6.6f,bz=-std::cos(carYaw)*6.6f;float t=std::clamp(ray(x,1.52f,z,bx,1.9f,bz)-.04f,.05f,1.f);eyeX=x+bx*t;eyeZ=z+bz*t;eyeY=1.52f+1.9f*t;}
            else {eyeX=x;eyeZ=z;eyeY=1.68f-.63f*crouchPose+jumpY;}}
        out[0]=x;out[1]=z;out[2]=heading;out[3]=walk;out[4]=speed;
        out[5]=eyeX;out[6]=eyeY;out[7]=eyeZ;
        out[8]=eyeX+std::sin(viewYaw)*fc*10;out[9]=eyeY+fy*10;out[10]=eyeZ-std::cos(viewYaw)*fc*10;
        out[11]=static_cast<float>(navPolys);
        out[12]=carX;out[13]=carZ;out[14]=carYaw;out[15]=inCar?1.f:0.f;
        const int boardingCar=nearestCar();
        out[16]=std::abs(carVelocity)*3.6f;out[17]=boardingCar>=0?((boardingCar>=6&&boardingCar<9)?2.f:1.f):0.f;out[18]=static_cast<float>(preciseFuel);
        out[19]=static_cast<float>(wanted);out[20]=inCar&&activeCar==6?carX:policeX;out[21]=inCar&&activeCar==6?carZ:policeZ;out[22]=inCar&&activeCar==6?carYaw:policeYaw;
        out[23]=static_cast<float>(policeState);out[24]=jumpY;out[25]=atPump()?1.f:0.f;
        out[26]=crouch&&!inCar?1.f:0.f;out[27]=worldTime;
        out[86]=weaponConfiscated?1.f:0.f;out[87]=float(pendingFine);out[88]=float(stopReason);
        out[89]=fineDue?1.f:0.f;out[135]=communityWork?1.f:0.f;out[136]=float(trashMask);out[137]=float(prepaidFuel[0]);out[138]=float(prepaidFuel[1]);out[139]=engineRunning?1.f:0.f;out[140]=starterTime;out[225]=(inCar&&(preciseFuel<=0||noseDamage[activeCar]>=.85f))?1.f:0.f;out[141]=playerBeacon?1.f:0.f;out[142]=yardGateLift;for(int k=0;k<2;k++){bool occupied=inCar&&activeCar==7+k;out[143+k*3]=occupied?carX:yardCars[k].x;out[144+k*3]=occupied?carZ:yardCars[k].z;out[145+k*3]=occupied?carYaw:yardCars[k].yaw;}
        for(size_t i=0;i<poles.size();i++){
            int k=616+i*3;out[k]=poles[i].angle;out[k+1]=poles[i].dx;out[k+2]=poles[i].dz;
            out[673+i]=std::max(0.f,-district::poleLowPoint(poles[i],i));
        }
        for(int i=6;i<9;i++){out[155+(i-6)*3]=damage[i];out[156+(i-6)*3]=noseDamage[i];out[157+(i-6)*3]=tailDamage[i];}
        for(int i=0;i<9;i++)for(int j=0;j<2;j++)out[164+i*2+j]=lampDamage[i][j];
        out[182]=guardX;out[183]=guardZ;out[184]=guardYaw;out[185]=insidePoliceYard()&&!uniformAccess&&!(inCar&&activeCar>=6&&activeCar<9)&&!yardReported?yardGrace:0.f;for(int i=0;i<6;i++)out[186+i]=npcFall[i];
        for(int i=0;i<3;i++){out[192+i*3]=trafficPose[i].x;out[193+i*3]=trafficPose[i].z;out[194+i*3]=trafficPose[i].yaw;}
        for(int i=0;i<6;i++){
            int k=201+i*4;bool occupied=inCar&&activeCar==9+i;
            out[k]=occupied?carX:spawned[i].x;out[k+1]=occupied?carZ:spawned[i].z;
            out[k+2]=occupied?carYaw:spawned[i].yaw;out[k+3]=spawned[i].exists?float(spawnType[i]+1):0.f;
        }
        for(int i=0;i<15;i++){
            out[226+i]=doorLocked[i]?1.f:0.f;
            out[245+i]=float(equipment(i));
        }
        out[243]=float(inCar?activeCar:boardingCar);
        out[710]=float(boardingCar>=0?doorSeat(boardingCar):-1);
        out[241]=inCar&&doorLocked[activeCar]?1.f:0.f;
        out[242]=std::clamp(lockForceTime/2.f,0.f,1.f);
        out[85]=policeState==2?std::min(1.f,stopTimer/.48f):0.f;
        out[61]=evasion>0?evasion:(hiddenFromPolice>=10.f?hiddenFromPolice:0.f);out[62]=gateLift;out[63]=cellTime;
        out[64]=officerX;out[65]=officerZ;out[66]=officerYaw;
        for(int i=0;i<6;i++){out[67+i]=paint[i];out[73+i]=noseDamage[i];out[79+i]=tailDamage[i];}
        out[130]=float(nearbyVehicle(false)+1);out[131]=float(nearbyVehicle(true)+1);
        for(int i=0;i<3;i++){
            const auto &c=city.cars[i];int k=267+i*6;
            out[k]=c.pos.x;out[k+1]=c.pos.z;out[k+2]=c.yaw;out[k+3]=c.speed;
            out[k+4]=c.mode==district::CityLife::Board?std::sin(std::min(1.f,c.timer/.85f)*3.14159265f):c.mode==district::CityLife::Unboard?std::sin(std::min(1.f,c.timer/.85f)*3.14159265f):0;
            out[k+5]=float(c.mode);
        }
        for(int i=0;i<6;i++){
            const auto &p=city.people[i];int k=285+i*6;
            out[k]=p.pos.x;out[k+1]=p.pos.z;out[k+2]=p.yaw;out[k+3]=float(p.visible);
            out[k+4]=p.phase;out[k+5]=city.cars[i/2].bag?1.f:0.f;out[375+i]=float(p.seat);
        }
        for(int i=0;i<3;i++){
            int b=338+i*9,id=24+i;
            out[b]=float(equipment(id));out[b+1]=damage[id];out[b+2]=noseDamage[id];out[b+3]=tailDamage[id];
            out[b+4]=doorLocked[id]?1.f:0.f;out[b+5]=float(paint[id]);
            out[b+6]=lampDamage[id][0];out[b+7]=lampDamage[id][1];out[b+8]=float(vehicleFuel(id));
        }
        out[365]=float(equipment(27));out[366]=damage[27];out[367]=noseDamage[27];out[368]=tailDamage[27];
        out[369]=doorLocked[27]?1.f:0.f;out[370]=float(paint[27]);out[371]=lampDamage[27][0];out[372]=lampDamage[27][1];
        out[373]=float(cityPoliceFuel);out[374]=cityPlayerCase?1.f:0.f;
        out[321]=city.policePos.x;out[322]=city.policePos.z;out[323]=city.policeYaw;out[324]=city.policeSpeed;
        out[325]=city.policeDoor;out[326]=float(city.policeMode);
        out[327]=city.officer.x;out[328]=city.officer.z;out[329]=city.officerYaw;
        out[330]=city.officerVisible?1.f:0.f;out[331]=city.officerPhase;
        out[332]=city.towPos.x;out[333]=city.towPos.z;out[334]=city.towYaw;
        out[335]=float(city.towMode);out[336]=float(city.towCar);out[337]=city.towProgress;
        out[265]=float(fineAmount);out[266]=falseOfficerCase?1.f:0.f;
        out[260]=float(grabbed+1);
        out[261]=grabX;out[262]=grabY;out[263]=grabZ;
        out[264]=grabbed<0?0.f:std::max(0.f,grabY-groundHeight(grabX,grabZ)-((grabbed>=18&&grabbed<24)||grabbed>=28?.95f:.72f));
        out[244]=inCar?steering:0;
        out[59]=inCar?bodyRoll:0;out[60]=inCar?bodyPitch:0;
        out[384]=(!interior && !guardChasing && npcCases[2].subject<0 && npcFall[5]<=0 && grabbed!=23)?1.f:0.f;
        out[385]=(!interior && city.officerVisible && !cityPlayerCase && npcCases[1].subject<0 && grabbed!=27)?1.f:0.f;
        // Stop markers, individual doors, and independent occupants.
        for(int i=0;i<6;i++){
            bool held=i<3?city.cars[i].yielding&&city.cars[i].speed<.2f:
                trafficYield[i-3]&&trafficVelocity[i-3]<.2f;
            out[400+i]=held?1.f:0.f;
            out[590+i]=city.people[i].blend;
        }
        auto doorAt=[&](int car,int seat,float value){
            out[416+car*4+district::seatDoorIndex(seat)]=std::max(out[416+car*4+district::seatDoorIndex(seat)],value);
        };
        for(int i=0;i<2;i++)if(patrolTransfer[i].active)doorAt(i==0?6:27,0,patrolTransfer[i].door());
        for(int i=0;i<3;i++){
            const auto &c=city.cars[i];
            if(c.mode==district::CityLife::Board||c.mode==district::CityLife::Unboard){
                float t=std::min(c.timer,1.39f);
                doorAt(24+i,0,std::min(district::DoorTransfer::smooth(t/.32f),
                    district::DoorTransfer::smooth((1.39f-t)/.32f)));
                const auto &p=city.people[2*i+1];
                if(p.visible==4)doorAt(24+i,p.seat,1);
            }
            out[584+i]=trafficHasDriver[i]&&!(inCar&&activeCar==15+i&&playerSeat==0)?1.f:0.f;
            out[720+i]=float(equipment(15+i));
            int b=723+i*6,id=15+i;
            out[b]=damage[id];out[b+1]=noseDamage[id];out[b+2]=tailDamage[id];
            out[b+3]=lampDamage[id][0];out[b+4]=lampDamage[id][1];out[b+5]=float(paint[id]);
        }
        out[587]=hasPoliceBody&&!streetPatrolDetached&&!officerVisible()&&!(inCar&&activeCar==6)?1.f:0.f;
        out[588]=!cityPatrolDetached&&!city.officerVisible&&!(inCar&&activeCar==27)?1.f:0.f;
        for(int i=0;i<8;i++){
            const auto &e=exitActors[i];int b=528+i*7;
            if(!e.phase)continue;
            bool seated=(e.phase==1||e.phase==4||e.phase==6||e.phase==7||e.phase==8)&&!e.transfer.onFoot();
            out[b]=seated?2.f:1.f;out[b+1]=e.x;out[b+2]=e.z;out[b+3]=e.yaw;
            out[b+4]=std::fmod(e.time*7.f,8.f);out[b+5]=float(e.car);out[b+6]=float(e.seat);
            if(e.transfer.active&&e.car>=0)doorAt(e.car,e.seat,e.transfer.door());
        }
        out[382]=float(npcCases[0].stage);out[383]=(cityPlayerCase&&policeState==2)||(npcCases[1].stage>=3)?1.f:0.f;
        out[693]=stationX;out[694]=stationZ;out[695]=stationYaw;out[696]=stationPhase;
        out[697]=float(stationCheck.stage);out[698]=float(stationCheck.event);
        out[699]=stationReturning||stationSupport||stationNpc>=0||playerResponder==Responder::Station?1.f:0.f;
        out[700]=float(supportEvent);out[701]=float(supportSequence);
        out[702]=stationNpc>=0&&npcCarSpeedStopped(stationNpc)?1.f:0.f;
        out[703]=stationNpc>=0?float(stationNpc+1):0.f;
        out[704]=float(driverSequence);out[705]=float(driverEvent);out[706]=driverEventX;out[707]=driverEventZ;
        out[708]=float(driverEventId);
        out[711]=driverHorn?1.f:0.f;
        out[709]=stationFall;
        out[712]=float(playerResponder);
        // 0 unavailable, 1 on post, 2 patrolling, 3 responding, 4 returning.
        out[713]=streetPatrolDetached||(inCar&&activeCar==6)||grabbed==6||grabbed==22?0.f:
            playerResponder==Responder::Street||npcCases[0].subject>=0?3.f:
            streetReturning||(playerResponder==Responder::None&&policeState==4)?4.f:officerVisible()?1.f:2.f;
        bool streetSeated=!streetPatrolDetached && !officerVisible() && !patrolTransfer[0].active
            && grabbed!=6 && grabbed!=22 && !(inCar&&activeCar==6);
        bool streetPost=officerVisible() && playerResponder!=Responder::Street && npcCases[0].subject<0 && !streetReturning && !streetPatrolDetached
            && grabbed!=22 && !(inCar&&activeCar==6) && std::hypot(officerX-policeX,officerZ-policeZ)<3.2f;
        bool citySeated=!cityPatrolDetached && !city.officerVisible && !patrolTransfer[1].active
            && grabbed!=27 && grabbed!=42 && !(inCar&&activeCar==27);
        bool cityPost=city.officerVisible && city.policeMode==district::CityLife::Patrol && !cityReturning
            && !cityPatrolDetached && grabbed!=42 && !(inCar&&activeCar==27)
            && std::hypot(city.officer.x-city.policePos.x,city.officer.z-city.policePos.z)<3.2f;
        out[716]=district::patrolBeaconAllowed(streetSeated,false,streetPost,true)?1.f:0.f;
        out[717]=district::patrolBeaconAllowed(citySeated,false,cityPost,true)?1.f:0.f;
        out[718]=float(paint[14]);
        out[719]=damage[14];out[386]=noseDamage[14];out[387]=tailDamage[14];
        out[741]=float(evictionSequence);out[742]=float(evictionSlot);
        using TS=district::TaxiStage;using TJ=district::TaxiJob;
        out[744]=taxi.npcOrder?0.f:float(taxi.stage);out[745]=float(taxi.job);
        out[746]=float(district::taxiFare(taxi.rideMetres));out[747]=taxi.rideMetres;
        out[748]=trafficPose[taxi.slot].x;out[749]=trafficPose[taxi.slot].z;
        out[750]=taxi.managed && (taxi.stage==TS::Idle || (taxi.npcOrder && exitActors[5].phase==5))?1.f:0.f;
        out[751]=taxi.stage==TS::Waiting && !taxi.npcOrder && !inCar && boardingCar==taxiCar() && doorSeat(taxiCar())>0?1.f:0.f;
        auto jobDrop=taxi.road.at(taxi.jobDrop),jobPick=taxi.road.at(taxi.jobPickup);
        out[752]=taxi.job==TJ::Ride && playerTaxi() && std::abs(carVelocity)<.55f &&
            std::hypot(carX-jobDrop.x,carZ-jobDrop.z)<=7.f?1.f:0.f;
        out[753]=jobDrop.x;out[754]=jobDrop.z;out[755]=jobPick.x;out[756]=jobPick.z;
        out[757]=float(taxi.notice);out[758]=float(taxi.event);out[759]=taxi.shift?1.f:0.f;
        out[889]=float(taxi.jobQuote);
        out[891]=taxi.jobMetres;out[892]=playerTaxi()?1.f:0.f;out[893]=taxi.arrived?1.f:0.f;
        out[894]=taxi.managed?1.f:0.f;
        out[895]=taxi.stage==TS::Pickup && !taxi.npcOrder
            ?float(district::taxiEtaSeconds(std::max(0.f,taxi.trip.total()-taxi.progress))):0.f;
        const district::TaxiPath *route=nullptr;float from=0;
        if(taxi.job!=TJ::Off){route=&taxi.jobRoute;}
        else if(!taxi.npcOrder && taxi.stage!=TS::Idle){
            route=&taxi.trip;from=taxi.progress;
        }
        if(route){
            float d=std::max(0.f,route->total()-from);
            int n=std::clamp(int(std::ceil(d/4.f))+1,2,64);out[760]=float(n);out[890]=d;
            for(int j=0;j<n;j++){auto q=route->at(from+d*j/(n-1));out[761+2*j]=q.x;out[762+2*j]=q.z;}
        }
        districtWalkers.write(out);
        for(int i=0;i<6;i++){
            auto &c=ambientCars[i];int k=1300+6*i;
            out[k]=c.pose.x;out[k+1]=c.pose.z;out[k+2]=c.pose.yaw;
            out[k+3]=c.speed;out[k+4]=i<ambientCount&&c.placed?1.f:0.f;
            out[k+5]=ambientPolice(i)?1.f:0.f;
        }
        for(int i=0;i<22;i++){
            out[1250+i]=pedestrianInjuries[i].pose();
            out[1272+i]=pedestrianInjuries[i].limp;
            if(i<4)out[1294+i]=float(pedestrianInjuries[i].generation);
        }
        out[381]=float(playerSeat);out[28]=static_cast<float>(activeCar);out[47]=static_cast<float>(money);
        out[48]=float(interior);out[49]=float(prompt());out[50]=brakeLevel;out[51]=impact;out[52]=health;
        for(int i=0;i<6;i++)out[53+i]=damage[i];
        for(int i=0;i<carCount;i++){
            out[29+i*3]=(inCar&&i==activeCar)?carX:cars[i].x;
            out[30+i*3]=(inCar&&i==activeCar)?carZ:cars[i].z;
            out[31+i*3]=(inCar&&i==activeCar)?carYaw:cars[i].yaw;
        }
    }
};
// Collected only when the player enables world diagnostics.
extern "C" JNIEXPORT void JNICALL Java_ru_district_game_MainActivity_nativeWorldDebug(JNIEnv* env,jclass,jlong ptr,jfloatArray output,jfloat focusX,jfloat focusZ,jfloatArray pedestrians,jboolean collisions,jfloat radius){
    if(!ptr || env->GetArrayLength(output)<district::DebugFrame::length || !pedestrians || env->GetArrayLength(pedestrians)<40)return;
    auto &g=*reinterpret_cast<Game*>(ptr);
    std::array<float,district::DebugFrame::length> data{};
    district::DebugFrame f(data.data());
    using D=district::DebugState;
    auto state=[](D s){return district::debugState(s);};
    for(int i=0;i<g.districtWalkers.active;i++){
        const auto &p=g.districtWalkers.people[i];
        auto goal=district::DistrictWalkers::goal(p);
        float route[]={p.x,p.z,goal[0],goal[1]};
        f.actor(100+i,0,p.x,p.z,p.yaw,p.speed,state(p.mode==2?D::Fallen:p.mode==1?D::Walk:D::Wait),-1,
                goal[0],goal[1],p.noProgress,p.attempts,route,2,p.stopReason);
    }
    if(g.npcReady){
        float walkers[40];env->GetFloatArrayRegion(pedestrians,0,40,walkers);
        for(int i=0;i<4;i++){
            int k=i*10;float x=g.npcPositions[2*i],z=g.npcPositions[2*i+1];
            float route[]={x,z,walkers[k+8],walkers[k+9]};
            f.actor(500+i,0,x,z,walkers[k],walkers[k+1],int(walkers[k+2]),-1,
                    walkers[k+3],walkers[k+4],walkers[k+5],int(walkers[k+6]),route,2,int(walkers[k+7]));
        }
    }
    for(int i=0;i<6;i++){
        const auto &p=g.city.people[i];const auto &c=g.city.cars[i/2];
        if(p.visible==0)continue;
        float x=p.pos.x,z=p.pos.z,yaw=p.yaw,gx=0,gz=0,route[4]={x,z,x,z};
        int n=0,car=-1;D mode=D::Wait;float stalled=0;int reason=0,attempts=0;
        if(p.visible>=3){
            float cx=c.pos.x,cz=c.pos.z,cyaw=c.yaw;
            if(c.taken || (g.inCar && g.activeCar==24+i/2))g.vehiclePose(24+i/2,cx,cz,cyaw);
            auto seat=district::seatPosition(p.seat);
            x=cx+std::cos(cyaw)*seat.side-std::sin(cyaw)*seat.back;
            z=cz+std::sin(cyaw)*seat.side+std::cos(cyaw)*seat.back;
            yaw=cyaw;car=24+i/2;mode=p.visible==4?D::Boarding:p.seat==0?D::Driver:D::Passenger;
        }else if(p.visible==2)mode=D::Shop;
        else{
            mode=c.footImmobile>0?D::Wait:D::Walk;stalled=c.footImmobile;
            reason=c.footImmobile>0?2:0;attempts=c.footAttempts;
            int next=c.footNext;
            if(next>=0 && next<int(c.foot.size())){
                gx=c.foot[next].x;gz=c.foot[next].z;
                route[0]=x;route[1]=z;route[2]=gx;route[3]=gz;n=2;
                gx=c.foot.back().x;gz=c.foot.back().z;
            }
        }
        f.actor(200+i,0,x,z,yaw,0,state(mode),car,gx,gz,stalled,attempts,route,n,reason);
    }
    // Include existing vehicle exit actors and taxi riders in diagnostics.
    for(int i=0;i<8;i++){
        const auto &e=g.exitActors[i];
        if(!e.phase)continue;
        bool seated=(e.phase==1||e.phase==4||e.phase==6||e.phase==7||e.phase==8)&&!e.transfer.onFoot();
        D mode=seated?(e.seat==0?D::Driver:D::Passenger):
            (e.phase==4||e.phase==6)?D::Boarding:e.phase==5?D::TaxiWait:D::Walk;
        float route[]={e.x,e.z,e.goalX,e.goalZ};
        f.actor(700+i,e.officer?1:0,e.x,e.z,e.yaw,0,state(mode),e.car,
                e.goalSet?e.goalX:0,e.goalSet?e.goalZ:0,e.stuckTime,e.goalAttempts,route,e.goalSet?2:0,e.stuckTime>0?2:0);
    }
    auto officer=[&](int id,int type,float x,float z,float yaw,D mode,int car,const Game::WalkRoute &path,float stalled){
        if(x<-900 || z<-900)return;
        float route[8]={x,z};int n=1;
        if(car==6 && mode==D::Patrol && g.patrolJoined && g.policeRouteDistance>=0){
            for(int j=1;j<4;j++){auto q=g.city.road.at(g.policeRouteDistance+j*4.f);
                route[2*n]=q.x;route[2*n+1]=q.z;n++;}
        }else if(car==27 && mode==D::Patrol && g.patrolCruise[1].phase==district::PatrolCruise::Cruise){
            for(int j=1;j<4;j++){auto q=g.city.road.at(g.city.policeS+j*4.f);
                route[2*n]=q.x;route[2*n+1]=q.z;n++;}
        }else if(car<0){
            for(size_t k=path.next;k<path.points.size() && n<4;k++){
                route[2*n]=path.points[k].first;route[2*n+1]=path.points[k].second;n++;
            }
        }
        float gx=n>1?route[2]:0,gz=n>1?route[3]:0;
        if(n>1 && car<0 && path.goalX<900 && path.goalZ<900){gx=path.goalX;gz=path.goalZ;}
        f.actor(id,type,x,z,yaw,0,state(mode),car,gx,gz,stalled,0,route,n>1?n:0);
    };
    auto patrolDebugMode=[&](int k,D idle){
        if(g.patrolTransfer[k].active)return g.patrolTransfer[k].entering?D::Boarding:D::Drop;
        if(k==0?g.streetReturning:g.cityReturning)return D::Return;
        if(g.playerResponder==(k==0?district::Responder::Street:district::Responder::City)){
            if(g.policeState==3)return D::Check;
            if(g.policeState==4)return D::Return;
            if(g.policeState>0)return D::Respond;
        }
        return idle;
    };
    D street=patrolDebugMode(0,g.officerVisible()?D::Guard:D::Patrol);
    if(g.officerVisible() || (!g.streetPatrolDetached && !(g.inCar && g.activeCar==6)))
    officer(300,1,g.officerVisible()?g.officerX:g.policeX,g.officerVisible()?g.officerZ:g.policeZ,
            g.officerVisible()?g.officerYaw:g.policeYaw,street,g.officerVisible()?-1:6,g.officerPath,0);
    D cityPolice=patrolDebugMode(1,g.city.officerVisible?D::Guard:g.city.policeMode==district::CityLife::ReturnPatrol?D::Return:
        g.city.policeMode==district::CityLife::Patrol?D::Patrol:D::Respond);
    if(g.city.officerVisible || (!g.cityPatrolDetached && !(g.inCar && g.activeCar==27)))
    officer(301,1,g.city.officerVisible?g.city.officer.x:g.city.policePos.x,
            g.city.officerVisible?g.city.officer.z:g.city.policePos.z,
            g.city.officerVisible?g.city.officerYaw:g.city.policeYaw,cityPolice,g.city.officerVisible?-1:27,g.cityOfficerPath,0);
    officer(302,2,g.stationX,g.stationZ,g.stationYaw,g.stationReturning?D::Return:D::Guard,-1,g.stationPath,0);
    officer(303,2,g.guardX,g.guardZ,g.guardYaw,g.guardChasing?D::Respond:D::Guard,-1,g.guardPath,0);
    for(int i=0;i<3;i++){
        const auto &p=g.trafficPose[i];const auto &c=g.city.cars[i];
        if(!g.trafficDetached[i]){
            bool taxi=g.taxi.managed && g.taxi.slot==i;
            float route[8]={p.x,p.z};int n=1;D mode=g.trafficVelocity[i]>.1f?D::Drive:D::Wait;
            if(!taxi){
                const auto &path=g.trafficPathFor(i);
                for(int j=1;j<4;j++){auto q=path.at(g.trafficDistance[i]+j*4.f);
                    route[2*n]=q.x;route[2*n+1]=q.z;n++;}
            }else{
                using T=district::TaxiStage;
                auto ts=g.taxi.stage;
                mode=ts==T::Pickup?D::Pickup:ts==T::Waiting?D::TaxiWait:ts==T::Ride?D::Ride:ts==T::Drop?D::Drop:mode;
                bool planned=g.taxi.rejoining || ts==T::Pickup || ts==T::Ride || (ts==T::Drop&&!g.taxi.arrived);
                if(planned){
                    float remain=std::max(0.f,g.taxi.trip.total()-g.taxi.progress);
                    for(int j=1;j<4 && remain>.1f;j++){auto q=g.taxi.trip.at(g.taxi.progress+std::min(remain,j*4.f));
                        route[2*n]=q.x;route[2*n+1]=q.z;n++;}
                }else if(ts==T::Idle){
                    for(int j=1;j<4;j++){auto q=g.taxi.road.at(g.taxi.s+j*4.f);
                        route[2*n]=q.x;route[2*n+1]=q.z;n++;}
                }
            }
            float gx=n>1?route[2]:0,gz=n>1?route[3]:0;
            if(taxi && n>1 && (g.taxi.stage!=district::TaxiStage::Idle || g.taxi.rejoining)){
                auto goal=g.taxi.trip.at(g.taxi.trip.total());gx=goal.x;gz=goal.z;
            }
            f.vehicle(400+i,taxi?3:4,p.x,p.z,p.yaw,g.trafficVelocity[i],state(mode),15+i,
                    gx,gz,taxi?g.taxi.motion.stalled:0,
                    taxi?g.taxi.recovery.failures:0,route,n>1?n:0,
                    g.inCar&&g.activeCar==15+i?2:g.trafficHasDriver[i]?1:0,g.trafficStopReason[i]);
        }
        float x=c.pos.x,z=c.pos.z,a=c.yaw;
        if(c.taken || (g.inCar&&g.activeCar==24+i))g.vehiclePose(24+i,x,z,a);
        D mode=c.mode==district::CityLife::Drive?(c.speed>.1f?D::Drive:D::Wait):
            (c.mode==district::CityLife::Merge||c.mode==district::CityLife::Park)?D::Parking:
            (c.mode==district::CityLife::StopWait||c.mode==district::CityLife::NpcHeld)?D::Wait:D::Parked;
        float route[8]={x,z};int n=0;
        float gx=0,gz=0;
        if(c.mode==district::CityLife::Drive && !c.taken){
            float target=g.city.road.wrap(g.city.slotRoad(c.dest)-8.f),left=g.city.road.ahead(c.s,target);
            auto goal=g.city.road.at(target);gx=goal.x;gz=goal.z;
            n=1;for(int j=1;j<4 && left>.1f;j++){auto q=g.city.road.at(c.s+std::min(left,j*4.f));
                route[2*n]=q.x;route[2*n+1]=q.z;n++;}
        }else if((c.mode==district::CityLife::Park || c.mode==district::CityLife::Merge) && !c.taken){
            bool leave=c.mode==district::CityLife::Merge;
            float rs=leave?c.join:g.city.road.wrap(g.city.slotRoad(c.dest)-8.f);
            int slot=leave?c.slot:c.dest;
            auto goal=g.city.spur(slot,rs,c.retreat?0.f:1.f,leave,leave?c.bend:2.f);
            gx=goal.x;gz=goal.z;n=1;
            for(int j=1;j<4;j++){
                float t=std::clamp(c.progress+(c.retreat?-1.f:1.f)*j*.12f,0.f,1.f);
                auto q=g.city.spur(slot,rs,t,leave,leave?c.bend:2.f);
                route[2*n]=q.x;route[2*n+1]=q.z;n++;
            }
        }
        bool manoeuvre=c.mode==district::CityLife::Park || c.mode==district::CityLife::Merge;
        bool playerDriver=g.inCar && g.activeCar==24+i && g.playerSeat==0;
        f.vehicle(410+i,4,x,z,a,playerDriver?std::abs(g.carVelocity):c.speed,
                  state(playerDriver?D::Drive:mode),24+i,n>1?gx:0,n>1?gz:0,
                  manoeuvre?c.blocked:c.driveStalled,c.driveAttempts,route,n>1?n:0,
                  g.inCar&&g.activeCar==24+i?2:g.city.people[2*i].visible>=3?1:0,
                  c.mode==district::CityLife::Drive?c.driveStopReason:manoeuvre && c.blocked>0?2:0);
    }
    // Passenger activity takes precedence over a stationary vehicle label.
    auto taxiOccupantState=[&](int car,D fallback){
        for(int slot=4;slot<=5;slot++){
            const auto &e=g.exitActors[slot];
            if(e.car!=car)continue;
            if(e.phase==6)return D::Boarding;
            if(e.phase==7)return D::Ride;
            if(e.phase==8)return D::Drop;
        }
        return fallback;
    };
    for(int i=0;i<3;i++)if(g.trafficDetached[i]){
        float x,z,a;g.vehiclePose(15+i,x,z,a);
        bool player=g.inCar&&g.activeCar==15+i;
        f.vehicle(400+i,g.taxi.managed&&g.taxi.slot==i?3:4,x,z,a,player?std::abs(g.carVelocity):0,
                  state(taxiOccupantState(15+i,player?D::Drive:D::Parked)),15+i,0,0,0,0,nullptr,0,player?2:0);
    }
    for(int i=0;i<28;i++)if(g.vehicleExists(i) && !(i>=15&&i<18) && !(i>=24&&i<27)){
        float x,z,a;g.vehiclePose(i,x,z,a);
        bool player=g.inCar && g.activeCar==i;
        bool police=i==6 || i==7 || i==8 || i==27;
        float speed=player?std::abs(g.carVelocity):i==6?g.patrolMotionSpeed[0]:i==27?g.patrolMotionSpeed[1]:0;
        bool driver=(i==6&&!g.streetPatrolDetached&&!g.officerVisible())||
                    (i==27&&!g.cityPatrolDetached&&!g.city.officerVisible);
        D motion=player||driver?(speed>.1f?D::Drive:D::Wait):D::Parked;
        int reason=(i==6||i==27)&&driver&&speed<=.1f?g.patrolCruise[i==6?0:1].reason:0;
        float stalled=(i==6||i==27)&&driver?g.patrolCruise[i==6?0:1].stalled:0.f;
        int attempts=(i==6||i==27)&&driver?g.patrolCruise[i==6?0:1].attempts:0;
        f.vehicle(600+i,police?5:4,x,z,a,speed,state(taxiOccupantState(i,motion)),
                  i,0,0,stalled,attempts,nullptr,0,player?2:driver?1:0,reason);
    }
    if(collisions){
    radius=std::clamp(radius,1.f,80.f);
    for(int i=0;i<28;i++)if(g.vehicleExists(i)){
        float x,z,a;g.vehiclePose(i,x,z,a);
        if(std::hypot(x-focusX,z-focusZ)<radius+3)f.box(x,z,1.025f,2.275f,a,1,g.groundHeight(x,z)+.68f,.68f);
    }
    for(int i=0;i<g.districtWalkers.active;i++){
        const auto &p=g.districtWalkers.people[i];
        if(!p.injury.down() && std::hypot(p.x-focusX,p.z-focusZ)<radius+1)f.box(p.x,p.z,.32f,.32f,0,2,g.groundHeight(p.x,p.z)+.95f,.92f);
    }
    auto personBox=[&](float x,float z){
        if(x>-900 && std::hypot(x-focusX,z-focusZ)<radius+1)
            f.box(x,z,.32f,.32f,0,2,g.groundHeight(x,z)+.95f,.92f);
    };
    if(g.npcReady)for(int i=0;i<4;i++)personBox(g.npcPositions[2*i],g.npcPositions[2*i+1]);
    for(const auto &p:g.city.people)if(p.visible==1)personBox(p.pos.x,p.pos.z);
    if(g.officerVisible())personBox(g.officerX,g.officerZ);
    if(g.city.officerVisible)personBox(g.city.officer.x,g.city.officer.z);
    personBox(g.stationX,g.stationZ);personBox(g.guardX,g.guardZ);
    for(size_t i=0;i<g.poles.size();i++){
        const auto &p=g.poles[i];
        district::PoleBounds b;
        float half=p.height*.5f;
        float floor=g.groundHeight(p.x+p.dx*half,p.z+p.dz*half);
        if(district::poleCollisionBounds(p,int(i),floor,b) && std::hypot(b.x-focusX,b.z-focusZ)<radius+1)
            f.box(b.x,b.z,b.hx,b.hz,b.yaw,3,b.y,b.hy);
    }
    for(const auto &b:g.debugStatic)
        if(std::hypot(b[0]-focusX,b[2]-focusZ)<radius+std::hypot(b[3],b[5]))
            f.box(b[0],b[2],b[3],b[5],0,(b[3]<.6f && b[5]<.6f)?3:0,b[1],b[4]);
    }
    env->SetFloatArrayRegion(output,0,data.size(),data.data());
}
extern "C" JNIEXPORT void JNICALL Java_ru_district_game_MainActivity_nativePedestrians(JNIEnv* env,jclass,jlong ptr,jfloatArray xs,jfloatArray zs){
    if(!ptr || env->GetArrayLength(xs)<4 || env->GetArrayLength(zs)<4)return;
    auto &g=*reinterpret_cast<Game*>(ptr);float x[4],z[4];env->GetFloatArrayRegion(xs,0,4,x);env->GetFloatArrayRegion(zs,0,4,z);
    for(int i=0;i<4;i++){g.npcPositions[i*2]=x[i];g.npcPositions[i*2+1]=z[i];}g.npcReady=true;
}
static bool initialized=false;
extern "C" JNIEXPORT jlong JNICALL Java_ru_district_game_MainActivity_nativeCreate(JNIEnv* env,jclass,jfloatArray data){
    if(!initialized){RegisterDefaultAllocator();Factory::sInstance=new Factory();RegisterTypes();initialized=true;}
    std::vector<float> boxes(env->GetArrayLength(data));
    env->GetFloatArrayRegion(data,0,boxes.size(),boxes.data());
    return reinterpret_cast<jlong>(new Game(boxes));
}
extern "C" JNIEXPORT void JNICALL Java_ru_district_game_MainActivity_nativeStep(JNIEnv* env,jclass,jlong ptr,jfloat dt,jfloat side,jfloat forward,jfloat dx,jfloat dy,jboolean sprint,jboolean third,jboolean enter,jint flags,jfloatArray output){
    if(!ptr)return;float result[1344]{};
    reinterpret_cast<Game*>(ptr)->step(dt,side,forward,dx,dy,sprint,third,enter,flags,result);
    env->SetFloatArrayRegion(output,0,std::min<jsize>(1344,env->GetArrayLength(output)),result);
}
extern "C" JNIEXPORT void JNICALL Java_ru_district_game_MainActivity_nativeDestroy(JNIEnv*,jclass,jlong ptr){
    delete reinterpret_cast<Game*>(ptr);
}



extern "C" JNIEXPORT jfloatArray JNICALL Java_ru_district_game_MainActivity_nativeSnapshot(JNIEnv* env,jclass,jlong ptr){
    if(!ptr)return nullptr;
    Game &g=*reinterpret_cast<Game*>(ptr);
    float v[district::save::count]={float(district::save::version),g.worldTime,float(g.money),g.health,g.returnX,g.returnZ};
    for(int i=0;i<6;i++){
        int b=6+i*5;float x,z,a;g.vehiclePose(i,x,z,a);
        v[b]=x;v[b+1]=z;v[b+2]=a;v[b+3]=float(g.inCar&&g.activeCar==i?g.preciseFuel:g.cars[i].fuel);v[b+4]=g.damage[i];
    }
    for(int i=0;i<6;i++){v[40+i]=g.paint[i];v[46+i]=g.noseDamage[i];v[52+i]=g.tailDamage[i];}
    v[58]=g.interior==5?1.f:0.f;v[59]=g.fineDue?1.f:0.f;v[60]=g.weaponConfiscated?1.f:0.f;v[61]=g.cellTime;v[62]=g.x;v[63]=g.z;
    v[64]=g.communityWork?1.f:0.f;v[65]=float(g.trashMask);
    v[66]=float(g.prepaidFuel[0]);v[67]=float(g.prepaidFuel[1]);
    for(int i=0;i<9;i++){
        int b=68+i*5;float x,z,a;g.vehiclePose(i,x,z,a);
        v[b]=float(g.equipment(i));v[b+1]=x;v[b+2]=z;v[b+3]=a;
        v[b+4]=float(g.inCar&&g.activeCar==i?g.preciseFuel:g.vehicleFuel(i));
    }
    v[113]=float(g.fineAmount);
    for(int i=0;i<3;i++){
        int b=114+i*10,id=24+i;const auto &c=g.city.cars[i];
        v[b]=c.taken?1.f:0.f;v[b+1]=c.pos.x;v[b+2]=c.pos.z;v[b+3]=c.yaw;
        v[b+4]=float(c.fuel);v[b+5]=float(g.equipment(id));v[b+6]=g.damage[id];
        v[b+7]=g.noseDamage[id];v[b+8]=g.tailDamage[id];v[b+9]=float(g.paint[id]);
    }
    v[144]=g.damage[27];v[145]=g.noseDamage[27];v[146]=g.tailDamage[27];
    v[147]=g.lampDamage[27][0];v[148]=g.lampDamage[27][1];v[149]=float(g.cityPoliceFuel);
    for(int i=0;i<district::save::spawnSlots;i++){
        if(!g.spawned[i].exists)continue;
        int id=9+i,b=district::save::spawn(i);float x,z,a;g.vehiclePose(id,x,z,a);
        v[district::save::spawnType+i]=float(g.spawnType[i]+1);
        v[b]=x;v[b+1]=z;v[b+2]=a;
        v[b+3]=float(g.inCar&&g.activeCar==id?g.preciseFuel:g.spawned[i].fuel);
        v[b+4]=g.damage[id];v[b+5]=g.noseDamage[id];v[b+6]=g.tailDamage[id];v[b+7]=float(g.paint[id]);
        v[district::save::spawnEquipment+i]=float(g.equipment(id));
    }
    for(int i=0;i<district::save::vehicleSlots;i++){
        int b=district::save::extra(i);
        v[b]=g.doorLocked[i]?1.f:0.f;v[b+1]=g.lampDamage[i][0];v[b+2]=g.lampDamage[i][1];
    }
    for(int i=0;i<district::save::trafficSlots;i++){
        if(!g.trafficClaimed[i])continue;
        int b=district::save::traffic(i),id=15+i;auto p=g.trafficPose[i];
        v[b]=1;v[b+1]=p.x;v[b+2]=p.z;v[b+3]=p.yaw;
        v[b+4]=float(g.vehicleFuel(id));v[b+5]=float(g.equipment(id));
        v[b+6]=g.damage[id];v[b+7]=g.noseDamage[id];v[b+8]=g.tailDamage[id];v[b+9]=float(g.paint[id]);
    }
    jfloatArray result=env->NewFloatArray(district::save::count);
    if(result)env->SetFloatArrayRegion(result,0,district::save::count,v);return result;
}
extern "C" JNIEXPORT jboolean JNICALL Java_ru_district_game_MainActivity_nativeRestore(JNIEnv* env,jclass,jlong ptr,jfloatArray input){
    if(!ptr||!input)return false;
    int size=env->GetArrayLength(input);if(size!=40&&size!=58&&size!=64&&size!=66&&size!=68&&size!=113&&size!=114&&size!=144&&size!=154&&size!=298&&size!=district::save::count)return false;
    float v[district::save::count]{};env->GetFloatArrayRegion(input,0,size,v);
    for(float a:v)if(!std::isfinite(a))return false;
    if(v[0]!=(size==40?1:size==58?2:size==64?3:size==66?4:size==68?5:size==113?6:size==114?7:size==144?8:size==154?9:size==298?10:district::save::version)||v[2]<0||v[2]>10000000)return false;
    for(int i=0;i<6;i++){int b=6+i*5;if(std::abs(v[b])>70||std::abs(v[b+1])>70||v[b+3]<0||v[b+3]>45)return false;}
    Game &g=*reinterpret_cast<Game*>(ptr);
    if(g.inCar)return false;
    g.worldTime=std::max(0.f,v[1]);g.money=v[2];g.health=std::clamp(v[3],0.f,100.f);
    g.returnX=v[4];g.returnZ=v[5];g.interior=2;g.x=130;g.z=2;g.jumpY=0;
    if(size>=64){g.weaponConfiscated=v[60]>.5f;if(v[58]>.5f){g.interior=5;g.fineDue=v[59]>.5f;g.cellTime=std::clamp(v[61],0.f,10.f);g.x=std::clamp(v[62],186.f,194.f);g.z=std::clamp(v[63],-4.f,4.f);}}
    if(size>=114)g.fineAmount=v[113]==30000?30000:1000;
    if(size>=66&&g.interior==5&&g.fineDue){g.communityWork=v[64]>.5f;g.trashMask=int(std::clamp(v[65],0.f,1023.f));}
    if(size>=68){g.prepaidFuel[0]=std::max(0.f,v[66]);g.prepaidFuel[1]=std::max(0.f,v[67]);}
    auto &bi=g.physics.GetBodyInterface();
    for(int i=0;i<6;i++){int b=6+i*5;auto &c=g.cars[i];c.x=v[b];c.z=v[b+1];c.yaw=v[b+2];/* Fuel is restored below when present in the save. */g.damage[i]=std::clamp(v[b+4],0.f,1.f);
        g.paint[i]=int(std::clamp(v[40+i],0.f,5.f));g.noseDamage[i]=std::clamp(v[46+i],0.f,1.f);g.tailDamage[i]=std::clamp(v[52+i],0.f,1.f);
        if(c.exists)bi.SetPositionAndRotation(c.body,RVec3(c.x,.68f,c.z),Quat::sRotation(Vec3::sAxisY(),-c.yaw),EActivation::DontActivate);}
    if(size>=113){
        for(int i=0;i<9;i++){
            int b=68+i*5;
            if(std::abs(v[b+1])>70||std::abs(v[b+2])>70||v[b+4]<0||v[b+4]>45)continue;
            int bits=int(v[b]);g.parkedEngine[i]=(bits&1)!=0&&v[b+4]>0;
            g.vehicleLight[i]=std::clamp((bits>>1)&3,0,2);
            g.vehicleSignal[i]=(bits>>3)&3;g.vehicleBeacon[i]=i>=6&&(bits&32);
            g.equipmentUsed[i]=(bits&64)!=0;g.vehicleFuel(i)=v[b+4];
            if(i<6)continue; // Existing civilian positions were restored above.
            float x=v[b+1],z=v[b+2],a=v[b+3];
            if(i==6){
                g.policeX=x;g.policeZ=z;g.policeYaw=a;
                if(g.hasPoliceBody)bi.SetPositionAndRotation(g.policeBody,RVec3(x,.68f,z),Quat::sRotation(Vec3::sAxisY(),-a),EActivation::DontActivate);
            }else{
                auto &c=g.yardCars[i-7];c.x=x;c.z=z;c.yaw=a;
                if(c.exists)bi.SetPositionAndRotation(c.body,RVec3(x,.68f,z),Quat::sRotation(Vec3::sAxisY(),-a),EActivation::DontActivate);
            }
        }
        for(int i=0;i<6;i++)if(district::save::validFuel(v[68+i*5+4]))g.cars[i].fuel=v[68+i*5+4];
    }
    if(size>=144)for(int i=0;i<3;i++){
        int b=114+i*10,id=24+i;
        if(v[b]<.5f||std::abs(v[b+1])>70||std::abs(v[b+2])>70||v[b+4]<0||v[b+4]>45)continue;
        g.city.take(i);auto &c=g.city.cars[i];c.pos={v[b+1],v[b+2]};c.yaw=v[b+3];c.fuel=v[b+4];
        int bits=int(v[b+5]);g.parkedEngine[id]=(bits&1)&&c.fuel>0;
        g.vehicleLight[id]=std::clamp((bits>>1)&3,0,2);g.vehicleSignal[id]=(bits>>3)&3;
        g.equipmentUsed[id]=(bits&64)!=0;g.damage[id]=std::clamp(v[b+6],0.f,1.f);
        g.noseDamage[id]=std::clamp(v[b+7],0.f,1.f);g.tailDamage[id]=std::clamp(v[b+8],0.f,1.f);
        g.paint[id]=int(std::clamp(v[b+9],0.f,5.f));g.ensureCityBody(i);
    }
    if(size>=154){
        g.damage[27]=std::clamp(v[144],0.f,1.f);g.noseDamage[27]=std::clamp(v[145],0.f,1.f);
        g.tailDamage[27]=std::clamp(v[146],0.f,1.f);g.lampDamage[27][0]=std::clamp(v[147],0.f,1.f);
        g.lampDamage[27][1]=std::clamp(v[148],0.f,1.f);g.cityPoliceFuel=std::clamp(v[149],0.f,45.f);
    }
    if(size>=298){
        for(int i=0;i<district::save::spawnSlots;i++){
            int b=district::save::spawn(i);
            float type=v[district::save::spawnType+i];
            if(type<1||type>7||std::floor(type)!=type
               ||!district::save::validPose(v[b],v[b+1],v[b+2])||!district::save::validFuel(v[b+3]))continue;
            if(!g.createSpawnedCar(i,int(type)-1,v[b],v[b+1],v[b+2]))continue;
            int id=9+i;g.spawned[i].fuel=v[b+3];
            g.damage[id]=std::clamp(v[b+4],0.f,1.f);
            g.noseDamage[id]=std::clamp(v[b+5],0.f,1.f);
            g.tailDamage[id]=std::clamp(v[b+6],0.f,1.f);
            g.paint[id]=int(std::clamp(v[b+7],0.f,5.f));
            int bits=int(std::clamp(v[district::save::spawnEquipment+i],0.f,127.f));
            g.parkedEngine[id]=(bits&1)&&g.spawned[i].fuel>0;
            g.vehicleLight[id]=std::clamp((bits>>1)&3,0,2);
            g.vehicleSignal[id]=(bits>>3)&3;g.equipmentUsed[id]=(bits&64)!=0;
        }
        for(int i=0;i<district::save::vehicleSlots;i++){
            int b=district::save::extra(i);
            g.doorLocked[i]=v[b]>.5f;
            g.lampDamage[i][0]=std::clamp(v[b+1],0.f,1.f);
            g.lampDamage[i][1]=std::clamp(v[b+2],0.f,1.f);
        }
    }
    if(size>=district::save::count)for(int i=0;i<district::save::trafficSlots;i++){
        int b=district::save::traffic(i),id=15+i;
        if(v[b]<.5f || !district::save::validPose(v[b+1],v[b+2],v[b+3])
           || !district::save::validFuel(v[b+4]))continue;
        auto old=g.trafficPose[i];g.trafficPose[i]={v[b+1],v[b+2],v[b+3]};
        if(!g.ensureTrafficBody(i)){g.trafficPose[i]=old;continue;}
        g.trafficClaimed[i]=g.trafficDetached[i]=true;g.trafficHasDriver[i]=false;
        g.trafficCars[i].fuel=v[b+4];int bits=int(std::clamp(v[b+5],0.f,127.f));
        g.parkedEngine[id]=(bits&1)&&v[b+4]>0;g.vehicleLight[id]=std::clamp((bits>>1)&3,0,2);
        g.vehicleSignal[id]=(bits>>3)&3;g.equipmentUsed[id]=(bits&64)!=0;
        g.damage[id]=std::clamp(v[b+6],0.f,1.f);g.noseDamage[id]=std::clamp(v[b+7],0.f,1.f);
        g.tailDamage[id]=std::clamp(v[b+8],0.f,1.f);g.paint[id]=int(std::clamp(v[b+9],0.f,5.f));
    }
    return true;
}

extern "C" JNIEXPORT void JNICALL Java_ru_district_game_MainActivity_nativeShoot(JNIEnv*,jclass,jlong ptr){
    if(!ptr)return;
    Game &g=*reinterpret_cast<Game*>(ptr);
    if(g.inCar||g.interior||g.weaponConfiscated)return;
    g.reportViolation(2);
    float dx=std::sin(g.yaw),dz=-std::cos(g.yaw);
    float obstruction=g.ray(g.x,1.4f+g.jumpY,g.z,dx*55,0,dz*55)*55;
    for(int i=0;i<6;i++){
        float x=g.cars[i].x-g.x,z=g.cars[i].z-g.z;
        float along=x*dx+z*dz,side=std::abs(x*dz-z*dx);
        if(along>0&&along<obstruction+2.5f&&side<1.1f){
            g.damage[i]=std::min(1.f,g.damage[i]+.08f);break;
        }
    }
}





extern "C" JNIEXPORT jint JNICALL Java_ru_district_game_MainActivity_nativeTaxiEstimate(JNIEnv*,jclass,jlong ptr,jfloat x,jfloat z){
    if(!ptr)return -1;
    return reinterpret_cast<Game*>(ptr)->taxiEstimate(x,z);
}
extern "C" JNIEXPORT jint JNICALL Java_ru_district_game_MainActivity_nativeTaxiQuote(JNIEnv*,jclass,jlong ptr,jint command,jfloat x,jfloat z){
    if(!ptr)return -1;
    return reinterpret_cast<Game*>(ptr)->taxiQuote(command,x,z);
}
extern "C" JNIEXPORT jboolean JNICALL Java_ru_district_game_MainActivity_nativeTaxi(JNIEnv*,jclass,jlong ptr,jint command,jfloat x,jfloat z){
    if(!ptr)return false;
    return reinterpret_cast<Game*>(ptr)->taxiCommand(command,x,z);
}
extern "C" JNIEXPORT jint JNICALL Java_ru_district_game_MainActivity_nativePrepareDriverExit(JNIEnv*,jclass,jlong ptr,jint car){
    return ptr?reinterpret_cast<Game*>(ptr)->prepareDriverExit(car):-1;
}
extern "C" JNIEXPORT jboolean JNICALL Java_ru_district_game_MainActivity_nativeDriverExitReady(JNIEnv*,jclass,jlong ptr,jint car){
    return ptr&&reinterpret_cast<Game*>(ptr)->driverExitReady(car);
}
extern "C" JNIEXPORT jboolean JNICALL Java_ru_district_game_MainActivity_nativeVehicleService(JNIEnv*,jclass,jlong ptr,jint command){
    if(!ptr)return false;
    Game &g=*reinterpret_cast<Game*>(ptr);
    if(command==0){
        bool fuelShop=g.interior==6&&g.prompt()==23;
        bool mechanic=g.atPainter()||(!g.interior&&!g.inCar&&std::hypot(g.x-32.1f,g.z-37.f)<3.f);
        int price=fuelShop?1000:mechanic?700:0;
        if(!price||g.money<price)return false;
        g.money-=price;return true;
    }
    if(command>=2 && command<=4){
        int i=g.nearestCar();
        if(g.inCar || i<0 || (i>=6&&i<9) || i==27)return false;
        if(g.doorSeat(i)!=command-1)return false;g.requestedSeat=command-1;return true;
    }
    if(command==1){
        int i=g.nearbyVehicle(true);if(i<0)return false;
        if(g.damage[i]<=0&&g.noseDamage[i]<=0&&g.tailDamage[i]<=0&&g.lampDamage[i][0]<=0&&g.lampDamage[i][1]<=0)return false;
        g.damage[i]=g.noseDamage[i]=g.tailDamage[i]=0;
        g.lampDamage[i][0]=g.lampDamage[i][1]=0;return true;
    }
    return false;
}



extern "C" JNIEXPORT jboolean JNICALL Java_ru_district_game_MainActivity_nativeGrab(
    JNIEnv*,jclass,jlong ptr,jint action,jfloat ox,jfloat oy,jfloat oz,jfloat dx,jfloat dy,jfloat dz){
    if(!ptr)return false;
    auto &g=*reinterpret_cast<Game*>(ptr);
    if(action==0)return g.grabSelect(ox,oy,oz,dx,dy,dz);
    if(action==1)g.grabMove(ox,oy,oz,dx,dy,dz);
    if(action==2)g.grabRelease();
    return g.grabbed>=0;
}

extern "C" JNIEXPORT jfloatArray JNICALL Java_ru_district_game_MainActivity_nativeTeleport(
    JNIEnv* env,jclass,jlong ptr,jfloat tx,jfloat tz,jfloat yaw,jboolean apply){
    if(!ptr)return nullptr;
    Game &g=*reinterpret_cast<Game*>(ptr);
    float x,z,h;
    if(!g.findTeleport(tx,tz,x,z,h))return nullptr;
    if(apply){
        if(g.inCar){g.carVelocity=0;g.toggleVehicle(true);}
        g.x=x;g.z=z;g.jumpY=h;g.jumpV=0;g.footVX=g.footVZ=0;
        g.yaw=g.heading=std::remainder(yaw,6.2831853f);g.pitch=-.09f;
        g.lastJump=false;
    }
    jfloat values[3]={x,h,z};
    jfloatArray out=env->NewFloatArray(3);
    if(out)env->SetFloatArrayRegion(out,0,3,values);
    return out;
}

// Local developer menu actions.
extern "C" JNIEXPORT jboolean JNICALL Java_ru_district_game_MainActivity_nativeCheat(JNIEnv*,jclass,jlong ptr,jint action,jint value){
    if(!ptr)return false;
    Game &g=*reinterpret_cast<Game*>(ptr);
    if(action==0){g.money=std::clamp(g.money+double(value),0.0,10000000.0);return true;}
    if(action==1){
        g.wanted=std::clamp(value,0,12);g.pendingFine=g.stopReason=0;
        g.evasion=0;g.violationCooldown=0;
        if(g.wanted==0)g.clearCase();else if(g.policeState==0)g.policeState=1;
        return true;
    }
    if(action==2){
        if(!g.inCar)return false;
        int i=g.activeCar;g.damage[i]=g.noseDamage[i]=g.tailDamage[i]=0;
        g.lampDamage[i][0]=g.lampDamage[i][1]=0;return true;
    }
    if(action==9){
        if(value!=27 || g.inCar || g.nearbyVehicle(false)!=27)return false;
        g.city.patrolTrunkOpen=true;return true;
    }
    if(action==10){g.city.patrolTrunkOpen=false;return true;}
    if(action==6 || action==7){
        if(!g.inCar)return false;
        int i=g.activeCar;
        if(action==6)g.vehicleLight[i]=(g.vehicleLight[i]+1)%3;
        else {
            if(value<1||value>3)return false;
            g.vehicleSignal[i]=g.vehicleSignal[i]==value?0:value;
        }
        return true;
    }
    if(action==8){
        if(g.policeState!=3 || g.stopReason!=4 || g.money<15000)return false;
        g.money-=15000;g.clearCase();return true;
    }
    if(action==4 || action==5){
        if(g.policeState!=3 || (g.stopReason!=3 && g.stopReason!=4))return false;
        if(action==4){g.clearCase();return true;}
        if(g.stopReason!=4)return false;
        g.falseOfficerCase=true;
        g.pendingFine=g.stopReason=0;
        g.wanted=std::max(g.wanted,6);
        g.policeState=1;g.stopTimer=0;g.evasion=0;g.hiddenFromPolice=0;
        g.violationCooldown=7;g.officerPath=Game::WalkRoute{};
        return true;
    }
    if(action==3){
        if(g.interior||g.inCar||value<0||value>=24)return false;
        int model=value/6,paint=value%6;
        std::array<bool,5> used{};
        for(int i=0;i<5;i++)used[i]=g.spawned[i].exists;
        int slot=district::availableSpawnSlot(model,used);
        if(slot<0)return false;
        float a=g.yaw;
        for(float distance:{6.f,8.f,10.f,12.f})for(float angle:{0.f,.5f,-.5f,1.f,-1.f,1.57f,-1.57f}){
            float x=g.x+std::sin(a+angle)*distance,z=g.z-std::cos(a+angle)*distance;
            if(!district::worldInside(x,z,3.f))continue;
            bool clear=true;
            for(const auto &b:g.policeObstacles)if(std::abs(x-b[0])<b[2]+2.7f&&std::abs(z-b[1])<b[3]+2.7f)clear=false;
            for(const auto &p:g.poles)if(std::hypot(x-p.x,z-p.z)<3.f)clear=false;
            for(int j=0;j<6;j++)if(std::hypot(x-g.cars[j].x,z-g.cars[j].z)<5.4f)clear=false;
            for(const auto &c:g.spawned)if(c.exists&&std::hypot(x-c.x,z-c.z)<5.4f)clear=false;
            if(std::hypot(x-g.policeX,z-g.policeZ)<5.4f)clear=false;
            for(const auto &q:g.trafficPose)if(std::hypot(x-q.x,z-q.z)<5.4f)clear=false;
            for(int j=0;j<4;j++)if(std::hypot(x-g.npcPositions[j*2],z-g.npcPositions[j*2+1])<3.f)clear=false;
            if(!clear)continue;
            return g.createSpawnedCar(slot,paint,x,z,a);
        }
    }
    return false;
}

extern "C" JNIEXPORT jboolean JNICALL Java_ru_district_game_MainActivity_nativeStationAnswer(JNIEnv*,jclass,jlong ptr,jint answer){
    if(!ptr || answer<0 || answer>3)return false;
    return reinterpret_cast<Game*>(ptr)->stationCheck.answer(answer);
}

extern "C" JNIEXPORT void JNICALL Java_ru_district_game_MainActivity_nativePopulation(JNIEnv*,jclass,jlong ptr,jint traffic,jint pedestrians){
    if(ptr)reinterpret_cast<Game*>(ptr)->populationSettings(traffic,pedestrians);
}
