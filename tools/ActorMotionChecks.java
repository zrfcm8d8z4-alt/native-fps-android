package ru.district.game;

public final class ActorMotionChecks {
    private static void check(boolean ok,String message) {
        if(!ok)throw new AssertionError(message);
    }
    public static void main(String[] args) {
        check(!ActorMotion.moving(0),"A stationary actor must stand still");
        check(!ActorMotion.moving(.04f),"Position jitter must not start a walk");
        check(ActorMotion.moving(1.55f) && !ActorMotion.running(1.55f),"Walking");
        check(ActorMotion.moving(4f) && ActorMotion.running(4f),"Running");
        check(!ActorMotion.moving(20f),"A teleport is not walking");
        check(!ActorMotion.moving(Float.NaN) && !ActorMotion.moving(Float.POSITIVE_INFINITY),"Invalid speed");
        System.out.println("NPC gait uses actual movement");
    }
}
