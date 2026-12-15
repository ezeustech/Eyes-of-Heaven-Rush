# Two-player Odyssey input prototype

This local experiment is separate from the public 0.1.0 build. It does not enable a playable second fighter or a network session.

Build the experimental runtime, enable Odyssey and set `BB_ODYSSEY_COOP_LAB=1` for that runtime only. The first SDL controller owns player one. Press Start on another controller to claim the partner seat. SDL instance IDs keep the assignments stable when the device list changes. The normal single-player build still supports automatic controller switching.

The reader samples both controllers and maps their sticks, triggers and buttons separately. The partner frame omits Start. `runtime_odyssey_partner` returns the ally slot only in a two-ally Odyssey battle. It supplies a neutral frame during solo waves, menus, results or a disconnect. The partner stream has no consumer in the game's combat code yet.

## Verification

Run in MSYS2 CLANG64 from the project root.

```sh
clang -std=c11 -Isrc tests/test_odyssey_coop.c -lSDL3 -o out/test_odyssey_coop.exe
out/test_odyssey_coop.exe
```

The test attaches three virtual controllers inside its own process. It checks explicit joining, distinct controls, device list reordering, unplugging either seat and basic ally guards. Physical controllers and routing a second fighter in a live match remain unverified.

## Next milestone

Route partner input to the allied fighter during a 2v2 wave and restore CPU control on disconnect. Verify targeting, camera framing, shared results and controller ownership across a wave transition before adding remote play.
