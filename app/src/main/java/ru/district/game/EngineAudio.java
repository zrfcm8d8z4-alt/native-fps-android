package ru.district.game;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
final class EngineAudio {
    private final AudioTrack[] tracks=new AudioTrack[6];
    private int active=-1;
    private float volume=1f;
    void setVolume(float value){volume=Math.max(0f,Math.min(1f,value));}
    private static final int RATE=22050;
    private static final int[] BASE={46,53,60,42,66,49};
    private AudioTrack create(int car){
        AudioTrack t=null;
        try{
            short[] samples=new short[RATE];
            for(int i=0;i<RATE;i++){
                double p=2*Math.PI*BASE[car]*i/RATE;
                double pulse=Math.sin(p)+(.25+.07*car)*Math.sin(2*p)+(.13+.04*(car%3))*Math.sin(3*p)+.12*Math.sin(5*p)+.07*Math.sin(2*Math.PI*(BASE[car]+3)*i/RATE);
                samples[i]=(short)(pulse*3000);
            }
            t=new AudioTrack.Builder().setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build()).setAudioFormat(new AudioFormat.Builder().setSampleRate(RATE).setEncoding(AudioFormat.ENCODING_PCM_16BIT).setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build()).setBufferSizeInBytes(RATE*2).setTransferMode(AudioTrack.MODE_STATIC).build();
            if(t.getState()!=AudioTrack.STATE_INITIALIZED||t.write(samples,0,samples.length)!=samples.length||t.setLoopPoints(0,samples.length,-1)!=0){t.release();return null;}
            return t;
        }catch(Exception e){if(t!=null)t.release();return null;}
    }
    void update(boolean enabled,float speed,float throttle){update(enabled,speed,throttle,0);}
    void update(boolean enabled,float speed,float throttle,int car){
        car=Math.max(0,Math.min(5,car));
        try{
            if(active>=0&&(!enabled||active!=car)){tracks[active].pause();active=-1;}
            if(!enabled)return;
            if(tracks[car]==null)tracks[car]=create(car);
            AudioTrack t=tracks[car];if(t==null)return;
            speed=Math.abs(speed);
            int gear=Math.min(4,(int)(speed/18));
            float rpm=800+speed/(gear+1)*(82+car*5)+Math.max(0,throttle)*(450+car*55);
            t.setPlaybackRate((int)(RATE*Math.min(2.7f,Math.max(.7f,rpm/1400f))));
            t.setVolume(volume*(.18f+Math.max(0,throttle)*.17f));
            if(active!=car){t.play();active=car;}
        }catch(Exception e){close();}
    }
    void close(){for(int i=0;i<tracks.length;i++){if(tracks[i]!=null){tracks[i].release();tracks[i]=null;}}active=-1;}
}
