#!/usr/bin/env python3
"""Run production controller routing and handle lifecycle against mock SDL."""
from pathlib import Path
import ast
import mmap
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
preload = (ROOT.parents[1] / "pad-reconnect.c").read_text()


def function(signature):
    start = preload.index(signature + " {")
    end = preload.index("{", start) + 1
    depth = 1
    while depth:
        depth += (preload[end] == "{") - (preload[end] == "}")
        end += 1
    return preload[start:end]


prefix = "#define _GNU_SOURCE\n" + (ROOT.parents[1] / "pad-shm.h").read_text().replace("#pragma once\n", "", 1) + r'''
#include <assert.h>
#include <fcntl.h>
#include <strings.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct MmCoopJoystickGUID { unsigned char data[16]; } MmCoopJoystickGUID;
static int configured = 0, wanted = -1, pads[3] = {10,11,12};
static const char* pad_uniq(void) { return configured ? "assigned-pad" : NULL; }
static int find_index(const char* unused) { (void)unused; return wanted; }
static int real_num(void) { return 3; }
static int real_is(int index) { return index >= 0 && index < 3; }
static void* real_open(int index) { return real_is(index) ? &pads[index] : NULL; }
static MmCoopJoystickGUID real_guid(int index) {
    MmCoopJoystickGUID guid = {{0}}; guid.data[0] = index + 1; return guid;
}
static int real_attached(void* p) { return p != NULL; }
static int real_id(void* p) { return *(int*)p; }
static int real_device_id(int index) { return index + 10; }
static void* real_joystick(void* p) { return p; }
static void* sym(const char* name) {
    if (!strcmp(name,"SDL_NumJoysticks")) return real_num;
    if (!strcmp(name,"SDL_IsGameController")) return real_is;
    if (!strcmp(name,"SDL_GameControllerOpen")) return real_open;
    if (!strcmp(name,"SDL_JoystickGetDeviceGUID")) return real_guid;
    if (!strcmp(name,"SDL_JoystickInstanceID")) return real_id;
    if (!strcmp(name,"SDL_JoystickGetDeviceInstanceID")) return real_device_id;
    if (!strcmp(name,"SDL_GameControllerGetJoystick")) return real_joystick;
    if (!strcmp(name,"SDL_GameControllerGetAttached") || !strcmp(name,"SDL_JoystickGetAttached")) return real_attached;
    return NULL;
}
'''
production = "\n".join(function(signature) for signature in (
    "static void *virtual_pad(void)", "static int is_virtual(void *pointer)",
    "static int virtual_ready(void)",
    "static int assigned_index(void)", "static int mapped_index(int index)",
    "int SDL_NumJoysticks(void)", "int SDL_IsGameController(int index)",
    "MmCoopJoystickGUID SDL_JoystickGetDeviceGUID(int index)", "void *SDL_GameControllerOpen(int index)",
    "int SDL_JoystickGetAttached(void *joystick)", "int SDL_GameControllerGetAttached(void *controller)"))
checks = r'''
int main(void) {
    assert(SDL_NumJoysticks() == 3 && SDL_GameControllerOpen(2) == &pads[2]);
    configured = 1; wanted = 1;
    assert(SDL_NumJoysticks() == 1 && SDL_IsGameController(0) && !SDL_IsGameController(1));
    assert(SDL_GameControllerOpen(0) == &pads[1]);
    assert(SDL_JoystickGetDeviceGUID(0).data[0] == 2);
    assert(SDL_GameControllerGetAttached(&pads[1]) && !SDL_GameControllerGetAttached(&pads[0]));
    wanted = -1;
    assert(SDL_NumJoysticks() == 0 && !SDL_IsGameController(0));
    assert(SDL_GameControllerOpen(0) == NULL && SDL_JoystickGetDeviceGUID(0).data[0] == 0);
    assert(!SDL_GameControllerGetAttached(&pads[1]));
    wanted = 2;
    assert(SDL_NumJoysticks() == 1 && SDL_GameControllerOpen(0) == &pads[2]);
    assert(SDL_GameControllerGetAttached(&pads[2]) && !SDL_GameControllerGetAttached(&pads[1]));
    puts("PASS: assigned pad, missing-pad neutral routing, no other-player fallback, reconnect/reassignment");
}
'''

