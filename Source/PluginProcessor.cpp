#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
FireStarterBridgeProcessor::FireStarterBridgeProcessor()
    : juce::AudioProcessor (BusesProperties()
          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    sender = std::make_unique<SenderThread> (*this);
    sender->startThread();
}

FireStarterBridgeProcessor::~FireStarterBridgeProcessor()
{
    if (sender) sender->stopThread (600);
}

void FireStarterBridgeProcessor::prepareToPlay (double, int)
{
    standaloneStartMs = juce::Time::currentTimeMillis();
}

void FireStarterBridgeProcessor::releaseResources() {}

bool FireStarterBridgeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in.isDisabled() || out.isDisabled()) return false;
    if (in != out) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void FireStarterBridgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // --- Playhead snapshot -------------------------------------------------
    bool gotPosition = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            gotPosition = true;
            standalone.store (false);
            if (auto bpm = pos->getBpm()) hostBpm.store (*bpm);
            if (auto ppq = pos->getPpqPosition()) hostPpq.store (*ppq);
            hostPlaying.store (pos->getIsPlaying());
            if (auto sig = pos->getTimeSignature())
            {
                hostNum.store (sig->numerator);
                hostDen.store (sig->denominator);
            }
        }
    }
    if (! gotPosition)
    {
        // Standalone (or a host that reports nothing): internal
        // 120 BPM clock so the link can be exercised DAW-free.
        standalone.store (true);
        hostPlaying.store (true);
        hostBpm.store (120.0);
        const double secs = (juce::Time::currentTimeMillis() - standaloneStartMs) / 1000.0;
        hostPpq.store (secs * 2.0); // 120 BPM = 2 beats per second
        hostNum.store (4);
        hostDen.store (4);
    }

    // --- Audio: pass through untouched -------------------------------------
    const int inputs  = getTotalNumInputChannels();
    const int outputs = getTotalNumOutputChannels();
    for (int ch = inputs; ch < outputs; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());
    // Input channels already hold the audio; leaving them as-is IS
    // the pass-through (JUCE gives us the output buffer pre-filled
    // with the input when layouts match).
}

juce::AudioProcessorEditor* FireStarterBridgeProcessor::createEditor()
{
    return new FireStarterBridgeEditor (*this);
}

//==============================================================================
void FireStarterBridgeProcessor::SenderThread::run()
{
    socket.bindToPort (0); // any local source port; we only send
    while (! threadShouldExit())
    {
        const double bpm = owner.hostBpm.load();
        const double ppq = owner.hostPpq.load();
        const bool playing = owner.hostPlaying.load();

        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty ("app", "firestarter-bridge");
        obj->setProperty ("v", 1);
        obj->setProperty ("bpm", bpm);
        obj->setProperty ("ppq", ppq);
        obj->setProperty ("playing", playing);
        obj->setProperty ("num", owner.hostNum.load());
        obj->setProperty ("den", owner.hostDen.load());
        obj->setProperty ("standalone", owner.standalone.load());
        obj->setProperty ("t", (juce::int64) juce::Time::currentTimeMillis());
        const juce::String packet = juce::JSON::toString (juce::var (obj.get()), true);

        const juce::int64 now = juce::Time::currentTimeMillis();
        if (packet != lastSent || now - lastSentMs >= 500)
        {
            socket.write ("127.0.0.1", FireStarterBridgeProcessor::bridgePort,
                          packet.toRawUTF8(), (int) packet.getNumBytesAsUTF8());
            lastSent = packet;
            lastSentMs = now;
        }
        wait (50);
    }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FireStarterBridgeProcessor();
}
