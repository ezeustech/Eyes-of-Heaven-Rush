#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { OD_CHOICE=16, OD_PLAN=32, OD_ACK=224, OD_BATTLE=232, OD_ACTORS=256, OD_INPUT=416, OD_AI=480, OD_FRAME=960 };
#ifdef _WIN32
unsigned od_input_tick(void);
int od_role(void); // 0 offline, 1 host, 2 guest
int od_receive(unsigned offset,void *data,size_t length);
void od_publish(unsigned offset,const void *data,size_t length);
#else
static inline unsigned od_input_tick(void){return 0;}
static inline int od_role(void){return 0;}
static inline int od_receive(unsigned offset,void *data,size_t length){return 0;}
static inline void od_publish(unsigned offset,const void *data,size_t length){}
#endif
#ifdef __cplusplus
}
#endif
