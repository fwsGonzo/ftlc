#include "live.h"
#include "state.h"
#include <raylib.h>

static Color color(unsigned v) {
    return (Color){v>>24, v>>16, v>>8, v};
}
static void box(double x, double y, double w, double h, double round, unsigned rgba) {
    DrawRectangleRounded((Rectangle){x,y,w,h}, round, 6, color(rgba));
}
static void dot(double x, double y, double r, unsigned rgba) {
    DrawCircleV((Vector2){x,y}, r, color(rgba));
}
static void label(const char *text, double x, double y, double size, unsigned rgba) {
    DrawTextEx(GetFontDefault(), text, (Vector2){x,y}, size, size/10, color(rgba));
}
static void digits(int value, double x, double y, unsigned rgba) {
    label(TextFormat("%05d", value), x,y,30,rgba);
}

#include "reload.h"

int main(int argc, char **argv) {
    const char *path = argc > 1 ? argv[1] : "game.c";
    state = read_file("state.h");
    if (!state) { perror("state.h"); return 1; }
    start_live();
    bind_symbol("box", box, IMPORT "void box(double,double,double,double,double,unsigned);");
    bind_symbol("dot", dot, IMPORT "void dot(double,double,double,unsigned);");
    bind_symbol("label", label, IMPORT "void label(const char*,double,double,double,unsigned);");
    bind_symbol("digits", digits, IMPORT "void digits(int,double,double,unsigned);");
    if (!load_first("game.c",read_file(path))) return 1;
    Game game = {0};
    int limit = getenv("LIVE_FRAMES") ? atoi(getenv("LIVE_FRAMES")) : 0;
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(960,640,"RIFT  /  FTLC Live");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);
    printf("pid=%d version=1 state=%p\n", getpid(), (void *)&game);
    fflush(stdout);
    double poll = 0;
    while (!WindowShouldClose() && (!limit || game.frame < limit)) {
        if (publish()) {
            printf("pid=%d version=%d %s frame=%d score=%d x=%.2f y=%.2f state=%p\n",
                   getpid(),version,rejected ? "rejected" : "loaded",game.frame,
                   game.score,game.x,game.y,(void *)&game);
            fflush(stdout);
        }
        if (!busy && GetTime() >= poll) {
            poll = GetTime()+0.05;
            observe(read_file(path));
        }
        double dt = GetFrameTime();
        game.dt = dt > 0.033 ? 0.033 : dt;
        game.time += game.dt;
        game.move = (IsKeyDown(KEY_RIGHT)||IsKeyDown(KEY_D)) - (IsKeyDown(KEY_LEFT)||IsKeyDown(KEY_A));
        game.mouse = GetMouseDelta().x ? GetMouseX() : -1;
        game.click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        game.reset = IsKeyPressed(KEY_R);
        game.pause = IsKeyPressed(KEY_SPACE);
        if (limit) {
            game.dt = 1.0 / 60;
            game.mouse = -1;
            game.move = game.click = game.reset = game.pause = 0;
        }
        BeginDrawing();
        ClearBackground((Color){9,13,28,255});
        run(&game);
        dot(793,606,4,rejected ? 0xff766aff : 0x54f6caff);
        label(rejected ? "EDIT ERROR" : TextFormat("LIVE  /  %02d",version),806,596,20,
              rejected ? 0xff938bff : 0x83eed5ff);
        EndDrawing();
        ++game.frame;
        if (limit && game.frame == limit && getenv("LIVE_SHOT")) TakeScreenshot(getenv("LIVE_SHOT"));
    }
    finish_reload();
    printf("pid=%d version=%d exit frame=%d score=%d x=%.2f y=%.2f state=%p\n",
           getpid(),version,game.frame,game.score,game.x,game.y,(void *)&game);
    CloseWindow();
    return 0;
}
