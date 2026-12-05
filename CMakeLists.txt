# HX2 firmware, ESP-IDF project. Built through PlatformIO (platformio.ini); the main
# component is firmware/main (PlatformIO's src_dir), the others live in firmware/components.
cmake_minimum_required(VERSION 3.16)

list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/firmware/components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(hx2)
