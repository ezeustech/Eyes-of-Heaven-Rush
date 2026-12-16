#include "odyssey_link.h"
// The launcher owns the socket. Only fixed-size, game-specific snapshots
// cross the process boundary. The runtime never waits on the network.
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
    od_map=(unsigned char*)MapViewOfFile(h,FILE_MAP_READ|FILE_MAP_WRITE,0,0,2048);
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
int od_receive(unsigned offset,void *data,size_t length){
    if(!od_map || offset>=OD_FRAME || length>OD_FRAME-offset)return 0;
    volatile uint64_t *seq=(volatile uint64_t*)(od_map+2*OD_FRAME);
    AcquireSRWLockExclusive(&od_lock);
    int ok=0;
    for(int i=0;i<4;i++){
        uint64_t s=*seq;
        if(!s || (s&1))continue;
        MemoryBarrier();
        memcpy(data,od_map+OD_FRAME+offset,length);
        MemoryBarrier();
        if(s!=*seq)continue;
        uint64_t now=GetTickCount64();
        if(s!=od_serial){od_last=now;od_serial=s;}
        ok=now-od_last<600;
        break;
    }
    ReleaseSRWLockExclusive(&od_lock);
    return ok;
}
