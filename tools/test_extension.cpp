#include "../app/src/main/cpp/taxi.hpp"
#include <cassert>
#include <cstdio>
using namespace district;
int main(){
 TaxiRoad road;
 assert(worldTiles.size()==10);
 for(int i=1;i<int(worldTiles.size());i++){
  auto t=worldTiles[i];assert(t.parent>=0&&t.parent<i);
  auto p=worldTiles[t.parent];assert(std::abs(t.x-p.x)+std::abs(t.z-p.z)==1);
  assert(worldInside(t.x*140.f,t.z*140.f));
  auto q=road.at(road.nearest({t.x*140.f,t.z*140.f-14}));
  assert(cityLength(q-CityPoint{t.x*140.f,t.z*140.f-14})<8);
 }
 for(float d=0;d<road.total();d+=.5f){
  auto p=road.at(d);assert(worldInside(p.x,p.z,1));
  assert(cityLength(road.at(road.nearest(p))-p)<.06f);
 }
 assert(!worldInside(1000,1000));
 assert(worldMove(0,0,-1,0,.4f)==1);
 auto p=road.route(road.nearest({2,20}),road.nearest({-280,-294}));
 assert(p.total()>100&&p.total()<road.total()+20);
 std::puts("District roads and boundaries OK");
}
