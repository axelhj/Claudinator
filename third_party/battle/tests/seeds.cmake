function(launch result)
    execute_process(COMMAND "${BATTLE}" --frames 1 ${ARGN}
        OUTPUT_VARIABLE output OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    if(NOT output MATCHES "^Seed ([1-9][0-9]*)$" OR CMAKE_MATCH_1 GREATER 2147483646)
        message(FATAL_ERROR "Unexpected seed output '${output}'")
    endif()
    set(${result} "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()

launch(first --shot random-map.bmp)
launch(second)
launch(third)
if(first STREQUAL second AND first STREQUAL third)
    message(FATAL_ERROR "All three launches used the same default seed")
endif()

launch(replay --seed "${first}" --shot replay-map.bmp)
if(NOT replay STREQUAL first)
    message(FATAL_ERROR "Explicit seed changed on replay")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files random-map.bmp replay-map.bmp
    COMMAND_ERROR_IS_FATAL ANY)
