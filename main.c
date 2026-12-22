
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
#include "voice_engine.h"
#include "ota_boot.h"
#include "ota_update.h"
#include "adhoc_multiplayer.h"
#include <pspaudio.h>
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
#ifndef AMONGUS_VERSION
#define AMONGUS_VERSION "0.5.6"
#endif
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
    SCENE_CAMERAS,
    SCENE_MEETING,
    SCENE_END,
    SCENE_KEYBOARD,
    SCENE_QUICKCHAT,
    SCENE_SPLASH,
    SCENE_OTA,
    SCENE_MULTIPLAYER,
    SCENE_SCAN,
    SCENE_LOBBY,
    SCENE_COSMETICS
};

enum {
    ROLE_CREWMATE,
    ROLE_IMPOSTOR
};

enum {
    TASK_WIRES,
    TASK_CARD,
    TASK_ASTEROIDS,
    TASK_FUEL_UPPER,
    TASK_FUEL_LOWER,
    TASK_REACTOR,
    TASK_DOWNLOAD,
    TASK_EMPTY_TRASH,
    TASK_CALIBRATE,
    TASK_ALIGN_ENGINE,
    TASK_CLEAN_O2,
    TASK_PRIME_SHIELDS,
    TASK_STABILIZE_STEERING,
    TASK_UNLOCK_MANIFOLDS,
    TASK_INSPECT_SAMPLE,
    TASK_SUBMIT_SCAN,
    TASK_CHART_COURSE,
    TASK_DIVERT_POWER,
    TASK_COUNT
};

enum {
    SABOTAGE_NONE,
    SABOTAGE_REACTOR,
    SABOTAGE_O2,
    SABOTAGE_LIGHTS,
    SABOTAGE_COMMS
};

static int scene = SCENE_SPLASH;
static int splashFrames = 0;
static int quickChatCursor = 0;
static int role = ROLE_CREWMATE;
static int selectedMenu = 0;
static int skin = 1; /* Rouge est le personnage de base. */
static int speedIndex = 2;
static int otaProfile = 1;
static int multiplayerCursor = 0;
static int roomCursor = 0;
static int multiplayerMode = 0;
static int lobbyArrivalFrames = 0;
static int lobbySoundChannel = -1;
static short lobbySound[2048 * 2] __attribute__((aligned(64)));
static int cosmeticCredits = 0;
static int cosmeticTrack = 0;
static int cosmeticNode = 0;
static unsigned int cosmeticUnlocks = 0;
static int equippedCosmetic = -1;

#define COSMETIC_SAVE_MAGIC 0x43554245u
typedef struct {
    unsigned int magic;
    int credits;
    unsigned int unlocks;
    int equipped;
} CosmeticSaveData;

static void saveCosmeticProgress(void)
{
    CosmeticSaveData data;
    SceUID fd;
    memset(&data,0,sizeof(data));
    data.magic=COSMETIC_SAVE_MAGIC;
    data.credits=cosmeticCredits;
    data.unlocks=cosmeticUnlocks;
    data.equipped=equippedCosmetic;
    sceIoMkdir("ms0:/PSP/SAVEDATA/AUSPSP000",0777);
    fd=sceIoOpen("ms0:/PSP/SAVEDATA/AUSPSP000/cubes.dat",PSP_O_WRONLY|PSP_O_CREAT|PSP_O_TRUNC,0777);
    if(fd>=0){sceIoWrite(fd,&data,sizeof(data));sceIoClose(fd);}
}

static void loadCosmeticProgress(void)
{
    CosmeticSaveData data;
    SceUID fd=sceIoOpen("ms0:/PSP/SAVEDATA/AUSPSP000/cubes.dat",PSP_O_RDONLY,0777);
    if(fd<0)return;
    memset(&data,0,sizeof(data));
    if(sceIoRead(fd,&data,sizeof(data))==(int)sizeof(data) && data.magic==COSMETIC_SAVE_MAGIC){
        cosmeticCredits=data.credits<0?0:data.credits;
        cosmeticUnlocks=data.unlocks&0x00FFFFFFu;
        equippedCosmetic=(data.equipped>=0 && data.equipped<12)?data.equipped:-1;
    }
    sceIoClose(fd);
}

static int tasksDone = 0;
static const int tasksTotal = TASK_COUNT;
static int taskIndex = 0;
static int taskProgress = 0;
static unsigned int completedTaskMask = 0;
static int taskInputIndex = 0;
static int taskTimer = 0;
static int sabotageType = SABOTAGE_NONE;
static int sabotageTimer = 0;
static int sabotageRepairProgress = 0;
static int sabotageFrameCounter = 0;
static int playerInVent = 0;
static int ventRoom = -1;
static int selectedCamera = 0;

static float playerX = 255.0f;
static float playerY = 68.0f;
static int mapCameraInitialized = 0;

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
static int keyboardCursor = 0;
static int voiceLevel = 0;
static int voiceStatus = 0;
static char playerMessage[64] = "";
static int playerMessageLength = 0;

/* Textures chargees depuis Assets/Pictures au demarrage. */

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
 * Personnage Among Us redessine : silhouette compacte, deux jambes,
 * sac lateral et grande visiere. Le joystick et les coordonnees restent inchanges.
 */
static float crewmateScale = 1.0f;

