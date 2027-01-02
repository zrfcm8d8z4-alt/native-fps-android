package ru.district.game;

public final class VehicleSlotsChecks {
    public static void main(String[] args) {
        for(int i=0;i<28;i++){
            boolean expected=i<18 || i>=24;
            if(VehicleSlots.hasEffects(i)!=expected)throw new AssertionError("Vehicle slot "+i);
        }
        if(VehicleSlots.hasEffects(-1)||VehicleSlots.hasEffects(28))throw new AssertionError("Invalid slot");
        System.out.println("Effects include all three traffic cars");
    }
}
