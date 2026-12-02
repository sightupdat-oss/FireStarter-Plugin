#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

//==============================================================================
/** FireStarter Bridge — editor. A native status readout: host
    tempo big, bar/beat position, playing indicator, and what the
    bridge is doing. No WebView — the library lives in the app;
    this window just proves the link is alive.
*/
class FireStarterBridgeEditor : public juce::AudioProcessorEditor,
                                private juce::Timer
{
public:
    explicit FireStarterBridgeEditor (FireStarterBridgeProcessor& p);
    ~FireStarterBridgeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    FireStarterBridgeProcessor& processor;

    juce::Label titleLabel;
    juce::Label bpmLabel;
    juce::Label posLabel;
    juce::Label stateLabel;
    juce::Label keyLabel;
    juce::Label footLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FireStarterBridgeEditor)
};
