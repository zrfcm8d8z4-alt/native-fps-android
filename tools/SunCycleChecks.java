package ru.district.game;

public final class SunCycleChecks {
    private static void check(boolean value,String message) {
        if(!value)throw new AssertionError(message);
    }
    public static void main(String[] args) {
        check(SunCycle.daylight(.5f,0)>.99f,"noon");
        check(SunCycle.daylight(0f,0)==0f,"midnight");
        check(SunCycle.direct(.25f,0)<.001f,"sunrise");
        check(SunCycle.warmth(.25f,0)>SunCycle.warmth(.5f,0),"warm horizon");
        check(SunCycle.daylight(0f,1)>.99f && SunCycle.daylight(.5f,2)==0f,"fixed time");
        for(int i=0;i<=1000;i++){
            float t=i/1000f;
            float d=SunCycle.daylight(t,0),s=SunCycle.direct(t,0);
            check(d>=0&&d<=1&&s>=0&&s<=1.00001f,"range");
        }
        check(Math.abs(SunCycle.daylight(0,0)-SunCycle.daylight(1,0))<.001f,"cycle");
        check(SunCycle.outdoorAmbient(0,1)==3000 && SunCycle.outdoorAmbient(0,.46f)==3000,"night floor");
        check(SunCycle.outdoorAmbient(1,1)==23500,"day ambient");
        check(SunCycle.outdoorAmbient(1,.46f)<SunCycle.outdoorAmbient(1,1),"clouds");
        check(SunCycle.aperture(1)==11f && SunCycle.shutterDenominator(1)==125f,"day exposure");
        for(int i=1;i<=100;i++){
            float d=i/100f,prev=(i-1)/100f;
            check(SunCycle.outdoorAmbient(d,.46f)>=SunCycle.outdoorAmbient(prev,.46f),"ambient continuity");
            check(SunCycle.aperture(d)>=SunCycle.aperture(prev),"exposure continuity");
        }
    }
}
