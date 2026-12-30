/// @file file_storage_windows.cpp
/// The licence file on Windows: reading it, refusing reparse points and oversize files, and
/// writing and removing it (the renames are replace_windows.cpp's).
#include "afterglow/license_cache.hpp"
#include "afterglow/platform/file_lock.hpp"
#include "afterglow/platform/file_storage.hpp"
#include "afterglow/platform/paths.hpp"
#include "io.hpp"
#include "storage_windows.hpp"
#include "windows_io.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <thread>
#include <utility>
#include <vector>

namespace afterglow::platform {
namespace {

/// Whether something in directory's place, or in one of its parents', is a file: then the
/// licence file cannot be there, but neither is it simply missing (POSIX's ENOTDIR).
bool blockedByFile(const std::wstring& directory) {
    for (std::size_t at = 1; at <= directory.size(); ++at) {
        if (at == directory.size() || directory[at] == L'\\' || directory[at] == L'/') {
            const DWORD a = ::GetFileAttributesW(directory.substr(0, at).c_str());
            if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                return true;
            }
        }
    }
    return false;
}

/// Reads the whole open file within the size cap.
StoredBlob readOpen(HANDLE h) {
    StoredBlob out;
    out.status = StoredBlob::Result::Failed;
    std::string data;
    char buf[8192];
    for (;;) {
        DWORD n = 0;
        if (::ReadFile(h, buf, static_cast<DWORD>(sizeof buf), &n, nullptr) == 0 ||
            data.size() + n > kMaxLicenseCacheBytes) {
            return out;
        }
        if (n == 0) {
            out.status = StoredBlob::Result::Found;
            out.blob = std::move(data);
            return out;
        }
        data.append(buf, n);
    }
}

/// Writes all of data to h.
bool writeAll(HANDLE h, const std::string& data) {
    std::size_t done = 0;
    while (done < data.size()) {
        const std::size_t chunk = std::min<std::size_t>(data.size() - done, std::size_t{1} << 20);
        DWORD n = 0;
        if (::WriteFile(h, data.data() + done, static_cast<DWORD>(chunk), &n, nullptr) == 0 ||
            n == 0) {
            return false;
        }
        done += n;
    }
    return true;
}

/// A temporary file beside target, created new (never one already there), with its name.
/// DELETE access lets renameOver() rename it through the handle. Shared for reading and
/// deletion because, once renameOver() has made it the licence file, readers open it while
/// this handle is still open, as readers do (kShareAll).
std::pair<HANDLE, std::wstring> createTemporary(const std::wstring& target) {
    static std::atomic<unsigned> counter{0};
    for (int attempt = 0; attempt < 100; ++attempt) {
        std::wstring name = target + L"." + std::to_wstring(::GetCurrentProcessId()) + L"-" +
                            std::to_wstring(counter.fetch_add(1)) + L".tmp";
        const HANDLE h =
            ::CreateFileW(name.c_str(), GENERIC_WRITE | DELETE, FILE_SHARE_READ | FILE_SHARE_DELETE,
                          nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            return {h, std::move(name)};
        }
        if (::GetLastError() != ERROR_FILE_EXISTS) {
            break;
        }
    }
    return {INVALID_HANDLE_VALUE, std::wstring()};
}

/// Whether a write to file is under way: a temporary file of createTemporary()'s beside it,
/// created in the last few seconds (an older one is a crashed writer's, and says nothing).
/// Moves a file a failed write kept into the licence's empty place, under the licence's lock so
/// that no write or removal runs meanwhile. A caller already holding it (Licensing::persist
/// reads under it) waits out the timeout and adopts nothing: read() then reports Failed, and
/// a later read adopts.
bool adoptUnderLock(const std::wstring& file, const std::string& directory) {
    if (!detail::keptFilesRemain(file)) {
        return false;
    }
    FileLock lock(lockFile(directory));
    if (!lock.acquire(250)) {
        return false;
    }
    const bool adopted = detail::adoptStrandedFile(file);
    lock.release();
    return adopted;
}

bool writeUnderWay(const std::wstring& file) {
    WIN32_FIND_DATAW found{};
    const HANDLE f = ::FindFirstFileExW((file + L".*.tmp").c_str(), FindExInfoBasic, &found,
                                        FindExSearchNameMatch, nullptr, 0);
    if (f == INVALID_HANDLE_VALUE) {
        return false;
    }
    FILETIME now{};
    ::GetSystemTimeAsFileTime(&now);
    const auto ticks = [](const FILETIME& t) { // 100 ns since 1601
        return static_cast<long long>((static_cast<unsigned long long>(t.dwHighDateTime) << 32) |
                                      t.dwLowDateTime);
    };
    constexpr long long kRecent = 5LL * 10'000'000; // five seconds
    bool recent = false;
    do {
        const long long age = ticks(now) - ticks(found.ftCreationTime);
        recent = age > -kRecent && age < kRecent;
    } while (!recent && ::FindNextFileW(f, &found) != 0);
    ::FindClose(f);
    return recent;
}

/// Clears the read-only attribute of the plain file at path, if it has one. Windows refuses to
/// replace or delete a read-only file, where POSIX replaces and deletes a read-only file in a
/// folder the user may write; and the attribute comes easily (a restored backup, a copy from
/// read-only media, a tick in Explorer's Properties), which would leave the licence never
/// refreshed and never removable. A reparse point is left alone: it is not ours.
void clearReadOnly(const std::wstring& path) {
    const DWORD a = ::GetFileAttributesW(path.c_str());
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY) != 0 &&
        (a & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == 0) {
        ::SetFileAttributesW(path.c_str(), a & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY));
    }
}

} // namespace

