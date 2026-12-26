# Fails when a built plugin exports a symbol of the SDK's: two plugins with this module, of
# different versions, may be loaded in one host.
#
#   cmake -DBINARY=<file> -DNM=<nm> -P HiddenSymbols.cmake
execute_process(COMMAND "${NM}" -gU "${BINARY}" OUTPUT_VARIABLE symbols RESULT_VARIABLE failed)
if(failed OR symbols STREQUAL "")
    message(FATAL_ERROR "hidden symbols: '${NM}' found nothing in '${BINARY}'")
endif()
string(REGEX MATCHALL "[^\n]*9afterglow[^\n]*" exported "${symbols}")
list(LENGTH exported count)
if(count GREATER 0)
    list(GET exported 0 first)
    message(FATAL_ERROR "hidden symbols: ${count} of the SDK's are exported, such as: ${first}")
endif()
message(STATUS "hidden symbols: none of the SDK's is exported")
