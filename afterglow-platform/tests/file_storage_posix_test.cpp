// The licence file on macOS and Linux: permissions, and what a POSIX file system can plant.
#include "afterglow/license_cache.hpp"
#include "afterglow/platform/file_storage.hpp"
#include "afterglow/platform/paths.hpp"
#include "temp_dir.hpp"

#include <fstream>
#include <sys/stat.h>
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
