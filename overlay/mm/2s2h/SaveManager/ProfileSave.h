#pragma once

#include <cstdlib>
#include <filesystem>
#include <libultraship/libultraship.h>

inline bool ProfileSaveEnabled() {
    const char* directory = std::getenv("MM_PROFILE_SAVES");
    return directory && *directory;
}

inline std::filesystem::path ProfileSavesDirectory() {
    if (ProfileSaveEnabled()) {
        return std::getenv("MM_PROFILE_SAVES");
    }
    return Ship::Context::GetPathRelativeToAppDirectory("saves", "2ship");
}
