# SKRATCHA Desktop (JJ DA PLUG): SKRATCHA (instrument) and SKRATCHA FEED (effect) as VST3, VST2 (for MPC 2 on Windows,
# personal use), AU (macOS) and Standalone. JUCE 8.0.10.
# The engines are the MPC ones (../plugin/src/SKRATCHA.cpp, ../feed/src/SKRATCHAFEED.cpp), built with SKR_DESKTOP;
# without that switch they build exactly as before (see tools_check_mpc_same.sh). The screen is the MPC skin
# (../plugin/skins: TUI.json + PNGs), drawn by Source/TuiView.cpp.
#   cmake -S desktop -B build -DCMAKE_BUILD_TYPE=Release       (JUCE is fetched, or -DJUCE_DIR=<checkout>)
#   cmake --build build --config Release
cmake_minimum_required(VERSION 3.22)
project(SkratchaDesktop VERSION 1.7.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
cmake_policy(SET CMP0091 NEW)
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")   # std::filesystem
endif()
# Windows: the C/C++ runtime goes into the plug-in (/MT); MPC 2 ships an old MSVCP140.dll that crashes newer code
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
  add_compile_options($<$<CONFIG:Release>:/Zi> /bigobj)
  add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
endif()

option(SKR_VST2 "Build the VST2 plug-ins (for MPC 2 Desktop)" ON)
option(SKR_TESTS "Build the tests" OFF)
option(SKR_PLUGIN "Build the plug-ins" ON)
option(SKR_SANITIZE "ASan/UBSan for the engine tests" OFF)
set(JUCE_DIR "" CACHE PATH "A JUCE 8 checkout (empty: fetch JUCE 8.0.10)")
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(ENG ${CMAKE_CURRENT_SOURCE_DIR}/engine)

# ---- the engines (MPC code + the desktop shims) ---------------------------------------------------------------------
function(skr_engine name src incdir)
  add_library(${name} STATIC ${src} ${ENG}/skr_desktop.cpp ${ENG}/skr_phone.cpp)
  target_compile_definitions(${name} PUBLIC SKR_DESKTOP=1 PRIVATE _USE_MATH_DEFINES)
  # desktop/engine first: its mpc_plugin.h / mpc_resources.h replace the SDK's
  target_include_directories(${name} PUBLIC ${ENG} ${incdir})
  set_target_properties(${name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_options(${name} PRIVATE /utf-8 /W3 /wd4244 /wd4267 /wd4305 /wd4996 /wd4018 /wd4146 /wd4100 /wd4702 /wd4127 /wd4456 /wd4457 /wd4458 /wd4459)
  else()
    target_compile_options(${name} PRIVATE -O2 -Wno-unused-parameter -Wno-unknown-warning-option)
    if(NOT APPLE)
      target_link_libraries(${name} PUBLIC pthread)
    endif()
  endif()
  if(WIN32)
    target_link_libraries(${name} PUBLIC shell32 ole32 ws2_32 winmm)
  endif()
  if(SKR_SANITIZE)
    target_compile_options(${name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  endif()
endfunction()
skr_engine(skr_engine ${ROOT}/plugin/src/SKRATCHA.cpp ${ROOT}/plugin/src)
skr_engine(feed_engine ${ROOT}/feed/src/SKRATCHAFEED.cpp ${ROOT}/feed/src)

if(SKR_TESTS)
  add_executable(skr_engine_test test/engine_test.cpp)
  target_link_libraries(skr_engine_test PRIVATE skr_engine)
  add_executable(skr_touch_test test/touch_test.cpp)
  target_link_libraries(skr_touch_test PRIVATE skr_engine)
  add_executable(skr_phone_test test/phone_test.cpp)
  target_link_libraries(skr_phone_test PRIVATE skr_engine)
  add_executable(skr_phone_demo test/phone_demo.cpp)
  target_link_libraries(skr_phone_demo PRIVATE skr_engine)
  # FEED + SKRATCHA in one test program: FEED's factory gets another name
  add_library(feed_engine_t STATIC ${ROOT}/feed/src/SKRATCHAFEED.cpp)
  target_compile_definitions(feed_engine_t PRIVATE SKR_DESKTOP=1 _USE_MATH_DEFINES mpcDesktopCreate=mpcDesktopCreateFeed)
  target_include_directories(feed_engine_t PRIVATE ${ENG} ${ROOT}/feed/src)
  add_executable(skr_live_test test/live_desk_test.cpp)
  target_link_libraries(skr_live_test PRIVATE skr_engine feed_engine_t)
  if(NOT WIN32)
    add_executable(skr_mpc_state_test test/mpc_state_test.cpp)
    target_link_libraries(skr_mpc_state_test PRIVATE skr_engine ${CMAKE_DL_LIBS})
  endif()
  set(skr_tests skr_engine_test skr_phone_demo skr_phone_test skr_touch_test skr_live_test)
  if(NOT WIN32)
    list(APPEND skr_tests skr_mpc_state_test)
  endif()
  foreach(t ${skr_tests})
    if(SKR_SANITIZE)
      target_compile_options(${t} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(${t} PRIVATE -fsanitize=address,undefined)
    endif()
  endforeach()
  if(SKR_SANITIZE)
    target_compile_options(feed_engine_t PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  endif()
endif()
if(NOT SKR_PLUGIN)
  return()
endif()

# ---- JUCE -------------------------------------------------------------------------------------------------------------
if(JUCE_DIR)
  add_subdirectory(${JUCE_DIR} juce EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)
endif()

set(SKR_LINUX_DEFS "")
if(UNIX AND NOT APPLE)
  include(CheckIncludeFile)
  check_include_file("X11/extensions/Xrandr.h" HAVE_XRANDR)
  check_include_file("X11/extensions/Xinerama.h" HAVE_XINERAMA)
  check_include_file("X11/Xcursor/Xcursor.h" HAVE_XCURSOR)
  check_include_file("alsa/asoundlib.h" HAVE_ALSA)
  if(NOT HAVE_XRANDR)
    list(APPEND SKR_LINUX_DEFS JUCE_USE_XRANDR=0)
  endif()
  if(NOT HAVE_XINERAMA)
    list(APPEND SKR_LINUX_DEFS JUCE_USE_XINERAMA=0)
  endif()
  if(NOT HAVE_XCURSOR)
    list(APPEND SKR_LINUX_DEFS JUCE_USE_XCURSOR=0)
  endif()
  if(NOT HAVE_ALSA)
    list(APPEND SKR_LINUX_DEFS JUCE_ALSA=0)
  endif()
endif()

# the MPC skin and the font (all PNGs of plugin/skins), the built-in records
file(GLOB SKIN_PNGS ${ROOT}/plugin/skins/*.png)
juce_add_binary_data(SkratchaSkin NAMESPACE SkinData HEADER_NAME SkinData.h
  SOURCES ${ROOT}/plugin/skins/TUI.json ${ROOT}/tools/fonts/TitilliumWeb-Bold.ttf ${SKIN_PNGS})
file(GLOB SKR_SAMPLES ${ROOT}/plugin/Content/Samples/*.wav)
juce_add_binary_data(SkratchaSamples SOURCES ${SKR_SAMPLES})
file(GLOB SKR_WEB ${ROOT}/plugin/Content/Web/*)
juce_add_binary_data(SkratchaWeb NAMESPACE WebData HEADER_NAME WebData.h SOURCES ${SKR_WEB})
set_target_properties(SkratchaSkin SkratchaSamples SkratchaWeb PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(SKR_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
             JUCE_STANDALONE_FILTER_WINDOW_USE_KIOSK_MODE=0 ${SKR_LINUX_DEFS})

function(skr_plugin target name code synth engine)
  set(formats VST3 Standalone)
  if(APPLE)
    list(APPEND formats AU)
  endif()
  if(SKR_VST2 AND (WIN32 OR APPLE OR SKR_TESTS))
    if(NOT TARGET juce_vst2_sdk)
      juce_set_vst2_sdk_path(${CMAKE_CURRENT_SOURCE_DIR}/vst2abi)
    endif()
    list(APPEND formats VST)
  endif()
  if(synth)
    set(vst3cat Instrument Sampler)
    set(vst2cat kPlugCategSynth)
    set(aumain kAudioUnitType_MusicDevice)
  else()
    set(vst3cat Fx)
    set(vst2cat kPlugCategEffect)
    set(aumain kAudioUnitType_Effect)
  endif()
  juce_add_plugin(${target}
    PRODUCT_NAME "${name}"
    COMPANY_NAME "JJ DA PLUG"
    BUNDLE_ID "com.jjdaplug.${target}"
    PLUGIN_MANUFACTURER_CODE JJdp
    PLUGIN_CODE ${code}
    FORMATS ${formats}
    IS_SYNTH ${synth}
    NEEDS_MIDI_INPUT ${synth}
    NEEDS_MIDI_OUTPUT ${synth}
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES ${vst3cat}
    VST2_CATEGORY ${vst2cat}
    AU_MAIN_TYPE ${aumain}
    MICROPHONE_PERMISSION_ENABLED FALSE
    HARDENED_RUNTIME_ENABLED FALSE
    VERSION ${PROJECT_VERSION})
  target_compile_definitions(${target} PUBLIC ${SKR_DEFS})
  target_include_directories(${target} PRIVATE Source)
  if(MSVC)
    target_compile_options(${target} PRIVATE /utf-8)
  endif()
  target_link_libraries(${target} PRIVATE ${engine} juce::juce_audio_utils juce::juce_audio_devices
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
endfunction()

skr_plugin(Skratcha "SKRATCHA" JJsK TRUE skr_engine)
target_sources(Skratcha PRIVATE Source/EngineProcessor.cpp Source/SkratchaEditor.cpp Source/TuiView.cpp third_party/qrcodegen/qrcodegen.c)
target_include_directories(Skratcha PRIVATE third_party/qrcodegen)
target_compile_definitions(Skratcha PUBLIC SKR_IS_FEED=0)
target_link_libraries(Skratcha PRIVATE SkratchaSkin SkratchaSamples SkratchaWeb)

# FEED: on the MPC its id is JJsF; on the desktop JJsF already belongs to SUPA FILTA Desktop, so FEED is JJkF here
skr_plugin(SkratchaFeed "SKRATCHA FEED" JJkF FALSE feed_engine)
target_sources(SkratchaFeed PRIVATE Source/EngineProcessor.cpp Source/FeedEditor.cpp)
target_compile_definitions(SkratchaFeed PUBLIC SKR_IS_FEED=1)

if(SKR_TESTS)
  juce_add_console_app(skr_host_test PRODUCT_NAME "skr_host_test")
  target_sources(skr_host_test PRIVATE test/host_test.cpp)
  target_compile_definitions(skr_host_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_VST=0 JUCE_MODAL_LOOPS_PERMITTED=1 ${SKR_LINUX_DEFS})
  target_link_libraries(skr_host_test PRIVATE juce::juce_audio_processors PUBLIC juce::juce_recommended_config_flags)
  if(NOT WIN32)
    add_executable(skr_vst2_test test/vst2_test.c)
    target_link_libraries(skr_vst2_test PRIVATE ${CMAKE_DL_LIBS} m)
  endif()
  juce_add_console_app(skr_ui_shot PRODUCT_NAME "skr_ui_shot")
  target_sources(skr_ui_shot PRIVATE test/ui_shot.cpp Source/EngineProcessor.cpp Source/SkratchaEditor.cpp Source/TuiView.cpp third_party/qrcodegen/qrcodegen.c)
  target_include_directories(skr_ui_shot PRIVATE third_party/qrcodegen)
  target_compile_definitions(skr_ui_shot PRIVATE ${SKR_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1 SKR_IS_FEED=0 JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_Name="SKRATCHA"
    JucePlugin_Build_Standalone=0)
  target_include_directories(skr_ui_shot PRIVATE Source)
  if(NOT MSVC)
    target_compile_definitions(skr_ui_shot PRIVATE _GLIBCXX_ASSERTIONS=1)
  endif()
  target_link_libraries(skr_ui_shot PRIVATE skr_engine SkratchaSkin SkratchaSamples SkratchaWeb juce::juce_audio_utils juce::juce_audio_devices PUBLIC juce::juce_recommended_config_flags)
endif()
