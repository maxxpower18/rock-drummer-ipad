// Rock Drummer - shared types for the drummer engine.
// The engine has no JUCE dependency so it can be unit-tested on its own.
#pragma once

#include <array>
#include <cstdint>

namespace rd
{

// ---------------------------------------------------------------------------
// Drum voices and the default note map (General MIDI / Ableton Drum Rack)
// ---------------------------------------------------------------------------
enum Voice : int
{
    Kick,
    Snare,
    CrossStick,
    HatClosed,
    HatPedal,
    HatOpen,
    Ride,
    RideBell,
    Crash,
    Crash2,
    TomHigh,
    TomMid,
    TomFloor,
    NumVoices
};

using NoteMap = std::array<int, NumVoices>;

const char* voiceName (int voice);
NoteMap defaultNoteMap();

// A single drum hit inside one bar. beat is in quarter notes from the bar start.
struct Hit
{
    double beat = 0.0;
    int voice = Kick;
    float velocity = 0.8f; // 0..1
};

// ---------------------------------------------------------------------------
// Per-Part settings (everything the user edits for one section of the song)
// ---------------------------------------------------------------------------
enum class TimeMode : int
{
    Auto,          // whatever the pattern plays
    HatClosed8,
    HatClosed16,
    HatQuarters,
    HatOpen8,      // washy open hats
    HatLift8,      // closed 8ths, open on the "and" of 4
    Ride8,
    RideQuarters,
    CrashQuarters,
    FloorTom8,
    Count
};

enum class Feel : int { Half, Normal, Double, Count };
enum class Backbeat : int { Snare, CrossStick, Count };
enum class FillEvery : int { Off, Bars2, Bars4, Bars8, PartEnd, Count };
enum class FillStart : int { AndOf4, Beat4, Beat3, Beat2, Beat1, Count };

const char* timeModeName (int);
const char* feelName (int);
const char* backbeatName (int);
const char* fillEveryName (int);
const char* fillStartName (int);

struct PartSettings
{
    int style = 0;
    int drummer = 0;
    int pattern = 0;

    float complexity = 0.4f; // extra kicks, ghost notes, ornaments
    float humanize = 0.35f;  // timing + velocity looseness
    float dynamics = 0.65f;  // soft .. loud

    TimeMode timeMode = TimeMode::Auto;
    Feel feel = Feel::Normal;
    Backbeat backbeat = Backbeat::Snare;

    FillEvery fillEvery = FillEvery::Bars4;
    FillStart fillStart = FillStart::Beat4;
    float fillIntensity = 0.5f;
    float fillComplexity = 0.4f;
    bool crashOnStart = true;
    bool crashAfterFill = true;
    int lengthBars = 8; // used for the bigger fill at the end of the Part

    // Simple step sequencer (one bar of 16ths) that replaces kick + snare
    bool seqEnabled = false;
    uint16_t seqKick = 0x0101 | 0x0400;  // 1, 3, "and" of 3
    uint16_t seqSnare = 0x1010;          // 2 and 4

    uint32_t seed = 1; // variation number (1 = as written)

    // Which parts of the kit this Part plays (bit mask of KitPiece)
    uint8_t pieces = 0x1F;

    // Crash + kick on the downbeat after the last clip ends
    bool endingHit = true;
};

// Kit pieces that can be switched on/off per Part
enum KitPiece : uint8_t
{
    PieceKick = 1,
    PieceSnare = 2,
    PieceHats = 4,
    PieceCymbals = 8,
    PieceToms = 16
};

uint8_t pieceForVoice (int voice);
const char* pieceName (int bit);

// Maps a 0..1 velocity into the kit's velocity range
int toMidiVelocity (float velocity, int velMin, int velMax);

constexpr int kNumParts = 16;

// Clip notes that control the drummer (Ableton names: C-2 = 0)
constexpr int kFirstPartNote = 0;  // C-2 .. D#-1 select Part 1..16
constexpr int kFillNote = 24;      // C0 = play a fill while held

} // namespace rd
