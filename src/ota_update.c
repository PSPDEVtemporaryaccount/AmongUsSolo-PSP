#include "ota_update.h"
#include "ota_boot.h"
#include "tilefinch/psp_entropy.h"
#include "psp_systemctrl_stubs.h"

#include <curl/curl.h>
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <pspctrl.h>
#include <pspwlan.h>
#include <psputility_netmodules.h>
#include <pspnet.h>
#include <pspnet_inet.h>
#include <pspnet_apctl.h>
#include <psploadexec.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#ifndef AMONGUS_VERSION
#define AMONGUS_VERSION "0.5.6"
#endif

#define OTA_ROOT "ms0:/PSP/GAME/AmongUsSolo-PSP"
#define OTA_CA_FILE OTA_ROOT "/data/roots.pem"
#define OTA_ENTROPY_FILE OTA_ROOT "/data/entropy-seed.bin"
#define OTA_RELEASE_API "https://api.github.com/repos/PSPDEVtemporaryaccount/AmongUsSolo-PSP/releases?per_page=5"
#define OTA_GAME_ASSET "AmongUsPSP-Game-EBOOT.PBP"
#define OTA_HASH_ASSET "AmongUsPSP-Game-EBOOT.PBP.sha256"
#define OTA_JSON_MAX 32768
#define OTA_IO_CHUNK 4096
#define OTA_CA_MAX (64u * 1024u)
#define OTA_MAX_REDIRECTS 5

typedef struct {
    char url[1024];
    unsigned long size;
} OtaAsset;

typedef struct {
    long status;
    char location[1024];
} CurlHeaders;

typedef struct Sha256Tag {
    uint32_t h[8];
    uint64_t bits;
    unsigned char block[64];
    unsigned used;
} Sha256;

typedef struct {
    char *data;
    size_t capacity;
    size_t used;
    CurlHeaders *headers;
} CurlMemorySink;

typedef struct {
    SceUID fd;
    unsigned long expected;
    unsigned long total;
    int failed;
    volatile int *progress;
    CurlHeaders *headers;
    Sha256 *sha;
} CurlFileSink;

static volatile int g_status = OTA_STATUS_IDLE;
static volatile int g_progress = 0;
static volatile int g_thread_busy = 0;
static volatile int g_release_available = 0;
static int g_profile = 1;
static int g_target_slot = 1;
static char g_temp_path[128] = "";
static int g_modules_loaded = 0;
static int g_net_ready = 0;
static int g_apctl_ready = 0;
static int g_connected_profile = 0;
static int g_entropy_configured = 0;
static int g_curl_ready = 0;
static int g_roots_loaded = 0;
static char g_message[96] = "OTA prete.";
static char g_version[32] = "";
static OtaAsset g_game_asset;
static OtaAsset g_hash_asset;
static unsigned char g_roots[OTA_CA_MAX];
static size_t g_roots_length;
static struct curl_blob g_ca_blob;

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
    const char *p = json;
    while ((p = strstr(p, "\"name\"")) != NULL) {
        const char *end = strchr(p, '}');
        char name[128];
        if (!end) return 0;
        if (json_string_value(p, end, "name", name, sizeof(name)) &&
            strcmp(name, wanted) == 0 &&
            json_string_value(p, end, "browser_download_url",
                              asset->url, sizeof(asset->url)) &&
            json_unsigned_value(p, end, "size", &asset->size))
            return 1;
        p = end + 1;
    }
    return 0;
}

static int parse_version_part(const char **cursor,int *value)
{
    const char *p=*cursor;
    int n=0,digits=0;
    while(*p>='0'&&*p<='9'){
        if(n>1000000)return 0;
        n=n*10+(*p-'0');
        ++p;++digits;
    }
    if(!digits)return 0;
    *cursor=p;*value=n;return 1;
}

static int version_number(const char *s, int *major, int *minor, int *patch)
{
    const char *p=s;
    if(*p=='v'||*p=='V')++p;
    if(!parse_version_part(&p,major)||*p++!='.')return 0;
    if(!parse_version_part(&p,minor)||*p++!='.')return 0;
    if(!parse_version_part(&p,patch))return 0;
    return *p==0;
}

