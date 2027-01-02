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

# Build Configuration
option(USE_UNIFIED "Build unified multi-GPU plugin (CUDA+Metal+OpenCL+CPU)" ON)
if(NOT USE_UNIFIED)
  message(FATAL_ERROR "Standalone build variants are no longer supported. Use -DUSE_UNIFIED=ON.")
endif()

# Logging Configuration
# Set to ON for development (default), OFF for release builds
# Users can still enable/disable via OFX_PLUGIN_LOGFILE and OFX_PLUGIN_DISABLE_LOG env vars
option(ENABLE_LOGGING_BY_DEFAULT "Enable logging by default (ON for dev, OFF for release)" ON)
option(BUILD_GPU_TESTS "Build native CUDA/OpenCL backend smoke tests" OFF)
set(PLUGIN_IDENTIFIER_OVERRIDE "" CACHE STRING
  "Test-only OFX identifier override used to avoid collisions with an installed production bundle")
set(PLUGIN_NAME_OVERRIDE "" CACHE STRING
  "Test-only OFX display-name override used to distinguish an isolated host test bundle")
set(PLUGIN_BUNDLE_NAME_OVERRIDE "" CACHE STRING
  "Test-only bundle/binary base name (e.g. FadedBalancerProTest) so a test bundle can sit next to an installed release bundle")
if(PLUGIN_BUNDLE_NAME_OVERRIDE)
  set(PLUGIN_BASE_NAME "${PLUGIN_BUNDLE_NAME_OVERRIDE}")
else()
  set(PLUGIN_BASE_NAME "FadedBalancerPro")
endif()
if(ENABLE_LOGGING_BY_DEFAULT)
  add_definitions(-DENABLE_LOGGING_BY_DEFAULT=1)
  message(STATUS "Logging: ENABLED by default (development mode)")
else()
  add_definitions(-DENABLE_LOGGING_BY_DEFAULT=0)
  message(STATUS "Logging: DISABLED by default (release mode)")
endif()

message(STATUS "Build Mode: Unified GPU Acceleration (CUDA+Metal+OpenCL+CPU)")
set(SOURCE_FILE "src/FadedBalancerPro_Unified.cpp")

# Try to find CUDA (optional)
find_package(CUDAToolkit QUIET)
if(CUDAToolkit_FOUND)
  message(STATUS "  CUDA support: ENABLED (NVIDIA GPUs)")
  # Choose every major architecture supported by the installed toolkit unless
  # the packager supplied an explicit list.  This must be set before enabling
  # CUDA; otherwise CMake caches the compiler's local default (often one old
  # architecture) and release binaries silently lose broad device coverage.
  if(NOT DEFINED CMAKE_CUDA_ARCHITECTURES)
    if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.23")
      set(CMAKE_CUDA_ARCHITECTURES "all-major" CACHE STRING "CUDA architectures")
    else()
      message(FATAL_ERROR
        "CUDA builds with CMake older than 3.23 must set CMAKE_CUDA_ARCHITECTURES explicitly")
    endif()
  endif()
  enable_language(CUDA)
  list(APPEND SOURCE_FILE "src/FadedBalancerCUDA.cu")
  add_definitions(-DWITH_CUDA=1)
else()
  message(STATUS "  CUDA support: DISABLED (not found)")
endif()

# Try to find Metal (macOS only, optional)
set(UNIFIED_HAS_METAL FALSE)
if(APPLE)
  find_library(METAL_FRAMEWORK Metal)
  if(METAL_FRAMEWORK)
    message(STATUS "  Metal support: ENABLED (Apple GPUs)")
    add_definitions(-DWITH_METAL=1)
    set(UNIFIED_HAS_METAL TRUE)
  else()
    message(STATUS "  Metal support: DISABLED (not found)")
  endif()
endif()

# Try to find OpenCL (optional)
find_package(OpenCL QUIET)
if(OpenCL_FOUND)
  message(STATUS "  OpenCL support: ENABLED (AMD/Intel/NVIDIA GPUs)")
  add_definitions(-DWITH_OPENCL=1)
else()
  message(STATUS "  OpenCL support: DISABLED (not found)")
endif()

message(STATUS "  CPU fallback: ALWAYS AVAILABLE")

