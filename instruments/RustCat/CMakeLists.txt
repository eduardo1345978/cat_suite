cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Rust-Cat: little old machines that play music - a wobbly clarinet, a music box, a pump organ, tin bells, a toy piano.
# On top: RUST (wobbly tape), CREAK (the mechanism clacks and creaks), LO-FI, AIR (hiss) and a room.
cat_add_synth_plugin(RustCat
    PRODUCT_NAME "Rust-Cat"
    PLUGIN_CODE  Rst1
    DESCRIPTION  "Little old machines that play music: a wobbly clarinet, a music box, a pump organ, tin bells, a toy piano - rust, creaks and tape"
    CATEGORIES   Instrument Synth
    SOURCES
        Source/RustEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
cat_plugin_targets(_targets RustCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_dsp)
endforeach()
