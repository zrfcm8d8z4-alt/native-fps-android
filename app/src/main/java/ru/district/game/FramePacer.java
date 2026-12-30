package ru.district.game;

/** Vsync-aligned frame limit. Skipped callbacks do no simulation or rendering work. */
final class FramePacer {
    private long period, next;
    FramePacer(int fps) { setFps(fps); }
    void setFps(int fps) { period=1_000_000_000L/fps; reset(); }
    void reset() { next=0; }
    boolean advance(long now) {
        // Vsync timestamps vary slightly; do not accidentally turn 30 FPS into 20 FPS.
        if(next!=0 && now+1_000_000L<next)return false;
        next=next==0 || now-next>period ? now+period : next+period;
        return true;
    }
}
