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
    const unsigned char *p=(const unsigned char *)data;
    uint32_t crc=0xFFFFFFFFu;unsigned i;
    while(length--){crc^=*p++;for(i=0;i<8;i++)crc=(crc>>1)^(0xEDB88320u&(uint32_t)-(int32_t)(crc&1u));}
    return ~crc;
}

static int ota_read(const char *path,OtaState *s)
{
    SceUID fd=sceIoOpen(path,PSP_O_RDONLY,0);int n;uint32_t crc;
    if(fd<0)return 0;
    n=sceIoRead(fd,s,sizeof(*s));sceIoClose(fd);
    if(n!=(int)sizeof(*s)||s->magic!=OTA_MAGIC)return 0;
    crc=s->crc32;s->crc32=0;
    if(ota_crc32(s,sizeof(*s))!=crc)return 0;
    s->crc32=crc;
    if(s->active_slot>1||s->previous_slot>1||s->trial_pending>1||s->trial_started>1)return 0;
    return 1;
}

static int ota_load(OtaState *s)
{
    OtaState a,b;int va=ota_read(OTA_STATE0,&a),vb=ota_read(OTA_STATE1,&b);
    if(!va&&!vb){
        memset(s,0,sizeof(*s));s->magic=OTA_MAGIC;s->active_slot=0;s->previous_slot=0;return 0;
    }
    *s=(!vb||(va&&a.generation>=b.generation))?a:b;return 1;
}

static int ota_store(OtaState *s)
{
    OtaState old;int have=ota_load(&old);
    const char *target=(!have||!(old.generation&1u))?OTA_STATE0:OTA_STATE1;
    SceUID fd;
    s->magic=OTA_MAGIC;s->generation=have?old.generation+1u:1u;
    s->crc32=0;s->crc32=ota_crc32(s,sizeof(*s));
    sceIoMkdir(OTA_DATA,0777);
    fd=sceIoOpen(OTA_TMP,PSP_O_WRONLY|PSP_O_CREAT|PSP_O_TRUNC,0777);
    if(fd<0)return 0;
    if(sceIoWrite(fd,s,sizeof(*s))!=(int)sizeof(*s)){sceIoClose(fd);sceIoRemove(OTA_TMP);return 0;}
    sceIoClose(fd);
    sceIoRemove(target);
    if(sceIoRename(OTA_TMP,target)<0){sceIoRemove(OTA_TMP);return 0;}
    return 1;
}

int ota_boot_active_slot(void)
{
    OtaState s;ota_load(&s);return (int)s.active_slot;
}

int ota_boot_begin_trial(int target_slot)
{
    OtaState s;
    if(target_slot<0||target_slot>1)return 0;
    ota_load(&s);
    if((int)s.active_slot==target_slot)return 0;
    if(s.trial_pending)return 0;
    s.previous_slot=s.active_slot;
    s.active_slot=(uint32_t)target_slot;
    s.trial_pending=1;
    s.trial_started=0;
    return ota_store(&s);
}

int ota_boot_mark_healthy(void)
{
    OtaState s;
    if(!ota_load(&s))return 0;
    if(!s.trial_pending)return 1;
    s.trial_pending=0;
    s.trial_started=0;
    return ota_store(&s);
}
