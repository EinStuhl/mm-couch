#pragma once

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#ifdef __linux__
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace SharedBankStore {

struct Result {
    bool ok = false;
    int balance = 0;
    uint64_t revision = 0;
};

// Local co-op processes share one account per lobby. A lock protects the entire
// read/modify/write, so simultaneous deposits cannot replace each other. Once
// created, the account wins over old profile saves, including after withdrawals.
inline Result Update(const std::filesystem::path& path, int seed, int delta) {
#ifdef __linux__
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return {};
    int lock = open((path.string() + ".lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (lock < 0) return {};
    struct Lock {
        int fd;
        ~Lock() { close(fd); }
    } guard{lock};
    while (flock(lock, LOCK_EX) != 0) {
        if (errno != EINTR) return {};
    }

    Result result;
    bool exists = std::filesystem::exists(path, error);
    if (error) return {};
    if (exists) {
        std::ifstream input(path);
        std::string magic;
        int64_t balance;
        if (!std::getline(input, magic) || magic != "MM_COOP_BANK_V1" ||
            !(input >> balance >> result.revision) || balance < 0 || balance > 9999) return {};
        input >> std::ws;
        if (!input.eof()) return {};
        result.balance = static_cast<int>(balance);
    } else {
        result.balance = std::clamp(seed, 0, 9999);
    }

    int next = static_cast<int>(std::clamp<int64_t>(static_cast<int64_t>(result.balance) + delta, 0, 9999));
    if (!exists || next != result.balance) {
        result.balance = next;
        ++result.revision;
        std::string body = "MM_COOP_BANK_V1\n" + std::to_string(result.balance) + " " +
                           std::to_string(result.revision) + "\n";
        std::string temporary = path.string() + ".tmp.XXXXXX";
        int fd = mkstemp(temporary.data());
        if (fd < 0) return {};
        bool written = true;
        size_t offset = 0;
        while (offset < body.size()) {
            ssize_t count = write(fd, body.data() + offset, body.size() - offset);
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) { written = false; break; }
            offset += static_cast<size_t>(count);
        }
        if (written && fsync(fd) != 0) written = false;
        if (close(fd) != 0) written = false;
        if (!written || rename(temporary.c_str(), path.c_str()) != 0) {
            unlink(temporary.c_str());
            return {};
        }
        // The rename committed the transaction. Do not retry its delta if a
        // directory sync fails after commit; that would apply a deposit twice.
        int directory = open(path.parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (directory >= 0) { fsync(directory); close(directory); }
    }
    result.ok = true;
    return result;
#else
    return {};
#endif
}

} // namespace SharedBankStore
