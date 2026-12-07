/// @file new_file.hpp
/// Files that must be new: the update's installer in the Downloads folder, where another
/// download, another format of the plugin, or the customer's own file may already be.
///
/// - NewFile::create() makes a file only where nothing is: no file, folder or link, even a
///   link to nothing. Two writers can never share one file: the second is told the name is
///   taken and takes the next.
/// - renameNew() gives a file a name only where nothing is, so nothing already under that name
///   is ever deleted or replaced.
/// - regularFileSize() reads what is on disk, so a file another program wrote to can be told
///   from the bytes this one received.
///
/// Paths are UTF-8.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace afterglow::platform {

/// What making or renaming a file under a name came to.
enum class Claim {
    Done,   ///< The name is the file's now.
    Taken,  ///< Something is there already: try another name.
    Failed, ///< Not here, whatever the name (no permission, a full disk, no such folder).
};

/// A file made for writing, never one already there, never through a link. Closed when
/// destroyed.
class NewFile final {
  public:
    NewFile() = default;
    ~NewFile();
    NewFile(const NewFile&) = delete;
    NewFile& operator=(const NewFile&) = delete;

    /// Makes path, empty, for writing. Taken when anything is there.
    Claim create(const std::string& path);
    /// Appends size bytes; false if they were not all written.
    bool write(const void* data, std::size_t size);
    /// Closes the file. False if it was never made, or a write or the close failed.
    bool close();

  private:
    std::intptr_t handle_ = -1; // a descriptor, or on Windows a HANDLE
    bool failed_ = false;
};

/// The size of the regular file at path, not following a link; nothing for anything else
/// (a link, a folder, nothing there).
std::optional<std::uint64_t> regularFileSize(const std::string& path);

/// Renames the file at from to to, in the same folder, in one step that never replaces what is
/// at to: Taken when anything is there, a link to nothing included. renamex_np(RENAME_EXCL) on
/// Apple, renameat2(RENAME_NOREPLACE) on Linux, MoveFileExW without MOVEFILE_REPLACE_EXISTING
/// on Windows. Where the file system has no such rename (FAT, some network shares) a hard link
/// stands in, and where it has no hard links either, a look then a rename, which another
/// program could slip between.
Claim renameNew(const std::string& from, const std::string& to);

} // namespace afterglow::platform
