// The licence file on disk, on every system: missing vs failed, atomic replace, refusals.
#include "afterglow/license_cache.hpp"
#include "afterglow/platform/file_storage.hpp"
#include "afterglow/platform/paths.hpp"
#include "temp_dir.hpp"

#include <atomic>
#include <chrono>
#include <fstream>
#include <thread>

using afterglow::StoredBlob;
using afterglow::platform::FileStorage;
using afterglow::platform::licenseFile;

namespace {
const std::vector<std::string> kJustTheLicence{"license.agl"};
} // namespace

TEST_CASE("storage: missing, written, replaced, removed", "[storage]") {
    const TempDir tmp;
    const std::string dir = tmp.path() + "/Afterglow/acc_1/prd_1";
    FileStorage storage(dir);
    CHECK(storage.read().status == StoredBlob::Status::Missing);
    REQUIRE(storage.write("first"));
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

TEST_CASE("storage: a folder or an oversized file in its place is Failed", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    const auto file = licenseFile(tmp.path());

    REQUIRE(std::filesystem::create_directory(fsPath(file)));
    CHECK(storage.read().status == StoredBlob::Status::Failed);
    std::filesystem::remove(fsPath(file));

    std::ofstream(fsPath(file)) << std::string(afterglow::kMaxLicenseCacheBytes + 1, 'x');
    CHECK(storage.read().status == StoredBlob::Status::Failed);
    CHECK_FALSE(storage.write(std::string(afterglow::kMaxLicenseCacheBytes + 1, 'x')));
    {
        std::ofstream(fsPath(file), std::ios::trunc) << std::string(1000, 'y');
    }
    CHECK(storage.read().blob == std::string(1000, 'y')); // within the cap, it reads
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
    // At least 200 writes, and on until the reader has raced them 50 times: where every open is
    // slow (Windows with a virus scanner looking at each new file, a loaded machine), 200 writes
    // can be over before the reader has read 50 times.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    for (int i = 0; i < 200 || (reads <= 50 && std::chrono::steady_clock::now() < deadline); ++i) {
        REQUIRE(writer.write(i % 2 == 0 ? b : a));
    }
    done = true;
    r.join();
    CHECK(torn == 0);
    CHECK(reads > 50);
    CHECK(tmp.entries() == kJustTheLicence); // no temporary file is left behind
}

TEST_CASE("storage: a failed replace leaves the old file and no temporary file", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    // A non-empty folder in the file's place: the rename cannot replace it.
    const auto file = licenseFile(tmp.path());
    REQUIRE(std::filesystem::create_directory(fsPath(file)));
    std::ofstream(fsPath(file + "/keep")) << "x";
    CHECK_FALSE(storage.write("new"));
    CHECK(tmp.entries() == kJustTheLicence);
}

TEST_CASE("storage: a folder that cannot be made fails the write", "[storage]") {
    const TempDir tmp;
    std::ofstream(fsPath(tmp.path() + "/file")) << "x";
    FileStorage storage(tmp.path() + "/file/sub");
    CHECK_FALSE(storage.write("x"));
    CHECK(storage.read().status == StoredBlob::Status::Failed); // not a missing folder
}

TEST_CASE("storage: a file where a folder should be fails the write", "[storage]") {
    const TempDir tmp;
    std::ofstream(fsPath(tmp.path() + "/Afterglow")) << "not a folder";
    FileStorage storage(tmp.path() + "/Afterglow/acc_1/prd_1");
    CHECK_FALSE(storage.write("x"));
    FileStorage leaf(tmp.path() + "/Afterglow");
    CHECK_FALSE(leaf.write("x")); // the last part a file, not a folder
}
