/* dxmenu: 0xSper interactive coder menu for the BMW CIC HIGH (F30), drawn over HmiMain.
 *
 * Reuses the proven gf/lmgr display recipe from dxcoder.c (originally aapsplash.c,
 * josemalm32, PolyForm Noncommercial 1.0.0) and reads the iDrive knob from HmiMain
 * memory through /proc/<pid>/as, READ-ONLY. Object layout measured with dxknob_probe on
 * the real 1123S HmiMain driven by a virtual controller (see knob/KNOB-RE-NOTES.md).
 *
 * FLOW: 6 coding options + APPLY + RESTORE ORIGINAL + optional package actions + CANCEL.
 *   TURN = navigate, PUSH = toggle / choose. APPLY and RESTORE open a confirmation page
 *   whose default is NO; nothing reaches the EEPROM without that second push.
 *   Then "WRITING..." while remotehmi_writer runs, then a result screen chosen from its
 *   exit code. Exit code 5 (INCOHERENT) -> red alarm that never closes by itself; a push
 *   on it runs the recovery (revert). CANCEL / inactivity -> screen handed back to HmiMain.
 *
 * SECURITY:
 *  - /proc/<pid>/as is only ever opened O_RDONLY, and only plain writable RAM is scanned
 *    (never device registers): HmiMain cannot be altered.
 *  - APPLY runs the writer WITHOUT --arm: it stays gated by CFW/fsprobe_write.marker.
 *  - RESTORE passes --arm: the writer's revert only puts back the known original bytes,
 *    and must stay possible in the car after the marker has been consumed.
 *  - The coding set is one combination (all ON); the writer re-signs it on the stick
 *    (write-signed) after a green verdict. A selection that is not that combination is
 *    refused instead of being silently ignored.
 *
 * Env: DXMENU_LOG(/fs/usb0)  CIC_USB_DIR(stick dir, for the writer)
 *      DXMENU_CARPLAY=1: standard installation via exit 16, removal via 14.
 *      DXMENU_DIRECT_INSTALL=0 opts into the legacy cycle prompt.
 *      DXMENU_HUD=1: offer HUD test only for an eligible CarPlay installation.
 *      DXMENU_ANDROID_AUTO=1: launcher reports a complete package, not compatibility.
 *      DXMENU_BOTH=1: offer both eligible packages together, without HUD.
 *      Coding never requests installation. The menu itself never touches CarPlay files.
 * Usage: dxmenu [cid=300] [timeout_s=180]
 *        dxmenu --status failed|not-started|unknown|aa-installed (display only, 7s)
 *        Invalid status arguments exit 2 without opening the menu.
 * Exit: 0 nothing applied, 1 display unavailable, 10 coding written, 11 original restored,
 *       12 already coded, 13 write not done, failed or unverified, 14 removal requested,
 *       15 incoherent state, 16 CarPlay requested after explicit confirmation,
 *       17 Android Auto requested after separate confirmation,
 *       18 experimental CarPlay HUD requested after both CarPlay confirmations,
 *       19 standard CarPlay and Android Auto requested after both confirmations
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <sched.h>
#include <pthread.h>
#include <process.h>
#include <dirent.h>
#include <devctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/procfs.h>
#include <sys/mman.h>
#include <sys/wait.h>

/* ===================== gf / lmgr (identical to dxcoder.c) ===================== */
typedef unsigned gf_sid_t;
typedef unsigned gf_color_t;
typedef struct _gf_dev *gf_dev_t;
typedef struct _gf_display *gf_display_t;
typedef struct _gf_surface *gf_surface_t;
typedef struct _gf_context *gf_context_t;
#pragma pack(1)
typedef struct { unsigned ndisplays, flags; const char *description; unsigned vendor_id, device_id;
                 int index; long reserved[3]; } gf_dev_info_t;
typedef struct { unsigned nlayers, main_layer_index; unsigned short xres, yres; unsigned format;
                 int refresh; long reserved[6]; } gf_display_info_t;
typedef struct { gf_sid_t sid; int w, h; unsigned format, stride; unsigned char *vaddr;
                 unsigned long long paddr; int ncolors; void *colors; unsigned flags;
                 long reserved[6]; } gf_surface_info_t;
#pragma pack()
#define GF_ERR_OK 0
#define GF_DEVICE_INDEX(n) ((const char *)(n))
extern int gf_dev_attach(gf_dev_t *, const char *, gf_dev_info_t *);
extern int gf_display_attach(gf_display_t *, gf_dev_t, unsigned, gf_display_info_t *);
extern int gf_surface_attach_by_sid(gf_surface_t *, gf_dev_t, gf_sid_t);
extern void gf_surface_free(gf_surface_t);
extern gf_surface_info_t *gf_surface_get_info(gf_surface_t, gf_surface_info_t *);
extern int gf_context_create(gf_context_t *);
extern int gf_context_set_surface(gf_context_t, gf_surface_t);
extern gf_color_t gf_context_set_fgcolor(gf_context_t, gf_color_t);
extern int gf_draw_begin(gf_context_t);
extern void gf_draw_end(gf_context_t);
extern int gf_draw_rect(gf_context_t, int, int, int, int);
extern int gf_draw_flush(gf_context_t);
extern int lmgrComponentConnect(void);
extern int lmgrComponentDisconnect(void);
extern int lmgrRegisterDisplayable(int cid, int w, int h, int flags);
extern int lmgrUnregisterDisplayable(int cid);
extern int lmgrGetVfb(int cid, int out[3]);
extern int lmgrUpdateVfb(int cid);
extern int lmgrShowDisplayables(int *cids, int n, int display);
#define HMI_CID 256

/* ===================== coding (read-only, display) ===================== */
#define HMI_DEV  "/dev/eeprom/Coding/Cod_Master/HMI"
#define HMI_SIZE 120
#define NOPT 6
static const struct { int byte; unsigned char mask; const char *name; } FEAT[NOPT] = {
    { 19, 0x38, "REMOTE_HMI"      },
    { 19, 0x80, "A4A"             },
    { 56, 0x04, "A4A_REMOTE_APPS" },
    { 49, 0x08, "TERMINAL_UI"     },
    { 56, 0x40, "CONNECTED_DRIVE" },
    {  3, 0x40, "SVS"             },
};

/* Resolve input separately from the PSdzData coding catalogue. */
#include "hmi_dynamic.h"
#include "cic_capabilities.h"
#include "verdict.h"
static const struct hmi_profile *g_prof;
static char g_hmiver[48];                  /* build string found in HmiMain, for log + UI */
static volatile int g_unsupported;         /* 1 = HmiMain found but its build is not supported */
static unsigned char g_hmi[HMI_SIZE];      /* full HMI block, read-only */
static unsigned char g_sig[132];           /* Signature header block, read-only */
static unsigned char g_cafid[8];           /* CAF_ID header block, read-only */
static int g_verdict = -1;                 /* enum verdict, -1 = not computed yet */
static char g_vreason[160];                /* verdict reason, shown on the menu */

/* ===================== colors / 5x7 font (from dxcoder) ===================== */
#define C_BG 0x101418
#define C_FG 0xf0f4f8
#define C_DIM 0x8a96a3
#define C_OK 0x2f8f4e
#define C_WARN 0xd2a23c
#define C_ALARM 0xff2020
#define C_SEL 0x24415f
#define C_BARBG 0x2a3038
#define C_ACCENT 0x3f9e5e
static const char kChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:-%/()_>!";
static const unsigned char kGlyph[][7] = {
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},{17,17,25,21,19,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{31,2,4,2,1,17,14},
    {2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14},{14,17,17,15,1,2,12},
    {0,0,0,0,0,12,12},{0,0,0,0,12,4,8},{0,12,12,0,12,12,0},{0,0,0,31,0,0,0},
    {24,25,2,4,8,19,3},{1,1,2,4,8,16,16},{2,4,8,8,8,4,2},{8,4,2,2,2,4,8},
    {0,0,0,0,0,0,31},{8,4,2,1,2,4,8},{4,4,4,4,4,0,4}};

