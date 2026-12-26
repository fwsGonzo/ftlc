// Curve existing enemy projectiles. Fire a five-way converging volley.
static void combat(Game *g) {
    g->mode=2;
    if (g->fire<=0) {
        for (int i=-2;i<=2;i++) {
            double a=g->aim+i*0.37;
            spawn(g,VIOLET,g->x,g->y,710*cs(a),710*sn(a),1.5);
        }
        g->fire=0.155;
    }
    if (g->attack<=0) {
        g->phase+=0.26;
        for (int i=0;i<8;i++) {
            double a=i*TAU/8+g->phase;
            spawn(g,RED,g->bx,g->by,280*cs(a),280*sn(a),3.2);
        }
        g->attack=0.093;
    }
}
static void steer(Game *g, Shot *s) {
    if (s->kind==RED) {
        double w=0.95*g->dt, vx=s->vx;
        s->vx-=s->vy*w;
        s->vy+=vx*w;
    }
    if (s->kind==VIOLET && s->age>0.18) {
        double a=angle(g->by-s->y,g->bx-s->x);
        s->vx+=(890*cs(a)-s->vx)*g->dt*10;
        s->vy+=(890*sn(a)-s->vy)*g->dt*10;
    }
}
