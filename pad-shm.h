#pragma once
#include <stdint.h>

/* Latest-state mailbox shared by pad-bridge and the game preload.
 * The bridge is the only process that opens the controllers. Games read
 * this snapshot and never touch the Bluetooth device. */

#define PAD_SHM_NAME "/mm_coop_pads"
#define PAD_SHM_MAGIC 0x4D4D5031u
#define PAD_SLOTS 8
#define PAD_BUTTONS 21
#define PAD_AXES 6
#define PAD_UNIQ_LEN 32

struct PadSlot {
    uint32_t seq; /* seqlock: odd while the bridge is writing, even when stable */
    uint32_t alive;
    int64_t updated_us;
    char uniq[PAD_UNIQ_LEN];
    uint8_t buttons[PAD_BUTTONS];
    int16_t axes[PAD_AXES];
    uint32_t rumble_seq;
    uint16_t rumble_low;
    uint16_t rumble_high;
    uint16_t reserved;
    uint32_t rumble_ms;
};

struct PadShm {
    uint32_t magic;
    uint32_t reserved;
    struct PadSlot slots[PAD_SLOTS];
};
