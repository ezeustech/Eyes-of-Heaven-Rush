#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void rot_scene(int scene,uintptr_t setup,uintptr_t base,int result_state,int menu_state,int points);
int rot_input(uint32_t *buttons);
int rot_active_allies(void);
float rot_life(unsigned id,float hp);
float rot_tick(unsigned id,float hp,unsigned hz,unsigned action,float* pos);

unsigned rot_bonus(unsigned id,int erase);

#ifdef __cplusplus
}
#endif
