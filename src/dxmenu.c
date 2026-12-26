/* dxmenu: 0xSper interactive coder menu for the BMW CIC HIGH (F30), drawn over HmiMain.
 *
 * Reuses the proven gf/lmgr display recipe from dxcoder.c (originally aapsplash.c,
 * josemalm32, PolyForm Noncommercial 1.0.0) and reads the iDrive knob from HmiMain
 * memory through /proc/<pid>/as, READ-ONLY. Object layout measured with dxknob_probe on
 * the real 1123S HmiMain driven by a virtual controller (see knob/KNOB-RE-NOTES.md).
 *
 * FLOW (English UI, branded 0xSper): 6 coding options + APPLY + RESTORE ORIGINAL + CANCEL.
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
 *      DXMENU_CARPLAY=1: the autorun installs CarPlay after exit code 10 or 12 (coding in
 *      place), and removes it after 14. The menu itself never touches the CarPlay files.
 * Usage: dxmenu [cid=300] [timeout_s=180]
 * Exit: 0 nothing applied, 1 display unavailable, 10 coding written, 11 original restored,
 *       12 already coded, 14 CarPlay removal asked, 13 write not done or failed (state known), 15 incoherent state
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

/* ===================== knob profile (per HmiMain build) =====================
 * Knob object addresses are build-specific. The build is identified at startup and an
 * unknown one is refused (see hmi_profiles.h + detect_hmi/knob_init below), rather than
 * reading memory at addresses from the wrong firmware. */
#include "hmi_profiles.h"
#include "verdict.h"
static const struct hmi_profile *g_prof;   /* NULL until a known build is identified */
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
    for (int k=0;k<3 && g_n<MAXB;k++){
        int sid=vfb[k], dup=0; if(sid<0) continue;
        for(int i=0;i<g_n;i++) if(g_sid[i]==sid) dup=1;
        if(dup) continue;
        gf_surface_t sf=0;
        if(gf_surface_attach_by_sid(&sf,dev,(gf_sid_t)sid)!=GF_ERR_OK) continue;
        gf_surface_info_t si; memset(&si,0,sizeof si); gf_surface_get_info(sf,&si);
        if(si.w<w/2||si.h<h/2){ gf_surface_free(sf); continue; }
        gf_context_t cx;
        if(gf_context_create(&cx)!=GF_ERR_OK){ gf_surface_free(sf); continue; }
        if(gf_context_set_surface(cx,sf)!=GF_ERR_OK){ gf_surface_free(sf); continue; }
        g_sf[g_n]=sf; g_cx[g_n]=cx; g_sid[g_n]=sid; g_w[g_n]=si.w; g_h[g_n]=si.h; g_n++;
    }
}
static void rect(int x,int y,int w,int h,gf_color_t c){
    if(w<=0||h<=0) return; gf_context_set_fgcolor(g_ctx,c);
    gf_draw_rect(g_ctx,x,y,x+w-1,y+h-1);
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
            gf_draw_rect(g_ctx,x+col*sc,y+r*sc,x+e*sc+sc-1,y+r*sc+sc-1); col=e; }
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
#define MAXK 4
static off_t g_rot[MAXK], g_psh[MAXK]; static int g_nrot, g_npsh;
static unsigned g_pos[MAXK], g_cnt[MAXK]; static int g_down[MAXK];
static int g_release_polls;

static int rd_mem(off_t va, void *out, int n){
    return lseek(g_fd_ro,va,SEEK_SET)!=(off_t)-1 && read(g_fd_ro,out,(size_t)n)==n ? 0 : -1;
}
/* *press = the last button message is about the knob push (not MENU, not a tilt) */
static int rd_push(int i,unsigned *cnt,int *press,int *down){
    unsigned v[5]; if(rd_mem(g_psh[i]+g_prof->psh_state,v,sizeof v)!=0) return -1;
    *cnt=v[0]; *press = v[3]==g_prof->field_press && (v[4]&1); *down = *press && v[1]==1; return 0;
}
/* Live objects sit in ordinary writable RAM. Never read device mappings (a register read can
 * hang the unit) and skip read-only segments, where the value is only a literal. */
