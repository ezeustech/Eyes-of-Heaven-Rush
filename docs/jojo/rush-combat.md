# Rush combat and camera update

Enable **Rush Combat** on Home before launching. Every fighter starts with twice their base health. Wake-up recovery is shorter, and dashes lose less momentum at the end. **L2 + R2** spends the full defensive Flash Burst meter. It refills in 30 active battle seconds. Time stops pause the refill. Offensive Flash Cancels keep their partial spend.

## Playing against a time stop

Tap **R1** while frozen. A ready ability fires immediately. A held button does not repeatedly spend the meter. The new input path is for the local first player.

- DIO and Alternate World Diego can use their own stop for 1–9 seconds. Both Jotaros get 1–5 seconds. Half a meter gives half the maximum. Part 1 Dio and Scary Monsters Diego keep their own powers.
- Diavolo can erase time for up to 10 seconds, including while frozen. An active erasure lets him move through an incoming stop.
- Both timers run independently. If yours ends first, you freeze again for the remainder of the opponent's stop. Your 15-second cooldown starts when your own effect ends.

## King Crimson

When you play Diavolo, you see the real character moving during erased time. Attacking can end erasure early. The 15-second cooldown begins when the effect ends.

When you face him, a visual double stays where he activated erasure. It uses his current model and costume and replays a short clip of his own idle animation. If there is too little animation recorded, it holds his last pose. If the mesh is unsupported, the game hides him. The double has no independent attacks, collision or health. Enemy lock-on drops during erasure and can return when the real Diavolo reappears. CPU opponents use targeting rules and do not see the rendered double.

## Fighter changes

| Fighter | Change |
| --- | --- |
| Jonathan | Last Power HP values scaled to the triple HP pool |
| Young Joseph | Wider reflection area at levels two and three |
| DIO | Earlier, stronger high-tension regeneration and higher absorption |
| Jotaro, Parts 3 and 4 | Special step cost reduced from 25 to 20 and movement from three frames to two |
| Polnareff | Afterimage delay reduced from four frames to two, faster gauge recovery |
| Josuke, Part 4 | 12% faster forward movement during Fury |
| Diavolo | Epitaph range increased by 20% and stiffness reduced from ten frames to six |
| Pucci | Prime-number HP value scaled to the triple HP pool |
| Johnny | Faster Tusk recovery with herbs and longer Act 4 range |
| Valentine | Stronger Love Train gauge with shorter recovery |

## Movement and camera

- Step cancels cost less from attacks and guards. Air steering and mobile stamina recovery are stronger. Recovery from overheating starts two frames sooner.
- The camera gives the selected fighter and opponent more space near the edges. It eases back in once they land. Free view remains under manual control.
- Close hits cause less shake and zoom. The original camera still handles collision and target selection. The framing changes apply to combat views only.

## Build checks

The launcher builds a separate archive under `out/rush` and verifies every changed entry. To run the verifier manually, set `RUSH_SOURCE` to the original data0.cpk and `RUSH_TARGET` to the generated copy, then run `python tools/heaven_fast.py --verify`. Compile `tests/test_rush_lens.c` with the command at the top of the test. It covers close fights, crowds, dash speed, locked targets at different heights, free view, walls, stale samples and frozen fighters.