add_library(FadedBalancerPro MODULE
  src/FadedBalancerReferenceStill.cpp
  src/FadedBalancerClipboard.cpp
  src/FadedBalancerFileDialog.cpp
  ${SOURCE_FILE}
  lib/ofxsCore.cpp
  lib/ofxsImageEffect.cpp
  lib/ofxsInteract.cpp
  lib/ofxsLog.cpp
  lib/ofxsMultiThread.cpp
  lib/ofxsParams.cpp
  lib/ofxsProperty.cpp
  lib/ofxsPropertyValidation.cpp)

if(WIN32)
  target_link_libraries(FadedBalancerPro PRIVATE user32 comdlg32)
elseif(APPLE)
  find_library(APPLICATIONSERVICES_FRAMEWORK ApplicationServices REQUIRED)
  find_library(APPKIT_FRAMEWORK AppKit REQUIRED)
  target_link_libraries(FadedBalancerPro PRIVATE ${APPLICATIONSERVICES_FRAMEWORK} ${APPKIT_FRAMEWORK})
  set_source_files_properties(src/FadedBalancerFileDialog.cpp PROPERTIES COMPILE_FLAGS "-x objective-c++")
endif()

target_include_directories(FadedBalancerPro PRIVATE ${OFX_INCLUDE} src)
if(PLUGIN_IDENTIFIER_OVERRIDE)
  target_compile_definitions(FadedBalancerPro PRIVATE
    FADED_BALANCER_PLUGIN_IDENTIFIER="${PLUGIN_IDENTIFIER_OVERRIDE}")
endif()
if(PLUGIN_NAME_OVERRIDE)
  target_compile_definitions(FadedBalancerPro PRIVATE
    FADED_BALANCER_PLUGIN_NAME="${PLUGIN_NAME_OVERRIDE}")
endif()

if(CUDAToolkit_FOUND)
  if(TARGET CUDA::cudart_static)
    target_link_libraries(FadedBalancerPro PRIVATE CUDA::cudart_static)
  else()
    target_link_libraries(FadedBalancerPro PRIVATE CUDA::cudart)
  endif()
  set_target_properties(FadedBalancerPro PROPERTIES
    CUDA_SEPARABLE_COMPILATION ON
    CUDA_RESOLVE_DEVICE_SYMBOLS ON)
endif()
if(UNIFIED_HAS_METAL)
  # Metal support for unified build on macOS
  find_library(METAL_FRAMEWORK Metal)
  find_library(FOUNDATION_FRAMEWORK Foundation)
  target_link_libraries(FadedBalancerPro PRIVATE ${METAL_FRAMEWORK} ${FOUNDATION_FRAMEWORK})
  # Enable Objective-C++ for Metal integration
  set_source_files_properties(${SOURCE_FILE} PROPERTIES COMPILE_FLAGS "-x objective-c++")
endif()
if(OpenCL_FOUND)
  target_link_libraries(FadedBalancerPro PRIVATE OpenCL::OpenCL)
  target_compile_definitions(FadedBalancerPro PRIVATE CL_TARGET_OPENCL_VERSION=120)
  if(MSVC)
    target_link_libraries(FadedBalancerPro PRIVATE delayimp)
    target_link_options(FadedBalancerPro PRIVATE /DELAYLOAD:OpenCL.dll)
  endif()
endif()

# Standalone OpenCL resource, with the shared CPU/CUDA/Metal match math inlined.
set(MATCH_SOURCE "${CMAKE_SOURCE_DIR}/src/FadedBalancerMatch.inc")
set(CL_SOURCE "${CMAKE_SOURCE_DIR}/src/FadedBalancerOpenCL.cl")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MATCH_SOURCE}" "${CL_SOURCE}")
file(READ "${MATCH_SOURCE}" MATCH_MATH)
file(READ "${CL_SOURCE}" CL_PROGRAM)
# NVIDIA's OpenCL compiler rejects variadic macros, so the generated program
# carries the shared math without the FB_MATCH_CODE(...) wrapper.
string(REPLACE "FB_MATCH_CODE(" "" MATCH_MATH "${MATCH_MATH}")
string(REGEX REPLACE "\\)[ \t\r\n]*$" "\n" MATCH_MATH "${MATCH_MATH}")
string(REPLACE "#define FB_MATCH_CODE(...) __VA_ARGS__" "" CL_PROGRAM "${CL_PROGRAM}")
string(REPLACE "#undef FB_MATCH_CODE" "" CL_PROGRAM "${CL_PROGRAM}")
string(REPLACE "#include \"FadedBalancerMatch.inc\"" "${MATCH_MATH}" CL_PROGRAM "${CL_PROGRAM}")
set(CL_RESOURCE "${CMAKE_BINARY_DIR}/FadedBalancerOpenCL.cl")
file(WRITE "${CL_RESOURCE}" "${CL_PROGRAM}")
set(CL_EMBED_HEADER "${CMAKE_BINARY_DIR}/FadedBalancerOpenCLSource.h")
execute_process(
  COMMAND ${CMAKE_COMMAND}
    "-DSOURCE=${CL_RESOURCE}"
    "-DOUTPUT=${CL_EMBED_HEADER}"
    -P "${CMAKE_SOURCE_DIR}/cmake/embed_opencl.cmake"
  RESULT_VARIABLE CL_EMBED_RC)
