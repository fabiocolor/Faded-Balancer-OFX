cmake_minimum_required(VERSION 3.18)
project(FadedBalancerPro CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Build universal on macOS for maximum compatibility
if(APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

# OpenFX headers
set(OFX_INCLUDE "${CMAKE_SOURCE_DIR}/include")

# CLEAN BUILD: Choose implementation
# Option 1: Full-featured CPU processing (COMPLETE v1.4.0 DCTL implementation)
# set(SOURCE_FILE "src/FadedBalancerPro_CPU.cpp")
# set(USE_METAL OFF)

# Option 2: Metal GPU acceleration with COMPLETE features (v1.4.0 implementation)
set(SOURCE_FILE "src/FadedBalancerPro_Metal.cpp")
set(USE_METAL ON)

# Option 3: Basic Metal test (simple gain only)
# set(SOURCE_FILE "src/FadedBalancerPro_Metal_Test.cpp")
# set(USE_METAL ON)

add_library(FadedBalancerPro MODULE
  ${SOURCE_FILE}
  lib/ofxsCore.cpp
  lib/ofxsImageEffect.cpp
  lib/ofxsInteract.cpp
  lib/ofxsLog.cpp
  lib/ofxsMultiThread.cpp
  lib/ofxsParams.cpp
  lib/ofxsProperty.cpp
  lib/ofxsPropertyValidation.cpp)

target_include_directories(FadedBalancerPro PRIVATE ${OFX_INCLUDE} src)

# Reduce symbol visibility by default
if (MSVC)
  target_compile_definitions(FadedBalancerPro PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(FadedBalancerPro PRIVATE -fvisibility=hidden)
endif()

# Platform-specific bundle output
if(APPLE)
  if(USE_METAL)
    # Metal GPU version - different name to avoid conflict
    set(BUNDLE_NAME "FadedBalancerProMetal.ofx.bundle")
    set(PLUGIN_BINARY_NAME "FadedBalancerProMetal.ofx")
  else()
    # CPU version
    set(BUNDLE_NAME "FadedBalancerPro.ofx.bundle")
    set(PLUGIN_BINARY_NAME "FadedBalancerPro.ofx")
  endif()

  set(BUNDLE_ROOT "${CMAKE_BINARY_DIR}/${BUNDLE_NAME}")
  set(BUNDLE_MACOS_DIR "${BUNDLE_ROOT}/Contents/MacOS")
  set(BUNDLE_CONTENTS_DIR "${BUNDLE_ROOT}/Contents")
  set_target_properties(FadedBalancerPro PROPERTIES
    OUTPUT_NAME ${PLUGIN_BINARY_NAME}
    PREFIX ""
    SUFFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${BUNDLE_MACOS_DIR}")
  
  # Always link Foundation
  find_library(FOUNDATION_FRAMEWORK Foundation)
  find_library(COREGRAPHICS_FRAMEWORK CoreGraphics)
  
  if(USE_METAL)
    # Metal GPU version
    find_library(METAL_FRAMEWORK Metal)
    if(METAL_FRAMEWORK AND FOUNDATION_FRAMEWORK)
      target_link_libraries(FadedBalancerPro 
        ${METAL_FRAMEWORK} 
        ${FOUNDATION_FRAMEWORK}
        ${COREGRAPHICS_FRAMEWORK})
      message(STATUS "FadedBalancer Pro: Metal GPU acceleration enabled")
      
      # Enable Objective-C++ for Metal integration
      set_source_files_properties(${SOURCE_FILE} PROPERTIES COMPILE_FLAGS "-x objective-c++")
    else()
      message(FATAL_ERROR "Metal framework required for GPU acceleration")
    endif()

    # Copy Metal shader source into bundle Resources for runtime compilation
    set(BUNDLE_RESOURCES_DIR "${BUNDLE_ROOT}/Contents/Resources")
    add_custom_command(TARGET FadedBalancerPro POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "${BUNDLE_RESOURCES_DIR}"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/src/FadedBalancerMetal.metal" "${BUNDLE_RESOURCES_DIR}/FadedBalancerMetal.metal"
      VERBATIM)
  else()
    # CPU version
    if(FOUNDATION_FRAMEWORK)
      target_link_libraries(FadedBalancerPro 
        ${FOUNDATION_FRAMEWORK}
        ${COREGRAPHICS_FRAMEWORK})
      message(STATUS "FadedBalancer Pro: CPU processing enabled")
    endif()
  endif()
  
  # Intentionally avoid Info.plist/PkgInfo as some hosts (Resolve) may ignore plugins with these present
  add_custom_command(TARGET FadedBalancerPro POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${BUNDLE_CONTENTS_DIR}"
    VERBATIM)
endif()
