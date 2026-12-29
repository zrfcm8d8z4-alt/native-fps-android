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
    static { System.loadLibrary("district"); }
    private static native long nativeCreate(float[] boxes);
    private static native void nativeStep(long handle,float dt,float x,float y,float lookX,float lookY,boolean sprint,boolean third,boolean enter,int flags,float[] output);
    private static native void nativeDestroy(long handle);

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
    private Skybox sky, nightSky;
    private boolean nightVisible=false;
    private int cameraEntity, sunEntity;
    private int policeCar, wetPatches, snowBanks;
    private final int[] carEntities=new int[6],glassEntities=new int[6],shardEntities=new int[6],dustEntities=new int[6];
    private final boolean[] brokenCars=new boolean[6];
    private final float[] initialCarX={9.4f,-9.4f,9.4f,-9.4f,9.4f,-9.4f},initialCarZ={32,26,18,12,-1,39};
    private final float[] carDirtDistance=new float[6];
    private final float[] lastCarPose=new float[18];
    private int lastHeadlight=-1,lastFlashlight=-1;
    private final int[] driverDoors=new int[6];
    private float vehicleTransition=0;
    private int transitionCar=-1;
    private boolean transitionEntering=false,transitionApplied=false;
    private final ArrayList<Integer> brokenWindowEntities=new ArrayList<>();
    private final int[] footprints=new int[20];
    private final float[] footprintAge=new float[20];
    private int footprintCursor=0;
    private float lastFootWalk=0,lightClock=0;
    private int weather=0, weatherChoice=0, timeChoice=0, headlight=0;
    private boolean flashlight=false, wetVisible=false;
    private int flashlightEntity,headlightEntity,policeHeadlight,beaconRed,beaconBlue,inspectorEntity,redMesh,blueMesh;
    private android.media.MediaPlayer ambience;
    private boolean resumed=false;
    private int walkClip=0, idleClip=-1;
    private float idleTime;
    private final int[][] signalEntities=new int[2][3];
    private int signalPhase=-1;
    private int actor, legLeft, legRight, armLeft, armRight;
    private long nativeGame;
    private final float[] gameState = new float[48], tempMatrix = new float[16];
    private FrameLayout root;
    private SurfaceView surface;
    private Hud hud;
    private TextView loading;
    private boolean safeMode=false;
    private void stage(String name){getPreferences(0).edit().putString("startup_stage",name).commit();android.util.Log.i("District",name);}
    private boolean running=false, ready=false, destroyed=false;
    private long prevNanos=0, statsNanos=0;
    private int frameCount=0, fps=0, quality=1;
    private Choreographer choreographer;
    private String credits="";

    @Override public void onCreate(Bundle bundle) {
        super.onCreate(bundle);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        immersive();
        choreographer=Choreographer.getInstance();
        root=new FrameLayout(this);
        root.setBackgroundColor(Color.rgb(13,20,24));
        surface=new SurfaceView(this);
        root.addView(surface,new FrameLayout.LayoutParams(-1,-1));
        hud=new Hud();root.addView(hud,new FrameLayout.LayoutParams(-1,-1));hud.setVisibility(android.view.View.GONE);
        loading=new TextView(this);
        loading.setText("ДВОР 01\n\nЗагрузка российского района…");
        loading.setTextColor(Color.WHITE);loading.setGravity(Gravity.CENTER);loading.setTextSize(20);
        loading.setBackgroundColor(Color.rgb(19,27,31));
        root.addView(loading,new FrameLayout.LayoutParams(-1,-1));
        setContentView(root);
        String previous=getPreferences(0).getString("startup_stage","");
        safeMode=!previous.isEmpty();
        if(safeMode)loading.setText("ДВОР 01\nБезопасный запуск: "+previous);
        new Handler(Looper.getMainLooper()).postDelayed(this::initialize,120);
    }
    private byte[] read(String name) throws IOException {
        try(InputStream s=getAssets().open(name);ByteArrayOutputStream o=new ByteArrayOutputStream()){
            byte[] buf=new byte[32768];int n;while((n=s.read(buf))!=-1)o.write(buf,0,n);return o.toByteArray();
        }
    }
    private float[] boxes() throws IOException {
        String[] parts=new String(read("colliders.txt"),StandardCharsets.UTF_8).trim().split("\\s+");
        float[] values=new float[parts.length];for(int i=0;i<values.length;i++)values[i]=Float.parseFloat(parts[i]);return values;
    }
    private void initialize(){
        if(destroyed)return;
        try{
            stage("engine");
            Gltfio.init();
            engine=Engine.create(Engine.Backend.OPENGL);
            renderer=engine.createRenderer();
            view=engine.createView();
            scene=engine.createScene();
            cameraEntity=EntityManager.get().create();
            camera=engine.createCamera(cameraEntity);
            camera.setExposure(11f,1f/125f,100f);
            view.setScene(scene);view.setCamera(camera);
            // Real-time directional sunlight, cascade shadows, ambient sky radiance.
            stage("sun");
            sunEntity=EntityManager.get().create();
            LightManager.ShadowOptions shadows=new LightManager.ShadowOptions();
            shadows.mapSize=2048;shadows.shadowCascades=1;shadows.shadowFar=75;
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
                IndirectLight photo=KTX1Loader.INSTANCE.createIndirectLight(engine,(ByteBuffer)ByteBuffer.allocateDirect(lightData.length).put(lightData).flip(),new KTX1Loader.Options());
                Skybox photographicSky=KTX1Loader.INSTANCE.createSkybox(engine,(ByteBuffer)ByteBuffer.allocateDirect(skyData.length).put(skyData).flip(),new KTX1Loader.Options());
                photo.setIntensity(26000f);
                scene.setIndirectLight(photo);scene.setSkybox(photographicSky);
                engine.destroyIndirectLight(ibl);engine.destroySkybox(sky);
                ibl=photo;sky=photographicSky;
            } catch(Exception e) {android.util.Log.i("District","Photographic sky not bundled; using analytic lighting");}
            nightSky=new Skybox.Builder().color(.018f,.028f,.055f,1f).build(engine);
            android.util.Log.i("District","INIT: lighting ready");
            setQuality(safeMode?0:quality);
            stage("materials");
            materialProvider=new UbershaderProvider(engine);
            assetLoader=new AssetLoader(engine,materialProvider,EntityManager.get());
            resourceLoader=new ResourceLoader(engine);
            byte[] bytes=read("street.glb");ByteBuffer glb=ByteBuffer.allocateDirect(bytes.length).order(ByteOrder.nativeOrder());glb.put(bytes).flip();
            stage("street GLB");
            asset=assetLoader.createAsset(glb);
            if(asset==null)throw new IOException("GLB parsing failed");
            resourceLoader.loadResources(asset);
            scene.addEntities(asset.getEntities());
            actor=asset.getFirstEntityByName("PlayerRoot");
            for(int i=0;i<6;i++){
                carEntities[i]=asset.getFirstEntityByName("CarFallback"+i);
                driverDoors[i]=asset.getFirstEntityByName("CarFallback"+i+"_door_FR");
                glassEntities[i]=asset.getFirstEntityByName("CarFallback"+i+"Glass");
                shardEntities[i]=asset.getFirstEntityByName("CarShards"+i);
                dustEntities[i]=asset.getFirstEntityByName("CarDust"+i);
                if(shardEntities[i]!=0)scene.removeEntity(shardEntities[i]);
                if(dustEntities[i]!=0)scene.removeEntity(dustEntities[i]);
            }
            policeCar=asset.getFirstEntityByName("PoliceCar");
            wetPatches=asset.getFirstEntityByName("WetPatches");
            snowBanks=asset.getFirstEntityByName("SnowBanks");
            if(snowBanks!=0)scene.removeEntity(snowBanks);
            for(int i=0;i<footprints.length;i++){
                footprints[i]=asset.getFirstEntityByName("Footprint"+i);
                if(footprints[i]!=0)scene.removeEntity(footprints[i]);
            }
            if(wetPatches!=0)scene.removeEntity(wetPatches);
            legLeft=asset.getFirstEntityByName("LegLeft");legRight=asset.getFirstEntityByName("LegRight");
            armLeft=asset.getFirstEntityByName("ArmLeft");armRight=asset.getFirstEntityByName("ArmRight");
            for(int i=0;i<2;i++)for(int j=0;j<3;j++)signalEntities[i][j]=asset.getFirstEntityByName("SignalLamp"+i+"_"+j);
            asset.releaseSourceData();
            flashlightEntity=makeSpot(18f, .20f, .52f);
            headlightEntity=makeSpot(65f, .12f, .42f);
            policeHeadlight=makeSpot(65f,.14f,.45f);
            beaconRed=makeBeacon(1f,.02f,.01f);beaconBlue=makeBeacon(.02f,.10f,1f);
            inspectorEntity=asset.getFirstEntityByName("Inspector");
            redMesh=asset.getFirstEntityByName("BeaconRedMesh");blueMesh=asset.getFirstEntityByName("BeaconBlueMesh");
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
            credits=new String(read("credits.txt"),StandardCharsets.UTF_8);
            stage("physics");
            nativeGame=nativeCreate(boxes());
            try(android.content.res.AssetFileDescriptor fd=getAssets().openFd("city_ambience.wav")){
                ambience=new android.media.MediaPlayer();
                ambience.setDataSource(fd.getFileDescriptor(),fd.getStartOffset(),fd.getLength());
                ambience.setLooping(true);ambience.setVolume(.45f,.45f);ambience.prepare();
                if(resumed)ambience.start();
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
                        camera.setProjection(58,(double)width/height,.07,145,Camera.Fov.VERTICAL);
                    }
                }
            });
            stage("surface");
            uiHelper.attachTo(surface);
            ready=true;loading.setVisibility(android.view.View.GONE);hud.setVisibility(android.view.View.VISIBLE);
            if(running)choreographer.postFrameCallback(frameCallback);
        }catch(Exception e){
            android.util.Log.e("District","Initialization",e);
            loading.setText("Не удалось запустить 3D-сцену.\n"+e.getClass().getSimpleName()+": "+e.getMessage());
        }
    }
    private int makeBeacon(float r,float g,float b){
        int e=EntityManager.get().create();
        new LightManager.Builder(LightManager.Type.POINT).color(r,g,b).intensity(0).falloff(12)
            .castShadows(false).build(engine,e);scene.addEntity(e);return e;
    }
    private int makeSpot(float radius,float inner,float outer){
        int entity=EntityManager.get().create();
        new LightManager.Builder(LightManager.Type.SPOT).color(1f,.96f,.86f)
            .intensity(0).falloff(radius).spotLightCone(inner,outer)
            .position(0,0,0).direction(0,-.1f,-1).castShadows(false).build(engine,entity);
        scene.addEntity(entity);
        return entity;
    }
    private void updateLights(float dt){
        lightClock+=dt;
        if(lightClock>.25f){
            lightClock=0;
            float t=idleTime%240f;
            float daylight=timeChoice==1?1f:timeChoice==2?0f:Math.max(0f,Math.min(1f,(float)Math.cos(t/240f*2*Math.PI)*2+.25f));
            float cloud=weather==1?.46f:weather==2?.60f:weather==3?.70f:1f;
            LightManager lm=engine.getLightManager();
            int sun=lm.getInstance(sunEntity);
            lm.setIntensity(sun,100000f*daylight*cloud);
            lm.setColor(sun,1f,.82f+.12f*daylight,.68f+.14f*daylight);
            lm.setDirection(sun,.46f*(float)Math.cos(t/240f*2*Math.PI),-1f,.33f);
            if(ibl!=null)ibl.setIntensity(35000f*(.14f+.86f*daylight)*cloud);
            boolean night=daylight<.16f;
            if(night!=nightVisible&&nightSky!=null){scene.setSkybox(night?nightSky:sky);nightVisible=night;}
        }
        LightManager lm=engine.getLightManager();
        if(flashlightEntity!=0 && (flashlight || lastFlashlight!=0)){
            int l=lm.getInstance(flashlightEntity);
            lm.setPosition(l,gameState[5],gameState[6],gameState[7]);
            lm.setDirection(l,gameState[8]-gameState[5],gameState[9]-gameState[6],gameState[10]-gameState[7]);
            int enabled=flashlight&&!hud.carMode?1:0;
            if(enabled!=lastFlashlight){lm.setIntensity(l,enabled==1?4200f:0f);lastFlashlight=enabled;}
        }
        if(headlightEntity!=0 && (headlight!=0 || lastHeadlight!=0)){
            float a=gameState[14];int l=lm.getInstance(headlightEntity);
            lm.setPosition(l,gameState[12]+(float)Math.sin(a)*2.62f,.72f,gameState[13]-(float)Math.cos(a)*2.62f);
            lm.setDirection(l,(float)Math.sin(a),headlight==2?-.06f:-.18f,-(float)Math.cos(a));
            int mode=hud.carMode?headlight:0;
            if(mode!=lastHeadlight){
                lm.setSpotLightCone(l,mode==2?.12f:.18f,mode==2?.32f:.48f);
                lm.setIntensity(l,mode==0?0f:mode==2?450000f:220000f);lastHeadlight=mode;
            }
        }
        if(policeHeadlight!=0){
            float a=gameState[22];int l=lm.getInstance(policeHeadlight);
            lm.setPosition(l,gameState[20]+(float)Math.sin(a)*2.62f,.74f,gameState[21]-(float)Math.cos(a)*2.62f);
            lm.setDirection(l,(float)Math.sin(a),-.16f,-(float)Math.cos(a));
            lm.setIntensity(l,gameState[23]>.5f||nightVisible?220000f:0f);
            boolean flash=gameState[23]>.5f;
            int red=lm.getInstance(beaconRed),blue=lm.getInstance(beaconBlue);
            lm.setPosition(red,gameState[20]-.25f,1.65f,gameState[21]);
            lm.setPosition(blue,gameState[20]+.25f,1.65f,gameState[21]);
            boolean alternate=((int)(idleTime*5))%2==0;
            lm.setIntensity(red,flash&&alternate?180000f:0);
            lm.setIntensity(blue,flash&&!alternate?180000f:0);
            if(redMesh!=0){if(!flash||alternate)scene.addEntity(redMesh);else scene.removeEntity(redMesh);}
            if(blueMesh!=0){if(!flash||!alternate)scene.addEntity(blueMesh);else scene.removeEntity(blueMesh);}
        }
        int next=weatherChoice==0?(int)(idleTime/90f)%4:weatherChoice-1;
        if(next!=weather){
            weather=next;wetVisible=weather==1;
            if(snowBanks!=0){if(weather==2)scene.addEntity(snowBanks);else scene.removeEntity(snowBanks);}
            com.google.android.filament.View.FogOptions fog=new com.google.android.filament.View.FogOptions();
            fog.enabled=weather!=0;fog.density=weather==3?.035f:weather==1?.009f:.014f;
            fog.heightFalloff=.025f;fog.distance=3f;fog.color=new float[]{.64f,.70f,.74f};
            view.setFogOptions(fog);
            if(wetPatches!=0){if(wetVisible)scene.addEntity(wetPatches);else scene.removeEntity(wetPatches);}
        }
    }
    private void placeFootprints(float dt){
        for(int i=0;i<footprints.length;i++)if(footprintAge[i]>0){
            footprintAge[i]-=dt;
            if(footprintAge[i]<=0&&footprints[i]!=0)scene.removeEntity(footprints[i]);
        }
        if(hud.carMode||gameState[4]<.25f||gameState[24]>.03f||weather==0)return;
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
    private void setQuality(int value){
        quality=value;
        if(view==null)return;
        com.google.android.filament.View.DynamicResolutionOptions dr=new com.google.android.filament.View.DynamicResolutionOptions();
        dr.enabled=!safeMode;dr.minScale=.65f;dr.maxScale=value==0?.78f:1f;dr.quality=com.google.android.filament.View.QualityLevel.MEDIUM;
        view.setDynamicResolutionOptions(dr);
        view.setAntiAliasing(com.google.android.filament.View.AntiAliasing.FXAA);
        com.google.android.filament.View.AmbientOcclusionOptions ao=new com.google.android.filament.View.AmbientOcclusionOptions();
        ao.enabled=value>0&&!safeMode;ao.radius=.65f;ao.intensity=1.15f;ao.quality=com.google.android.filament.View.QualityLevel.MEDIUM;
        view.setAmbientOcclusionOptions(ao);
        view.setPostProcessingEnabled(!safeMode);
    }
    private void updateActor(){
        TransformManager tm=engine.getTransformManager();
        for(int i=0;i<6;i++){
            int base=29+i*3,cache=i*3;
            if(lastCarPose[cache]==gameState[base]&&lastCarPose[cache+1]==gameState[base+1]&&lastCarPose[cache+2]==gameState[base+2])continue;
            lastCarPose[cache]=gameState[base];lastCarPose[cache+1]=gameState[base+1];lastCarPose[cache+2]=gameState[base+2];
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,gameState[base],0,gameState[base+1]);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(gameState[base+2]),0,1,0);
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
        if(transitionCar>=0 && driverDoors[transitionCar]!=0){
            float elapsed=1.6f-vehicleTransition;
            float openness=vehicleTransition>0?Math.min(1,Math.min(elapsed/.4f,vehicleTransition/.4f)):0;
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,-.860000f,.660000f,.895000f);
            Matrix.rotateM(tempMatrix,0,-65*openness,0,1,0);
            tm.setTransform(tm.getInstance(driverDoors[transitionCar]),tempMatrix);
        }
        for(int e:brokenWindowEntities){
            Matrix.setIdentityM(tempMatrix,0);Matrix.translateM(tempMatrix,0,0,-100,0);
            tm.setTransform(tm.getInstance(e),tempMatrix);
        }
        if(inspectorEntity!=0){
            Matrix.setIdentityM(tempMatrix,0);
            if(gameState[23]>.5f)Matrix.translateM(tempMatrix,0,0,-100,0);
            tm.setTransform(tm.getInstance(inspectorEntity),tempMatrix);
        }
        if(policeCar!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,gameState[20],0,gameState[21]);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(gameState[22]),0,1,0);
            Matrix.translateM(tempMatrix,0,9.4f,0,-6f);
            tm.setTransform(tm.getInstance(policeCar),tempMatrix);
        }
        if(actor!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,gameState[0],hud.third&&!hud.carMode&&detailedPlayer==null?gameState[24]+(gameState[4]>.1f?.025f*(float)Math.abs(Math.sin(gameState[3])):0f):-100f,gameState[1]);
            if(gameState[26]>.5f)Matrix.scaleM(tempMatrix,0,1f,.66f,1f);
            Matrix.rotateM(tempMatrix,0,(float)-Math.toDegrees(gameState[2]),0,1,0);
            tm.setTransform(tm.getInstance(actor),tempMatrix);
        }
        if(detailedPlayer!=null){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,gameState[0],hud.third&&!hud.carMode?0f:-100f,gameState[1]);
            Matrix.rotateM(tempMatrix,0,180f-(float)Math.toDegrees(gameState[2]),0,1,0);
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
        limb(tm,armLeft,-.30f,1.44f,-walk*.65f);limb(tm,armRight,.30f,1.44f,walk*.65f);
    }
    private void limb(TransformManager tm,int entity,float x,float y,float angle){
        if(entity==0)return;
        Matrix.setIdentityM(tempMatrix,0);Matrix.translateM(tempMatrix,0,x,y,0);
        Matrix.rotateM(tempMatrix,0,angle,1,0,0);tm.setTransform(tm.getInstance(entity),tempMatrix);
    }
    private final Choreographer.FrameCallback frameCallback=new Choreographer.FrameCallback(){
        @Override public void doFrame(long now){
            if(!running||!ready||destroyed)return;
            choreographer.postFrameCallback(this);
            float dt=prevNanos==0?1f/60f:Math.min(.05f,(now-prevNanos)*1e-9f);prevNanos=now;
            boolean switchNow=false;
            if(hud.toggleCar && vehicleTransition<=0){
                int nearest=hud.carMode?(int)gameState[28]:-1;
                float distance=3.8f;
                if(nearest<0)for(int i=0;i<6;i++){
                    float d=(float)Math.hypot(gameState[0]-gameState[29+i*3],gameState[1]-gameState[30+i*3]);
                    if(d<distance){distance=d;nearest=i;}
                }
                if(nearest>=0 && (!hud.carMode || gameState[16]<4.3f)){
                    transitionCar=nearest;transitionEntering=!hud.carMode;vehicleTransition=1.6f;transitionApplied=false;
                }
            }
            if(vehicleTransition>0){
                vehicleTransition=Math.max(0,vehicleTransition-dt);
                if(vehicleTransition<.8f&&!transitionApplied){switchNow=true;transitionApplied=true;}
            }
            int flags=(hud.crouching?1:0)|(hud.jumpPulse?2:0)|(hud.handbrake?4:0)|(hud.refueling?8:0);
            nativeStep(nativeGame,dt,vehicleTransition>0?0:hud.moveX,vehicleTransition>0?0:hud.moveY,hud.lookX,hud.lookY,hud.sprinting,hud.third,switchNow,flags,gameState);
            hud.jumpPulse=false;
            hud.toggleCar=false;
            boolean driving=gameState[15]>.5f;
            if(hud.carMode!=driving){hud.reset();hud.carMode=driving;}
            hud.nearCar=gameState[17]>.5f;idleTime+=dt;
            hud.lookX=0;hud.lookY=0;
            updateActor();
            updateLights(dt);placeFootprints(dt);
            if(driving&&gameState[16]>1){
                int car=Math.max(0,Math.min(5,(int)gameState[28]));
                float old=carDirtDistance[car];carDirtDistance[car]+=gameState[16]/3.6f*dt;
                if(old<=180&&carDirtDistance[car]>180&&dustEntities[car]!=0)scene.addEntity(dustEntities[car]);
            }
            int phase=(int)(idleTime%24f); phase=phase<10?2:phase<12?1:0;
            if(phase!=signalPhase){signalPhase=phase;for(int i=0;i<2;i++)for(int j=0;j<3;j++){int e=signalEntities[i][j];if(e!=0){if(j==phase)scene.addEntity(e);else scene.removeEntity(e);}}}
            camera.lookAt(gameState[5],gameState[6],gameState[7],gameState[8],gameState[9],gameState[10],0,1,0);
            if(swapChain!=null && uiHelper.isReadyToRender()){
                if(renderer.beginFrame(swapChain,now)){renderer.render(view);renderer.endFrame();frameCount++;if(frameCount==1&&getPreferences(0).contains("startup_stage"))getPreferences(0).edit().remove("startup_stage").apply();}
            }
            if(statsNanos==0)statsNanos=now;
            if(now-statsNanos>1000000000L){fps=(int)(frameCount*1e9/(now-statsNanos));frameCount=0;statsNanos=now;}
            hud.invalidate();
        }
    };
    @Override public void onResume(){super.onResume();resumed=true;if(ambience!=null)ambience.start();immersive();running=true;prevNanos=0;statsNanos=0;frameCount=0;if(ready)choreographer.postFrameCallback(frameCallback);}
    @Override public void onPause(){resumed=false;if(ambience!=null&&ambience.isPlaying())ambience.pause();running=false;if(choreographer!=null)choreographer.removeFrameCallback(frameCallback);if(hud!=null)hud.reset();super.onPause();}
    @Override public void onWindowFocusChanged(boolean has){super.onWindowFocusChanged(has);if(has)immersive();}
    private void immersive(){getWindow().getDecorView().setSystemUiVisibility(5894|android.view.View.SYSTEM_UI_FLAG_LAYOUT_STABLE|android.view.View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN|android.view.View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);}
    @Override public void onDestroy(){
        destroyed=true;running=false;if(ambience!=null){ambience.release();ambience=null;}if(choreographer!=null)choreographer.removeFrameCallback(frameCallback);
        if(nativeGame!=0){nativeDestroy(nativeGame);nativeGame=0;}
        if(engine!=null){
            try{
                if(uiHelper!=null)uiHelper.detach();
                for(FilamentAsset extra:extraAssets){scene.removeEntities(extra.getEntities());assetLoader.destroyAsset(extra);}
                if(asset!=null){scene.removeEntities(asset.getEntities());assetLoader.destroyAsset(asset);}
                if(resourceLoader!=null)resourceLoader.destroy();
                if(assetLoader!=null)assetLoader.destroy();
                if(materialProvider!=null){materialProvider.destroyMaterials();materialProvider.destroy();}
                if(scene!=null){scene.setSkybox(null);scene.setIndirectLight(null);}
                if(sky!=null)engine.destroySkybox(sky);
                if(nightSky!=null)engine.destroySkybox(nightSky);
                if(ibl!=null)engine.destroyIndirectLight(ibl);
                if(view!=null)engine.destroyView(view);
                if(renderer!=null)engine.destroyRenderer(renderer);
                if(scene!=null)engine.destroyScene(scene);
                if(cameraEntity!=0){engine.destroyCameraComponent(cameraEntity);EntityManager.get().destroy(cameraEntity);}
                for(int e:new int[]{flashlightEntity,headlightEntity,policeHeadlight,beaconRed,beaconBlue})if(e!=0){engine.destroyEntity(e);EntityManager.get().destroy(e);}
                if(sunEntity!=0){engine.destroyEntity(sunEntity);EntityManager.get().destroy(sunEntity);}
                engine.destroy();
            }catch(Exception e){android.util.Log.w("District","Cleanup",e);}
        }
        super.onDestroy();
    }
    private int nearbyGlass(){
        if(hud.carMode)return -1;
        int best=-1;double distance=3.8;
        for(int i=0;i<6;i++)if(!brokenCars[i]&&glassEntities[i]!=0){
            int base=29+i*3;
            double d=Math.hypot(gameState[0]-gameState[base],gameState[1]-gameState[base+1]);
            if(d<distance && d>0.6 && Math.abs(gameState[0]-gameState[base])>.55 && Math.abs(gameState[1]-gameState[base+1])<1.6){distance=d;best=i;}
        }
        return best;
    }
    private void breakGlass(){
        int i=nearbyGlass();if(i<0)return;
        // The glass is a hierarchy. Its root is moved below the scene on the next frame.

        for(String suffix:new String[]{"door_FL_glass_side_L","door_FR_glass_side_R","door_RL_glass_side_L","door_RR_glass_side_R","windscreen","rear_glass","glass_front","glass_rear"}){
            int e=asset.getFirstEntityByName("CarFallback"+i+"_"+suffix);
            if(e!=0)brokenWindowEntities.add(e);
        }
        brokenCars[i]=true;
        lastCarPose[i*3]=Float.NaN;
    }
    private boolean canBreakGlass(){return nearbyGlass()>=0;}
    private void menu(){
        hud.reset();
        String[] opts={"Производительность","Высокое качество","Погода","Время суток","Сведения и лицензии","Продолжить"};
        new AlertDialog.Builder(this).setTitle("ДВОР 01 • Настройки").setItems(opts,(dialog,which)->{
            if(which<2){setQuality(which);immersive();}
            if(which==2)new AlertDialog.Builder(this).setTitle("Погода").setItems(
                new String[]{"Авто","Ясно","Дождь","Снег","Туман"},(d,w)->{weatherChoice=w;immersive();}).show();
            if(which==3)new AlertDialog.Builder(this).setTitle("Время суток").setItems(
                new String[]{"Авто","День","Ночь"},(d,w)->{timeChoice=w;immersive();}).show();
            if(which==4)new AlertDialog.Builder(this).setTitle("Прототип 0.2").setMessage("Нативная игра • OpenGL ES / Filament\nJolt Physics / Recast\n\n"+credits).setPositiveButton("Назад",null).show();
        }).show();
    }
    private final class Hud extends android.view.View{
        final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);final RectF rect=new RectF();
        final float density=getResources().getDisplayMetrics().density;
        int moveId=-1,lookId=-1,sprintId=-1;float moveX,moveY,lookX,lookY,px,py,joyX,joyY;
        boolean third=true,sprinting=false,carMode=false,nearCar=false,toggleCar=false;
        int leftId=-1,rightId=-1,gasId=-1,brakeId=-1,crouchId=-1,handId=-1,fuelId=-1;
        boolean crouching=false,jumpPulse=false,handbrake=false,refueling=false;
        final Paint weatherPaint=new Paint(Paint.ANTI_ALIAS_FLAG);
        final float[] particles=new float[180];
        float weatherT=0;
        {java.util.Random r=new java.util.Random(43);for(int i=0;i<particles.length;i++)particles[i]=r.nextFloat();}
        void weatherLayer(Canvas c,float w,float h){
            weatherT+=1f/60f;
            if(weather==3){c.drawColor(0x446e7b80);return;}
            if(weather!=1&&weather!=2)return;
            if(weather==1)c.drawColor(0x162a3d48);
            weatherPaint.setColor(weather==1?0x779bb0bc:0xcce7eef1);
            weatherPaint.setStrokeWidth(dp(1));
            int count=quality==0?40:75;
            for(int i=0;i<count;i++){
                float speed=weather==1?(.72f+particles[i+75]*.55f):(.11f+particles[i+75]*.16f);
                float y=((particles[i+75]+weatherT*speed)%1f)*h;
                float x=((particles[i]+weatherT*(weather==1?.12f:.035f))%1f)*w;
                if(weather==1)c.drawLine(x,y,x-dp(4),y+dp(13),weatherPaint);
                else c.drawCircle(x,y,dp(1+particles[i]*2),weatherPaint);
            }
        }
        void driveAxes(){moveX=(rightId>=0?1:0)-(leftId>=0?1:0);moveY=(gasId>=0?1:0)-(brakeId>=0?1:0);}
        void driveButton(Canvas c,float x,float y,String label,boolean held){
            p.setColor(held?0xdd739a83:0xb9182024);c.drawCircle(x,y,dp(32),p);
            txt(c,label,x,y+dp(5),12,Color.WHITE,Paint.Align.CENTER);
        }
        float dp(float v){return v*density;}
        Hud(){super(MainActivity.this);setClickable(true);setFocusable(true);}
        void reset(){moveId=lookId=sprintId=leftId=rightId=gasId=brakeId=crouchId=handId=fuelId=-1;moveX=moveY=lookX=lookY=0;sprinting=crouching=handbrake=refueling=jumpPulse=false;toggleCar=false;invalidate();}
        void round(Canvas c,float l,float t,float r,float b,float radius,int color){p.setColor(color);rect.set(l,t,r,b);c.drawRoundRect(rect,radius,radius,p);}
        void txt(Canvas c,String s,float x,float y,float size,int color,Paint.Align a){p.setColor(color);p.setTextSize(dp(size));p.setTypeface(Typeface.create("sans-serif-medium",Typeface.NORMAL));p.setTextAlign(a);c.drawText(s,x,y,p);}
        @Override protected void onDraw(Canvas c){
            super.onDraw(c);float w=getWidth(),h=getHeight(),rad=dp(49);
            weatherLayer(c,w,h);
            float baseX=dp(83),baseY=h-dp(82);
            if(!carMode){
            if(moveId!=-1){baseX=joyX;baseY=joyY;}
            p.setStyle(Paint.Style.FILL);p.setColor(0x30222b30);c.drawCircle(baseX,baseY,rad,p);
            p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(dp(1.5f));p.setColor(0x88dde7e5);c.drawCircle(baseX,baseY,rad,p);
            p.setStyle(Paint.Style.FILL);p.setColor(0xbbe1e9e9);c.drawCircle(baseX+moveX*rad*.70f,baseY-moveY*rad*.70f,dp(22),p);
            }
            round(c,dp(16),dp(13),dp(147),dp(59),dp(9),0xBB182024);
            txt(c,"ДВОР 01",dp(27),dp(33),15,0xFFF0F2EF,Paint.Align.LEFT);
            txt(c,"OPENGL • "+fps+" FPS",dp(27),dp(49),9,0xFFBCD2C7,Paint.Align.LEFT);
            for(int i=0;i<6;i++){
                float sx=dp(27+i*22),sy=dp(78);
                txt(c,"★",sx,sy,19,0xff53605d,Paint.Align.CENTER);
                int units=Math.max(0,Math.min(2,(int)gameState[19]-i*2));
                if(units>0){c.save();if(units==1)c.clipRect(sx-dp(12),sy-dp(22),sx,sy+dp(3));
                    txt(c,"★",sx,sy,19,0xffffd66b,Paint.Align.CENTER);c.restore();}
            }
            drawMap(c,dp(16),dp(92),dp(128),false);
            txt(c,String.format(Locale.ROOT,"%,.0f ₽",gameState[47]),w-dp(155),dp(81),16,0xffd5e8c1,Paint.Align.RIGHT);
            if(gameState[23]>.5f){
                round(c,w/2-dp(155),dp(112),w/2+dp(155),dp(150),dp(8),0xd52b3540);
                txt(c,"ДПС • ОСТАНОВИТЕСЬ У ОБОЧИНЫ",w/2,dp(137),12,Color.WHITE,Paint.Align.CENTER);
            }
            float x=w-dp(16); round(c,x-dp(55),dp(13),x,dp(54),dp(8),0xBB182024);
            txt(c,"≡",x-dp(27.5f),dp(41),23,Color.WHITE,Paint.Align.CENTER);
            round(c,x-dp(126),dp(13),x-dp(64),dp(54),dp(8),0xBB182024);
            txt(c,third?"3-е":"1-е",x-dp(95),dp(38),16,Color.WHITE,Paint.Align.CENTER);
            if(canBreakGlass()){
                round(c,dp(16),dp(214),dp(118),dp(254),dp(8),0xcc29363a);
                txt(c,"СТЕКЛО",dp(67),dp(239),13,Color.WHITE,Paint.Align.CENTER);
            }
            if(gameState[25]>.5f){
                round(c,w/2-dp(58),dp(63),w/2+dp(58),dp(103),dp(9),refueling?0xdd63856c:0xcc233c34);
                txt(c,"ЗАПРАВИТЬ",w/2,dp(89),12,Color.WHITE,Paint.Align.CENTER);
            }
            if(carMode||nearCar){
                round(c,w/2-dp(48),dp(13),w/2+dp(48),dp(54),dp(8),0xCF233C34);
                txt(c,carMode?"ВЫЙТИ":"СЕСТЬ",w/2,dp(38),13,Color.WHITE,Paint.Align.CENTER);
            }
            if(carMode){
                float sy=h-dp(66);
                driveButton(c,w-dp(50),dp(118),headlight==0?"СВЕТ":headlight==1?"БЛИЖ.":"ДАЛЬН.",headlight>0);
                driveButton(c,w-dp(50),h-dp(150),"РУЧН.",handbrake);
                driveButton(c,dp(52),sy,"←",leftId>=0);driveButton(c,dp(128),sy,"→",rightId>=0);
                driveButton(c,w-dp(50),sy,"ГАЗ",gasId>=0);driveButton(c,w-dp(126),sy,"ТОРМОЗ",brakeId>=0);
                round(c,w/2-dp(70),h-dp(88),w/2+dp(70),h-dp(22),dp(11),0xCD182024);
                txt(c,String.format(Locale.ROOT,"%d км/ч",Math.round(gameState[16])),w/2,h-dp(57),20,Color.WHITE,Paint.Align.CENTER);
                fuelGauge(c,w/2,h-dp(36));
            }else{
            driveButton(c,w-dp(50),dp(118),flashlight?"СВЕТ ●":"СВЕТ",flashlight);
            driveButton(c,w-dp(56),h-dp(150),"ПРЫЖОК",jumpPulse);
            driveButton(c,w-dp(137),h-dp(69),"ПРИСЕСТЬ",crouching);
            float sx=w-dp(56),sy=h-dp(69);
            p.setColor(sprinting?0xD4779D79:0x9B182024);c.drawCircle(sx,sy,dp(33),p);
            txt(c,"БЕГ",sx,sy+dp(5),11,Color.WHITE,Paint.Align.CENTER);
            }
            p.setColor(0xaaffffff);c.drawCircle(w/2,h/2,dp(1.7f),p);
        }
        void drawMap(Canvas c,float left,float top,float size,boolean large){
            c.save();RectF bounds=new RectF(left,top,left+size,top+size);
            Path clip=new Path();clip.addRoundRect(bounds,dp(10),dp(10),Path.Direction.CW);c.clipPath(clip);
            c.drawColor(0xff303a38);
            float scale=size/100f,cx=left+size/2,cy=top+size/2;
            c.translate(cx,cy);c.scale(scale,scale);
            p.setStyle(Paint.Style.FILL);p.setColor(0xff49544f);
            c.drawRect(-5,-50,5,50,p);c.drawRect(-50,-18,50,-10,p);
            p.setColor(0xff69716a);
            for(float[] b:new float[][]{{-38,17,-14,29},{14,16,40,28},{-39,-40,-15,-28},{15,-41,38,-27},{-40,-6,-24,4},{-9,-48,9,-42}}){
                c.drawRect(b[0],b[1],b[2],b[3],p);
            }
            p.setColor(0xff88a396);c.drawCircle(18,-5,2.4f,p);
            p.setColor(0xffe6be65);c.drawCircle(-9.4f,6,2,p);
            c.translate(gameState[0],gameState[1]);c.rotate((float)Math.toDegrees(gameState[2]));
            Path arrow=new Path();arrow.moveTo(0,-4);arrow.lineTo(3,3);arrow.lineTo(0,1.5f);arrow.lineTo(-3,3);arrow.close();
            p.setColor(0xfff0d283);c.drawPath(arrow,p);c.restore();
        }
        void showMap(){
            android.view.View map=new android.view.View(MainActivity.this){
                @Override protected void onDraw(Canvas c){
                    float size=Math.min(getWidth(),getHeight())-dp(12);
                    drawMap(c,(getWidth()-size)/2,(getHeight()-size)/2,size,true);
                }
            };
            map.setMinimumHeight((int)dp(240));
            new AlertDialog.Builder(MainActivity.this).setTitle("Район • Северная улица").setView(map)
                .setPositiveButton("Закрыть",null).show();
        }
        void fuelGauge(Canvas c,float x,float y){
            float fraction=Math.max(0,Math.min(1,gameState[18]/40f));
            txt(c,"E",x-dp(55),y+dp(4),10,Color.WHITE,Paint.Align.CENTER);
            txt(c,"F",x+dp(55),y+dp(4),10,Color.WHITE,Paint.Align.CENTER);
            p.setStyle(Paint.Style.FILL);
            for(int i=0;i<10;i++){
                p.setColor(i<fraction*10?(i<2?0xffe6a054:0xffbfd6b6):0xff41494b);
                c.drawRect(x+dp(-44+i*9),y-dp(6),x+dp(-38+i*9),y+dp(5),p);
            }
        }
        void updateMove(float x,float y){
            float rx=(x-joyX)/dp(48),ry=(joyY-y)/dp(48),len=(float)Math.hypot(rx,ry);
            if(len>1){rx/=len;ry/=len;}if(len<.08f){rx=ry=0;}moveX=rx;moveY=ry;
        }
        @Override public boolean onTouchEvent(android.view.MotionEvent e){
            int action=e.getActionMasked(),i=e.getActionIndex(),id=e.getPointerId(i);
            float x=e.getX(i),y=e.getY(i),w=getWidth(),h=getHeight();
            if(action==MotionEvent.ACTION_DOWN||action==MotionEvent.ACTION_POINTER_DOWN){
                if(y<dp(70)&&x>w-dp(75)){menu();return true;}
                if(x>=dp(16)&&x<=dp(144)&&y>=dp(92)&&y<=dp(220)){showMap();return true;}
                if(canBreakGlass()&&x>=dp(16)&&x<=dp(118)&&y>=dp(214)&&y<=dp(254)){breakGlass();return true;}
                if(gameState[25]>.5f&&y>=dp(63)&&y<=dp(108)&&Math.abs(x-w/2)<dp(62)){fuelId=id;refueling=true;return true;}
                if(x>w-dp(90)&&Math.abs(y-dp(118))<dp(35)){
                    if(carMode)headlight=(headlight+1)%3;else flashlight=!flashlight;
                    return true;
                }
                if(carMode&&Math.abs(x-(w-dp(50)))<dp(38)&&Math.abs(y-(h-dp(150)))<dp(38)){handId=id;handbrake=true;return true;}
                if(y<dp(70)&&x>w-dp(150)){third=!third;performClick();return true;}
                if((carMode||nearCar)&&y<dp(70)&&Math.abs(x-w/2)<dp(53)){toggleCar=true;return true;}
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
                int a=e.findPointerIndex(moveId);if(a>=0)updateMove(e.getX(a),e.getY(a));
                a=e.findPointerIndex(lookId);if(a>=0){float nx=e.getX(a),ny=e.getY(a);lookX+=(nx-px)/density;lookY+=(ny-py)/density;px=nx;py=ny;}
            }else if(action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_POINTER_UP){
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

