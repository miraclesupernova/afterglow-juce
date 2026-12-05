/// @file replace_windows.cpp
/// A Windows licence write's renames, one system call per attempt, and the temporary files a
/// failed one kept; replace.cpp decides their order, retries and recovery.
#include "replace.hpp"
#include "storage_windows.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <cwchar>
#include <new>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace afterglow::platform::detail {
namespace {

/// Whether a plain file (not a folder) is at path: its attributes read. Any error, not only
/// "not found" (a file being deleted answers ACCESS_DENIED), says it is not surely there.
bool present(const std::wstring& path) {
    const DWORD a = ::GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

/// FILE_RENAME_INFO as FileRenameInfoEx takes it (Windows 10 1607 and later), declared here
/// because older SDKs' headers have neither its Flags member nor the class.
struct RenameInfoEx {
    DWORD flags;
    HANDLE rootDirectory;
    DWORD fileNameLength; // in bytes, without the terminator
    WCHAR fileName[1];
};
constexpr auto kFileRenameInfoEx = static_cast<FILE_INFO_BY_HANDLE_CLASS>(22);
constexpr DWORD kRenameReplaceIfExists = 0x1;
constexpr DWORD kRenamePosixSemantics = 0x2;

/// The answer to a rename onto to that has just failed: refused for a moment by a denial that a
/// moment can clear (a virus scanner or the indexer looking at the file), or failed for good,
/// with a folder in the file's place among the latter.
Attempt failedRename(const std::wstring& to) {
    const DWORD err = ::GetLastError(); // before isDirectory() overwrites it
    return (err == ERROR_ACCESS_DENIED || err == ERROR_SHARING_VIOLATION) && !isDirectory(to)
               ? Attempt::Refused
               : Attempt::Failed;
}

/// A write's renames on Windows, one attempt per call (replace.cpp orders and retries them).
class WindowsReplace final : public ReplaceSteps {
  public:
    WindowsReplace(Handle& temp, std::wstring tempName, std::wstring file)
        : temp_(temp), tempName_(std::move(tempName)), file_(std::move(file)) {
        std::wstring target = file_;
        std::replace(target.begin(), target.end(), L'/', L'\\');
        const std::size_t bytes = target.size() * sizeof(WCHAR);
        // sizeof covers the header and fileName[1], which holds the terminator.
        rename_.resize(sizeof(RenameInfoEx) + bytes);
        auto* info = new (rename_.data()) RenameInfoEx{};
        info->flags = kRenameReplaceIfExists | kRenamePosixSemantics;
        info->rootDirectory = nullptr;
        info->fileNameLength = static_cast<DWORD>(bytes);
        std::memcpy(rename_.data() + offsetof(RenameInfoEx, fileName), target.c_str(),
                    bytes + sizeof(WCHAR));
    }

    /// With POSIX semantics a target that others hold open sharing deletion, as readers do, is
    /// replaced at once, and they read on from the old file. Even so it is denied now and then
    /// for a moment (seen with Defender on while a reader reopens the file), and a retry
    /// succeeds within milliseconds. Fails for good on Windows before 10 1607 and on file
    /// systems without POSIX semantics (FAT, some shares), which answer with another error.
    Attempt renameOver() override {
        if (::SetFileInformationByHandle(temp_.get(), kFileRenameInfoEx, rename_.data(),
                                         static_cast<DWORD>(rename_.size())) != 0) {
            return Attempt::Done;
        }
        return failedRename(file_);
    }

    bool closeTemporary() override { return temp_.close(); }

    /// Without POSIX semantics Windows refuses to replace a file that is open, even one opened
    /// with FILE_SHARE_DELETE, so a reader in the middle of its read refuses it for a moment.
    /// WRITE_THROUGH: the rename is on the disk when this returns.
    Attempt replace() override {
        if (::MoveFileExW(tempName_.c_str(), file_.c_str(),
                          MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
            return Attempt::Done;
        }
        return failedRename(file_);
    }

    /// Anything at the name, a folder included; a file being deleted reads no attributes.
    bool placeTaken() override {
        return ::GetFileAttributesW(file_.c_str()) != INVALID_FILE_ATTRIBUTES;
    }

    /// No REPLACE_EXISTING: only into an empty place, never over a licence written meanwhile
    /// (ERROR_ALREADY_EXISTS fails for good). A denial, as while the old file is still being
    /// deleted, is retried.
    Attempt moveIntoPlace() override {
        if (::MoveFileExW(tempName_.c_str(), file_.c_str(), MOVEFILE_WRITE_THROUGH) != 0) {
            return Attempt::Done;
        }
        return failedRename(file_);
    }

    /// Its kept name: the same, ending .kept for .tmp. Replaces nothing, and is atomic, so a
    /// file has that name only once it was whole.
    Attempt keepTemporary() override {
        if (::MoveFileExW(tempName_.c_str(), keptName().c_str(), MOVEFILE_WRITE_THROUGH) != 0) {
            return Attempt::Done;
        }
        return failedRename(keptName());
    }

    void discardOlderKept() override; // below WindowsStranded, which it uses

    std::wstring keptName() const { return tempName_.substr(0, tempName_.size() - 4) + L".kept"; }

    void deleteTemporary() override { ::DeleteFileW(tempName_.c_str()); }

    std::chrono::steady_clock::time_point now() override {
        return std::chrono::steady_clock::now();
    }

    void pause() override { std::this_thread::sleep_for(std::chrono::milliseconds(1)); }

  private:
    Handle& temp_;
    std::wstring tempName_;
    std::wstring file_;
    std::vector<unsigned char> rename_;
};

/// The temporary files createTemporary() made beside a licence file, newest first.
class WindowsStranded final : public StrandedSteps {
  public:
    /// suffix picks the files: L".kept" for those a failed write kept, L".tmp" for leftovers.
    WindowsStranded(std::wstring file, const wchar_t* suffix)
        : file_(std::move(file)), pattern_(file_ + L".*" + suffix) {
        const std::size_t slash = file_.find_last_of(L"\\/");
        folder_ = slash == std::wstring::npos ? std::wstring() : file_.substr(0, slash + 1);
    }

    /// Looks again each time, newest first by creation time.
    std::size_t temporaries() override {
        names_.clear();
        WIN32_FIND_DATAW found{};
        const HANDLE f = ::FindFirstFileExW(pattern_.c_str(), FindExInfoBasic, &found,
                                            FindExSearchNameMatch, nullptr, 0);
        if (f == INVALID_HANDLE_VALUE) {
            return 0;
        }
        std::vector<std::pair<unsigned long long, std::wstring>> byAge;
        do {
            if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                const auto created =
                    (static_cast<unsigned long long>(found.ftCreationTime.dwHighDateTime) << 32) |
                    found.ftCreationTime.dwLowDateTime;
                byAge.emplace_back(created, folder_ + found.cFileName);
            }
        } while (::FindNextFileW(f, &found) != 0);
        ::FindClose(f);
        std::sort(byAge.begin(), byAge.end(),
                  [](const auto& a, const auto& b) { return a.first > b.first; });
        for (auto& entry : byAge) {
            names_.push_back(std::move(entry.second));
        }
        return names_.size();
    }

    /// Shared for reading only: a writer's handle (GENERIC_WRITE) refuses it, so a write
    /// under way is never read half done.
    std::optional<std::string> readTemporary(std::size_t i) override {
        Handle h(::CreateFileW(names_[i].c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
                               nullptr));
        if (!h.valid()) {
            return std::nullopt;
        }
        StoredBlob blob = readChecked(names_[i], h.get());
        if (blob.status != StoredBlob::Status::Found) {
            return std::nullopt;
        }
        return std::move(blob.blob);
    }

    bool licencePresent() override { return present(file_); }

    const std::wstring& name(std::size_t i) const { return names_[i]; }

    bool moveIntoPlace(std::size_t i) override {
        return ::MoveFileExW(names_[i].c_str(), file_.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
    }

    /// Deleted when this handle closes; opened sharing reading only, so a writer's open file
    /// refuses it and is left alone.
    void removeTemporary(std::size_t i) override {
        const HANDLE h =
            ::CreateFileW(names_[i].c_str(), DELETE, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                          FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            ::CloseHandle(h);
        }
    }

    std::chrono::steady_clock::time_point now() override {
        return std::chrono::steady_clock::now();
    }

    void pause() override { std::this_thread::sleep_for(std::chrono::milliseconds(1)); }

  private:
    std::wstring file_;
    std::wstring pattern_;
    std::wstring folder_;
    std::vector<std::wstring> names_;
};

/// Writers hold the lock, so the others are older writes' kept files, never in flight; one a
/// scanner holds stays, and adoption still takes the newest first.
void WindowsReplace::discardOlderKept() {
    // Compared by the name alone, ignoring case as NTFS does: deleting this write's own kept
    // file would lose the licence.
    const auto leaf = [](const std::wstring& path) {
        const std::size_t slash = path.find_last_of(L"\\/");
        return slash == std::wstring::npos ? path : path.substr(slash + 1);
    };
    const std::wstring mine = leaf(keptName());
    WindowsStranded kept(file_, L".kept");
    const std::size_t n = kept.temporaries();
    for (std::size_t i = 0; i < n; ++i) {
        if (::_wcsicmp(leaf(kept.name(i)).c_str(), mine.c_str()) != 0) {
            kept.removeTemporary(i);
        }
    }
}

} // namespace

bool replaceWithTemporary(Handle& temp, std::wstring tempName, const std::wstring& file,
                          bool written) {
    WindowsReplace steps(temp, std::move(tempName), file);
    return replaceTemporary(steps, written);
}

bool adoptStrandedFile(const std::wstring& file) {
    WindowsStranded steps(file, L".kept");
    return adoptStranded(steps);
}

bool keptFilesRemain(const std::wstring& file) {
    WindowsStranded steps(file, L".kept");
    return steps.temporaries() != 0;
}

bool discardTemporaryFiles(const std::wstring& file) {
    WindowsStranded steps(file, L".kept");
    return discardTemporaries(steps);
}

void discardLeftovers(const std::wstring& file) {
    WindowsStranded steps(file, L".tmp");
    const std::size_t n = steps.temporaries();
    for (std::size_t i = 0; i < n; ++i) {
        steps.removeTemporary(i);
    }
}

} // namespace afterglow::platform::detail
