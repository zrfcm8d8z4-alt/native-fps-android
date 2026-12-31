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
    // A continuous upper envelope for the bonnet, windscreen, roof and boot.
    // The small lateral taper follows the shoulders of the body.
    static float height(float x,float z,float margin=0){
        float ax=std::abs(x);
        if(ax>1.015f+margin || z< -2.30f-margin || z>2.30f+margin)return -1;
        float body=.91f;
        if(z< -1.05f)body=.91f-.12f*std::clamp((-z-1.05f)/1.25f,0.f,1.f);
        if(z>1.18f)body=.91f-.12f*std::clamp((z-1.18f)/1.12f,0.f,1.f);
        float cabin=std::min({1.f,(z+1.12f+margin)/.52f,(1.27f+margin-z)/.51f,
                             (.83f+margin-ax)/.15f});
        cabin=std::clamp(cabin,0.f,1.f);
        return body+.61f*cabin;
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
};
}