static gf_context_t g_ctx;
static int g_draw_failed;
#define MAXB 4
static gf_surface_t g_sf[MAXB]; static gf_context_t g_cx[MAXB];
static int g_sid[MAXB], g_w[MAXB], g_h[MAXB], g_n;
/* monotonic seconds: the car sets the wall clock while we run */
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; }

/* the log is kept in RAM while the menu runs: a write to the stick can block for seconds.
 * log_save() appends what is new to <stick>/DXMENU.TXT. */
#define RAMLOG "/tmp/DXMENU.LOG"
static FILE *g_log; static char g_logpath[320]; static long g_saved;
#define L(f,...) do{ if(g_log){ fprintf(g_log,"%.2f " f,now(),##__VA_ARGS__); fflush(g_log);} }while(0)
static void log_save(void){
    char b[1024]; size_t n; FILE*in,*out; if(!g_log) return;
    if(!(in=fopen(RAMLOG,"r"))) return;
    if((out=fopen(g_logpath,"a"))){ fseek(in,g_saved,SEEK_SET);
        while((n=fread(b,1,sizeof b,in))>0){ fwrite(b,1,n,out); g_saved+=n; } fclose(out); }
    fclose(in);
}

static void collect(gf_dev_t dev, const int vfb[3], int w, int h) {
    /* Only the first word is our surface. Other words can alias the BMW
     * framebuffer or glyph cache. A flip returns the next SID in vfb[0]. */
    int sid=vfb[0];
    if(sid<0 || g_n>=MAXB) return;
    for(int i=0;i<g_n;i++) if(g_sid[i]==sid) return;
    gf_surface_t sf=0;
    if(gf_surface_attach_by_sid(&sf,dev,(gf_sid_t)sid)!=GF_ERR_OK) return;
    gf_surface_info_t si; memset(&si,0,sizeof si); gf_surface_get_info(sf,&si);
    if(si.w!=w || si.h!=h){ gf_surface_free(sf); return; }
    gf_context_t cx;
    if(gf_context_create(&cx)!=GF_ERR_OK){ gf_surface_free(sf); return; }
    if(gf_context_set_surface(cx,sf)!=GF_ERR_OK){ gf_surface_free(sf); return; }
    g_sf[g_n]=sf; g_cx[g_n]=cx; g_sid[g_n]=sid; g_w[g_n]=si.w; g_h[g_n]=si.h; g_n++;
}
static void rect(int x,int y,int w,int h,gf_color_t c){
    if(w<=0||h<=0) return; gf_context_set_fgcolor(g_ctx,c);
    if(gf_draw_rect(g_ctx,x,y,x+w-1,y+h-1)!=GF_ERR_OK) g_draw_failed=1;
}
static int text_w(const char*s,int sc){ return (int)strlen(s)*6*sc-sc; }
static void text(int x,int y,const char*s,int sc,gf_color_t c){
    gf_context_set_fgcolor(g_ctx,c);
    for(;*s;++s,x+=6*sc){
        int ch=*s>='a'&&*s<='z'?*s-32:*s;
        const char*p=ch==' '?0:strchr(kChars,ch); if(!p) continue;
        const unsigned char*g=kGlyph[p-kChars];
        for(int r=0;r<7;++r) for(int col=0;col<5;++col) if(g[r]&(16>>col)){
            int e=col; while(e<4&&(g[r]&(16>>(e+1)))) e++;      /* one rect per run of pixels */
            if(gf_draw_rect(g_ctx,x+col*sc,y+r*sc,x+e*sc+sc-1,y+r*sc+sc-1)!=GF_ERR_OK) g_draw_failed=1;
            col=e; }
    }
}
static void ctext(int w,int y,const char*s,int sc,gf_color_t c){ text((w-text_w(s,sc))/2,y,s,sc,c); }

/* ===================== knob via /proc/<pid>/as (O_RDONLY) ===================== */
static int proc_name(int pid,char*path,int sz){
    char p[64]; int fd,r; struct{ procfs_debuginfo info; char buff[512]; } di;
    snprintf(p,sizeof p,"/proc/%d/as",pid); fd=open(p,O_RDONLY); if(fd<0) return -1;
    memset(&di,0,sizeof di); di.info.vaddr=0;
    r=devctl(fd,DCMD_PROC_MAPDEBUG_BASE,&di,sizeof di,NULL); close(fd);
    if(r!=EOK){ errno=r; return -1; }
    strncpy(path,di.info.path,sz-1); path[sz-1]=0; return 0;
}
static int find_proc(const char *name){
    DIR*d; struct dirent*de; int pid=-1; char path[512];
    d=opendir("/proc"); if(!d) return -1;
    while((de=readdir(d))){ int q;
        if(de->d_name[0]<'0'||de->d_name[0]>'9') continue; q=atoi(de->d_name); if(q<=0) continue;
        if(proc_name(q,path,sizeof path)!=0) continue;
        if(q!=getpid() && strstr(path,name)){ pid=q; break; } }
    closedir(d); return pid;
}
static int g_fd_ro=-1;
static pthread_mutex_t stop_mx=PTHREAD_MUTEX_INITIALIZER;
static int stop_requested;
static int knob_stopping(void){
    pthread_mutex_lock(&stop_mx);
    int stop=stop_requested;
    pthread_mutex_unlock(&stop_mx);
    return stop;
}
#define MAXK 4
static off_t g_rot[MAXK], g_psh[MAXK]; static int g_nrot, g_npsh;
static unsigned g_pos[MAXK], g_cnt[MAXK]; static int g_down[MAXK];
enum { CCS_COMPACT=0x94, CCS_EXTENDED=0x1cc };
static unsigned g_rot_room[MAXK],g_psh_room[MAXK];
static int candidate_overflow;
static struct hmi_profile preview_profile;
/* The two members must belong to one coherent layout. Do not mix an
 * encoder from one instance with a push button from another. */
static int pair_ccs(void){
    int r,p,ri=-1,pi=-1;
    unsigned gap=0;
    if(candidate_overflow) return 0;
    for(r=0;r<g_nrot;r++) for(p=0;p<g_npsh;p++){
        if(g_psh[p]<=g_rot[r]) continue;
        unsigned long span=(unsigned long)g_psh[p]-(unsigned long)g_rot[r];
        if(span!=CCS_COMPACT && span!=CCS_EXTENDED) continue;
        /* State begins 16 bytes before the end of the rotary member.
         * Both complete samples must be inside the scanned RAM region. */
        if(g_rot_room[r]<span+span+4 || g_psh_room[p]<span+4) continue;
        if(ri>=0) return 0;
        ri=r; pi=p; gap=(unsigned)span;
    }
    if(ri<0) return 0;
    if(gap==CCS_EXTENDED){
        preview_profile=*g_prof;
        preview_profile.rot_state=preview_profile.psh_state=gap-16;
        preview_profile.tag="extended-preview";
        g_prof=&preview_profile;
    }
    g_rot[0]=g_rot[ri]; g_psh[0]=g_psh[pi]; g_nrot=g_npsh=1;
    return 1;
}
static int g_release_polls;

