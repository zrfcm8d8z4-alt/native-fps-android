#pragma once
#include <cmath>
#include "world_layout.hpp"
namespace district::save {
// Version 9 occupies the first 154 floats. Keep those offsets readable by
// older saves while appending spawned vehicles and per-vehicle details.
constexpr int version=11, count=328;
constexpr int spawnType=154, spawnData=160, spawnStride=8;
constexpr int vehicleExtra=208, extraStride=3, spawnEquipment=292;
constexpr int spawnSlots=6, vehicleSlots=28;
constexpr int trafficData=298, trafficStride=10, trafficSlots=3;
constexpr int spawn(int i){return spawnData+i*spawnStride;}
constexpr int extra(int i){return vehicleExtra+i*extraStride;}
constexpr int traffic(int i){return trafficData+i*trafficStride;}
static_assert(spawn(spawnSlots)==vehicleExtra);
static_assert(extra(vehicleSlots)==spawnEquipment);
static_assert(spawnEquipment+spawnSlots==trafficData);
static_assert(traffic(trafficSlots)==count);
inline bool validPose(float x,float z,float yaw){
    return std::isfinite(x)&&std::isfinite(z)&&std::isfinite(yaw)
        &&worldInside(x,z,0)&&std::abs(yaw)<=100.f;
}
inline bool validFuel(float fuel){return std::isfinite(fuel)&&fuel>=0&&fuel<=45;}
}
