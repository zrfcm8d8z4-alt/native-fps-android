#pragma once
#include <cmath>
namespace district {
inline int stationPrompt(float x,float z,float cellTime){
    if(cellTime>0)return 0;
    if(std::hypot(x-190.f,z-3.1f)<1.5f)return 11;
    if(std::hypot(x-193.75f,z-3.1f)<.8f)return 12;
    return std::hypot(x-194.15f,z-1.6f)<.9f?4:0;
}
inline bool payStationFine(int prompt,double &money,bool &fineDue){
    if(prompt!=11 || !fineDue || money<1000)return false;
    money-=1000;fineDue=false;return true;
}
}
