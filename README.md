# Majora's Mask Couch

Local couch co-op for Majora's Mask. Up to four players, each in their own window, on one machine.

This project is couch co-op only. The host listens on `127.0.0.1:8082`. A change that binds any other address, adds a relay, or adds internet play is out of scope.

You supply your own Majora's Mask dump. This repository does not contain the game, a ROM, or generated `.o2r` archives.

## What is in this repo

The launcher, the costume selector, and the costume set. On first build, `fetch-2ship.py` downloads [2 Ship 2 Harkinian](https://github.com/HarbourMasters/2ship2harkinian) at commit `8a24047fb` (CC0) and applies the couch changes in `patches/` and `overlay/`. That port builds on Windows, macOS, and Linux. This repo does too.

## Play

Put your own Majora's Mask dump in `rom/`. Any `.z64` or `.n64` name is fine.

Windows needs Visual Studio 2022 with the C++ tools, CMake, Git, and Python. Ninja is optional. From this folder:

```bat
py -3 fetch-2ship.py
py -3 mm-coop
```

macOS needs the Xcode tools plus `sdl2 libpng glew ninja cmake nlohmann-json libzip` from Homebrew or MacPorts.

```bash
python3 fetch-2ship.py
python3 mm-coop
```

Linux needs git, cmake, ninja, python3, and the 2 Ship libraries. On Debian or Ubuntu:

```bash
sudo apt-get install gcc g++ git cmake ninja-build python3 lsb-release libsdl2-dev libpng-dev libsdl2-net-dev libzip-dev zipcmp zipmerge ziptool nlohmann-json3-dev libtinyxml2-dev libspdlog-dev libopengl-dev libopus-dev libopusfile-dev libogg-dev libvorbis-dev
./fetch-2ship.sh
./launch-mm.sh
```

One window starts. Hold Start for 5 seconds on another controller to add that player. Hold Start for 5 seconds on that player's controller to drop them. Music stays on player 1.

`mm-coop --two`, `--three`, and `--four` start that many seats directly.

On Linux, `./launch-mm.sh` also puts the seats in one KWin window, `./install-desktop.sh` adds a desktop entry, and `pad-reconnect.c` keeps each window on its own controller. Those three are the Linux seat tools. The build and the four-process session are the same on Windows and macOS.

## Costumes

The selector reads `models/costumes/catalog.json`. Each seat's model is chosen from that catalog. `mm_costumes.py` rebuilds the catalog from the packs under `models/`.

## Build pin

| Piece | Commit |
|---|---|
| 2 Ship 2 Harkinian | `8a24047fbce8915993804e7819f4df4fa591551f` |
| libultraship (submodule at that commit) | `7cb10226e7875ec48ceec2f841d00afd84eef964` |

`src/` is created by the fetch script and is not part of the release. Re-running `fetch-2ship.py` resets `src/` to this pin and reapplies the couch changes. The compiled `build-cmake/` directory is kept.

Version 1.0.1.
