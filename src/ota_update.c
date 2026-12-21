#include "ota_update.h"
#include "ota_boot.h"

#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <pspctrl.h>
#include <pspwlan.h>
#include <psputility_netmodules.h>
#include <pspnet.h>
#include <pspnet_inet.h>
#include <pspnet_apctl.h>
#include <psphttp.h>
#include <pspssl.h>
#include <psploadexec.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OTA_ROOT "ms0:/PSP/GAME/AmongUsSolo-PSP"
#define OTA_DATA OTA_ROOT "/data"
#define OTA_TEMP OTA_ROOT "/slot-b/EBOOT.PBP.download"
#ifndef AMONGUS_VERSION
#define AMONGUS_VERSION "0.5.6"
#endif
#define OTA_CURRENT_VERSION AMONGUS_VERSION
#define OTA_RELEASE_API "https://api.github.com/repos/PSPDEVtemporaryaccount/AmongUsSolo-PSP/releases/latest"
#define OTA_GAME_ASSET "AmongUsPSP-Game-EBOOT.PBP"
#define OTA_HASH_ASSET "AmongUsPSP-Game-EBOOT.PBP.sha256"
#define OTA_JSON_MAX 32768
#define OTA_IO_CHUNK 4096

typedef struct {
    char url[1024];
    unsigned long size;
} OtaAsset;

static volatile int g_status = OTA_STATUS_IDLE;
static volatile int g_progress = 0;
static volatile int g_thread_busy = 0;
static volatile int g_release_available = 0;
static int g_profile = 1;
static int g_target_slot = 1;
static char g_message[96] = "OTA prete.";
static char g_version[32] = "";
static OtaAsset g_game_asset;
static OtaAsset g_hash_asset;
static int g_modules_loaded=0,g_net_ready=0,g_apctl_ready=0;
static int g_ssl_ready=0,g_https_ready=0,g_cert_ready=0,g_http_ready=0,g_connected_profile=0;

static void set_status(int status, const char *message)
{
    g_status = status;
    if (message) {
        strncpy(g_message, message, sizeof(g_message)-1);
        g_message[sizeof(g_message)-1] = 0;
    }
}

int ota_update_status(void) { return g_status; }
const char *ota_update_message(void) { return g_message; }
const char *ota_update_version(void) { return g_version; }
int ota_update_progress(void) { return g_progress; }

static int json_string_value(const char *begin, const char *end,
                             const char *key, char *out, unsigned out_size)
{
    char needle[64];
    const char *p;
    unsigned n = 0;
    snprintf(needle, sizeof(needle), "\"%s\":", key);
    p = strstr(begin, needle);
    if (!p || p >= end) return 0;
    p += strlen(needle);
    while (p < end && (*p == ' ' || *p == '\t')) ++p;
    if (p >= end || *p != '"') return 0;
    ++p;
    while (p < end && *p != '"' && n + 1 < out_size) {
        if (*p == '\\' && p + 1 < end) ++p;
        out[n++] = *p++;
    }
    if (p >= end || *p != '"') return 0;
    out[n] = 0;
    return 1;
}

static int json_unsigned_value(const char *begin, const char *end,
                               const char *key, unsigned long *value)
{
    char needle[64];
    const char *p;
    snprintf(needle, sizeof(needle), "\"%s\":", key);
    p = strstr(begin, needle);
    if (!p || p >= end) return 0;
    p += strlen(needle);
    while (p < end && (*p == ' ' || *p == '\t')) ++p;
    if (p >= end || *p < '0' || *p > '9') return 0;
    *value = 0;
    while (p < end && *p >= '0' && *p <= '9') {
        *value = (*value * 10UL) + (unsigned long)(*p - '0');
        ++p;
    }
    return 1;
}

static int find_asset(const char *json, const char *wanted, OtaAsset *asset)
{
    char needle[128];
    const char *p = json;
    snprintf(needle, sizeof(needle), "\"name\":\"%s\"", wanted);
    while ((p = strstr(p, needle)) != NULL) {
        const char *end = strchr(p, '}');
        if (!end) return 0;
        if (json_string_value(p, end, "browser_download_url",
                              asset->url, sizeof(asset->url)) &&
            json_unsigned_value(p, end, "size", &asset->size))
            return 1;
        p = end + 1;
    }
    return 0;
}

