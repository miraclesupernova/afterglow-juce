# The SDK in two projects that aren't JUCE's, each configured and built from nothing, as a
# seller's would be:
#
# 1. core/example, which takes the SDK with FetchContent and links afterglow::platform: it
#    builds, links and runs.
# 2. A project that adds the SDK with add_subdirectory() and links nothing of it, as a JUCE
#    plugin's does: the SDK's libraries and tests stay unbuilt, whatever the project's options.
#
#   cmake -DSDK_DIR=... -DWORK_DIR=... -DGENERATOR=... [-DPLATFORM= -DMAKE_PROGRAM= -DCXX=
#         -DCC= -DCONFIG=] -P without_juce.cmake
foreach(needed SDK_DIR WORK_DIR GENERATOR)
    if(NOT ${needed})
        message(FATAL_ERROR "without_juce: ${needed} is not set")
    endif()
endforeach()
if(NOT CONFIG)
    set(CONFIG Debug)
endif()

set(toolchain -G ${GENERATOR} -DCMAKE_BUILD_TYPE=${CONFIG})
if(PLATFORM)
    list(APPEND toolchain -A ${PLATFORM})
endif()
foreach(pair "MAKE_PROGRAM;CMAKE_MAKE_PROGRAM" "CXX;CMAKE_CXX_COMPILER" "CC;CMAKE_C_COMPILER")
    list(GET pair 0 from)
    list(GET pair 1 to)
    if(${from})
        list(APPEND toolchain "-D${to}=${${from}}")
    endif()
endforeach()

# run(<what> <output variable> <command>...): fails the test with the command's output.
function(run what out)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE rc OUTPUT_VARIABLE text ERROR_VARIABLE text)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "without_juce: ${what} failed (${rc}):\n${text}")
    endif()
    set(${out} "${text}" PARENT_SCOPE)
endfunction()

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}")

# 1. The example.
set(build "${WORK_DIR}/example")
run("configuring the example" log ${CMAKE_COMMAND} -S "${SDK_DIR}/afterglow_juce/core/example"
    -B "${build}" ${toolchain})
run("building the example" log ${CMAKE_COMMAND} --build "${build}" --config ${CONFIG})
file(GLOB_RECURSE program "${build}/licence_console" "${build}/licence_console.exe")
if(NOT program)
    message(FATAL_ERROR "without_juce: the example built no program:\n${log}")
endif()
list(GET program 0 program)
run("running the example" said "${program}" "${WORK_DIR}/licence" "SERIAL-1")
foreach(line "load: Ok" "activate: Unreachable" "state: Unlicensed" "a new instance plays: no")
    if(NOT said MATCHES "${line}")
        message(FATAL_ERROR "without_juce: the example didn't say \"${line}\":\n${said}")
    endif()
endforeach()

# 2. A project that only adds the SDK.
set(idle "${WORK_DIR}/idle")
file(WRITE "${idle}/CMakeLists.txt" "cmake_minimum_required(VERSION 3.24)
project(idle LANGUAGES CXX)
add_subdirectory(\"${SDK_DIR}\" sdk)
if(NOT COMMAND afterglow_juce_licence_logo)
    message(FATAL_ERROR \"no afterglow_juce_licence_logo()\")
endif()
")
run("configuring a project that only adds the SDK" log ${CMAKE_COMMAND} -S "${idle}"
    -B "${idle}/build" ${toolchain} -DAFTERGLOW_BUILD_TESTS=ON)
run("building it" log ${CMAKE_COMMAND} --build "${idle}/build" --config ${CONFIG})
file(GLOB_RECURSE built "${idle}/build/*afterglow_*.a" "${idle}/build/*afterglow_*.lib"
    "${idle}/build/*afterglow_*.o" "${idle}/build/*afterglow_*.obj")
file(GLOB fetched "${idle}/build/_deps/*")
if(built OR fetched)
    message(FATAL_ERROR "without_juce: a project that links nothing of the SDK built or fetched "
        "${built} ${fetched}")
endif()
message(STATUS "without_juce: the example builds and runs; an unused SDK builds nothing")
