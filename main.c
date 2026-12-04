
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
#include <pspiofilemgr.h>
#include "ai.h"
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspge.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <png.h>
#include <malloc.h>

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
} Crewmate;

enum {
    SCENE_MENU,
    SCENE_SETTINGS,
    SCENE_CREATE,
    SCENE_ROLE,
    SCENE_GAME,
    SCENE_TASK,
    SCENE_MEETING,
    SCENE_END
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

static float playerX = 255.0f;
static float playerY = 68.0f;

static int win = 0;
static unsigned int oldButtons = 0;
static unsigned int oldAnalogButtons = 0;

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

static AiGame aiGame;
static AiLearning aiLearning;
static int selectedBotCount = 14;
static int botCount = 14;
static int aiFrame = 0;
static int playerRoom = 0;
static int animationFrame = 0;
static int playerMoving = 0;
static int selectedVote = 0;

/* Menu principal original de PSPDEV (texture chargee depuis Assets/Pictures). */
static unsigned int *mainMenuTexture = NULL;
static int mainMenuTextureLoaded = 0;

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

/* Ellipse tessellee : formes arrondies sans sprite ni image externe. */
static void drawOval(float x, float y, float w, float h,
                     unsigned int color)
{
    int i;
    const int segments = 16;
    Vertex *v = (Vertex *)sceGuGetMemory(sizeof(Vertex) * (segments + 2));
    v[0].color = color;
    v[0].x = x + w * 0.5f;
    v[0].y = y + h * 0.5f;
    v[0].z = 0.0f;
    for (i = 0; i <= segments; ++i) {
        float a = (float)i * 6.28318530718f / (float)segments;
        v[i + 1].color = color;
        v[i + 1].x = x + w * 0.5f + cosf(a) * w * 0.5f;
        v[i + 1].y = y + h * 0.5f + sinf(a) * h * 0.5f;
        v[i + 1].z = 0.0f;
    }
    sceGuDrawArray(GU_TRIANGLE_FAN,
        GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
        segments + 2, NULL, v);
}

/*
 * Equipier reconstruit en formes vectorielles :
 * sac a dos, combinaison bombée, deux jambes mobiles et visiere en relief.
 * Aucun PNG/GIF de skin n'est utilise par ce moteur.
 */
static void drawCrewmatePose(float x, float y, unsigned int color,
                             int phase, int moving)
{
    static const signed char gait[8] = {0, 1, 3, 2, 0, -1, -3, -2};
    int step = moving ? gait[(phase >> 1) & 7] : 0;
    float bob = moving ? (float)((phase & 7) < 4 ? 1 : 0) : 0.0f;
    float bodyY = y - bob;

    /* Ombre au sol et sac a dos. */
    drawOval(x + 3, y + 32, 29, 7, RGB(8,13,22));
    drawOval(x - 1, bodyY + 15, 11, 19, RGB(18,35,48));
    drawOval(x + 1, bodyY + 16, 8, 16, color);

    /* Jambes separees, avec une vraie alternance de marche. */
    drawOval(x + 5.0f - (float)step, bodyY + 27, 11, 12, RGB(18,35,48));
    drawOval(x + 6.0f - (float)step, bodyY + 28, 9, 10, color);
    drawOval(x + 19.0f + (float)step, bodyY + 27, 11, 12, RGB(18,35,48));
    drawOval(x + 20.0f + (float)step, bodyY + 28, 9, 10, color);

    /* Bras cote gauche. */
    drawOval(x + 1, bodyY + 15 + (float)(step * 0.25f),
             9, 17, RGB(18,35,48));
    drawOval(x + 2, bodyY + 16 + (float)(step * 0.25f),
             7, 14, color);

    /* Corps arrondi avec contour sombre. */
    drawOval(x + 5, bodyY + 5, 27, 29, RGB(12,27,39));
    drawOval(x + 7, bodyY + 7, 23, 26, color);
    drawOval(x + 10, bodyY + 3, 18, 15, color);

    /* Visiere bombée, contour, reflet et lueur. */
    drawOval(x + 14, bodyY + 9, 22, 14, RGB(10,31,47));
    drawOval(x + 15, bodyY + 10, 19, 11, RGB(105,190,218));
    drawOval(x + 17, bodyY + 11, 13, 5, RGB(190,235,247));
    drawOval(x + 29, bodyY + 14, 3, 2, RGB(225,249,255));
}

static void drawCrewmate(float x, float y, unsigned int color)
{
    drawCrewmatePose(x, y, color, 0, 0);
}

static void drawCrewmateAnimated(float x, float y, unsigned int color,
                                 int phase, int moving)
{
    drawCrewmatePose(x, y, color, phase, moving);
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

static void loadAiLearning(void)
{
    SceUID fd;
    sceIoMkdir("ms0:/PSP/SAVEDATA",0777);
    sceIoMkdir("ms0:/PSP/SAVEDATA/AMONGUSAI",0777);
    fd=sceIoOpen("ms0:/PSP/SAVEDATA/AMONGUSAI/learning.dat",PSP_O_RDONLY,0777);
    if(fd>=0){int n=sceIoRead(fd,&aiLearning,sizeof(aiLearning));sceIoClose(fd);if(n!=(int)sizeof(aiLearning)||aiLearning.magic!=AI_LEARNING_MAGIC||aiLearning.version!=AI_LEARNING_VERSION)ai_learning_init(&aiLearning);}
    else ai_learning_init(&aiLearning);
}
static void saveAiLearning(void)
{
    SceUID fd;
    if(!aiGame.learning_dirty)return;
    sceIoMkdir("ms0:/PSP/SAVEDATA",0777);
    sceIoMkdir("ms0:/PSP/SAVEDATA/AMONGUSAI",0777);
    fd=sceIoOpen("ms0:/PSP/SAVEDATA/AMONGUSAI/learning.dat",PSP_O_WRONLY|PSP_O_CREAT|PSP_O_TRUNC,0777);
    if(fd>=0){sceIoWrite(fd,&aiGame.learning,sizeof(aiGame.learning));sceIoClose(fd);aiGame.learning_dirty=0;}
}
static int roomForPlayer(void)
{
    if(playerY<112.0f && playerX>190.0f && playerX<330.0f) return 2; /* Cafeteria */
    if(playerX<105.0f && playerY<100.0f) return 0; /* Upper engine */
    if(playerX<75.0f && playerY<180.0f) return 8; /* Reactor */
    if(playerX<155.0f && playerY<180.0f) return 1; /* Security */
    if(playerX<225.0f && playerY<145.0f) return 9; /* MedBay */
    if(playerX<225.0f && playerY>175.0f) return 10; /* Electrical */
    if(playerY>180.0f && playerX<330.0f) return 6; /* Storage */
    if(playerX>315.0f && playerY<110.0f) return 3; /* Admin */
    if(playerX>405.0f && playerY<160.0f) return 7; /* Navigation */
    if(playerX>340.0f && playerY>180.0f) return 11; /* Shields */
    if(playerX>260.0f && playerY>130.0f) return 5; /* Communications */
    return 4; /* Weapons / corridors */
}
static void roomPosition(int room,float *x,float *y)
{
    /* Centres des 12 zones logiques de The Skeld, en 480x272. */
    static const float px[AI_ROOM_COUNT]={82,126,255,350,420,300,260,438,48,190,185,390};
    static const float py[AI_ROOM_COUNT]={62,142,68,82,120,158,218,140,130,112,215,220};
    if(room<0||room>=AI_ROOM_COUNT)room=2;
    *x=px[room];*y=py[room];
}
static void botPosition(int index,float *x,float *y)
{
    roomPosition(aiGame.bots[index].room,x,y);
    *x+=(float)((index%3)-1)*12.0f;
    *y+=(float)(((index/3)%3)-1)*8.0f;
}
static void initGame(void)
{
    playerX=255.0f;playerY=68.0f;tasksDone=0;taskProgress=0;win=0;aiFrame=0;selectedVote=0;
    botCount=selectedBotCount;loadAiLearning();ai_init_count(&aiGame,&aiLearning,botCount);
    role=(aiGame.human_role==AI_IMPOSTOR)?ROLE_IMPOSTOR:ROLE_CREWMATE;
    playerRoom=roomForPlayer();ai_set_human_state(&aiGame,playerRoom,1);
    scene=SCENE_ROLE;
}

/* -------------------------------------------------- */
/* MENU                                                */
/* -------------------------------------------------- */

typedef struct {
    float u, v;
    unsigned int color;
    float x, y, z;
} MenuTextureVertex;

static void loadMainMenuTexture(void)
{
    static const char *paths[] = {
        "ms0:/PSP/GAME/AmongUsSolo/Assets/Pictures/1_20261110_004844_0000.png",
        "ms0:/PSP/GAME/AmongUsSolo-PSP/Assets/Pictures/1_20261110_004844_0000.png",
        "Assets/Pictures/1_20261110_004844_0000.png"
    };
    png_image image;
    unsigned char *decoded;
    int i;

    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    for (i = 0; i < (int)(sizeof(paths) / sizeof(paths[0])); ++i) {
        if (!png_image_begin_read_from_file(&image, paths[i]))
            continue;
        if (image.width != SW || image.height != SH) {
            png_image_free(&image);
            memset(&image, 0, sizeof(image));
            image.version = PNG_IMAGE_VERSION;
            continue;
        }
        image.format = PNG_FORMAT_RGBA;
        decoded = (unsigned char *)malloc(PNG_IMAGE_SIZE(image));
        mainMenuTexture = (unsigned int *)memalign(16, 512 * 512 * 4);
        if (!decoded || !mainMenuTexture) {
            if (decoded) free(decoded);
            if (mainMenuTexture) free(mainMenuTexture);
            decoded = NULL;
            mainMenuTexture = NULL;
            png_image_free(&image);
            return;
        }
        memset(mainMenuTexture, 0, 512 * 512 * 4);
        if (png_image_finish_read(&image, NULL, decoded, 0, NULL)) {
            int row;
            for (row = 0; row < SH; ++row)
                memcpy((unsigned char *)mainMenuTexture + row * 512 * 4,
                       decoded + row * SW * 4, SW * 4);
            mainMenuTextureLoaded = 1;
        }
        free(decoded);
        png_image_free(&image);
        if (mainMenuTextureLoaded) {
            sceKernelDcacheWritebackRange(mainMenuTexture, 512 * 512 * 4);
            return;
        }
        free(mainMenuTexture);
        mainMenuTexture = NULL;
        memset(&image, 0, sizeof(image));
        image.version = PNG_IMAGE_VERSION;
    }
}

static void drawMainMenuArtwork(void)
{
    MenuTextureVertex *v;
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, 512, 512, 512, mainMenuTexture);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    v = (MenuTextureVertex *)sceGuGetMemory(sizeof(MenuTextureVertex) * 4);
    v[0].u=0.0f;   v[0].v=0.0f;   v[0].x=0.0f;   v[0].y=0.0f;
    v[1].u=480.0f; v[1].v=0.0f;   v[1].x=480.0f; v[1].y=0.0f;
    v[2].u=0.0f;   v[2].v=272.0f; v[2].x=0.0f;   v[2].y=272.0f;
    v[3].u=480.0f; v[3].v=272.0f; v[3].x=480.0f; v[3].y=272.0f;
    v[0].color=v[1].color=v[2].color=v[3].color=0xFFFFFFFF;
    v[0].z=v[1].z=v[2].z=v[3].z=0.0f;
    sceGuDrawArray(GU_TRIANGLE_STRIP,
        GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF |
        GU_TRANSFORM_2D, 4, NULL, v);
    sceGuDisable(GU_TEXTURE_2D);
}

static void drawMenu(void)
{
    int selectedY;
    if (mainMenuTextureLoaded) {
        drawMainMenuArtwork();
        /* Focus visuel sur les trois actions gerees par le jeu. */
        selectedY = selectedMenu == 0 ? 80 :
                    (selectedMenu == 1 ? 222 : 244);
        rect(15, (float)selectedY, 145, 2, RGB(255,245,185));
        rect(15, (float)(selectedY + 20), 145, 2, RGB(255,245,185));
        rect(15, (float)selectedY, 2, 22, RGB(255,245,185));
        rect(158, (float)selectedY, 2, 22, RGB(255,245,185));
        return;
    }

    /* Repli si l'image du menu n'est pas presente sur la Memory Stick. */
    rect(0, 0, SW, SH, RGB(8,15,29));
    rect(10, 10, 460, 252, RGB(22,38,53));
    rect(15, 15, 450, 242, RGB(8,19,32));
    drawCentered(22, "AMONG US SOLO PSP", RGB(235,250,255), 2);
    drawCrewmate(28, 65, skins[skin]);
    drawCentered(105, "JOUER", selectedMenu == 0 ? RGB(65,235,225) : RGB(220,230,240), 2);
    drawCentered(145, "PARAMETRES", selectedMenu == 1 ? RGB(65,235,225) : RGB(220,230,240), 2);
    drawCentered(185, "QUITTER", selectedMenu == 2 ? RGB(65,235,225) : RGB(220,230,240), 2);
}

static void drawCreateGame(void)
{
    char countText[32];
    rect(0,0,SW,SH,RGB(12,17,34));
    drawCentered(28,"CREER UNE PARTIE",RGB(255,255,255),2);
    drawCentered(80,"NOMBRE DE BOTS",RGB(190,205,225),1);
    sprintf(countText,"%02d",selectedBotCount);
    drawCentered(112,countText,RGB(50,220,255),4);
    drawCentered(166,"JOUEURS TOTAL",RGB(190,205,225),1);
    sprintf(countText,"%02d",selectedBotCount+1);
    drawCentered(188,countText,RGB(255,255,255),2);
    drawCentered(235,"GAUCHE DROITE REGLER",RGB(190,205,225),1);
    drawCentered(252,"X LANCER  O RETOUR",RGB(255,255,255),1);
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
    drawCentered(258, "VERSION 0.5.3", RGB(150,165,190), 1);
}

/* -------------------------------------------------- */
/* CARTE                                               */
/* -------------------------------------------------- */

static void drawMap(void)
{
    int i;
    char buf[32];
    unsigned int wall=RGB(32,43,46), floor=RGB(104,112,105);
    unsigned int corridor=RGB(83,119,128), edge=RGB(20,29,33);
    unsigned int room=RGB(75,91,88), light=RGB(150,166,154);

    /* Fond de coque et couloirs : plan The Skeld adapte au 480x272. */
    rect(0,0,SW,SH,RGB(15,22,25));
    rect(22,18,436,236,wall);
    rect(30,25,420,220,edge);

    /* Couloirs principaux, dessines avant les salles. */
    rect(92,53,120,18,corridor);       /* upper engine -> cafeteria */
    rect(210,53,120,18,corridor);      /* cafeteria -> weapons */
    rect(242,88,22,80,corridor);       /* cafeteria -> central */
    rect(120,132,142,18,corridor);     /* medbay/security -> central */
    rect(55,145,170,18,corridor);      /* reactor -> electrical */
    rect(175,160,22,48,corridor);      /* electrical -> storage */
    rect(250,158,130,18,corridor);     /* storage -> comms/shields */
    rect(325,82,22,100,corridor);      /* admin -> lower */
    rect(345,112,95,18,corridor);      /* navigation corridor */
    rect(382,180,22,42,corridor);      /* shields access */

    /* Salles avec contours, sols et reperes visuels. */
    rect(205,18,125,94,edge); rect(209,22,117,86,RGB(139,145,128));
    rect(218,30,99,68,RGB(166,169,147));
    /* Tables de cafeteria */
    rect(229,40,22,13,RGB(40,115,157)); rect(270,40,22,13,RGB(40,115,157));
    rect(249,72,22,13,RGB(40,115,157)); rect(218,77,18,12,RGB(40,115,157));
    rect(292,77,18,12,RGB(40,115,157));

    rect(30,28,67,48,edge); rect(34,32,59,40,room); /* upper engine */
    rect(31,111,55,61,edge); rect(35,115,47,53,RGB(72,66,103)); /* reactor */
    rect(91,106,65,55,edge); rect(95,110,57,47,RGB(91,77,105)); /* security */
    rect(155,92,65,48,edge); rect(159,96,57,40,RGB(103,125,130)); /* medbay */
    rect(150,183,68,53,edge); rect(154,187,60,45,RGB(92,79,71)); /* electrical */
    rect(218,184,105,58,edge); rect(222,188,97,50,RGB(91,100,91)); /* storage */
    rect(325,35,57,61,edge); rect(329,39,49,53,RGB(115,89,101)); /* admin */
    rect(386,94,58,58,edge); rect(390,98,50,50,RGB(83,105,119)); /* navigation */
    rect(354,190,75,47,edge); rect(358,194,67,39,RGB(112,105,83)); /* shields */
    rect(265,139,65,43,edge); rect(269,143,57,35,RGB(88,111,103)); /* comms */
    rect(103,174,42,38,edge); rect(107,178,34,30,RGB(105,92,82)); /* lower engine */
    rect(30,178,67,58,edge); rect(34,182,59,50,RGB(91,75,68)); /* reactor lower */

    /* Portes et details de salle. */
    rect(206,107,18,4,light); rect(242,107,18,4,light);
    rect(92,53,4,18,light); rect(151,132,8,4,light);
    rect(217,202,5,18,light); rect(320,203,5,18,light);
    rect(379,113,5,18,light); rect(352,191,5,18,light);
    drawText(226,25,"CAFETERIA",RGB(28,45,48),1);
    drawText(40,37,"UPPER ENG",RGB(225,230,220),1);
    drawText(39,121,"REACTOR",RGB(225,230,220),1);
    drawText(100,117,"SECURITY",RGB(225,230,220),1);
    drawText(164,103,"MEDBAY",RGB(30,45,50),1);
    drawText(158,194,"ELECTRICAL",RGB(230,220,205),1);
    drawText(235,195,"STORAGE",RGB(230,230,210),1);
    drawText(336,45,"ADMIN",RGB(235,220,225),1);
    drawText(397,105,"NAV",RGB(225,230,240),1);
    drawText(368,201,"SHIELDS",RGB(35,45,40),1);
    drawText(278,151,"COMMS",RGB(230,235,225),1);

    /* Emplacements de taches. */
    rect(48,142,7,7,RGB(255,210,55));
    rect(170,116,7,7,RGB(255,210,55));
    rect(283,210,7,7,RGB(255,210,55));
    rect(403,122,7,7,RGB(255,210,55));

    for(i=0;i<botCount;i++){
        float bx,by; botPosition(i,&bx,&by);
        if (aiGame.bots[i].alive) {
            int botMoving = (aiGame.bots[i].room != aiGame.bots[i].target_room);
            drawCrewmateAnimated(bx, by, skins[(i+2)%10],
                                 animationFrame + i * 3, botMoving);
        } else drawDead(bx,by);
    }
    drawCrewmateAnimated(playerX, playerY, skins[skin],
                         animationFrame, playerMoving);

    rect(0,0,SW,18,RGB(5,8,18));
    sprintf(buf,"TACHES %d/%d",tasksDone,tasksTotal);
    drawText(8,5,buf,RGB(255,255,255),1);
    rect(8,22,105,5,RGB(60,60,70));
    rect(8,22,105.0f*tasksDone/tasksTotal,5,RGB(50,230,100));
    drawText(8,254,"X TACHE  CARRE ACTION  START REUNION",RGB(255,255,255),1);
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
    int i,start;
    char line[76],target[24];
    rect(0,0,SW,SH,RGB(25,12,20));rect(18,34,444,208,RGB(65,35,40));
    drawCentered(10,"REUNION D URGENCE",RGB(255,255,255),2);
    drawText(28,42,aiGame.phase==AI_VOTING?"VOTE EN COURS":"DISCUSSION",RGB(255,220,220),1);
    start=aiGame.chat_count-6;if(start<0)start=0;
    for(i=start;i<aiGame.chat_count;i++){
        const char *speaker=aiGame.chat[i].speaker<0?"SYSTEME":
            (aiGame.chat[i].speaker==botCount?"JOUEUR":aiGame.bots[aiGame.chat[i].speaker].name);
        snprintf(line,sizeof(line),"%.10s: %.58s",speaker,aiGame.chat[i].text);
        drawText(28,62+(i-start)*24,line,aiGame.chat[i].kind?RGB(255,220,120):RGB(245,245,245),1);
    }
    if(aiGame.phase==AI_VOTING){
        if(selectedVote<botCount)snprintf(target,sizeof(target),"%.18s",aiGame.bots[selectedVote].name);
        else snprintf(target,sizeof(target),"JOUEUR");
        drawText(28,218,"CIBLE:",RGB(255,255,255),1);drawText(78,218,target,RGB(70,220,255),1);
        drawText(28,236,"HAUT BAS CHOISIR  X VOTER",RGB(255,255,255),1);
    }else drawCentered(236,"LES BOTS DISCUTENT...",RGB(220,220,230),1);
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
    float x,y,dx,dy;
    if(index<0||index>=botCount)return 0;
    botPosition(index,&x,&y);dx=playerX-x;dy=playerY-y;
    return dx*dx+dy*dy<1600.0f;
}

static int nearTask(void)
{
    float tx[] = {65, 360, 65, 360};
    float ty[] = {65, 65, 195, 195};
    int i;

    for (i = 0; i < 4; i++) {
        float dx = playerX - tx[i];
        float dy = playerY - ty[i];

        if (dx * dx + dy * dy < 2300.0f)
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
                selectedMenu = 2;
        }

        if (pressed & PSP_CTRL_DOWN) {
            selectedMenu++;
            if (selectedMenu > 2)
                selectedMenu = 0;
        }

        if (pressed & PSP_CTRL_CROSS) {
            if (selectedMenu == 0)
                scene = SCENE_CREATE;
            else if (selectedMenu == 1)
                scene = SCENE_SETTINGS;
            else
                sceKernelExitGame();
        }
    } else if (scene == SCENE_CREATE) {
        if(pressed&PSP_CTRL_LEFT){if(selectedBotCount>3)--selectedBotCount;}
        if(pressed&PSP_CTRL_RIGHT){if(selectedBotCount<14)++selectedBotCount;}
        if(pressed&PSP_CTRL_CROSS)initGame();
        if(pressed&PSP_CTRL_CIRCLE)scene=SCENE_MENU;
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
        playerMoving = (buttons & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT |
                                   PSP_CTRL_UP | PSP_CTRL_DOWN)) != 0;

