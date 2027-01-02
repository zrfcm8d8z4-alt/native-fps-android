package ru.district.game;

/** Horizontal footprint of a vehicle, expanded by the pedestrian radius. */
final class VehicleFootprint {
    static boolean blocks(float x,float z,float carX,float carZ,float yaw){
        float dx=x-carX,dz=z-carZ;
        float c=(float)Math.cos(yaw),s=(float)Math.sin(yaw);
        return Math.abs(dx*c+dz*s)<1.25f && Math.abs(dx*s-dz*c)<2.50f;
    }
    // A vehicle can move into a pedestrian between simulation steps. Permit an
    // overlapping pedestrian to move outward, while still rejecting new entry.
    static boolean blocksMove(float x,float z,float nx,float nz,float carX,float carZ,float yaw){
        float c=(float)Math.cos(yaw),s=(float)Math.sin(yaw);
        float dx=nx-carX,dz=nz-carZ;
        float u=dx*c+dz*s,v=dx*s-dz*c;
        if(Math.abs(u)>=1.25f || Math.abs(v)>=2.50f)return false;
        dx=x-carX;dz=z-carZ;
        float oldU=dx*c+dz*s,oldV=dx*s-dz*c;
        if(Math.abs(oldU)>=1.25f || Math.abs(oldV)>=2.50f)return true;
        float before=oldU*oldU/(1.25f*1.25f)+oldV*oldV/(2.50f*2.50f);
        float after=u*u/(1.25f*1.25f)+v*v/(2.50f*2.50f);
        return after<=before;
    }
    private VehicleFootprint(){}
}
