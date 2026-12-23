# Usage requirements shared by every FRONTIER target. Third-party code does not link this.
add_library(frontier_options INTERFACE)

target_compile_options(frontier_options INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wnon-virtual-dtor
    -Wold-style-cast -Woverloaded-virtual -Wnull-dereference -Wimplicit-fallthrough -Werror
    # Leaving fields at their defaults is what designated initialisers are for.
    -Wno-missing-designated-field-initializers)

if(EMSCRIPTEN)
    # Exceptions and RTTI are off in the browser build: smaller code, and errors use std::expected.
    target_compile_options(frontier_options INTERFACE -fno-exceptions -fno-rtti)
    if(FRONTIER_WASM_THREADS)
        # Must be global: every object linked into a threaded module needs atomics.
        add_compile_options(-pthread)
        add_link_options(-pthread)
    endif()
endif()

if(WIN32)
    target_compile_definitions(frontier_options INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN
                                                          _CRT_SECURE_NO_WARNINGS)
endif()

if(FRONTIER_SANITIZE)
    add_compile_options(-fsanitize=${FRONTIER_SANITIZE} -fno-sanitize-recover=all
                        -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${FRONTIER_SANITIZE})
    if(WIN32)
        # The prebuilt GoogleTest has no STL container annotations, so they must be off everywhere.
        add_compile_definitions(_DISABLE_STL_ANNOTATION _DISABLE_STRING_ANNOTATION
                                _DISABLE_VECTOR_ANNOTATION _DISABLE_OPTIONAL_ANNOTATION)
    endif()
endif()

# Puts the AddressSanitizer runtime next to a Windows executable, so it runs from anywhere.
function(frontier_copy_sanitizer_runtime target)
    if(WIN32 AND FRONTIER_SANITIZE MATCHES "address")
        execute_process(
            COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=clang_rt.asan_dynamic-x86_64.dll
            OUTPUT_VARIABLE runtime OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
        if(NOT EXISTS "${runtime}")
            cmake_path(GET CMAKE_CXX_COMPILER PARENT_PATH bin)
            file(GLOB runtime "${bin}/../lib/clang/*/lib/*/clang_rt.asan_dynamic-x86_64.dll")
        endif()
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${runtime} $<TARGET_FILE_DIR:${target}>
            VERBATIM)
    endif()
endfunction()
