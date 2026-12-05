#include "2s2h/Multiplayer/SharedBankStore.h"

#include <cassert>
#include <fstream>
#include <iostream>
#include <sys/wait.h>

int main() {
    char directory[] = "/tmp/mm-bank-store-test-XXXXXX";
    assert(mkdtemp(directory));
    auto path = std::filesystem::path(directory) / "account.state";
    auto initial = SharedBankStore::Update(path, 100, 0);
    assert(initial.ok && initial.balance == 100 && initial.revision == 1);

    // Each process deposits to the same account, as four player windows do.
    pid_t workers[4];
    for (pid_t& worker : workers) {
        worker = fork();
        assert(worker >= 0);
        if (worker == 0) {
            for (int deposit = 0; deposit < 20; ++deposit) {
                auto result = SharedBankStore::Update(path, 0, 5);
                if (!result.ok) _exit(1);
            }
            _exit(0);
        }
    }
    for (pid_t worker : workers) {
        int status;
        assert(waitpid(worker, &status, 0) == worker);
        assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
    auto deposited = SharedBankStore::Update(path, 0, 0);
    assert(deposited.ok && deposited.balance == 500 && deposited.revision == 81);
    auto withdrawn = SharedBankStore::Update(path, 0, -175);
    assert(withdrawn.ok && withdrawn.balance == 325);

    // Reopening with old profiles must neither lose deposits nor restore money
    // that was already withdrawn. The account is authoritative in both cases.
    assert(SharedBankStore::Update(path, 0, 0).balance == 325);
    assert(SharedBankStore::Update(path, 500, 0).balance == 325);
    assert(SharedBankStore::Update(path, 9999, 0).balance == 325);

    std::ofstream(path) << "damaged account\n";
    assert(!SharedBankStore::Update(path, 100, 10).ok);
    std::ifstream input(path);
    std::string line;
    std::getline(input, line);
    assert(line == "damaged account"); // Never reset a damaged ledger silently.
    std::filesystem::remove_all(directory);
    std::cout << "PASS: four-process deposits, withdrawals, reopening with stale saves, corrupt-account preservation\n";
}
