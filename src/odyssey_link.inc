#include "odyssey_link.h"
// The launcher owns the socket. Only fixed-size, game-specific snapshots
// cross the process boundary. The launcher handles all network I/O.
static unsigned char *od_map;
static int od_network_role;
static SRWLOCK od_tx_lock=SRWLOCK_INIT;
static SRWLOCK od_lock=SRWLOCK_INIT;
static uint64_t od_serial, od_last;

static int od_attach(void) {
    const char *name=getenv("BB_PARTY_MAP");
    if (!name) return 1;
    if (strncmp(name,"Local\\RushParty-",16) || strlen(name)!=48) return 0;
    HANDLE h=OpenFileMappingA(FILE_MAP_READ|FILE_MAP_WRITE,FALSE,name);
    if(!h)return 0;
    od_map=(unsigned char*)MapViewOfFile(h,FILE_MAP_READ|FILE_MAP_WRITE,0,0,OD_MAP_SIZE);
    CloseHandle(h);
    if(!od_map)return 0;
    od_network_role=getenv("BB_ODYSSEY_GUEST")?2:1;
    printf("Odyssey: linked seat %d\n",od_network_role);
    return 1;
}
int od_role(void){return od_network_role;}
void od_publish(unsigned offset,const void *data,size_t length){
    if(od_map && offset<OD_FRAME && length<=OD_FRAME-offset){
        volatile LONG64 *seq=(volatile LONG64*)(od_map+2*OD_FRAME+8);
        AcquireSRWLockExclusive(&od_tx_lock);
        InterlockedIncrement64(seq);
        memcpy(od_map+offset,data,length);
        InterlockedIncrement64(seq);
        ReleaseSRWLockExclusive(&od_tx_lock);
    }
}
// A writer can be preempted between the odd/even sequence writes. Keep
// the most recent complete snapshot for the normal link freshness window.
// A transient collision must not return player two to AI or end a barrier.
static unsigned char od_rx[OD_FRAME];
int od_receive_phase(unsigned offset,void *data,size_t length,unsigned required){
    if(!od_map || offset>=OD_FRAME || length>OD_FRAME-offset)return 0;
    volatile uint64_t *seq=(volatile uint64_t*)(od_map+2*OD_FRAME);
    AcquireSRWLockExclusive(&od_lock);
    for(int i=0;i<4;i++){
        uint64_t s=*seq;
        if(!s || s==od_serial)break;
        if(s&1)continue;
        unsigned char next[OD_FRAME];
        MemoryBarrier();
        memcpy(next,od_map+OD_FRAME,OD_FRAME);
        MemoryBarrier();
        if(s!=*seq)continue;
        memcpy(od_rx,next,sizeof next);
        od_last=GetTickCount64();
        od_serial=s;
        break;
    }
    unsigned resume;
    memcpy(&resume,od_rx+OD_RESUME,sizeof resume);
    // A brief transport pause must not hand P2 to the AI or let the host
    // outrun the three-step buffer. Extend only the seat lease. Commands,
    // acknowledgements and all menu descriptors keep their short expiry.
    unsigned expiry=offset==OD_BATTLE && length==sizeof(unsigned)?3500:600;
    int ok=od_serial && GetTickCount64()-od_last<expiry && (!required || resume==required);
    if(ok)memcpy(data,od_rx+offset,length);
    ReleaseSRWLockExclusive(&od_lock);
    return ok;
}
int od_receive(unsigned offset,void *data,size_t length){
    return od_receive_phase(offset,data,length,0);
}