static int version_is_newer(const char *candidate, const char *current)
{
    int a,b,c,x,y,z;
    if (!version_number(candidate,&a,&b,&c) ||
        !version_number(current,&x,&y,&z)) return 0;
    if (a != x) return a > x;
    if (b != y) return b > y;
    return c > z;
}

static int load_ca_bundle(void)
{
    SceUID fd;
    int n;
    if (g_roots_loaded) return 1;
    fd = sceIoOpen(OTA_CA_FILE, PSP_O_RDONLY, 0);
    if (fd < 0) {
        set_status(OTA_STATUS_ERROR,"Certificats TLS absents: roots.pem.");
        return 0;
    }
    g_roots_length = 0;
    while (g_roots_length < sizeof(g_roots)) {
        n = sceIoRead(fd, g_roots + g_roots_length,
                      sizeof(g_roots) - g_roots_length);
        if (n < 0) { sceIoClose(fd); return 0; }
        if (n == 0) break;
        g_roots_length += (size_t)n;
    }
    sceIoClose(fd);
    if (g_roots_length == 0 || g_roots_length >= sizeof(g_roots)) {
        set_status(OTA_STATUS_ERROR,"Bundle de certificats TLS invalide.");
        return 0;
    }
    g_ca_blob.data = g_roots;
    g_ca_blob.len = g_roots_length;
    g_ca_blob.flags = CURL_BLOB_NOCOPY;
    g_roots_loaded = 1;
    return 1;
}

static int url_host_allowed(const char *url)
{
    const char *host, *end, *colon;
    size_t length;
    if (!url || strncmp(url,"https://",8)!=0) return 0;
    host=url+8;
    end=strchr(host,'/');
    if (!end) end=host+strlen(host);
    colon=memchr(host,':',(size_t)(end-host));
    if(colon)end=colon;
    length=(size_t)(end-host);
    if(length==0 || length>=128) return 0;
    if(length==14 && strncasecmp(host,"api.github.com",14)==0) return 1;
    if(length==10 && strncasecmp(host,"github.com",10)==0) return 1;
    if(length==29 && strncasecmp(host,"objects.githubusercontent.com",29)==0) return 1;
    if(length==36 && strncasecmp(host,"release-assets.githubusercontent.com",36)==0) return 1;
    return 0;
}

static size_t curl_header_callback(char *buffer,size_t size,size_t count,void *userdata)
{
    CurlHeaders *headers=(CurlHeaders *)userdata;
    size_t bytes=size*count;
    if(bytes>=5 && strncasecmp(buffer,"HTTP/",5)==0){
        const char *p=buffer,*end=buffer+bytes;
        headers->status=0;
        while(p<end&&*p!=' ')++p;
        while(p<end&&*p==' ')++p;
        while(p<end&&*p>='0'&&*p<='9'){
            headers->status=headers->status*10+(*p-'0');
            ++p;
        }
        headers->location[0]=0;
    }else if(bytes>=9 && strncasecmp(buffer,"Location:",9)==0){
        size_t start=9,end=bytes;
        while(start<end && (buffer[start]==' '||buffer[start]=='\t'))start++;
        while(end>start && (buffer[end-1]=='\r'||buffer[end-1]=='\n'||buffer[end-1]==' '||buffer[end-1]=='\t'))end--;
        if(end-start<sizeof(headers->location)){
            memcpy(headers->location,buffer+start,end-start);
            headers->location[end-start]=0;
        }
    }
    return bytes;
}

static size_t curl_memory_callback(char *ptr,size_t size,size_t count,void *userdata)
{
    CurlMemorySink *sink=(CurlMemorySink *)userdata;
    size_t bytes=size*count;
    if(sink->headers && sink->headers->status!=200)return bytes;
    if(sink->used>sink->capacity || bytes>sink->capacity-sink->used)return 0;
    memcpy(sink->data+sink->used,ptr,bytes);
    sink->used+=bytes;
    return bytes;
}

