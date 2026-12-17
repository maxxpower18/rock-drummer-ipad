#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "MidiExport.h"
#include "engine/Library.h"

#include <cmath>

namespace
{
constexpr int kOutputChannel = 10; // General MIDI drum channel

juce::String timeModeKey (rd::TimeMode m) { return juce::String ((int) m); }
} // namespace

RockDrummerProcessor::RockDrummerProcessor()
    : AudioProcessor (
#if JucePlugin_IsMidiEffect
          BusesProperties()
#else
          BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)
#endif
      )
{
    // Pre-warm static pattern library on the message thread (never lazily in processBlock)
    (void) rd::library();

    addParameter (dynamicsParam = new juce::AudioParameterFloat (
        juce::ParameterID { "dynamics", 1 }, "Dynamics",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f));
    addParameter (complexityParam = new juce::AudioParameterFloat (
        juce::ParameterID { "complexity", 1 }, "Complexity",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.35f));
    addParameter (humanizeParam = new juce::AudioParameterFloat (
        juce::ParameterID { "humanize", 1 }, "Humanize",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.35f));
    addParameter (fillIntensityParam = new juce::AudioParameterFloat (
        juce::ParameterID { "fillIntensity", 1 }, "Fill Intensity",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f));
    addParameter (auditionParam = new juce::AudioParameterBool (
        juce::ParameterID { "audition", 1 }, "Audition", false));

    setDefaults();
}

void RockDrummerProcessor::setDefaults()
{
    rd::PartSettings selPart;
    bool aud = false;
    {
        const juce::SpinLock::ScopedLockType sl (lock);

        noteMap = rd::defaultNoteMap();
        for (int i = 0; i < rd::kNumParts; ++i)
        {
            parts[(size_t) i] = rd::PartSettings();
            names[(size_t) i] = "Part " + juce::String (i + 1);
        }

        // Sensible starting points for a typical song
        auto& intro = parts[0];
        names[0] = "Intro";
        intro.dynamics = 0.6f;

        auto& verse = parts[1];
        names[1] = "Verse";
        verse.dynamics = 0.5f;
        verse.complexity = 0.35f;

        auto& pre = parts[2];
        names[2] = "Pre-Chorus";
        pre.dynamics = 0.65f;
        pre.complexity = 0.5f;
        pre.timeMode = rd::TimeMode::HatClosed16;
        pre.fillEvery = rd::FillEvery::PartEnd;
        pre.lengthBars = 4;
        pre.fillStart = rd::FillStart::Beat3;
        pre.fillIntensity = 0.7f;

        auto& chorus = parts[3];
        names[3] = "Chorus";
        chorus.dynamics = 0.85f;
        chorus.complexity = 0.45f;
        chorus.timeMode = rd::TimeMode::HatOpen8;
        chorus.fillIntensity = 0.6f;

        auto& bridge = parts[4];
        names[4] = "Bridge";
        bridge.feel = rd::Feel::Half;
        bridge.dynamics = 0.6f;
        bridge.timeMode = rd::TimeMode::Ride8;

        auto& outro = parts[5];
        names[5] = "Outro";
        outro.dynamics = 0.8f;
        outro.timeMode = rd::TimeMode::CrashQuarters;

        audition = false;
        selectedPart = 1;
        kitName = {};
        velMin = 1;
        velMax = 127;
        selPart = parts[(size_t) selectedPart];
        aud = audition;
        bumpVersion();
    }
    syncHostParametersFromPart (selPart, aud);
}

void RockDrummerProcessor::bumpVersion()
{
    ++version;
    if (version == 0)
        version = 1;
}

