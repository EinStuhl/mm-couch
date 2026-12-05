# Contributing

To play, run the launcher and choose your ROM. This page is for changing the code.

This is same-room couch co-op. The seats talk only to `127.0.0.1` on the machine they are running on. Playing it online breaks the ethical rule of the project: port forwarding, a virtual LAN, a relay, or a server for someone who is not in the room. A change that does any of that will be closed.

One process per player. Do not merge the four games into one process. Enemies and bosses run their own AI on each screen. Health and death are shared. Controllers go through `pad-reconnect.c` with `LD_PRELOAD`.

The launcher downloads 2 Ship and applies `patches/` plus `overlay/`. A fix belongs in the patch set for the module that owns the fact. `mm-coop` starts the seats. It does not grow new shared-world rules.

A packet layout change bumps `kProfileProtocol` in `CoopInternal.h`. Every seat has to be that build.

## Where a bug goes

| What broke | Edit |
|---|---|
| Connect, hello, protocol mismatch | `CoopNet.cpp` |
| Puppet pose, push, body size | `CoopPose.cpp` |
| Inventory, scene flags, cycle, fairies, hearts, bank packets | `CoopProgress.cpp`. Flag merge rules stay in `ProgressSyncRules.h`. The rupee file stays in `SharedBankStore.h`. |
| Time of day, Song of Time, double time | `CoopClock.cpp`. Publish a new `clockGen`. |
| Props, boxes, scene samples, which actors move | `CoopActors.cpp` |
| Enemy health, death, a player stuck after a hit | `CoopCombat.cpp` |
| Horse claim or shared mount | `CoopHorses.cpp` |
| Ranch invasion phase, aliens, win or loss | `CoopRanch.cpp` and `RanchSync.h` |
| A cutscene still offered after its week flag is set | A row in `QuestReactions.h` |
| Costume or file-select appearance | `MmCoopCostume.cpp` and `models/costumes/` |
| Controller filter or window launch | `pad-reconnect.c`, `mm-coop` |

Those paths live in the downloaded tree after `./fetch-2ship.sh`, under `src/mm/2s2h/Multiplayer/`. The matching sources in this repo are `overlay/` for files 2 Ship does not have, and `patches/2ship.patch` for edits to files it does.

CMake picks up sources under `mm/2s2h` with a glob, so a new `.cpp` needs a reconfigure. An edit to an existing module does not.

Regression tests live in `overlay/tests/`. Run the test that covers the module you touched.
