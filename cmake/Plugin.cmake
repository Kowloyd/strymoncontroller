# AU (macOS), VST3 and Standalone targets.
if(SDC_JUCE_PATH)
  add_subdirectory("${SDC_JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG ${SDC_JUCE_TAG} GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

set(SDC_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND SDC_FORMATS AU)
endif()

juce_add_plugin(StrymonDualControl
  PRODUCT_NAME "${SDC_PRODUCT_NAME}"
  COMPANY_NAME "${SDC_COMPANY_NAME}"
  BUNDLE_ID "${SDC_BUNDLE_ID}"
  VERSION "${PROJECT_VERSION}"
  PLUGIN_MANUFACTURER_CODE Sdci          # part of the plugin identity: never change after release
  PLUGIN_CODE Sdc1
  FORMATS ${SDC_FORMATS}
  IS_SYNTH FALSE
  IS_MIDI_EFFECT TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT TRUE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  AU_MAIN_TYPE kAudioUnitType_MIDIProcessor
  VST3_CATEGORIES Fx Tools
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(StrymonDualControl PRIVATE
  src/plugin/PluginProcessor.cpp src/plugin/MidiDeviceManager.cpp
  src/gui/PluginEditor.cpp src/gui/Widgets.cpp src/gui/OverviewPage.cpp src/gui/DevicePage.cpp src/gui/ScenesPage.cpp
  src/gui/MorphPage.cpp src/gui/MacrosPage.cpp src/gui/LibraryPage.cpp src/gui/MidiPage.cpp)
target_include_directories(StrymonDualControl PUBLIC src/plugin src/gui)
target_compile_definitions(StrymonDualControl PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)

if(UNIX AND NOT APPLE)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDC_ALSA alsa)
  if(NOT SDC_ALSA_FOUND)
    message(WARNING "ALSA development files not found: this build will have NO direct MIDI ports. Install libasound2-dev.")
    target_compile_definitions(StrymonDualControl PUBLIC JUCE_ALSA=0)
  endif()
  include(CheckIncludeFileCXX)
  foreach(pair "X11/extensions/Xrandr.h;JUCE_USE_XRANDR" "X11/extensions/Xinerama.h;JUCE_USE_XINERAMA" "X11/Xcursor/Xcursor.h;JUCE_USE_XCURSOR")
    list(GET pair 0 header)
    list(GET pair 1 flag)
    set(CMAKE_REQUIRED_QUIET ON)
    check_include_file_cxx(${header} HAVE_${flag})
    if(NOT HAVE_${flag})
      message(WARNING "${header} not found, building with ${flag}=0")
      target_compile_definitions(StrymonDualControl PUBLIC ${flag}=0)
    endif()
  endforeach()
endif()

target_link_libraries(StrymonDualControl
  PRIVATE juce::juce_audio_utils
  PUBLIC sdc_core juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(SDC_BUILD_TESTS)
  juce_add_console_app(sdc_plugin_tests PRODUCT_NAME "sdc_plugin_tests")
  target_sources(sdc_plugin_tests PRIVATE tests/PluginTests.cpp)
  target_link_libraries(sdc_plugin_tests PRIVATE StrymonDualControl juce::juce_audio_utils)
  target_compile_definitions(sdc_plugin_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
  add_test(NAME plugin COMMAND sdc_plugin_tests)

  juce_add_console_app(sdc_vst3_host_test PRODUCT_NAME "sdc_vst3_host_test")
  target_sources(sdc_vst3_host_test PRIVATE tests/Vst3HostTest.cpp)
  target_link_libraries(sdc_vst3_host_test PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
  target_compile_definitions(sdc_vst3_host_test PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
  if(UNIX AND NOT APPLE)
    foreach(flag JUCE_USE_XRANDR JUCE_USE_XINERAMA JUCE_USE_XCURSOR)
      if(NOT HAVE_${flag})
        target_compile_definitions(sdc_vst3_host_test PRIVATE ${flag}=0)
      endif()
    endforeach()
  endif()
  add_dependencies(sdc_vst3_host_test StrymonDualControl_VST3)
  get_target_property(SDC_VST3_BUNDLE StrymonDualControl_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
  add_test(NAME vst3_host COMMAND sdc_vst3_host_test "${SDC_VST3_BUNDLE}")
endif()
