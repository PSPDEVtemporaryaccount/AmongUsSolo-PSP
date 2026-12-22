#include "adhoc_multiplayer.h"
#include <pspkernel.h>
#include <psputility_netmodules.h>
#include <pspnet.h>
#include <pspnet_adhoc.h>
#include <pspnet_adhocctl.h>
#include <pspwlan.h>
#include <stdio.h>
#include <string.h>

#define ADHOC_PORT 0x3A2
#define ADHOC_PACKET_MAGIC 0x41555350u
#define ADHOC_PACKET_STATE 1
#define ADHOC_PACKET_START 2
#define ADHOC_PACKET_ACK 3

typedef struct {
    unsigned int magic;
    unsigned int sequence;
    unsigned char type;
    unsigned char color;
    unsigned char cosmetic;
    unsigned char bots;
    unsigned short x;
    unsigned short y;
    char name[24];
} AdhocPacket;

static int modulesLoaded;
static int netInitialized;
static int adhocInitialized;
static int ctlInitialized;
static int handlerId = -1;
static int pdpId = -1;
static int connected;
static int hostMode;
static int scanPending;
static int scanReady;
static int lastError;
static int joinedEvent;
static int startEvent;
static int frameCounter;
static int startBroadcastFrames;
static int startBotCount = 9;
static unsigned int sequenceNo;
static unsigned int startSequence;
static unsigned int lastReceivedStartSequence;
static unsigned int remoteStartAck[ADHOC_MAX_REMOTE];
static unsigned int remoteSequence[ADHOC_MAX_REMOTE];
static unsigned char localMac[8];
static char localName[24] = "CREWMATE";
static char roomNames[ADHOC_MAX_ROOMS][9];
static SceNetAdhocctlScanInfo roomInfo[ADHOC_MAX_ROOMS];
static int roomsFound;
static AdhocRemotePlayer remotes[ADHOC_MAX_REMOTE];
static unsigned char remoteMacs[ADHOC_MAX_REMOTE][6];
static unsigned int remoteSeen[ADHOC_MAX_REMOTE];
static int remoteCount;

static void adhoc_event(int event, int error, void *arg)
{
    (void)arg;
    if (event == 1) connected = 1;
    else if (event == 2) connected = 0;
    else if (event == 3) scanReady = 1;
    else if (event == 0) lastError = error;
}

static void refresh_rooms(void)
{
    unsigned char buffer[4096] __attribute__((aligned(64)));
    int size = sizeof(buffer);
    SceNetAdhocctlScanInfo *node;
    roomsFound = 0;
    memset(roomInfo, 0, sizeof(roomInfo));
    memset(roomNames, 0, sizeof(roomNames));
    if (sceNetAdhocctlGetScanInfo(&size, buffer) < 0) return;
    node = (SceNetAdhocctlScanInfo *)buffer;
    while (node && roomsFound < ADHOC_MAX_ROOMS) {
        if (strncmp(node->name, "AUS", 3) == 0) {
            roomInfo[roomsFound] = *node;
            roomInfo[roomsFound].next = NULL;
            memcpy(roomNames[roomsFound], node->name, 8);
            roomNames[roomsFound][8] = '\0';
            roomsFound++;
        }
        node = node->next;
    }
}

static int open_pdp(void)
{
    if (pdpId >= 0) return 0;
    memset(localMac, 0, sizeof(localMac));
    if (sceWlanGetEtherAddr(localMac) < 0) return -1;
    pdpId = sceNetAdhocPdpCreate(localMac, ADHOC_PORT, 8192, 0);
    return pdpId < 0 ? -1 : 0;
}

int adhoc_init(void)
{
    struct productStruct product;
    int r;
    if (sceWlanGetSwitchState() == 0) { lastError = -2; return -2; }
    if (ctlInitialized) return 0;
    if (!modulesLoaded) {
        r = sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON);
        if (r < 0) { lastError = r; return r; }
        r = sceUtilityLoadNetModule(PSP_NET_MODULE_ADHOC);
        if (r < 0) { lastError = r; return r; }
        modulesLoaded = 1;
    }
    if (!netInitialized) {
        r = sceNetInit(0x20000, 0x20, 0x1000, 0x20, 0x1000);
        if (r < 0) { lastError = r; return r; }
        netInitialized = 1;
    }
    if (!adhocInitialized) {
        r = sceNetAdhocInit();
        if (r < 0 && r != 0x80410713) { lastError = r; return r; }
        adhocInitialized = 1;
    }
    memset(&product, 0, sizeof(product));
    product.unknown = 0;
    memcpy(product.product, "AUSP00001", 9);
    r = sceNetAdhocctlInit(0x2000, 0x30, &product);
    if (r < 0 && r != 0x80410B07) { lastError = r; return r; }
    ctlInitialized = 1;
    handlerId = sceNetAdhocctlAddHandler(adhoc_event, NULL);
    if (handlerId < 0) { lastError = handlerId; return handlerId; }
    {
        SceNetAdhocctlParams params;
        memset(&params, 0, sizeof(params));
        if (sceNetAdhocctlGetParameter(&params) == 0 && params.nickname[0])
            strncpy(localName, params.nickname, sizeof(localName)-1);
    }
    lastError = 0;
    return 0;
}

