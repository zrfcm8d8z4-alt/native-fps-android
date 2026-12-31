package ru.district.game;
import android.media.AudioTrack;
import java.util.function.BooleanSupplier;
public final class EngineAudioChecks {
    private static void waitFor(BooleanSupplier condition,String name)throws Exception{
        long end=System.nanoTime()+3_000_000_000L;
        while(!condition.getAsBoolean()){
            if(System.nanoTime()>=end)throw new AssertionError(name);
            Thread.sleep(5);
        }
    }
    private static void check(boolean ok,String name){if(!ok)throw new AssertionError(name);}
    public static void main(String[] args)throws Exception{
        EngineAudio audio=new EngineAudio();
        audio.update(false,0,0);
        Thread.sleep(30);check(AudioTrack.opened.get()==0,"No track while stopped");
        audio.update(true,20,.5f);
        waitFor(()->AudioTrack.writes.get()>0,"Playback starts");
        audio.update(false,0,0);
        waitFor(()->AudioTrack.released.get()==AudioTrack.opened.get(),"Stop releases track");
        int writes=AudioTrack.writes.get();Thread.sleep(30);
        check(AudioTrack.writes.get()==writes,"No silent processing after stop");
        audio.setVolume(0);audio.update(true,10,0);
        Thread.sleep(30);check(AudioTrack.writes.get()==writes,"Mute avoids processing");
        audio.setVolume(1);
        waitFor(()->AudioTrack.writes.get()>writes,"Unmute resumes");
        audio.setVolume(0);
        waitFor(()->AudioTrack.released.get()==AudioTrack.opened.get(),"Mute releases track");
        audio.close();
        audio.update(true,10,1);Thread.sleep(30);
        check(AudioTrack.released.get()==AudioTrack.opened.get(),"Close releases track");
        System.out.println("PASS: engine audio start, stop, mute, resume and close");
    }
}
