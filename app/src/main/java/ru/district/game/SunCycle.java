package ru.district.game;

/** Solar lighting for the accelerated day clock. All outputs are in [0,1]. */
final class SunCycle {
    private SunCycle() {}
    static float angle(float day, int mode) {
        float t=mode==1?.5f:mode==2?0f:day;
        return (t-.25f)*2f*(float)Math.PI;
    }
    private static float smooth(float lo,float hi,float v) {
        float x=Math.max(0f,Math.min(1f,(v-lo)/(hi-lo)));
        return x*x*(3f-2f*x);
    }
    static float daylight(float day,int mode) {
        return smooth(-.12f,.65f,(float)Math.sin(angle(day,mode)));
    }
    static float direct(float day,int mode) {
        float altitude=(float)Math.sin(angle(day,mode));
        return smooth(0f,.19f,altitude)*Math.max(0f,altitude);
    }
    static float warmth(float day,int mode) {
        return 1f-smooth(.06f,.68f,(float)Math.sin(angle(day,mode)));
    }
    // Keep silhouettes and unlit surfaces readable at night, including in bad weather.
    static float outdoorAmbient(float daylight,float cloud) {
        return 3000f+20500f*Math.max(0f,Math.min(1f,daylight))*Math.max(0f,Math.min(1f,cloud));
    }
    static float aperture(float daylight) {
        return 7.1f+3.9f*Math.max(0f,Math.min(1f,daylight*3f));
    }
    static float shutterDenominator(float daylight) {
        return 65f+60f*Math.max(0f,Math.min(1f,daylight*3f));
    }
}
