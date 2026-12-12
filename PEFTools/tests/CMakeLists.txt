find_package(Threads REQUIRED)
add_executable(BeOSMWRuntimeTest
    ../../BeBoxTests/mw_runtime_test.cc
    ../../libretro/beosmw-vtable.c
    ../../libretro/beosmw-slot.c
    ../../libretro/beosmw-rtti.cc)
target_link_libraries(BeOSMWRuntimeTest PRIVATE Threads::Threads)
add_test(NAME BeOSMW.Runtime COMMAND BeOSMWRuntimeTest)
