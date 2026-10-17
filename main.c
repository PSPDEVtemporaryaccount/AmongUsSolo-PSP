#include <pspdisplay.h>
#include <pspkernel.h>
#include <pspdebug.h>
#include <pspctrl.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

PSP_MODULE_INFO("AmongUsSolo", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define MAP_W 16
#define MAP_H 8
#define NPC_COUNT 5

static const char *map[MAP_H] = {
    "################",
    "#....#.........#",
    "#....#..##.....#",
    "#..............#",
    "#..##.....##...#",
    "#..............#",
    "#.........#....#",
    "################"
};

typedef enum {
    EQUIPIER, IMPOSTEUR, INGENIEUR,
    SCIENTIFIQUE, ANGE_GARDIEN, METAMORPHE
} Role;

typedef struct {
    int x, y;
    int alive;
    Role role;
} Character;

static Character player;
static Character npc[NPC_COUNT];
static int tasks = 0;
static int frame = 0;
static int ended = 0;
static char message[80] = "Trouve les terminaux et termine tes taches !";

static const char *role_name(Role r) {
    switch (r) {
        case EQUIPIER: return "Equipier";
        case IMPOSTEUR: return "Imposteur";
        case INGENIEUR: return "Ingenieur";
        case SCIENTIFIQUE: return "Scientifique";
        case ANGE_GARDIEN: return "Ange gardien";
        case METAMORPHE: return "Metamorphe";
    }
    return "?";
}

static int wall(int x, int y) {
    return x < 0 || y < 0 || x >= MAP_W || y >= MAP_H
        || map[y][x] == '#';
}

static void reset_game(void) {
    player = (Character){2, 3, 1, EQUIPIER};

    npc[0] = (Character){11, 1, 1, EQUIPIER};
    npc[1] = (Character){12, 5, 1, INGENIEUR};
    npc[2] = (Character){3, 5, 1, SCIENTIFIQUE};
    npc[3] = (Character){9, 3, 1, IMPOSTEUR};
    npc[4] = (Character){13, 3, 1, METAMORPHE};

    tasks = 0;
    frame = 0;
    ended = 0;
    strcpy(message, "Termine les 3 taches !");
}

static void move_player(int dx, int dy) {
    int x = player.x + dx;
    int y = player.y + dy;

    if (!wall(x, y))
        player.x = x, player.y = y;
}

static void interact(void) {
    if ((player.x == 3 && player.y == 1) ||
        (player.x == 8 && player.y == 5) ||
        (player.x == 13 && player.y == 6)) {

        if (tasks < 3) tasks++;

        sprintf(message, "Taches : %d/3", tasks);

        if (tasks == 3) {
            ended = 1;
            strcpy(message, "VICTOIRE ! Toutes les taches sont faites !");
        }
        return;
    }

    strcpy(message, "Cherche un terminal sur la carte.");
}

static void npc_turn(void) {
    int i;

    for (i = 0; i < NPC_COUNT; i++) {
        int dx = 0, dy = 0;

        if (!npc[i].alive) continue;
        if (frame % 12 != i * 2) continue;

        switch (rand() % 4) {
            case 0: dx = 1; break;
            case 1: dx = -1; break;
            case 2: dy = 1; break;
            case 3: dy = -1; break;
        }

        if (!wall(npc[i].x + dx, npc[i].y + dy)) {
            npc[i].x += dx;
            npc[i].y += dy;
        }
    }

    /* Un imposteur trop proche peut eliminer le joueur. */
    if (frame > 180) {
        for (i = 0; i < NPC_COUNT; i++) {
            int distance;

            if (!npc[i].alive) continue;
            if (npc[i].role != IMPOSTEUR &&
                npc[i].role != METAMORPHE) continue;

            distance = abs(npc[i].x - player.x)
                     + abs(npc[i].y - player.y);

            if (distance == 0) {
                ended = 1;
                strcpy(message, "DEFAITE ! Un imposteur t'a elimine.");
                return;
            }
        }
    }
}

static void draw_game(void) {
    int x, y, i;

    pspDebugScreenClear();
    pspDebugScreenSetXY(0, 0);

    pspDebugScreenPrintf("AMONG US SOLO - PSP\n");
    pspDebugScreenPrintf("Role : %s | Taches : %d/3\n\n",
                         role_name(player.role), tasks);

    for (y = 0; y < MAP_H; y++) {
        for (x = 0; x < MAP_W; x++) {
            char c = map[y][x];

            if (player.x == x && player.y == y) {
                c = '@';
            } else {
                for (i = 0; i < NPC_COUNT; i++) {
                    if (npc[i].alive &&
                        npc[i].x == x && npc[i].y == y) {
                        c = (npc[i].role == IMPOSTEUR ||
                             npc[i].role == METAMORPHE) ? '!' : 'n';
                    }
                }
            }

            pspDebugScreenPrintf("%c", c);
        }
        pspDebugScreenPrintf("\n");
    }

    pspDebugScreenPrintf("\n@ = toi, n = PNJ, ! = suspect\n");
    pspDebugScreenPrintf("Fleches/stick : bouger\n");
    pspDebugScreenPrintf("X : faire une tache\n");
    pspDebugScreenPrintf("START : recommencer apres la partie\n\n");
    pspDebugScreenPrintf("%s\n", message);
}

int main(void) {
    SceCtrlData pad, old;
    int move_delay = 0;

    pspDebugScreenInit();
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    srand(12345);
    memset(&old, 0, sizeof(old));
    reset_game();

    while (1) {
        sceCtrlReadBufferPositive(&pad, 1);

        if (ended && (pad.Buttons & PSP_CTRL_START)
            && !(old.Buttons & PSP_CTRL_START)) {
            reset_game();
        }

        if (!ended) {
            int dx = 0, dy = 0;

            if (pad.Buttons & PSP_CTRL_UP) dy = -1;
            if (pad.Buttons & PSP_CTRL_DOWN) dy = 1;
            if (pad.Buttons & PSP_CTRL_LEFT) dx = -1;
            if (pad.Buttons & PSP_CTRL_RIGHT) dx = 1;

            if (pad.Ly < 70) dy = -1;
            if (pad.Ly > 185) dy = 1;
            if (pad.Lx < 70) dx = -1;
            if (pad.Lx > 185) dx = 1;

            if (++move_delay >= 8) {
                if (dx || dy) move_player(dx, dy);
                move_delay = 0;
            }

            if ((pad.Buttons & PSP_CTRL_CROSS) &&
                !(old.Buttons & PSP_CTRL_CROSS)) {
                interact();
            }

            npc_turn();
            frame++;
        }

        old = pad;
        draw_game();
        sceDisplayWaitVblankStart();
        sceKernelDelayThread(16000);
    }

    return 0;
}
