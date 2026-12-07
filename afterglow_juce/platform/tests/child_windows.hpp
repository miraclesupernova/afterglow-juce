// The test binary started again as a child process, on Windows: main_windows.cpp hands a run
// whose first argument is one of these flags to its main, instead of Catch2.
#pragma once

#include "windows_text.hpp"

#include <string>
#include <vector>

/// A LockHolder's child (lock_holder_windows.cpp): takes the lock, reports, holds it.
inline constexpr const char* kLockHolderFlag = "--afterglow-hold-lock";
int lockHolderMain();

/// Prints realHome() and a licenseDirectory() on two lines (paths_windows_test.cpp).
inline constexpr const char* kPrintPathsFlag = "--afterglow-print-paths";
int printPathsMain();

/// A started child: its process and the read end of its stdout.
struct Child {
    HANDLE process = nullptr;
    HANDLE output = nullptr;
};

/// Starts this binary again with args after its own name, its stdout on a pipe and no other
/// standard handle. environment is a CreateProcessW Unicode environment block (each
/// "NAME=value" NUL-terminated, then a final NUL), or null for this process's. Nothing started
/// leaves both handles null.
Child startSelf(const std::vector<std::wstring>& args, const std::wstring* environment);

/// Everything the child writes until it closes its stdout or exits.
std::string readToEnd(HANDLE output);

/// This process's environment with the named variables set to the given values (in place, so
/// the block stays in the order Windows keeps it), as a block for startSelf.
std::wstring environmentWith(const std::vector<std::pair<std::wstring, std::wstring>>& changes);

/// The arguments the system passed to this process, UTF-8 (main's argv is in the code page).
std::vector<std::string> wideArguments();
