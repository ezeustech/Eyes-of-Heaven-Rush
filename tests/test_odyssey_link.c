#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/odyssey_link.inc"

int main(void) {
    static uint64_t storage[OD_MAP_SIZE/8];
    od_map=(unsigned char *)storage;
    unsigned char *rx=od_map+OD_FRAME;
    uint64_t *seq=&storage[2*OD_FRAME/8];
    unsigned ready=1, value=316, actual=0;
    assert(!od_receive(OD_STEPS,&actual,sizeof actual));
    memcpy(rx+OD_STEPS,&value,sizeof value);
    *seq=2;
    assert(od_receive(OD_STEPS,&actual,sizeof actual) && actual==316);
    // Resetting the local frame counter may not consume the last intro step.
    assert(!od_receive_phase(OD_STEPS,&actual,sizeof actual,ready));
    *seq=3;
    memcpy(rx+OD_RESUME,&ready,sizeof ready);
    memcpy(rx+OD_BATTLE,&ready,sizeof ready);
    value=1;
    memcpy(rx+OD_STEPS,&value,sizeof value);
    assert(od_receive(OD_STEPS,&actual,sizeof actual) && actual==316);
    assert(!od_receive_phase(OD_STEPS,&actual,sizeof actual,ready));
    *seq=4;
    assert(od_receive_phase(OD_STEPS,&actual,sizeof actual,ready) && actual==1);
    assert(!od_receive_phase(OD_STEPS,&actual,sizeof actual,2));
    od_last-=1200;
    assert(od_receive(OD_BATTLE,&actual,sizeof actual) && actual==ready);
    assert(!od_receive(OD_INPUT,&actual,sizeof actual));
    assert(!od_receive(OD_PROGRESS,&actual,sizeof actual));
    assert(!od_receive(OD_STEPS,&actual,sizeof actual));
    od_last-=2400;
    assert(!od_receive(OD_BATTLE,&actual,sizeof actual));
    assert(!od_receive(OD_STEPS,&actual,sizeof actual));
    assert(!od_receive(OD_FRAME-1,&actual,sizeof actual));
    *seq=6;
    assert(od_receive_phase(OD_STEPS,&actual,sizeof actual,ready));
    puts("Party snapshot, intro, new round and freshness checks passed");
}
