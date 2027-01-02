package ru.district.game;

import java.util.ArrayDeque;
import java.util.HashMap;
import java.util.Map;
import java.util.HashSet;
import java.util.Set;
import org.json.JSONObject;
import org.json.JSONException;

/** Bounded, sampled diagnostics. All positions come from the simulation. */
final class WorldDebug {
    static final int ACTORS=64, STRIDE=23, BOX_START=ACTORS*STRIDE+1, LENGTH=BOX_START+1+256*8;
    final float[] frame=new float[LENGTH];
    final boolean[] options={false,true,true,true,true,true,false,true,true,true,true,false,true,true,true,true,true};
    // enabled, IDs, states, police, taxi, cars, routes, collisions, stops, stalls, log, background
    float distance=35;
    boolean recording;
    private final ArrayDeque<String> events=new ArrayDeque<>(), samples=new ArrayDeque<>();
    private final Map<Integer,Integer> states=new HashMap<>();
    private final Map<Integer,Integer> reasons=new HashMap<>();
    private final Set<Integer> blocked=new HashSet<>();
    private final Map<Integer,float[]> positions=new HashMap<>();
    private long started, lastSample;
    private String latest="";
    private Set<Integer> visible=new HashSet<>();
    private void event(JSONObject e){events.addLast(e.toString());while(events.size()>512)events.removeFirst();}
    void clear(){events.clear();samples.clear();states.clear();reasons.clear();blocked.clear();positions.clear();visible.clear();latest="";started=lastSample=0;}
    void sample(long now,int fps){
        if(started==0)started=now;
        if(lastSample!=0 && now-lastSample<250)return;
        lastSample=now;
        JSONObject snapshot=new JSONObject();
        try{
            snapshot.put("elapsed_ms",now-started);
            snapshot.put("fps",fps);
            if(fps>0)snapshot.put("frame_ms_estimate",1000.0/fps);
            org.json.JSONArray actors=new org.json.JSONArray();
            Set<Integer> current=new HashSet<>();
            for(int i=0;i<Math.min(ACTORS,(int)frame[0]);i++){
                int k=1+i*STRIDE,id=(int)frame[k],state=(int)frame[k+6];
                current.add(id);
                Integer old=states.put(id,state);
                if(!visible.contains(id)){
                    JSONObject e=new JSONObject();e.put("elapsed_ms",now-started);e.put("id",id);
                    e.put("type",(int)frame[k+1]);e.put("event","visible");event(e);
                }
                if(old!=null && old!=state){
                    JSONObject e=new JSONObject();e.put("elapsed_ms",now-started);e.put("id",id);
                    e.put("from",old);e.put("state",state);e.put("type",(int)frame[k+1]);
                    event(e);
                }
                int reason=(int)frame[k+22];
                Integer previousReason=reasons.put(id,reason);
                boolean stuck=reason==2 && frame[k+10]>=3;
                if(stuck && blocked.add(id) || !stuck && blocked.remove(id)){
                    JSONObject e=new JSONObject();e.put("elapsed_ms",now-started);e.put("id",id);
                    e.put("type",(int)frame[k+1]);e.put("event",stuck?"blocked":"unblocked");event(e);
                }else if(previousReason!=null && previousReason!=reason && reason!=0){
                    JSONObject e=new JSONObject();e.put("elapsed_ms",now-started);e.put("id",id);
                    e.put("type",(int)frame[k+1]);e.put("event","stop_reason");e.put("reason",reason);event(e);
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
                a.put("route",route);a.put("driver", (int)frame[k+21]);
                a.put("stop_reason",(int)frame[k+22]);actors.put(a);
            }
            for(int id:visible)if(!current.contains(id)){
                JSONObject e=new JSONObject();e.put("elapsed_ms",now-started);e.put("id",id);
                e.put("event","not_visible");event(e);states.remove(id);positions.remove(id);reasons.remove(id);blocked.remove(id);
            }
            visible=current;
            snapshot.put("actors",actors);
            int walkers=0,moving=0,vehicles=0,driving=0;
            for(int i=0;i<(int)frame[0];i++){
                int k=1+i*STRIDE,t=(int)frame[k+1];
                if(t==0){walkers++;if(frame[k+5]>.1f)moving++;}
                if(t==3||t==4||t==5){vehicles++;if(frame[k+5]>.5f)driving++;}
            }
            snapshot.put("pedestrians",walkers);snapshot.put("moving_pedestrians",moving);
            snapshot.put("vehicles",vehicles);snapshot.put("moving_vehicles",driving);
            latest=snapshot.toString();
            if(recording || options[11]){
                samples.addLast(latest);
                while(samples.size()>240)samples.removeFirst();
            }
        }catch(JSONException ignored){}
    }
    String eventText(){return String.join("\n",events);}
    String filteredEvents(int type,String id){
        StringBuilder b=new StringBuilder();
        for(String event:events)try{
            JSONObject e=new JSONObject(event);int n=e.getInt("id");
            int t=e.optInt("type",-1);int category=t==1||t==2||t==5?2:t==3?3:t==4?4:1;
            boolean match=type==0 || type==category || type==5 && (e.optString("event").equals("blocked") || e.optString("event").equals("unblocked"));
            if(match&&(id.isEmpty()||id.equals(Integer.toString(n))))b.append(event).append('\n');
        }catch(JSONException ignored){}
        return b.toString();
    }
    String sampleText(){return samples.isEmpty()?latest:String.join("\n",samples);}
    String[] splitSamples(){
        StringBuilder npc=new StringBuilder(),vehicles=new StringBuilder(),police=new StringBuilder();
        StringBuilder performance=new StringBuilder("elapsed_ms,fps,frame_ms_estimate\n");
        for(String line:sampleText().split("\n"))try{
            JSONObject sample=new JSONObject(line);
            long time=sample.getLong("elapsed_ms");
            performance.append(time).append(',').append(sample.optInt("fps")).append(',')
                .append(sample.optDouble("frame_ms_estimate",0)).append('\n');
            org.json.JSONArray actors=sample.getJSONArray("actors");
            for(int i=0;i<actors.length();i++){
                JSONObject a=actors.getJSONObject(i);
                JSONObject row=new JSONObject();row.put("elapsed_ms",time);row.put("object",a);
                int type=a.getInt("type");
                (type==1||type==2?police:type==3||type==4||type==5?vehicles:npc).append(row).append('\n');
            }
        }catch(JSONException ignored){}
        return new String[]{npc.toString(),vehicles.toString(),police.toString(),performance.toString()};
    }
    int eventCount(){return events.size();}
}