static uint32_t sha_rotr(uint32_t x,unsigned n){return (x>>n)|(x<<(32-n));}
static const uint32_t sha_k[64]={
0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static void sha_transform(Sha256 *s,const unsigned char *b)
{
    uint32_t w[64],a,bb,c,d,e,f,g,h,t1,t2;int i;
    for(i=0;i<16;i++)w[i]=((uint32_t)b[i*4]<<24)|((uint32_t)b[i*4+1]<<16)|((uint32_t)b[i*4+2]<<8)|b[i*4+3];
    for(i=16;i<64;i++){uint32_t x=w[i-15],y=w[i-2];w[i]=w[i-16]+(sha_rotr(x,7)^sha_rotr(x,18)^(x>>3))+w[i-7]+(sha_rotr(y,17)^sha_rotr(y,19)^(y>>10));}
    a=s->h[0];bb=s->h[1];c=s->h[2];d=s->h[3];e=s->h[4];f=s->h[5];g=s->h[6];h=s->h[7];
    for(i=0;i<64;i++){t1=h+(sha_rotr(e,6)^sha_rotr(e,11)^sha_rotr(e,25))+((e&f)^(~e&g))+sha_k[i]+w[i];t2=(sha_rotr(a,2)^sha_rotr(a,13)^sha_rotr(a,22))+((a&bb)^(a&c)^(bb&c));h=g;g=f;f=e;e=d+t1;d=c;c=bb;bb=a;a=t1+t2;}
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

static size_t curl_file_callback(char *ptr,size_t size,size_t count,void *userdata)
{
    CurlFileSink *sink=(CurlFileSink *)userdata;
    size_t bytes=size*count;
    if(sink->headers && sink->headers->status!=200)return bytes;
    if(sink->total>sink->expected || bytes>sink->expected-sink->total)return 0;
    if(sceIoWrite(sink->fd,ptr,(int)bytes)!=(int)bytes){sink->failed=1;return 0;}
    sha_update(sink->sha,(const unsigned char *)ptr,(unsigned)bytes);
    sink->total+=(unsigned long)bytes;
    if(sink->progress && sink->expected)
        *sink->progress=(int)((sink->total*100UL)/sink->expected);
    return bytes;
}

static int curl_configure(CURL *easy,CurlHeaders *headers,
                          curl_write_callback writer,void *sink,
                          struct curl_slist *request_headers,long timeout_ms)
{
    if(curl_easy_setopt(easy,CURLOPT_SSL_VERIFYPEER,1L)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_SSL_VERIFYHOST,2L)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_CAPATH,NULL)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_CAINFO_BLOB,&g_ca_blob)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_PROTOCOLS_STR,"https")!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_FOLLOWLOCATION,0L)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_MAXREDIRS,0L)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_NOSIGNAL,1L)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_CONNECTTIMEOUT_MS,20000L)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_TIMEOUT_MS,timeout_ms)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_LOW_SPEED_LIMIT,1L)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_LOW_SPEED_TIME,30L)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_HTTP_VERSION,CURL_HTTP_VERSION_1_1)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_USERAGENT,"AmongUsPSP-OTA/1.0")!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_HEADERFUNCTION,curl_header_callback)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_HEADERDATA,headers)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_WRITEFUNCTION,writer)!=CURLE_OK ||
       curl_easy_setopt(easy,CURLOPT_WRITEDATA,sink)!=CURLE_OK)
        return 0;
    if(request_headers && curl_easy_setopt(easy,CURLOPT_HTTPHEADER,request_headers)!=CURLE_OK)
        return 0;
    return 1;
}

