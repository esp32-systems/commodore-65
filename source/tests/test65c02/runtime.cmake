# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      runtime.cmake
#       Purpose :   test65c02 on the PC : the test runner and memory maps the PC harness
#                   uses (components/cpu65c02/test), as CMakeLists.txt adds them on the board.
#       Date :      14th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

list(APPEND APP_SOURCES
    ${LIBDIR}/../shared/parts/65c02/test/dormann.c
    ${LIBDIR}/../shared/parts/65c02/test/memory_flat.c
    ${LIBDIR}/../shared/parts/65c02/test/memory_x16.c)
include_directories(${LIBDIR}/../shared/parts/65c02/test)