static void drawCrewmatePose(float x, float y, unsigned int color,
                             int phase, int moving)
{
    static const signed char gait[8] = {0, 1, 2, 1, 0, -1, -2, -1};
    float s = crewmateScale;
    float step = moving ? (float)gait[(phase >> 1) & 7] * s : 0.0f;
    float bob = moving && ((phase & 7) >= 4) ? s : 0.0f;
    float top = y - bob;

    /* Ombre au sol. */
    drawOval(x + 2*s, y + 35*s, 36*s, 5*s, RGB(5,9,16));

    /* Sac a dos, volume distinct du corps. */
    drawOval(x - 2*s, top + 13*s, 13*s, 21*s, RGB(8,18,29));
    rect(x + 2*s, top + 17*s, 7*s, 13*s, RGB(8,18,29));
    drawOval(x, top + 14*s, 10*s, 17*s, color);
    rect(x + 3*s, top + 18*s, 5*s, 10*s, color);
    drawOval(x + 1*s, top + 15*s, 3*s, 5*s,
             RGB(255,255,255) & 0x55FFFFFF);

    /* Bottes separees et animees. */
    drawOval(x + 5*s - step, top + 27*s, 13*s, 13*s, RGB(7,15,25));
    drawOval(x + 19*s + step, top + 27*s, 13*s, 13*s, RGB(7,15,25));
    drawOval(x + 7*s - step, top + 28*s, 10*s, 10*s, color);
    drawOval(x + 21*s + step, top + 28*s, 10*s, 10*s, color);
    rect(x + 8*s - step, top + 36*s, 8*s, 2*s, RGB(5,12,20));
    rect(x + 22*s + step, top + 36*s, 8*s, 2*s, RGB(5,12,20));

    /* Combinaison : contour, dome et bas arrondi. */
    drawOval(x + 5*s, top + 1*s, 29*s, 22*s, RGB(5,15,25));
    rect(x + 5*s, top + 11*s, 29*s, 16*s, RGB(5,15,25));
    drawOval(x + 5*s, top + 20*s, 29*s, 14*s, RGB(5,15,25));

    drawOval(x + 7*s, top + 3*s, 25*s, 18*s, color);
    rect(x + 7*s, top + 12*s, 25*s, 14*s, color);
    drawOval(x + 7*s, top + 21*s, 25*s, 10*s, color);

    /* Reflets sur la combinaison. */
    drawOval(x + 8*s, top + 8*s, 3*s, 14*s,
             RGB(255,255,255) & 0x44FFFFFF);
    rect(x + 10*s, top + 5*s, 9*s, 2*s,
         RGB(255,255,255) & 0x33FFFFFF);

    /* Visiere panoramique en plusieurs couches. */
    drawOval(x + 13*s, top + 9*s, 24*s, 16*s, RGB(4,17,29));
    drawOval(x + 14*s, top + 10*s, 21*s, 13*s, RGB(37,91,119));
    drawOval(x + 16*s, top + 11*s, 16*s, 6*s, RGB(176,225,244));
    drawOval(x + 17*s, top + 12*s, 10*s, 3*s, RGB(225,246,255));
    drawOval(x + 31*s, top + 17*s, 2*s, 2*s, RGB(245,253,255));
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

static unsigned int cosmeticTrackColor(int cosmetic)
{
    static const unsigned int colors[3]={RGB(160,105,235),RGB(55,195,220),RGB(245,170,75)};
    if(cosmetic<0 || cosmetic>=12)return RGB(255,255,255);
    return colors[cosmetic/4];
}

static void drawCosmeticOverlay(float x,float y,int cosmetic)
{
    unsigned int col;
    int node;
    if(cosmetic<0 || cosmetic>=12)return;
    col=cosmeticTrackColor(cosmetic);
    node=cosmetic%4;
    if(node==0){
        rect(x+7,y+6,23,5,col);
        rect(x+12,y+1,13,7,col);
    }else if(node==1){
        rect(x+9,y+1,5,10,col);
        rect(x+23,y+1,5,10,col);
        rect(x+8,y+7,22,4,col);
    }else if(node==2){
        drawOval(x+8,y-7,24,8,col);
        drawOval(x+12,y-5,16,4,RGB(12,20,34));
    }else{
        drawOval(x+29,y+20,12,12,col);
        drawOval(x+32,y+23,6,6,RGB(225,245,255));
    }
}

/* JEB_ reprend l'effet arc-en-ciel du mouton jeb_ de Minecraft. */
static unsigned int jebRainbowColor(int frame)
{
    float t = (float)frame * 0.045f;
    int r = (int)(127.5f + 127.5f * sinf(t));
    int g = (int)(127.5f + 127.5f * sinf(t + 2.0943951f));
    int b = (int)(127.5f + 127.5f * sinf(t + 4.1887902f));
    return RGB(r, g, b);
}

static void drawDead(float x, float y)
{
    float s = crewmateScale;
    rect(x, y + 12*s, 24*s, 8*s, RGB(180,30,30));
    rect(x + 4*s, y + 9*s, 5*s, 5*s, RGB(180,30,30));
    rect(x + 14*s, y + 9*s, 5*s, 5*s, RGB(180,30,30));
    rect(x + 10*s, y + 11*s, 3*s, 3*s, RGB(230,220,210));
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
static void roomPosition(int room,float *x,float *y);

static int roomForPlayer(void)
{
    /* Index identique a la table des 14 salles de src/ai.c. */
    if (playerX >= 210.0f && playerX <= 330.0f && playerY < 120.0f) return 0; /* Cafeteria */
    if (playerX >= 345.0f && playerX <= 420.0f && playerY < 95.0f) return 1; /* Weapons */
    if (playerX >= 315.0f && playerX <= 375.0f && playerY >= 90.0f && playerY < 145.0f) return 2; /* O2 */
    if (playerX >= 415.0f && playerY >= 95.0f && playerY < 170.0f) return 3; /* Navigation */
    if (playerX >= 355.0f && playerX <= 425.0f && playerY >= 165.0f && playerY < 235.0f) return 4; /* Shields */
    if (playerX >= 295.0f && playerX <= 365.0f && playerY >= 215.0f) return 5; /* Comms */
    if (playerX >= 225.0f && playerX <= 305.0f && playerY >= 165.0f) return 6; /* Storage */
    if (playerX >= 295.0f && playerX <= 375.0f && playerY >= 130.0f && playerY < 210.0f) return 7; /* Admin */
    if (playerX >= 155.0f && playerX < 225.0f && playerY >= 165.0f) return 8; /* Electrical */
    if (playerX >= 65.0f && playerX <= 140.0f && playerY >= 165.0f) return 9; /* Lower Engine */
    if (playerX >= 65.0f && playerX <= 140.0f && playerY < 100.0f) return 10; /* Upper Engine */
    if (playerX >= 175.0f && playerX <= 230.0f && playerY >= 70.0f && playerY < 155.0f) return 11; /* MedBay */
    if (playerX < 85.0f && playerY >= 95.0f && playerY < 175.0f) return 12; /* Reactor */
    if (playerX >= 120.0f && playerX < 180.0f && playerY >= 112.0f && playerY < 175.0f) return 13; /* Security */

    /* Dans un couloir, choisir la salle la plus proche au lieu de mentir a l'IA. */
    {
        int room, nearest = 0;
        float rx, ry, dx, dy, best = 1.0e30f;
        for (room = 0; room < AI_ROOM_COUNT; ++room) {
            roomPosition(room, &rx, &ry);
            dx = playerX - rx;
            dy = playerY - ry;
            if (dx * dx + dy * dy < best) {
                best = dx * dx + dy * dy;
                nearest = room;
            }
        }
        return nearest;
    }
}
static void roomPosition(int room,float *x,float *y)
{
    /* Positions libres dans les 14 vraies salles du PNG The Skeld. */
    static const float px[AI_ROOM_COUNT]={
        270,390,340,440,400,310,280,350,210,110,110,180,25,165
    };
    static const float py[AI_ROOM_COUNT]={
        110,80,125,150,215,250,230,185,225,220,85,130,150,155
    };
    if(room<0||room>=AI_ROOM_COUNT)room=0;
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
    playerX=252.0f;playerY=90.0f;mapCameraInitialized=0;tasksDone=0;taskProgress=0;completedTaskMask=0;taskInputIndex=0;taskTimer=0;sabotageType=SABOTAGE_NONE;sabotageTimer=0;sabotageRepairProgress=0;sabotageFrameCounter=0;playerInVent=0;ventRoom=-1;win=0;aiFrame=0;selectedVote=0;
    botCount=selectedBotCount;loadAiLearning();ai_init_count(&aiGame,&aiLearning,botCount);
    /* Le premier bot est notre JEB_ arc-en-ciel. */
    aiGame.bots[0].name = "JEB_";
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

static unsigned int *mainMenuTexture = NULL;
static unsigned int *theSkeldTexture = NULL;
static unsigned int *splashTexture = NULL;
static int mainMenuTextureLoaded = 0;
static int theSkeldTextureLoaded = 0;

/* Camera monde : la carte defile sous le joueur, comme dans Among Us. */
#define SKELD_WORLD_W 480.0f
#define SKELD_WORLD_H 272.0f
#define SKELD_CAMERA_ZOOM 1.45f
static float mapCameraX = 0.0f;
static float mapCameraY = 0.0f;

static void updateMapCamera(void)
{
    float viewW = (float)SW / SKELD_CAMERA_ZOOM;
    float viewH = (float)SH / SKELD_CAMERA_ZOOM;
    float targetX = playerX - viewW * 0.5f;
    float targetY = playerY - viewH * 0.5f;

    if (targetX < 0.0f) targetX = 0.0f;
    if (targetY < 0.0f) targetY = 0.0f;
    if (targetX > SKELD_WORLD_W - viewW)
        targetX = SKELD_WORLD_W - viewW;
    if (targetY > SKELD_WORLD_H - viewH)
        targetY = SKELD_WORLD_H - viewH;

    if (!mapCameraInitialized) {
        mapCameraX = targetX;
        mapCameraY = targetY;
        mapCameraInitialized = 1;
    } else {
        /* Suivi amorti : la camera ne saute pas a chaque frame. */
        mapCameraX += (targetX - mapCameraX) * 0.18f;
        mapCameraY += (targetY - mapCameraY) * 0.18f;
    }
}

static float worldToScreenX(float worldX)
{
    return (worldX - mapCameraX) * SKELD_CAMERA_ZOOM;
}

static float worldToScreenY(float worldY)
{
    return (worldY - mapCameraY) * SKELD_CAMERA_ZOOM;
}


/*
 * Lit un PNG en flux et le redimensionne directement vers une texture PSP
 * 480x272 (stockee dans un buffer 512x512). Cela evite de decoder les
 * 11,9 Mo de The Skeld en pleine resolution dans la RAM limitee de la PSP.
 */
static unsigned int *loadPngTexture(const char *path)
{
    FILE *fp = NULL;
    png_structp png = NULL;
    png_infop info = NULL;
    png_bytep row = NULL;
    unsigned int *texture = NULL;
    png_uint_32 srcW = 0, srcH = 0, srcY;
    png_size_t rowBytes;
    int bitDepth, colorType, interlaceType, compressionType, filterType;
    int passes, pass, x, destY;

    fp = fopen(path, "rb");
    if (!fp) return NULL;

    png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) { fclose(fp); return NULL; }

    info = png_create_info_struct(png);
    if (!info) {
        png_destroy_read_struct(&png, NULL, NULL);
        fclose(fp);
        return NULL;
    }

    if (setjmp(png_jmpbuf(png))) {
        if (row) free(row);
        if (texture) free(texture);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return NULL;
    }

    png_init_io(png, fp);
    png_read_info(png, info);
    png_get_IHDR(png, info, &srcW, &srcH, &bitDepth, &colorType,
                 &interlaceType, &compressionType, &filterType);

    if (srcW == 0 || srcH == 0 || srcW > 16384 || srcH > 16384 ||
        interlaceType != PNG_INTERLACE_NONE) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return NULL;
    }

    if (bitDepth == 16) png_set_strip_16(png);
    if (colorType == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (colorType == PNG_COLOR_TYPE_GRAY && bitDepth < 8)
        png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS))
        png_set_tRNS_to_alpha(png);
    if (colorType == PNG_COLOR_TYPE_GRAY ||
        colorType == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png);
    if (!(colorType & PNG_COLOR_MASK_ALPHA) &&
        !png_get_valid(png, info, PNG_INFO_tRNS))
        png_set_add_alpha(png, 0xFF, PNG_FILLER_AFTER);

    passes = png_set_interlace_handling(png);
    png_read_update_info(png, info);
    rowBytes = png_get_rowbytes(png, info);
    if (png_get_channels(png, info) != 4 || rowBytes < (png_size_t)srcW * 4) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return NULL;
    }

    row = (png_bytep)malloc(rowBytes);
    texture = (unsigned int *)memalign(16, 512 * 512 * 4);
    if (!row || !texture) {
        if (row) free(row);
        if (texture) free(texture);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return NULL;
    }

    memset(texture, 0, 512 * 512 * 4);
    memset(row, 0, rowBytes);

    for (pass = 0; pass < passes; ++pass) {
        destY = 0;
        for (srcY = 0; srcY < srcH; ++srcY) {
            png_read_row(png, row, NULL);
            while (destY < SH &&
                   ((png_uint_32)destY * srcH) / SH == srcY) {
                unsigned char *dst =
                    (unsigned char *)texture + destY * 512 * 4;
                for (x = 0; x < SW; ++x) {
                    png_uint_32 srcX = ((png_uint_32)x * srcW) / SW;
                    memcpy(dst + x * 4, row + srcX * 4, 4);
                }
                ++destY;
            }
        }
    }

    png_read_end(png, NULL);
    free(row);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    sceKernelDcacheWritebackRange(texture, 512 * 512 * 4);
    return texture;
}

static unsigned int *loadPngFromPaths(const char **paths, int count)
{
    int i;
    unsigned int *texture;
    for (i = 0; i < count; ++i) {
        texture = loadPngTexture(paths[i]);
        if (texture) return texture;
    }
    return NULL;
}

static void loadMainMenuTexture(void)
{
    static const char *paths[] = {
        "ms0:/PSP/GAME/AmongUsSolo-PSP/data/art/1_20261110_004844_0000.png",
        "ms0:/PSP/GAME/AmongUsSolo-PSP/slot-a/data/art/1_20261110_004844_0000.png",
        "ms0:/PSP/GAME/AmongUsSolo-PSP/slot-b/data/art/1_20261110_004844_0000.png",
        "ms0:/PSP/GAME/AmongUsSolo/data/art/1_20261110_004844_0000.png",
        "ef0:/PSP/GAME/AmongUsSolo-PSP/data/art/1_20261110_004844_0000.png",
        "data/art/1_20261110_004844_0000.png",
        "slot-a/data/art/1_20261110_004844_0000.png",
        "slot-b/data/art/1_20261110_004844_0000.png"
    };
    mainMenuTexture = loadPngFromPaths(paths, 8);
    mainMenuTextureLoaded = (mainMenuTexture != NULL);
}

static void loadSplashTexture(void)
{
    static const char *paths[] = {
        "ms0:/PSP/GAME/AmongUsSolo-PSP/data/art/InShot_20261213_013948218.png",
        "ms0:/PSP/GAME/AmongUsSolo-PSP/slot-a/data/art/InShot_20261213_013948218.png",
        "ms0:/PSP/GAME/AmongUsSolo-PSP/slot-b/data/art/InShot_20261213_013948218.png",
        "ms0:/PSP/GAME/AmongUsSolo/data/art/InShot_20261213_013948218.png",
        "ef0:/PSP/GAME/AmongUsSolo-PSP/data/art/InShot_20261213_013948218.png",
        "data/art/InShot_20261213_013948218.png",
        "slot-a/data/art/InShot_20261213_013948218.png",
        "slot-b/data/art/InShot_20261213_013948218.png"
    };
    splashTexture = loadPngFromPaths(paths, 8);
}

static void loadTheSkeldTexture(void)
{
    static const char *paths[] = {
        "ms0:/PSP/GAME/AmongUsSolo-PSP/data/art/ic_TheSkeldMap.png",
        "ms0:/PSP/GAME/AmongUsSolo-PSP/slot-a/data/art/ic_TheSkeldMap.png",
        "ms0:/PSP/GAME/AmongUsSolo-PSP/slot-b/data/art/ic_TheSkeldMap.png",
        "ms0:/PSP/GAME/AmongUsSolo/data/art/ic_TheSkeldMap.png",
        "ef0:/PSP/GAME/AmongUsSolo-PSP/data/art/ic_TheSkeldMap.png",
        "ef0:/PSP/GAME/AmongUsSolo-PSP/slot-a/data/art/ic_TheSkeldMap.png",
        "data/art/ic_TheSkeldMap.png",
        "Assets/Pictures/ic_TheSkeldMap.png"
    };
    theSkeldTexture = loadPngFromPaths(paths, 8);
    theSkeldTextureLoaded = (theSkeldTexture != NULL);
}

static void drawTexture(unsigned int *texture)
{
    MenuTextureVertex *v;
    if (!texture) return;

    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, 512, 512, 512, texture);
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

/* Dessine la carte en zoom, avec un decalage de camera en coordonnees monde. */
static void drawMapTexture(void)
{
    MenuTextureVertex *v;
    float left = -mapCameraX * SKELD_CAMERA_ZOOM;
    float top = -mapCameraY * SKELD_CAMERA_ZOOM;
    float right = left + SKELD_WORLD_W * SKELD_CAMERA_ZOOM;
    float bottom = top + SKELD_WORLD_H * SKELD_CAMERA_ZOOM;

    if (!theSkeldTexture) return;

    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, 512, 512, 512, theSkeldTexture);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);

    v = (MenuTextureVertex *)sceGuGetMemory(sizeof(MenuTextureVertex) * 4);
    v[0].u = 0.0f;   v[0].v = 0.0f;   v[0].x = left;  v[0].y = top;
    v[1].u = 480.0f; v[1].v = 0.0f;   v[1].x = right; v[1].y = top;
    v[2].u = 0.0f;   v[2].v = 272.0f; v[2].x = left;  v[2].y = bottom;
    v[3].u = 480.0f; v[3].v = 272.0f; v[3].x = right; v[3].y = bottom;
    v[0].color = v[1].color = v[2].color = v[3].color = 0xFFFFFFFF;
    v[0].z = v[1].z = v[2].z = v[3].z = 0.0f;

    sceGuDrawArray(GU_TRIANGLE_STRIP,
        GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF |
        GU_TRANSFORM_2D, 4, NULL, v);
    sceGuDisable(GU_TEXTURE_2D);
}

