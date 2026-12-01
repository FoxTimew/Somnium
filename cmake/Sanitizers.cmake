# Instruments project code for lifetime and undefined-behavior checks.
# Windows uses the regular presets; the sanitizer preset targets Linux/macOS.
if(SOMNIUM_ENABLE_SANITIZERS AND (WIN32 OR MSVC))
    message(FATAL_ERROR "SOMNIUM_ENABLE_SANITIZERS requires Linux or macOS with Clang/GCC")
endif()
function(somnium_sanitizers target)
    if(SOMNIUM_ENABLE_SANITIZERS)
        # ASan recommends at least O1: O0 helper/instrumentation overhead can starve
        # the real dummy audio clock during bounded module transactions. Keep Debug
        # assertions, symbols, all sanitizer checks and readable non-tail stack frames.
        target_compile_options(${target} PRIVATE -O1 -fsanitize=address,undefined
            -fno-omit-frame-pointer -fno-optimize-sibling-calls)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()
