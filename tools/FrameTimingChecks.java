package ru.district.game;

public final class FrameTimingChecks {
    private static void check(boolean ok,String message){if(!ok)throw new AssertionError(message);}
    public static void main(String[] args){
        FrameTiming t=new FrameTiming();t.reset();
        long now=1_000_000_000L;t.frame(now);
        for(int i=0;i<60;i++){now+=16_666_667L;t.frame(now);}
        check(t.samples()==60 && Math.abs(t.fps()-60)<.01,"60 Hz");
        double[] ms=t.milliseconds();
        check(Math.abs(ms[0]-16.666667)<.001 && ms[3]==ms[0],"Frame times");
        t.pause();now+=10_000_000_000L;t.frame(now);
        check(t.samples()==60,"Pause excluded");
        now+=100_000_000L;t.frame(now);
        check(t.milliseconds()[3]==100,"Hitch recorded");
        t.reset();check(t.samples()==0 && t.elapsedNanos()==0 && t.fps()==0,"Reset");
        System.out.println("Frame timing checks passed");
    }
}
