#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { ROT_PARTY_START = -2 };
void rot_scene(int scene,uintptr_t setup,uintptr_t base,int result_state,int menu_state,int points);
int rot_input(uint32_t *buttons);
int rot_active_allies(void);
int rot_pair_focus(void);
int rot_pair_live(void);
unsigned rot_pair_sending(void);
float rot_life(unsigned id,float hp);
float rot_tick(unsigned id,float hp,unsigned hz,unsigned action,float* pos);

unsigned rot_bonus(unsigned id,int erase);

#ifdef __cplusplus
}
#endif
