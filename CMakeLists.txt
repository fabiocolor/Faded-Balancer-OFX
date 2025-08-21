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

# Local OFX Support Library
set(OFX_SUPPORT_INCLUDE "${CMAKE_SOURCE_DIR}/include")

add_library(FadedBalancerPro MODULE
  src/FadedBalancerMinimal.cpp
  lib/ofxsCore.cpp
  lib/ofxsImageEffect.cpp
  lib/ofxsInteract.cpp
  lib/ofxsLog.cpp
  lib/ofxsMultiThread.cpp
  lib/ofxsParams.cpp
  lib/ofxsProperty.cpp
  lib/ofxsPropertyValidation.cpp)

target_include_directories(FadedBalancerPro PRIVATE ${OFX_INCLUDE} ${OFX_SUPPORT_INCLUDE} src)

# Reduce symbol visibility by default
if (MSVC)
  target_compile_definitions(FadedBalancerPro PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(FadedBalancerPro PRIVATE -fvisibility=hidden)
endif()

# Platform-specific bundle output
if(APPLE)
  set_target_properties(FadedBalancerPro PROPERTIES
    OUTPUT_NAME FadedBalancerPro.ofx
    PREFIX ""
    SUFFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/FadedBalancerPro.ofx.bundle/Contents/MacOS")
  # Don't copy Info.plist - it can interfere with OFX discovery
elseif(WIN32)
  set_target_properties(FadedBalancerPro PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/FadedBalancerPro.ofx.bundle/Contents/Win64"
    OUTPUT_NAME FadedBalancerPro.ofx)
elseif(UNIX)
  set_target_properties(FadedBalancerPro PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/FadedBalancerPro.ofx.bundle/Contents/Linux-x86-64"
    OUTPUT_NAME FadedBalancerPro.ofx)
endif()
