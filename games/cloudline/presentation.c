// Window, input, sound and drawing. Level layout, collision, physics and progress are in main.rn.
#include "raylib.h"
#include "rlgl.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include <jni.h>
#include <stdatomic.h>
#endif

#define PI_F 3.141592654f
#define TAU (PI_F*2)
static const Color ink={19,25,52,255}, cream={255,243,213,255}, mint={128,243,213,255};
static const Color coral={255,113,117,255}, gold={255,205,114,255}, lilac={177,169,247,255};
static int W,H,frame,view,previous,choice,jump,headless,test,step_count,tracks,playing,won,shards,pad;
static int sounds, got_tracks[2], log_pose, log_jump, log_shown;
static float U,T,accumulator,side_cam,cam_x,cam_y,cam_z;
static Vector2 axis;
static Vector3 pos,dir,last_pos;
static Texture2D cover,ridge_art,sky_art;
static Font face,small_face;
static Music music[2];
static unsigned char *music_bytes[2];
static unsigned char *asset(const char *name,int *size) {
#if defined(__ANDROID__)
    return LoadFileData(name,size);
#else
    char path[4096];
    int n=snprintf(path,sizeof path,"%s%s",GetApplicationDirectory(),name);
    return n>0 && n<(int)sizeof path ? LoadFileData(path,size) : NULL;
#endif
}
static float clampf(float x,float lo,float hi) {return fminf(hi,fmaxf(lo,x));}
static float mix(float a,float b,float n) {return a+(b-a)*n;}
static Color tint(Color a,Color b,float n) {
    n=clampf(n,0,1);
    return (Color){(unsigned char)mix(a.r,b.r,n),(unsigned char)mix(a.g,b.g,n),(unsigned char)mix(a.b,b.b,n),255};
}
static unsigned rnd(unsigned x) {x ^= x>>16; x *= 0x7feb352dU; x ^= x>>15; x *= 0x846ca68bU; return x^(x>>16);}
static float randf(unsigned x) {return (rnd(x)&0xffff)/65535.f;}
static float length(Vector2 p) {return sqrtf(p.x*p.x+p.y*p.y);}
static Vector2 limit(Vector2 p) {float l=length(p); if(l>1){p.x/=l;p.y/=l;} return p;}
static Font text_face(float size) {return size*U<43?small_face:face;}
static void text(const char *s,float x,float y,float size,Color c) {DrawTextEx(text_face(size),s,(Vector2){x,y},size*U,.45f*U,c);}
static float width(const char *s,float size) {return MeasureTextEx(text_face(size),s,size*U,.45f*U).x;}
static void center(const char *s,float x,float y,float size,Color c) {text(s,x-width(s,size)/2,y,size,c);}
static void panel(Rectangle r,Color bg,Color rim) {DrawRectangleRounded(r,.22f,12,bg);DrawRectangleRoundedLinesEx(r,.22f,12,1.2f*U,rim);}
static void photo(Texture2D tex,Rectangle dst,float pan) {
    if(!tex.id) {DrawRectangleRec(dst,(Color){45,38,91,255});return;}
    float zoom=fmaxf(dst.width/tex.width,dst.height/tex.height), sw=dst.width/zoom,sh=dst.height/zoom;
    Rectangle src={(tex.width-sw)*pan,(tex.height-sh)*.48f,sw,sh};
    DrawTexturePro(tex,src,dst,(Vector2){0,0},0,WHITE);
}
static Rectangle card(int n) {
    float h=88*U, gap=12*U;
    return (Rectangle){58*U,H-37*U-(3-n)*h-(2-n)*gap,418*U,h};
}
static Rectangle menu_button(void) {return (Rectangle){22*U,17*U,110*U,45*U};}
static Rectangle next_button(void) {return (Rectangle){W*.5f-113*U,H*.54f+46*U,226*U,52*U};}
static bool in(Vector2 p,Rectangle r) {return CheckCollisionPointRec(p,r);}
static bool mobile(void) {
#if defined(__ANDROID__)
    return true;
#else
    return false;
#endif
}

#ifdef __ANDROID__
// The native game and the Android UI run on separate threads. The Java layer
// publishes axes as one word and latches button edges until Ran consumes them.
static atomic_uint ui_frame, ui_size;
static atomic_uint ui_axes = 100 | (100u << 8);
static atomic_int ui_choice, ui_jump;
JNIEXPORT void JNICALL Java_dev_ran_neonvault_VaultActivity_nativeViewport(JNIEnv *e,jclass c,jint w,jint h) {
    (void)e;(void)c;
    if(w<160 || h<100 || w>12000 || h>12000)return;
    double scale=fmin(1,fmin(1920.0/w,1080.0/h));
    unsigned width=(unsigned)lround(w*scale),height=(unsigned)lround(h*scale);
    atomic_store(&ui_size,width | (height<<16));
}
JNIEXPORT jint JNICALL Java_dev_ran_neonvault_VaultActivity_nativeFrame(JNIEnv *e,jclass c) {
    (void)e;(void)c;return (jint)atomic_load(&ui_frame);
}
JNIEXPORT void JNICALL Java_dev_ran_neonvault_VaultActivity_nativeStick(JNIEnv *e,jclass c,jint x,jint y) {
    (void)e;(void)c;
    if(x< -100||x>100||y< -100||y>100)return;
    atomic_store(&ui_axes,(unsigned)(x+100)|((unsigned)(y+100)<<8));
}
JNIEXPORT void JNICALL Java_dev_ran_neonvault_VaultActivity_nativeAction(JNIEnv *e,jclass c,jint action) {
    (void)e;(void)c;
    if(action==6)atomic_store(&ui_jump,1);
    else if(action>=1&&action<=4)atomic_store(&ui_choice,action);
}
#endif

