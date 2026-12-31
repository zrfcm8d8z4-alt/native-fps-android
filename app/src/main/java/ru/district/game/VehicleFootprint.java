package ru.district.game;

/** Horizontal footprint of a vehicle, expanded by the pedestrian radius. */
final class VehicleFootprint {
    static boolean blocks(float x,float z,float carX,float carZ,float yaw){
        float dx=x-carX,dz=z-carZ;
        float c=(float)Math.cos(yaw),s=(float)Math.sin(yaw);
        return Math.abs(dx*c+dz*s)<1.25f && Math.abs(dx*s-dz*c)<2.50f;
    }
    private VehicleFootprint(){}
}
