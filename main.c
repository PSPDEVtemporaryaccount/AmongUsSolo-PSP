
/*
 * Among Us Solo PSP
 * Version maison
 *
 * Commandes :
 * Croix directionnelle : deplacement
 * X                    : valider / interagir
 * O                    : retour
 * CARRE                : action imposteur / signalement
 * START                : reunion d'urgence
 */

#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspge.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

PSP_MODULE_INFO("AmongUsSolo", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define SW 480
#define SH 272
#define BW 512
#define RGB(r,g,b) GU_RGBA(r,g,b,255)

static unsigned int __attribute__((aligned(16))) guList[262144];

typedef struct {
    unsigned int color;
    float x, y, z;
} Vertex;

typedef struct {
    float x, y;
    int alive;
    int color;
    float dx, dy;
    int aiTimer;
    int reported;
    int isImpostor;
    float targetX, targetY;
    int roomTarget;
} Crewmate;

enum {
    SCENE_MENU,
    SCENE_SETTINGS,
    SCENE_ROLE,
    SCENE_GAME,
    SCENE_TASK,
    SCENE_MEETING,
    SCENE_EJECT,
    SCENE_END,
    SCENE_PAUSE,
    SCENE_CREDITS
};

enum {
    ROLE_CREWMATE,
    ROLE_IMPOSTOR
};

enum {
    TASK_WIRES,
    TASK_CARD,
    TASK_ASTEROIDS,
    TASK_VENT
};

static int scene = SCENE_MENU;
static int role = ROLE_CREWMATE;
static int selectedMenu = 0;
static int skin = 0;
static int speedIndex = 2;

static int tasksDone = 0;
static const int tasksTotal = 4;
static int taskIndex = 0;
static int taskProgress = 0;

static float playerX = 225.0f;
static float playerY = 125.0f;

static int win = 0;
static unsigned int oldButtons = 0;
static int animTick = 0;
static int playerMoving = 0;
static int witnessedKill = 0;
static int meetingReported = 0;
static int voteCursor = 0;
static int ejectedIndex = -1;
static int taskCompleted[4] = {0,0,0,0};

static const float speeds[] = {
    0.5f, 1.0f, 1.5f, 2.0f, 2.5f, 3.0f
};

static const char *speedNames[] = {
    "0.5X", "1.0X", "1.5X",
    "2.0X", "2.5X", "3.0X"
};

static const char *skinNames[] = {
    "CYAN", "ROUGE", "BLEU", "VERT", "JAUNE",
    "ROSE", "ORANGE", "BLANC", "VIOLET", "MARRON"
};

static const unsigned int skins[] = {
    RGB(40,220,230),
    RGB(230,45,45),
    RGB(45,70,230),
    RGB(50,210,70),
    RGB(240,220,45),
    RGB(220,50,210),
    RGB(245,130,35),
    RGB(235,235,235),
    RGB(120,60,180),
    RGB(100,70,45)
};

static Crewmate npc[5];

/* Centres de navigation des salles de notre recreation originale.
   Ils servent de destinations aux equipiers PNJ. */
static const float roomTargets[10][2] = {
    {60, 42}, {190, 34}, {309, 40}, {414, 42}, {48, 145},
    {66, 216}, {192, 207}, {310, 208}, {414, 148}, {414, 216}
};

/* Police pixel 5x7 : espace, A-Z, 0-9 */

static const unsigned char font[37][5] = {
    {0,0,0,0,0},
    {0x7E,0x11,0x11,0x11,0x7E},
    {0x7F,0x49,0x49,0x49,0x36},
    {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C},
    {0x7F,0x49,0x49,0x49,0x41},
    {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F},
    {0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01},
    {0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F},
    {0x7F,0x04,0x08,0x10,0x7F},
    {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06},
    {0x3E,0x41,0x51,0x21,0x5E},
    {0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01},
    {0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F},
    {0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07},
    {0x61,0x51,0x49,0x45,0x43},
    {0x3E,0x45,0x49,0x51,0x3E},
    {0x00,0x21,0x7F,0x01,0x00},
    {0x21,0x43,0x45,0x49,0x31},
    {0x42,0x41,0x51,0x69,0x46},
    {0x0C,0x14,0x24,0x7F,0x04},
    {0x72,0x51,0x51,0x51,0x4E},
    {0x1E,0x29,0x49,0x49,0x06},
    {0x40,0x47,0x48,0x50,0x60},
    {0x36,0x49,0x49,0x49,0x36},
    {0x30,0x49,0x49,0x4A,0x3C}
};

static int glyphIndex(char c)
{
    if (c >= 'a' && c <= 'z')
        c = (char)(c - 'a' + 'A');

    if (c == ' ')
        return 0;

    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 1;

    if (c >= '0' && c <= '9')
        return c - '0' + 27;

    return 0;
}

/* -------------------------------------------------- */
/* DESSIN                                              */
/* -------------------------------------------------- */

static void rect(float x, float y, float w, float h,
                 unsigned int color)
{
    Vertex *v = (Vertex *)sceGuGetMemory(sizeof(Vertex) * 2);

    v[0].color = color;
    v[0].x = x;
    v[0].y = y;
    v[0].z = 0.0f;

    v[1].color = color;
    v[1].x = x + w;
    v[1].y = y + h;
    v[1].z = 0.0f;

    sceGuDrawArray(
        GU_SPRITES,
        GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
        2, NULL, v
    );
}

static void drawText(int x, int y, const char *s,
                     unsigned int color, int scale)
{
    int i, col, row;

    for (i = 0; s[i] != '\0'; i++) {
        int idx = glyphIndex(s[i]);

        for (col = 0; col < 5; col++) {
            unsigned char bits = font[idx][col];

            for (row = 0; row < 7; row++) {
                /* Le bit 6 correspond a la ligne du haut pour tous les glyphes. */
                if (bits & (1 << row)) {
                    rect(
                        (float)(x + i * 6 * scale + col * scale),
                        (float)(y + row * scale),
                        (float)scale,
                        (float)scale,
                        color
                    );
                }
            }
        }
    }
}

static void drawCentered(int y, const char *s,
                         unsigned int color, int scale)
{
    int width = (int)strlen(s) * 6 * scale;
    drawText((SW - width) / 2, y, s, color, scale);
}

static void drawCrewmate(float x, float y, unsigned int color)
{
    unsigned int outline = RGB(7,10,18);
    unsigned int visorDark = RGB(40,105,145);
    int isPlayer = fabsf(x - playerX) < 0.1f &&
                   fabsf(y - playerY) < 0.1f;
    int walking = isPlayer ? playerMoving : 1;
    int step = walking ? ((animTick / 8) & 1) : 0;
    int leftLegY = step ? 28 : 30;
    int rightLegY = step ? 30 : 28;

    /* Silhouette foncee autour du corps, des jambes et du sac. */
    rect(x - 1, y + 8, 25, 26, outline);
    rect(x + 3, y + 1, 17, 12, outline);
    rect(x + 1, y + leftLegY - 2, 10, 9, outline);
    rect(x + 13, y + rightLegY - 2, 10, 9, outline);
    rect(x - 6, y + 12, 8, 17, outline);
    rect(x + 8, y + 6, 21, 12, outline);

    rect(x, y + 9, 22, 23, color);
    rect(x + 4, y + 3, 14, 9, color);
    rect(x + 2, y + leftLegY, 7, 6, color);
    rect(x + 15, y + rightLegY, 7, 6, color);
    rect(x - 5, y + 14, 6, 13, color);

    /* La visiere reste bleu clair quelle que soit la couleur du joueur. */
    rect(x + 10, y + 7, 17, 9, visorDark);
    rect(x + 11, y + 7, 15, 7, RGB(130,220,245));
    rect(x + 13, y + 8, 10, 2, RGB(220,250,255));
    rect(x + 24, y + 10, 2, 4, RGB(90,175,210));
}

static void drawDead(float x, float y)
{
    rect(x, y + 12, 24, 8, RGB(180,30,30));
    rect(x + 4, y + 9, 5, 5, RGB(180,30,30));
    rect(x + 14, y + 9, 5, 5, RGB(180,30,30));
    rect(x + 10, y + 11, 3, 3, RGB(230,220,210));
}

/* -------------------------------------------------- */
/* INITIALISATION                                      */
/* -------------------------------------------------- */

static void initGame(void)
{
    int i;

    playerX = 225.0f;
    playerY = 125.0f;
    tasksDone = 0;
    taskProgress = 0;
    win = 0;
    witnessedKill = 0;
    meetingReported = 0;
    voteCursor = 0;
    ejectedIndex = -1;
    playerMoving = 0;
    memset(taskCompleted, 0, sizeof(taskCompleted));
    role = rand() % 2;

    {
        static const float sx[5] = {72, 180, 310, 405, 300};
        static const float sy[5] = {96, 130, 95, 150, 210};
        int impostorNpc = rand() % 5;
        for (i = 0; i < 5; i++) {
            npc[i].x = sx[i]; npc[i].y = sy[i];
            npc[i].alive = 1; npc[i].reported = 0;
            npc[i].color = (i + 1 + rand() % 8) % 10;
            npc[i].dx = (float)((rand() % 5) - 2) * 0.22f;
            npc[i].dy = (float)((rand() % 5) - 2) * 0.22f;
            npc[i].aiTimer = 15 + rand() % 50;
            npc[i].isImpostor = (role == ROLE_CREWMATE && i == impostorNpc);
            npc[i].roomTarget = (i * 3 + rand() % 10) % 10;
            npc[i].targetX = roomTargets[npc[i].roomTarget][0];
            npc[i].targetY = roomTargets[npc[i].roomTarget][1];
        }
    }
    scene = SCENE_ROLE;
}

/* -------------------------------------------------- */
/* IA DES PNJ                                          */
/* -------------------------------------------------- */

static int isWalkable(float x, float y)
{
    /* Les sols sont praticables ; le reste de la carte forme des murs. */
    if (x >= 15 && x <= 121 && y >= 18 && y <= 80) return 1;
    if (x >= 136 && x <= 249 && y >= 15 && y <= 57) return 1;
    if (x >= 267 && x <= 352 && y >= 15 && y <= 76) return 1;
    if (x >= 368 && x <= 464 && y >= 18 && y <= 76) return 1;
    if (x >= 15 && x <= 98 && y >= 127 && y <= 174) return 1;
    if (x >= 15 && x <= 121 && y >= 186 && y <= 248) return 1;
    if (x >= 140 && x <= 244 && y >= 172 && y <= 246) return 1;
    if (x >= 267 && x <= 352 && y >= 174 && y <= 245) return 1;
    if (x >= 368 && x <= 464 && y >= 127 && y <= 174) return 1;
    if (x >= 368 && x <= 464 && y >= 186 && y <= 248) return 1;
    if (x >= 92 && x <= 392 && y >= 111 && y <= 153) return 1;
    if (x >= 185 && x <= 230 && y >= 48 && y <= 216) return 1;
    if (x >= 35 && x <= 185 && y >= 78 && y <= 118) return 1;
    if (x >= 292 && x <= 437 && y >= 72 && y <= 114) return 1;
    if (x >= 92 && x <= 134 && y >= 148 && y <= 224) return 1;
    if (x >= 340 && x <= 382 && y >= 148 && y <= 224) return 1;
    return 0;
}

static void resetVoteCursor(void)
{
    int i;
    voteCursor = 0;
    for (i = 0; i < 5; i++) {
        if (npc[i].alive) {
            voteCursor = i;
            return;
        }
    }
}

static void updateNPCs(void)
{
    int i, j;

    for (i = 0; i < 5; i++) {
        float dx, dy, dist, stepX, stepY;
        float nx, ny;

        if (!npc[i].alive) continue;

        /* Un PNJ mort proche d'un equipier vivant est signale. */
        for (j = 0; j < 5; j++) {
            if (npc[j].alive || npc[j].reported || i == j) continue;
            dx = npc[i].x - npc[j].x;
            dy = npc[i].y - npc[j].y;
            if (dx * dx + dy * dy < 900.0f) {
                npc[j].reported = 1;
                meetingReported = 1;
                witnessedKill = 0;
                resetVoteCursor();
                scene = SCENE_MEETING;
                return;
            }
        }

        /* Navigation legere par destinations de salles : pas de recherche
           couteuse, adaptee aux ressources de la PSP. */
        dx = npc[i].targetX - npc[i].x;
        dy = npc[i].targetY - npc[i].y;
        dist = sqrtf(dx * dx + dy * dy);

        if (dist < 7.0f || --npc[i].aiTimer <= 0) {
            npc[i].roomTarget = rand() % 10;
            npc[i].targetX = roomTargets[npc[i].roomTarget][0];
            npc[i].targetY = roomTargets[npc[i].roomTarget][1];
            npc[i].aiTimer = 180 + rand() % 180;
            dx = npc[i].targetX - npc[i].x;
            dy = npc[i].targetY - npc[i].y;
            dist = sqrtf(dx * dx + dy * dy);
        }

        if (dist > 0.1f) {
            stepX = (dx / dist) * 0.42f;
            stepY = (dy / dist) * 0.42f;
            nx = npc[i].x + stepX;
            ny = npc[i].y + stepY;

            if (isWalkable(nx + 10, npc[i].y + 16))
                npc[i].x = nx;
            if (isWalkable(npc[i].x + 10, ny + 16))
                npc[i].y = ny;

            /* Si un mur bloque la destination, choisir une autre salle. */
            if (!isWalkable(npc[i].x + 10 + stepX * 3,
                            npc[i].y + 16 + stepY * 3))
                npc[i].aiTimer = 0;
        }
    }
}

/* -------------------------------------------------- */
/* MENU                                                */
/* -------------------------------------------------- */

static void drawMenu(void)
{
    const char *items[] = {"JOUER", "PARAMETRES", "CREDITS", "QUITTER"};
    int i;

    rect(0, 0, SW, SH, RGB(12,17,34));
    rect(0, 200, SW, 72, RGB(20,28,50));
    rect(20, 25, 4, 80, RGB(45,80,130));
    rect(456, 45, 4, 100, RGB(45,80,130));

    drawCentered(22, "AMONG US SOLO PSP", RGB(255,255,255), 2);
    drawCrewmate(28, 65, skins[skin]);

    for (i = 0; i < 3; i++) {
        unsigned int c = selectedMenu == i
            ? RGB(50,210,255) : RGB(210,220,240);

        drawCentered(100 + i * 32, items[i], c, 2);
    }

    drawCentered(226, "X VALIDER", RGB(255,255,255), 1);
    drawCentered(242, "FLECHES NAVIGUER", RGB(170,190,220), 1);
}


/* -------------------------------------------------- */
/* PAUSE — START sur PSP, touche P dans le CSO observe */
/* -------------------------------------------------- */

static void drawPause(void)
{
    rect(0, 0, SW, SH, RGB(5,8,18));
    rect(65, 35, 350, 202, RGB(35,48,68));
    rect(70, 40, 340, 192, RGB(18,27,42));
    drawCentered(58, "PAUSE", RGB(255,255,255), 3);
    drawCentered(112, "START REPRENDRE", RGB(60,220,255), 1);
    drawCentered(142, "X REPRENDRE", RGB(230,235,245), 1);
    drawCentered(166, "O RETOUR MENU", RGB(230,235,245), 1);
    drawCentered(205, "SELECT REUNION EN JEU", RGB(180,195,220), 1);
}

/* -------------------------------------------------- */
/* CREDITS                                             */
/* -------------------------------------------------- */

static void drawCredits(void)
{
    rect(0, 0, SW, SH, RGB(8,12,24));
    drawCentered(28, "CREDITS", RGB(255,255,255), 2);
    drawCentered(78, "AMONG US SOLO PSP", RGB(60,220,255), 2);
    drawCentered(116, "HOMEBREW ORIGINAL POUR PSP", RGB(220,230,245), 1);
    drawCentered(142, "JEU SOLO ET PNJ SIMULES", RGB(220,230,245), 1);
    drawCentered(168, "REFERENCE TECHNIQUE CSO FOURNI", RGB(190,200,220), 1);
    drawCentered(194, "RESSOURCES VISUELLES REFAITES", RGB(190,200,220), 1);
    drawCentered(238, "X OU O RETOUR", RGB(255,255,255), 1);
}

/* -------------------------------------------------- */
/* PARAMETRES                                          */
/* -------------------------------------------------- */

static void drawSettings(void)
{
    rect(0, 0, SW, SH, RGB(14,20,38));

    drawCentered(18, "PARAMETRES", RGB(255,255,255), 2);

    drawText(35, 65, "COULEUR", RGB(255,255,255), 2);
    drawCrewmate(205, 55, skins[skin]);
    drawText(280, 70, skinNames[skin], skins[skin], 2);

    drawText(35, 125, "VITESSE", RGB(255,255,255), 2);
    drawText(280, 130, speedNames[speedIndex],
             RGB(50,220,255), 2);

    drawText(35, 170, "GAUCHE DROITE COULEUR",
             RGB(190,200,220), 1);
    drawText(35, 187, "HAUT BAS VITESSE",
             RGB(190,200,220), 1);

    drawCentered(225, "X SAUVER O RETOUR",
                 RGB(255,255,255), 1);
    drawCentered(258, "VERSION 0.5.0", RGB(150,165,190), 1);
}

/* -------------------------------------------------- */
/* CARTE                                               */
/* -------------------------------------------------- */

static void drawMap(void)
{
    int i;
    char buf[32];

    /* Plan compact inspire de The Skeld avec salles et couloirs. */
    rect(0, 0, SW, SH, RGB(22,27,39));

    rect(92, 111, 300, 42, RGB(65,73,86));
    rect(185, 48, 45, 168, RGB(65,73,86));
    rect(35, 78, 150, 40, RGB(65,73,86));
    rect(292, 72, 145, 42, RGB(65,73,86));
    rect(92, 148, 42, 76, RGB(65,73,86));
    rect(340, 148, 42, 76, RGB(65,73,86));

    rect(12, 15, 112, 62, RGB(9,13,23)); rect(15, 18, 106, 56, RGB(50,62,78));
    drawText(25, 29, "MEDBAY", RGB(225,235,245), 1);
    rect(133, 12, 119, 48, RGB(9,13,23)); rect(136, 15, 113, 42, RGB(58,68,83));
    drawText(147, 23, "CAFETERIA", RGB(225,235,245), 1);
    rect(264, 12, 91, 58, RGB(9,13,23)); rect(267, 15, 85, 52, RGB(48,61,77));
    drawText(275, 23, "WEAPONS", RGB(225,235,245), 1);
    rect(365, 15, 102, 55, RGB(9,13,23)); rect(368, 18, 96, 49, RGB(48,61,77));
    drawText(375, 26, "NAV", RGB(225,235,245), 1);
    rect(12, 124, 76, 53, RGB(9,13,23)); rect(15, 127, 70, 47, RGB(52,63,79));
    drawText(20, 137, "SECURITY", RGB(225,235,245), 1);
    rect(12, 183, 112, 68, RGB(9,13,23)); rect(15, 186, 106, 62, RGB(48,61,77));
    drawText(23, 195, "ELECTRIC", RGB(225,235,245), 1);
    rect(137, 169, 110, 80, RGB(9,13,23)); rect(140, 172, 104, 74, RGB(48,61,77));
    drawText(153, 182, "STORAGE", RGB(225,235,245), 1);
    rect(264, 171, 91, 77, RGB(9,13,23)); rect(267, 174, 85, 71, RGB(48,61,77));
    drawText(279, 184, "ADMIN", RGB(225,235,245), 1);
    rect(365, 124, 102, 53, RGB(9,13,23)); rect(368, 127, 96, 47, RGB(52,63,79));
    drawText(378, 137, "O2", RGB(225,235,245), 1);
    rect(365, 183, 102, 68, RGB(9,13,23)); rect(368, 186, 96, 62, RGB(48,61,77));
    drawText(376, 195, "SHIELDS", RGB(225,235,245), 1);

    /* Details visuels des salles pour casser l'effet de simples rectangles. */
    /* Cafeteria : grande table centrale et petits terminaux. */
    rect(157, 28, 72, 17, RGB(28,39,54));
    rect(163, 30, 60, 13, RGB(95,125,145));
    rect(176, 27, 10, 4, RGB(120,210,235));
    rect(201, 27, 10, 4, RGB(120,210,235));
    /* MedBay : lits et scanner. */
    rect(25, 43, 24, 21, RGB(24,34,48));
    rect(28, 46, 18, 15, RGB(115,180,195));
    rect(54, 43, 24, 21, RGB(24,34,48));
    rect(57, 46, 18, 15, RGB(115,180,195));
    rect(88, 40, 20, 24, RGB(30,100,115));
    /* Weapons and Navigation : consoles. */
    rect(276, 32, 25, 23, RGB(24,35,49));
    rect(279, 35, 19, 17, RGB(80,160,190));
    rect(307, 32, 25, 23, RGB(24,35,49));
    rect(310, 35, 19, 17, RGB(80,160,190));
    rect(382, 33, 22, 23, RGB(24,35,49));
    rect(385, 36, 16, 17, RGB(70,145,185));
    rect(414, 33, 22, 23, RGB(24,35,49));
    rect(417, 36, 16, 17, RGB(70,145,185));
    /* Security cameras, Electrical cables, Storage crates, Admin table. */
    rect(28, 143, 45, 6, RGB(22,32,46));
    rect(32, 145, 9, 3, RGB(100,200,225));
    rect(45, 145, 9, 3, RGB(100,200,225));
    rect(58, 145, 9, 3, RGB(100,200,225));
    rect(28, 201, 28, 8, RGB(165,75,70));
    rect(28, 212, 28, 8, RGB(75,150,190));
    rect(67, 201, 28, 8, RGB(185,145,65));
    rect(67, 212, 28, 8, RGB(70,155,95));
    rect(153, 194, 32, 24, RGB(28,39,53));
    rect(157, 198, 24, 16, RGB(105,120,135));
    rect(202, 194, 32, 24, RGB(28,39,53));
    rect(206, 198, 24, 16, RGB(105,120,135));
    rect(279, 194, 58, 30, RGB(28,39,53));
    rect(284, 199, 48, 20, RGB(70,115,145));
    rect(294, 204, 28, 10, RGB(105,210,225));
    /* Marquage lumineux du couloir principal. */
    rect(110, 131, 265, 2, RGB(100,145,170));

    rect(45, 47, 8, 8, RGB(255,220,50));
    rect(183, 34, 8, 8, RGB(255,220,50));
    rect(300, 45, 8, 8, RGB(255,220,50));
    rect(296, 205, 8, 8, RGB(255,220,50));
    rect(176, 202, 8, 8, RGB(255,220,50));

    for (i = 0; i < 5; i++) {
        if (npc[i].alive)
            drawCrewmate(npc[i].x, npc[i].y, skins[npc[i].color]);
        else
            drawDead(npc[i].x, npc[i].y);
    }

    drawCrewmate(playerX, playerY, skins[skin]);

    rect(0, 0, SW, 18, RGB(5,8,18));
    sprintf(buf, "TACHES %d/%d", tasksDone, tasksTotal);
    drawText(8, 5, buf, RGB(255,255,255), 1);

    rect(8, 22, 105, 5, RGB(60,60,70));
    rect(8, 22, 105.0f * tasksDone / tasksTotal, 5,
         RGB(50,230,100));

    if (role == ROLE_IMPOSTOR)
        drawText(8, 254, "X TACHE CARRE TUER START PAUSE SELECT URGENCE", RGB(255,255,255), 1);
    else
        drawText(8, 254, "X TACHE CARRE REPORTER START PAUSE SELECT URGENCE", RGB(255,255,255), 1);
}

/* -------------------------------------------------- */
/* ROLE                                                */
/* -------------------------------------------------- */

static void drawRole(void)
{
    rect(0, 0, SW, SH, RGB(10,12,25));

    drawCentered(35, "TON ROLE", RGB(255,255,255), 2);

    if (role == ROLE_IMPOSTOR) {
        drawCentered(95, "IMPOSTEUR", RGB(255,50,50), 3);
        drawCentered(155, "ELIMINE LES AUTRES",
                     RGB(255,190,190), 1);
    } else {
        drawCentered(95, "EQUIPIER", RGB(60,220,255), 3);
        drawCentered(155, "TERMINE LES TACHES",
                     RGB(200,230,255), 1);
    }

    drawCrewmate(225, 185, skins[skin]);
    drawCentered(244, "X POUR CONTINUER", RGB(255,255,255), 1);
}

/* -------------------------------------------------- */
/* MINI-JEUX                                           */
/* -------------------------------------------------- */

static const char *taskNames[] = {
    "REPARER LES FILS",
    "CARTE MAGNETIQUE",
    "ASTEROIDES",
    "NETTOYER LE VENT"
};

static void drawTask(void)
{
    char buf[32];

    rect(0, 0, SW, SH, RGB(12,22,36));
    drawCentered(15, taskNames[taskIndex], RGB(255,255,255), 2);

    if (taskIndex == TASK_WIRES) {
        drawText(35, 60, "RELIE LES FILS", RGB(255,220,80), 1);

        rect(50, 95, 55, 18, RGB(220,60,60));
        rect(150, 95, 55, 18, RGB(60,220,100));
        rect(250, 95, 55, 18, RGB(70,130,255));
        rect(350, 95, 55, 18, RGB(245,210,50));

        rect(50, 125, 55, 18, RGB(60,220,100));
        rect(150, 125, 55, 18, RGB(220,60,60));
        rect(250, 125, 55, 18, RGB(245,210,50));
        rect(350, 125, 55, 18, RGB(70,130,255));
    } else if (taskIndex == TASK_CARD) {
        rect(125, 65, 230, 100, RGB(50,65,85));
        rect(145, 85, 190, 60, RGB(210,220,225));
        rect(160, 95, 45, 30, RGB(50,120,170));
        rect(220, 95, 90, 5, RGB(70,80,95));
        rect(220, 110, 70, 5, RGB(70,80,95));
    } else if (taskIndex == TASK_ASTEROIDS) {
        rect(60, 55, 360, 120, RGB(5,10,25));
        rect(100, 80, 12, 12, RGB(170,170,180));
        rect(170, 130, 10, 10, RGB(200,180,140));
        rect(250, 95, 15, 15, RGB(160,170,190));
        rect(330, 145, 12, 12, RGB(190,190,190));
        rect(380, 75, 9, 9, RGB(190,170,150));
    } else {
        rect(165, 65, 150, 95, RGB(55,65,75));
        rect(180, 80, 120, 65, RGB(15,20,28));
        rect(195, 95, 90, 35, RGB(35,45,60));
    }

    sprintf(buf, "PROGRESSION %d/3", taskProgress);
    drawCentered(205, buf, RGB(70,240,140), 1);
    drawCentered(230, "X ACTION", RGB(255,255,255), 1);
    drawCentered(247, "O QUITTER", RGB(255,255,255), 1);
}

/* -------------------------------------------------- */
/* REUNION                                             */
/* -------------------------------------------------- */

static void drawMeeting(void)
{
    int i;
    char line[48];
    rect(0, 0, SW, SH, RGB(12,18,30));
    rect(24, 26, 432, 216, RGB(36,48,66));
    rect(28, 30, 424, 208, RGB(22,31,45));
    drawCentered(7, meetingReported ? "CORPS SIGNALE" : "REUNION D URGENCE",
                 RGB(255,255,255), 2);
    drawCentered(34, witnessedKill ? "UN TEMOIN A VU LE MEURTRE" :
                 "DISCUSSION : QUI TE SEMBLE SUSPECT ?",
                 RGB(255,215,150), 1);
    for (i = 0; i < 5; i++) {
        int y = 53 + i * 31;
        if (i == voteCursor) rect(45, y - 3, 390, 27, RGB(70,95,125));
        else rect(45, y - 3, 390, 27, RGB(31,42,58));
        if (!npc[i].alive) {
            sprintf(line, "%d  %s  MORT", i + 1, skinNames[npc[i].color]);
            drawText(56, y + 4, line, RGB(125,130,145), 1);
        } else {
            sprintf(line, "%d  %s", i + 1, skinNames[npc[i].color]);
            drawText(56, y + 4, line, skins[npc[i].color], 1);
            if (witnessedKill && i == voteCursor)
                drawText(270, y + 4, "SUSPECT", RGB(255,90,90), 1);
            else if ((i + animTick / 120) % 3 == 0)
                drawText(270, y + 4, "J AI RIEN VU", RGB(200,210,225), 1);
            else if ((i + animTick / 120) % 3 == 1)
                drawText(270, y + 4, "J ETAIS AILLEURS", RGB(200,210,225), 1);
            else
                drawText(270, y + 4, "PAS DE PREUVE", RGB(200,210,225), 1);
        }
    }
    drawCentered(222, "HAUT BAS CHOISIR  X VOTER  O PASSER",
                 RGB(255,255,255), 1);
}

static void drawEject(void)
{
    char line[48];
    rect(0, 0, SW, SH, RGB(7,10,20));
    drawCentered(22, "RESULTAT DU VOTE", RGB(255,255,255), 2);
    if (ejectedIndex >= 0 && ejectedIndex < 5) {
        sprintf(line, "%s A ETE EJECTE", skinNames[npc[ejectedIndex].color]);
        drawCentered(82, line, RGB(255,220,160), 1);
        drawCrewmate(225, 115, skins[npc[ejectedIndex].color]);
        if (npc[ejectedIndex].isImpostor) {
            drawCentered(170, "ETAIT IMPOSTEUR", RGB(255,70,70), 2);
            drawCentered(202, "EQUIPIERS : VICTOIRE", RGB(70,255,130), 1);
        } else {
            drawCentered(170, "N ETAIT PAS IMPOSTEUR", RGB(220,230,245), 1);
        }
    } else {
        drawCentered(95, "PERSONNE N A ETE EJECTE", RGB(220,230,245), 1);
    }
    drawCentered(244, "X CONTINUER", RGB(255,255,255), 1);
}

/* -------------------------------------------------- */
/* FIN DE PARTIE                                       */
/* -------------------------------------------------- */

static void drawEnd(void)
{
    rect(0, 0, SW, SH, RGB(8,12,24));

    if (win)
        drawCentered(65, "VICTOIRE !", RGB(50,255,120), 3);
    else
        drawCentered(65, "DEFAITE !", RGB(255,60,60), 3);

    drawCentered(130, "PARTIE TERMINEE",
                 RGB(255,255,255), 1);
    drawCentered(190, "X REJOUER", RGB(255,255,255), 1);
    drawCentered(210, "O MENU", RGB(190,200,220), 1);
}

/* -------------------------------------------------- */
/* PROXIMITE                                           */
/* -------------------------------------------------- */

static int nearNpc(int index)
{
    float dx = playerX - npc[index].x;
    float dy = playerY - npc[index].y;

    return dx * dx + dy * dy < 1600.0f;
}

static int nearTask(void)
{
    static const float tx[4] = {60, 185, 300, 300};
    static const float ty[4] = {48, 38, 40, 205};
    int i;
    for (i = 0; i < 4; i++) {
        float dx = playerX + 10 - tx[i];
        float dy = playerY + 16 - ty[i];
        if (!taskCompleted[i] && dx * dx + dy * dy < 1900.0f)
            return i;
    }
    return -1;
}

/* -------------------------------------------------- */
/* COMMANDES                                           */
/* -------------------------------------------------- */

static void handleInput(unsigned int buttons,
                        unsigned int pressed)
{
    int i;

    if (scene == SCENE_MENU) {
        if (pressed & PSP_CTRL_UP) {
            selectedMenu--;
            if (selectedMenu < 0)
                selectedMenu = 3;
        }

        if (pressed & PSP_CTRL_DOWN) {
            selectedMenu++;
            if (selectedMenu > 3)
                selectedMenu = 0;
        }

        if (pressed & PSP_CTRL_CROSS) {
            if (selectedMenu == 0)
                initGame();
            else if (selectedMenu == 1)
                scene = SCENE_SETTINGS;
            else if (selectedMenu == 2)
                scene = SCENE_CREDITS;
            else
                sceKernelExitGame();
        }
    } else if (scene == SCENE_CREDITS) {
        if (pressed & (PSP_CTRL_CROSS | PSP_CTRL_CIRCLE)) {
            scene = SCENE_MENU;
            selectedMenu = 0;
        }
    } else if (scene == SCENE_PAUSE) {
        if (pressed & (PSP_CTRL_START | PSP_CTRL_CROSS))
            scene = SCENE_GAME;
        if (pressed & PSP_CTRL_CIRCLE) {
            scene = SCENE_MENU;
            selectedMenu = 0;
        }
    } else if (scene == SCENE_SETTINGS) {
        if (pressed & PSP_CTRL_LEFT) {
            skin = (skin + 9) % 10;
        }

        if (pressed & PSP_CTRL_RIGHT) {
            skin = (skin + 1) % 10;
        }

        if (pressed & PSP_CTRL_UP) {
            speedIndex = (speedIndex + 1) % 6;
        }

        if (pressed & PSP_CTRL_DOWN) {
            speedIndex = (speedIndex + 5) % 6;
        }

        if (pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_CROSS))
            scene = SCENE_MENU;
    } else if (scene == SCENE_ROLE) {
        if (pressed & PSP_CTRL_CROSS)
            scene = SCENE_GAME;
    } else if (scene == SCENE_GAME) {
        float speed = speeds[speedIndex];
        float nx = playerX, ny = playerY;
        playerMoving = !!(buttons & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT |
                                     PSP_CTRL_UP | PSP_CTRL_DOWN));
        if (buttons & PSP_CTRL_LEFT) nx -= speed;
        if (buttons & PSP_CTRL_RIGHT) nx += speed;
        if (buttons & PSP_CTRL_UP) ny -= speed;
        if (buttons & PSP_CTRL_DOWN) ny += speed;
        /* Collisions par axe : on peut longer un mur sans le traverser. */
        if (isWalkable(nx + 10, playerY + 16)) playerX = nx;
        if (isWalkable(playerX + 10, ny + 16)) playerY = ny;

        if (pressed & PSP_CTRL_CROSS) {
            int t = nearTask();

            if (t >= 0 && tasksDone < tasksTotal) {
                taskIndex = t;
                taskProgress = 0;
                scene = SCENE_TASK;
            }
        }

        if (pressed & PSP_CTRL_START) {
            scene = SCENE_PAUSE;
        }

        if (pressed & PSP_CTRL_SELECT) {
            meetingReported = 0;
            witnessedKill = 0;
            voteCursor = 0;
            resetVoteCursor();
            scene = SCENE_MEETING;
        }

        if (pressed & PSP_CTRL_SQUARE) {
            if (role == ROLE_IMPOSTOR) {
                for (i = 0; i < 5; i++) {
                    if (npc[i].alive && nearNpc(i)) {
                        int j;
                        float kx = npc[i].x, ky = npc[i].y;
                        npc[i].alive = 0;
                        npc[i].reported = 0;
                        for (j = 0; j < 5; j++) {
                            float wx, wy;
                            if (j == i || !npc[j].alive) continue;
                            wx = npc[j].x - kx;
                            wy = npc[j].y - ky;
                            if (wx * wx + wy * wy < 2500.0f) {
                                witnessedKill = 1;
                                meetingReported = 1;
                                npc[i].reported = 1;
                                resetVoteCursor();
                scene = SCENE_MEETING;
                                break;
                            }
                        }
                        break;
                    }
                }
            } else {
                for (i = 0; i < 5; i++) {
                    if (!npc[i].alive && nearNpc(i)) {
                        npc[i].reported = 1;
                        meetingReported = 1;
                        witnessedKill = 0;
                        resetVoteCursor();
                scene = SCENE_MEETING;
                        break;
                    }
                }
            }
        }

        if (role == ROLE_IMPOSTOR) {
            int alive = 0;

            for (i = 0; i < 5; i++) {
                if (npc[i].alive)
                    alive++;
            }

            if (alive == 0) {
                win = 1;
                scene = SCENE_END;
            }
        }
    } else if (scene == SCENE_TASK) {
        if (pressed & PSP_CTRL_CROSS) {
            taskProgress++;
            if (taskProgress >= 3) {
                if (!taskCompleted[taskIndex]) {
                    taskCompleted[taskIndex] = 1;
                    tasksDone++;
                }
                if (tasksDone >= tasksTotal) {
                    win = (role == ROLE_CREWMATE);
                    scene = SCENE_END;
                } else {
                    scene = SCENE_GAME;
                }
            }
        }

        if (pressed & PSP_CTRL_CIRCLE)
            scene = SCENE_GAME;
    } else if (scene == SCENE_MEETING) {
        if (pressed & PSP_CTRL_UP) {
            int tries;
            for (tries = 0; tries < 5; tries++) {
                voteCursor = (voteCursor + 4) % 5;
                if (npc[voteCursor].alive) break;
            }
        }
        if (pressed & PSP_CTRL_DOWN) {
            int tries;
            for (tries = 0; tries < 5; tries++) {
                voteCursor = (voteCursor + 1) % 5;
                if (npc[voteCursor].alive) break;
            }
        }
        if (pressed & PSP_CTRL_CROSS && npc[voteCursor].alive) {
            ejectedIndex = voteCursor;
            npc[voteCursor].alive = 0;
            npc[voteCursor].reported = 1;
            scene = SCENE_EJECT;
        }
        if (pressed & PSP_CTRL_CIRCLE) {
            meetingReported = 0;
            witnessedKill = 0;
            scene = SCENE_GAME;
        }
    } else if (scene == SCENE_EJECT) {
        if (pressed & PSP_CTRL_CROSS) {
            if (ejectedIndex >= 0 && npc[ejectedIndex].isImpostor) {
                win = (role == ROLE_CREWMATE);
                scene = SCENE_END;
            } else {
                int alive = 0;
                for (i = 0; i < 5; i++) if (npc[i].alive) alive++;
                if (role == ROLE_IMPOSTOR && alive == 0) {
                    win = 1;
                    scene = SCENE_END;
                } else {
                    meetingReported = 0;
                    witnessedKill = 0;
                    scene = SCENE_GAME;
                }
            }
        }
    } else if (scene == SCENE_END) {
        if (pressed & PSP_CTRL_CROSS)
            initGame();

        if (pressed & PSP_CTRL_CIRCLE) {
            scene = SCENE_MENU;
            selectedMenu = 0;
        }
    }
}