// Scripted path through both actual Ran simulations. Coordinates are test waypoints,
// not alternate physics, pickups, progress, or levels.
static const float routes[2][6][4]={
    {{0,-1.27f,0,-3.50f},{.68f,-4.27f,1.30f,-6.55f},{1.23f,-7.36f,1.10f,-9.85f},
     {.05f,-10.85f,-1.1f,-13.1f},{-1.42f,-13.81f,-1.85f,-16.05f},{-.55f,-16.91f,.70f,-19.80f}},
    {{1.88f,0,4.20f,0},{5.05f,0,7.45f,0},{8.34f,0,10.80f,0},
     {11.89f,0,14.50f,0},{15.41f,0,17.70f,0},{18.61f,0,22.10f,0}}
};
static int leg,leap,completed,gallery,fall_test;
static void expect(bool ok,const char *why) {
    if(!ok){fprintf(stderr,"Cloudline: %s; frame=%d game=%d leg=%d leap=%d position=%.2f %.2f %.2f pad=%d shards=%d\n",why,frame,view,leg,leap,pos.x,pos.y,pos.z,pad,shards);exit(1);}
}
static void pilot(void) {
    if(!view){choice=completed==0?1:2;return;}
    if(won){
        completed|=1<<(view-1); leg=leap=0;
        if(completed!=3)choice=3;
        return;
    }
    if(view==1 && fall_test<2){
        if(pos.y< -1)fall_test=1;
        if(fall_test==1 && pad==0 && fabsf(pos.z)<.05f)fall_test=2;
        else {axis.y=1;return;}
    }
    if(leg>=6)return;
    const float *r=routes[view-1][leg];
    if(leap && pad==leg+1 && hypotf(r[2]-pos.x,r[3]-pos.z)<.22f){++leg;leap=0;return;}
    Vector2 d={r[leap?2:0]-pos.x,r[leap?3:1]-pos.z};
    if(!leap && pad==leg && length(d)<.13f){leap=1;jump=1;d=(Vector2){r[2]-pos.x,r[3]-pos.z};}
    if(leap && pad==leg && pos.y<-.4f) expect(false,"fell during test jump");
    axis=limit((Vector2){d.x*7,d.y*7});
}

int64_t cl_open(void) {
    const char *m=getenv("CLOUDLINE_TEST");
    headless=m && strcmp(m,"headless")==0;
    test=headless || (m && strcmp(m,"window")==0);
    gallery=test && !headless && getenv("CLOUDLINE_CAPTURE")!=NULL;
    W=1280;H=720;U=1;
    view=previous=frame=leg=leap=fall_test=won=shards=completed=log_pose=log_jump=log_shown=0;
    accumulator=T=0;
    if(headless)return 1;
#if defined(__ANDROID__)
    atomic_store(&ui_frame,0);
    atomic_store(&ui_axes,100 | (100u<<8));
    atomic_store(&ui_choice,0);atomic_store(&ui_jump,0);
    unsigned size=atomic_load(&ui_size);
    W=size ? (int)(size&65535u) : 960;
    H=size ? (int)(size>>16) : 540;
    InitWindow(W,H,"Cloudline");
#else
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT);
    InitWindow(W,H,"Cloudline - Two little platformers");
    if(IsWindowReady()) SetWindowMinSize(720,450);
