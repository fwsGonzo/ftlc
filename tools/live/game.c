// RIFT. Edit and save this file while the game runs.
// box(x,y,width,height,roundness,RGBA), dot(x,y,radius,RGBA), label, digits.
#define PADDLE 144
#define SPEED 325
#define BAT 0x53f3ceff
#define BALL 0xffefb4ff
#define WHITE 0xeef5ffff
#define MUTED 0x8494baff

static void update(Game *g) {
    double dt = g->dt, half = PADDLE * 0.5;
    if (!g->frame || g->reset || (g->lives == 0 && g->click)) {
        g->lives = 3; g->score = 0; g->level = 0; g->paused = 0;
        g->broken = 50; g->paddle = 480;
    }
    if (g->broken == 50) {
        for (int i=0;i<50;i++) g->gone[i] = 0;
        g->level++; g->broken = 0; g->y = 600;
    }
    if (g->pause && g->lives) g->paused = !g->paused;
    if (!g->paused && g->lives) {
        if (g->mouse >= 0) g->paddle = g->mouse;
        g->paddle += g->move * 680 * dt;
        if (g->paddle < 40+half) g->paddle = 40+half;
        if (g->paddle > 920-half) g->paddle = 920-half;
        if (g->y > 580) {
            g->x = g->paddle; g->y = 492; g->combo = 0;
            g->vx = 0.53; g->vy = -1;
            for (int i=0;i<16;i++) { g->tx[i]=g->x; g->ty[i]=g->y; }
        }
        for (int i=15;i>0;i--) {g->tx[i]=g->tx[i-1]; g->ty[i]=g->ty[i-1];}
        g->tx[0]=g->x; g->ty[0]=g->y;
        double step = dt * (SPEED + (g->level-1)*16);
        double oldY = g->y;
        g->x += g->vx*step; g->y += g->vy*step;
        if ((g->x<48 && g->vx<0) || (g->x>912 && g->vx>0)) g->vx = -g->vx;
        if (g->y<104 && g->vy<0) g->vy = -g->vy;
        double offset = g->x - g->paddle;
        if (g->vy>0 && oldY<=525 && g->y>=525 && offset>-half-7 && offset<half+7) {
            g->vx = 1.25*offset/half; g->vy = -1; g->combo = 0;
        }
        if (g->y>580) g->lives--;
        for (int i=0;i<50;i++) {
            if (g->gone[i]) continue;
            double x=54+86*(i%10), y=118+34*(i/10);
            if (g->x<x-7 || g->x>x+85 || g->y<y-7 || g->y>y+33) continue;
            g->gone[i]=1; g->broken++;
            g->score += 10 * ++g->combo;
            g->burst_x=x+39; g->burst_y=y+13; g->flash=1;
            if (oldY <= y-7 || oldY>=y+33) g->vy = -g->vy;
            else g->vx = -g->vx;
            break;
        }
        g->flash -= dt*3;
    }
}

static void draw(Game *g) {
    double half = PADDLE * 0.5;
    // Cabinet and scoreboard.
    box(36,24,10,40,0,0xff715dff);
    box(50,24,10,25,0,0xffbd6cff);
    label("RIFT",74,24,40,WHITE);
    label("SCORE",330,34,20,MUTED);
    digits(g->score,416,29,WHITE);
    label("LIVES",746,34,20,MUTED);
    for (int i=0;i<3;i++) dot(840+i*30,44,9,i<g->lives ? BALL : 0x2b344aff);
    box(36,88,888,488,0.05,0x283455ff);
    box(39,91,882,482,0.05,0x10172dff);
    for (int i=0;i<140;i++) dot(58+(i*157)%846,110+(i*i*17+i*71)%444,i%3==0?1.5:1,0x344363ff);
    for (int i=0;i<50;i++) {
        if (g->gone[i]) continue;
        int row=i/10;
        unsigned c=row==0 ? 0xff766bff : row==1 ? 0xffaf62ff : row==2 ? 0xffdc79ff :
                   row==3 ? 0x52decdff : 0x798bffff;
        double x=54+86*(i%10), y=118+34*row;
        box(x,y+4,78,26,0.35,(c&0xffffff00)|55);
        box(x,y,78,26,0.35,c);
        box(x+5,y+3,68,3,0.9,0xffffff55);
        box(x+5,y+21,68,2,1,0x00000022);
    }
    if (g->flash>0) {
        for (int i=0;i<16;i++) {
            double r=(1-g->flash)*9;
            dot(g->burst_x+((i*7)%13-6)*r,g->burst_y+((i*5)%11-5)*r,3*g->flash,BALL);
        }
    }
    for (int i=15;i>=0;i--) dot(g->tx[i],g->ty[i],7-i*0.39,0xffc76038);
    dot(g->x,g->y,21,0xffcf5c18);
    dot(g->x,g->y,13,0xffcf5c36);
    dot(g->x,g->y,8,BALL);
    dot(g->x-2,g->y-2,3,WHITE);
    box(g->paddle-half-5,529,PADDLE+10,25,1,0x53f3ce20);
    box(g->paddle-half,533,PADDLE,15,1,BAT);
    box(g->paddle-half+12,535,PADDLE-24,3,1,0xffffff99);
    if (g->paused || !g->lives) {
        box(288,344,384,98,0.22,0x080d1ffa);
        label(g->paused ? "PAUSED" : "GAME OVER",g->paused ? 405 : 372,360,40,WHITE);
        label(g->paused ? "SPACE TO RESUME" : "CLICK TO RESTART",385,411,20,BAT);
    }
    label("MOUSE / A D   MOVE      SPACE   PAUSE      R   RESET",38,596,20,MUTED);
}

void ftl_cell(Game *g) {
    update(g);
    draw(g);
}
