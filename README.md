# Majora's Mask Couch

Four people on one couch, one machine, one copy of Majora's Mask.

You bring your own ROM. This download does not include the game.

## Couch co-op only

This is for people in the same room. The seats talk to each other on that one computer and nowhere else.

Playing this online breaks the ethical rule of the project. That means port forwarding, a virtual LAN, a relay, a rented server, or sending the game to a friend who is not in the room. The ROM stays at home. This project is not a way to play Majora's Mask over the internet, and it will not grow one.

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
