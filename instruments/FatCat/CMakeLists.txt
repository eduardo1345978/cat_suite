cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Fat-Cat: a big, fat hybrid synth like a hardware box - 11 oscillator kinds, unison, a ladder filter,
# a cycling envelope, a mod matrix, arp + 16-step sequencer, a touch strip, 66 presets in 8 categories
cat_add_synth_plugin(FatCat
    PRODUCT_NAME "Fat-Cat"
    PLUGIN_CODE  Fat1
    DESCRIPTION  "A big fat hybrid synth: 11 oscillator kinds, unison, ladder filter, mod matrix, arp and sequencer"
    SOURCES
        Source/FatEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
cat_plugin_targets(_targets FatCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_dsp)
endforeach()