void RockDrummerProcessor::markDirty()
{
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void RockDrummerProcessor::syncHostParametersFromPart (const rd::PartSettings& part, bool aud)
{
    auto setFloat = [] (juce::AudioParameterFloat* p, std::atomic<float>& cache, float value)
    {
        if (p == nullptr)
            return;
        const float clamped = juce::jlimit (0.0f, 1.0f, value);
        cache.store (clamped, std::memory_order_relaxed);
        if (std::abs (p->get() - clamped) > 0.001f)
            p->setValueNotifyingHost (p->convertTo0to1 (clamped));
    };

    setFloat (dynamicsParam, lastParamDyn, part.dynamics);
    setFloat (complexityParam, lastParamComp, part.complexity);
    setFloat (humanizeParam, lastParamHum, part.humanize);
    setFloat (fillIntensityParam, lastParamFill, part.fillIntensity);

    if (auditionParam != nullptr)
    {
        lastParamAud.store (aud, std::memory_order_relaxed);
        if (auditionParam->get() != aud)
            auditionParam->setValueNotifyingHost (aud ? 1.0f : 0.0f);
    }
}

void RockDrummerProcessor::applyHostParameterAutomation()
{
    if (dynamicsParam == nullptr)
        return;

    const float pDyn = dynamicsParam->get();
    const float pComp = complexityParam->get();
    const float pHum = humanizeParam->get();
    const float pFill = fillIntensityParam->get();
    const bool pAud = auditionParam->get();

    const bool dynChanged = std::abs (pDyn - lastParamDyn.load (std::memory_order_relaxed)) > 0.001f;
    const bool compChanged = std::abs (pComp - lastParamComp.load (std::memory_order_relaxed)) > 0.001f;
    const bool humChanged = std::abs (pHum - lastParamHum.load (std::memory_order_relaxed)) > 0.001f;
    const bool fillChanged = std::abs (pFill - lastParamFill.load (std::memory_order_relaxed)) > 0.001f;
    const bool audChanged = pAud != lastParamAud.load (std::memory_order_relaxed);

    if (! (dynChanged || compChanged || humChanged || fillChanged || audChanged))
        return;

    const juce::SpinLock::ScopedTryLockType tl (lock);
    if (! tl.isLocked())
        return;

    const int playing = engine.getPlayingPart();
    const int targetPart = (playing >= 0 && playing < rd::kNumParts) ? playing : selectedPart;
    auto& part = parts[(size_t) juce::jlimit (0, rd::kNumParts - 1, targetPart)];

    if (dynChanged)  { part.dynamics = pDyn;       lastParamDyn.store (pDyn, std::memory_order_relaxed); }
    if (compChanged) { part.complexity = pComp;    lastParamComp.store (pComp, std::memory_order_relaxed); }
    if (humChanged)  { part.humanize = pHum;       lastParamHum.store (pHum, std::memory_order_relaxed); }
    if (fillChanged) { part.fillIntensity = pFill; lastParamFill.store (pFill, std::memory_order_relaxed); }
    if (audChanged)  { audition = pAud;            lastParamAud.store (pAud, std::memory_order_relaxed); }

    bumpVersion();
    ++stateGeneration;
}

// ---------------------------------------------------------------------------

void RockDrummerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    engineVersion = 0; // force the settings to be copied on the next block
    inEvents.reserve (512);
    outEvents.reserve ((size_t) juce::jmax (2048, samplesPerBlock * 2));
    passThrough.ensureSize (2048);
}

bool RockDrummerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
#if JucePlugin_IsMidiEffect
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    return (in.isDisabled() && out.isDisabled())
        || (in.isDisabled() && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()))
        || (in == out && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()));
#else
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
#endif
}

void RockDrummerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear(); // this plugin makes no sound by itself

    applyHostParameterAutomation();

    {
        const juce::SpinLock::ScopedTryLockType tl (lock);
        if (tl.isLocked() && version != engineVersion)
        {
            engine.setParts (parts, version);
            engine.setNoteMap (noteMap);
            engine.setVelocityRange (velMin, velMax);
            engine.setAudition (audition, selectedPart);
            engineVersion = version;
        }
    }

    inEvents.clear();
    passThrough.clear();
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
            inEvents.push_back ({ meta.samplePosition, msg.getNoteNumber(), (int) msg.getVelocity(), true, msg.getChannel() });
        else if (msg.isNoteOff())
            inEvents.push_back ({ meta.samplePosition, msg.getNoteNumber(), 0, false, msg.getChannel() });
        else
            passThrough.addEvent (msg, meta.samplePosition); // CCs, pitch bend etc.
    }

    rd::Engine::HostInfo host;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            host.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition())
                host.ppq = *ppq;
            else
                host.playing = false;
            if (auto bpm = pos->getBpm())
                host.bpm = *bpm;
            if (auto sig = pos->getTimeSignature())
            {
                host.timeSigNumerator = sig->numerator;
                host.timeSigDenominator = sig->denominator;
                lastTimeSigNum.store (juce::jmax (1, sig->numerator), std::memory_order_relaxed);
                lastTimeSigDen.store (juce::jmax (1, sig->denominator), std::memory_order_relaxed);
            }
            if (auto barStart = pos->getPpqPositionOfLastBarStart())
            {
                host.hasBarStart = true;
                host.barStartPpq = *barStart;
            }
            host.looping = pos->getIsLooping();
            if (auto loop = pos->getLoopPoints())
                host.loopEndPpq = loop->ppqEnd;
        }
    }

    engine.process (host, buffer.getNumSamples(), inEvents, outEvents);

    midi.swapWith (passThrough);
    for (const auto& e : outEvents)
    {
        const int ch = (e.channel >= 1 && e.channel <= 16) ? e.channel : kOutputChannel;
        const auto msg = e.velocity > 0
                             ? juce::MidiMessage::noteOn (ch, e.note, (juce::uint8) e.velocity)
                             : juce::MidiMessage::noteOff (ch, e.note);
        midi.addEvent (msg, e.sample);
    }

    // Kit Map "play" buttons
    const int n = buffer.getNumSamples();
    if (testNoteOn >= 0)
    {
        if (testNoteSamplesLeft < n)
        {
            midi.addEvent (juce::MidiMessage::noteOff (kOutputChannel, testNoteOn), juce::jmax (0, testNoteSamplesLeft));
            testNoteOn = -1;
        }
        else
        {
            testNoteSamplesLeft -= n;
        }
    }
    const int request = testNoteRequest.exchange (-1);
    if (request >= 0)
    {
        if (testNoteOn >= 0)
            midi.addEvent (juce::MidiMessage::noteOff (kOutputChannel, testNoteOn), 0);
        midi.addEvent (juce::MidiMessage::noteOn (kOutputChannel, request, (juce::uint8) 110), 0);
        testNoteOn = request;
        testNoteSamplesLeft = (int) (0.25 * getSampleRate());
    }
}

juce::AudioProcessorEditor* RockDrummerProcessor::createEditor()
{
    return new RockDrummerEditor (*this);
}

// ---------------------------------------------------------------------------
// Editor API

rd::PartSettings RockDrummerProcessor::getPart (int index) const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return parts[(size_t) juce::jlimit (0, rd::kNumParts - 1, index)];
}

void RockDrummerProcessor::setPart (int index, const rd::PartSettings& settings)
{
    bool isSelected = false;
    bool aud = false;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        const int idx = juce::jlimit (0, rd::kNumParts - 1, index);
        parts[(size_t) idx] = settings;
        isSelected = (idx == selectedPart);
        aud = audition;
        bumpVersion();
    }
    if (isSelected)
        syncHostParametersFromPart (settings, aud);
    markDirty();
}

juce::String RockDrummerProcessor::getPartName (int index) const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return names[(size_t) juce::jlimit (0, rd::kNumParts - 1, index)];
}

void RockDrummerProcessor::setPartName (int index, const juce::String& name)
{
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        names[(size_t) juce::jlimit (0, rd::kNumParts - 1, index)] = name;
    }
    markDirty();
}

rd::NoteMap RockDrummerProcessor::getNoteMap() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return noteMap;
}

void RockDrummerProcessor::setNoteMap (const rd::NoteMap& map)
{
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        noteMap = map;
        bumpVersion();
    }
    markDirty();
}

bool RockDrummerProcessor::getAudition() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return audition;
}

void RockDrummerProcessor::setAudition (bool enabled)
{
    rd::PartSettings selPart;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        audition = enabled;
        selPart = parts[(size_t) selectedPart];
        bumpVersion();
    }
    syncHostParametersFromPart (selPart, enabled);
    markDirty();
}

int RockDrummerProcessor::getSelectedPart() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return selectedPart;
}

