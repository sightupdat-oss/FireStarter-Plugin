#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>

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

    static constexpr int bridgePort = 48131;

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
    };

    std::unique_ptr<SenderThread> sender;
    double standaloneStartMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FireStarterBridgeProcessor)
};
