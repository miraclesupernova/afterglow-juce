# The module folder is the whole SDK: a vendor copies it alone, or adds it in Projucer. This
# fails if any of its sources reaches outside it: a quoted include that resolves to a file
# outside the folder or isn't found from inside it (next to the file, or under the module's
# declared search paths), or an <afterglow/...> header that those search paths don't find. The
# tests are exempt: they use the shared vectors and the test fakes.
#
# It fails too if a source opens a page or shows a file with JUCE's own calls, which on Linux go
# through a shell: OpenPage.cpp is the one place that may, for the other systems.
#
#   cmake -DMODULE_DIR=path/to/afterglow_juce -P self_contained.cmake
if(NOT IS_DIRECTORY "${MODULE_DIR}")
    message(FATAL_ERROR "self_contained: MODULE_DIR is not a folder: '${MODULE_DIR}'")
endif()
get_filename_component(root "${MODULE_DIR}" REALPATH)

# The search paths, as the declaration in afterglow_juce.h gives them to JUCE and Projucer.
file(STRINGS "${root}/afterglow_juce.h" declared REGEX "^[ \t]*searchpaths:")
string(REGEX REPLACE "^[ \t]*searchpaths:[ \t]*" "" declared "${declared}")
string(REGEX REPLACE "[ \t,]+" ";" searchpaths "${declared}")
set(search_dirs "")
foreach(p IN LISTS searchpaths)
    if(NOT p STREQUAL "")
        list(APPEND search_dirs "${root}/${p}")
    endif()
endforeach()

file(GLOB_RECURSE sources LIST_DIRECTORIES false
    "${root}/*.h" "${root}/*.hpp" "${root}/*.c" "${root}/*.cpp" "${root}/*.mm")
set(problems "")
set(checked 0)
foreach(src IN LISTS sources)
    file(RELATIVE_PATH rel "${root}" "${src}")
    if(rel MATCHES "(^|/)tests/")
        continue()
    endif()
    math(EXPR checked "${checked} + 1")
    get_filename_component(dir "${src}" DIRECTORY)
    if(NOT rel MATCHES "^OpenPage\\.(h|cpp)$")
        file(STRINGS "${src}" opens
            REGEX "(launchInDefaultBrowser|revealToUser|startAsProcess|openDocument)[ \t]*\\(")
        if(opens)
            list(APPEND problems "${rel}: opens a page or file itself, not through OpenPage.h")
        endif()
    endif()
    file(STRINGS "${src}" includes REGEX "^[ \t]*#[ \t]*(include|import)[ \t]*[\"<]")
    foreach(line IN LISTS includes)
        if(line MATCHES "[\"]([^\"]+)[\"]")
            set(target "${CMAKE_MATCH_1}")
            set(found "")
            foreach(base IN ITEMS "${dir}" ${search_dirs})
                if(EXISTS "${base}/${target}")
                    get_filename_component(found "${base}/${target}" REALPATH)
                    break()
                endif()
            endforeach()
            if(NOT found)
                list(APPEND problems "${rel}: \"${target}\" is not found from inside the module")
            else()
                string(FIND "${found}" "${root}/" at)
                if(NOT at EQUAL 0)
                    list(APPEND problems "${rel}: \"${target}\" is outside the module")
                endif()
            endif()
        elseif(line MATCHES "<(afterglow/[^>]+)>")
            set(target "${CMAKE_MATCH_1}")
            set(found FALSE)
            foreach(base IN LISTS search_dirs)
                if(EXISTS "${base}/${target}")
                    set(found TRUE)
                endif()
            endforeach()
            if(NOT found)
                list(APPEND problems "${rel}: <${target}> is not under the declared searchpaths")
            endif()
        endif()
    endforeach()
endforeach()

if(problems)
    list(JOIN problems "\n  " text)
    message(FATAL_ERROR "Problems in the module's sources:\n  ${text}")
endif()
message(STATUS "self_contained: ${checked} files, none reaches outside the module")