/* -------------------------------------------------- */
/* MAIN                                                */
/* -------------------------------------------------- */

int main(void)
{
    SceCtrlData pad;
    unsigned int pressed;

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    sceGuInit();
    sceGuStart(GU_DIRECT, guList);

    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BW);
    sceGuDispBuffer(SW, SH, (void *)0x88000, BW);
    sceGuDepthBuffer((void *)0x110000, BW);

    sceGuOffset(2048 - SW / 2, 2048 - SH / 2);
    sceGuViewport(2048, 2048, SW, SH);
    sceGuScissor(0, 0, SW, SH);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuClearColor(RGB(0,0,0));
    sceGuClearDepth(0);

    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    sceGuFinish();
    sceGuSync(0, 0);

    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    sceCtrlReadBufferPositive(&pad, 1);
    oldButtons = pad.Buttons;

    while (1) {
        sceCtrlReadBufferPositive(&pad, 1);
        {
            unsigned int buttons = pad.Buttons;
            /* Stick analogique + croix directionnelle en secours. */
            if (pad.Lx < 105) buttons |= PSP_CTRL_LEFT;
            if (pad.Lx > 150) buttons |= PSP_CTRL_RIGHT;
            if (pad.Ly < 105) buttons |= PSP_CTRL_UP;
            if (pad.Ly > 150) buttons |= PSP_CTRL_DOWN;
            pressed = buttons & ~oldButtons;
            oldButtons = buttons;
            animTick++;
            handleInput(buttons, pressed);
        }

        if (scene == SCENE_GAME)
            updateNPCs();

        sceGuStart(GU_DIRECT, guList);
        sceGuClearColor(RGB(0,0,0));
        sceGuClear(GU_COLOR_BUFFER_BIT);

        sceGuDisable(GU_DEPTH_TEST);
        sceGuDisable(GU_TEXTURE_2D);

        switch (scene) {
            case SCENE_MENU:
                drawMenu();
                break;
            case SCENE_SETTINGS:
                drawSettings();
                break;
            case SCENE_ROLE:
                drawRole();
                break;
            case SCENE_GAME:
                drawMap();
                break;
            case SCENE_TASK:
                drawTask();
                break;
            case SCENE_MEETING:
                drawMeeting();
                break;
            case SCENE_EJECT:
                drawEject();
                break;
            case SCENE_END:
                drawEnd();
                break;
            case SCENE_PAUSE:
                drawPause();
                break;
            case SCENE_CREDITS:
                drawCredits();
                break;
        }

        sceGuFinish();
        sceGuSync(0, 0);

        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }

    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
