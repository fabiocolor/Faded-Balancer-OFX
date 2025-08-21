cmake_minimum_required(VERSION 3.18)
project(FadedBalancerPro CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Build universal on macOS for maximum compatibility
if(APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

# OpenFX headers vendored in docs
set(OFX_INCLUDE "${CMAKE_SOURCE_DIR}/docs/development/reference/openfx-headers")

add_library(FadedBalancerPro MODULE
  src/Plugin.cpp
  src/Parameters.cpp
  src/Processor.cpp)

target_include_directories(FadedBalancerPro PRIVATE ${OFX_INCLUDE} src)

# Reduce symbol visibility by default
if (MSVC)
  target_compile_definitions(FadedBalancerPro PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(FadedBalancerPro PRIVATE -fvisibility=hidden)
endif()

# Platform-specific bundle output
if(APPLE)
  set_target_properties(FadedBalancerPro PROPERTIES
    OUTPUT_NAME FadedBalancerPro
    PREFIX ""
    SUFFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/FadedBalancerPro.ofx.bundle/Contents/MacOS")
  add_custom_command(TARGET FadedBalancerPro POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:FadedBalancerPro>/../"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_SOURCE_DIR}/resources/Info.plist"
      "$<TARGET_FILE_DIR:FadedBalancerPro>/../Info.plist")
elseif(WIN32)
  set_target_properties(FadedBalancerPro PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/FadedBalancerPro.ofx.bundle/Contents/Win64"
    OUTPUT_NAME FadedBalancerPro.ofx)
elseif(UNIX)
  set_target_properties(FadedBalancerPro PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/FadedBalancerPro.ofx.bundle/Contents/Linux-x86-64"
    OUTPUT_NAME FadedBalancerPro.ofx)
endif()
