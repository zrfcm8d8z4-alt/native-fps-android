#pragma once
#include <array>
namespace district {
// Every physical vehicle slot must be considered for door interactions.
// The final slot is the newer district's police car (27); slots 18..23
// are reserved for characters and are filtered by vehicleExists().
inline constexpr auto interactionVehicleSlots(){
    std::array<int,28> slots{};
    for(int i=0;i<int(slots.size());++i)slots[i]=i;
    return slots;
}
// Scene slots have fixed articulated body shapes. Two slots share the sedan.
inline int availableSpawnSlot(int model,const std::array<bool,5>& used){
    constexpr int first[]={2,0,1,3};
    if(model<0||model>=4)return -1;
    int slot=first[model];
    if(!used[slot])return slot;
    if(model==0 && !used[4])return 4;
    return -1;
}
}