int adhoc_host(void)
{
    char group[9];
    int r = adhoc_init();
    if (r < 0) return r;
    snprintf(group, sizeof(group), "AUS%05u",
             (unsigned int)(sceKernelGetSystemTimeLow() % 100000));
    hostMode = 1;
    connected = 0;
    scanPending = 0;
    r = sceNetAdhocctlCreate(group);
    if (r < 0) { lastError = r; return r; }
    return 0;
}

int adhoc_scan(void)
{
    int r = adhoc_init();
    if (r < 0) return r;
    scanReady = 0;
    scanPending = 1;
    roomsFound = 0;
    r = sceNetAdhocctlScan();
    if (r < 0) { scanPending = 0; lastError = r; return r; }
    return 0;
}

int adhoc_room_count(void) { return roomsFound; }
const char *adhoc_room_name(int index)
{
    if (index < 0 || index >= roomsFound) return "";
    return roomNames[index];
}

int adhoc_join_room(int index)
{
    int r;
    if (index < 0 || index >= roomsFound) return -1;
    hostMode = 0;
    connected = 0;
    r = sceNetAdhocctlJoin(&roomInfo[index]);
    if (r < 0) lastError = r;
    return r;
}

int adhoc_is_connected(void) { return connected; }
int adhoc_is_host(void) { return hostMode; }
int adhoc_is_scanning(void) { return scanPending; }
int adhoc_status_code(void) { return lastError; }
int adhoc_human_count(void) { return 1 + remoteCount; }
const AdhocRemotePlayer *adhoc_remote_player(int index)
{
    if (index < 0 || index >= ADHOC_MAX_REMOTE) return NULL;
    return &remotes[index];
}
int adhoc_consume_join_event(void) { int v=joinedEvent; joinedEvent=0; return v; }
int adhoc_consume_start_event(void) { int v=startEvent; startEvent=0; return v; }

static int find_remote(const unsigned char *mac)
{
    int i, freeSlot = -1;
    for (i=0;i<ADHOC_MAX_REMOTE;i++) {
        if (remotes[i].active && memcmp(remoteMacs[i],mac,6)==0) return i;
        if (!remotes[i].active && freeSlot<0) freeSlot=i;
    }
    return freeSlot;
}

