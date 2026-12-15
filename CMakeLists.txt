cmake_minimum_required(VERSION 3.15)
project(RaummaschineHeadless VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)

add_subdirectory(/home/rasmus/JUCE /tmp/juce_build)

juce_add_console_app(raummaschine-headless PRODUCT_NAME "Raummaschine Headless")

target_sources(raummaschine-headless PRIVATE HeadlessMain.cpp)

target_compile_definitions(raummaschine-headless PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_ALSA=1
    JUCE_JACK=1
    JucePlugin_Name="Raummaschine Host"
    JucePlugin_Manufacturer="RasAudio"
    JucePlugin_VersionString="1.0.0"
)

target_link_libraries(raummaschine-headless PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_devices
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_gui_basics
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