static void scan_objects(int fd){
    static unsigned char buf[0x10000];
    procfs_mapinfo *maps; int num=0,got,i; g_nrot=g_npsh=0;
    if(devctl(fd,DCMD_PROC_MAPINFO,NULL,0,&num)!=EOK||num<=0) return;
    if(num>1024) num=1024;
    maps=calloc(num,sizeof*maps); if(!maps) return;
    got=num; if(devctl(fd,DCMD_PROC_MAPINFO,maps,num*sizeof*maps,&got)!=EOK) got=0;
    if(got>num) got=num;
    for(i=0;i<got;i++){
        unsigned long va=(unsigned long)maps[i].vaddr, sz=(unsigned long)maps[i].size, fl=(unsigned long)maps[i].flags, off;
        if(!(fl&PROT_READ)||!(fl&PROT_WRITE)||(fl&(MAP_PHYS|PROT_NOCACHE))) continue;
        for(off=0;off<sz;off+=sizeof buf){
            unsigned long want=sz-off<sizeof buf?sz-off:sizeof buf, pos; long rd=0,n;
            if(lseek(fd,(off_t)(va+off),SEEK_SET)==(off_t)-1) break;
            while(rd<(long)want){ n=read(fd,buf+rd,(size_t)(want-rd)); if(n<=0) break; rd+=n; }
            for(pos=0; pos+4<=(unsigned long)rd; pos+=4){
                unsigned long wv=*(unsigned long*)(buf+pos);
                if(wv==g_prof->vt_rotary+8 && g_nrot<MAXK) g_rot[g_nrot++]=(off_t)(va+off+pos);
                if(wv==g_prof->vt_push+8   && g_npsh<MAXK) g_psh[g_npsh++]=(off_t)(va+off+pos);
            }
        }
    }
    free(maps);
}
/* Find HmiMain and identify its build by the knob objects themselves: for each known
 * profile, scan memory for its rotary+push vtables; the one whose live objects are present
 * is the running build. No firmware file is read, so this can never block on a slow or
 * unreadable image. An unknown build (no profile's objects found) sets g_unsupported and
 * returns 0 — the knob stays unavailable, so the menu can't be navigated and nothing is
 * written. */
static int knob_init(void){
    char p[64]; int pid=find_proc("HmiMain"), i, press, pi; unsigned v;
    if(g_fd_ro>=0){ close(g_fd_ro); g_fd_ro=-1; }
    g_prof=NULL; g_hmiver[0]=0;
    if(pid<=0) return 0;
    snprintf(p,sizeof p,"/proc/%d/as",pid); g_fd_ro=open(p,O_RDONLY); if(g_fd_ro<0) return 0;
    for(pi=0;pi<N_HMI_PROFILES;pi++){
        g_prof=&HMI_PROFILES[pi];
        scan_objects(g_fd_ro);                 /* uses g_prof->vt_rotary/vt_push */
        if(g_nrot && g_npsh){ strncpy(g_hmiver,g_prof->tag,sizeof g_hmiver-1); break; }
    }
    if(!(g_nrot && g_npsh)){ g_prof=NULL; g_unsupported=1;
        L("HmiMain pid=%d: no known build matched -> UNSUPPORTED, nothing will be written\n",pid);
        return 0; }
    g_unsupported=0;
    L("HmiMain pid=%d build=%s rotary=%d@0x%08lx push=%d@0x%08lx\n",
      pid,g_hmiver,g_nrot,(unsigned long)g_rot[0],g_npsh,(unsigned long)g_psh[0]);
    for(i=0;i<g_nrot;i++){ if(rd_mem(g_rot[i]+g_prof->rot_state,&v,4)!=0) return 0; g_pos[i]=v>>16; }
    g_release_polls=0;
    for(i=0;i<g_npsh;i++){
        if(rd_push(i,&g_cnt[i],&press,&g_down[i])!=0) return 0;
        if(g_down[i]) g_release_polls=3;
    }
    return 1;
}
/* detents since the last call (+ = clockwise), and whether the knob was just pushed.
 * returns -1 if HmiMain memory is not readable any more (HmiMain restarted). */
