/// @file system_macros.hpp
/// Ordinary words that X11's and Windows' headers define as macros, defined here as they are
/// there. A plugin's file may include those headers before the SDK's, so the tests include every
/// public header of the SDK after this one: a name that one of these would replace doesn't build.
/// (KeyPress is missing: it is JUCE's own class.) The standard library comes first: GCC's own
/// headers don't compile after min and max.
#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

// NOLINTBEGIN
// X11/X.h and X11/Xlib.h.
#undef None
#define None 0L
#undef Status
#define Status int
#undef Bool
#define Bool int
#undef True
#define True 1
#undef False
#define False 0
#define Success 0
#define Always 2
#define WhenMapped 1
#define NotUseful 0
#define Above 0
#define Below 1
#define Opposite 4
#define Complex 0
#define Convex 2
#define Unsorted 0
#define BadRequest 1
#define BadValue 2
#define BadAccess 10
#define BadAlloc 11
#define BadName 15
#define BadLength 16
#define ButtonPress 4
#define ButtonRelease 5
#define KeyRelease 3
#define Expose 12
#define FocusIn 9
#define FocusOut 10
#define GrabSuccess 0
#define CurrentTime 0L
#define ControlMask (1 << 2)
#define ClientMessage 33

// <windows.h> and what it includes.
#undef min
#undef max
#define min(a, b) (((a) < (b)) ? (a) : (b))
#define max(a, b) (((a) > (b)) ? (a) : (b))
#undef small
#define small char
#undef interface
#define interface struct
#undef near
#define near
#undef far
#define far
#undef IN
#define IN
#undef OUT
#define OUT
#undef OPTIONAL
#define OPTIONAL
#undef ERROR
#define ERROR 0
#undef DELETE
#define DELETE (0x00010000L)
#undef IGNORE
#define IGNORE 0
#undef INFINITE
#define INFINITE 0xFFFFFFFF
#undef NO_ERROR
#define NO_ERROR 0L
#undef GetObject
#define GetObject GetObjectW
#undef GetMessage
#define GetMessage GetMessageW
#undef SendMessage
#define SendMessage SendMessageW
#undef GetUserName
#define GetUserName GetUserNameW
#undef GetCurrentTime
#define GetCurrentTime() GetTickCount()
#undef CreateFile
#define CreateFile CreateFileW
#undef DeleteFile
#define DeleteFile DeleteFileW
#undef CreateWindow
#define CreateWindow(name) CreateWindowW(name)
#undef DrawText
#define DrawText DrawTextW
#undef LoadIcon
#define LoadIcon LoadIconW
// NOLINTEND
