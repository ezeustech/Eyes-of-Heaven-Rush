#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { OD_PROGRESS=0, OD_RESUME=8, OD_GRADE=12, OD_CHOICE=16, OD_RESULT=16, OD_PLAN=32, OD_ACK=224, OD_BATTLE=232, OD_STEPS=240, OD_INPUT=416, OD_FRAME=1104, OD_MAP_SIZE=2*OD_FRAME+16 };
#ifdef _WIN32
int od_in_fight(unsigned serial);
int od_actor_frame(unsigned serial,unsigned id,float maximum,float *hp,float *pos,unsigned action);
int od_receive_phase(unsigned offset,void *data,size_t length,unsigned required);
int od_role(void); // 0 offline, 1 host, 2 guest
int od_receive(unsigned offset,void *data,size_t length);
void od_publish(unsigned offset,const void *data,size_t length);
#else
static inline int od_in_fight(unsigned serial){return 0;}
static inline int od_actor_frame(unsigned serial,unsigned id,float maximum,float *hp,float *pos,unsigned action){return 0;}
static inline int od_role(void){return 0;}
static inline int od_receive(unsigned offset,void *data,size_t length){return 0;}
static inline void od_publish(unsigned offset,const void *data,size_t length){}
#endif
#ifdef __cplusplus
}
#endif
