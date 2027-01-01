cmake_minimum_required(VERSION 3.22.1)
project(xfer_jni LANGUAGES C)

set(XFER_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(XFER_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(XFER_BUILD_GUI OFF CACHE BOOL "" FORCE)
set(XFER_BUILD_BENCH OFF CACHE BOOL "" FORCE)
set(XFER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(XFER_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(XFER_AUTO_SUBMODULE OFF CACHE BOOL "" FORCE)
set(XFER_ENABLE_WERROR OFF CACHE BOOL "" FORCE)

add_subdirectory("../../../../../.." "${CMAKE_CURRENT_BINARY_DIR}/xfer_build" EXCLUDE_FROM_ALL)

add_library(xfer_jni SHARED xfer_jni.c)
set_target_properties(xfer_jni PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
  C_VISIBILITY_PRESET hidden
)
target_link_libraries(xfer_jni PRIVATE xfer::xfer log)
target_link_options(xfer_jni PRIVATE -Wl,-z,max-page-size=16384 -Wl,--exclude-libs,ALL)
