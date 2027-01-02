package ru.district.game;

import java.util.Arrays;

/** Intervals between successfully submitted frames, excluding explicit pauses. */
final class FrameTiming {
    private final long[] intervals=new long[8192];
    private int size=0;
    private long previous=0,elapsed=0;
    void reset(){size=0;previous=0;elapsed=0;}
    void pause(){previous=0;}
    void frame(long now){
        if(now<=0)return;
        if(previous!=0 && now>previous){
            long dt=now-previous;
            if(size<intervals.length){intervals[size++]=dt;elapsed+=dt;}
        }
        previous=now;
    }
    long elapsedNanos(){return elapsed;}
    int samples(){return size;}
    double fps(){return elapsed==0?0:1e9*size/elapsed;}
    private static double percentile(long[] sorted,double p){
        if(sorted.length==0)return 0;
        int i=Math.max(0,Math.min(sorted.length-1,(int)Math.ceil(p*sorted.length)-1));
        return sorted[i]/1e6;
    }
    double[] milliseconds(){
        long[] sorted=Arrays.copyOf(intervals,size);Arrays.sort(sorted);
        return new double[]{percentile(sorted,.50),percentile(sorted,.95),percentile(sorted,.99),percentile(sorted,1)};
    }
}
