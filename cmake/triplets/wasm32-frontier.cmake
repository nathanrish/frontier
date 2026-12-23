# The stock Emscripten triplet, with threads: every object in a threaded WASM module needs atomics.
include("${VCPKG_ROOT_DIR}/triplets/community/wasm32-emscripten.cmake")
set(VCPKG_C_FLAGS "-pthread")
set(VCPKG_CXX_FLAGS "-pthread")
