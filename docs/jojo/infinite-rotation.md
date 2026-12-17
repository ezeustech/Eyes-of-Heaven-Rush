# Bizarre Odyssey

## Play

Open **Mode Select → Free Battle** and highlight **1P vs COM**. Press **Square** (F on the default keyboard layout). Use Up and Down to select a row, then Left and Right to change it. Press Cross to confirm or Circle to go back.

- **Random Fights** switches fighters between encounters and offers universal upgrades.
- **Custom Run** opens the 52-fighter grid. Move with the D-pad or step through fighters with L1 and R1. Cross confirms your pick. Your fighter keeps special upgrades. The fighter you select stays with you through breakouts and secret boss battles.
- Both routes roll once at the start of each chapter, including the first. A normal encounter has a 57% chance and awards one upgrade. A **Page Break** has a 33% chance, takes your fighter to another Part and awards three upgrades. A **Secret Boss** has a 10% chance and pits you against DIO Over Heaven alone in Cairo for five upgrades. Each upgrade comes with a separate item pick. Reinforcements, revivals and reloading a saved fight keep the current encounter.
- DIO Over Heaven uses the original story boss with maximum CPU difficulty and increased damage and health. He is an opponent only.
- **Battles** defaults to **Manga**. Switch to **Manga + What If** for alternate lineups, including all six Crusaders together against DIO. Alternate battles are marked **What If** in the briefing. A custom fighter without a playable story opponent uses marked alternate fights. For example, [Fugo stayed in Venice](https://jojowiki.com/Part_V%3A_Vento_Aureo) when the others went after the Boss.
- Choose Rookie, Crusader, Gang-Star or Last Joestar. Enemy strength increases as the run progresses. CPU settings range from 1 to 5. Each additional opponent on the field reduces the level by one, with a minimum of 1. Allies use level 3.
- The preview shows the current wave. Cross starts it from Free Battle or Character Select. In an existing briefing, Square opens a new run without changing the current one until you confirm. Circle returns to the saved run. Hold L2 and R2 and tap Square to retire.
- Setup accelerates only the automated menu steps. Circle during those steps returns control. Game loading and introductions still take time.
- Press **Cross** on the native Total Score screen. Odyssey adds that score to the run tally and advances through the results prompts. The tally counts each completed wave once and is saved with the run. Existing runs start their tally at zero because prior results were never stored.
- After each wave you win, choose an upgrade and an item. The last wave awards the full chapter prize. The next briefing starts a two-second countdown. **Circle** pauses it for changes. **Cross** starts the battle immediately. During the tally, Circle hands back the original results controls. If manual controls appear, choose **Character Select** and confirm Yes. If the game cannot determine a winner, use Left or Right and Cross to report the result or Circle to replay. In solo play, if every opponent is retired and no grade appears for about 15 seconds at 30 FPS, Odyssey saves your win and opens the reward cards. No score is invented. If you are still in the arena after choosing your rewards, resume and select **Options → Character Select** to continue.
- Each encounter chooses a stage from its story Part, including during a Page Break. Some Parts only have one matching arena. Automatic stage navigation assumes the carousel starts on Joestar Residence.

## Costumes

On the matchup screen, press any D-pad direction to open Costume Select. Left and Right change the costume. Up and Down cycle through colors A, B, C and D. Cross equips the selection, Circle cancels, and Cross on the matchup screen starts the fight. Color A uses the original thumbnail. Colors B through D approximate the palette from the costume textures. The 52 fighters have 157 outfits and 628 outfit and color combinations in total. Version 3 saves retain their selected models and colors.

Custom Run remembers the equipped costume through saves and new encounters. Random Fights starts each encounter in the new lead's default costume and lets you change it before fighting. The other fighters get randomized costumes and colors at the start of each encounter. A retry preserves those choices.

## Teams

Solo fighters have no placeholder partners. Odyssey uses 1v1, 1v2, 2v1 and 2v2 layouts. A three-fighter team winning crashed the game during the transition to results in live tests. Larger crews now fight in waves with carried health. In All Six Crusaders, DIO faces three pairs. When you play a crew member, your partners rotate in and the boss's HP budget is divided across waves. Choose one upgrade and one item between waves. Your fighter, remaining health and upgrades carry into the next wave. The final wave still awards one set of choices for a normal fight, three for a Page Break and five for the secret boss. Odyssey enemies have 10% less HP than in Preview 6.

## Items and saves

Triangle opens the inventory. Choose one item after each upgrade. Each defeated enemy gives an 18% chance of a drop, with one extra item per wave. A Beetle Arrow retries a loss at full health. A Memory Disc restores a run from the four most recent defeats in the archive. Open the archive with Square in setup. The Polaroid Camera rerolls upgrades. Salad restores carried health. The Red Stone and tea last for one wave.

The mode saves between choices in `infinite-rotation.dat` beside the game saves. The original filename keeps earlier saves accessible. Loading an older run regroups unfinished waves and maps its next stage to the story Part. The previous save is kept as `.bak`.

## Local build

The packaged launcher runs `scripts/rush_prepare.py` automatically. It builds menu artwork and palette caches from the installed EU game. Keep those caches local. The combat and save logic are in `src/rotation*.hpp`. The mode interface is in `gpu/shim/rotation_overlay.inl`. Compile `tests/test_rotation.cpp` as C++20 and run from the root with an existing out directory.

## Encounter notes

The 79 entries adapt story encounters to the playable cast. The [Calcutta encounter](https://jojowiki.com/Chapter_142) pairs Polnareff with Avdol against Hol Horse. [The fight in Rome](https://jojowiki.com/Rome) combines successive events and uses the fighters' own bodies. Some fights compress the order of events or omit unavailable characters. Stages match the Part and can stand in for other locations. For example, the Cairo rooftop also represents the mansion. Page Breaks are intentional crossovers.

Upgrades combine shared effects and character-specific names. The CPU uses the existing game logic. Specific encounters, transitions and end-of-battle detection still need playtesting.