        if (buttons & PSP_CTRL_LEFT)
            playerX -= speed;
        if (buttons & PSP_CTRL_RIGHT)
            playerX += speed;
        if (buttons & PSP_CTRL_UP)
            playerY -= speed;
        if (buttons & PSP_CTRL_DOWN)
            playerY += speed;

        if (playerX < 15) playerX = 15;
        if (playerX > 435) playerX = 435;
        if (playerY < 25) playerY = 25;
        if (playerY > 225) playerY = 225;

        if (pressed & PSP_CTRL_CROSS) {
            int t = nearTask();

            if (t >= 0 && tasksDone < tasksTotal) {
                taskIndex = t;
                taskProgress = 0;
                scene = SCENE_TASK;
            }
        }

        playerRoom=roomForPlayer();ai_set_human_state(&aiGame,playerRoom,1);
        if (pressed & PSP_CTRL_START){ai_force_meeting(&aiGame);scene=SCENE_MEETING;}

        if(pressed&PSP_CTRL_SQUARE){
            for(i=0;i<botCount;i++)if(nearNpc(i)){
                if(role==ROLE_IMPOSTOR&&aiGame.bots[i].alive)ai_human_kill_bot(&aiGame,i);
                else if(role==ROLE_CREWMATE&&!aiGame.bots[i].alive){ai_report_body(&aiGame,i);scene=SCENE_MEETING;}
                break;
            }
        }
    } else if (scene == SCENE_TASK) {
        if (pressed & PSP_CTRL_CROSS) {
            taskProgress++;

            if (taskProgress >= 3) {
                tasksDone++;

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
        if(aiGame.phase==AI_VOTING){
            if(pressed&PSP_CTRL_UP){selectedVote=(selectedVote+botCount)%(botCount+1);}
            if(pressed&PSP_CTRL_DOWN){selectedVote=(selectedVote+1)%(botCount+1);}
            if(pressed&PSP_CTRL_CROSS)ai_player_vote(&aiGame,selectedVote);
        }
        if(pressed&PSP_CTRL_CIRCLE&&aiGame.phase==AI_PLAYING)scene=SCENE_GAME;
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
    unsigned int analogButtons;
    unsigned int analogPressed;

    sceCtrlSetSamplingCycle(0);
    /* Active la lecture des axes analogiques du joystick PSP. */
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    sceGuInit();
    loadMainMenuTexture();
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
        ++animationFrame;
        sceCtrlReadBufferPositive(&pad, 1);
        /* Zone morte pour eviter les mouvements dus au bruit du joystick. */
        analogButtons = 0;
        if (pad.Lx < 88) analogButtons |= PSP_CTRL_LEFT;
        if (pad.Lx > 168) analogButtons |= PSP_CTRL_RIGHT;
        if (pad.Ly < 88) analogButtons |= PSP_CTRL_UP;
        if (pad.Ly > 168) analogButtons |= PSP_CTRL_DOWN;
        analogPressed = analogButtons & ~oldAnalogButtons;
        oldAnalogButtons = analogButtons;

        pressed = (pad.Buttons & ~oldButtons) | analogPressed;
        oldButtons = pad.Buttons;

        handleInput(pad.Buttons | analogButtons, pressed);
        if(scene==SCENE_GAME||scene==SCENE_MEETING){
            playerRoom=roomForPlayer();ai_set_human_state(&aiGame,playerRoom,aiGame.human_alive);
            if(++aiFrame>=8){aiFrame=0;ai_step(&aiGame);saveAiLearning();}
            if(!aiGame.human_alive){win=0;scene=SCENE_END;}
            else if(aiGame.phase==AI_CREW_WIN){win=(role==ROLE_CREWMATE);scene=SCENE_END;}
            else if(aiGame.phase==AI_IMPOSTOR_WIN){win=(role==ROLE_IMPOSTOR);scene=SCENE_END;}
            else if(aiGame.phase==AI_DISCUSSION||aiGame.phase==AI_VOTING)scene=SCENE_MEETING;
            else if(scene==SCENE_MEETING&&aiGame.phase==AI_PLAYING)scene=SCENE_GAME;
        }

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
            case SCENE_CREATE:
                drawCreateGame();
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
            case SCENE_END:
                drawEnd();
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
