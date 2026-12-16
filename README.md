<p align="center">
  <img src="docs/rush-banner.svg" width="100%" alt="Eyes of Heaven Rush — Bizarre Odyssey and Rush Combat">
</p>

<p align="center">
  <a href="https://github.com/ezeustech/Eyes-of-Heaven-Rush/releases/latest/download/Eyes-of-Heaven-Rush-win64.zip"><img alt="Download for Windows x64" src="https://img.shields.io/badge/Download-Windows_x64-59e6ce?style=for-the-badge&amp;labelColor=101e34"></a>
  <a href="https://github.com/ezeustech/Eyes-of-Heaven-Rush/releases/latest"><img alt="Release notes" src="https://img.shields.io/github/v/release/ezeustech/Eyes-of-Heaven-Rush?style=for-the-badge&amp;color=ffcf73&amp;labelColor=101e34&amp;label=Preview"></a>
  <a href="LICENSE"><img alt="GPL version 2" src="https://img.shields.io/badge/License-GPL_2.0-cedae5?style=for-the-badge&amp;labelColor=101e34"></a>
</p>

<p align="center">
  <a href="#quick-start">Quick start</a> &nbsp; · &nbsp;
  <a href="docs/jojo/infinite-rotation.md">Odyssey guide</a> &nbsp; · &nbsp;
  <a href="docs/jojo/rush-combat.md">Combat changes</a> &nbsp; · &nbsp;
  <a href="#troubleshooting">Troubleshooting</a> &nbsp; · &nbsp;
  <a href="#credits">Credits</a>
</p>

**Eyes of Heaven Rush** is a community Windows launcher and runtime for *JoJo’s Bizarre Adventure: Eyes of Heaven*. Build a run across eight Parts, tune the pace of combat, or play with both mods turned off.

> [!IMPORTANT]
> Bring your own decrypted PS4 **EU CUSA04909, version 1.00** game folder. This project contains no game, keys, music or character art. The PS3 version is incompatible.

> [!TIP]
> **Playing with a friend?** [Download Party Preview for Windows x64](https://github.com/ezeustech/Eyes-of-Heaven-Rush/releases/download/v0.1.0-party.3/Rush-Party-Internet.zip) · [Setup and known issues](https://github.com/ezeustech/Eyes-of-Heaven-Rush/releases/tag/v0.1.0-party.3)
>
> Each player opens **PS4Port.exe → Game → Import PKG** and supplies their own supported EU 1.00 dump. Enable both mods, then join through **Party & friends**. The preview updates automatically on its own channel. Internet combat sync is experimental.

## Quick start

1. **[Download the Windows ZIP](https://github.com/ezeustech/Eyes-of-Heaven-Rush/releases/latest/download/Eyes-of-Heaven-Rush-win64.zip)** and extract it to a writable folder. Use Windows x64 with a Vulkan graphics driver. Leave at least 4 GB free for mod data.
2. Open **PS4Port.exe**. Under **Game**, select the folder containing `eboot.bin`, `sce_sys`, `sce_module` and `data`.
3. On **Home**, choose your mods and press **Play**. The first launch builds local caches. Keep the original game folder available.
4. For a run, go to **Mode Select → Free Battle**, highlight **1P vs COM** and press **Square** (Xbox **X**, keyboard **F**). Choose **Random Fights** or **Custom Run**.

The launcher checks GitHub when it opens. When idle it can download a new release, verify the SHA-256 digest from GitHub and restart. Change either preference in **Advanced**. Updates preserve your saves and settings.

## Two independent mods

| Home switch | What changes | Works on its own |
| :--- | :--- | :--- |
| **[Bizarre Odyssey](docs/jojo/infinite-rotation.md)** | Endless runs, character builds, item drops, revivals and a cumulative score | Yes. With stock combat, time-extension cards grant evasion instead. |
| **[Rush Combat](docs/jojo/rush-combat.md)** | Double base health, quicker get-ups, less braking after a dash, retuned attacks and a responsive duel camera | Yes. Applies to ordinary battles too. |

Switches take effect on your next launch. Turn both off for the original fight rules with the launcher's display, controller, startup and volume settings.

### Bizarre Odyssey

**52 fighters &nbsp; / &nbsp; 79 encounters &nbsp; / &nbsp; 157 outfits &nbsp; / &nbsp; 4 difficulties**

Pick a fighter and follow their story, or change leads between encounters and build around shared upgrades. Choose a costume and color before the fight. Opponents roll their own looks. Larger crews rotate through waves of up to two fighters per side.

| Chapter | Chance | What you face | Win reward |
| :--- | ---: | :--- | :--- |
| Story | 57% | A matchup drawn from the selected encounter pool | 1 upgrade |
| Page Break | 33% | A harder fight across Parts | 3 upgrades |
| Secret boss | 10% | A solo encounter with the story boss | 5 upgrades |

Every upgrade comes with a separate item pick. **Triangle** opens the inventory. **Cross** on Total Score adds the wave to your tally. Between fights, your build and score are saved automatically. [See controls, revival items and team rules →](docs/jojo/infinite-rotation.md)

### Rush Combat

Use **L2 + R2** for a defensive Flash Burst. It recharges over 30 seconds of active battle time. Offensive Flash Cancels use the original partial spend. Time powers have separate duration and cooldown rules. [Read the fighter and camera changes →](docs/jojo/rush-combat.md)

## Preview status

| Feature | Status |
| :--- | :--- |
| 30 FPS | Default and recommended |
| 60 and 120 FPS caps | **In development.** Speed, effects, audio and physics can drift. [Timing notes](docs/jojo/native-120-findings.md) |
| Recolor previews | Approximate, sampled from the installed costume textures |
| Multiplayer | Stable is single-player. The separate Party preview supports two PCs. |

## Troubleshooting

- **Can't see Odyssey?** Enable it on Home and relaunch. Press Square while **1P vs COM** is highlighted, before entering Character Select.
- **A fight runs too fast or effects linger?** Set **Mods & settings → FPS cap → 30 FPS** and restart.
- **Preparation stopped?** Check the region, game version and free space on the launcher drive. Rush Combat needs a clean `data0.cpk` to build its own copy.
- **Need to back up a run?** Close the game and copy the saves directory from **Game**. The default is `user` next to the launcher. Odyssey uses `infinite-rotation.dat` and its `.bak` backup.
- **Found a crash?** [Open a report](https://github.com/ezeustech/Eyes-of-Heaven-Rush/issues/new/choose) with the release, active mods, FPS, matchup and last action. Remove personal paths from log excerpts. Keep game files and saves private.

## Credits

Rush builds directly on **[bryanclaudio2010-collab/jojo-eoh-pc-poc](https://github.com/bryanclaudio2010-collab/jojo-eoh-pc-poc)**. Thank you to the original Eyes of Heaven PC project for the loader, launcher and runtime that made this work possible.

The codebase descends from **Mevlock**’s fork of **SuperMedo**’s Uncharted PC port and earlier Bloodborne work. The Vulkan renderer derives from **[shadPS4](https://github.com/shadps4-emu/shadPS4)**. See the [Windows build guide](packaging/windows/README.md), [license](LICENSE) and [third-party notices](packaging/windows/licenses).

This is an unofficial fan project. The game and its assets belong to their respective owners. There is no affiliation with Sony Interactive Entertainment, CyberConnect2 or Bandai Namco.
