package ru.district.game;

/** Tracks a blocked walk without treating conversations or falls as failures. */
final class PedestrianRecovery {
    static final int UNKNOWN=0, WAIT=1, OBSTACLE=2, FALL=3, PLAYER=4, PERSON=5, VEHICLE=6, WORLD=7;
    float blocked,stationary;
    int attempts,reason;
    boolean tick(float dt,int stopReason,boolean moved){
        if(!Float.isFinite(dt) || dt<=0)return false;
        reason=moved?UNKNOWN:stopReason;
        if(moved){blocked=stationary=0;return false;}
        stationary+=dt;
        if(stopReason<OBSTACLE || stopReason==FALL){blocked=0;return false;}
        blocked+=dt;
        if(blocked<2.5f)return false;
        blocked=0;attempts++;return true;
    }
    // Let a pedestrian already inside the personal space move away from the player.
    static boolean approachesPlayer(float x,float z,float nx,float nz,float px,float pz){
        double before=Math.hypot(x-px,z-pz),after=Math.hypot(nx-px,nz-pz);
        return after<1.6 && after<before;
    }
    static boolean blocksPerson(float x,float z,float nx,float nz,float px,float pz){
        float before=(x-px)*(x-px)+(z-pz)*(z-pz);
        float after=(nx-px)*(nx-px)+(nz-pz)*(nz-pz);
        return after<.49f && after<=before;
    }
}
