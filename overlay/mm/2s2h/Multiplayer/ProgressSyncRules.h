#pragma once

#include <cstdint>

namespace ProgressSyncRules {

constexpr bool SameCycle(int32_t incoming, int32_t current) {
    return incoming == current;
}

constexpr bool NewOrCurrentCycle(int32_t incoming, int32_t current) {
    return incoming >= current;
}

constexpr uint32_t MergeLevel(uint32_t local, uint32_t remote, uint32_t mask, unsigned shift) {
    uint32_t localLevel = (local & mask) >> shift;
    uint32_t remoteLevel = (remote & mask) >> shift;
    return remoteLevel > localLevel ? (local & ~mask) | (remote & mask) : local;
}

inline uint32_t MergeFairyFountain(uint32_t local, uint32_t remote) {
    uint32_t merged = (local | remote) & 0xFFE00001u;
    for (unsigned shift = 1; shift <= 16; shift += 5) {
        uint32_t mask = 0x1Fu << shift;
        merged |= MergeLevel(local, remote, mask, shift) & mask;
    }
    return merged;
}

constexpr bool SmithyHoldsLocalSword(uint32_t localFlags, uint32_t localSwordLevel) {
    return (localFlags & 1u) != 0 && localSwordLevel == 0;
}

constexpr uint32_t MergeSmithyState(uint32_t localFlags, uint32_t remoteFlags,
                                    uint32_t localSwordLevel, uint32_t remoteSwordLevel) {
    return localSwordLevel >= 2 && remoteSwordLevel >= 2 && (remoteFlags & 1u) == 0
               ? localFlags & ~7u
               : localFlags | remoteFlags;
}

} // namespace ProgressSyncRules
