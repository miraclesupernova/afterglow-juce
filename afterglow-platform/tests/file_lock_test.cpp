// The file lock: exclusive across objects and processes, freed when its holder dies.
#include "afterglow/platform/file_lock.hpp"
#include "temp_dir.hpp"

#include <chrono>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

using afterglow::platform::FileLock;

namespace {
std::int64_t msSince(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                                 t)
        .count();
}
} // namespace

TEST_CASE("lock: one holder at a time, even in one process", "[lock]") {
    const TempDir tmp;
    const auto path = tmp.path() + "/sub/license.lock";
    FileLock first(path), second(path);
    REQUIRE(first.acquire(0));
    CHECK(first.acquire(0)); // already held
    const auto start = std::chrono::steady_clock::now();
    CHECK_FALSE(second.acquire(100));
    CHECK(msSince(start) >= 100);
    first.release();
    CHECK(second.acquire(0));
    second.release();
    second.release(); // releasing twice is harmless
}

TEST_CASE("lock: another process holding it blocks us until it lets go", "[lock]") {
    const TempDir tmp;
    const auto path = tmp.path() + "/license.lock";
    int ready[2];
    REQUIRE(::pipe(ready) == 0);
    const pid_t child = ::fork();
    REQUIRE(child >= 0);
    if (child == 0) {
        FileLock held(path);
        const char ok = held.acquire(1000) ? '1' : '0';
        (void)::write(ready[1], &ok, 1);
        ::usleep(400 * 1000);
        ::_exit(0); // releases by exiting
    }
    char ok = 0;
    REQUIRE(::read(ready[0], &ok, 1) == 1);
    REQUIRE(ok == '1');
    FileLock mine(path);
    CHECK_FALSE(mine.acquire(50));
    CHECK(mine.acquire(3000)); // the child exits after about 400 ms
    ::waitpid(child, nullptr, 0);
}

TEST_CASE("lock: a holder killed outright leaves no lock behind", "[lock]") {
    const TempDir tmp;
    const auto path = tmp.path() + "/license.lock";
    int ready[2];
    REQUIRE(::pipe(ready) == 0);
    const pid_t child = ::fork();
    REQUIRE(child >= 0);
    if (child == 0) {
        FileLock held(path);
        const char ok = held.acquire(1000) ? '1' : '0';
        (void)::write(ready[1], &ok, 1);
        for (;;) {
            ::pause();
        }
    }
    char ok = 0;
    REQUIRE(::read(ready[0], &ok, 1) == 1);
    FileLock mine(path);
    CHECK_FALSE(mine.acquire(0));
    ::kill(child, SIGKILL);
    ::waitpid(child, nullptr, 0);
    CHECK(mine.acquire(1000));
}
