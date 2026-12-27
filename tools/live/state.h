// Fixed host ABI. Edit game.c while running, restart after changing this file.
typedef struct {
    double dt, time, x, y, vx, vy, paddle, mouse, move, flash;
    double tx[16], ty[16], burst_x, burst_y;
    int frame, click, reset, pause, paused, lives, score, level, broken, combo;
    int gone[50];
} Game;
typedef Game FrameState;
