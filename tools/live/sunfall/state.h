// Only the host ABI is fixed. game.c and the three combat modules are live.
typedef struct {
    double x, y, vx, vy, age, life;
    int kind, id;
} Shot;
typedef struct {
    double dt, time, x, y, vx, vy, dx, dy, bx, by, hp, maxhp;
    double fire, attack, hit, invincible, cooldown, dash, defeat, aim, phase;
    int frame, manual, boost, shields, wave, score, kills, mode, serial, cursor;
    Shot shots[640];
} Game;