static int version_number(const char *s, int *major, int *minor, int *patch)
{
    const char *p = s;
    if (*p == 'v' || *p == 'V') ++p;
    if (sscanf(p, "%d.%d.%d", major, minor, patch) != 3) return 0;
    return 1;
}

static int version_is_newer(const char *candidate, const char *current)
{
    int a,b,c,x,y,z;
    if (!version_number(candidate,&a,&b,&c) ||
        !version_number(current,&x,&y,&z)) return 1;
    if (a != x) return a > x;
    if (b != y) return b > y;
    return c > z;
}

static int http_get_memory(const char *url, char *out, unsigned capacity,
                           unsigned *received)
{
    int tmpl=-1, conn=-1, req=-1, code=0, ret=-1;
    unsigned total=0;
    tmpl = sceHttpCreateTemplate("AmongUsPSP-OTA/1.0", 1, 1);
    if (tmpl < 0) goto done;
    sceHttpEnableRedirect(tmpl);
    sceHttpSetResolveTimeOut(tmpl, 15000000);
    sceHttpSetConnectTimeOut(tmpl, 20000000);
    sceHttpSetRecvTimeOut(tmpl, 30000000);
    conn = sceHttpCreateConnectionWithURL(tmpl, url, 0);
    if (conn < 0) goto done;
    req = sceHttpCreateRequestWithURL(conn, PSP_HTTP_METHOD_GET, (char *)url, 0);
    if (req < 0) goto done;
    if (sceHttpSendRequest(req, NULL, 0) < 0) goto done;
    if (sceHttpGetStatusCode(req, &code) < 0 || code != 200) goto done;
    while (total + 1 < capacity) {
        int n = sceHttpReadData(req, out + total, capacity - total - 1);
        if (n < 0) goto done;
        if (n == 0) break;
        total += (unsigned)n;
    }
    if (total + 1 >= capacity) goto done;
    out[total] = 0;
    *received = total;
    ret = 0;
done:
    if (req >= 0) sceHttpDeleteRequest(req);
    if (conn >= 0) sceHttpDeleteConnection(conn);
    if (tmpl >= 0) sceHttpDeleteTemplate(tmpl);
    return ret;
}

/* Small self-contained SHA-256 implementation for validating the downloaded
   executable without relying on an optional crypto PRX. */
typedef struct {
    uint32_t h[8];
    uint64_t bits;
    unsigned char block[64];
    unsigned used;
} Sha256;

