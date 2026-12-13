cmake_minimum_required(VERSION 3.22)
project(kcd2_host C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(RT ${ROOT}/runtime/src)
set(VKD3D_INST ${ROOT}/build/vkd3d-host-inst)
set(JIT_LIB ${ROOT}/jit/target/release/libkcd2jit.a)

file(GLOB RT_SRCS CONFIGURE_DEPENDS ${RT}/*.c)
list(FILTER RT_SRCS EXCLUDE REGEX "gms2_compat\\.c$")

add_executable(kcd2-host
    main.c
    ${RT_SRCS}
    ${ROOT}/runtime/include/eh64.c
    ${ROOT}/gfx/kcd2_d3d12.cpp
)

target_compile_definitions(kcd2-host PRIVATE W64_LAZY_JIT=1)
target_include_directories(kcd2-host PRIVATE
    ${ROOT}/runtime/include
    ${RT}
    ${VKD3D_INST}/include/vkd3d-proton
    ${ROOT}/third_party/vkd3d-proton/khronos/Vulkan-Headers/include
)
target_compile_options(kcd2-host PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-O2 -fwrapv -fno-strict-aliasing -ffp-contract=off -Wno-unused-function -Wno-unused-parameter -Wno-sign-compare>
    $<$<COMPILE_LANGUAGE:CXX>:-O2 -std=c++17 -Wno-unused-parameter -Wno-missing-field-initializers>
)
target_link_options(kcd2-host PRIVATE
    -Wl,--export-dynamic
    -Wl,-rpath,${VKD3D_INST}/lib64
    -Wl,--no-as-needed
)
target_link_libraries(kcd2-host PRIVATE
    ${VKD3D_INST}/lib64/libvkd3d-proton-d3d12.so
    ${VKD3D_INST}/lib64/libvkd3d-proton-d3d12core.so
    ${JIT_LIB}
    X11
    pthread
    dl
    m
)
