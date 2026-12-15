# Rush Party • Two-player preview

Two PCs, two cameras and one Bizarre Odyssey run. The host owns the run and picks the encounters and rewards. The guest plays the partner. This is an experimental direct connection. The preview has its own settings and saves, and automatic release updates are disabled.

## Connect

1. Both players extract the same preview ZIP into separate new folders on their own PCs. Each needs their own supported EU CUSA04909 version 1.00 game folder. Open PS4Port.exe and set it on the Game page. Run solo once to finish local preparation, then exit the game.
2. Open **Party & friends** on both PCs. Enter display names. For play from different homes, use a shared private VPN with direct peer reachability. On the same LAN use the host's LAN address. There is no public matchmaking or relay.
3. On the host, choose the address on that network and press **Host party**. **Copy invite** and send it privately. One guest can use it within ten minutes. Anyone with an unrestricted invite can join first.
4. The guest pastes the invite and clicks **Join party**. Check the name and friend code. Both players click **Ready**. This authorizes the host to launch both local games using **Start together**. Keep both launchers open. Party sessions use Rush Combat, Odyssey and 30 FPS.
5. Both players open **Free Battle** and leave **1P vs COM** highlighted. The host presses **Square** or **F**, then chooses a run and confirms the fight. The guest waits while the host chooses. When both games acknowledge the matchup, preparation starts.
6. Let both intros play through. Avoid skipping cutscenes or pausing on one PC. After a round, advance the score screen on both PCs. The host chooses rewards. Exit the game and create a fresh party if the two copies get out of step.

## Friends

Use **Add teammate** while connected, or exchange **Copy friend code** values and enter the other person's code and a nickname under **Add friend**. The list is local to each Windows account. **Host for friend** restricts the new invite to that saved identity. Send the new invite separately. **Remove** deletes only your local entry.

A friend code identifies a player. A party invite contains the private network address and the joining secret. Keep invitations private and never share your identity.key file or an installed folder. Send only the clean preview ZIP.

## Troubleshooting

- A failed join can mean the invite expired, was already used, belongs to another friend, or the selected address can't be reached. Check that both PCs run the same preview. The host listens on the selected private IPv4 address at TCP port 31876 only while waiting for a player.
- The guest uses the second allied fighter. Single-hero encounters get a supporting partner. The main solo save stays separate. The host uses odyssey-pair.dat. Guest progress is temporary.
- This preview exchanges controller inputs and follows host health and position updates. Enemy AI, attacks, camera-relative movement, the native HUD and results can disagree between PCs. The guest HUD can still mark the guest as Partner. This is a test build. Long runs, high latency and recovery after a disconnect need more testing.
- The source tree includes tests/test_party.py, tests/test_odyssey_round.cpp, tests/test_odyssey_coop.c and tests/test_rotation.cpp. Build using packaging/windows/package.sh with the preview runtime. No game assets, player profiles or save files belong in a distribution archive.

Based on the original [jojo-eoh-pc-poc](https://github.com/bryanclaudio2010-collab/jojo-eoh-pc-poc) and its contributors. See README.md and LICENSE for credits and licensing.
