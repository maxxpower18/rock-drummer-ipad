#include "DrumTypes.h"

#include <cstddef>

namespace rd
{

namespace
{
template <std::size_t N>
const char* pick (const char* const (&names)[N], int index)
{
    return (index >= 0 && index < (int) N) ? names[index] : "?";
}
} // namespace

const char* voiceName (int voice)
{
    static const char* const names[] = { "Kick", "Snare", "Cross-stick", "Hi-hat closed", "Hi-hat pedal",
                                         "Hi-hat open", "Ride", "Ride bell", "Crash", "Crash 2",
                                         "Tom high", "Tom mid", "Tom floor" };
    return pick (names, voice);
}

NoteMap defaultNoteMap()
{
    // General MIDI drum map (also what Ableton's Drum Rack kits mostly follow)
    NoteMap m {};
    m[Kick] = 36;       // C1
    m[Snare] = 38;      // D1
    m[CrossStick] = 37; // C#1
    m[HatClosed] = 42;  // F#1
    m[HatPedal] = 44;   // G#1
    m[HatOpen] = 46;    // A#1
    m[Ride] = 51;       // D#2
    m[RideBell] = 53;   // F2
    m[Crash] = 49;      // C#2
    m[Crash2] = 57;     // A2
    m[TomHigh] = 48;    // C2
    m[TomMid] = 45;     // A1
    m[TomFloor] = 41;   // F1
    return m;
}

uint8_t pieceForVoice (int voice)
{
    switch (voice)
    {
        case Kick:       return PieceKick;
        case Snare:
        case CrossStick: return PieceSnare;
        case HatClosed:
        case HatPedal:
        case HatOpen:    return PieceHats;
        case Ride:
        case RideBell:
        case Crash:
        case Crash2:     return PieceCymbals;
        case TomHigh:
        case TomMid:
        case TomFloor:   return PieceToms;
        default:         return 0;
    }
}

const char* pieceName (int bit)
{
    switch (bit)
    {
        case PieceKick:    return "Kick";
        case PieceSnare:   return "Snare";
        case PieceHats:    return "Hats";
        case PieceCymbals: return "Cymbals";
        case PieceToms:    return "Toms";
        default:           return "?";
    }
}

int toMidiVelocity (float velocity, int velMin, int velMax)
{
    const int lo = velMin < 1 ? 1 : (velMin > 127 ? 127 : velMin);
    int hi = velMax < 1 ? 1 : (velMax > 127 ? 127 : velMax);
    if (hi < lo)
        hi = lo;
    const float v = velocity < 0.0f ? 0.0f : (velocity > 1.0f ? 1.0f : velocity);
    const int out = lo + (int) (v * (float) (hi - lo) + 0.5f);
    return out < 1 ? 1 : (out > 127 ? 127 : out);
}

const char* timeModeName (int i)
{
    static const char* const names[] = { "As written", "Hi-hat 8ths", "Hi-hat 16ths", "Hi-hat quarters",
                                         "Open hat 8ths (washy)", "Hi-hat 8ths + open lift", "Ride 8ths",
                                         "Ride quarters", "Crash quarters", "Floor tom 8ths" };
    return pick (names, i);
}

const char* feelName (int i)
{
    static const char* const names[] = { "Half-time", "Normal", "Double-time" };
    return pick (names, i);
}

const char* backbeatName (int i)
{
    static const char* const names[] = { "Snare", "Cross-stick" };
    return pick (names, i);
}

const char* fillEveryName (int i)
{
    static const char* const names[] = { "Off", "Every 2 bars", "Every 4 bars", "Every 8 bars", "End of Part only" };
    return pick (names, i);
}

const char* fillStartName (int i)
{
    static const char* const names[] = { "And of 4", "Beat 4", "Beat 3", "Beat 2", "Beat 1 (whole bar)" };
    return pick (names, i);
}

} // namespace rd
