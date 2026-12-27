static Color rgb(unsigned v) { return unpack(v|0xff000000); }
static int editing, replace;
static char draft[sizeof expression];
static double applied;
static int redirected;

static void controls(int *pick,int *paused) {
    if (IsKeyPressed(KEY_TAB)) {
        editing=!editing;
        strcpy(draft,expression);
        replace=1;
        return;
    }
    if (!editing) {
        for (int i=1;i<=3;i++) if (IsKeyPressed(KEY_ZERO+i)) *pick=i;
        if (IsKeyPressed(KEY_SPACE)) *paused=!*paused;
        return;
    }
    for (int c=GetCharPressed();c;c=GetCharPressed()) {
        if (c<32 || c>126) continue;
        if (replace) {draft[0]=0; replace=0;}
        size_t n=strlen(draft);
        if (n+1<sizeof draft) {draft[n]=c; draft[n+1]=0;}
    }
    if ((IsKeyPressed(KEY_BACKSPACE)||IsKeyPressedRepeat(KEY_BACKSPACE)) && *draft) {
        draft[replace ? 0 : strlen(draft)-1]=0;
        replace=0;
    }
    if (IsKeyPressed(KEY_ENTER) && *draft) {
        strcpy(expression,draft);
        replace=1;
    }
}

static void text(Font font,const char *str,int x,int y,int size,float spacing,Color c) {
    DrawTextEx(font,str,pt(x,y),size,spacing,c);
}

static void overlay(FrameState *g,int pick,int paused) {
    Color milk=rgb(0xfff1dd),soft=rgb(0xbdb7d9),mint=rgb(0x6dffdd),gold=rgb(0xffbd67);
    Color tone[]={WHITE,rgb(0x56eaff),rgb(0xdfa5ff),mint};
    const char *modes[]={"","PULSE","VORTEX","MIRROR"};
    if (editing) {
        DrawRectangle(22,110,406,141,Fade(rgb(0x09091b),0.95));
        DrawRectangle(22,110,4,141,rejected?rgb(0xff6346):mint);
        text(body,"HOSTILE VELOCITY    /    C EXPRESSION",41,126,15,1,soft);
        text(body,TextFormat("return  %s%s",draft,replace?";":"_"),41,159,23,0,milk);
        text(body,"0  freeze      -1  reverse      1  resume",41,194,16,0,soft);
        text(body,"ENTER   COMPILE       TAB   CLOSE",41,222,15,1,mint);
    } else if (redirected && GetTime()-applied<1.5) {
        text(title,TextFormat("%d REFLECTED",redirected),32,111,25,1,mint);
    }
    DrawRectangle(0,700,1200,80,rgb(0x0c0c20));
    DrawRectangle(0,700,1200,1,rgb(0x433757));
    for (int i=1;i<=3;i++) {
        int x=25+(i-1)*156, on=i==g->mode;
        Color c=on?tone[i]:soft;
        if (on) DrawRectangle(x,700,136,3,c);
        DrawRectangleRounded((Rectangle){x,725,28,28},0.3f,5,on?c:rgb(0x322c48));
        text(title,TextFormat("%i",i),x+7,726,20,0,on?rgb(0x100f24):milk);
        text(body,modes[i],x+40,728,18,1,c);
    }
    DrawRectangle(504,718,1,42,rgb(0x3c3550));
    text(body,rejected?"EDIT ERROR   /   LAST GOOD CODE":TextFormat("LIVE C    /    %s",files[pick]),
         529,719,17,1,rejected?rgb(0xff7670):milk);
    text(body,TextFormat("%03d HOSTILE     /     %02d KILLS",g->hostile,g->kills),
         529,746,14,1,soft);
    text(body,"TAB    EDIT C",842,728,18,1,mint);
    DrawCircle(1010,739,5,rejected?rgb(0xff7670):gold);
    text(body,busy?"BUILDING":TextFormat("FTLC   /   v%02d",version),1029,727,19,1,gold);
    if (paused || g->shields<=0 || g->defeat>0) {
        const char *msg=paused?"PAUSED":!g->shields?"HULL LOST":"SERAPH DOWN";
        int width=MeasureTextEx(title,msg,46,2).x;
        DrawRectangle(0,325,1200,100,Fade(rgb(0x0b0a21),.8f));
        text(title,msg,600-width/2,335,46,2,milk);
        const char *subtitle=paused?"SPACE TO RESUME":!g->shields?"R TO TRY AGAIN":TextFormat("BONUS  + %d",1000*g->kills);
        text(body,subtitle,600-MeasureTextEx(body,subtitle,16,1).x/2,395,16,1,gold);
    }
}

static Font load_font(const char *name) {
    Font f=LoadFontEx(name,56,NULL,0);
    SetTextureFilter(f.texture,TEXTURE_FILTER_BILINEAR);
    return f;
}

#include "proof/panel.h"

static void play(void) {
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(tracing?1440:1200,780,"SUNFALL   /   FTLC live C");
    if (!IsWindowReady()) exit(1);
    title=load_font("/System/Library/Fonts/Supplemental/Arial Black.ttf");
    body=load_font("/System/Library/Fonts/Supplemental/Arial Bold.ttf");
    if (tracing) {
        mono=load_font("/System/Library/Fonts/Supplemental/Courier New Bold.ttf");
        printf("window ready pid=%d\n",getpid());
        fflush(stdout);
    }
    SetTargetFPS(60);
    int pick=1,paused=0;
    double poll=0;
    while (!WindowShouldClose()) {
        if (publish()) {
            applied=GetTime();
            redirected=0;
            printf("pid=%d v=%d %s frame=%d score=%d state=%p\n",getpid(),version,
                   rejected?"rejected":"loaded",io.frame,io.score,io.data);
            fflush(stdout);
        }
        controls(&pick,&paused);
        if (!busy && GetTime()>=poll) {
            poll=GetTime()+0.04;
            observe(snapshot(pick));
        }
        if (!editing && IsKeyPressed(KEY_R)) {memset(io.data,0,layout.size); io.manual=io.frame=0; invoke(INITIALIZE);paused=0;}
        io.dx=(IsKeyDown(KEY_D)||IsKeyDown(KEY_RIGHT))-(IsKeyDown(KEY_A)||IsKeyDown(KEY_LEFT));
        io.dy=(IsKeyDown(KEY_S)||IsKeyDown(KEY_DOWN))-(IsKeyDown(KEY_W)||IsKeyDown(KEY_UP));
        io.boost=IsKeyPressed(KEY_LEFT_SHIFT)||IsKeyPressed(KEY_RIGHT_SHIFT);
        if (editing) io.dx=io.dy=io.boost=0;
        if (io.dx||io.dy||io.boost) io.manual=1;
        io.dt=fmin(GetFrameTime(),0.033);
        if (!paused || !io.frame) {
            int mode=io.mode;
            invoke(STEP);
            if (mode!=3 && io.mode==3) redirected=io.returned;
        }
        BeginDrawing();
        ClearBackground(BLACK);
        if (tracing) BeginMode2D((Camera2D){.offset={0,76},.zoom=0.78f});
        invoke(DRAW);
        overlay(&io,pick,paused);
        if (tracing) {EndMode2D(); panel(pick);}
        EndDrawing();
    }
    if (tracing) UnloadFont(mono);
    UnloadFont(title);
    UnloadFont(body);
    CloseWindow();
}
