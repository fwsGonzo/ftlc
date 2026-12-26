#include "art.h"
static Font title,body;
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

static void overlay(Game *g,int pick,int paused) {
    Color milk=rgb(0xfff1dd),soft=rgb(0xbdb7d9),mint=rgb(0x6dffdd),gold=rgb(0xffbd67);
    Color tone[]={WHITE,rgb(0x56eaff),rgb(0xdfa5ff),mint};
    const char *modes[]={"","PULSE","VORTEX","MIRROR"};
    DrawRectangleGradientV(0,0,1200,138,rgb(0x09091b),Fade(rgb(0x0a0a20),0));
    for (int i=0;i<3;i++) {
        int x=26+i*10;
        tri(x,46,x+8,17,x+10,46,gold);
    }
    text(title,"SUNFALL",67,14,34,1,milk);
    text(body,TextFormat("HULL    %02d",g->shields),29,61,16,1,soft);
    for (int i=0;i<6;i++) DrawRectangle(133+i*17,66,13,7,i<g->shields?mint:rgb(0x433456));
    text(body,TextFormat("SERAPH    /    %02d",g->wave),509,15,19,2,milk);
    DrawRectangle(385,45,430,8,rgb(0x422744));
    DrawRectangle(385,45,(int)(430*g->hp/g->maxhp),8,rgb(0xff714f));
    for (int i=1;i<20;i++) DrawRectangle(385+i*430/20,45,2,8,rgb(0x3d1833));
    text(body,"SCORE",941,27,16,2,soft);
    text(title,TextFormat("%07d",g->score),1024,16,30,1,milk);
    text(body,g->manual?"PILOT  /  MANUAL":"AUTO  /  MOVE TO PLAY",955,62,15,1,mint);
    for (int i=0;i<30;i++) DrawRectangle(28+i*6,664,4,5,i<30*(1-g->cooldown/1.3)?mint:rgb(0x50416e));
    text(body,"SHIFT    DASH",28,635,16,1,milk);
    text(body,"MOVE   WASD     /     PAUSE   SPACE     /     RESET   R",718,650,16,1,soft);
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
    text(body,TextFormat("%03d HOSTILE     /     %02d KILLS",active_shots(g,1),g->kills),
         529,746,14,1,soft);
    text(body,"TAB    EDIT C",842,728,18,1,mint);
    disk(1010,739,5,rejected?rgb(0xff7670):gold);
    text(body,busy?"BUILDING":TextFormat("FTLC   /   v%02d",version),1029,727,19,1,gold);
    if (paused || g->shields<=0 || g->defeat>0) {
        const char *msg=paused?"PAUSED":!g->shields?"HULL LOST":"SERAPH DOWN";
        int width=MeasureTextEx(title,msg,46,2).x;
        DrawRectangle(0,325,1200,100,Fade(rgb(0x0b0a21),.8f));
        text(title,msg,600-width/2,335,46,2,milk);
        const char *subtitle=paused?"SPACE TO RESUME":!g->shields?"R TO TRY AGAIN":TextFormat("BONUS  + %d",1000*g->wave);
        text(body,subtitle,600-MeasureTextEx(body,subtitle,16,1).x/2,395,16,1,gold);
    }
}

static Font load_font(const char *name) {
    Font f=LoadFontEx(name,56,NULL,0);
    SetTextureFilter(f.texture,TEXTURE_FILTER_BILINEAR);
    return f;
}

static void play(void) {
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(1200,780,"SUNFALL   /   FTLC live C");
    if (!IsWindowReady()) exit(1);
    title=load_font("/System/Library/Fonts/Supplemental/Arial Black.ttf");
    body=load_font("/System/Library/Fonts/Supplemental/Arial Bold.ttf");
    SetTargetFPS(60);
    Game g={0};
    int pick=1,paused=0;
    double poll=0;
    while (!WindowShouldClose()) {
        if (publish()) {
            applied=GetTime();
            redirected=0;
            printf("pid=%d v=%d %s frame=%d score=%d state=%p\n",getpid(),version,
                   rejected?"rejected":"loaded",g.frame,g.score,(void*)&g);
            fflush(stdout);
        }
        controls(&pick,&paused);
        if (!busy && GetTime()>=poll) {
            poll=GetTime()+0.04;
            observe(snapshot(pick));
        }
        if (!editing && IsKeyPressed(KEY_R)) {g=(Game){0};paused=0;}
        g.dx=(IsKeyDown(KEY_D)||IsKeyDown(KEY_RIGHT))-(IsKeyDown(KEY_A)||IsKeyDown(KEY_LEFT));
        g.dy=(IsKeyDown(KEY_S)||IsKeyDown(KEY_DOWN))-(IsKeyDown(KEY_W)||IsKeyDown(KEY_UP));
        g.boost=IsKeyPressed(KEY_LEFT_SHIFT)||IsKeyPressed(KEY_RIGHT_SHIFT);
        if (editing) g.dx=g.dy=g.boost=0;
        if (g.dx||g.dy||g.boost) g.manual=1;
        g.dt=fmin(GetFrameTime(),0.033);
        if (!paused || !g.frame) {
            int mode=g.mode;
            run(&g);
            if (mode!=3 && g.mode==3) redirected=active_shots(&g,4);
            g.frame++;
        }
        BeginDrawing();
        ClearBackground(BLACK);
        sky(g.time,(g.x-600)*0.04);
        boss(&g);
        weapons(&g);
        if (g.shields>0) ship(&g);
        overlay(&g,pick,paused);
        EndDrawing();
    }
    UnloadFont(title);
    UnloadFont(body);
    CloseWindow();
}
