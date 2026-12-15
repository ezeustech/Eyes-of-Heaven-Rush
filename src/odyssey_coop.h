#pragma once
#include <SDL3/SDL.h>
#include <stdint.h>

/* Prototype input seats for Odyssey. SDL reorders devices on unplug, so
 * a seat must refer to an instance ID, never a position in the array. */
typedef struct { SDL_JoystickID seat[2]; } OdysseySeats;
typedef struct OdysseyPartner {
    uint32_t buttons;
    uint8_t lx,ly,rx,ry,l2,r2;
    int connected;
} OdysseyPartner;

/* Read outside the pad and overlay locks. The guest still owns CPU actions. */
#ifdef __cplusplus
extern "C"
#endif
int runtime_odyssey_partner(OdysseyPartner *out);

static inline SDL_Gamepad *odyssey_find(SDL_Gamepad *const *pads, int count, SDL_JoystickID id) {
    if (id) for (int i=0;i<count;++i)
        if (SDL_GetGamepadID(pads[i])==id && SDL_GamepadConnected(pads[i])) return pads[i];
    return NULL;
}

static inline void odyssey_assign(OdysseySeats *seats, SDL_Gamepad *const *pads, int count) {
    for (int k=0;k<2;++k)
        if (!odyssey_find(pads,count,seats->seat[k])) seats->seat[k]=0;
    for (int i=0;i<count;++i) {
        SDL_JoystickID id=SDL_GetGamepadID(pads[i]);
        if (!id || !SDL_GamepadConnected(pads[i]) || id==seats->seat[0] || id==seats->seat[1]) continue;
        if (!seats->seat[0]) seats->seat[0]=id;
        else if (!seats->seat[1] && SDL_GetGamepadButton(pads[i],SDL_GAMEPAD_BUTTON_START))
            seats->seat[1]=id;
    }
}

/* A solo wave has an enemy in slot one. Never send partner input to it. */
static inline int odyssey_partner_slot(int battle,int allies,int connected) {
    return battle && allies==2 && connected ? 1 : -1;
}
