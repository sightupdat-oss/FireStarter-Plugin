#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <vector>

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

void FireStarterBridgeProcessor::prepareToPlay (double sampleRate, int)
{
    standaloneStartMs = juce::Time::currentTimeMillis();
    if (sampleRate > 0.0) hostSampleRate.store (sampleRate);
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

void FireStarterBridgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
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

    // --- Key capture: MIDI notes (exact) + audio (chroma) ------------------
    for (const auto meta : midiMessages)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            midiHist[(size_t) (m.getNoteNumber() % 12)].fetch_add (1000);
            lastMidiMs.store (juce::Time::currentTimeMillis());
        }
    }
    {
        const int n = buffer.getNumSamples();
        const int inputsNow = getTotalNumInputChannels();
        if (n > 0 && inputsNow > 0)
        {
            const float* l = buffer.getReadPointer (0);
            const float* r = inputsNow > 1 ? buffer.getReadPointer (1) : l;
            const int w = ringWrite.load();
            for (int i = 0; i < n; ++i)
                ring[(size_t) ((w + i) & (ringSize - 1))] = 0.5f * (l[i] + r[i]);
            ringWrite.store (w + n);
        }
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
namespace
{
    // Krumhansl-Kessler key profiles.
    const double kkMaj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    const double kkMin[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

    double pearson (const double* a, const double* b)
    {
        double ma = 0.0, mb = 0.0;
        for (int i = 0; i < 12; ++i) { ma += a[i]; mb += b[i]; }
        ma /= 12.0; mb /= 12.0;
        double num = 0.0, da = 0.0, db = 0.0;
        for (int i = 0; i < 12; ++i)
        {
            const double x = a[i] - ma, y = b[i] - mb;
            num += x * y; da += x * x; db += y * y;
        }
        const double den = std::sqrt (da * db);
        return den > 0.0 ? num / den : 0.0;
    }
}

void FireStarterBridgeProcessor::analyseKey()
{
    const juce::int64 now = juce::Time::currentTimeMillis();

    // Decay the MIDI histogram (8 s half-life).
    const juce::int64 prevDecay = lastHistDecayMs.load();
    if (prevDecay == 0)
    {
        lastHistDecayMs.store (now);
    }
    else if (now > prevDecay)
    {
        const double f = std::pow (0.5, (double) (now - prevDecay) / 8000.0);
        if (f < 0.999)
            for (auto& bin : midiHist) bin.store ((int) (bin.load() * f));
        lastHistDecayMs.store (now);
    }

    double chroma[12] = {};
    int src = 0;

    double midiTotal = 0.0;
    for (int i = 0; i < 12; ++i) { chroma[i] = (double) midiHist[(size_t) i].load(); midiTotal += chroma[i]; }

    if (midiTotal >= 3000.0 && now - lastMidiMs.load() < 12000)
    {
        src = 1; // notes are flowing — exact pitch classes win
    }
    else
    {
        // Audio chroma over the last ~3.5 s of captured audio.
        const double sr = hostSampleRate.load();
        const int written = ringWrite.load();
        const int avail = juce::jmin (written, ringSize);
        const int want = juce::jmin (avail, (int) (sr * 3.5));
        if (want < (int) (sr * 0.75)) { keyRoot.store (-1); keyMode.store (0); keyConf.store (0.0f); keySrc.store (0); return; }

        std::vector<float> win ((size_t) want);
        const int start = written - want;
        double sumsq = 0.0;
        for (int i = 0; i < want; ++i)
        {
            const float v = ring[(size_t) ((start + i) & (ringSize - 1))];
            win[(size_t) i] = v;
            sumsq += (double) v * (double) v;
        }
        if (std::sqrt (sumsq / (double) want) < 0.003) // ~-50 dBFS: silence says nothing
        {
            keyRoot.store (-1); keyMode.store (0); keyConf.store (0.0f); keySrc.store (0);
            return;
        }

        double audioChroma[12] = {};
        for (int note = 33; note <= 81; ++note) // A1..A5
        {
            const double freq = 440.0 * std::pow (2.0, (note - 69) / 12.0);
            const double coeff = 2.0 * std::cos (2.0 * juce::MathConstants<double>::pi * freq / sr);
            double s1 = 0.0, s2 = 0.0;
            for (int i = 0; i < want; ++i)
            {
                const double s0 = (double) win[(size_t) i] + coeff * s1 - s2;
                s2 = s1; s1 = s0;
            }
            const double power = s1 * s1 + s2 * s2 - coeff * s1 * s2;
            const double mag = std::sqrt (juce::jmax (0.0, power)) / (double) want;
            audioChroma[note % 12] += mag * std::pow (0.82, (note - 33) / 12.0); // tame the low end
        }
        for (int i = 0; i < 12; ++i) chroma[i] = audioChroma[i];
        src = 2;
    }

    // Correlate against both profiles at all 12 rotations.
    double best = -2.0, second = -2.0;
    int bestRoot = -1, bestMode = 0;
    for (int mode = 0; mode < 2; ++mode)
    {
        const double* prof = mode == 0 ? kkMaj : kkMin;
        for (int root = 0; root < 12; ++root)
        {
            double rot[12];
            for (int i = 0; i < 12; ++i) rot[i] = prof[(i - root + 12) % 12];
            const double c = pearson (chroma, rot);
            if (c > best) { second = best; best = c; bestRoot = root; bestMode = mode == 0 ? 1 : 2; }
            else if (c > second) { second = c; }
        }
    }
    const double conf = best - second;
    if (bestRoot < 0 || conf < 0.05)
    {
        keyRoot.store (-1); keyMode.store (0); keyConf.store (0.0f); keySrc.store (0);
        return;
    }
    keyRoot.store (bestRoot);
    keyMode.store (bestMode);
    keyConf.store ((float) conf);
    keySrc.store (src);
}

//==============================================================================
void FireStarterBridgeProcessor::SenderThread::run()
{
    socket.bindToPort (0); // any local source port; we only send
    while (! threadShouldExit())
    {
        const juce::int64 nowMs = juce::Time::currentTimeMillis();
        if (nowMs - lastAnalysisMs >= 600)
        {
            owner.analyseKey();
            lastAnalysisMs = nowMs;
        }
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
        obj->setProperty ("keyRoot", owner.keyRoot.load());
        obj->setProperty ("keyMode", owner.keyMode.load() == 1 ? "major" : (owner.keyMode.load() == 2 ? "minor" : ""));
        obj->setProperty ("keyConf", (double) owner.keyConf.load());
        obj->setProperty ("keySrc", owner.keySrc.load() == 1 ? "midi" : (owner.keySrc.load() == 2 ? "audio" : ""));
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
