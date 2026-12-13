// Rock Drummer - styles, drummers and groove patterns.
#pragma once

#include <string>
#include <vector>

namespace rd
{

// Which instrument plays the "time" lane (hats / ride / etc.) of a pattern
enum class TimeVoice { HatClosed, HatOpen, Ride, Crash, FloorTom, None };

// One groove, written as 16th-note step strings (16 characters per bar).
//
// kick : X = accent, x = normal (dropped at very low complexity if off-beat,
//        unless the pattern is `steady`), + = extra kick that complexity may add
// snare: X = backbeat, x = normal hit, o = ghost note (complexity),
//        c = cross-stick
// time : X = accent, x = normal, o = soft, O = open hat, b = ride bell
// toms : h/m/f = high/mid/floor tom, upper case = accent
struct PatternTemplate
{
    std::string name;
    int bars = 1; // 1 or 2
    std::string kick;
    std::string snare;
    std::string time;
    TimeVoice timeVoice = TimeVoice::HatClosed;
    std::string toms;
    bool steady = false; // never thin out the kick (blasts, double bass)
};

// What the drummer does when the Part is loud and the pattern is on closed hats
enum class LoudTime { Stay, OpenHats, Ride, Crash };

// A drummer personality. The same pattern sounds different per drummer, and
// each drummer also has signature patterns of their own.
struct Drummer
{
    std::string name;
    std::string description;

    // Groove feel
    float ghostiness = 0.3f;  // how often ghost notes appear (0..1)
    float tightness = 0.7f;   // 1 = very tight timing, 0 = loose
    float kickLate = 0.0f;    // timing offsets in beats (+ = laid back, - = pushing)
    float snareLate = 0.0f;
    float hatLate = 0.0f;
    float swing = 0.0f;       // delays the "e" and "a" 16ths (0..1)
    float accent = 0.7f;      // accent contrast (0..1)
    float dynamicsBias = 0.0f;// plays generally softer (-) or harder (+)
    float busyKick = 0.2f;    // extra kick tendency (0..1)
    float kickDoubles = 0.0f; // 16th-note kick doubles into beat 3 (0..1)
    float hat16 = 0.0f;       // turns 8th-note hats into 16ths (0..1)
    float openHat = 0.0f;     // opens the hat on the "and" of 4 (0..1)
    LoudTime loudTime = LoudTime::Stay;
    float hatFoot = 0.5f;     // hi-hat pedal on 2 & 4 when riding other cymbals (0..1)
    float crashHappy = 0.4f;  // extra crashes on phrase starts (0..1)

    // Fill vocabulary (relative weights, 0..1)
    float toms = 0.5f;        // descending tom fills
    float rolls = 0.4f;       // snare rolls / builds
    float triplets = 0.0f;    // triplet rolls
    float unison = 0.0f;      // big accented hits (kick + crash / snare)
    float kickRoll = 0.0f;    // toms with 16th kicks underneath
    float blast = 0.0f;       // blast-beat fills
    float kickInFills = 0.5f; // kick on the beats under fills

    std::vector<PatternTemplate> patterns; // style patterns first, then signature ones
};

struct Style
{
    std::string name;
    int sharedPatternCount = 0; // the first N patterns of every drummer are the style's
    std::vector<Drummer> drummers;
};

const std::vector<Style>& library();

// Helpers that clamp indices so bad saved state can never crash the engine
const Style& getStyle (int styleIndex);
const Drummer& getDrummer (int styleIndex, int drummerIndex);
const PatternTemplate& getPattern (int styleIndex, int drummerIndex, int patternIndex);

// Copies a pattern's kick and snare (bar 1) into sequencer bit masks
void patternToSequencer (int styleIndex, int drummerIndex, int patternIndex,
                         unsigned short& kickMask, unsigned short& snareMask);

// Returns an empty string if every pattern is well formed, else a description
std::string validateLibrary();

} // namespace rd