void RockDrummerProcessor::setSelectedPart (int index)
{
    rd::PartSettings selPart;
    bool aud = false;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        selectedPart = juce::jlimit (0, rd::kNumParts - 1, index);
        selPart = parts[(size_t) selectedPart];
        aud = audition;
        bumpVersion();
    }
    syncHostParametersFromPart (selPart, aud);
    markDirty();
}

void RockDrummerProcessor::getVelocityRange (int& minVelocity, int& maxVelocity) const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    minVelocity = velMin;
    maxVelocity = velMax;
}

void RockDrummerProcessor::setVelocityRange (int minVelocity, int maxVelocity)
{
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        velMin = juce::jlimit (1, 127, minVelocity);
        velMax = juce::jlimit (velMin, 127, maxVelocity);
        bumpVersion();
    }
    markDirty();
}

bool RockDrummerProcessor::exportPartToMidi (int partIndex, const juce::File& file) const
{
    rd::PartSettings part;
    rd::NoteMap map {};
    int lo = 1, hi = 127;
    juce::String name;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        part = parts[(size_t) juce::jlimit (0, rd::kNumParts - 1, partIndex)];
        map = noteMap;
        lo = velMin;
        hi = velMax;
        name = names[(size_t) juce::jlimit (0, rd::kNumParts - 1, partIndex)];
    }
    return MidiExport::writePart (file, "Rock Drummer - " + name, part, juce::jlimit (1, 64, part.lengthBars), map, lo, hi,
                                  lastTimeSigNum.load (std::memory_order_relaxed),
                                  lastTimeSigDen.load (std::memory_order_relaxed));
}

juce::String RockDrummerProcessor::getKitName() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return kitName;
}

void RockDrummerProcessor::setKitName (const juce::String& name)
{
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        kitName = name;
    }
    markDirty();
}

juce::String RockDrummerProcessor::noteName (int midiNote)
{
    // Ableton naming: middle C (60) = C3, so note 0 = C-2
    return juce::MidiMessage::getMidiNoteName (midiNote, true, true, 3);
}

// ---------------------------------------------------------------------------
// State

void RockDrummerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement root ("RockDrummer");
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        root.setAttribute ("formatVersion", 1);
        root.setAttribute ("audition", audition ? 1 : 0);
        root.setAttribute ("selected", selectedPart);

        for (int i = 0; i < rd::kNumParts; ++i)
        {
            const auto& p = parts[(size_t) i];
            auto* e = root.createNewChildElement ("Part");
            e->setAttribute ("index", i);
            e->setAttribute ("name", names[(size_t) i]);
            e->setAttribute ("style", p.style);
            e->setAttribute ("drummer", p.drummer);
            e->setAttribute ("pattern", p.pattern);
            e->setAttribute ("complexity", p.complexity);
            e->setAttribute ("humanize", p.humanize);
            e->setAttribute ("dynamics", p.dynamics);
            e->setAttribute ("timeMode", timeModeKey (p.timeMode));
            e->setAttribute ("feel", (int) p.feel);
            e->setAttribute ("backbeat", (int) p.backbeat);
            e->setAttribute ("fillEvery", (int) p.fillEvery);
            e->setAttribute ("fillStart", (int) p.fillStart);
            e->setAttribute ("fillIntensity", p.fillIntensity);
            e->setAttribute ("fillComplexity", p.fillComplexity);
            e->setAttribute ("crashOnStart", p.crashOnStart ? 1 : 0);
            e->setAttribute ("crashAfterFill", p.crashAfterFill ? 1 : 0);
            e->setAttribute ("lengthBars", p.lengthBars);
            e->setAttribute ("seqEnabled", p.seqEnabled ? 1 : 0);
            e->setAttribute ("seqKick", (int) p.seqKick);
            e->setAttribute ("seqSnare", (int) p.seqSnare);
            e->setAttribute ("seed", juce::String ((juce::int64) p.seed));
            e->setAttribute ("pieces", (int) p.pieces);
            e->setAttribute ("endingHit", p.endingHit ? 1 : 0);
        }

        auto* kit = root.createNewChildElement ("Kit");
        kit->setAttribute ("name", kitName);
        kit->setAttribute ("velMin", velMin);
        kit->setAttribute ("velMax", velMax);
        for (int v = 0; v < rd::NumVoices; ++v)
            kit->setAttribute ("v" + juce::String (v), noteMap[(size_t) v]);
    }
    copyXmlToBinary (root, destData);
}

void RockDrummerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("RockDrummer"))
        return;

    setDefaults();

    auto clampEnum = [] (int value, int count) { return juce::jlimit (0, count - 1, value); };
    auto unit = [] (double v) { return (float) juce::jlimit (0.0, 1.0, v); };

    {
        const juce::SpinLock::ScopedLockType sl (lock);
        audition = xml->getIntAttribute ("audition", 0) != 0;
        selectedPart = juce::jlimit (0, rd::kNumParts - 1, xml->getIntAttribute ("selected", 1));

        for (auto* e : xml->getChildWithTagNameIterator ("Part"))
        {
            const int i = e->getIntAttribute ("index", -1);
            if (i < 0 || i >= rd::kNumParts)
                continue;

            rd::PartSettings p;
            names[(size_t) i] = e->getStringAttribute ("name", "Part " + juce::String (i + 1));
            p.style = e->getIntAttribute ("style", 0);
            p.drummer = e->getIntAttribute ("drummer", 0);
            p.pattern = e->getIntAttribute ("pattern", 0);
            p.complexity = unit (e->getDoubleAttribute ("complexity", p.complexity));
            p.humanize = unit (e->getDoubleAttribute ("humanize", p.humanize));
            p.dynamics = unit (e->getDoubleAttribute ("dynamics", p.dynamics));
            p.timeMode = (rd::TimeMode) clampEnum (e->getIntAttribute ("timeMode", 0), (int) rd::TimeMode::Count);
            p.feel = (rd::Feel) clampEnum (e->getIntAttribute ("feel", 1), (int) rd::Feel::Count);
            p.backbeat = (rd::Backbeat) clampEnum (e->getIntAttribute ("backbeat", 0), (int) rd::Backbeat::Count);
            p.fillEvery = (rd::FillEvery) clampEnum (e->getIntAttribute ("fillEvery", 2), (int) rd::FillEvery::Count);
            p.fillStart = (rd::FillStart) clampEnum (e->getIntAttribute ("fillStart", 1), (int) rd::FillStart::Count);
            p.fillIntensity = unit (e->getDoubleAttribute ("fillIntensity", p.fillIntensity));
            p.fillComplexity = unit (e->getDoubleAttribute ("fillComplexity", p.fillComplexity));
            p.crashOnStart = e->getIntAttribute ("crashOnStart", 1) != 0;
            p.crashAfterFill = e->getIntAttribute ("crashAfterFill", 1) != 0;
            p.lengthBars = juce::jlimit (1, 64, e->getIntAttribute ("lengthBars", 8));
            p.seqEnabled = e->getIntAttribute ("seqEnabled", 0) != 0;
            p.seqKick = (uint16_t) (e->getIntAttribute ("seqKick", p.seqKick) & 0xFFFF);
            p.seqSnare = (uint16_t) (e->getIntAttribute ("seqSnare", p.seqSnare) & 0xFFFF);
            p.seed = (uint32_t) e->getStringAttribute ("seed", "1").getLargeIntValue();
            p.pieces = (uint8_t) (e->getIntAttribute ("pieces", 0x1F) & 0x1F);
            p.endingHit = e->getIntAttribute ("endingHit", 1) != 0;
            parts[(size_t) i] = p;
        }

        if (auto* kit = xml->getChildByName ("Kit"))
        {
            kitName = kit->getStringAttribute ("name");
            velMin = juce::jlimit (1, 127, kit->getIntAttribute ("velMin", 1));
            velMax = juce::jlimit (velMin, 127, kit->getIntAttribute ("velMax", 127));
            for (int v = 0; v < rd::NumVoices; ++v)
                noteMap[(size_t) v] = juce::jlimit (0, 127, kit->getIntAttribute ("v" + juce::String (v), noteMap[(size_t) v]));
        }

        bumpVersion();
    }
    syncHostParametersFromPart (getPart (getSelectedPart()), getAudition());
    ++stateGeneration;
}

// ---------------------------------------------------------------------------

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RockDrummerProcessor();
}
