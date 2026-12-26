# Live C, Sunfall and RIFT

This experiment runs trusted C17 cells and two live-editable raylib arcade games on Apple Silicon. Both use the same FTLC worker and native code loader. **Only run trusted local input.** A native cell has the host process's privileges. Bad memory accesses, infinite loops and other runtime errors can still end or hang the session.

## Run

Use the [bootstrap commands](../repl/README.md#start) through the `export FTLC` step to build this fork on arm64 macOS. Use an absolute path for FTLC. The shell uses Apple's command line tools and libedit. The game also needs raylib and pkg-config (tested with raylib 6.2). Run from the repository root.

```sh
export FTLC="$PWD/build/ftlc"
tools/live/run
tools/live/run game
tools/live/run sunfall
```

The launcher uses Clang once to build a small C host for the chosen mode. FTLC compiles every user cell and game edit, including the initial game source. Neither mode requires Python.

## Try the REPL

```c
int counter = 0;
int next(void) { return ++counter; }
int twice(void) { return next() + next(); }
twice()
int next(void) { return counter += 10; }
twice()
counter
.undo next
next()
```

Expect 3, 34, 22 and 23. The old caller stays compiled. Undo switches the function slot back and leaves the counter alone. Repeating undo toggles the two most recent versions.

```c
typedef struct { double x; double y; } Point;
Point p = {3,4};
double distance(Point *v) { return sqrt(v->x*v->x + v->y*v->y); }
.watch distance(&p)
p.x = 0
double distance(Point *v) { return v->x + v->y; }
p.x = 3
.undo distance
.watch off
```

Watches compile once and run after each accepted cell. They can mutate live state. Use read-only expressions for inspection. Use the arrow keys for history, `.defs` for declarations and addresses, `.source` for the last translation unit, `.status` for process IDs and build count, and `.quit` to exit. A batch can be piped into the same launcher. Rejected cells give it a nonzero exit status after the remaining cells run.

## Sunfall · change the rules mid-flight

Run `tools/live/run sunfall`. The ship flies and shoots automatically until you take control with WASD or the arrow keys. In manual mode you have six hull points. Hold a direction and tap Shift to dash. Space pauses, R restarts in autopilot and Escape quits.

1. Wait for red shots to fill the sky. Press Tab, type `0` and press Enter. Hostile shots freeze while your weapons, ship and the boss keep moving.
2. Type `-1` and press Enter to reverse them. Try `sn(g->time*3)` to oscillate, or `s->id%2 ? 1 : -1` to reverse alternate shots. These are native C expressions evaluated for each hostile shot. The first character replaces the previous expression. Backspace edits the end.
3. Enter `1` and close the prompt with Tab. Press 2 for Vortex. Wait for its spiral to spread out, then press 3 for Mirror. Shots older than 0.52 seconds turn into friendly projectiles and converge on the boss. Press 1 to restore Pulse.

The number keys select actual C files, [pulse.c](sunfall/pulse.c), [vortex.c](sunfall/vortex.c) and [mirror.c](sunfall/mirror.c). FTLC compiles the selected file together with [game.c](sunfall/game.c) and your velocity expression. Try changing the Vortex angular speed from 0.95 to -1.8 and saving while it runs. The host watches game.c and the selected file. The version counter advances on successful swaps. A compile error leaves the last valid code running. Check the terminal for diagnostics and correct the source or expression.

The host owns the shot pool, positions, timers and score. Game simulation and combat hot reload. Changes to [state.h](sunfall/state.h), rendering, input or the host require restarting. Only enter trusted expressions. Changes execute as native code in the game process.

## RIFT · play and edit

Move the paddle with the mouse, A/D or arrow keys. Space pauses, R resets and Escape exits. Break all 50 bricks to advance. Consecutive hits before a paddle bounce earn more points.

Keep the game running and edit [game.c](game.c) in this checkout. Try changing PADDLE from 144 to 300, SPEED from 325 to 160, or BAT to 0xff709aff (pink). Save after each edit. Change the score multiplier inside update or the brick colors in draw. The LIVE number advances when a new frame function is installed. Try an undeclared name inside update. The old version continues while EDIT ERROR appears, and the terminal shows the compiler diagnostic. Correct the line and save again.

The host polls for stable file contents, compiles on a background thread into an inactive code buffer and switches at a frame boundary. The Game object stays at one address. Keep the entry signature `void ftl_cell(Game *g)` and put persistent values in Game. Changes to [state.h](state.h), the host or the drawing API require a restart. The drawing bridge exposes box, dot, label and digits with packed 0xRRGGBBAA colors.

## Boundaries

- The interactive parser recognizes a single ordinary declaration, function definition, expression or braced statement block per cell. Start multiline blocks with the opening brace on the first line. The shell uses pattern matching and counts braces. Strings or comments with braces, complex declarators, arbitrary preprocessor input and multiple declarations in one cell can confuse it.
- Keep the same declaration, including argument names, when replacing a function. Structs work as globals. Pass pointers between cells. The cross-cell ABI accepts scalar and pointer arguments and results. Use blocks for statements. Expression results display as doubles. Built-ins include sqrt, sin, cos, puts, malloc and free.
- The loader supports ARM64 local branches, inter-cell calls through stable slots, global storage, string literals and constant pools. It has 256 symbol slots including built-ins, 64 KiB per ordinary global or linked code buffer and 1 MiB of persistent literals. Arbitrary system-library symbols, variadic imports, persistent function-local statics and general function pointers are outside this experiment.
- The worker recycles after 64 compilations. The host owns all live data and code. A compile or link failure keeps the previous function. Undo does not roll back memory, output or external side effects.

## Checks

```sh
sh tests/live-c.sh
tools/live/run test-game
tools/live/run test-sunfall
```

The Sunfall test runs without a window. It tracks an individual shot through freeze and reversal, tests a rejected expression, redirects a volley, defeats a boss and checks manual movement and dash cooldown. The intentional broken expression should produce a compiler diagnostic.

The RIFT test opens a window for 210 frames, uses a fixed timestep without player input, and edits a temporary copy. An intentional compiler error is expected. The test checks version transitions, process and state identity, continued motion through the failed edit and score retention.
