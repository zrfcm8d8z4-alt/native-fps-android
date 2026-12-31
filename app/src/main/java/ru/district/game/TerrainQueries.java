package ru.district.game;

import java.util.Arrays;

/** Immutable query lists, filtered once instead of testing every box's height every frame. */
final class TerrainQueries {
    private final float[] surfaces, obstacles;
    TerrainQueries(float[] boxes) {
        float[] floors=new float[boxes.length],walls=new float[boxes.length];
        int f=0,w=0;
        for(int i=0;i+5<boxes.length;i+=6){
            float top=boxes[i+1]+boxes[i+4]*.5f;
            float bottom=boxes[i+1]-boxes[i+4]*.5f;
            if(top>0 && top<=.65f && bottom<.45f){
                System.arraycopy(boxes,i,floors,f,6);f+=6;
            }
            boolean vehicle=Math.abs(boxes[i+3]-2.05f)<.02f && Math.abs(boxes[i+5]-4.55f)<.02f && Math.abs(boxes[i+4]-1.36f)<.02f;
            if(top>.65f && bottom<1.6f && !vehicle){
                System.arraycopy(boxes,i,walls,w,6);w+=6;
            }
        }
        surfaces=Arrays.copyOf(floors,f);obstacles=Arrays.copyOf(walls,w);
    }
    static float boothRampHeight(float x,float z) {
        if(x < -65.85f || x > -63.75f || z < 53.65f || z > 53.95f)return 0;
        float t=Math.max(0,Math.min(1,(z-53.65f)/.30f));
        return .015f+(.24f-.015f)*t;
    }
    float groundHeight(float x,float z) {
        float h=boothRampHeight(x,z);
        for(int i=0;i<surfaces.length;i+=6){
            if(Math.abs(x-surfaces[i])<=surfaces[i+3]*.5f && Math.abs(z-surfaces[i+2])<=surfaces[i+5]*.5f)
                h=Math.max(h,surfaces[i+1]+surfaces[i+4]*.5f);
        }
        return h;
    }
    boolean worldClear(float x,float z) {
        for(int i=0;i<obstacles.length;i+=6)
            if(Math.abs(x-obstacles[i])<obstacles[i+3]*.5f+.28f && Math.abs(z-obstacles[i+2])<obstacles[i+5]*.5f+.28f)return false;
        return true;
    }
}