static void drawSplash(void)
{
    if (splashTexture) drawTexture(splashTexture);
    else rect(0, 0, SW, SH, RGB(7,12,24));
    rect(0, 224, SW, 48, RGB(5,9,18));
    drawCentered(232, "AMONG US PSP", RGB(245,250,255), 2);
    drawCentered(255, "CHARGEMENT...", RGB(100,225,230), 1);
    rect(120, 218, 240, 3, RGB(45,65,75));
    rect(120, 218, (float)((splashFrames % 181) * 240 / 180), 3, RGB(65,225,205));
}

static void drawMainMenuArtwork(void)
{
    drawTexture(mainMenuTexture);
}

static void drawMenu(void)
{
    int selectedY;
    if (mainMenuTextureLoaded) {
        drawMainMenuArtwork();
        /* Focus visuel sur les trois actions gerees par le jeu. */
        {
            int selectedX, selectedW, selectedH;
            unsigned int focus = RGB(30,225,230);
            if (selectedMenu == 0) {
                selectedX = 17; selectedY = 83;
                selectedW = 140; selectedH = 27; /* PLAY */
            } else if (selectedMenu == 1) {
                selectedX = 17; selectedY = 215;
                selectedW = 140; selectedH = 24; /* SETTINGS */
            } else {
                selectedX = 116; selectedY = 240;
                selectedW = 43; selectedH = 19; /* QUIT */
            }
            /* Cadre lumineux ajuste au bouton reel du visuel du menu. */
            rect((float)selectedX, (float)selectedY, (float)selectedW, 2, focus);
            rect((float)selectedX, (float)(selectedY + selectedH - 2),
                 (float)selectedW, 2, focus);
            rect((float)selectedX, (float)selectedY, 2, (float)selectedH, focus);
            rect((float)(selectedX + selectedW - 2), (float)selectedY,
                 2, (float)selectedH, focus);
        }
#if defined(OTA_TEST_BUILD) && OTA_TEST_BUILD
        rect(0, 252, SW, 20, RGB(5, 25, 18));
        drawCentered(258, "MIS A JOUR AVEC SUCCES !", RGB(90,255,150), 1);
#endif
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
    drawCentered(239,"GAUCHE DROITE : BOTS",RGB(190,205,225),1);
    drawCentered(255,"X SOLO   TRIANGLE MULTI   O RETOUR",RGB(255,255,255),1);
}

static void drawMultiplayerMenu(void)
{
    const char *items[4]={"CREER UNE SALLE","REJOINDRE UNE SALLE","COSMICUBES","RETOUR"};
    int i;
    rect(0,0,SW,SH,RGB(7,14,28));
    rect(18,18,444,236,RGB(20,37,55));
    drawCentered(30,"MULTIJOUEUR LOCAL",RGB(255,255,255),2);
    drawCentered(58,"WI-FI AD-HOC PSP",RGB(80,225,230),1);
    for(i=0;i<4;i++){
        unsigned int col=(i==multiplayerCursor)?RGB(80,235,220):RGB(205,220,235);
        rect(86,88+i*34,308,25,(i==multiplayerCursor)?RGB(28,85,91):RGB(13,28,43));
        drawCentered(95+i*34,items[i],col,1);
    }
    drawCentered(236,"X VALIDER   O RETOUR",RGB(230,235,245),1);
}

static void drawScanRooms(void)
{
    int i;
    rect(0,0,SW,SH,RGB(5,13,26));
    drawCentered(24,"SALLES DISPONIBLES",RGB(255,255,255),2);
    if(adhoc_is_scanning()) drawCentered(62,"RECHERCHE EN COURS...",RGB(90,220,235),1);
    else if(adhoc_room_count()==0) drawCentered(94,"AUCUNE SALLE AUS TROUVEE",RGB(255,190,100),1);
    for(i=0;i<adhoc_room_count() && i<6;i++){
        unsigned int col=(i==roomCursor)?RGB(80,245,220):RGB(215,225,235);
        rect(62,76+i*27,356,22,(i==roomCursor)?RGB(24,72,78):RGB(16,31,46));
        drawCentered(82+i*27,adhoc_room_name(i),col,1);
    }
    drawCentered(235,"X REJOINDRE   TRIANGLE ACTUALISER",RGB(220,230,240),1);
    drawCentered(253,"O RETOUR",RGB(170,190,210),1);
}

static void drawLobby(void)
{
    static const float px[5]={94,164,240,316,386};
    static const float py[5]={154,126,112,126,154};
    int i, humans=adhoc_human_count();
    rect(0,0,SW,SH,RGB(4,10,22));
    /* Baies vitrees et coque de la navette d'attente. */
    rect(18,20,444,205,RGB(35,51,70));
    rect(25,27,430,190,RGB(12,24,40));
    for(i=0;i<5;i++){
        rect(42+i*82,42,60,34,RGB(20,70,92));
        rect(46+i*82,46,52,26,RGB(55,145,165));
        rect(48+i*82,48,48,3,RGB(155,225,235));
    }
    drawOval(55,125,370,78,RGB(28,38,53));
    rect(85,158,310,28,RGB(47,58,74));
    rect(105,162,270,4,RGB(100,125,145));
    drawCentered(8,"NAVETTE - SALLE D'ATTENTE",RGB(245,250,255),1);
    drawCrewmateAnimated(px[0]-17,py[0],skins[skin],animationFrame,1);
    drawCosmeticOverlay(px[0]-17,py[0],equippedCosmetic);
    drawText((int)px[0]-25,(int)py[0]+42,"TOI",RGB(255,255,255),1);
    for(i=0;i<ADHOC_MAX_REMOTE;i++){
        const AdhocRemotePlayer *p=adhoc_remote_player(i);
        if(p && p->active){
            drawCrewmateAnimated(px[i+1]-17,py[i+1],skins[p->color],animationFrame+i*5,1);
            drawCosmeticOverlay(px[i+1]-17,py[i+1],p->cosmetic);
            drawText((int)px[i+1]-28,(int)py[i+1]+42,p->name,RGB(235,245,255),1);
        }else{
            drawOval(px[i+1]-12,py[i+1]+9,24,24,RGB(30,45,60));
            rect(px[i+1]-7,py[i+1]+17,14,9,RGB(65,85,105));
        }
    }
    if(lobbyArrivalFrames>0){
        int radius=12+(45-lobbyArrivalFrames)%20;
        drawOval(228-radius,88-radius,2*radius,2*radius,RGB(70,235,230));
    }
    drawCentered(205,adhoc_is_connected()?"CONNEXION AD-HOC ETABLIE":"CONNEXION A LA NAVETTE...",RGB(100,235,220),1);
    {
        char status[48];
        int bots=10-humans;
        if(bots<0)bots=0;
        snprintf(status,sizeof(status),"JOUEURS %d/10  -  BOTS EN RESERVE %d",humans,bots);
        drawCentered(225,status,RGB(230,235,245),1);
    }
    if(adhoc_is_host()) drawCentered(246,"X : LANCER LA PARTIE",RGB(90,245,160),1);
    else drawCentered(246,"EN ATTENTE DU CREATEUR",RGB(200,215,230),1);
    drawCentered(263,"O : QUITTER LA SALLE",RGB(175,190,210),1);
}

static void drawCosmetics(void)
{
    static const char *tracks[3]={"NEBULA","DEEP SEA","STARFALL"};
    static const unsigned int trackColors[3]={RGB(150,90,220),RGB(45,180,210),RGB(245,165,65)};
    int i;
    rect(0,0,SW,SH,RGB(8,12,29));
    drawCentered(20,"COSMICUBES",RGB(255,255,255),2);
    drawCentered(45,"PROGRESSION COSMETIQUE LOCALE",RGB(150,190,220),1);
    drawOval(200,63,80,62,trackColors[cosmeticTrack]);
    rect(221,75,38,38,RGB(220,235,255));
    rect(229,83,22,22,trackColors[cosmeticTrack]);
    drawCentered(133,tracks[cosmeticTrack],trackColors[cosmeticTrack],2);
    if(equippedCosmetic>=0)drawCentered(150,"COSMETIQUE EQUIPE",RGB(110,240,175),1);
    for(i=0;i<4;i++){
        unsigned int bit=1u<<(cosmeticTrack*4+i);
        unsigned int col=(cosmeticUnlocks&bit)?RGB(80,235,150):RGB(95,110,130);
        rect(54+i*96,159,68,34,col);
        drawCentered(171+i*0,"",col,1);
        if(cosmeticUnlocks&bit) drawText(78+i*96,172,"OK",RGB(8,20,25),1);
        else drawText(78+i*96,172,"3",RGB(255,255,255),1);
        if(i==cosmeticNode) rect(52+i*96,157,72,38,RGB(255,245,120));
    }
    {
        char credits[40];
        snprintf(credits,sizeof(credits),"ETOILES : %d",cosmeticCredits);
        drawCentered(213,credits,RGB(255,225,110),1);
    }
    drawCentered(238,"GAUCHE/DROITE : CUBE  HAUT/BAS : NOEUD",RGB(190,205,225),1);
    drawCentered(257,"X : DEVERROUILLER (3)   O : RETOUR",RGB(235,240,250),1);
}

static void playLobbyArrivalSound(void)
{
    int i;
    if(lobbySoundChannel<0)
        lobbySoundChannel=sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL,2048,PSP_AUDIO_FORMAT_STEREO);
    if(lobbySoundChannel<0)return;
    for(i=0;i<2048;i++){
        float t=(float)i/44100.0f;
        float envelope=(1.0f-(float)i/2048.0f);
        float freq=740.0f+360.0f*(float)i/2048.0f;
        short sample=(short)(sinf(6.2831853f*freq*t)*envelope*4200.0f);
        lobbySound[i*2]=sample;
        lobbySound[i*2+1]=sample;
    }
    sceAudioOutputPannedBlocking(lobbySoundChannel,PSP_AUDIO_VOLUME_MAX/2,
                                 PSP_AUDIO_VOLUME_MAX/2,lobbySound);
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

    drawCentered(218, "TRIANGLE : MISE A JOUR OTA", RGB(80,225,220), 1);
    drawCentered(230, "CARRE : COSMICUBES", RGB(90,220,255), 1);
    drawCentered(248, "X SAUVER O RETOUR", RGB(255,255,255), 1);
    drawCentered(258, "VERSION " AMONGUS_VERSION, RGB(150,165,190), 1);
}

static void drawOta(void)
{
    char line[64];
    int status=ota_update_status();
    rect(0,0,SW,SH,RGB(9,17,31));
    rect(10,10,460,252,RGB(23,39,55));
    drawCentered(20,"MISE A JOUR OTA",RGB(255,255,255),2);
    drawText(28,58,"PROFIL WI-FI PSP",RGB(190,210,225),1);
    snprintf(line,sizeof(line),"%02d / 10",otaProfile);
    drawText(300,58,line,RGB(80,225,220),2);
    drawText(28,93,ota_update_message(),RGB(245,225,160),1);
    if(ota_update_version()[0]){
        snprintf(line,sizeof(line),"VERSION DISPONIBLE : %.24s",ota_update_version());
        drawText(28,120,line,RGB(80,225,220),1);
    }
    if(status==OTA_STATUS_DOWNLOADING||status==OTA_STATUS_VERIFYING){
        int p=ota_update_progress();
        rect(28,154,424,14,RGB(55,70,85));
        rect(28,154,(float)(424*p/100),14,RGB(55,220,170));
        snprintf(line,sizeof(line),"%d%%",p);
        drawCentered(178,line,RGB(255,255,255),1);
    }
    if(status==OTA_STATUS_READY_REBOOT){
        drawCentered(178,"INSTALLATION TERMINEE",RGB(80,240,150),1);
        drawCentered(202,"START : REDEMARRER SUR LA NOUVELLE VERSION",RGB(255,255,255),1);
    }else if(status==OTA_STATUS_AVAILABLE){
        drawCentered(178,"X : TELECHARGER ET INSTALLER",RGB(80,240,150),1);
    }else if(status==OTA_STATUS_IDLE||status==OTA_STATUS_UP_TO_DATE||status==OTA_STATUS_ERROR){
        drawCentered(178,"X : VERIFIER LES MISES A JOUR",RGB(255,255,255),1);
    }
    drawCentered(238,"GAUCHE/DROITE : PROFIL WI-FI",RGB(190,205,220),1);
    drawCentered(256,"O : RETOUR",RGB(190,205,220),1);
}

