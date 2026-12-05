// The licence file on Windows: replacing a file others hold open, and reparse points.
#include "afterglow/license_cache.hpp"
#include "afterglow/platform/file_lock.hpp"
#include "afterglow/platform/file_storage.hpp"
#include "afterglow/platform/paths.hpp"
#include "temp_dir.hpp"
#include "windows_text.hpp"

#include <chrono>
#include <fstream>
#include <thread>
#include <vector>

// Windows 10 1703's flag, missing from older SDKs' headers.
#ifndef SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE
#define SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE 0x2
#endif

using afterglow::StoredBlob;
using afterglow::platform::FileLock;
using afterglow::platform::FileStorage;
using afterglow::platform::licenseFile;

namespace {

/// Opens path for reading with the given sharing, as another program might.
HANDLE openShared(const std::string& path, DWORD share) {
    return ::CreateFileW(widen(path).c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
}

std::string readAll(HANDLE h) {
    std::string out;
    char buf[256];
    DWORD n = 0;
    while (::ReadFile(h, buf, static_cast<DWORD>(sizeof buf), &n, nullptr) != 0 && n > 0) {
        out.append(buf, n);
    }
    return out;
}

const std::vector<std::string> kJustTheLicence{"license.agl"};

/// A whole licence file's bytes, as a write leaves them.
std::string wholeLicence(const std::string& id) {
    afterglow::LicenseCache cache;
    cache.licenseId = id;
    cache.credential = "cred";
    cache.token = "header.payload.signature";
    return *afterglow::encodeLicenseCache(cache);
}

} // namespace

// With POSIX rename semantics the write does not wait at all; on older systems it waits out
// the reader. Either way it succeeds.
TEST_CASE("storage: a reader holding the file never fails a replace", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    REQUIRE(storage.write("old"));
    // Opened as FileStorage::read() opens it; held for longer than any read takes.
    const HANDLE held =
        openShared(licenseFile(tmp.path()), FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE);
    REQUIRE(held != INVALID_HANDLE_VALUE);
    std::thread closer([held] {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        ::CloseHandle(held);
    });
    const auto start = std::chrono::steady_clock::now();
    const bool written = storage.write("new");
    const auto took = std::chrono::steady_clock::now() - start;
    closer.join();
    CHECK(written);
    if (took >= std::chrono::milliseconds(150)) {
        WARN("the write waited for the reader: no POSIX rename semantics on this system");
    }
    CHECK(storage.read().blob == "new");
    CHECK(tmp.entries() == kJustTheLicence);
}

TEST_CASE("storage: a file held open without delete sharing fails the write cleanly", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    REQUIRE(storage.write("old"));
    const HANDLE held = openShared(licenseFile(tmp.path()), FILE_SHARE_READ);
    REQUIRE(held != INVALID_HANDLE_VALUE);
    const auto start = std::chrono::steady_clock::now();
    CHECK_FALSE(storage.write("new")); // gives up after about a second
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
    CHECK(readAll(held) == "old");
    ::CloseHandle(held);
    CHECK(storage.read().blob == "old");
    CHECK(tmp.entries() == kJustTheLicence);
}

TEST_CASE("storage: a symlink in the file's place is Failed", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    const auto file = licenseFile(tmp.path());
    const auto target = tmp.path() + "\\elsewhere";
    std::ofstream(fsPath(target)) << "planted";
    // Without the privilege (or developer mode) Windows makes no symlink: nothing to test.
    if (::CreateSymbolicLinkW(widen(file).c_str(), widen(target).c_str(),
                              SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE) == 0) {
        SKIP("cannot create a symlink here (error " << ::GetLastError() << ")");
    }
    CHECK(storage.read().status == StoredBlob::Status::Failed);
}

// POSIX replaces and deletes a read-only file in a folder the user may write; Windows refuses
// both unless the attribute goes first. A restored backup or a tick in Explorer sets it.
TEST_CASE("storage: a read-only licence file is still replaced and removed", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    REQUIRE(storage.write("old"));
    const auto file = widen(licenseFile(tmp.path()));
    REQUIRE(::SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_READONLY) != 0);
    CHECK(storage.read().blob == "old");
    CHECK(storage.write("new"));
    CHECK(storage.read().blob == "new");
    CHECK(tmp.entries() == kJustTheLicence);
    REQUIRE(::SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_READONLY) != 0);
    CHECK(storage.remove());
    CHECK(storage.read().status == StoredBlob::Status::Missing);
    // Whatever failed above, the folder must go.
    for (const auto& name : tmp.entries()) {
        ::SetFileAttributesW(widen(tmp.path() + "\\" + name).c_str(), FILE_ATTRIBUTE_NORMAL);
    }
}

TEST_CASE("lock: a read-only lock file still locks", "[lock]") {
    const TempDir tmp;
    const auto path = tmp.path() + "\\license.lock";
    std::ofstream(fsPath(path)).put('\0');
    REQUIRE(::SetFileAttributesW(widen(path).c_str(), FILE_ATTRIBUTE_READONLY) != 0);
    FileLock first(path), second(path);
    CHECK(first.acquire(0));
    CHECK_FALSE(second.acquire(0));
    first.release();
    CHECK(second.acquire(0));
    second.release();
    ::SetFileAttributesW(widen(path).c_str(), FILE_ATTRIBUTE_NORMAL);
}

