// Procedural dusk, orbital machinery and the two ships. World units are pixels.
typedef unsigned Color;
static Color rgb(unsigned hex) { return 0xff000000u|hex; }
static Color Fade(Color c,double a) {
    return (c&0xffffffu) | ((unsigned)(255*(a>1 ? 1 : a<0 ? 0 : a))<<24);
}
#define WHITE 0xffffffffu
#define PI 3.14159265359
#define DEG2RAD (PI/180)
static double absolute(double x) { return x<0 ? -x:x; }
static double minimum(double x,double y) { return x<y ? x:y; }
static double noise(int i) {
    unsigned a=(unsigned)i*2654435769u;
    a=(a^(a>>16))*2246822519u;
    return (a^(a>>13))/4294967296.f;
}

static void sky(double t,double shift) {
    gradient(0,0,1200,493,rgb(0x100e30),rgb(0xad4366));
    gradient(0,330,1200,166,Fade(rgb(0xe87266),0),rgb(0xffb575));
    for (int i=0;i<245;i++) {
        double x=noise(i)*1200,y=noise(i+423)*350;
        double b=0.5f+0.35f*sn(t*2+i);
        disk(x,y,i%14?0.9f:1.8f,Fade(rgb(0xffebbe),b));
        if (!(i%14)) {
            line(x-5,y,x+5,y,1,Fade(WHITE,b));
            line(x,y-5,x,y+5,1,Fade(WHITE,b));
        }
    }
    double sun=600-shift*0.2f;
    glow(sun,410,372,Fade(rgb(0xff6741),0.7f));
    for (int y=-138;y<96;y+=2) {
        double w=root(138*138-y*y);
        if (y<-55 || (y+150)%16>y/19+3)
            rect(sun-w,399+y,w*2+1,2,Fade(rgb(0xffdc89),0.72f-y*0.002f));
    }
    arc(sun,399,161,1,0,360,Fade(rgb(0xffdc89),0.5f));
    // Thin banks of luminous clouds and distant basalt ridges.
    for (int i=0;i<65;i++) {
        double x=rem(noise(i)*1550+t*(5+i%5),1550)-220, y=234+noise(i+20)*228;
        double w=55+noise(900+i)*236;
        tri(x,y,x+w,y-3,x+w*0.29f,y-3-i%9,Fade(rgb(0xffaf91),0.19f));
    }
    for (int layer=0;layer<3;layer++) {
        Color c=rgb(layer==0 ? 0x9a4261 : layer==1 ? 0x572d54 : 0x301e45);
        for (int i=-2;i<24;i++) {
            double x=i*60-shift*(layer+1)*0.45f;
            double h=(0.4f+noise(i+layer*39))*(50+absolute(x-600)*0.23f)*(1-0.2f*layer);
            tri(x-157,495,x+141,495,x,495-h,c);
        }
    }
    gradient(0,494,1200,230,rgb(0x71355e),rgb(0x100e2d));
    for (int i=0;i<410;i++) {
        double p=noise(i+33), y=495+p*p*223;
        double x=noise(i+1000)*1230-20+12*sn(t*1.1f+i);
        int light=absolute(x-sun)<(0.5f+noise(i+900))*130;
        line(x,y,x+noise(i+222)*(32+p*90),y,1+p*2,Fade(rgb(light?0xffb161:0xba7292),light?0.53f-0.4f*p:0.2f));
    }
    for (int side=-1;side<=1;side+=2) {
        for (int i=0;i<23;i++) {
            double x=600+side*(275+i*17)-shift, w=16+noise(i+57)*42;
            double h=10+noise(i+side*31)*i*6;
            rect(x-w/2,497-h,w,h+3,rgb(0x231938));
            if (i%3==0) {
                line(x,497-h,x,470-h,2,rgb(0x231938));
                disk(x,470-h,2,rgb(0xff654e));
            }
            for (int k=0;k<h/10;k++)
                if (noise(k+i)>0.52f) rect(x-5,501-h+9*k,8,2,rgb(0xe87a62));
        }
        for (int i=0;i<7;i++) {
            double x=600+side*(402+38*i)-shift*2, y=665-noise(i+32*side)*130;
            tri(x-148,720,x+91,720,x,y,rgb(0x160f2a));
            tri(x,y,x+side*15,y+51,x+side*43,y-74,rgb(0x160f2a));
        }
    }
    gradient(0,570,1200,141,Fade(rgb(0x0a0921),0),rgb(0x0a0921));
}

