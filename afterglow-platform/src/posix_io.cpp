/// @file posix_io.cpp
/// Directory creation for the licence folder.
#include "posix_io.hpp"

#include <sys/stat.h>

namespace afterglow::platform::detail {

bool makeDirectories(const std::string& directory) {
    // Each mkdir's own answer is ignored: an existing folder may answer EEXIST or, under some
    // confinement, a refusal, and a real failure shows below as a missing folder.
    for (std::size_t at = 1; at <= directory.size(); ++at) {
        if (at == directory.size() || directory[at] == '/') {
            ::mkdir(directory.substr(0, at).c_str(), 0700);
        }
    }
    struct stat st{};
    return ::stat(directory.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

} // namespace afterglow::platform::detail