static int rd_mem(off_t va, void *out, int n){
    return lseek(g_fd_ro,va,SEEK_SET)!=(off_t)-1 && read(g_fd_ro,out,(size_t)n)==n ? 0 : -1;
}
/* Read identity and state together. A freed object may still be readable. */
static int read_ccs(off_t base,unsigned long vt,unsigned offset,unsigned *out,unsigned bytes){
    unsigned snapshot[CCS_EXTENDED/4+1];
    if(offset<4 || offset>sizeof snapshot || bytes>sizeof snapshot-offset ||
       rd_mem(base,snapshot,offset+bytes) || snapshot[0]!=vt+8) return -1;
    memcpy(out,(unsigned char*)snapshot+offset,bytes);
    return 0;
}
/* *press = the last button message is about the knob push (not MENU, not a tilt) */
static int rd_push(int i,unsigned *cnt,int *press,int *down){
    unsigned v[5];
    if(read_ccs(g_psh[i],g_prof->vt_push,g_prof->psh_state,v,sizeof v)) return -1;
    *cnt=v[0]; *press = v[3]==g_prof->field_press && (v[4]&1);
    if(*press && v[1]>(g_prof==&preview_profile?2u:1u)) return -1;
    *down = *press && v[1]!=0; return 0;
}
/* Only used by the input thread during discovery. */
static procfs_mapinfo *input_maps;
static int input_count;
static int input_read(unsigned va,void *out,unsigned n){
    int i;
    for(i=0;i<input_count;i++){
        const procfs_mapinfo *m=input_maps+i;
        if(!(m->flags&PROT_READ) || (m->flags&(MAP_PHYS|PROT_NOCACHE))) continue;
        if(va>=m->vaddr && n<=m->size && va-m->vaddr<=m->size-n)
            return rd_mem((off_t)va,out,(int)n);
    }
    return -1;
}
static struct hmi_profile live_profile;
static void resolve_input(procfs_mapinfo *maps,int count){
    int i,j;
    input_maps=maps; input_count=count;
    for(i=0;i<count && !knob_stopping();i++){
        if((maps[i].flags&PROT_WRITE) || maps[i].size<52) continue;
        if(!hmi_resolve(input_read,(unsigned)maps[i].vaddr,&live_profile)) continue;
        L("controller source=dynamic-ccs rotary=%08lx push=%08lx\n",
          live_profile.vt_rotary,live_profile.vt_push);
        g_prof=&live_profile;
        for(j=0;j<N_HMI_PROFILES;j++){
            if(HMI_PROFILES[j].vt_rotary==live_profile.vt_rotary &&
               HMI_PROFILES[j].vt_push==live_profile.vt_push) g_prof=&HMI_PROFILES[j];
        }
        break;
    }
    input_maps=NULL; input_count=0;
}
/* Live objects sit in ordinary writable RAM. Never read device mappings (a register read can
 * hang the unit) and skip read-only segments, where the value is only a literal. */
static void scan_objects(int fd,int resolve){
    static unsigned char buf[0x10000];
    procfs_mapinfo *maps; int num=0,got,i; g_nrot=g_npsh=0;
    candidate_overflow=0;
    if(devctl(fd,DCMD_PROC_MAPINFO,NULL,0,&num)!=EOK||num<=0) return;
    if(num>1024) return;
    maps=calloc(num,sizeof*maps); if(!maps) return;
    got=num; if(devctl(fd,DCMD_PROC_MAPINFO,maps,num*sizeof*maps,&got)!=EOK) got=0;
    if(got>num){ free(maps); return; }
    if(resolve) resolve_input(maps,got);
    for(i=0;i<got;i++){
        unsigned long va=(unsigned long)maps[i].vaddr, sz=(unsigned long)maps[i].size, fl=(unsigned long)maps[i].flags, off;
        if(!(fl&PROT_READ)||!(fl&PROT_WRITE)||(fl&(MAP_PHYS|PROT_NOCACHE))) continue;
        for(off=0;off<sz && !knob_stopping();off+=sizeof buf){
            unsigned long want=sz-off<sizeof buf?sz-off:sizeof buf, pos; long rd=0,n;
            if(lseek(fd,(off_t)(va+off),SEEK_SET)==(off_t)-1) break;
            while(rd<(long)want){ n=read(fd,buf+rd,(size_t)(want-rd)); if(n<=0) break; rd+=n; }
            for(pos=0; pos+4<=(unsigned long)rd; pos+=4){
                unsigned wv; memcpy(&wv,buf+pos,4);
                unsigned long remaining=sz-off-pos;
                if(wv==g_prof->vt_rotary+8 && remaining>=g_prof->rot_state+4){
                    if(g_nrot==MAXK){ candidate_overflow=1; continue; }
                    g_rot_room[g_nrot]=remaining; g_rot[g_nrot++]=(off_t)(va+off+pos);
                }
                if(wv==g_prof->vt_push+8 && remaining>=g_prof->psh_state+20){
                    if(g_npsh==MAXK){ candidate_overflow=1; continue; }
                    g_psh_room[g_npsh]=remaining; g_psh[g_npsh++]=(off_t)(va+off+pos);
                }
            }
        }
    }
    free(maps);
}
/* Use measured profiles when the loaded image lacks usable symbols.
 * A newly resolved pair is not a build ID and cannot authorize coding. */
static int sample_knob(int initial,int *turn,int *pushed);
static int knob_init(void){
    char p[64]; int pid=find_proc("HmiMain"), pi, turn, pushed;
    if(g_fd_ro>=0){ close(g_fd_ro); g_fd_ro=-1; }
    g_prof=NULL; g_hmiver[0]=0; g_unsupported=0;
    if(pid<=0) return 0;
    snprintf(p,sizeof p,"/proc/%d/as",pid); g_fd_ro=open(p,O_RDONLY); if(g_fd_ro<0) return 0;
    for(pi=0;pi<N_HMI_PROFILES;pi++){
        g_prof=&HMI_PROFILES[pi];
        scan_objects(g_fd_ro,pi==0);
        if(!pair_ccs()){
            L("CCS no unique pair rotary=%d push=%d overflow=%d\n",g_nrot,g_npsh,candidate_overflow);
            g_nrot=g_npsh=0;
            if(g_prof==&live_profile) break;
            continue;
        }
        if(g_nrot && g_npsh && sample_knob(1,&turn,&pushed)==0){
            if(g_prof==&preview_profile) L("controller layout=extended mode=read-only\n");
            else if(g_prof!=&live_profile) strncpy(g_hmiver,g_prof->tag,sizeof g_hmiver-1);
            break;
        }
    }
    if(!(g_nrot && g_npsh)){ g_prof=NULL; g_unsupported=1;
        L("HmiMain pid=%d: no known build matched -> UNSUPPORTED, nothing will be written\n",pid);
        return 0; }
    g_unsupported=0;
    L("HmiMain pid=%d build=%s rotary=%d@0x%08lx push=%d@0x%08lx\n",
      pid,g_hmiver[0]?g_hmiver:"unknown",g_nrot,(unsigned long)g_rot[0],g_npsh,(unsigned long)g_psh[0]);
    return 1;
}
/* Keep each surviving source with its own history. Never use a stale
 * counter after a missed read, or emit a gesture during discovery. */
static int sample_knob(int initial,int *turn,int *pushed){
    int i,d,press,down=0,nr=0,np=0; unsigned v; *turn=0; *pushed=0;
    for(i=0;i<g_nrot;i++){
        if(read_ccs(g_rot[i],g_prof->vt_rotary,g_prof->rot_state,&v,4)) continue;
        d=(short)(unsigned short)((v>>16)-g_pos[i]);
        if(!initial && d<=20&&d>=-20&&d) *turn=d;
        g_rot[nr]=g_rot[i]; g_pos[nr++]=v>>16;
    }
    for(i=0;i<g_npsh;i++){
        if(rd_push(i,&v,&press,&d)!=0) continue;
        /* down edge, or a short push whose down message fell between two polls */
        if(!initial && !g_down[i] && press && (d || v!=g_cnt[i])) *pushed=1;
        down|=d; g_psh[np]=g_psh[i]; g_down[np]=d; g_cnt[np++]=v;
    }
    if(nr!=g_nrot || np!=g_npsh) L("knob readable: rotary=%d/%d push=%d/%d\n",nr,g_nrot,np,g_npsh);
    g_nrot=nr; g_npsh=np;
    if(!nr || !np){ *turn=*pushed=0; return -1; }
    if(initial){ g_release_polls=down?3:0; return 0; }
    /* Require three quiet polls before rearming, even if a simultaneous
     * turn discards this push. A bouncing release must not confirm YES. */
    if(down || *pushed){
        if(g_release_polls) *pushed=0;
        g_release_polls=3;
    } else if(g_release_polls){
        if(--g_release_polls==0) L("knob released and ready\n");
    }
    return 0;
}
static int knob_poll(int *turn,int *pushed){ return sample_knob(0,turn,pushed); }

