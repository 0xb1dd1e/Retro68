find_package(Threads REQUIRED)
add_executable(BeOSMWRuntimeTest
    ${CMAKE_SOURCE_DIR}/BeBoxTests/mw_runtime_test.cc
    ${CMAKE_SOURCE_DIR}/libretro/beosmw-vtable.c
    ${CMAKE_SOURCE_DIR}/libretro/beosmw-slot.c
    ${CMAKE_SOURCE_DIR}/libretro/beosmw-rtti.cc)
target_link_libraries(BeOSMWRuntimeTest PRIVATE Threads::Threads)
add_test(NAME BeOSMW.Runtime COMMAND BeOSMWRuntimeTest)
