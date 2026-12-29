cmake_minimum_required(VERSION 3.24)

if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
  option(SDC_UNIVERSAL "Build arm64 + x86_64" ON)
  if(SDC_UNIVERSAL AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
  endif()
endif()

project(StrymonDualControl VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Static MSVC runtime: users do not need the Visual C++ Redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(SDC_PRODUCT_NAME "Strymon Dual Control" CACHE STRING "Name shown by hosts and used for bundles")
set(SDC_COMPANY_NAME "SDC Independent" CACHE STRING "Vendor name")
set(SDC_BUNDLE_ID "com.sdc-independent.dualcontrol" CACHE STRING "Bundle identifier")
set(SDC_JUCE_PATH "" CACHE PATH "Existing JUCE checkout; downloaded when empty")
set(SDC_JUCE_TAG "8.0.14" CACHE STRING "JUCE release to download")
option(SDC_BUILD_PLUGIN "Build AU / VST3 / Standalone" ON)
option(SDC_BUILD_TESTS "Build the automated tests" ON)
option(SDC_SANITIZE "Address + undefined behaviour sanitizers (GCC/Clang)" OFF)
option(SDC_SANITIZE_THREAD "Thread sanitizer (GCC/Clang)" OFF)

if(SDC_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
elseif(SDC_SANITIZE_THREAD)
  add_compile_options(-fsanitize=thread)
  add_link_options(-fsanitize=thread)
endif()

# ---- Core: standard C++ only, no JUCE -----------------------------------------------------------
set(SDC_GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated/ProtocolData.cpp")
add_custom_command(OUTPUT "${SDC_GENERATED}"
  COMMAND "${CMAKE_COMMAND}" "-DOUT=${SDC_GENERATED}" "-DTIMELINE=${CMAKE_CURRENT_SOURCE_DIR}/protocol/timeline.json"
          "-DBIGSKY=${CMAKE_CURRENT_SOURCE_DIR}/protocol/bigsky.json" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedJson.cmake"
  DEPENDS protocol/timeline.json protocol/bigsky.json cmake/EmbedJson.cmake VERBATIM)

add_library(sdc_core STATIC
  src/core/ApplicationCore.cpp src/core/AutomationEngine.cpp src/core/DeviceDriver.cpp src/core/FeedbackEngine.cpp
  src/core/Json.cpp src/core/MacroEngine.cpp src/core/MidiClockEngine.cpp src/core/MidiRouter.cpp src/core/MidiTransport.cpp
  src/core/MorphEngine.cpp src/core/ParameterRegistry.cpp src/core/PresetLibrary.cpp src/core/SceneManager.cpp
  src/core/SimulatedPedal.cpp src/core/SysExManager.cpp "${SDC_GENERATED}")
target_include_directories(sdc_core PUBLIC src/core)
target_compile_features(sdc_core PUBLIC cxx_std_20)
set_target_properties(sdc_core PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
find_package(Threads REQUIRED)
target_link_libraries(sdc_core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_options(sdc_core PRIVATE /W4 /permissive-)
  target_compile_options(sdc_core PUBLIC /utf-8 /wd4324) # C4324: intentional cache-line padding
else()
  target_compile_options(sdc_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(SDC_BUILD_TESTS)
  enable_testing()
  add_executable(sdc_core_tests tests/CoreTests.cpp)
  target_link_libraries(sdc_core_tests PRIVATE sdc_core)
  add_test(NAME core COMMAND sdc_core_tests)
endif()

if(SDC_BUILD_PLUGIN)
  include(cmake/Plugin.cmake)
endif()