if(NOT CL_EMBED_RC EQUAL 0)
  message(FATAL_ERROR "Failed to generate ${CL_EMBED_HEADER}")
endif()
set_property(TARGET FadedBalancerPro APPEND PROPERTY LINK_DEPENDS "${CL_SOURCE}" "${MATCH_SOURCE}")

find_package(OpenGL QUIET)
if(OpenGL_FOUND)
  target_link_libraries(FadedBalancerPro PRIVATE OpenGL::GL)
  target_compile_definitions(FadedBalancerPro PRIVATE FB_PICKER_GL=1)
endif()

# Headless CLI executable (uses the exact same optical-density solver, OFX GPU kernels + DPX/EXR I/O)
option(BUILD_CLI "Build headless faded-balancer command-line tool" ON)
if(BUILD_CLI)
  set(CLI_SOURCES
    src/FadedBalancerCLI.cpp
    src/FadedBalancerCLI_GPU.cpp
    src/FadedBalancerReferenceStill.cpp)
  if(UNIFIED_HAS_METAL)
    list(APPEND CLI_SOURCES src/FadedBalancerCLI_Metal.mm)
  endif()
  add_executable(faded-balancer ${CLI_SOURCES})
  target_include_directories(faded-balancer PRIVATE src "${CMAKE_BINARY_DIR}")
  find_package(Threads REQUIRED)
  target_link_libraries(faded-balancer PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
  if(OpenCL_FOUND)
    # Only OpenCL headers are needed at compile time; libOpenCL is loaded dynamically at runtime
    # so the binary starts cleanly with CPU fallback on systems without an OpenCL ICD.
    target_include_directories(faded-balancer PRIVATE ${OpenCL_INCLUDE_DIRS})
    target_compile_definitions(faded-balancer PRIVATE FB_CLI_WITH_OPENCL_EMBEDDED=1 CL_TARGET_OPENCL_VERSION=120)
    message(STATUS "FadedBalancer CLI: OpenCL GPU acceleration ENABLED (embedded kernel, dynamic ICD)")
  endif()
  if(CUDAToolkit_FOUND)
    # A library of its own: OpenEXR's targets pass MSVC's /EHsc to everything that links them,
    # and nvcc takes that for a second input file.
    add_library(faded_balancer_cli_cuda STATIC src/FadedBalancerCLI_CUDA.cu src/FadedBalancerCUDA.cu)
    target_include_directories(faded_balancer_cli_cuda PRIVATE src "${CMAKE_BINARY_DIR}")
    set_target_properties(faded_balancer_cli_cuda PROPERTIES
      CUDA_SEPARABLE_COMPILATION ON
      CUDA_RESOLVE_DEVICE_SYMBOLS ON)
    if(TARGET CUDA::cudart_static)
      target_link_libraries(faded_balancer_cli_cuda PUBLIC CUDA::cudart_static)
    else()
      target_link_libraries(faded_balancer_cli_cuda PUBLIC CUDA::cudart)
    endif()
    target_link_libraries(faded-balancer PRIVATE faded_balancer_cli_cuda)
    message(STATUS "FadedBalancer CLI: CUDA GPU acceleration ENABLED")
  endif()
  if(UNIFIED_HAS_METAL)
    target_link_libraries(faded-balancer PRIVATE ${METAL_FRAMEWORK} ${FOUNDATION_FRAMEWORK})
    message(STATUS "FadedBalancer CLI: Metal GPU acceleration ENABLED")
  endif()
  find_package(OpenEXR QUIET)
  if(OpenEXR_FOUND)
    target_link_libraries(faded-balancer PRIVATE OpenEXR::OpenEXR)
    target_compile_definitions(faded-balancer PRIVATE FB_CLI_WITH_OPENEXR=1)
    message(STATUS "FadedBalancer CLI: OpenEXR support ENABLED")
  else()
    message(STATUS "FadedBalancer CLI: OpenEXR support DISABLED (DPX only)")
  endif()
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(test_density_solver tests/test_density_solver.cpp)
  target_include_directories(test_density_solver PRIVATE src include)
  add_test(NAME density_solver COMMAND test_density_solver)
  add_executable(test_reference_match tests/test_reference_match.cpp)
  target_include_directories(test_reference_match PRIVATE src include)
  add_test(NAME reference_match COMMAND test_reference_match)
  add_executable(test_reel_memory tests/test_reel_memory.cpp)
  target_include_directories(test_reel_memory PRIVATE src include)
  find_package(Threads REQUIRED)
  target_link_libraries(test_reel_memory PRIVATE Threads::Threads)
  add_test(NAME reel_memory COMMAND test_reel_memory)
  add_executable(test_save_cube tests/test_save_cube.cpp src/FadedBalancerReferenceStill.cpp)
  target_include_directories(test_save_cube PRIVATE src include)
  add_test(NAME save_cube COMMAND test_save_cube)
  if(BUILD_CLI)
    add_executable(test_cli tests/test_cli.cpp)
    target_include_directories(test_cli PRIVATE src)
    if(OpenEXR_FOUND)
      target_link_libraries(test_cli PRIVATE OpenEXR::OpenEXR)
      target_compile_definitions(test_cli PRIVATE FB_CLI_WITH_OPENEXR=1)
    endif()
    add_test(NAME cli_signal_prep COMMAND test_cli $<TARGET_FILE:faded-balancer>)
  endif()
endif()

if(BUILD_GPU_TESTS)
  if(NOT CUDAToolkit_FOUND OR NOT OpenCL_FOUND)
    message(FATAL_ERROR "BUILD_GPU_TESTS requires both CUDA and OpenCL")
  endif()
  add_executable(test_gpu_backends
    tests/test_gpu_backends.cu
    src/FadedBalancerCUDA.cu)
  target_include_directories(test_gpu_backends PRIVATE src)
  target_compile_definitions(test_gpu_backends PRIVATE CL_TARGET_OPENCL_VERSION=120)
  target_link_libraries(test_gpu_backends PRIVATE CUDA::cudart OpenCL::OpenCL)
  set_target_properties(test_gpu_backends PROPERTIES CUDA_SEPARABLE_COMPILATION ON)
  enable_testing()
  add_test(NAME gpu_backends
    COMMAND test_gpu_backends "${CL_RESOURCE}")
endif()

# Reduce symbol visibility by default
if (MSVC)
  target_compile_definitions(FadedBalancerPro PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(FadedBalancerPro PRIVATE -fvisibility=hidden)
endif()

# Platform-specific bundle output
if(APPLE)
  set(BUNDLE_NAME "${PLUGIN_BASE_NAME}.ofx.bundle")
  set(PLUGIN_BINARY_NAME "${PLUGIN_BASE_NAME}.ofx")

  set(BUNDLE_ROOT "${CMAKE_BINARY_DIR}/${BUNDLE_NAME}")
  set(BUNDLE_MACOS_DIR "${BUNDLE_ROOT}/Contents/MacOS")
  set(BUNDLE_CONTENTS_DIR "${BUNDLE_ROOT}/Contents")
  set_target_properties(FadedBalancerPro PROPERTIES
    OUTPUT_NAME ${PLUGIN_BINARY_NAME}
    PREFIX ""
    SUFFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${BUNDLE_MACOS_DIR}")

  # Always link Foundation and CoreGraphics
  find_library(FOUNDATION_FRAMEWORK Foundation)
  find_library(COREGRAPHICS_FRAMEWORK CoreGraphics)

  # Unified version - link all available frameworks
  if(FOUNDATION_FRAMEWORK)
    target_link_libraries(FadedBalancerPro PRIVATE ${FOUNDATION_FRAMEWORK} ${COREGRAPHICS_FRAMEWORK})
  endif()

  message(STATUS "FadedBalancer Pro: Unified multi-GPU build configured")

  # Copy OpenCL kernel if OpenCL is available
  if(OpenCL_FOUND)
    set(BUNDLE_RESOURCES_DIR "${BUNDLE_ROOT}/Contents/Resources")
    add_custom_command(TARGET FadedBalancerPro POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "${BUNDLE_RESOURCES_DIR}"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CL_RESOURCE}" "${BUNDLE_RESOURCES_DIR}/FadedBalancerOpenCL.cl"
      VERBATIM)
  endif()

  # The Resolve-tested bundle layout omits Info.plist. Enable it when targeting
  # a host that expects the property-list form of the macOS OFX bundle spec.
  option(ENABLE_MACOS_INFO_PLIST "Generate Info.plist for hosts that require it" OFF)

  if(ENABLE_MACOS_INFO_PLIST)
    set(PLUGIN_NAME "FadedBalancerPro")
    set(PLUGIN_EXE "${PLUGIN_BASE_NAME}.ofx")
    set(BUNDLE_IDENTIFIER "com.fabiocolor.FadedBalancer")
    set(BUNDLE_SIGNATURE "????")
    set(PLUGIN_VERSION "1.11.0")

    configure_file(
      "${CMAKE_SOURCE_DIR}/Info.plist.in"
      "${BUNDLE_CONTENTS_DIR}/Info.plist"
      @ONLY
    )
    message(STATUS "Info.plist will be generated for macOS")
  else()
    message(STATUS "Info.plist NOT generated for macOS (Resolve-tested layout)")
  endif()

  add_custom_command(TARGET FadedBalancerPro POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${BUNDLE_CONTENTS_DIR}"
    VERBATIM)

elseif(WIN32)
  set(BUNDLE_NAME "${PLUGIN_BASE_NAME}.ofx.bundle")
  set(PLUGIN_BINARY_NAME "${PLUGIN_BASE_NAME}.ofx")

  set(BUNDLE_ROOT "${CMAKE_BINARY_DIR}/${BUNDLE_NAME}")
  set(BUNDLE_WIN64_DIR "${BUNDLE_ROOT}/Contents/Win64")

  set_target_properties(FadedBalancerPro PROPERTIES
    OUTPUT_NAME ${PLUGIN_BINARY_NAME}
    PREFIX ""
    SUFFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${BUNDLE_WIN64_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${BUNDLE_WIN64_DIR}"
    # Fix for multi-config generators (Visual Studio)
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${BUNDLE_WIN64_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${BUNDLE_WIN64_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${BUNDLE_WIN64_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${BUNDLE_WIN64_DIR}")

  # Copy OpenCL kernel if available
  if(OpenCL_FOUND)
    add_custom_command(TARGET FadedBalancerPro POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CL_RESOURCE}" "${BUNDLE_WIN64_DIR}/FadedBalancerOpenCL.cl"
      VERBATIM)
  endif()

  # Info.plist is NOT required for Windows according to OFX spec (OSX only)
  # Edge Hair Removal works without it, so we follow the same pattern

elseif(UNIX AND NOT APPLE)
  # Linux bundle structure
  set(BUNDLE_NAME "${PLUGIN_BASE_NAME}.ofx.bundle")
  set(PLUGIN_BINARY_NAME "${PLUGIN_BASE_NAME}.ofx")

  set(BUNDLE_ROOT "${CMAKE_BINARY_DIR}/${BUNDLE_NAME}")
  set(BUNDLE_LINUX_DIR "${BUNDLE_ROOT}/Contents/Linux-x86-64")

  set_target_properties(FadedBalancerPro PROPERTIES
    OUTPUT_NAME ${PLUGIN_BINARY_NAME}
    PREFIX ""
    SUFFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${BUNDLE_LINUX_DIR}")

  # Copy OpenCL kernel if available
  if(OpenCL_FOUND)
    add_custom_command(TARGET FadedBalancerPro POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CL_RESOURCE}" "${BUNDLE_LINUX_DIR}/FadedBalancerOpenCL.cl"
      VERBATIM)
  endif()

  # Info.plist is NOT required for Linux according to OFX spec (OSX only)
endif()
