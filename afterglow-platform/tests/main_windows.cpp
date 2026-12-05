// The test runner on Windows: Catch2's, unless this run is a child the tests started
// (child_windows.hpp).
#include "child_windows.hpp"

#include <catch2/catch_session.hpp>
#include <cstring>

int main(int argc, char* argv[]) {
    if (argc > 1 && std::strcmp(argv[1], kLockHolderFlag) == 0) {
        return lockHolderMain();
    }
    if (argc > 1 && std::strcmp(argv[1], kPrintPathsFlag) == 0) {
        return printPathsMain();
    }
    return Catch::Session().run(argc, argv);
}