void adhoc_update(int x, int y, int color, int cosmetic)
{
    unsigned char broadcast[6]={255,255,255,255,255,255};
    AdhocPacket packet;
    int i;
    if (scanPending && scanReady) {
        refresh_rooms();
        scanPending=0;
        scanReady=0;
    }
    if (!connected) {
        int state=0;
        if (ctlInitialized && sceNetAdhocctlGetState(&state)==0 && state==1) connected=1;
    }
    if (!connected || open_pdp()<0) return;

    for (i=0;i<8;i++) {
        unsigned char mac[6];
        unsigned short port=0;
        unsigned int len=sizeof(packet);
        int r=sceNetAdhocPdpRecv(pdpId,mac,&port,&packet,&len,0,1);
        int slot;
        if (r < 0) break;
        if (len != sizeof(packet) || packet.magic != ADHOC_PACKET_MAGIC) continue;
        if (packet.type == ADHOC_PACKET_ACK) {
            if (hostMode && packet.sequence == startSequence) {
                int ackSlot;
                for (ackSlot=0;ackSlot<ADHOC_MAX_REMOTE;ackSlot++) {
                    if (remotes[ackSlot].active && memcmp(remoteMacs[ackSlot],mac,6)==0) {
                        remoteStartAck[ackSlot]=packet.sequence;
                        break;
                    }
                }
            }
            continue;
        }
        if (packet.type == ADHOC_PACKET_START) {
            if (!hostMode) {
                AdhocPacket ack;
                memset(&ack,0,sizeof(ack));
                ack.magic=ADHOC_PACKET_MAGIC;
                ack.type=ADHOC_PACKET_ACK;
                ack.sequence=packet.sequence;
                /* ACK every retry, but launch the client only once. */
                sceNetAdhocPdpSend(pdpId,mac,ADHOC_PORT,&ack,sizeof(ack),0,1);
                if (packet.sequence != 0 && packet.sequence != lastReceivedStartSequence) {
                    lastReceivedStartSequence=packet.sequence;
                    startBotCount=packet.bots;
                    startEvent=1;
                }
            }
            continue;
        }
        if (packet.type != ADHOC_PACKET_STATE) continue;
        slot=find_remote(mac);
        if (slot < 0) continue;
        if (remotes[slot].active && remoteSequence[slot] != 0 &&
            (int)(packet.sequence-remoteSequence[slot]) <= 0) continue;
        if (!remotes[slot].active) {
            remotes[slot].active=1;
            remoteStartAck[slot]=0;
            remoteSequence[slot]=0;
            joinedEvent++;
            remoteCount++;
        }
        memcpy(remoteMacs[slot],mac,6);
        strncpy(remotes[slot].name,packet.name,sizeof(remotes[slot].name)-1);
        remotes[slot].x=packet.x;
        remotes[slot].y=packet.y;
        remotes[slot].color=packet.color%10;
        remotes[slot].cosmetic=packet.cosmetic;
        remotes[slot].just_joined=1;
        remoteSeen[slot]=frameCounter;
        remoteSequence[slot]=packet.sequence;
    }
    for (i=0;i<ADHOC_MAX_REMOTE;i++) {
        if (remotes[i].active && frameCounter-remoteSeen[i]>360) {
            memset(&remotes[i],0,sizeof(remotes[i]));
            memset(remoteMacs[i],0,6);
            remoteStartAck[i]=0;
            remoteSequence[i]=0;
            remoteCount--;
        }
    }

    if (startBroadcastFrames > 0) {
        int allAcknowledged=1;
        for (i=0;i<ADHOC_MAX_REMOTE;i++) {
            if (remotes[i].active && remoteStartAck[i] != startSequence) {
                allAcknowledged=0;
                break;
            }
        }
        if (allAcknowledged) startBroadcastFrames=0;
        else if ((frameCounter % 12)==0) {
            memset(&packet,0,sizeof(packet));
            packet.magic=ADHOC_PACKET_MAGIC;
            packet.sequence=startSequence;
            packet.type=ADHOC_PACKET_START;
            packet.bots=(unsigned char)startBotCount;
            sceNetAdhocPdpSend(pdpId,broadcast,ADHOC_PORT,&packet,sizeof(packet),0,1);
            startBroadcastFrames--;
        }
    }
    if ((frameCounter++ % 6)==0) {
        memset(&packet,0,sizeof(packet));
        packet.magic=ADHOC_PACKET_MAGIC;
        packet.sequence=++sequenceNo;
        packet.type=ADHOC_PACKET_STATE;
        packet.color=(unsigned char)(color%10);
        packet.cosmetic=(unsigned char)(cosmetic<0?255:(cosmetic%12));
        packet.x=(unsigned short)(x<0?0:(x>65535?65535:x));
        packet.y=(unsigned short)(y<0?0:(y>65535?65535:y));
        strncpy(packet.name,localName,sizeof(packet.name)-1);
        sceNetAdhocPdpSend(pdpId,broadcast,ADHOC_PORT,&packet,sizeof(packet),0,1);
    }
}

void adhoc_start_game(int bot_count)
{
    unsigned char broadcast[6]={255,255,255,255,255,255};
    AdhocPacket packet;
    if (!hostMode || pdpId<0) return;
    startBotCount=bot_count;
    startSequence++;
    if (startSequence==0) startSequence=1;
    lastReceivedStartSequence=0;
    memset(remoteStartAck,0,sizeof(remoteStartAck));
    startBroadcastFrames=50; /* 50 retries at 12-frame intervals: about 10 seconds. */
    memset(&packet,0,sizeof(packet));
    packet.magic=ADHOC_PACKET_MAGIC;
    packet.sequence=startSequence;
    packet.type=ADHOC_PACKET_START;
    packet.bots=(unsigned char)startBotCount;
    sceNetAdhocPdpSend(pdpId,broadcast,ADHOC_PORT,&packet,sizeof(packet),0,1);
}

int adhoc_start_bot_count(void) { return startBotCount; }

void adhoc_leave(void)
{
    if (pdpId>=0) { sceNetAdhocPdpDelete(pdpId,0); pdpId=-1; }
    if (connected) sceNetAdhocctlDisconnect();
    connected=0; hostMode=0; scanPending=0; scanReady=0;
    roomsFound=0; remoteCount=0; frameCounter=0;
    startBroadcastFrames=0; startEvent=0; joinedEvent=0;
    startSequence=0; lastReceivedStartSequence=0;
    memset(remoteStartAck,0,sizeof(remoteStartAck));
    memset(remoteSequence,0,sizeof(remoteSequence));
    sequenceNo=0;
    memset(remotes,0,sizeof(remotes));
    memset(remoteMacs,0,sizeof(remoteMacs));
}
