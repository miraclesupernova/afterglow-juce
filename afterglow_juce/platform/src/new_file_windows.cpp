/// @file new_file_windows.cpp
/// New files on Windows: CreateFileW(CREATE_NEW) on the name itself, never through a link.
#include "afterglow/platform/new_file.hpp"
#include "windows_io.hpp"

namespace afterglow::platform {
namespace {

HANDLE asHandle(std::intptr_t h) {
    return reinterpret_cast<HANDLE>(h); // create() stored it so
}

/// Whether anything has the name: GetFileAttributesW reads the entry, a link to nothing
/// included.
bool somethingAt(const std::wstring& path) {
    return ::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

} // namespace

NewFile::~NewFile() {
    close();
}

Claim NewFile::create(const std::string& path) {
    const auto wide = detail::widen(path);
    if (handle_ != -1 || !wide) {
        return Claim::Failed;
    }
    // FILE_FLAG_OPEN_REPARSE_POINT: a link to nothing counts as there, rather than being
    // followed to make its target. Readers may share it (a virus scanner), writers may not.
    const HANDLE h =
        ::CreateFileW(wide->c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW,
                      FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        // A folder of that name answers ERROR_ACCESS_DENIED, not ERROR_FILE_EXISTS.
        return somethingAt(*wide) ? Claim::Taken : Claim::Failed;
    }
    handle_ = reinterpret_cast<std::intptr_t>(h);
    failed_ = false;
    return Claim::Done;
}

bool removeAbandoned(const std::string& path, std::int64_t quietSeconds) {
    const auto wide = detail::widen(path);
    if (!wide) {
        return false;
    }
    // Shared for reading only, which a NewFile's handle, open for writing, refuses: so does any
    // other program's that is writing. Opened as itself, never through a link.
    const HANDLE h = ::CreateFileW(wide->c_str(), DELETE | FILE_READ_ATTRIBUTES, FILE_SHARE_READ,
                                   nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    FILETIME now{};
    ::GetSystemTimeAsFileTime(&now);
    const auto seconds = [](const FILETIME& t) { // since 1601, from 100 ns
        return static_cast<std::int64_t>(
            ((static_cast<std::uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 10'000'000);
    };
    bool removed = false;
    if (::GetFileInformationByHandle(h, &info) != 0 &&
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == 0 &&
        seconds(now) - seconds(info.ftLastWriteTime) >= quietSeconds) {
        FILE_DISPOSITION_INFO gone{};
        gone.DeleteFile = TRUE;
        removed = ::SetFileInformationByHandle(h, FileDispositionInfo, &gone, sizeof gone) != 0;
    }
    ::CloseHandle(h);
    return removed;
}

bool NewFile::write(const void* data, std::size_t size) {
    const auto* at = static_cast<const char*>(data);
    while (handle_ != -1 && size > 0) {
        const DWORD piece = size > 0x40000000 ? 0x40000000 : static_cast<DWORD>(size);
        DWORD n = 0;
        if (!::WriteFile(asHandle(handle_), at, piece, &n, nullptr) || n == 0) {
            break;
        }
        at += n;
        size -= n;
    }
    failed_ = failed_ || size > 0;
    return size == 0;
}

bool NewFile::close() {
    if (handle_ == -1) {
        return false;
    }
    const bool closed = ::CloseHandle(asHandle(handle_)) != 0;
    handle_ = -1;
    return closed && !failed_;
}

std::optional<std::uint64_t> regularFileSize(const std::string& path) {
    const auto wide = detail::widen(path);
    WIN32_FILE_ATTRIBUTE_DATA data{};
    // The entry's own attributes: a link (a reparse point) is not followed.
    if (!wide || !::GetFileAttributesExW(wide->c_str(), GetFileExInfoStandard, &data) ||
        (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0) {
        return std::nullopt;
    }
    return (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
}

Claim renameNew(const std::string& from, const std::string& to) {
    const auto wideFrom = detail::widen(from);
    const auto wideTo = detail::widen(to);
    if (!wideFrom || !wideTo) {
        return Claim::Failed;
    }
    // Without MOVEFILE_REPLACE_EXISTING it refuses any name that is there, a link included.
    if (::MoveFileExW(wideFrom->c_str(), wideTo->c_str(), 0)) {
        return Claim::Done;
    }
    return somethingAt(*wideTo) ? Claim::Taken : Claim::Failed;
}

} // namespace afterglow::platform
