/* JoJo's Bizarre Adventure: Eyes of Heaven (CUSA04909 EU 1.00): the engine's frame pacing, observed and overridden.
 *
 * The engine (CyberConnect2's nucc framework) paces itself, not through sceVideoOutSetFlipRate (it always passes 0):
 * its 'numm VSyncCallbackThread' (guest 0xca77b0) calls sceVideoOutWaitVblank in a loop and sets bit 1 of an event
 * flag every <interval> vblanks; the frame step (0xca4ce0) waits for that bit at 0xca4eb4 when the interval is not 0.
 * The interval is a field of the frame-system object (*(image+0x22af8a0) + 0xd8); the game sets it to 2 (30 fps on
 * a 60 Hz vblank). The same field feeds the engine's frame-rate helpers (0xcb8630/0xcb8660/0xcb8690: 59.94/interval
 * fps, 1e6/fps us), which game code uses for frame-counted timeouts.
 *
 * BB_JOJO_FRAME_LOG=1: every 5 s, the engine's frame count (+0xd0) per wall second and the interval.
 * BB_JOJO_VSYNC_INTERVAL=<n> (1..4): the interval the engine paces itself to (1 = every vblank = 60 fps), written into
 * the field and kept there. Experimental; see docs/jojo/framerate.md for what it does to the game's speed.
 *
 * The vsync thread counts vblanks with "if (count < interval && ++count == interval) { set bit; count = 0; }", so a
 * count already at a lowered interval would never fire again (the game hangs on a black screen). With the override
 * its "count >= interval" branch (0xca7816, jae) goes to the set-and-reset path instead: one byte, the jump's target.
 *
 * Both act only when the frame step's wait is seen at its known place and the code there matches this release. */
#include "runtime.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WAIT_RETURN  0xca4eb9u   /* return address of the frame step's sceKernelWaitEventFlag */
#define WAIT_CHECK   0xca4e91u   /* cmp dword ptr [r14+0xd8],0 just before it */
#define FRAME_OBJECT 0x22af8a0u  /* pointer to the frame-system object */
#define VSYNC_JAE    0xca7816u  /* jae +0x1c (skip) in the vsync thread; +0x06 = set the bit and reset the count */
#define OFF_FRAMES   0xd0u
#define OFF_INTERVAL 0xd8u

static int env_int(const char *name, int fallback) {
    const char *e=getenv(name);
    return e && *e ? atoi(e) : fallback;
}
/* One byte of guest code (the page made writable for the store, then restored). */
static int patch_byte(uintptr_t at, unsigned char from, unsigned char to) {
    volatile unsigned char *p=(volatile unsigned char *)at;
    if (*p==to) return 1;
    if (*p!=from) return 0;
#ifdef _WIN32
    DWORD old;
    if (!VirtualProtect((void *)at,1,PAGE_EXECUTE_READWRITE,&old)) return 0;
    *p=to;
    VirtualProtect((void *)at,1,old,&old);
    FlushInstructionCache(GetCurrentProcess(),(void *)at,1);
#else
    const uintptr_t page=at&~(uintptr_t)4095;
    if (mprotect((void *)page,4096,PROT_READ|PROT_WRITE|PROT_EXEC)) return 0;
    *p=to;
    mprotect((void *)page,4096,PROT_READ|PROT_EXEC);
#endif
    return 1;
}
static double now_s(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (double)ts.tv_sec+ts.tv_nsec*1e-9;
}

#include <stdatomic.h>
static atomic_int rush_confirm;
int rush_boot_confirm(void) { return atomic_load(&rush_confirm); }
#ifdef _WIN32
static uintptr_t read_field(uintptr_t p) {
    uintptr_t v=0;
    if (p>0x10000) ReadProcessMemory(GetCurrentProcess(),(void*)p,&v,8,NULL);
    return v;
}
/* Keep the 2*target vblank clock running at a constant rate. Each menu
 * frame gets four or eight callbacks instead of two. The engine's helper
 * rates use this same divisor. Only the verified scene stack enables combat. */
