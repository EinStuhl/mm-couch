#include "2s2h/Multiplayer/CoopInternal.h"

namespace coop {

std::string Env(const char* name) {
    const char* value = SDL_getenv(name);
    return value == nullptr ? std::string() : std::string(value);
}

uint32_t HashBytes(const void* data, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < size; i++) {
        hash ^= bytes[i];
        hash *= 16777619u;
    }
    return hash;
}

void SetSocketOptions(int fd) {
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
}

bool SendAll(int fd, const void* data, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    size_t sent = 0;
    while (sent < size) {
        ssize_t count = send(fd, bytes + sent, size - sent, MSG_NOSIGNAL);
        if (count <= 0) {
            return false;
        }
        sent += static_cast<size_t>(count);
    }
    return true;
}

bool RecvAll(int fd, void* data, size_t size) {
    auto* bytes = static_cast<uint8_t*>(data);
    size_t got = 0;
    while (got < size) {
        ssize_t count = recv(fd, bytes + got, size - got, 0);
        if (count <= 0) {
            return false;
        }
        got += static_cast<size_t>(count);
    }
    return true;
}

bool SendFrame(int fd, uint16_t type, const void* payload, uint16_t size) {
    uint32_t length = static_cast<uint32_t>(size) + 2;
    std::lock_guard<std::mutex> lock(gSendMutex);
    return SendAll(fd, &length, 4) && SendAll(fd, &type, 2) && (size == 0 || SendAll(fd, payload, size));
}

void Broadcast(uint16_t type, const void* payload, uint16_t size, int skipSlot) {
    for (int slot = 0; slot < MM_COOP_SLOTS; slot++) {
        if (slot == skipSlot || gPeerFd[slot] < 0 ||
            (!gPeerReady[slot].load() && type != PKT_STRAY_FAIRY && type != PKT_HEART_PIECE)) {
            continue;
        }
        if (!SendFrame(gPeerFd[slot], type, payload, size)) {
            close(gPeerFd[slot]);
            gPeerFd[slot] = -1;
        }
    }
}

void QueueIncoming(uint16_t type, const uint8_t* payload, uint16_t size) {
    Frame frame;
    frame.type = type;
    frame.payload.assign(payload, payload + size);
    std::lock_guard<std::mutex> lock(gRecvMutex);
    gIncoming.push_back(std::move(frame));
}

bool ReadFrame(int fd, int slot) {
    uint32_t length = 0;
    if (!RecvAll(fd, &length, 4) || length < 2 || length > kMaxPayload) {
        return false;
    }
    uint16_t type = 0;
    if (!RecvAll(fd, &type, 2)) {
        return false;
    }
    std::vector<uint8_t> payload(length - 2);
    if (!payload.empty() && !RecvAll(fd, payload.data(), payload.size())) {
        return false;
    }
    if (gIsHost && slot > 0 && type == PKT_RANCH_STATE) {
        return true; // Only the host can publish the invasion schedule/result.
    }
    if (gIsHost && slot > 0 && type == PKT_RANCH_REQUEST && payload.size() == sizeof(RanchRequest)) {
        RanchRequest request;
        std::memcpy(&request, payload.data(), sizeof(request));
        request.slot = static_cast<uint8_t>(slot);
        std::memcpy(payload.data(), &request, sizeof(request));
    }
    if (gIsHost && slot > 0 && type != PKT_HORSE && type != PKT_HORSE_CLAIM && type != PKT_HORSE_OWNER &&
        type != PKT_RANCH_REQUEST) {
        Broadcast(type, payload.data(), static_cast<uint16_t>(payload.size()), slot);
    }
    QueueIncoming(type, payload.data(), static_cast<uint16_t>(payload.size()));
    return true;
}

void ClosePeer(int slot) {
    if (gPeerFd[slot] >= 0) {
        close(gPeerFd[slot]);
        gPeerFd[slot] = -1;
    }
    gLivePose[slot].active = 0;
    gScheduleValid[slot][0] = 0;
    gPeerReady[slot] = false;
}

