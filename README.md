# Majora's Mask Couch

People on one couch, playing one copy of Majora's Mask.

You bring your own ROM. This download does not include the game. The game is Nintendo's. All credit belongs to Nintendo.

## Couch co-op only

The people playing are on the same couch.

More players on a real local network, in that same place, are welcome. Raising the player count is easy.

Two people who are not on the same couch break the ethical rule and the legal rule. Those two rules are a deadlock by design. A forwarded port, a virtual LAN, a relay, a rented server, or a friend somewhere else does not get past either one.

I condemn anyone who profits from this.

## Play

Run the launcher and choose your ROM.

- Windows: double-click `Couch.bat`
- Mac: `python3 mm-coop`
- Linux: `./launch-mm.sh`

The first time, it builds the game after you pick the file. That takes a while. The next time, it just starts.

Hold Start for 5 seconds to join. Hold Start for 5 seconds to leave. Everyone doing that is sitting at the same machine.

## If it says something is missing

Windows needs Python, Git, CMake, and Visual Studio 2022 with the C++ tools.

Mac needs Python, Git, CMake, Ninja, the Xcode tools, and `sdl2 libpng glew nlohmann-json libzip`.

Linux, on Debian or Ubuntu:

```bash
sudo apt-get install python3 git cmake ninja-build gcc g++ libsdl2-dev libpng-dev libsdl2-net-dev libzip-dev zipcmp zipmerge ziptool nlohmann-json3-dev libtinyxml2-dev libspdlog-dev libopengl-dev libopus-dev libopusfile-dev libogg-dev libvorbis-dev
```

Then run the launcher again and choose the ROM.
