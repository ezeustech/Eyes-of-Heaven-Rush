# Eyes of Heaven timing tests

## Rush combat profile on Windows

BB_RUSH_BATTLE_FPS=1 with the 60 or 120 cap enables separate menu timing. The normal-speed profile uses 30 FPS throughout. Higher rates are experimental and affect frame-counted gameplay, stage selection and loading text. The game initializes durations at the selected battle rate. The title, Mode Select and character select use 30 Hz. The selected battle rate resumes for stage selection and fights. The vblank frequency stays constant. The step cell, interval and game rate change at the frame wait. Initializing at 30 and switching only when combat began gave a 25-count round instead of 99 at 120 Hz.

In Free Battle with Diavolo the test returned to a correctly framed character select. The timer started at 99 and counted down. Five-second samples during the fight measured about 117 to 120 engine frames per second. Exact move durations, gauge gain per hit, other modes and longer sessions remain unverified.

The separate Heaven-Rush2 archive uses tools/heaven_fast.py. Run with --verify from the repository root to compare the active records to the generated profile. The tool requires the local English copy and its UTF parser. With the game closed, --restore restores the previous Rush2 header and removes only the verified appended data. Selecting Heaven-English in the launcher also restores stock combat. The event meanings are inferred from paired animation records.

## Earlier combat, meter and audio checks

These measurements predate the 0.1.0 balance pass. The current build defaults to 30 FPS, doubles base HP and refills defensive Flash Burst in 30 active seconds. See [Rush Combat](rush-combat.md) for the release settings.

With BB_RUSH_STYLE_READY=1 and BB_RUSH_TIME_STOP=1 on CUSA04909 1.00, each playable fighter's initial life, maximum and recovery reference use three times the original calculated HP. In Free Battle the readback was 63,000 for alternate Diego, 58,500 for DIO, 67,500 for Part 3 Jotaro and 54,000 for Diavolo. The multiplier is applied once per original calculation. The earlier five-second base recast cap remains for ordinary Style Actions.

Time stops begin ready. The partial readiness check reads the actual R1 gauge, slot 20. Each cast captures the charge at spend, before windup. Direct counters use the live meter when no spend was observed. Duration in seconds is max(1, charge fraction * cap). DIO and alternate Diego have a nine-second cap. Both Jotaro definitions share a five-second cap. A half meter gives 4.5 or 2.5 seconds. The game still controls the cinematic, animation locks, drain and cleanup. Diavolo has a separate ten-second countdown.

Only the time abilities have a separate 15-second lockout after the effect ends. It uses elapsed time and continues while another fighter stops time and while paused. The time-stop gauge recharges independently in 30 seconds of active updates. At 30 Hz it takes 900 updates to refill from empty. In Free Battle, alternate Diego used a full nine seconds, then spent 52.8% for 4.75 seconds shortly after cooldown. Diavolo does not scale with meter.

The installed profile advances 865 paired cancel windows by up to eight frames. After the recovery and hit-end checks it adds 248 heavy attack tails at 1.72x and 279 other attack tails at 1.30x, and raises 26 existing rate events. Only qualifying animation segments change speed. In Free Battle, alternate Diego reached 1.72x during Triangle recovery. Run tools/heaven_fast.py --verify to compare the installed profile with local source records. Restore before switching to --stock-motion or --windows-only.

The runtime reads the supplied PS3 chapter graphic converted to a 1024-square BC3 payload at data/sim/rush_chapters.bc3. It overlays the English battle intro atlas during archive reads. The original linked region archives remain unchanged.

The Rush audio queue uses four 256-sample periods as a low-water target at 48 kHz. It only inserts startup padding on an empty queue, and resets cadence after a missed period. Before the AJM change, the battle effects port went silent for 7.06 seconds while music continued on a separate port. A time-stop sound decoded 33 of 135 stereo blocks, then resumed after the freeze. There were no output underruns during the gap.

NUS3 waits again at voice teardown with timeout 16 after polling the same batch during playback. Reusing a bare slot number let an old wait consume a newer voice's completion. src/runtime_ajm.c now validates a generation and context for each batch. The runtime still decodes synchronously. Run tests/test_ajm_reuse.c to exercise late waits, context isolation, exhaustion and slot reuse. BB_AUDIO_TRACE=2 reports stale waits and per-job decoder output.

In Free Battle after the fix, alternate Diego's three completed casts at 100%, 50.2% and 56% had durations of 9.00, 4.52 and 5.04 seconds. Each played the voice and clock in sequence with 135 stereo decoder jobs. The longest continuous silence measured on the first effects channel between 84 and 171 seconds was 0.31 seconds. Two queue underruns occurred outside those casts during diagnostic recording (154 ms and 54 ms gaps). This test does not establish uninterrupted playback for every fighter.

## Rush duel camera and combat timing

Quick camera response enables the adaptive battle view in the Rush profile with BB_RUSH_TIME_STOP=1. Keyboard sweeps remains a separate preference. To override the adaptive view, use BB_RUSH_DUEL_CAMERA=0 or 1. The faster rotation and tracking also require Quick camera response. The camera uses the game's own collision-tested eye position and lock-on selection. It changes sight direction and vertical field of view on the local fighter's free, target and attack updates. The brief impact motion uses nearby HP changes. The time-stop transition appears as control returns from the game's cinematic. A rapid displacement widens the view temporarily. Camera shake, pitch and zoom are bounded. Menus and standalone cinematic cameras keep their own matrices.

