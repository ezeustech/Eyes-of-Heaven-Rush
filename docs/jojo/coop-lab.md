# Rush Party • Two-player preview

Two PCs, two cameras and one Bizarre Odyssey run. The host owns the run and picks the encounters and rewards. The guest plays the partner. This is an experimental Internet and LAN build. The preview has its own settings and saves. It checks for new Party releases when opened and installs verified updates while idle. Both options are on by default in Advanced.

## Connect

1. Each player extracts the same preview ZIP to a writable folder and opens **PS4Port.exe**. Under **Game**, select **Import PKG** for your own supported EU CUSA04909 version 1.00 dump, or browse to an extracted folder. Choose a separate destination for the game. Allow 10 GiB for the game and 5 GiB for Rush. Enable **Bizarre Odyssey** and **Rush Combat** on Home.
2. Open **Party & friends** on both PCs. Enter display names. Leave **Host via** set to **Internet**. There is no VPN, account or router setup. To play locally instead, select the host's LAN address.
3. On the host, press **Host party** and wait for the R2 code. **Copy invite** and send it privately. One guest can use it within ten minutes. Anyone with an unrestricted invite can join first.
4. The guest copies the full invite and clicks **Join party**. An empty invite field uses the clipboard when clicked. The guest can also paste the code and press Enter. Check the name and friend code. Both players click **Ready**. This authorizes the host to launch both local games using **Start together**. Keep both launchers open. Party sessions use Rush Combat, Odyssey and 30 FPS.
5. **Start together** automatically opens Bizarre Odyssey after the title call. The host chooses a run and confirms the fight. The guest gets a separate **Player 2** screen. If a dialog interrupts startup, dismiss it and enter **Free Battle** on that PC. In solo play, press **Square** or **F** in Free Battle as usual. Use the D-pad or L1/R1 to pick a fighter, then confirm. Choose a costume with Left/Right and a color with Up/Down. Confirm **Ready** to lock in for this fight. Choose again at the start of each chapter. Your fighter and outfit carry over to reinforcements. When both games acknowledge the matchup, preparation starts.
6. Let both intros play through. Avoid skipping cutscenes or pausing on one PC. The party tally uses the host's score and advances automatically. The host chooses rewards. If the guest is still in combat after the host finishes and a rejoin prompt appears, use **Options > Character Select > Yes** on the guest PC. Leave the host on the Odyssey screen. If the link itself has dropped, exit the game and create a fresh party.

## Party Preview 7

Update both PCs to **0.1.0-party.7** before creating a party so enemy health matches. The host chooses an upgrade and an item before each reinforcement wave. The final wave still grants the full chapter reward. Solo play also gains a recovery path for stalled wins. Each player can toggle **Anime textures** separately in **Mods & settings**. See the [Preview 6 notes](https://github.com/ezeustech/Eyes-of-Heaven-Rush/releases/tag/v0.1.0-party.6) for local import instructions. The multiplayer stream includes no textures.

## Friends

Use **Add teammate** while connected, or exchange **Copy friend code** values and enter the other person's code and a nickname under **Add friend**. The list is local to each Windows account. **Host for friend** restricts the new invite to that saved identity. Send the new invite separately. **Remove** deletes only your local entry.

A friend code identifies a player. An Internet invite contains the temporary endpoint identity, relay region and joining secret. A LAN invite contains a private address and secret. Keep invitations private and never share your identity.key file or an installed folder. Send only the clean preview ZIP.

## Troubleshooting

- Use the same preview on both PCs. If an invite fails, check whether it expired, was already used, or was restricted to another friend. An R2 code requires Internet access. R1 codes require a reachable private address on TCP port 31876.
- Internet play uses [iroh](https://docs.iroh.computer/deployment/security-privacy) with an ephemeral endpoint and shared n0 relays. A direct connection is attempted automatically. The launcher shows the selected route and estimated round-trip latency. Relays can see traffic metadata. Peers can learn each other's IP addresses. Only share invites with trusted players.
- If the relay service is blocked or unavailable, try again later or use the LAN option on a shared network.
- The guest uses the second allied fighter. The guest can choose any of the 52 fighters, including the same fighter as the host. Choose different colors to tell matching fighters apart. The main solo save stays separate. The host uses odyssey-pair.dat. Guest progress is temporary.
- If the fight times out, the host should confirm the win or loss shown on the results screen. The guest may need to confirm their character and outfit again. The host sends the accepted commands for both players, enemy decisions, targets, health, damage results, battle rolls and movement. Each PC still simulates combat locally. Close hits, animations and results can diverge, especially on higher latency connections. The guest sees a dedicated 2P health meter. The native Partner marker can still appear. This is a test build. Long runs, high latency and recovery after a disconnect need more testing.
- The source tree includes tests/test_rush_internet.py (set RUSH_TEST_INTERNET=1 to exercise live endpoints), tests/test_party.py, tests/test_odyssey_round.cpp, tests/test_odyssey_coop.c and tests/test_rotation.cpp. Build using packaging/windows/package.sh with the preview runtime. No game assets, player profiles or save files belong in a distribution archive.

Based on the original [jojo-eoh-pc-poc](https://github.com/bryanclaudio2010-collab/jojo-eoh-pc-poc) and its contributors. See README.md and LICENSE for credits and licensing.
