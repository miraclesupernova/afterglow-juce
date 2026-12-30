// The file lock: exclusive across objects and processes, freed when its holder dies.
#include "afterglow/platform/file_lock.hpp"
#include "lock_holder.hpp"
#include "temp_dir.hpp"

#include <chrono>
#if !defined(_WIN32)
#include <sys/stat.h>
#endif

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
    LockHolder child(path, 400); // exits after about 400 ms, which releases it
    REQUIRE(child.holds());
    FileLock mine(path);
    CHECK_FALSE(mine.acquire(50));
    CHECK(mine.acquire(3000));
    child.wait();
}

TEST_CASE("lock: a holder killed outright leaves no lock behind", "[lock]") {
    const TempDir tmp;
    const auto path = tmp.path() + "/license.lock";
    LockHolder child(path, -1);
    REQUIRE(child.holds());
    FileLock mine(path);
    CHECK_FALSE(mine.acquire(0));
    child.kill();
    CHECK(mine.acquire(1000));
}

#if !defined(_WIN32)
TEST_CASE("lock: a lock file that lost its write permission still locks", "[lock]") {
    const TempDir tmp;
    const auto path = tmp.path() + "/license.lock";
    FileLock first(path), second(path);
    REQUIRE(first.acquire(0));
    first.release();
    REQUIRE(::chmod(path.c_str(), 0400) == 0);
    REQUIRE(first.acquire(0));
    CHECK_FALSE(second.acquire(0)); // a lock, not only a file that opened
    first.release();
    CHECK(second.acquire(0));
}
#endif
