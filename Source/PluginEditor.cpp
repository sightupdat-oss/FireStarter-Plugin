#include "PluginEditor.h"

namespace
{
    const juce::Colour kBg     { 0xff141414 };
    const juce::Colour kPanel  { 0xff1e1e1e };
    const juce::Colour kOrange { 0xffff5f03 };
    const juce::Colour kText   { 0xfff2f2f2 };
    const juce::Colour kDim    { 0xff9a9a9a };
    const juce::Colour kGreen  { 0xff9ec97e };
}

FireStarterBridgeEditor::FireStarterBridgeEditor (FireStarterBridgeProcessor& p)
    : juce::AudioProcessorEditor (&p), processor (p)
{
    titleLabel.setText ("FIRESTARTER BRIDGE", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
    titleLabel.setColour (juce::Label::textColourId, kOrange);
    addAndMakeVisible (titleLabel);

    bpmLabel.setFont (juce::Font (juce::FontOptions (44.0f, juce::Font::bold)));
    bpmLabel.setColour (juce::Label::textColourId, kText);
    addAndMakeVisible (bpmLabel);

    posLabel.setFont (juce::Font (juce::FontOptions (16.0f)));
    posLabel.setColour (juce::Label::textColourId, kText);
    addAndMakeVisible (posLabel);

    stateLabel.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    addAndMakeVisible (stateLabel);

    keyLabel.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    keyLabel.setColour (juce::Label::textColourId, kDim);
    addAndMakeVisible (keyLabel);

    footLabel.setText ("Broadcasting this DAW's tempo, playhead and KEY to the FireStarter app on this PC.\n"
                       "In FireStarter, DAW Link follows automatically — set the Session rolling and it locks to these bars.",
                       juce::dontSendNotification);
    footLabel.setFont (juce::Font (juce::FontOptions (11.5f)));
    footLabel.setColour (juce::Label::textColourId, kDim);
    addAndMakeVisible (footLabel);

    setSize (430, 272);
    startTimerHz (10);
    timerCallback();
}

FireStarterBridgeEditor::~FireStarterBridgeEditor()
{
    stopTimer();
}

void FireStarterBridgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kPanel);
    g.fillRoundedRectangle (10.0f, 46.0f, (float) getWidth() - 20.0f, 140.0f, 6.0f);
    g.setColour (kOrange);
    g.fillRect (0, 0, getWidth(), 3);
}

void FireStarterBridgeEditor::resized()
{
    auto area = getLocalBounds().reduced (18, 12);
    titleLabel.setBounds (area.removeFromTop (24));
    area.removeFromTop (16);
    bpmLabel.setBounds (area.removeFromTop (52));
    posLabel.setBounds (area.removeFromTop (24));
    stateLabel.setBounds (area.removeFromTop (20));
    keyLabel.setBounds (area.removeFromTop (20));
    area.removeFromTop (14);
    footLabel.setBounds (area.removeFromTop (44));
}

void FireStarterBridgeEditor::timerCallback()
{
    const double bpm = processor.hostBpm.load();
    const double ppq = processor.hostPpq.load();
    const bool playing = processor.hostPlaying.load();
    const int num = juce::jmax (1, processor.hostNum.load());
    const int den = juce::jmax (1, processor.hostDen.load());

    bpmLabel.setText (bpm > 0.0 ? juce::String (bpm, 1) + " BPM" : "— BPM", juce::dontSendNotification);

    const double beatsPerBar = num * (4.0 / den);
    const double inBar = std::fmod (juce::jmax (0.0, ppq), beatsPerBar);
    const int bar = (int) std::floor (juce::jmax (0.0, ppq) / beatsPerBar) + 1;
    const int beat = (int) std::floor (inBar) + 1;
    posLabel.setText ("Bar " + juce::String (bar) + " · Beat " + juce::String (beat)
                        + "  (" + juce::String (num) + "/" + juce::String (den) + ")",
                      juce::dontSendNotification);

    if (processor.standalone.load())
    {
        stateLabel.setText ("STANDALONE CLOCK — no DAW host", juce::dontSendNotification);
        stateLabel.setColour (juce::Label::textColourId, kDim);
    }
    else if (playing)
    {
        stateLabel.setText ("PLAYING — LINK LIVE", juce::dontSendNotification);
        stateLabel.setColour (juce::Label::textColourId, kGreen);
    }
    else
    {
        stateLabel.setText ("STOPPED — LINK LIVE", juce::dontSendNotification);
        stateLabel.setColour (juce::Label::textColourId, kOrange);
    }

    const int kr = processor.keyRoot.load();
    if (kr >= 0)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        keyLabel.setText ("Key: " + juce::String (names[kr % 12])
                            + (processor.keyMode.load() == 2 ? " minor" : " major")
                            + (processor.keySrc.load() == 1 ? "  (from MIDI)" : "  (from audio)"),
                          juce::dontSendNotification);
        keyLabel.setColour (juce::Label::textColourId, kGreen);
    }
    else
    {
        keyLabel.setText ("Key: — (play something)", juce::dontSendNotification);
        keyLabel.setColour (juce::Label::textColourId, kDim);
    }
}
