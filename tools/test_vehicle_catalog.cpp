#include "../app/src/main/cpp/vehicle_catalog.hpp"
#include <cassert>
#include <iostream>
int main(){
    // Both police cars, including the district patrol at slot 27, must be
    // visited by the same nearest-door search as civilian cars.
    constexpr auto interactionSlots=district::interactionVehicleSlots();
    static_assert(interactionSlots.size()==28);
    for(int i=0;i<28;i++)assert(interactionSlots[i]==i);
    assert(interactionSlots.back()==27);
    std::array<bool,5> used{};
    assert(district::availableSpawnSlot(0,used)==2);
    assert(district::availableSpawnSlot(1,used)==0);
    assert(district::availableSpawnSlot(2,used)==1);
    assert(district::availableSpawnSlot(3,used)==3);
    used[2]=true;assert(district::availableSpawnSlot(0,used)==4);
    used[4]=true;assert(district::availableSpawnSlot(0,used)==-1);
    used.fill(true);
    for(int model=0;model<4;model++)assert(district::availableSpawnSlot(model,used)==-1);
    assert(district::availableSpawnSlot(-1,used)==-1 && district::availableSpawnSlot(4,used)==-1);
    std::cout<<"Vehicle catalog slot selection passed\n";
}
