# Applies the project-wide warning policy to a target.
#   pulse_enable_warnings(<target>)
function(pulse_enable_warnings target)
    if(MSVC)
        # C4324 (structure padded due to alignment specifier) is intended: the lock-free queues use
        # alignas(64) to keep their read and write indices on separate cache lines.
        # C4702 (unreachable code) is raised inside Qt's own headers (qmetatype.h, qvariant.h, qjsengine.h
        # with Qt 6.8 / MSVC 19.44), where we cannot fix it, and /WX would turn it into an error.
        target_compile_options(${target} PRIVATE /W4 /wd4324 /wd4702 /permissive- /utf-8)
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
