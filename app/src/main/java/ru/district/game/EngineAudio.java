package ru.district.game;

import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;

final class EngineAudio {
    private AudioTrack track;
    private boolean playing;
    EngineAudio() {
        try {
            int rate=22050;
            short[] samples=new short[rate];
            for(int i=0;i<rate;i++){
                double phase=2*Math.PI*50*i/rate;
                double pulse=Math.sin(phase)+.45*Math.sin(2*phase)+.22*Math.sin(4*phase);
                samples[i]=(short)(pulse*3300);
            }
            track=new AudioTrack.Builder()
                .setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
                .setAudioFormat(new AudioFormat.Builder().setSampleRate(rate).setEncoding(AudioFormat.ENCODING_PCM_16BIT).setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build())
                .setBufferSizeInBytes(rate*2).setTransferMode(AudioTrack.MODE_STATIC).build();
            track.write(samples,0,samples.length);
            track.setLoopPoints(0,samples.length,-1);
        } catch(Exception e){close();}
    }
    void update(boolean enabled,float speed,float throttle){
        if(track==null)return;
        try{
            if(!enabled){if(playing)track.pause();playing=false;return;}
            int gear=Math.min(3,(int)(speed/18));
            float rpm=850+speed/(gear+1)*95+Math.max(0,throttle)*500;
            track.setPlaybackRate((int)(22050*Math.min(2.7f,Math.max(.7f,rpm/1400f))));
            track.setVolume(.20f+Math.max(0,throttle)*.16f);
            if(!playing){track.play();playing=true;}
        }catch(Exception e){close();}
    }
    void close(){if(track!=null){track.release();track=null;}playing=false;}
}
