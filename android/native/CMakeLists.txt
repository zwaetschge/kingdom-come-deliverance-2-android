cmake_minimum_required(VERSION 3.22)
project(kcd2android C CXX ASM)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
option(W64_LAZY_JIT "Clean-room on-device Cranelift ARM64 JIT (zero lifted game code)" ON)
set(KCD2_JIT_LIB "${ROOT}/jit/target/aarch64-linux-android/release/libkcd2jit.a" CACHE FILEPATH "Cranelift ARM64 static library for Lazy JIT")
set(KCD2_VKD3D_DIR "${ROOT}/build/vkd3d-android-inst" CACHE PATH "Installed Android arm64 vkd3d-proton prefix")

add_compile_options(-march=armv8-a -moutline-atomics)
add_link_options("-Wl,-z,max-page-size=16384")

set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(${ROOT}/third_party/SDL3-3.4.8 sdl3)

set(ADRENO_DIR "")
if(EXISTS ${ROOT}/third_party/libadrenotools/CMakeLists.txt)
  set(ADRENO_DIR ${ROOT}/third_party/libadrenotools)
  add_subdirectory(${ADRENO_DIR} adrenotools)
endif()

file(GLOB RT_SOURCES CONFIGURE_DEPENDS ${ROOT}/runtime/src/*.c)
list(FILTER RT_SOURCES EXCLUDE REGEX ".*/gms2_compat\\.c$")
list(FILTER RT_SOURCES EXCLUDE REGEX ".*/modules_stub\\.c$")
if(W64_LAZY_JIT)
  list(FILTER RT_SOURCES EXCLUDE REGEX ".*/modules_aot\\.c$")
else()
  list(FILTER RT_SOURCES EXCLUDE REGEX ".*/modules_lazy\\.c$")
endif()

add_library(main SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/android_main.c
    ${CMAKE_CURRENT_SOURCE_DIR}/vk_driver.cpp
    ${RT_SOURCES}
    ${ROOT}/runtime/include/eh64.c
    ${ROOT}/gfx/kcd2_d3d12.cpp)

target_include_directories(main PRIVATE
    ${ROOT}/runtime/include
    ${ROOT}/runtime/src
    ${ROOT}/third_party/stb
    ${KCD2_VKD3D_DIR}/include/vkd3d-proton
    ${ROOT}/third_party/vkd3d-proton/khronos/Vulkan-Headers/include)

if(W64_LAZY_JIT)
  target_compile_definitions(main PRIVATE W64_LAZY_JIT=1)
endif()
if(ADRENO_DIR)
  target_compile_definitions(main PRIVATE HP_ADRENOTOOLS=1)
  target_link_libraries(main PRIVATE adrenotools)
  target_link_options(main PRIVATE "-Wl,--exclude-libs,libadrenotools.a:liblinkernsbypass.a")
endif()

target_compile_options(main PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-O2 -g -fwrapv -fno-strict-aliasing -ffp-contract=off -fsigned-char -Wno-unused-function -Wno-unused-parameter -Wno-sign-compare>
    $<$<COMPILE_LANGUAGE:CXX>:-O2 -std=c++17 -Wno-unused-parameter -Wno-missing-field-initializers>)

target_link_libraries(main PRIVATE
    SDL3::SDL3-shared
    "${KCD2_VKD3D_DIR}/lib/libvkd3d-proton-d3d12.so"
    "${KCD2_VKD3D_DIR}/lib/libvkd3d-proton-d3d12core.so"
    vulkan log android m dl)

if(W64_LAZY_JIT)
  target_link_libraries(main PRIVATE "${KCD2_JIT_LIB}")
endif()

target_link_options(main PRIVATE "-Wl,-z,max-page-size=16384")
set_target_properties(main PROPERTIES LINKER_LANGUAGE CXX)
