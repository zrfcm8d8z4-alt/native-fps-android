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
    private static native void nativeStep(long handle,float dt,float x,float y,float lookX,float lookY,boolean sprint,boolean third,boolean enter,float[] output);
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
    private Skybox sky;
    private int cameraEntity, sunEntity;
    private int carFallback, walkClip=0, idleClip=-1;
    private float idleTime;
    private final int[][] signalEntities=new int[2][3];
    private int signalPhase=-1;
    private int actor, legLeft, legRight, armLeft, armRight;
    private long nativeGame;
    private final float[] gameState = new float[19], tempMatrix = new float[16];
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
            carFallback=asset.getFirstEntityByName("CarFallback0");
            legLeft=asset.getFirstEntityByName("LegLeft");legRight=asset.getFirstEntityByName("LegRight");
            armLeft=asset.getFirstEntityByName("ArmLeft");armRight=asset.getFirstEntityByName("ArmRight");
            for(int i=0;i<2;i++)for(int j=0;j<3;j++)signalEntities[i][j]=asset.getFirstEntityByName("SignalLamp"+i+"_"+j);
            asset.releaseSourceData();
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
        dr.enabled=false;dr.minScale=.65f;dr.maxScale=.84f;dr.quality=com.google.android.filament.View.QualityLevel.MEDIUM;
        view.setDynamicResolutionOptions(dr);
        view.setAntiAliasing(com.google.android.filament.View.AntiAliasing.FXAA);
        com.google.android.filament.View.AmbientOcclusionOptions ao=new com.google.android.filament.View.AmbientOcclusionOptions();
        ao.enabled=value>0&&!safeMode;ao.radius=.65f;ao.intensity=1.15f;ao.quality=com.google.android.filament.View.QualityLevel.MEDIUM;
        view.setAmbientOcclusionOptions(ao);
        view.setPostProcessingEnabled(!safeMode);
    }
    private void updateActor(){
        TransformManager tm=engine.getTransformManager();
        if(carFallback!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,gameState[12],0,gameState[13]);
            Matrix.rotateM(tempMatrix,0,-(float)Math.toDegrees(gameState[14]),0,1,0);
            Matrix.translateM(tempMatrix,0,-9.4f,0,-32f);
            tm.setTransform(tm.getInstance(carFallback),tempMatrix);
        }
        if(actor!=0){
            Matrix.setIdentityM(tempMatrix,0);
            Matrix.translateM(tempMatrix,0,gameState[0],hud.third&&!hud.carMode&&detailedPlayer==null?0f:-100f,gameState[1]);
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
            nativeStep(nativeGame,dt,hud.moveX,hud.moveY,hud.lookX,hud.lookY,hud.sprinting,hud.third,hud.toggleCar,gameState);
            hud.toggleCar=false;
            boolean driving=gameState[15]>.5f;
            if(hud.carMode!=driving){hud.reset();hud.carMode=driving;}
            hud.nearCar=gameState[17]>.5f;idleTime+=dt;
            hud.lookX=0;hud.lookY=0;
            updateActor();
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
    @Override public void onResume(){super.onResume();immersive();running=true;prevNanos=0;statsNanos=0;frameCount=0;if(ready)choreographer.postFrameCallback(frameCallback);}
    @Override public void onPause(){running=false;if(choreographer!=null)choreographer.removeFrameCallback(frameCallback);if(hud!=null)hud.reset();super.onPause();}
    @Override public void onWindowFocusChanged(boolean has){super.onWindowFocusChanged(has);if(has)immersive();}
    private void immersive(){getWindow().getDecorView().setSystemUiVisibility(5894|android.view.View.SYSTEM_UI_FLAG_LAYOUT_STABLE|android.view.View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN|android.view.View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);}
    @Override public void onDestroy(){
        destroyed=true;running=false;if(choreographer!=null)choreographer.removeFrameCallback(frameCallback);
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
                if(ibl!=null)engine.destroyIndirectLight(ibl);
                if(view!=null)engine.destroyView(view);
                if(renderer!=null)engine.destroyRenderer(renderer);
                if(scene!=null)engine.destroyScene(scene);
                if(cameraEntity!=0){engine.destroyCameraComponent(cameraEntity);EntityManager.get().destroy(cameraEntity);}
                if(sunEntity!=0){engine.destroyEntity(sunEntity);EntityManager.get().destroy(sunEntity);}
                engine.destroy();
            }catch(Exception e){android.util.Log.w("District","Cleanup",e);}
        }
        super.onDestroy();
    }
    private void menu(){
        hud.reset();
        String[] opts={"Производительность","Высокое качество","Сведения и лицензии","Продолжить"};
        new AlertDialog.Builder(this).setTitle("ДВОР 01 • Настройки").setItems(opts,(dialog,which)->{
            if(which<2){setQuality(which);immersive();}
            if(which==2)new AlertDialog.Builder(this).setTitle("Прототип 0.1.1").setMessage("Нативная игра • OpenGL ES / Filament\nJolt Physics / Recast\n\n"+credits).setPositiveButton("Назад",null).show();
        }).show();
    }
    private final class Hud extends android.view.View{
        final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);final RectF rect=new RectF();
        final float density=getResources().getDisplayMetrics().density;
        int moveId=-1,lookId=-1,sprintId=-1;float moveX,moveY,lookX,lookY,px,py,joyX,joyY;
        boolean third=true,sprinting=false,carMode=false,nearCar=false,toggleCar=false;
        int leftId=-1,rightId=-1,gasId=-1,brakeId=-1;
        void driveAxes(){moveX=(rightId>=0?1:0)-(leftId>=0?1:0);moveY=(gasId>=0?1:0)-(brakeId>=0?1:0);}
        void driveButton(Canvas c,float x,float y,String label,boolean held){
            p.setColor(held?0xdd739a83:0xb9182024);c.drawCircle(x,y,dp(32),p);
            txt(c,label,x,y+dp(5),12,Color.WHITE,Paint.Align.CENTER);
        }
        float dp(float v){return v*density;}
        Hud(){super(MainActivity.this);setClickable(true);setFocusable(true);}
        void reset(){moveId=lookId=sprintId=leftId=rightId=gasId=brakeId=-1;moveX=moveY=lookX=lookY=0;sprinting=false;toggleCar=false;invalidate();}
        void round(Canvas c,float l,float t,float r,float b,float radius,int color){p.setColor(color);rect.set(l,t,r,b);c.drawRoundRect(rect,radius,radius,p);}
        void txt(Canvas c,String s,float x,float y,float size,int color,Paint.Align a){p.setColor(color);p.setTextSize(dp(size));p.setTypeface(Typeface.create("sans-serif-medium",Typeface.NORMAL));p.setTextAlign(a);c.drawText(s,x,y,p);}
        @Override protected void onDraw(Canvas c){
            super.onDraw(c);float w=getWidth(),h=getHeight(),rad=dp(49);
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
            float x=w-dp(16); round(c,x-dp(55),dp(13),x,dp(54),dp(8),0xBB182024);
            txt(c,"≡",x-dp(27.5f),dp(41),23,Color.WHITE,Paint.Align.CENTER);
            round(c,x-dp(126),dp(13),x-dp(64),dp(54),dp(8),0xBB182024);
            txt(c,third?"3-е":"1-е",x-dp(95),dp(38),16,Color.WHITE,Paint.Align.CENTER);
            if(carMode||nearCar){
                round(c,w/2-dp(48),dp(13),w/2+dp(48),dp(54),dp(8),0xCF233C34);
                txt(c,carMode?"ВЫЙТИ":"СЕСТЬ",w/2,dp(38),13,Color.WHITE,Paint.Align.CENTER);
            }
            if(carMode){
                float sy=h-dp(66);
                driveButton(c,dp(52),sy,"←",leftId>=0);driveButton(c,dp(128),sy,"→",rightId>=0);
                driveButton(c,w-dp(50),sy,"ГАЗ",gasId>=0);driveButton(c,w-dp(126),sy,"ТОРМОЗ",brakeId>=0);
                round(c,w/2-dp(70),h-dp(88),w/2+dp(70),h-dp(22),dp(11),0xCD182024);
                txt(c,String.format(Locale.ROOT,"%d км/ч",Math.round(gameState[16])),w/2,h-dp(57),20,Color.WHITE,Paint.Align.CENTER);
                txt(c,String.format(Locale.ROOT,"БЕНЗИН %.1f Л",gameState[18]),w/2,h-dp(35),10,0xFFC5DBBC,Paint.Align.CENTER);
            }else{
            float sx=w-dp(76),sy=h-dp(69);
            p.setColor(sprinting?0xD4779D79:0x9B182024);c.drawCircle(sx,sy,dp(33),p);
            txt(c,"БЕГ",sx,sy+dp(5),11,Color.WHITE,Paint.Align.CENTER);
            }
            p.setColor(0xaaffffff);c.drawCircle(w/2,h/2,dp(1.7f),p);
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
                if(x>w-dp(119)&&y>h-dp(120)){sprintId=id;sprinting=true;return true;}
                if(x<w*.44f&&y>h*.25f&&moveId==-1){
                    moveId=id;joyX=x;joyY=y;updateMove(x,y);
                }else if(lookId==-1){lookId=id;px=x;py=y;}
            }else if(action==MotionEvent.ACTION_MOVE){
                int a=e.findPointerIndex(moveId);if(a>=0)updateMove(e.getX(a),e.getY(a));
                a=e.findPointerIndex(lookId);if(a>=0){float nx=e.getX(a),ny=e.getY(a);lookX+=(nx-px)/density;lookY+=(ny-py)/density;px=nx;py=ny;}
            }else if(action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_POINTER_UP){
                if(id==moveId){moveId=-1;moveX=moveY=0;}if(id==lookId)lookId=-1;
                if(id==sprintId){sprintId=-1;sprinting=false;}
                if(id==leftId)leftId=-1;if(id==rightId)rightId=-1;if(id==gasId)gasId=-1;if(id==brakeId)brakeId=-1;
                if(carMode)driveAxes();
                performClick();
            }else if(action==MotionEvent.ACTION_CANCEL)reset();
            invalidate();return true;
        }
        @Override public boolean performClick(){super.performClick();return true;}
    }
}
