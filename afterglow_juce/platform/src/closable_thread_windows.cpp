/// @file closable_thread_windows.cpp
/// ClosableThread on Windows.
#include "afterglow/platform/closable_thread.hpp"
#include "windows_io.hpp"

namespace afterglow::platform {

void ClosableThread::lowerThisThread() noexcept {
    ::SetThreadPriority(::GetCurrentThread(), THREAD_PRIORITY_LOWEST);
}

bool ClosableThread::ended(int ms) {
    // The thread itself, not the body's word: as the process ends, Windows ends every other thread
    // before a static object's destructor gets here, and that one will never say it is over.
    return ::WaitForSingleObject(static_cast<HANDLE>(thread_.native_handle()),
                                 static_cast<DWORD>(ms)) == WAIT_OBJECT_0;
}

bool keepBinaryLoaded() noexcept {
    static const char here = 0;
    HMODULE self = nullptr;
    return ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_PIN,
                                reinterpret_cast<LPCWSTR>(&here), &self) != 0;
}

} // namespace afterglow::platform