// With Defender on, a refused replace can take the old file away and leave the new one under
// its temporary name until the writer's retry. A reader then must not report Missing, which
// Licensing::sync takes for another format's deactivation.
TEST_CASE("storage: a file still under its temporary name is waited for, not Missing",
          "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    const auto file = licenseFile(tmp.path());
    const auto temp = widen(file + ".4242-0.tmp");
    // Held open as a writer holds its temporary file, so the reader cannot adopt it: it waits.
    const HANDLE h =
        ::CreateFileW(temp.c_str(), GENERIC_WRITE | DELETE, FILE_SHARE_READ | FILE_SHARE_DELETE,
                      nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(h != INVALID_HANDLE_VALUE);
    const std::string blob = wholeLicence("lic_new");
    DWORD n = 0;
    REQUIRE(::WriteFile(h, blob.data(), static_cast<DWORD>(blob.size()), &n, nullptr) != 0);
    std::thread writer([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        ::MoveFileExW(temp.c_str(), widen(file).c_str(), MOVEFILE_REPLACE_EXISTING);
        ::CloseHandle(h);
    });
    const StoredBlob got = storage.read();
    writer.join();
    CHECK(got.status == StoredBlob::Status::Found);
    CHECK(got.blob == blob);
}

// A failed write keeps its temporary file when the licence file is gone (replace.cpp): the
// next read gives it the licence's place, and removing the licence discards such files.
TEST_CASE("storage: a file a failed write kept is adopted, and removed with the licence",
          "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    const auto file = licenseFile(tmp.path());
    const std::string blob = wholeLicence("lic_kept");
    std::ofstream(fsPath(file + ".4242-1.kept"), std::ios::binary) << blob;
    const StoredBlob got = storage.read();
    CHECK(got.status == StoredBlob::Status::Found);
    CHECK(got.blob == blob);
    CHECK(tmp.entries() == std::vector<std::string>{"license.agl", "license.lock"});

    std::ofstream(fsPath(file + ".4242-2.kept"), std::ios::binary) << blob;
    std::ofstream(fsPath(file + ".4242-3.tmp"), std::ios::binary) << blob;
    CHECK(storage.remove());
    CHECK(storage.read().status == StoredBlob::Status::Missing);
    CHECK(tmp.entries() == std::vector<std::string>{"license.lock"});
}

// Only a file the write kept on purpose is adopted. A crashed write's temporary file can stop
// at any byte, a line's end included, where it still decodes; it is never the licence.
TEST_CASE("storage: a crashed write's file cut at a line's end is never adopted", "[storage]") {
    const std::string blob = wholeLicence("lic_cut");
    for (std::size_t at = blob.find('\n'); at != std::string::npos; at = blob.find('\n', at + 1)) {
        const TempDir tmp;
        FileStorage storage(tmp.path());
        const auto temp = licenseFile(tmp.path()) + ".4242-0.tmp";
        std::ofstream(fsPath(temp), std::ios::binary) << blob.substr(0, at + 1);
        CHECK(storage.read().status == StoredBlob::Status::Missing);
    }
}

// Adoption waits for the lock that writes and removals hold; a kept file it could not adopt
// is not reported as no licence.
TEST_CASE("storage: a kept file is adopted only under the lock", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    const auto file = licenseFile(tmp.path());
    std::ofstream(fsPath(file + ".4242-1.kept"), std::ios::binary) << wholeLicence("lic_kept");
    FileLock held(afterglow::platform::lockFile(tmp.path()));
    REQUIRE(held.acquire(0));
    CHECK(storage.read().status == StoredBlob::Status::Failed);
    held.release();
    CHECK(storage.read().status == StoredBlob::Status::Found);
}

// A scanner holding a kept file past the retries fails the removal: else the next read would
// bring the licence back.
TEST_CASE("storage: a kept file that can't be deleted fails the removal", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    const auto kept = licenseFile(tmp.path()) + ".4242-1.kept";
    std::ofstream(fsPath(kept), std::ios::binary) << wholeLicence("lic_kept");
    const HANDLE scanner = openShared(kept, FILE_SHARE_READ);
    REQUIRE(scanner != INVALID_HANDLE_VALUE);
    CHECK_FALSE(storage.remove());
    ::CloseHandle(scanner);
    CHECK(storage.remove());
    CHECK(storage.read().status == StoredBlob::Status::Missing);
}

TEST_CASE("storage: a crashed writer's old temporary file does not delay Missing", "[storage]") {
    const TempDir tmp;
    FileStorage storage(tmp.path());
    const auto temp = widen(licenseFile(tmp.path()) + ".4242-0.tmp");
    const HANDLE h = ::CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(h != INVALID_HANDLE_VALUE);
    FILETIME old{};
    ::GetSystemTimeAsFileTime(&old);
    ULARGE_INTEGER t{};
    t.LowPart = old.dwLowDateTime;
    t.HighPart = old.dwHighDateTime;
    t.QuadPart -= 60ULL * 10'000'000; // a minute ago
    old.dwLowDateTime = t.LowPart;
    old.dwHighDateTime = t.HighPart;
    REQUIRE(::SetFileTime(h, &old, &old, &old) != 0);
    ::CloseHandle(h);
    const auto start = std::chrono::steady_clock::now();
    CHECK(storage.read().status == StoredBlob::Status::Missing);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(500));
}
