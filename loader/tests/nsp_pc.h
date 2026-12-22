#pragma once
#include <stdint.h>
#include <stdarg.h>
#include <stdbool.h>
#include "../runtime/nupparts.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int64_t s64;
#ifndef S_ISDIR
#define S_ISDIR(m) (((m)&S_IFMT)==S_IFDIR)
#endif
static void nx2_log(const char *f, ...) { // %x takes u64, %u u64
    va_list a; va_start(a,f);
    for(;*f;f++){ if(*f!='%'){putchar(*f);continue;} f++; if(*f=='s')printf("%s",va_arg(a,const char*)); else if(*f=='u')printf("%llu",(unsigned long long)va_arg(a,u64)); else if(*f=='x')printf("%llx",(unsigned long long)va_arg(a,u64)); else if(*f=='0'){ while(*f!='x')f++; printf("%016llx",(unsigned long long)va_arg(a,u64)); } else putchar(*f);} va_end(a); }
static void *nx2_big_alloc(u64 n,int low){(void)low;return malloc(n);}
static void nx2_big_free(void*p){free(p);}
typedef struct { FILE *f[NUP_PARTS_MAX]; u64 each[NUP_PARTS_MAX], size; int n; } PcFile;  // (a file, or its parts: nupparts.h)
static void pc_close(PcFile *p) { for (int k = 0; k < p->n; k++) fclose(p->f[k]); p->n = 0; }
static int pc_open(PcFile *p, const char *path) {
    static NupPart found[NUP_PARTS_MAX];
    const int count = nup_parts_find(path, found, NUP_PARTS_MAX);
    p->n = 0, p->size = 0;
    for (int k = 0; k < count; k++) {
        if (!(p->f[k] = fopen(found[k].path, "rb"))) return pc_close(p), -1;
        p->each[k] = found[k].size, p->size += found[k].size, p->n++;
    }
    return p->n ? 0 : -1;
}
static u32 pc_read(PcFile *p, u64 at, void *to, u64 n) {
    char *o = (char *)to;
    for (int k = 0; k < p->n && n; at -= at < p->each[k] ? at : p->each[k], k++) {
        if (at >= p->each[k]) continue;
        const u64 take = n < p->each[k] - at ? n : p->each[k] - at;
        fseeko(p->f[k], at, SEEK_SET);
        if (fread(o, 1, take, p->f[k]) != take) return 1;
        o += take, n -= take, at += take;
    }
    return n != 0;
}
static int nx2_remote_named(const char*p){(void)p;return 0;}
static int nx2_remote_open(const char*p,u64*s){(void)p;(void)s;return -1;}
static u32 nx2_remote_read(int f,u64 a,void*t,u64 n){return 1;}
static int nx2_remote_list(const char*p,void(*e)(const char*,int,u64,void*),void*c){return -1;}
static const char*nx2_remote_card_home(void){return "";}
// AES-128, small
static u8 SB[256],IS[256]; static int aes_ready;
static u8 xt(u8 a){return (u8)(a<<1^(a>>7)*0x1b);} static u8 mu(u8 a,u8 b){u8 r=0;while(b){if(b&1)r^=a;a=xt(a);b>>=1;}return r;}
static u32 Te[256]; static u8 M9[256],Mb[256],Md[256],Me[256];
static void aes_init(void){ if(aes_ready)return; u8 p=1,q=1; do{ p=p^(u8)(p<<1)^((p&0x80)?0x1b:0); q^=q<<1;q^=q<<2;q^=q<<4; if(q&0x80)q^=9; u8 x=q^(u8)(q<<1|q>>7)^(u8)(q<<2|q>>6)^(u8)(q<<3|q>>5)^(u8)(q<<4|q>>4); SB[p]=x^0x63; }while(p!=1); SB[0]=0x63; for(int i=0;i<256;i++){IS[SB[i]]=i;M9[i]=mu(i,9);Mb[i]=mu(i,11);Md[i]=mu(i,13);Me[i]=mu(i,14);} for(int i=0;i<256;i++){u8 s=SB[i];Te[i]=xt(s)|s<<8|s<<16|(u32)(xt(s)^s)<<24;} aes_ready=1;}
typedef struct{u8 k[11][16];}Aes128Context;
static void aes128ContextCreate(Aes128Context*c,const void*key,bool e){(void)e;aes_init();memcpy(c->k[0],key,16);u8 rc=1;for(int r=1;r<11;r++){u8*p=c->k[r-1],*n=c->k[r];n[0]=p[0]^SB[p[13]]^rc;n[1]=p[1]^SB[p[14]];n[2]=p[2]^SB[p[15]];n[3]=p[3]^SB[p[12]];for(int i=4;i<16;i++)n[i]=p[i]^n[i-4];rc=xt(rc);}}
static void aes_enc(const Aes128Context*c,u8*o,const u8*in){u8 s[16];for(int i=0;i<16;i++)s[i]=in[i]^c->k[0][i];for(int r=1;r<10;r++){u32 w[4];for(int j=0;j<4;j++){u32 a=Te[s[j*4]],b=Te[s[(j*4+5)&15]],d=Te[s[(j*4+10)&15]],e=Te[s[(j*4+15)&15]],k;memcpy(&k,c->k[r]+j*4,4);w[j]=a^(b<<8|b>>24)^(d<<16|d>>16)^(e<<24|e>>8)^k;}memcpy(s,w,16);}for(int i=0;i<16;i++)o[i]=SB[s[(i+(i&3)*4)&15]]^c->k[10][i];}
static void aes128DecryptBlock(const Aes128Context*c,void*o_,const void*in){u8 s[16],t[16];memcpy(s,in,16);for(int i=0;i<16;i++)s[i]^=c->k[10][i];for(int r=9;r>=0;r--){for(int i=0;i<16;i++)t[(i+(i&3)*4)&15]=IS[s[i]];for(int i=0;i<16;i++)t[i]^=c->k[r][i];if(r){for(int j=0;j<4;j++){u8*a=t+j*4;s[j*4]=Me[a[0]]^Mb[a[1]]^Md[a[2]]^M9[a[3]];s[j*4+1]=M9[a[0]]^Me[a[1]]^Mb[a[2]]^Md[a[3]];s[j*4+2]=Md[a[0]]^M9[a[1]]^Me[a[2]]^Mb[a[3]];s[j*4+3]=Mb[a[0]]^Md[a[1]]^M9[a[2]]^Me[a[3]];}}else memcpy(s,t,16);}memcpy(o_,s,16);}
typedef struct{Aes128Context a,b;u8 tw[16];}Aes128XtsContext;
static void aes128XtsContextCreate(Aes128XtsContext*x,const void*k,const void*t,bool e){aes128ContextCreate(&x->a,k,e);aes128ContextCreate(&x->b,t,1);}
static void aes128XtsContextResetSector(Aes128XtsContext*x,u64 s,bool nin){(void)nin;u8 t[16]={0};for(int i=0;i<8;i++)t[15-i]=(u8)(s>>(8*i));aes_enc(&x->b,x->tw,t);}
static void aes128XtsDecrypt(Aes128XtsContext*x,void*o,const void*in,size_t n){u8*q=o;const u8*p=in;for(size_t i=0;i<n;i+=16){u8 b[16];for(int j=0;j<16;j++)b[j]=p[i+j]^x->tw[j];aes128DecryptBlock(&x->a,b,b);for(int j=0;j<16;j++)q[i+j]=b[j]^x->tw[j];u8 c=0;for(int j=0;j<16;j++){u8 n2=x->tw[j]>>7;x->tw[j]=(u8)(x->tw[j]<<1|c);c=n2;}if(c)x->tw[0]^=0x87;}}
typedef struct{Aes128Context a;u8 c[16];}Aes128CtrContext;
static void aes128CtrContextCreate(Aes128CtrContext*c,const void*k,const void*ctr){aes128ContextCreate(&c->a,k,1);memcpy(c->c,ctr,16);}
static void aes128CtrCrypt(Aes128CtrContext*c,void*o,const void*in,size_t n){u8*q=o;const u8*p=in;for(size_t i=0;i<n;i+=16){u8 b[16];aes_enc(&c->a,b,c->c);for(size_t j=0;j<16&&i+j<n;j++)q[i+j]=p[i+j]^b[j];for(int j=15;j>=0&&!++c->c[j];j--);}}
static int nx2_remote_start(const char*p){(void)p;return 0;}