/* -------------------------------------------------- */
/* CARTE                                               */
/* -------------------------------------------------- */

static void drawMap(void)
{
    int i;
    char buf[32];

    /* La camera suit le joueur et reste dans les limites de la carte. */
    updateMapCamera();
    crewmateScale = SKELD_CAMERA_ZOOM;

    if (theSkeldTextureLoaded) {
        drawMapTexture();
    } else {
        rect(0, 0, SW, SH, RGB(18,25,34));
        drawCentered(118, "THE SKELD PNG INTROUVABLE",
                     RGB(255,210,90), 1);
    }

    /* Les taches non terminees sont signalees directement sur la carte. */
    if(role==ROLE_CREWMATE) {
        static const float tx[TASK_COUNT]={190,335,380,100,100,45,335,290,210,100,45,380,390,210,280,280,390,210};
        static const float ty[TASK_COUNT]={205,170,55,60,205,135,155,225,225,60,135,205,55,225,75,75,55,225};
        int t;
        for(t=0;t<TASK_COUNT;t++) if(!(completedTaskMask&(1u<<t))) {
            float sx=worldToScreenX(tx[t]), sy=worldToScreenY(ty[t]);
            drawOval(sx,sy,8*SKELD_CAMERA_ZOOM,8*SKELD_CAMERA_ZOOM,RGB(255,220,75));
            drawOval(sx+2*SKELD_CAMERA_ZOOM,sy+2*SKELD_CAMERA_ZOOM,
                     4*SKELD_CAMERA_ZOOM,4*SKELD_CAMERA_ZOOM,RGB(20,35,50));
        }
    }

    /* Tous les personnages utilisent les memes coordonnees monde. */
    for (i = 0; i < botCount; ++i) {
        float bx, by, sx, sy;
        botPosition(i, &bx, &by);
        sx = worldToScreenX(bx);
        sy = worldToScreenY(by);
        if (aiGame.bots[i].alive) {
            int botMoving =
                (aiGame.bots[i].room != aiGame.bots[i].target_room);
            if (i == 0) {
                drawCrewmateAnimated(sx, sy, jebRainbowColor(animationFrame),
                                     animationFrame, botMoving);
                drawText((int)(sx + 2*SKELD_CAMERA_ZOOM), (int)(sy - 10*SKELD_CAMERA_ZOOM), "JEB_",
                         RGB(255,255,255), 1);
            } else {
                drawCrewmateAnimated(sx, sy, skins[(i + 2) % 10],
                                     animationFrame + i * 3, botMoving);
            }
        } else {
            drawDead(sx, sy);
        }
    }

    if(!playerInVent) {
        drawCrewmateAnimated(worldToScreenX(playerX), worldToScreenY(playerY),
                             skins[skin], animationFrame, playerMoving);
        drawCosmeticOverlay(worldToScreenX(playerX),worldToScreenY(playerY),equippedCosmetic);
    }
    if(multiplayerMode){
        int rp;
        for(rp=0;rp<ADHOC_MAX_REMOTE;rp++){
            const AdhocRemotePlayer *remote=adhoc_remote_player(rp);
            if(remote && remote->active)
                {float rx=worldToScreenX((float)remote->x), ry=worldToScreenY((float)remote->y);
                 drawCrewmateAnimated(rx,ry,skins[remote->color],animationFrame+rp*4,1);
                 drawCosmeticOverlay(rx,ry,remote->cosmetic);}
        }
    }

    crewmateScale = 1.0f;

    /* Event markers for vents, rendered in world coordinates. */
    {
        static const float vx[5]={82,145,192,300,390};
        static const float vy[5]={78,205,205,185,185};
        for(i=0;i<5;i++) {
            float sx=worldToScreenX(vx[i]), sy=worldToScreenY(vy[i]);
            rect(sx,sy,18*SKELD_CAMERA_ZOOM,10*SKELD_CAMERA_ZOOM,RGB(20,25,32));
            rect(sx+3*SKELD_CAMERA_ZOOM,sy+2*SKELD_CAMERA_ZOOM,
                 12*SKELD_CAMERA_ZOOM,6*SKELD_CAMERA_ZOOM,RGB(90,110,125));
        }
    }

    /* HUD conserve a l'ecran : il ne defile pas avec la carte. */
    rect(0, 0, SW, 18, RGB(5,8,18));
    sprintf(buf, "TACHES %d/%d", tasksDone, tasksTotal);
    drawText(8, 5, buf, RGB(255,255,255), 1);
    rect(8, 22, 105, 5, RGB(60,60,70));
    rect(8, 22, 105.0f * tasksDone / tasksTotal, 5, RGB(50,230,100));
    if(sabotageType!=SABOTAGE_NONE) {
        const char *label = sabotageType==SABOTAGE_REACTOR ? "REACTEUR" :
            sabotageType==SABOTAGE_O2 ? "O2" :
            sabotageType==SABOTAGE_LIGHTS ? "LUMIERES" : "COMMUNICATIONS";
        drawCentered(34, "SABOTAGE EN COURS - REPARATION !", RGB(255,70,70), 1);
        char timerLabel[32];
        sprintf(timerLabel,"TEMPS %02d",sabotageTimer);
        drawCentered(48, label, RGB(255,210,90), 1);
        drawCentered(62, timerLabel, RGB(255,110,90), 1);
        rect(8, 74, 105, 5, RGB(60,30,30));
        rect(8, 74, 105.0f*sabotageRepairProgress/3.0f, 5, RGB(255,80,65));
    }
    if(playerInVent) {
        char ventLabel[40];
        sprintf(ventLabel,"SORTIE %d/5",ventRoom+1);
        drawCentered(84, "DANS UNE VENTILATION", RGB(100,230,255), 2);
        drawCentered(108, ventLabel, RGB(255,230,120), 1);
        drawCentered(126, "GAUCHE/DROITE : CHOISIR", RGB(230,240,255), 1);
        drawCentered(144, "X : SORTIR", RGB(255,255,255), 1);
    }
    drawText(8, 254, "X TACHE  TRIANGLE VENT/SABOTAGE  START REUNION",
             RGB(255,255,255), 1);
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

static const char *taskNames[TASK_COUNT] = {
    "REPARER LES FILS",
    "CARTE MAGNETIQUE - ADMIN",
    "ANALYSE DES ASTEROIDES",
    "CARBURANT - UPPER ENGINE",
    "CARBURANT - LOWER ENGINE",
    "DEMARRER LE REACTEUR",
    "DONNEES - WEAPONS / ADMIN",
    "VIDER LES DECHETS - CAFETERIA / STORAGE",
    "CALIBRER LE DISTRIBUTEUR",
    "ALIGNER LE MOTEUR",
    "NETTOYER LE FILTRE O2",
    "ACTIVER LES BOUCLIERS",
    "STABILISER LA DIRECTION",
    "DEVERROUILLER LES MANIFOLD",
    "INSPECTER LES ECHANTILLONS",
    "ENVOYER LE SCAN MEDICAL",
    "TRACER LA ROUTE",
    "REDIRIGER L'ENERGIE"
};

static void drawTask(void)
{
    char buf[64];
    int i;
    rect(0,0,SW,SH,RGB(8,17,31));
    drawCentered(12,taskNames[taskIndex],RGB(255,255,255),2);

    if(taskIndex==TASK_WIRES) {
        static const unsigned int wc[4]={RGB(235,65,65),RGB(70,220,110),RGB(75,145,255),RGB(250,210,65)};
        int panel=taskProgress/4, local=taskProgress%4;
        sprintf(buf,"PANNEAU %d/3 - FIL %d/4",panel+1,local+1);
        drawCentered(39,buf,RGB(255,220,90),1);
        for(i=0;i<4;i++) {
            rect(38,66+i*34,54,18,wc[i]);
            rect(388,66+i*34,54,18,wc[(i+panel)%4]);
            if(i==taskInputIndex) {
                rect(378,63+i*34,4,24,RGB(255,255,255));
                rect(98,63+i*34,4,24,RGB(255,255,255));
            }
            if(i<local) rect(105,73+i*34,270,4,wc[i]);
        }
        drawCentered(218,"3 PANNEAUX - 4 CONNEXIONS CHACUN",RGB(220,235,255),1);
        drawCentered(239,"GAUCHE/DROITE : FIL   X : RELIER",RGB(255,255,255),1);
    } else if(taskIndex==TASK_CARD) {
        rect(88,52,304,150,RGB(35,52,72));
        rect(112,74,256,105,RGB(190,205,214));
        rect(127,88,54,76,RGB(40,105,155));
        rect(195,102,145,7,RGB(70,80,95));
        rect(195,124,120,6,RGB(70,80,95));
        rect(195,146,100,6,RGB(70,80,95));
        rect(110,190,260,8,RGB(55,65,80));
        rect(110+taskInputIndex*22,188,22,12,RGB(60,230,130));
        drawCentered(218,"FAIS GLISSER LA CARTE A VITESSE REGULIERE",RGB(230,240,250),1);
        drawCentered(238,"GAUCHE/DROITE : GLISSER   X : VALIDER",RGB(255,255,255),1);
    } else if(taskIndex==TASK_ASTEROIDS) {
        int target=(taskProgress*3+2)%7;
        rect(28,48,424,154,RGB(3,7,18));
        for(i=0;i<7;i++) {
            int x=62+((i*61)%345), y=65+((i*29)%112);
            drawOval((float)x,(float)y,9+(i%3)*3,9+(i%3)*3,
                     i==target?RGB(245,190,80):RGB(145+i*9,150+i*7,165+i*5));
            if(i==taskInputIndex) {
                rect((float)(x-13),(float)(y-2),26,2,RGB(70,230,255));
                rect((float)(x-1),(float)(y-13),2,26,RGB(70,230,255));
            }
        }
        sprintf(buf,"ASTEROIDES ANALYSES : %d/20",taskProgress);
        drawCentered(213,buf,RGB(255,220,100),1);
        drawCentered(235,"CROIX : SELECTIONNER   X : SCANNER",RGB(220,240,255),1);
    } else if(taskIndex==TASK_FUEL_UPPER || taskIndex==TASK_FUEL_LOWER) {
        rect(105,50,270,155,RGB(35,50,62));
        if(taskProgress==0) {
            drawCentered(83,"STORAGE",RGB(255,220,100),2);
            drawCentered(122,"PRENDS LE BIDON DE CARBURANT",RGB(235,245,255),1);
            drawCentered(151,"X : PRENDRE LE BIDON",RGB(80,230,150),1);
        } else {
            rect(205,68,70,105,RGB(12,20,28));
            rect(211,166-taskTimer*2,58,taskTimer*2,RGB(245,165,55));
            sprintf(buf,"REMPLISSAGE %d%%",taskTimer*100/45);
            drawCentered(88,buf,RGB(255,220,100),1);
            drawCentered(205,"MAINTIENS X POUR REMPLIR LE MOTEUR",RGB(230,240,250),1);
        }
    } else if(taskIndex==TASK_REACTOR) {
        static const char *dirs[4]={"HAUT","DROITE","BAS","GAUCHE"};
        static const int seq[15]={0,1, 2,0, 3,1,2, 0,3,1,2, 1,0,3,2};
        int start=taskTimer*(taskTimer+1)/2;
        rect(92,50,296,156,RGB(35,48,68));
        sprintf(buf,"SEQUENCE %d/5",taskTimer+1);
        drawCentered(67,buf,RGB(255,220,100),1);
        for(i=0;i<taskTimer+1;i++) {
            drawText(125+(i%3)*78,100+(i/3)*28,dirs[seq[start+i]],RGB(100,220,255),1);
        }
        sprintf(buf,"REPETITION : %d/%d",taskInputIndex,taskTimer+1);
        drawCentered(188,buf,RGB(255,255,255),1);
        drawCentered(225,"REPRODUIS LA SEQUENCE AVEC LA CROIX",RGB(220,235,255),1);
    } else if(taskIndex==TASK_DOWNLOAD) {
        rect(90,54,300,145,RGB(30,45,65));
        if(taskProgress==0) {
            drawCentered(90,"WEAPONS - TELECHARGEMENT",RGB(100,220,255),1);
            drawCentered(140,"X : TELECHARGER LES DONNEES",RGB(255,255,255),1);
        } else {
            drawCentered(90,"ADMIN - ENVOI DES DONNEES",RGB(100,220,255),1);
            drawCentered(140,"X : ENVOYER LES DONNEES",RGB(255,255,255),1);
        }
        rect(120,166,240,10,RGB(8,15,25));
        rect(120,166,taskProgress?240:120,10,RGB(65,210,130));
        drawCentered(220,taskProgress?"ETAPE 2/2":"ETAPE 1/2",RGB(230,240,250),1);
    } else if(taskIndex==TASK_EMPTY_TRASH) {
        rect(105,50,270,155,RGB(40,55,70));
        drawCentered(82,taskProgress==0?"CAFETERIA - VIDE LA GOULOTTE":"STORAGE - TERMINE LE VIDAGE",RGB(255,220,100),1);
        rect(175,105,130,62,RGB(15,25,35));
        rect(185,115,110,42-taskTimer*42/45,RGB(75,155,100));
        sprintf(buf,"ETAPE %d/2 - %d%%",taskProgress+1,taskTimer*100/45);
        drawCentered(184,buf,RGB(230,240,250),1);
        drawCentered(222,"MAINTIENS X POUR VIDER",RGB(255,255,255),1);
    } else if(taskIndex==TASK_CALIBRATE) {
        int target=(taskProgress*3+1)%4;
        drawCentered(43,"AJUSTE LES 4 CONTACTS",RGB(150,225,255),1);
        drawOval(190,72,100,100,RGB(35,55,78));
        drawOval(202,84,76,76,RGB(8,18,32));
        for(i=0;i<4;i++) {
            int x=218+(i%2)*44,y=96+(i/2)*44;
            drawOval(x,y,18,18,i==target?RGB(80,230,150):RGB(100,125,150));
            if(i==taskInputIndex)rect(x-3,y+8,24,3,RGB(255,255,255));
        }
        sprintf(buf,"CONTACTS CALIBRES : %d/3",taskProgress);
        drawCentered(194,buf,RGB(255,220,100),1);
        drawCentered(225,"GAUCHE/DROITE : CHOISIR   X : CALIBRER",RGB(255,255,255),1);
    } else if(taskIndex==TASK_ALIGN_ENGINE) {
        int offset=(taskTimer/3)%9-4;
        rect(70,62,340,125,RGB(28,43,58));
        rect(105,112,270,18,RGB(8,16,26));
        rect(230+offset*22,103,20,36,RGB(255,190,75));
        rect(235,96,10,50,RGB(80,220,150));
        drawCentered(77,taskProgress==0?"UPPER ENGINE":"LOWER ENGINE",RGB(130,220,255),1);
        sprintf(buf,"ALIGNEMENT : %d/2",taskProgress);
        drawCentered(193,buf,RGB(255,220,100),1);
        drawCentered(222,"X QUAND LE REPERE EST AU CENTRE",RGB(255,255,255),1);
    } else if(taskIndex==TASK_CLEAN_O2) {
        rect(45,55,390,145,RGB(22,37,48));
        rect(65,75,350,105,RGB(8,17,26));
        for(i=0;i<8;i++) {
            int x=88+(i%4)*94,y=94+(i/4)*55;
            int removed=(taskProgress>i);
            if(!removed)drawOval(x,y,18,18,(i==taskInputIndex)?RGB(255,220,90):RGB(130,160,175));
            if(i==taskInputIndex&&!removed){rect(x-5,y+8,28,2,RGB(80,230,255));}
        }
        sprintf(buf,"DEBRIS RETIRES : %d/8",taskProgress);
        drawCentered(211,buf,RGB(255,220,100),1);
        drawCentered(235,"CROIX : SELECTIONNER UN DEBRIS",RGB(255,255,255),1);
    } else if(taskIndex==TASK_PRIME_SHIELDS) {
        rect(85,55,310,145,RGB(25,42,60));
        drawCentered(67,"PANNEAU DE BOUCLIERS",RGB(140,225,255),1);
        for(i=0;i<7;i++) {
            int x=118+(i%4)*68,y=102+(i/4)*55;
            drawOval(x,y,28,28,i<taskProgress?RGB(60,220,140):RGB(60,75,95));
            drawOval(x+7,y+7,14,14,i<taskProgress?RGB(190,255,220):RGB(25,35,48));
            if(i==taskInputIndex)rect(x-3,y+32,34,3,RGB(255,255,255));
        }
        sprintf(buf,"BOUCLIERS ACTIFS : %d/7",taskProgress);
        drawCentered(205,buf,RGB(255,220,100),1);
        drawCentered(230,"GAUCHE/DROITE : CHOISIR   X : ACTIVER",RGB(255,255,255),1);
    } else if(taskIndex==TASK_STABILIZE_STEERING) {
        rect(70,62,340,130,RGB(25,42,58));
        rect(105,118,270,8,RGB(8,16,26));
        rect(235,93,10,58,RGB(65,210,150));
        rect(110+taskInputIndex*25,105,18,34,RGB(255,190,70));
        drawCentered(80,"CENTRE LE CURSEUR",RGB(140,225,255),1);
        sprintf(buf,"POSITION : %d/8",taskInputIndex);
        drawCentered(181,buf,RGB(255,220,100),1);
        drawCentered(222,"GAUCHE/DROITE : AJUSTER   X : VERROUILLER",RGB(255,255,255),1);
    } else if(taskIndex==TASK_UNLOCK_MANIFOLDS) {
        rect(75,55,330,145,RGB(24,40,58));
        drawCentered(68,"SEQUENCE DES MANIFOLDS",RGB(140,225,255),1);
        for(i=0;i<10;i++) {
            int x=103+(i%5)*57,y=98+(i/5)*48;
            rect(x,y,43,30,i<taskProgress?RGB(50,175,110):(i==taskInputIndex?RGB(235,180,65):RGB(65,85,110)));
            sprintf(buf,"%d",i+1);drawText(x+17,y+10,buf,RGB(255,255,255),1);
        }
        sprintf(buf,"VERROUILLES : %d/10",taskProgress);
        drawCentered(205,buf,RGB(255,220,100),1);
        drawCentered(230,"GAUCHE/DROITE : NUMERO   X : VALIDER",RGB(255,255,255),1);
    } else if(taskIndex==TASK_INSPECT_SAMPLE) {
        rect(145,62,190,128,RGB(35,50,68));
        rect(207,85,66,95,RGB(180,205,220));
        rect(213,105,54,64,RGB(35,120,165));
        drawOval(225,145-(taskTimer%35),10,10,RGB(190,245,255));
        drawOval(244,125+(taskTimer%27),7,7,RGB(210,250,255));
        rect(202,78,76,8,RGB(95,115,135));
        drawCentered(48,"ANALYSE EN COURS",RGB(140,225,255),1);
        sprintf(buf,"TEMPS : %d%%",taskTimer>90?100:taskTimer*100/90);
        drawCentered(197,buf,RGB(255,220,100),1);
        drawCentered(229,taskTimer>=90?"X : INSPECTER":"ATTENDS LA FIN DE L'ANALYSE",RGB(255,255,255),1);
    } else if(taskIndex==TASK_SUBMIT_SCAN) {
        rect(95,65,290,120,RGB(25,42,58));
        drawCentered(80,"TERMINAL MEDICAL",RGB(140,225,255),1);
        for(i=0;i<5;i++) {
            int y=105+i*15;
            rect(125,y,230,6,RGB(8,16,26));
            rect(125,y,((taskTimer+i*13)%31)*7,6,i==taskInputIndex?RGB(70,225,150):RGB(70,140,190));
        }
        sprintf(buf,"PAQUET %d/5",taskProgress+1);
        drawCentered(195,buf,RGB(255,220,100),1);
        drawCentered(228,"X : ENVOYER LE PAQUET",RGB(255,255,255),1);
    } else if(taskIndex==TASK_CHART_COURSE) {
        rect(55,58,370,145,RGB(5,15,28));
        drawCentered(72,"NAVIGATION - TRACER LA ROUTE",RGB(140,225,255),1);
        rect(90,95,300,88,RGB(12,28,45));
        for(i=0;i<4;i++) {
            int x=125+i*72,y=133+(i%2)*22;
            drawOval(x,y,13,13,i<taskProgress?RGB(65,220,145):RGB(90,125,160));
            if(i==taskProgress&&taskProgress<4)rect(x-5,y+16,23,3,RGB(255,220,80));
        }
        sprintf(buf,"POINTS DE PASSAGE : %d/4",taskProgress);
        drawCentered(211,buf,RGB(255,220,100),1);
        drawCentered(234,"X : CONFIRMER LE POINT SUIVANT",RGB(255,255,255),1);
    } else if(taskIndex==TASK_DIVERT_POWER) {
        rect(55,55,370,150,RGB(22,38,55));
        drawCentered(70,taskProgress==0?"ELECTRICAL - SOURCE":"DESTINATION - SHIELDS",RGB(140,225,255),1);
        for(i=0;i<4;i++) {
            int x=93+i*80;
            rect(x,112,42,36,i==taskInputIndex?RGB(235,185,65):RGB(55,80,105));
            drawOval(x+13,123,16,16,i==taskProgress?RGB(70,220,145):RGB(25,38,52));
            if(i<3)rect(x+42,127,38,5,RGB(80,140,175));
        }
        sprintf(buf,"ETAPE %d/2",taskProgress+1);
        drawCentered(190,buf,RGB(255,220,100),1);
        drawCentered(225,"GAUCHE/DROITE : CIRCUIT   X : VALIDER",RGB(255,255,255),1);
    }
    drawCentered(258,"O : QUITTER LA TACHE",RGB(255,255,255),1);
}

/* -------------------------------------------------- */
/* REUNION/* -------------------------------------------------- */
/* REUNION                                             */
/* -------------------------------------------------- */

static void drawCameras(void)
{
    static const char *cameraNames[AI_ROOM_COUNT] = {
        "CAFETERIA","WEAPONS","O2","NAVIGATION","SHIELDS","COMMUNICATIONS",
        "STORAGE","ADMIN","ELECTRICAL","LOWER ENGINE","UPPER ENGINE",
        "MEDBAY","REACTOR","SECURITY"
    };
    float cx,cy;
    float oldX=mapCameraX, oldY=mapCameraY;
    int i;
    roomPosition(selectedCamera,&cx,&cy);
    mapCameraX=cx-(float)SW/(2.0f*SKELD_CAMERA_ZOOM);
    mapCameraY=cy-(float)SH/(2.0f*SKELD_CAMERA_ZOOM);
    if(mapCameraX<0)mapCameraX=0;
    if(mapCameraY<0)mapCameraY=0;
    if(mapCameraX>SKELD_WORLD_W-(float)SW/SKELD_CAMERA_ZOOM)
        mapCameraX=SKELD_WORLD_W-(float)SW/SKELD_CAMERA_ZOOM;
    if(mapCameraY>SKELD_WORLD_H-(float)SH/SKELD_CAMERA_ZOOM)
        mapCameraY=SKELD_WORLD_H-(float)SH/SKELD_CAMERA_ZOOM;
    drawMapTexture();
    mapCameraX=oldX; mapCameraY=oldY;
    rect(0,0,SW,20,RGB(5,10,20));
    drawCentered(5,"SURVEILLANCE - CAMERAS",RGB(100,235,255),1);
    drawCentered(226,cameraNames[selectedCamera],RGB(255,235,130),2);
    for(i=0;i<botCount;i++) {
        float bx,by;
        if(!aiGame.bots[i].alive)continue;
        botPosition(i,&bx,&by);
        if(aiGame.bots[i].room==selectedCamera)
            drawOval(worldToScreenX(bx),worldToScreenY(by),9,9,skins[(i+2)%10]);
    }
    if(aiGame.human_alive && playerRoom==selectedCamera)
        drawOval(worldToScreenX(playerX),worldToScreenY(playerY),11,11,skins[skin]);
    drawCentered(250,"GAUCHE/DROITE : CHANGER   O : QUITTER",RGB(255,255,255),1);
}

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
    }else drawCentered(236,"TRIANGLE : CHAT RAPIDE  CARRE : CLAVIER",RGB(220,220,230),1);
}