static int curl_perform_redirects(const char *url,curl_write_callback writer,
                                  void *sink,CurlHeaders *headers,
                                  struct curl_slist *request_headers,
                                  long timeout_ms)
{
    char current[1024];
    CURL *easy;
    int hop;
    if(!url_host_allowed(url)||strlen(url)>=sizeof(current))return 0;
    strcpy(current,url);
    easy=curl_easy_init();
    if(!easy)return 0;
    for(hop=0;hop<=OTA_MAX_REDIRECTS;hop++){
        CURLcode code;
        long status=0;
        memset(headers,0,sizeof(*headers));
        curl_easy_reset(easy);
        if(!curl_configure(easy,headers,writer,sink,request_headers,timeout_ms) ||
           curl_easy_setopt(easy,CURLOPT_URL,current)!=CURLE_OK)
            break;
        code=curl_easy_perform(easy);
        (void)curl_easy_getinfo(easy,CURLINFO_RESPONSE_CODE,&status);
        if(code!=CURLE_OK)break;
        if(status==200 || status==404){curl_easy_cleanup(easy);return 1;}
        if(status<300 || status>=400 || !headers->location[0] ||
           !url_host_allowed(headers->location) || hop==OTA_MAX_REDIRECTS)
            break;
        strncpy(current,headers->location,sizeof(current)-1);
        current[sizeof(current)-1]=0;
    }
    curl_easy_cleanup(easy);
    return 0;
}

static int http_get_memory(const char *url,char *out,unsigned capacity,
                           unsigned *received,struct curl_slist *headers)
{
    CurlMemorySink sink;
    CurlHeaders response_headers;
    memset(&sink,0,sizeof(sink));
    memset(&response_headers,0,sizeof(response_headers));
    sink.data=out;sink.capacity=capacity-1;sink.headers=&response_headers;
    if(!curl_perform_redirects(url,curl_memory_callback,&sink,&response_headers,headers,45000L))
        return 0;
    out[sink.used]=0;*received=(unsigned)sink.used;return 1;
}

static int http_download_file(const char *url,CurlFileSink *sink,
                              Sha256 *sha,struct curl_slist *headers)
{
    return curl_perform_redirects(url,curl_file_callback,sink,sink->headers,headers,180000L);
}

static int net_connect(int profile)
{
    int state=0,elapsed=0;
    if(sceWlanGetSwitchState()!=1){
        set_status(OTA_STATUS_ERROR,"Active le commutateur WLAN de la PSP.");
        return 0;
    }
    set_status(OTA_STATUS_CONNECTING,"Chargement du reseau et du TLS...");
    if(!g_modules_loaded){
        if(sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON)<0 ||
           sceUtilityLoadNetModule(PSP_NET_MODULE_INET)<0){
            set_status(OTA_STATUS_ERROR,"Modules reseau PSP indisponibles.");
            return 0;
        }
        g_modules_loaded=1;
    }
    if(!g_net_ready){
        if(sceNetInit(128*1024,0x20,0x1000,0x20,0x1000)<0 ||
           sceNetInetInit()<0){
            set_status(OTA_STATUS_ERROR,"Initialisation du reseau PSP impossible.");
            return 0;
        }
        g_net_ready=1;
    }
    if(!g_apctl_ready){
        if(sceNetApctlInit(0x8000,0x10)<0){
            set_status(OTA_STATUS_ERROR,"APCTL indisponible.");
            return 0;
        }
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
            set_status(OTA_STATUS_ERROR,"Profil Wi-Fi refuse. Verifie son numero.");
            return 0;
        }
    }
    while(elapsed<90000){
        if(sceNetApctlGetState(&state)<0)return 0;
        if(state==PSP_NET_APCTL_STATE_GOT_IP){g_connected_profile=profile;return 1;}
        sceKernelDelayThread(250000);elapsed+=250;
    }
    set_status(OTA_STATUS_ERROR,"Delai Wi-Fi depasse. Verifie le profil.");
    return 0;
}

static int curl_initialize(void)
{
    if(!load_ca_bundle())return 0;
    if(!g_curl_ready){
        set_status(OTA_STATUS_CONNECTING,"Preparation de la securite TLS...");
        if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK){
            set_status(OTA_STATUS_ERROR,"Source aleatoire securisee indisponible.");
            return 0;
        }
        g_curl_ready=1;
    }
    return 1;
}

