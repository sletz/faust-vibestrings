# The iPlug2 plugin: standalone, VST3, CLAP and Audio Unit. `make plugin` generates the C++ of the Faust programs
# (generated/) first and calls this file.
cmake_minimum_required(VERSION 3.20)
project(FaustVibeStrings VERSION 0.7.0 LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)   # static, as iPlug2 asks
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(IPLUG2_DIR "${ROOT}/build/iPlug2" CACHE PATH "iPlug2 checkout, with its VST3 and CLAP SDKs")
if(NOT EXISTS "${IPLUG2_DIR}/iPlug2.cmake")
  message(FATAL_ERROR "No iPlug2 in ${IPLUG2_DIR}: run `make iplug2`, or pass -DIPLUG2_DIR=...")
endif()
# iPlug2 copies the plugins to the system folders unless told otherwise.
option(IPLUG_DEPLOY_PLUGINS "Install the plugins in the system folders" OFF)
include("${IPLUG2_DIR}/iPlug2.cmake")
find_package(iPlug2 REQUIRED)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/config.h" VERSION_HEX REGEX "PLUG_VERSION_HEX")
string(REGEX REPLACE ".* " "" VERSION_HEX "${VERSION_HEX}")
math(EXPR VERSION_NUMBER "${VERSION_HEX}")               # as the property list of the Audio Unit writes it

# The property lists, the menu and the font are those of iPlug2's example instrument, renamed.
set(TEMPLATE "${IPLUG2_DIR}/Examples/IPlugInstrument/resources")
set(RESOURCES "${CMAKE_CURRENT_SOURCE_DIR}/resources")
file(MAKE_DIRECTORY "${RESOURCES}")
foreach(suffix macOS-Info.plist macOS-MainMenu.xib VST3-Info.plist CLAP-Info.plist AU-Info.plist)
  file(READ "${TEMPLATE}/IPlugInstrument-${suffix}" text)
  string(REPLACE "IPlugInstrument" "FaustVibeStrings" text "${text}")
  string(REPLACE "com.AcmeInc" "fr.Grame" text "${text}")
  string(REPLACE "AcmeInc" "Grame" text "${text}")
  string(REPLACE "Acme Inc" "Grame" text "${text}")
  string(REPLACE "Acme" "Grme" text "${text}")
  string(REPLACE "PmBl" "FVbS" text "${text}")
  string(REPLACE "1.0.0" "${PROJECT_VERSION}" text "${text}")
  string(REPLACE "0x00010000" "${VERSION_HEX}" text "${text}")
  string(REPLACE "<integer>65536</integer>" "<integer>${VERSION_NUMBER}</integer>" text "${text}")
  string(REPLACE "Copyright 2025 Grame" "GPL-3.0, after VibeStrings by Pemace Electro" text "${text}")
  file(CONFIGURE OUTPUT "${RESOURCES}/FaustVibeStrings-${suffix}" CONTENT "${text}" @ONLY)
endforeach()
foreach(file resource.h main.rc main.rc_mac_dlg main.rc_mac_menu)
  file(READ "${TEMPLATE}/${file}" text)
  string(REPLACE "IPlugInstrument" "FaustVibeStrings" text "${text}")
  string(REPLACE "AcmeInc" "Grame" text "${text}")
  string(REPLACE "Copyright 2020 Acme Inc" "GPL-3.0, after VibeStrings by Pemace Electro" text "${text}")
  string(REPLACE "\"0.0.1\"" "\"${PROJECT_VERSION}\"" text "${text}")
  string(REPLACE "VERSION 0,0,1,0" "VERSION ${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0" text "${text}")
  file(CONFIGURE OUTPUT "${RESOURCES}/${file}" CONTENT "${text}" @ONLY)
endforeach()

# On Windows main.rc puts the font and the icon in the binaries.
configure_file("${TEMPLATE}/IPlugInstrument.ico" "${RESOURCES}/FaustVibeStrings.ico" COPYONLY)
configure_file("${TEMPLATE}/fonts/Roboto-Regular.ttf" "${RESOURCES}/fonts/Roboto-Regular.ttf" COPYONLY)

if(NOT EXISTS "${ROOT}/generated/Instruments.cpp" OR NOT EXISTS "${ROOT}/generated/room.cpp")
  message(FATAL_ERROR "generated/ is not complete: run `make cpp`")
endif()
file(GLOB PROGRAMS "${ROOT}/generated/*.cpp")
list(FILTER PROGRAMS EXCLUDE REGEX "[Ll]ight\\.cpp$")      # the basses of the page
set(HANDS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vibestrings")
add_library(strings_dsp STATIC ${PROGRAMS} FaustStrings.cpp StringsHost.cpp "${HANDS}/Hand.cpp" "${HANDS}/Strings.cpp" "${HANDS}/Plucked.cpp" "${HANDS}/Bowed.cpp" "${HANDS}/Engine.cpp")
target_compile_features(strings_dsp PUBLIC cxx_std_20)
set_target_properties(strings_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(strings_dsp SYSTEM PRIVATE "${ROOT}/generated")
if(MSVC)
  target_include_directories(strings_dsp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${HANDS}")
  target_compile_options(strings_dsp PRIVATE /fp:contract)
else()
  # -iquote: on a disk that ignores case, Strings.h would hide <strings.h>. a*b + c in one step: 10 % less time
  target_compile_options(strings_dsp PUBLIC "SHELL:-iquote \"${CMAKE_CURRENT_SOURCE_DIR}\"" "SHELL:-iquote \"${HANDS}\"" PRIVATE -O3 -ffp-contract=fast)
endif()

if(MSVC)
  target_compile_options(strings_dsp PUBLIC $<$<COMPILE_LANGUAGE:C,CXX>:/utf-8> $<$<COMPILE_LANGUAGE:C,CXX>:/bigobj>)
  target_compile_definitions(strings_dsp PUBLIC NOMINMAX _USE_MATH_DEFINES)
endif()

iplug_add_plugin(FaustVibeStrings
  SOURCES FaustVibeStrings.cpp FaustVibeStrings.h StringsView.h StringsHost.h config.h
  RESOURCES "${TEMPLATE}/fonts/Roboto-Regular.ttf"
  LINK strings_dsp
  FORMATS APP VST3 CLAP AU
  UI IGRAPHICS)

# On Windows the linker writes FaustVibeStrings.lib and FaustVibeStrings.exp for the VST3 and for the CLAP: each one has its folder, for they are linked at the same time.
foreach(format vst3 clap)
  set_target_properties(FaustVibeStrings-${format} PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/link/${format}")
endforeach()