The side-step follow-up window moved earlier in 121 directional step records. For example, Part 3 Jotaro's lateral steps branch at frame 4 instead of frame 6 in the previous Rush profile. The end of each cancel window stays unchanged. Air control increased from 0.45 to 0.57 on regular jumps. Jump cancel cost dropped from 0.22 to 0.17, attack step cancels from 0.18 to 0.16 and guard step cancels from 0.44 to 0.36. The guard delay on landing is one tick. The perfect guard invulnerability setting is seven ticks and guard cancel step invulnerability is three. Counterblow damage multipliers are 1.12 on the ground and 1.15 in the air. The timing for landing a perfect guard remains unchanged. Treat the parameters as tuning values, since individual move scripts can override the common rules.

Run tests/test_rush_lens.c to check field of view, impact response, displacement detection, stale samples and frame independence. Enable BB_RUSH_VIEW_TRACE=1 in a test save to log a sample of the actual eye, aim, field of view, player speed and active effects.

In a 30 Hz Free Battle test with Alternate World Diego, a scripted full-right stick pulse lasted about 356 ms. The original view yaw changed from -22.7 degrees at release to -43.9 at the end of the sample. The tuned camera went from -59.9 to -61.4 degrees. These are samples of the free camera's eye-to-aim direction, not end-to-end display latency. The final run also exercised R3 targeting, Triangle and R1. Its trace covered free and target cameras with fields of view from 69.2 to 76.9 degrees. Separate attack cameras, every stage and every fighter were not exercised.

## Experimental native modes

Rush Native uses Display > FPS cap. Select 30 for the original game or 40, 50, 60, 75, 100 or 120 for a fixed cap throughout the game. Each divides 3000 evenly. Restart after changing. BB_RUSH_FIXED_FPS selects the cap, BB_VBLANK_HZ runs at twice that rate and the wait interval stays at two. There is no F6 toggle. Frame generation is off and guest clocks run at 1.0.

The constructor at guest offset 0x9df4e3 initializes the game rate at +0x902. The earlier live override missed the setter and computations that divide a hardcoded 60 by this byte. The fixed mode updates those sites before the game starts, validates the release and modifies only the process image. See rush_fixed_cap in src/probe.c.

The runtime adjusts three frame-rate helper constants and 15 fixed-step virtual calls. It preserves conversions to original animation frame numbers. Pairs of vblank callbacks share 3000/fps units, alternating the extra unit on odd steps. The spring controller at 0xacd0e0 receives a step from character updates. Its ratio at 0xacd127 now scales with elapsed time. At 120 Hz this changes 100/25 to 25/100. This is an experimental physics correction.

## Measurements on CUSA04909 1.00

Frame generation was disabled. The same startup brightness interval spans 306 engine frames in each unmodified-rate trial. Samples use a mean intensity threshold of 25 over the 64 by 36 frame grid from BB_FLASH_LOG, matched by frame index to BB_FLASH_TIMES. The 30 Hz baseline was at 800 by 450 and the repeat trials at 1920 by 1080. This measures timing, not GPU capacity during combat.

|Trial|Guest clock|Engine rate|Elapsed|
|---|---:|---:|---:|
|stock|1|30 Hz|10.200 s|
|fast2|1|120 Hz|2.550 s|
|slow2|0.25|120 Hz|2.550 s|
|byte60 (605 frames)|1|60 Hz|10.083 s|
|byte120 (1209 frames)|1|120 Hz|10.075 s|
|final120 (1209 frames)|1|120 Hz|10.134 s|
|spring120 (1209 frames)|1|120 Hz|10.076 s|
|spring75 (753 frames)|1|75 Hz|10.039 s|

The first two high-rate starts exited early. Retests completed the sampled interval. The playable quarter-clock test also ran near 120 engine frames per second, with a user report of slow voice lines. The host audio sink uses a 48 kHz source and monotonic timing. No recording established whether the pitch itself changed. Avoid changing sample rate to compensate for the mismatch.

## Remaining checks

The final startup fade changed on consecutive rendered frames. This does not establish distinct combat poses. Compare a voiced intro, dash, combo, round timer, hit-stop, and cutscene to stock. Verify Diavolo clothing and play-time accounting. The earlier live override advanced +0x904 by 100 units per frame. The paired vblank change needs a battle check. Frame-counted systems may need individual changes. The game can slow down if the system cannot sustain the target.

## Prior art

- [Storm series timing patch](https://gbatemp.net/threads/naruto-storm-series-60fps-fpslocker-patches-720p-1080p-cheats.686215/) describes scheduling logic separately and preserving button presses. Different titles and platform.
- [Storm 4 native 120 mod](https://www.nexusmods.com/narutoultimateninjastorm4/mods/672) identifies movement, braking and camera timing as separate trouble spots.
- [RT64 renderer](https://github.com/rt64/rt64#frame-interpolation) describes matching draw calls and interpolating 3D transforms. This can improve visual motion but cannot by itself create new combat updates.
- The [120 FPS patch cited by one EOH fork](https://github.com/shadps4-emu/ps4_cheats/pull/145) targets God of War III Remastered. Do not use it as evidence of a compatible EOH fix.
