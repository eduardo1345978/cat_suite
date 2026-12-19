# Headless host that loads the three built VST3 bundles, chains them like Cubase
# would (Chord-Cat -> Patt-Cat -> Bend-Cat) and checks the MIDI they produce.
#   cmake -B build -DCAT_BUILD_TESTS=ON && cmake --build build && ./build/Tests/CatSuiteHostTest
juce_add_console_app(CatSuiteHostTest PRODUCT_NAME "CatSuiteHostTest")

target_sources(CatSuiteHostTest PRIVATE HostTest.cpp)

target_compile_definitions(CatSuiteHostTest PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    CHORDCAT_VST3="$<TARGET_FILE_DIR:ChordCat_VST3>/../../../Chord-Cat.vst3"
    PATTCAT_VST3="$<TARGET_FILE_DIR:PattCat_VST3>/../../../Patt-Cat.vst3"
    BENDCAT_VST3="$<TARGET_FILE_DIR:BendCat_VST3>/../../../Bend-Cat.vst3"
    DRUMCAT_VST3="$<TARGET_FILE_DIR:DrumCat_VST3>/../../../Drum-Cat.vst3"
    ORBITCAT_VST3="$<TARGET_FILE_DIR:OrbitCat_VST3>/../../../Orbit-Cat.vst3"
    SINGCAT_VST3="$<TARGET_FILE_DIR:SingCat_VST3>/../../../Sing-Cat.vst3"
    LIFECAT_VST3="$<TARGET_FILE_DIR:LifeCat_VST3>/../../../Life-Cat.vst3"
    BASSCAT_VST3="$<TARGET_FILE_DIR:BassCat_VST3>/../../../Bass-Cat.vst3"
    GLIDECAT_VST3="$<TARGET_FILE_DIR:GlideCat_VST3>/../../../Glide-Cat.vst3"
    ECHOCAT_VST3="$<TARGET_FILE_DIR:EchoCat_VST3>/../../../Echo-Cat.vst3"
    MICROCAT_VST3="$<TARGET_FILE_DIR:MicroCat_VST3>/../../../Micro-Cat.vst3"
    GLITCHCAT_VST3="$<TARGET_FILE_DIR:GlitchCat_VST3>/../../../Glitch-Cat.vst3"
    SWARM_VST3="$<TARGET_FILE_DIR:Swarm_VST3>/../../../Swarm.vst3"
    NEGATIVE_VST3="$<TARGET_FILE_DIR:Negative_VST3>/../../../Negative.vst3"
    VORTEX_VST3="$<TARGET_FILE_DIR:Vortex_VST3>/../../../Vortex.vst3"
    CRYPT_VST3="$<TARGET_FILE_DIR:Crypt_VST3>/../../../Crypt.vst3"
    CRYPTFX_VST3="$<TARGET_FILE_DIR:CryptFX_VST3>/../../../Crypt-FX.vst3"
    CHOPCAT_VST3="$<TARGET_FILE_DIR:ChopCat_VST3>/../../../Chop-Cat.vst3"
    MASTERCAT_VST3="$<TARGET_FILE_DIR:MasterCat_VST3>/../../../Master-Cat.vst3"
    FATCAT_VST3="$<TARGET_FILE_DIR:FatCat_VST3>/../../../Fat-Cat.vst3"
    PHASECAT_VST3="$<TARGET_FILE_DIR:PhaseCat_VST3>/../../../Phase-Cat.vst3")

target_link_libraries(CatSuiteHostTest PRIVATE
    juce::juce_audio_processors
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

add_dependencies(CatSuiteHostTest ChordCat_VST3 PattCat_VST3 BendCat_VST3 DrumCat_VST3 OrbitCat_VST3 SingCat_VST3 BassCat_VST3 GlideCat_VST3 LifeCat_VST3 EchoCat_VST3 MicroCat_VST3 GlitchCat_VST3 Swarm_VST3 Negative_VST3 Vortex_VST3 Crypt_VST3 CryptFX_VST3 ChopCat_VST3 MasterCat_VST3 FatCat_VST3 PhaseCat_VST3)

if(CAT_BUILD_RETIRED)
    target_compile_definitions(CatSuiteHostTest PRIVATE
        HUMCAT_VST3="$<TARGET_FILE_DIR:HumCat_VST3>/../../../Hum-Cat.vst3"
        POLYBOARD_VST3="$<TARGET_FILE_DIR:PolyBoard_VST3>/../../../Poly-Board.vst3"
        HALOCAT_VST3="$<TARGET_FILE_DIR:HaloCat_VST3>/../../../Halo-Cat.vst3"
        HEROCAT_VST3="$<TARGET_FILE_DIR:HeroCat_VST3>/../../../Hero-Cat.vst3"
        PINBALLCAT_VST3="$<TARGET_FILE_DIR:PinballCat_VST3>/../../../Pinball-Cat.vst3")
    add_dependencies(CatSuiteHostTest HumCat_VST3 PolyBoard_VST3 HaloCat_VST3 HeroCat_VST3 PinballCat_VST3)
endif()

# Cats that became a section of another Cat: tested here only when they are built (CAT_BUILD_RETIRED)
foreach(_r "TalkCat;TALKCAT;Talk-Cat" "Molten;MOLTEN;Molten" "GateCat;GATECAT;Gate-Cat")
    list(GET _r 0 _t)
    list(GET _r 1 _m)
    list(GET _r 2 _n)
    if(TARGET ${_t}_VST3)
        target_compile_definitions(CatSuiteHostTest PRIVATE ${_m}_VST3="$<TARGET_FILE_DIR:${_t}_VST3>/../../../${_n}.vst3")
        add_dependencies(CatSuiteHostTest ${_t}_VST3)
    endif()
endforeach()

if(MSVC)
    target_compile_options(CatSuiteHostTest PRIVATE /utf-8)
endif()

# SuiteCheck: every built Cat through what a DAW does to it (see Tests/SuiteCheck.cpp)
juce_add_console_app(SuiteCheck PRODUCT_NAME "SuiteCheck")
target_sources(SuiteCheck PRIVATE SuiteCheck.cpp)
target_compile_definitions(SuiteCheck PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(SuiteCheck PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)

# VstPresetExport: every Cat's factory presets as .vstpreset files for Cubase's preset browser
juce_add_console_app(VstPresetExport PRODUCT_NAME "VstPresetExport")
target_sources(VstPresetExport PRIVATE VstPresetExport.cpp)
target_compile_definitions(VstPresetExport PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(VstPresetExport PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)

# DemoRender: a short audio demo of one Cat (instrument, effect, or MIDI played on a synth / little drum kit)
juce_add_console_app(DemoRender PRODUCT_NAME "DemoRender")
target_sources(DemoRender PRIVATE DemoRender.cpp)
target_compile_definitions(DemoRender PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(DemoRender PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_recommended_config_flags)

# EditorShots: photographs every Cat's screen (see Tests/EditorShots.cpp)
juce_add_console_app(EditorShots PRODUCT_NAME "EditorShots")
target_sources(EditorShots PRIVATE EditorShots.cpp)
target_compile_definitions(EditorShots PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(EditorShots PRIVATE juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags)
