/// @file storage_windows.hpp
/// What the Windows licence file's two sources share: file_storage_windows.cpp (reading, writing,
/// removing) and replace_windows.cpp (a write's renames, and the temporary files a failed one
/// kept). Internal.
#pragma once

#include "afterglow/ports.hpp"
#include "windows_io.hpp"

#include <string>

namespace afterglow::platform::detail {

/// Closes a HANDLE when it goes out of scope.
class Handle {
  public:
    explicit Handle(HANDLE h) : h_(h) {}
    ~Handle() { close(); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    bool valid() const { return h_ != INVALID_HANDLE_VALUE; }
    HANDLE get() const { return h_; }
    bool close() {
        const bool ok = !valid() || ::CloseHandle(h_) != 0;
        h_ = INVALID_HANDLE_VALUE;
        return ok;
    }

  private:
    HANDLE h_;
};

/// Readers share the file for writing and deletion as well as reading, so that holding it
/// open never stands in the way of a writer's rename or a remove().
constexpr DWORD kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

/// Opens path to read, sharing it with everyone; with openReparsePoint, a reparse point is
/// opened as itself, not as what it names (POSIX's O_NOFOLLOW).
HANDLE openToRead(const std::wstring& path, bool openReparsePoint);

/// Reads the file at path through h, opened as itself, refusing anything that is not a plain
/// file of ours (a folder, a device, a symlink or junction), and anything over the size cap.
StoredBlob readChecked(const std::wstring& path, HANDLE h);

/// Puts the open temporary file temp, named tempName, in file's place (replace.cpp's
/// replaceTemporary() on the real calls). written: its bytes are all written and flushed.
bool replaceWithTemporary(Handle& temp, std::wstring tempName, const std::wstring& file,
                          bool written);

/// replace.cpp's adoptStranded() for the licence file at file, over its .kept files. Run it
/// under the licence's lock. Returns whether a kept file took its place.
bool adoptStrandedFile(const std::wstring& file);

/// Whether a kept file is still beside the licence file at file.
bool keptFilesRemain(const std::wstring& file);

/// replace.cpp's discardTemporaries() for the licence file at file: false if a kept file
/// could not be deleted.
bool discardTemporaryFiles(const std::wstring& file);

/// Deletes the .tmp files no writer has open, once: under the lock, a crashed write's.
void discardLeftovers(const std::wstring& file);

} // namespace afterglow::platform::detail