static void boss(Game *g) {
    double x=g->bx,y=g->by,t=g->time;
    if (g->defeat>0) {
        double r=(1.7f-g->defeat)*445;
        if (r>10) arc(x,y,r,7,0,360,Fade(rgb(0xffdc8c),g->defeat/2));
        glow(x,y,420,Fade(rgb(0xffbc61),g->defeat/2));
        return;
    }
    Color gold=rgb(0xffbc5e), light=rgb(0xffebbd), ink=rgb(0x100c27);
    Color armor=rgb(0x373058),shade=rgb(0x211a3b),red=rgb(0xff483d);
    glow(x,y,187,Fade(red,0.65f));
    arc(x,y,112,2,0,360,Fade(gold,.68f));
    arc(x,y,98,1,0,360,gold);
    for (int i=0;i<12;i++) {
        double a=i*30+t*13;
        arc(x,y,106,5,a,a+22,light);
        double u=cs(a*DEG2RAD),v=sn(a*DEG2RAD);
        line(x+u*116,y+v*116,x+u*126,y+v*126,2,gold);
    }
    for (int s=-1;s<=1;s+=2) {
        // Articulated, overlapping pinions. Each plate is cut into lit and dark facets.
        for (int i=5;i>=0;i--) {
            double a=x+s*(44+13*i), b=y-29+i*12;
            double u=x+s*(264-i*24+12*sn(t*1.9f+i*0.42f));
            double v=y-108+i*42+21*sn(t*2+i*0.36f);
            double m=a+(u-a)*0.53f,n=b+(v-b)*0.53f+14;
            tri(a,b-22,u+s*8,v-4,m,n+16,ink);
            tri(a,b-22,a,b+18,m,n+16,ink);
            tri(a,b-20,u,v,m,n+10,armor);
            tri(a,b-16,a,b+15,m,n+9,shade);
            tri(a,b-20,u,v,m,n-11,i%2?gold:light);
            tri(m,n-8,u,v,m,n+7,rgb(0x89516a));
            line(a,b-20,u,v,2,gold);
            line(a+s*8,b+1,m,n+1,3,i%2?red:gold);
            disk(m,n+1,3,light);
            if (i%2==0) {
                line(u,v,u+s*31,v-11,1,gold);
                disk(u+s*31,v-11,2,light);
            }
        }
        tri(x,y-26,x+s*93,y-102,x+s*63,y+26,ink);
        tri(x+s*14,y-26,x+s*87,y-91,x+s*63,y-8,light);
        tri(x+s*41,y-17,x+s*87,y-91,x+s*63,y+2,gold);
        tri(x+s*29,y+23,x+s*70,y+3,x+s*46,y+83,armor);
        tri(x+s*64,y+17,x+s*46,y+83,x+s*51,y+31,gold);
    }
    disk(x,y,65,ink);
    for (int i=0;i<6;i++) {
        double a=i*60-t*36;
        arc(x,y,62,10,a,a+54,armor);
        arc(x,y,62,2,a,a+54,gold);
        arc(x,y,46,4,-a,-a+42,red);
    }
    glow(x,y,56,red);
    tri(x,y-36,x-26,y,x,y+36,gold);
    tri(x,y-36,x+26,y,x,y+36,light);
    tri(x-18,y,x,y-23,x+18,y,red);
    tri(x-18,y,x,y+23,x+18,y,red);
    disk(x,y,g->hit>0?16:10,WHITE);
    if (g->hit>0) glow(x,y,87,Fade(WHITE,g->hit*9));
}

static void ship(Game *g) {
    double x=g->x,y=g->y,t=g->time;
    Color mint=rgb(0x54ffe7);
    if (g->invincible>0) {
        arc(x,y,39,2,0,360,mint);
        disk(x,y,38,Fade(mint,0.15f));
    }
    for (int s=-1;s<=1;s+=2) {
        double u=x+s*12;
        double h=(g->dash>0?92:33)+8*sn(61*t+s);
        glow(u,y+21,35,Fade(mint,.65f));
        tri(u-5,y+15,u+5,y+15,u-g->vx*0.017f,y+15+h,mint);
        tri(u-3,y+15,u+3,y+15,u,y+14+h*0.65f,WHITE);
        tri(x,y-25,x+s*38,y+21,x,y+10,rgb(0x08182f));
        tri(x+s*6,y-11,x+s*35,y+18,x+s*9,y+9,mint);
        tri(x+s*9,y-5,x+s*30,y+15,x+s*13,y+8,rgb(0x146095));
        tri(x,y-32,x+s*12,y+17,x,y+9,s>0?rgb(0x75dafa):WHITE);
        line(x+s*16,y-8,x+s*16,y+10,3,WHITE);
    }
    tri(x,y-18,x-6,y+7,x+6,y+7,rgb(0x0c1341));
    disk(x,y,4,WHITE);
}

