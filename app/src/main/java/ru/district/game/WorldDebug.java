package ru.district.game;

import java.util.ArrayDeque;
import java.util.HashMap;
import java.util.Map;
import org.json.JSONObject;
import org.json.JSONException;

/** Bounded, sampled diagnostics. All positions come from the simulation. */
final class WorldDebug {
    static final int ACTORS=64, STRIDE=21, BOX_START=ACTORS*STRIDE+1, LENGTH=BOX_START+1+256*6;
    final float[] frame=new float[LENGTH];
    final boolean[] options={false,true,true,true,true,true,false,true,true,true,true,false};
    // enabled, IDs, states, police, taxi, cars, routes, collisions, stops, stalls, log, background
    float distance=35;
    boolean recording;
    private final ArrayDeque<String> events=new ArrayDeque<>(), samples=new ArrayDeque<>();
    private final Map<Integer,Integer> states=new HashMap<>();
    private final Map<Integer,float[]> positions=new HashMap<>();
    private long started, lastSample;
    void clear(){events.clear();samples.clear();states.clear();positions.clear();started=lastSample=0;}
    void sample(long now){
        if(started==0)started=now;
        if(lastSample!=0 && now-lastSample<250)return;
        lastSample=now;
        JSONObject snapshot=new JSONObject();
        try{
            snapshot.put("elapsed_ms",now-started);
            org.json.JSONArray actors=new org.json.JSONArray();
            for(int i=0;i<Math.min(ACTORS,(int)frame[0]);i++){
                int k=1+i*STRIDE,id=(int)frame[k],state=(int)frame[k+6];
                Integer old=states.put(id,state);
                if(old!=null && old!=state){
                    JSONObject e=new JSONObject();e.put("elapsed_ms",now-started);e.put("id",id);
                    e.put("from",old);e.put("state",state);e.put("type",(int)frame[k+1]);
                    events.addLast(e.toString());while(events.size()>512)events.removeFirst();
                }
                float[] previous=positions.put(id,new float[]{frame[k+2],frame[k+3],now});
                if(previous!=null && now>previous[2]){
                    frame[k+5]=(float)(Math.hypot(frame[k+2]-previous[0],frame[k+3]-previous[1])*1000/(now-previous[2]));
                }
                JSONObject a=new JSONObject();
                String[] keys={"id","type","x","z","yaw","speed_mps","state","car","goal_x","goal_z","stalled_s","attempts"};
                for(int j=0;j<keys.length;j++)a.put(keys[j],(double)frame[k+j]);
                org.json.JSONArray route=new org.json.JSONArray();
                for(int j=0;j<(int)frame[k+12] && j<4;j++)route.put(new org.json.JSONArray().put((double)frame[k+13+2*j]).put((double)frame[k+14+2*j]));
                a.put("route",route);actors.put(a);
            }
            snapshot.put("actors",actors);
            int walkers=0,moving=0,vehicles=0,driving=0;
            for(int i=0;i<(int)frame[0];i++){
                int k=1+i*STRIDE,t=(int)frame[k+1];
                if(t==0){walkers++;if(frame[k+5]>.1f)moving++;}
                if(t==3||t==4){vehicles++;if(frame[k+5]>.5f)driving++;}
            }
            snapshot.put("pedestrians",walkers);snapshot.put("moving_pedestrians",moving);
            snapshot.put("vehicles",vehicles);snapshot.put("moving_vehicles",driving);
            if(recording || options[11]){
                samples.addLast(snapshot.toString());
                while(samples.size()>240)samples.removeFirst();
            }
        }catch(JSONException ignored){}
    }
    String eventText(){return String.join("\n",events);}
    String filteredEvents(int type,String id){
        StringBuilder b=new StringBuilder();
        for(String event:events)try{
            JSONObject e=new JSONObject(event);int n=e.getInt("id");
            int t=e.optInt("type",-1);int category=t==1||t==2?2:t==3||t==4?3:1;
            if((type==0||type==category)&&(id.isEmpty()||id.equals(Integer.toString(n))))b.append(event).append('\n');
        }catch(JSONException ignored){}
        return b.toString();
    }
    String sampleText(){return String.join("\n",samples);}
    int eventCount(){return events.size();}
}
