package ru.district.game;

/** Slots 18..23 identify people, not vehicles. */
final class VehicleSlots {
    static boolean hasEffects(int slot) {
        return slot >= 0 && slot < 28 && (slot < 18 || slot >= 24);
    }
    private VehicleSlots() {}
}