static void weapons(Game *g) {
    if (g->mode==3 && g->defeat<=0 && g->shields>0) {
        for (int i=4;i>0;i--)
            line(g->x,g->y,g->bx,g->by,i*i*3,Fade(rgb(0x4bffca),0.38f/i));
        line(g->x,g->y,g->bx,g->by,5,WHITE);
        for (int j=-1;j<=1;j+=2) {
            double x=g->x,y=g->y;
            for (int i=1;i<=44;i++) {
                double p=i/44.f,u=g->x+(g->bx-g->x)*p+sn(p*29+g->time*18)*j*16*sn(p*PI);
                double v=g->y+(g->by-g->y)*p;
                line(x,y,u,v,2,rgb(0x9fffda));
                x=u; y=v;
            }
        }
    }
    for (int i=0;i<CAPACITY;i++) {
        Shot *s=&g->shots[i];
        if (s->life<=0) continue;
        double x=s->x,y=s->y;
        if (s->kind==3) {
            line(x,y,x-s->vx*.037f,y-s->vy*.037f,2.4f,Fade(rgb(0xffdb80),minimum(1,s->life*5)));
        } else if (s->kind==1) {
            Color c=rgb(g->mode==2 ? 0xff3387 : 0xff3b20);
            glow(x,y,16,Fade(c,.65f));
            line(x,y,x-s->vx*.05f,y-s->vy*.05f,5,Fade(c,.55f));
            disk(x,y,5.6f,rgb(0x641338));
            disk(x,y,4.7f,c);
            disk(x,y,2.8f,rgb(0xffebad));
        } else {
            Color c=rgb(s->kind==5?0xc37dff:s->kind==4?0x60ff98:0x19ecff);
            double u=x-s->vx*.034f,v=y-s->vy*.034f;
            line(x,y,u,v,8,Fade(c,.4f));
            line(x,y,u,v,4,c);
            line(x,y,(x+u)/2,(y+v)/2,2,WHITE);
        }
    }
}

static void hud(Game *g) {
    Color milk=rgb(0xfff1dd),soft=rgb(0xbdb7d9),mint=rgb(0x6dffdd),gold=rgb(0xffbd67);
    gradient(0,0,1200,138,rgb(0x09091b),Fade(rgb(0x0a0a20),0));
    for (int i=0;i<3;i++) {
        int x=26+i*10;
        tri(x,46,x+8,17,x+10,46,gold);
    }
    label(1,"SUNFALL",67,14,34,1,milk);
    label(0,"HULL",29,61,16,1,soft);
    label(0,number(g->shields,2),89,61,16,1,soft);
    for (int i=0;i<HULL;i++) rect(133+i*17,66,13,7,i<g->shields?mint:rgb(0x433456));
    label(0,"SERAPH    /",509,15,19,2,milk);
    label(0,number(g->wave,2),637,15,19,2,milk);
    rect(385,45,430,8,rgb(0x422744));
    rect(385,45,(int)(430*g->hp/g->maxhp),8,rgb(0xff714f));
    for (int i=1;i<20;i++) rect(385+i*430/20,45,2,8,rgb(0x3d1833));
    label(0,"SCORE",941,27,16,2,soft);
    label(1,number(g->score,7),1024,16,30,1,milk);
    label(0,g->manual?"PILOT  /  MANUAL":"AUTO  /  MOVE TO PLAY",955,62,15,1,mint);
    for (int i=0;i<30;i++) rect(28+i*6,664,4,5,i<30*(1-g->cooldown/1.3)?mint:rgb(0x50416e));
    label(0,"SHIFT    DASH",28,635,16,1,milk);
    label(0,"MOVE   WASD     /     PAUSE   SPACE     /     RESET   R",718,650,16,1,soft);
}

static void draw(Game *g) {
    sky(g->time,(g->x-600)*0.04);
    boss(g);
    weapons(g);
    if (g->shields>0) ship(g);
    hud(g);
}
