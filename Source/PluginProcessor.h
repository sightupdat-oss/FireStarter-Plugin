#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>
#include <array>
#include <cmath>

//==============================================================================
/** FireStarter Bridge — processor.

    Reads the host playhead in processBlock (tempo, PPQ position,
    time signature, playing) into atomics. A sender thread
    broadcasts them as JSON over localhost UDP (port 48131) at
    ~20 Hz while anything changes, with a 500 ms heartbeat, where
    the FireStarter app listens and locks its DAW tempo + Session
    grid to the host's bars.

    Audio passes through untouched. In the Standalone (no host
    playhead) an internal 120 BPM clock advances the same values
    so the link can be tested without a DAW; packets are flagged
    "standalone":true so the app can show the difference.
*/
class FireStarterBridgeProcessor : public juce::AudioProcessor
{
public:
    FireStarterBridgeProcessor();
    ~FireStarterBridgeProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "FireStarter Bridge"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    // Shared with the editor + sender thread (all atomic).
    std::atomic<double> hostBpm     { 0.0 };
    std::atomic<double> hostPpq     { 0.0 };
    std::atomic<bool>   hostPlaying { false };
    std::atomic<int>    hostNum     { 4 };
    std::atomic<int>    hostDen     { 4 };
    std::atomic<bool>   standalone  { false };

    // Key read (written by analyseKey on the sender thread).
    // keyMode: 1 = major, 2 = minor. keySrc: 1 = MIDI notes
    // (exact pitch classes — preferred), 2 = audio chroma.
    std::atomic<int>    keyRoot { -1 };
    std::atomic<int>    keyMode { 0 };
    std::atomic<float>  keyConf { 0.0f };
    std::atomic<int>    keySrc  { 0 };

    static constexpr int bridgePort = 48131;

    // Called from the sender thread (~every 600 ms): decays the
    // MIDI note histogram, then estimates the key — MIDI first,
    // audio chroma when no notes are flowing.
    void analyseKey();

private:
    class SenderThread : public juce::Thread
    {
    public:
        explicit SenderThread (FireStarterBridgeProcessor& p) : juce::Thread ("FireStarterBridgeSender"), owner (p) {}
        void run() override;
    private:
        FireStarterBridgeProcessor& owner;
        juce::DatagramSocket socket { false };
        juce::String lastSent;
        juce::int64 lastSentMs = 0;
        juce::int64 lastAnalysisMs = 0;
    };

    std::unique_ptr<SenderThread> sender;
    double standaloneStartMs = 0.0;

    // Audio capture for chroma: mono ring, ~5.4 s at 48 kHz.
    // Torn reads are harmless — chroma is statistical.
    static constexpr int ringSize = 1 << 18;
    std::array<float, ringSize> ring {};
    std::atomic<int> ringWrite { 0 };
    std::atomic<double> hostSampleRate { 48000.0 };

    // MIDI note histogram in milli-weights (1000 per note-on),
    // decayed with an 8 s half-life inside analyseKey.
    std::array<std::atomic<int>, 12> midiHist {};
    std::atomic<juce::int64> lastMidiMs { 0 };
    std::atomic<juce::int64> lastHistDecayMs { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FireStarterBridgeProcessor)
};