static int check_release(void)
{
    static char json[OTA_JSON_MAX];
    unsigned received=0;
    struct curl_slist *headers=NULL;
    headers=curl_slist_append(headers,"Accept: application/vnd.github+json");
    headers=curl_slist_append(headers,"X-GitHub-Api-Version: 2022-11-28");
    if(!http_get_memory(OTA_RELEASE_API,json,sizeof(json),&received,headers)){
        if(headers)curl_slist_free_all(headers);
        set_status(OTA_STATUS_ERROR,"GitHub inaccessible en HTTPS/TLS.");
        return 0;
    }
    if(headers)curl_slist_free_all(headers);
    if(!json_string_value(json,json+received,"tag_name",g_version,sizeof(g_version))){
        set_status(OTA_STATUS_ERROR,"Aucune Release publiee ou reponse invalide.");
        return 0;
    }
    if(!version_is_newer(g_version,AMONGUS_VERSION)){
        set_status(OTA_STATUS_UP_TO_DATE,"Among Us PSP est deja a jour.");
        return 1;
    }
    if(!find_asset(json,OTA_GAME_ASSET,&g_game_asset)||
       !find_asset(json,OTA_HASH_ASSET,&g_hash_asset)){
        set_status(OTA_STATUS_ERROR,"Release incomplete: EBOOT ou SHA-256 absent.");
        return 0;
    }
    if(g_game_asset.size<4096||g_game_asset.size>8UL*1024UL*1024UL||
       g_hash_asset.size==0||g_hash_asset.size>256){
        set_status(OTA_STATUS_ERROR,"Taille des fichiers de Release refusee.");
        return 0;
    }
    g_release_available=1;
    set_status(OTA_STATUS_AVAILABLE,"Mise a jour disponible. X pour installer.");
    return 1;
}

static int read_expected_hash(char *out)
{
    char data[256];
    unsigned got=0, i=0, n=0;
    if (!http_get_memory(g_hash_asset.url,data,sizeof(data),&got,NULL))
        return 0;
    while (i < got && (data[i]==' ' || data[i]=='\\t' ||
                       data[i]=='\\r' || data[i]=='\\n')) ++i;
    while (i < got && n < 64) {
        char ch=data[i++];
        if (!((ch>='0'&&ch<='9') || (ch>='a'&&ch<='f') ||
              (ch>='A'&&ch<='F'))) return 0;
        out[n++]=ch;
    }
    if (n != 64) return 0;
    if (i < got && data[i] != ' ' && data[i] != '\\t' &&
        data[i] != '\\r' && data[i] != '\\n') return 0;
    out[64]=0;
    return 1;
}

static int download_game_file(const char *expected_hash)
{
    int ret=0;
    SceUID fd=-1;
    unsigned char digest[32];
    char actual[65];
    struct curl_slist *headers=NULL;
    struct {
        CurlFileSink sink;
        CurlHeaders headers;
        Sha256 sha;
    } state;
    memset(&state,0,sizeof(state));
    state.sink.fd=-1;
    state.sink.expected=g_game_asset.size;
    state.sink.progress=&g_progress;
    state.sink.headers=&state.headers;
    state.sink.sha=&state.sha;
    fd=sceIoOpen(g_temp_path,PSP_O_WRONLY|PSP_O_CREAT|PSP_O_TRUNC,0777);
    if(fd<0){set_status(OTA_STATUS_ERROR,"Impossible de creer le fichier temporaire.");return 0;}
    state.sink.fd=fd;
    sha_init(&state.sha);
    g_progress=0;
    if(!http_download_file(g_game_asset.url,&state.sink,&state.sha,headers)||
       state.sink.failed||state.sink.total!=g_game_asset.size)
        goto done;
    sceIoClose(fd);fd=-1;
    set_status(OTA_STATUS_VERIFYING,"Verification SHA-256...");
    sha_final(&state.sha,digest);sha_hex(digest,actual);
    {
        int i;
        for(i=0;i<64;i++){
            char a=actual[i],b=expected_hash[i];
            if(a>='A'&&a<='F')a=(char)(a+32);
            if(b>='A'&&b<='F')b=(char)(b+32);
            if(a!=b)goto done;
        }
    }
    {
        char target[128];
        snprintf(target,sizeof(target),OTA_ROOT "/slot-%c/EBOOT.PBP",g_target_slot?'b':'a');
        sceIoRemove(target);
        if(sceIoRename(g_temp_path,target)<0)goto done;
    }
    if(!ota_boot_begin_trial(g_target_slot))goto done;
    ret=1;
done:
    if(fd>=0)sceIoClose(fd);
    if(headers)curl_slist_free_all(headers);
    if(!ret && g_temp_path[0])sceIoRemove(g_temp_path);
    return ret;
}

