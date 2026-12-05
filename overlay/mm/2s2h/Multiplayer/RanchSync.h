#pragma once

#include <algorithm>
#include <cstdint>

// The invasion's aliens respawn instead of losing ordinary enemy health. One
// host owns their schedule; requests name a lane and its current incarnation.
namespace RanchSync {
constexpr int kAliens = 8;
constexpr int kMaxKills = 12;
constexpr int Clock(int hour, int minute) { return (hour * 60 + minute) * 65536 / 1440; }
constexpr int kStart = Clock(2, 30);
constexpr int kEnd = Clock(5, 15);
constexpr int kTravel = 80 * Clock(0, 1);
enum Phase : uint8_t { None, Waiting, Active, Success, Failure };

struct State {
    uint32_t revision = 0;
    uint32_t generation[kAliens] = {};
    uint16_t spawnOffset[kAliens] = {};
    uint8_t count = 0;
    uint8_t kills = 0;
    uint8_t phase = None;
};

inline bool Valid(const State& state) {
    if (state.phase < Waiting || state.phase > Failure || state.count == 0 || state.count > kAliens ||
        state.kills > kMaxKills) return false;
    for (int i = 0; i < kAliens; ++i) {
        if (state.spawnOffset[i] > kEnd - kStart + kMaxKills * 25) return false;
    }
    return true;
}

inline bool Hit(State& state, int lane, uint32_t generation, int day, int time) {
    if (state.phase != Active || lane < 0 || lane >= state.count || state.generation[lane] != generation ||
        day != 1 || time < kStart || time >= kEnd || time < kStart + state.spawnOffset[lane]) return false;
    // Use the pre-kill count, as the original mission does. Distinct lanes add
    // progress; two arrows hitting the same incarnation only count once.
    state.spawnOffset[lane] = time - kStart + (kMaxKills - state.kills) * 25;
    state.kills = std::min<int>(state.kills + 1, kMaxKills);
    ++state.generation[lane];
    ++state.revision;
    return true;
}

inline bool Advance(State& state, int day, int time, bool defending) {
    bool started = false;
    if (state.phase == Waiting && defending) {
        if (day > 1 || (day == 1 && time >= kEnd && time < Clock(6, 0))) {
            state.phase = Failure;
            ++state.revision;
            return true;
        }
        if (day == 1 && time >= kStart && time < kEnd) {
            state.phase = Active;
            ++state.revision;
            started = true;
        }
    }
    if (state.phase != Active) return false;
    uint8_t next = Active;
    // Matches the native handler: the 5:15 finish check precedes path completion.
    if (day > 1 || time >= Clock(6, 0)) next = Failure;
    else if (time >= kEnd) next = Success;
    else if (day == 1 && time >= kStart && time < kEnd) {
        for (int i = 0; i < state.count; ++i) {
            if (time >= kStart + state.spawnOffset[i] + kTravel) next = Failure;
        }
    }
    if (next == Active) return started;
    state.phase = next;
    ++state.revision;
    return true;
}
} // namespace RanchSync