static void rush_battle_rate(uintptr_t base, volatile int32_t *interval) {
    static int cap=-1, previous;
    if (cap<0) {
        cap=env_int("BB_RUSH_FIXED_FPS",0);
        if ((cap!=60 && cap!=120) || env_int("BB_RUSH_BATTLE_FPS",0)!=1 ||
            memcmp((void*)(base+0x6ada05),"\x8b\x0d",2) ||
            *(uint32_t*)(base+0x9e1f5c)!=100 ||
            !patch_byte(base+VSYNC_JAE+1,0x1c,0x06)) cap=0;
    }
    if (!cap) return;
    uintptr_t mgr=read_field(base+0x22379e0);
    /* Boot at the requested rate so cached durations use the battle
     * timebase. Use the original rate for the title and selection screens. */
    int battle=1;
    for (int i=3;i<12;i++) {
        uintptr_t scene=read_field(mgr+0x60+8*i);
        if (!scene) break;
        int id=(int)read_field(scene+0x130);
        if (id==0xc2 || id==0x7b || id==0x1b) battle=0;
        if (id==0x0e || id==0x1d || id==0x1a) battle=1;
    }
    int hz=battle ? cap : 30;
    int divisor=2*cap/hz;
    if (hz==previous && *interval==divisor) return;
    uintptr_t game=read_field(base+0x22391d8);
    int old=(unsigned char)read_field(game+0x902);
    if (!game || (old!=30 && old!=cap)) return;
    LONG *step=(LONG*)(base+0x9e1f5c);
    DWORD prot,ignored;
    if (!VirtualProtect(step,4,PAGE_EXECUTE_READWRITE,&prot)) return;
    InterlockedExchange(step,3000/hz);
    VirtualProtect(step,4,prot,&ignored);
    *(volatile unsigned char*)(game+0x902)=(unsigned char)hz;
    *(volatile int32_t*)(game+0x460)=divisor;
    *interval=divisor;
    previous=hz;
    printf("Rush: %s at %d Hz, interval %d\n",battle?"combat":"menu",hz,divisor);
}

/* A bounded, one-time sequence. Only confirm known startup scenes on the
 * tested release, never a nested dialog on top of the title or Mode Select. */
