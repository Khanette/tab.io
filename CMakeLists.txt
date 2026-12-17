cmake_minimum_required(VERSION 3.22)

if (POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "Embedded")
endif()

project(tab_io VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
    add_compile_options(/utf-8 /bigobj /MP)
endif()

if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/CMakeLists.txt")
    add_subdirectory(third_party/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        7.0.12
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_binary_data(TabIoAssets
    SOURCES
        assets/tab_io_icon.png
)

juce_add_gui_app(tab_io
    PRODUCT_NAME "tab.io"
    COMPANY_NAME "tab.io"
    VERSION 1.0.0
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/tab_io_icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/assets/tab_io_icon_small.png"
)

target_sources(tab_io PRIVATE
    src/Main.cpp
    src/model/TabModel.h
    src/model/TabModel.cpp
    src/model/DrumMap.h
    src/model/ScaleLibrary.h
    src/model/ChordLibrary.h
    src/model/MidiExporter.h
    src/model/MidiExporter.cpp
    src/model/GuitarProImporter.h
    src/model/GuitarProImporter.cpp
    src/model/PdfImageTabImporter.h
    src/model/PdfImageTabImporter.cpp
    src/model/AiTabComposer.h
    src/model/AiTabComposer.cpp
    src/audio/VstHostManager.h
    src/audio/VstHostManager.cpp
    src/audio/BuiltInFx.h
    src/audio/BuiltInFx.cpp
    src/audio/DrumRack.h
    src/audio/DrumRack.cpp
    src/audio/TrackAudioNode.h
    src/audio/TrackAudioNode.cpp
    src/audio/AudioEngine.h
    src/audio/AudioEngine.cpp
    src/util/DiscordPresence.h
    src/util/DiscordPresence.cpp
    src/ui/Theme.h
    src/ui/Localization.h
    src/ui/TabScoreComponent.h
    src/ui/TabScoreComponent.cpp
    src/ui/TransportBar.h
    src/ui/TransportBar.cpp
    src/ui/TechniqueToolbar.h
    src/ui/TechniqueToolbar.cpp
    src/ui/TrackInspectorPanel.h
    src/ui/TrackInspectorPanel.cpp
    src/ui/PluginManagerDialog.h
    src/ui/PluginManagerDialog.cpp
    src/ui/ArticulationDialog.h
    src/ui/ArticulationDialog.cpp
    src/ui/TrackPropertiesDialog.h
    src/ui/TrackPropertiesDialog.cpp
    src/ui/ChordDialog.h
    src/ui/ChordDialog.cpp
    src/ui/BendDialog.h
    src/ui/BendDialog.cpp
    src/ui/HumanizeDialog.h
    src/ui/HumanizeDialog.cpp
    src/ui/SwingDialog.h
    src/ui/SwingDialog.cpp
    src/ui/AudioSettingsDialog.h
    src/ui/AudioSettingsDialog.cpp
    src/ui/PdfImageImportDialog.h
    src/ui/PdfImageImportDialog.cpp
    src/ui/WavExportDialog.h
    src/ui/WavExportDialog.cpp
    src/ui/AiFillDialog.h
    src/ui/AiFillDialog.cpp
    src/ui/AiGeneratorDialogs.h
    src/ui/AiGeneratorDialogs.cpp
    src/ui/FretboardComponent.h
    src/ui/FretboardComponent.cpp
    src/ui/WelcomeScreenComponent.h
    src/ui/WelcomeScreenComponent.cpp
    src/ui/MainComponent.h
    src/ui/MainComponent.cpp
)

target_include_directories(tab_io PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/vst2_sdk
)

target_compile_definitions(tab_io PRIVATE
    JUCE_PLUGINHOST_VST=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:tab_io,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:tab_io,JUCE_VERSION>"
    NOMINMAX=1
)

target_link_libraries(tab_io PRIVATE
    TabIoAssets
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)
