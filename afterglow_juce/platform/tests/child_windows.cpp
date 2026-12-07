// The test binary started again as a child process, on Windows.
#include "child_windows.hpp"

#include <shellapi.h>

namespace {

bool sameName(const std::wstring& entry, const std::wstring& name) {
    // Entries are NAME=value; a leading '=' belongs to the name (the per-drive "=C:" ones).
    const auto eq = entry.find(L'=', 1);
    if (eq == std::wstring::npos || eq != name.size()) {
        return false;
    }
    for (std::size_t i = 0; i < eq; ++i) {
        const auto lower = [](wchar_t c) {
            return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c - L'A' + L'a') : c;
        };
        if (lower(entry[i]) != lower(name[i])) {
            return false;
        }
    }
    return true;
}

} // namespace

Child startSelf(const std::vector<std::wstring>& args, const std::wstring* environment) {
    Child child;
    std::vector<wchar_t> self(32768);
    const DWORD len = ::GetModuleFileNameW(nullptr, self.data(), static_cast<DWORD>(self.size()));
    if (len == 0 || len >= self.size()) {
        return child;
    }
    const std::wstring exe(self.data(), len);
    std::wstring command = L"\"" + exe + L"\"";
    for (const auto& arg : args) {
        command += L" \"" + arg + L"\""; // no argument here holds a quote or ends in '\'
    }
    SECURITY_ATTRIBUTES inherit{};
    inherit.nLength = static_cast<DWORD>(sizeof inherit);
    inherit.bInheritHandle = TRUE;
    HANDLE readEnd = nullptr;
    HANDLE writeEnd = nullptr;
    if (::CreatePipe(&readEnd, &writeEnd, &inherit, 0) == 0) {
        return child;
    }
    ::SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0); // only the child's end goes
    // Every handle named here must be inheritable: the pipe's write end is, and the child
    // needs no stdin or stderr.
    STARTUPINFOW si{};
    si.cb = static_cast<DWORD>(sizeof si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nullptr;
    si.hStdOutput = writeEnd;
    si.hStdError = nullptr;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> line(command.begin(), command.end()); // CreateProcessW may write it
    line.push_back(L'\0');
    std::vector<wchar_t> env;
    if (environment != nullptr) {
        env.assign(environment->begin(), environment->end());
    }
    const BOOL started = ::CreateProcessW(
        exe.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_UNICODE_ENVIRONMENT,
        environment != nullptr ? env.data() : nullptr, nullptr, &si, &pi);
    ::CloseHandle(writeEnd); // the child's copy is the only one left: its end reads as EOF
    if (started == 0) {
        ::CloseHandle(readEnd);
        return child;
    }
    ::CloseHandle(pi.hThread);
    child.process = pi.hProcess;
    child.output = readEnd;
    return child;
}

std::string readToEnd(HANDLE output) {
    std::string out;
    char buf[512];
    DWORD n = 0;
    while (::ReadFile(output, buf, static_cast<DWORD>(sizeof buf), &n, nullptr) != 0 && n > 0) {
        out.append(buf, n);
    }
    return out;
}

std::wstring environmentWith(const std::vector<std::pair<std::wstring, std::wstring>>& changes) {
    std::vector<std::wstring> entries;
    if (wchar_t* block = ::GetEnvironmentStringsW()) {
        for (const wchar_t* p = block; *p != L'\0'; p += entries.back().size() + 1) {
            entries.emplace_back(p);
        }
        ::FreeEnvironmentStringsW(block);
    }
    for (const auto& [name, value] : changes) {
        bool found = false;
        for (auto& entry : entries) {
            if (sameName(entry, name)) {
                entry = name + L"=" + value;
                found = true;
            }
        }
        if (!found) {
            entries.push_back(name + L"=" + value);
        }
    }
    std::wstring block;
    for (const auto& entry : entries) {
        block += entry;
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

std::vector<std::string> wideArguments() {
    std::vector<std::string> out;
    int argc = 0;
    LPWSTR* argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
    for (int i = 0; argv != nullptr && i < argc; ++i) {
        out.push_back(narrow(argv[i]));
    }
    ::LocalFree(argv);
    return out;
}
