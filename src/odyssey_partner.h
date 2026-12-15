#pragma once
#include <stdint.h>
typedef struct OdysseyPartner {
    uint32_t buttons;
    uint8_t lx,ly,rx,ry,l2,r2;
    int connected;
} OdysseyPartner;

/* Read outside the pad and overlay locks. */
#ifdef __cplusplus
extern "C"
#endif
int runtime_odyssey_partner(OdysseyPartner *out);
#ifdef __cplusplus
extern "C"
#endif
void runtime_odyssey_local(OdysseyPartner *out);