sdl = r'''
#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
using Uint32 = uint32_t;
struct SDL_GameController { int id, refs = 0; };
using SDL_Joystick = SDL_GameController;
struct SDL_JoystickGUID { unsigned char data[16]; };
#define SDL_memcmp std::memcmp
#define SDL_TICKS_PASSED(a,b) (static_cast<int32_t>((b)-(a)) <= 0)
Uint32 SDL_GetTicks();
int SDL_NumJoysticks();
int SDL_GameControllerGetAttached(SDL_GameController*);
void SDL_GameControllerClose(SDL_GameController*);
SDL_GameController* SDL_GameControllerOpen(int);
SDL_JoystickGUID SDL_JoystickGetDeviceGUID(int);
void SDL_JoystickGetGUIDString(SDL_JoystickGUID,char*,int);
int SDL_IsGameController(int);
SDL_Joystick* SDL_GameControllerGetJoystick(SDL_GameController*);
int SDL_JoystickInstanceID(SDL_Joystick*);
const char* SDL_GetError();
const char* SDL_GameControllerName(SDL_GameController*);
'''
manager_test = r'''
#include "ship/controller/physicaldevice/ConnectedPhysicalDeviceManager.h"
#include <cassert>
#include <cstdio>
SDL_GameController pads[] = {{10,0},{11,0}};
int assigned = 0, opens = 0, closes = 0;
Uint32 now = 1;
Uint32 SDL_GetTicks() { return now; }
int SDL_NumJoysticks() { return assigned >= 0 ? 1 : 0; }
int SDL_GameControllerGetAttached(SDL_GameController* p) { return assigned >= 0 && p == &pads[assigned]; }
void SDL_GameControllerClose(SDL_GameController* p) { assert(p->refs > 0); --p->refs; ++closes; }
SDL_GameController* SDL_GameControllerOpen(int) { if (assigned < 0) return nullptr; ++opens; ++pads[assigned].refs; return &pads[assigned]; }
SDL_JoystickGUID SDL_JoystickGetDeviceGUID(int) { SDL_JoystickGUID guid = {}; guid.data[0] = 1; return guid; }
void SDL_JoystickGetGUIDString(SDL_JoystickGUID,char* out,int size) { std::snprintf(out,size,"mock"); }
int SDL_IsGameController(int) { return assigned >= 0; }
SDL_Joystick* SDL_GameControllerGetJoystick(SDL_GameController* p) { return p; }
int SDL_JoystickInstanceID(SDL_Joystick* p) { return p->id; }
const char* SDL_GetError() { return "mock"; }
const char* SDL_GameControllerName(SDL_GameController*) { return "Pro Controller"; }
int main() {
    {
        Ship::ConnectedPhysicalDeviceManager manager;
        assert(manager.GetConnectedSDLGamepadsForPort(0).at(10) == &pads[0]);
        for (int event = 0; event < 50; ++event) manager.RefreshConnectedSDLGamepads();
        assert(pads[0].refs == 1 && opens - closes == 1);
        assigned = 1; // No physical hotplug event: launcher reassigned to an existing pad.
        auto rebound = manager.GetConnectedSDLGamepadsForPort(0);
        assert(rebound.size() == 1 && rebound.at(11) == &pads[1] && pads[0].refs == 0);
        assigned = -1;
        assert(manager.GetConnectedSDLGamepadsForPort(0).empty());
        assert(pads[1].refs == 0);
        int previousOpens = opens;
        for (int frame = 0; frame < 50; ++frame) assert(manager.GetConnectedSDLGamepadsForPort(0).empty());
        assert(opens == previousOpens);
        assigned = 0; now += 201; // Reappear/reassign while no stale handle remains.
        assert(manager.GetConnectedSDLGamepadsForPort(0).at(10) == &pads[0]);
        assert(manager.GetConnectedSDLGamepadsForPort(1).empty());
    }
    assert(opens == closes && pads[0].refs == 0 && pads[1].refs == 0);
    puts("PASS: detached-state filtering, reconnect without hotplug, bounded empty polling, balanced SDL handles");
}
'''
with tempfile.TemporaryDirectory(prefix="mm-controller-reconnect-test-") as temporary:
    directory = Path(temporary)
    c = directory / "preload.c"
    c.write_text(prefix + production + checks)
    binary = directory / "preload"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
    launcher_tree = ast.parse((ROOT.parents[1] / "mm-coop").read_text())
    copier = next(node for node in launcher_tree.body if isinstance(node, ast.FunctionDef) and node.name == "preload_library")
    cached = directory / ".cache/mm-coop/pad-reconnect.so"
    cached.parent.mkdir(parents=True)
    cached.write_bytes(b"previous mapped library")
    new_library = directory / "new-library.so"
    new_library.write_bytes(b"new replacement library with different bytes")
    namespace = dict(Path=Path, shutil=shutil, os=os, tempfile=tempfile,
                     ensure_pad_reconnect=lambda: None, CURRENT={"id": "mm"}, HOME=directory,
                     PAD_RECONNECT_SO=new_library)
    exec(compile(ast.Module(body=[copier], type_ignores=[]), "mm-coop", "exec"), namespace)
    with cached.open("rb") as opened, mmap.mmap(opened.fileno(), 0, access=mmap.ACCESS_READ) as mapped:
        assert namespace["preload_library"]() == cached
        assert cached.read_bytes() == new_library.read_bytes()
        assert mapped[:] == b"previous mapped library"
    print("PASS: launcher updates preserve libraries mapped by running windows")
    (directory / "SDL2").mkdir()
    (directory / "SDL2/SDL.h").write_text(sdl)
    (directory / "spdlog").mkdir()
    (directory / "spdlog/spdlog.h").write_text("#define SPDLOG_WARN(...)\n#define SPDLOG_ERROR(...)\n")
    cpp = directory / "manager.cpp"
    cpp.write_text(manager_test)
    binary = directory / "manager"
    lus = ROOT / "libultraship"
    subprocess.run(["c++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
                    "-I", str(directory), "-I", str(lus / "include"), str(cpp),
                    str(lus / "src/ship/controller/physicaldevice/ConnectedPhysicalDeviceManager.cpp"),
                    "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