void HostAccept() {
    fd_set reads;
    FD_ZERO(&reads);
    FD_SET(gListenFd, &reads);
    int maxFd = gListenFd;
    for (int slot = 1; slot < MM_COOP_SLOTS; slot++) {
        if (gPeerFd[slot] >= 0) {
            FD_SET(gPeerFd[slot], &reads);
            if (gPeerFd[slot] > maxFd) {
                maxFd = gPeerFd[slot];
            }
        }
    }
    timeval timeout = {0, 100000};
    if (select(maxFd + 1, &reads, nullptr, nullptr, &timeout) <= 0) {
        return;
    }
    if (FD_ISSET(gListenFd, &reads)) {
        int fd = accept(gListenFd, nullptr, nullptr);
        if (fd >= 0) {
            SetSocketOptions(fd);
            HelloPacket hello = {};
            uint32_t length = 0;
            uint16_t type = 0;
            bool ok = RecvAll(fd, &length, 4) && length == 2 + sizeof(hello) && RecvAll(fd, &type, 2) &&
                      type == PKT_HELLO && RecvAll(fd, &hello, sizeof(hello));
            hello.nick[15] = 0;
            hello.lobby[31] = 0;
            hello.password[31] = 0;
            int slot = -1;
            if (ok && hello.profileProtocol == kProfileProtocol && gLobby == hello.lobby &&
                gPassword == hello.password) {
                for (int i = 1; i < MM_COOP_SLOTS; i++) {
                    if (gPeerFd[i] < 0) {
                        slot = i;
                        break;
                    }
                }
            }
            if (slot < 0) {
                if (ok && hello.profileProtocol != kProfileProtocol) {
                    SDL_Log("Majora co-op rejected protocol %u; this build requires %u", hello.profileProtocol,
                            kProfileProtocol);
                    gConnectionRejected = true;
                }
                close(fd);
            } else {
                gPeerReady[slot] = false;
                gPeerFd[slot] = fd;
                WelcomePacket welcome = {static_cast<uint8_t>(slot), kProfileProtocol};
                SendFrame(fd, PKT_WELCOME, &welcome, sizeof(welcome));
                gFairyResendNow = true;
                std::memcpy(gLivePose[slot].name, hello.nick, sizeof(gLivePose[slot].name) - 1);
                gLivePose[slot].name[sizeof(gLivePose[slot].name) - 1] = 0;
            }
        }
    }
    for (int slot = 1; slot < MM_COOP_SLOTS; slot++) {
        if (gPeerFd[slot] >= 0 && FD_ISSET(gPeerFd[slot], &reads) && !ReadFrame(gPeerFd[slot], slot)) {
            ClosePeer(slot);
        }
    }
}

void HostThread() {
    gListenFd = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(gListenFd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(gPort));
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (bind(gListenFd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(gListenFd, 4) != 0) {
        close(gListenFd);
        gListenFd = -1;
        return;
    }
    SDL_Log("Majora co-op hosting on 127.0.0.1:%d", gPort);
    while (gNetRunning) {
        HostAccept();
    }
    for (int slot = 0; slot < MM_COOP_SLOTS; slot++) {
        ClosePeer(slot);
    }
    if (gListenFd >= 0) {
        close(gListenFd);
        gListenFd = -1;
    }
}

void ClientThread() {
    bool reportedRejection = false;
    while (gNetRunning) {
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<uint16_t>(gPort));
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            close(fd);
            usleep(500000);
            continue;
        }
        SetSocketOptions(fd);
        HelloPacket hello = {};
        hello.profileProtocol = kProfileProtocol;
        std::strncpy(hello.nick, gNick.c_str(), sizeof(hello.nick) - 1);
        std::strncpy(hello.lobby, gLobby.c_str(), sizeof(hello.lobby) - 1);
        std::strncpy(hello.password, gPassword.c_str(), sizeof(hello.password) - 1);
        if (!SendFrame(fd, PKT_HELLO, &hello, sizeof(hello))) {
            close(fd);
            usleep(500000);
            continue;
        }
        gPeerFd[0] = fd;
        while (gNetRunning && ReadFrame(fd, 0)) {
        }
        if (!gWelcome && !reportedRejection) {
            SDL_Log("Majora co-op host rejected this client; check the lobby and matching game versions");
            gConnectionRejected = true;
            reportedRejection = true;
        } else if (gWelcome) {
            reportedRejection = false;
        }
        gWelcome = false;
        ClosePeer(0);
        usleep(500000);
    }
}

void SendBytes(uint16_t type, const void* payload, uint16_t size) {
    if (gIsHost) {
        Broadcast(type, payload, size, -1);
    } else if (!gWelcome) {
        return;
    } else if (gPeerFd[0] >= 0 && !SendFrame(gPeerFd[0], type, payload, size)) {
        ClosePeer(0);
    }
}

} // namespace coop
