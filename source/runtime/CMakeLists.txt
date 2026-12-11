# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      CMakeLists.txt
#       Purpose :   The runtime : an application, with the library, on the PC using SDL 3.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       The runtime replaces the library's low level parts (the hardware : common, display,
#       usb, sound output and storage) with its own, in source/, and uses the rest of the
#       library as it is. To add a part that is the same on both, add its include directory
#       and its sources below.
#
cmake_minimum_required(VERSION 3.13)
project(runtime)

if (NOT CMAKE_BUILD_TYPE)                                                           # Optimised, unless asked otherwise
    set(CMAKE_BUILD_TYPE Release)                                                   # (-DCMAKE_BUILD_TYPE=Debug).
endif()

add_compile_definitions(RUNTIME)
add_compile_definitions(DEBUG)
#
#       The CPU debugger, as on the board, only if the application asks for it
#       (CPU_DEBUGGER = 1 in its Makefile). -debug starts it stopped.
#
option(CPU_DEBUGGER "Include the CPU debugger" OFF)
if (CPU_DEBUGGER)
    add_compile_definitions(CPU_DEBUGGER)
endif()
#
#       BACKSLASH=1 makes file names use \ instead of / (Windows). The makefiles pass it;
#       if not given, it is set from the platform.
#
if (NOT DEFINED BACKSLASH)
    if (WIN32)
        set(BACKSLASH 1)
    else()
        set(BACKSLASH 0)
    endif()
endif()
add_compile_definitions(BACKSLASH=${BACKSLASH})

add_compile_options(-Wall -Wno-unused-variable -Wno-unused-function -Werror -Wno-char-subscripts)
#
#       Include directories : the runtime's, and each part's.
#
include_directories(include)
set(LIBDIR ${ROOTDIR}/library)
include_directories(${LIBDIR}/include)
foreach(part common display usb keyboard hid sound storage cpu4510 cia dma vic3 sid c65 control)
    include_directories(${LIBDIR}/${part}/include)
endforeach()

find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3)
#
#       The runtime, the application, and the parts of the library that are the same on both.
#
file(GLOB_RECURSE RUNTIME_SOURCES "source/*.c")
file(GLOB APP_TOP_SOURCES "${APPDIR}/*.[csS]")
file(GLOB_RECURSE APP_SOURCES "${APPDIR}/app/*.[csS]")
include_directories(${APPDIR}/include)
include_directories(${LIBDIR}/cpu4510/debugger)

file(GLOB_RECURSE SHARED_LIB
    "${LIBDIR}/keyboard/src/*.c"
    "${LIBDIR}/hid/src/*.c"
    "${LIBDIR}/cpu4510/src/*.c"
    "${LIBDIR}/cia/src/*.c"
    "${LIBDIR}/dma/src/*.c"
    "${LIBDIR}/vic3/src/*.c"
    "${LIBDIR}/sid/src/*.c"
    "${LIBDIR}/c65/src/*.c"
    "${LIBDIR}/control/src/*.c")
if (CPU_DEBUGGER)
    file(GLOB debugger_sources "${LIBDIR}/cpu4510/debugger/*.c")
    list(APPEND SHARED_LIB ${debugger_sources})
endif()
list(APPEND SHARED_LIB
    ${LIBDIR}/display/src/draw.c
    ${LIBDIR}/sound/src/beep.c
    ${LIBDIR}/sound/src/sample.c
    ${LIBDIR}/storage/src/fileio/changedir.c)

#
#       The library parts are a static library, as they are on the board : an application
#       gets only the parts it uses (testcpu has its own CPU, so not the C65's).
#
add_library(shared STATIC ${SHARED_LIB})
target_link_libraries(shared PRIVATE SDL3::SDL3)
add_executable(runtime ${APP_TOP_SOURCES} ${APP_SOURCES} ${RUNTIME_SOURCES})
target_link_libraries(runtime PRIVATE shared SDL3::SDL3 m)
if (WIN32)
    target_link_libraries(runtime PRIVATE ws2_32)                                   # -control's TCP port
endif()
