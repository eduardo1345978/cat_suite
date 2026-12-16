cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Sauce-Cat: the secret sauce - one knob of warmth, shine, body, glue and width, with auto gain
cat_add_fx_plugin(SauceCat
    MIDI_IN
    PRODUCT_NAME "Sauce-Cat"
    PLUGIN_CODE  Sce1
    DESCRIPTION  "The secret sauce: one knob of warmth, shine, body, glue and width - it sounds finished, not louder"
    CATEGORIES   "Fx;Mastering"
    SOURCES
        Source/SauceEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
cat_plugin_targets(_targets SauceCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_dsp)
endforeach()
