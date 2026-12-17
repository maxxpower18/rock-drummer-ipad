#pragma once

#include "engine/Engine.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <vector>

class RockDrummerProcessor : public juce::AudioProcessor
{
public:
    RockDrummerProcessor();
    ~RockDrummerProcessor() override = default;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override
    {
#if JucePlugin_IsMidiEffect
        return true;
#else
        return false;
#endif
    }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ----- Used by the editor (message thread) -----
    rd::PartSettings getPart (int index) const;
    void setPart (int index, const rd::PartSettings& settings);

    juce::String getPartName (int index) const;
    void setPartName (int index, const juce::String& name);

    rd::NoteMap getNoteMap() const;
    void setNoteMap (const rd::NoteMap& map);

    bool getAudition() const;
    void setAudition (bool enabled);

    int getSelectedPart() const;
    void setSelectedPart (int index);

    int getPlayingPart() const { return engine.getPlayingPart(); }
    bool isClipFillHeld() const { return engine.isClipFillHeld(); }

    // Changes whenever the whole state is replaced (preset / project load)
    int getStateGeneration() const { return stateGeneration.load(); }

    void getVelocityRange (int& minVelocity, int& maxVelocity) const;
    void setVelocityRange (int minVelocity, int maxVelocity);

    // Writes the selected Part (its Part length in bars) to a MIDI file
    bool exportPartToMidi (int partIndex, const juce::File& file) const;

    // Kit map preset name (shown on the Kit button, saved with the project)
    juce::String getKitName() const;
    void setKitName (const juce::String& name);

    // Sends one drum note to the kit (Kit Map play buttons). Any thread.
    void playTestNote (int note) { testNoteRequest.store (juce::jlimit (0, 127, note)); }

    static juce::String noteName (int midiNote);

private:
    void setDefaults();
    void bumpVersion(); // call with the lock held
    void markDirty();
    void syncHostParametersFromPart (const rd::PartSettings& part, bool aud);
    void applyHostParameterAutomation();

    rd::Engine engine;

    // Automatable live parameters (mirroring the active/selected Part)
    juce::AudioParameterFloat* dynamicsParam = nullptr;
    juce::AudioParameterFloat* complexityParam = nullptr;
    juce::AudioParameterFloat* humanizeParam = nullptr;
    juce::AudioParameterFloat* fillIntensityParam = nullptr;
    juce::AudioParameterBool* auditionParam = nullptr;

    std::atomic<float> lastParamDyn { 0.5f };
    std::atomic<float> lastParamComp { 0.35f };
    std::atomic<float> lastParamHum { 0.35f };
    std::atomic<float> lastParamFill { 0.5f };
    std::atomic<bool> lastParamAud { false };

    mutable juce::SpinLock lock;
    std::array<rd::PartSettings, rd::kNumParts> parts {};
    std::array<juce::String, rd::kNumParts> names;
    rd::NoteMap noteMap {};
    bool audition = false;
    int selectedPart = 1;
    uint32_t version = 1;

    uint32_t engineVersion = 0; // audio thread only

    std::vector<rd::Engine::InEvent> inEvents;
    std::vector<rd::Engine::OutEvent> outEvents;
    juce::MidiBuffer passThrough;

    std::atomic<int> stateGeneration { 0 };
    std::atomic<int> lastTimeSigNum { 4 };
    std::atomic<int> lastTimeSigDen { 4 };

    juce::String kitName;
    int velMin = 1;
    int velMax = 127;
    std::atomic<int> testNoteRequest { -1 };
    int testNoteOn = -1;         // audio thread only
    int testNoteSamplesLeft = 0; // audio thread only

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RockDrummerProcessor)
};
