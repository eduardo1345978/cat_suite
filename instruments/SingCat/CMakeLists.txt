cmake_minimum_required(VERSION 3.22)

# Allows configuring Sing-Cat on its own:  cmake -S SingCat -B build-singcat
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(SingCat VERSION 1.0.0 LANGUAGES C CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/JuceSetup.cmake)
endif()

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

cat_add_synth_plugin(SingCat
    PRODUCT_NAME "Sing-Cat"
    CATEGORIES   Instrument Synth
    PLUGIN_CODE  Tlk1
    DESCRIPTION  "Physically modelled cat & human choir"
    SOURCES
        Source/VoiceModel.cpp
        Source/ChoirEngine.cpp
        Source/Lyrics.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

# TalkCat lives inside this Cat as its second mode (Shared/Source/MergedCat.h)
set(_guest ${CMAKE_CURRENT_SOURCE_DIR}/../TalkCat)
cat_plugin_targets(_merged SingCat)
foreach(_t IN LISTS _merged)
    target_sources(${_t} PRIVATE ${_guest}/Source/Phonetics.cpp ${_guest}/Source/Vocal.cpp ${_guest}/Source/VoiceEngine.cpp ${_guest}/Source/Score.cpp ${_guest}/Source/PluginProcessor.cpp ${_guest}/Source/PluginEditor.cpp)
endforeach()
set_source_files_properties(${_guest}/Source/Phonetics.cpp ${_guest}/Source/Vocal.cpp ${_guest}/Source/VoiceEngine.cpp ${_guest}/Source/Score.cpp ${_guest}/Source/PluginProcessor.cpp ${_guest}/Source/PluginEditor.cpp PROPERTIES COMPILE_DEFINITIONS CAT_AS_GUEST)