static int knob_poll(int *turn,int *pushed){
    int i,d,press,down=0; unsigned v; *turn=0; *pushed=0;
    for(i=0;i<g_nrot;i++){
        if(rd_mem(g_rot[i]+g_prof->rot_state,&v,4)!=0) return -1;
        d=(short)(unsigned short)((v>>16)-g_pos[i]); g_pos[i]=v>>16;
        if(d<=20&&d>=-20&&d) *turn=d;      /* a bigger jump is not a wheel movement */
    }
    for(i=0;i<g_npsh;i++){
        if(rd_push(i,&v,&press,&d)!=0) return -1;
        /* down edge, or a short push whose down message fell between two polls */
        if(!g_down[i] && press && (d || v!=g_cnt[i])) *pushed=1;
        down|=d; g_down[i]=d; g_cnt[i]=v;
    }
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

/* The knob is read by its own thread: a drawing call can block for seconds while HmiMain, which
 * also reacts to the wheel behind us, holds the graphics. Events are queued in order, with their
 * time, so that a push is never applied to a page that was not on the screen yet. */
struct ev { double t; int turn, push; };
#define NEV 64
static struct ev g_ev[NEV]; static int g_evr, g_evw; static volatile int g_knob;
static pthread_mutex_t g_mx=PTHREAD_MUTEX_INITIALIZER;
static void ev_put(int turn,int push){
    pthread_mutex_lock(&g_mx);
    if(g_evw-g_evr<NEV){ struct ev *e=&g_ev[g_evw++%NEV]; e->t=now(); e->turn=turn; e->push=push; }
    pthread_mutex_unlock(&g_mx);
}
static int ev_get(struct ev *e){
    int ok; pthread_mutex_lock(&g_mx); ok=g_evr<g_evw; if(ok) *e=g_ev[g_evr++%NEV]; pthread_mutex_unlock(&g_mx); return ok;
}
/* HmiMain runs at 11-12: stay just above it, else its reaction to the wheel starves us */
static void set_prio(int prio){
    struct sched_param sp; int pol; if(pthread_getschedparam(pthread_self(),&pol,&sp)!=0) return;
    sp.sched_priority=prio; if(pthread_setschedparam(pthread_self(),pol,&sp)!=0) L("priority %d refused\n",prio);
}
static void *knob_thread(void *arg){
    int turn,push; (void)arg;
    for(;;){
        /* Discover at menu priority too: below HmiMain the lookup can starve
         * until the inactivity timeout, before the first object is scanned. */
        if(!g_knob){ set_prio(13); if(knob_init()){ g_knob=1; set_prio(14); } else { sleep(g_unsupported?30:4); continue; } }
        if(knob_poll(&turn,&push)!=0){ L("knob lost, HmiMain restarted?\n"); g_knob=0; continue; }
        /* turn and push seen in the same 20 ms: order unknown, the push is dropped */
        if(turn) ev_put(turn,0); else if(push) ev_put(0,1);
        usleep(20000);
    }
    return 0;
}

/* read the full HMI + Signature header (read-only) and decode the 5 features into st[]. */
static void read_coding(int *st){
    unsigned char d[HMI_SIZE]; FILE*f=fopen(HMI_DEV,"rb");
    memset(d,0,sizeof d); if(f){ fread(d,1,HMI_SIZE,f); fclose(f);}
    memcpy(g_hmi,d,HMI_SIZE);
    memset(g_sig,0,sizeof g_sig);
    f=fopen("/dev/eeprom/Coding/Signature","rb");
    if(f){ fread(g_sig,1,sizeof g_sig,f); fclose(f); }
    memset(g_cafid,0,sizeof g_cafid);
    f=fopen("/dev/eeprom/Coding/Cod_Master/CAF_ID","rb");
    if(f){ fread(g_cafid,1,sizeof g_cafid,f); fclose(f); }
    for(int i=0;i<NOPT;i++){ int s=0; unsigned char m=FEAT[i].mask; while(m&&!((m>>s)&1))s++;
        st[i]=((d[FEAT[i].byte]&FEAT[i].mask)>>s)==1; }
}

static void show_once(int cid,int *shown){ if(!*shown){ int c[1]={cid}; lmgrShowDisplayables(c,1,0); *shown=1; } }

/* remotehmi_writer exit codes (see its header); anything else = error, nothing written */
enum { WR_OK=0, WR_REFUSED=2, WR_DRYRUN=3, WR_RESTORED=4, WR_INCOHERENT=5 };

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

int main(int argc,char**argv){
    int cid = argc>=2?atoi(argv[1]):300;
    int timeout_s = argc>=3?atoi(argv[2]):180;
    if(timeout_s<5) timeout_s=5; if(timeout_s>600) timeout_s=600;
    signal(SIGHUP,SIG_IGN);
    const char*logdir=getenv("DXMENU_LOG"); if(!logdir||!logdir[0]) logdir="/fs/usb0";
    snprintf(g_logpath,sizeof g_logpath,"%s/DXMENU.TXT",logdir); g_log=fopen(RAMLOG,"w"); atexit(log_save);
    L("=== 0xSper dxmenu v2 cid=%d timeout=%ds ===\n",cid,timeout_s);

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
        if(getenv("DXMENU_HEADLESS")){
            L("no surface (DXMENU_HEADLESS) : suite sans dessin\n");
            w = 800; h = 480;
        } else {
            L("no surface\n"); lmgrUnregisterDisplayable(cid); lmgrComponentDisconnect(); return 1;
        }
    } else {
        w=g_w[0]; h=g_h[0];
    }

    enum { S_MENU, S_CONFIRM, S_WRITING, S_DONE } st = S_MENU;
    enum { R_APPLY=NOPT, R_RESTORE, R_REMOVE, R_CANCEL };
    const char*e_cp=getenv("DXMENU_CARPLAY"); const int carplay=e_cp&&e_cp[0]=='1';
    /* rows shown, in order */
    int row[NOPT+4], NROW=0; for(int k=0;k<NOPT+4;k++) if(k!=R_REMOVE||carplay) row[NROW++]=k;
    int cur[NOPT], want[NOPT], sel=0, yes=0, revert=0, removing=0, i;
    int shown=0, writer_rc=-2, result=0, dirty=1, knob=0, turn, pushed, st_drawn=-1; struct ev e; pthread_t th;
    char done_big[32]="", done_sub[64]="", fl[96]="";
    const char *note="";
    gf_color_t done_col=C_WARN;
    double t_act=now(), t_draw=0, t_page=0, slow=0.5, t_done=0;
    read_coding(cur); for(i=0;i<NOPT;i++) want[i]=1;   /* the signed combination: all ON */
    if(pthread_create(&th,0,knob_thread,0)!=0) L("no knob thread\n");
    set_prio(13);

    for(;;){
        /* ---- input: one event at a time, the page is drawn once the queue is empty ---- */
        int more; turn=pushed=0;
        if(knob!=g_knob){ knob=g_knob; dirty=1; }
        if((more=ev_get(&e))){ turn=e.turn; pushed=e.push; t_act=now(); dirty=1;
            L("knob turn=%d push=%d state=%d sel=%d\n",turn,pushed,st,sel);
            /* only what was done while looking at the current page counts on that page */
            /* NO can return to the menu with more gestures queued. Do not let
             * them reopen a different action under the old confirmation. */
            if(st_drawn!=st || e.t<t_page+(st==S_MENU?0.0:0.3)){
                L("ignored: made before this page was visible\n"); turn=pushed=0;
            } }
        if(st==S_MENU){
            if(turn){ sel+=turn; if(sel<0) sel=0; if(sel>=NROW) sel=NROW-1; note=""; }
            else if(pushed){       /* a push in the same poll as a turn is ambiguous: ignored */
                int k=row[sel];
                if(k<NOPT) want[k]=!want[k];
                else if(k==R_CANCEL){ st=S_DONE; strcpy(done_big,"CANCELLED"); strcpy(done_sub,"NOTHING WRITTEN - REMOVE USB"); t_done=now(); }
                else {
                    int all=1; for(i=0;i<NOPT;i++) all&=want[i];
                    if(k==R_APPLY && g_verdict==VERDICT_INCOMPATIBLE) { /* verdict banner explains; refuse */ }
                    else if(k==R_APPLY && !all) note="ONLY THE ALL-ON SET IS SIGNED: SET EVERY OPTION ON";
                    else { revert=k==R_RESTORE; removing=k==R_REMOVE; yes=0; st=S_CONFIRM; } } }
        } else if(st==S_CONFIRM){
            if(turn) yes = turn>0;
            else if(pushed){
                if(!yes) st=S_MENU;
                else if(removing){ result=14; st=S_DONE; strcpy(done_big,"REMOVING CARPLAY"); strcpy(done_sub,"KEEP USB - THE CIC WILL RESTART"); t_done=now()-8; }
                else st=S_WRITING; }
        } else if(st==S_DONE && writer_rc==WR_INCOHERENT && pushed){ revert=1; st=S_WRITING; }
        if((st==S_MENU||st==S_CONFIRM) && now()-t_act>=timeout_s){
            L("inactivity timeout\n"); strcpy(done_big,"TIMEOUT"); strcpy(done_sub,"NOTHING WRITTEN - REMOVE USB"); st=S_DONE; t_done=now(); dirty=1; }

        /* verdict: computed once the CAFD version (CAF_ID) or the build is known */
        if(g_verdict==-1 && (g_cafid[4]==0xF9 || g_hmiver[0])){
            unsigned char vtarget[HMI_SIZE];
            const char *vusb=getenv("CIC_USB_DIR"); if(!vusb||!vusb[0]) vusb="/fs/usb0";
            char vkey[16];
            if(g_cafid[4]==0xF9) cafd_version(g_cafid, vkey, sizeof vkey);
            else snprintf(vkey, sizeof vkey, "%s", g_hmiver);
            g_verdict=verdict_gate(vkey,g_hmi,g_sig,vusb,vtarget,g_vreason,sizeof g_vreason);
            L("verdict=%d %s (key=%s)\n",g_verdict,g_vreason,vkey);
        }

        if(more) continue;

        /* ---- render: on change, else twice a second for the time bar ---- */
        if(!dirty && now()-t_draw<0.5){ usleep(20000); if(!(st==S_DONE && writer_rc!=WR_INCOHERENT && now()-t_done>=12)) continue; }
        dirty=0; t_draw=now();
        for(int b=0;b<g_n;b++){
            g_ctx=g_cx[b]; if(gf_draw_begin(g_ctx)!=GF_ERR_OK) continue;
            rect(0,0,w,h,C_BG);
            if(st==S_MENU){
                ctext(w,16,"0XSPER CODER",4,C_FG);
                { const char *km; gf_color_t kc;
                  if(g_verdict==VERDICT_INCOMPATIBLE){ km=g_vreason; kc=C_ALARM; }
                  else if(g_verdict==VERDICT_DEJA_CODE){ km="ALREADY CODED - NOTHING TO WRITE"; kc=C_OK; }
                  else if(note[0]){ km=note; kc=C_WARN; }
                  else if(knob){ km="TURN TO NAVIGATE   PUSH TO SELECT"; kc=C_DIM; }
                  else if(g_unsupported){ km="UNSUPPORTED HMIMAIN BUILD - NOTHING WILL BE WRITTEN"; kc=C_ALARM; }
                  else { km="SEARCHING KNOB... NAVIGATION INACTIVE"; kc=C_WARN; }
                  ctext(w,56,km,2,kc); }
                int ry=88, rh=(h-126)/NROW; if(rh>52) rh=52;
                for(i=0;i<NROW;i++){ int y=ry+i*rh, k=row[i];
                    if(i==sel) rect(w/14,y-6,w-2*(w/14),rh-2,C_SEL);
                    char line[96]; const char *m=i==sel?"> ":"  ";
                    if(k<NOPT){ snprintf(line,sizeof line,"%s%-18s %-3s      CAR NOW: %s",m,FEAT[k].name,want[k]?"ON":"OFF",cur[k]?"ON":"OFF");
                        text(w/12,y,line,3,want[k]?C_OK:C_DIM); }
                    else { snprintf(line,sizeof line,"%s%s",m,k==R_APPLY?(carplay?"APPLY CODING AND INSTALL CARPLAY":"APPLY"):k==R_RESTORE?"RESTORE ORIGINAL CODING":k==R_REMOVE?"REMOVE CARPLAY":"CANCEL");
                        text(w/12,y,line,3,k==R_APPLY?C_ACCENT:C_WARN); } }
                double fr=(now()-t_act)/timeout_s; if(fr<0)fr=0; if(fr>1)fr=1;
                int px=w/6,pw=w-2*px,py=h-24,ph=10;
                rect(px,py,pw,ph,C_BARBG); rect(px,py,(int)(pw*(1.0-fr)),ph,C_WARN);
            } else if(st==S_CONFIRM){
                ctext(w,h/2-130,removing?"REMOVE CARPLAY":revert?"RESTORE ORIGINAL CODING":carplay?"WRITE CODING AND INSTALL CARPLAY":"WRITE CARPLAY CODING",5,C_FG);
                ctext(w,h/2-60,"IGNITION ON - DO NOT REMOVE USB DURING WRITE",2,C_WARN);
                for(i=0;i<2;i++){ int y=h/2+i*60; if(i==yes) rect(w/3,y-10,w/3,46,C_SEL);
                    ctext(w,y,i?(removing?"YES, REMOVE":"YES, WRITE"):"NO, GO BACK",4,i==yes?C_FG:C_DIM); }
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
            gf_draw_flush(g_ctx); gf_draw_end(g_ctx);
        }
        rc=lmgrUpdateVfb(cid);
        int nb=g_n; if(lmgrGetVfb(cid,vfb)==0) collect(dev,vfb,w,h);
        if(g_n!=nb){ dirty=1; continue; }
        show_once(cid,&shown);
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
            if(writer_rc!=WR_INCOHERENT){ int p=0; read_coding(cur);
                for(i=0;i<NOPT;i++){ coded&=cur[i]; p+=snprintf(fl+p,sizeof fl-p,"%s%s %s",i?"  ":"",FEAT[i].name,cur[i]?"ON":"OFF"); if(p>=(int)sizeof fl) break; } }
            result=13;
            switch(writer_rc){
            case WR_OK:         big=revert?"ORIGINAL RESTORED":"CODING DONE - OK"; sub=carplay&&!revert?"KEEP USB - CARPLAY INSTALL STARTS NOW":"REMOVE USB THEN RESTART THE CIC"; done_col=C_OK; result=revert?11:10; break;
            case WR_REFUSED:    big="NOT APPLIED"; sub="CAR STATE NOT EXPECTED - NOTHING WRITTEN"; break;
            case WR_DRYRUN:
                                if(coded&&!revert){ big="ALREADY CODED"; sub=carplay?"KEEP USB - CARPLAY INSTALL STARTS NOW":"NOTHING TO WRITE - REMOVE USB"; done_col=C_OK; result=12; }
                                else { big="DRY-RUN"; sub="STICK NOT ARMED - NOTHING WRITTEN"; }
                                break;
            case WR_RESTORED:   big="WRITE FAILED"; sub="PREVIOUS STATE RESTORED - REMOVE USB"; break;
            case WR_INCOHERENT: big="KEEP IGNITION ON"; sub="DO NOT REMOVE USB - PUSH KNOB TO RESTORE"; done_col=C_ALARM; result=15; break;
            default:            big="ERROR"; sub="NOTHING WRITTEN - SEE CODINGMENU.TXT"; break;
            }
            snprintf(done_big,sizeof done_big,"%s",big);
            snprintf(done_sub,sizeof done_sub,"%s",sub);
            st=S_DONE; t_done=now()-(carplay&&(result==10||result==12)?7:0); dirty=1; st_drawn=-1; continue;
        }
        /* the incoherent-state alarm stays up: no auto-close */
        if(st==S_DONE && writer_rc!=WR_INCOHERENT && now()-t_done>=12) break;
    }

    if(g_fd_ro>=0) close(g_fd_ro);
    if(shown){ int hmi[1]={HMI_CID}; lmgrShowDisplayables(hmi,1,0); }
    for(i=0;i<g_n;i++) gf_surface_free(g_sf[i]);
    lmgrUnregisterDisplayable(cid); lmgrComponentDisconnect();
    L("=== dxmenu end result=%d writer_rc=%d ===\n",result,writer_rc);
    return result;
}
