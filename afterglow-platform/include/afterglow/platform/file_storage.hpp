/// @file file_storage.hpp
/// Storage on a POSIX file system: the licence file, replaced atomically.
///
/// write() creates the folder (0700) if needed, writes a temporary file (0600) beside the
/// licence file, flushes it, renames it over the licence file and flushes the folder. A
/// reader therefore sees the old file or the new one, never part of either, and a crash or
/// power cut leaves one of the two. Callers serialise writers with FileLock; readers never
/// take the lock.
///
/// read() refuses a symlink, a FIFO or anything but a regular file in the licence file's
/// place, and anything over kMaxLicenseCacheBytes (Failed, not Missing: something is there
/// that is not ours to trust). It never blocks on what it finds there.
#pragma once

#include <afterglow/ports.hpp>
#include <string>

namespace afterglow::platform {

/// The licence file in one licence folder.
class FileStorage final : public Storage {
  public:
    /// directory is a licence folder (paths.hpp); it need not exist yet.
    explicit FileStorage(std::string directory);

    StoredBlob read() override;
    bool write(const std::string& blob) override;
    bool remove() override;

  private:
    std::string directory_;
    std::string file_;
};

} // namespace afterglow::platform
