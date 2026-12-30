# Fails when a built plugin exports a symbol of the SDK's: two plugins with this module, of
# different versions, may be loaded in one host. The SDK's names all hold "afterglow": its C++
# namespace, and the prefix its copy of Monocypher's C functions has.
#
#   cmake -DBINARY=<file> -DNM=<nm> -P HiddenSymbols.cmake
execute_process(COMMAND "${NM}" -gU "${BINARY}" OUTPUT_VARIABLE symbols RESULT_VARIABLE failed)
if(failed OR symbols STREQUAL "")
    message(FATAL_ERROR "hidden symbols: '${NM}' found nothing in '${BINARY}'")
endif()
string(REGEX MATCHALL "[^\n]*afterglow[^\n]*" exported "${symbols}")
list(LENGTH exported count)
if(count GREATER 0)
    list(GET exported 0 first)
    message(FATAL_ERROR "hidden symbols: ${count} of the SDK's are exported, such as: ${first}")
endif()
message(STATUS "hidden symbols: none of the SDK's is exported")