static const uint32_t sha_k[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};
static uint32_t rr(uint32_t x,unsigned n){return (x>>n)|(x<<(32-n));}
static void sha_transform(Sha256 *s,const unsigned char *b)
{
    uint32_t w[64],a,c,d,e,f,g,h,t1,t2,bb; int i;
    for(i=0;i<16;i++) w[i]=((uint32_t)b[i*4]<<24)|((uint32_t)b[i*4+1]<<16)|((uint32_t)b[i*4+2]<<8)|b[i*4+3];
    for(i=16;i<64;i++){uint32_t x=w[i-15],y=w[i-2];w[i]=w[i-16]+(rr(x,7)^rr(x,18)^(x>>3))+w[i-7]+(rr(y,17)^rr(y,19)^(y>>10));}
    a=s->h[0];bb=s->h[1];c=s->h[2];d=s->h[3];e=s->h[4];f=s->h[5];g=s->h[6];h=s->h[7];
    for(i=0;i<64;i++){t1=h+(rr(e,6)^rr(e,11)^rr(e,25))+((e&f)^(~e&g))+sha_k[i]+w[i];t2=(rr(a,2)^rr(a,13)^rr(a,22))+((a&bb)^(a&c)^(bb&c));h=g;g=f;f=e;e=d+t1;d=c;c=bb;bb=a;a=t1+t2;}
    s->h[0]+=a;s->h[1]+=bb;s->h[2]+=c;s->h[3]+=d;s->h[4]+=e;s->h[5]+=f;s->h[6]+=g;s->h[7]+=h;
}
static void sha_init(Sha256 *s)
{
    static const uint32_t init[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(s->h,init,sizeof(init));s->bits=0;s->used=0;
}
static void sha_update(Sha256 *s,const unsigned char *p,unsigned n)
{
    s->bits+=(uint64_t)n*8;
    while(n){unsigned take=64-s->used;if(take>n)take=n;memcpy(s->block+s->used,p,take);s->used+=take;p+=take;n-=take;if(s->used==64){sha_transform(s,s->block);s->used=0;}}
}
static void sha_final(Sha256 *s,unsigned char out[32])
{
    unsigned i;s->block[s->used++]=0x80;
    if(s->used>56){while(s->used<64)s->block[s->used++]=0;sha_transform(s,s->block);s->used=0;}
    while(s->used<56)s->block[s->used++]=0;
    for(i=0;i<8;i++)s->block[63-i]=(unsigned char)(s->bits>>(i*8));
    sha_transform(s,s->block);
    for(i=0;i<8;i++){out[i*4]=(unsigned char)(s->h[i]>>24);out[i*4+1]=(unsigned char)(s->h[i]>>16);out[i*4+2]=(unsigned char)(s->h[i]>>8);out[i*4+3]=(unsigned char)s->h[i];}
}
static void sha_hex(const unsigned char hash[32],char out[65])
{
    static const char h[]="0123456789abcdef";int i;
    for(i=0;i<32;i++){out[i*2]=h[hash[i]>>4];out[i*2+1]=h[hash[i]&15];}out[64]=0;
}
static int read_expected_hash(char *out)
{
    char data[256];unsigned got=0;int i,n=0;
    if(http_get_memory(g_hash_asset.url,data,sizeof(data),&got)<0)return 0;
    for(i=0;i<(int)got&&n<64;i++){
        char c=data[i];
        if((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F'))out[n++]=c;
        else if(n==64)break;
    }
    out[n]=0;return n==64;
}

static int download_game_file(const char *expected_hash)
{
    int tmpl=-1,conn=-1,req=-1,code=0,ret=-1;
    SceUID fd=-1;unsigned long total=0;unsigned char buffer[OTA_IO_CHUNK],digest[32];
    char actual[65];Sha256 sha;
    tmpl=sceHttpCreateTemplate("AmongUsPSP-OTA/1.0",1,1);if(tmpl<0)goto done;
    sceHttpEnableRedirect(tmpl);sceHttpSetResolveTimeOut(tmpl,15000000);
    sceHttpSetConnectTimeOut(tmpl,20000000);sceHttpSetRecvTimeOut(tmpl,30000000);
    conn=sceHttpCreateConnectionWithURL(tmpl,g_game_asset.url,0);if(conn<0)goto done;
    req=sceHttpCreateRequestWithURL(conn,PSP_HTTP_METHOD_GET,g_game_asset.url,0);if(req<0)goto done;
    if(sceHttpSendRequest(req,NULL,0)<0)goto done;
    if(sceHttpGetStatusCode(req,&code)<0||code!=200)goto done;
    sceIoMkdir(OTA_ROOT "/slot-a",0777);sceIoMkdir(OTA_ROOT "/slot-b",0777);
    sceIoRemove(OTA_TEMP);
    fd=sceIoOpen(OTA_TEMP,PSP_O_WRONLY|PSP_O_CREAT|PSP_O_TRUNC,0777);if(fd<0)goto done;
    sha_init(&sha);g_progress=0;
    for(;;){
        int n=sceHttpReadData(req,buffer,sizeof(buffer));
        if(n<0)goto done;if(n==0)break;
        if(total+(unsigned long)n>g_game_asset.size)goto done;
        if(sceIoWrite(fd,buffer,n)!=n)goto done;
        sha_update(&sha,buffer,(unsigned)n);total+=(unsigned long)n;
        if(g_game_asset.size)g_progress=(int)((total*100UL)/g_game_asset.size);
    }
    sceIoClose(fd);fd=-1;
    if(total!=g_game_asset.size)goto done;
    set_status(OTA_STATUS_VERIFYING,"Verification SHA-256...");
    sha_final(&sha,digest);sha_hex(digest,actual);
    { int i; for(i=0;i<64;i++){ char a=actual[i],b=expected_hash[i]; if(a>='A'&&a<='F')a=(char)(a+32); if(b>='A'&&b<='F')b=(char)(b+32); if(a!=b)goto done; } }
    {
        char target[128];
        snprintf(target,sizeof(target),OTA_ROOT "/slot-%c/EBOOT.PBP",g_target_slot?'b':'a');
        sceIoRemove(target);
        if(sceIoRename(OTA_TEMP,target)<0)goto done;
    }
    if(!ota_boot_begin_trial(g_target_slot))goto done;
    ret=0;
done:
    if(fd>=0)sceIoClose(fd);
    if(req>=0)sceHttpDeleteRequest(req);
    if(conn>=0)sceHttpDeleteConnection(conn);
    if(tmpl>=0)sceHttpDeleteTemplate(tmpl);
    if(ret<0)sceIoRemove(OTA_TEMP);
    return ret;
}

static int net_connect(int profile)
{
    int state=0,elapsed=0;
    if(sceWlanGetSwitchState()!=1){
        set_status(OTA_STATUS_ERROR,"Active le commutateur WLAN de la PSP.");
        return 0;
    }
    set_status(OTA_STATUS_CONNECTING,"Chargement des modules reseau...");
    if(!g_modules_loaded){
        if(sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON)<0)return 0;
        if(sceUtilityLoadNetModule(PSP_NET_MODULE_INET)<0)return 0;
        if(sceUtilityLoadNetModule(PSP_NET_MODULE_PARSEURI)<0)return 0;
        if(sceUtilityLoadNetModule(PSP_NET_MODULE_PARSEHTTP)<0)return 0;
        if(sceUtilityLoadNetModule(PSP_NET_MODULE_HTTP)<0)return 0;
        if(sceUtilityLoadNetModule(PSP_NET_MODULE_SSL)<0)return 0;
        g_modules_loaded=1;
    }
    if(!g_net_ready){
        if(sceNetInit(128*1024,0x20,0x1000,0x20,0x1000)<0)return 0;
        if(sceNetInetInit()<0)return 0;
        g_net_ready=1;
    }
    if(!g_apctl_ready){
        if(sceNetApctlInit(0x8000,0x10)<0)return 0;
        g_apctl_ready=1;
    }
    if(sceNetApctlGetState(&state)<0)return 0;
    if(state==PSP_NET_APCTL_STATE_GOT_IP && g_connected_profile==profile)return 1;
    if(state==PSP_NET_APCTL_STATE_GOT_IP && g_connected_profile!=profile){
        sceNetApctlDisconnect();
        sceKernelDelayThread(500000);
    }
    set_status(OTA_STATUS_CONNECTING,"Connexion au profil Wi-Fi...");
    if(sceNetApctlConnect(profile)<0){
        if(sceNetApctlGetState(&state)<0 || state!=PSP_NET_APCTL_STATE_GOT_IP){
            set_status(OTA_STATUS_ERROR,"Profil Wi-Fi refuse. Verifie le numero de profil.");
            return 0;
        }
    }
    while(elapsed<90000){
        if(sceNetApctlGetState(&state)<0)return 0;
        if(state==PSP_NET_APCTL_STATE_GOT_IP){g_connected_profile=profile;return 1;}
        sceKernelDelayThread(250000);elapsed+=250;
    }
    set_status(OTA_STATUS_ERROR,"Delai de connexion depasse. Verifie le profil Wi-Fi.");
    return 0;
}

static int http_init(void)
{
    if(!g_ssl_ready){
        if(sceSslInit(0x28000)<0)return 0;
        g_ssl_ready=1;
    }
    if(!g_https_ready){
        if(sceHttpsInit(0,0,0,0)<0)return 0;
        g_https_ready=1;
    }
    if(!g_cert_ready){
        if(sceHttpsLoadDefaultCert(0,0)<0)return 0;
        g_cert_ready=1;
    }
    if(!g_http_ready){
        if(sceHttpInit(0)<0)return 0;
        g_http_ready=1;
    }
    return 1;
}

static void network_thread_cleanup(void)
{
    if(g_http_ready){sceHttpEnd();g_http_ready=0;}
}

static int check_release(void)
{
    g_release_available=0;
    static char json[OTA_JSON_MAX];
    unsigned received=0;
    if(http_get_memory(OTA_RELEASE_API,json,sizeof(json),&received)<0){
        set_status(OTA_STATUS_ERROR,"Impossible de lire GitHub Releases (HTTPS).");return 0;
    }
    if(!json_string_value(json,json+received,"tag_name",g_version,sizeof(g_version))){
        set_status(OTA_STATUS_ERROR,"Reponse GitHub invalide.");return 0;
    }
    if(!version_is_newer(g_version,OTA_CURRENT_VERSION)){
        set_status(OTA_STATUS_UP_TO_DATE,"Among Us PSP est deja a jour.");return 1;
    }
    if(!find_asset(json,OTA_GAME_ASSET,&g_game_asset)||
       !find_asset(json,OTA_HASH_ASSET,&g_hash_asset)){
        set_status(OTA_STATUS_ERROR,"Release incomplete: EBOOT ou SHA-256 absent.");return 0;
    }
    if(g_game_asset.size<4096||g_game_asset.size>8UL*1024UL*1024UL){
        set_status(OTA_STATUS_ERROR,"Taille EBOOT refusee (limite 8 Mo).");return 0;
    }
    g_release_available=1;
    set_status(OTA_STATUS_AVAILABLE,"Mise a jour disponible. X pour installer.");
    return 1;
}

static int update_thread(SceSize args,void *argp)
{
    int install=argp?*(int *)argp:0,ok=0;char expected[65];
    (void)args;
    if(!net_connect(g_profile))goto finish;
    if(!http_init()){set_status(OTA_STATUS_ERROR,"Initialisation HTTPS impossible.");goto finish;}
    if(!install){set_status(OTA_STATUS_CHECKING,"Recherche de la derniere release...");
        ok=check_release();goto cleanup;}
    if(!g_release_available){set_status(OTA_STATUS_ERROR,"Aucune mise a jour prete.");goto cleanup;}
    set_status(OTA_STATUS_DOWNLOADING,"Telechargement de la mise a jour...");
    if(!read_expected_hash(expected)){set_status(OTA_STATUS_ERROR,"Fichier SHA-256 introuvable.");goto cleanup;}
    if(download_game_file(expected)<0){set_status(OTA_STATUS_ERROR,"Telechargement ou verification echoue.");goto cleanup;}
    set_status(OTA_STATUS_READY_REBOOT,"Installation prete. START pour redemarrer.");
    ok=1;
cleanup:
    network_thread_cleanup();
finish:
    if(!ok&&g_status!=OTA_STATUS_ERROR)set_status(OTA_STATUS_ERROR,"Echec de la mise a jour.");
    g_thread_busy=0;
    sceKernelExitDeleteThread(0);
    return 0;
}

static int start_thread(int install)
{
    SceUID th;
    if(g_thread_busy)return 0;
    g_thread_busy=1;g_progress=0;
    th=sceKernelCreateThread("AmongUsOTA",update_thread,0x18,0x10000,PSP_THREAD_ATTR_USER,NULL);
    if(th<0){g_thread_busy=0;set_status(OTA_STATUS_ERROR,"Creation du thread OTA impossible.");return 0;}
    if(sceKernelStartThread(th,sizeof(install),&install)<0){
        g_thread_busy=0;set_status(OTA_STATUS_ERROR,"Demarrage du thread OTA impossible.");return 0;
    }
    return 1;
}

int ota_update_start_check(int profile)
{
    if(g_thread_busy)return 0;
    g_profile=profile;
    g_version[0]=0;g_release_available=0;memset(&g_game_asset,0,sizeof(g_game_asset));memset(&g_hash_asset,0,sizeof(g_hash_asset));
    set_status(OTA_STATUS_CONNECTING,"Preparation de la connexion...");
    return start_thread(0);
}

int ota_update_start_install(void)
{
    if(g_thread_busy||g_status!=OTA_STATUS_AVAILABLE||!g_release_available)return 0;
    g_target_slot=ota_boot_active_slot()==0?1:0;
    set_status(OTA_STATUS_DOWNLOADING,"Preparation du telechargement...");
    return start_thread(1);
}

int ota_update_reboot_to_launcher(void)
{
    SceKernelLoadExecParam param;const char *path=OTA_ROOT "/EBOOT.PBP";
    memset(&param,0,sizeof(param));param.size=sizeof(param);
    param.args=(SceSize)(strlen(path)+1);param.argp=(void *)path;
    return sceKernelLoadExec(path,&param);
}
