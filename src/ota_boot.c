#include "ota_boot.h"
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <stdint.h>
#include <string.h>

#define OTA_ROOT "ms0:/PSP/GAME/AmongUsSolo-PSP"
#define OTA_DATA OTA_ROOT "/data"
#define OTA_STATE0 OTA_DATA "/ota-state.0"
#define OTA_STATE1 OTA_DATA "/ota-state.1"
#define OTA_TMP OTA_DATA "/ota-state.tmp"
#define OTA_MAGIC 0x41555342u

typedef struct {
    uint32_t magic, generation, active_slot, previous_slot;
    uint32_t trial_pending, trial_started, crc32;
} OtaState;

static uint32_t ota_crc32(const void *data, unsigned length)
{
    const unsigned char *p = (const unsigned char *)data;
    uint32_t crc = 0xFFFFFFFFu;
    unsigned i;
    while (length--) {
        crc ^= *p++;
        for (i=0;i<8;i++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return ~crc;
}
static int ota_read(const char *path, OtaState *s)
{
    SceUID fd=sceIoOpen(path,PSP_O_RDONLY,0);
    int n; uint32_t crc;
    if(fd<0)return 0;
    n=sceIoRead(fd,s,sizeof(*s));sceIoClose(fd);
    if(n!=(int)sizeof(*s)||s->magic!=OTA_MAGIC)return 0;
    crc=s->crc32;s->crc32=0;
    if(ota_crc32(s,sizeof(*s))!=crc)return 0;
    s->crc32=crc;return 1;
}
int ota_boot_mark_healthy(void)
{
    OtaState a,b,s;int va=ota_read(OTA_STATE0,&a),vb=ota_read(OTA_STATE1,&b);
    const char *target;SceUID fd;
    if(!va&&!vb)return 0;
    s=(!vb||(va&&a.generation>=b.generation))?a:b;
    if(!s.trial_pending)return 1;
    s.trial_pending=0;s.trial_started=0;s.generation++;
    s.crc32=0;s.crc32=ota_crc32(&s,sizeof(s));
    target=(s.generation&1u)?OTA_STATE1:OTA_STATE0;
    fd=sceIoOpen(OTA_TMP,PSP_O_WRONLY|PSP_O_CREAT|PSP_O_TRUNC,0777);
    if(fd<0)return 0;
    if(sceIoWrite(fd,&s,sizeof(s))!=(int)sizeof(s)){sceIoClose(fd);sceIoRemove(OTA_TMP);return 0;}
    sceIoClose(fd);sceIoRemove(target);
    if(sceIoRename(OTA_TMP,target)<0){sceIoRemove(OTA_TMP);return 0;}
    return 1;
}
