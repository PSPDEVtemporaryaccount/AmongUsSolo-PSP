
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

static float playerX = 225.0f;
static float playerY = 125.0f;

static int win = 0;
static unsigned int oldButtons = 0;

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
static int selectedVote = 0;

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

static void drawCrewmate(float x, float y, unsigned int color)
{
    rect(x, y + 8, 23, 25, color);
    rect(x + 4, y + 2, 15, 10, color);
    rect(x + 2, y + 28, 8, 7, color);
    rect(x + 14, y + 28, 8, 7, color);
    rect(x + 10, y + 7, 18, 10, RGB(130,220,245));
    rect(x + 12, y + 8, 12, 3, RGB(205,245,255));
    rect(x - 5, y + 13, 6, 15, color);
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
    if(playerX<195.0f&&playerY<125.0f)return 0;
    if(playerX>=285.0f&&playerY<125.0f)return 7;
    if(playerX<195.0f&&playerY>=125.0f)return 8;
    if(playerX>=285.0f&&playerY>=125.0f)return 11;
    return 6;
}
static void roomPosition(int room,float *x,float *y)
{
    static const float px[AI_ROOM_COUNT]={65,135,220,360,360,290,220,360,65,135,220,360};
    static const float py[AI_ROOM_COUNT]={60,60,80,60,130,130,185,65,195,205,60,195};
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
    playerX=225.0f;playerY=125.0f;tasksDone=0;taskProgress=0;win=0;aiFrame=0;selectedVote=0;
    botCount=selectedBotCount;loadAiLearning();ai_init_count(&aiGame,&aiLearning,botCount);
    role=(aiGame.human_role==AI_IMPOSTOR)?ROLE_IMPOSTOR:ROLE_CREWMATE;
    playerRoom=roomForPlayer();ai_set_human_state(&aiGame,playerRoom,1);
    scene=SCENE_ROLE;
}

/* -------------------------------------------------- */
/* MENU                                                */
/* -------------------------------------------------- */

static void drawMenu(void)
{
    const char *items[] = {"JOUER", "PARAMETRES", "QUITTER"};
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
    drawCentered(258, "VERSION 0.5.2", RGB(150,165,190), 1);
}

/* -------------------------------------------------- */
/* CARTE                                               */
/* -------------------------------------------------- */

static void drawMap(void)
{
    int i;
    char buf[32];

    rect(0, 0, SW, SH, RGB(26,31,43));

    rect(15, 20, 180, 85, RGB(42,52,68));
    rect(285, 20, 180, 85, RGB(42,52,68));
    rect(15, 155, 180, 95, RGB(42,52,68));
    rect(285, 155, 180, 95, RGB(42,52,68));
    rect(195, 55, 90, 160, RGB(50,60,76));

    rect(15, 20, 180, 3, RGB(100,120,150));
    rect(15, 102, 180, 3, RGB(100,120,150));
    rect(285, 20, 180, 3, RGB(100,120,150));
    rect(285, 102, 180, 3, RGB(100,120,150));

    drawText(30, 28, "CAFETERIA", RGB(180,195,215), 1);
    drawText(300, 28, "ADMIN", RGB(180,195,215), 1);
    drawText(30, 165, "ELECTRICITE", RGB(180,195,215), 1);
    drawText(300, 165, "MEDBAY", RGB(180,195,215), 1);

    rect(65, 65, 12, 12, RGB(255,220,50));
    rect(360, 65, 12, 12, RGB(255,220,50));
    rect(65, 195, 12, 12, RGB(255,220,50));
    rect(360, 195, 12, 12, RGB(255,220,50));

    for (i = 0; i < botCount; i++) {
        float bx,by;
        botPosition(i,&bx,&by);
        if(aiGame.bots[i].alive)drawCrewmate(bx,by,skins[(i+2)%10]);
        else drawDead(bx,by);
    }

    drawCrewmate(playerX, playerY, skins[skin]);

    rect(0, 0, SW, 18, RGB(5,8,18));
    sprintf(buf, "TACHES %d/%d", tasksDone, tasksTotal);
    drawText(8, 5, buf, RGB(255,255,255), 1);

    rect(8, 22, 105, 5, RGB(60,60,70));
    rect(8, 22, 105.0f * tasksDone / tasksTotal, 5,
         RGB(50,230,100));

    drawText(8, 254, "X TACHE  CARRE ACTION  START REUNION",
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

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);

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
        pressed = pad.Buttons & ~oldButtons;
        oldButtons = pad.Buttons;

        handleInput(pad.Buttons, pressed);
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
