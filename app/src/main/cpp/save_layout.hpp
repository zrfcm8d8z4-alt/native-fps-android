#pragma once
#include <cmath>
namespace district::save {
// Version 9 occupies the first 154 floats. Keep those offsets readable by
// older saves while appending spawned vehicles and per-vehicle details.
constexpr int version=10, count=298;
constexpr int spawnType=154, spawnData=160, spawnStride=8;
constexpr int vehicleExtra=208, extraStride=3, spawnEquipment=292;
constexpr int spawnSlots=6, vehicleSlots=28;
constexpr int spawn(int i){return spawnData+i*spawnStride;}
constexpr int extra(int i){return vehicleExtra+i*extraStride;}
static_assert(spawn(spawnSlots)==vehicleExtra);
static_assert(extra(vehicleSlots)==spawnEquipment);
static_assert(spawnEquipment+spawnSlots==count);
inline bool validPose(float x,float z,float yaw){
    return std::isfinite(x)&&std::isfinite(z)&&std::isfinite(yaw)
        &&std::abs(x)<=70.f&&std::abs(z)<=70.f&&std::abs(yaw)<=100.f;
}
inline bool validFuel(float fuel){return std::isfinite(fuel)&&fuel>=0&&fuel<=45;}
}
