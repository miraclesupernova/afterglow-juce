/// @file machine_id_mac.cpp
/// macOS machine ID: IOPlatformUUID, readable in every sandboxed host tested.
#include "afterglow/fingerprint.hpp"
#include "afterglow/platform/machine_id.hpp"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>

namespace afterglow::platform {

std::string_view PlatformFingerprint::platformName() const {
    return afterglow::platform::kMacOS;
}

std::optional<std::string> PlatformFingerprint::machineId() const {
    // MACH_PORT_NULL is the default main port on every macOS; kIOMainPortDefault needs 12.
    const io_service_t device =
        IOServiceGetMatchingService(MACH_PORT_NULL, IOServiceMatching("IOPlatformExpertDevice"));
    if (device == IO_OBJECT_NULL) {
        return std::nullopt;
    }
    const auto value = static_cast<CFTypeRef>(
        IORegistryEntryCreateCFProperty(device, CFSTR("IOPlatformUUID"), kCFAllocatorDefault, 0));
    IOObjectRelease(device);
    if (value == nullptr) {
        return std::nullopt;
    }
    std::optional<std::string> out;
    char buf[128] = {};
    if (CFGetTypeID(value) == CFStringGetTypeID() &&
        CFStringGetCString(static_cast<CFStringRef>(value), buf, sizeof buf,
                           kCFStringEncodingASCII)) {
        out = std::string(buf);
    }
    CFRelease(value);
    return out;
}

} // namespace afterglow::platform
