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
cat_plugin_targets(_targets FxCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_audio_formats)
endforeach()
