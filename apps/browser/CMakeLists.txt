add_executable(frontier main.cpp)
target_link_libraries(frontier PRIVATE frontier_gameplay frontier_browser frontier_webgpu)

# Every flag is explained in docs/BUILD.md.
target_link_options(frontier PRIVATE
    -sMODULARIZE=1
    -sEXPORT_ES6=1
    -sEXPORT_NAME=createFrontier
    -sENVIRONMENT=web,worker
    -sFILESYSTEM=0
    -sEXIT_RUNTIME=0
    -sEXPORTED_FUNCTIONS=_main,_free,_malloc
    -sINITIAL_MEMORY=64MB
    -sMAXIMUM_MEMORY=1GB
    -sALLOW_MEMORY_GROWTH=1
    -sSTACK_SIZE=1MB
    -sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToNewUTF8,HEAPF32,wasmMemory
    "$<$<CONFIG:Debug>:-sASSERTIONS=2;-sSTACK_OVERFLOW_CHECK=2;-gsource-map>"
    "$<$<CONFIG:Release>:--closure=1>")
if(FRONTIER_WASM_THREADS)
    target_link_options(frontier PRIVATE
        "-sPTHREAD_POOL_SIZE=Math.min(4,navigator.hardwareConcurrency)"
        -Wno-pthreads-mem-growth)
endif()

set(FRONTIER_DIST ${CMAKE_BINARY_DIR}/dist)
set_target_properties(frontier PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${FRONTIER_DIST})

set(FRONTIER_WEB_FILES index.html style.css bootstrap.js audio.js character.js creator.js interface.js player_images.js
    saves.js scans.js scan_worker.js wardrobe.js)
list(TRANSFORM FRONTIER_WEB_FILES PREPEND ${PROJECT_SOURCE_DIR}/web/ OUTPUT_VARIABLE web_sources)
file(GLOB_RECURSE asset_files CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/assets/*)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/web.stamp
    COMMAND ${CMAKE_COMMAND} -E make_directory ${FRONTIER_DIST}
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${web_sources} ${FRONTIER_DIST}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/assets ${FRONTIER_DIST}/assets
    COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_CURRENT_BINARY_DIR}/web.stamp
    DEPENDS ${web_sources} ${asset_files}
    VERBATIM)
add_custom_target(frontier_web ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/web.stamp)
