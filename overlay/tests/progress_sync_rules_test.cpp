#include "2s2h/Multiplayer/ProgressSyncRules.h"

#include <cassert>
#include <cstdint>

using namespace ProgressSyncRules;

int main() {
    assert(NewOrCurrentCycle(3, 3));
    assert(NewOrCurrentCycle(4, 3));
    assert(!NewOrCurrentCycle(2, 3));
    assert(SameCycle(3, 3));
    assert(!SameCycle(2, 3));

    for (uint32_t local = 0; local <= 7; local++) {
        for (uint32_t remote = 0; remote <= 7; remote++) {
            uint32_t result = MergeLevel(0x80000000u | local, remote, 7u, 0);
            assert((result & 7u) == (local > remote ? local : remote));
            assert((result & 0x80000000u) != 0);
        }
    }
    for (uint32_t local = 0; local <= 3; local++) {
        for (uint32_t remote = 0; remote <= 3; remote++) {
            uint32_t result = MergeLevel(0x00000001u | (local << 28), remote << 28, 0xF0000000u, 28);
            assert(((result >> 28) & 0xFu) == (local > remote ? local : remote));
            assert((result & 1u) != 0);
        }
    }

    for (unsigned shift = 1; shift <= 16; shift += 5) {
        for (uint32_t local = 0; local <= 15; local++) {
            for (uint32_t remote = 0; remote <= 15; remote++) {
                uint32_t result = MergeFairyFountain(local << shift, remote << shift);
                assert(((result >> shift) & 31u) == (local > remote ? local : remote));
            }
        }
    }

    assert(MergeFairyFountain(1u, 0u) == 1u);
    assert(MergeFairyFountain(0x80000000u, 0u) == 0x80000000u);
    assert(SmithyHoldsLocalSword(1, 0));
    assert(!SmithyHoldsLocalSword(1, 2));
    assert(MergeSmithyState(1, 0, 0, 2) == 1);
    assert(MergeSmithyState(1, 0, 2, 2) == 0);
    assert(MergeSmithyState(0, 1, 1, 0) == 1);
    assert(MergeSmithyState(0, 5, 2, 0) == 5);
}
