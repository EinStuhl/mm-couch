#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

/* Each window uses 2ship's own controller reads. This library only hides
 * the other players' pads, so SDL_GameControllerOpen sees one controller.
 *
 * MM_COOP_PAD_FILE is re-read while the game is running, so a launcher can
 * point this window at a different controller without restarting it.
 * MM_COOP_PAD_UNIQ is the address from process start, used when the file
 * is missing. */

static void *virtual_pad(void);
static int is_virtual(void *pointer);
static int virtual_ready(void);

static const char *pad_uniq(void) {
    static char file_buf[64];
    static int file_mode = -1;
    static const char *path;
    static struct timespec checked;
    static int have_file_buf;

    if (file_mode < 0) {
        path = getenv("MM_COOP_PAD_FILE");
        file_mode = (path && path[0]) ? 1 : 0;
        checked.tv_sec = 0;
        checked.tv_nsec = 0;
    }
    if (file_mode) {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        long elapsed_ms = (now.tv_sec - checked.tv_sec) * 1000L
            + (now.tv_nsec - checked.tv_nsec) / 1000000L;
        if (!(have_file_buf && elapsed_ms >= 0 && elapsed_ms < 200)) {
            checked = now;
            FILE *file = fopen(path, "r");
            if (file) {
                char line[80];
                if (fgets(line, sizeof line, file)) {
                    size_t len = strcspn(line, "\r\n \t");
                    if (len >= sizeof file_buf)
                        len = sizeof file_buf - 1;
                    memcpy(file_buf, line, len);
                    file_buf[len] = 0;
                    have_file_buf = 1;
                }
                fclose(file);
            }
        }
        if (have_file_buf && file_buf[0])
            return file_buf;
    }
    const char *uniq = getenv("MM_COOP_PAD_UNIQ");
    if (!uniq || !uniq[0]) return NULL;
    return uniq;
}

/* The input plugin loads SDL as a local dependency, so RTLD_NEXT from this
 * preload cannot see SDL_JoystickOpen and a NULL return aborts emulation. */
