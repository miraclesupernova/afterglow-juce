// A Linux build without curl, as juce_add_plugin makes one without NEEDS_CURL TRUE: CurlCheck.h
// must refuse it (afterglow_juce_curl_check_refuses in ../CMakeLists.txt).
#define JUCE_LINUX 1
#define JUCE_USE_CURL 0
#include "../../CurlCheck.h"