static int update_thread(SceSize args,void *argp)
{
    int install=argp?*(int *)argp:0,ok=0;
    (void)args;
    if(!net_connect(g_profile))goto finish;
    if(!curl_initialize())goto finish;
    if(!install){
        set_status(OTA_STATUS_CHECKING,"Recherche de la derniere Release...");
        ok=check_release();
        goto finish;
    }
    if(!g_release_available){
        set_status(OTA_STATUS_ERROR,"Aucune mise a jour prete.");
        goto finish;
    }
    set_status(OTA_STATUS_DOWNLOADING,"Telechargement de la mise a jour...");
    {
        char expected[65];
        if(!read_expected_hash(expected)){
            set_status(OTA_STATUS_ERROR,"Fichier SHA-256 introuvable.");
            goto finish;
        }
        if(!download_game_file(expected)){
            set_status(OTA_STATUS_ERROR,"Telechargement ou verification echoue.");
            goto finish;
        }
    }
    set_status(OTA_STATUS_READY_REBOOT,"Installation prete. START pour redemarrer.");
    ok=1;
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
    th=sceKernelCreateThread("AmongUsOTA",update_thread,0x18,0x20000,PSP_THREAD_ATTR_USER,NULL);
    if(th<0){g_thread_busy=0;set_status(OTA_STATUS_ERROR,"Creation du thread OTA impossible.");return 0;}
    if(sceKernelStartThread(th,sizeof(install),&install)<0){
        g_thread_busy=0;set_status(OTA_STATUS_ERROR,"Demarrage du thread OTA impossible.");return 0;
    }
    return 1;
}

int ota_update_start_check(int profile)
{
    if(g_thread_busy || profile < 1 || profile > 10)return 0;
    g_profile=profile;
    g_version[0]=0;g_release_available=0;
    memset(&g_game_asset,0,sizeof(g_game_asset));
    memset(&g_hash_asset,0,sizeof(g_hash_asset));
    if(!g_entropy_configured){
        /* Tilefinch's entropy owner must be configured on the game thread,
           before the OTA worker can enter DNS or TLS. */
        psp_entropy_configure(OTA_ENTROPY_FILE,PSP_ENTROPY_REQUIRE_CREDIT,NULL);
        g_entropy_configured=1;
    }
    set_status(OTA_STATUS_CONNECTING,"Preparation de la connexion...");
    return start_thread(0);
}

int ota_update_start_install(void)
{
    if(g_thread_busy||g_status!=OTA_STATUS_AVAILABLE||!g_release_available)return 0;
    g_target_slot=ota_boot_active_slot()==0?1:0;
    snprintf(g_temp_path,sizeof(g_temp_path),OTA_ROOT "/slot-%c/EBOOT.PBP.download",g_target_slot?'b':'a');
    set_status(OTA_STATUS_DOWNLOADING,"Preparation du telechargement...");
    return start_thread(1);
}

int ota_update_reboot_to_launcher(void)
{
    const char *path=OTA_ROOT "/EBOOT.PBP";
    struct SceKernelLoadExecVSHParam cfw_param;
    SceKernelLoadExecParam param;

    /* Prefer the CFW VSH handoff for Memory Stick EBOOTs. */
    memset(&cfw_param,0,sizeof(cfw_param));
    cfw_param.size=sizeof(cfw_param);
    cfw_param.args=(SceSize)(strlen(path)+1);
    cfw_param.argp=(void *)path;
    cfw_param.key="game";
    cfw_param.unk5=0x10000;
    if(sctrlKernelLoadExecVSHMs2)
        return sctrlKernelLoadExecVSHMs2(path,&cfw_param);

    memset(&param,0,sizeof(param));
    param.size=sizeof(param);
    param.args=(SceSize)(strlen(path)+1);
    param.argp=(void *)path;
    return sceKernelLoadExec(path,&param);
}
