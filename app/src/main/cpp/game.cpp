#include <jni.h>
#include <android/log.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <memory>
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
    Broad broad;
    Pair pair;
    Against against;
    PhysicsSystem physics;
    std::vector<BodyID> bodies;
    float x=0, z=28, yaw=0, pitch=-0.08f, heading=0, walk=0, speed=0;
    int navPolys=0;
    BodyID parkedBody;
    bool carInWorld=false, inCar=false;
    float carX=9.4f,carZ=32.f,carYaw=0,carVelocity=0,fuel=40.f,carLook=0;
    float carCenterY=.68f;
    Game(const std::vector<float>& boxes) {
        physics.Init(2048,0,2048,2048,broad,against,pair);
        auto &bi=physics.GetBodyInterface();
        for(size_t i=0;i+5<boxes.size();i+=6) {
            Vec3 half(boxes[i+3]*.5f,boxes[i+4]*.5f,boxes[i+5]*.5f);
            BodyCreationSettings bs(new BoxShape(half),RVec3(boxes[i],boxes[i+1],boxes[i+2]),Quat::sIdentity(),EMotionType::Static,0);
            BodyID id=bi.CreateAndAddBody(bs,EActivation::DontActivate);
            bodies.push_back(id);
            if(std::abs(boxes[i]-carX)<.01f&&std::abs(boxes[i+2]-carZ)<.01f&&boxes[i+3]>1.5f&&boxes[i+5]>3.f){
                parkedBody=id;carInWorld=true;carCenterY=boxes[i+1];
            }
        }
        physics.OptimizeBroadPhase();
        makeNavGrid(boxes);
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
            float bmin[]={boxes[i]-boxes[i+3]/2,-1,boxes[i+2]-boxes[i+5]/2};
            float bmax[]={boxes[i]+boxes[i+3]/2,30,boxes[i+2]+boxes[i+5]/2};
            rcMarkBoxArea(&ctx,bmin,bmax,RC_NULL_AREA,*ch);
        }
        if(!rcErodeWalkableArea(&ctx,cfg.walkableRadius,*ch) || !rcBuildDistanceField(&ctx,*ch) || !rcBuildRegions(&ctx,*ch,0,cfg.minRegionArea,cfg.mergeRegionArea))return;
        auto cs=std::unique_ptr<rcContourSet,decltype(&rcFreeContourSet)>(rcAllocContourSet(),rcFreeContourSet);
        if(!cs || !rcBuildContours(&ctx,*ch,cfg.maxSimplificationError,cfg.maxEdgeLen,*cs))return;
        auto mesh=std::unique_ptr<rcPolyMesh,decltype(&rcFreePolyMesh)>(rcAllocPolyMesh(),rcFreePolyMesh);
        if(mesh && rcBuildPolyMesh(&ctx,*cs,cfg.maxVertsPerPoly,*mesh))navPolys=mesh->npolys;
    }
    float ray(float px,float py,float pz,float dx,float dy,float dz) const {
        RRayCast r(RVec3(px,py,pz),Vec3(dx,dy,dz));RayCastResult hit;
        if(physics.GetNarrowPhaseQuery().CastRay(r,hit))return hit.mFraction;
        return 1.f;
    }
    float travel(float dx,float dz) const {
        float len=std::hypot(dx,dz);if(len<.00001f)return 1;
        float ux=dx/len,uz=dz/len,f=1,rad=.32f;
        for(float offset : {-rad,0.f,rad}){
            float t=ray(x-uz*offset,.85f,z+ux*offset,ux*(len+rad),0,uz*(len+rad));
            if(t<1) f=std::min(f,std::max(0.f,(t*(len+rad)-rad-.015f)/len));
        }
        return f;
    }
    bool canEnter() const { return std::hypot(x-carX,z-carZ)<3.8f; }
    void toggleVehicle(){
        auto &bi=physics.GetBodyInterface();
        if(!inCar){
            if(!canEnter()||!carInWorld)return;
            bi.RemoveBody(parkedBody);carInWorld=false;inCar=true;
            carLook=0;yaw=carYaw;pitch=-.09f;
        }else{
            if(std::abs(carVelocity)>1.2f)return;
            float dx=std::cos(carYaw)*1.65f,dz=std::sin(carYaw)*1.65f;
            if(ray(carX,.8f,carZ,dx,0,dz)<1.f){dx=-dx;dz=-dz;}
            if(ray(carX,.8f,carZ,dx,0,dz)<1.f)return;
            x=carX+dx;z=carZ+dz;yaw=carYaw;heading=yaw;inCar=false;carVelocity=0;
            bi.SetPositionAndRotation(parkedBody,RVec3(carX,carCenterY,carZ),Quat::sRotation(Vec3::sAxisY(),-carYaw),EActivation::DontActivate);
            bi.AddBody(parkedBody,EActivation::DontActivate);carInWorld=true;
        }
    }
    void drive(float dt,float steer,float throttle){
        if(throttle>.1f&&fuel>0)carVelocity+=4.2f*dt;
        else if(throttle<-.1f)carVelocity-=carVelocity>0?8.5f*dt:2.4f*dt;
        else carVelocity*=std::exp(-.90f*dt);
        carVelocity=std::clamp(carVelocity,-3.2f,16.5f);
        if(std::abs(carVelocity)<.035f && std::abs(throttle)<.1f)carVelocity=0;
        carYaw=std::remainder(carYaw+steer*std::clamp(carVelocity/3.5f,-1.f,1.f)*1.30f*dt,6.2831853f);
        float forwardX=std::sin(carYaw),forwardZ=-std::cos(carYaw),distance=carVelocity*dt;
        float len=std::abs(distance),direction=distance>=0?1.f:-1.f;
        float fraction=1.f;
        if(len>.00001f){
            for(float offset : {-.83f,0.f,.83f}){
                float rx=carX+std::cos(carYaw)*offset,rz=carZ+std::sin(carYaw)*offset;
                float hit=ray(rx,.65f,rz,forwardX*direction*(len+2.42f),0,forwardZ*direction*(len+2.42f));
                if(hit<1)fraction=std::min(fraction,std::clamp((hit*(len+2.42f)-2.42f-.025f)/len,0.f,1.f));
            }
        }
        carX=std::clamp(carX+forwardX*distance*fraction,-45.5f,45.5f);
        carZ=std::clamp(carZ+forwardZ*distance*fraction,-45.5f,45.5f);
        if(fraction<.6f)carVelocity*=.18f;
        // 8–15 L/100 km depending on throttle, plus 0.8 L/h idle.
        const float litersPerMeter=.00008f+.00007f*std::max(0.f,throttle);
        fuel=std::max(0.f,fuel-(std::abs(distance*fraction)*litersPerMeter+(.8f/3600.f)*dt));
        x=carX;z=carZ;heading=carYaw;speed=std::abs(carVelocity);
    }
    void step(float dt,float side,float forward,float lookX,float lookY,bool sprint,bool third,bool enter,float* out){
        dt=std::clamp(dt,0.f,.05f);
        if(enter)toggleVehicle();
        if(inCar){
            drive(dt,side,forward);
            carLook=std::clamp(carLook+lookX*.0035f,-1.7f,1.7f);
            if(std::abs(lookX)<.1f)carLook*=std::exp(-dt*.75f);
            yaw=carYaw+carLook;
        }else{
            yaw=std::remainder(yaw+lookX*.0035f,6.2831853f);
            auto motion=district::stick(yaw,side,forward,sprint?5.4f:2.9f);
            float vx=motion.x,vz=motion.z;
            float oldX=x,oldZ=z;
            float dx=vx*dt,dz=vz*dt;
            x=std::clamp(x+dx*travel(dx,0),-47.f,47.f);
            z=std::clamp(z+dz*travel(0,dz),-47.f,47.f);
            speed=dt>0?std::hypot(x-oldX,z-oldZ)/dt:0;
            if(speed>.05f){heading=std::atan2(vx,-vz);walk+=dt*speed*3.1f;}
            if(!third)heading=yaw;
        }
        pitch=std::clamp(pitch-lookY*.0035f,-.95f,.75f);
        const float sy=std::sin(yaw),cy=std::cos(yaw);
        float eyeX=x,eyeY=1.68f,eyeZ=z;
        float fy=std::sin(pitch),fc=std::cos(pitch);
        if(third) {
            float bx=-sy*(inCar?6.6f:4.6f),bz=cy*(inCar?6.6f:4.6f),by=(inCar?1.9f:1.3f)-std::sin(pitch)*1.8f;
            float fraction=ray(x,1.52f,z,bx,by,bz);
            float f=std::clamp(fraction-.04f,.05f,1.f);
            eyeX=x+bx*f;eyeY=1.52f+by*f;eyeZ=z+bz*f;
        }else if(inCar){
            // Hood camera works with both licensed car and geometry fallback.
            eyeX=carX+std::sin(carYaw)*1.15f;eyeZ=carZ-std::cos(carYaw)*1.15f;eyeY=1.42f;
        }
        out[0]=x;out[1]=z;out[2]=heading;out[3]=walk;out[4]=speed;
        out[5]=eyeX;out[6]=eyeY;out[7]=eyeZ;
        out[8]=eyeX+sy*fc*10;out[9]=eyeY+fy*10;out[10]=eyeZ-cy*fc*10;
        out[11]=static_cast<float>(navPolys);
        out[12]=carX;out[13]=carZ;out[14]=carYaw;out[15]=inCar?1.f:0.f;
        out[16]=std::abs(carVelocity)*3.6f;out[17]=canEnter()?1.f:0.f;out[18]=fuel;
    }
};
static bool initialized=false;
extern "C" JNIEXPORT jlong JNICALL Java_ru_district_game_MainActivity_nativeCreate(JNIEnv* env,jclass,jfloatArray data){
    if(!initialized){RegisterDefaultAllocator();Factory::sInstance=new Factory();RegisterTypes();initialized=true;}
    std::vector<float> boxes(env->GetArrayLength(data));
    env->GetFloatArrayRegion(data,0,boxes.size(),boxes.data());
    return reinterpret_cast<jlong>(new Game(boxes));
}
extern "C" JNIEXPORT void JNICALL Java_ru_district_game_MainActivity_nativeStep(JNIEnv* env,jclass,jlong ptr,jfloat dt,jfloat side,jfloat forward,jfloat dx,jfloat dy,jboolean sprint,jboolean third,jboolean enter,jfloatArray output){
    if(!ptr)return;float result[19]{};
    reinterpret_cast<Game*>(ptr)->step(dt,side,forward,dx,dy,sprint,third,enter,result);
    env->SetFloatArrayRegion(output,0,19,result);
}
extern "C" JNIEXPORT void JNICALL Java_ru_district_game_MainActivity_nativeDestroy(JNIEnv*,jclass,jlong ptr){
    delete reinterpret_cast<Game*>(ptr);
}
