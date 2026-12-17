// Rock Drummer - real-time engine.
//
// Reads the host transport and the control notes coming from clips on the
// plugin's track, and writes drum notes (sample accurate) for the drum
// instrument on another track.
#pragma once

#include "DrumTypes.h"
#include "Generator.h"

#include <array>
#include <atomic>
#include <vector>

namespace rd
{

class Engine
{
public:
    struct HostInfo
    {
        bool playing = false;
        double ppq = 0.0;          // position at the start of the block, in quarter notes
        double bpm = 120.0;
        int timeSigNumerator = 4;
        int timeSigDenominator = 4;
        bool hasBarStart = false;
        double barStartPpq = 0.0;  // ppq of the last bar line (if the host provides it)
        bool looping = false;
        double loopEndPpq = 0.0;
    };

    struct InEvent
    {
        int sample = 0;
        int note = 0;
        int velocity = 0;
        bool noteOn = false;
        int channel = 0; // 1..16 (0 = default)
    };

    struct OutEvent
    {
        int sample = 0;
        int note = 0;
        int velocity = 0; // 0 = note off
        int channel = 0;  // 0 = drum output channel, 1..16 = preserved pass-through channel
    };

    Engine();

    void prepare (double sampleRate);
    void reset();

    void setParts (const std::array<PartSettings, kNumParts>& newParts, uint32_t version);
    void setNoteMap (const NoteMap& map);
    void setVelocityRange (int minVelocity, int maxVelocity);
    void setAudition (bool enabled, int part);

    // `in` may be in any order. `out` is cleared and filled; it is not sorted.
    void process (const HostInfo& host, int numSamples, std::vector<InEvent>& in, std::vector<OutEvent>& out);

    // For the UI: the Part currently playing (-1 = none) and whether a clip fill is held
    int getPlayingPart() const { return uiPlayingPart.load(); }
    bool isClipFillHeld() const { return uiFillHeld.load(); }

private:
    struct CacheEntry
    {
        bool valid = false;
        int part = -1;
        long long bar = 0;
        long long partStart = 0;
        uint32_t version = 0;
        double barLength = 0.0;
        ManualFill fillThis, fillPrev;
        std::vector<Hit> hits;
    };

    struct PendingOff
    {
        long long samplesLeft = 0; // relative to the start of the current block
        int note = 0;
    };

    long long barAt (double ppq) const;
    double barStartPpq (long long bar) const { return barOrigin + (double) bar * barLength; }
    double snap16 (double beat) const;

    void handleEvent (const InEvent& e);
    void renderRange (int s0, int s1);
    const std::vector<Hit>& hitsForBar (int part, long long bar, long long partStart);
    void emitNote (int sample, int voice, float velocity);
    void flushAllNotes (int sample);
    void fireEnding();

    const ManualFill* findFill (long long bar) const;
    ManualFill* findFillMutable (long long bar);
    void storeFill (const ManualFill& f);

    double sampleRate = 44100.0;
    long long noteLengthSamples = 1764;

    std::array<PartSettings, kNumParts> parts {};
    uint32_t partsVersion = 0;
    NoteMap noteMap {};
    int velMin = 1;
    int velMax = 127;

    // A clip just ended; play the ending hit unless another clip starts at the same moment
    struct PendingEnding
    {
        bool valid = false;
        int sample = 0;
        int part = 0;
    } pendingEnding;

    bool audition = false;
    int auditionPart = 0;

    int activePart = -1;        // from a clip note
    long long partStartBar = 0;
    bool hasPendingDownbeat = false;
    long long pendingDownbeatBar = 0;

    bool fillHeld = false;
    float heldFillIntensity = 0.6f;
    long long fillCurrentBar = 0;
    std::array<ManualFill, 6> fills {};
    int fillWriteIndex = 0;

    std::array<CacheEntry, 2> cache;
    int cacheNext = 0;

    std::vector<PendingOff> pending;

    bool wasPlaying = false;
    double expectedPpq = 0.0;

    // Per-block values
    HostInfo host;
    double beatsPerSample = 0.0;
    double barLength = 4.0;
    double barOrigin = 0.0;
    std::vector<OutEvent>* out = nullptr;

    std::atomic<int> uiPlayingPart { -1 };
    std::atomic<bool> uiFillHeld { false };
};

} // namespace rd
