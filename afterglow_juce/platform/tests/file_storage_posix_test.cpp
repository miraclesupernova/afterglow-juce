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

using afterglow::StoredBlob;
using afterglow::platform::FileStorage;
using afterglow::platform::licenseFile;

namespace {
mode_t modeOf(const std::string& path) {
    struct stat st{};
    REQUIRE(::stat(path.c_str(), &st) == 0);
    return st.st_mode & 0777;
}
} // namespace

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
    CHECK(storage.read().status == StoredBlob::Status::Failed);
    ::unlink(file.c_str());

    // A FIFO with no writer: opening it for reading would block for ever.
    REQUIRE(::mkfifo(file.c_str(), 0600) == 0);
    CHECK(storage.read().status == StoredBlob::Status::Failed);
    ::unlink(file.c_str());

    if (::geteuid() != 0) { // root reads anything
        std::ofstream(file, std::ios::trunc) << "ok";
        ::chmod(file.c_str(), 0000);
        CHECK(storage.read().status == StoredBlob::Status::Failed);
        ::chmod(file.c_str(), 0600);
    }
}
