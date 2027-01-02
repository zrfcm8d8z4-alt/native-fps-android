package ru.district.game;

import org.json.JSONObject;
import org.junit.Test;
import static org.junit.Assert.*;

public final class WorldDebugTest {
    private static void actor(WorldDebug d,int index,int id,int type,int state,float x,float stopped,int reason){
        int k=1+index*WorldDebug.STRIDE;
        d.frame[k]=id;d.frame[k+1]=type;d.frame[k+2]=x;d.frame[k+3]=0;
        d.frame[k+6]=state;d.frame[k+7]=-1;d.frame[k+10]=stopped;d.frame[k+22]=reason;
    }
    @Test public void actualMovementAndTransitionsAreRecordedOnce() throws Exception {
        WorldDebug d=new WorldDebug();d.options[11]=true;
        d.frame[0]=2;
        actor(d,0,503,0,WorldDebugLabels.WALK,0,0,0);
        actor(d,1,410,4,WorldDebugLabels.PARKING,5,0,0);
        d.sample(1000,30,0,0);
        actor(d,0,503,0,WorldDebugLabels.WAIT,0,4,5);
        actor(d,1,410,4,WorldDebugLabels.PARKING,6,0,0);
        d.sample(1250,30,0,0);
        d.sample(1500,30,0,0);
        String events=d.eventText(false);
        assertEquals(1,events.split("\"event\":\"blocked\"",-1).length-1);
        assertTrue(d.filteredEvents(5,"503").contains("blocked"));
        assertFalse(d.filteredEvents(5,"410").contains("blocked"));
        JSONObject snapshot=new JSONObject(d.sampleText(true).split("\n")[1]);
        assertEquals(1,snapshot.getInt("vehicles"));
        assertEquals(1,snapshot.getInt("pedestrians"));
        assertTrue(snapshot.getJSONArray("actors").getJSONObject(0).isNull("goal_x"));
        assertEquals(4.0,snapshot.getJSONArray("actors").getJSONObject(1).getDouble("speed_mps"),.001);
        actor(d,0,503,0,WorldDebugLabels.WALK,1,0,0);d.sample(1750,30,0,0);
        assertTrue(d.eventText(false).contains("unblocked"));
    }
    @Test public void manualRecordingAndBackgroundAreIndependent() throws Exception {
        WorldDebug d=new WorldDebug();d.frame[0]=1;
        actor(d,0,300,1,WorldDebugLabels.PATROL,0,0,0);
        d.sample(1000,25,0,0);assertTrue(d.sampleText(true).isEmpty());
        d.startRecording();d.sample(1250,25,0,0);d.stopRecording();
        d.options[11]=true;d.sample(1500,25,0,0);
        assertEquals(1,d.sampleText(false).split("\n").length);
        assertEquals(1,d.sampleText(true).split("\n").length);
        String[] parts=d.splitSamples(false);
        assertTrue(parts[2].contains("300"));assertFalse(parts[3].isEmpty());
        d.clearBackground();assertTrue(d.sampleText(true).isEmpty());
    }
}