#include "rotation_bridge.h"
#include "odyssey_link.h"
static void rush_boot(uintptr_t base) {
    static int active=-1,previous=-1,phase;
    static double since,start;
    if (active<0) {
        active=env_int("BB_RUSH_DIRECT",0)==1 &&
            !memcmp((void*)(base+0x96cdb0),"\x48\x8b\x57\x60\xb8\xff\xff\xff\xff",9);
        start=now_s();
    }
    if (!active) return;
    uintptr_t mgr=read_field(base+0x22379e0);
    int scene=(int)read_field(read_field(mgr+0x78)+0x130);
    int child=(int)read_field(read_field(mgr+0x80)+0x130);
    double t=now_s();
    static int last_child=-1;
    if (scene!=previous || child!=last_child) {
        printf("Rush startup: scene %x child %x at %.2f s\n",scene,child,t-start);
        last_child=child;
    }
    if (scene!=previous) { previous=scene; since=t; }
    int press=0;
    if (t-start>75 || scene==0x7b || (phase==3 && (scene!=0xc2 || child))) {
        active=0;
    } else if (scene==8 && !child && phase==0) {
        if (t-since>=1.5 && t-since<1.7) press=1;
    } else if (scene==9 && phase<=1 && (!child || child==0xac)) {
        phase=1;
        if (t-since>=1.8 && t-since<2.0) press=1;
        if (t-since>=4.0 && t-since<4.2) press=1;
    } else if (scene==0xc2 && !child && phase<=2) {
        phase=2;
        if (t-since>=5.5 && t-since<5.7) press=1;
        if (t-since>=5.7) phase=3;
    }
    if (press && !atomic_load(&rush_confirm)) printf("Rush startup: confirm %x at %.2f s\n",scene,t-start);
    atomic_store(&rush_confirm,press);
}
#endif
/* Called by sceKernelWaitEventFlag with the guest return address (runtime_eventflag.c). */
void runtime_framerate_flag_wait(const void *ret) {
    static int state=-1, log_on, want;
    const uintptr_t base=runtime_image_base();
#ifdef _WIN32
    if ((uintptr_t)ret==base+WAIT_RETURN) {
        static int reported;
        if (!reported) {
            reported=1;
            const char *name=getenv("BB_RUSH_BOOT_EVENT");
            if (name && !strncmp(name,"Local\\RushBoot-",15)) {
                HANDLE ready=OpenEventA(EVENT_MODIFY_STATE,FALSE,name);
                if (ready) {
                    SetEvent(ready);
                    CloseHandle(ready);
                    printf("Rush: first engine frame reached, startup retry disarmed.\n");
                }
            }
        }
    }
#endif
    if (state==0) return;
    if (state<0) {
        log_on=env_int("BB_JOJO_FRAME_LOG",0)==1;
        want=env_int("BB_JOJO_VSYNC_INTERVAL",0);
        if (want<0 || want>4) want=0;
        state=(log_on || want) ? 1 : 0;
        if (!state) return;
    }
    if ((uintptr_t)ret!=base+WAIT_RETURN) return;
    static int checked;
    static volatile int32_t *interval; static volatile int32_t *frames;
    if (!checked) {
        static const unsigned char code[]={0x41,0x83,0xbe,0xd8,0x00,0x00,0x00,0x00};
        checked=1;
        static const unsigned char vsync[]={0x39,0xcb,0x73,0x1c,0xff,0xc3,0x39,0xcb,0x75,0x16}; /* cmp ebx,ecx; jae; inc; cmp; jne */
        if (runtime_image_size()<=FRAME_OBJECT+8 || memcmp((const void *)(base+WAIT_CHECK),code,sizeof(code)) ||
            (memcmp((const void *)(base+VSYNC_JAE-2),vsync,sizeof(vsync)) && *(const unsigned char *)(base+VSYNC_JAE+1)!=0x06)) {
            printf("Frame rate: the frame step's code is not the known release's; BB_JOJO_* frame options off\n");
            state=0;
            return;
        }
        const uintptr_t object=*(const uintptr_t *)(base+FRAME_OBJECT);
        if (!object) { checked=0; return; }
        interval=(volatile int32_t *)(object+OFF_INTERVAL);
        frames=(volatile int32_t *)(object+OFF_FRAMES);
        printf("Frame rate: the engine paces to every %d vblanks%s\n",*interval,
               want ? "" : " (BB_JOJO_VSYNC_INTERVAL not set)");
        if (want && !patch_byte(base+VSYNC_JAE+1,0x1c,0x06)) {
            printf("Frame rate: the vsync thread's counter could not be patched; BB_JOJO_VSYNC_INTERVAL off\n");
            want=0;
        }
        if (want) printf("Frame rate: BB_JOJO_VSYNC_INTERVAL=%d: the engine paces to every %d vblank%s\n",want,want,
                         want==1 ? "" : "s");
    }
    if (want && *interval!=want) {
        static int rewrites;
        if (rewrites++<20) printf("Frame rate: the game set the interval to %d; %d kept\n",*interval,want);
        *interval=want;
    }
#ifdef _WIN32
    rush_battle_rate(base,interval);
    rush_boot(base);
    static int rotation=-1;
    if(rotation<0)rotation=env_int("BB_ODYSSEY",env_int("BB_RUSH_TIME_STOP",0))==1 && !memcmp((void*)(base+0x8dc830),"\x48\x8b\x05\x61\xa9\x95\x01",7);
    if(rotation){
        uintptr_t m=read_field(base+0x22379e0);
        int mode=(int)read_field(read_field(m+0x78)+0x130);
        int child=mode==0x7b ? (int)read_field(read_field(m+0x90)+0x130) : 0;
        // The empty Mode Select stack is distinct from overlays, prompts and game scenes.
        if(od_role() && mode==0x7b && !child &&
           !read_field(m+0x80) && !read_field(m+0x88) && !read_field(m+0x90))
            child=ROT_PARTY_START;
        uintptr_t config=child==0x1d ? read_field(read_field(base+0x2237198)+0x25b0) : 0;
        int result_state=-1,menu_state=-1,points=-1;
        if(child==0xe){
            uintptr_t results=read_field(m+0x98);
            // EU Free Battle result object. Do not interpret combat or story scenes as results.
            if(read_field(results)==base+0x1f86980 && (int)read_field(results+0x130)==0x10){
                result_state=(int)read_field(results+0x134);
                uintptr_t menu=read_field(m+0xa0);
                if(read_field(menu)==base+0x1f82d80 && (int)read_field(menu+0x130)==0x11)
                    menu_state=(int)read_field(menu+0x134);
                uintptr_t scores=read_field(read_field(base+0x2237198)+0x25b8);
                if(scores && result_state>=4){
                    uint64_t first=read_field(scores+0x120),second=read_field(scores+0x128);
                    uint64_t totals=read_field(scores+0x130);
                    points=rot_score_total(first,second,totals);
                    if(od_role() && getenv("BB_ODYSSEY_COOP_TRACE")){
                        static uint64_t last;
                        if(last!=totals){
                            last=totals;
                            printf("Pair scorecard %u %u %u %u subtotal %u final %u accepted %d\n",
                                   (unsigned)first,(unsigned)(first>>32),(unsigned)second,(unsigned)(second>>32),
                                   (unsigned)totals,(unsigned)(totals>>32),points);
                        }
                    }
                }
            }
        }
        rot_scene(child,config,base,result_state,menu_state,points);
    }
#endif
    if (log_on) {
        static double t0, start; static int32_t f0, seen;
        const double t=now_s();
        if (start==0.0) start=t;
        if (!want && *interval!=seen) {
            printf("Frame rate: the game set the interval to %d at %.1f s\n",*interval,t-start);
            seen=*interval;
        }
        if (t0==0.0) { t0=t; f0=*frames; return; }
        if (t-t0>=5.0) {
            const int32_t f=*frames;
            printf("Frame rate: %d engine frames in %.2f s (%.2f per second), interval %d, at %.0f s\n",f-f0,t-t0,
                   (f-f0)/(t-t0),*interval,t-start);
            fflush(stdout);
            t0=t; f0=f;
        }
    }
}
