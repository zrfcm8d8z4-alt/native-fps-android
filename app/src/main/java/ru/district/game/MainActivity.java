package ru.district.game;

import android.app.Activity;
import android.app.AlertDialog;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.graphics.*;
import android.opengl.Matrix;
import android.view.*;
import android.widget.*;
import com.google.android.filament.*;
import com.google.android.filament.Camera;
import com.google.android.filament.android.UiHelper;
import com.google.android.filament.gltfio.*;
import com.google.android.filament.utils.KTX1Loader;
import com.google.android.filament.utils.Utils;
import java.io.*;
import java.nio.*;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Locale;

public final class MainActivity extends Activity {
    private static final String GAME_VERSION="0.7.85";
    static { System.loadLibrary("district"); }
    private static native long nativeCreate(float[] boxes);
    private static native void nativeWorldDebug(long handle,float[] frame,float focusX,float focusZ,float[] pedestrians,boolean collisions,float radius);
    private final WorldDebug worldDebug=new WorldDebug();
    private long nextDebugSample;
    private void updateWorldDebug(){
        if(!worldDebug.options[0] && !worldDebug.options[11] && !worldDebug.recording)return;
        long now=android.os.SystemClock.elapsedRealtime();
        if(now<nextDebugSample)return;
        nextDebugSample=now+250;
        for(int i=0;i<4;i++){
            int k=i*10;java.util.ArrayList<float[]> route=pavementRoute(i%2==0?-1:1);
            int next=routeIndex[i]+routeDirection[i],goal=walkDestination[i];
            boolean valid=routeIndex[i]>=0 && next>=0 && next<route.size() && goal>=0 && goal<route.size();
            pedestrianDebug[k]=(float)Math.toRadians(npcVisualYaw[i]);pedestrianDebug[k+1]=npcSpeed[i];
            pedestrianDebug[k+2]=npcDebugState[i];pedestrianDebug[k+3]=valid?route.get(goal)[0]:0;
            pedestrianDebug[k+4]=valid?route.get(goal)[1]:0;pedestrianDebug[k+5]=pedestrianRecovery[i].stationary;
            pedestrianDebug[k+6]=pedestrianRecovery[i].attempts;pedestrianDebug[k+7]=pedestrianRecovery[i].reason;
            pedestrianDebug[k+8]=valid?route.get(next)[0]:npcX[i];pedestrianDebug[k+9]=valid?route.get(next)[1]:npcZ[i];
        }
        float focusX=freeCam?freeX:gameState[0],focusZ=freeCam?freeZ:gameState[1];
        nativeWorldDebug(nativeGame,worldDebug.frame,focusX,focusZ,pedestrianDebug,
            worldDebug.options[0] && worldDebug.options[7],worldDebug.distance);
        worldDebug.sample(now,fps,focusX,focusZ);
        if(worldDebug.recordingFull){worldDebug.recordingFull=false;saveMessage="Запись остановлена по лимиту";saveMessageTime=4;}
    }

    private static native boolean nativeStationAnswer(long handle,int answer);
    private static native boolean nativeVehicleService(long handle,int command);
    private static native int nativePrepareDriverExit(long handle,int car);
    private static native boolean nativeDriverExitReady(long handle,int car);
    private static native boolean nativeTaxi(long handle,int command,float x,float z);
    private static native int nativeTaxiEstimate(long handle,float x,float z);
    private static native int nativeTaxiQuote(long handle,int command,float x,float z);
    private static native boolean nativeCheat(long handle,int action,int value);
    private static native boolean nativeGrab(long handle,int action,float ox,float oy,float oz,float dx,float dy,float dz);
    private static native float[] nativeTeleport(long handle,float x,float z,float yaw,boolean apply);
    private static native void nativePopulation(long handle,int traffic,int pedestrians);
    private static native void nativePedestrians(long handle,float[] xs,float[] zs);
    private static native void nativeStep(long handle,float dt,float x,float y,float lookX,float lookY,boolean sprint,boolean third,boolean enter,int flags,float[] output);
    private static native void nativeDestroy(long handle);
    private static native void nativeShoot(long handle);
    private static native float[] nativeSnapshot(long handle);
    private static native boolean nativeRestore(long handle,float[] data);

    private Engine engine;
    private Renderer renderer;
    private com.google.android.filament.View view;
    private Scene scene;
    private Camera camera;
    private SwapChain swapChain;
    private UiHelper uiHelper;
    private AssetLoader assetLoader;
    private ResourceLoader resourceLoader;
    private UbershaderProvider materialProvider;
    private FilamentAsset asset, detailedPlayer;
    private final ArrayList<FilamentAsset> extraAssets=new ArrayList<>();
    private Animator playerAnimator;
    private float[] playerCenter,playerHalf;
    private float playerScale=1f;
    private IndirectLight ibl;
    private ColorGrading colorGrading;
    private Skybox sky, nightSky;
    private Texture iblCubemap, skyCubemap;
    private boolean nightVisible=false;
    private int cameraEntity, sunEntity;
    private int yardBarrier,chiefKeys,lockerDoor,inspectorUniform,dpsIdCard; private boolean lockerOpen,staffDoorOpen; private int staffDoor;
    private final int[] yardVehicles=new int[2];
    private int policeCar, wetPatches, snowBanks, nightWindows;
    private final int[] spawnedEntities=new int[6],spawnedColor=new int[6];
    private final ArrayList<ArrayList<MaterialInstance>> spawnedPaints=new ArrayList<>();
    private final ArrayList<ArrayList<MaterialInstance>> cityPaints=new ArrayList<>();
    private final ArrayList<ArrayList<MaterialInstance>> trafficPaints=new ArrayList<>();
    private final int[] trafficColors=new int[3];
    private final int[] cityColors=new int[3];
    private final int[][] yardBeacon=new int[2][2],yardLights=new int[2][2];
    private final int[] trafficCars=new int[3];
    private final int[] carEntities=new int[6],glassEntities=new int[6],shardEntities=new int[6],dustEntities=new int[6];
    private final boolean[] brokenCars=new boolean[6], brokenRear=new boolean[6];
    private final float[] initialCarX={9.4f,-9.4f,9.4f,-9.4f,9.4f,-9.4f},initialCarZ={32,26,18,12,-1,39};
    private final float[] carDirtDistance=new float[6];
    private final float[] lastCarPose=new float[18];
    private int lastHeadlight=-1,lastFlashlight=-1;
    private final int[] driverDoors=new int[18];
    private final float[][] driverDoorRest=new float[18][16];
    private float vehicleTransition=0;
    private float boardingStartX,boardingStartZ;
    private final float[] boardingCamera=new float[6];
    private static float smoothBoard(float t){t=Math.max(0f,Math.min(1f,t));return t*t*(3f-2f*t);}
    private int transitionCar=-1,transitionSeat=0;
    private int pendingBoardCar=-1;
    private float pendingBoardTime=0;
    private final int[][] otherDoors=new int[18][3];
    private final float[][][] otherDoorRest=new float[18][3][16];
    private boolean transitionEntering=false,transitionApplied=false;
    private final ArrayList<Integer> brokenWindowEntities=new ArrayList<>();
    private final int[] footprints=new int[20];
    private final float[] footprintAge=new float[20];
    private int footprintCursor=0;
    private float lastFootWalk=0,lightClock=0;
    private int weather=0, weatherChoice=0, timeChoice=0, headlight=0;
    private boolean flashlight=false, wetVisible=false;
    private int flashlightEntity,headlightEntity,headlightRightEntity,policeHeadlight,beaconRed,beaconBlue,inspectorEntity,redMesh,blueMesh;
    private android.media.MediaPlayer ambience, music;
    private boolean ambienceReady=false;
    private float musicVolume(){return masterVolume()*getPreferences(0).getInt("volume_music",10)/100f;}
    private void updateMusicVolume(){if(music!=null){float v=musicVolume();music.setVolume(v,v);}}
    private void initMusic(){if(music!=null)return;try(android.content.res.AssetFileDescriptor fd=getAssets().openFd("background_music1.mp3")){music=new android.media.MediaPlayer();music.setDataSource(fd.getFileDescriptor(),fd.getStartOffset(),fd.getLength());music.setLooping(true);updateMusicVolume();music.setOnPreparedListener(p->{if(music==p&&resumed)p.start();});music.prepareAsync();}catch(Exception e){if(music!=null){music.release();music=null;}}}
    private void resumeMusic(){if(music==null){initMusic();return;}try{music.start();}catch(IllegalStateException ignored){}}
    private void pauseMusic(){if(music!=null)try{if(music.isPlaying())music.pause();}catch(IllegalStateException ignored){}}
    private float masterVolume(){return getPreferences(0).getInt("volume_master",100)/100f;}
    private float voiceVolume(){return masterVolume()*getPreferences(0).getInt("volume_voice",10)/100f;}
    private float weatherVolume(){return masterVolume()*getPreferences(0).getInt("volume_weather",70)/100f;}
    private void showSoundSettings(){
        android.widget.LinearLayout panel=new android.widget.LinearLayout(this);panel.setOrientation(1);panel.setPadding(24,16,24,16);
        String[] names={"Общая громкость","Голоса NPC","Звуки погоды","Громкость музыки"};String[] keys={"volume_master","volume_voice","volume_weather","volume_music"};int[] defaults={100,10,70,10};
        for(int i=0;i<keys.length;i++){final String key=keys[i],name=names[i];int v=getPreferences(0).getInt(key,defaults[i]);android.widget.TextView label=new android.widget.TextView(this);label.setText(name+" • "+v+"%");panel.addView(label);android.widget.SeekBar bar=new android.widget.SeekBar(this);bar.setMax(100);bar.setProgress(v);panel.addView(bar);bar.setOnSeekBarChangeListener(new android.widget.SeekBar.OnSeekBarChangeListener(){public void onProgressChanged(android.widget.SeekBar b,int p,boolean u){getPreferences(0).edit().putInt(key,p).apply();label.setText(name+" • "+p+"%");if(ambience!=null)ambience.setVolume(.45f*weatherVolume(),.45f*weatherVolume());updateMusicVolume();if(hornTrack!=null)hornTrack.setVolume(masterVolume()*.35f);if(starterPool!=null&&starterStream!=0)starterPool.setVolume(starterStream,masterVolume(),masterVolume());}public void onStartTrackingTouch(android.widget.SeekBar b){}public void onStopTrackingTouch(android.widget.SeekBar b){}});}
        new AlertDialog.Builder(this).setTitle("Звук").setView(panel).setNeutralButton("По умолчанию",(d,w)->{getPreferences(0).edit().putInt("volume_master",100).putInt("volume_voice",10).putInt("volume_weather",70).putInt("volume_music",10).apply();if(ambience!=null)ambience.setVolume(.45f*weatherVolume(),.45f*weatherVolume());updateMusicVolume();if(hornTrack!=null)hornTrack.setVolume(masterVolume()*.35f);if(starterPool!=null&&starterStream!=0)starterPool.setVolume(starterStream,masterVolume(),masterVolume());showSoundSettings();}).setPositiveButton("Закрыть",null).show();
    }
    private boolean resumed=false;
    private int walkClip=0, idleClip=-1;
    private float idleTime,policeNoticeAge=0;
    private boolean wasPoliceNotice=false;
    private float nextWeatherTime=150,weatherBlend=1,wetness=0;
    private final java.util.Random weatherRandom=new java.util.Random();
    private EngineAudio engineAudio, parkedEngineAudio;
    private android.media.SoundPool starterPool;
    private int starterSample,failedStarterSample,starterStream;
    private boolean starterWasActive;
    private final java.util.Set<Integer> starterLoaded=java.util.concurrent.ConcurrentHashMap.newKeySet();
    private void updateStarterSound(boolean active){updateStarterSound(active,false);}
    private void updateStarterSound(boolean active,boolean failed){
        if(!active){
            if(starterStream!=0&&starterPool!=null)starterPool.stop(starterStream);
            starterStream=0;starterWasActive=false;return;
        }
        if(starterWasActive||starterPool==null)return;
        int sample=failed?failedStarterSample:starterSample;
        if(sample==0||!starterLoaded.contains(sample))return;
        starterStream=starterPool.play(sample,masterVolume(),masterVolume(),1,0,1);
        starterWasActive=starterStream!=0;
    }
    private boolean interactPulse=false,purchasePulse=false;
    private final ArrayList<Integer> interiorLights=new ArrayList<>();
    private boolean lastInterior=false;
    private String saveMessage="";
    private float saveMessageTime=0;
    private float gameMinutes(){return (480f+idleTime*1440f/600f)%1440f;}
    private String gameClock(){int m=(int)gameMinutes();return String.format(Locale.ROOT,"%02d:%02d",m/60,m%60);}
    private final int[][] signalEntities=new int[4][3];
    private int signalPhase=-1, crossSignalPhase=-1;
    private int disguiseActor;
    private final int[] playerOfficerFrames=new int[68];
    private int shownUniformFrame=-2;
    private float playerGait,previousWalkPhase;
    private final int[][] motionFrames=new int[6][64];
    private float jumpMotionTime=-1f;
    private int actor, legLeft, legRight, armLeft, armRight;
    private final int[][] animatedFrames=new int[6][9];
    private final int[] npcRoots=new int[4],actorContacts=new int[11];
    private void actorContact(TransformManager tm,int index,float x,float y,float z,float heading,boolean visible){
        int e=actorContacts[index];if(e==0)return;
        Matrix.setIdentityM(tempMatrix,0);
        Matrix.translateM(tempMatrix,0,x,visible?y:-100f,z);
        Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(heading),0,1,0);
        tm.setTransform(tm.getInstance(e),tempMatrix);
    }
    private final float[] npcFallPose=new float[6];
    private final float[] npcX={-6.2f,6.2f,-6.2f,6.2f},npcZ={22,-25,-30,37};
    private final int[] npcDirection={1,-1,1,-1};
    private float npcFear=0;
    private android.speech.tts.TextToSpeech npcVoice;
    private boolean npcVoiceReady=false;
    private float talkTimer=7,talkRemaining=0,speechRemaining=0,speechAge=0;
    private int talkA=-1,talkB=-1,talkStage=0,spokenActor=-1,talkInspectorPartner=-1;
    private final float[] npcGait=new float[4],npcVisualYaw=new float[4];
    private float speakingOfficerYaw=Float.NaN;
    private String npcSubtitle="";
    private final String[][] npcChats={{"Привет! Как дела?","Нормально, домой иду."},{"Слышал, заправку открыли?","Да, сегодня заезжал."},{"Ну что, увидимся вечером?","Давай, до встречи."},{"Холодно сегодня.","Да, пора домой."}};
    private final String[] playerChats={"Добрый день!","Привет, сосед!","Осторожнее на дороге.","Хорошего дня!"};
    private int chatIndex=0;
    private int conversationTarget(){
        if(gameState[15]>.5f)return -1;
        if(gameState[48]!=0||npcFear>0||arrestPending)return -1;
        int target=-1;double best=3.5;
        if(gameState[23]==0 && gameState[64]>-900){
            double d=Math.hypot(gameState[64]-gameState[0],gameState[65]-gameState[1]);
            if(d<best){best=d;target=4;}
        }
        if(gameState[384]>.5f){
            double d=Math.hypot(gameState[182]-gameState[0],gameState[183]-gameState[1]);
            if(d<best){best=d;target=5;}
        }
        if(gameState[385]>.5f){
            double d=Math.hypot(gameState[327]-gameState[0],gameState[328]-gameState[1]);
            if(d<best){best=d;target=6;}
        }
        if(gameState[699]<.5f && gameState[697]==0){
            double d=Math.hypot(gameState[693]-gameState[0],gameState[694]-gameState[1]);
            if(d<best){best=d;target=7;}
        }
        for(int i=0;i<4;i++){double d=Math.hypot(npcX[i]-gameState[0],npcZ[i]-gameState[1]);if(d<best){best=d;target=i;}}
        return target;
    }
    private int talkButtonTop(){return gameState[49]>0||gameState[130]>0||gameState[131]>0||nearChiefKeys()||nearLocker()||nearUniform()||nearDpsId()||nearBaton()||gameState[25]>.5f?136:91;}
    private final String[] officerGreetings={"Добрый день. Инспектор ДПС. Чем могу помочь?","Гражданин, соблюдайте правила дорожного движения.","Будьте внимательны на переходах. Хорошего дня.","Так, гражданин, у вас какой-то вопрос?"};
    private void openConversation(){
        final int target=conversationTarget();if(target<0)return;
        hud.reset();fireHeld=false;
        boolean officer=target>=4;
        String[] options=officer?new String[]{"Добрый день, товарищ инспектор.","Что случилось?","Где находится участок?","Хорошей службы!"}:new String[]{"Привет! Как дела?","Что нового в районе?","Где здесь заправка?","Хорошего дня!"};
        String[] replies=officer?new String[]{"Добрый день. Соблюдайте порядок.",gameState[19]>0?"Вы находитесь в розыске. Выполняйте законные требования.":"Пока всё спокойно. Работаем по району.","Участок на соседней улице, ориентируйтесь по карте.","Спасибо. Всего доброго."}:new String[]{"Да нормально, потихоньку. А ты как?","Да всё как обычно, машины ездят, соседи гуляют.","Посмотри на карту, заправку недавно перенесли.","Спасибо, и тебе удачи!"};
        new AlertDialog.Builder(this).setTitle(officer?"Инспектор ДПС":"Прохожий").setItems(options,(dialog,n)->{
            if(conversationTarget()!=target)return;
            talkInspectorPartner=-1;talkA=officer?-1:target;talkB=-1;talkStage=1;
            sayNpc(replies[n],target);talkTimer=12;
        }).setNegativeButton("Уйти",null).show();
    }
    private void sayNpc(String line,int speaker){
        npcSubtitle=line;talkRemaining=2.8f;spokenActor=speaker;
        speechRemaining=Math.max(1.7f,Math.min(8f,line.length()/13f+.6f));speechAge=0;
        if(npcVoiceReady&&npcVoice!=null){
            npcVoice.setPitch(Math.min(1.2f,.87f+(speaker%5)*.07f));
            npcVoice.setSpeechRate(.96f);
            android.os.Bundle params=new android.os.Bundle();params.putFloat(android.speech.tts.TextToSpeech.Engine.KEY_PARAM_VOLUME,voiceVolume());if(voiceVolume()>0)npcVoice.speak(line,android.speech.tts.TextToSpeech.QUEUE_FLUSH,params,"npc-"+speaker);
        }
    }
    private void updateNpcTalk(float dt){
        speechRemaining=Math.max(0,speechRemaining-dt);speechAge+=dt;
        if(gameState[48]!=0)speechRemaining=0;
        if(gameState[697]>0)return;
        if(gameState[48]!=0||npcFear>0){talkA=talkB=talkInspectorPartner=-1;talkRemaining=0;npcSubtitle="";if(npcVoiceReady&&npcVoice!=null)npcVoice.stop();return;}
        if(talkRemaining>0){
            talkRemaining-=dt;
            if(talkRemaining<=0){
                if(talkB>=0&&talkStage==0){talkStage=1;sayNpc(npcChats[chatIndex][1],talkB);}
                else{talkA=talkB=talkInspectorPartner=-1;npcSubtitle="";talkTimer=9;}
            }
            return;
        }
        talkTimer-=dt;if(talkTimer>0)return;talkTimer=2;
        if(conversationTarget()>=4){int officer=conversationTarget();chatIndex=(chatIndex+1)%officerGreetings.length;talkA=talkB=-1;sayNpc(officerGreetings[chatIndex],officer);return;}
        if(gameState[64]>-900&&gameState[23]==0){
            for(int i=0;i<4;i++)if(Math.hypot(npcX[i]-gameState[64],npcZ[i]-gameState[65])<3){
                talkInspectorPartner=i;talkA=i;talkB=-1;talkStage=1;
                sayNpc("Добрый день. Всё в порядке?",4);return;
            }
        }
        for(int i=0;i<4;i++)for(int j=i+1;j<4;j++){
            if(Math.hypot(npcX[i]-npcX[j],npcZ[i]-npcZ[j])<2.8&&Math.hypot(npcX[i]-gameState[0],npcZ[i]-gameState[1])<10){
                talkA=i;talkB=j;talkStage=0;chatIndex=(chatIndex+1)%npcChats.length;sayNpc(npcChats[chatIndex][0],i);return;
            }
        }
        for(int i=0;i<4;i++)if(gameState[15]<.5f&&Math.hypot(npcX[i]-gameState[0],npcZ[i]-gameState[1])<3.2){
            talkA=i;talkB=-1;talkStage=0;chatIndex=(chatIndex+1)%playerChats.length;sayNpc(playerChats[chatIndex],i);return;
        }
    }
    private int weapon=0,magazine=12,reserveAmmo=96;
    private final int[] magazines={0,12,30,0,0};
    private final boolean[] ownedWeapons={true,true,true,false,true};
    private void grantGameItem(int id){
        if(id<1||id>2)return;
        if(ownedWeapons[id]){reserveAmmo=Math.min(200,reserveAmmo+60);saveMessage="Добавлены патроны";}
        else{ownedWeapons[id]=true;magazines[id]=id==1?12:30;saveMessage="Игровой предмет получен";}
        saveMessageTime=3;
    }
    private float fireCooldown=0,reloadRemaining=0,muzzleTime=0;
    private boolean weaponWheel=false,fireHeld=false;
    private int pistolEntity,rifleEntity,playerBaton,batonPickup,flashlightModel;
    private final int[] viewFlashGrip=new int[2],thirdFlashGrip=new int[2];
    private final int[][] flashBodies=new int[2][9];
    private final int[][] flashCrouchBodies=new int[2][4];
    private int shownFlashBody,shownFlashGrip;
    private final float[] flashMatrix=new float[16];
    private final int[][][] lensOriginal=new int[28][2][2];
    private final int[][][][] lensStates=new int[28][2][2][6];
    private final int[][][] shownLens=new int[28][2][2];
    private final float[] lampX=new float[28],lampZ=new float[28],lampSpeed=new float[28],lampBrake=new float[28];
    private final boolean[] lampPositionReady=new boolean[28];
    private final int[][][] viewArms=new int[2][2][3];
    private final int[] viewBatonGrip=new int[2];
    private final int[] cityCars=new int[4],cityPeople=new int[6],cityBags=new int[6],citySeats=new int[6],cityOfficer=new int[33];
    private final int[][] cityFrames=new int[6][33],cityDoors=new int[4][4];
    private final float[][][] cityDoorRest=new float[4][4][16];
    private final int[] trafficDrivers=new int[3],exitPeople=new int[8],exitSeats=new int[8],exitPassengerSeats=new int[8];
    private final int[][] exitFrames=new int[8][33];
    private int streetPatrolDriver;
    private int cityRed,cityBlue,cityTow,cityOfficerFrame=-2;
    private boolean cityOfficerWasFallen=false;
    private int seatedPlayer,seatedOfficer,passengerPlayer,passengerOfficer,cityPatrolDriver;
    private final int[] stationPoses=new int[9];
    private int stationProp,stationEvent=-1,supportEventSeen=-1,driverEventSeen=-1,evictionSeen=-1;
    private android.app.AlertDialog stationDialog;
    private android.media.AudioTrack npcHornTrack;
    private void updateStationOfficer(TransformManager tm){
        float x=gameState[693],z=gameState[694],a=gameState[695];
        int phase=Math.max(0,Math.min(8,(int)gameState[696])),pose=phase;
        for(int i=0;i<9;i++)if(stationPoses[i]!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,x,i==pose?actorGround(x,z,43):-100f,z);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
            if(gameState[709]>0){Matrix.translateM(tempMatrix,0,0,.15f,0);Matrix.rotateM(tempMatrix,0,75,1,0,0);}
            tm.setTransform(tm.getInstance(stationPoses[i]),tempMatrix);
        }
        if(stationProp!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,x,actorGround(x,z,43),z);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
            if(gameState[709]>0){Matrix.translateM(tempMatrix,0,0,.15f,0);Matrix.rotateM(tempMatrix,0,75,1,0,0);}
            float bob=pose<8?(float)(Math.sqrt(.809*.809-.25*.25)-.81-.012+.009*Math.cos(pose*Math.PI/2)):0f;
            Matrix.translateM(tempMatrix,0,.16f,1.20f+bob,0);
            Matrix.rotateM(tempMatrix,0,25,0,1,0);
            tm.setTransform(tm.getInstance(stationProp),tempMatrix);
        }
    }
    private int taxiNoticeSeen;
    private float taxiTargetX=Float.NaN,taxiTargetZ=Float.NaN;
    private void updateTaxiUi(){
        int seq=(int)gameState[757];
        if(seq==taxiNoticeSeen)return;
        taxiNoticeSeen=seq;
        String[] messages={"","Такси вызвано","Поездка отменена","Такси недоступно",
            "Такси на месте • садитесь через пассажирскую дверь","Такси прибыло • выйдите для оплаты",
            "Поездка началась","Поездка оплачена","Новый заказ такси","Пассажир в салоне","Заказ выполнен",
            "Маршрут заблокирован • выйдите для оплаты","Такси ищет другое место подачи",
            "Пассажир не смог добраться до машины • заказ отменён"};
        int event=(int)gameState[758];
        if(event>0&&event<messages.length){saveMessage=messages[event];saveMessageTime=4;}
        if(event==2||event==3)taxiTargetX=taxiTargetZ=Float.NaN;
        if(event==7&&!Float.isNaN(taxiTargetX)){
            hud.destinationX=taxiTargetX;hud.destinationZ=taxiTargetZ;
            taxiTargetX=taxiTargetZ=Float.NaN;
        }
    }
    private boolean taxiAction(int command,float x,float z){
        boolean ok=nativeGame!=0 && nativeTaxi(nativeGame,command,x,z);
        if(!ok){saveMessage="Действие такси сейчас недоступно. Проверьте место, состояние и баланс.";saveMessageTime=4;}
        return ok;
    }
    private void taxiAction(int command){
        if(taxiAction(command,0,0)&&(command==1||command==2))taxiTargetX=taxiTargetZ=Float.NaN;
    }
    private String taxiPlace(float x,float z){
        float[][] places={{-46,55},{47,-26},{30,38},{25,4.5f},{-25,58}};
        String[] names={"Отдел полиции","АЗС","Гараж","Магазин","Магазин"};
        int best=0;double distance=Double.MAX_VALUE;
        for(int i=0;i<places.length;i++){double d=Math.hypot(x-places[i][0],z-places[i][1]);if(d<distance){distance=d;best=i;}}
        return distance<18?names[best]:"Точка на карте";
    }
    private String taxiEtaText(int seconds){
        if(seconds<0)return "";
        return seconds<60?"~"+Math.max(1,seconds)+" с":"~"+((seconds+59)/60)+" мин";
    }
    private void showTaxiQuote(float tx,float tz,int command){
        showTaxiQuote(tx,tz,command,()->{});
    }
    private void showTaxiQuote(float tx,float tz,int command,Runnable onSuccess){
        int quote=nativeGame==0?-1:nativeTaxiQuote(nativeGame,command,tx,tz);
        if(quote<0){
            String reason=gameState[894]<.5f
                ?"Служебное такси сейчас недоступно. Проверьте, свободна ли машина."
                :"Проверьте точку подачи, пункт назначения и состояние поездки. Выберите место ближе к дороге.";
            new AlertDialog.Builder(this).setTitle("Такси").setMessage(reason)
                .setPositiveButton("Карта",(d,w)->hud.showMap())
                .setNegativeButton("Закрыть",null).show();
            return;
        }
        new AlertDialog.Builder(this).setTitle(command==0?"Вызвать такси":"Изменить пункт")
            .setMessage("Ориентировочная стоимость • "+quote+" ₽"+
                (command==0?"\nПодача • "+taxiEtaText(nativeTaxiEstimate(nativeGame,tx,tz)):""))
            .setPositiveButton("Подтвердить",(d,w)->{
                if(taxiAction(command,tx,tz)){
                    taxiTargetX=tx;taxiTargetZ=tz;hud.destinationX=hud.destinationZ=Float.NaN;
                    onSuccess.run();
                }
            }).setNegativeButton("Назад",null).show();
    }
    private void showTaxiMenu(){
        int stage=(int)gameState[744],job=(int)gameState[745];
        AlertDialog.Builder b=new AlertDialog.Builder(this).setTitle("Такси");
        if(TaxiMenuState.showJobMenu(gameState[759]>.5f,job,gameState[892]>.5f)){
            String[] status={"Ожидаем заказ","Новый заказ","Езжайте к пассажиру","Посадка пассажира","Везите пассажира","Высадка пассажира"};
            b.setMessage(status[Math.max(0,Math.min(5,job))]+
                (job==1?"\nПодача • "+taxiPlace(gameState[755],gameState[756])+
                 "\nПункт назначения • "+taxiPlace(gameState[753],gameState[754])+
                 "\nОплата • "+Math.round(gameState[889])+" ₽":
                 job>=2?"\nПункт • "+taxiPlace(gameState[753],gameState[754]):""));
            if(job==1 && gameState[892]>.5f){
                b.setPositiveButton("Принять",(d,w)->taxiAction(5));
                b.setNegativeButton("Пропустить",(d,w)->taxiAction(6));
            }else if(gameState[752]>.5f){
                b.setPositiveButton("Высадить",(d,w)->taxiAction(8));
                b.setNegativeButton("Карта",(d,w)->hud.showMap());
            }else if(gameState[759]>.5f){
                b.setPositiveButton("Карта",(d,w)->hud.showMap());
                b.setNegativeButton("Закончить смену",(d,w)->taxiAction(4));
            }else{
                b.setPositiveButton("Карта",(d,w)->hud.showMap());
            }
        }else if(stage!=0){
            String[] status={"","Такси едет к вам","Такси на месте","В пути","Высадка"};
            b.setMessage(status[Math.max(0,Math.min(4,stage))]+
                (stage==1?"\nДо подачи • "+taxiEtaText(Math.round(gameState[895])):"")+
                (stage==2?"\nПодойдите к пассажирской двери, чтобы сесть.":"")+
                "\nСтоимость сейчас • "+Math.round(gameState[746])+" ₽");
            if(gameState[751]>.5f)b.setPositiveButton("Сесть пассажиром",(d,w)->hud.toggleCar=true);
            else if(stage==3||stage==4)b.setPositiveButton("Изменить пункт",(d,w)->hud.showMap());
            else b.setPositiveButton("Карта",(d,w)->hud.showMap());
            b.setNegativeButton(stage>=3?"Остановиться раньше":"Отменить вызов",(d,w)->taxiAction(stage>=3?2:1));
        }else if(gameState[892]>.5f){
            b.setMessage("Вы за рулём такси. Начните смену, чтобы получать заказы.");
            b.setPositiveButton("Начать смену",(d,w)->taxiAction(3));
        }else{
            b.setMessage("Выберите пункт назначения на карте или вызовите такси к себе.");
            b.setPositiveButton("Выбрать на карте",(d,w)->hud.showMap());
            if(!Float.isNaN(hud.destinationX))
                b.setNegativeButton("Вызвать такси",(d,w)->showTaxiQuote(hud.destinationX,hud.destinationZ,0));
        }
        b.setNeutralButton("Закрыть",null);b.show();
    }
    private void updateSocialUi(){
        int stage=(int)gameState[697],event=(int)gameState[698];
        if(event!=stationEvent){
            stationEvent=event;
            if(stage>0){
                String[][] lines={{},{"Добрый день. Остановитесь, пожалуйста.","Здравствуйте. Минутку, пожалуйста.","Добрый вечер. Подойдите на минуту."},
                    {"Предъявите документы, пожалуйста.","Можно ваши документы?","Предъявите ваши документы, пожалуйста."},
                    {"Дежурный, проверьте документы по базе.","Дежурная часть, прошу проверить данные."},
                    {"По базе всё чисто. Можете проходить.","Проверка завершена. Хорошего дня."},
                    {"По базе вы в розыске. Оставайтесь на месте.","Есть совпадение по базе. Подождите здесь."},
                    {"Без проверки я должен доложить дежурному.","Зафиксирую отказ и сообщу в дежурную часть."}};
                String[] options=lines[Math.min(stage,6)];sayNpc(options[event%options.length],7);
            }
            if(stage==2 && stationDialog==null){
                stationDialog=new AlertDialog.Builder(this).setTitle("Инспектор ДПС")
                    .setItems(new String[]{"Предъявить документы","Почему проверка?","Отказаться","Позже"},(d,w)->{
                        stationDialog=null;
                        if(w==1)sayNpc("Проверяем документы у входа в отдел.",7);
                        if(nativeGame!=0)nativeStationAnswer(nativeGame,w);
                    }).create();
                stationDialog.setOnCancelListener(d->{stationDialog=null;if(nativeGame!=0)nativeStationAnswer(nativeGame,3);});
                stationDialog.show();
            }
        }
        if(stationDialog!=null && stage!=2){stationDialog.dismiss();stationDialog=null;}
        int support=(int)gameState[701];
        if(support!=supportEventSeen){
            supportEventSeen=support;
            int e=(int)gameState[700];
            if(e>0){saveMessage=e==2?"ДПС • Подмога направлена":e==3?"ДПС • Свободных экипажей нет":e==4?"ДПС • Вызов завершён":"ДПС • Запрос подмоги";saveMessageTime=3;}
        }
        int eviction=(int)gameState[741];
        if(eviction!=evictionSeen){
            evictionSeen=eviction;
            int slot=(int)gameState[742],k=528+slot*7;
            if(eviction>0&&slot>=0&&slot<6&&talkRemaining<=0
                    &&Math.hypot(gameState[k+1]-gameState[0],gameState[k+2]-gameState[1])<24){
                String[] lines={"Эй, это моя машина!","Что вы делаете?","Верните машину!"};
                sayNpc(lines[eviction%lines.length],14+slot);
            }
        }
        int driver=(int)gameState[704];
        if(driver!=driverEventSeen){
            driverEventSeen=driver;float dist=(float)Math.hypot(gameState[706]-gameState[0],gameState[707]-gameState[1]);
            if(driver>0&&dist<24){
                if(gameState[711]>.5f)playNpcHorn(dist);
                int type=(int)gameState[705];
                String[][] lines={{},{"Ну, стоим на красном.","Ждём зелёный."},
                    {"Опять затор…","Ну сколько можно стоять?","Долго ещё?"},
                    {"Ладно, пропущу.","Осторожно, проезжай."},
                    {"Осторожнее!","Чуть не столкнулись!"},
                    {"Попробую объехать.","Кажется, можно объехать."}};
                if(type>0&&type<lines.length&&talkRemaining<=0){
                    String[] choices=lines[type];sayNpc(choices[(driver+(int)gameState[708])%choices.length],8+(int)gameState[708]);
                }
            }
        }
    }
    private void playNpcHorn(float distance){
        if(npcHornTrack!=null)return;
        try{
            int rate=24000,n=rate/2;short[] pcm=new short[n];
            for(int i=0;i<n;i++){
                double t=2*Math.PI*i/rate,env=Math.min(1,Math.min(i/160.,(n-i)/240.));
                pcm[i]=(short)(16000*env*(.55*Math.sin(400*t)+.40*Math.sin(500*t)));
            }
            android.media.AudioTrack track=new android.media.AudioTrack.Builder()
                .setAudioAttributes(new android.media.AudioAttributes.Builder().setUsage(android.media.AudioAttributes.USAGE_GAME).build())
                .setAudioFormat(new android.media.AudioFormat.Builder().setSampleRate(rate).setEncoding(android.media.AudioFormat.ENCODING_PCM_16BIT).setChannelMask(android.media.AudioFormat.CHANNEL_OUT_MONO).build())
                .setBufferSizeInBytes(n*2).setTransferMode(android.media.AudioTrack.MODE_STATIC).build();
            track.write(pcm,0,n);track.setVolume(masterVolume()*Math.max(.05f,1-distance/25));npcHornTrack=track;track.play();
            startupHandler.postDelayed(()->{try{track.stop();}catch(Exception ignored){}track.release();if(npcHornTrack==track)npcHornTrack=null;},600);
        }catch(Exception ignored){}
    }
    private final int[] cityBeaconLights=new int[2];
    private final int[] cityFrameShown={-1,-1,-1,-1,-1,-1};
    private final int[][] cityWheels=new int[4][6];
    private final float[][][] cityWheelRest=new float[4][6][16];
    private final float[] citySpin=new float[4],cityLastX=new float[4],cityLastZ=new float[4],cityLastYaw=new float[4],citySteer=new float[4];
    private void initializeCity(){
        TransformManager tm=engine.getTransformManager();
        seatedPlayer=findSceneEntity("SeatedPlayer");
        passengerPlayer=findSceneEntity("PassengerPlayer");
        passengerOfficer=findSceneEntity("PassengerOfficer");
        seatedOfficer=findSceneEntity("SeatedOfficer");
        cityPatrolDriver=findSceneEntity("CityPatrolDriver");
        for(int i=0;i<4;i++){
            String name=i==3?"CityPatrol":"CityCar"+i;
            cityCars[i]=findSceneEntity(name);
            String[] wheelNames={"wheel_FL","wheel_FR","wheel_RL","wheel_RR","steer_FL","steer_FR"};
            for(int j=0;j<6;j++){
                int e=cityWheels[i][j]=findSceneEntity(name+"_"+wheelNames[j]);
                if(e!=0)tm.getTransform(tm.getInstance(e),cityWheelRest[i][j]);
            }
            String[] doors={"_door_FL","_door_FR","_door_RL","_door_RR"};
            for(int j=0;j<4;j++){
                int e=cityDoors[i][j]=findSceneEntity(name+doors[j]);
                if(e!=0)tm.getTransform(tm.getInstance(e),cityDoorRest[i][j]);
            }
        }
        for(int i=0;i<6;i++){
            String name="CityPerson"+i;cityPeople[i]=findSceneEntity(name);
            cityBags[i]=findSceneEntity("CityBag"+i);citySeats[i]=findSceneEntity("CitySeat"+i);
            for(int j=0;j<33;j++)cityFrames[i][j]=findSceneEntity(name+"_"+cityMotionSuffix(j));
        }
        for(int j=0;j<33;j++)cityOfficer[j]=findSceneEntity("CityOfficer_"+cityMotionSuffix(j));
        streetPatrolDriver=findSceneEntity("StreetPatrolDriver");
        for(int i=0;i<3;i++)trafficDrivers[i]=findSceneEntity("TrafficDriver"+i);
        for(int i=0;i<8;i++){
            exitPeople[i]=findSceneEntity("ExitPerson"+i);exitSeats[i]=findSceneEntity("ExitSeat"+i);
            exitPassengerSeats[i]=findSceneEntity("ExitPassengerSeat"+i);
            for(int j=0;j<33;j++)exitFrames[i][j]=findSceneEntity("ExitPerson"+i+"_"+cityMotionSuffix(j));
        }
        cityTow=findSceneEntity("CityTow");cityRed=findSceneEntity("CityBeaconRedMesh");cityBlue=findSceneEntity("CityBeaconBlueMesh");
        if(cityRed!=0)scene.removeEntity(cityRed);
        if(cityBlue!=0)scene.removeEntity(cityBlue);
    }
    private static final int DISTRICT_PEOPLE=36;
    private static final float[] DISTRICT_PED_SCALE={1f,.96f,1.04f,.98f,1.02f,1.01f};
    private final int[] districtPedRoots=new int[DISTRICT_PEOPLE],districtPedContacts=new int[DISTRICT_PEOPLE];
    private final int[][] districtPedFrames=new int[DISTRICT_PEOPLE][9];
    private final int[] districtPedShown=new int[DISTRICT_PEOPLE];
    private final boolean[] districtPedVisible=new boolean[DISTRICT_PEOPLE];
    private final float[] districtPedX=new float[DISTRICT_PEOPLE],districtPedZ=new float[DISTRICT_PEOPLE],districtPedYaw=new float[DISTRICT_PEOPLE];
    private final int[] districtPedMode=new int[DISTRICT_PEOPLE];
    private void districtPose(TransformManager tm,int entity,boolean show){
        if(entity==0)return;
        Matrix.setIdentityM(tempMatrix,0);
        Matrix.translateM(tempMatrix,0,0,show?0:-100,0);
        tm.setTransform(tm.getInstance(entity),tempMatrix);
    }
    private void updateAmbientTraffic(TransformManager tm){
        for(int i=0;i<6;i++){
            int k=1300+6*i;
            float x=gameState[k],z=gameState[k+1],a=gameState[k+2];
            boolean show=gameState[k+4]>.5f && gameState[48]==0;
            if(ambientCars[i]!=0){
                Matrix.setIdentityM(tempMatrix,0);
                Matrix.translateM(tempMatrix,0,x,show?vehicleGround(x,z,a):-100,z);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                tm.setTransform(tm.getInstance(ambientCars[i]),tempMatrix);
            }
            if(ambientDrivers[i]!=0){
                Matrix.setIdentityM(tempMatrix,0);
                Matrix.translateM(tempMatrix,0,x-(float)Math.cos(a)*.38f-(float)Math.sin(a)*.22f,
                    show?vehicleGround(x,z,a):-100,z-(float)Math.sin(a)*.38f+(float)Math.cos(a)*.22f);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                tm.setTransform(tm.getInstance(ambientDrivers[i]),tempMatrix);
            }
        }
    }
    private void initializeDistrictPedestrians(){
        for(int i=0;i<DISTRICT_PEOPLE;i++){
            String name="DistrictPed"+i;
            districtPedRoots[i]=findSceneEntity(name);
            districtPedContacts[i]=findSceneEntity("ContactDistrict"+i);
            for(int j=0;j<9;j++)districtPedFrames[i][j]=findSceneEntity(name+"_"+(j==8?"Idle":"Walk"+j));
            districtPedShown[i]=8;districtPedVisible[i]=true;
        }
    }
    private void updateDistrictPedestrians(TransformManager tm){
        for(int i=0;i<DISTRICT_PEOPLE;i++){
            int root=districtPedRoots[i];if(root==0)continue;
            int k=i<18?896+6*i:1100+6*(i-18);
            float x=gameState[k],z=gameState[k+1],yaw=gameState[k+2];
            float focusX=freeCam?freeX:gameState[0],focusZ=freeCam?freeZ:gameState[1];
            boolean visible=gameState[k+4]>=0 && gameState[48]==0 && Math.hypot(x-focusX,z-focusZ)<105;
            if(!visible&&!districtPedVisible[i])continue;
            int mode=(int)gameState[k+4];
            int frame=mode==1?Math.min(7,Math.max(0,(int)(gameState[k+3]*8))):8;
            if(visible && districtPedShown[i]!=frame){
                districtPose(tm,districtPedFrames[i][districtPedShown[i]],false);
                districtPose(tm,districtPedFrames[i][frame],true);
                districtPedShown[i]=frame;
            }
            if(visible && mode!=2 && districtPedVisible[i] && districtPedX[i]==x && districtPedZ[i]==z &&
               districtPedYaw[i]==yaw && districtPedMode[i]==mode)continue;
            districtPedX[i]=x;districtPedZ[i]=z;districtPedYaw[i]=yaw;districtPedMode[i]=mode;
            float y=visible?groundHeight(x,z): -100;
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,x,visible&&mode==2?y+.24f:y,z);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(yaw),0,1,0);
            if(visible&&mode==2)Matrix.rotateM(tempMatrix,0,78,1,0,0);
            float scale=DISTRICT_PED_SCALE[i%6];
            Matrix.scaleM(tempMatrix,0,scale,scale,scale);
            tm.setTransform(tm.getInstance(root),tempMatrix);
            int contact=districtPedContacts[i];
            if(contact!=0){
                Matrix.setIdentityM(tempMatrix,0);
                Matrix.translateM(tempMatrix,0,x,visible?y+.012f:-100,z);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(yaw),0,1,0);
                tm.setTransform(tm.getInstance(contact),tempMatrix);
            }
            districtPedVisible[i]=visible;
        }
    }
    private final float[] cityPersonLastX=new float[6],cityPersonLastZ=new float[6],exitLastX=new float[8],exitLastZ=new float[8];
    private final int[] exitFrameShown={-2,-2,-2,-2,-2,-2,-2,-2};
    private final boolean[] exitHidden=new boolean[8];
    private float cityOfficerLastX=Float.NaN,cityOfficerLastZ=Float.NaN;
    private void updateCity(TransformManager tm,float dt){
        for(int i=0;i<4;i++){
            int k=i==3?321:267+i*6,e=cityCars[i];if(e==0)continue;
            float x=gameState[k],z=gameState[k+1],a=gameState[k+2];
            if(i<3){
                int color=(int)gameState[343+i*9];
                if(color>0&&color<=5&&cityColors[i]!=color){
                    float[][] colors={{.30f,.34f,.38f},{.055f,.085f,.14f},{.09f,.10f,.11f},{.34f,.055f,.035f},{.63f,.64f,.60f}};
                    float[] col=colors[color-1];
                    for(MaterialInstance m:cityPaints.get(i))m.setParameter("baseColorFactor",col[0],col[1],col[2],1f);
                    cityColors[i]=color;
                }
            }
            Matrix.setIdentityM(tempMatrix,0);
            float lift=0;
            if(i==(int)gameState[336] && gameState[335]>=2){
                int towMode=(int)gameState[335];float progress=gameState[337];
                lift=.99f*(towMode==2?progress:towMode==3?1:1-progress);
            }
            Matrix.translateM(tempMatrix,0,x,hideExterior(24+i)?-100f:vehicleGround(x,z,a)+lift,z);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
            if(i==3)Matrix.translateM(tempMatrix,0,9.4f,0,-6);
            tm.setTransform(tm.getInstance(e),tempMatrix);
            float distance=(x-cityLastX[i])*(float)Math.sin(a)-(z-cityLastZ[i])*(float)Math.cos(a);
            if(Math.abs(distance)<2)citySpin[i]=(citySpin[i]+(float)Math.toDegrees(distance/.32f))%360;
            float steer=Math.max(-32,Math.min(32,(float)Math.toDegrees(Math.atan2(Math.sin(a-cityLastYaw[i]),Math.cos(a-cityLastYaw[i])))*5));
            if(hud.carMode && (int)gameState[28]==24+i)steer=gameState[244]*30f;
            citySteer[i]+=(steer-citySteer[i])*(1f-(float)Math.exp(-12f/Math.max(1,targetFps)));cityLastX[i]=x;cityLastZ[i]=z;cityLastYaw[i]=a;
            for(int j=0;j<6;j++)if(cityWheels[i][j]!=0){
                System.arraycopy(cityWheelRest[i][j],0,tempMatrix,0,16);
                if(j>=4)Matrix.rotateM(tempMatrix,0,-citySteer[i],0,1,0);
                if(j<4)Matrix.rotateM(tempMatrix,0,(j==1||j==3)?-citySpin[i]:citySpin[i],1,0,0);
                tm.setTransform(tm.getInstance(cityWheels[i][j]),tempMatrix);
            }
            for(int j=0;j<4;j++){
                int door=cityDoors[i][j];if(door==0)continue;
                System.arraycopy(cityDoorRest[i][j],0,tempMatrix,0,16);
                float opening=gameState[416+(24+i)*4+j];
                if(i<3 && j==transitionSeat && transitionCar==24+i && vehicleTransition>0){
                    opening=Math.max(opening,Math.min(1,Math.min((1.6f-vehicleTransition)/.4f,vehicleTransition/.4f)));
                }
                Matrix.rotateM(tempMatrix,0,(j==0||j==2?-65:65)*opening,0,1,0);
                tm.setTransform(tm.getInstance(door),tempMatrix);
            }
        }
        // The officer is seated while driving the city patrol and is hidden
        // when the visible on-foot officer leaves the vehicle.
        if(cityPatrolDriver!=0){
            float x=gameState[321],z=gameState[322],a=gameState[323];
            boolean show=gameState[588]>.5f && !hideExterior(27);
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,x-(float)Math.cos(a)*.38f-(float)Math.sin(a)*.22f,
                show?vehicleGround(x,z,a):-100f,z-(float)Math.sin(a)*.38f+(float)Math.cos(a)*.22f);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
            tm.setTransform(tm.getInstance(cityPatrolDriver),tempMatrix);
        }
        if(cityTow!=0){
            Matrix.setIdentityM(tempMatrix,0);
            float x=gameState[332],z=gameState[333],a=gameState[334];
            Matrix.translateM(tempMatrix,0,x,gameState[335]>0?vehicleGround(x,z,a):-100,z);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
            tm.setTransform(tm.getInstance(cityTow),tempMatrix);
        }
        for(int i=0;i<6;i++){
            int k=285+i*6,visible=(int)gameState[k+3];
            boolean show=visible==1||(visible==2&&(gameState[48]==3||gameState[48]==5));
            int root=cityPeople[i];float x=gameState[k],z=gameState[k+1],a=gameState[k+2];
            actorContact(tm,5+i,x,actorGround(x,z,24),z,a,show);
            if(root!=0){
                Matrix.setIdentityM(tempMatrix,0);
                float fall=gameState[1250+7+i];
                Matrix.translateM(tempMatrix,0,x,show?actorGround(x,z,24)+(fall!=0?.24f:0):-100,z);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                if(fall!=0)Matrix.rotateM(tempMatrix,0,85,1,0,0);
                tm.setTransform(tm.getInstance(root),tempMatrix);
            }
            if(citySeats[i]!=0){
                int carIndex=i/2,ck=267+carIndex*6;
                float ca=gameState[ck+2],cx=gameState[ck],cz=gameState[ck+1];
                int seat=(int)gameState[375+i];
                float side=seat==0||seat==2?-.38f:.38f,along=seat>=2?.98f:.22f;
                float blend=visible==4?gameState[590+i]:1f;
                side=side*blend+(seat==0||seat==2?-1.8f:1.8f)*(1-blend);
                along=along*blend+(seat>=2?.98f:.22f)*(1-blend);
                Matrix.setIdentityM(tempMatrix,0);
                Matrix.translateM(tempMatrix,0,cx+(float)Math.cos(ca)*side-(float)Math.sin(ca)*along,
                    visible==3||visible==4?vehicleGround(cx,cz,ca):-100,cz+(float)Math.sin(ca)*side+(float)Math.cos(ca)*along);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(ca),0,1,0);
                tm.setTransform(tm.getInstance(citySeats[i]),tempMatrix);
            }
            float speed=dt>0?(float)Math.hypot(x-cityPersonLastX[i],z-cityPersonLastZ[i])/dt:0;
            cityPersonLastX[i]=x;cityPersonLastZ[i]=z;
            int frame=visible==1&&ActorMotion.moving(speed)?cityGait(gameState[k+4]%8f,ActorMotion.running(speed)):8;
            if(cityFrameShown[i]!=frame){
                int previous=cityFrameShown[i];cityFrameShown[i]=frame;
                for(int j=0;j<33;j++)if(cityFrames[i][j]!=0&&(previous<0||j==previous||j==frame)){
                    Matrix.setIdentityM(tempMatrix,0);
                    Matrix.translateM(tempMatrix,0,0,j==frame?0:-100,0);
                    tm.setTransform(tm.getInstance(cityFrames[i][j]),tempMatrix);
                }
            }
            if(cityBags[i]!=0){
                Matrix.setIdentityM(tempMatrix,0);
                Matrix.translateM(tempMatrix,0,x,show&&gameState[k+5]>.5f?actorGround(x,z,24):-100,z);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                tm.setTransform(tm.getInstance(cityBags[i]),tempMatrix);
            }
        }
        float officerSpeed=dt>0?(float)Math.hypot(gameState[327]-cityOfficerLastX,gameState[328]-cityOfficerLastZ)/dt:0;
        cityOfficerLastX=gameState[327];cityOfficerLastZ=gameState[328];
        int frame=gameState[330]>.5f&&gameState[383]>.5f&&ActorMotion.moving(officerSpeed)
            ?cityGait(gameState[331]%8f,ActorMotion.running(officerSpeed)):8;
        int nextOfficerFrame=gameState[330]>.5f?frame:-1;
        for(int j=0;j<33;j++)if(cityOfficer[j]!=0&&(ActorMotion.refreshFrame(cityOfficerFrame,nextOfficerFrame,j) ||
                (j==nextOfficerFrame && (gameState[1263]!=0 || cityOfficerWasFallen)))){
            Matrix.setIdentityM(tempMatrix,0);
            float x=gameState[327],z=gameState[328];
            boolean fallen=gameState[1263]!=0;
            Matrix.translateM(tempMatrix,0,x,j==nextOfficerFrame?actorGround(x,z,25)+(fallen?.24f:0):-100,z);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(gameState[329]),0,1,0);
            if(fallen)Matrix.rotateM(tempMatrix,0,85,1,0,0);
            tm.setTransform(tm.getInstance(cityOfficer[j]),tempMatrix);
        }
        cityOfficerFrame=nextOfficerFrame;cityOfficerWasFallen=gameState[1263]!=0;
        for(int i=0;i<4;i++){
            int entity=i==3?streetPatrolDriver:trafficDrivers[i];if(entity==0)continue;
            int k=i==3?20:192+i*3;
            float x=gameState[k],z=gameState[k+1],a=gameState[k+2];
            boolean show=gameState[i==3?587:584+i]>.5f&&!hideExterior(i==3?6:15+i);
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,x-(float)Math.cos(a)*.38f-(float)Math.sin(a)*.22f,
                show?vehicleGround(x,z,a):-100f,z-(float)Math.sin(a)*.38f+(float)Math.cos(a)*.22f);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
            tm.setTransform(tm.getInstance(entity),tempMatrix);
        }
        for(int i=0;i<8;i++){
            int k=528+i*7,mode=(int)gameState[k];
            if(mode==0&&exitHidden[i])continue;
            exitHidden[i]=mode==0;
            float x=gameState[k+1],z=gameState[k+2],a=gameState[k+3];
            float lift=(int)gameState[260]==29+i?grabLift():0;
            if(exitPeople[i]!=0){
                Matrix.setIdentityM(tempMatrix,0);
                Matrix.translateM(tempMatrix,0,x,mode==1?actorGround(x,z,24)+lift+(gameState[1264+i]!=0?.24f:0):-100,z);
                if(gameState[1264+i]!=0)Matrix.rotateM(tempMatrix,0,85,1,0,0);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                tm.setTransform(tm.getInstance(exitPeople[i]),tempMatrix);
            }
            for(int passenger=0;passenger<2;passenger++){
                int seated=passenger==0?exitSeats[i]:exitPassengerSeats[i];
                if(seated==0)continue;
                boolean show=mode==2&&(((int)gameState[k+6]!=0)==(passenger==1));
                Matrix.setIdentityM(tempMatrix,0);
                Matrix.translateM(tempMatrix,0,x,show?vehicleGround(x,z,a):-100,z);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                tm.setTransform(tm.getInstance(seated),tempMatrix);
            }
            float exitSpeed=dt>0?(float)Math.hypot(x-exitLastX[i],z-exitLastZ[i])/dt:0;
            exitLastX[i]=x;exitLastZ[i]=z;
            int exitFrame=mode==1&&ActorMotion.moving(exitSpeed)?cityGait(gameState[k+4]%8f,ActorMotion.running(exitSpeed)):8;
            if(exitFrameShown[i]!=exitFrame){
                for(int j=0;j<33;j++)if(exitFrames[i][j]!=0&&ActorMotion.refreshFrame(exitFrameShown[i],exitFrame,j)){
                    Matrix.setIdentityM(tempMatrix,0);
                    Matrix.translateM(tempMatrix,0,0,j==exitFrame?0:-100,0);
                    tm.setTransform(tm.getInstance(exitFrames[i][j]),tempMatrix);
                }
                exitFrameShown[i]=exitFrame;
            }
        }
    }
    private int viewDash,viewWheel;
    private final int[][] viewSteerHands=new int[2][2];
    private final int[] shownViewArms=new int[2];
    private boolean cockpitVisible;
    private float viewStride;
    private int fireId=-1;
    // -2 means uninitialized. -1 hides every baked gait mesh.
    private final int[] visibleFrame={-2,-2,-2,-2,-2,-2};
    private static String cityMotionSuffix(int frame){
        if(frame<17)return motionSuffix(frame);
        return frame<25?"WalkMid"+(frame-17):"RunMid"+(frame-25);
    }
    private static int cityGait(float phase,boolean run){
        int frame=gaitFrame(phase,run?9:0,run?48:40);
        return frame<17?frame:frame<48?17+frame-40:25+frame-48;
    }
    private static String motionSuffix(int frame){
        if(frame<0)return null;
        if(frame<8)return "Walk"+frame;
        if(frame==8)return "Idle";
        if(frame<17)return "Run"+(frame-9);
        if(frame<20)return "Jump"+(frame-17);
        if(frame<32)return "Board"+(frame-20);
        if(frame<40)return "Sprint"+(frame-32);
        if(frame<48)return "WalkMid"+(frame-40);
        if(frame<56)return "RunMid"+(frame-48);
        if(frame<64)return "SprintMid"+(frame-56);
        return null;
    }
    // The source cycle has eight samples and eight halfway samples.
    private static int gaitFrame(float phase,int base,int mid){
        int sample=((int)Math.floor(phase*2f+.5f))&15;
        return (sample&1)==0?base+(sample>>1):mid+(sample>>1);
    }
    private int motionFrame(int actorIndex,int frame){
        return frame<0||frame>=64?0:motionFrames[actorIndex][frame];
    }
    private void setFrame(TransformManager tm,int actorIndex,int frame){
        int previous=visibleFrame[actorIndex];
        if(previous==frame)return;
        visibleFrame[actorIndex]=frame;
        int count=actorIndex==0?64:56;
        for(int i=0;i<count;i++){
            if(previous>=0 && i!=previous && i!=frame)continue;
            int e=motionFrame(actorIndex,i);if(e==0)continue;
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,0,i==frame?0:-100,0);
            tm.setTransform(tm.getInstance(e),tempMatrix);
        }
    }
    private final float[] npcCarSin=new float[9],npcCarCos=new float[9];
    private boolean npcCarClear(float x,float z,float nx,float nz){
        for(int i=0;i<9;i++){
            int k=i<6?29+i*3:i==6?20:143+(i-7)*3;
            if(VehicleFootprint.blocksMove(x,z,nx,nz,gameState[k],gameState[k+1],gameState[k+2]))return false;
        }
        for(int i=0;i<6;i++){
            int k=201+i*4;if(gameState[k+3]==0)continue;
            if(VehicleFootprint.blocksMove(x,z,nx,nz,gameState[k],gameState[k+1],gameState[k+2]))return false;
        }
        for(int i=0;i<3;i++){
            int k=192+i*3;
            if(VehicleFootprint.blocksMove(x,z,nx,nz,gameState[k],gameState[k+1],gameState[k+2]))return false;
            k=267+i*6;
            if(VehicleFootprint.blocksMove(x,z,nx,nz,gameState[k],gameState[k+1],gameState[k+2]))return false;
        }
        return !VehicleFootprint.blocksMove(x,z,nx,nz,gameState[321],gameState[322],gameState[323]);
    }
    private boolean npcActorClear(int self,float x,float z){
        float oldX=npcX[self],oldZ=npcZ[self];
        for(int i=0;i<4;i++)if(i!=self&&PedestrianRecovery.blocksPerson(oldX,oldZ,x,z,npcX[i],npcZ[i]))return false;
        if(gameState[64]>-900&&PedestrianRecovery.blocksPerson(oldX,oldZ,x,z,gameState[64],gameState[65]))return false;
        if(PedestrianRecovery.blocksPerson(oldX,oldZ,x,z,gameState[182],gameState[183]))return false;
        for(int i=0;i<6;i++){
            int k=285+i*6;
            if(gameState[k+3]==1 && PedestrianRecovery.blocksPerson(oldX,oldZ,x,z,gameState[k],gameState[k+1]))return false;
        }
        if(gameState[330]>.5f&&PedestrianRecovery.blocksPerson(oldX,oldZ,x,z,gameState[327],gameState[328]))return false;
        return gameState[15]>.5f || !PedestrianRecovery.blocksPerson(oldX,oldZ,x,z,gameState[0],gameState[1]);
    }
    private final java.util.ArrayList<float[]>[] pavementRoutes=new java.util.ArrayList[2];
    private final int[] routeIndex={-1,-1,-1,-1},routeDirection={0,0,0,0};
    private final float[] npcFacing=new float[4],walkWait=new float[4],npcSpeed=new float[4];
    private final int[] walkDestination={-1,-1,-1,-1},npcDebugState=new int[4];
    private final PedestrianRecovery[] pedestrianRecovery={new PedestrianRecovery(),new PedestrianRecovery(),new PedestrianRecovery(),new PedestrianRecovery()};
    private final float[] pedestrianDebug=new float[4*10];
    private static final float[] WALK_PACE={.84f,1.12f,1.27f,.96f};
    private final java.util.Random pedestrianRandom=new java.util.Random(4813);
    private void chooseWalkDestination(int i,int length){
        int at=routeIndex[i],dir=routeDirection[i];
        if(at<8)dir=1;else if(at>length-9)dir=-1;
        else if(pedestrianRandom.nextFloat()<.24f)dir=-dir;
        routeDirection[i]=dir;
        walkDestination[i]=Math.max(0,Math.min(length-1,at+dir*(20+pedestrianRandom.nextInt(75))));
        walkWait[i]=.6f+pedestrianRandom.nextFloat()*3.4f;
    }
    private java.util.ArrayList<float[]> pavementRoute(int side){
        int slot=side<0?0:1;
        if(pavementRoutes[slot]!=null)return pavementRoutes[slot];
        java.util.ArrayList<float[]> points=new java.util.ArrayList<>();
        java.util.ArrayList<float[]> anchors=new java.util.ArrayList<>();
        anchors.add(new float[]{side*6.2f,43});
        anchors.add(new float[]{side*6.2f,-33.5f});
        anchors.add(new float[]{side*7.4f,-35.9f});
        for(int j=0;j<=16;j++){
            double angle=.73-j*(1.13/16);
            anchors.add(new float[]{side*(float)(11.3*Math.cos(angle)), -45+(float)(11.3*Math.sin(angle))});
        }
        points.add(anchors.get(0));
        for(int j=1;j<anchors.size();j++){
            float[] a=anchors.get(j-1),b=anchors.get(j);
            int steps=Math.max(1,(int)Math.ceil(Math.hypot(b[0]-a[0],b[1]-a[1])/.5));
            for(int k=1;k<=steps;k++)points.add(new float[]{a[0]+(b[0]-a[0])*k/steps,a[1]+(b[1]-a[1])*k/steps});
        }
        pavementRoutes[slot]=points;return points;
    }
    private void updatePedestrians(float dt){
        for(int i=0;i<9;i++){
            int k=i<6?29+i*3:i==6?20:143+(i-7)*3;
            npcCarSin[i]=(float)Math.sin(gameState[k+2]);npcCarCos[i]=(float)Math.cos(gameState[k+2]);
        }
        updateNpcTalk(dt);
        if(npcFear>0)npcFear-=dt;
        TransformManager tm=engine.getTransformManager();
        for(int i=0;i<4;i++){
            boolean held=(int)gameState[260]==19+i;
            if(held){npcX[i]=gameState[261];npcZ[i]=gameState[263];routeIndex[i]=-1;}
            int generation=(int)gameState[1294+i];
            if(generation!=pedestrianGeneration[i]){
                pedestrianGeneration[i]=generation;
                java.util.ArrayList<float[]> r=pavementRoute(i%2==0?-1:1);
                int far=0;float best=-1;
                for(int j=0;j<r.size();j++){
                    float[] q=r.get(j);float d=(float)Math.hypot(q[0]-npcX[i],q[1]-npcZ[i]);
                    if(d>best){best=d;far=j;}
                }
                npcX[i]=r.get(far)[0];npcZ[i]=r.get(far)[1];routeIndex[i]=-1;walkWait[i]=0;npcFallPose[i]=0;
            }
            float pace=(npcFear>0?3.5f: WALK_PACE[i])*(gameState[1272+i]>0?.55f:1f);
            float oldX=npcX[i],oldZ=npcZ[i];
            int side=i%2==0?-1:1;
            java.util.ArrayList<float[]> route=pavementRoute(side);
            if(routeIndex[i]<0){
                float best=Float.MAX_VALUE;int nearest=0;
                for(int j=0;j<route.size();j++){
                    float[] q=route.get(j);float d=(float)Math.hypot(q[0]-npcX[i],q[1]-npcZ[i]);
                    if(d<best){best=d;nearest=j;}
                }
                routeIndex[i]=nearest;routeDirection[i]=(npcDirection[i]>0?-1:1)*(i>=2?-1:1);
                chooseWalkDestination(i,route.size());
            }
            if(routeIndex[i]==walkDestination[i])chooseWalkDestination(i,route.size());
            int next=routeIndex[i]+routeDirection[i];
            if(next<0||next>=route.size()){routeDirection[i]*=-1;next=routeIndex[i]+routeDirection[i];}
            float[] goal=route.get(next);
            float dx=goal[0]-npcX[i],dz=goal[1]-npcZ[i],dist=(float)Math.hypot(dx,dz);
            int reason=held || i==talkA || i==talkB ? PedestrianRecovery.WAIT :
                gameState[186+i]>0 ? PedestrianRecovery.FALL : PedestrianRecovery.UNKNOWN;
            if(reason==0 && dist<=.0001f){routeIndex[i]=next;reason=PedestrianRecovery.WAIT;}
            if(walkWait[i]>0){walkWait[i]-=dt;if(reason==0 && npcFear<=0)reason=PedestrianRecovery.WAIT;}
            if(reason==0 && dist>.0001f){
                float step=Math.min(dist,pace*dt),nx=npcX[i]+dx/dist*step,nz=npcZ[i]+dz/dist*step;
                if(gameState[15]<.5f && PedestrianRecovery.approachesPlayer(npcX[i],npcZ[i],nx,nz,gameState[0],gameState[1]))
                    reason=PedestrianRecovery.PLAYER;
                else if(!npcWorldClear(nx,nz))reason=PedestrianRecovery.WORLD;
                else if(!npcCarClear(npcX[i],npcZ[i],nx,nz))reason=PedestrianRecovery.VEHICLE;
                else if(!npcActorClear(i,nx,nz))reason=PedestrianRecovery.PERSON;
                else {
                    npcX[i]=nx;npcZ[i]=nz;npcFacing[i]=(float)Math.toDegrees(Math.atan2(dx,-dz));
                    if(step>=dist-.0001f)routeIndex[i]=next;
                }
            }
            float moved=(float)Math.hypot(npcX[i]-oldX,npcZ[i]-oldZ);
            if(pedestrianRecovery[i].tick(dt,reason,moved>.00001f)){
                // The next point becomes the virtual start of the reversed segment.
                routeIndex[i]=next;routeDirection[i]*=-1;
                walkDestination[i]=Math.max(0,Math.min(route.size()-1,routeIndex[i]+routeDirection[i]*40));
                walkWait[i]=0;
            }
            npcSpeed[i]=dt>0?moved/dt:0;
            npcDebugState[i]=reason==PedestrianRecovery.FALL?3:moved>.00001f?1:2;
            npcGait[i]=(npcGait[i]+moved*(npcFear>0?6.06f:8f))%8;
            int npcFrame=moved>.0005f&&gameState[186+i]<=0?gaitFrame(npcGait[i],npcFear>0?9:0,npcFear>0?48:40):8;
            setFrame(tm,i+1,npcFrame);
            int e=npcRoots[i];if(e==0)continue;
            actorContact(tm,1+i,npcX[i],actorGround(npcX[i],npcZ[i],18+i),npcZ[i],(float)Math.toRadians(npcVisualYaw[i]),true);
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,npcX[i],actorGround(npcX[i],npcZ[i],18+i),npcZ[i]);
            int partner=i==talkA?talkB:i==talkB?talkA:-1;
            float face=i==talkInspectorPartner&&talkRemaining>0?(float)Math.toDegrees(Math.atan2(gameState[64]-npcX[i],-(gameState[65]-npcZ[i]))):partner>=0?(float)Math.toDegrees(Math.atan2(npcX[partner]-npcX[i],-(npcZ[partner]-npcZ[i]))):i==talkA?(float)Math.toDegrees(Math.atan2(gameState[0]-npcX[i],-(gameState[1]-npcZ[i]))):npcFacing[i];
            npcVisualYaw[i]+=((face-npcVisualYaw[i]+540f)%360f-180f)*Math.min(1f,dt*9f);
            Matrix.rotateM(tempMatrix,0,-npcVisualYaw[i],0,1,0);
            float target=gameState[1250+i]!=0?90f:0f;
            npcFallPose[i]+=Math.max(-180f*dt,Math.min(300f*dt,target-npcFallPose[i]));
            Matrix.translateM(tempMatrix,0,0,.24f*npcFallPose[i]/90f,0);
            Matrix.rotateM(tempMatrix,0,npcFallPose[i],1,0,0);
            tm.setTransform(tm.getInstance(e),tempMatrix);
        }
    }
    private final int[] outdoorLights=new int[23];
    private final float[] outdoorLastPower=new float[23];
    private boolean outdoorPowerReady=false;
    private final int[] streetPoleEntities=new int[19];
    private final float[] shownPoleAngles=new float[19];
    private static final float[] POLE_X={-11.25f,-5.75f,-5.75f,-5.75f,-5.75f,11.25f,5.75f,5.75f,5.75f,5.75f,-44,-12,12,44,7.15f,5.7f,-5.7f,-8.4f,8.4f};
    private static final float[] POLE_Z={-45,-20,9,30,44,-45,-20,9,30,44,55,55,55,55,6.5f,-6.1f,-22.5f,-9.7f,-18.3f};
    private int yardGuardEntity, inspectorBaton;
    private int workshopGate,cellGate,officerWalker,dutyOfficer,actionFlags;
    private final int[] stationStaff=new int[2], trashEntities=new int[10];
    private float officerLastX,officerLastZ,officerGait; private boolean officerTracked;
    private final int[][] panelEntities=new int[9][7];
    private final float[][][] panelRest=new float[9][7][16];
    private final int[] taxiPanels=new int[6];
    private final int[] taxiGlass=new int[2];
    private final boolean[] taxiGlassBroken=new boolean[2];
    private final float[][] taxiPanelRest=new float[6][16];
    private float taxiFront=Float.NaN,taxiRear=Float.NaN,taxiLeft=Float.NaN,taxiRight=Float.NaN;
    private void updateTaxiPanels(TransformManager tm){
        float front=gameState[386],rear=gameState[387],left=gameState[388],right=gameState[389];
        if(front==taxiFront&&rear==taxiRear&&left==taxiLeft&&right==taxiRight)return;
        taxiFront=front;taxiRear=rear;taxiLeft=left;taxiRight=right;
        for(int i=0;i<2;i++){
            boolean broken=(i==0?front:rear)>.53f;
            if(taxiGlass[i]==0||broken==taxiGlassBroken[i])continue;
            if(broken)scene.removeEntity(taxiGlass[i]);else scene.addEntity(taxiGlass[i]);
            taxiGlassBroken[i]=broken;
        }
        for(int i=0;i<6;i++)if(taxiPanels[i]!=0){
            float severity=i<2?front:i==2?left:i==4?right:rear;
            boolean nose=i<3||i==4;
            float s=severity*severity*.35f+severity*.65f;
            System.arraycopy(taxiPanelRest[i],0,tempMatrix,0,16);
            tempMatrix[14]+=(nose?-.34f:.29f)*s;
            tempMatrix[13]+=(i==0?.14f:-.11f)*s;
            Matrix.rotateM(tempMatrix,0,(i==0?-23f:12f)*s,1,0,0);
            Matrix.rotateM(tempMatrix,0,(i%2==0?7f:-8f)*s,0,0,1);
            Matrix.scaleM(tempMatrix,0,1-.035f*s,1-.10f*s,1-.15f*s);
            if((i==2||i==4)&&severity>.48f || i==3&&rear>.55f || i==5&&rear>.75f)
                Matrix.scaleM(tempMatrix,0,0,0,0);
            tm.setTransform(tm.getInstance(taxiPanels[i]),tempMatrix);
        }
    }
    private final float[] lastFront=new float[9],lastRear=new float[9],lastLampL=new float[9],lastLampR=new float[9];
    private boolean panelCacheReady=false, lastRedOn=false,lastBlueOn=false, beaconCacheReady=false;
    private final float[] beamIntensity={-1f,-1f};
    private int beamConeMode=-1;
    private final int[] shownPaint=new int[6];
    private final ArrayList<ArrayList<MaterialInstance>> paints=new ArrayList<>();
    private final String[] finishNames={"Вишнёвый","Морская волна","Синий","Песочный","Графит"};
    private final float[][] finishes={{.50f,.036f,.045f},{.025f,.36f,.25f},{.04f,.16f,.60f},{.60f,.42f,.23f},{.075f,.080f,.09f}};
    private android.media.AudioTrack hornTrack;
    private void startHorn(){
        try{
            if(hornTrack!=null){hornTrack.release();hornTrack=null;}
            int rate=24000,n=rate;
            short[] pcm=new short[n];
            for(int i=0;i<n;i++){
                double t=2*Math.PI*i/rate;
                double v=.48*Math.sin(400*t)+.38*Math.sin(500*t)+.10*Math.sin(800*t)+.07*Math.sin(1000*t);
                pcm[i]=(short)(Math.max(-1,Math.min(1,v))*26000);
            }
            hornTrack=new android.media.AudioTrack.Builder()
                .setAudioAttributes(new android.media.AudioAttributes.Builder().setUsage(android.media.AudioAttributes.USAGE_GAME).setContentType(android.media.AudioAttributes.CONTENT_TYPE_MUSIC).build())
                .setAudioFormat(new android.media.AudioFormat.Builder().setSampleRate(rate).setEncoding(android.media.AudioFormat.ENCODING_PCM_16BIT).setChannelMask(android.media.AudioFormat.CHANNEL_OUT_MONO).build())
                .setBufferSizeInBytes(n*2).setTransferMode(android.media.AudioTrack.MODE_STATIC).build();
            int written=hornTrack.write(pcm,0,n);
            if(written<=0)throw new IllegalStateException("Horn PCM write "+written);
            hornTrack.setVolume(masterVolume());
            hornTrack.setLoopPoints(0,written,-1);
            hornTrack.play();
        }catch(Exception e){android.util.Log.w("District","Horn playback",e);if(hornTrack!=null){hornTrack.release();hornTrack=null;}}
    }
    private void stopHorn(){
        if(hornTrack!=null){try{hornTrack.stop();}catch(Exception ignored){}hornTrack.release();hornTrack=null;}
    }
    private android.media.SoundPool shotPool;
    private final int[] shotSounds=new int[3];
    private float recoil;
    private boolean custodyDialog=false;
    private float arrestAnim=0;
    private boolean arrestPending=false;
    private long nativeGame;
    private final float[] gameState = new float[1344], tempMatrix = new float[16];
    private FrameLayout root;
    private SurfaceView surface;
    private Hud hud;
    private TextView loading;
    private FrameLayout loadingScreen;
    private LoadingMeter loadingMeter;
    private int loadingPercent=0;
    private String loadingLabel="Загрузка игрового процесса…";

    private final class LoadingMeter extends android.view.View {
        private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
        LoadingMeter(){super(MainActivity.this);}
        @Override protected void onDraw(Canvas c){
            float w=getWidth(),h=getHeight(),d=getResources().getDisplayMetrics().density;
            float left=w*.21f,right=w*.79f,bottom=h-24*d,top=bottom-9*d;
            paint.setShader(new LinearGradient(0,top-55*d,0,h,0x00000000,0xB8000000,Shader.TileMode.CLAMP));
            c.drawRect(0,top-55*d,w,h,paint);paint.setShader(null);
            paint.setColor(0x995B6369);c.drawRoundRect(left,top,right,bottom,5*d,5*d,paint);
            paint.setColor(0xFFE5F4FF);
            if(loadingPercent>0)c.drawRoundRect(left,top,left+(right-left)*loadingPercent/100f,bottom,5*d,5*d,paint);
            paint.setColor(0xFFBFC8CF);paint.setStyle(Paint.Style.STROKE);paint.setStrokeWidth(d);
            c.drawRoundRect(left,top,right,bottom,5*d,5*d,paint);paint.setStyle(Paint.Style.FILL);
            paint.setTypeface(Typeface.create("sans-serif-condensed",Typeface.BOLD));
            paint.setTextSize(15*d);paint.setColor(Color.WHITE);paint.setTextAlign(Paint.Align.CENTER);
            c.drawText(loadingLabel,w*.5f,top-9*d,paint);
            paint.setTextAlign(Paint.Align.LEFT);
            c.drawText(loadingPercent+"%",right+10*d,bottom,paint);
        }
    }
    private boolean safeMode=false;
    private final java.util.concurrent.ExecutorService startupIO=java.util.concurrent.Executors.newSingleThreadExecutor();
    private final java.util.HashMap<String,byte[]> startupCache=new java.util.HashMap<>();
    private final java.util.HashMap<String,Integer> sceneNames=new java.util.HashMap<>();
    private final Handler startupHandler=new Handler(Looper.getMainLooper());
    private boolean loadingResources=false, warmingUp=false, oldCachesChecked=false;
    private final java.util.ArrayList<ByteBuffer> sceneBuffers=new java.util.ArrayList<>();
    private int districtIndex=0, warmupFrames=0;
    private long startupStarted;
    private void progress(int percent,String label){
        loadingPercent=Math.max(loadingPercent,Math.min(100,percent));
        loadingLabel=label;
        if(loadingMeter!=null)loadingMeter.invalidate();
    }
    private void stage(String name){
        getPreferences(0).edit().putString("startup_stage",name).commit();
        android.util.Log.i("District","Startup "+name);
    }
    private void startupError(Exception e){
        if(destroyed)return;
        android.util.Log.e("District","Initialization",e);
        loading.setText("Не удалось запустить 3D-сцену.\n"+e.getClass().getSimpleName()+": "+e.getMessage());
        loading.setVisibility(android.view.View.VISIBLE);
    }
    private int findSceneEntity(String name){
        Integer cached=sceneNames.get(name);if(cached!=null)return cached;
        int e=asset==null?0:asset.getFirstEntityByName(name);
        if(e==0)for(FilamentAsset part:extraAssets){e=part.getFirstEntityByName(name);if(e!=0)break;}
        sceneNames.put(name,e);return e;
    }
    private boolean running=false, ready=false, destroyed=false;
    private long prevNanos=0, statsNanos=0;
    private int frameCount=0, fps=0, quality=1;
    private boolean extendedMonitor=false; private String performanceExtra="";
    private int targetFps=30;
    private final int[] drawDistances={50,75,100,125,145};
    private int drawDistance=75;
    private volatile int trafficDensity=67,pedestrianDensity=67;
    private int appliedTraffic=-1,appliedPedestrians=-1;
    private final int[] ambientCars=new int[6],ambientDrivers=new int[6];
    private final int[] pedestrianGeneration=new int[4];
    private double projectionAspect=1.0;
    private final FramePacer framePacer=new FramePacer(30);
    private Choreographer choreographer;
    private String credits="";

    @Override public void onCreate(Bundle bundle) {
        super.onCreate(bundle);
        npcVoice=new android.speech.tts.TextToSpeech(this,status->{if(status==android.speech.tts.TextToSpeech.SUCCESS&&npcVoice!=null){int result=npcVoice.setLanguage(new java.util.Locale("ru","RU"));npcVoiceReady=result>=0;}});
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        immersive();
        choreographer=Choreographer.getInstance();
        trafficDensity=getPreferences(0).getInt("traffic_density",67);
        pedestrianDensity=getPreferences(0).getInt("pedestrian_density",67);
        drawDistance=getPreferences(0).getInt("draw_distance",75);
        if(drawDistance!=50&&drawDistance!=75&&drawDistance!=100&&drawDistance!=125&&drawDistance!=145)drawDistance=75;
        targetFps=getPreferences(0).getInt("target_fps",30)==60?60:30;framePacer.setFps(targetFps);
        root=new FrameLayout(this);
        root.setBackgroundColor(Color.rgb(13,20,24));
        surface=new SurfaceView(this);
        root.addView(surface,new FrameLayout.LayoutParams(-1,-1));
        hud=new Hud();root.addView(hud,new FrameLayout.LayoutParams(-1,-1));hud.setVisibility(android.view.View.GONE);
        loadingScreen=new FrameLayout(this);
        loadingScreen.setBackgroundColor(Color.BLACK);
        ImageView art=new ImageView(this);
        art.setScaleType(ImageView.ScaleType.FIT_XY);
        try(InputStream in=getAssets().open("loading_art.jpg")){
            art.setImageBitmap(BitmapFactory.decodeStream(in));
        }catch(IOException ignored){}
        loadingScreen.addView(art,new FrameLayout.LayoutParams(-1,-1));
        loadingMeter=new LoadingMeter();
        loadingScreen.addView(loadingMeter,new FrameLayout.LayoutParams(-1,-1));
        loading=new TextView(this);
        loading.setTextColor(Color.WHITE);loading.setGravity(Gravity.CENTER);loading.setTextSize(18);
        loading.setBackgroundColor(0xCC131B1F);loading.setVisibility(android.view.View.GONE);
        loadingScreen.addView(loading,new FrameLayout.LayoutParams(-1,-2,Gravity.CENTER));
        root.addView(loadingScreen,new FrameLayout.LayoutParams(-1,-1));
        setContentView(root);
        String previous=getPreferences(0).getString("startup_stage","");
        safeMode=!previous.isEmpty();
        if(safeMode){loadingLabel="Безопасный запуск…";loadingMeter.invalidate();}
        startupStarted=android.os.SystemClock.elapsedRealtime();
        startupHandler.postDelayed(this::prepareStartup,120);
    }
    private byte[] readRaw(String name) throws IOException {
        try(InputStream s=getAssets().open(name);ByteArrayOutputStream o=new ByteArrayOutputStream()){
            byte[] buf=new byte[32768];int n;while((n=s.read(buf))!=-1)o.write(buf,0,n);return o.toByteArray();
        }
    }
    private ByteBuffer readDirectAsset(String name) throws IOException {
        // APK assets may be compressed. Cache the extracted district by installed app update.
        // A temporary file prevents interrupted launches from leaving a partial cache entry.
        try{
            android.content.pm.PackageInfo info=getPackageManager().getPackageInfo(getPackageName(),0);
            File parent=new File(getCacheDir(),"district-startup");
            File dir=new File(parent,Long.toString(info.lastUpdateTime));
            if(!oldCachesChecked){
                oldCachesChecked=true;
                File[] old=parent.listFiles();
                if(old!=null)for(File folder:old)if(folder.isDirectory()&&!folder.equals(dir)){
                    File[] entries=folder.listFiles();
                    if(entries!=null)for(File entry:entries)if(entry.isFile())entry.delete();
                    folder.delete();
                }
            }
            if(!dir.isDirectory()&&!dir.mkdirs()&&!dir.isDirectory())throw new IOException("Cache directory");
            File target=new File(dir,name);
            int expected;
            try(InputStream in=getAssets().open(name)){expected=in.available();}
            if(expected<=0)throw new IOException("Empty district");
            if(!target.isFile()||target.length()!=expected){
                File temp=File.createTempFile("district-",".tmp",dir);
                try{
                    try(InputStream in=getAssets().open(name);FileOutputStream out=new FileOutputStream(temp)){
                        byte[] block=new byte[32768];int n;while((n=in.read(block))!=-1)out.write(block,0,n);
                    }
                    if(temp.length()!=expected)throw new IOException("Incomplete district cache");
                    try{
                        java.nio.file.Files.move(temp.toPath(),target.toPath(),java.nio.file.StandardCopyOption.ATOMIC_MOVE,java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                    }catch(java.nio.file.AtomicMoveNotSupportedException e){
                        java.nio.file.Files.move(temp.toPath(),target.toPath(),java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                    }
                }finally{if(temp.exists())temp.delete();}
            }
            try(RandomAccessFile file=new RandomAccessFile(target,"r")){
                return file.getChannel().map(java.nio.channels.FileChannel.MapMode.READ_ONLY,0,expected).order(ByteOrder.nativeOrder());
            }
        }catch(Exception cacheError){
            android.util.Log.i("District","District cache unavailable, reading APK",cacheError);
        }
        try(InputStream in=getAssets().open(name)){
            int length=in.available();
            if(length<=0)throw new IOException("Empty asset: "+name);
            ByteBuffer result=ByteBuffer.allocateDirect(length).order(ByteOrder.nativeOrder());
            byte[] block=new byte[32768];
            while(result.hasRemaining()){
                int n=in.read(block,0,Math.min(block.length,result.remaining()));
                if(n<0)throw new EOFException(name);
                if(n>0)result.put(block,0,n);
            }
            result.flip();return result;
        }
    }
    private byte[] read(String name) throws IOException {
        byte[] cached=startupCache.remove(name);
        return cached!=null?cached:readRaw(name);
    }
    private void prepareStartup(){
        if(destroyed)return;
        progress(1,"Подготовка ресурсов…");
        startupIO.execute(()->{
            java.util.HashMap<String,byte[]> data=new java.util.HashMap<>();
            String[] files={"assets_ibl.ktx","assets_skybox.ktx","spawn_paints.txt","city_paints.txt","traffic_paints.txt","paint_parts.txt","wheel_parts.txt","colliders.bin","credits.txt"};
            try{
                for(String f:files){
                    try{data.put(f,readRaw(f));}
                    catch(IOException e){if(!f.endsWith(".ktx"))throw e;}
                }
                startupHandler.post(()->{if(!destroyed){startupCache.putAll(data);progress(10,"Подготовка движка…");startupHandler.post(this::initialize);}});
            }catch(Exception e){startupHandler.post(()->startupError(e));}
        });
    }
    private final FilamentAsset[] districtAssets=new FilamentAsset[10];
    private final int[] districtWet=new int[10],districtNight=new int[10];
    private final long[] districtRetry=new long[10];
    private int districtPending=-1;
    private FilamentAsset districtLoading;
    private ByteBuffer districtBuffer;
    private float streamClock;
    private void updateDistrictStreaming(float dt){
        if(destroyed||assetLoader==null||resourceLoader==null)return;
        if(districtLoading!=null){
            try{
                resourceLoader.asyncUpdateLoad();
                if(resourceLoader.asyncGetLoadProgress()>=1){
                    scene.addEntities(districtLoading.getEntities());
                    districtWet[districtPending]=districtLoading.getFirstEntityByName("WetDistrict");
                    districtNight[districtPending]=districtLoading.getFirstEntityByName("NightDistrict");
                    if(!nightVisible&&districtNight[districtPending]!=0)scene.removeEntity(districtNight[districtPending]);
                    if(!wetVisible&&districtWet[districtPending]!=0)scene.removeEntity(districtWet[districtPending]);
                    districtLoading.releaseSourceData();districtAssets[districtPending]=districtLoading;
                    districtLoading=null;districtBuffer=null;districtPending=-1;loadingResources=false;
                }
            }catch(Exception e){districtLoadFailed(e);}
        }
        streamClock-=dt;
        if(streamClock>0||districtPending>=0||gameState[48]>0)return;
        streamClock=.3f;long now=android.os.SystemClock.elapsedRealtime();
        float best=Float.POSITIVE_INFINITY;int next=-1;
        float focusX=freeCam?freeX:gameState[0],focusZ=freeCam?freeZ:gameState[1];
        for(int i=0;i<districtAssets.length;i++){
            float distance=WorldLayout.distance(i,focusX,focusZ);
            if(districtAssets[i]!=null&&distance>205){
                scene.removeEntities(districtAssets[i].getEntities());
                assetLoader.destroyAsset(districtAssets[i]);districtAssets[i]=null;districtWet[i]=districtNight[i]=0;
            }
            if(districtAssets[i]==null&&distance<145&&distance<best&&now>=districtRetry[i]){
                best=distance;next=i;
            }
        }
        if(next<0)return;
        final int index=next;districtPending=index;
        startupIO.execute(()->{
            try{
                ByteBuffer data=readDirectAsset("extension"+index+".glb");
                startupHandler.post(()->{
                    if(destroyed)return;
                    try{
                        districtBuffer=data;districtLoading=assetLoader.createAsset(data);
                        if(districtLoading==null||!resourceLoader.asyncBeginLoad(districtLoading))
                            throw new IOException("District load "+index);
                        loadingResources=true;
                    }catch(Exception e){districtLoadFailed(e);}
                });
            }catch(Exception e){startupHandler.post(()->{if(!destroyed)districtLoadFailed(e);});}
        });
    }
    private void districtLoadFailed(Exception e){
        if(districtPending>=0)districtRetry[districtPending]=android.os.SystemClock.elapsedRealtime()+10000;
        if(loadingResources){resourceLoader.asyncCancelLoad();loadingResources=false;}
        if(districtLoading!=null){assetLoader.destroyAsset(districtLoading);districtLoading=null;}
        districtBuffer=null;districtPending=-1;android.util.Log.w("District","District streaming failed",e);
    }
    private float[] terrainBoxes;
    private TerrainQueries terrainQueries;
    private float groundHeight(float x,float z){
        float r=(float)Math.hypot(x,z+45);
        float h=terrainQueries==null?0:terrainQueries.groundHeight(x,z);
        if(r>=10.3f&&r<=12.3f&&Math.abs(x)>=7.1f&&z>=-50.4f)h=Math.max(h,.15f);
        return h;
    }
    private boolean npcWorldClear(float x,float z){return terrainQueries==null||terrainQueries.worldClear(x,z);}
    private float[] boxes() throws IOException {
        byte[] a=read("colliders.bin"),b=read("extension_colliders.bin");
        byte[] bytes=new byte[a.length+b.length];
        System.arraycopy(a,0,bytes,0,a.length);System.arraycopy(b,0,bytes,a.length,b.length);
        if(bytes.length%24!=0)throw new IOException("Invalid collision cache");
        FloatBuffer f=ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN).asFloatBuffer();
        float[] values=new float[f.remaining()];f.get(values);return values;
    }
    private void initialize(){
        if(destroyed)return;
        try{
            stage("engine");
            Gltfio.init();
            engine=Engine.create(Engine.Backend.OPENGL);
            renderer=engine.createRenderer();
            configureFrameRate();
            view=engine.createView();
            scene=engine.createScene();
            cameraEntity=EntityManager.get().create();
            camera=engine.createCamera(cameraEntity);
            camera.setExposure(11f,1f/125f,100f);
            view.setScene(scene);view.setCamera(camera);
            colorGrading=new ColorGrading.Builder().toneMapping(ColorGrading.ToneMapping.ACES)
                .contrast(1.025f).saturation(1.035f).build(engine);
            view.setColorGrading(colorGrading);
            // Real-time directional sunlight, cascade shadows, ambient sky radiance.
            stage("sun");
            sunEntity=EntityManager.get().create();
            LightManager.ShadowOptions shadows=new LightManager.ShadowOptions();
            shadows.mapSize=new int[]{512,1024,2048}[Math.max(0,Math.min(2,graphicsOption("shadowmap",2)))];shadows.shadowCascades=1;shadows.shadowFar=new float[]{20,40,60,75,100}[Math.max(0,Math.min(4,graphicsOption("shadowfar",3)))];
            new LightManager.Builder(LightManager.Type.SUN)
                .color(1.0f,.94f,.82f).intensity(100000f).direction(.46f,-1f,.33f)
                .sunAngularRadius(.75f).castShadows(!safeMode).shadowOptions(shadows).build(engine,sunEntity);
            scene.addEntity(sunEntity);
            stage("ambient light");
            float[] sh=new float[27];sh[0]=1.05f;sh[1]=1.10f;sh[2]=1.15f;
            ibl=new IndirectLight.Builder().irradiance(3,sh).intensity(35000f).build(engine);
            scene.setIndirectLight(ibl);
            sky=new Skybox.Builder().color(.33f,.54f,.79f,1f).build(engine);
            scene.setSkybox(sky);
            if(!safeMode)try {
                stage("KTX sky");
                byte[] lightData=read("assets_ibl.ktx"), skyData=read("assets_skybox.ktx");
                Utils.INSTANCE.init();
                KTX1Loader.IndirectLightBundle lightBundle=KTX1Loader.INSTANCE.createIndirectLight(engine,(ByteBuffer)ByteBuffer.allocateDirect(lightData.length).put(lightData).flip(),new KTX1Loader.Options());
                IndirectLight photo=lightBundle.getIndirectLight();iblCubemap=lightBundle.getCubemap();
                if(photo==null)throw new IOException("KTX irradiance is missing");
                KTX1Loader.SkyboxBundle skyBundle=KTX1Loader.INSTANCE.createSkybox(engine,(ByteBuffer)ByteBuffer.allocateDirect(skyData.length).put(skyData).flip(),new KTX1Loader.Options());
                Skybox photographicSky=skyBundle.getSkybox();skyCubemap=skyBundle.getCubemap();
                if(photographicSky==null)throw new IOException("KTX skybox is missing");
                photo.setIntensity(26000f);
                scene.setIndirectLight(photo);scene.setSkybox(photographicSky);
                engine.destroyIndirectLight(ibl);engine.destroySkybox(sky);
                ibl=photo;sky=photographicSky;
            } catch(Exception e) {android.util.Log.i("District","Photographic sky not bundled; using analytic lighting");}
            nightSky=new Skybox.Builder().color(.018f,.028f,.055f,1f).build(engine);
            android.util.Log.i("District","INIT: lighting ready");
            quality=safeMode?0:graphicsOption("preset",1);applyGraphics();
            startupHandler.post(this::prepareMaterials);
        }catch(Exception e){startupError(e);}
    }
    private void prepareMaterials(){
        if(destroyed)return;
        try{
            progress(18,"Подготовка материалов…");
            stage("materials");
            materialProvider=new UbershaderProvider(engine);
            assetLoader=new AssetLoader(engine,materialProvider,EntityManager.get());
            resourceLoader=new ResourceLoader(engine);
            districtIndex=0;
            queueDistrict();
        }catch(Exception e){startupError(e);}
    }
    private void queueDistrict(){
        if(destroyed)return;
        final int index=districtIndex;
        String[] labels={"Загрузка начального района…","Загрузка соседних кварталов…","Загрузка дальних кварталов…"};
        progress(20+index*19,labels[index]);stage("district "+index);
        startupIO.execute(()->{
            try{
                ByteBuffer direct=readDirectAsset("district"+index+".glb");
                startupHandler.post(()->{
                    if(destroyed)return;
                    try{
                        sceneBuffers.add(direct);
                        FilamentAsset part=assetLoader.createAsset(direct);
                        if(part==null)throw new IOException("District GLB parsing failed: "+index);
                        if(index==0)asset=part;else extraAssets.add(part);
                        if(!resourceLoader.asyncBeginLoad(part))throw new IOException("District resource loading failed: "+index);
                        loadingResources=true;pollDistrict(part);
                    }catch(Exception e){startupError(e);}
                });
            }catch(Exception e){startupHandler.post(()->startupError(e));}
        });
    }
    private void pollDistrict(FilamentAsset part){
        if(destroyed||!loadingResources)return;
        try{
            resourceLoader.asyncUpdateLoad();
            float fraction=resourceLoader.asyncGetLoadProgress();
            progress(20+districtIndex*19+(int)(19*Math.max(0,Math.min(1,fraction))),
                new String[]{"Загрузка начального района…","Загрузка соседних кварталов…","Загрузка дальних кварталов…"}[districtIndex]);
            if(fraction<1f){
                startupHandler.postDelayed(()->pollDistrict(part),16);return;
            }
            loadingResources=false;
            scene.addEntities(part.getEntities());
            if(++districtIndex<3){startupHandler.post(this::queueDistrict);return;}
            progress(77,"Подготовка объектов и физики…");
            startupHandler.post(this::finishSceneInitialization);
        }catch(Exception e){startupError(e);}
    }
    private void finishSceneInitialization(){
        if(destroyed)return;
        try{
            actor=findSceneEntity("PlayerRoot");
            disguiseActor=findSceneEntity("PlayerDisguise");
            for(int i=0;i<actorContacts.length;i++)actorContacts[i]=findSceneEntity("ContactActor"+i);
            String[] motionActors={"PlayerRoot","NPC0","NPC1","NPC2","NPC3","OfficerWalk"};
            for(int i=0;i<motionActors.length;i++)
                for(int j=0;j<64;j++){
                    String suffix=motionSuffix(j);
                    if(suffix!=null)motionFrames[i][j]=findSceneEntity(motionActors[i]+"_"+suffix);
                }
            for(int j=0;j<64;j++){
                String suffix=motionSuffix(j);
                if(suffix!=null)playerOfficerFrames[j]=findSceneEntity("PlayerOfficer_"+suffix);
            }
            for(int j=0;j<4;j++)playerOfficerFrames[64+j]=findSceneEntity("PlayerOfficer_Crouch"+(j+1));
            for(int i=0;i<5;i++){
                String name=i==0?"PlayerRoot":"NPC"+(i-1);
                for(int j=0;j<9;j++)animatedFrames[i][j]=findSceneEntity(name+"_"+(j==8?"Idle":"Walk"+j));
                if(i>0)npcRoots[i-1]=findSceneEntity(name);
            }
            workshopGate=findSceneEntity("WorkshopGate");
            yardBarrier=findSceneEntity("PoliceYardBarrier");
            chiefKeys=findSceneEntity("ChiefKeys");
            staffDoor=findSceneEntity("StaffDoor");lockerDoor=findSceneEntity("LockerDoor");inspectorUniform=findSceneEntity("InspectorUniform");dpsIdCard=findSceneEntity("DpsIdCard");
            for(int i=0;i<2;i++)yardVehicles[i]=findSceneEntity("YardPolice"+i);
            cellGate=findSceneEntity("CellGate");
            officerWalker=findSceneEntity("OfficerWalk");
            for(int j=0;j<9;j++)animatedFrames[5][j]=findSceneEntity("OfficerWalk_"+(j==8?"Idle":"Walk"+j));
            for(int i=0;i<9;i++)stationPoses[i]=findSceneEntity("StationOfficerPose"+i);
            stationProp=findSceneEntity("StationOfficerProp");
            initializeCity();
            initializeDistrictPedestrians();
            for(int i=0;i<6;i++){
                ambientCars[i]=findSceneEntity("AmbientCar"+i);
                ambientDrivers[i]=findSceneEntity("AmbientDriver"+i);
            }
            RenderableManager renderables=engine.getRenderableManager();
            for(int i=0;i<6;i++){
                paints.add(new ArrayList<>());spawnedPaints.add(new ArrayList<>());
                spawnedEntities[i]=findSceneEntity("SpawnCar"+i);
            }
            for(int i=0;i<3;i++)cityPaints.add(new ArrayList<>());
            for(int i=0;i<3;i++)trafficPaints.add(new ArrayList<>());
            for(String row:new String(read("traffic_paints.txt"),StandardCharsets.UTF_8).split("\n")){
                String[] f=row.trim().split(" ");if(f.length!=2)continue;
                int e=findSceneEntity(f[0]);if(e==0)continue;
                int slot=f[0].charAt("TrafficCar".length())-'0';
                trafficPaints.get(slot).add(renderables.getMaterialInstanceAt(renderables.getInstance(e),Integer.parseInt(f[1])));
            }
            for(String row:new String(read("city_paints.txt"),StandardCharsets.UTF_8).split("\n")){
                String[] f=row.trim().split(" ");if(f.length!=2)continue;
                int e=findSceneEntity(f[0]);if(e==0)continue;
                int slot=f[0].charAt(7)-'0';
                cityPaints.get(slot).add(renderables.getMaterialInstanceAt(renderables.getInstance(e),Integer.parseInt(f[1])));
            }
            for(String row:new String(read("spawn_paints.txt"),StandardCharsets.UTF_8).split("\n")){
                String[] f=row.trim().split(" ");if(f.length!=2)continue;
                int e=findSceneEntity(f[0]);if(e==0)continue;
                int slot=f[0].charAt(8)-'0';
                spawnedPaints.get(slot).add(renderables.getMaterialInstanceAt(renderables.getInstance(e),Integer.parseInt(f[1])));
            }
            for(String row:new String(read("paint_parts.txt"),StandardCharsets.UTF_8).split("\n")){
                String[] fields=row.trim().split(" ");
                int e=findSceneEntity(fields[0]);
                if(e==0)continue;
                int car=fields[0].charAt("CarFallback".length())-'0';
                MaterialInstance material=renderables.getMaterialInstanceAt(renderables.getInstance(e),Integer.parseInt(fields[1]));
                paints.get(car).add(material);
            }
            String[] parts={"bonnet","grille_bars","headlamp_lens_L","boot","taillamp_lens_R","headlamp_lens_R","taillamp_lens_L"};
            TransformManager transforms=engine.getTransformManager();
            String[] poloCars={"SpawnCar5","TrafficCar0","CityCar0","TrafficCar1"};
            for(int i=0;i<poloCars.length;i++){
                int e=poloSteering[i]=findSceneEntity(poloCars[i]+"_steering_wheel");
                if(e!=0)transforms.getTransform(transforms.getInstance(e),poloSteeringRest[i]);
            }
            String[] trafficParts={"wheel_FL","wheel_FR","wheel_RL","wheel_RR","steer_FL","steer_FR"};
            for(int slot=0;slot<2;slot++)for(int i=0;i<6;i++){
                int e=trafficPoloWheels[slot][i]=findSceneEntity("TrafficCar"+slot+"_"+trafficParts[i]);
                if(e!=0)transforms.getTransform(transforms.getInstance(e),trafficPoloWheelRest[slot][i]);
            }
            String[] taxiParts={"bonnet","grille_bars","headlamp_lens_L","taillamp_lens_R","headlamp_lens_R","taillamp_lens_L"};
            for(int i=0;i<6;i++){
                int e=taxiPanels[i]=findSceneEntity("SpawnCar5_"+taxiParts[i]);
                if(e!=0)transforms.getTransform(transforms.getInstance(e),taxiPanelRest[i]);
            }
            taxiGlass[0]=findSceneEntity("SpawnCar5_glass_windshield");
            taxiGlass[1]=findSceneEntity("SpawnCar5_glass_rear");
            for(int i=0;i<9;i++)for(int j=0;j<parts.length;j++){
                String prefix=i<6?"CarFallback"+i:i==6?"PoliceCar":"YardPolice"+(i-7);
                int e=findSceneEntity(prefix+"_"+parts[j]);
                panelEntities[i][j]=e;
                if(e!=0)transforms.getTransform(transforms.getInstance(e),panelRest[i][j]);
            }
            for(int j=0;j<4;j++){
                crouchFrames[j]=findSceneEntity("PlayerRoot_Crouch"+(j+1));
                if(crouchFrames[j]!=0)scene.removeEntity(crouchFrames[j]);
            }
            for(String name:new String(read("wheel_parts.txt"),StandardCharsets.UTF_8).split("\\n")){
                int e=findSceneEntity(name);if(e==0)continue;
                WheelPose w=new WheelPose();w.entity=e;w.car=name.startsWith("SpawnCar")?9+name.charAt(8)-'0':name.startsWith("PoliceCar")?6:name.startsWith("YardPolice")?7+name.charAt(10)-'0':name.charAt(11)-'0';
                if(w.car<0||w.car>14)continue;
                String lower=name.toLowerCase(Locale.ROOT);
                w.steering=lower.contains("_steer_");
                w.mirrored=lower.endsWith("_fr")||lower.endsWith("_rr");
                transforms.getTransform(transforms.getInstance(e),w.rest);wheels.add(w);
            }
            for(int i=0;i<18;i++){
                String prefix=i<6?"CarFallback"+i:i==6?"PoliceCar":i<9?"YardPolice"+(i-7):i<15?"SpawnCar"+(i-9):"TrafficCar"+(i-15);
                driverDoors[i]=findSceneEntity(prefix+"_door_FL");
                String[] sides={"FR","RL","RR"};
                for(int j=0;j<3;j++){
                    int e=otherDoors[i][j]=findSceneEntity(prefix+"_door_"+sides[j]);
                    if(e!=0)transforms.getTransform(transforms.getInstance(e),otherDoorRest[i][j]);
                }
                if(driverDoors[i]!=0)transforms.getTransform(transforms.getInstance(driverDoors[i]),driverDoorRest[i]);
            }
            pistolEntity=findSceneEntity("Pistol");rifleEntity=findSceneEntity("Rifle");playerBaton=findSceneEntity("PlayerBaton");batonPickup=findSceneEntity("BatonPickup");
            flashlightModel=findSceneEntity("Flashlight");
            for(int outfit=0;outfit<2;outfit++){
                viewFlashGrip[outfit]=findSceneEntity("ViewFlashlightGrip"+outfit);
                thirdFlashGrip[outfit]=findSceneEntity("ThirdFlashlightGrip"+outfit);
                if(viewFlashGrip[outfit]!=0)scene.removeEntity(viewFlashGrip[outfit]);
                if(thirdFlashGrip[outfit]!=0)translateNode(engine.getTransformManager(),thirdFlashGrip[outfit],0,-100,0);
                for(int f=0;f<9;f++){
                    int e=flashBodies[outfit][f]=findSceneEntity("FlashBody"+outfit+"_"+f);
                    if(e!=0)translateNode(engine.getTransformManager(),e,0,-100,0);
                }
                for(int f=0;f<4;f++){
                    int e=flashCrouchBodies[outfit][f]=findSceneEntity("FlashCrouch"+outfit+"_"+(f+1));
                    if(e!=0)translateNode(engine.getTransformManager(),e,0,-100,0);
                }
            }
            initLensStates();
            for(int outfit=0;outfit<2;outfit++)for(int side=0;side<2;side++)for(int pose=0;pose<3;pose++){
                int e=findSceneEntity("ViewArm"+outfit+"_"+(side*2)+"_"+pose);
                viewArms[outfit][side][pose]=e;if(e!=0)scene.removeEntity(e);
            }
            for(int outfit=0;outfit<2;outfit++){
                for(int side=0;side<2;side++){
                    viewSteerHands[outfit][side]=findSceneEntity("ViewSteerHand"+outfit+"_"+(side*2));
                    if(viewSteerHands[outfit][side]!=0)scene.removeEntity(viewSteerHands[outfit][side]);
                }
                viewBatonGrip[outfit]=findSceneEntity("ViewBatonGrip"+outfit);
                if(viewBatonGrip[outfit]!=0)scene.removeEntity(viewBatonGrip[outfit]);
            }
            viewDash=findSceneEntity("ViewDashboard");viewWheel=findSceneEntity("ViewSteering");
            if(viewDash!=0)scene.removeEntity(viewDash);if(viewWheel!=0)scene.removeEntity(viewWheel);
            for(int i=0;i<6;i++){
                carEntities[i]=findSceneEntity("CarFallback"+i);
                driverDoors[i]=findSceneEntity("CarFallback"+i+"_door_FL");
                glassEntities[i]=findSceneEntity("CarFallback"+i+"Glass");
                shardEntities[i]=findSceneEntity("CarShards"+i);
                dustEntities[i]=findSceneEntity("CarDust"+i);
                if(shardEntities[i]!=0)scene.removeEntity(shardEntities[i]);
                if(dustEntities[i]!=0)scene.removeEntity(dustEntities[i]);
            }
            policeCar=findSceneEntity("PoliceCar");
            for(int i=0;i<2;i++){
                yardBeacon[i][0]=findSceneEntity("Yard"+i+"BeaconRedMesh");
                yardBeacon[i][1]=findSceneEntity("Yard"+i+"BeaconBlueMesh");
            }
            for(int i=0;i<3;i++)trafficCars[i]=findSceneEntity("TrafficCar"+i);
            wetPatches=findSceneEntity("WetPatches");
            nightWindows=findSceneEntity("NightWindows");
            if(nightWindows!=0)scene.removeEntity(nightWindows);
            snowBanks=findSceneEntity("SnowBanks");
            if(snowBanks!=0)scene.removeEntity(snowBanks);
            for(int i=0;i<footprints.length;i++){
                footprints[i]=findSceneEntity("Footprint"+i);
                if(footprints[i]!=0)scene.removeEntity(footprints[i]);
            }
            if(wetPatches!=0)scene.removeEntity(wetPatches);
            legLeft=findSceneEntity("LegLeft");legRight=findSceneEntity("LegRight");
            armLeft=findSceneEntity("ArmLeft");armRight=findSceneEntity("ArmRight");
            for(int i=0;i<4;i++)for(int j=0;j<3;j++)signalEntities[i][j]=findSceneEntity("SignalLamp"+i+"_"+j);
            asset.releaseSourceData();
            for(FilamentAsset part:extraAssets)part.releaseSourceData();
            sceneBuffers.clear();
            for(int i=1;i<=5;i++){
                int lamp=EntityManager.get().create();
                new LightManager.Builder(LightManager.Type.POINT).color(1f,.90f,.73f)
                    .position(90+i*20,2.7f,0).intensity(90000f).falloff(9f).castShadows(false).build(engine,lamp);
                scene.addEntity(lamp);interiorLights.add(lamp);
            }
            for(float lx:new float[]{182.5f,187.5f,192.5f})for(float lz:new float[]{-3f,1.5f,3.8f}){
                int lamp=EntityManager.get().create();
                new LightManager.Builder(LightManager.Type.POINT).color(1f,.97f,.92f)
                    .position(lx,2.95f,lz).intensity(65000f).falloff(5.5f).castShadows(false).build(engine,lamp);
                scene.addEntity(lamp);interiorLights.add(lamp);
            }
            // Street lamp meshes remain; no dynamic street light entities are created.
            int li=15;
            for(float x:new float[]{43.5f,50.5f})outdoorLights[li++]=makeOutdoorLight(x,3.12f,-26,19f,1f,.97f,.88f);
            outdoorLights[li++]=makeOutdoorLight(47,2.85f,-33.4f,17f,1f,.97f,.88f);
            outdoorLights[li++]=makeOutdoorLight(25,2.65f,4.1f,19f,1f,.91f,.76f);
            outdoorLights[li++]=makeOutdoorLight(-25,2.55f,56.5f,18f,1f,.91f,.76f);
            outdoorLights[li++]=makeOutdoorLight(-64.8f,2.3f,54.5f,10f,1f,.96f,.86f);
            outdoorLights[li++]=makeOutdoorLight(-46,3.1f,54.8f,12f,1f,.96f,.86f);
            outdoorLights[li++]=makeOutdoorLight(30,3.1f,42.4f,10f,1f,.89f,.72f);
            flashlightEntity=makeSpot(36f, .13f, .36f);
            headlightEntity=makeSpot(95f, .18f, .48f);
            headlightRightEntity=makeSpot(95f, .18f, .48f);
            policeHeadlight=makeSpot(65f,.14f,.45f);
            beaconRed=makeBeacon(1f,.02f,.01f);beaconBlue=makeBeacon(.02f,.10f,1f);
            cityBeaconLights[0]=makeBeacon(1f,.02f,.01f);cityBeaconLights[1]=makeBeacon(.02f,.10f,1f);
            for(int i=0;i<2;i++){yardLights[i][0]=makeBeacon(1f,.02f,.01f);yardLights[i][1]=makeBeacon(.02f,.10f,1f);}
            inspectorEntity=findSceneEntity("Inspector");
            inspectorBaton=findSceneEntity("InspectorBaton");
            dutyOfficer=findSceneEntity("DutyOfficer");
            yardGuardEntity=findSceneEntity("YardGuard");
            for(int i=0;i<2;i++)stationStaff[i]=findSceneEntity("StationStaff"+i);
            for(int i=0;i<10;i++)trashEntities[i]=findSceneEntity("Trash"+i);
            for(int i=0;i<19;i++)streetPoleEntities[i]=findSceneEntity(i<15?"StreetPole"+i:"SignalBody"+(i-15));
            redMesh=findSceneEntity("BeaconRedMesh");blueMesh=findSceneEntity("BeaconBlueMesh");
            // The licensed, detailed models are optional when their publisher cannot be reached during CI.
            android.util.Log.i("District","INIT: optional player");
            stage("optional player");
            // Quarantine the avatar that causes a native Filament abort on Pixel 6a.
            detailedPlayer=null;
            if(detailedPlayer!=null){
                playerCenter=detailedPlayer.getBoundingBox().getCenter().clone();
                playerHalf=detailedPlayer.getBoundingBox().getHalfExtent().clone();
                if(playerHalf[1]>.05f)playerScale=1.77f/(2*playerHalf[1]);
                playerAnimator=detailedPlayer.getInstance().getAnimator();
                for(int i=0;i<playerAnimator.getAnimationCount();i++){
                    String name=playerAnimator.getAnimationName(i).toLowerCase(Locale.ROOT);
                    if(name.contains("walk"))walkClip=i;
                    if(name.contains("idle"))idleClip=i;
                }
            }
            progress(80,"Подготовка физики и звука…");
            startupHandler.post(this::finishWorldInitialization);
        }catch(Exception e){startupError(e);}
    }
    private void finishWorldInitialization(){
        if(destroyed)return;
        try{
            credits=new String(read("credits.txt"),StandardCharsets.UTF_8);
            progress(83,"Подготовка физики и звука…");
            stage("physics");
            terrainBoxes=boxes();startupCache.clear();terrainQueries=new TerrainQueries(terrainBoxes);
            initVehicleEffects();
            stage("native world");nativeGame=nativeCreate(terrainBoxes);
            if(nativeGame==0)throw new IOException("Native world initialization failed");
            engineAudio=new EngineAudio();parkedEngineAudio=new EngineAudio();
            shotPool=new android.media.SoundPool.Builder().setMaxStreams(5).setAudioAttributes(
                new android.media.AudioAttributes.Builder().setUsage(android.media.AudioAttributes.USAGE_GAME)
                .setContentType(android.media.AudioAttributes.CONTENT_TYPE_SONIFICATION).build()).build();
            for(int i=1;i<=2;i++)try(android.content.res.AssetFileDescriptor fd=getAssets().openFd(i==1?"pistol.wav":"rifle.wav")){
                shotSounds[i]=shotPool.load(fd,1);
            }
            starterPool=new android.media.SoundPool.Builder().setMaxStreams(2).setAudioAttributes(
                new android.media.AudioAttributes.Builder().setUsage(android.media.AudioAttributes.USAGE_GAME)
                .setContentType(android.media.AudioAttributes.CONTENT_TYPE_SONIFICATION).build()).build();
            starterPool.setOnLoadCompleteListener((pool,id,status)->{if(status==0)starterLoaded.add(id);});
            try(android.content.res.AssetFileDescriptor fd=getAssets().openFd("starter.wav")){starterSample=starterPool.load(fd,1);}
            try(android.content.res.AssetFileDescriptor fd=getAssets().openFd("starter_failed.wav")){failedStarterSample=starterPool.load(fd,1);}
            restoreGame();
            try(android.content.res.AssetFileDescriptor fd=getAssets().openFd("city_ambience.wav")){
                ambience=new android.media.MediaPlayer();
                ambience.setDataSource(fd.getFileDescriptor(),fd.getStartOffset(),fd.getLength());
                ambience.setLooping(true);ambience.setVolume(.45f*weatherVolume(),.45f*weatherVolume());
                ambience.setOnPreparedListener(p->{if(!destroyed&&ambience==p){ambienceReady=true;if(resumed)p.start();}});
                ambience.prepareAsync();
            }catch(Exception e){
                if(ambience!=null){ambience.release();ambience=null;}
                android.util.Log.i("District","Ambient audio unavailable",e);
            }

            uiHelper=new UiHelper(UiHelper.ContextErrorPolicy.DONT_CHECK);
            uiHelper.setRenderCallback(new UiHelper.RendererCallback(){
                @Override public void onNativeWindowChanged(Surface s){
                    if(swapChain!=null){engine.destroySwapChain(swapChain);engine.flushAndWait();swapChain=null;}
                    swapChain=engine.createSwapChain(s,uiHelper.getSwapChainFlags());
                }
                @Override public void onDetachedFromSurface(){
                    if(swapChain!=null){engine.destroySwapChain(swapChain);engine.flushAndWait();swapChain=null;}
                }
                @Override public void onResized(int width,int height){
                    if(width>0&&height>0){
                        view.setViewport(new Viewport(0,0,width,height));
                        projectionAspect=(double)width/Math.max(1,height);
                         applyDrawDistance();
                    }
                }
            });
            stage("surface");
            uiHelper.attachTo(surface);
            progress(94,"Подготовка первого кадра…");
            warmingUp=true;warmupFrames=0;
            camera.lookAt(0,1.65,28,0,1.5,20,0,1,0);
            startupHandler.post(this::warmupFrame);
        }catch(Exception e){
            startupError(e);
        }
    }
    private void warmupFrame(){
        if(destroyed||!warmingUp)return;
        if(!running||swapChain==null){
            startupHandler.postDelayed(this::warmupFrame,32);return;
        }
        try{
            long now=System.nanoTime();
            if(renderer.beginFrame(swapChain,now)){
                renderer.render(view);renderer.endFrame();warmupFrames++;
            }
            if(warmupFrames<2){startupHandler.postDelayed(this::warmupFrame,16);return;}
            warmingUp=false;progress(100,"Загрузка завершена");
            startupHandler.postDelayed(()->{
                if(destroyed)return;
                ready=true;loadingScreen.setVisibility(android.view.View.GONE);hud.setVisibility(android.view.View.VISIBLE);
                android.util.Log.i("District","Startup completed in "+(android.os.SystemClock.elapsedRealtime()-startupStarted)+" ms");
                if(running)choreographer.postFrameCallback(frameCallback);
            },100);
        }catch(Exception e){warmingUp=false;startupError(e);}
    }
    private int makeRoadLight(float x,float y,float z,float dx,float dz){
        int e=EntityManager.get().create();float n=(float)Math.sqrt(1+dx*dx+dz*dz);
        new LightManager.Builder(LightManager.Type.SPOT).color(1f,.88f,.69f).position(x,y,z).direction(dx/n,-1f/n,dz/n)
            .intensity(0).falloff(28f).spotLightCone(.70f,1.05f).castShadows(false).build(engine,e);
        scene.addEntity(e);return e;
    }
    private int makeOutdoorLight(float x,float y,float z,float range,float r,float g,float b){
        int e=EntityManager.get().create();
        new LightManager.Builder(LightManager.Type.SPOT).color(r,g,b).position(x,y,z).direction(0,-1,0)
            .intensity(0).falloff(range).spotLightCone(.48f,1.05f).castShadows(false).build(engine,e);
        scene.addEntity(e);return e;
    }
    private void tmBeacon(int entity){
        TransformManager tm=engine.getTransformManager();tm.setTransform(tm.getInstance(entity),tempMatrix);
    }
    private int makeBeacon(float r,float g,float b){
        int e=EntityManager.get().create();
        new LightManager.Builder(LightManager.Type.POINT).color(r,g,b).intensity(0).falloff(14)
            .castShadows(false).build(engine,e);scene.addEntity(e);return e;
    }
    private float vehicleDamage(int car,int part){if(car>=15&&car<18)return gameState[723+(car-15)*6+part];if(car==14)return gameState[part==0?719:part==1?386:387];if(car==27)return gameState[366+part];if(car>=24&&car<27)return gameState[339+(car-24)*9+part];if(car<0||car>=9)return 0;return car<6?gameState[(part==0?53:part==1?73:79)+car]:gameState[155+(car-6)*3+part];}
    private int makeSpot(float radius,float inner,float outer){
        int entity=EntityManager.get().create();
        new LightManager.Builder(LightManager.Type.SPOT).color(1f,.96f,.86f)
            .intensity(0).falloff(radius).spotLightCone(inner,outer)
            .position(0,0,0).direction(0,-.1f,-1).castShadows(false).build(engine,entity);
        scene.addEntity(entity);
        return entity;
    }
    private final com.google.android.filament.View.FogOptions streetFog=new com.google.android.filament.View.FogOptions();
    private final java.util.HashMap<Integer,Boolean> lightMembership=new java.util.HashMap<>();
    private void lightActive(int entity,boolean active){if(entity==0)return;Boolean old=lightMembership.get(entity);if(old!=null&&old==active)return;if(active)scene.addEntity(entity);else scene.removeEntity(entity);lightMembership.put(entity,active);}
    private int lastInteriorLightRoom=Integer.MIN_VALUE;
    private int equipment(int car){if(car>=15&&car<18)return (int)gameState[720+car-15];if(car==27)return (int)gameState[365];return car>=24&&car<27?(int)gameState[338+(car-24)*9]:car>=0&&car<15?(int)gameState[245+car]:0;}
    private int vehiclePoseIndex(int car){if(car>=15&&car<18)return 192+(car-15)*3;if(car==27)return 321;return car>=24?267+(car-24)*6:car<6?29+car*3:car==6?20:car<9?143+(car-7)*3:201+(car-9)*4;}
    private boolean vehicleExists(int car){return car>=0&&(car<9||(car>=9&&car<15&&gameState[204+(car-9)*4]>0)||(car>=15&&car<18)||(car>=24&&car<28));}
    private String lampCarName(int car){
        if(car<6)return "CarFallback"+car;
        if(car==6)return "PoliceCar";
        if(car<9)return "YardPolice"+(car-7);
        if(car<15)return "SpawnCar"+(car-9);
        if(car<18)return "TrafficCar"+(car-15);
        if(car<27)return "CityCar"+(car-24);
        return "CityPatrol";
    }
    private void initLensStates(){
        for(int car=0;car<28;car++){
            if(car>=18&&car<24)continue;
            String prefix=lampCarName(car);
            for(int side=0;side<2;side++)for(int end=0;end<2;end++){
                String letter=side==0?"L":"R",kind=end==0?"Head":"Tail";
                lensOriginal[car][side][end]=findSceneEntity(prefix+"_"+(end==0?"headlamp_lens_":"taillamp_lens_")+letter);
                for(int state=1;state<=(end==0?3:5);state++){
                    int e=findSceneEntity(prefix+"_"+kind+letter+"State"+state);
                    lensStates[car][side][end][state]=e;
                    if(e!=0)scene.removeEntity(e);
                }
            }
        }
    }
    private void updateLensStates(float dt){
        boolean blink=idleTime%1f<.5f;
        for(int car=0;car<28;car++){
            if(car>=18&&car<24)continue;
            boolean exists=car>=15&&car<18||vehicleExists(car);
            int k=car>=15&&car<18?192+(car-15)*3:vehiclePoseIndex(car);
            boolean driven=hud.carMode&&(int)gameState[28]==car&&gameState[381]<.5f;
            if(exists){
                float x=gameState[k],z=gameState[k+1];
                if(driven)lampBrake[car]=gameState[50]>.5f?.4f:0;
                else if(lampPositionReady[car]&&dt>0){
                    float distance=(float)Math.hypot(x-lampX[car],z-lampZ[car]);
                    float speed=distance<3?distance/dt:0;
                    float filtered=lampSpeed[car]+(speed-lampSpeed[car])*(1f-(float)Math.exp(-8f*dt));
                    if((lampSpeed[car]-filtered)/dt>1.3f&&lampSpeed[car]>.5f)lampBrake[car]=.4f;
                    else lampBrake[car]=Math.max(0,lampBrake[car]-dt);
                    lampSpeed[car]=filtered;
                }
                lampX[car]=x;lampZ[car]=z;lampPositionReady[car]=true;
            }else{lampPositionReady[car]=false;lampSpeed[car]=lampBrake[car]=0;}
            int equipment=equipment(car),mode=(equipment>>1)&3,turn=(equipment>>3)&3;
            boolean traffic=car>=15&&car<18||car>=24&&car<28||car>=6&&car<=8;
            if(!driven&&traffic&&nightVisible&&(lampSpeed[car]>.35f||car==6||car==27))mode=1;
            if(car==6&&(equipment&64)==0&&gameState[23]!=0)turn=3;
            boolean brake=exists&&lampBrake[car]>0;
            for(int side=0;side<2;side++)for(int end=0;end<2;end++){
                boolean signal=exists&&blink&&(turn&(1<<side))!=0;
                int state=0;
                if(exists){
                    if(end==0)state=signal?(mode>0?3:2):mode>0?1:0;
                    else state=signal?(brake?5:mode>0?4:3):brake?2:mode>0?1:0;
                }
                int old=shownLens[car][side][end];
                if(old==state)continue;
                int original=lensOriginal[car][side][end];
                int before=old==0?original:lensStates[car][side][end][old];
                int after=state==0?original:lensStates[car][side][end][state];
                if(before!=0)scene.removeEntity(before);
                if(after!=0)scene.addEntity(after);
                shownLens[car][side][end]=state;
            }
        }
    }
    private int nearestRunningVehicle(boolean driving){
        int best=-1;float distance=35;
        for(int i=0;i<28;i++){
            if(!vehicleExists(i)||(equipment(i)&1)==0||(driving&&(int)gameState[28]==i))continue;
            int k=vehiclePoseIndex(i);
            float d=(float)Math.hypot(gameState[k]-gameState[0],gameState[k+1]-gameState[1]);
            if(d<distance){distance=d;best=i;}
        }
        return best;
    }
    private void updateLights(float dt){
        boolean indoors=gameState[48]>0;
        // Only this room's fixtures can illuminate the current interior.
        int room=(int)gameState[48];
        if(room!=lastInteriorLightRoom){
            for(int i=0;i<interiorLights.size();i++)lightActive(interiorLights.get(i),room==5?i>=4:room>=1&&room<=4&&i==room-1);
            lastInteriorLightRoom=room;
        }
        lightClock+=dt;
        weatherBlend=Math.min(1,weatherBlend+dt/8);
        wetness=Math.max(0,Math.min(1,wetness+dt*(weather==1?.04f:-.008f)));
        boolean wetNow=wetness>.15f;
        if(wetNow!=wetVisible){
            if(wetPatches!=0){if(wetNow)scene.addEntity(wetPatches);else scene.removeEntity(wetPatches);}
            for(int e:districtWet)if(e!=0){if(wetNow)scene.addEntity(e);else scene.removeEntity(e);}
            wetVisible=wetNow;
        }
        if(lightClock>.25f){
            lightClock=0;
            float t=gameMinutes()/1440f;
            float daylight=SunCycle.daylight(t,timeChoice);
            float cloud=weather==1?.46f:weather==2?.60f:weather==3?.70f:1f;
            LightManager lm=engine.getLightManager();
            int sun=lm.getInstance(sunEntity);
            lm.setIntensity(sun,100000f*SunCycle.direct(t,timeChoice)*cloud);
            float warmth=SunCycle.warmth(t,timeChoice);
            lm.setColor(sun,1f,.95f-.22f*warmth,.88f-.35f*warmth);
            float solarAngle=SunCycle.angle(t,timeChoice);
            lm.setDirection(sun,-(float)Math.cos(solarAngle)*.93f,-Math.max(.06f,(float)Math.sin(solarAngle)),.34f);
            boolean insideStation=gameState[48]==5;
            if(insideStation){camera.setExposure(7.8f,1f/75f,100f);lm.setIntensity(sun,0f);}
            else camera.setExposure(SunCycle.aperture(daylight),1f/SunCycle.shutterDenominator(daylight),100f);
            if(ibl!=null)ibl.setIntensity(insideStation?6500f:gameState[48]>0?5200f:SunCycle.outdoorAmbient(daylight,cloud));
            com.google.android.filament.View.FogOptions fog=streetFog;
            fog.enabled=gameState[48]==0;
            fog.density=weather==3?.035f:weather==1?.009f:weather==2?.014f:.003f;
            fog.distance=weather==0?32f:3f;
            fog.heightFalloff=.025f;
            fog.color[0]=.012f+.53f*daylight;fog.color[1]=.019f+.59f*daylight;fog.color[2]=.035f+.65f*daylight;
            view.setFogOptions(fog);
            boolean night=daylight<.16f;
            float outdoorPower=night?1f:Math.max(0f,Math.min(1f,(.33f-daylight)/.17f));
            for(int i=0;i<outdoorLights.length;i++)if(outdoorLights[i]!=0){boolean intact=i>=15||shownPoleAngles[i]<.15f;float power=intact&&gameState[48]==0?outdoorPower*(i<15?650000f:220000f):0f;if(!outdoorPowerReady||outdoorLastPower[i]!=power){lm.setIntensity(lm.getInstance(outdoorLights[i]),power);outdoorLastPower[i]=power;}lightActive(outdoorLights[i],power>0f);}
            outdoorPowerReady=true;
            if(night!=nightVisible){
                if(nightSky!=null)scene.setSkybox(night?nightSky:sky);
                if(nightWindows!=0){if(night)scene.addEntity(nightWindows);else scene.removeEntity(nightWindows);}
                for(int e:districtNight)if(e!=0){if(night)scene.addEntity(e);else scene.removeEntity(e);}
                nightVisible=night;
            }
        }
        LightManager lm=engine.getLightManager();
        boolean torchOn=flashlight&&weapon==4&&!hud.carMode&&!freeCam;
        lightActive(flashlightEntity,torchOn);
        if(flashlightEntity!=0){
            int l=lm.getInstance(flashlightEntity);
            if(torchOn){
                flashPose(flashMatrix);
                lm.setPosition(l,flashMatrix[12]-.185f*flashMatrix[8],
                    flashMatrix[13]-.185f*flashMatrix[9],flashMatrix[14]-.185f*flashMatrix[10]);
                lm.setDirection(l,-flashMatrix[8],-flashMatrix[9],-flashMatrix[10]);
            }
            int enabled=torchOn?1:0;
            if(enabled!=lastFlashlight){lm.setIntensity(l,enabled==1?65000f:0f);lastFlashlight=enabled;}
        }
        if(headlightEntity!=0){
            int litCar=hud.carMode?(int)gameState[28]:-1;
            if(litCar<0||((equipment(litCar)>>1)&3)==0){
                litCar=-1;float best=35;
                for(int i=0;i<28;i++){
                    if(!vehicleExists(i)||((equipment(i)>>1)&3)==0)continue;
                    int k=vehiclePoseIndex(i);float d=(float)Math.hypot(gameState[k]-gameState[0],gameState[k+1]-gameState[1]);
                    if(d<best){best=d;litCar=i;}
                }
            }
            int pk=vehiclePoseIndex(Math.max(0,litCar));
            float lx=gameState[pk],lz=gameState[pk+1],la=gameState[pk+2];
            float sn=(float)Math.sin(la),cs=(float)Math.cos(la);
            int mode=litCar<0?0:(equipment(litCar)>>1)&3;
            for(int side=-1;side<=1;side+=2){
                int e=side<0?headlightEntity:headlightRightEntity;
                if(e==0)continue;
                int l=lm.getInstance(e);
                lm.setPosition(l,lx+sn*2.14f+cs*side*.62f,vehicleGround(lx,lz,la)+.72f,lz-cs*2.14f+sn*side*.62f);
                float slope=mode==2?-.045f:-.12f, norm=(float)Math.sqrt(1+slope*slope);
                lm.setDirection(l,sn/norm,slope/norm,-cs/norm);
                {
                    if(beamConeMode!=mode)lm.setSpotLightCone(l,mode==2?.16f:.24f,mode==2?.34f:.52f);
                    int car=litCar;
                    boolean damaged=car>=0&&car<9&&gameState[164+car*2+(side<0?0:1)]>.48f;
                    int index=side<0?0:1;float power=mode==0||damaged?0f:mode==2?2200000f:1200000f;
                    if(beamIntensity[index]!=power){lm.setIntensity(l,power);beamIntensity[index]=power;}lightActive(e,power>0f);
                }
            }
            lastHeadlight=mode;beamConeMode=mode;
        }else{lightActive(headlightEntity,false);lightActive(headlightRightEntity,false);}
        if(policeHeadlight!=0){
            float a=gameState[22];int l=lm.getInstance(policeHeadlight);
            lm.setPosition(l,gameState[20]+(float)Math.sin(a)*2.62f,.74f,gameState[21]-(float)Math.cos(a)*2.62f);
            lm.setDirection(l,(float)Math.sin(a),-.16f,-(float)Math.cos(a));
            float patrolPower=(!(hud.carMode&&(int)gameState[28]==6)&&(gameState[176]<.48f||gameState[177]<.48f)&&(gameState[23]>.5f||nightVisible))?286000f:0f;
            if(lastPatrolPower!=patrolPower){lm.setIntensity(l,patrolPower);lastPatrolPower=patrolPower;}lightActive(policeHeadlight,patrolPower>0f&&!indoors);
            boolean playerPolice=gameState[15]>.5f&&(int)gameState[28]==6;
            boolean flash=(equipment(6)&32)!=0 || (!playerPolice && nightVisible && gameState[716]>0);
            float beaconX=playerPolice?gameState[12]:gameState[20],beaconZ=playerPolice?gameState[13]:gameState[21];
            if(playerPolice)a=gameState[14];
            int red=lm.getInstance(beaconRed),blue=lm.getInstance(beaconBlue);
            float bx=(float)Math.cos(a)*.28f,bz=(float)Math.sin(a)*.28f;
            lm.setPosition(red,beaconX-bx,vehicleGround(beaconX,beaconZ,a)+1.55f,beaconZ-bz);
            lm.setPosition(blue,beaconX+bx,vehicleGround(beaconX,beaconZ,a)+1.55f,beaconZ+bz);
            // Beacon meshes are children of the vehicle root. Their local
            // transforms must remain unchanged when the root moves.
            float phase=idleTime%1.2f;
            boolean redOn=flash&&(phase<.10f||(phase>=.19f&&phase<.29f));
            boolean blueOn=flash&&((phase>=.60f&&phase<.70f)||(phase>=.79f&&phase<.89f));
            if(!beaconCacheReady||redOn!=lastRedOn)lm.setIntensity(red,redOn?24000f:0);
            if(!beaconCacheReady||blueOn!=lastBlueOn)lm.setIntensity(blue,blueOn?24000f:0);
            if(redMesh!=0&&(!beaconCacheReady||redOn!=lastRedOn)){if(redOn)scene.addEntity(redMesh);else scene.removeEntity(redMesh);}
            lastRedOn=redOn;
            if(blueMesh!=0&&(!beaconCacheReady||blueOn!=lastBlueOn)){if(blueOn)scene.addEntity(blueMesh);else scene.removeEntity(blueMesh);}
            for(int i=0;i<2;i++){
                boolean occupied=gameState[15]>.5f&&(int)gameState[28]==7+i;
                boolean yardFlash=(equipment(7+i)&32)!=0;
                for(int color=0;color<2;color++){
                    int e=yardBeacon[i][color];
                    boolean on=yardFlash&&(color==0?(phase<.10f||(phase>=.19f&&phase<.29f)):((phase>=.60f&&phase<.70f)||(phase>=.79f&&phase<.89f)));
                    if(e!=0){if(on)scene.addEntity(e);else scene.removeEntity(e);}
                    int yardLight=lm.getInstance(yardLights[i][color]);
                    float yardAngle=gameState[145+i*3],cx=gameState[143+i*3],cz=gameState[144+i*3];
                    float side=color==0?-.28f:.28f;
                    lm.setPosition(yardLight,cx+side*(float)Math.cos(yardAngle),vehicleGround(cx,cz,yardAngle)+1.55f,cz+side*(float)Math.sin(yardAngle));
                    lm.setIntensity(yardLight,on?24000f:0f);
                    lightActive(yardLights[i][color],on&&!indoors);
                }
            }
            for(int color=0;color<2;color++){
                boolean on=((equipment(27)&32)!=0 || (nightVisible && gameState[717]>0)) && (color==0?(phase<.10f||(phase>=.19f&&phase<.29f)):
                    ((phase>=.60f&&phase<.70f)||(phase>=.79f&&phase<.89f)));
                int mesh=color==0?cityRed:cityBlue,light=cityBeaconLights[color];
                lightActive(mesh,on);
                if(light!=0){
                    float a27=gameState[323],side=color==0?-.28f:.28f;
                    int cityInstance=lm.getInstance(light);
                    lm.setPosition(cityInstance,gameState[321]+side*(float)Math.cos(a27),
                        vehicleGround(gameState[321],gameState[322],a27)+1.55f,
                        gameState[322]+side*(float)Math.sin(a27));
                    lm.setIntensity(cityInstance,on?24000f:0f);lightActive(light,on&&!indoors);
                }
            }
            lastBlueOn=blueOn;beaconCacheReady=true;
            lightActive(beaconRed,redOn&&!indoors);lightActive(beaconBlue,blueOn&&!indoors);
        }
        int next=weatherChoice==0?weather:weatherChoice-1;
        if(weatherChoice==0 && idleTime>=nextWeatherTime){
            next=(weather+1+weatherRandom.nextInt(3))%4;
            nextWeatherTime=idleTime+120+weatherRandom.nextFloat()*60;
        }
        if(next!=weather){
            weather=next;weatherBlend=0;
            if(snowBanks!=0){if(weather==2)scene.addEntity(snowBanks);else scene.removeEntity(snowBanks);}

            
        }
    }
    private void placeFootprints(float dt){
        for(int i=0;i<footprints.length;i++)if(footprintAge[i]>0){
            footprintAge[i]-=dt;
            if(footprintAge[i]<=0&&footprints[i]!=0)scene.removeEntity(footprints[i]);
        }
        if(gameState[48]>0||hud.carMode||gameState[4]<.25f||gameState[24]>.03f||weather==0)return;
        if(gameState[3]-lastFootWalk<2.8f)return;
        lastFootWalk=gameState[3];
        int i=footprintCursor++%footprints.length,e=footprints[i];if(e==0)return;
        float a=gameState[2],side=(i%2==0?-.11f:.11f);
        float x=gameState[0]+(float)Math.cos(a)*side,z=gameState[1]+(float)Math.sin(a)*side;
        float y=Math.abs(x)>5.15f&&Math.abs(x)<7.4f?.14f:.05f;
        TransformManager tm=engine.getTransformManager();Matrix.setIdentityM(tempMatrix,0);
        Matrix.translateM(tempMatrix,0,x,y,z);Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
        tm.setTransform(tm.getInstance(e),tempMatrix);scene.addEntity(e);
        footprintAge[i]=weather==2?18f:8f;
    }
    private FilamentAsset loadExtra(String filename){
        FilamentAsset extra=null;
        try{
            byte[] data=read(filename);
            ByteBuffer b=ByteBuffer.allocateDirect(data.length).order(ByteOrder.nativeOrder());b.put(data).flip();
            extra=assetLoader.createAsset(b);if(extra==null)return null;
            resourceLoader.loadResources(extra);
            scene.addEntities(extra.getEntities());extra.releaseSourceData();extraAssets.add(extra);
            return extra;
        }catch(Exception e){
            android.util.Log.i("District","Optional model not loaded: "+filename);
            if(extra!=null)assetLoader.destroyAsset(extra);
            return null;
        }
    }
    private void configureFrameRate(){
        if(renderer==null)return;
        float refresh=getWindowManager().getDefaultDisplay().getRefreshRate();
        Renderer.DisplayInfo displayInfo=new Renderer.DisplayInfo();displayInfo.refreshRate=refresh;
        renderer.setDisplayInfo(displayInfo);
        Renderer.FrameRateOptions options=new Renderer.FrameRateOptions();
        options.interval=refresh/targetFps;
        renderer.setFrameRateOptions(options);
    }
    private void applyDrawDistance(){if(camera!=null)camera.setProjection(58,projectionAspect,.18,drawDistance,Camera.Fov.VERTICAL);}
    private void showPopulationSettings(){
        android.widget.LinearLayout box=new android.widget.LinearLayout(this);
        box.setOrientation(1);box.setPadding(menuDp(24),menuDp(8),menuDp(24),0);
        int[] values={trafficDensity,pedestrianDensity};
        String[] names={"Автомобильный трафик","Пешеходы района"};
        for(int i=0;i<2;i++){
            final int slot=i;
            android.widget.TextView label=new android.widget.TextView(this);
            label.setText(names[i]+" • "+values[i]+"%");box.addView(label);
            android.widget.SeekBar bar=new android.widget.SeekBar(this);
            bar.setMax(100);bar.setProgress(values[i]);box.addView(bar);
            bar.setOnSeekBarChangeListener(new android.widget.SeekBar.OnSeekBarChangeListener(){
                public void onProgressChanged(android.widget.SeekBar s,int progress,boolean user){
                    values[slot]=progress;label.setText(names[slot]+" • "+progress+"%");
                }
                public void onStartTrackingTouch(android.widget.SeekBar s){}
                public void onStopTrackingTouch(android.widget.SeekBar s){}
            });
        }
        new AlertDialog.Builder(this).setTitle("Плотность населения")
            .setView(box).setPositiveButton("Применить",(d,w)->{
                trafficDensity=values[0];pedestrianDensity=values[1];
                getPreferences(0).edit().putInt("traffic_density",trafficDensity)
                    .putInt("pedestrian_density",pedestrianDensity).apply();
            }).setNegativeButton("Отмена",null).show();
    }
    private void showDrawDistanceSettings(){
        int selected=1;for(int i=0;i<drawDistances.length;i++)if(drawDistances[i]==drawDistance)selected=i;
        new AlertDialog.Builder(this).setTitle("Дальность прорисовки").setSingleChoiceItems(new String[]{"50 м","75 м","100 м","125 м","145 м"},selected,(dialog,which)->{
            drawDistance=drawDistances[which];getPreferences(0).edit().putInt("draw_distance",drawDistance).apply();applyDrawDistance();dialog.dismiss();
        }).setNegativeButton("Отмена",null).show();
    }
    private void showFrameRateSettings(){
        new AlertDialog.Builder(this).setTitle("Лимит FPS")
            .setSingleChoiceItems(new String[]{"30 FPS • меньше нагрузка и нагрев","60 FPS • выше нагрузка"},targetFps==30?0:1,(dialog,which)->{
                targetFps=which==0?30:60;getPreferences(0).edit().putInt("target_fps",targetFps).apply();
                framePacer.setFps(targetFps);configureFrameRate();dialog.dismiss();
            }).setNegativeButton("Закрыть",null).show();
    }
    private int graphicsOption(String key,int fallback){return getPreferences(0).getInt("gfx_"+key,fallback);}
    private void graphicsChoice(String title,String key,String[] labels,int fallback){
        int selected=Math.max(0,Math.min(labels.length-1,graphicsOption(key,fallback)));
        new AlertDialog.Builder(this).setTitle(title).setSingleChoiceItems(labels,selected,(d,w)->{
            getPreferences(0).edit().putInt("gfx_"+key,w).apply();applyGraphics();d.dismiss();if(key.equals("shadowmap")||key.equals("shadowfar"))android.widget.Toast.makeText(this,"Тени изменятся после перезапуска игры",1).show();
        }).setNegativeButton("Закрыть",null).show();
    }
    private boolean benchmarkActive=false;
    private final FrameTiming benchmarkTiming=new FrameTiming();
    private long benchmarkNativeStart=0;
    private void showGraphicsProfiles(){
        new AlertDialog.Builder(this).setTitle("Профили графики").setItems(new String[]{"Сохранить профиль 1","Загрузить профиль 1","Сохранить профиль 2","Загрузить профиль 2","Сохранить профиль 3","Загрузить профиль 3"},(d,w)->{
            android.content.SharedPreferences p=getPreferences(0),slot=getSharedPreferences("graphics_profile_"+(w/2),0);
            if(w%2==0){
                android.content.SharedPreferences.Editor e=slot.edit().clear();
                for(java.util.Map.Entry<String,?> entry:p.getAll().entrySet())if(entry.getValue() instanceof Integer&&(entry.getKey().startsWith("gfx_")||entry.getKey().equals("draw_distance")||entry.getKey().equals("target_fps")))e.putInt(entry.getKey(),(Integer)entry.getValue());
                e.putInt("draw_distance",drawDistance).putInt("target_fps",targetFps).putInt("gfx_preset",quality).putBoolean("saved",true).apply();
            }else if(slot.getBoolean("saved",false)){
                android.content.SharedPreferences.Editor e=p.edit();
                for(String key:p.getAll().keySet())if(key.startsWith("gfx_"))e.remove(key);
                for(java.util.Map.Entry<String,?> entry:slot.getAll().entrySet())if(entry.getValue() instanceof Integer)e.putInt(entry.getKey(),(Integer)entry.getValue());
                e.apply();quality=graphicsOption("preset",1);drawDistance=p.getInt("draw_distance",75);targetFps=p.getInt("target_fps",30);applyGraphics();applyDrawDistance();framePacer.setFps(targetFps);configureFrameRate();
            }else android.widget.Toast.makeText(this,"Профиль пуст",0).show();
        }).setNegativeButton("Закрыть",null).show();
    }
    private void showAdvancedGraphics(){
        String[] items={"Разрешение рендеринга","Динамическое разрешение","Сглаживание FXAA","Контактные тени SSAO","Качество SSAO","Радиус SSAO","Интенсивность SSAO","Тени от источников света","Постобработка","Лимит FPS","Дальность прорисовки","По умолчанию (графика)","Разрешение теней","Дальность теней","Экранные отражения SSR","Свечение Bloom","Мониторинг производительности","Частицы погоды","Автооптимизация разрешения","Качество освещения","Профили графики","Тест FPS (30 секунд)"};
        new AlertDialog.Builder(this).setTitle("Расширенные настройки графики").setItems(items,(d,w)->{
            switch(w){
                case 0: graphicsChoice(items[w],"scale",new String[]{"65%","78%","85%","100%"},quality==0?1:3);break;
                case 1: graphicsChoice(items[w],"dynamic",new String[]{"Выкл.","Авто"},quality==0?1:0);break;
                case 2: graphicsChoice(items[w],"aa",new String[]{"Выкл.","FXAA"},1);break;
                case 3: graphicsChoice(items[w],"ao",new String[]{"Выкл.","Вкл."},quality==0?0:1);break;
                case 4: graphicsChoice(items[w],"aoquality",new String[]{"Низкое","Среднее","Высокое"},1);break;
                case 5: graphicsChoice(items[w],"aoradius",new String[]{"0,35 м","0,65 м","1 м"},1);break;
                case 6: graphicsChoice(items[w],"aointensity",new String[]{"Слабая","Обычная","Сильная"},1);break;
                case 7: graphicsChoice(items[w],"shadows",new String[]{"Выкл.","Вкл."},1);break;
                case 8: graphicsChoice(items[w],"post",new String[]{"Выкл.","Вкл."},1);break;
                case 9: showFrameRateSettings();break;
                case 10: showDrawDistanceSettings();break;
                case 11: setQuality(1);drawDistance=75;targetFps=30;getPreferences(0).edit().putInt("draw_distance",75).putInt("target_fps",30).apply();applyDrawDistance();framePacer.setFps(targetFps);configureFrameRate();break;
                case 12: graphicsChoice(items[w],"shadowmap",new String[]{"512","1024","2048"},2);break;
                case 13: graphicsChoice(items[w],"shadowfar",new String[]{"20 м","40 м","60 м","75 м","100 м"},3);break;
                case 14: graphicsChoice(items[w],"ssr",new String[]{"Выкл.","Вкл."},0);break;
                case 15: graphicsChoice(items[w],"bloom",new String[]{"Выкл.","Вкл."},0);break;
                case 16: graphicsChoice(items[w],"monitor",new String[]{"Только FPS","FPS и память"},0);break;
                case 17: graphicsChoice(items[w],"particles",new String[]{"0%","25%","50%","75%","100%"},1);break;
                case 18: graphicsChoice(items[w],"auto",new String[]{"Выкл.","Авто • только разрешение"},0);break;
                case 19: graphicsChoice(items[w],"lighting",new String[]{"Низкое","Среднее","Высокое"},2);break;
                case 20: showGraphicsProfiles();break;
                case 21: benchmarkTiming.reset();benchmarkNativeStart=android.os.Debug.getNativeHeapAllocatedSize();benchmarkActive=true;android.widget.Toast.makeText(this,"Играйте 30 секунд для теста FPS",0).show();break;
            }
        }).setNegativeButton("Закрыть",null).show();
    }
    private void setQuality(int value){
        quality=value;
        if(!safeMode){
            android.content.SharedPreferences.Editor e=getPreferences(0).edit().putInt("gfx_preset",value);
            for(String key:new String[]{"scale","dynamic","aa","ao","aoquality","aoradius","aointensity","shadows","post","shadowmap","shadowfar","ssr","bloom","monitor","particles","auto","lighting"})e.remove("gfx_"+key);
            e.apply();
        }
        applyGraphics();
    }
    private void applyGraphics(){
        if(view==null)return;
        float scale=new float[]{.65f,.78f,.85f,1f}[Math.max(0,Math.min(3,graphicsOption("scale",quality==0?1:3)))];
        boolean dynamic=graphicsOption("dynamic",quality==0?1:0)==1||graphicsOption("auto",0)==1;
        com.google.android.filament.View.DynamicResolutionOptions dr=new com.google.android.filament.View.DynamicResolutionOptions();
        dr.enabled=!safeMode&&(dynamic||scale<1f);dr.minScale=dynamic?Math.min(.65f,scale):scale;dr.maxScale=scale;dr.quality=com.google.android.filament.View.QualityLevel.MEDIUM;
        view.setDynamicResolutionOptions(dr);
        view.setAntiAliasing(!safeMode&&graphicsOption("aa",1)==1?com.google.android.filament.View.AntiAliasing.FXAA:com.google.android.filament.View.AntiAliasing.NONE);
        com.google.android.filament.View.AmbientOcclusionOptions ao=new com.google.android.filament.View.AmbientOcclusionOptions();
        ao.enabled=!safeMode&&graphicsOption("ao",quality==0?0:1)==1;
        ao.radius=new float[]{.35f,.65f,1f}[Math.max(0,Math.min(2,graphicsOption("aoradius",1)))];
        ao.intensity=new float[]{.65f,1.15f,1.6f}[Math.max(0,Math.min(2,graphicsOption("aointensity",1)))];
        ao.quality=new com.google.android.filament.View.QualityLevel[]{com.google.android.filament.View.QualityLevel.LOW,com.google.android.filament.View.QualityLevel.MEDIUM,com.google.android.filament.View.QualityLevel.HIGH}[Math.max(0,Math.min(2,graphicsOption("aoquality",1)))];
        view.setAmbientOcclusionOptions(ao);
        view.setShadowingEnabled(!safeMode&&graphicsOption("shadows",1)==1);
        com.google.android.filament.View.ScreenSpaceReflectionsOptions ssr=new com.google.android.filament.View.ScreenSpaceReflectionsOptions();
        ssr.enabled=!safeMode&&graphicsOption("ssr",0)==1;view.setScreenSpaceReflectionsOptions(ssr);
        com.google.android.filament.View.BloomOptions bloom=new com.google.android.filament.View.BloomOptions();
        bloom.enabled=!safeMode&&graphicsOption("bloom",0)==1;view.setBloomOptions(bloom);
        extendedMonitor=graphicsOption("monitor",0)==1;
        view.setPostProcessingEnabled(!safeMode&&graphicsOption("post",1)==1);
        view.setColorGrading(safeMode?null:colorGrading);
        com.google.android.filament.View.RenderQuality rq=new com.google.android.filament.View.RenderQuality();rq.hdrColorBuffer=new com.google.android.filament.View.QualityLevel[]{com.google.android.filament.View.QualityLevel.LOW,com.google.android.filament.View.QualityLevel.MEDIUM,com.google.android.filament.View.QualityLevel.HIGH}[Math.max(0,Math.min(2,graphicsOption("lighting",2)))];view.setRenderQuality(rq);
    }
    private final float[] lastRoll=new float[6],lastPitch=new float[6];
    private float crouchBlend, strideLean;
    private final int[] crouchFrames=new int[4];
    private int shownCrouch=-1;
    private final ArrayList<WheelPose> wheels=new ArrayList<>();
    private final float[] wheelSpin=new float[15],wheelSteer=new float[15],wheelX=new float[15],wheelZ=new float[15];
    private final boolean[] wheelInitialized=new boolean[15];
    private final int[] poloSteering=new int[4];
    private final float[][] poloSteeringRest=new float[4][16];
    private final float[] poloSteeringAngle={Float.NaN,Float.NaN,Float.NaN,Float.NaN};
    private final int[][] trafficPoloWheels=new int[2][6];
    private final float[][][] trafficPoloWheelRest=new float[2][6][16];
    private final float[] trafficPoloX={Float.NaN,Float.NaN},trafficPoloZ=new float[2],
        trafficPoloYaw=new float[2],trafficPoloSpin=new float[2],trafficPoloTurn=new float[2];
    private void updateTrafficPoloWheels(TransformManager tm,float dt){
        for(int slot=0;slot<2;slot++){
            int b=192+slot*3;
            float x=gameState[b],z=gameState[b+1],yaw=gameState[b+2];
            if(!Float.isNaN(trafficPoloX[slot])){
                float distance=(x-trafficPoloX[slot])*(float)Math.sin(yaw)-(z-trafficPoloZ[slot])*(float)Math.cos(yaw);
                if(Math.abs(distance)<3)trafficPoloSpin[slot]=(trafficPoloSpin[slot]+(float)Math.toDegrees(distance/.32f))%360;
                float delta=(float)Math.atan2(Math.sin(yaw-trafficPoloYaw[slot]),Math.cos(yaw-trafficPoloYaw[slot]));
                float target=Math.max(-30,Math.min(30,(float)Math.toDegrees(delta)*5));
                trafficPoloTurn[slot]+=(target-trafficPoloTurn[slot])*Math.min(1,dt*12);
            }
            trafficPoloX[slot]=x;trafficPoloZ[slot]=z;trafficPoloYaw[slot]=yaw;
            for(int i=0;i<6;i++)if(trafficPoloWheels[slot][i]!=0){
                System.arraycopy(trafficPoloWheelRest[slot][i],0,tempMatrix,0,16);
                if(i>=4)Matrix.rotateM(tempMatrix,0,-trafficPoloTurn[slot],0,1,0);
                else Matrix.rotateM(tempMatrix,0,(i==1||i==3)?-trafficPoloSpin[slot]:trafficPoloSpin[slot],1,0,0);
                tm.setTransform(tm.getInstance(trafficPoloWheels[slot][i]),tempMatrix);
            }
        }
    }
    private boolean drivingPolo(){return (int)gameState[28]==14||(int)gameState[28]==15||(int)gameState[28]==16||(int)gameState[28]==24;}
    private void updatePoloSteering(TransformManager tm){
        for(int i=0;i<4;i++){
            if(poloSteering[i]==0)continue;
            boolean driven=hud.carMode && (int)gameState[28]==(i==0?14:i==1?15:i==2?24:16);
            float angle=driven?-gameState[244]*120f:i==2?-citySteer[0]*3f:i==1?-trafficPoloTurn[0]*3f:i==3?-trafficPoloTurn[1]*3f:0;
            if(Math.abs(angle-poloSteeringAngle[i])<.01f)continue;
            poloSteeringAngle[i]=angle;
            System.arraycopy(poloSteeringRest[i],0,tempMatrix,0,16);
            Matrix.rotateM(tempMatrix,0,angle,0,0,1);
            tm.setTransform(tm.getInstance(poloSteering[i]),tempMatrix);
        }
    }
    private static class WheelPose {
        int entity,car; boolean steering,mirrored; float[] rest=new float[16];
        float lastSpin=Float.NaN,lastSteer=Float.NaN;
    }
    private void updateWheels(TransformManager tm,float dt){
        for(int i=0;i<15;i++){
            int b=i<6?29+i*3:i>=9?201+(i-9)*4:143+(i-7)*3;
            if(i>=9&&gameState[b+3]==0)continue;
            float x=i==6?gameState[20]:gameState[b],z=i==6?gameState[21]:gameState[b+1],yaw=i==6?gameState[22]:gameState[b+2];
            float distance=(x-wheelX[i])*(float)Math.sin(yaw)-(z-wheelZ[i])*(float)Math.cos(yaw);
            if(!wheelInitialized[i]||Math.abs(distance)>5)distance=0;
            wheelInitialized[i]=true;wheelX[i]=x;wheelZ[i]=z;
            wheelSpin[i]=(wheelSpin[i]+(float)Math.toDegrees(distance/.32f))%360f;
            float target=hud.carMode&&(int)gameState[28]==i?hud.moveX*30f:0;
            wheelSteer[i]+=(target-wheelSteer[i])*Math.min(1,dt*12);
        }
        for(WheelPose w:wheels){
            float spin=w.steering?0:wheelSpin[w.car],steer=w.steering?wheelSteer[w.car]:0;
            if(Math.abs(spin-w.lastSpin)<.001f&&Math.abs(steer-w.lastSteer)<.001f)continue;
            w.lastSpin=spin;w.lastSteer=steer;
            System.arraycopy(w.rest,0,tempMatrix,0,16);
            if(w.steering)Matrix.rotateM(tempMatrix,0,-steer,0,1,0);
            else Matrix.rotateM(tempMatrix,0,w.mirrored?-spin:spin,1,0,0);
            tm.setTransform(tm.getInstance(w.entity),tempMatrix);
        }
    }
    private final java.util.HashMap<Integer,float[]> stationaryTransforms=new java.util.HashMap<>();
    private long lastHudRefresh=0;
    private float grabLift(){return gameState[260]>0?gameState[264]:0;}
    private float actorGround(float x,float z,int id){
        return groundHeight(x,z)+((int)gameState[260]==id+1?grabLift():0);
    }
    private float vehicleGround(float x,float z,float yaw){
        float c=(float)Math.cos(yaw),n=(float)Math.sin(yaw),h=0;
        for(int ix=0;ix<2;ix++)for(int iz=0;iz<2;iz++){
            float lx=ix==0?-.775f:.775f,lz=iz==0?-1.372f:1.260f;
            float wx=x+c*lx-n*lz,wz=z+n*lx+c*lz;
            float surface=groundHeight(wx,wz);
            if(surface==0 && (Math.abs(wx)<=5.0f || Math.abs(wz+14)<4f ||
                Math.abs(wz-51)<4f || (Math.abs(wx)<=11.7f && wz>=-4 && wz<=38)))surface=.035f;
            h+=surface*.25f;
        }
        if(gameState[260]>0 && (gameState[260]<=18||gameState[260]>=25) && Math.abs(x-gameState[261])<.001f && Math.abs(z-gameState[263])<.001f)h+=grabLift();
        return h;
    }
    private float previousGrabLift;
    private int hiddenCockpitCar=-1;
    private boolean hideExterior(int car){return car>=0 && car==hiddenCockpitCar;}
    private void updateCockpitVisibility(){
        int next=hud.carMode&&!hud.third&&!freeCam&&freeReturn<=0&&vehicleTransition<=0&&teleportTime<0?(int)gameState[28]:-1;
        if(next==14||next==24)next=-1; // Polo has a complete, visible cabin.
        if(next==hiddenCockpitCar)return;
        hiddenCockpitCar=next;
        java.util.Arrays.fill(lastCarPose,Float.NaN);
        for(float[] row:policePoseCache)java.util.Arrays.fill(row,Float.NaN);
        panelCacheReady=false;
    }
    private void updateActor(float dt){
        updateCockpitVisibility();
        if(previousGrabLift!=grabLift()){
            previousGrabLift=grabLift();
            java.util.Arrays.fill(lastCarPose,Float.NaN);
            for(float[] row:policePoseCache)java.util.Arrays.fill(row,Float.NaN);
        }
        TransformManager tm=engine.getTransformManager();
        for(int i=0;i<6;i++){
            int base=29+i*3,cache=i*3;
            boolean occupied=hud.carMode && (int)gameState[28]==i;
            float roll=occupied?gameState[59]:0,pitch=occupied?gameState[60]:0;
            if(lastRoll[i]==roll && lastPitch[i]==pitch && lastCarPose[cache]==gameState[base]&&lastCarPose[cache+1]==gameState[base+1]&&lastCarPose[cache+2]==gameState[base+2])continue;
            lastRoll[i]=roll;lastPitch[i]=pitch;
            lastCarPose[cache]=gameState[base];lastCarPose[cache+1]=gameState[base+1];lastCarPose[cache+2]=gameState[base+2];
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,gameState[base],hideExterior(i)?-100f:vehicleGround(gameState[base],gameState[base+1],gameState[base+2]),gameState[base+1]);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(gameState[base+2]),0,1,0);
            Matrix.rotateM(tempMatrix,0,roll,0,0,1);
            Matrix.rotateM(tempMatrix,0,pitch,1,0,0);
            Matrix.translateM(tempMatrix,0,-initialCarX[i],0,-initialCarZ[i]);
            if(carEntities[i]!=0)tm.setTransform(tm.getInstance(carEntities[i]),tempMatrix);
            if(glassEntities[i]!=0){
                if(brokenCars[i]){Matrix.translateM(tempMatrix,0,0,-100,0);}
                tm.setTransform(tm.getInstance(glassEntities[i]),tempMatrix);
                if(brokenCars[i])Matrix.translateM(tempMatrix,0,0,100,0);
            }
            if(shardEntities[i]!=0)tm.setTransform(tm.getInstance(shardEntities[i]),tempMatrix);
            if(dustEntities[i]!=0)tm.setTransform(tm.getInstance(dustEntities[i]),tempMatrix);
        }
        for(int i=0;i<driverDoors.length;i++){
            if(driverDoors[i]==0)continue;
            // Locks never move the door. Only boarding and exiting animate it.
            float openness=gameState[416+i*4];
            if(i==transitionCar&&transitionSeat==0&&vehicleTransition>0){
                float elapsed=1.6f-vehicleTransition;
                float progress=transitionEntering?elapsed/1.6f:1f-elapsed/1.6f;
                float transferOpen=smoothBoard(progress/.25f)*(1f-smoothBoard((progress-.82f)/.18f));
                openness=Math.max(openness,transferOpen);
            }
            openness=openness*openness*(3-2*openness);
            System.arraycopy(driverDoorRest[i],0,tempMatrix,0,16);
            Matrix.rotateM(tempMatrix,0,-65*openness,0,1,0);
            tm.setTransform(tm.getInstance(driverDoors[i]),tempMatrix);
            for(int j=0;j<3;j++)if(otherDoors[i][j]!=0){
                float open=gameState[416+i*4+j+1];
                if(i==transitionCar&&transitionSeat==j+1&&vehicleTransition>0){
                    float elapsed=1.6f-vehicleTransition;
                    float progress=transitionEntering?elapsed/1.6f:1f-elapsed/1.6f;
                    open=Math.max(open,smoothBoard(progress/.25f)*(1f-smoothBoard((progress-.82f)/.18f)));
                }
                System.arraycopy(otherDoorRest[i][j],0,tempMatrix,0,16);
                Matrix.rotateM(tempMatrix,0,(j==1?-65:65)*open*open*(3-2*open),0,1,0);
                tm.setTransform(tm.getInstance(otherDoors[i][j]),tempMatrix);
            }
        }

        for(int i=0;i<19;i++){
            int k=616+i*3;
            float angle=gameState[k];
            if(streetPoleEntities[i]==0 || shownPoleAngles[i]==angle)continue;
            shownPoleAngles[i]=angle;
            Matrix.setIdentityM(tempMatrix,0);
            float lift=gameState[673+i];
            float floor=groundHeight(POLE_X[i],POLE_Z[i])*(float)Math.sin(angle);
            Matrix.translateM(tempMatrix,0,POLE_X[i],lift+floor,POLE_Z[i]);
            Matrix.rotateM(tempMatrix,0,(float)Math.toDegrees(angle),gameState[k+2],0,-gameState[k+1]);
            Matrix.translateM(tempMatrix,0,-POLE_X[i],0,-POLE_Z[i]);
            tm.setTransform(tm.getInstance(streetPoleEntities[i]),tempMatrix);
            if(i>=15)for(int e:signalEntities[i-15])if(e!=0){
                tm.setTransform(tm.getInstance(e),tempMatrix);
            }
        }
        for(int i=0;i<10;i++)translateNode(tm,trashEntities[i],0,gameState[135]>.5f&&(((int)gameState[136]&(1<<i))==0)?0:-100,0);
        translateNode(tm,workshopGate,0,gameState[62],0);
        if(yardBarrier!=0&&poseChanged(3,gameState[142],0,0)){Matrix.setIdentityM(tempMatrix,0);Matrix.translateM(tempMatrix,0,-63.35f,1.05f,54f);Matrix.rotateM(tempMatrix,0,Math.max(0f,Math.min(1f,gameState[142]/2.8f))*85f,0,0,1);Matrix.translateM(tempMatrix,0,63.35f,-1.05f,-54f);tm.setTransform(tm.getInstance(yardBarrier),tempMatrix);}
        updateStationOfficer(tm);
        translateNode(tm,chiefKeys,0,hasChiefKey()?-100:0,0);
        translateNode(tm,staffDoor,0,staffDoorOpen?2.3f:0,0);
        translateNode(tm,lockerDoor,0,lockerOpen?2.3f:0,0);
        translateNode(tm,inspectorUniform,0,(uniformWorn()||inventoryCount("inspector_uniform")>0)?-100:0,0);
        translateNode(tm,dpsIdCard,0,hasDpsIdPickup()?-100:0,0);
        if(batonPickup!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,183.55f,batonCollected()?-100f:.59f,3.55f);
            Matrix.rotateM(tempMatrix,0,90,1,0,0);
            tm.setTransform(tm.getInstance(batonPickup),tempMatrix);
        }
        translateNode(tm,cellGate,gameState[63]>0?0:2.55f,0,0);
        if(dutyOfficer!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,190,0,4.35f);
            Matrix.rotateM(tempMatrix,0,.65f*(float)Math.sin(gameState[27]*1.3f),0,0,1);
            tm.setTransform(tm.getInstance(dutyOfficer),tempMatrix);
        }
        for(int i=0;i<2;i++)if(stationStaff[i]!=0){
            float t=gameState[27]*.65f+i*2f;
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,190+(i==0?-3.2f:3.2f)+.85f*(float)Math.sin(t),gameState[48]==5?0:-100,4.35f);
            Matrix.rotateM(tempMatrix,0,(float)Math.cos(t)>0?90:-90,0,1,0);
            Matrix.rotateM(tempMatrix,0,1.5f*(float)Math.sin(t*9),0,0,1);
            tm.setTransform(tm.getInstance(stationStaff[i]),tempMatrix);
        }
        for(int i=4;i<6;i++){float target=gameState[1250+i]!=0?90f:0f;npcFallPose[i]+=Math.max(-180f*dt,Math.min(300f*dt,target-npcFallPose[i]));}
        if(yardGuardEntity!=0){Matrix.setIdentityM(tempMatrix,0);Matrix.translateM(tempMatrix,0,gameState[182],actorGround(gameState[182],gameState[183],23),gameState[183]);Matrix.rotateM(tempMatrix,0,(float)Math.toDegrees(-gameState[184]),0,1,0);Matrix.translateM(tempMatrix,0,0,.24f*npcFallPose[5]/90f,0);Matrix.rotateM(tempMatrix,0,npcFallPose[5],1,0,0);tm.setTransform(tm.getInstance(yardGuardEntity),tempMatrix);}
        int policePhase=(int)gameState[23];
        boolean walking=policePhase==2||policePhase==4||gameState[382]>.5f;
        boolean visible=gameState[64]>-900;
        float officerPosX=gameState[64],officerPosZ=gameState[65];
        float stride=officerTracked?(float)Math.hypot(officerPosX-officerLastX,officerPosZ-officerLastZ):0;
        officerLastX=officerPosX;officerLastZ=officerPosZ;officerTracked=visible;
        boolean officerRunning=dt>0&&stride/dt>3.4f;
        if(walking && stride<1)officerGait=(officerGait+stride*(officerRunning?6.06f:8f))%8f;
        int officerFrame=walking&&stride>.001f&&gameState[190]<=0?gaitFrame(officerGait,officerRunning?9:0,officerRunning?48:40):8;
        float officerViewYaw=gameState[66];
        if(talkRemaining>0&&spokenActor==4&&visible){
            float targetX=talkInspectorPartner>=0?npcX[talkInspectorPartner]:gameState[0];
            float targetZ=talkInspectorPartner>=0?npcZ[talkInspectorPartner]:gameState[1];
            float targetYaw=(float)Math.atan2(targetX-officerPosX,-(targetZ-officerPosZ));
            if(Float.isNaN(speakingOfficerYaw))speakingOfficerYaw=officerViewYaw;
            speakingOfficerYaw+=(float)Math.IEEEremainder(targetYaw-speakingOfficerYaw,2*Math.PI)*Math.min(1f,dt*9f);
            officerViewYaw=speakingOfficerYaw;
        }else speakingOfficerYaw=Float.NaN;
        setFrame(tm,5,officerFrame);
        int animatedOfficer=motionFrame(5,officerFrame);
        if(inspectorEntity!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,officerPosX,animatedOfficer!=0?-100:visible?actorGround(officerPosX,officerPosZ,22):-100,officerPosZ);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(officerViewYaw),0,1,0);
            tm.setTransform(tm.getInstance(inspectorEntity),tempMatrix);
        }
        if(animatedOfficer!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,officerPosX,visible?actorGround(officerPosX,officerPosZ,22):-100,officerPosZ);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(officerViewYaw),0,1,0);
            Matrix.translateM(tempMatrix,0,0,.24f*npcFallPose[4]/90f,0);Matrix.rotateM(tempMatrix,0,npcFallPose[4],1,0,0);
            tm.setTransform(tm.getInstance(animatedOfficer),tempMatrix);
        }
        if(inspectorBaton!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,officerPosX,visible?actorGround(officerPosX,officerPosZ,22):-100f,officerPosZ);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(officerViewYaw),0,1,0);
            Matrix.translateM(tempMatrix,0,0,.24f*npcFallPose[4]/90f,0);Matrix.rotateM(tempMatrix,0,npcFallPose[4],1,0,0);
            float phase=officerFrame==8?0:(float)Math.sin((officerFrame>=9?officerFrame-9:officerFrame)*Math.PI/4);
            Matrix.translateM(tempMatrix,0,0,1.40f,0);
            Matrix.rotateM(tempMatrix,0,(float)Math.toDegrees(-phase*.31f),1,0,0);
            Matrix.translateM(tempMatrix,0,.32f,.88f-1.40f,-.05f);
            boolean signaling=policePhase==2&&gameState[15]>.5f;
            Matrix.rotateM(tempMatrix,0,signaling?65f+35f*(float)Math.sin(idleTime*7f):165f,1,0,0);
            Matrix.translateM(tempMatrix,0,0,.045f,0);
            tm.setTransform(tm.getInstance(inspectorBaton),tempMatrix);
        }
        translateNode(tm,officerWalker,officerPosX,-100,officerPosZ);
        for(int i=0;i<6;i++){
            int paint=(int)gameState[67+i];
            if(paint!=shownPaint[i] && paint>0 && paint<=finishes.length){
                float[] c=finishes[paint-1];
                for(MaterialInstance material:paints.get(i))material.setParameter("baseColorFactor",c[0],c[1],c[2],1f);
                shownPaint[i]=paint;
            }
            }
        for(int i=0;i<9;i++){
            float front=vehicleDamage(i,1),rear=vehicleDamage(i,2);
            // Lamp damage can change independently of body deformation.
            float ll=gameState[164+i*2],rr=gameState[165+i*2];
            if(panelCacheReady&&front==lastFront[i]&&rear==lastRear[i]&&ll==lastLampL[i]&&rr==lastLampR[i])continue;
            lastFront[i]=front;lastRear[i]=rear;lastLampL[i]=ll;lastLampR[i]=rr;
            for(int j=0;j<7;j++){
                int e=panelEntities[i][j];if(e==0)continue;
                System.arraycopy(panelRest[i][j],0,tempMatrix,0,16);
                boolean frontPart=j<3||j==5;
                float severity=j==2?gameState[164+i*2]:j==5?gameState[165+i*2]:frontPart?front:rear;
                severity=severity*severity*.35f+severity*.65f;
                tempMatrix[14]+=(frontPart?-.34f:.29f)*severity;
                tempMatrix[13]+=(j==0||j==3?.14f:-.11f)*severity;
                Matrix.rotateM(tempMatrix,0,(j==0?-23:j==3?19:12)*severity,1,0,0);
                Matrix.rotateM(tempMatrix,0,(j%2==0?7f:-8f)*severity,0,0,1);
                Matrix.scaleM(tempMatrix,0,1f-.035f*severity,1f-.10f*severity,1f-.15f*severity);
                if((j==2&&gameState[164+i*2]>.48f)||(j==5&&gameState[165+i*2]>.48f)||(j==4&&rear>.55f)||(j==6&&rear>.75f))Matrix.scaleM(tempMatrix,0,0f,0f,0f);
                if(hideExterior(i))tempMatrix[13]-=100f;
                tm.setTransform(tm.getInstance(e),tempMatrix);
            }
        }
        panelCacheReady=true;
        for(int i=0;i<6;i++)if(spawnedEntities[i]!=0){
            int k=201+i*4,type=(int)gameState[k+3];
            if(type==7&&i==5){
                int paint=(int)gameState[718];
                if(paint!=spawnedColor[i]){
                    float[] col=paint>0&&paint<=finishes.length?finishes[paint-1]:new float[]{1f,.63f,.015f};
                    for(MaterialInstance m:spawnedPaints.get(i))m.setParameter("baseColorFactor",col[0],col[1],col[2],1f);
                    spawnedColor[i]=paint;
                }
            }else if(type>0&&type<=6&&spawnedColor[i]!=type){
                float[][] colors={{.30f,.34f,.38f},{.055f,.085f,.14f},{.09f,.10f,.11f},{.34f,.055f,.035f},{.63f,.64f,.60f},{.14f,.24f,.18f}};
                float[] col=colors[type-1];
                for(MaterialInstance m:spawnedPaints.get(i))m.setParameter("baseColorFactor",col[0],col[1],col[2],1f);
                spawnedColor[i]=type;
            }
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,gameState[k],type>0&&!hideExterior(9+i)?vehicleGround(gameState[k],gameState[k+1],gameState[k+2]):-100,gameState[k+1]);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(gameState[k+2]),0,1,0);
            tm.setTransform(tm.getInstance(spawnedEntities[i]),tempMatrix);
        }
        for(int i=0;i<2;i++)if(yardVehicles[i]!=0&&poseChanged(i,gameState[143+i*3],gameState[144+i*3],gameState[145+i*3])){Matrix.setIdentityM(tempMatrix,0);Matrix.translateM(tempMatrix,0,gameState[143+i*3],hideExterior(7+i)?-100f:vehicleGround(gameState[143+i*3],gameState[144+i*3],gameState[145+i*3]),gameState[144+i*3]);Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(gameState[145+i*3]),0,1,0);Matrix.translateM(tempMatrix,0,64-i*6,0,-64);tm.setTransform(tm.getInstance(yardVehicles[i]),tempMatrix);}
        for(int i=0;i<3;i++)if(trafficCars[i]!=0){
            int color=(int)gameState[728+i*6];
            if(color>0&&color<=5&&trafficColors[i]!=color){
                float[][] colors={{.30f,.34f,.38f},{.055f,.085f,.14f},{.09f,.10f,.11f},{.34f,.055f,.035f},{.63f,.64f,.60f}};
                float[] c=colors[color-1];
                for(MaterialInstance m:trafficPaints.get(i))m.setParameter("baseColorFactor",c[0],c[1],c[2],1f);
                trafficColors[i]=color;
            }
            int k=192+i*3;
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,gameState[k],hideExterior(15+i)?-100f:vehicleGround(gameState[k],gameState[k+1],gameState[k+2]),gameState[k+1]);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(gameState[k+2]),0,1,0);
            tm.setTransform(tm.getInstance(trafficCars[i]),tempMatrix);
        }
        if(policeCar!=0&&poseChanged(2,gameState[20],gameState[21],gameState[22])){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,gameState[20],hideExterior(6)?-100f:vehicleGround(gameState[20],gameState[21],gameState[22]),gameState[21]);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(gameState[22]),0,1,0);
            Matrix.translateM(tempMatrix,0,9.4f,0,-6f);
            tm.setTransform(tm.getInstance(policeCar),tempMatrix);
        }
        for(int i=0;i<6;i++){
            if(brokenCars[i]&&gameState[73+i]==0&&gameState[53+i]==0){restoreGlass(i,"glass_windshield");brokenCars[i]=false;lastCarPose[i*3]=Float.NaN;}
            if(brokenRear[i]&&gameState[79+i]==0){restoreGlass(i,"glass_rear");brokenRear[i]=false;lastCarPose[i*3]=Float.NaN;}
            boolean legacy=gameState[73+i]==0 && gameState[79+i]==0 && gameState[53+i]>.35f;
            if(!brokenCars[i] && (gameState[73+i]>.53f || legacy)){
                hideGlass(i,"glass_windshield");brokenCars[i]=true;
            }
            if(!brokenRear[i] && gameState[79+i]>.53f){
                hideGlass(i,"glass_rear");brokenRear[i]=true;
            }
        }
        boolean boarding=vehicleTransition>0 && transitionCar>=0;
        float actorX=gameState[0],actorZ=gameState[1],actorY=gameState[24],actorHeading=gameState[2],bend=0;
        if(boarding){
            int b=vehiclePoseIndex(transitionCar);
            float a=gameState[b+2],cx=gameState[b],cz=gameState[b+1];
            float t=1f-vehicleTransition/1.6f;
            float p=transitionEntering?t:1f-t;
            float side=transitionSeat==0||transitionSeat==2?-1:1,back=transitionSeat>=2?.98f:.22f;
            float sx=cx+(float)Math.cos(a)*side*1.65f-(float)Math.sin(a)*back,
                sz=cz+(float)Math.sin(a)*side*1.65f+(float)Math.cos(a)*back;
            float ix=cx+(float)Math.cos(a)*side*.38f-(float)Math.sin(a)*back,
                iz=cz+(float)Math.sin(a)*side*.38f+(float)Math.cos(a)*back;
            float approach=smoothBoard(p/.30f),slide=smoothBoard((p-.25f)/.65f);
            float ox=transitionEntering?boardingStartX:sx,oz=transitionEntering?boardingStartZ:sz;
            actorX=ox+(sx-ox)*approach+(ix-sx)*slide;
            actorZ=oz+(sz-oz)*approach+(iz-sz)*slide;
            actorHeading=a-side*1.5707963f*(1f-slide);
            actorY=actorGround(actorX,actorZ,0)*(1-slide)+vehicleGround(cx,cz,a)*slide;
            bend=p;
        }
        if(arrestPending){bend=.45f*(float)Math.sin(Math.PI*Math.min(1,arrestAnim/1.8f));}
        float poseResponse=1f-(float)Math.exp(-11f*dt);
        crouchBlend+=((boarding?bend:gameState[26])-crouchBlend)*poseResponse;
        strideLean+=(Math.min(1f,gameState[4]/5.4f)-strideLean)*poseResponse;
        int pose=Math.min(3,Math.round(crouchBlend*4)-1);
        if(pose>=0&&crouchFrames[pose]==0)pose=-1;
        // PlayerRoot contains all gait meshes. Only one may be visible.
        // Crouching uses a separate mesh attached to the same root.
        float phaseDelta=gameState[3]-previousWalkPhase;
        previousWalkPhase=gameState[3];
        if(phaseDelta>=0&&phaseDelta<2f)
            playerGait=(playerGait+phaseDelta*(hud.sprinting?1.698f:2.581f))%8f;
        int playerFrame=pose>=0?-1:gameState[4]>.1f?
            gaitFrame(playerGait,hud.sprinting?32:0,hud.sprinting?56:40):8;
        if(boarding)playerFrame=20+Math.min(11,Math.max(0,Math.round(bend*11)));
        else if(!hud.carMode&&jumpMotionTime>=0)playerFrame=17+(jumpMotionTime<.20f?0:jumpMotionTime<.83f?1:2);
        setFrame(tm,0,playerFrame);
        int civilianCrouch=uniformWorn()||boarding||jumpMotionTime>=0?-1:pose;
        if(civilianCrouch!=shownCrouch){
            if(shownCrouch>=0)scene.removeEntity(crouchFrames[shownCrouch]);
            if(civilianCrouch>=0)scene.addEntity(crouchFrames[civilianCrouch]);
            shownCrouch=civilianCrouch;
        }
        boolean torchBody=flashThirdBody();
        int torchFrame=gameState[4]>.1f?(int)(gameState[3]*1.3f)%8:8;
        int torchStep=flashCrouchStep(),torchOutfit=uniformWorn()?1:0;
        int body=torchBody?(torchStep==0?flashBodies[torchOutfit][torchFrame]:flashCrouchBodies[torchOutfit][torchStep-1]):0;
        int grip=torchBody?thirdFlashGrip[torchOutfit]:0;
        if(shownFlashBody!=body){
            if(shownFlashBody!=0)hideFlashEntity(tm,shownFlashBody);
            shownFlashBody=body;
        }
        if(shownFlashGrip!=grip){
            if(shownFlashGrip!=0)hideFlashEntity(tm,shownFlashGrip);
            shownFlashGrip=grip;
        }
        if(body!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,actorX,actorY,actorZ);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(actorHeading),0,1,0);
            tm.setTransform(tm.getInstance(body),tempMatrix);
        }
        if(grip!=0){
            thirdFlashPose(tempMatrix,actorX,actorY,actorZ,actorHeading);
            tm.setTransform(tm.getInstance(grip),tempMatrix);
        }
        actorContact(tm,0,actorX,actorY,actorZ,actorHeading,(hud.third||freeCam)&&!hud.carMode&&!boarding);
        updateWheels(tm,dt);
        updateDistrictPedestrians(tm);
        updateAmbientTraffic(tm);
        updateTaxiPanels(tm);
        updateTrafficPoloWheels(tm,dt);
        updatePoloSteering(tm);
        boolean seatedVisible=hud.carMode&&!boarding&&(hud.third||freeCam);
        for(int outfit=0;outfit<2;outfit++){
            float a=gameState[14],cx=gameState[12],cz=gameState[13];
            int seat=(int)gameState[381];
            float side=seat==0||seat==2?-.38f:.38f,back=seat>=2?.98f:.22f;
            for(int passenger=0;passenger<2;passenger++){
                int entity=outfit==0?(passenger==0?seatedPlayer:passengerPlayer)
                                    :(passenger==0?seatedOfficer:passengerOfficer);
                if(entity==0)continue;
                boolean show=seatedVisible&&(uniformWorn()==(outfit==1))&&((seat!=0)==(passenger==1));
                Matrix.setIdentityM(tempMatrix,0);
                Matrix.translateM(tempMatrix,0,cx+(float)Math.cos(a)*side-(float)Math.sin(a)*back,
                    show?vehicleGround(cx,cz,a):-100f,cz+(float)Math.sin(a)*side+(float)Math.cos(a)*back);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                tm.setTransform(tm.getInstance(entity),tempMatrix);
            }
        }
        boolean uniformVisible=uniformWorn()&&!torchBody&&(hud.third||freeCam||boarding)&&(!hud.carMode||boarding);
        int uniformFrame=playerFrame;
        if(pose>=0&&!boarding)uniformFrame=64+pose;
        boolean hasUniformFrames=playerOfficerFrames[8]!=0;
        int nextUniformFrame=uniformVisible?uniformFrame:-1;
        for(int i=0;i<playerOfficerFrames.length;i++)if(playerOfficerFrames[i]!=0){
            if(i!=nextUniformFrame&&shownUniformFrame!=-2&&i!=shownUniformFrame)continue;
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,actorX,i==nextUniformFrame?actorY:-100f,actorZ);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(actorHeading),0,1,0);
            tm.setTransform(tm.getInstance(playerOfficerFrames[i]),tempMatrix);
        }
        shownUniformFrame=nextUniformFrame;
        if(disguiseActor!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,actorX,uniformVisible&&!hasUniformFrames?actorY:-100f,actorZ);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(actorHeading),0,1,0);
            tm.setTransform(tm.getInstance(disguiseActor),tempMatrix);
        }
        if(actor!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,actorX,!uniformWorn()&&(hud.third||freeCam||boarding)&&(!hud.carMode||boarding)&&detailedPlayer==null?actorY+(gameState[4]>.1f?.025f*(float)Math.abs(Math.sin(gameState[3])):0f):-100f,actorZ);
            // Preserve foot contact until articulated crouch frames are available.
            Matrix.rotateM(tempMatrix,0,(float)-Math.toDegrees(actorHeading),0,1,0);
            Matrix.rotateM(tempMatrix,0,-4f*strideLean,1,0,0);
            tm.setTransform(tm.getInstance(actor),tempMatrix);
        }
        if(detailedPlayer!=null){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,actorX,(hud.third||freeCam||boarding)&&(!hud.carMode||boarding)?actorY:-100f,actorZ);
            Matrix.rotateM(tempMatrix,0,180f-(float)Math.toDegrees(actorHeading),0,1,0);
            Matrix.rotateM(tempMatrix,0,-18f*bend,1,0,0);
            Matrix.scaleM(tempMatrix,0,playerScale,playerScale,playerScale);
            Matrix.translateM(tempMatrix,0,-playerCenter[0],-playerCenter[1]+playerHalf[1],-playerCenter[2]);
            tm.setTransform(tm.getInstance(detailedPlayer.getRoot()),tempMatrix);
            if(playerAnimator!=null&&playerAnimator.getAnimationCount()>0){
                boolean moving=gameState[4]>.1f;
                int clip=moving||idleClip<0?walkClip:idleClip;
                float duration=playerAnimator.getAnimationDuration(clip);
                if(duration>.01f){float t=(moving?gameState[3]/3.1f/2.8f:idleClip>=0?idleTime:0)%duration;playerAnimator.applyAnimation(clip,t);playerAnimator.updateBoneMatrices();}
            }
            return;
        }
        float walk=gameState[4]>.1f?(float)Math.sin(gameState[3])*Math.min(29f,gameState[4]*10f):0f;
        limb(tm,legLeft,-.105f,.87f,walk);limb(tm,legRight,.105f,.87f,-walk);
        limb(tm,armLeft,-.30f,1.44f,arrestPending?55f*Math.min(1,arrestAnim/.7f):-walk*.65f);limb(tm,armRight,.30f,1.44f,arrestPending?55f*Math.min(1,arrestAnim/.7f):walk*.65f);
    }
    private void restoreGlass(int car,String part){
        int e=findSceneEntity("CarFallback"+car+"_"+part);
        if(e!=0&&brokenWindowEntities.remove(Integer.valueOf(e)))scene.addEntity(e);
    }
    private void hideGlass(int car,String part){
        int e=findSceneEntity("CarFallback"+car+"_"+part);
        if(e!=0 && !brokenWindowEntities.contains(e)){brokenWindowEntities.add(e);scene.removeEntity(e);}
    }
    private float lastPatrolPower=Float.NaN;
    private final float[][] policePoseCache={{Float.NaN,0,0},{Float.NaN,0,0},{Float.NaN,0,0},{Float.NaN,0,0},{Float.NaN,0,0}};
    private boolean poseChanged(int i,float x,float z,float yaw){float[] p=policePoseCache[i];if(p[0]==x&&p[1]==z&&p[2]==yaw)return false;p[0]=x;p[1]=z;p[2]=yaw;return true;}
    private void translateNode(TransformManager tm,int entity,float x,float y,float z){
        if(entity==0)return;
        float[] old=stationaryTransforms.get(entity);
        if(old!=null && old[0]==x && old[1]==y && old[2]==z)return;
        if(old==null){old=new float[3];stationaryTransforms.put(entity,old);}
        old[0]=x;old[1]=y;old[2]=z;
        Matrix.setIdentityM(tempMatrix,0);Matrix.translateM(tempMatrix,0,x,y,z);
        tm.setTransform(tm.getInstance(entity),tempMatrix);
    }
    // One camera-space transform drives both the held item and its grips.
    private void viewItemPose(float[] m,int item){
        float yaw=(float)Math.atan2(gameState[8]-gameState[5],-(gameState[10]-gameState[7]));
        float pitch=(float)Math.toDegrees(Math.asin(Math.max(-1f,Math.min(1f,(gameState[9]-gameState[6])/10f))));
        float tilt=(float)Math.sin(Math.PI*Math.min(1,reloadRemaining/1.8f));
        float sway=(float)Math.sin(gameState[3])*strideLean;
        Matrix.setIdentityM(m,0);
        Matrix.translateM(m,0,gameState[5],gameState[6],gameState[7]);
        Matrix.rotateM(m,0,-(float)Math.toDegrees(yaw),0,1,0);
        Matrix.rotateM(m,0,pitch,1,0,0);
        float x=item==1?.16f:item==2?.13f:.18f;
        float z=item==1?-.52f:item==2?-.58f:-.48f;
        Matrix.translateM(m,0,x+.012f*sway,-.15f-.07f*tilt,z+recoil*.06f);
        if(item!=3&&item!=4){
            Matrix.rotateM(m,0,(item==2?9f:13f)*recoil-34f*tilt,1,0,0);
            Matrix.rotateM(m,0,25f*tilt+1.5f*sway,0,0,1);
        }
    }
    private boolean flashThirdBody(){
        return weapon==4&&!hud.carMode&&(hud.third||freeCam)&&vehicleTransition<=0&&teleportTime<0;
    }
    private void hideFlashEntity(TransformManager tm,int entity){
        Matrix.setIdentityM(tempMatrix,0);
        Matrix.translateM(tempMatrix,0,0,-100,0);
        tm.setTransform(tm.getInstance(entity),tempMatrix);
    }
    private int flashCrouchStep(){return Math.max(0,Math.min(4,Math.round(crouchBlend*4)));}
    private float flashPitch(){
        return (float)Math.toDegrees(Math.asin(Math.max(-1f,Math.min(1f,(gameState[9]-gameState[6])/10f))));
    }
    private void thirdFlashPose(float[] m,float x,float y,float z,float heading){
        float crouch=flashCrouchStep()/4f;
        Matrix.setIdentityM(m,0);
        Matrix.translateM(m,0,x,y,z);
        Matrix.rotateM(m,0,-(float)Math.toDegrees(heading),0,1,0);
        Matrix.translateM(m,0,.235f,1.36f-.53f*crouch,-.15f*crouch);
        Matrix.rotateM(m,0,flashPitch(),1,0,0);
        Matrix.translateM(m,0,.035f,-.28f,-.32f);
    }
    private void flashPose(float[] m){
        if(!hud.third&&!freeCam){viewItemPose(m,4);return;}
        thirdFlashPose(m,gameState[0],gameState[24],gameState[1],gameState[2]);
    }
    private void updateWeapon(float dt){
        recoil*=Math.exp(-dt*(weapon==2?15f:11f));
        fireCooldown=Math.max(0,fireCooldown-dt);muzzleTime=Math.max(0,muzzleTime-dt);
        if(reloadRemaining>0){
            reloadRemaining-=dt;
            if(reloadRemaining<=0){int amount=Math.min((weapon==2?30:12)-magazine,reserveAmmo);magazine+=amount;reserveAmmo-=amount;}
        }
        if(vehicleTransition<=0&&fireHeld&&gameState[48]==0&&gameState[23]!=3&&(weapon==1||weapon==2)&&!hud.carMode&&reloadRemaining<=0&&fireCooldown<=0&&magazine>0){
            magazine--;fireCooldown=weapon==2?.12f:.28f;muzzleTime=.06f;npcFear=12;
            recoil=1;
            if(shotPool!=null&&shotSounds[weapon]!=0)shotPool.play(shotSounds[weapon],masterVolume(),masterVolume(),1,0,.96f+(float)Math.random()*.08f);
            nativeShoot(nativeGame);hud.lookY-=weapon==2?2:4;
        }
        TransformManager tm=engine.getTransformManager();
        for(int i=1;i<=4;i++){
            int e=i==1?pistolEntity:i==2?rifleEntity:i==3?playerBaton:flashlightModel;if(e==0)continue;
            Matrix.setIdentityM(tempMatrix,0);
            if(weapon!=i||hud.carMode||(freeCam&&i!=4)||teleportTime>=0||vehicleTransition>0)Matrix.translateM(tempMatrix,0,0,-100,0);
            else if(i==4){flashPose(tempMatrix);}
            else if(!hud.third){
                viewItemPose(tempMatrix,i);
                if(i==3){Matrix.rotateM(tempMatrix,0,-90f,1,0,0);Matrix.rotateM(tempMatrix,0,-12f,0,0,1);}
            }
            else if(uniformWorn()){
                float a=gameState[2];
                Matrix.translateM(tempMatrix,0,gameState[0],gameState[24],gameState[1]);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                int frame=gameState[4]>.1f?(int)(gameState[3]*1.3f)%8:8;
                float phase=frame==8?0:(float)Math.sin(frame*Math.PI/4);
                Matrix.translateM(tempMatrix,0,0,1.40f,0);
                Matrix.rotateM(tempMatrix,0,(float)Math.toDegrees(-phase*.31f),1,0,0);
                if(i==3){
                    Matrix.translateM(tempMatrix,0,.32f,.88f-1.40f,-.05f);
                    Matrix.rotateM(tempMatrix,0,165f,1,0,0);
                    Matrix.translateM(tempMatrix,0,0,.045f,0);
                }else{
                    Matrix.translateM(tempMatrix,0,.32f,.98f-1.40f,.04f);
                }
            }
            else if(i==3){
                float a=hud.third?gameState[2]:(float)Math.atan2(gameState[8]-gameState[5],-(gameState[10]-gameState[7]));
                Matrix.translateM(tempMatrix,0,hud.third?gameState[0]:gameState[5],hud.third?1.12f+gameState[24]-crouchBlend*.35f:gameState[6],hud.third?gameState[1]:gameState[7]);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                if(!hud.third)Matrix.rotateM(tempMatrix,0,(float)Math.toDegrees(Math.asin(Math.max(-1f,Math.min(1f,(gameState[9]-gameState[6])/10f)))),1,0,0);
                Matrix.translateM(tempMatrix,0,hud.third?.30f:.18f,hud.third?-.23f:-.23f,hud.third?-.05f:-.48f);
                Matrix.rotateM(tempMatrix,0,hud.third?165f:-90f,1,0,0);
                if(hud.third)Matrix.translateM(tempMatrix,0,0,.045f,0);
                if(!hud.third)Matrix.rotateM(tempMatrix,0,-12f,0,0,1);
            }
            else{
                float dx=gameState[8]-gameState[5],dz=gameState[10]-gameState[7];
                float a=(float)Math.atan2(dx,-dz);
                if(hud.third)a=gameState[2];
                float wx=hud.third?gameState[0]:gameState[5],wz=hud.third?gameState[1]:gameState[7];
                float wy=hud.third?1.12f+gameState[24]-crouchBlend*.35f:gameState[6];
                float cameraPitch=(float)Math.toDegrees(Math.asin(Math.max(-1f,Math.min(1f,(gameState[9]-gameState[6])/10f))));
                float tilt=(float)Math.sin(Math.PI*Math.min(1,reloadRemaining/1.8f));
                float sway=(float)Math.sin(gameState[3])*strideLean;
                Matrix.translateM(tempMatrix,0,wx,wy,wz);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                if(!hud.third)Matrix.rotateM(tempMatrix,0,cameraPitch,1,0,0);
                Matrix.translateM(tempMatrix,0,(hud.third?.24f:(i==1?.16f:.13f))+.012f*sway,hud.third?0:-.15f-.07f*tilt,(hud.third?-.14f:(i==1?-.52f:-.58f))+recoil*.06f);
                Matrix.rotateM(tempMatrix,0,(i==2?9f:13f)*recoil-34f*tilt,1,0,0);
                Matrix.rotateM(tempMatrix,0,25f*tilt+1.5f*sway,0,0,1);
            }
            tm.setTransform(tm.getInstance(e),tempMatrix);
        }
    }
    private void limb(TransformManager tm,int entity,float x,float y,float angle){
        if(entity==0)return;
        Matrix.setIdentityM(tempMatrix,0);Matrix.translateM(tempMatrix,0,x,y,0);
        Matrix.rotateM(tempMatrix,0,angle,1,0,0);tm.setTransform(tm.getInstance(entity),tempMatrix);
    }
    private boolean freeCam=false,freeFast=false,holdingObject=false;
    private void releaseObject(){
        if(holdingObject&&nativeGame!=0)nativeGrab(nativeGame,2,0,0,0,0,0,0);
        holdingObject=false;
    }
    private void grabObject(){
        if(holdingObject){releaseObject();return;}
        float cp=(float)Math.cos(freePitch);
        holdingObject=nativeGrab(nativeGame,0,freeX,freeY,freeZ,(float)Math.sin(freeYaw)*cp,(float)Math.sin(freePitch),-(float)Math.cos(freeYaw)*cp);
        if(!holdingObject){saveMessage="Наведите прицел на автомобиль или NPC";saveMessageTime=2;}
    }
    private static final float TELEPORT_DURATION=4f, TELEPORT_CUT=.9f, TELEPORT_SECOND_CUT=1.7f, TELEPORT_THIRD_CUT=2.5f, TELEPORT_RISE=.8f;
    private float teleportTime=-1,teleportX,teleportY,teleportZ,teleportYaw;
    private float originCamX,originCamY,originCamZ,originLookX,originLookY,originLookZ;
    private boolean teleportApplied;
    private static float smoothTeleport(float t){
        t=Math.max(0,Math.min(1,t));return t*t*(3-2*t);
    }
    private void startTeleport(){
        if(!freeCam||nativeGame==0||teleportTime>=0)return;
        releaseObject();
        float[] spot=nativeTeleport(nativeGame,freeX,freeZ,freeYaw,false);
        if(spot==null){
            saveMessage="Нет свободного места для перемещения";saveMessageTime=3;return;
        }
        teleportX=spot[0];teleportY=spot[1];teleportZ=spot[2];teleportYaw=freeYaw;
        originCamX=gameState[5];originCamY=gameState[6];originCamZ=gameState[7];
        originLookX=gameState[8];originLookY=gameState[9];originLookZ=gameState[10];
        teleportTime=0;teleportApplied=false;vehicleTransition=0;transitionApplied=false;
        hud.reset();actionFlags=0;interactPulse=purchasePulse=false;fireHeld=false;
        hud.invalidate();
    }
    private void updateTeleport(float dt){
        if(teleportTime<0)return;
        teleportTime+=dt;
        if(!teleportApplied && teleportTime>=TELEPORT_CUT){
            float[] spot=nativeTeleport(nativeGame,teleportX,teleportZ,teleportYaw,true);
            if(spot==null){
                teleportTime=-1;saveMessage="Место занято";saveMessageTime=3;return;
            }
            teleportX=spot[0];teleportY=spot[1];teleportZ=spot[2];
            teleportApplied=true;freeCam=false;freeFast=false;freeReturn=0;
            hud.third=gameState[48]==0;hud.carMode=false;hud.reset();
        }
        if(teleportTime>=TELEPORT_DURATION)teleportTime=-1;
    }
    private void teleportCamera(){
        float t=teleportTime;
        if(t<TELEPORT_CUT){
            float k=smoothTeleport(t/TELEPORT_RISE);
            float rise=gameState[48]>0?1.5f:38f;
            float x=originCamX+3*k*rise/38f,y=originCamY+rise*k,z=originCamZ+5*k*rise/38f;
            camera.lookAt(x,y,z,originLookX+(originCamX-originLookX)*k,
                originLookY+(0.1f-originLookY)*k,originLookZ+(originCamZ-originLookZ)*k,0,1,0);
        }else if(t<TELEPORT_THIRD_CUT){
            boolean second=t>=TELEPORT_SECOND_CUT;
            float start=second?TELEPORT_SECOND_CUT:TELEPORT_CUT;
            float end=second?TELEPORT_THIRD_CUT:TELEPORT_SECOND_CUT;
            float k=smoothTeleport((t-start)/(end-start));
            float scale=gameState[48]>0?.055f:1f;
            float offset=second?(-9+3*k):(6-4*k);
            camera.lookAt(teleportX+offset*scale,teleportY+(second?19-5*k:37-7*k)*scale,
                teleportZ+(second?-7+2*k:7-3*k)*scale,teleportX,teleportY+.5f,teleportZ,0,1,0);
        }else{
            float k=smoothTeleport((t-TELEPORT_THIRD_CUT)/(TELEPORT_DURATION-TELEPORT_THIRD_CUT));
            float scale=gameState[48]>0?.12f:1f;
            float sx=teleportX+3*scale,sy=teleportY+11*scale,sz=teleportZ+3*scale;
            camera.lookAt(sx+(gameState[5]-sx)*k,sy+(gameState[6]-sy)*k,sz+(gameState[7]-sz)*k,
                teleportX+(gameState[8]-teleportX)*k,teleportY+1+(gameState[9]-teleportY-1)*k,
                teleportZ+(gameState[10]-teleportZ)*k,0,1,0);
        }
    }
    private float freeX,freeY,freeZ,freeYaw,freePitch,freeVX,freeVY,freeVZ,freeReturn;
    private float freeIndoorX,freeIndoorZ;
    private void toggleFreeCamera(){
        if(hud==null||!ready||overlayOpen)return;
        if(freeCam)releaseObject();
        if(!freeCam){
            freeX=gameState[5];freeY=gameState[6];freeZ=gameState[7];
            float dx=gameState[8]-freeX,dy=gameState[9]-freeY,dz=gameState[10]-freeZ;
            freeYaw=(float)Math.atan2(dx,-dz);
            freePitch=(float)Math.atan2(dy,Math.hypot(dx,dz));
            freeIndoorX=freeX;freeIndoorZ=freeZ;
            freeVX=freeVY=freeVZ=0;freeReturn=0;
        }else freeReturn=.35f;
        freeCam=!freeCam;freeFast=false;
        hud.reset();actionFlags=0;interactPulse=purchasePulse=false;weaponWheel=false;fireHeld=false;
        hud.invalidate();
    }
    private void updateFreeCamera(float dt){
        if(!freeCam||teleportTime>=0)return;
        freeYaw=(float)Math.IEEEremainder(freeYaw+hud.lookX*.0035f,Math.PI*2);
        freePitch=Math.max(-1.48f,Math.min(1.48f,freePitch-hud.lookY*.0035f));
        float speed=freeFast?24f:6f;
        float sn=(float)Math.sin(freeYaw),cs=(float)Math.cos(freeYaw);
        float forward=hud.moveY,side=hud.moveX;
        float targetX=(sn*forward+cs*side)*speed,targetZ=(-cs*forward+sn*side)*speed;
        float targetY=((hud.heightUpId!=-1?1f:0f)-(hud.heightDownId!=-1?1f:0f))*(freeFast?12f:6f);
        float response=1f-(float)Math.exp(-12f*dt);
        freeVX+=(targetX-freeVX)*response;freeVZ+=(targetZ-freeVZ)*response;freeVY+=(targetY-freeVY)*response;
        freeX+=freeVX*dt;freeY+=freeVY*dt;freeZ+=freeVZ*dt;
        if(gameState[48]!=0){
            freeX=Math.max(freeIndoorX-4.5f,Math.min(freeIndoorX+4.5f,freeX));
            freeZ=Math.max(freeIndoorZ-4.5f,Math.min(freeIndoorZ+4.5f,freeZ));
            freeY=Math.max(.25f,Math.min(3.1f,freeY));
        }else{
            freeY=Math.max(groundHeight(freeX,freeZ)+.25f,Math.min(60f,freeY));
        }
        hud.heightMotion=0;
        if(holdingObject){
            float cp=(float)Math.cos(freePitch);
            nativeGrab(nativeGame,1,freeX,freeY,freeZ,sn*cp,(float)Math.sin(freePitch),-cs*cp);
        }
    }
    private void updateFirstPerson(float dt){
        if(engine==null||scene==null)return;
        boolean active=!hud.third&&!freeCam&&freeReturn<=0&&vehicleTransition<=0&&teleportTime<0;
        boolean driving=active&&hud.carMode;
        boolean passenger=driving&&gameState[381]>.5f;
        boolean genericCockpit=driving&&!drivingPolo();
        if(genericCockpit!=cockpitVisible){
            cockpitVisible=genericCockpit;
            if(viewDash!=0){if(genericCockpit)scene.addEntity(viewDash);else scene.removeEntity(viewDash);}
            if(viewWheel!=0){if(genericCockpit)scene.addEntity(viewWheel);else scene.removeEntity(viewWheel);}
        }
        TransformManager tm=engine.getTransformManager();
        if(genericCockpit){
            float a=gameState[14];
            for(int k=0;k<2;k++){
                int e=k==0?viewDash:viewWheel;if(e==0)continue;
                Matrix.setIdentityM(tempMatrix,0);
                Matrix.translateM(tempMatrix,0,gameState[12],vehicleGround(gameState[12],gameState[13],a),gameState[13]);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                if(k==1 && passenger){Matrix.translateM(tempMatrix,0,0,-100,0);}
                else if(k==1){
                    Matrix.translateM(tempMatrix,0,-.38f,1.20f,-.66f);
                    Matrix.rotateM(tempMatrix,0,-15f,1,0,0);
                    Matrix.rotateM(tempMatrix,0,-gameState[244]*120f,0,0,1);
                }
                tm.setTransform(tm.getInstance(e),tempMatrix);
            }
        }
        viewStride+=(Math.min(1f,gameState[4]/4f)-viewStride)*(1f-(float)Math.exp(-9f*dt));
        float dx=gameState[8]-gameState[5],dz=gameState[10]-gameState[7];
        float yaw=(float)Math.atan2(dx,-dz);
        float pitch=(float)Math.toDegrees(Math.asin(Math.max(-1f,Math.min(1f,(gameState[9]-gameState[6])/10f))));
        for(int side=0;side<2;side++){
            int pose=driving?1:weapon==3?(side==1?1:0):Math.min(2,weapon);
            int outfit=uniformWorn()?1:0;
            boolean batonGrip=active&&!driving&&weapon==3&&side==1;
            boolean torchGrip=active&&!driving&&weapon==4&&side==1;
            int entity=passenger?0:driving?viewSteerHands[outfit][side]:weapon==4?(torchGrip?viewFlashGrip[outfit]:0):batonGrip?viewBatonGrip[outfit]:active?viewArms[outfit][side][pose]:0;
            if(shownViewArms[side]!=entity){
                if(shownViewArms[side]!=0)scene.removeEntity(shownViewArms[side]);
                if(entity!=0)scene.addEntity(entity);
                shownViewArms[side]=entity;
            }
            if(entity==0)continue;
            Matrix.setIdentityM(tempMatrix,0);
            if(driving){
                float a=gameState[14];
                Matrix.translateM(tempMatrix,0,gameState[12],vehicleGround(gameState[12],gameState[13],a),gameState[13]);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                if(drivingPolo())Matrix.translateM(tempMatrix,0,-.37f,.94f,-.574f);
                else Matrix.translateM(tempMatrix,0,-.38f,1.20f,-.66f);
                Matrix.rotateM(tempMatrix,0,-15f,1,0,0);
                Matrix.rotateM(tempMatrix,0,-gameState[244]*95f,0,0,1);
            }else if(torchGrip){
                viewItemPose(tempMatrix,4);
            }else if(batonGrip){
                viewItemPose(tempMatrix,3);
            }else if(weapon!=0){
                // Local wrist anchors follow the same pose as the item.
                viewItemPose(tempMatrix,weapon);
                float wx,wy,wz,angle;
                if(weapon==1){
                    wx=side==1?.038f:-.039f;wy=side==1?-.092f:-.105f;wz=.025f;angle=-35f;
                }else if(weapon==2){
                    wx=side==1?.038f:-.038f;wy=side==1?-.095f:-.035f;
                    wz=side==1?.025f:-.245f;angle=side==1?-35f:12f;
                }else{
                    wx=side==1?.035f:-.23f;wy=side==1?-.07f:-.10f;
                    wz=side==1?.065f:.02f;angle=-30f;
                }
                Matrix.translateM(tempMatrix,0,wx,wy,wz);
                Matrix.rotateM(tempMatrix,0,angle,1,0,0);
            }else{
                float sway=(float)Math.sin(gameState[3]) * viewStride;
                float x,y,z;
                if(weapon==0){
                    x=side==0?-.20f:.20f;y=-.23f;z=-.47f;
                    y+=(side==0?1:-1)*sway*.025f;
                    z+=(side==0?1:-1)*sway*.045f;
                }else if(weapon==1||weapon==3){
                    x=weapon==3&&side==0?-.20f:side==0?.09f:.19f;y=side==0?-.25f:-.23f;z=side==0?-.45f:-.41f;
                }else{
                    x=side==0?.10f:.18f;y=side==0?-.20f:-.24f;z=side==0?-.76f:-.46f;
                }
                float reload=(float)Math.sin(Math.PI*Math.min(1,reloadRemaining/1.8f));
                y+=recoil*.018f-reload*.065f;z+=recoil*.045f;
                Matrix.translateM(tempMatrix,0,gameState[5],gameState[6],gameState[7]);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(yaw),0,1,0);
                Matrix.rotateM(tempMatrix,0,pitch,1,0,0);
                Matrix.translateM(tempMatrix,0,x+sway*.007f,y,z);
                if(weapon==0)Matrix.rotateM(tempMatrix,0,side==0?10f:-10f,0,0,1);
                Matrix.rotateM(tempMatrix,0,-recoil*8f+reload*24f,1,0,0);
            }
            tm.setTransform(tm.getInstance(entity),tempMatrix);
        }
    }
    private void placeGameCamera(float dt){
        if(teleportTime>=0){teleportCamera();return;}
        float cp=(float)Math.cos(freePitch);
        float tx=freeX+(float)Math.sin(freeYaw)*cp*10f;
        float ty=freeY+(float)Math.sin(freePitch)*10f;
        float tz=freeZ-(float)Math.cos(freeYaw)*cp*10f;
        if(freeCam){camera.lookAt(freeX,freeY,freeZ,tx,ty,tz,0,1,0);return;}
        if(freeReturn>0){
            freeReturn=Math.max(0,freeReturn-dt);
            float t=1f-freeReturn/.35f;t=t*t*(3f-2f*t);
            camera.lookAt(freeX+(gameState[5]-freeX)*t,freeY+(gameState[6]-freeY)*t,freeZ+(gameState[7]-freeZ)*t,
                tx+(gameState[8]-tx)*t,ty+(gameState[9]-ty)*t,tz+(gameState[10]-tz)*t,0,1,0);
        }else if(vehicleTransition>0&&transitionCar>=0){
            int b=vehiclePoseIndex(transitionCar);
            float a=gameState[b+2],cx=gameState[b],cz=gameState[b+1];
            float side=transitionSeat==0||transitionSeat==2?-1f:1f;
            float ex=cx+(float)Math.cos(a)*side*3.1f-(float)Math.sin(a)*3.2f;
            float ez=cz+(float)Math.sin(a)*side*3.1f+(float)Math.cos(a)*3.2f;
            float ey=vehicleGround(cx,cz,a)+1.85f;
            float p=1f-vehicleTransition/1.6f, out=smoothBoard(p/.28f), in=smoothBoard((p-.74f)/.26f);
            float x=boardingCamera[0]+(ex-boardingCamera[0])*out;
            float y=boardingCamera[1]+(ey-boardingCamera[1])*out;
            float z=boardingCamera[2]+(ez-boardingCamera[2])*out;
            float lx=boardingCamera[3]+(cx-boardingCamera[3])*out;
            float ly=boardingCamera[4]+(ey-.7f-boardingCamera[4])*out;
            float lz=boardingCamera[5]+(cz-boardingCamera[5])*out;
            camera.lookAt(x+(gameState[5]-x)*in,y+(gameState[6]-y)*in,z+(gameState[7]-z)*in,
                lx+(gameState[8]-lx)*in,ly+(gameState[9]-ly)*in,lz+(gameState[10]-lz)*in,0,1,0);
        }else camera.lookAt(gameState[5],gameState[6],gameState[7],gameState[8],gameState[9],gameState[10],0,1,0);
    }
    private void beginVehicleTransition(int car,int seat,boolean entering){
        transitionCar=car;transitionEntering=entering;transitionSeat=seat;vehicleTransition=1.6f;transitionApplied=false;
        boardingStartX=gameState[0];boardingStartZ=gameState[1];
        System.arraycopy(gameState,5,boardingCamera,0,6);
    }
    private final Choreographer.FrameCallback frameCallback=new Choreographer.FrameCallback(){
        @Override public void doFrame(long now){
            if(!running||!ready||destroyed)return;
            choreographer.postFrameCallback(this);
            if(overlayOpen){prevNanos=now;framePacer.reset();statsNanos=0;frameCount=0;benchmarkTiming.pause();return;}
            if(!framePacer.advance(now))return;
            float dt=prevNanos==0?1f/60f:Math.min(.05f,(now-prevNanos)*1e-9f);prevNanos=now;
            boolean switchNow=false;
            if(pendingBoardCar>=0){
                pendingBoardTime+=dt;
                if(nativeDriverExitReady(nativeGame,pendingBoardCar)){
                    int car=pendingBoardCar;pendingBoardCar=-1;
                    if((int)gameState[243]==car && (int)gameState[710]==0)beginVehicleTransition(car,0,true);
                    else {saveMessage="Подойдите к водительской двери";saveMessageTime=3;}
                }else if(pendingBoardTime>8f){
                    pendingBoardCar=-1;saveMessage="Водитель не может освободить дверь";saveMessageTime=3;
                }
            }else if(hud.toggleCar && vehicleTransition<=0){
                int nearest=(int)gameState[243];
                if(nearest>=0 && (!hud.carMode || gameState[16]<4.3f)){
                    boolean entering=!hud.carMode;int seat=(int)gameState[entering?710:381];
                    int prep=entering&&seat==0?nativePrepareDriverExit(nativeGame,nearest):0;
                    if(prep>0){pendingBoardCar=nearest;pendingBoardTime=0;hud.reset();}
                    else if(prep==0)beginVehicleTransition(nearest,seat,entering);
                    else {saveMessage="Не удалось освободить место водителя";saveMessageTime=3;}
                }
            }
            if(vehicleTransition>0){
                vehicleTransition=Math.max(0,vehicleTransition-dt);
                // Enter the driving state once the body is inside. On exit,
                // release the seat at the start of the outward animation.
                float switchAt=transitionEntering?.16f:1.44f;
                if(vehicleTransition<=switchAt&&!transitionApplied){switchNow=true;transitionApplied=true;}
            }
            if(arrestPending){arrestAnim+=dt;if(arrestAnim>=1.8f){arrestPending=false;actionFlags=128;}}
            if(hud.jumpPulse&&!hud.carMode&&!hud.crouching)jumpMotionTime=0;
            if(jumpMotionTime>=0){jumpMotionTime+=dt;if(jumpMotionTime>1.08f)jumpMotionTime=-1;}
            int flags=actionFlags|(hud.rearId!=-1?65536:0)|(hud.crouching?1:0)|(hud.jumpPulse?2:0)|(hud.handbrake?4:0)|(hud.refueling?8:0)|(interactPulse?16:0)|(purchasePulse?32:0);
            if(appliedTraffic!=trafficDensity || appliedPedestrians!=pedestrianDensity){
                nativePopulation(nativeGame,trafficDensity,pedestrianDensity);
                appliedTraffic=trafficDensity;appliedPedestrians=pedestrianDensity;
            }
            nativePedestrians(nativeGame,npcX,npcZ);
            updateTeleport(dt);
            updateFreeCamera(dt);
            boolean confiscateOnArrest=(flags&128)!=0 && gameState[266]>.5f;
            nativeStep(nativeGame,dt,vehicleTransition>0||freeCam||pendingBoardCar>=0?0:hud.moveX,vehicleTransition>0||freeCam||pendingBoardCar>=0?0:hud.moveY,freeCam?0:hud.lookX,freeCam?0:hud.lookY,!freeCam&&hud.sprinting,hud.third,switchNow,flags|(uniformWorn()?16777216:0)|(staffDoorOpen?33554432:0)|(lockerOpen?67108864:0)|(nightVisible?134217728:0)|(hud.hornId>=0?268435456:0),gameState);
            updateSocialUi();
            updateTaxiUi();
            if(confiscateOnArrest && gameState[48]==5)confiscateUniform();
            boolean custodyNow=gameState[48]==5;
            int custodyKey=(custodyNow?1:0)+((int)gameState[89]<<1)+((int)gameState[135]<<2)+((int)gameState[136]<<3);
            if(custodyKey!=lastCustodyKey){if(custodyNow||lastCustodyKey>0)persistGame();lastCustodyKey=custodyKey;}
            if((flags&917504)!=0)persistGame();
            actionFlags=0;interactPulse=purchasePulse=false;
            if(gameState[23]==3 && !custodyDialog && !arrestPending && (flags&128)==0)showCustody();
            hud.jumpPulse=false;
            if(gameState[86]>.5f){ownedWeapons[1]=ownedWeapons[2]=false;weapon=0;magazine=0;reserveAmmo=0;fireHeld=false;weaponWheel=false;reloadRemaining=0;}
            updateDistrictStreaming(dt);
            boolean inside=gameState[48]>0;
            if(inside!=lastInterior){hud.third=!inside;lastInterior=inside;}
            if(gameState[23]>.5f){policeNoticeAge=wasPoliceNotice?policeNoticeAge+dt:0;wasPoliceNotice=true;}
            else{wasPoliceNotice=false;policeNoticeAge=0;}
            if(saveMessageTime>0)saveMessageTime-=dt;
            hud.toggleCar=false;
            boolean driving=gameState[15]>.5f;
            if(hud.carMode!=driving){hud.reset();hud.carMode=driving;if(driving)flashlight=false;}
            hud.nearCar=gameState[17]>.5f;idleTime=gameState[27];
            updateStarterSound(resumed&&driving&&gameState[140]>0,gameState[225]>.5f);
            headlight=driving?((equipment((int)gameState[28])>>1)&3):0;
            if(engineAudio!=null)engineAudio.setVolume(masterVolume());
            if(engineAudio!=null)engineAudio.update(resumed&&driving&&gameState[139]>.5f,gameState[16],freeCam?0:hud.moveY,Math.min(5,Math.max(0,(int)gameState[28])));
            if(parkedEngineAudio!=null){
                int parked=nearestRunningVehicle(driving);float gain=0;
                if(parked>=0){
                    int k=vehiclePoseIndex(parked);
                    float d=(float)Math.hypot(gameState[k]-gameState[0],gameState[k+1]-gameState[1]);
                    gain=Math.max(0,1-d/35f);gain=gain*gain*.75f;
                }
                parkedEngineAudio.setVolume(masterVolume()*gain);
                parkedEngineAudio.update(resumed&&parked>=0&&gain>0,0,0,Math.max(0,Math.min(5,parked)));
            }
                hud.lookX=0;hud.lookY=0;
            updateActor(dt);updateCity(engine.getTransformManager(),dt);updateVehicleEffects(dt);updateLensStates(dt);
            updatePedestrians(dt);updateWorldDebug();updateWeapon(dt);
            updateLights(dt);if(pendingAutoWeather){pendingAutoWeather=false;weatherChoice=0;}placeFootprints(dt);
            if(driving&&gameState[16]>1){
                int car=Math.max(0,Math.min(5,Math.max(0,(int)gameState[28])));
                float old=carDirtDistance[car];carDirtDistance[car]+=gameState[16]/3.6f*dt;
                if(old<=180&&carDirtDistance[car]>180&&dustEntities[car]!=0)scene.addEntity(dustEntities[car]);
            }
            float signalTime=idleTime%24f;
            int phase=signalTime<10?2:signalTime<12?1:0;
            int crossPhase=signalTime<12?0:signalTime<22?2:1;
            if(phase!=signalPhase||crossPhase!=crossSignalPhase){
                signalPhase=phase;crossSignalPhase=crossPhase;
                for(int i=0;i<4;i++)for(int j=0;j<3;j++){
                    int e=signalEntities[i][j];if(e!=0){if(j==(i<2?phase:crossPhase))scene.addEntity(e);else scene.removeEntity(e);}
                }
            }
            updateFirstPerson(dt);
            placeGameCamera(dt);
            if(swapChain!=null && uiHelper.isReadyToRender()){
                if(renderer.beginFrame(swapChain,now)){renderer.render(view);renderer.endFrame();frameCount++;if(benchmarkActive)benchmarkTiming.frame(now);if(frameCount==1&&getPreferences(0).contains("startup_stage"))getPreferences(0).edit().remove("startup_stage").apply();}
            }
            if(statsNanos==0)statsNanos=now;
            if(now-statsNanos>1000000000L){fps=(int)(frameCount*1e9/(now-statsNanos));frameCount=0;statsNanos=now;
                if(benchmarkActive&&benchmarkTiming.elapsedNanos()>=30000000000L){
                    benchmarkActive=false;double[] ms=benchmarkTiming.milliseconds();
                    long nativeDelta=(android.os.Debug.getNativeHeapAllocatedSize()-benchmarkNativeStart)/1048576;
                    String result=String.format(Locale.US,"Средний FPS: %.1f\nВремя кадра, медиана: %.1f мс\n95%% кадров: до %.1f мс\n99%% кадров: до %.1f мс\nМаксимум: %.1f мс\nИзменение native heap: %+d МБ",benchmarkTiming.fps(),ms[0],ms[1],ms[2],ms[3],nativeDelta);
                    new AlertDialog.Builder(MainActivity.this).setTitle("Результат теста FPS").setMessage(result).setPositiveButton("Закрыть",null).show();
                }
                if(extendedMonitor){Runtime rt=Runtime.getRuntime();performanceExtra=" • Java "+((rt.totalMemory()-rt.freeMemory())/1048576)+" MB • "+(fps>0?1000/fps:0)+" ms";}}
            if(now-lastHudRefresh>=33333333L){lastHudRefresh=now;hud.invalidate();}
        }
    };
    @Override public void onResume(){super.onResume();resumed=true;resumeMusic();if(ambience!=null&&ambienceReady)ambience.start();immersive();running=true;framePacer.reset();prevNanos=0;statsNanos=0;frameCount=0;if(ready)choreographer.postFrameCallback(frameCallback);}
    @Override public void onPause(){benchmarkTiming.pause();pauseMusic();if(npcVoice!=null)npcVoice.stop();updateStarterSound(false);if(nativeGame!=0&&gameState[48]==5)persistGame();resumed=false;if(parkedEngineAudio!=null)parkedEngineAudio.update(false,0,0);if(engineAudio!=null)engineAudio.update(false,0,0);if(ambience!=null&&ambienceReady&&ambience.isPlaying())ambience.pause();running=false;if(choreographer!=null)choreographer.removeFrameCallback(frameCallback);if(hud!=null)hud.reset();super.onPause();}
    @Override public void onWindowFocusChanged(boolean has){super.onWindowFocusChanged(has);if(has)immersive();}
    private void immersive(){getWindow().getDecorView().setSystemUiVisibility(5894|android.view.View.SYSTEM_UI_FLAG_LAYOUT_STABLE|android.view.View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN|android.view.View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);}
    @Override public void onDestroy(){
        destroyed=true;startupHandler.removeCallbacksAndMessages(null);startupIO.shutdownNow();
        if(loadingResources&&resourceLoader!=null){resourceLoader.asyncCancelLoad();loadingResources=false;}
        if(music!=null){music.release();music=null;}
        stopHorn();if(hornTrack!=null){hornTrack.release();hornTrack=null;}
        if(shotPool!=null){shotPool.release();shotPool=null;}
        updateStarterSound(false);
        if(starterPool!=null){starterPool.release();starterPool=null;}
        for(int[] lights:yardLights)for(int e:lights)if(e!=0){engine.destroyEntity(e);EntityManager.get().destroy(e);}
        if(npcVoice!=null){npcVoice.stop();npcVoice.shutdown();npcVoice=null;}destroyed=true;running=false;if(parkedEngineAudio!=null){parkedEngineAudio.close();parkedEngineAudio=null;}if(engineAudio!=null){engineAudio.close();engineAudio=null;}if(ambience!=null){ambience.release();ambience=null;}if(choreographer!=null)choreographer.removeFrameCallback(frameCallback);
        if(nativeGame!=0){nativeDestroy(nativeGame);nativeGame=0;}
        if(engine!=null){
            try{
                if(uiHelper!=null)uiHelper.detach();
                for(FilamentAsset part:districtAssets)if(part!=null){scene.removeEntities(part.getEntities());assetLoader.destroyAsset(part);}
                if(districtLoading!=null)assetLoader.destroyAsset(districtLoading);
                for(FilamentAsset extra:extraAssets){scene.removeEntities(extra.getEntities());assetLoader.destroyAsset(extra);}
                if(asset!=null){scene.removeEntities(asset.getEntities());assetLoader.destroyAsset(asset);}
                if(resourceLoader!=null)resourceLoader.destroy();
                if(assetLoader!=null)assetLoader.destroy();
                if(materialProvider!=null){materialProvider.destroyMaterials();materialProvider.destroy();}
                if(scene!=null){scene.setSkybox(null);scene.setIndirectLight(null);}
                if(sky!=null)engine.destroySkybox(sky);
                if(nightSky!=null)engine.destroySkybox(nightSky);
                if(ibl!=null)engine.destroyIndirectLight(ibl);
                if(iblCubemap!=null)engine.destroyTexture(iblCubemap);
                if(skyCubemap!=null)engine.destroyTexture(skyCubemap);
                if(view!=null)engine.destroyView(view);
                if(colorGrading!=null)engine.destroyColorGrading(colorGrading);
                if(renderer!=null)engine.destroyRenderer(renderer);
                if(scene!=null)engine.destroyScene(scene);
                if(cameraEntity!=0){engine.destroyCameraComponent(cameraEntity);EntityManager.get().destroy(cameraEntity);}
                for(int e:outdoorLights)if(e!=0){engine.destroyEntity(e);EntityManager.get().destroy(e);}
                for(int e:interiorLights){engine.destroyEntity(e);EntityManager.get().destroy(e);}
                for(int e:new int[]{flashlightEntity,headlightEntity,headlightRightEntity,policeHeadlight,beaconRed,beaconBlue,cityBeaconLights[0],cityBeaconLights[1]})if(e!=0){engine.destroyEntity(e);EntityManager.get().destroy(e);}
                if(sunEntity!=0){engine.destroyEntity(sunEntity);EntityManager.get().destroy(sunEntity);}
                engine.destroy();
            }catch(Exception e){android.util.Log.w("District","Cleanup",e);}
        }
        super.onDestroy();
    }
    private int inventoryCount(String key){return getPreferences(0).getInt("inventory_"+key,0);}
    private void inventoryChange(String key,int delta){
        int next=Math.max(0,inventoryCount(key)+delta);
        if(key.equals("traffic_baton")){ownedWeapons[3]=next>0;if(next==0&&weapon==3){weapon=0;magazine=0;}}
        getPreferences(0).edit().putInt("inventory_"+key,next).commit();
        if(delta>0){saveMessage="Новый предмет в инвентаре";saveMessageTime=4;}
    }
    private boolean nearLocker(){return gameState[48]==5&&Math.hypot(gameState[0]-185,gameState[1]-2.1)<1.8;}
    private boolean hasDpsIdPickup(){return getPreferences(0).getBoolean("dps_id_collected",false)||inventoryCount("dps_id")>0;}
    private boolean nearDpsId(){return gameState[48]==5&&!hasDpsIdPickup()&&Math.hypot(gameState[0]-183.17,gameState[1]-3.6)<1.5;}
    private boolean batonCollected(){return getPreferences(0).getBoolean("baton_collected",false)||inventoryCount("traffic_baton")>0;}
    private boolean nearBaton(){return gameState[48]==5&&!batonCollected()&&Math.hypot(gameState[0]-183.55,gameState[1]-3.55)<1.25;}
    private boolean nearUniform(){return gameState[48]==5&&!uniformWorn()&&inventoryCount("inspector_uniform")==0&&gameState[0]>=180.35f&&gameState[0]<185f&&gameState[1]>-.4f&&gameState[1]<4.6f&&Math.hypot(gameState[0]-182.5,gameState[1]-3.6)<2.6;}
    private boolean chiefKeyInTrunk(){
        for(int i=0;i<28;i++)if(getPreferences(0).getInt(trunkKey(i,"chief_key"),0)>0)return true;
        return false;
    }
    private boolean hasChiefKey(){return inventoryCount("chief_key")>0||chiefKeyInTrunk();}
    private boolean nearChiefKeys(){return gameState[48]==5&&!hasChiefKey()&&Math.hypot(gameState[0]-185.65,gameState[1]-2.55)<1.5;}
    private boolean changingClothes;
    private int clothesChangeSerial;
    private void confiscateUniform(){
        clothesChangeSerial++;changingClothes=false;
        android.content.SharedPreferences.Editor e=getPreferences(0).edit()
            .putBoolean("uniform_worn",false).putInt("inventory_inspector_uniform",0)
            .putInt("inventory_civilian_clothes",0);
        for(int i=0;i<28;i++)e.remove(trunkKey(i,"inspector_uniform"));
        e.commit();
    }
    private boolean uniformWorn(){return getPreferences(0).getBoolean("uniform_worn",false);}
    private void changeClothes(){
        if(changingClothes||(!uniformWorn()&&inventoryCount("inspector_uniform")==0))return;
        final int serial=++clothesChangeSerial;
        changingClothes=true;hud.reset();saveMessage="Переодевание • 3 секунды";saveMessageTime=3;
        actionFlags|=8388608;
        new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(()->{
            if(destroyed||serial!=clothesChangeSerial)return;
            boolean equip=!uniformWorn();
            getPreferences(0).edit().putBoolean("uniform_worn",equip).putInt("inventory_civilian_clothes",equip?1:0).putInt("inventory_inspector_uniform",equip?0:1).commit();
            changingClothes=false;actionFlags|=8388608;
            saveMessage=uniformWorn()?"Форма надета":"Обычная одежда надета";saveMessageTime=3;
        },3000);
    }
    private final int[] trunkLids=new int[28],smokeGrey=new int[28],smokeDark=new int[28],cargoMesh=new int[28];
    private final int[][] extraCargo=new int[28][3];
    private final boolean[][] extraCargoVisible=new boolean[28][3];
    private final int[] trunkBoots=new int[28];
    private final float[][] trunkBootRest=new float[28][16];
    private final float[] trunkOpen=new float[28],trunkApplied=new float[28];
    private String trunkModel(int i){
        if(i<6)return "CarFallback"+i;
        if(i==6)return "PoliceCar";
        if(i<9)return "YardPolice"+(i-7);
        if(i<15)return "SpawnCar"+(i-9);
        if(i<18)return "TrafficCar"+(i-15);
        if(i<24)return "";
        if(i<27)return "CityCar"+(i-24);
        return "CityPatrol";
    }
    private final boolean[] trunkTarget=new boolean[28];
    private float smokeClock;
    private void initVehicleEffects(){
        for(int i=0;i<28;i++){
            if(!VehicleSlots.hasEffects(i))continue;
            trunkBoots[i]=findSceneEntity(trunkModel(i)+"_boot");
            if(trunkBoots[i]!=0){
                TransformManager tm=engine.getTransformManager();
                tm.getTransform(tm.getInstance(trunkBoots[i]),trunkBootRest[i]);
            }
            trunkLids[i]=findSceneEntity("TrunkLid"+i);
            smokeGrey[i]=findSceneEntity("SmokeGrey"+i);
            smokeDark[i]=findSceneEntity("SmokeDark"+i);
            cargoMesh[i]=findSceneEntity("Cargo"+i);
            String[] names={"CargoFood","CargoKeys","CargoUniform"};
            for(int k=0;k<3;k++){extraCargo[i][k]=findSceneEntity(names[k]+i);if(extraCargo[i][k]!=0)scene.removeEntity(extraCargo[i][k]);}
            for(int e:new int[]{trunkLids[i],smokeGrey[i],smokeDark[i],cargoMesh[i]})
                if(e!=0)scene.removeEntity(e);
        }
    }
    private final boolean[][] effectVisible=new boolean[28][4];
    private void vehicleEffect(int car,int slot,int entity,boolean visible){
        if(entity==0||effectVisible[car][slot]==visible)return;
        if(visible)scene.addEntity(entity);else scene.removeEntity(entity);
        effectVisible[car][slot]=visible;
    }
    private float vehicleNose(int i){if(i>=15&&i<18)return vehicleDamage(i,1);if(i==14)return vehicleDamage(i,1);if(i==27)return gameState[367];if(i>=24)return vehicleDamage(i,1);if(i>=9)return 0;return i<6?gameState[73+i]:gameState[156+(i-6)*3];}
    private void updateVehicleEffects(float dt){
        if(asset==null||scene==null)return;
        smokeClock+=dt;
        TransformManager tm=engine.getTransformManager();
        for(int i=0;i<28;i++){
            if(!vehicleExists(i))continue;
            int b=vehiclePoseIndex(i);
            float x=gameState[b],z=gameState[b+1],a=gameState[b+2];
            if(gameState[15]>.5f&&(int)gameState[28]==i){x=gameState[12];z=gameState[13];a=gameState[14];}
            float target=trunkTarget[i]?1:0;
            trunkOpen[i]+=Math.max(-dt*1.6f,Math.min(dt*1.6f,target-trunkOpen[i]));
            float t=trunkOpen[i];t=t*t*(3-2*t);
            float nose=vehicleNose(i);
            boolean lid=t>.01f, grey=nose>=.42f&&nose<.75f,dark=nose>=.75f;
            boolean cargo=t>.3f&&getPreferences(0).getInt(trunkKey(i,"repair_kit"),0)>0;
            // Rotate the actual boot about its hinge. The generated lid is
            // only a fallback for models without a separate boot mesh.
            if(trunkBoots[i]!=0 && trunkApplied[i]!=t){
                System.arraycopy(trunkBootRest[i],0,tempMatrix,0,16);
                Matrix.rotateM(tempMatrix,0,65*t,1,0,0);
                tm.setTransform(tm.getInstance(trunkBoots[i]),tempMatrix);
                trunkApplied[i]=t;
            }
            vehicleEffect(i,0,trunkLids[i],lid&&trunkBoots[i]==0);vehicleEffect(i,1,smokeGrey[i],grey);
            vehicleEffect(i,2,smokeDark[i],dark);vehicleEffect(i,3,cargoMesh[i],cargo);
            float ground=vehicleGround(x,z,a);
            String[] keys={"food","chief_key","inspector_uniform"};
            for(int k=0;k<3;k++){
                int entity=extraCargo[i][k];
                boolean visible=t>.3f&&getPreferences(0).getInt(trunkKey(i,keys[k]),0)>0;
                if(entity!=0&&visible!=extraCargoVisible[i][k]){
                    if(visible)scene.addEntity(entity);else scene.removeEntity(entity);
                    extraCargoVisible[i][k]=visible;
                }
                if(visible&&entity!=0){
                    Matrix.setIdentityM(tempMatrix,0);Matrix.translateM(tempMatrix,0,x,ground,z);
                    Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                    Matrix.translateM(tempMatrix,0,-.55f+k*.52f,.80f,1.66f);
                    tm.setTransform(tm.getInstance(entity),tempMatrix);
                }
            }
            if(lid&&trunkLids[i]!=0){
                Matrix.setIdentityM(tempMatrix,0);Matrix.translateM(tempMatrix,0,x,ground,z);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                Matrix.translateM(tempMatrix,0,0,.98f,1.14f);
                Matrix.rotateM(tempMatrix,0,-65*t,1,0,0);
                tm.setTransform(tm.getInstance(trunkLids[i]),tempMatrix);
            }
            int smoke=grey?smokeGrey[i]:smokeDark[i];
            if((grey||dark)&&smoke!=0){
                float phase=(smokeClock*.65f+i*.17f)%1f;
                Matrix.setIdentityM(tempMatrix,0);
                Matrix.translateM(tempMatrix,0,x+(float)Math.sin(a)*1.65f+.35f*phase,ground+1.05f+phase*1.9f,z-(float)Math.cos(a)*1.65f);
                float r=.45f+phase*2.2f;Matrix.scaleM(tempMatrix,0,r,r,r);
                tm.setTransform(tm.getInstance(smoke),tempMatrix);
            }
            if(cargo&&cargoMesh[i]!=0){
                Matrix.setIdentityM(tempMatrix,0);Matrix.translateM(tempMatrix,0,x,ground,z);
                Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(a),0,1,0);
                Matrix.translateM(tempMatrix,0,0,.80f,1.66f);
                tm.setTransform(tm.getInstance(cargoMesh[i]),tempMatrix);
            }
        }
    }
    private final String[] cargoKeys={"food","repair_kit","chief_key","inspector_uniform"};
    private final String[] cargoNames={"Продукты","Ремкомплект","Ключи","Форма ДПС"};
    private String trunkKey(int car,String key){return "trunk_"+car+"_"+key;}
    private int trunkCount(int car){int n=0;for(String key:cargoKeys)n+=getPreferences(0).getInt(trunkKey(car,key),0);return n;}
    private void moveCargo(int car,int k,boolean put){
        String key=cargoKeys[k],tk=trunkKey(car,key);
        int stored=getPreferences(0).getInt(tk,0);
        if(put&&inventoryCount(key)>0 && !(key.equals("chief_key")&&chiefKeyInTrunk())){
            inventoryChange(key,-1);getPreferences(0).edit().putInt(tk,stored+1).apply();
        }else if(!put&&stored>0){
            inventoryChange(key,1);getPreferences(0).edit().putInt(tk,stored-1).apply();
        }
    }
    private void showTrunk(int car){
        if(car==27&&!nativeCheat(nativeGame,9,27))return;
        trunkTarget[car]=true;
        android.app.Dialog dialog=new android.app.Dialog(this);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        LinearLayout panel=new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(18,14,18,14);
        android.graphics.drawable.GradientDrawable bg=new android.graphics.drawable.GradientDrawable();
        bg.setColor(0x88202b32);bg.setCornerRadius(18);panel.setBackground(bg);
        TextView title=new TextView(this);title.setText("Багажник");title.setTextColor(Color.WHITE);
        title.setTextSize(21);panel.addView(title);
        TextView[] counts=new TextView[cargoKeys.length];
        Button[] put=new Button[cargoKeys.length],take=new Button[cargoKeys.length];
        Runnable refresh=()->{
            for(int i=0;i<cargoKeys.length;i++){
                int own=inventoryCount(cargoKeys[i]),stored=getPreferences(0).getInt(trunkKey(car,cargoKeys[i]),0);
                counts[i].setText(cargoNames[i]+"\n"+stored+" в багажнике");
                put[i].setEnabled(own>0);take[i].setEnabled(stored>0);
            }
        };
        for(int i=0;i<cargoKeys.length;i++){
            final int item=i;
            LinearLayout row=new LinearLayout(this);row.setGravity(Gravity.CENTER_VERTICAL);
            counts[i]=new TextView(this);counts[i].setTextColor(Color.WHITE);counts[i].setTextSize(14);
            row.addView(counts[i],new LinearLayout.LayoutParams(0,ViewGroup.LayoutParams.WRAP_CONTENT,1));
            put[i]=new Button(this);put[i].setText("Положить");put[i].setTextSize(11);
            take[i]=new Button(this);take[i].setText("Забрать");take[i].setTextSize(11);
            row.addView(put[i]);row.addView(take[i]);panel.addView(row);
            put[i].setOnClickListener(v->{moveCargo(car,item,true);refreshTrunk(counts,put,take,car);});
            take[i].setOnClickListener(v->{moveCargo(car,item,false);refreshTrunk(counts,put,take,car);});
        }
        Button close=new Button(this);close.setText("Закрыть багажник");panel.addView(close);
        close.setOnClickListener(v->dialog.dismiss());
        dialog.setContentView(panel);refresh.run();
        dialog.setOnDismissListener(d->{trunkTarget[car]=false;if(car==27)nativeCheat(nativeGame,10,27);});
        Window window=dialog.getWindow();
        if(window!=null){
            window.setBackgroundDrawableResource(android.R.color.transparent);
            window.clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
            window.setGravity(Gravity.END|Gravity.CENTER_VERTICAL);
            int width=Math.min(getResources().getDisplayMetrics().widthPixels*3/4,
                Math.round(440*getResources().getDisplayMetrics().density));
            window.setLayout(width,ViewGroup.LayoutParams.WRAP_CONTENT);
        }
        dialog.show();
    }
    private void refreshTrunk(TextView[] counts,Button[] put,Button[] take,int car){
        for(int i=0;i<cargoKeys.length;i++){
            int stored=getPreferences(0).getInt(trunkKey(car,cargoKeys[i]),0);
            counts[i].setText(cargoNames[i]+"\n"+stored+" в багажнике");
            put[i].setEnabled(inventoryCount(cargoKeys[i])>0&&!(cargoKeys[i].equals("chief_key")&&chiefKeyInTrunk()));take[i].setEnabled(stored>0);
        }
    }
    private void buyRepairKit(){
        if(nativeGame!=0&&nativeVehicleService(nativeGame,0)){
            inventoryChange("repair_kit",1);saveMessage="Ремкомплект куплен";saveMessageTime=4;
        }else{saveMessage="Покупка недоступна или мало денег";saveMessageTime=4;}
    }
    private void useRepairKit(){
        if(inventoryCount("repair_kit")<=0){saveMessage="Нет ремкомплекта";saveMessageTime=4;return;}
        if(nativeGame!=0&&nativeVehicleService(nativeGame,1)){
            inventoryChange("repair_kit",-1);saveMessage="Автомобиль отремонтирован";saveMessageTime=4;
        }else{saveMessage="Ремонт не требуется";saveMessageTime=4;}
    }
    private void showInventory(){
        hud.reset();fireHeld=false;
        int food=inventoryCount("food");
        new AlertDialog.Builder(this).setTitle("Инвентарь")
            .setItems(new String[]{"Продукты × "+food,"Документы",inventoryCount("chief_key")>0?"Связка ключей начальника • магнитный пропуск":"Нет ключей",(uniformWorn()||inventoryCount("inspector_uniform")>0)?(uniformWorn()?"Обычная одежда • переодеться":"Форма инспектора ДПС • надеть"):"Нет формы","Ремкомплект × "+inventoryCount("repair_kit"),inventoryCount("dps_id")>0?"Удостоверение ДПС":"Нет удостоверения ДПС",inventoryCount("traffic_baton")>0?"Жезл ДПС":"Нет жезла","Фонарик","Закрыть"},(d,n)->{
                if(n==0&&food>0)new AlertDialog.Builder(this).setTitle("Продукты × "+food)
                    .setItems(new String[]{"Выбросить один предмет","Назад"},(dd,k)->{if(k==0)inventoryChange("food",-1);showInventory();}).show();
                else if(n==6&&inventoryCount("traffic_baton")>0)new AlertDialog.Builder(this).setTitle("Жезл ДПС").setMessage("Выберите жезл в меню оружия, чтобы взять его в руки.").setPositiveButton("Назад",(dd,k)->showInventory()).show();
                else if(n==5&&inventoryCount("dps_id")>0)new AlertDialog.Builder(this).setTitle("Удостоверение ДПС").setMessage("Служебное удостоверение инспектора. Предъявляется при проверке.").setPositiveButton("Назад",(dd,k)->showInventory()).show();
                else if(n==4)new AlertDialog.Builder(this).setTitle("Ремкомплект")
                    .setMessage("Для ремонта подойдите к повреждённому автомобилю.")
                    .setPositiveButton("Использовать",(dd,k)->useRepairKit())
                    .setNegativeButton("Назад",(dd,k)->showInventory()).show();
                else if(n==3&&(uniformWorn()||inventoryCount("inspector_uniform")>0))changeClothes();
                else if(n==7)new AlertDialog.Builder(this).setTitle("Фонарик").setPositiveButton("Взять в руку",(dd,k)->{magazines[weapon]=magazine;weapon=4;magazine=0;reloadRemaining=0;fireHeld=false;}).setNegativeButton("Назад",(dd,k)->showInventory()).show();
                else if(n==1)new AlertDialog.Builder(this).setTitle("Документы").setMessage("Паспорт и водительское удостоверение").setPositiveButton("Назад",(dd,k)->showInventory()).show();
            }).show();
    }
    private void saveGame(){
        if(gameState[48]!=2)return;
        persistGame();
    }
    private void persistGame(){
        if(nativeGame==0)return;
        try{
            org.json.JSONArray values=new org.json.JSONArray();
            for(float v:nativeSnapshot(nativeGame))values.put((double)v);
            org.json.JSONObject data=new org.json.JSONObject();
            data.put("native",values);data.put("time",idleTime);data.put("weather",weather);
            data.put("weatherRemaining",Math.max(0,nextWeatherTime-idleTime));
            data.put("weapon",weapon);
            magazines[weapon]=magazine;
            data.put("ownsPistol",ownedWeapons[1]);data.put("ownsRifle",ownedWeapons[2]);data.put("pistolAmmo",magazines[1]);data.put("rifleAmmo",magazines[2]);data.put("reserve",reserveAmmo);
            boolean ok=getPreferences(0).edit().putString("apartment_save_v1",data.toString()).commit();
            saveMessage=ok?"Игра сохранена":"Не удалось сохранить игру";saveMessageTime=4;
        }catch(Exception e){saveMessage="Ошибка сохранения";saveMessageTime=4;}
    }
    private void restoreGame(){
        String text=getPreferences(0).getString("apartment_save_v1","");
        if(text.isEmpty())return;
        try{
            org.json.JSONObject data=new org.json.JSONObject(text);
            org.json.JSONArray values=data.getJSONArray("native");float[] v=new float[values.length()];
            for(int i=0;i<v.length;i++)v[i]=(float)values.getDouble(i);
            if(nativeRestore(nativeGame,v)){
                idleTime=Math.max(0,(float)data.getDouble("time"));
                nextWeatherTime=idleTime+(float)data.optDouble("weatherRemaining",150);
                // Force the saved weather through the regular scene update.
                int saved=Math.max(0,Math.min(3,data.optInt("weather",0)));
                weather=saved==0?1:0;weatherChoice=saved+1;
                pendingAutoWeather=true;

                ownedWeapons[1]=data.optBoolean("ownsPistol",true);ownedWeapons[2]=data.optBoolean("ownsRifle",true);
                weapon=Math.max(0,Math.min(4,data.optInt("weapon",0)));
                ownedWeapons[3]=inventoryCount("traffic_baton")>0;
                if(!ownedWeapons[weapon])weapon=0;
                magazines[1]=Math.max(0,Math.min(12,data.optInt("pistolAmmo",12)));
                magazines[2]=Math.max(0,Math.min(30,data.optInt("rifleAmmo",30)));
                magazine=magazines[weapon];reserveAmmo=Math.max(0,Math.min(200,data.optInt("reserve",96)));
            }
        }catch(Exception e){android.util.Log.w("District","Invalid apartment save",e);}
    }
    private String policeNotice(){if(gameState[242]>0)return "ДПС • ПРОВЕРКА У ОКНА";if(arrestPending)return "ПОЛИЦИЯ • НЕ СОПРОТИВЛЯЙТЕСЬ";if(gameState[23]==3)return "ПОЛИЦИЯ • ПРЕДЪЯВИТЕ ДОКУМЕНТЫ";if(gameState[19]>0)return "ПОЛИЦИЯ • НЕМЕДЛЕННО ОСТАНОВИТЕСЬ!";return hud.carMode?"ДПС • ОСТАНОВИТЕСЬ У ОБОЧИНЫ":"ПОЛИЦИЯ • ОСТАНОВИТЕСЬ";}
    private int lastCustodyKey=0;
    private boolean pendingAutoWeather=false;
    private String interactionLabel(){
        if(gameState[130]>0)return trunkTarget[(int)gameState[130]-1]?"БАГАЖНИК":"ОТКРЫТЬ БАГАЖНИК";
        if(gameState[131]>0)return "РЕМКОМПЛЕКТ";
        if(nearChiefKeys())return "ПОДНЯТЬ КЛЮЧИ";
        if(nearBaton())return "ВЗЯТЬ ЖЕЗЛ";
        if(nearDpsId())return "ВЗЯТЬ УДОСТОВЕРЕНИЕ";
        if(nearUniform())return "ВЗЯТЬ ФОРМУ";
        if(nearLocker())return lockerOpen?"ЗАКРЫТЬ ДВЕРЬ":"МАГНИТНЫЙ ЗАМОК";
        switch((int)gameState[49]){
            case 1:return "В МАГАЗИН";case 2:return "В ПОДЪЕЗД";case 3:return "В КВАРТИРУ";
            case 4:return "ВЫЙТИ";case 5:return "СОХРАНИТЬ";case 6:return "ПОКУПКИ";case 7:return "В МАГАЗИН";
            case 8:return "АВТОСЕРВИС";case 9:return "ЗАДЕРЖАНИЕ";case 10:return "В УЧАСТОК";
            case 26:return "МЕХАНИК";case 27:return "ПОСТУЧАТЬ";case 23:return "ОПЛАТА ТОПЛИВА";case 24:return "В МАГАЗИН АЗС";
            case 12:return "СЛУЖЕБНАЯ ДВЕРЬ";case 11:return gameState[89]>.5f?(gameState[135]>.5f?"ДЕЖУРНЫЙ":gameState[47]<gameState[265]&&gameState[265]<=1000?"ОТРАБОТАТЬ":"ШТРАФ • "+Math.round(gameState[265])+" ₽"):"ДЕЖУРНЫЙ";
            default:return gameState[49]>=13&&gameState[49]<=22?"ПОДОБРАТЬ МУСОР":"";
        }
    }
    private void interact(){
        hud.reset();
        if(gameState[130]>0){showTrunk((int)gameState[130]-1);return;}
        if(gameState[131]>0){new AlertDialog.Builder(this).setTitle("Ремонт у капота").setMessage("Ремкомплектов: "+inventoryCount("repair_kit"))
            .setPositiveButton("Использовать",(d,w)->useRepairKit()).setNegativeButton("Отмена",null).show();return;}
        if(nearBaton()){
            inventoryChange("traffic_baton",1);
            getPreferences(0).edit().putBoolean("baton_collected",true).commit();
            saveMessage="Жезл получен";saveMessageTime=4;return;
        }
        if(nearDpsId()){
            inventoryChange("dps_id",1);
            getPreferences(0).edit().putBoolean("dps_id_collected",true).commit();
            saveMessage="Удостоверение ДПС получено";saveMessageTime=4;return;
        }
        if(nearUniform()){inventoryChange("inspector_uniform",1);saveMessage="Форма инспектора получена";saveMessageTime=4;return;}
        if(!nearChiefKeys()&&nearLocker()){if(inventoryCount("chief_key")>0){lockerOpen=!lockerOpen;actionFlags|=4194304;}else{saveMessage="Нужен магнитный пропуск";saveMessageTime=4;}return;}
        if(nearChiefKeys()){inventoryChange("chief_key",1);saveMessage="Получена связка ключей начальника";saveMessageTime=4;return;}
        int action=(int)gameState[49];
        if(action==27){saveMessage="Механик открывает ворота";saveMessageTime=4;interactPulse=true;return;}
        if(action==26){new AlertDialog.Builder(this).setTitle("Механик").setItems(new String[]{"Ремкомплект • 700 ₽"},(d,w)->buyRepairKit()).show();return;}
        if(action==23){new AlertDialog.Builder(this).setTitle("ЛУКОЙЛ • Выберите колонку").setItems(new String[]{"Колонка 1","Колонка 2","Ремкомплект • 1000 ₽"},(d,pump)->{if(pump==2){buyRepairKit();return;}new AlertDialog.Builder(this).setTitle("Количество топлива • 70 ₽/л").setItems(new String[]{"5 л — 350 ₽","10 л — 700 ₽","15 л — 1050 ₽"},(dd,k)->{if(gameState[47]<(k+1)*350){saveMessage="Недостаточно денег";saveMessageTime=4;}else actionFlags=(pump*3+k+1)<<17;}).show();}).show();return;}
        if(action==4 && gameState[48]==5 && gameState[89]>.5f){
            saveMessage="Сначала оплатите штраф или выполните общественные работы";saveMessageTime=4;return;
        }
        if(action==12){if(inventoryCount("chief_key")>0){staffDoorOpen=!staffDoorOpen;saveMessage=staffDoorOpen?"Служебная дверь открыта":"Служебная дверь закрыта";}else saveMessage="Нужен магнитный пропуск";saveMessageTime=4;return;}
        if(action==11){
            if(gameState[89]<.5f){saveMessage="Дежурный: задолженности нет, можете выйти";saveMessageTime=4;return;}
            if(gameState[135]>.5f && Integer.bitCount((int)gameState[136])<10){saveMessage="Соберите весь мусор: "+Integer.bitCount((int)gameState[136])+"/10";saveMessageTime=4;return;}
            if(gameState[47]<gameState[265] && gameState[265]>1000){saveMessage="Необходимо "+Math.round(gameState[265])+" ₽";saveMessageTime=4;return;}
            if(gameState[47]<1000 && gameState[135]<.5f){saveMessage="Общественные работы: соберите 10 предметов мусора";saveMessageTime=4;}
            interactPulse=true;return;
        }
        if(action==9){if(!custodyDialog&&!arrestPending)showCustody();return;}
        if(action==8){
            int car=(int)gameState[28];
            float severity=.30f*vehicleDamage(car,0)+.35f*vehicleDamage(car,1)+.35f*vehicleDamage(car,2);
            int percent=(int)Math.ceil(Math.min(1f,severity)*100f);
            int cost=percent==0?0:Math.max(300,percent*100);
            new AlertDialog.Builder(this).setTitle("Автосервис • "+Math.round(gameState[47])+" ₽")
                .setItems(new String[]{cost==0?"Ремонт не требуется":"Ремонт • "+percent+"% повреждений • "+cost+" ₽",(car>=6&&car<9)?"Служебная окраска":"Покраска • 100 ₽","Ремкомплект • 700 ₽","Закрыть"},(d,n)->{
                    if(n==0&&cost>0){
                        if(gameState[47]<cost){saveMessage="Недостаточно денег";saveMessageTime=3;}
                        else new AlertDialog.Builder(this).setTitle("Ремонт за "+cost+" ₽?").setPositiveButton("Ремонт",(dd,nn)->actionFlags=32768).setNegativeButton("Отмена",null).show();
                    }else if(n==2){buyRepairKit();}else if(n==1&&(car<6||car>=24)){
                        if(gameState[47]<100){saveMessage="Нужно 100 ₽";saveMessageTime=3;return;}
                        new AlertDialog.Builder(this).setTitle("Покраска за 100 ₽").setItems(finishNames,(dialog,k)->{
                            if((int)(car>=24?gameState[343+(car-24)*9]:gameState[67+car])==k+1){saveMessage="Этот цвет уже выбран";saveMessageTime=3;}
                            else actionFlags=256|((k+1)<<9);
                        }).show();
                    }
                }).show();return;
        }
        if(action==5){saveGame();return;}
        if(action==6){
            new AlertDialog.Builder(this).setTitle("Магазин • "+Math.round(gameState[47])+" ₽")
                .setItems(new String[]{"Продукты • 150 ₽ (+25 здоровья)","Закрыть"},(d,w)->{
                    if(w==0){
                        if(gameState[52]>=100)saveMessage="Здоровье уже полное";
                        else if(gameState[47]<150)saveMessage="Недостаточно денег";
                        else{purchasePulse=true;saveMessage="Покупка продуктов";}
                        saveMessageTime=3;
                    }
                }).show();
        }else interactPulse=true;
    }
    private void finishServiceStop(boolean verified){
        boolean ok=nativeCheat(nativeGame,verified?4:5,0);
        custodyDialog=false;
        if(ok){saveMessage=verified?"Инспектор отпустил":"Розыск • 3 звезды";saveMessageTime=4;}
    }
    private void requestServiceId(){
        if(inventoryCount("dps_id")>0){
            new AlertDialog.Builder(this).setTitle("Проверка удостоверения")
                .setMessage("Инспектор: покажите служебное удостоверение.")
                .setPositiveButton("Предъявить удостоверение",(d,w)->{
                    finishServiceStop(true);
                    saveMessage="Инспектор: всё в порядке, счастливого пути.";saveMessageTime=4;
                }).setCancelable(false).show();
        }else{
            AlertDialog.Builder builder=new AlertDialog.Builder(this).setTitle("Проверка удостоверения")
                .setMessage("Инспектор: удостоверение не предъявлено. Проверяю сведения по базе.")
                .setPositiveButton("Проверить по базе",(d,w)->{
                    finishServiceStop(false);
                    saveMessage="Сотрудник не подтверждён • 3 звезды";saveMessageTime=4;
                }).setNegativeButton("Взятка • 15 000 ₽",(d,w)->{
                    if(nativeCheat(nativeGame,8,0)){
                        confiscateUniform();custodyDialog=false;
                        saveMessage="Форма изъята • инспектор отпустил";saveMessageTime=4;
                    }
                }).setCancelable(false);
            AlertDialog dialog=builder.create();dialog.show();
            dialog.getButton(AlertDialog.BUTTON_NEGATIVE).setEnabled(gameState[47]>=15000);
        }
    }
    private void showServiceStop(){
        if(gameState[88]==3){
            new AlertDialog.Builder(this).setTitle("Проверка на дороге")
                .setMessage("Инспектор: добрый день. Проверка окончена, можете ехать.")
                .setPositiveButton("Продолжить путь",(d,w)->finishServiceStop(true))
                .setCancelable(false).show();return;
        }
        String[] openings={
            "Инспектор: о, командир, свои, что ли? На красный проехали.",
            "Инспектор: коллега, вы светофор заметили? Покажите, кто вы.",
            "Инспектор: добрый день. Форма вижу, а красный свет тоже видели?"
        };
        String opening=openings[(int)(Math.random()*openings.length)];
        new AlertDialog.Builder(this).setTitle(opening)
            .setItems(new String[]{"Виноват, больше не повторится.","Спешил по делам, не заметил сигнал.","Я в форме, коллега. Давайте проверим."},(d,w)->requestServiceId())
            .setCancelable(false).show();
    }
    private void showCustody(){
        custodyDialog=true;hud.reset();fireHeld=false;
        int responder=(int)gameState[712];
        sayNpc(gameState[87]>0?"Предъявите документы, пожалуйста.":gameState[19]==0?"Предъявите удостоверение личности, пожалуйста.":"Оставайтесь на месте, пожалуйста.",
            responder==0?4:responder==1?6:responder==2?5:7);
        if(gameState[88]==3||gameState[88]==4){showServiceStop();return;}
        if(gameState[19]==0 && gameState[87]>0){
            int fine=(int)gameState[87];
            String reason=gameState[88]==1?"Проезд на красный свет":"ДТП";
            AlertDialog ticket=new AlertDialog.Builder(this).setTitle("Остановка за нарушение")
                .setMessage("Причина: "+reason+".\nПредъявите документы и оплатите штраф "+fine+" ₽.")
                .setPositiveButton("Документы и оплата",(d,w)->{actionFlags=16384;custodyDialog=false;})
                .setNegativeButton("Отказаться",(d,w)->{actionFlags=4096;custodyDialog=false;})
                .setCancelable(false).create();
            ticket.show();ticket.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(gameState[47]>=fine);return;
        }
        if(gameState[19]==0){
            AlertDialog check=new AlertDialog.Builder(this).setTitle("Проверка документов")
                .setMessage(hud.carMode?"Сотрудник: предъявите водительское удостоверение и документы на автомобиль.":"Сотрудник: предъявите удостоверение личности, пожалуйста.")
                .setPositiveButton("Предъявить",(d,w)->{actionFlags=8192;custodyDialog=false;})
                .setNegativeButton("Отказаться",(d,w)->{actionFlags=4096;custodyDialog=false;})
                .setNeutralButton("Взятка • 500 ₽",(d,w)->{actionFlags=64;custodyDialog=false;})
                .setCancelable(false).create();
            check.show();check.getButton(AlertDialog.BUTTON_NEUTRAL).setEnabled(gameState[47]>=500);return;
        }
        boolean falseOfficer=gameState[266]>.5f;
        int bribe=falseOfficer?15000:500;
        AlertDialog dialog=new AlertDialog.Builder(this).setTitle("Вас задержали")
            .setMessage(falseOfficer?"Инспектор установил, что вы не сотрудник. При аресте форму изымут и назначат штраф 30 000 ₽.":"Инспектор задержал вас. При аресте камера откроется через 10 секунд.")
            .setPositiveButton("Взятка • "+(falseOfficer?"15 000":"500")+" ₽",(d,w)->{if(falseOfficer)confiscateUniform();actionFlags=64;custodyDialog=false;})
            .setNegativeButton("Арест",(d,w)->{arrestAnim=0;arrestPending=true;custodyDialog=false;hud.third=true;hud.reset();})
            .setCancelable(false).create();
        dialog.show();dialog.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(gameState[47]>=bribe);
    }
    private void showVersionHistory(){
        new AlertDialog.Builder(this).setTitle("СВОЙ РАЙОН — версия "+GAME_VERSION)
            .setMessage("0.7.85 — Парковка и патрули\n• Водители проверяют весь путь до парковочного места и выбирают другое место при препятствии.\n• Заблокированный парковочный манёвр прерывается с возвратом на дорогу.\n• Патрули используют общую логику выезда и восстановления движения. При длительной блокировке на прямой дороге возможен безопасный откат.\n\n0.7.84 — Пешеходы и плотность\n• При средней скорости пешеход лежит 30 секунд, затем встаёт и некоторое время идёт медленнее.\n• При высокой скорости погибает. Замена появляется после задержки вне зоны видимости.\n• Падшие больше не блокируют автомобиль.\n• Отдельные настройки плотности трафика и пешеходов, дополнительные машины и пешие патрули.\n\n0.7.83 — Движение и патрули\n• Оба патруля используют общий алгоритм движения, стоянки и возвращения к машине.\n• Уточнено торможение с учётом габаритов и дистанции до препятствия.\n• Исправлены скорость и состояния машин в отладке, уточнены причины остановок.\n\n0.7.82 — Выход инспектора\n• Инспектор остаётся на улице после завершения выхода из патрульной машины.\n• Исправлен повторный выход при проверке документов.\n• Добавлены проверки конечных состояний посадки и выхода.\n\n0.7.81 — Переходы патруля\n• Задержка повторной посадки 3 секунды.\n• Запрет посадки при пешей погоне.\n• Разделены завершение проверки и преследование, расширено восстановление застрявшего патруля.\n\n0.7.80 — Приоритет инспектора\n• Запрещено переназначение занятого игроком инспектора на нарушение другого NPC.\n\n0.7.79 — Преследование и диагностика\n• Добавлено отображение координат в отладке и камхаке.\n• Добавлены метки выходящих из машин NPC.\n• Уточнены состояния пассажиров и такси, повторный поиск пешего маршрута.\n• Переработаны переходы между автомобильной и пешей погоней, посадка и возврат инспектора.\n• Уточнено следование за движущимся игроком и отладочные состояния патруля.\n\n0.7.78 — Подход инспектора\n• Патрули выбирают место остановки с доступным выходом и повторяют поиск при блокировке.\n• Согласован переход от погони пешком к возвращению в машину.\n• Уточнён подход к водительскому окну и обход временных препятствий.\n• Исправлена оценка продвижения за движущейся целью.\n\n0.7.77 — Восстановление движения и диагностика\n• Пешеходы выходят из зоны игрока и меняют направление при блокировке.\n• Машины при неудачной парковке возвращаются по пути на дорогу.\n• Диагностика различает водителей, пассажиров и пешеходов, разносит подписи и показывает доступные маршруты.\n• Контуры учитывают падение столбов, стрелки показывают направление маршрута.\n• Уточнено ночное освещение и форма снега у тротуаров.\n\n0.7.76 — Запись диагностики и оплата таксиста\n• Запись сохраняется отдельно от последних 60 секунд и останавливается при достижении лимита.\n• Оплата смены таксиста соответствует принятому заказу и начисляется один раз.\n\n0.7.75 —  Маршруты и причины остановок\n• Отладка показывает текущую цель пешехода, время без движения и попытки обхода.\n• Добавлены отдельные слои маршрутов и фильтр застреваний.\n• При замене инспектора учитывается длина дорожного маршрута.\n\n0.7.74 —  Объёмные контуры коллизий\n• Добавлены границы физических объектов, события появления и исчезновения из снимков и показатели кадров в отчёте.\n\n0.7.73 — Отладка мира\n• Добавлены номера, состояния, маршруты и контуры препятствий.\n• Добавлены журнал и экспорт диагностического ZIP.\n\n0.7.72 — Такси, транспорт и карта\n• Посадка определяется по ближайшей двери; при занятом водительском месте ожидается выход NPC.\n• Возврат такси строится от его текущего положения; добавлены повторные попытки и выбор другой точки подачи.\n• Поворотники транспорта используют направление маршрута.\n• Подключены багажники и эффекты машин городского потока.\n• Добавлены отдельные позы пассажиров и положение рук охранника.\n• Пеший инспектор рядом с остановленной машиной подходит к водителю; охрана остаётся ближе к посту.\n• При смене режима поста инспектор возвращается к машине через водительскую дверь.\n• Уменьшено число обновлений скрытых анимаций персонажей.\n• Камхак доступен в новых районах; список карты прокручивается.\n• Дерево перемещено от гаража; полицейские машины получили синие номера.\n\n0.7.71 — Проверки сборки\n• Добавлена матрица регрессионных проверок связанных систем.\n• Добавлена проверка запуска на Android-эмуляторе в GitHub Actions.\n\n0.7.70 — Симуляция и районы\n• Добавлены пешеходы на тротуарах новых районов с разной одеждой.\n• Пешеходы обходят занятые точки и меняют направление при блокировке.\n• Уточнены коллизии тротуаров и ускорены запросы к поверхности.\n• На новых улицах добавлены переходы и знаки STOP, транспорт учитывает остановку и очередь на перекрёстке.\n• Такси показывает примерное время подачи.\n• Исправлено начало смены в меню водителя такси.\n• Тест FPS показывает медиану и задержки кадров.\n• Добавлен компактвэн, в меню создания можно выбрать кузов и цвет.\n\n0.7.69 — Освещение и материалы\n• Солнечный свет меняет направление и оттенок в течение суток.\n• Ночью загораются отдельные окна, добавлены контактные тени.\n• Добавлены неровные дорожные заплаты и мокрые участки во время дождя.\n• Обновлены материалы одежды, кожи, резины и краски машин.\n• Улучшено смешивание движений суставов и сохранение объёма сетки.\n• Добавлены варианты кузова универсала и кроссовера на базе существующих машин.\n• Обновлены оформление паузы и цвета карты.\n\n0.7.68 — Новые районы\n• Добавлены девять районов и связанные улицы.\n• Районы загружаются по мере движения, карта охватывает новый город.\n• Расширены маршруты такси и городского транспорта.\n\n0.7.67 — Такси и навигация\n• Повторный поиск пути такси при блокировке и резервная машина.\n• Исправлены состояния смены и выбор заказа в меню такси.\n• Инспектор сохраняет ответственность за остановку и сначала повторяет маршрут.\n• Поиск пути пешеходов ограничен локальной областью, статические препятствия индексируются.\n• ZIP сборки содержит исходный проект.\n\n0.7.66 — Исправление деформаций\n• Рукава и брюки привязаны к своим конечностям по связности сетки.\n• Исправлена окраска одежды с сохранением текстур.\n• Управление машиной включается после посадки.\n\n0.7.65 — Движения персонажей\n• Переработаны шаги, бег и положение стоп.\n• Посадка и выход используют отдельные позы с поворотом корпуса и сгибанием ног.\n• Добавлены четыре точки управления кистями при подготовке поз.\n• Согласованы движение дверей и камера перехода.\n\n0.7.64 — Анимации\n• Движения KinemIQ / Quaternius для ходьбы, бега, приседания и прыжка.\n• Посадка и выход игрока используют фазы движения сидя.\n• Сохранены существующие модели и одежда.\n\n0.7.63 — Такси\n• Вызов такси к игроку и выбор пункта на карте.\n• Смена таксиста, заказы, посадка, высадка и оплата.\n• Маршрут и стоимость поездки на карте.\n\n0.7.62 — Посадка в уличный транспорт\n• Можно занять водительское или свободное пассажирское место в медленно движущемся потоке.\n• Бывший водитель выходит через свою дверь, закрывает её и остаётся на улице.\n• Положение захваченной машины сохраняется.\n\n0.7.61 — Столкновения и проверки\n• При столкновении реагирует инспектор, которого задели, или водитель задетой патрульной машины.\n• Диалог начинается после подхода инспектора. При задержке он повторяет маршрут, помощь запрашивается после длительной остановки.\n• Исправлены индексы второй патрульной машины, её управление и обработка топлива.\n• Уточнены столкновения машин и устранено смещение машины назад при касании.\n• У двух патрулей отдельные пешеходные маршруты. При выходе из машины учитываются прохожие.\n\n0.7.60 — Посадка и проверки\n• Такси появляется на улице, при занятом месте выбирается другое.\n• Исправлен подход инспектора к пешеходу и к остановившемуся автомобилю.\n• При проверке пешего запрашивается удостоверение личности.\n\n0.7.59 — Volkswagen Polo Taxi\n• Добавлен Volkswagen Polo Sedan с жёлтым оформлением такси и знаком на крыше.\n• Подключены двери, колёса, руль, салон, свет и регистрационные номера.\n• Модель адаптирована для мобильной сцены.\n\n0.7.58 — Коллизии и ночной патруль\n• Коллизии видимых пешеходов и инспектора у отдела.\n• Подписи состояния и ночные маячки патрулей с учётом присутствия водителя.\n• Подмога выбирается по времени прибытия, остановка передаётся при застревании.\n• Проверка у закрытого окна без автоматического отпирания.\n• Значок речи, коррекция ходьбы, проёма и номеров.\n\n0.7.57 — Инспектор у отдела и поведение водителей\n• Добавлен инспектор у входа с проверкой документов и ответом дежурного.\n• Добавлены запросы подмоги, реплики и сигналы водителей.\n• Посадка зависит от ближайшей двери. Исправлены позы и вход в раздевалку.\n\n0.7.56 — Водители и движение\n• Добавлены видимые водители движущихся машин и патрулей.\n• При захвате машины люди выходят через свои двери и закрывают их.\n• Исправлены возврат инспектора, остановка у водительского окна и размер кнопок вождения.\n• Обновлены номера автомобилей.\n\n0.7.55 — Персонаж\n• Устранено наложение кадров ходьбы игрока.\n• При приседании обычные кадры скрываются.\n\n0.7.54 — Фонарик и свет автомобилей\n• Фонарик в инвентаре, в руках от первого и третьего лица.\n• Фокусированный свет включается кнопкой «Фонарик».\n• Фары и задние фонари привязаны к кузову, тормоза светят красным.\n• Мигалка закреплена на крыше, полосы ДПС повторяют форму дверей.\n\n0.7.53 — Остановки и автомобили\n• Инспектор подходит к передней левой двери игрока и NPC.\n• Доступен разговор с инспектором на парковке и городским патрульным.\n• Полосы ДПС закреплены на дверях, улучшен выезд патруля с парковки.\n• Исправлен захват городского патруля и движущихся машин.\n• Добавлены крышки багажников созданным машинам.\n• Уточнена поза рук инспектора за рулём.\n• У ворот автосервиса можно постучать пешком.\n• Увеличен расход топлива, разрешён разворот экрана на 180°.\n\n0.7.52 — Инспекторы и посадка\n• Нарушение передаётся ближайшему свободному инспектору, который его заметил.\n• Городской патруль и инспектор на посту реагируют на нарушения игрока и NPC.\n• NPC останавливается, инспектор подходит к водительской двери и затем возвращается.\n• Маячки включаются перед экстренным проездом на красный и выключаются после задержки.\n• Двери и места пассажиров согласованы. Добавлен выбор пассажирского места в свободной машине.\n• Посадка ниже, чтобы уменьшить пересечение головы с крышей.\n\n0.7.51 — Автомобили и патруль\n• Поворот и вращение передних колёс при управлении машиной.\n• Пассажиры и водитель сидят выше днища автомобиля.\n• Обновлены элементы салона и лобового стекла.\n• Патруль останавливается на свободной парковке и плавно возвращается на маршрут после погони.\n\n0.7.50 — Исправления стабильности\n• Звук двигателя освобождает аудиоресурсы после остановки.\n• Пешеходы учитывают городские машины и прохожих.\n• Исправлены номера версий и пауза при открытии карты.\n• Сохранение созданных машин, замков и повреждений фар.\n• Ремкомплект доступен из инвентаря. Покупка продуктов при полном здоровье не списывает деньги.\n\n0.7.49 — Кузова и движение\n• Исправлен переход с капота и багажника на крышу и обратно.\n• Высота опоры уточнена по модели кузова и стекла.\n• Объезд планируется заранее с учётом движения встречных машин.\n• Уточнено следование за движущимся транспортом и возвращение патруля на маршрут.\n\n0.7.48 — Движение и визуальные исправления\n• Объезд препятствий с проверкой встречной полосы, движение патруля и остановка перед перекрёстком.\n• Исправлены координаты и падение светофоров, контакт колёс с дорогой.\n• Обновлены салон, хват руля и кисти обоих персонажей.\n\n0.7.47 — Салон, руки и кузова\n• Убрано пересечение камеры с внешней моделью автомобиля.\n• Уточнены кисти, рукава и хват руля.\n• Добавлена плавная опора на капоте, стекле, крыше и багажнике всех машин.\n• Игрок перемещается вместе с машиной, когда стоит на ней.\n• Добавлено ожидание освобождения перекрёстка.\n\n0.7.46 — Переходы и движение\n• NPC проверяют несколько вариантов выезда с парковки и повторяют попытку при препятствии.\n• Разрывы тротуара на поперечной дороге заменены переходами. Стоп-линии перенесены перед переходами.\n• Добавлена опора на кузовах городских, припаркованных и патрульных машин.\n• Уточнены позы кистей и проверка препятствий движущимися машинами.\n\n0.7.45 — Парковка и городской патруль\n• Возвращена небольшая кривизна парковки, исправлена проверка посадки по габаритам.\n• Добавлена подпись ПАТРУЛЬ над городской машиной или инспектором.\n• Багажник и ремонт городской машины ДПС доступны без посадки.\n• Поворотники отображаются только на включённых автомобилях.\n\n0.7.44 — Автомобили и движение\n• Припаркованные NPC автомобили доступны для посадки, багажника, запуска, света, ремонта и покраски.\n• Добавлен объезд препятствий с проверкой габаритов и возвратом в полосу.\n• Исправлено смещение деталей городской патрульной машины.\n\n0.7.43 — Жизнь района\n• Детали салона, приборной панели и руля.\n• Прохожие посещают магазин, садятся в машины и паркуются.\n• Городской патруль реагирует на нарушения, сопровождает водителя в участок.\n• Эвакуация повреждённых машин и возврат владельца.\n• Камхак: три смены камеры за четыре секунды.\n\n0.7.42 — Отображение жезла\n• Исправлена высота жезла в руке от третьего лица.\n• Добавлен отдельный хват жезла от первого лица, скорректированы рукава и перчатки.\n\n0.7.41 — Проверка формы\n• При аресте за выдачу себя за сотрудника форма изымается, штраф в участке 30 000 ₽.\n• При договорённости за 15 000 ₽ форма изымается без штрафа в участке.\n\n0.7.40 — Навигация и CamHack\n• Повторное построение маршрута инспектора при застревании, движение задним ходом и выход из машины при затруднении.\n• Захват и отпускание автомобилей и пешеходов в CamHack.\n• Привязка кистей к анимации и предметам в первом лице.\n\n0.7.39 — Жезл и управление\n• Телепортация CamHack занимает 3 секунды.\n• Чит-меню открывается двойным нажатием на деньги.\n• Жезл доступен в раздевалке, инвентаре и меню оружия.\n• У пешеходов отдельные скорости, остановки и маршруты.\n• Колонки ЛУКОЙЛ перенесены с проезжей части. Машины проверяют препятствия.\n• Обновлены материалы и детали АЗС, участка и раздевалки.\n\n0.7.38 — Переход CamHack\n• Телепортация длится 2,3 секунды.\n• Увеличены паузы между резкими сменами камеры.\n\n0.7.37 — Состояние автомобилей\n• Двигатель продолжает работать после выхода и расходует топливо на холостом ходу.\n• Фары сохраняются при работающем двигателе и выключаются при выходе из заглушённого авто.\n• Аварийка и маячок сохраняют состояние.\n• Добавлен звук работающих припаркованных двигателей вблизи игрока.\n• Состояние основных машин сохраняется при сохранении игры.\n\n0.7.36 — Проверки ДПС\n• На служебном авто с маячком или в форме проезд на красный без санкций.\n• В форме на гражданском авто инспектор проверяет удостоверение. Без него — три звезды и погоня.\n• Удостоверение можно взять в раздевалке или выдать через чит-меню.\n• Исправлен шаг звёзд в чит-меню.\n\n0.7.35 — Перемещение в CamHack\n• Красная метка переносит игрока с переходом через вид сверху.\n• Кнопка CamHack остаётся видимой. Элементы режима полупрозрачны.\n• Высота камеры управляется кнопками вверх и вниз.\n• Исправлено повторное кружение патруля и выбор места парковки.\n\n0.7.34 — Вид от первого лица и движение\n• Руки соответствуют одежде и выбранному предмету.\n• Камера водителя в салоне, поворот руля.\n• Разные маршруты NPC, остановка на красный и видимые стоп-линии.\n\n0.7.33 — Проходы и пороги\n• Исправлена опора ног у турникета и порогов домов.\n• Расширен проход в будку, исправлены точки возврата охранника.\n• Коллизии ступеней и подвижных автомобилей согласованы для игрока и NPC.\n\n0.7.32 — CamHack\n• Свободная камера, управление высотой двумя пальцами и переключаемый быстрый полёт.\n• Подписи инспекторов сохранены.\n\n0.7.31 — Начальная загрузка\n• Фоновое чтение ресурсов, загрузка кварталов и текстур по этапам.\n• Кэш коллизий, подготовка первого кадра и обновляемый прогресс.\n\n0.7.30 — Загрузочный экран\n• Добавлена иллюстрированная заставка с полосой и процентом загрузки.\n\n0.7.29 — Анимация формы ДПС\n• Игрок в форме использует позы ходьбы и ожидания инспектора.\n\n0.7.28 — Общение NPC\n• NPC поворачиваются к собеседнику. Шаги зависят от пройденного расстояния.\n• Статусы инспекторов видны дальше.\n\n0.7.27 — Тротуары и предметы\n• Убраны прямоугольные мокрые накладки на дороге.\n• Исправлены маршруты NPC, проходы и повторное размещение ключей.\n• Частицы по умолчанию 25%, дальность 75 м.\n\n0.7.26 — Замки и аварийка\n• Кнопка переключает замки без движения двери. По умолчанию замки открыты и автоматически открываются при выходе.\n• Аварийка перенесена под кнопку «Назад».\n\n0.7.25 — Двери и остановка ДПС\n• Добавлены управление дверью из салона и задержка открытия инспектором.\n• Усилен звук стартера, продлена прокрутка. Исправлен порог будки.\n\n0.7.24 — Будка и запуск двигателя\n• Стены будки и ограды соединены. Добавлена синяя двускатная крыша с красными полосами.\n• Добавлены звуки стартера и неудачного запуска при пустом баке или сильном повреждении.\n\n0.7.23 — Коллизии и свет\n• Закрыта секция у турникета. Уменьшены жёлтые поворотники.\n• Выключены маячки припаркованных машин, добавлены отблески при включении.\n• Уточнён обход препятствий и восстановлен звук двигателя.\n\n0.7.22 — Розыск и маячки\n• Исправлены шаги розыска в чит-меню.\n• Кнопка ДПС доступна только служебным машинам.\n• Исправлено положение и свечение маячков.\n\n0.7.21 — Выдача предметов\n• Добавлена выдача игрового оружия и патронов через чит-меню. Повторная выдача пополняет запас.\n\n0.7.20 — Создание автомобилей\n• Новые машины создаются отдельно от существующих. До шести дополнительных седанов за сессию.\n• Подключены физические тела, посадка, управление и колёса.\n\n0.7.19 — Чит-меню\n• Удерживайте баланс 3 секунды для открытия меню.\n• Добавлены управление миром, ремонт, предметы, скин, деньги и розыск.\n• Добавлено перемещение существующих автомобилей.\n\n0.7.18 — Подписи и поворотники\n• Добавлены подписи поста и патруля.\n• Добавлены указатели поворота и аварийная сигнализация.\n\n0.7.17 — Машины ДПС\n• Колёса парковочных машин используют общую анимацию.\n• Согласованы маячки и положение световых элементов.\n\n0.7.16 — Кольцо и NPC\n• Добавлен тротуар по краям кольца, перенесены фонари.\n• Исправлены подход инспектора и направление его взгляда на посту.\n• Добавлены проверки столкновений с движущимися машинами и персонажами.\n• Закрыта секция забора справа от турникета, охранник смотрит на вход.\n\n0.7.15 — Инспектор и турникет\n• Инспектор начинает подходить пешком при остановке рядом.\n• Патрульная машина проверяет свободное место перед поворотом и движением.\n• Закрыта правая стенка будки, добавлен проход сзади для охранника.\n\n0.7.14 — Дорожное движение и багажник\n• Ремкомплект предлагается только для повреждённых машин.\n• Один список багажника с кнопками и прозрачным фоном.\n• Исправлено покрытие у кольца. NPC движутся по правой стороне и против часовой стрелки по кольцу.\n\n0.7.13 — Пост и анимация NPC\n• Охранник возвращается в будку через проход, обходя препятствия.\n• Машина ДПС стоит вдоль дороги, инспектор рядом со стороны тротуара.\n• Добавлена ходьба инспектора с сохранением его внешности.\n\n0.7.12 — Участок и возвращение NPC\n• Экран и клавиатура развёрнуты к дежурному.\n• Продолжен забор справа от турникета.\n• Уточнена граница закрытой парковки и повторное начисление розыска.\n• Исправлено возвращение инспектора к машине после проверки.\n\n0.7.11 — Автомобили и дороги\n• Пост ДПС у дороги, ночные маячки.\n• Увеличен расход топлива, исправлен задний ход без двигателя.\n• Круговое движение с островком и коллизии знаков.\n• Дым и отказ двигателя при сильных повреждениях.\n• Ремкомплекты на АЗС и в сервисе.\n• Багажник с анимацией и хранением предметов.\n\n0.7.10 — Маршруты NPC и парковка\n• Служебные машины не вызывают розыск при въезде.\n• Без формы после выхода на парковке начисляется розыск.\n• Закрыта щель справа от турникета.\n• Добавлен поиск пути инспектора и охранника с обходом препятствий.\n\n0.7.9 — Парковка и район\n• Исправлена проверка документов охранником у остановившегося автомобиля.\n• Добавлен возврат охранника через проход к будке.\n• Уличный турникет у будки.\n• Северная улица и четыре жилых дома.\n\n0.7.8 — Стабильность\n• Убрана зависимость запуска физики от системного источника случайных чисел.\n• Добавлены отметки этапов создания физического мира и навигации.\n• Проверяются границы коллайдеров при построении навигации.\n• Освещение помещений обновляется при смене комнаты.\n\n0.7.6 — Коллизии\n• Падение при наезде распространено на инспектора ДПС и охранника парковки.\n• При наезде автомобиля игрока гражданские NPC падают и затем встают; длительность зависит от скорости.\n• Громкость музыки по умолчанию 10%, голосов NPC — 20%.\n• Добавлены столкновения автомобилей игрока и патруля с пешеходами, игрока пешком с охранником.\n• Добавлена отдельная регулировка громкости фоновой музыки и асинхронный аудиоплеер.\n• Ворота гаража автомеханика открываются только по гудку автомобиля поблизости.\n• Розыск за парковку начисляется однократно после 5 секунд, после взятки — 15 секунд на выход.\n• Добавлен таймер выхода и открытие шлагбаума для выхода в льготный период.\n• Высота моделей всех автомобилей учитывает поверхность под четырьмя колёсами.\n• Добавлены поверхности опоры тротуаров, бордюров и дорожек для игрока и NPC.\n• Дополнительные проверки столкновения игрока с перекладиной шлагбаума.\n\n0.7.5 — Дальность прорисовки\n• Добавлен выбор дальности камеры: 50, 75, 100, 125 или 145 м.\n• Настройка сохраняется; исходная дальность 145 м по умолчанию.\n\n0.7.4 — Оптимизация HUD\n• Повторное использование контуров карты и геометрии зданий.\n• Кэширование текста скорости и баланса без изменения отображения.\n\n0.7.3 — Свет и стабильность\n• Filament обновлён с 1.56.0 до 1.66.0 для устранения известной ошибки нескольких источников света на Mali.\n• Лимит 30 FPS по умолчанию для уменьшения нагрузки; 60 FPS доступны в графике.\n• Оптимизированы запросы коллизий NPC и обновления колёс стоящих автомобилей.\n• Внутренний свет активен только в текущем помещении.\n• Убрано повторное создание шрифта HUD.\n• Нативный игровой код и библиотеки физики собираются с оптимизацией O2.\n• Обновлены номер версии в меню и имя APK.\n\n0.7.2 — Освещение и производительность\n• Отключены 15 динамических уличных фонарей; модели и коллизии сохранены.\n• Неактивные источники света исключаются из сцены; внутреннее освещение отключается снаружи.\n• Фары, мигалки и освещение зданий сохранены.\n\n0.7.1 — Исправления и оптимизация\n• Исправлено положение дежурного парковки и поворот шлагбаума вокруг опоры.\n• Исправлен экспорт модели жезла.\n• Форма ДПС разрешает посадку в служебные машины на парковке без розыска.\n• После оплаты штрафа сбрасывается прежнее преследование.\n• Кэширование положения машин ДПС, дежурного и шлагбаума, яркости патрульных фар.\n• Повторное использование объектов тумана и карты.\n• Качество графики не снижено.\n\n0.7.0 — ДПС и исправления\n• Коллизия шлагбаума, ограничение высоты подъёма.\n• Дежурный парковки: обнаружение, преследование и задержание.\n• Убраны видимые блоки под машинами ДПС.\n• Оптимизированы обновления фар, мигалок и повреждений кузова.\n• Постоянное ночное освещение дорожных фонарей.\n• Исправлено смещение модели игрока в форме ДПС.\n• Добавлен жезл инспектора и движение жезла при остановке.\n\n0.6.9 — Детализация и механики\n• Независимые повреждения передних фар, единый порог 48%.\n• Опора персонажей на низкие ступени и обход препятствий NPC.\n• Диалоги с прохожими и инспектором.\n• Настройка света и уменьшение громкости гудка.\n• Постоянное освещение отдела, детализация мебели и сложенной формы, расширение зоны её подбора.\n• Подсчёт геометрии автомобилей при сборке.\n\n0.6.8 — Освещение и исправления\n• Уличное освещение, подсветка АЗС, участка, магазинов и гаража.\n• Перенос АЗС, расширение проездов и перенос точек взаимодействия.\n• Исправление двери раздевалки и получения формы.\n• Новый алгоритм обхода машин инспектором.\n• Мигание розыска после 10 секунд вне видимости, снятие через следующие 60 секунд.\n\n0.6.7 — Транспорт и небо\n• Спидометр и топливомер перенесены левее.\n• Яркость фар увеличена на 30%, радиус на 25%.\n• Ночной доступ машин ДПС через шлагбаум, защита от закрытия над автомобилем.\n• Повреждения и ремонт девяти автомобилей, деформация панелей и раздельное скрытие повреждённых линз.\n• Повышено разрешение фотографического неба.\n\n0.6.6 — Звук, транспорт и полиция\n• Настройки громкости игры, голосов NPC (50% по умолчанию) и погоды.\n• Контекстные требования полиции.\n• Проверка препятствий инспектором и обход машин пешеходами.\n• Перенос АЗС и её интерактивных точек.\n• Коллизии и падение светофоров.\n• Усилено освещение мигалки ДПС.\n\n0.6.5 — Интерфейс и отдел полиции\n• Компактный баланс, кнопка инвентаря и уведомления о предметах.\n• Магнитный ключ для служебной двери и раздевалки, обновлены дверные проёмы и ограничения прохода.\n• Парковочные машины используют модель и оформление городского патруля.\n\n0.6.4 — Инвентарь и отдел полиции\n• Постоянный инвентарь с сохранением предметов.\n• Форма ДПС разрешает вход на служебную парковку без розыска.\n• Перенос парковки, исправление шлагбаума и освещение отдела.\n\n0.6.3 — Двигатель и столкновения\n• Ручной запуск и остановка двигателя со звуком стартера.\n• Без топлива двигатель не запускается.\n• Исправлено отталкивание автомобилей и воспроизведение гудка.\n• Светодиодная балка ДПС с двойными вспышками.\n• Диалоги прохожих и русские субтитры.\n• Посадка в свободную стоящую машину ДПС, три звезды розыска и отдельное управление мигалкой.\n• Закрытая парковка полиции, КПП, шлагбаум и две звезды за проникновение.\n\n0.6.2 — АЗС Лукойл\n• Красно-белая АЗС, магазин и кассиры.\n• Оплата топлива на кассе по номеру колонки.\n• Остаток оплаченных литров сохраняется.\n\n0.6.1 — Общественные работы\n• Сбор 10 предметов мусора вместо штрафа при нехватке денег.\n• Автосохранение задержания и прогресса.\n• Обозначенная дверь выхода из участка.\n\n0.6.0 — Вождение и повреждения\n• Кнопка заднего обзора при удержании.\n• Инерционное смещение припаркованных машин и сопротивление качению.\n• Реакция на наезд на инспектора без проверки взгляда; проверка ДТП рядом с патрульной машиной.\n• Увеличен расход топлива с учётом нагрузки.\n• Взвешенная стоимость ремонта, уменьшен урон и добавлен интервал между начислениями.\n\n0.5.9 — Автосервис, отдел полиции и коллизии ДПС\n• Перед переводом в камеру добавлена 1,8-секундная фаза задержания с наклоном персонажа и сообщением о наручниках.\n• Два дополнительных сотрудника перемещаются в закрытой зоне отдела и не выходят на улицу.\n• У шести автомобилей индивидуальные российские номера спереди и сзади.\n• При повреждении передней части последовательно отключаются фары, при повреждении задней — задние огни; ремонт восстанавливает освещение и разбитые стёкла.\n• Шесть индивидуальных синтезированных звуков двигателей с изменением тона от скорости и нагрузки.\n• Игра переименована в «Свой район».\n• Новая иконка приложения: российский двор, красный автомобиль и название игры.\n• Сидящий дежурный за открытым окном, закрытая служебная зона, железная дверь со считывателем, отдельный выход и интерьер приёмной.\n• Ремонт кузова за 100 ₽ за процент повреждений (минимум 300 ₽), восстановление деформаций без изменения топлива и цвета.\n• Интерьер автосервиса: верстак, инструментальные шкафы, стеллажи, канистры, колёса, домкрат и рабочее освещение; механик в синем комбинезоне.\n• Проверка габаритов всех машин с учётом их поворота и промежуточных положений патрульного автомобиля.\n\n0.5.8 — ДПС и гудок\n• Добавлена проверка препятствий при движении патрульной машины.\n• Инспектор учитывает коллизию собственного патрульного автомобиля при выходе и возвращении.\n• При отказе оплатить штраф инспектор остаётся у остановленного водителя, без повторного появления у патрульной машины.\n• Кнопка гудка слева от света, двухтональный автомобильный сигнал при удержании.\n• При новом запуске у каждого доступного автомобиля случайный остаток топлива от 5 до 45 л.\n\n0.5.7 — Коллизии столбов\n• Сбитые столбы больше не блокируют движение автомобиля и игрока. Падение, повреждение машины и штраф сохранены.\n• Инспектор обходит кузов автомобиля при проверке документов, подходит к водительской стороне.\n• Две отдельные фары, увеличены яркость и дальность света, улучшено ночное фоновое освещение.\n• Стрелочный топливомер с точным положением стрелки, округлённым остатком в литрах и красной зоной до 5 л.\n\n0.5.6 — Столбы и дежурный\n• Уличные фонарные столбы: столкновения пешком и на автомобиле, падение от сильного удара, повреждение машины. Лежащий столб остаётся препятствием.\n• Дежурный в форме за открытым окном участка, коллизия стойки и персонажа, спокойное покачивание.\n• После задержания штраф 1000 ₽ оплачивается у дежурного; выход до оплаты закрыт.\n\n0.5.5 — Интерфейс автомобиля\n• Спидометр и топливомер уменьшены на 20% и опущены к нижнему краю.\n\n0.5.4 — Проверки и штрафы ДПС\n• Разделены обычные проверки, штрафы и уголовный розыск.\n• Красный свет — 1000 ₽, ДТП — 500 ₽ при обнаружении полицией.\n• Встречная полоса без наказания.\n\n0.5.3 — Исправления инспектора и коллизий\n• Возвращена прежняя модель инспектора ДПС.\n• Добавлены границы инспектора для игрока и автомобиля.\n• Пересмотрены высоты опоры крыши и капота, сброс прыжка при посадке.\n\n0.5.2 — Коллизии и инспектор\n• Исправлено направление поворота колёс, расчёт приземления на автомобиль, добавлены границы пешеходов.\n• Синхронизация шагов инспектора с движением, единая модель при ходьбе и остановке.\n• Изменена ближняя плоскость камеры для уменьшения полос на текстурах.\n• Исправлен конфликт переменных при компиляции.\n\n0.5.1 — История версий\n• Добавлен журнал обновлений в настройках. Лицензии сохранены внутри журнала.\n\n0.5.0 — ДПС, автомобили и интерфейс\n• Проверка документов, отказ — две звезды, взятка 500 ₽.\n• Патрулирование 80/20, реакция на ДТП, скрытие инспектора при движении.\n• Конфискация оружия на уровне стрельбы, штраф 1000 ₽ при выходе из участка.\n• Габариты и стоп-сигналы, коррекция пересвета.\n• Меню с вкладками, большая карта, масштабирование, метки и упрощённый маршрут, пауза симуляции.\n• Детали камеры, лампа, лавка, окно дежурного.\n• Разделение обычной проверки и ареста, повреждения второй машины, отскок и смещение при ДТП.\n• Коррекция ночной видимости и устранение ошибочного уменьшения/проваливания персонажа.\n• Различия пропорций NPC, локальные деформации кузова, детализированное оружие, отдача, перезарядка и звук.\n• Гаражи, покраска за 100 ₽, минутный отсчёт розыска, задержание на 10 секунд.\n• Полноценные анимации, физика ДТП и визуальная конфискация ещё требуют доработки.\n\n0.4.1 — Управление и освещение\n• Плавный руль, крен и клевок кузова, сцепление ручника, сглаживание движений героя и дверей, настройка ночного света.\n\n0.4.0 — Расширение района\n• Квартиры, сохранения, магазины, пешеходы, обратная связь при вождении.\n• Исправления интерфейса автомобиля, освещения, оплаты топлива и дверей.\n• Текстурированные модели автомобилей и людей, PBR-материалы.\n\n0.2.0 — Городские механики\n• Погода, вождение, патрули, взаимодействия в городе.\n• Калибровка расхода топлива, безопасный запуск персонажа, дневное освещение, инспектор, работающие светофоры и детали фасадов.\n\n0.1–0.1.1 — Первые сборки\n• Российский двор, камеры и управление, нативный движок Filament.\n• Тестовый автомобиль, кнопки HUD, небо HDR, растительность, отражения и модели.\n• Исправления HUD, сборочной среды, фонового освещения и диагностики запуска; совместимый OpenGL ES и безопасное восстановление.")
            .setNeutralButton("Лицензии",(d,w)->new AlertDialog.Builder(this).setMessage(credits).setPositiveButton("Назад",(a,b)->showVersionHistory()).show())
            .setPositiveButton("Закрыть",null).show();
    }
    private int cheatCash=10000;
    private boolean debugCoordinates=false;
    private boolean[] debugMenuOptions(){
        boolean[] choices=java.util.Arrays.copyOf(worldDebug.options,worldDebug.options.length+1);
        choices[worldDebug.options.length]=debugCoordinates;
        return choices;
    }
    private void showWorldDebug(){
        String[] labels={"Отладка мира","Номера NPC","Состояния NPC","Полиция","Таксисты","Автомобили",
            "Маршруты","Коллизии","Причины остановок","Застревания","Журнал событий","Фоновая запись",
            "Маршруты пешеходов","Маршруты полиции","Маршруты такси","Маршруты автомобилей","Объект под прицелом","Координаты"};
        new AlertDialog.Builder(this).setTitle("Отладка мира")
            .setMultiChoiceItems(labels,debugMenuOptions(),(d,i,on)->{
                if(i==worldDebug.options.length){debugCoordinates=on;return;}
                worldDebug.options[i]=on;
                if(i==11 && !on)worldDebug.clearBackground();
            }).setPositiveButton("Готово",null)
            .setNeutralButton("Запись и журнал",(d,w)->showDebugRecording()).show();
    }
    private void showDebugRecording(){
        String[] items={worldDebug.recording?"Остановить запись":"Начать запись","Сохранить отчёт",
            "Поделиться отчётом","Сохранить последние 60 секунд","Журнал событий","Очистить журнал","Дальность отображения","Населённость"};
        new AlertDialog.Builder(this).setTitle("Диагностика").setItems(items,(d,i)->{
            if(i==0){if(worldDebug.recording)worldDebug.stopRecording();else worldDebug.startRecording();
                saveMessage=worldDebug.recording?"Запись начата":"Запись остановлена";saveMessageTime=3;}
            else if(i==1||i==2||i==3){
                if(i==3 && !worldDebug.options[11]){saveMessage="Включите фоновую запись";saveMessageTime=3;return;}
                exportDebug(i==2,i==3);
            }else if(i==4){
                showDebugEvents();
            }else if(i==5)worldDebug.clearEvents();
            else if(i==7){
                int walkers=0,moving=0,cars=0,driving=0;
                for(int n=0;n<(int)worldDebug.frame[0];n++){
                    int k=1+n*WorldDebug.STRIDE,t=(int)worldDebug.frame[k+1];
                    if(WorldDebugLabels.pedestrian(t,(int)worldDebug.frame[k+6])){walkers++;if(worldDebug.frame[k+5]>.1f)moving++;}
                    if(WorldDebugLabels.vehicle(t)){cars++;if(worldDebug.frame[k+5]>.5f)driving++;}
                }
                new AlertDialog.Builder(this).setTitle("Последний снимок")
                    .setMessage("В мире: пешеходы "+walkers+", движутся "+moving+"\nАвтомобили "+cars+", движутся "+driving+
                        "\nРядом: пешеходы "+worldDebug.nearbyWalkers+", движутся "+worldDebug.nearbyMoving+
                        "\nАвтомобили "+worldDebug.nearbyVehicles+", движутся "+worldDebug.nearbyDriving)
                    .setPositiveButton("Закрыть",null).show();
            }else {
                float[] distances={15,35,60};
                new AlertDialog.Builder(this).setTitle("Дальность").setItems(new String[]{"15 м","35 м","60 м"},
                    (a,b)->worldDebug.distance=distances[b]).show();
            }
        }).show();
    }
    private void showDebugEvents(){
        android.widget.EditText id=new android.widget.EditText(this);
        id.setHint("ID объекта (пусто — все)");id.setInputType(android.text.InputType.TYPE_CLASS_NUMBER);
        new AlertDialog.Builder(this).setTitle("Фильтр журнала").setView(id)
            .setItems(new String[]{"Все","NPC","Полиция","Такси","Автомобили","Застревания"},(d,type)->{
                String events=worldDebug.filteredEvents(type,id.getText().toString().trim());
                new AlertDialog.Builder(this).setTitle("Журнал событий")
                    .setMessage(events.isEmpty()?"Событий нет":events)
                    .setPositiveButton("Закрыть",null).show();
            }).setNegativeButton("Назад",null).show();
    }
    private byte[] debugArchive(boolean last60) throws IOException{
        java.io.ByteArrayOutputStream bytes=new java.io.ByteArrayOutputStream();
        try(java.util.zip.ZipOutputStream zip=new java.util.zip.ZipOutputStream(bytes)){
            org.json.JSONObject settings=new org.json.JSONObject();
            try{
                settings.put("version",GAME_VERSION);settings.put("build",112);
                settings.put("android",android.os.Build.VERSION.RELEASE);
                settings.put("device",android.os.Build.MODEL);
                settings.put("width",getResources().getDisplayMetrics().widthPixels);
                settings.put("height",getResources().getDisplayMetrics().heightPixels);
                settings.put("player_x",gameState[0]);settings.put("player_z",gameState[1]);
                settings.put("draw_distance",drawDistance);
            }catch(org.json.JSONException ignored){}
            String[] split=worldDebug.splitSamples(last60);
            String[][] entries={{"npc.jsonl",split[0]},{"vehicles.jsonl",split[1]},
                {"police.jsonl",split[2]},{"performance.csv",split[3]},{"summary.txt","Диагностика Своего района. Время снимков указано в миллисекундах от начала записи."},
                {"settings.json",settings.toString(2)},{"events.jsonl",worldDebug.eventText(last60)},
                {"states.jsonl",worldDebug.sampleText(last60)}};
            for(String[] e:entries){zip.putNextEntry(new java.util.zip.ZipEntry(e[0]));
                zip.write(e[1].getBytes(StandardCharsets.UTF_8));zip.closeEntry();}
        }catch(org.json.JSONException e){throw new IOException(e);}
        return bytes.toByteArray();
    }
    private byte[] pendingDebugArchive;
    private void exportDebug(boolean share,boolean last60){
        try{
            byte[] data=debugArchive(last60);
            if(share){
                File file=new File(getCacheDir(),"district-debug.zip");
                try(FileOutputStream out=new FileOutputStream(file)){out.write(data);}
                android.net.Uri uri=android.net.Uri.parse("content://ru.district.game.debug/report");
                android.content.Intent intent=new android.content.Intent(android.content.Intent.ACTION_SEND);
                intent.setType("application/zip");intent.putExtra(android.content.Intent.EXTRA_STREAM,uri);
                intent.addFlags(android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION);
                startActivity(android.content.Intent.createChooser(intent,"Поделиться отчётом"));
            }else{
                pendingDebugArchive=data;
                android.content.Intent intent=new android.content.Intent(android.content.Intent.ACTION_CREATE_DOCUMENT);
                intent.setType("application/zip");intent.addCategory(android.content.Intent.CATEGORY_OPENABLE);
                intent.putExtra(android.content.Intent.EXTRA_TITLE,"District-Debug-"+GAME_VERSION+"-"+new java.text.SimpleDateFormat("yyyy-MM-dd",Locale.ROOT).format(new java.util.Date())+".zip");
                startActivityForResult(intent,871);
            }
        }catch(Exception e){saveMessage="Не удалось экспортировать отчёт";saveMessageTime=3;}
    }
    @Override protected void onActivityResult(int request,int result,android.content.Intent data){
        super.onActivityResult(request,result,data);
        if(request==871){
            if(result==RESULT_OK && data!=null && data.getData()!=null && pendingDebugArchive!=null){
                try(java.io.OutputStream out=getContentResolver().openOutputStream(data.getData())){
                    if(out==null)throw new IOException("No output");out.write(pendingDebugArchive);
                    saveMessage="Отчёт сохранён";saveMessageTime=3;
                }catch(IOException e){saveMessage="Ошибка сохранения отчёта";saveMessageTime=3;}
            }
            pendingDebugArchive=null;
        }
    }
    private void showCheats(){
        android.app.Dialog dialog=new android.app.Dialog(this);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        LinearLayout panel=new LinearLayout(this);panel.setOrientation(1);panel.setPadding(18,14,18,14);
        android.graphics.drawable.GradientDrawable bg=new android.graphics.drawable.GradientDrawable();
        bg.setColor(0xbb202b32);bg.setCornerRadius(18);panel.setBackground(bg);
        TextView title=new TextView(this);title.setText("Чит-меню");title.setTextSize(21);title.setTextColor(Color.WHITE);panel.addView(title);
        ScrollView scroll=new ScrollView(this);panel.addView(scroll);
        LinearLayout body=new LinearLayout(this);body.setOrientation(1);scroll.addView(body);
        java.util.function.BiConsumer<String,Runnable> add=(name,action)->{
            Button b=new Button(this);b.setText(name);body.addView(b);b.setOnClickListener(v->action.run());
        };
        add.accept("Отладка мира",()->showWorldDebug());
        add.accept("Погода",()->new AlertDialog.Builder(this).setItems(new String[]{"Авто","Ясно","Дождь","Снег","Туман"},(d,w)->weatherChoice=w).show());
        add.accept("Время суток",()->new AlertDialog.Builder(this).setItems(new String[]{"Авто","День","Ночь"},(d,w)->timeChoice=w).show());
        add.accept("Ремонт автомобиля",()->{boolean ok=nativeCheat(nativeGame,2,0);saveMessage=ok?"Автомобиль отремонтирован":"Сначала сядьте в авто";saveMessageTime=3;});
        add.accept("Выдать предмет",()->{
            String[] keys={"food","repair_kit","chief_key","inspector_uniform","dps_id","traffic_baton"};
            new AlertDialog.Builder(this).setItems(new String[]{"Продукты","Ремкомплект","Ключи начальника","Форма ДПС","Удостоверение ДПС","Жезл ДПС"},(d,k)->inventoryChange(keys[k],1)).show();
        });
        add.accept("Выдать оружие / патроны",()->new AlertDialog.Builder(this)
            .setItems(new String[]{"Пистолет","Автомат","Патроны +60"},(d,k)->{
                if(k==2){reserveAmmo=Math.min(200,reserveAmmo+60);saveMessage="Добавлены патроны";saveMessageTime=3;}
                else grantGameItem(k+1);
            }).show());
        add.accept("Скин игрока",()->new AlertDialog.Builder(this).setItems(new String[]{"Обычная одежда","Инспектор ДПС"},(d,k)->{
            getPreferences(0).edit().putBoolean("uniform_worn",k==1).apply();
        }).show());
        LinearLayout cashRow=new LinearLayout(this);body.addView(cashRow);
        Button minus=new Button(this),give=new Button(this),plus=new Button(this);
        minus.setText("−");plus.setText("+");give.setText("Выдать "+cheatCash);
        cashRow.addView(minus);cashRow.addView(give,new LinearLayout.LayoutParams(0,-2,1));cashRow.addView(plus);
        minus.setOnClickListener(v->{cheatCash=Math.max(5000,cheatCash-5000);give.setText("Выдать "+cheatCash);});
        plus.setOnClickListener(v->{cheatCash=Math.min(10000000,cheatCash+5000);give.setText("Выдать "+cheatCash);});
        give.setOnClickListener(v->{nativeCheat(nativeGame,0,cheatCash);saveMessage="Деньги выданы";saveMessageTime=3;});
        LinearLayout wantedRow=new LinearLayout(this);body.addView(wantedRow);
        Button less=new Button(this),more=new Button(this);TextView stars=new TextView(this);
        less.setText("−");more.setText("+");stars.setTextColor(Color.WHITE);stars.setText("Розыск "+(int)gameState[19]/2);
        wantedRow.addView(less);wantedRow.addView(stars,new LinearLayout.LayoutParams(0,-2,1));wantedRow.addView(more);
        final int[] wantedValue={Math.max(0,Math.min(6,(int)gameState[19]/2))};
        less.setOnClickListener(v->{wantedValue[0]=Math.max(0,wantedValue[0]-1);nativeCheat(nativeGame,1,wantedValue[0]*2);stars.setText("Розыск "+wantedValue[0]);});
        more.setOnClickListener(v->{wantedValue[0]=Math.min(6,wantedValue[0]+1);nativeCheat(nativeGame,1,wantedValue[0]*2);stars.setText("Розыск "+wantedValue[0]);});
        add.accept("Создать автомобиль",()->new AlertDialog.Builder(this).setTitle("Кузов")
            .setItems(new String[]{"Седан","Универсал","Кроссовер","Компактвэн"},(d,model)->
                new AlertDialog.Builder(this).setTitle("Цвет кузова")
                .setItems(new String[]{"Серебристый","Тёмно-синий","Графитовый","Красный","Белый","Зелёный"},(d2,paint)->{
                    boolean ok=nativeCheat(nativeGame,3,model*6+paint);
                    saveMessage=ok?"Авто создано":"Нет места или свободного автомобиля этого типа";
                    saveMessageTime=3;
                }).show()).show());
        Button close=new Button(this);close.setText("Закрыть");panel.addView(close);close.setOnClickListener(v->dialog.dismiss());
        dialog.setContentView(panel);overlayOpen=true;
        dialog.setOnDismissListener(d->{overlayOpen=false;immersive();});
        dialog.show();
        Window win=dialog.getWindow();if(win!=null){
            win.setBackgroundDrawableResource(android.R.color.transparent);
            win.clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
            win.setGravity(Gravity.END|Gravity.CENTER_VERTICAL);
            win.setLayout(getResources().getDisplayMetrics().widthPixels*3/4,ViewGroup.LayoutParams.WRAP_CONTENT);
        }
    }
    private boolean overlayOpen=false;
    private int menuDp(float value){return Math.round(value*getResources().getDisplayMetrics().density);}
    private android.graphics.drawable.GradientDrawable menuSurface(int color,int border,float radius){
        android.graphics.drawable.GradientDrawable d=new android.graphics.drawable.GradientDrawable();
        d.setColor(color);d.setCornerRadius(menuDp(radius));d.setStroke(menuDp(1),border);return d;
    }
    private void menu(){
        hud.reset();fireHeld=false;
        final android.app.Dialog dialog=new android.app.Dialog(this);
        android.widget.LinearLayout root=new android.widget.LinearLayout(this);
        root.setOrientation(1);root.setPadding(menuDp(20),menuDp(12),menuDp(20),menuDp(12));
        android.graphics.drawable.GradientDrawable backdrop=new android.graphics.drawable.GradientDrawable(
            android.graphics.drawable.GradientDrawable.Orientation.TL_BR,new int[]{0xf2182325,0xf20c1014});
        root.setBackground(backdrop);
        android.widget.TextView header=new android.widget.TextView(this);
        header.setText("СВОЙ РАЙОН   "+GAME_VERSION+"   /   ПАУЗА");header.setTextColor(Color.WHITE);header.setTextSize(25);header.setTypeface(Typeface.create("sans-serif-condensed",Typeface.BOLD));header.setPadding(menuDp(8),0,menuDp(8),menuDp(8));root.addView(header);
        android.view.View accent=new android.view.View(this);accent.setBackgroundColor(0xffe2b957);
        root.addView(accent,new android.widget.LinearLayout.LayoutParams(menuDp(64),menuDp(2)));
        android.widget.LinearLayout tabs=new android.widget.LinearLayout(this);root.addView(tabs);
        android.widget.ScrollView scroll=new android.widget.ScrollView(this);scroll.setFillViewport(false);
        root.addView(scroll,new android.widget.LinearLayout.LayoutParams(-1,0,1));
        android.widget.LinearLayout body=new android.widget.LinearLayout(this);body.setOrientation(1);scroll.addView(body);
        final boolean[] openMapAfterDismiss={false};
        String[] sections={"КАРТА","ГРАФИКА","МИР","НАСТРОЙКИ"};
        Runnable[] actions={()->{openMapAfterDismiss[0]=true;dialog.dismiss();},()->{
            body.removeAllViews();menuItem(body,"Производительность",()->setQuality(0));menuItem(body,"Высокое качество",()->setQuality(1));menuItem(body,"Расширенные настройки графики",this::showAdvancedGraphics);menuItem(body,"Лимит FPS",this::showFrameRateSettings);menuItem(body,"Дальность прорисовки • "+drawDistance+" м",this::showDrawDistanceSettings);
        },()->{body.removeAllViews();menuItem(body,"Плотность трафика и пешеходов",this::showPopulationSettings);menuItem(body,"Погода и время доступны в чит-меню",()->{});},()->{body.removeAllViews();menuItem(body,"Звук",()->showSoundSettings());menuItem(body,"История версий • "+GAME_VERSION,()->showVersionHistory());}};
        final android.widget.Button[] tabButtons=new android.widget.Button[sections.length];
        for(int i=0;i<sections.length;i++){final int k=i;android.widget.Button v=new android.widget.Button(this);v.setText(sections[i]);v.setTextColor(Color.WHITE);tabButtons[i]=v;v.setBackgroundTintList(null);v.setBackground(menuSurface(i==1?0xffe2b957:0xff253034,0xff3d494b,6));
            v.setTextColor(i==1?0xff172022:Color.WHITE);
            android.widget.LinearLayout.LayoutParams tab=new android.widget.LinearLayout.LayoutParams(0,menuDp(44),1);
            tab.setMargins(menuDp(2),menuDp(5),menuDp(2),menuDp(4));tabs.addView(v,tab);v.setOnClickListener(w->{for(int j=0;j<tabButtons.length;j++){tabButtons[j].setBackground(menuSurface(j==k?0xffe2b957:0xff253034,0xff3d494b,6));
                tabButtons[j].setTextColor(j==k?0xff172022:Color.WHITE);}actions[k].run();});}
        menuItem(root,"ПРОДОЛЖИТЬ",dialog::dismiss);actions[1].run();
        dialog.setContentView(root);dialog.setOnDismissListener(d->{overlayOpen=false;immersive();if(openMapAfterDismiss[0])hud.showMap();});overlayOpen=true;dialog.show();
        if(dialog.getWindow()!=null){dialog.getWindow().setBackgroundDrawableResource(android.R.color.transparent);dialog.getWindow().setLayout(-1,-1);}
    }
    private void menuItem(android.widget.LinearLayout root,String title,Runnable action){
        android.widget.TextView v=new android.widget.TextView(this);v.setText(title);v.setTextColor(Color.WHITE);v.setTextSize(17);v.setPadding(menuDp(16),menuDp(10),menuDp(16),menuDp(10));v.setBackground(menuSurface(0xd0253034,0xff39464a,5));
        android.widget.LinearLayout.LayoutParams p=new android.widget.LinearLayout.LayoutParams(-1,-2);p.topMargin=menuDp(4);root.addView(v,p);v.setOnClickListener(w->action.run());
    }
    private final class Hud extends android.view.View{
        final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);final RectF rect=new RectF();
        final Typeface textTypeface=Typeface.create("sans-serif-medium",Typeface.NORMAL);
        final int[] mapParents={-1,0,1,2,3,4,5,6,3,8},mapSigns={-1,1};
        final float density=getResources().getDisplayMetrics().density;
        int moveId=-1,lookId=-1,sprintId=-1,heightId=-1,heightUpId=-1,heightDownId=-1;
        float moveX,moveY,lookX,lookY,px,py,joyX,joyY,heightMotion,heightY;
        int hornId=-1;
        boolean third=true,sprinting=false,carMode=false,nearCar=false,toggleCar=false;
        int rearId=-1;
        int leftId=-1,rightId=-1,gasId=-1,brakeId=-1,crouchId=-1,handId=-1,fuelId=-1;
        boolean crouching=false,jumpPulse=false,handbrake=false,refueling=false;
        final Paint weatherPaint=new Paint(Paint.ANTI_ALIAS_FLAG);
        final RectF mapBounds=new RectF();
        final Path mapClip=new Path(), mapArrow=new Path(), mapRoute=new Path();
        final float[][] mapBuildings={{-38,17,-14,29},{14,16,40,28},{-39,-40,-15,-28},{15,-41,38,-27},{-40,-6,-24,4},{-56.5f,-69,-39.5f,-61},{-32.5f,-69,-15.5f,-61},{15.5f,-69,32.5f,-61},{39.5f,-69,56.5f,-61}};
        int cachedSpeed=Integer.MIN_VALUE;
        String speedLabel="";
        int cachedBalanceBits;
        String balanceLabel;
        String balanceText(){int bits=Float.floatToIntBits(gameState[47]);if(balanceLabel==null||bits!=cachedBalanceBits){cachedBalanceBits=bits;balanceLabel=String.format(Locale.ROOT,"%,.0f ₽",gameState[47]);}return balanceLabel;}
        String speedText(){int speed=Math.round(gameState[16]);if(speed!=cachedSpeed){cachedSpeed=speed;speedLabel=String.format(Locale.ROOT,"%d км/ч",speed);}return speedLabel;}
        final float[] particles=new float[180];
        float weatherT=0;
        {java.util.Random r=new java.util.Random(43);for(int i=0;i<particles.length;i++)particles[i]=r.nextFloat();}
        void weatherLayer(Canvas c,float w,float h){
            weatherT+=1f/60f;
            if(gameState[48]>0)return;
            if(weather==3){c.drawColor(nightVisible?0x17070d19:0x326e7b80);return;}
            if(weather!=1&&weather!=2)return;
            if(weather==1)c.drawColor(0x162a3d48);
            weatherPaint.setColor(nightVisible?0xff697889:weather==1?0x779bb0bc:0xcce7eef1);
            weatherPaint.setAlpha((int)((weather==1?119:204)*weatherBlend));
            weatherPaint.setStrokeWidth(dp(1));
            int count=75*Math.max(0,Math.min(4,graphicsOption("particles",1)))/4;
            for(int i=0;i<count;i++){
                float speed=weather==1?(.72f+particles[i+75]*.55f):(.11f+particles[i+75]*.16f);
                float y=((particles[i+75]+weatherT*speed)%1f)*h;
                float x=((particles[i]+weatherT*(weather==1?.12f:.035f))%1f)*w;
                if(weather==1)c.drawLine(x,y,x-dp(4),y+dp(13),weatherPaint);
                else c.drawCircle(x,y,dp(1+particles[i]*2),weatherPaint);
            }
        }
        void toggleIndicator(int mode){
            nativeCheat(nativeGame,7,mode);invalidate();
        }
        void smallIndicator(Canvas c,float x,float y,String label,boolean on){
            p.setColor(on?0xeed68124:0xb9182024);c.drawCircle(x,y,dp(22),p);
            txt(c,label,x,y+dp(5),15,Color.WHITE,Paint.Align.CENTER);
        }
        void speechBubble(Canvas canvas,float w,float h){
            if(speechRemaining<=0 || spokenActor<0 || gameState[48]!=0)return;
            int id=spokenActor;float x,z,y=2.35f;
            if(id<4){x=npcX[id];z=npcZ[id];}
            else if(id==4){x=gameState[64];z=gameState[65];}
            else if(id==5){x=gameState[182];z=gameState[183];}
            else if(id==6){x=gameState[327];z=gameState[328];}
            else if(id==7){x=gameState[693];z=gameState[694];}
            else if(id>=8&&id<=10){int k=267+(id-8)*6;x=gameState[k];z=gameState[k+1];y=2.05f;}
            else if(id>=11&&id<=13){int k=192+(id-11)*3;x=gameState[k];z=gameState[k+1];y=2.05f;}
            else if(id>=14&&id<20){int k=528+(id-14)*7;x=gameState[k+1];z=gameState[k+2];}
            else return;
            if(x< -900)return;
            y+=groundHeight(x,z);
            double ex=freeCam?freeX:gameState[5],ey=freeCam?freeY:gameState[6],ez=freeCam?freeZ:gameState[7];
            double fx=freeCam?Math.sin(freeYaw)*Math.cos(freePitch):gameState[8]-ex;
            double fy=freeCam?Math.sin(freePitch):gameState[9]-ey;
            double fz=freeCam?-Math.cos(freeYaw)*Math.cos(freePitch):gameState[10]-ez;
            double fl=Math.sqrt(fx*fx+fy*fy+fz*fz);if(fl<.01)return;
            fx/=fl;fy/=fl;fz/=fl;double rl=Math.hypot(fx,fz);if(rl<.01)return;
            double rx=-fz/rl,rz=fx/rl,ux=-rz*fy,uy=rz*fx-rx*fz,uz=rx*fy;
            double dx=x-ex,dy=y-ey,dz=z-ez,depth=dx*fx+dy*fy+dz*fz;
            if(depth<.6||depth>22)return;
            double scale=h/(2*Math.tan(Math.toRadians(29)));
            float sx=(float)(w/2+scale*(dx*rx+dz*rz)/depth);
            float sy=(float)(h/2-scale*(dx*ux+dy*uy+dz*uz)/depth);
            if(sx<0||sx>w||sy<dp(22)||sy>h)return;
            float bw=dp(12),bh=dp(8);
            p.setStyle(Paint.Style.FILL);p.setColor(0xeef2f3ef);
            canvas.drawRoundRect(sx-bw,sy-bh*2,sx+bw,sy,dp(4),dp(4),p);
            android.graphics.Path tail=new android.graphics.Path();
            tail.moveTo(sx-dp(4),sy-dp(1));tail.lineTo(sx,sy+dp(4));tail.lineTo(sx+dp(3),sy-dp(1));tail.close();
            canvas.drawPath(tail,p);
            for(int i=0;i<3;i++){
                p.setColor(((int)(speechAge*3)%3)==i?0xff41665c:0xff74827d);
                canvas.drawCircle(sx+dp((i-1)*5),sy-bh,dp(1.5f),p);
            }
        }
        String officerState(int state){
            return state==1?"ПОСТ":state==3?"ОСТАНОВКА":state==4?"ВОЗВРАЩАЕТСЯ":"ПАТРУЛЬ";
        }
        android.graphics.PointF debugPoint(float x,float y,float z,float w,float h){
            double ex=freeCam?freeX:gameState[5],ey=freeCam?freeY:gameState[6],ez=freeCam?freeZ:gameState[7];
            double fx=freeCam?Math.sin(freeYaw)*Math.cos(freePitch):gameState[8]-ex;
            double fy=freeCam?Math.sin(freePitch):gameState[9]-ey;
            double fz=freeCam?-Math.cos(freeYaw)*Math.cos(freePitch):gameState[10]-ez;
            double fl=Math.sqrt(fx*fx+fy*fy+fz*fz);if(fl<.01)return null;
            fx/=fl;fy/=fl;fz/=fl;double rl=Math.hypot(fx,fz);if(rl<.01)return null;
            double rx=-fz/rl,rz=fx/rl,ux=-rz*fy,uy=rz*fx-rx*fz,uz=rx*fy;
            double dx=x-ex,dy=y-ey,dz=z-ez,depth=dx*fx+dy*fy+dz*fz;
            if(depth<.5 || Math.sqrt(dx*dx+dy*dy+dz*dz)>worldDebug.distance)return null;
            double scale=h/(2*Math.tan(Math.toRadians(29)));
            return new android.graphics.PointF((float)(w/2+scale*(dx*rx+dz*rz)/depth),
                (float)(h/2-scale*(dx*ux+dy*uy+dz*uz)/depth));
        }
        void debugLine(Canvas c,float x,float z,float x2,float z2,int color,float w,float h){
            android.graphics.PointF a=debugPoint(x,groundHeight(x,z)+.20f,z,w,h),
                b=debugPoint(x2,groundHeight(x2,z2)+.20f,z2,w,h);
            if(a==null||b==null)return;
            p.setColor(color);p.setStrokeWidth(dp(1.5f));c.drawLine(a.x,a.y,b.x,b.y,p);
        }
        void debugDirection(Canvas c,float x,float z,float nx,float nz,int color,float w,float h){
            float dx=nx-x,dz=nz-z,len=(float)Math.hypot(dx,dz);
            if(len<.1f)return;
            dx/=len;dz/=len;
            float size=Math.min(.65f,len*.4f);
            debugLine(c,nx,nz,nx-dx*size-dz*size*.55f,nz-dz*size+dx*size*.55f,color,w,h);
            debugLine(c,nx,nz,nx-dx*size+dz*size*.55f,nz-dz*size-dx*size*.55f,color,w,h);
        }
        void drawWorldDebug(Canvas c,float w,float h){
            if(!worldDebug.options[0] || gameState[48]!=0)return;
            float[] f=worldDebug.frame;
            float best=dp(48);int selected=-1,labels=0;
            float[][] occupied=new float[WorldDebug.ACTORS][4];
            for(int i=0;i<Math.min(WorldDebug.ACTORS,(int)f[0]);i++){
                int k=1+i*WorldDebug.STRIDE,type=(int)f[k+1];
                if((type==1||type==2)&&!worldDebug.options[3] || type==3&&!worldDebug.options[4] ||
                   (type==4||type==5)&&!worldDebug.options[5])continue;
                int color=type==1||type==2||type==5?0xff459cff:type==3?0xffffcc39:type==4?0xffa0a0a0:0xff56df68;
                int routeOption=type==1||type==2||type==5?13:type==3?14:type==4?15:12;
                if(worldDebug.options[6] && worldDebug.options[routeOption]){
                    for(int j=1;j<Math.min(4,(int)f[k+12]);j++)
                        debugLine(c,f[k+13+2*(j-1)],f[k+14+2*(j-1)],f[k+13+2*j],f[k+14+2*j],color,w,h);
                    int next=(int)f[k+12]>1?k+15:-1;
                    if(next>=0){
                        debugDirection(c,f[k+13],f[k+14],f[next],f[next+1],color,w,h);
                        debugLine(c,f[next]-.3f,f[next+1],f[next]+.3f,f[next+1],Color.WHITE,w,h);
                    }
                    int reason=(int)f[k+22];
                    if(reason>=2 && reason!=3 && f[k+12]>=2)
                        debugLine(c,f[k+2],f[k+3],f[k+13+2],f[k+14+2],0xffff4444,w,h);
                }
                boolean vehicle=WorldDebugLabels.vehicle(type);
                float floor=groundHeight(f[k+2],f[k+3]);
                android.graphics.PointF at=debugPoint(f[k+2],floor+(vehicle?1.5f:2.1f),f[k+3],w,h);
                if(at==null)continue;
                android.graphics.PointF center=debugPoint(f[k+2],floor+(vehicle?.8f:1.05f),f[k+3],w,h);
                float cross=center==null?Float.MAX_VALUE:(float)Math.hypot(center.x-w/2,center.y-h/2);
                if(cross<best){best=cross;selected=k;}
                String label="";
                if(worldDebug.options[1])label=(type==1?"ДПС":type==2?"ОХРАНА":type==3?"ТАКСИ":type==5?"ДПС АВТО":type==4?"АВТО":"NPC")+" №"+(int)f[k];
                if(worldDebug.options[2])label+=(label.isEmpty()?"":" · ")+debugState(type,(int)f[k+6]);
                if(worldDebug.options[9] && f[k+10]>3 && (int)f[k+22]>=2 && (int)f[k+22]!=3)label+=" · "+(int)f[k+10]+"с";
                if(label.isEmpty())continue;
                p.setTextAlign(Paint.Align.CENTER);p.setTextSize(dp(12));p.setColor(color);
                float half=p.measureText(label)/2+dp(3),line=dp(16),sy=at.y;
                boolean placed=false;
                for(int lane=0;lane<7;lane++){
                    float y=at.y-lane*line,left=at.x-half,right=at.x+half;
                    if(left<0||right>w||y<line||y>h)continue;
                    if(worldDebug.options[16] && right>w/2-dp(130) && left<w/2+dp(130) && y>h/2+dp(15) && y<h/2+dp(95))continue;
                    boolean overlap=false;
                    for(int j=0;j<labels;j++){float[] r=occupied[j];
                        if(left<r[2]&&right>r[0]&&y-line<r[3]&&y>r[1]){overlap=true;break;}}
                    if(!overlap){sy=y;occupied[labels++]=new float[]{left,y-line,right,y};placed=true;break;}
                }
                if(placed){
                    if(sy!=at.y)c.drawLine(at.x,at.y,at.x,sy,p);
                    p.setShadowLayer(dp(3),0,1,Color.BLACK);c.drawText(label,at.x,sy,p);p.clearShadowLayer();
                }
            }
            if(selected>=0 && worldDebug.options[16]){
                int k=selected;
                String info="№"+(int)f[k]+"  "+debugState((int)f[k+1],(int)f[k+6]);
                txt(c,info,w/2,h/2+dp(28),13,Color.WHITE,Paint.Align.CENTER);
                txt(c,f[k+12]>=2?String.format(Locale.ROOT,"Цель %.1f, %.1f",f[k+8],f[k+9]):"Нет активного маршрута",
                    w/2,h/2+dp(62),12,Color.WHITE,Paint.Align.CENTER);
                txt(c,String.format(Locale.ROOT,"%.1f км/ч · авто %d · задержка %.1f с · попытки %d",
                    f[k+5]*3.6f,(int)f[k+7],f[k+10],(int)f[k+11]),
                    w/2,h/2+dp(46),12,Color.WHITE,Paint.Align.CENTER);
                if(worldDebug.options[8] && f[k+5]<.1f)
                    txt(c,debugStopReason((int)f[k+22]),w/2,h/2+dp(78),12,Color.WHITE,Paint.Align.CENTER);
            }
            if(worldDebug.options[7]){
                int start=WorldDebug.BOX_START;
                for(int i=0;i<Math.min(256,(int)f[start]);i++){
                    int k=start+1+i*8;float x=f[k],z=f[k+1],a=f[k+2],b=f[k+3],ang=f[k+4];
                    int color=f[k+5]==1?0x8855ddff:f[k+5]==2?0x8855ff77:f[k+5]==3?0x88ffdd44:0x88ff4444;
                    float co=(float)Math.cos(ang),si=(float)Math.sin(ang);
                    float[] xx={-a,a,a,-a},zz={-b,-b,b,b};
                    android.graphics.PointF[] corners=new android.graphics.PointF[8];
                    float cy=f[k+6],hy=f[k+7];
                    for(int j=0;j<8;j++){
                        int n=j%4;
                        corners[j]=debugPoint(x+co*xx[n]-si*zz[n],cy+(j<4?-hy:hy),
                            z+si*xx[n]+co*zz[n],w,h);
                    }
                    p.setColor(color);p.setStrokeWidth(dp(1));
                    for(int j=0;j<4;j++){
                        int n=(j+1)%4;
                        for(int layer=0;layer<=4;layer+=4){
                            android.graphics.PointF u=corners[layer+j],v=corners[layer+n];
                            if(u!=null&&v!=null)c.drawLine(u.x,u.y,v.x,v.y,p);
                        }
                        android.graphics.PointF u=corners[j],v=corners[j+4];
                        if(u!=null&&v!=null)c.drawLine(u.x,u.y,v.x,v.y,p);
                    }
                }
            }
        }
        String debugStopReason(int reason){
            return WorldDebugLabels.reason(reason);
        }
        String debugState(int type,int state){
            return WorldDebugLabels.state(state);
        }
        void worldLabel(Canvas c,float x,float y,float z,String label,float w,float h){
            if(gameState[48]!=0)return;
            double ex=freeCam?freeX:gameState[5],ey=freeCam?freeY:gameState[6],ez=freeCam?freeZ:gameState[7];
            double fx=freeCam?Math.sin(freeYaw)*Math.cos(freePitch):gameState[8]-ex;
            double fy=freeCam?Math.sin(freePitch):gameState[9]-ey;
            double fz=freeCam?-Math.cos(freeYaw)*Math.cos(freePitch):gameState[10]-ez;
            double fl=Math.sqrt(fx*fx+fy*fy+fz*fz);if(fl<.01)return;
            fx/=fl;fy/=fl;fz/=fl;
            double rl=Math.hypot(fx,fz);if(rl<.01)return;
            double rx=-fz/rl,rz=fx/rl,ux=-rz*fy,uy=rz*fx-rx*fz,uz=rx*fy;
            double dx=x-ex,dy=y-ey,dz=z-ez,depth=dx*fx+dy*fy+dz*fz;
            if(depth<.5||depth>28||Math.sqrt(dx*dx+dy*dy+dz*dz)>28)return;
            double scale=h/(2*Math.tan(Math.toRadians(29)));
            float sx=(float)(w/2+scale*(dx*rx+dz*rz)/depth);
            float sy=(float)(h/2-scale*(dx*ux+dy*uy+dz*uz)/depth);
            if(sx<0||sx>w||sy<0||sy>h)return;
            p.setTypeface(Typeface.create("sans-serif",Typeface.BOLD));
            p.setTextAlign(Paint.Align.CENTER);p.setTextSize(dp(15));p.setColor(0xffed3535);
            p.setShadowLayer(dp(3),0,dp(1),Color.BLACK);c.drawText(label,sx,sy,p);p.clearShadowLayer();
        }
        int moneyHoldId=-1;
        long moneyDownAt=0,lastMoneyTap=0;
        void cancelMoneyHold(){moneyHoldId=-1;moneyDownAt=0;lastMoneyTap=0;}
        boolean moneyHit(float x,float y,float w){
            return x>=w-dp(285)&&x<=w-dp(149)&&y>=dp(59)&&y<=dp(88);
        }
        void driveAxes(){moveX=(rightId>=0?1:0)-(leftId>=0?1:0);moveY=(gasId>=0?1:0)-(brakeId>=0?1:0);}
        void driveButton(Canvas c,float x,float y,String label,boolean held){
            p.setColor(held?0xdd739a83:0xb9182024);c.drawCircle(x,y,dp(carMode?36:32),p);
            txt(c,label,x,y+dp(5),12,Color.WHITE,Paint.Align.CENTER);
        }
        void doorButton(Canvas c,float x,float y,boolean open){
            p.setColor(open?0xdd739a83:0xb9182024);c.drawCircle(x,y,dp(35),p);
            p.setColor(Color.WHITE);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(dp(2.5f));
            float shift=open?dp(6):0;
            rect.set(x-dp(8)+shift,y-dp(15),x+dp(8)+shift,y+dp(3));
            c.drawArc(rect,180,180,false,p);
            if(!open)c.drawLine(x-dp(8),y-dp(6),x-dp(8),y+dp(1),p);
            p.setStyle(Paint.Style.FILL);rect.set(x-dp(11),y-dp(2),x+dp(11),y+dp(14));
            c.drawRoundRect(rect,dp(3),dp(3),p);
            p.setColor(0xff34433d);c.drawCircle(x,y+dp(5),dp(2),p);
        }
        void cameraButton(Canvas c,float x,float y,boolean translucent){
            round(c,x-dp(20),y-dp(20),x+dp(20),y+dp(20),dp(8),translucent?0x80182024:0xBB182024);
            p.setColor(translucent?0x80ffffff:Color.WHITE);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(dp(2));
            float r=dp(10),q=dp(4);
            for(int sx=-1;sx<=1;sx+=2)for(int sy=-1;sy<=1;sy+=2){
                c.drawLine(x+sx*r,y+sy*r,x+sx*(r-q),y+sy*r,p);
                c.drawLine(x+sx*r,y+sy*r,x+sx*r,y+sy*(r-q),p);
            }
            p.setStyle(Paint.Style.FILL);c.drawCircle(x,y,dp(2.3f),p);
        }
        void heightButton(Canvas c,float x,float y,boolean up,boolean held){
            p.setStyle(Paint.Style.FILL);p.setColor(held?0x80739a83:0x80182024);c.drawCircle(x,y,dp(32),p);
            p.setColor(0x80ffffff);p.setStrokeWidth(dp(4));p.setStrokeCap(Paint.Cap.ROUND);
            float d=up?1f:-1f;
            c.drawLine(x-dp(10),y+d*dp(3),x,y-d*dp(8),p);
            c.drawLine(x,y-d*dp(8),x+dp(10),y+d*dp(3),p);
            c.drawLine(x,y-d*dp(7),x,y+d*dp(11),p);
            p.setStrokeCap(Paint.Cap.BUTT);
        }
        void teleportButton(Canvas c,float x,float y){
            p.setStyle(Paint.Style.FILL);p.setColor(0x80c62c37);c.drawCircle(x,y,dp(32),p);
            p.setColor(0x80ffffff);
            android.graphics.Path pin=new android.graphics.Path();
            pin.moveTo(x-dp(10),y-dp(3));pin.lineTo(x,y+dp(13));pin.lineTo(x+dp(10),y-dp(3));pin.close();
            c.drawPath(pin,p);c.drawCircle(x,y-dp(5),dp(10),p);
            p.setColor(0x80c62c37);c.drawCircle(x,y-dp(5),dp(3.5f),p);
            txt(c,"Переместиться сюда",x-dp(39),y+dp(4),12,0x80ffffff,Paint.Align.RIGHT);
        }
        void grabButton(Canvas c,float x,float y){
            p.setStyle(Paint.Style.FILL);p.setColor(holdingObject?0x80739a83:0x80222b30);c.drawCircle(x,y,dp(32),p);
            p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(dp(2.4f));p.setStrokeCap(Paint.Cap.ROUND);p.setStrokeJoin(Paint.Join.ROUND);p.setColor(0x80ffffff);
            android.graphics.Path hand=new android.graphics.Path();
            hand.moveTo(x-dp(10),y+dp(2));hand.lineTo(x-dp(6),y+dp(10));
            hand.lineTo(x+dp(6),y+dp(10));hand.lineTo(x+dp(10),y-dp(1));
            hand.lineTo(x+dp(7),y-dp(4));hand.lineTo(x+dp(4),y-dp(1));
            hand.lineTo(x+dp(4),y-dp(11));hand.lineTo(x+dp(1),y-dp(12));
            hand.lineTo(x-dp(1),y-dp(2));hand.lineTo(x-dp(5),y-dp(8));
            hand.lineTo(x-dp(8),y-dp(6));hand.lineTo(x-dp(6),y+dp(1));
            hand.lineTo(x-dp(10),y-dp(2));hand.close();c.drawPath(hand,p);
            p.setStyle(Paint.Style.FILL);p.setStrokeCap(Paint.Cap.BUTT);
            txt(c,holdingObject?"Отпустить":"Захват",x-dp(39),y+dp(4),12,0x80ffffff,Paint.Align.RIGHT);
        }
        void freeControls(Canvas c,float w,float h){
            float x=moveId!=-1?joyX:dp(83),y=moveId!=-1?joyY:h-dp(82),r=dp(49);
            p.setStyle(Paint.Style.FILL);p.setColor(0x80222b30);c.drawCircle(x,y,r,p);
            p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(dp(1.5f));p.setColor(0x80dde7e5);c.drawCircle(x,y,r,p);
            p.setStyle(Paint.Style.FILL);p.setColor(0x80e1e9e9);
            c.drawCircle(x+moveX*r*.70f,y-moveY*r*.70f,dp(22),p);
            x=w-dp(50);y=h-dp(150);
            p.setColor(freeFast?0x80739a83:0x80182024);c.drawCircle(x,y,dp(32),p);
            p.setColor(0x80ffffff);p.setStrokeWidth(dp(2.8f));p.setStrokeCap(Paint.Cap.ROUND);
            for(int k=0;k<2;k++){
                float cy=y+dp(7-k*9);
                c.drawLine(x-dp(8),cy,x,cy-dp(7),p);
                c.drawLine(x,cy-dp(7),x+dp(8),cy,p);
            }
            p.setStrokeCap(Paint.Cap.BUTT);
            heightButton(c,w-dp(50),h-dp(225),true,heightUpId!=-1);
            heightButton(c,w-dp(50),h-dp(75),false,heightDownId!=-1);
            grabButton(c,w-dp(50),h-dp(375));
            teleportButton(c,w-dp(50),h-dp(300));
            cameraButton(c,w-dp(177),dp(33),true);
            p.setColor(0x80ffffff);c.drawCircle(w/2,h/2,dp(1.7f),p);
            if(saveMessageTime>0)txt(c,saveMessage,w/2,dp(85),12,0x80ffffff,Paint.Align.CENTER);
        }
        void freeTouch(MotionEvent e,int action,int id,float x,float y,float w,float h){
            if(action==MotionEvent.ACTION_DOWN||action==MotionEvent.ACTION_POINTER_DOWN){
                if(Math.abs(x-(w-dp(177)))<dp(22)&&Math.abs(y-dp(33))<dp(22)){toggleFreeCamera();return;}
                if(Math.hypot(x-(w-dp(50)),y-(h-dp(375)))<dp(35)){grabObject();return;}
                if(Math.hypot(x-(w-dp(50)),y-(h-dp(300)))<dp(35)){startTeleport();return;}
                if(Math.hypot(x-(w-dp(50)),y-(h-dp(225)))<dp(35)){heightUpId=id;return;}
                if(Math.hypot(x-(w-dp(50)),y-(h-dp(75)))<dp(35)){heightDownId=id;return;}
                if(Math.hypot(x-(w-dp(50)),y-(h-dp(150)))<dp(35)){freeFast=!freeFast;return;}
                if(x<w*.44f&&y>h*.25f&&moveId==-1){
                    moveId=id;joyX=x;joyY=y;updateMove(x,y);
                }else if(lookId==-1){lookId=id;px=x;py=y;}
            }else if(action==MotionEvent.ACTION_MOVE){
                int a=e.findPointerIndex(moveId);if(a>=0)updateMove(e.getX(a),e.getY(a));
                a=e.findPointerIndex(lookId);
                if(a>=0){
                    float nx=e.getX(a),ny=e.getY(a);lookX+=(nx-px)/density;lookY+=(ny-py)/density;px=nx;py=ny;
                }
            }else if(action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_POINTER_UP){
                if(id==moveId){moveId=-1;moveX=moveY=0;}
                if(id==lookId)lookId=-1;
                if(id==heightUpId)heightUpId=-1;
                if(id==heightDownId)heightDownId=-1;
            }else if(action==MotionEvent.ACTION_CANCEL)reset();
        }
        float actionCenter(float w){return carMode?w/2-dp(110):w/2;}
        float dp(float v){return v*density;}
        Hud(){super(MainActivity.this);setClickable(true);setFocusable(true);}
        void reset(){cancelMoneyHold();rearId=-1;hornId=-1;stopHorn();fireHeld=false;fireId=-1;moveId=lookId=sprintId=heightId=heightUpId=heightDownId=leftId=rightId=gasId=brakeId=crouchId=handId=fuelId=-1;moveX=moveY=lookX=lookY=heightMotion=0;sprinting=crouching=handbrake=refueling=jumpPulse=false;toggleCar=false;invalidate();}
        void round(Canvas c,float l,float t,float r,float b,float radius,int color){p.setColor(color);rect.set(l,t,r,b);c.drawRoundRect(rect,radius,radius,p);}
        void txt(Canvas c,String s,float x,float y,float size,int color,Paint.Align a){p.setColor(color);p.setTextSize(dp(size));p.setTypeface(textTypeface);p.setTextAlign(a);c.drawText(s,x,y,p);}
        @Override protected void onDraw(Canvas c){
            super.onDraw(c);float w=getWidth(),h=getHeight(),rad=dp(49);
            if(teleportTime>=0){
                float flash=Math.max(0,1-Math.abs(teleportTime-TELEPORT_CUT)/.08f);
                flash=Math.max(flash,Math.max(0,1-Math.abs(teleportTime-TELEPORT_SECOND_CUT)/.07f));
                flash=Math.max(flash,Math.max(0,1-Math.abs(teleportTime-TELEPORT_THIRD_CUT)/.07f));
                if(flash>0)c.drawColor(((int)(150*flash)<<24)|0x00ffffff);
                return;
            }
            drawWorldDebug(c,w,h);
            if(worldDebug.options[0] && debugCoordinates){
                String coords=String.format(java.util.Locale.US,"%s  X: %.1f  Y: %.1f  Z: %.1f",
                    freeCam?"CAM":"PLAYER",freeCam?freeX:gameState[0],freeCam?freeY:gameState[24],freeCam?freeZ:gameState[1]);
                round(c,w/2-dp(145),dp(8),w/2+dp(145),dp(30),dp(5),0xaa101010);
                txt(c,coords,w/2,dp(23),12,0xffffffff,Paint.Align.CENTER);
            }
            if(gameState[48]==0 && gameState[745]>=2 && gameState[745]<=3)
                worldLabel(c,gameState[755],2.2f,gameState[756],"ПАССАЖИР",w,h);
            if(gameState[713]>0){
                String state=officerState((int)gameState[713]);
                if(gameState[64]>-900)worldLabel(c,gameState[64],2.15f,gameState[65],state,w,h);
                else worldLabel(c,gameState[20],2.25f,gameState[21],state,w,h);
            }
            if(gameState[48]==0)worldLabel(c,gameState[182],2.15f,gameState[183],"ПОСТ",w,h);
            if(gameState[714]>0){
                String state=officerState((int)gameState[714]);
                if(gameState[330]>.5f)worldLabel(c,gameState[327],2.15f,gameState[328],state,w,h);
                else worldLabel(c,gameState[321],2.25f,gameState[322],state,w,h);
            }
            if(gameState[48]==0)worldLabel(c,gameState[693],2.15f,gameState[694],
                gameState[715]==5?"ОГЛУШЁН":gameState[715]==3?"ПРОВЕРКА":gameState[715]==4?"ВОЗВРАЩАЕТСЯ":"ПОСТ",w,h);
            for(int i=0;i<6;i++)if(gameState[400+i]>.5f){
                int k=i<3?267+i*6:192+(i-3)*3;
                worldLabel(c,gameState[k],2.25f,gameState[k+1],"ОСТАНОВЛЕН",w,h);
            }

            speechBubble(c,w,h);
            if(gameState[48]==0)weatherLayer(c,w,h);
            if(freeCam){freeControls(c,w,h);return;}
            float baseX=dp(83),baseY=h-dp(82);
            if(!carMode){
            if(moveId!=-1){baseX=joyX;baseY=joyY;}
            p.setStyle(Paint.Style.FILL);p.setColor(0x30222b30);c.drawCircle(baseX,baseY,rad,p);
            p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(dp(1.5f));p.setColor(0x88dde7e5);c.drawCircle(baseX,baseY,rad,p);
            p.setStyle(Paint.Style.FILL);p.setColor(0xbbe1e9e9);c.drawCircle(baseX+moveX*rad*.70f,baseY-moveY*rad*.70f,dp(22),p);
            }
            round(c,dp(16),dp(13),dp(147),dp(59),dp(9),0xBB182024);
            txt(c,"СВОЙ РАЙОН",dp(27),dp(33),12,0xFFF0F2EF,Paint.Align.LEFT);
            txt(c,"OPENGL • "+fps+" FPS"+(extendedMonitor?performanceExtra:""),dp(27),dp(49),9,0xFFBCD2C7,Paint.Align.LEFT);
            for(int i=0;i<6;i++){
                float sx=dp(27+i*22),sy=dp(78);
                txt(c,"★",sx,sy,19,0xff53605d,Paint.Align.CENTER);
                int units=Math.max(0,Math.min(2,(int)gameState[19]-i*2));
                if(units>0){c.save();if(units==1)c.clipRect(sx-dp(12),sy-dp(22),sx,sy+dp(3));
                    int alpha=gameState[61]<=0?255:(int)(150+105*Math.cos(gameState[61]*5.2f));
                    txt(c,"★",sx,sy,19,(alpha<<24)|0x00ffd66b,Paint.Align.CENTER);c.restore();}
            }
            drawMap(c,dp(16),dp(92),dp(128),false);
            if(gameState[48]==0){
                round(c,dp(152),dp(92),dp(250),dp(128),dp(7),0xe035393b);
                txt(c,gameState[759]>.5f?"ТАКСИ • СМЕНА":gameState[744]>0?"ТАКСИ • ПОЕЗДКА":"ТАКСИ",
                    dp(201),dp(115),11,0xffffda70,Paint.Align.CENTER);
                if(gameState[744]>0 || gameState[759]>.5f){
                    String status=gameState[744]>0?(gameState[744]==1?"ПОДАЧА":gameState[744]==2?"НА МЕСТЕ":
                        "В ПУТИ • "+Math.round(gameState[746])+" ₽"):
                        gameState[745]==1?"НОВЫЙ ЗАКАЗ":gameState[745]>=2?"ЗАКАЗ":"СВОБОДЕН";
                    round(c,dp(152),dp(131),dp(250),dp(153),dp(5),0xd52b3540);
                    txt(c,status,dp(201),dp(146),10,Color.WHITE,Paint.Align.CENTER);
                }
            }
            round(c,w-dp(285),dp(59),w-dp(149),dp(88),dp(5),0xd9222925);
            txt(c,balanceText(),w-dp(158),dp(80),18,0xff83e582,Paint.Align.RIGHT);
            if(gameState[185]>0 && gameState[23]<.5f){
                round(c,dp(16),dp(222),dp(220),dp(248),dp(6),0xc52b3540);
                txt(c,"ПОКИНЬТЕ ПАРКОВКУ • "+(int)Math.ceil(gameState[185])+" с",dp(25),dp(239),10,Color.WHITE,Paint.Align.LEFT);
            }
            if(gameState[23]>.5f){
                if(policeNoticeAge<3){
                    round(c,w/2-dp(155),dp(112),w/2+dp(155),dp(150),dp(8),0xd52b3540);
                    txt(c,policeNotice(),w/2,dp(137),12,Color.WHITE,Paint.Align.CENTER);
                }else{
                    round(c,dp(16),dp(222),dp(190),dp(248),dp(6),0xc52b3540);
                    txt(c,policeNotice(),dp(25),dp(239),10,Color.WHITE,Paint.Align.LEFT);
                }
            }
            float bx=w-dp(231),by=dp(33);
            round(c,bx-dp(22),by-dp(20),bx+dp(22),by+dp(20),dp(8),0xBB182024);
            round(c,bx-dp(10),by-dp(9),bx+dp(10),by+dp(13),dp(4),Color.WHITE);
            round(c,bx-dp(5),by-dp(14),bx+dp(5),by-dp(7),dp(3),Color.WHITE);
            round(c,bx-dp(7),by+dp(3),bx+dp(7),by+dp(10),dp(2),0xff354047);
            cameraButton(c,w-dp(177),by,false);
            float x=w-dp(16); round(c,x-dp(55),dp(13),x,dp(54),dp(8),0xBB182024);
            txt(c,"≡",x-dp(27.5f),dp(41),23,Color.WHITE,Paint.Align.CENTER);
            round(c,x-dp(126),dp(13),x-dp(64),dp(54),dp(8),0xBB182024);
            txt(c,third?"3-е":"1-е",x-dp(95),dp(38),16,Color.WHITE,Paint.Align.CENTER);
            round(c,w/2-dp(48),dp(58),w/2+dp(48),dp(85),dp(7),rearId!=-1?0xdd63856c:0xcc233c34);
            txt(c,"НАЗАД",w/2,dp(77),11,Color.WHITE,Paint.Align.CENTER);
            if(gameState[49]>0||gameState[130]>0||gameState[131]>0||nearChiefKeys()||nearLocker()||nearUniform()||nearDpsId()||nearBaton()){
                float ax=actionCenter(w);
                round(c,ax-dp(72),dp(91),ax+dp(72),dp(131),dp(9),0xcc293c33);
                txt(c,interactionLabel(),ax,dp(117),12,Color.WHITE,Paint.Align.CENTER);
            }
            if(conversationTarget()>=0){int top=talkButtonTop();round(c,w/2-dp(72),dp(top),w/2+dp(72),dp(top+36),dp(8),0x99293c33);txt(c,"Поговорить",w/2,dp(top+23),12,Color.WHITE,Paint.Align.CENTER);}
            txt(c,gameClock(),w-dp(265),dp(38),14,Color.WHITE,Paint.Align.RIGHT);
            if(arrestPending)txt(c,"ЗАДЕРЖАНИЕ • НАРУЧНИКИ",w/2,dp(100),14,Color.WHITE,Paint.Align.CENTER);
            if(gameState[48]==5 && gameState[63]>0)txt(c,"Камера откроется через "+(int)Math.ceil(gameState[63])+" с",w/2,dp(120),14,Color.WHITE,Paint.Align.CENTER);
            if(gameState[48]==5 && gameState[63]<=0 && gameState[89]>.5f)txt(c,gameState[135]>.5f?"МУСОР: "+Integer.bitCount((int)gameState[136])+"/10": "Штраф или общественные работы",w/2,dp(151),13,Color.WHITE,Paint.Align.CENTER);
            if(talkRemaining>0&&!npcSubtitle.isEmpty()){round(c,w/2-dp(150),h-dp(79),w/2+dp(150),h-dp(52),dp(5),0xaa101010);txt(c,npcSubtitle,w/2,h-dp(61),12,Color.WHITE,Paint.Align.CENTER);}
            if(saveMessageTime>0)txt(c,saveMessage,w/2,h-dp(110),13,Color.WHITE,Paint.Align.CENTER);
            if(gameState[25]>.5f){
                float ax=actionCenter(w);
                round(c,ax-dp(58),dp(91),ax+dp(58),dp(131),dp(9),refueling?0xdd63856c:0xcc233c34);
                txt(c,"ТОПЛИВО",ax,dp(117),12,Color.WHITE,Paint.Align.CENTER);
            }
            if(carMode||nearCar){
                round(c,w/2-dp(48),dp(13),w/2+dp(48),dp(54),dp(8),0xCF233C34);
                String[] seatLabels={"СЕСТЬ ЗА РУЛЬ","СЕСТЬ СПРАВА","СЗАДИ СЛЕВА","СЗАДИ СПРАВА"};
                int seat=(int)gameState[710];
                String label=carMode?"ВЫЙТИ":gameState[751]>.5f?"СЕСТЬ ПАССАЖИРОМ":seat>=0&&seat<4?seatLabels[seat]:"СЕСТЬ";
                txt(c,label,w/2,dp(38),gameState[751]>.5f?9:11,Color.WHITE,Paint.Align.CENTER);
            }
            if(carMode && gameState[381]<.5f){
                float sy=h-dp(66);
                doorButton(c,w-dp(137),h-dp(218),gameState[241]<.5f);
                driveButton(c,w-dp(128),dp(118),"ГУДОК",hornId>=0);
                if(((int)gameState[28]>=6&&(int)gameState[28]<=8)||(int)gameState[28]==27)driveButton(c,w-dp(206),dp(118),"ДПС",gameState[141]>.5f);
                driveButton(c,w-dp(50),dp(118),headlight==0?"СВЕТ":headlight==1?"БЛИЖ.":"ДАЛЬН.",headlight>0);
                round(c,w-dp(84),h-dp(252),w-dp(16),h-dp(184),dp(34),gameState[139]>.5f?0xdd287449:0xdd863b38);
                txt(c,gameState[140]>0?"ПУСК":gameState[139]>.5f?"СТОП":"СТАРТ",w-dp(50),h-dp(213),12,Color.WHITE,Paint.Align.CENTER);
                driveButton(c,w-dp(50),h-dp(150),"РУЧН.",handbrake);
                int mode=(equipment((int)gameState[28])>>3)&3;
                smallIndicator(c,dp(52),dp(250),"←",(mode&1)!=0);
                smallIndicator(c,w/2,dp(108),"⚠",mode==3);
                smallIndicator(c,w-dp(108),h-dp(150),"→",(mode&2)!=0);
                driveButton(c,dp(52),sy,"←",leftId>=0);driveButton(c,dp(128),sy,"→",rightId>=0);
                driveButton(c,w-dp(50),sy,"ГАЗ",gasId>=0);driveButton(c,w-dp(126),sy,"ТОРМОЗ",brakeId>=0);
                c.save();
                c.translate((w/2+dp(128))/2,h-dp(5));
                c.scale(.8f,.8f);
                c.translate(-w/2,-(h-dp(22)));
                round(c,w/2-dp(70),h-dp(128),w/2+dp(70),h-dp(22),dp(11),0xCD182024);
                txt(c,speedText(),w/2,h-dp(105),20,Color.WHITE,Paint.Align.CENTER);
                fuelGauge(c,w/2,h-dp(48));
                c.restore();
            }else if(!carMode){
            if(weapon==4)driveButton(c,w-dp(50),dp(118),flashlight?"ФОНАРИК ●":"ФОНАРИК",flashlight);
            driveButton(c,w-dp(56),h-dp(150),"ПРЫЖОК",jumpPulse);
            driveButton(c,w-dp(137),h-dp(69),"ПРИСЕСТЬ",crouching);
            float sx=w-dp(56),sy=h-dp(69);
            p.setColor(sprinting?0xD4779D79:0x9B182024);c.drawCircle(sx,sy,dp(33),p);
            txt(c,"БЕГ",sx,sy+dp(5),11,Color.WHITE,Paint.Align.CENTER);
            }
            if(!carMode){
                driveButton(c,w-dp(137),h-dp(150),"ОРУЖИЕ",weaponWheel);
                if(weapon==1||weapon==2){
                    driveButton(c,w-dp(215),h-dp(69),"ОГОНЬ",fireHeld);
                    driveButton(c,w-dp(215),h-dp(150),"ЗАРЯД.",reloadRemaining>0);
                    txt(c,magazine+" / "+reserveAmmo,w-dp(205),dp(103),12,Color.WHITE,Paint.Align.RIGHT);
                }
            }
            if(weaponWheel){
                p.setColor(0xcc182024);c.drawCircle(w/2,h/2,dp(105),p);
                txt(c,"ФОНАРИК",w/2,h/2-dp(76),11,Color.WHITE,Paint.Align.CENTER);
                txt(c,"КУЛАКИ",w/2-dp(49),h/2-dp(30),12,Color.WHITE,Paint.Align.CENTER);
                txt(c,"ПИСТОЛЕТ",w/2+dp(49),h/2-dp(35),12,Color.WHITE,Paint.Align.CENTER);
                txt(c,"ВИНТОВКА",w/2-dp(49),h/2+dp(35),12,Color.WHITE,Paint.Align.CENTER);
                txt(c,inventoryCount("traffic_baton")>0?"ЖЕЗЛ":"ЖЕЗЛ · НЕТ",w/2+dp(49),h/2+dp(35),12,Color.WHITE,Paint.Align.CENTER);
            }
            if(muzzleTime>0){p.setColor(0xfff4cd68);c.drawCircle(w/2+dp(15),h/2+dp(12),dp(6),p);}
            p.setColor(0xaaffffff);c.drawCircle(w/2,h/2,dp(1.7f),p);
        }
        void drawMap(Canvas c,float left,float top,float size,boolean large){
            c.save();RectF bounds=mapBounds;bounds.set(left,top,left+size,top+size);
            Path clip=mapClip;clip.rewind();clip.addRoundRect(bounds,dp(10),dp(10),Path.Direction.CW);c.clipPath(clip);
            c.drawColor(0xff26312d);
            float scale=size/(large?560f:144f),cx=left+size/2,cy=top+size/2;
            c.translate(cx,cy);c.scale(scale,scale);
            if(large)c.translate(140,210);else c.translate(-gameState[0],-gameState[1]);
            for(int i=1;i<WorldLayout.TILES.length;i++){
                int[] t=WorldLayout.TILES[i];float x=t[0]*140,z=t[1]*140-14;
                int parent=mapParents[i];
                float px=parent==0?-52:WorldLayout.TILES[parent][0]*140;
                float pz=parent==0?-14:WorldLayout.TILES[parent][1]*140-14;
                p.setStyle(Paint.Style.FILL);p.setColor(0xff738079);
                if(px==x)c.drawRect(x-6.2f,Math.min(z,pz),x+6.2f,Math.max(z,pz),p);
                else c.drawRect(Math.min(x,px),z-6.2f,Math.max(x,px),z+6.2f,p);
                c.drawRect(x-7,z-7,x+7,z+7,p);p.setColor(0xffaeb3ae);
                if(px==x)c.drawRect(x-4.7f,Math.min(z,pz),x+4.7f,Math.max(z,pz),p);
                else c.drawRect(Math.min(x,px),z-4.7f,Math.max(x,px),z+4.7f,p);
                c.drawRect(x-6,z-6,x+6,z+6,p);p.setColor(0xff55585b);
                for(int sx:mapSigns)for(int sz:mapSigns){
                    float bx=x+sx*29,bz=z+sz*25;c.drawRect(bx-10,bz-9,bx+10,bz+9,p);
                }
            }
            p.setStyle(Paint.Style.FILL);p.setColor(0xff738079);
            c.drawRect(-70,-19.5f,70,-8.5f,p);c.drawRect(-6.5f,-70,6.5f,70,p);
            p.setColor(0xffaeb3ae);
            c.drawRect(-64,-58.5f,64,-51.5f,p);c.drawCircle(0,-45,9,p);c.drawRect(-5,-70,5,70,p);c.drawRect(-70,-18,70,-10,p);c.drawRect(-70,47,70,55,p);
            p.setColor(0xff494c50);
            for(float[] b:mapBuildings){
                c.drawRect(b[0],b[1],b[2],b[3],p);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(.45f);p.setColor(0xff696c70);c.drawRect(b[0],b[1],b[2],b[3],p);p.setStyle(Paint.Style.FILL);p.setColor(0xff494c50);
            }
            p.setColor(0xff6e7863);c.drawCircle(0,-45,3.8f,p);
            p.setColor(0xffeba657);c.drawRect(27,35,33,41,p);
            p.setColor(0xff75b6eb);c.drawRect(-49,58,-43,64,p);
            if(large){
                p.setTextAlign(Paint.Align.CENTER);p.setTextSize(4);
                String[] districtNames={"","ЗАПАД","ПРОСПЕКТ","ПРОМЗОНА","ОКРАИНА","СЕВЕР","КВАРТАЛ","ПОСЁЛОК","ЦЕНТР","ДЕЛОВОЙ"};
                for(int i=1;i<WorldLayout.TILES.length;i++){
                    int[] tile=WorldLayout.TILES[i];p.setColor(0xffd0d5c6);
                    c.drawText(districtNames[i],tile[0]*140,tile[1]*140-24,p);
                }
                c.drawText("ПОЛИЦИЯ",-46,56,p);p.setColor(0xffeba657);c.drawText("ГАРАЖ",30,34,p);
            }
            p.setColor(0xff88a396);c.drawCircle(47,-26,2.4f,p);
            p.setColor(0xff7aafdb);c.drawCircle(27,29,2.5f,p);
            p.setColor(0xffddddad);c.drawCircle(25,4.5f,2,p);c.drawCircle(-25,58,2,p);
            if(gameState[894]>.5f){
                p.setColor(0xffffcb48);c.drawCircle(gameState[748],gameState[749],2.2f,p);
            }
            if(gameState[745]>=1){
                p.setColor(0xffffcb48);c.drawCircle(gameState[753],gameState[754],2.5f,p);
                if(gameState[745]<=3)c.drawCircle(gameState[755],gameState[756],2.5f,p);
            }
            p.setColor(0xffe6be65);c.drawCircle(gameState[20],gameState[21],2,p);
            p.setColor(0xffc7c7c7);for(int i=0;i<6;i++)c.drawCircle(gameState[29+i*3],gameState[30+i*3],1.2f,p);
            route(c);
            if(gameState[744]>0&&!Float.isNaN(taxiTargetX)){
                p.setColor(0xff74df9a);c.drawCircle(taxiTargetX,taxiTargetZ,2.4f,p);
            }
            if(large&&!Float.isNaN(destinationX)){
                p.setColor(0xffb77cff);c.drawCircle(destinationX,destinationZ,2,p);
            }
            c.translate(gameState[0],gameState[1]);c.rotate((float)Math.toDegrees(gameState[2]));
            Path arrow=mapArrow;arrow.rewind();arrow.moveTo(0,-4);arrow.lineTo(3,3);arrow.lineTo(0,1.5f);arrow.lineTo(-3,3);arrow.close();
            p.setColor(0xfff0d283);c.drawPath(arrow,p);c.restore();
        }
        float destinationX=Float.NaN,destinationZ=Float.NaN;
        void showMap(){
            reset();fireHeld=false;
            android.app.Dialog dialog=new android.app.Dialog(MainActivity.this);
            android.widget.LinearLayout root=new android.widget.LinearLayout(MainActivity.this);root.setOrientation(0);root.setBackgroundColor(0xff17191c);
            android.view.View map=new android.view.View(MainActivity.this){
                float zoom=1,panX=0,panY=0,lastX,lastY,startX,startY;boolean moved;
                android.view.ScaleGestureDetector pinch=new android.view.ScaleGestureDetector(MainActivity.this,new android.view.ScaleGestureDetector.SimpleOnScaleGestureListener(){
                    @Override public boolean onScale(android.view.ScaleGestureDetector d){zoom=Math.max(1,Math.min(4,zoom*d.getScaleFactor()));moved=true;invalidate();return true;}
                });
                float size(){return Math.min(getWidth(),getHeight())*.94f*zoom;}
                @Override protected void onDraw(Canvas c){c.drawColor(0xff17191c);float size=size();drawMap(c,(getWidth()-size)/2+panX,(getHeight()-size)/2+panY,size,true);}
                @Override public boolean onTouchEvent(MotionEvent e){pinch.onTouchEvent(e);float x=e.getX(),y=e.getY();switch(e.getActionMasked()){
                    case MotionEvent.ACTION_DOWN:startX=lastX=x;startY=lastY=y;moved=false;return true;
                    case MotionEvent.ACTION_MOVE:if(!pinch.isInProgress()&&e.getPointerCount()==1){if(Math.hypot(x-startX,y-startY)>8)moved=true;if(moved){panX+=x-lastX;panY+=y-lastY;}}lastX=x;lastY=y;invalidate();return true;
                    case MotionEvent.ACTION_UP:if(!moved){float wx=(x-getWidth()/2f-panX)*560/size()-140,wz=(y-getHeight()/2f-panY)*560/size()-210;
                        if(WorldLayout.tile(wx,wz)>=0){destinationX=wx;destinationZ=wz;invalidate();}}return true;
                }return true;}
            };
            root.addView(map,new android.widget.LinearLayout.LayoutParams(0,-1,1));
            android.widget.ScrollView legendScroll=new android.widget.ScrollView(MainActivity.this);
            legendScroll.setFillViewport(false);legendScroll.setVerticalScrollBarEnabled(true);
            root.addView(legendScroll,new android.widget.LinearLayout.LayoutParams((int)dp(160),-1));
            android.widget.LinearLayout legend=new android.widget.LinearLayout(MainActivity.this);legend.setOrientation(1);legend.setPadding(8,8,8,8);
            legendScroll.addView(legend,new android.widget.ScrollView.LayoutParams(-1,-2));
            String[] labels={"КАРТА РАЙОНА","Нажмите для маршрута","◆ Дом игрока","● АЗС","■ Магазины","■ Гараж","■ Полиция","● ДПС","▲ Игрок","● Маршрут"};
            for(String label:labels){android.widget.TextView t=new android.widget.TextView(MainActivity.this);t.setText(label);t.setTextColor(Color.WHITE);t.setTextSize(12);legend.addView(t);}
            menuItem(legend,"Выбрать место",()->{
                String[] names={"Отдел полиции","АЗС","Гараж","Магазин у АЗС","Магазин на юге"};
                float[][] points={{-46,55},{47,-26},{30,38},{25,4.5f},{-25,58}};
                new AlertDialog.Builder(MainActivity.this).setTitle("Пункт назначения").setItems(names,(d,i)->{
                    destinationX=points[i][0];destinationZ=points[i][1];map.invalidate();
                }).show();
            });
            menuItem(legend,"Такси • выбранная точка",()->{
                if(Float.isNaN(destinationX)){saveMessage="Сначала нажмите на карту";saveMessageTime=3;return;}
                int command=(int)gameState[744]>=3?9:0;
                float tx=destinationX,tz=destinationZ;
                showTaxiQuote(tx,tz,command,dialog::dismiss);
            });
            menuItem(legend,"Такси • управление",()->{dialog.dismiss();showTaxiMenu();});
            menuItem(legend,"Сбросить маршрут",()->{destinationX=destinationZ=Float.NaN;map.invalidate();});
            menuItem(legend,"Закрыть",dialog::dismiss);
            dialog.setContentView(root);overlayOpen=true;dialog.setOnDismissListener(d->{overlayOpen=false;immersive();});dialog.show();if(dialog.getWindow()!=null){dialog.getWindow().setBackgroundDrawableResource(android.R.color.transparent);dialog.getWindow().setLayout(-1,-1);}
        }
        void route(Canvas c){
            if(gameState[48]>0)return;
            int n=(int)gameState[760];
            if(n>=2 && n<=64){
                Path path=mapRoute;path.rewind();path.moveTo(gameState[761],gameState[762]);
                for(int i=1;i<n;i++)path.lineTo(gameState[761+2*i],gameState[762+2*i]);
                p.setColor(0xffffcb48);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(2.2f);
                p.setStrokeCap(Paint.Cap.ROUND);p.setStrokeJoin(Paint.Join.ROUND);c.drawPath(path,p);
                p.setStyle(Paint.Style.FILL);c.drawCircle(gameState[759+2*n],gameState[760+2*n],2.4f,p);
                return;
            }
            if(Float.isNaN(destinationX))return;
            float x=gameState[0],z=gameState[1],tx=destinationX,tz=destinationZ;
            if(gameState[48]>0)return;
            float roadA=Math.abs(z+14)<Math.abs(z-51)?-14:51,roadB=Math.abs(tz+14)<Math.abs(tz-51)?-14:51;
            Path path=mapRoute;path.rewind();path.moveTo(x,z);
            if(Math.abs(x)<Math.abs(z-roadA)){path.lineTo(0,z);}else{path.lineTo(x,roadA);path.lineTo(0,roadA);}
            path.lineTo(0,roadB);path.lineTo(tx,roadB);path.lineTo(tx,tz);
            p.setColor(0xffb77cff);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(2.2f);p.setStrokeCap(Paint.Cap.ROUND);p.setStrokeJoin(Paint.Join.ROUND);c.drawPath(path,p);p.setStyle(Paint.Style.FILL);c.drawCircle(tx,tz,2.4f,p);
        }
        void fuelGauge(Canvas c,float x,float y){
            float liters=Math.max(0f,Math.min(45f,gameState[18]));
            float fraction=liters/45f,r=dp(43);
            p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(dp(3));p.setStrokeCap(Paint.Cap.ROUND);
            rect.set(x-r,y-r,x+r,y+r);
            p.setColor(0xff667372);c.drawArc(rect,180,180,false,p);
            p.setColor(0xffe45b50);c.drawArc(rect,180,20,false,p);
            p.setColor(0xffe1e6e5);p.setStrokeWidth(dp(1));
            for(int i=0;i<=20;i++){
                double a=Math.PI+i*Math.PI/20;
                float cs=(float)Math.cos(a),sn=(float)Math.sin(a),inner=r-dp(i%5==0?8:4);
                c.drawLine(x+inner*cs,y+inner*sn,x+r*cs,y+r*sn,p);
            }
            p.setStyle(Paint.Style.FILL);
            txt(c,"E",x-r-dp(9),y+dp(5),10,Color.WHITE,Paint.Align.CENTER);
            txt(c,"F",x+r+dp(9),y+dp(5),10,Color.WHITE,Paint.Align.CENTER);
            txt(c,"½",x,y-dp(24),9,0xffaab5b4,Paint.Align.CENTER);
            double a=Math.PI+Math.PI*fraction;
            p.setColor(0xffffba65);p.setStrokeWidth(dp(2.4f));
            c.drawLine(x,y,x+(r-dp(4))*(float)Math.cos(a),y+(r-dp(4))*(float)Math.sin(a),p);
            p.setColor(0xffdbe1df);c.drawCircle(x,y,dp(3),p);
            int color=liters<=5?0xffff6555:Color.WHITE;
            txt(c,"≈ "+Math.round(liters)+" л",x+dp(7),y+dp(19),12,color,Paint.Align.CENTER);
            float gx=x-dp(29),gy=y+dp(9);
            p.setColor(color);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(dp(1));
            c.drawRect(gx,gy,gx+dp(7),gy+dp(10),p);
            c.drawRect(gx+dp(1.5f),gy+dp(1.5f),gx+dp(5.5f),gy+dp(4.5f),p);
            c.drawLine(gx+dp(7),gy+dp(8),gx+dp(10),gy+dp(8),p);
            c.drawLine(gx+dp(10),gy+dp(8),gx+dp(10),gy+dp(3),p);
            c.drawLine(gx+dp(10),gy+dp(3),gx+dp(8),gy+dp(1),p);
            p.setStyle(Paint.Style.FILL);p.setStrokeCap(Paint.Cap.BUTT);
        }
        void updateMove(float x,float y){
            float rx=(x-joyX)/dp(48),ry=(joyY-y)/dp(48),len=(float)Math.hypot(rx,ry);
            if(len>1){rx/=len;ry/=len;}if(len<.08f){rx=ry=0;}moveX=rx;moveY=ry;
        }
        @Override public boolean onTouchEvent(android.view.MotionEvent e){
            int action=e.getActionMasked(),i=e.getActionIndex(),id=e.getPointerId(i);
            float x=e.getX(i),y=e.getY(i),w=getWidth(),h=getHeight();
            if(teleportTime>=0||pendingBoardCar>=0)return true;
            if(freeCam){freeTouch(e,action,id,x,y,w,h);invalidate();return true;}
            if((action==MotionEvent.ACTION_DOWN||action==MotionEvent.ACTION_POINTER_DOWN)&&
                Math.abs(x-(w-dp(177)))<dp(22)&&Math.abs(y-dp(33))<dp(22)){toggleFreeCamera();return true;}
            if(action==MotionEvent.ACTION_DOWN||action==MotionEvent.ACTION_POINTER_DOWN){
                if(x>=w-dp(285)&&x<=w-dp(149)&&y>=dp(59)&&y<=dp(88)){
                    moneyHoldId=id;moneyDownAt=android.os.SystemClock.uptimeMillis();return true;
                }
                if(Math.abs(x-(w-dp(231)))<dp(23)&&Math.abs(y-dp(33))<dp(21)){showInventory();return true;}
                if(weaponWheel){
                    magazines[weapon]=magazine;int selected=y<h/2-dp(54)&&Math.abs(x-w/2)<dp(57)?4:y<h/2?(x<w/2?0:1):(x<w/2?2:3);
                    ownedWeapons[3]=inventoryCount("traffic_baton")>0;
                    if(ownedWeapons[selected]){weapon=selected;reloadRemaining=0;magazine=magazines[weapon];if(weapon!=4)flashlight=false;}
                    weaponWheel=false;return true;
                }
                if(gameState[86]<.5f&&!carMode&&Math.abs(x-(w-dp(137)))<dp(35)&&Math.abs(y-(h-dp(150)))<dp(35)){weaponWheel=true;return true;}
                if(!carMode&&(weapon==1||weapon==2)&&Math.abs(x-(w-dp(215)))<dp(35)){
                    if(Math.abs(y-(h-dp(69)))<dp(35)){fireHeld=true;fireId=id;return true;}
                    if(Math.abs(y-(h-dp(150)))<dp(35)&&reserveAmmo>0&&reloadRemaining<=0){reloadRemaining=1.8f;return true;}
                }
                if(carMode && gameState[381]>.5f){
                    if(y<dp(70)&&x>w-dp(150)){third=!third;performClick();return true;}
                    if(y<dp(70)&&x>w-dp(75)){menu();return true;}
                    if(y<dp(55)&&Math.abs(x-w/2)<dp(53)){toggleCar=true;return true;}
                    if(lookId==-1){lookId=id;px=x;py=y;}return true;
                }
                if(carMode){
                    if(Math.hypot(x-dp(52),y-dp(250))<dp(25)){toggleIndicator(1);return true;}
                    if(Math.hypot(x-w/2,y-dp(108))<dp(25)){toggleIndicator(3);return true;}
                    if(Math.hypot(x-(w-dp(108)),y-(h-dp(150)))<dp(25)){toggleIndicator(2);return true;}
                }
                if(y<dp(70)&&x>w-dp(75)){menu();return true;}
                if(x>=dp(16)&&x<=dp(144)&&y>=dp(92)&&y<=dp(220)){showMap();return true;}
                if(gameState[48]==0&&x>=dp(152)&&x<=dp(250)&&y>=dp(92)&&y<=dp(128)){showTaxiMenu();return true;}
                if(Math.abs(x-w/2)<dp(48)&&y>=dp(58)&&y<=dp(85)){rearId=id;return true;}
                if(conversationTarget()>=0&&Math.abs(x-w/2)<dp(72)&&y>=dp(talkButtonTop())&&y<=dp(talkButtonTop()+36)){openConversation();return true;}
                if((gameState[49]>0||gameState[130]>0||gameState[131]>0||nearChiefKeys()||nearLocker()||nearUniform()||nearDpsId()||nearBaton())&&Math.abs(x-actionCenter(w))<dp(76)&&y>=dp(91)&&y<=dp(131)){interact();return true;}
                if(gameState[25]>.5f&&y>=dp(91)&&y<=dp(131)&&Math.abs(x-actionCenter(w))<dp(62)){fuelId=id;refueling=true;return true;}
                if(carMode&&(((int)gameState[28]>=6&&(int)gameState[28]<=8)||(int)gameState[28]==27)&&Math.abs(x-(w-dp(206)))<dp(35)&&Math.abs(y-dp(118))<dp(35)){actionFlags|=2097152;invalidate();return true;}
                if(carMode&&Math.abs(x-(w-dp(128)))<dp(35)&&Math.abs(y-dp(118))<dp(35)){if(hornId==-1){hornId=id;startHorn();}invalidate();return true;}
                if((carMode||weapon==4)&&x>w-dp(90)&&Math.abs(y-dp(118))<dp(35)){
                    if(carMode)nativeCheat(nativeGame,6,0);else if(weapon==4)flashlight=!flashlight;
                    return true;
                }
                if(carMode&&Math.hypot(x-(w-dp(137)),y-(h-dp(218)))<dp(37)){actionFlags|=536870912;invalidate();return true;}
                if(carMode&&Math.abs(x-(w-dp(50)))<dp(34)&&Math.abs(y-(h-dp(218)))<dp(37)){actionFlags|=1048576;return true;}
                if(carMode&&Math.abs(x-(w-dp(50)))<dp(38)&&Math.abs(y-(h-dp(150)))<dp(38)){handId=id;handbrake=true;return true;}
                if(y<dp(70)&&x>w-dp(150)){third=!third;performClick();return true;}
                if((carMode||nearCar)&&y<dp(55)&&Math.abs(x-w/2)<dp(53)){toggleCar=true;return true;}
                if(carMode){
                    if(y>h-dp(110)){
                        if(x<dp(90))leftId=id;
                        else if(x<dp(170))rightId=id;
                        else if(x>w-dp(90))gasId=id;
                        else if(x>w-dp(170))brakeId=id;
                        else if(lookId==-1){lookId=id;px=x;py=y;}
                        driveAxes();
                    }else if(lookId==-1){lookId=id;px=x;py=y;}
                    return true;
                }
                if(x>w-dp(94)&&Math.abs(y-(h-dp(150)))<dp(36)){jumpPulse=true;return true;}
                if(x>w-dp(176)&&x<w-dp(96)&&y>h-dp(110)){crouchId=id;crouching=!crouching;sprinting=false;return true;}
                if(x>w-dp(96)&&y>h-dp(110)){sprintId=id;sprinting=true;crouching=false;return true;}
                if(x<w*.44f&&y>h*.25f&&moveId==-1){
                    moveId=id;joyX=x;joyY=y;updateMove(x,y);
                }else if(lookId==-1){lookId=id;px=x;py=y;}
            }else if(action==MotionEvent.ACTION_MOVE){
                int hold=e.findPointerIndex(moneyHoldId);
                if(hold>=0&&(e.getX(hold)<w-dp(285)||e.getX(hold)>w-dp(149)||e.getY(hold)<dp(59)||e.getY(hold)>dp(88)))cancelMoneyHold();
                int a=e.findPointerIndex(moveId);if(a>=0)updateMove(e.getX(a),e.getY(a));
                a=e.findPointerIndex(lookId);if(a>=0){float nx=e.getX(a),ny=e.getY(a);lookX+=(nx-px)/density;lookY+=(ny-py)/density;px=nx;py=ny;}
            }else if(action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_POINTER_UP){
                if(id==moneyHoldId){
                    long now=android.os.SystemClock.uptimeMillis(),duration=now-moneyDownAt;
                    moneyHoldId=-1;moneyDownAt=0;
                    if(moneyHit(x,y,w)&&duration<=350){
                        if(lastMoneyTap>0&&now-lastMoneyTap<=400){lastMoneyTap=0;showCheats();}
                        else lastMoneyTap=now;
                    }else lastMoneyTap=0;
                }
                if(id==rearId)rearId=-1;
                if(id==hornId){hornId=-1;stopHorn();}
                if(id==fireId){fireId=-1;fireHeld=false;}
                if(id==moveId){moveId=-1;moveX=moveY=0;}if(id==lookId)lookId=-1;
                if(id==sprintId){sprintId=-1;sprinting=false;}
                if(id==crouchId)crouchId=-1;
                if(id==handId){handId=-1;handbrake=false;}
                if(id==fuelId){fuelId=-1;refueling=false;}
                if(id==leftId)leftId=-1;if(id==rightId)rightId=-1;if(id==gasId)gasId=-1;if(id==brakeId)brakeId=-1;
                if(carMode)driveAxes();
                performClick();
            }else if(action==MotionEvent.ACTION_CANCEL)reset();
            invalidate();return true;
        }
        @Override public boolean performClick(){super.performClick();return true;}
    }
}







