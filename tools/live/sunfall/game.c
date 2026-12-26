// Edit while playing. All three modules use this simulation and the same shot pool.
#define SPEED 400
#define HULL 6
#define TAU 6.28318530718
#define RED 1
#define BLUE 2
#define SPARK 3
#define RETURN 4
#define VIOLET 5

static void spawn(Game *g, int kind, double x, double y, double vx, double vy, double life) {
    Shot *s = &g->shots[g->cursor];
    g->cursor = (g->cursor+1)%CAPACITY;
    s->x=x; s->y=y; s->vx=vx; s->vy=vy; s->life=life; s->age=0;
    s->kind=kind; s->id=++g->serial;
}

static void burst(Game *g, double x, double y, int count) {
    for (int i=0;i<count;i++) {
        double a=i*2.4+g->time, speed=65+(i*71)%280;
        spawn(g,SPARK,x,y,speed*cs(a),speed*sn(a),0.16+0.013*(i%20));
    }
}

static void damage(Game *g, double n) {
    if (g->defeat>0) return;
    g->hp-=n;
    g->score+=10;
    g->hit=0.055;
    if (g->hp<=0) {
        g->hp=0;
        g->defeat=1.7;
        g->kills++;
        g->score+=1000*g->wave;
        for (int i=0;i<CAPACITY;i++) if (g->shots[i].kind==RED) g->shots[i].life=0;
        burst(g,g->bx,g->by,144);
    }
}

static void next_wave(Game *g) {
    g->wave++;
    g->maxhp=530+g->wave*80;
    g->hp=g->maxhp;
    g->attack=0;
    if (g->shields<HULL) g->shields++;
}

static void pilot(Game *g) {
    double dt=g->dt, dx=g->dx, dy=g->dy;
    if (!g->manual) {
        dx=(600+255*sn(g->time*1.42)-g->x)*0.014;
        dy=(576+47*cs(g->time*2.2)-g->y)*0.014;
    }
    double len=root(dx*dx+dy*dy);
    if (len>1) {dx/=len;dy/=len;}
    if (g->boost && g->cooldown<=0) {
        g->dash=0.16;
        g->invincible=0.32;
        g->cooldown=1.3;
        burst(g,g->x,g->y,18);
    }
    double speed=g->dash>0 ? 1320 : SPEED;
    g->vx+=(dx*speed-g->vx)*dt*18;
    g->vy+=(dy*speed-g->vy)*dt*18;
    g->x+=g->vx*dt; g->y+=g->vy*dt;
    if (g->x<36) g->x=36;
    if (g->x>1164) g->x=1164;
    if (g->y<320) g->y=320;
    if (g->y>661) g->y=661;
    g->aim=angle(g->by-g->y,g->bx-g->x);
}

static void combat(Game *g);
static void steer(Game *g, Shot *s);

static void update(Game *g) {
    if (!g->frame) {
        g->x=600; g->y=596; g->shields=HULL;
        next_wave(g);
    }
    if (g->shields<=0) return;
    double dt=g->dt;
    g->time+=dt;
    g->hit-=dt; g->cooldown-=dt; g->dash-=dt; g->invincible-=dt;
    g->bx=600+164*sn(g->time*0.87);
    g->by=207+27*sn(g->time*1.82);
    pilot(g);
    if (g->defeat>0) {
        g->defeat-=dt;
        if (g->defeat<=0) next_wave(g);
    } else {
        g->fire-=dt;
        g->attack-=dt*(1+0.05*g->wave);
        combat(g);
    }
    for (int i=0;i<CAPACITY;i++) {
        Shot *s=&g->shots[i];
        if (s->life<=0) continue;
        double rate=s->kind==RED ? flow(g,s) : 1;
        s->age+=dt;
        if (rate!=0) s->life-=dt;
        steer(g,s);
        s->x+=s->vx*dt*rate; s->y+=s->vy*dt*rate;
        if (s->x<0 || s->x>1200 || s->y<0 || s->y>706) s->life=0;
        if (s->kind==SPARK) continue;
        if (s->kind==RED) {
            double x=s->x-g->x, y=s->y-g->y;
            if (x*x+y*y<196 && g->invincible<=0) {
                s->life=0;
                g->invincible=1.15;
                if (g->manual) g->shields--;
                burst(g,g->x,g->y,25);
            }
        } else {
            double x=s->x-g->bx,y=s->y-g->by;
            if (x*x+y*y<3600 && g->defeat<=0) {
                s->life=0;
                damage(g,s->kind==RETURN ? 2 : 1);
                burst(g,s->x,s->y,3);
            }
        }
    }
}