static void *sym(const char *name) {
    static void *sdl;
    static int tried;
    if (!tried) {
        tried = 1;
        sdl = dlopen("libSDL2-2.0.so.0", RTLD_LAZY | RTLD_NOLOAD);
        if (!sdl)
            sdl = dlopen("libSDL2-2.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    }
    void *fn = sdl ? dlsym(sdl, name) : NULL;
    if (!fn)
        fn = dlsym(RTLD_NEXT, name);
    return fn;
}

static void *virtual_pad(void) {
    static int storage;
    return &storage;
}

static int is_virtual(void *pointer) {
    return pointer != NULL && pointer == virtual_pad();
}

static int virtual_ready(void) {
    return 0;
}

static int read_hid_uniq(const char *uevent_path, char *out, size_t outlen) {
    FILE *file = fopen(uevent_path, "r");
    if (!file) return 0;
    char line[256];
    int found = 0;
    while (fgets(line, sizeof line, file)) {
        if (strncmp(line, "HID_UNIQ=", 9) != 0) continue;
        size_t len = strcspn(line + 9, "\r\n");
        if (len >= outlen) len = outlen - 1;
        memcpy(out, line + 9, len);
        out[len] = 0;
        found = out[0] != 0;
        break;
    }
    fclose(file);
    return found;
}

static int uniq_of_node(const char *sys_dir, char *out, size_t outlen) {
    char path[512];
    const char *tails[] = {
        "/device/uevent",
        "/device/device/uevent",
        "/device/device/device/uevent",
        "/uevent",
    };
    for (size_t i = 0; i < sizeof tails / sizeof tails[0]; i++) {
        snprintf(path, sizeof path, "%s%s", sys_dir, tails[i]);
        if (read_hid_uniq(path, out, outlen)) return 1;
    }
    return 0;
}

static int uniq_of_devpath(const char *devpath, char *out, size_t outlen);

static int path_is_foreign_pad(const char *path) {
    const char *uniq;
    const char *base;
    char full[512];
    char got[64];
    if (!path || path[0] != '/') return 0;
    if (strncmp(path, "/dev/hidraw", 11) != 0 && strncmp(path, "/dev/input/", 11) != 0) return 0;
    uniq = pad_uniq();
    if (!uniq) return 0;
    base = strrchr(path, '/');
    base = base ? base + 1 : path;
    if (strncmp(base, "hidraw", 6) != 0 && strncmp(base, "event", 5) != 0 && strncmp(base, "js", 2) != 0)
        return 0;
    snprintf(full, sizeof full, "%s", path);
    if (!uniq_of_devpath(full, got, sizeof got)) return 0;
    return strcasecmp(got, uniq) != 0;
}

static void note_foreign_open(const char *path) {
    (void)path;
}

static int reject_foreign(const char *path) {
    if (!path_is_foreign_pad(path)) return 0;
    note_foreign_open(path);
    errno = ENODEV;
    return 1;
}

static void note_owned_open(const char *path) {
    (void)path;
}

static int sys_openat(int dirfd, const char *path, int flags, mode_t mode) {
    return (int)syscall(SYS_openat, dirfd, path, flags, mode);
}

int open(const char *path, int flags, ...) {
    mode_t mode = 0;
    va_list ap;
    if (flags & O_CREAT) {
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        va_end(ap);
    }
    if (reject_foreign(path)) return -1;
    note_owned_open(path);
    return sys_openat(AT_FDCWD, path, flags, mode);
}

int open64(const char *path, int flags, ...) {
    mode_t mode = 0;
    va_list ap;
    if (flags & O_CREAT) {
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        va_end(ap);
    }
    if (reject_foreign(path)) return -1;
    note_owned_open(path);
    return sys_openat(AT_FDCWD, path, flags, mode);
}

int openat(int dirfd, const char *path, int flags, ...) {
    mode_t mode = 0;
    va_list ap;
    if (flags & O_CREAT) {
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        va_end(ap);
    }
    if (path[0] == '/' && reject_foreign(path)) return -1;
    if (path[0] == '/') note_owned_open(path);
    return sys_openat(dirfd, path, flags, mode);
}

static int uniq_of_devpath(const char *devpath, char *out, size_t outlen) {
    const char *base = strrchr(devpath, '/');
    base = base ? base + 1 : devpath;
    char sys_dir[512];
    if (strncmp(base, "hidraw", 6) == 0)
        snprintf(sys_dir, sizeof sys_dir, "/sys/class/hidraw/%s", base);
    else if (strncmp(base, "event", 5) == 0)
        snprintf(sys_dir, sizeof sys_dir, "/sys/class/input/%s", base);
    else
        return 0;
    return uniq_of_node(sys_dir, out, outlen);
}

static int find_index(const char *uniq) {
    static int cached_index = -2;
    static char cached_uniq[64];
    static struct timespec cached_at;

    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    long elapsed_ms = (now.tv_sec - cached_at.tv_sec) * 1000L
        + (now.tv_nsec - cached_at.tv_nsec) / 1000000L;
    if (cached_index != -2 && strcasecmp(cached_uniq, uniq) == 0 && elapsed_ms >= 0 && elapsed_ms < 200)
        return cached_index;

    int (*num)(void) = sym("SDL_NumJoysticks");
    const char *(*path_for)(int) = sym("SDL_JoystickPathForIndex");
    int found = -1;
    if (num && path_for) {
        int count = num();
        for (int i = 0; i < count; i++) {
            const char *path = path_for(i);
            char got[64];
            if (!path || !uniq_of_devpath(path, got, sizeof got)) continue;
            if (strcasecmp(got, uniq) == 0) {
                found = i;
                break;
            }
        }
    }
    snprintf(cached_uniq, sizeof cached_uniq, "%s", uniq);
    cached_at = now;
    cached_index = found;
    return found;
}

int SDL_JoystickGetAttached(void *joystick) {
    if (is_virtual(joystick)) return virtual_ready();
    /* A direct SDL handle is stale once the bridge is publishing this pad. */
    if (virtual_ready()) return 0;
    int (*real_attached)(void *) = sym("SDL_JoystickGetAttached");
    if (!real_attached) return 0;
    if (!joystick) return 0;
    const char *uniq = pad_uniq();
    if (!uniq) return real_attached(joystick);

    static int in_hook = 0;
    if (in_hook) return real_attached(joystick);
    in_hook = 1;
    int index = find_index(uniq);
    int (*instance_id)(void *) = sym("SDL_JoystickInstanceID");
    int (*device_instance)(int) = sym("SDL_JoystickGetDeviceInstanceID");
    int current = (index >= 0 && device_instance) ? device_instance(index) : -1;
    int mine = instance_id ? instance_id(joystick) : -1;
    in_hook = 0;
    if (index < 0 || mine != current) return 0;
    return real_attached(joystick);
}

void *SDL_JoystickOpen(int index) {
    void *(*real_open)(int) = sym("SDL_JoystickOpen");
    if (!real_open) return NULL;
    const char *uniq = pad_uniq();
    if (!uniq) return real_open(index);
    if (virtual_ready()) return virtual_pad();

    static int in_hook = 0;
    if (in_hook) return real_open(index);
    in_hook = 1;
    int want = find_index(uniq);
    in_hook = 0;
    /* Pad not visible yet: open the index mupen asked for. Returning NULL
     * here is an empty SDL error, which ModLoader turns into a fatal exit. */
    if (want < 0) return real_open(index);
    return real_open(want);
}

/* 2ship walks SDL_NumJoysticks() and opens every gamecontroller. Collapse that
 * list to the assigned Pro Controller so each window only reads its own pad. */

typedef struct MmCoopJoystickGUID {
    unsigned char data[16];
} MmCoopJoystickGUID;

static int assigned_index(void) {
    const char *uniq = pad_uniq();
    if (!uniq) return -1;
    return find_index(uniq);
}

static int mapped_index(int index) {
    int want = assigned_index();
    if (want < 0) return index;
    if (index == 0) return want;
    return index;
}

int SDL_NumJoysticks(void) {
    if (pad_uniq() && virtual_ready()) return 1;
    int (*real_num)(void) = sym("SDL_NumJoysticks");
    if (!real_num) return 0;
    if (!pad_uniq()) return real_num();
    /* Losing this window's pad must not hand it another player's controller. */
    return assigned_index() >= 0 ? 1 : 0;
}

int SDL_IsGameController(int index) {
    if (pad_uniq() && virtual_ready()) return index == 0;
    int (*real_is)(int) = sym("SDL_IsGameController");
    if (!real_is) return 0;
    if (!pad_uniq()) return real_is(index);
    int want = assigned_index();
    if (want < 0) return 0;
    if (index != 0) return 0;
    return real_is(want);
}

MmCoopJoystickGUID SDL_JoystickGetDeviceGUID(int index) {
    MmCoopJoystickGUID (*real_guid)(int) = sym("SDL_JoystickGetDeviceGUID");
    MmCoopJoystickGUID zero;
    memset(&zero, 0, sizeof zero);
    if (pad_uniq() && virtual_ready()) {
        if (index == 0) zero.data[0] = 5;
        return zero;
    }
    if (!real_guid || (pad_uniq() && assigned_index() < 0)) return zero;
    return real_guid(mapped_index(index));
}

void *SDL_GameControllerOpen(int index) {
    if (pad_uniq() && virtual_ready()) return index == 0 ? virtual_pad() : NULL;
    void *(*real_open)(int) = sym("SDL_GameControllerOpen");
    if (!real_open) return NULL;
    int want = assigned_index();
    if (!pad_uniq()) return real_open(index);
    if (want < 0) return NULL;
    return real_open(want);
}

int SDL_GameControllerGetAttached(void *controller) {
    if (is_virtual(controller)) return virtual_ready();
    int (*real_attached)(void *) = sym("SDL_GameControllerGetAttached");
    void *(*get_joy)(void *) = sym("SDL_GameControllerGetJoystick");
    if (!real_attached) return 0;
    if (!controller || !get_joy) return real_attached ? real_attached(controller) : 0;
    return SDL_JoystickGetAttached(get_joy(controller));
}

