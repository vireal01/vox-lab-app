cmake_minimum_required(VERSION 3.22)
project(voxlab LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(deps "${CMAKE_CURRENT_LIST_DIR}/../../../../.native")
if(NOT EXISTS "${deps}/tools-path")
    message(FATAL_ERROR "Run scripts/setup.sh before building VOX Lab.")
endif()
file(READ "${deps}/tools-path" tools)
string(STRIP "${tools}" tools)
set(tools "${deps}/${tools}")
set(pico "${deps}/esp-picotts/pico/lib")
set(daisy "${deps}/DaisySP/Source")
set(daisy_lgpl "${deps}/DaisySP-LGPL/Source")
file(GLOB pico_sources CONFIGURE_DEPENDS "${pico}/*.c")
add_library(pico STATIC ${pico_sources})
set_source_files_properties("${pico}/picoos.c" PROPERTIES
    COMPILE_DEFINITIONS "picoos_quick_exp=picoos_quick_nope")

add_library(vox_reverb SHARED "${daisy_lgpl}/Effects/reverbsc.cpp")
add_library(voxlab SHARED
    jni.cpp renderer.cpp pico.cpp daisy_effects.cpp
    voice/audio/experiment_tools.cpp voice/audio/experiment_diphone.cpp
    voice/audio/phoneme_sequence.cpp voice/audio/duration_profile.cpp
    voice/audio/rhythm_scheduler.cpp
    "${daisy}/Effects/autowah.cpp" "${daisy}/Effects/chorus.cpp"
    "${daisy}/Effects/decimator.cpp" "${daisy}/Effects/flanger.cpp"
    "${daisy}/Effects/overdrive.cpp" "${daisy}/Effects/phaser.cpp"
    "${daisy}/Control/phasor.cpp")
target_include_directories(voxlab PRIVATE voice)
target_include_directories(voxlab SYSTEM PRIVATE
    "${tools}" "${pico}" "${deps}/daisy-overrides" "${daisy}" "${daisy}/Utility" "${daisy_lgpl}")
target_link_libraries(voxlab PRIVATE pico vox_reverb)
