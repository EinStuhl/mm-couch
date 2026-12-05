#!/usr/bin/env python3
"""Exercise production bank reconciliation with stale saves and host packets."""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
folder = ROOT / "mm/2s2h/Multiplayer"
source = "\n".join(path.read_text() for path in sorted(folder.glob("*.h")) + sorted(folder.glob("*.cpp")))
backup_source = (ROOT / "mm/2s2h/Enhancements/Saving/StateBackup.cpp").read_text()


def function(name):
    match = re.search(r"^(?:void|uint32_t|std::filesystem::path) " + name + r"\([^;]*?\) \{", source, re.M)
    assert match, name
    end = source.index("{", match.start()) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[match.start():end]


prefix = r'''
#include "2s2h/Multiplayer/SharedBankStore.h"
#include <cassert>
#include <cstdio>
#include <cstring>
std::string gLobby = "test-bank-lobby";
uint32_t highScore = 0;
#define HS_GET_BANK_RUPEES() (highScore & 0xFFFF)
#define HS_SET_BANK_RUPEES(v) (highScore = (highScore & 0xFFFF0000) | (v))
int16_t gBankSent = 0;
uint16_t gHostBankSeq = 0, gBankSeqSeen = 0;
bool gBankReady = false, gBankBackupPending = false, gIsHost = true, gWelcome = false;
bool ready = true, backupAllowed = true;
int gBankTick = 0, packets = 0, backups = 0;
constexpr int PKT_BANK = 13;
struct BankPacket { int16_t delta = 0, absolute = 0; uint16_t seq = 0;
                    uint8_t fromHost = 0, initial = 0; };
bool SaveReady() { return ready; }
void SendPacket(int, const BankPacket&) { ++packets; }
void QueueNote(const std::string&) {}
void SDL_Log(const char*, const char*) {}
bool StateBackup_SaveBankChange() { if (backupAllowed) ++backups; return backupAllowed; }
'''
production = "\n".join(function(name) for name in (
    "HashBytes", "SharedBankPath", "PublishPersistentBank", "PublishHostBank", "PublishBank", "ApplyBank"))

# Compile the actual wallet-settlement code used by the snapshot writer.
settle_start = backup_source.index("    Save settledSave = gSaveContext.save;")
settle_end = backup_source.index("    json j =", settle_start)
settlement = backup_source[settle_start:settle_end]
assert '{ "save", settledSave }' in backup_source
production += r'''
struct Save { struct { struct { int rupees = 0; } playerData; } saveInfo; };
struct { Save save; int rupeeAccumulator = 0; } gSaveContext;
constexpr int UPG_WALLET = 0;
#define CUR_CAPACITY(v) 200
int SettledWallet(int rupees, int pending) {
    gSaveContext.save.saveInfo.playerData.rupees = rupees;
    gSaveContext.rupeeAccumulator = pending;
''' + settlement + r'''
    assert(gSaveContext.save.saveInfo.playerData.rupees == rupees);
    return settledSave.saveInfo.playerData.rupees;
}
'''
checks = r'''
struct Seat {
    uint32_t score;
    int16_t sent = 0;
    bool initialized = false, pending = false;
    void Load() { highScore = score; gBankSent = sent; gBankReady = initialized;
                  gBankBackupPending = pending; }
    void Store() { score = highScore; sent = gBankSent; initialized = gBankReady;
                   pending = gBankBackupPending; }
    void Tick() { Load(); PublishBank(); Store(); }
    int Balance() { return score & 0xFFFF; }
};
int main() {
    char directory[] = "/tmp/mm-bank-sync-test-XXXXXX";
    assert(mkdtemp(directory));
    setenv("MM_PROFILE_ROOT", directory, 1);
    Seat host{0xA5000000 | 100}, client{500};
    ready = false; host.Tick();
    assert(!std::filesystem::exists(SharedBankPath()));
    ready = true; host.Tick();
    gIsHost = false; client.Tick(); // Offline/late client still uses durable account.
    assert(client.Balance() == 100);

    client.score += 25;
    client.Load();
    BankPacket stale; stale.absolute = 0; stale.seq = 5; stale.fromHost = 1;
    ApplyBank(stale); // Previously this could erase the local deposit before publish.
    assert(HS_GET_BANK_RUPEES() == 125);
    PublishBank(); client.Store();
    host.score += 50; host.Tick(); // Another player deposited before seeing +25.
    assert(host.Balance() == 175);
    assert((host.score & 0xFFFF0000) == 0xA5000000);
    gBankTick = 9; client.Tick();
    assert(client.Balance() == 175);
    client.score -= 40; client.Tick();
    assert(client.Balance() == 135);

    // A full process/session restart reopens the account rather than reseeding
    // it with the host's older bank value, or a larger pre-withdrawal balance.
    Seat reloadedHost{100}, staleClient{500};
    reloadedHost.Tick(); staleClient.Tick();
    assert(reloadedHost.Balance() == 135 && staleClient.Balance() == 135);
    assert(packets == 0 && backups >= 4);

    backupAllowed = false;
    client.score += 10; client.Tick();
    assert(client.pending);
    backupAllowed = true; client.Tick();
    assert(!client.pending);
    assert(SharedBankStore::Update(SharedBankPath(), 0, 0).balance == 145);
    assert(SettledWallet(150, -100) == 50);
    assert(SettledWallet(10, 75) == 85);
    assert(SettledWallet(150, 100) == 200);
    assert(SettledWallet(25, -100) == 0);
    std::filesystem::remove_all(directory);
    puts("PASS: late join, local deposit vs stale host packet, simultaneous seat changes, withdrawal, restart, backup retry, settled wallet");
}
'''
with tempfile.TemporaryDirectory(prefix="mm-bank-test-") as temporary:
    cpp = Path(temporary) / "bank.cpp"
    binary = Path(temporary) / "bank"
    cpp.write_text(prefix + production + checks)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "mm"),
                    str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
