/// @file paths.cpp
/// The licence folder's layout, the same on every system: <data root>/Afterglow/<account>/
/// <product>/, where each system's adapter says what the data root is.
#include "afterglow/platform/paths.hpp"

#include "io.hpp"

namespace afterglow::platform {
namespace {

bool afterglowId(std::string_view id, std::string_view prefix) {
    if (id.size() <= prefix.size() || id.size() > 64 || id.substr(0, prefix.size()) != prefix) {
        return false;
    }
    for (const char c : id.substr(prefix.size())) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'))) {
            return false;
        }
    }
    return true;
}

} // namespace

std::optional<std::string> licenseDirectory(std::string_view accountId,
                                            std::string_view productId) {
    if (!afterglowId(accountId, "acc_") || !afterglowId(productId, "prd_")) {
        return std::nullopt;
    }
    const auto root = detail::dataRoot();
    if (!root) {
        return std::nullopt;
    }
    std::string out = *root;
    for (const std::string_view part : {std::string_view("Afterglow"), accountId, productId}) {
        out.push_back(detail::kSeparator);
        out.append(part);
    }
    return out;
}

std::string licenseFile(const std::string& directory) {
    return directory + detail::kSeparator + "license.agl";
}

std::string lockFile(const std::string& directory) {
    return directory + detail::kSeparator + "license.lock";
}

bool makeLicenseDirectory(const std::string& directory) {
    return detail::makeDirectories(directory);
}

} // namespace afterglow::platform
