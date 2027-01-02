package ru.district.game;

public final class PedestrianRecoveryChecks {
    private static void check(boolean value){if(!value)throw new AssertionError();}
    public static void main(String[] args){
        check(PedestrianRecovery.approachesPlayer(2,0,1.9f,0,0,0)==false);
        check(PedestrianRecovery.approachesPlayer(1.5f,0,1.4f,0,0,0));
        check(!PedestrianRecovery.approachesPlayer(1.4f,0,1.5f,0,0,0));
        check(PedestrianRecovery.blocksPerson(1,0,.6f,0,0,0));
        check(!PedestrianRecovery.blocksPerson(.3f,0,.4f,0,0,0));
        check(PedestrianRecovery.blocksPerson(.4f,0,.3f,0,0,0));
        check(VehicleFootprint.blocksMove(1.4f,0,1.2f,0,0,0,0));
        check(!VehicleFootprint.blocksMove(1.1f,0,1.2f,0,0,0,0));
        check(VehicleFootprint.blocksMove(1.1f,0,1f,0,0,0,0));
        check(!VehicleFootprint.blocksMove(1.1f,0,1.3f,0,0,0,0));
        PedestrianRecovery r=new PedestrianRecovery();
        for(int i=0;i<100;i++)check(!r.tick(.05f,PedestrianRecovery.WAIT,false));
        for(int i=0;i<100;i++)check(!r.tick(.05f,PedestrianRecovery.FALL,false));
        check(r.attempts==0);
        for(int i=0;i<49;i++)check(!r.tick(.05f,PedestrianRecovery.PLAYER,false));
        check(r.tick(.06f,PedestrianRecovery.PLAYER,false) && r.attempts==1);
        check(!r.tick(.1f,PedestrianRecovery.WORLD,false));
        check(!r.tick(.1f,PedestrianRecovery.UNKNOWN,true) && r.stationary==0 && r.blocked==0);
        check(!r.tick(Float.NaN,PedestrianRecovery.WORLD,false));
        check(WorldDebugLabels.pedestrian(0,WorldDebugLabels.WALK));
        check(!WorldDebugLabels.pedestrian(0,WorldDebugLabels.PASSENGER));
        check(!WorldDebugLabels.pedestrian(0,WorldDebugLabels.DRIVER));
        check(WorldDebugLabels.vehicle(3) && WorldDebugLabels.vehicle(4) && WorldDebugLabels.vehicle(5));
        check(!WorldDebugLabels.vehicle(0));
        check(WorldDebugLabels.state(WorldDebugLabels.PATROL).equals("ПАТРУЛЬ"));
        check(WorldDebugLabels.state(999).equals("НЕИЗВЕСТНО"));
        check(WorldDebugLabels.reason(4).equals("Игрок"));
    }
}