#endif
    if(!IsWindowReady()) return 0;
    // GLES can expose only a 16-bit depth buffer. A tight frustum keeps the
    // islands, visor and other near-coplanar details from fighting for depth.
    rlSetClipPlanes(.35,65.0);
    SetExitKey(KEY_NULL);
    SetTargetFPS(test?0:60);
    int n=0;
    unsigned char *f=asset("SpaceGrotesk-Bold.ttf",&n);
    face=small_face=GetFontDefault();
    if(f){
        face=LoadFontFromMemory(".ttf",f,n,112,NULL,0);
        small_face=LoadFontFromMemory(".ttf",f,n,36,NULL,0);
        UnloadFileData(f);
    }
    if(!IsFontValid(face))face=GetFontDefault();
    if(!IsFontValid(small_face))small_face=GetFontDefault();
    SetTextureFilter(face.texture,TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(small_face.texture,TEXTURE_FILTER_BILINEAR);
    const char *art[]={"cover.jpg","ridge.jpg","sky.jpg"};
    Texture2D *textures[]={&cover,&ridge_art,&sky_art};
    for(int i=0;i<3;++i){
        *textures[i]=(Texture2D){0};
        f=asset(art[i],&n);
        if(!f)continue;
        Image img=LoadImageFromMemory(".jpg",f,n);
        if(IsImageValid(img)){*textures[i]=LoadTextureFromImage(img);UnloadImage(img);}
        UnloadFileData(f);
        if(textures[i]->id) {
            GenTextureMipmaps(textures[i]);
            SetTextureFilter(*textures[i],TEXTURE_FILTER_TRILINEAR);
        }
    }
    playing=-1;tracks=0;
    if(!test)InitAudioDevice();
    sounds=IsAudioDeviceReady();
    if(sounds){
        const char *names[]={"vault.wav","escape.wav"};
        for(int i=0;i<2;++i){
            music_bytes[i]=asset(names[i],&n);
            if(music_bytes[i])music[i]=LoadMusicStreamFromMemory(".wav",music_bytes[i],n);
            got_tracks[i]=music_bytes[i]&&IsMusicValid(music[i]);
            tracks+=got_tracks[i];
            if(got_tracks[i])SetMusicVolume(music[i],.34f);
        }
    }
    return 1;
}
int64_t cl_poll(void) {
    ++frame;choice=jump=0;axis=(Vector2){0};
    if(test){
        expect(frame<1400,"tour timed out");
        if(completed==3)return 0;
        if(!headless && WindowShouldClose())return 0;
        step_count=1;T=frame/60.f;
        if(frame>1)pilot();
        return 1;
    }
    if(WindowShouldClose())return 0;
    W=GetScreenWidth();H=GetScreenHeight();U=fminf(W/1280.f,H/720.f);
    float dt=clampf(GetFrameTime(),0,.10f);
    T+=dt; accumulator+=dt;
    step_count=(int)(accumulator*60);
    accumulator-=step_count/60.f;
    if(step_count>5)step_count=5;
#ifdef __ANDROID__
    unsigned a=atomic_load(&ui_axes);
    axis=(Vector2){((int)(a&255)-100)*.01f,((int)(a>>8)-100)*.01f};
    choice=atomic_exchange(&ui_choice,0);
    jump=atomic_exchange(&ui_jump,0);
#endif
    if(IsKeyPressed(KEY_ESCAPE)||IsKeyPressed(KEY_BACK)||IsKeyPressed(KEY_TAB)){
        if(!view && !IsKeyPressed(KEY_TAB))return 0;
        choice=3;
    }
    if(IsKeyPressed(KEY_ONE))choice=1;
    if(IsKeyPressed(KEY_TWO))choice=2;
    if(view && IsKeyPressed(KEY_R))choice=4;
    if(IsKeyPressed(KEY_ENTER)){if(!view)choice=1; else if(won)choice=view==1?2:1;}
    if(!mobile() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 p=GetMousePosition();
        if(view==0){for(int i=1;i<=2;++i)if(in(p,card(i)))choice=i;}
        else if(in(p,menu_button()))choice=3;
        else if(won&&in(p,next_button()))choice=view==1?2:1;
    }
    axis.x+=(IsKeyDown(KEY_D)||IsKeyDown(KEY_RIGHT))-(IsKeyDown(KEY_A)||IsKeyDown(KEY_LEFT));
    axis.y+=(IsKeyDown(KEY_S)||IsKeyDown(KEY_DOWN))-(IsKeyDown(KEY_W)||IsKeyDown(KEY_UP));
    if(IsGamepadAvailable(0)) {
        Vector2 a={GetGamepadAxisMovement(0,GAMEPAD_AXIS_LEFT_X),GetGamepadAxisMovement(0,GAMEPAD_AXIS_LEFT_Y)};
        if(length(a)>.19f){axis.x+=a.x;axis.y+=a.y;}
    }
    axis=limit(axis);
    jump|=IsKeyPressed(KEY_SPACE)||IsGamepadButtonPressed(0,GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    return 1;
}
int64_t cl_steps(void){return step_count;}
int64_t cl_axis(int64_t n){return (int64_t)lroundf(100*(n?axis.y:axis.x));}
int64_t cl_action(void){return choice;}
int64_t cl_jump(void){return jump;}
int64_t cl_pose(int64_t x,int64_t y,int64_t z,int64_t dx,int64_t dz){
    pos=(Vector3){x*.01f,y*.01f,z*.01f};dir=(Vector3){dx,0,dz};return 0;
}

static void picker(void) {
    photo(cover,(Rectangle){0,0,W,H},.68f);
    DrawRectangleGradientH(0,0,(int)(W*.68f),H,Fade(ink,.97f),Fade(ink,0));
    DrawRectangleGradientV(0,(int)(H*.55f),W,(int)(H*.45f)+1,Fade(ink,0),Fade(ink,.72f));
    float x=58*U,y=H*.12f;
    DrawRectangle((int)x,(int)(y-14*U),(int)(40*U),(int)(3*U),mint);
    text("T H E   F L O A T I N G   I S L E S",x,y,18,mint);
    text("Cloudline",x,y+23*U,91,cream);
    text("Two small worlds. One big sky.",x+4*U,y+123*U,24,Fade(cream,.85f));
    for(int i=1;i<=2;++i){
        Rectangle r=card(i); bool hover=!mobile()&&in(GetMousePosition(),r);
        Color accent=i==1?mint:gold;
        panel(r,Fade(ink,hover?.98f:.85f),Fade(accent,hover?.95f:.43f));
        center(i==1?"01":"02",x+32*U,r.y+29*U,24,accent);
        DrawRectangle((int)(x+65*U),(int)(r.y+17*U),1,(int)(r.height-34*U),Fade(accent,.38f));
        text(i==1?"Skybound":"Lantern Run",x+84*U,r.y+13*U,30,cream);
        text(i==1?"3D  /  Jump between floating gardens":"2D  /  Leap across the twilight ridge",x+86*U,r.y+50*U,16,Fade(cream,.73f));
        DrawCircleV((Vector2){r.x+r.width-30*U,r.y+r.height*.5f},15*U,Fade(accent,.24f));
        DrawTriangle((Vector2){r.x+r.width-34*U,r.y+r.height*.5f-6*U},(Vector2){r.x+r.width-34*U,r.y+r.height*.5f+6*U},(Vector2){r.x+r.width-24*U,r.y+r.height*.5f},accent);
    }
    if(!mobile())text("1 / 2   SELECT A WORLD",W-239*U,H-28*U,13,Fade(cream,.8f));
}
static void sky(void) {
    if(sky_art.id){
        float bleed=H*.054f;
        photo(sky_art,(Rectangle){-bleed,-bleed,W+bleed*2,H+bleed*2},.51f+.28f*sinf(cam_x*.17f));
        DrawRectangleGradientV(0,0,W,(int)(H*.23f),Fade(ink,.44f),BLANK);
    } else DrawRectangleGradientV(0,0,W,H,(Color){63,75,133,255},(Color){255,194,162,255});
    for(unsigned i=0;i<34;++i){
        float y=H*.67f*randf(i*2+121),x=fmodf(W*randf(i*2+120)+T*(1+i%4),W);
        DrawCircleV((Vector2){x,y},(1+randf(i+181))*U,Fade(cream,.31f+.26f*sinf(T+i)));
    }
}
static void ridge(void) {
    photo(ridge_art,(Rectangle){0,0,W,H},.15f+.72f*clampf(pos.x/22,0,1));
    DrawRectangleGradientV(0,0,W,H,(Color){27,19,61,30},(Color){54,27,76,148});
    for(int layer=0;layer<3;++layer){
        Color c=layer==0?(Color){63,52,104,255}:layer==1?(Color){45,35,84,255}:(Color){29,29,64,255};
        float step=32*U,y=H*(.76f+layer*.075f), shift=side_cam*(10+layer*9);
        for(float x=0;x<W+step;x+=step){
            float a=(x+shift)/(93*U),b=(x+step+shift)/(93*U);
            float ya=y+(sinf(a*.71f+layer)*41+sinf(a*1.88f)*16)*U, yb=y+(sinf(b*.71f+layer)*41+sinf(b*1.88f)*16)*U;
            DrawTriangleStrip((Vector2[]){{x,ya},{x,H+1},{x+step,yb},{x+step,H+1}},4,c);
        }
    }
    for(unsigned i=0;i<39;++i){
        float x=fmodf(randf(i+80)*W + T*(11+i%7),W), y=H*(.24f+.55f*randf(i+193))+8*U*sinf(T*1.4f+i);
        DrawCircleV((Vector2){x,y},(1+randf(i+89)*2)*U,Fade(gold,.26f+.22f*sinf(T*2+i)));
    }
}
static float px_per_unit(void){return 104*U;}
static Vector2 map2(float x,float y){return(Vector2){W*.31f+(x-side_cam)*px_per_unit(),H*.64f-y*px_per_unit()};}
int64_t cl_begin(int64_t mode,int64_t chips,int64_t goal,int64_t p) {
    previous=view;view=(int)mode;shards=(int)chips;won=(int)goal;pad=(int)p;
    if(headless)return 0;
    if(sounds){int next=view==2;
        if(playing!=next){if(playing>=0&&got_tracks[playing])StopMusicStream(music[playing]);playing=next;if(got_tracks[next])PlayMusicStream(music[next]);}
        if(got_tracks[next])UpdateMusicStream(music[next]);
    }
    if(mobile()&&view!=previous){log_pose=log_jump=0;TraceLog(LOG_INFO,"CLOUDLINE: scene=%d",view);}
    if(view && mobile() && !log_pose && (fabsf(pos.x)>.28f || fabsf(pos.z)>.28f)) { log_pose=1;TraceLog(LOG_INFO,"CLOUDLINE: moved scene=%d",view); }
    if(view && mobile() && !log_jump && pad<0 && (pos.y-last_pos.y)>.07f){log_jump=1;TraceLog(LOG_INFO,"CLOUDLINE: jumped scene=%d",view);}
    bool snap=view!=previous || choice==4 || fabsf(last_pos.x-pos.x)+fabsf(last_pos.z-pos.z)>3.8f;
    last_pos=pos;
    BeginDrawing();ClearBackground(ink);
    if(!view){
        if(mobile())photo(cover,(Rectangle){0,0,W,H},.68f);
        else picker();
        return 0;
    }
    if(view==2){side_cam=snap?pos.x:mix(side_cam,pos.x,.12f);ridge();return 0;}
    sky();
    cam_x=snap?pos.x:mix(cam_x,pos.x,.09f);
    cam_y=snap?pos.y:mix(cam_y,fmaxf(-.3f,pos.y),.055f);
    cam_z=snap?pos.z:mix(cam_z,pos.z,.11f);
    Camera3D cam={{cam_x+2.35f,cam_y+4.7f,cam_z+6.9f},{cam_x,cam_y+.30f,cam_z-4.3f},{0,1,0},51,CAMERA_PERSPECTIVE};
    BeginMode3D(cam);
    return 0;
}

static const Color rock[5]={{126,113,156,255},{93,82,130,255},{158,132,161,255},{116,101,148,255},{190,151,164,255}};
static Vector3 location(float x,float y,float z){return (Vector3){x,y,z};}
static void quad(Vector3 a,Vector3 b,Vector3 c,Vector3 d,Color col){DrawTriangle3D(a,b,c,col);DrawTriangle3D(a,c,d,col);}
static void island(int id,float x,float y,float z,float w,float d) {
    if(z>cam_z+10 || z<cam_z-28)return;
    float a=w/2,b=d/2,k=fminf(w,d)*.084f;
    Vector2 ring[]={{-a+k,-b},{-a,-b+k},{-a,b-k},{-a+k,b},{a-k,b},{a,b-k},{a,-b+k},{a-k,-b}};
    Color grass=id==3?(Color){143,205,192,255}:(Color){113,198,173,255};
    float haze=clampf((cam_z-z-6)/26.f,0,.47f);
    Color mist={203,162,195,255};
    for(int i=0;i<8;++i){
        int j=(i+1)%8;
        Vector2 p=ring[i],q=ring[j];
        Vector3 at=location(x+p.x,y,z+p.y),bt=location(x+q.x,y,z+q.y);
        Vector3 ar=location(x+p.x*1.023f,y-.18f,z+p.y*1.023f),br=location(x+q.x*1.023f,y-.18f,z+q.y*1.023f);
        Vector3 al=location(x+p.x*.67f,y-.67f-randf(id*53+i)*.52f,z+p.y*.67f);
        Vector3 bl=location(x+q.x*.67f,y-.67f-randf(id*53+j)*.52f,z+q.y*.67f);
        Vector3 tip=location(x+w*.08f,y-1.27f-w*.12f,z-d*.10f);
        DrawTriangle3D(location(x,y,z),at,bt,tint(grass,cream,.11f*randf(i+id*9)));
        quad(at,ar,br,bt,tint(tint(grass,ink,.24f+(i%4)*.049f),mist,haze));
        DrawTriangle3D(ar,al,br,tint(rock[(i+id)%5],mist,haze));
        DrawTriangle3D(br,al,bl,tint(rock[(i+id+1)%5],mist,haze));
        DrawTriangle3D(al,tip,bl,tint(rock[(i+id+2)%5],mist,haze));
        DrawLine3D(at,bt,tint(grass,cream,.59f));
    }
    for(int i=0;i<7;++i){
        float f=(i-3)/7.f;
        DrawLine3D(location(x+w*f,y+.018f,z-d*.41f),location(x+w*f,y+.018f,z+d*.41f),Fade((Color){239,255,230,255},.12f));
    }
    for(int i=0;i<13;++i){
        unsigned seed=(unsigned)(773*id+4*i);
        float lx=x+w*(i%2?.40f:-.40f)+.19f*(randf(seed)-.5f),lz=z+d*(randf(seed+1)-.5f)*.80f;
        float h=.07f+.19f*randf(seed+2);
        DrawCylinderEx(location(lx,y,lz),location(lx+.035f,y+h,lz),.034f,.011f,4,(Color){80,140,131,255});
        if(i%3==0)DrawSphereEx(location(lx+.035f,y+h+.018f,lz),.066f,3,6,i%2?coral:gold);
    }
    if(id!=6){
        float x0=x+a*.75f,z0=z+b*.68f;
        DrawCylinder(location(x0,y+.17f,z0),.07f,.11f,.34f,6,(Color){84,95,133,255});
        DrawSphereEx(location(x0,y+.40f,z0),.115f,4,8,id==3?mint:gold);
        // The thin waterfalls are purely decorative.
        if(id%2==1){
            float x1=x-a-.055f,z1=z-b*.28f;
            // Vertical faceted cascade from the rim. Fade with height in separate strips.
            for(int i=0;i<5;++i){
                float h0=y-i*.35f,h1=h0-.35f;
                Color water=Fade((Color){162,237,254,255},.49f-i*.085f);
                Vector3 aa=location(x1-.03f,h0,z1-.17f),bb=location(x1-.03f,h0,z1+.17f);
                Vector3 cc=location(x1-.03f,h1,z1+.12f),dd=location(x1-.03f,h1,z1-.12f);
                quad(aa,bb,cc,dd,water);quad(bb,aa,dd,cc,water);
            }
        }
    }
    if(fabsf(pos.x-x)<a-.08f && fabsf(pos.z-z)<b-.08f && pos.y>=y && pos.y-y<2.3f){
        float rad=.25f+.12f*(pos.y-y);
        DrawCircle3D(location(pos.x,y+.010f,pos.z),rad,location(1,0,0),90,Fade(ink,.32f-(pos.y-y)*.09f));
    }
}
static void ledge(int id,float x,float y,float w) {
    Vector2 p=map2(x-w/2,y);float wide=w*px_per_unit();
    if(p.x>W+40*U||p.x+wide< -40*U)return;
    Color top=id==3?mint:(Color){230,162,145,255};
    float a=p.x,b=p.x+wide,h=p.y;
    Vector2 shape[]={ {a,h},{a+9*U,h+25*U},{a+wide*.23f,h+74*U},
        {a+wide*.59f,h+112*U},{a+wide*.84f,h+51*U},{b-8*U,h+29*U},{b,h} };
    const Color stone[]={{69,53,102,255},{95,68,113,255},{58,46,94,255},{118,79,118,255},{85,63,109,255},{102,75,120,255}};
    Vector2 c={a+wide*.52f,h+11*U};
    for(int i=0;i<6;++i)DrawTriangle(c,shape[i],shape[i+1],stone[(i+id)%6]);
    DrawRectangleGradientV((int)a,(int)h,(int)wide,15*U,top,Fade(top,.20f));
    DrawLineEx((Vector2){a,h},(Vector2){b,h},2.2f*U,tint(top,cream,.40f));
    for(unsigned i=1;i<12;++i){
        unsigned seed=(unsigned)id*43+i*47;
        float xx=a+wide*i/12, yy=h-(3+6*randf(seed))*U;
        DrawLineEx((Vector2){xx,h},(Vector2){xx+3*U,yy},(1+randf(seed+1))*U,Fade(top,.79f));
        if(i%3==0)DrawCircleV((Vector2){xx+3*U,yy},2.15f*U,cream);
    }
    if(id!=6){
        float lx=b-29*U,ly=h-37*U;
        DrawLineEx((Vector2){lx,h},(Vector2){lx,ly},3*U,(Color){124,94,135,255});
        DrawCircleGradient((int)lx,(int)ly,31*U,Fade(id==3?mint:gold,.46f),BLANK);
        DrawPoly((Vector2){lx,ly},4,7*U,0,id==3?mint:gold);
        DrawLineEx((Vector2){lx-9*U,ly-6*U},(Vector2){lx+9*U,ly-6*U},2*U,(Color){68,52,90,255});
    }
}
int64_t cl_platform(int64_t i,int64_t x,int64_t h,int64_t z,int64_t w,int64_t d){
    if(!headless){if(view==1)island((int)i,x*.01f,h*.01f,z*.01f,w*.01f,d*.01f);else ledge((int)i,x*.01f,h*.01f,w*.01f);}
    return 0;
}
static void crystal(float x,float y,float z) {
    float angle=T*2.2f+x, r=.169f;
    Vector3 peak={x,y+.27f,z},bottom={x,y-.23f,z};
    for(int i=0;i<5;++i){
        float a=angle+i*TAU/5, b=angle+(i+1)*TAU/5;
        Vector3 p={x+r*cosf(a),y,z+r*sinf(a)},q={x+r*cosf(b),y,z+r*sinf(b)};
        DrawTriangle3D(peak,q,p,tint(gold,cream,i*.14f));
        DrawTriangle3D(bottom,p,q,tint(gold,coral,.20f+i*.13f));
    }
}
static void marker3(int kind,float x,float y,float z) {
    if(kind==1){
        float bob=.65f+sinf(T*3+x)*.085f;
        DrawCircle3D(location(x,y+.018f,z),.31f,location(1,0,0),90,Fade(gold,.85f));
        crystal(x,y+bob,z);
        for(int i=0;i<4;++i){float ang=T*1.6f+i*TAU/4;
            DrawSphereEx(location(x+cosf(ang)*.33f,y+bob+.21f*sinf(ang*2),z+sinf(ang)*.33f),.038f,3,5,cream);}
        return;
    }
    Color c=kind==3?mint:lilac;
    DrawCylinder(location(x,y+.05f,z),.61f,.65f,.10f,12,(Color){119,91,139,255});
    for(int i=0;i<12;++i){float a=PI_F*i/12,b=PI_F*(i+1)/12;
        float ax=x+cosf(a)*.53f,bx=x+cosf(b)*.53f,ay=y+.81f+sinf(a)*.60f,by=y+.81f+sinf(b)*.60f;
        DrawCylinderEx(location(ax,ay,z),location(bx,by,z),.059f,.059f,5,c);}
    for(int s=-1;s<=1;s+=2)DrawCylinderEx(location(x+s*.53f,y,z),location(x+s*.53f,y+.83f,z),.085f,.056f,6,tint(c,ink,.2f));
    if(kind==3)for(int i=0;i<4;++i)DrawCircle3D(location(x,y+.55f,z),.23f+.062f*i,location(0,1,0),14*i+sinf(T)*18,Fade(c,.45f));
}
static void marker2(int kind,float x,float y){
    Vector2 p=map2(x,y);if(p.x< -100*U||p.x>W+100*U)return;
    if(kind==1){
        p.y-=(58+7*sinf(T*3+x))*U;
        DrawCircleGradient((int)p.x,(int)p.y,54*U,Fade(gold,.47f),BLANK);
        DrawPoly(p,4,17*U,0,coral);DrawPoly((Vector2){p.x,p.y-2*U},4,13*U,0,gold);
        DrawPoly((Vector2){p.x-2*U,p.y-3*U},4,6*U,0,cream);
        DrawCircleLinesV(p,25*U,Fade(gold,.41f));
        return;
    }
    Color c=kind==3?mint:lilac;
    DrawCircleGradient((int)p.x,(int)(p.y-56*U),72*U,Fade(c,.40f),BLANK);
    panel((Rectangle){p.x-34*U,p.y-122*U,68*U,122*U},Fade(ink,.74f),c);
    DrawEllipse((int)p.x,(int)(p.y-64*U),17*U,40*U,Fade(c,.17f));
    DrawEllipseLines((int)p.x,(int)(p.y-64*U),17*U,40*U,c);
    center(kind==3?"OPEN":"EXIT",p.x,p.y-33*U,13,c);
}
int64_t cl_marker(int64_t kind,int64_t x,int64_t y,int64_t z){
    if(!headless){if(view==1)marker3((int)kind,x*.01f,y*.01f,z*.01f);else marker2((int)kind,x*.01f,y*.01f);}
    return 0;
}
static void hero3(void){
    if(pos.y< -2.3f)return;
    float dx=dir.x,dz=dir.z,len=hypotf(dx,dz);
    if(len<.1f){dx=0;dz=-1;}else{dx/=len;dz/=len;}
    float bob=.020f*sinf(T*15), y=pos.y;
    Color suit={249,233,205,255}, boots={52,50,87,255};
    Vector3 body=location(pos.x,y+.32f+bob,pos.z);
    DrawSphereEx(body,.225f,5,10,(Color){195,181,205,255});
    DrawSphereEx(location(body.x,body.y+.097f,body.z),.217f,6,12,suit);
    Vector3 visor=location(pos.x+dx*.147f,y+.455f+bob,pos.z+dz*.147f);
    DrawSphereEx(visor,.119f,5,10,boots);
    for(int s=-1;s<=1;s+=2){
        float sy=s*.024f*sinf(T*16);
        DrawSphereEx(location(pos.x+dz*s*.114f+dx*sy,y+.086f,pos.z-dx*s*.114f+dz*sy),.103f,4,8,boots);
        DrawSphereEx(location(visor.x+dx*.103f+dz*s*.047f,visor.y+.018f,visor.z+dz*.103f-dx*s*.047f),.024f,4,6,mint);
    }
    DrawCylinder(location(pos.x,y+.283f,pos.z),.229f,.192f,.071f,10,coral);
    Vector3 tie=location(pos.x-dx*.182f,y+.31f,pos.z-dz*.182f);
    for(int i=0;i<4;++i){float k=(i+1)*.10f;
        Vector3 p=location(pos.x-dx*(.18f+k)+dz*.04f*sinf(T*11-i),y+.29f+.052f*sinf(T*12-i),pos.z-dz*(.18f+k)-dx*.04f*sinf(T*11-i));
        DrawCylinderEx(tie,p,.049f,.049f,5,tint(coral,gold,i*.12f));tie=p;}
    DrawCircle3D(location(pos.x,y+.70f+bob,pos.z),.074f,location(0,1,0),0,Fade(mint,.72f));
}
static void hero2(void){
    Vector2 p=map2(pos.x,pos.y);float s=U, d=dir.x<0?-1:1;
    DrawCircleGradient((int)p.x,(int)(p.y-37*s),63*s,Fade(gold,.19f),BLANK);
    DrawEllipse((int)p.x,(int)(p.y+1*s),24*s,5*s,Fade(ink,.76f));
    DrawLineEx((Vector2){p.x-9*s,p.y-29*s},(Vector2){p.x-d*31*s,p.y-(25+sinf(T*17)*7)*s},5*s,coral);
    for(int i=-1;i<=1;i+=2){float k=i*sinf(T*13)*4*s;
        DrawRectangleRounded((Rectangle){p.x+i*9*s-6*s+k,p.y-12*s,14*s,12*s},.45f,5,ink);}
    DrawRectangleRounded((Rectangle){p.x-17*s,p.y-39*s,34*s,32*s},.59f,8,(Color){171,144,178,255});
    DrawCircleV((Vector2){p.x,p.y-47*s},22*s,cream);
    DrawRectangleRounded((Rectangle){p.x+(d>0?-8:-20)*s,p.y-55*s,28*s,17*s},.80f,8,ink);
    DrawCircleV((Vector2){p.x+(d>0?3:-11)*s,p.y-46*s},2.8f*s,mint);
    DrawCircleV((Vector2){p.x+(d>0?12:-2)*s,p.y-46*s},2.8f*s,mint);
    DrawLineEx((Vector2){p.x-14*s,p.y-29*s},(Vector2){p.x+14*s,p.y-29*s},5*s,coral);
}

static void controls(void){
    const char *help=view==1?"WASD / ARROWS   Move     SPACE   Jump     TAB   Worlds":"A D / ARROWS   Move     SPACE   Jump     TAB   Worlds";
    float w=width(help,16)+37*U;
    panel((Rectangle){W/2.f-w/2,H-56*U,w,36*U},Fade(ink,.79f),Fade(lilac,.5f));
    center(help,W/2.f,H-49*U,16,cream);
}
static void hud(void){
    Rectangle m=menu_button();panel(m,Fade(ink,.79f),Fade(lilac,.62f));
    center("WORLDS",m.x+m.width/2,m.y+10*U,17,cream);
    center(view==1?"01  /  SKYBOUND":"02  /  LANTERN RUN",W/2.f,22*U,25,cream);
    center("Collect three lights and find the portal",W/2.f,54*U,16,Fade(cream,.89f));
    Rectangle s={W-155*U,17*U,135*U,52*U};panel(s,Fade(ink,.79f),Fade(gold,.52f));
    for(int i=0;i<3;++i)DrawPoly((Vector2){s.x+(22+i*22)*U,s.y+s.height/2},4,7.5f*U,0,i<shards?gold:Fade(lilac,.32f));
    text(TextFormat("%d/3",shards),s.x+91*U,s.y+15*U,16,cream);
    if(!won){controls();return;}
    DrawRectangle(0,0,W,H,Fade(ink,.55f));
    Rectangle msg={W*.5f-262*U,H*.54f-117*U,524*U,235*U};panel(msg,Fade(ink,.97f),Fade(mint,.74f));
    center("T H R E E   L I G H T S   R E S T O R E D",W*.5f,msg.y+24*U,16,mint);
    center("Trail complete",W*.5f,msg.y+59*U,54,cream);
    Rectangle n=next_button();panel(n,Fade(mint,.29f),mint);
    center(view==1?"PLAY LANTERN RUN":"PLAY SKYBOUND",W*.5f,n.y+13*U,19,cream);
    panel(m,Fade(ink,.88f),Fade(lilac,.62f));center("WORLDS",m.x+m.width/2,m.y+10*U,17,cream);
}
int64_t cl_end(void){
    if(headless)return 0;
    if(view==1){hero3();EndMode3D();}
    if(view==2)hero2();
    if(view&&!mobile())hud();
    EndDrawing();
#ifdef __ANDROID__
    atomic_store(&ui_frame,(unsigned)(32|view|(shards<<2)|(won<<4)));
#endif
    if(mobile()&&!log_shown) {
        log_shown=1;
        TraceLog(LOG_INFO,"CLOUDLINE: ready tracks=%d art=%d viewport=%dx%d",tracks,
                 (cover.id!=0)+(ridge_art.id!=0)+(sky_art.id!=0),W,H);
    }
    if(gallery){
        if(frame==1)TakeScreenshot("01-cloudline.png");
        if(view==1 && leg==0 && leap && pos.y>1.10f && !(gallery&2)){TakeScreenshot("02-skybound.png");gallery|=2;}
        if(view==2 && leg==0 && leap && pos.y>1.10f && !(gallery&4)){TakeScreenshot("03-lantern-run.png");gallery|=4;}
    }
    return 0;
}
int64_t cl_close(void){
    if(test){expect(completed==3 && fall_test==2,"did not complete both worlds and exercise respawn");puts("Cloudline: both worlds completed");}
    if(headless)return 0;
    if(sounds){for(int i=0;i<2;++i){if(got_tracks[i])UnloadMusicStream(music[i]);if(music_bytes[i])UnloadFileData(music_bytes[i]);}CloseAudioDevice();}
    if(cover.id)UnloadTexture(cover);
    if(ridge_art.id)UnloadTexture(ridge_art);
    if(sky_art.id)UnloadTexture(sky_art);
    if(face.texture.id!=GetFontDefault().texture.id)UnloadFont(face);
    if(small_face.texture.id!=GetFontDefault().texture.id)UnloadFont(small_face);
#ifdef __ANDROID__
    atomic_store(&ui_frame,0);
#endif
    CloseWindow();return 0;
}
