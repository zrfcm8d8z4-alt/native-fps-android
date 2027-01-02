package ru.district.game;

import java.util.Random;

public final class RuntimeChecks {
    private static void check(boolean condition,String message){if(!condition)throw new AssertionError(message);}
    private static float referenceHeight(float[] boxes,float x,float z){
        float h=0;
        for(int i=0;i+5<boxes.length;i+=6){
            float top=boxes[i+1]+boxes[i+4]*.5f;
            if(top>h&&top<=.65f&&boxes[i+1]-boxes[i+4]*.5f<.45f&&Math.abs(x-boxes[i])<=boxes[i+3]*.5f&&Math.abs(z-boxes[i+2])<=boxes[i+5]*.5f)h=top;
        }
        return h;
    }
    private static boolean referenceClear(float[] boxes,float x,float z){
        for(int i=0;i+5<boxes.length;i+=6){
            float top=boxes[i+1]+boxes[i+4]*.5f;
            boolean vehicle=Math.abs(boxes[i+3]-2.05f)<.02f && Math.abs(boxes[i+5]-4.55f)<.02f && Math.abs(boxes[i+4]-1.36f)<.02f;
            if(!vehicle&&top>.65f&&boxes[i+1]-boxes[i+4]*.5f<1.6f&&Math.abs(x-boxes[i])<boxes[i+3]*.5f+.28f&&Math.abs(z-boxes[i+2])<boxes[i+5]*.5f+.28f)return false;
        }
        return true;
    }
    private static void compare(TerrainQueries query,float[] boxes,float x,float z){
        check(query.groundHeight(x,z)==Math.max(referenceHeight(boxes,x,z),TerrainQueries.boothRampHeight(x,z)),"Surface changed at "+x+","+z);
        check(query.worldClear(x,z)==referenceClear(boxes,x,z),"Obstacle changed at "+x+","+z);
    }
    private static void terrain(){
        float[] boxes=new float[6000];Random random=new Random(731);
        for(int i=0;i<boxes.length;i+=6){
            boxes[i]=random.nextFloat()*280-80;boxes[i+2]=random.nextFloat()*160-80;
            boxes[i+3]=.1f+random.nextFloat()*30;boxes[i+4]=.1f+random.nextFloat()*5;boxes[i+5]=.1f+random.nextFloat()*30;
            boxes[i+1]=random.nextFloat()*6-2;
        }
        // Include exact cutoffs, low steps, tall walls, and elevated decorations.
        float[] edge={0,.325f,0,2,.65f,2, 0,1.825f,0,2,.45f,2, -12,.15f,-5,2,.3f,4};
        System.arraycopy(edge,0,boxes,0,edge.length);
        TerrainQueries query=new TerrainQueries(boxes);
        for(int i=0;i<10000;i++)compare(query,boxes,random.nextFloat()*300-90,random.nextFloat()*180-90);
        for(int i=0;i<boxes.length;i+=6){
            compare(query,boxes,boxes[i],boxes[i+2]);
            compare(query,boxes,boxes[i]+boxes[i+3]*.5f,boxes[i+2]);
            compare(query,boxes,boxes[i]-boxes[i+3]*.5f-.28f,boxes[i+2]);
        }
        TerrainQueries empty=new TerrainQueries(new float[0]);
        check(empty.groundHeight(0,0)==0&&empty.worldClear(0,0),"Empty terrain");
        check(Math.abs(empty.groundHeight(-64.85f,53.8f)-.1275f)<.0001f,"Booth ramp midpoint");
        check(empty.groundHeight(-64.85f,53.5f)==0,"Outside booth ramp");
        TerrainQueries car=new TerrainQueries(new float[]{0,.68f,0,2.05f,1.36f,4.55f});
        check(car.worldClear(0,0),"Moving cars use live collision checks");
        // Very large bounds use the linear fallback without changing queries.
        float[] wide={0,.1f,0,2,.2f,2, 20000000,1,0,2,2,2};
        TerrainQueries fallback=new TerrainQueries(wide);
        compare(fallback,wide,0,0);compare(fallback,wide,20000000,0);
        compare(fallback,wide,100,100);
        TerrainQueries wall=new TerrainQueries(new float[]{0,1.2f,0,.15f,2.4f,2});
        check(!wall.worldClear(0,0),"Walls still block pedestrians");
    }
    private static void footprints(){
        check(VehicleFootprint.blocks(0,0,0,0,0),"Vehicle centre");
        check(VehicleFootprint.blocks(1.24f,2.49f,0,0,0),"Vehicle corner");
        check(!VehicleFootprint.blocks(1.26f,0,0,0,0),"Outside side");
        check(!VehicleFootprint.blocks(0,2.51f,0,0,0),"Outside end");
        float a=(float)Math.PI/2;
        check(VehicleFootprint.blocks(2.49f,1.24f,0,0,a),"Rotated corner");
        check(!VehicleFootprint.blocks(2.51f,0,0,0,a),"Rotated end");
        for(int i=0;i<360;i++){
            a=(float)Math.toRadians(i);
            float x=17+(float)Math.cos(a)*1.1f+(float)Math.sin(a)*2.3f;
            float z=-9+(float)Math.sin(a)*1.1f-(float)Math.cos(a)*2.3f;
            check(VehicleFootprint.blocks(x,z,17,-9,a),"Rotated footprint "+i);
        }
    }
    private static void pacing(){
        for(int refresh:new int[]{60,90,120})for(int target:new int[]{30,60}){
            FramePacer p=new FramePacer(target);int rendered=0;
            for(int i=0;i<refresh*10;i++){
                long timestamp=1_000_000_000L+Math.round(i*1e9/refresh)+(i%3-1)*150_000L;
                if(p.advance(timestamp))rendered++;
            }
            check(Math.abs(rendered-target*10)<=1,"Pacing "+target+"/"+refresh+": "+rendered);
        }
        FramePacer p=new FramePacer(30);
        check(p.advance(1_000_000_000L),"First frame");
        check(!p.advance(1_016_666_667L),"30 FPS must skip alternate 60 Hz callbacks");
        check(p.advance(2_000_000_000L),"Recover after stall");
        check(!p.advance(2_016_666_667L),"No catch-up burst after stall");
        p.setFps(60);check(p.advance(2_016_666_667L),"FPS switch resets deadline");
        p.reset();check(p.advance(2_016_666_668L),"Resume resets deadline");
    }
    public static void main(String[] args){terrain();footprints();pacing();System.out.println("PASS: terrain matches original queries at 13,000 positions; 30/60 FPS pacing, jitter, stall and resume.");}
}
