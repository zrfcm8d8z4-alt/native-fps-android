#pragma once
#include <algorithm>
#include <cmath>
namespace district {
// Coordinates are in the car's frame, with the front at negative Z.
struct VehicleSurface {
    static float localX(float dx,float dz,float yaw){return std::cos(yaw)*dx+std::sin(yaw)*dz;}
    static float localZ(float dx,float dz,float yaw){return -std::sin(yaw)*dx+std::cos(yaw)*dz;}
    static float worldX(float x,float z,float yaw){return std::cos(yaw)*x-std::sin(yaw)*z;}
    static float worldZ(float x,float z,float yaw){return std::sin(yaw)*x+std::cos(yaw)*z;}
    // Upper envelope of the sedan mesh, in metres after model scaling.
    // Longitudinal samples include the different front and rear glass slopes.
    static float height(float x,float z,float margin=0){
        float ax=std::abs(x);
        if(ax>1.015f+margin || z< -2.30f-margin || z>2.30f+margin)return -1;
        auto interp=[](float v,const float *p,const float *h,int n){
            if(v<=p[0])return h[0];
            for(int i=1;i<n;i++)if(v<=p[i]){
                float t=(v-p[i-1])/(p[i]-p[i-1]);return h[i-1]+t*(h[i]-h[i-1]);
            }
            return h[n-1];
        };
        constexpr float zs[]={-2.30f,-2.2f,-2.f,-1.7f,-1.3f,-1.1f,-.9f,-.6f,-.3f,0,.4f,.7f,1.f,1.3f,1.6f,1.8f,2.2f,2.30f};
        constexpr float hs[]={ .77f,.80f,.88f,.91f,.94f,.95f,1.00f,1.16f,1.30f,1.40f,1.44f,1.42f,1.34f,1.22f,1.11f,1.07f,1.07f,.80f};
        constexpr float xs[]={0,.42f,.55f,.65f,.75f,.82f,.90f,1.015f};
        constexpr float caps[]={1.46f,1.46f,1.38f,1.25f,1.10f,1.04f,1.01f,.80f};
        return std::min(interp(z,zs,hs,int(sizeof(zs)/sizeof(*zs))),
                        interp(std::max(0.f,ax-margin),xs,caps,int(sizeof(xs)/sizeof(*xs))));
    }
    static bool blocks(float x,float z,float feet,float ground,float radius=.24f){
        // Sample the capsule's footprint, including its leading edge.
        for(int i=0;i<9;i++){
            float a=6.283185307f*float(i)/8;
            float xx=x+(i?radius*std::cos(a):0),zz=z+(i?radius*std::sin(a):0);
            float h=height(xx,zz);
            if(h>=0 && feet<ground+h-.065f)return true;
        }
        return false;
    }
    // Follow the upper surface only when already standing on this vehicle.
    // Sampling the centreline distinguishes the sloping glass from the much
    // steeper side of the car. Leaving an edge lets gravity take over.
    static bool follow(float x0,float z0,float x1,float z1,float feet,
                       float ground,bool grounded,float &nextFeet){
        float h=height(x0,z0);
        if(!grounded || h<0 || std::abs(feet-ground-h)>.085f)return false;
        float length=std::hypot(x1-x0,z1-z0);
        int n=std::max(1,int(std::ceil(length/.025f)));
        float last=h;
        bool exited=false;
        for(int i=1;i<=n;i++){
            float t=float(i)/n;
            float next=height(x0+(x1-x0)*t,z0+(z1-z0)*t);
            if(next<0){exited=true;continue;}
            if(exited || std::abs(next-last)>4.2f*length/n+.012f)return false;
            last=next;
        }
        nextFeet=ground+last;
        return true;
    }
};
}
