#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { ROT_PARTY_START = -2 };
// Free Battle displays four categories. The first stored total excludes
// JoJolity. Only accept a complete, internally consistent scorecard.
static inline int rot_score_total(uint64_t first,uint64_t second,uint64_t totals){
    uint64_t subtotal=(uint64_t)(uint32_t)first+(first>>32)+(uint32_t)second;
    uint64_t score=subtotal+(second>>32);
    if(subtotal!=(uint32_t)totals || score>1000000u || score!=(totals>>32))return -1;
    return (int)score;
}
void rot_scene(int scene,uintptr_t setup,uintptr_t base,int result_state,int menu_state,int points);
int rot_input(uint32_t *buttons);
int rot_active_allies(void);
int rot_pair_focus(void);
int rot_pair_live(void);
unsigned rot_pair_sending(void);
float rot_life(unsigned id,float hp);
void rot_knockout(unsigned id);
float rot_tick(unsigned id,float hp,unsigned hz,unsigned action,float* pos);

unsigned rot_bonus(unsigned id,int erase);

#ifdef __cplusplus
}
#endif
