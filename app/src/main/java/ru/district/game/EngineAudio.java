package ru.district.game;

import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.util.Log;

final class EngineAudio {
    private static final int RATE=24000;
    private volatile boolean running, enabled;
    private volatile float speed, throttle, volume=1;
    private volatile int car;
    private Thread worker;
    void setVolume(float v){volume=Math.max(0,Math.min(1,v));}
    void update(boolean on,float velocity,float gas){update(on,velocity,gas,0);}
    void update(boolean on,float velocity,float gas,int model){
        speed=Math.abs(velocity);throttle=Math.abs(gas);car=Math.max(0,Math.min(5,model));enabled=on;
        if(on && worker==null){
            running=true;
            worker=new Thread(this::stream,"DistrictEngine");worker.start();
        }
    }
    private void stream(){
        AudioTrack track=null;
        try{
            int min=AudioTrack.getMinBufferSize(RATE,AudioFormat.CHANNEL_OUT_MONO,AudioFormat.ENCODING_PCM_16BIT);
            track=new AudioTrack(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
                .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build(),
                new AudioFormat.Builder().setSampleRate(RATE).setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                .setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build(),
                Math.max(min,4096),AudioTrack.MODE_STREAM,android.media.AudioManager.AUDIO_SESSION_ID_GENERATE);
            short[] buf=new short[512];double phase=0;float amp=0;track.play();
            while(running){
                int gear=Math.min(4,(int)(speed/18));
                double hz=32+car*2.8+speed/(gear+1)*1.5+throttle*15;
                float target=enabled?volume*(.34f+.20f*throttle):0;
                for(int i=0;i<buf.length;i++){
                    amp+=(target-amp)*.008f;phase+=2*Math.PI*hz/RATE;
                    if(phase>Math.PI*2)phase-=Math.PI*2;
                    double wave=Math.sin(phase)+.36*Math.sin(2*phase)+.19*Math.sin(3*phase)+.09*Math.sin(6*phase);
                    buf[i]=(short)(wave*amp*9000);
                }
                if(track.write(buf,0,buf.length)<0)break;
            }
        }catch(Exception e){Log.w("District","Engine audio",e);}
        finally{if(track!=null){try{track.stop();}catch(Exception ignored){}track.release();}worker=null;}
    }
    void close(){running=false;enabled=false;Thread t=worker;if(t!=null){try{t.join(500);}catch(InterruptedException e){Thread.currentThread().interrupt();}}}
}
