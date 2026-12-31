package android.media;
import java.util.concurrent.atomic.AtomicInteger;
public class AudioTrack {
    public static final int MODE_STREAM=1;
    public static final AtomicInteger opened=new AtomicInteger(),released=new AtomicInteger(),writes=new AtomicInteger();
    public static int getMinBufferSize(int a,int b,int c){return 4096;}
    public AudioTrack(AudioAttributes a,AudioFormat f,int n,int mode,int session){opened.incrementAndGet();}
    public void play(){}
    public int write(short[] b,int offset,int size){
        writes.incrementAndGet();
        try{Thread.sleep(5);}catch(InterruptedException e){Thread.currentThread().interrupt();return -1;}
        return size;
    }
    public void stop(){}
    public void release(){released.incrementAndGet();}
}
