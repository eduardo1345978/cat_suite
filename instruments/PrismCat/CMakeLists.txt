cmake_minimum_required(VERSION 3.22)

# Allows configuring Prism-Cat on its own:  cmake -S PrismCat -B build-prismcat
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(PrismCat VERSION 1.0.0 LANGUAGES C CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/JuceSetup.cmake)
endif()

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

cat_add_synth_plugin(PrismCat
    PRODUCT_NAME "Prism-Cat"
    PLUGIN_CODE  Prz1
    DESCRIPTION  "Strike or bow a real 3D object: physical modelling"
    SOURCES
        Source/ModalModel.cpp
        Source/ModalEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
