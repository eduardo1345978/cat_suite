cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Radio-Cat: your sound on an old radio. Turn the dial: on a station it plays through a little speaker,
# between stations it is static, crackle, whistles and far-away morse code. AM, FM, shortwave, police, walkie-talkie.
cat_add_fx_plugin(RadioCat
    MIDI_IN
    PRODUCT_NAME "Radio-Cat"
    PLUGIN_CODE  Rdo1
    DESCRIPTION  "Your sound on an old radio: tune the dial between stations - static, crackle, whistles, fading, far-away morse"
    CATEGORIES   "Fx;Distortion"
    SOURCES
        Source/RadioEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
cat_plugin_targets(_targets RadioCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_dsp)
endforeach()