/* The knob is read by its own thread: a drawing call can block for seconds while HmiMain, which
 * also reacts to the wheel behind us, holds the graphics. Events are queued in order, with their
 * time, so that a push is never applied to a page that was not on the screen yet. */
struct ev { double t; int turn, push; };
#define NEV 64
static struct ev g_ev[NEV]; static int g_evr, g_evw; static volatile int g_knob;
static pthread_mutex_t g_mx=PTHREAD_MUTEX_INITIALIZER;
static int input_reset, preview_only;
static void knob_lost(void){
    pthread_mutex_lock(&g_mx);
    g_knob=0; input_reset=1;
    pthread_mutex_unlock(&g_mx);
}
static void ev_put(int turn,int push,double sampled){
    pthread_mutex_lock(&g_mx);
    if(g_evw-g_evr<NEV){ struct ev *e=&g_ev[g_evw++%NEV]; e->t=sampled; e->turn=turn; e->push=push; }
    else input_reset=1; /* a dropped turn makes the following push ambiguous */
    pthread_mutex_unlock(&g_mx);
}
static int ev_get(struct ev *e,int *preview){
    int ok;
    pthread_mutex_lock(&g_mx);
    *preview=preview_only;
    if(input_reset){
        input_reset=0; g_evr=g_evw; ok=-1;
    } else {
        ok=g_evr<g_evw;
        if(ok) *e=g_ev[g_evr++%NEV];
    }
    pthread_mutex_unlock(&g_mx);
    return ok;
}
/* HmiMain runs at 11-12: stay just above it, else its reaction to the wheel starves us */
static void set_prio(int prio){
    struct sched_param sp; int pol; if(pthread_getschedparam(pthread_self(),&pol,&sp)!=0) return;
    sp.sched_priority=prio; if(pthread_setschedparam(pthread_self(),pol,&sp)!=0) L("priority %d refused\n",prio);
}
static void *knob_thread(void *arg){
    int turn,push,misses=0; (void)arg;
    while(!knob_stopping()){
        /* Discover at menu priority too: below HmiMain the lookup can starve
         * until the inactivity timeout, before the first object is scanned. */
        if(!g_knob){
            set_prio(13);
            if(knob_init()){
                pthread_mutex_lock(&g_mx);
                if(g_prof==&preview_profile) preview_only=1;
                g_knob=1;
                pthread_mutex_unlock(&g_mx);
                misses=0; set_prio(14);
            }
            else {
                /* HmiMain may exist before its controllers. Avoid a 30 s
                 * dead period at startup, then back off for unknown builds. */
                if(misses<3) misses++;
                int seconds=misses==1?1:misses==2?2:g_unsupported?30:4;
                for(int tick=0;tick<10*seconds && !knob_stopping();tick++) usleep(100000);
                continue;
            }
        }
        /* A poll spanning a paint (or delayed getting the queue lock) cannot
         * establish that its push was made after that paint. */
        double sampled=now();
        if(knob_poll(&turn,&push)!=0){
            knob_lost();
            if(!knob_stopping()) L("controller lost: rediscovering rotary and push\n");
            continue;
        }
        /* turn and push seen in the same 20 ms: order unknown, the push is dropped */
        if(turn) ev_put(turn,0,sampled); else if(push) ev_put(0,1,sampled);
        usleep(20000);
    }
    return 0;
}

static int read_block(const char *path,unsigned char *data,size_t len){
    FILE *f=fopen(path,"rb");
    memset(data,0,len);
    if(!f){ L("coding read unavailable %s errno=%d\n",path,errno); return 0; }
    size_t n=fread(data,1,len,f);
    if(n!=len) L("coding read incomplete %s bytes=%u expected=%u\n",
                 path,(unsigned)n,(unsigned)len);
    fclose(f);
    return n==len;
}
static const char caf_path[]="/dev/eeprom/Coding/Cod_Master/CAF_ID";
static const char mirror_path[]="/dev/eeprom/Coding/Cod_Backup/HMI";

static int read_coding(int *st){
    int complete=read_block(HMI_DEV,g_hmi,sizeof g_hmi);
    complete&=read_block("/dev/eeprom/Coding/Signature",g_sig,sizeof g_sig);
    complete&=read_block(caf_path,g_cafid,sizeof g_cafid);
    for(int i=0;i<NOPT;i++){ int s=0; unsigned char m=FEAT[i].mask; while(m&&!((m>>s)&1))s++;
        st[i]=((g_hmi[FEAT[i].byte]&FEAT[i].mask)>>s)==1; }
    return complete;
}

/* Diagnostic only, after the refusal has already handed the screen back.
 * The first snapshot remains authoritative even if the second ID is known.
 * Don't export coding bytes, the second header or any vehicle identifiers. */
static void log_unknown_caf(void){
    unsigned char repeat[sizeof g_cafid], mirror[sizeof g_hmi];
    const char *check="unavailable", *backup="unavailable";
    if(read_block(caf_path,repeat,sizeof repeat))
        check=memcmp(repeat,g_cafid,sizeof repeat) ? "changed" : "stable";
    FILE *f=fopen(mirror_path,"rb");
    if(!f){
        if(errno==ENOENT) backup="absent";
    }else{
        size_t n=fread(mirror,1,sizeof mirror,f);
        int closed=fclose(f);
        if(!closed && n==sizeof mirror)
            backup=memcmp(mirror,g_hmi,sizeof mirror) ? "different" : "match";
    }
    L("caf_check=%s hmi_mirror=%s\n",check,backup);
}

static void check_verdict(const char *usb){
    unsigned char target[HMI_SIZE];
    char key[16];
    if(g_cafid[4]==0xF9) cafd_version(g_cafid,key,sizeof key);
    else snprintf(key,sizeof key,"%s",g_hmiver);
    g_verdict=verdict_gate(key,g_hmi,g_sig,usb,target,g_vreason,sizeof g_vreason);
    L("verdict=%d %s (key=%s)\n",g_verdict,g_vreason,key);
}

/* No build-only fallback for installation. DEJA_CODE skips the witness check
 * inside compute_verdict; check it explicitly. Neither read proves persistence. */
static int install_ready(const int *cur){
    char key[16], reason[160];
    unsigned char mirror[HMI_SIZE];
    if(g_verdict!=VERDICT_DEJA_CODE || memcmp(g_cafid,"\x05\x00\x00\x00\xf9",5)!=0) return 0;
    for(int i=0;i<NOPT;i++) if(!cur[i]) return 0;
    cafd_version(g_cafid,key,sizeof key);
    if(!witnesses_ok(catalog_find(key),g_hmi,reason,sizeof reason)) return 0;
    /* As in the writer, only a missing device is optional. A short read
     * must never be treated as absence, even if errno still says ENOENT. */
    FILE *f=fopen(mirror_path,"rb");
    if(!f){
        if(errno==ENOENT) return 1;
        L("INSTALL blocked: cannot open HMI mirror, errno=%d\n",errno);
        return 0;
    }
    size_t n=fread(mirror,1,sizeof mirror,f);
    int closed=fclose(f);
    if(n!=sizeof mirror || closed || memcmp(mirror,g_hmi,sizeof mirror)){
        L("INSTALL blocked: HMI mirror unreadable or different\n");
        return 0;
    }
    return 1;
}

static int enabled(const char *name){
    const char *value=getenv(name);
    return value && !strcmp(value,"1");
}

static void show_once(int cid,int *shown){ if(!*shown){ int c[1]={cid}; *shown=lmgrShowDisplayables(c,1,0)==0?1:-1; } }

/* -1 is local (never started); only documented child exits have known meanings. */
enum { WR_NOT_STARTED=-1, WR_OK=0, WR_ERROR=1, WR_REFUSED=2, WR_DRYRUN=3, WR_RESTORED=4, WR_INCOHERENT=5 };

/* run the signed writer (marker-gated). returns child exit code, or -1 if it could not
 * be started. If it started but its exit code is unknown (killed, crashed, wait failed),
 * it may have died mid-write: report WR_INCOHERENT, never success or "nothing written". */
