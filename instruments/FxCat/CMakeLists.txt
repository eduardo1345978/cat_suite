cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# FX-Cat: a sound-effects generator - risers, impacts, lasers, coins, wind, drones, meows... one random sound per key,
# GENERATE for new ones, tempo-synced transitions, WAV export by drag and drop
cat_add_synth_plugin(FxCat
    PRODUCT_NAME "FX-Cat"
    PLUGIN_CODE  Fxc1
    DESCRIPTION  "A sound-effects generator: risers, impacts, lasers, wind, meows and impossible noises, one per key"
    SOURCES
        Source/FxSynth.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
# the texture bank: real recordings, already chopped into grains, smeared and re-pitched past recognition
juce_add_binary_data(FxCatBank HEADER_NAME FxCatBank.h NAMESPACE FxCatBank SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Resources/voice.raw ${CMAKE_CURRENT_SOURCE_DIR}/Resources/purr.raw
    ${CMAKE_CURRENT_SOURCE_DIR}/Resources/hit.raw ${CMAKE_CURRENT_SOURCE_DIR}/Resources/rhythm.raw
    ${CMAKE_CURRENT_SOURCE_DIR}/Resources/odd.raw)
set_target_properties(FxCatBank PROPERTIES POSITION_INDEPENDENT_CODE ON)
cat_plugin_targets(_targets FxCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_audio_formats FxCatBank)
endforeach()
