// The licence file on macOS and Linux: permissions, and what a POSIX file system can plant.
#include "afterglow/license_cache.hpp"
#include "afterglow/platform/file_storage.hpp"
#include "afterglow/platform/paths.hpp"
#include "temp_dir.hpp"

#include <ctime>
#include <fstream>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#if defined(__linux__)
#include <fcntl.h>
#include <sys/syscall.h>
#endif

using afterglow::StoredBlob;
using afterglow::platform::FileStorage;
using afterglow::platform::licenseFile;

namespace {
mode_t modeOf(const std::string& path) {
    struct stat st{};
    REQUIRE(::stat(path.c_str(), &st) == 0);
    return st.st_mode & 0777;
}

void put(const std::string& path) {
    std::ofstream(path) << "a licence and its credential";
}
} // namespace

#if defined(__linux__)
namespace {
int synced = 0, inheritable = 0;
}
/// The SDK's own call reaches this one, with the file it is writing still open.
extern "C" int fsync(int fd) {
    ++synced;
    inheritable += (::fcntl(fd, F_GETFD) & FD_CLOEXEC) == 0 ? 1 : 0;
    return static_cast<int>(::syscall(SYS_fsync, fd));
}

TEST_CASE("storage: a program started during a write doesn't get the licence file", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    synced = inheritable = 0;
    REQUIRE(storage.write("first"));
    CHECK(synced > 0);
    CHECK(inheritable == 0);
}
#endif

TEST_CASE("storage: a killed write's temporary file goes with the next write, and with the licence",
          "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    const auto file = licenseFile(tmp.path());
    const std::vector<std::string> others = {"license.agl.before the update", "license.agl.tmp",
                                             "license.lock", "notes.agl.1-2.tmp"};
    for (const auto& name : others) {
        put(tmp.path() + "/" + name);
    }
    put(file + ".4242-0.tmp");
    put(file + ".4242-1.tmp");
    REQUIRE(storage.write("first"));
    std::vector<std::string> expected = others;
    expected.emplace_back("license.agl");
    std::sort(expected.begin(), expected.end());
    CHECK(tmp.entries() == expected);

    put(file + ".4243-0.tmp");
    REQUIRE(storage.remove()); // signed out: no copy of the credential stays
    std::sort(expected.begin(), expected.end());
    expected.erase(std::find(expected.begin(), expected.end(), "license.agl"));
    CHECK(tmp.entries() == expected);
}

TEST_CASE("storage: the folder and file are the user's alone", "[storage]") {
    const TempDir tmp;
    const std::string dir = tmp.path() + "/Afterglow/acc_1/prd_1";
    FileStorage storage(dir);
    REQUIRE(storage.write("first"));
    CHECK(modeOf(licenseFile(dir)) == 0600);
    CHECK(modeOf(dir) == 0700);
    CHECK(modeOf(tmp.path() + "/Afterglow") == 0700);
}

TEST_CASE("storage: a write is stamped by the system clock, and setting times back keeps it",
          "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    CHECK_FALSE(storage.changedAtUnix()); // no file yet
    const auto before = static_cast<std::int64_t>(::time(nullptr));
    REQUIRE(storage.write("first"));
    const auto after = static_cast<std::int64_t>(::time(nullptr));
    const auto stamp = storage.changedAtUnix();
    REQUIRE(stamp);
    CHECK(*stamp >= before - 1);
    CHECK(*stamp <= after + 1);
    // A year back, as `touch -t` would: the modification time goes back, the change time not.
    const struct timeval old[2] = {{before - 365 * 86'400, 0}, {before - 365 * 86'400, 0}};
    REQUIRE(::utimes(licenseFile(tmp.path()).c_str(), old) == 0);
    CHECK(*storage.changedAtUnix() >= before - 1);
    REQUIRE(storage.remove());
    CHECK_FALSE(storage.changedAtUnix());
}

TEST_CASE("storage: a symlink, a FIFO or an unreadable file is Failed", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    const auto file = licenseFile(tmp.path());

    REQUIRE(::symlink((tmp.path() + "/elsewhere").c_str(), file.c_str()) == 0);
    std::ofstream(tmp.path() + "/elsewhere") << "planted";
    CHECK(storage.read().status == StoredBlob::Result::Failed);
    ::unlink(file.c_str());

    // A FIFO with no writer: opening it for reading would block for ever.
    REQUIRE(::mkfifo(file.c_str(), 0600) == 0);
    CHECK(storage.read().status == StoredBlob::Result::Failed);
    ::unlink(file.c_str());

    if (::geteuid() != 0) { // root reads anything
        std::ofstream(file, std::ios::trunc) << "ok";
        ::chmod(file.c_str(), 0000);
        CHECK(storage.read().status == StoredBlob::Result::Failed);
        ::chmod(file.c_str(), 0600);
    }
}
