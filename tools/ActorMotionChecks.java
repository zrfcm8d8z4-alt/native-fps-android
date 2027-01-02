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
        for(int i=0;i<33;i++){
            check(ActorMotion.refreshFrame(-2,8,i),"First update initializes every frame");
            check(ActorMotion.refreshFrame(8,3,i)==(i==8||i==3),"Only old and new frames change");
            check(ActorMotion.refreshFrame(3,-1,i)==(i==3),"Hiding clears the visible frame");
        }
        System.out.println("NPC gait uses actual movement");
    }
}