static int run_writer(int revert){
    const char *usb=getenv("CIC_USB_DIR"); if(!usb||!usb[0]) usb="/fs/usb0";
    char src[320], dst[]="/tmp/rhw"; snprintf(src,sizeof src,"%s/CFW/remotehmi_writer",usb);
    /* copy to /tmp + chmod (USB exec perms unreliable); a truncated copy must never run */
    struct stat ss,ds; long k=0,tot=0; int bad=0;
    int in=open(src,O_RDONLY); if(in<0){ L("run_writer: open %s: %s\n",src,strerror(errno)); return -1; }
    unlink(dst);
    int out=open(dst,O_WRONLY|O_CREAT|O_TRUNC,0755); if(out<0){ L("run_writer: open %s: %s\n",dst,strerror(errno)); close(in); return -1; }
    { static char b[8192]; while((k=read(in,b,sizeof b))>0){ long w=0,n; while(w<k){ n=write(out,b+w,(size_t)(k-w)); if(n<=0){ bad=1; break; } w+=n; } tot+=w; if(bad) break; } }
    if(k<0||fstat(in,&ss)!=0) bad=1;
    close(in); if(close(out)!=0) bad=1;
    if(bad||stat(dst,&ds)!=0||ds.st_size!=ss.st_size||tot!=(long)ss.st_size||tot==0){
        L("run_writer: copy to %s incomplete (%ld bytes), nothing run\n",dst,tot); unlink(dst); return -1; }
    chmod(dst,0755);
    signal(SIGCHLD,SIG_DFL);   /* if inherited as ignored, waitpid() would lose the exit code */
    if (g_hmiver[0]) setenv("CIC_HMIMAIN_BUILD", g_hmiver, 1);
    /* spawn, not fork: QNX 6.3 cannot fork a process that has threads */
    { char *aw[]={"remotehmi_writer","write-signed",0}, *ar[]={"remotehmi_writer","revert","--arm",0};
      int p=spawnv(P_NOWAIT,dst,revert?ar:aw);
      if(p==-1){ L("run_writer: spawn: %s\n",strerror(errno)); unlink(dst); return -1; }
    int st=0; pid_t r; while((r=waitpid(p,&st,0))<0 && errno==EINTR){}
    if(r!=p) L("run_writer: waitpid: %s -> state unknown, treated as incoherent\n",strerror(errno));
    else if(!WIFEXITED(st)) L("run_writer: abnormal end (status 0x%x) -> state unknown, treated as incoherent\n",st);
    unlink(dst);
    return (r==p && WIFEXITED(st))?WEXITSTATUS(st):WR_INCOHERENT; }
}

struct status_page { const char *key, *title, *detail; gf_color_t color; };
static const struct status_page pages[]={
    {"failed",      "INSTALLATION FAILED",      "", C_ALARM},
    {"not-started", "INSTALLATION NOT STARTED", "", C_WARN},
    {"unknown",     "INSTALLATION OUTCOME UNKNOWN", "", C_WARN},
    {"aa-installed","ANDROID AUTO UI FILES COPIED", "RESTART CIC MANUALLY - PHONE NOT VERIFIED", C_WARN}
};

static void release_display(int cid,int shown){
    if(shown){ int hmi[1]={HMI_CID}; lmgrShowDisplayables(hmi,1,0); }
    for(int i=0;i<g_n;i++) gf_surface_free(g_sf[i]);
    lmgrUnregisterDisplayable(cid); lmgrComponentDisconnect();
}

static int show_status(gf_dev_t dev,int cid,const struct status_page *page,int *shown){
    int vfb[3], nb;
    /* A flip can reveal additional buffers. Paint them before starting the timer. */
    do {
        nb=g_n;
        g_draw_failed=0;
        for(int b=0;b<nb;b++){
            int w=g_w[b], h=g_h[b], sc=4;
            while(sc>1 && text_w(page->title,sc)>w-20) sc--;
            if(text_w(page->title,sc)>w || text_w(page->detail,2)>w || h<160) return 1;
            g_ctx=g_cx[b];
            if(gf_draw_begin(g_ctx)!=GF_ERR_OK) return 1;
            rect(0,0,w,h,C_BG);
            ctext(w,h/2-60,page->title,sc,page->color);
            if(*page->detail) ctext(w,h/2,page->detail,2,C_FG);
            ctext(w,h/2+44,"SEE USB LOG",3,C_DIM);
            int rc=gf_draw_flush(g_ctx);
            gf_draw_end(g_ctx);
            if(g_draw_failed || rc!=GF_ERR_OK) return 1;
        }
        if(lmgrUpdateVfb(cid)!=0 || lmgrGetVfb(cid,vfb)!=0) return 1;
        collect(dev,vfb,g_w[0],g_h[0]);
    } while(nb!=g_n);
    show_once(cid,shown);
    if(*shown!=1) return 1;
    double start=now();
    while(now()-start<7.0) usleep(20000);
    return 0;
}

