#pragma once
#include <array>
#include <cmath>
#include <algorithm>
namespace district {
struct WorldTile { int x,z,parent; };
inline constexpr std::array<WorldTile,10> worldTiles={{
 {0,0,-1},{-1,0,0},{-2,0,1},{-2,-1,2},{-2,-2,3},
 {-1,-2,4},{0,-2,5},{0,-3,6},{-1,-1,3},{0,-1,8}
}};
inline int worldTile(float x,float z){
 for(int i=0;i<int(worldTiles.size());i++){
  auto t=worldTiles[i];float a=t.x*140.f,b=t.z*140.f;
  if(x>=a-70 && x<a+70 && z>=b-70 && z<b+70)return i;
 }
 return -1;
}
inline bool worldInside(float x,float z,float margin=0){
 if(!std::isfinite(x)||!std::isfinite(z)||worldTile(x,z)<0)return false;
 if(margin<=0)return true;
 for(float a:{-margin,margin})for(float b:{-margin,margin})if(worldTile(x+a,z+b)<0)return false;
 return true;
}
inline float worldMove(float x,float z,float dx,float dz,float margin=0){
 if(!worldInside(x,z,margin))return 0;
 // Small movement steps may cross a shared district edge.
 if(worldInside(x+dx,z+dz,margin))return 1;
 float a=0,b=1;
 for(int i=0;i<18;i++){float t=(a+b)*.5f;if(worldInside(x+dx*t,z+dz*t,margin))a=t;else b=t;}
 return a;
}
}
