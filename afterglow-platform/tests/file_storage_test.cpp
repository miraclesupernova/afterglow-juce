// The licence file on disk: missing vs failed, permissions, atomic replace, refusals.
#include "afterglow/license_cache.hpp"
#include "afterglow/platform/file_storage.hpp"
#include "afterglow/platform/paths.hpp"
#include "temp_dir.hpp"

#include <atomic>
#include <fstream>
#include <sys/stat.h>
#include <thread>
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

TEST_CASE("storage: missing, written, replaced, removed", "[storage]") {
    const TempDir tmp;
    const std::string dir = tmp.path() + "/Afterglow/acc_1/prd_1";
    FileStorage storage(dir);
    CHECK(storage.read().status == StoredBlob::Status::Missing);
    REQUIRE(storage.write("first"));
    CHECK(modeOf(licenseFile(dir)) == 0600);
    CHECK(modeOf(dir) == 0700);
    CHECK(modeOf(tmp.path() + "/Afterglow") == 0700);
    auto got = storage.read();
    CHECK(got.status == StoredBlob::Status::Found);
    CHECK(got.blob == "first");
    REQUIRE(storage.write("second, longer"));
    CHECK(storage.read().blob == "second, longer");
    REQUIRE(storage.write(""));
    got = storage.read();
    CHECK(got.status == StoredBlob::Status::Found);
    CHECK(got.blob.empty());
    CHECK(storage.remove());
    CHECK(storage.read().status == StoredBlob::Status::Missing);
    CHECK(storage.remove()); // nothing to remove is not a failure
}

TEST_CASE("storage: something there we cannot trust is Failed, not Missing", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    const auto file = licenseFile(tmp.path());

    REQUIRE(::symlink((tmp.path() + "/elsewhere").c_str(), file.c_str()) == 0);
    std::ofstream(tmp.path() + "/elsewhere") << "planted";
    CHECK(storage.read().status == StoredBlob::Status::Failed);
    ::unlink(file.c_str());

    REQUIRE(::mkdir(file.c_str(), 0700) == 0);
    CHECK(storage.read().status == StoredBlob::Status::Failed);
    ::rmdir(file.c_str());

    // A FIFO with no writer: opening it for reading would block for ever.
    REQUIRE(::mkfifo(file.c_str(), 0600) == 0);
    CHECK(storage.read().status == StoredBlob::Status::Failed);
    ::unlink(file.c_str());

    std::ofstream(file) << std::string(afterglow::kMaxLicenseCacheBytes + 1, 'x');
    CHECK(storage.read().status == StoredBlob::Status::Failed);
    CHECK_FALSE(storage.write(std::string(afterglow::kMaxLicenseCacheBytes + 1, 'x')));

    if (::geteuid() != 0) { // root reads anything
        std::ofstream(file, std::ios::trunc) << "ok";
        ::chmod(file.c_str(), 0000);
        CHECK(storage.read().status == StoredBlob::Status::Failed);
        ::chmod(file.c_str(), 0600);
    }
}

TEST_CASE("storage: a reader racing a writer sees one whole file or the other", "[storage]") {
    const TempDir tmp;
    FileStorage writer(tmp.path());
    FileStorage reader(tmp.path());
    const std::string a(40000, 'a'), b(40000, 'b');
    REQUIRE(writer.write(a));
    std::atomic<bool> done{false};
    std::atomic<int> reads{0}, torn{0};
    std::thread r([&] {
        while (!done) {
            const auto got = reader.read();
            if (got.status != StoredBlob::Status::Found || (got.blob != a && got.blob != b)) {
                ++torn;
            }
            ++reads;
        }
    });
    for (int i = 0; i < 200; ++i) {
        REQUIRE(writer.write(i % 2 == 0 ? b : a));
    }
    done = true;
    r.join();
    CHECK(torn == 0);
    CHECK(reads > 50);
    // No temporary file is left behind.
    CHECK(std::system(
              ("test -z \"$(ls '" + tmp.path() + "' | grep -v '^license.agl$')\"").c_str()) == 0);
}

TEST_CASE("storage: a failed replace leaves the old file and no temporary file", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    // A non-empty folder in the file's place: rename() cannot replace it.
    const auto file = licenseFile(tmp.path());
    REQUIRE(::mkdir(file.c_str(), 0700) == 0);
    std::ofstream(file + "/keep") << "x";
    CHECK_FALSE(storage.write("new"));
    CHECK(std::system(
              ("test -z \"$(ls '" + tmp.path() + "' | grep -v '^license.agl$')\"").c_str()) == 0);
}

TEST_CASE("storage: a folder that cannot be made fails the write", "[storage]") {
    const TempDir tmp;
    std::ofstream(tmp.path() + "/file") << "x";
    FileStorage storage(tmp.path() + "/file/sub");
    CHECK_FALSE(storage.write("x"));
    CHECK(storage.read().status == StoredBlob::Status::Failed); // ENOTDIR, not ENOENT
}

TEST_CASE("storage: a file where a folder should be fails the write", "[storage]") {
    const TempDir tmp;
    std::ofstream(tmp.path() + "/Afterglow") << "not a folder";
    FileStorage storage(tmp.path() + "/Afterglow/acc_1/prd_1");
    CHECK_FALSE(storage.write("x"));
    FileStorage leaf(tmp.path() + "/Afterglow");
    CHECK_FALSE(leaf.write("x")); // the last part a file, not a folder
}