int main(int argc,char**argv){
    const struct status_page *status=NULL;
    for(int i=1;i<argc;i++){
        if(strncmp(argv[i],"--status",8)) continue;
        if(i!=1 || argc!=3 || strcmp(argv[i],"--status")) return 2;
        for(size_t j=0;j<sizeof pages/sizeof pages[0];j++)
            if(!strcmp(argv[2],pages[j].key)) status=&pages[j];
        if(!status) return 2;
    }
    int cid=300, timeout_s=180;
    signal(SIGHUP,SIG_IGN);
    if(!status){
        if(argc>=2) cid=atoi(argv[1]);
        if(argc>=3) timeout_s=atoi(argv[2]);
        if(timeout_s<5) timeout_s=5; if(timeout_s>600) timeout_s=600;
        const char*logdir=getenv("DXMENU_LOG"); if(!logdir||!logdir[0]) logdir="/fs/usb0";
        snprintf(g_logpath,sizeof g_logpath,"%s/DXMENU.TXT",logdir); g_log=fopen(RAMLOG,"w"); atexit(log_save);
        L("=== 0xSper dxmenu v2 cid=%d timeout=%ds ===\n",cid,timeout_s);
    }

    gf_dev_t dev; gf_display_t disp; gf_dev_info_t di; gf_display_info_t dpi;
    memset(&di,0,sizeof di); memset(&dpi,0,sizeof dpi);
    int rc, vfb[3]={-1,-1,-1};
    if((rc=gf_dev_attach(&dev,GF_DEVICE_INDEX(0),&di))!=GF_ERR_OK){ L("dev_attach %d\n",rc); return 1; }
    if((rc=gf_display_attach(&disp,dev,0,&dpi))!=GF_ERR_OK){ L("display_attach %d\n",rc); return 1; }
    int w=dpi.xres,h=dpi.yres;
    if((rc=lmgrComponentConnect())!=0){ L("ComponentConnect %d\n",rc); return 1; }
    /* one menu at a time. A menu that was killed leaves its cid registered until the CIC
     * restarts: use the next one. */
    { int q=find_proc("dxmenu"); if(q>0){ L("another menu is running (pid %d)\n",q); lmgrComponentDisconnect(); return 0; } }
    for(int k=0;(rc=lmgrRegisterDisplayable(cid,w,h,0))!=0;k++,cid++){ L("Register cid=%d: %d\n",cid,rc); if(k==7){ lmgrComponentDisconnect(); return 1; } }
    if(lmgrGetVfb(cid,vfb)!=0){ L("GetVfb fail\n"); lmgrUnregisterDisplayable(cid); lmgrComponentDisconnect(); return 1; }
    collect(dev,vfb,w,h);
    if(!g_n){
        if(!status && getenv("DXMENU_HEADLESS")){
            L("no surface (DXMENU_HEADLESS) : suite sans dessin\n");
            w = 800; h = 480;
        } else {
            L("no surface\n"); lmgrUnregisterDisplayable(cid); lmgrComponentDisconnect(); return 1;
        }
    } else {
        w=g_w[0]; h=g_h[0];
    }

    if(status){
        int status_shown=0;
        rc=show_status(dev,cid,status,&status_shown);
        release_display(cid,status_shown);
        return rc;
    }

    enum { S_MENU, S_CONFIRM, S_WRITING, S_DONE, S_CYCLE, S_INSTALL, S_ANDROID, S_MODE } st = S_MENU;
    enum { R_APPLY=NOPT, R_RESTORE, R_REMOVE, R_INSTALL, R_ANDROID, R_BOTH, R_CANCEL };
    const int carplay=enabled("DXMENU_CARPLAY");
    /* A replacement menu must work even with a launcher that predates v9.
     * Only the prompt changes: installation still needs a fresh YES. */
    const char *flow=getenv("DXMENU_DIRECT_INSTALL");
    const int direct=!flow || strcmp(flow,"0")!=0;
    int after_apply=0;
    const int android=g_n>0 && enabled("DXMENU_ANDROID_AUTO");
    int pending_request=0;
    double yes_visible=0;
    const char *vusb=getenv("CIC_USB_DIR"); if(!vusb||!vusb[0]) vusb="/fs/usb0";
    int row[R_CANCEL+1], NROW=0;
    int cur[NOPT], want[NOPT], sel=0, yes=0, revert=0, removing=0, i;
    int shown=0, writer_rc=-2, result=0, dirty=1, knob=0, turn, pushed, st_drawn=-1; struct ev e; pthread_t th;
    char done_big[32]="", done_sub[64]="", fl[96]="";
    const char *note="";
    gf_color_t done_col=C_WARN;
    double t_act=now(), t_draw=0, t_page=0, slow=0.5, t_done=0;
    const int complete=read_coding(cur);
    /* A complete, recognized F9 header with no catalogue entry is a
     * definitive refusal. Do not start the input thread or wait for idle.
     * Missing reads and recovery alarms must not follow this path. */
    if(complete && !memcmp(g_cafid,"\x05\x00\x00\x00\xf9",5)){
        char version[16], detail[64];
        cafd_version(g_cafid,version,sizeof version);
        if(!catalog_find(version)){
            snprintf(detail,sizeof detail,"CAFD %s NOT IN CATALOG",version);
            struct status_page refusal={NULL,"NOT SUPPORTED",detail,C_WARN};
            L("verdict=0 %s - no action\n",detail);
            rc=g_n ? show_status(dev,cid,&refusal,&shown) : 1;
            L("refusal display=%d elapsed=%.2fs\n",rc,now()-t_act);
            release_display(cid,shown);
            if(g_log){
                /* The input thread never ran. A complete block read says
                 * nothing about the controller, firmware or write support. */
                struct cic_capabilities observed={0};
                char summary[256];
                if(g_n){ observed.width=w; observed.height=h; }
                observed.display=rc ? CIC_UNAVAILABLE : CIC_AVAILABLE;
                observed.coding_read=CIC_AVAILABLE;
                if(!cic_capabilities_summary(summary,sizeof summary,&observed))
                    L("capabilities %s\n",summary);
                log_unknown_caf();
            }
            return 0;
        }
    }
    if(g_cafid[4]==0xF9) check_verdict(vusb);
    int can_install=carplay && g_n>0 && complete && install_ready(cur);
    const int offer_hud=can_install && enabled("DXMENU_HUD");
    const int offer_both=can_install && android && enabled("DXMENU_BOTH");
    int hud=0, both=0;
    for(int k=0;k<=R_CANCEL;k++){
        if((k==R_REMOVE&&!carplay)||(k==R_INSTALL&&!can_install)||
           (k==R_ANDROID&&!android)||(k==R_BOTH&&!offer_both)) continue;
        row[NROW++]=k;
    }
    for(i=0;i<NOPT;i++) want[i]=1;   /* the signed combination: all ON */
    stop_requested=0;
    const int input_started=pthread_create(&th,0,knob_thread,0)==0;
    int preview=0;
    if(!input_started) L("no knob thread\n");
    int last_controller=-1;
    set_prio(13);

    for(;;){
        /* ---- input: one event at a time, the page is drawn once the queue is empty ---- */
        int more; turn=pushed=0;
        if(knob!=g_knob){ knob=g_knob; dirty=1; }
        /* A dynamically recognized wheel can have no build tag. Never
         * leave APPLY undecided when its CAFD is also unavailable. */
        if(knob && g_verdict==-1 && g_prof==&live_profile) check_verdict(vusb);
        /* Controller discovery is independent of coding eligibility. A match
         * alone is not proof of gestures; those are logged separately. */
        enum { INPUT_WAITING, INPUT_MATCHED, INPUT_UNKNOWN, INPUT_FAILED };
        int controller=!input_started ? INPUT_FAILED : knob ? INPUT_MATCHED :
                       g_unsupported ? INPUT_UNKNOWN : INPUT_WAITING;
        if(controller!=last_controller){
            L("controller=%s\n",controller==INPUT_MATCHED?"matched":
              controller==INPUT_UNKNOWN?"no-profile":controller==INPUT_FAILED?"unavailable":"searching");
            last_controller=controller;
            dirty=1;
        }
        /* A blocked redraw must not let late input revive an expired prompt. */
        more=ev_get(&e,&preview);
        if(preview && NROW!=NOPT+1){
            /* Sticky until process exit, including a reconnect on YES. */
            NROW=NOPT+1; row[NOPT]=R_CANCEL; sel=0;
            yes=0; yes_visible=0; dirty=1; st_drawn=-1;
            if(st!=S_DONE && st!=S_WRITING) st=S_MENU;
        }
        if(more<0){
            /* A reconnect can happen entirely during a blocked paint.
             * Repaint NO before accepting any new confirmation. */
            more=0; yes=0; yes_visible=0; dirty=1; st_drawn=-1;
            L("controller reset: pending gestures discarded\n");
        }
        if(st!=S_DONE && st!=S_WRITING &&
           (now()-t_act>=timeout_s || (more && now()-e.t>=timeout_s))){
            L("inactivity timeout\n");
            if(!after_apply) strcpy(done_big,"TIMEOUT");
            strcpy(done_sub,after_apply?"NO INSTALL - REMOVE USB":"NOTHING WRITTEN - REMOVE USB");
            st=S_DONE; t_done=now(); dirty=1;
        } else if(more){
            turn=e.turn; pushed=e.push;
            if(preview && st!=S_MENU) turn=pushed=0;
            L("knob turn=%d push=%d state=%d sel=%d\n",turn,pushed,st,sel);
            /* only what was done while looking at the current page counts on that page */
            /* NO can return to the menu with more gestures queued. Do not let
             * them reopen a different action under the old confirmation. */
            if(st_drawn!=st || e.t<t_page+(st==S_MENU?0.0:0.3)){
                L("ignored: made before this page was visible\n"); turn=pushed=0;
            } else if(st==S_CONFIRM || st==S_CYCLE || st==S_INSTALL || st==S_ANDROID || st==S_MODE){
                /* The queue drains before painting. A turn is not proof that
                 * the selected YES was ever shown, even on a visible page. */
                if(turn) yes_visible=0;
                if(pushed && yes && (!knob || !yes_visible || e.t<=yes_visible)) pushed=0;
            }
            if(turn || pushed){ t_act=e.t; dirty=1; }
        }
        if(st==S_MENU){
            if(turn){ sel+=turn; if(sel<0) sel=0; if(sel>=NROW) sel=NROW-1; note=""; }
            else if(pushed){       /* a push in the same poll as a turn is ambiguous: ignored */
                int k=row[sel];
                if(k<NOPT){ if(!preview) want[k]=!want[k]; }
                else if(k==R_CANCEL){ st=S_DONE; strcpy(done_big,"CANCELLED"); strcpy(done_sub,"NOTHING WRITTEN - REMOVE USB"); t_done=now(); }
                else if(k==R_ANDROID){ yes=0; st=S_ANDROID; }
                else {
                    int all=1; for(i=0;i<NOPT;i++) all&=want[i];
                    if(k==R_INSTALL || k==R_BOTH){
                        both=k==R_BOTH;
                        hud=yes=0;
                        st=offer_hud && !both ? S_MODE : direct ? S_INSTALL : S_CYCLE;
                    }
                    else if(k==R_APPLY && g_verdict==VERDICT_INCOMPATIBLE) { /* verdict banner explains; refuse */ }
                    else if(k==R_APPLY && !all) note="ONLY THE ALL-ON SET IS SIGNED: SET EVERY OPTION ON";
                    else { revert=k==R_RESTORE; removing=k==R_REMOVE; yes=0; st=S_CONFIRM; } } }
        } else if(st==S_MODE){
            /* The second choice (HUD) requires a freshly painted highlight
             * just like YES. Choosing a mode confirms neither install gate. */
            if(turn) yes=turn>0;
            else if(pushed && knob){ hud=yes; yes=0; st=direct?S_INSTALL:S_CYCLE; }
        } else if(st==S_ANDROID){
            if(turn) yes=turn>0;
            else if(pushed){
                if(!yes || !knob) st=S_MENU;
                else {
                    pending_request=17;
                    strcpy(done_big,"ANDROID AUTO REQUESTED");
                    strcpy(done_sub,"KEEP USB - KEEP IGNITION ON");
                    st=S_DONE; t_done=now()-8;
                }
            }
        } else if(st==S_CYCLE || st==S_INSTALL){
            if(turn) yes=turn>0;
            else if(pushed){
                if(!yes) st=S_MENU;
                else if(st==S_CYCLE){ yes=0; st=S_INSTALL; }
                else {
                    int fresh=can_install && knob && enabled("DXMENU_CARPLAY") && read_coding(cur);
                    if(fresh) check_verdict(vusb);
                    if(fresh && install_ready(cur) &&
                       (!both || (offer_both && enabled("DXMENU_BOTH") &&
                                  enabled("DXMENU_CARPLAY") && enabled("DXMENU_ANDROID_AUTO")))){
                        if(direct) L("installation confirmed, persistence not verified: %s\n",both?"BOTH":hud?"HUD TEST":"STANDARD");
                        else L("user confirmed full ignition cycle and requested installation: %s\n",both?"BOTH":hud?"HUD TEST":"STANDARD");
                        pending_request=both?19:hud?18:16;
                        strcpy(done_big,both?"BOTH REQUESTED":hud?"HUD TEST REQUESTED":"INSTALL REQUESTED");
                        strcpy(done_sub,"KEEP USB - KEEP IGNITION ON");
                    } else {
                        done_col=C_ALARM;
                        strcpy(done_big,"INSTALL BLOCKED"); strcpy(done_sub,"CHECK CODING AND USB - NO INSTALL");
                    }
                    st=S_DONE; t_done=now()-(pending_request?8:0);
                }
                if(st==S_MENU && after_apply){
                    strcpy(done_sub,"NO INSTALL - REMOVE USB");
                    st=S_DONE; t_done=now()-8;
                }
            }
        } else if(st==S_CONFIRM){
            if(turn) yes = turn>0;
            else if(pushed){
                if(!yes) st=S_MENU;
                else if(removing){ pending_request=14; st=S_DONE; strcpy(done_big,"REMOVING CARPLAY"); strcpy(done_sub,"KEEP USB - THE CIC WILL RESTART"); t_done=now()-8; }
                else st=S_WRITING; }
        } else if(st==S_DONE && writer_rc==WR_INCOHERENT && pushed){ revert=1; st=S_WRITING; }

        /* A later build-only verdict can inform coding, never add INSTALL. */
        if(g_verdict==-1 && g_hmiver[0]) check_verdict(vusb);

        if(more) continue;

        /* ---- render: on change, else twice a second for the time bar ---- */
        if(!dirty && now()-t_draw<0.5){ usleep(20000); if(!(st==S_DONE && writer_rc!=WR_INCOHERENT && now()-t_done>=12)) continue; }
        dirty=0; t_draw=now();
        int flushed=0;
        g_draw_failed=0;
        for(int b=0;b<g_n;b++){
            g_ctx=g_cx[b]; if(gf_draw_begin(g_ctx)!=GF_ERR_OK) continue;
            rect(0,0,w,h,C_BG);
            if(st==S_MENU){
                ctext(w,16,"0XSPER CODER",4,C_FG);
                { const char *km; gf_color_t kc;
                  char blocked[112];
                  if(preview){ km="KNOB TEST - READ ONLY - SELECT CANCEL TO EXIT"; kc=C_WARN; }
                  else if(g_verdict==VERDICT_INCOMPATIBLE){
                      const char *input=controller==INPUT_MATCHED?"KNOB MATCHED":
                          controller==INPUT_UNKNOWN?"NO KNOB PROFILE":
                          controller==INPUT_FAILED?"KNOB UNAVAILABLE":"SEARCHING KNOB";
                      if(!complete)
                          snprintf(blocked,sizeof blocked,"INCOMPLETE CODING READ / %s",input);
                      else if(!signature_policy_ok(g_sig,NULL,0))
                          snprintf(blocked,sizeof blocked,"UNSUPPORTED HEADER %02X%02X%02X%02X / %s",
                                   g_sig[0],g_sig[1],g_sig[2],g_sig[3],input);
                      else
                          snprintf(blocked,sizeof blocked,"%.72s / %s",g_vreason,input);
                      km=blocked; kc=C_ALARM;
                  }
                  else if(g_verdict==VERDICT_DEJA_CODE){ km="CODED NOW - PERSISTENCE NOT VERIFIED"; kc=C_WARN; }
                  else if(note[0]){ km=note; kc=C_WARN; }
                  else if(knob){ km="TURN TO NAVIGATE   PUSH TO SELECT"; kc=C_DIM; }
                  else if(g_unsupported){ km="UNSUPPORTED HMIMAIN BUILD - NOTHING WILL BE WRITTEN"; kc=C_ALARM; }
                  else { km="SEARCHING KNOB... NAVIGATION INACTIVE"; kc=C_WARN; }
                  ctext(w,56,km,text_w(km,2)>w-16?1:2,kc); }
                int ry=88, rh=(h-126)/NROW; if(rh>52) rh=52;
                for(i=0;i<NROW;i++){ int y=ry+i*rh, k=row[i];
                    if(i==sel) rect(w/14,y-(rh-2-21)/2,w-2*(w/14),rh-2,C_SEL);
                    char line[96]; const char *m=i==sel?"> ":"  ";
                    if(k<NOPT){ snprintf(line,sizeof line,"%s%-18s %-3s      CAR NOW: %s",m,FEAT[k].name,preview?"":want[k]?"ON":"OFF",complete?(cur[k]?"ON":"OFF"):"?");
                        text(w/12,y,line,3,want[k]?C_OK:C_DIM); }
                    else { snprintf(line,sizeof line,"%s%s",m,k==R_APPLY?"APPLY CODING":k==R_RESTORE?"RESTORE ORIGINAL CODING":k==R_REMOVE?"REMOVE CARPLAY":k==R_INSTALL?"INSTALL CARPLAY":k==R_ANDROID?"INSTALL ANDROID AUTO":k==R_BOTH?"INSTALL BOTH":"CANCEL");
                        text(w/12,y,line,3,k==R_APPLY?C_ACCENT:C_WARN); } }
                double fr=(now()-t_act)/timeout_s; if(fr<0)fr=0; if(fr>1)fr=1;
                int px=w/6,pw=w-2*px,py=h-24,ph=10;
                rect(px,py,pw,ph,C_BARBG); rect(px,py,(int)(pw*(1.0-fr)),ph,C_WARN);
            } else if(st==S_CONFIRM || st==S_CYCLE || st==S_INSTALL || st==S_ANDROID || st==S_MODE){
                const char *title=st==S_MODE?"CARPLAY MODE":st==S_ANDROID?"INSTALL ANDROID AUTO":
                                  st==S_CYCLE?"FULL IGNITION CYCLE":st==S_INSTALL?(both?"INSTALL BOTH":"INSTALL CARPLAY"):
                                  removing?"REMOVE CARPLAY":revert?"RESTORE ORIGINAL CODING":"WRITE CODING";
                const char *accept=st==S_MODE?"HUD TEST PARKED ONLY":st==S_CYCLE?"YES, CYCLE DONE":(st==S_INSTALL || st==S_ANDROID)?"YES, INSTALL":removing?"YES, REMOVE":"YES, WRITE";
                ctext(w,h/2-130,title,5,C_FG);
                ctext(w,h/2-60,st==S_MODE?"HUD TEST IS EXPERIMENTAL":
                      st==S_ANDROID?"COMPATIBILITY NOT VERIFIED - KEEP IGNITION ON":
                      st==S_CYCLE?"CONFIRM FULL IGNITION OFF THEN ON SINCE CODING":
                      st==S_INSTALL && after_apply?"CODING READ BACK - KEEP IGNITION ON":
                      st==S_INSTALL?"PERSISTENCE NOT VERIFIED - KEEP IGNITION ON":
                      "IGNITION ON - DO NOT REMOVE USB DURING WRITE",2,C_WARN);
                if(both && (st==S_CYCLE || st==S_INSTALL))
                    ctext(w,h/2-34,"CARPLAY AND ANDROID AUTO",3,C_FG);
                else if(offer_hud && (st==S_CYCLE || st==S_INSTALL))
                    ctext(w,h/2-34,hud?"HUD TEST PARKED ONLY":"STANDARD",3,hud?C_WARN:C_FG);
                for(i=0;i<2;i++){ int y=h/2+i*60; if(i==yes) rect(w/3,y-10,w/3,46,C_SEL);
                    ctext(w,y,i?accept:st==S_MODE?"STANDARD":after_apply?"NO, FINISH":"NO, GO BACK",st==S_MODE?3:4,i==yes?C_FG:C_DIM); }
                ctext(w,h-50,"TURN TO CHOOSE   PUSH TO CONFIRM",2,C_DIM);
            } else if(st==S_WRITING){
                ctext(w,h/2-60,"0XSPER CODER",3,C_DIM);
                ctext(w,h/2-10,revert?"RESTORING...":"WRITING...",7,C_FG);
                ctext(w,h/2+70,"DO NOT REMOVE USB - KEEP IGNITION ON",3,C_WARN);
            } else {
                ctext(w,h/2-70,"0XSPER CODER",3,C_DIM);
                ctext(w,h/2-20,done_big,6,done_col);
                ctext(w,h/2+50,done_sub,3,C_FG);
                if(writer_rc==WR_INCOHERENT){ rect(0,0,w,h/8,C_ALARM); rect(0,h-h/8,w,h/8,C_ALARM); }
                else ctext(w,h/2+100,fl,2,C_DIM);
            }
            if(gf_draw_flush(g_ctx)==GF_ERR_OK) flushed++;
            gf_draw_end(g_ctx);
        }
        rc=lmgrUpdateVfb(cid);
        int confirming=st==S_CONFIRM || st==S_CYCLE || st==S_INSTALL || st==S_ANDROID || st==S_MODE;
        int nb=g_n, got_vfb=lmgrGetVfb(cid,vfb)==0;
        if((confirming || pending_request) &&
           (g_draw_failed || flushed!=g_n || !flushed || rc!=0 || !got_vfb)){
            L("confirmation or request display failed, cancelling\n");
            break;
        }
        if(got_vfb) collect(dev,vfb,w,h);
        if(g_n!=nb){ dirty=1; continue; }
        show_once(cid,&shown);
        if(confirming || pending_request){
            if(shown!=1) break;
            if(!yes) yes_visible=0;
            else if(confirming && !yes_visible){
                yes_visible=now();
                L("page %d selection visible\n",st);
            }
        }
        if(st_drawn!=st){ st_drawn=st; t_page=now(); L("page %d visible\n",st); }
        if(now()-t_draw>slow){ slow=now()-t_draw; L("slow drawing: %.1fs\n",slow); }

        if(st==S_WRITING){
            const char *big,*sub; int coded=1;
            lmgrUpdateVfb(cid);    /* the WRITING... frame is on screen before blocking */
            L("%s confirmed on screen\n",revert?"restore":"apply");
            int was_bad=writer_rc==WR_INCOHERENT;
            log_save();
            writer_rc=run_writer(revert);
            /* recovery that did not succeed: the car is still in the mixed state */
            if(was_bad && writer_rc!=WR_OK){ L("recovery rc=%d, still incoherent\n",writer_rc); writer_rc=WR_INCOHERENT; }
            L("writer rc=%d\n",writer_rc); log_save();
            done_col=C_WARN;
            int reread=0;
            if(writer_rc!=WR_INCOHERENT){ int p=0; reread=read_coding(cur);
                for(i=0;i<NOPT;i++){ coded&=cur[i]; p+=snprintf(fl+p,sizeof fl-p,"%s%s %s",i?"  ":"",FEAT[i].name,cur[i]?"ON":"OFF"); if(p>=(int)sizeof fl) break; } }
            result=13;
            switch(writer_rc){
            case WR_OK:         big=revert?"ORIGINAL RESTORED":"CODING WRITTEN"; sub=revert?"REMOVE USB THEN RESTART THE CIC":"REMOVE USB - FULL IGNITION OFF THEN ON"; done_col=C_OK; result=revert?11:10; break;
            case WR_REFUSED:    big="NOT APPLIED"; sub="CAR STATE NOT EXPECTED - NOTHING WRITTEN"; break;
            case WR_DRYRUN:
                                if(coded&&!revert){ big="ALREADY CODED"; sub="PERSISTENCE NOT VERIFIED - REMOVE USB"; result=12; }
                                else { big="DRY-RUN"; sub="STICK NOT ARMED - NOTHING WRITTEN"; }
                                break;
            case WR_RESTORED:   big="WRITE FAILED"; sub="PREVIOUS STATE RESTORED - REMOVE USB"; break;
            case WR_INCOHERENT: big="KEEP IGNITION ON"; sub="DO NOT REMOVE USB - PUSH KNOB TO RESTORE"; done_col=C_ALARM; result=15; break;
            case WR_NOT_STARTED: big="NOT STARTED"; sub="NOTHING WRITTEN - SEE DXMENU.TXT"; break;
            case WR_ERROR:      big="ERROR"; sub="NOTHING WRITTEN - SEE CODINGMENU.TXT"; break;
            default:            big="STATE UNKNOWN"; sub="KEEP IGNITION ON - SEE CODINGMENU.TXT"; break;
            }
            snprintf(done_big,sizeof done_big,"%s",big);
            snprintf(done_sub,sizeof done_sub,"%s",sub);
            if(direct && carplay && !revert && (result==10 || result==12)){
                /* Only a complete, eligible read-back can open a fresh prompt.
                 * Never carry a YES or gestures from the blocking writer across. */
                if(reread) check_verdict(vusb);
                can_install=complete && reread && g_n>0 && g_knob && install_ready(cur);
                if(can_install){
                    after_apply=1; both=hud=yes=0; yes_visible=0;
                    t_act=now(); st=S_INSTALL; dirty=1; st_drawn=-1;
                    L("coding read back; offering CarPlay, default NO\n");
                    continue;
                }
                L("post-coding installation unavailable\n");
                strcpy(done_sub,"CHECK CODING AND USB - NO INSTALL");
                done_col=C_WARN;
            }
            st=S_DONE; t_done=now(); dirty=1; st_drawn=-1; continue;
        }
        /* the incoherent-state alarm stays up: no auto-close */
        if(st==S_DONE && writer_rc!=WR_INCOHERENT && now()-t_done>=12){
            if(pending_request) result=pending_request;
            break;
        }
    }

    if(input_started){
        pthread_mutex_lock(&stop_mx);
        stop_requested=1;
        pthread_mutex_unlock(&stop_mx);
        int joined=pthread_join(th,NULL);
        if(joined) L("knob join failed rc=%d\n",joined);
        else if(g_fd_ro>=0){ close(g_fd_ro); g_fd_ro=-1; }
    }
    release_display(cid,shown);
    L("=== dxmenu end result=%d writer_rc=%d ===\n",result,writer_rc);
    return result;
}
