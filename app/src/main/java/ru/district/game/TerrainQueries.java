package ru.district.game;

import java.util.Arrays;

/** Immutable spatial indexes for static terrain and pedestrian obstacles. */
final class TerrainQueries {
    private static final float CELL=16f, CLEARANCE=.28f;
    private final RectIndex surfaces,obstacles;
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
        surfaces=new RectIndex(Arrays.copyOf(floors,f),0);
        obstacles=new RectIndex(Arrays.copyOf(walls,w),CLEARANCE);
    }
    private static int cell(float x){return (int)Math.floor(x/CELL);}
    private static final class RectIndex {
        final float[] boxes;
        final int ox,oz,nx,nz;
        final int[] offsets,entries;
        RectIndex(float[] boxes,float pad){
            this.boxes=boxes;
            if(boxes.length==0){ox=oz=nx=nz=0;offsets=new int[]{0};entries=new int[0];return;}
            int lx=Integer.MAX_VALUE,lz=Integer.MAX_VALUE,hx=Integer.MIN_VALUE,hz=Integer.MIN_VALUE;
            for(int i=0;i<boxes.length;i+=6){
                lx=Math.min(lx,cell(boxes[i]-boxes[i+3]*.5f-pad-.001f));
                hx=Math.max(hx,cell(boxes[i]+boxes[i+3]*.5f+pad+.001f));
                lz=Math.min(lz,cell(boxes[i+2]-boxes[i+5]*.5f-pad-.001f));
                hz=Math.max(hz,cell(boxes[i+2]+boxes[i+5]*.5f+pad+.001f));
            }
            long width=(long)hx-lx+1,depth=(long)hz-lz+1;
            ox=lx;oz=lz;
            // Keep a correct linear fallback for unusually large input extents.
            if(width<=0||depth<=0||width>1000000||depth>1000000||width*depth>1000000){nx=nz=0;offsets=null;entries=null;return;}
            nx=(int)width;nz=(int)depth;
            int[] starts=new int[nx*nz+1];
            for(int i=0;i<boxes.length;i+=6){
                int x0=cell(boxes[i]-boxes[i+3]*.5f-pad-.001f)-ox,x1=cell(boxes[i]+boxes[i+3]*.5f+pad+.001f)-ox;
                int z0=cell(boxes[i+2]-boxes[i+5]*.5f-pad-.001f)-oz,z1=cell(boxes[i+2]+boxes[i+5]*.5f+pad+.001f)-oz;
                for(int z=z0;z<=z1;z++)for(int x=x0;x<=x1;x++)starts[z*nx+x+1]++;
            }
            for(int i=1;i<starts.length;i++)starts[i]+=starts[i-1];
            offsets=starts;entries=new int[starts[starts.length-1]];
            int[] cursor=starts.clone();
            for(int i=0;i<boxes.length;i+=6){
                int x0=cell(boxes[i]-boxes[i+3]*.5f-pad-.001f)-ox,x1=cell(boxes[i]+boxes[i+3]*.5f+pad+.001f)-ox;
                int z0=cell(boxes[i+2]-boxes[i+5]*.5f-pad-.001f)-oz,z1=cell(boxes[i+2]+boxes[i+5]*.5f+pad+.001f)-oz;
                for(int z=z0;z<=z1;z++)for(int x=x0;x<=x1;x++)entries[cursor[z*nx+x]++]=i;
            }
        }
        int locate(float x,float z){
            if(offsets==null)return -2;
            if(!Float.isFinite(x)||!Float.isFinite(z))return -1;
            long ix=(long)cell(x)-ox,iz=(long)cell(z)-oz;
            if(ix<0||iz<0||ix>=nx||iz>=nz)return -1;
            return (int)(iz*nx+ix);
        }
        int begin(int cell){return cell==-2?0:cell<0?0:offsets[cell];}
        int end(int cell){return cell==-2?boxes.length/6:cell<0?0:offsets[cell+1];}
        int box(int entry){return entries==null?entry*6:entries[entry];}
    }
    static float boothRampHeight(float x,float z) {
        if(x < -65.85f || x > -63.75f || z < 53.65f || z > 53.95f)return 0;
        float t=Math.max(0,Math.min(1,(z-53.65f)/.30f));
        return .015f+(.24f-.015f)*t;
    }
    float groundHeight(float x,float z) {
        float h=boothRampHeight(x,z);int cell=surfaces.locate(x,z);float[] b=surfaces.boxes;
        for(int k=surfaces.begin(cell),end=surfaces.end(cell);k<end;k++){
            int i=surfaces.box(k);
            if(Math.abs(x-b[i])<=b[i+3]*.5f && Math.abs(z-b[i+2])<=b[i+5]*.5f)
                h=Math.max(h,b[i+1]+b[i+4]*.5f);
        }
        return h;
    }
    boolean worldClear(float x,float z) {
        int cell=obstacles.locate(x,z);float[] b=obstacles.boxes;
        for(int k=obstacles.begin(cell),end=obstacles.end(cell);k<end;k++){
            int i=obstacles.box(k);
            if(Math.abs(x-b[i])<b[i+3]*.5f+CLEARANCE && Math.abs(z-b[i+2])<b[i+5]*.5f+CLEARANCE)return false;
        }
        return true;
    }
}