static const char *quickChatMessages[] = {
    "JE SUIS A CAFETERIA",
    "J AI VU UN JOUEUR",
    "JE N AI RIEN VU",
    "QUI ETAIT AUX ARMES ?",
    "JE PENSE QUE C EST SUS",
    "JE PEUX CONFIRMER",
    "JE NE SAIS PAS",
    "PASSER"
};

static void drawQuickChat(void)
{
    int i;
    rect(0, 0, SW, SH, RGB(14,22,34));
    drawCentered(12, "CHAT RAPIDE", RGB(245,250,255), 2);
    drawText(22, 38, "CHOISIS UNE REPONSE A ENVOYER", RGB(135,220,220), 1);
    for (i = 0; i < 8; ++i) {
        int y = 60 + i * 23;
        unsigned int bg = i == quickChatCursor ? RGB(65,190,175) : RGB(36,55,70);
        unsigned int fg = i == quickChatCursor ? RGB(8,24,30) : RGB(230,240,245);
        rect(18, (float)y, 444, 19, bg);
        drawText(28, y + 6, quickChatMessages[i], fg, 1);
    }
    drawText(22, 252, "FLECHES : CHOISIR   X : ENVOYER   O : RETOUR", RGB(220,230,240), 1);
}

static void drawKeyboard(void)
{
    static const char *rows[] = { "AZERTYUIOP", "QSDFGHJKLM", "WXCVBN" };
    int row, col, index = 0;
    char label[2];
    rect(0,0,SW,SH,RGB(20,29,39));
    rect(10,8,460,80,RGB(42,59,68));
    drawText(20,15,"CHAT - MESSAGE",RGB(150,235,220),1);
    drawText(20,38,playerMessage,RGB(255,255,255),2);
    drawText(20,67,"TRIANGLE MICRO  O RETOUR",RGB(180,205,210),1);

    for(row=0;row<3;row++){
        int count=(int)strlen(rows[row]);
        int startX=row==0?22:(row==1?42:112);
        int y=103+row*36;
        for(col=0;col<count;col++,index++){
            int x=startX+col*42;
            int selected=(keyboardCursor==index);
            rect((float)x,(float)y,37,29,selected?RGB(80,210,190):RGB(62,83,91));
            label[0]=rows[row][col];label[1]='\0';
            drawText(x+14,y+10,label,selected?RGB(12,28,34):RGB(245,250,250),2);
        }
    }
    {
        int selected=keyboardCursor==26;
        rect(22,214,178,34,selected?RGB(80,210,190):RGB(62,83,91));
        drawText(72,226,"ESPACE",selected?RGB(12,28,34):RGB(255,255,255),1);
        selected=keyboardCursor==27;
        rect(207,214,116,34,selected?RGB(80,210,190):RGB(62,83,91));
        drawText(225,226,"EFFACER",selected?RGB(12,28,34):RGB(255,255,255),1);
        selected=keyboardCursor==28;
        rect(330,214,128,34,selected?RGB(80,210,190):RGB(62,83,91));
        drawText(360,226,"ENVOYER",selected?RGB(12,28,34):RGB(255,255,255),1);
    }
    if(voiceStatus){
        char status[40];
        snprintf(status,sizeof(status),"MIC %d%% - CAPTURE OK",voiceLevel);
        drawText(270,15,status,RGB(120,240,190),1);
    }
    drawText(20,258,"FLECHES NAVIGUER  X VALIDER",RGB(210,220,225),1);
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

/*
 * Zones praticables de The Skeld dans le repere 480x272 utilise par
 * les positions des salles et des bots. Les couloirs sont des rectangles
 * separes : le joueur ne peut plus traverser librement les murs exterieurs.
 */
typedef struct {
    float left, top, right, bottom;
} WalkRect;

static const WalkRect skeldWalkAreas[] = {
    /* Salles, coordonnees relevees sur le PNG 480x272 du depot. */
    { 65,  34, 138, 101}, /* Upper Engine */
    {  4,  95,  88, 176}, /* Reactor */
    {119, 111, 183, 177}, /* Security */
    {158,  70, 233, 153}, /* MedBay */
    {208,   4, 333, 123}, /* Cafeteria */
    {344,  18, 421,  97}, /* Weapons */
    {313,  91, 371, 146}, /* O2 */
    {414,  93, 480, 173}, /* Navigation */
    {294, 128, 378, 211}, /* Admin */
    {353, 162, 428, 235}, /* Shields */
    {214, 164, 307, 253}, /* Storage */
    {292, 213, 369, 270}, /* Communications */
    {151, 164, 237, 244}, /* Electrical */
    { 63, 163, 143, 239}, /* Lower Engine */

    /* Couloirs qui relient les pieces, sans ouvrir les murs du vaisseau. */
    {126,  48, 218,  82}, /* Upper Engine - Cafeteria */
    { 68,  91,  91, 126}, /* Upper Engine - Reactor */
    { 72, 126, 132, 153}, /* Reactor - Security */
    {151, 130, 176, 157}, /* Security - MedBay */
    {207,  96, 238, 137}, /* MedBay - Cafeteria */
    {326,  47, 355, 100}, /* Cafeteria - Weapons */
    {337,  84, 363, 116}, /* Weapons - O2 */
    {354, 101, 431, 139}, /* O2 - Navigation */
    {329, 125, 356, 158}, /* O2 - Admin */
    {286, 165, 322, 198}, /* Admin - Storage */
    {357, 176, 391, 208}, /* Admin - Shields */
    {395, 145, 434, 184}, /* Shields - Navigation */
    {207, 185, 238, 226}, /* Electrical - Storage */
    {286, 208, 326, 237}, /* Storage - Communications */
    {127, 185, 165, 224}, /* Lower Engine - Electrical */
    { 55, 157,  91, 194}, /* Reactor - Lower Engine */
    {112,  83, 145, 128}  /* Upper Engine - Security */
};

/* Objets solides visibles sur le PNG : tables, consoles, lits et caisses. */
static const WalkRect skeldSolidAreas[] = {
    {235, 36, 255,  58}, {285, 36, 305,  58},
    {235, 80, 255, 102}, {285, 80, 305, 102},
    {260, 56, 280,  78}, /* tables Cafeteria */
    {318,145, 354, 179}, /* table Admin */
    {238,184, 260, 207}, {268,201, 288, 224}, /* caisses Storage */
    {175,188, 202, 213}, /* consoles Electrical */
    {320,228, 348, 250}, /* console Communications */
    {370,176, 399, 207}, /* console Shields */
    { 20,112,  58, 150}, /* reacteur */
    {135,118, 166, 145}, /* bureau Security */
    {175, 84, 214, 119}, /* lits MedBay */
    { 85, 48, 120,  82}, /* moteur Upper Engine */
    { 85,178, 120, 215}, /* moteur Lower Engine */
    {365, 30, 405,  70}, /* console Weapons */
    {430,110, 463, 143}, /* console Navigation */
    {321,100, 356, 126}  /* console O2 */
};

static int skeldPointInsideWalkAreas(float x, float y)
{
    unsigned int i;
    const unsigned int count =
        (unsigned int)(sizeof(skeldWalkAreas) / sizeof(skeldWalkAreas[0]));

    if (x < 8.0f || x > SKELD_WORLD_W - 8.0f ||
        y < 8.0f || y > SKELD_WORLD_H - 8.0f)
        return 0;

    for (i = 0; i < count; ++i) {
        const WalkRect *r = &skeldWalkAreas[i];
        if (x >= r->left && x <= r->right &&
            y >= r->top && y <= r->bottom)
            return 1;
    }
    return 0;
}

static int skeldPointIsWalkable(float x, float y)
{
    unsigned int i;
    unsigned int count =
        (unsigned int)(sizeof(skeldSolidAreas) / sizeof(skeldSolidAreas[0]));
    /* Le centre du personnage est teste contre les objets, avec marge. */
    float cx = x + 18.0f;
    float cy = y + 20.0f;

    if (!skeldPointInsideWalkAreas(cx, cy) ||
        !skeldPointInsideWalkAreas(cx - 8.0f, cy - 8.0f) ||
        !skeldPointInsideWalkAreas(cx + 8.0f, cy - 8.0f) ||
        !skeldPointInsideWalkAreas(cx - 8.0f, cy + 8.0f) ||
        !skeldPointInsideWalkAreas(cx + 8.0f, cy + 8.0f))
        return 0;

    for (i = 0; i < count; ++i) {
        const WalkRect *r = &skeldSolidAreas[i];
        if (cx >= r->left - 8.0f && cx <= r->right + 8.0f &&
            cy >= r->top - 8.0f && cy <= r->bottom + 8.0f)
            return 0;
    }
    return 1;
}

/* Deplacement par axe : le personnage glisse le long des parois. */
static void movePlayerWithHitboxes(float dx, float dy)
{
    float nextX = playerX + dx;
    float nextY = playerY + dy;

    if (skeldPointIsWalkable(nextX, playerY))
        playerX = nextX;
    if (skeldPointIsWalkable(playerX, nextY))
        playerY = nextY;
}

static int nearNpc(int index)
{
    float x,y,dx,dy;
    if(index<0||index>=botCount)return 0;
    botPosition(index,&x,&y);dx=playerX-x;dy=playerY-y;
    return dx*dx+dy*dy<1600.0f;
}

typedef struct { float x,y; int id; } TaskPoint;
static const TaskPoint taskPoints[TASK_COUNT] = {
    {190,205,TASK_WIRES}, {335,170,TASK_CARD}, {380,55,TASK_ASTEROIDS},
    {100,60,TASK_FUEL_UPPER}, {100,205,TASK_FUEL_LOWER},
    {45,135,TASK_REACTOR}, {335,155,TASK_DOWNLOAD}, {290,225,TASK_EMPTY_TRASH},
    {210,225,TASK_CALIBRATE}, {100,60,TASK_ALIGN_ENGINE}, {45,135,TASK_CLEAN_O2},
    {380,205,TASK_PRIME_SHIELDS}, {390,55,TASK_STABILIZE_STEERING},
    {210,225,TASK_UNLOCK_MANIFOLDS}, {280,75,TASK_INSPECT_SAMPLE},
    {280,75,TASK_SUBMIT_SCAN}, {390,55,TASK_CHART_COURSE}, {210,225,TASK_DIVERT_POWER}
};

static int nearTask(void)
{
    int i,found=-1;
    float best=1.0e30f;
    for(i=0;i<TASK_COUNT;i++) {
        float tx=taskPoints[i].x,ty=taskPoints[i].y,dx,dy;
        if(completedTaskMask&(1u<<i)) continue;
        if(i==TASK_WIRES) {
            static const float wx[3]={270,210,350},wy[3]={110,225,185};
            int panel=taskProgress/4; if(panel>2)panel=2;
            tx=wx[panel];ty=wy[panel];
        } else if(i==TASK_FUEL_UPPER || i==TASK_FUEL_LOWER) {
            if(taskProgress==0){tx=280;ty=230;}
            else if(i==TASK_FUEL_UPPER){tx=110;ty=85;}
            else {tx=110;ty=220;}
        } else if(i==TASK_DOWNLOAD) {
            if(taskProgress==0){tx=390;ty=80;}
            else {tx=350;ty=185;}
        } else if(i==TASK_EMPTY_TRASH) {
            if(taskProgress==0){tx=270;ty=110;}
            else {tx=280;ty=230;}
        } else if(i==TASK_ALIGN_ENGINE) {
            tx=taskProgress==0?100:100; ty=taskProgress==0?60:205;
        } else if(i==TASK_DIVERT_POWER) {
            tx=taskProgress==0?210:380; ty=taskProgress==0?225:205;
        }
        dx=playerX-tx;dy=playerY-ty;
        if(dx*dx+dy*dy<best && dx*dx+dy*dy<1700.0f) {
            best=dx*dx+dy*dy;found=i;
        }
    }
    return found;
}

static int nearSecurityConsole(void)
{
    float dx=playerX-145.0f,dy=playerY-132.0f;
    return dx*dx+dy*dy<1300.0f;
}

static int nearVent(void)
{
    static const float vx[5]={82,145,192,300,390};
    static const float vy[5]={78,205,205,185,185};
    int i;
    for(i=0;i<5;i++) {
        float dx=playerX-vx[i],dy=playerY-vy[i];
        if(dx*dx+dy*dy<900.0f) return i;
    }
    return -1;
}

static int nearSabotageConsole(void)
{
    static const float sx[4]={45,345,190,335};
    static const float sy[4]={135,120,205,185};
    int i;
    for(i=0;i<4;i++) {
        float dx=playerX-sx[i],dy=playerY-sy[i];
        if(dx*dx+dy*dy<1100.0f) return i+1;
    }
    return 0;
}

static void finishCurrentTask(void)
{
    if(!(completedTaskMask & (1u<<taskIndex))) {
        completedTaskMask |= (1u<<taskIndex);
        tasksDone++;
        if(cosmeticCredits<999)cosmeticCredits++;
        saveCosmeticProgress();
    }
    taskProgress=0;
    taskInputIndex=0;
    taskTimer=0;
    scene=SCENE_GAME;
}

static void updateTaskInput(unsigned int buttons, unsigned int pressed)
{
    if(taskIndex==TASK_WIRES) {
        if(pressed&PSP_CTRL_LEFT)taskInputIndex=(taskInputIndex+3)%4;
        if(pressed&PSP_CTRL_RIGHT)taskInputIndex=(taskInputIndex+1)%4;
        if(pressed&PSP_CTRL_CROSS) {
            {
                int panel=taskProgress/4;
                int wanted=(taskProgress%4-panel+4)%4;
                if(taskInputIndex==wanted)taskProgress++;
            }
            if(taskProgress>=12)finishCurrentTask();
        }
    } else if(taskIndex==TASK_CARD) {
        if(pressed&PSP_CTRL_LEFT){if(taskInputIndex>0)taskInputIndex--;}
        if(pressed&PSP_CTRL_RIGHT){if(taskInputIndex<10)taskInputIndex++;}
        if(pressed&PSP_CTRL_CROSS) {
            if(taskInputIndex>=4&&taskInputIndex<=6)finishCurrentTask();
            else taskInputIndex=0;
        }
    } else if(taskIndex==TASK_ASTEROIDS) {
        int target=(taskProgress*3+2)%7;
        if(pressed&PSP_CTRL_LEFT)taskInputIndex=(taskInputIndex+6)%7;
        if(pressed&PSP_CTRL_RIGHT)taskInputIndex=(taskInputIndex+1)%7;
        if(pressed&PSP_CTRL_UP)taskInputIndex=(taskInputIndex+6)%7;
        if(pressed&PSP_CTRL_DOWN)taskInputIndex=(taskInputIndex+1)%7;
        if((pressed&PSP_CTRL_CROSS)&&taskInputIndex==target) {
            taskProgress++;
            if(taskProgress>=20)finishCurrentTask();
        }
    } else if(taskIndex==TASK_FUEL_UPPER || taskIndex==TASK_FUEL_LOWER) {
        if(taskProgress==0) {
            if(pressed&PSP_CTRL_CROSS)taskProgress=1; /* Prendre le bidon a Storage. */
        } else if(buttons&PSP_CTRL_CROSS) {
            if(++taskTimer>=45)finishCurrentTask();
        } else taskTimer=0;
    } else if(taskIndex==TASK_REACTOR) {
        static const unsigned int keys[4]={PSP_CTRL_UP,PSP_CTRL_RIGHT,PSP_CTRL_DOWN,PSP_CTRL_LEFT};
        static const int seq[15]={0,1,2,0,3,1,2,0,3,1,2,1,0,3,2};
        int start=taskTimer*(taskTimer+1)/2;
        if(pressed&(PSP_CTRL_UP|PSP_CTRL_RIGHT|PSP_CTRL_DOWN|PSP_CTRL_LEFT)) {
            int expected=seq[start+taskInputIndex];
            if(pressed&keys[expected]) {
                taskInputIndex++;
                if(taskInputIndex>=taskTimer+1) {
                    taskTimer++;
                    taskInputIndex=0;
                    if(taskTimer>=5)finishCurrentTask();
                }
            } else taskInputIndex=0;
        }
    } else if(taskIndex==TASK_DOWNLOAD) {
        if(pressed&PSP_CTRL_CROSS) {
            if(taskProgress==0)taskProgress=1; /* Download a Weapons. */
            else finishCurrentTask();          /* Upload a Admin. */
        }
    } else if(taskIndex==TASK_EMPTY_TRASH) {
        if(buttons&PSP_CTRL_CROSS) {
            if(++taskTimer>=45) { taskTimer=0; taskProgress++; if(taskProgress>=2)finishCurrentTask(); }
        } else taskTimer=0;
    } else if(taskIndex==TASK_CALIBRATE) {
        int target=(taskProgress*3+1)%4;
        if(pressed&PSP_CTRL_LEFT)taskInputIndex=(taskInputIndex+3)%4;
        if(pressed&PSP_CTRL_RIGHT)taskInputIndex=(taskInputIndex+1)%4;
        if((pressed&PSP_CTRL_CROSS)&&taskInputIndex==target){if(++taskProgress>=3)finishCurrentTask();}
    } else if(taskIndex==TASK_ALIGN_ENGINE) {
        if(pressed&PSP_CTRL_CROSS) { if(taskTimer%27>=12&&taskTimer%27<=14){taskProgress++;taskTimer=0;if(taskProgress>=2)finishCurrentTask();} }
        else taskTimer++;
    } else if(taskIndex==TASK_CLEAN_O2) {
        if(pressed&PSP_CTRL_LEFT)taskInputIndex=(taskInputIndex+7)%8;
        if(pressed&PSP_CTRL_RIGHT)taskInputIndex=(taskInputIndex+1)%8;
        if(pressed&PSP_CTRL_UP)taskInputIndex=(taskInputIndex+4)%8;
        if(pressed&PSP_CTRL_DOWN)taskInputIndex=(taskInputIndex+4)%8;
        if(pressed&PSP_CTRL_CROSS) { if(taskInputIndex==taskProgress){taskProgress++;if(taskProgress>=8)finishCurrentTask();} }
    } else if(taskIndex==TASK_PRIME_SHIELDS) {
        if(pressed&PSP_CTRL_LEFT)taskInputIndex=(taskInputIndex+6)%7;
        if(pressed&PSP_CTRL_RIGHT)taskInputIndex=(taskInputIndex+1)%7;
        if(pressed&PSP_CTRL_CROSS) { if(taskInputIndex==taskProgress){taskProgress++;taskInputIndex=taskProgress%7;if(taskProgress>=7)finishCurrentTask();} }
    } else if(taskIndex==TASK_STABILIZE_STEERING) {
        if(pressed&PSP_CTRL_LEFT&&taskInputIndex>0)taskInputIndex--;
        if(pressed&PSP_CTRL_RIGHT&&taskInputIndex<8)taskInputIndex++;
        if(pressed&PSP_CTRL_CROSS) { if(taskInputIndex==4)finishCurrentTask(); }
    } else if(taskIndex==TASK_UNLOCK_MANIFOLDS) {
        if(pressed&PSP_CTRL_LEFT)taskInputIndex=(taskInputIndex+9)%10;
        if(pressed&PSP_CTRL_RIGHT)taskInputIndex=(taskInputIndex+1)%10;
        if(pressed&PSP_CTRL_CROSS) { if(taskInputIndex==taskProgress){taskProgress++;if(taskProgress>=10)finishCurrentTask();} }
    } else if(taskIndex==TASK_INSPECT_SAMPLE) {
        if(taskTimer<90)taskTimer++;
        else if(pressed&PSP_CTRL_CROSS)finishCurrentTask();
    } else if(taskIndex==TASK_SUBMIT_SCAN) {
        if(taskTimer<1000)taskTimer++;
        if(pressed&PSP_CTRL_CROSS) { if((taskTimer%31)>=12&&(taskTimer%31)<=19){taskProgress++;if(taskProgress>=5)finishCurrentTask();} }
    } else if(taskIndex==TASK_CHART_COURSE) {
        if(pressed&PSP_CTRL_CROSS){taskProgress++;if(taskProgress>=4)finishCurrentTask();}
    } else if(taskIndex==TASK_DIVERT_POWER) {
        if(pressed&PSP_CTRL_LEFT)taskInputIndex=(taskInputIndex+3)%4;
        if(pressed&PSP_CTRL_RIGHT)taskInputIndex=(taskInputIndex+1)%4;
        if(pressed&PSP_CTRL_CROSS) { if((taskProgress==0&&taskInputIndex==1)||(taskProgress==1&&taskInputIndex==2)){taskProgress++;taskInputIndex=0;if(taskProgress>=2)finishCurrentTask();} }
    }
}

/* -------------------------------------------------- */
/* COMMANDES/* -------------------------------------------------- */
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
        if(pressed&PSP_CTRL_CROSS){multiplayerMode=0;initGame();}
        if(pressed&PSP_CTRL_TRIANGLE){multiplayerCursor=0;scene=SCENE_MULTIPLAYER;}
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

        if (pressed & PSP_CTRL_TRIANGLE) scene = SCENE_OTA;
        if (pressed & PSP_CTRL_SQUARE) scene = SCENE_COSMETICS;
        if (pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_CROSS))
            scene = SCENE_MENU;
    } else if (scene == SCENE_OTA) {
        int st=ota_update_status();
        if(pressed&PSP_CTRL_LEFT){if(otaProfile>1)--otaProfile;}
        if(pressed&PSP_CTRL_RIGHT){if(otaProfile<10)++otaProfile;}
        if(pressed&PSP_CTRL_CIRCLE){if(st!=OTA_STATUS_CONNECTING&&st!=OTA_STATUS_CHECKING&&st!=OTA_STATUS_DOWNLOADING&&st!=OTA_STATUS_VERIFYING)scene=SCENE_SETTINGS;}
        if(pressed&PSP_CTRL_CROSS){
            if(st==OTA_STATUS_AVAILABLE)ota_update_start_install();
            else if(st==OTA_STATUS_IDLE||st==OTA_STATUS_UP_TO_DATE||st==OTA_STATUS_ERROR)ota_update_start_check(otaProfile);
        }
        if((pressed&PSP_CTRL_START)&&st==OTA_STATUS_READY_REBOOT){
            if(ota_update_reboot_to_launcher()<0){} 
        }
    } else if (scene == SCENE_MULTIPLAYER) {
        if(pressed&PSP_CTRL_UP) multiplayerCursor=(multiplayerCursor+3)%4;
        if(pressed&PSP_CTRL_DOWN) multiplayerCursor=(multiplayerCursor+1)%4;
        if(pressed&PSP_CTRL_CIRCLE) scene=SCENE_CREATE;
        if(pressed&PSP_CTRL_CROSS){
            if(multiplayerCursor==0){if(adhoc_host()==0)scene=SCENE_LOBBY;}
            else if(multiplayerCursor==1){roomCursor=0;if(adhoc_scan()==0)scene=SCENE_SCAN;}
            else if(multiplayerCursor==2)scene=SCENE_COSMETICS;
            else scene=SCENE_CREATE;
        }
    } else if(scene==SCENE_SCAN) {
        if(pressed&PSP_CTRL_UP){if(roomCursor>0)--roomCursor;}
        if(pressed&PSP_CTRL_DOWN){if(roomCursor+1<adhoc_room_count())++roomCursor;}
        if(pressed&PSP_CTRL_TRIANGLE){adhoc_scan();roomCursor=0;}
        if(pressed&PSP_CTRL_CROSS && adhoc_room_count()>0){if(adhoc_join_room(roomCursor)==0)scene=SCENE_LOBBY;}
        if(pressed&PSP_CTRL_CIRCLE){adhoc_leave();scene=SCENE_MULTIPLAYER;}
    } else if(scene==SCENE_LOBBY) {
        if(pressed&PSP_CTRL_CIRCLE){adhoc_leave();multiplayerMode=0;scene=SCENE_MULTIPLAYER;}
        if(pressed&PSP_CTRL_CROSS && adhoc_is_host() && adhoc_is_connected()){
            int humans=adhoc_human_count();
            selectedBotCount=10-humans;
            if(selectedBotCount<3)selectedBotCount=3;
            if(selectedBotCount>14)selectedBotCount=14;
            adhoc_start_game();multiplayerMode=1;initGame();
        }
    } else if(scene==SCENE_COSMETICS) {
        if(pressed&PSP_CTRL_LEFT)cosmeticTrack=(cosmeticTrack+2)%3;
        if(pressed&PSP_CTRL_RIGHT)cosmeticTrack=(cosmeticTrack+1)%3;
        if(pressed&PSP_CTRL_UP)cosmeticNode=(cosmeticNode+3)%4;
        if(pressed&PSP_CTRL_DOWN)cosmeticNode=(cosmeticNode+1)%4;
        if(pressed&PSP_CTRL_CROSS){unsigned int bit=1u<<(cosmeticTrack*4+cosmeticNode);int item=cosmeticTrack*4+cosmeticNode;if(!(cosmeticUnlocks&bit)&&cosmeticCredits>=3){cosmeticCredits-=3;cosmeticUnlocks|=bit;}if(cosmeticUnlocks&bit)equippedCosmetic=item;saveCosmeticProgress();}
        if(pressed&PSP_CTRL_CIRCLE)scene=SCENE_SETTINGS;
    } else if (scene == SCENE_ROLE) {
        if (pressed & PSP_CTRL_CROSS)
            scene = SCENE_GAME;
    } else if (scene == SCENE_GAME) {
        float speed = speeds[speedIndex];
        int vent;
        playerMoving = !playerInVent && (buttons & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT |
                                   PSP_CTRL_UP | PSP_CTRL_DOWN)) != 0;

        if(playerInVent) {
            if(pressed&PSP_CTRL_LEFT) ventRoom=(ventRoom+4)%5;
            if(pressed&PSP_CTRL_RIGHT) ventRoom=(ventRoom+1)%5;
            if(pressed&PSP_CTRL_CROSS) {
                static const float vx[5]={82,145,192,300,390};
                static const float vy[5]={78,205,205,185,185};
                playerX=vx[ventRoom]; playerY=vy[ventRoom];
                playerInVent=0; ventRoom=-1; mapCameraInitialized=0;
            }
        } else {
            {
                float moveX = 0.0f, moveY = 0.0f;
                if (buttons & PSP_CTRL_LEFT)  moveX -= speed;
                if (buttons & PSP_CTRL_RIGHT) moveX += speed;
                if (buttons & PSP_CTRL_UP)    moveY -= speed;
                if (buttons & PSP_CTRL_DOWN)  moveY += speed;
                movePlayerWithHitboxes(moveX, moveY);
            }

            if(pressed&PSP_CTRL_TRIANGLE) {
                vent=nearVent();
                if(role==ROLE_IMPOSTOR && vent>=0) {
                    playerInVent=1; ventRoom=vent;
                } else if(role==ROLE_IMPOSTOR && sabotageType==SABOTAGE_NONE) {
                    int sabotage=nearSabotageConsole();
                    if(sabotage>0) {
                        sabotageType=sabotage;
                        sabotageTimer=90;
                        sabotageRepairProgress=0;
                    }
                } else if(role==ROLE_CREWMATE && nearSecurityConsole()) {
                    selectedCamera=0; scene=SCENE_CAMERAS;
                }
            }

            if (pressed & PSP_CTRL_CROSS) {
                int t = nearTask();
                if(role==ROLE_CREWMATE && sabotageType!=SABOTAGE_NONE &&
                   nearSabotageConsole()==sabotageType) {
                    sabotageRepairProgress++;
                    if(sabotageRepairProgress>=3) {
                        sabotageType=SABOTAGE_NONE;
                        sabotageTimer=0;
                        sabotageRepairProgress=0;
                    }
                } else if (role==ROLE_CREWMATE && t >= 0) {
                    taskIndex=t; taskProgress=0; taskInputIndex=0; taskTimer=0;
                    scene=SCENE_TASK;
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
        }
    } else if (scene == SCENE_TASK) {
        updateTaskInput(buttons,pressed);
        if(scene==SCENE_GAME && tasksDone>=tasksTotal) {
            win=(role==ROLE_CREWMATE);
            scene=SCENE_END;
        }
        if (pressed & PSP_CTRL_CIRCLE) scene = SCENE_GAME;
    } else if(scene==SCENE_CAMERAS) {
        if(pressed&PSP_CTRL_LEFT)selectedCamera=(selectedCamera+AI_ROOM_COUNT-1)%AI_ROOM_COUNT;
        if(pressed&PSP_CTRL_RIGHT)selectedCamera=(selectedCamera+1)%AI_ROOM_COUNT;
        if(pressed&PSP_CTRL_CIRCLE)scene=SCENE_GAME;
    } else if (scene == SCENE_MEETING) {
        if(aiGame.phase==AI_DISCUSSION && (pressed & PSP_CTRL_TRIANGLE)) { quickChatCursor=0; scene=SCENE_QUICKCHAT; }
        if(aiGame.phase==AI_DISCUSSION && (pressed & PSP_CTRL_SQUARE)) { keyboardCursor=0; scene=SCENE_KEYBOARD; }
        if(aiGame.phase==AI_VOTING){
            if(pressed&PSP_CTRL_UP){selectedVote=(selectedVote+botCount)%(botCount+1);}
            if(pressed&PSP_CTRL_DOWN){selectedVote=(selectedVote+1)%(botCount+1);}
            if(pressed&PSP_CTRL_CROSS)ai_player_vote(&aiGame,selectedVote);
        }
        if(pressed&PSP_CTRL_CIRCLE&&aiGame.phase==AI_PLAYING)scene=SCENE_GAME;
    } else if (scene == SCENE_QUICKCHAT) {
        if (pressed & PSP_CTRL_CIRCLE) scene = SCENE_MEETING;
        if (pressed & PSP_CTRL_UP) quickChatCursor = (quickChatCursor + 7) % 8;
        if (pressed & PSP_CTRL_DOWN) quickChatCursor = (quickChatCursor + 1) % 8;
        if (pressed & PSP_CTRL_CROSS) {
            if (quickChatCursor != 7)
                ai_player_message(&aiGame, quickChatMessages[quickChatCursor]);
            scene = SCENE_MEETING;
        }
    } else if (scene == SCENE_KEYBOARD) {
        if(pressed&PSP_CTRL_CIRCLE) { scene=SCENE_MEETING; }
        if(pressed&PSP_CTRL_LEFT) { if(keyboardCursor>0)--keyboardCursor; }
        if(pressed&PSP_CTRL_RIGHT) { if(keyboardCursor<28)++keyboardCursor; }
        if(pressed&PSP_CTRL_UP) { keyboardCursor-=10; if(keyboardCursor<0)keyboardCursor=0; }
        if(pressed&PSP_CTRL_DOWN) { keyboardCursor+=10; if(keyboardCursor>28)keyboardCursor=28; }
        if(pressed&PSP_CTRL_TRIANGLE) {
            int result=psp_voice_capture_level(&voiceLevel);
            voiceStatus=(result>=0);
        }
        if(pressed&PSP_CTRL_CROSS) {
            if(keyboardCursor<26 && playerMessageLength<sizeof(playerMessage)-1) {
                static const char letters[]="AZERTYUIOPQSDFGHJKLMWXCVBN";
                playerMessage[playerMessageLength++]=letters[keyboardCursor];
                playerMessage[playerMessageLength]='\0';
            } else if(keyboardCursor==26 && playerMessageLength<sizeof(playerMessage)-1) {
                playerMessage[playerMessageLength++]=' ';
                playerMessage[playerMessageLength]='\0';
            } else if(keyboardCursor==27 && playerMessageLength>0) {
                playerMessage[--playerMessageLength]='\0';
            } else if(keyboardCursor==28 && playerMessageLength>0) {
                ai_player_message(&aiGame,playerMessage);
                playerMessageLength=0;playerMessage[0]='\0';scene=SCENE_MEETING;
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
    unsigned int analogButtons;
    unsigned int analogPressed;

    sceCtrlSetSamplingCycle(0);
    /* Active la lecture des axes analogiques du joystick PSP. */
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    sceGuInit();
    psp_voice_init();
    loadCosmeticProgress();
    loadMainMenuTexture();
    loadTheSkeldTexture();
    loadSplashTexture();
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

    /* The stable launcher keeps the previous slot until this screen and the
       renderer have initialized successfully. A failed trial is rolled back
       by the launcher on the next start. */
    (void)ota_boot_mark_healthy();

    sceCtrlReadBufferPositive(&pad, 1);
    oldButtons = pad.Buttons;

    while (1) {
        ++animationFrame;
        if (scene == SCENE_SPLASH && ++splashFrames >= 180) scene = SCENE_MENU;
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

        if(scene==SCENE_SCAN || scene==SCENE_LOBBY || multiplayerMode){
            adhoc_update((int)playerX,(int)playerY,skin,equippedCosmetic);
            if(adhoc_consume_join_event()>0){lobbyArrivalFrames=45;playLobbyArrivalSound();}
            if(adhoc_consume_start_event() && scene==SCENE_LOBBY && !adhoc_is_host()){
                int humans=adhoc_human_count();
                selectedBotCount=10-humans;
                if(selectedBotCount<3)selectedBotCount=3;
                if(selectedBotCount>14)selectedBotCount=14;
                multiplayerMode=1;initGame();
            }
        }
        if(lobbyArrivalFrames>0)lobbyArrivalFrames--;
        handleInput(pad.Buttons | analogButtons, pressed);
        if(scene==SCENE_GAME||scene==SCENE_MEETING){
            if(scene==SCENE_GAME && sabotageType!=SABOTAGE_NONE &&
               ++sabotageFrameCounter>=60) {
                sabotageFrameCounter=0;
                if(sabotageTimer>0) sabotageTimer--;
                if(sabotageTimer<=0) {
                    win=(role==ROLE_IMPOSTOR);
                    scene=SCENE_END;
                }
            }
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
            case SCENE_SPLASH:
                drawSplash();
                break;
            case SCENE_MENU:
                drawMenu();
                break;
            case SCENE_SETTINGS:
                drawSettings();
                break;
            case SCENE_OTA:
                drawOta();
                break;
            case SCENE_CREATE:
                drawCreateGame();
                break;
            case SCENE_MULTIPLAYER:
                drawMultiplayerMenu();
                break;
            case SCENE_SCAN:
                drawScanRooms();
                break;
            case SCENE_LOBBY:
                drawLobby();
                break;
            case SCENE_COSMETICS:
                drawCosmetics();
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
            case SCENE_CAMERAS:
                drawCameras();
                break;
            case SCENE_MEETING:
                drawMeeting();
                break;
            case SCENE_KEYBOARD:
                drawKeyboard();
                break;
            case SCENE_QUICKCHAT:
                drawQuickChat();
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

    adhoc_leave();
    if(lobbySoundChannel>=0)sceAudioChRelease(lobbySoundChannel);
    psp_voice_shutdown();
    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
