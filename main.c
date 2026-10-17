#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

PSP_MODULE_INFO("AmongUsSolo", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define SW 480
#define SH 272
#define BW 512
#define MW 16
#define MH 8
#define TW 28
#define TH 26
#define OX 16
#define OY 48
#define NPC_COUNT 5

#define COL(r,g,b) GU_COLOR(r,g,b,255)

typedef struct {
    unsigned int color;
    float x, y;
} Vertex;

typedef enum { CREWMATE, IMPOSTOR, ENGINEER, SCIENTIST, SHIFTER } Role;

typedef struct {
    int x, y, alive;
    Role role;
    unsigned int color;
} Character;

static unsigned int __attribute__((aligned(16))) display_list[262144];
static Vertex __attribute__((aligned(16))) rect_v[6];
static Vertex __attribute__((aligned(16))) circle_v[20];

static const char *map[MH] = {
    "################",
    "#....#.........#",
    "#....#..##.....#",
    "#..............#",
    "#..##.....##...#",
    "#..............#",
    "#.........#....#",
    "################"
};

static Character player, npc[NPC_COUNT];
static int tasks, task_done[3], frame, ended, victory;

static int task_x[3] = {3, 8, 13};
static int task_y[3] = {1, 5, 6};

static int wall(int x, int y) {
    return x < 0 || y < 0 || x >= MW || y >= MH
        || map[y][x] == '#';
}

static void rect(float x, float y, float w, float h,
                 unsigned int color) {
    rect_v[0] = (Vertex){color, x,     y};
    rect_v[1] = (Vertex){color, x + w, y};
    rect_v[2] = (Vertex){color, x,     y + h};
    rect_v[3] = (Vertex){color, x + w, y};
    rect_v[4] = (Vertex){color, x + w, y + h};
    rect_v[5] = (Vertex){color, x,     y + h};

    sceKernelDcacheWritebackRange(rect_v, sizeof(rect_v));
    sceGuDrawArray(GU_TRIANGLES,
        GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
        6, 0, rect_v);
}

static void circle(float cx, float cy, float radius,
                   unsigned int color) {
    int i;
    circle_v[0] = (Vertex){color, cx, cy};

    for (i = 0; i <= 18; i++) {
        float a = (float)i * 6.2831853f / 18.0f;
        circle_v[i + 1] = (Vertex){
            color,
            cx + cosf(a) * radius,
            cy + sinf(a) * radius
        };
    }

    sceKernelDcacheWritebackRange(circle_v, sizeof(circle_v));
    sceGuDrawArray(GU_TRIANGLE_FAN,
        GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
        20, 0, circle_v);
}

static void reset_game(void) {
    player = (Character){2, 3, 1, CREWMATE, COL(30,205,225)};

    npc[0] = (Character){11,1,1,CREWMATE, COL(80,220,90)};
    npc[1] = (Character){12,5,1,ENGINEER, COL(255,190,35)};
    npc[2] = (Character){3,5,1,SCIENTIST, COL(235,235,245)};
    npc[3] = (Character){9,3,1,IMPOSTOR, COL(240,65,75)};
    npc[4] = (Character){13,3,1,SHIFTER, COL(185,85,240)};

    tasks = 0;
    task_done[0] = task_done[1] = task_done[2] = 0;
    frame = ended = victory = 0;
}

static void move_player(int dx, int dy) {
    int x = player.x + dx;
    int y = player.y + dy;

    if (!wall(x, y)) {
        player.x = x;
        player.y = y;
    }
}

static void interact(void) {
    int i;

    for (i = 0; i < 3; i++) {
        if (player.x == task_x[i] && player.y == task_y[i]
            && !task_done[i]) {
            task_done[i] = 1;
            tasks++;

            if (tasks == 3) {
                ended = 1;
                victory = 1;
            }
            return;
        }
    }
}

static void npc_turn(void) {
    int i;

    for (i = 0; i < NPC_COUNT; i++) {
        int dx = 0, dy = 0;

        if (!npc[i].alive || frame % 12 != i * 2)
            continue;

        switch (rand() % 4) {
            case 0: dx = 1; break;
            case 1: dx = -1; break;
            case 2: dy = 1; break;
            default: dy = -1; break;
        }

        if (!wall(npc[i].x + dx, npc[i].y + dy)) {
            npc[i].x += dx;
            npc[i].y += dy;
        }
    }

    if (frame > 180) {
        for (i = 0; i < NPC_COUNT; i++) {
            if (!npc[i].alive) continue;
            if (npc[i].role != IMPOSTOR &&
                npc[i].role != SHIFTER) continue;

            if (npc[i].x == player.x &&
                npc[i].y == player.y) {
                ended = 1;
                victory = 0;
                return;
            }
        }
    }
}

static void draw_terminal(int x, int y, int done) {
    float px = OX + x * TW;
    float py = OY + y * TH;

    rect(px + 5, py + 7, 18, 13, COL(25,35,50));
    rect(px + 7, py + 8, 14, 8,
         done ? COL(65,235,125) : COL(40,220,245));
    rect(px + 9, py + 10, 5, 2, COL(230,255,255));
    rect(px + 8, py + 20, 3, 2, COL(170,185,205));
    rect(px + 17, py + 20, 3, 2, COL(170,185,205));
}

static void draw_crew(int tx, int ty, unsigned int color) {
    float x = OX + tx * TW + TW / 2;
    float y = OY + ty * TH + TH / 2;

    /* Little legs and rounded spacesuit */
    rect(x - 7, y + 2, 5, 7, color);
    rect(x + 2, y + 2, 5, 7, color);
    rect(x - 8, y - 5, 16, 12, color);
    circle(x, y - 5, 8, color);

    /* Iconic blue visor */
    rect(x - 5, y - 8, 11, 6, COL(20,70,100));
    rect(x - 4, y - 7, 9, 4, COL(100,225,250));
    rect(x - 3, y - 7, 3, 1, COL(245,255,255));
}

static void draw_world(void) {
    int x, y, i;

    rect(0, 0, SW, SH, COL(12,20,35));

    /* HUD and task progress */
    rect(0, 0, SW, 42, COL(22,32,52));
    rect(10, 9, 120, 8, COL(50,65,82));
    rect(10, 9, 120 * tasks / 3, 8, COL(65,235,125));

    for (i = 0; i < 3; i++) {
        rect(140 + i * 20, 8, 14, 14,
             task_done[i] ? COL(65,235,125) : COL(80,100,125));
        rect(143 + i * 20, 11, 8, 8,
             task_done[i] ? COL(210,255,220) : COL(35,50,70));
    }

    /* Ship floor, walls and room details */
    for (y = 0; y < MH; y++) {
        for (x = 0; x < MW; x++) {
            float px = OX + x * TW;
            float py = OY + y * TH;

            if (map[y][x] == '#') {
                rect(px, py, TW, TH, COL(65,82,105));
                rect(px + 2, py + 2, TW - 4, TH - 5,
                     COL(38,52,72));
                rect(px + 3, py + 3, TW - 6, 2,
                     COL(95,120,145));
            } else {
                rect(px, py, TW, TH,
                     ((x + y) % 2) ? COL(155,174,190)
                                   : COL(145,164,181));
                rect(px + 2, py + 2, TW - 4, TH - 4,
                     ((x + y) % 2) ? COL(125,148,166)
                                   : COL(132,153,171));
                rect(px + 3, py + 3, 2, 2, COL(180,200,210));
            }
        }
    }

    /* Visible task terminals */
    for (i = 0; i < 3; i++)
        draw_terminal(task_x[i], task_y[i], task_done[i]);

    /* NPCs and player */
    for (i = 0; i < NPC_COUNT; i++) {
        if (npc[i].alive)
            draw_crew(npc[i].x, npc[i].y, npc[i].color);
    }
    draw_crew(player.x, player.y, player.color);

    /* Bottom control strip */
    rect(0, 258, SW, 14, COL(22,32,52));
    circle(18, 265, 4, COL(210,225,245));
    rect(28, 262, 18, 6, COL(70,100,135));
    circle(65, 265, 4, COL(65,235,125));
    rect(75, 262, 70, 6, COL(70,100,135));

    if (ended) {
        rect(72, 88, 336, 94, COL(8,15,28));
        rect(78, 94, 324, 82,
             victory ? COL(25,115,75) : COL(155,35,50));

        if (victory) {
            /* Green victory symbol */
            rect(205, 126, 18, 7, COL(240,255,245));
            rect(217, 119, 8, 8, COL(240,255,245));
            rect(217, 132, 8, 8, COL(240,255,245));
            circle(240, 135, 23, COL(65,235,125));
            circle(240, 135, 14, COL(25,115,75));
        } else {
            /* Red defeat symbol */
            rect(218, 115, 12, 40, COL(255,230,230));
            rect(204, 129, 40, 12, COL(255,230,230));
        }

        rect(150, 157, 180, 5, COL(230,240,250));
    }
}

int main(void) {
    SceCtrlData pad, old;
    int move_delay = 0;

    sceGuInit();
    sceGuStart(GU_DIRECT, display_list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BW);
    sceGuDispBuffer(SW, SH, (void *)0x88000, BW);
    sceGuDepthBuffer((void *)0x110000, BW);
    sceGuOffset(2048 - SW / 2, 2048 - SH / 2);
    sceGuViewport(2048, 2048, SW, SH);
    sceGuScissor(0, 0, SW, SH);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    memset(&old, 0, sizeof(old));
    srand(12345);
    reset_game();

    while (1) {
        int dx = 0, dy = 0;
        sceCtrlReadBufferPositive(&pad, 1);

        if (ended && (pad.Buttons & PSP_CTRL_START) &&
            !(old.Buttons & PSP_CTRL_START)) {
            reset_game();
        }

        if (!ended) {
            if (pad.Buttons & PSP_CTRL_UP) dy = -1;
            if (pad.Buttons & PSP_CTRL_DOWN) dy = 1;
            if (pad.Buttons & PSP_CTRL_LEFT) dx = -1;
            if (pad.Buttons & PSP_CTRL_RIGHT) dx = 1;

            if (pad.Ly < 70) dy = -1;
            if (pad.Ly > 185) dy = 1;
            if (pad.Lx < 70) dx = -1;
            if (pad.Lx > 185) dx = 1;

            if (++move_delay >= 6) {
                if (dx || dy) move_player(dx, dy);
                move_delay = 0;
            }

            if ((pad.Buttons & PSP_CTRL_CROSS) &&
                !(old.Buttons & PSP_CTRL_CROSS))
                interact();

            if (!ended) npc_turn();
            frame++;
        }

        old = pad;

        sceGuStart(GU_DIRECT, display_list);
        sceGuClearColor(COL(12,20,35));
        sceGuClearDepth(0);
        sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
        draw_world();
        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }

    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