namespace detail {

/// Opens path to read, sharing it with everyone; with openReparsePoint, a reparse point is
/// opened as itself, not as what it names (POSIX's O_NOFOLLOW).
HANDLE openToRead(const std::wstring& path, bool openReparsePoint) {
    return ::CreateFileW(
        path.c_str(), GENERIC_READ, kShareAll, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | (openReparsePoint ? FILE_FLAG_OPEN_REPARSE_POINT : 0), nullptr);
}

/// Whether two handles are open on the same file.
bool sameFile(HANDLE a, HANDLE b) {
    BY_HANDLE_FILE_INFORMATION x{};
    BY_HANDLE_FILE_INFORMATION y{};
    return ::GetFileInformationByHandle(a, &x) != 0 && ::GetFileInformationByHandle(b, &y) != 0 &&
           x.dwVolumeSerialNumber == y.dwVolumeSerialNumber &&
           x.nFileIndexHigh == y.nFileIndexHigh && x.nFileIndexLow == y.nFileIndexLow;
}

/// Reads the licence file through h, which openToRead opened as itself, refusing anything
/// that is not a plain file of ours.
StoredBlob readChecked(const std::wstring& file, HANDLE h) {
    StoredBlob failed;
    failed.status = StoredBlob::Result::Failed;
    FILE_ATTRIBUTE_TAG_INFO tag{};
    // FILE_TYPE_DISK: not a device or pipe. A folder is not ours to read either.
    if (::GetFileType(h) != FILE_TYPE_DISK ||
        ::GetFileInformationByHandleEx(h, FileAttributeTagInfo, &tag,
                                       static_cast<DWORD>(sizeof tag)) == 0 ||
        (tag.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return failed;
    }
    if ((tag.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0) {
        return readOpen(h);
    }
    // A name surrogate (a symlink, a junction) names another file: not ours to trust. Any other
    // reparse point is this file under a filter (compact.exe's compression, deduplication, a
    // cloud placeholder), whose contents only a handle opened through the filter reads.
    if (IsReparseTagNameSurrogate(tag.ReparseTag)) {
        return failed;
    }
    Handle through(openToRead(file, false));
    // The same file, or one swapped in between the two opens is refused.
    if (!through.valid() || !sameFile(h, through.get())) {
        return failed;
    }
    return readOpen(through.get());
}

} // namespace detail

using detail::Handle;
using detail::openToRead;
using detail::readChecked;

FileStorage::FileStorage(std::string directory)
    : directory_(std::move(directory)), file_(licenseFile(directory_)) {}

StoredBlob FileStorage::read() {
    StoredBlob out;
    out.status = StoredBlob::Result::Failed;
    const auto file = detail::widen(file_);
    if (!file) {
        return out;
    }
    // Opened as itself, so readChecked sees a symlink rather than what it names. A folder
    // cannot be opened without BACKUP_SEMANTICS, and fails here. A sharing violation lasts
    // only while a rename takes the file's place; so, now and then, does a denial (seen with
    // Defender on while a writer replaces the file), which a folder's is not.
    //
    // And with Defender on, a replace that is refused can take the old file away and leave the
    // new one under its temporary name until the writer's retry, for milliseconds or longer.
    // Missing then would read as "another format removed the licence" (Licensing::sync), so
    // while a write is under way the file is not reported missing: it is waited for, up to
    // the writer's own deadline and a little more.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    bool adoptionTried = false;
    // A write can put the file in place between a missed open and the look for its temporary
    // file, and then neither is seen. So a miss counts only when no write is seen either, and
    // only this many in a row, a moment apart, say the file is missing.
    constexpr int kQuietMisses = 3;
    int quietMisses = 0;
    for (int attempt = 0;; ++attempt) {
        Handle h(openToRead(*file, true));
        if (h.valid()) {
            return readChecked(*file, h.get());
        }
        const DWORD err = ::GetLastError();
        // A file a failed write kept (replace.cpp's recovery) is the licence it was meant to
        // be: adopted at the first miss, and looked for again before Missing is reported.
        if (err == ERROR_FILE_NOT_FOUND && !adoptionTried) {
            adoptionTried = true;
            if (adoptUnderLock(*file, directory_)) {
                continue;
            }
        }
        const bool transient = (err == ERROR_SHARING_VIOLATION ||
                                (err == ERROR_ACCESS_DENIED && !detail::isDirectory(*file))) &&
                               attempt < 20;
        const bool appearing = err == ERROR_FILE_NOT_FOUND &&
                               std::chrono::steady_clock::now() < deadline && writeUnderWay(*file);
        if (transient || appearing) {
            quietMisses = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        if (err == ERROR_FILE_NOT_FOUND && ++quietMisses < kQuietMisses) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        if (err == ERROR_FILE_NOT_FOUND && adoptUnderLock(*file, directory_)) {
            continue;
        }
        // A kept file not adopted yet (held, or the lock busy) is a licence, not its absence.
        if (err == ERROR_FILE_NOT_FOUND && detail::keptFilesRemain(*file)) {
            return out;
        }
        const auto dir = detail::widen(directory_);
        if (err == ERROR_FILE_NOT_FOUND ||
            (err == ERROR_PATH_NOT_FOUND && dir && !blockedByFile(*dir))) {
            out.status = StoredBlob::Result::Missing;
        }
        return out;
    }
}

bool FileStorage::write(const std::string& blob) {
    const auto file = detail::widen(file_);
    if (!file || blob.size() > kMaxLicenseCacheBytes || !detail::makeDirectories(directory_)) {
        return false;
    }
    // Writers hold the lock, so no temporary file here is another write's: one a failed write
    // kept takes the licence's empty place, and a crashed write's goes.
    detail::adoptStrandedFile(*file);
    detail::discardLeftovers(*file);
    auto [handle, temp] = createTemporary(*file);
    Handle h(handle);
    if (!h.valid()) {
        return false;
    }
    clearReadOnly(*file);
    // FlushFileBuffers: the bytes are on the disk before the rename makes them the licence.
    const bool written = writeAll(h.get(), blob) && ::FlushFileBuffers(h.get()) != 0;
    return detail::replaceWithTemporary(h, std::move(temp), *file, written);
}

bool FileStorage::remove() {
    const auto file = detail::widen(file_);
    if (!file) {
        return false;
    }
    // First the files failed writes kept: one left would bring the removed licence back at
    // the next read, so the removal has then failed.
    detail::discardLeftovers(*file);
    if (!detail::discardTemporaryFiles(*file)) {
        return false;
    }
    clearReadOnly(*file);
    if (::DeleteFileW(file->c_str()) != 0) {
        return true;
    }
    const DWORD err = ::GetLastError();
    return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND;
}

} // namespace afterglow::platform
