package ru.district.game;

/** Use measured displacement for gait selection; jumps in position are not steps. */
final class ActorMotion {
    static boolean moving(float speed) {
        return Float.isFinite(speed) && speed > .08f && speed < 15f;
    }
    static boolean running(float speed) {
        return moving(speed) && speed > 3.1f;
    }
    static boolean refreshFrame(int previous,int current,int frame) {
        return previous == -2 || frame == previous || frame == current;
    }
    private ActorMotion() {}
}
