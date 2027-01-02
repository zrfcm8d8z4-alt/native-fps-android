#pragma once
#include <array>
namespace district {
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
