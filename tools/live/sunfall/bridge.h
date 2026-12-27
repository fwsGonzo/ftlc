// Fixed interface shared with the window. Game and Shot stay inside FTLC.
typedef struct {
    void *data;
    double dt, dx, dy;
    int action, manual, boost;
    int frame, score, mode, shields, kills, hostile, returned;
    double defeat;
} FrameState;
enum { INITIALIZE, STEP, DRAW, INSPECT };
