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

# Build Configuration - Explicitly set defaults
set(USE_CUDA OFF CACHE BOOL "Build CUDA version")
set(USE_METAL ON)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)

# Logging Configuration
# Set to ON for development (default), OFF for release builds
# Users can still enable/disable via OFX_PLUGIN_LOGFILE and OFX_PLUGIN_DISABLE_LOG env vars
option(ENABLE_LOGGING_BY_DEFAULT "Enable logging by default (ON for dev, OFF for release)" ON)
if(ENABLE_LOGGING_BY_DEFAULT)
  add_definitions(-DENABLE_LOGGING_BY_DEFAULT=1)
  message(STATUS "Logging: ENABLED by default (development mode)")
else()
  add_definitions(-DENABLE_LOGGING_BY_DEFAULT=0)
  message(STATUS "Logging: DISABLED by default (release mode)")
endif()
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)
set(USE_CUDA OFF)

if(USE_CUDA)
  message(STATUS "Build Mode: CUDA GPU Acceleration")
  set(SOURCE_FILE "src/FadedBalancerPro_CUDA.cpp")
  
  enable_language(CUDA)
  set(CMAKE_CUDA_ARCHITECTURES "50;60;70;75;80;86;89" CACHE STRING "CUDA architectures")
  find_package(CUDAToolkit REQUIRED)
  
  # Add CUDA kernel
  list(APPEND SOURCE_FILE "src/FadedBalancerCUDA.cu")
  
elseif(USE_METAL)
  message(STATUS "Build Mode: Metal GPU Acceleration")
  set(SOURCE_FILE "src/FadedBalancerPro_Metal.cpp")
  
else()
  message(STATUS "Build Mode: CPU Reference")
  set(SOURCE_FILE "src/FadedBalancerPro_CPU.cpp")
endif()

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

if(USE_CUDA)
  target_link_libraries(FadedBalancerPro PRIVATE CUDA::cudart)
  set_target_properties(FadedBalancerPro PROPERTIES
    CUDA_SEPARABLE_COMPILATION ON
    CUDA_RESOLVE_DEVICE_SYMBOLS ON)
endif()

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

elseif(WIN32)
  if(USE_CUDA)
    set(BUNDLE_NAME "FadedBalancerProCUDA.ofx.bundle")
    set(PLUGIN_BINARY_NAME "FadedBalancerProCUDA.ofx")
  else()
    set(BUNDLE_NAME "FadedBalancerPro.ofx.bundle")
    set(PLUGIN_BINARY_NAME "FadedBalancerPro.ofx")
  endif()

  set(BUNDLE_ROOT "${CMAKE_BINARY_DIR}/${BUNDLE_NAME}")
  set(BUNDLE_WIN64_DIR "${BUNDLE_ROOT}/Contents/Win64")
  
  set_target_properties(FadedBalancerPro PROPERTIES
    OUTPUT_NAME ${PLUGIN_BINARY_NAME}
    PREFIX ""
    SUFFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${BUNDLE_WIN64_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${BUNDLE_WIN64_DIR}")

elseif(UNIX AND NOT APPLE)
  # Linux bundle structure
  if(USE_CUDA)
    set(BUNDLE_NAME "FadedBalancerProCUDA.ofx.bundle")
    set(PLUGIN_BINARY_NAME "FadedBalancerProCUDA.ofx")
  else()
    set(BUNDLE_NAME "FadedBalancerPro.ofx.bundle")
    set(PLUGIN_BINARY_NAME "FadedBalancerPro.ofx")
  endif()

  set(BUNDLE_ROOT "${CMAKE_BINARY_DIR}/${BUNDLE_NAME}")
  set(BUNDLE_LINUX_DIR "${BUNDLE_ROOT}/Contents/Linux-x86-64")
  
  set_target_properties(FadedBalancerPro PROPERTIES
    OUTPUT_NAME ${PLUGIN_BINARY_NAME}
    PREFIX ""
    SUFFIX ".ofx"
    LIBRARY_OUTPUT_DIRECTORY "${BUNDLE_LINUX_DIR}")
endif()
