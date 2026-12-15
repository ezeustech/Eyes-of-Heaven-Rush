/* clang -std=c11 -Isrc tests/test_odyssey_coop.c -lSDL3 -o out/test_odyssey_coop.exe */
#include "odyssey_coop.h"
#include <assert.h>
#include <stdio.h>

static SDL_Gamepad *virtual_pad(void) {
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes=SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
    desc.name="Odyssey test gamepad";
    SDL_JoystickID id=SDL_AttachVirtualJoystick(&desc);
    assert(id);
    SDL_Gamepad *pad=SDL_OpenGamepad(id);
    assert(pad);
    return pad;
}
static void press(SDL_Gamepad *pad, SDL_GamepadButton button) {
    assert(SDL_SetJoystickVirtualButton(SDL_GetGamepadJoystick(pad),button,true));
    SDL_UpdateJoysticks();
}
static void release_pad(SDL_Gamepad *pad) {
    SDL_JoystickID id=SDL_GetGamepadID(pad);
    SDL_CloseGamepad(pad);
    assert(SDL_DetachVirtualJoystick(id));
}
int main(void) {
    assert(SDL_Init(SDL_INIT_GAMEPAD));
    OdysseySeats seats={0};
    SDL_Gamepad *one=virtual_pad(), *two=virtual_pad(), *extra=virtual_pad();
    SDL_Gamepad *pads[]={one,two,extra};
    odyssey_assign(&seats,pads,3);
    assert(seats.seat[0]==SDL_GetGamepadID(one) && !seats.seat[1]);
    press(two,SDL_GAMEPAD_BUTTON_SOUTH);
    odyssey_assign(&seats,pads,3);
    assert(!seats.seat[1]);
    press(two,SDL_GAMEPAD_BUTTON_START);
    odyssey_assign(&seats,pads,3);
    press(one,SDL_GAMEPAD_BUTTON_NORTH);
    press(extra,SDL_GAMEPAD_BUTTON_START);
    assert(SDL_SetJoystickVirtualAxis(SDL_GetGamepadJoystick(two),SDL_GAMEPAD_AXIS_LEFTX,25000));
    SDL_UpdateJoysticks();
    SDL_Gamepad *changed[]={extra,two,one};
    odyssey_assign(&seats,changed,3);
    SDL_Gamepad *a=odyssey_find(changed,3,seats.seat[0]);
    SDL_Gamepad *b=odyssey_find(changed,3,seats.seat[1]);
    assert(a==one && b==two);
    assert(SDL_GetGamepadButton(a,SDL_GAMEPAD_BUTTON_NORTH));
    assert(!SDL_GetGamepadButton(b,SDL_GAMEPAD_BUTTON_NORTH));
    assert(SDL_GetGamepadButton(b,SDL_GAMEPAD_BUTTON_SOUTH));
    assert(!SDL_GetGamepadButton(a,SDL_GAMEPAD_BUTTON_SOUTH));
    assert(SDL_GetGamepadAxis(b,SDL_GAMEPAD_AXIS_LEFTX)>20000);
    assert(SDL_GetGamepadAxis(a,SDL_GAMEPAD_AXIS_LEFTX)==0);
    release_pad(one);
    odyssey_assign(&seats,&two,1);
    assert(!seats.seat[0] && seats.seat[1]==SDL_GetGamepadID(two));
    odyssey_assign(&seats,changed,2);
    assert(seats.seat[0]==SDL_GetGamepadID(extra) && seats.seat[1]==SDL_GetGamepadID(two));
    release_pad(two);
    odyssey_assign(&seats,&extra,1);
    assert(!seats.seat[1]);
    release_pad(extra);
    assert(odyssey_partner_slot(1,2,1)==1);
    assert(odyssey_partner_slot(0,2,1)==-1);
    assert(odyssey_partner_slot(1,1,1)==-1);
    assert(odyssey_partner_slot(1,2,0)==-1);
    SDL_Quit();
    puts("SDL co-op lab passed: join, isolated input, device reorder, unplug and team guards.");
}
