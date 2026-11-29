# Applies the project-wide warning policy to a target.
#   pulse_enable_warnings(<target>)
function(pulse_enable_warnings target)
    if(MSVC)
        # C4324 (structure padded due to alignment specifier) is intended: the lock-free queues use
        # alignas(64) to keep their read and write indices on separate cache lines.
        target_compile_options(${target} PRIVATE /W4 /wd4324 /permissive- /utf-8)
        if(PULSE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(PULSE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()
