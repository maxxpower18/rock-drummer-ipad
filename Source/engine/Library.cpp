#include "Library.h"

#include <algorithm>
#include <functional>

namespace rd
{

namespace
{
// Common lane strings (16 steps = one bar of 16th notes)
const std::string H8  = "X.x.X.x.X.x.X.x.";  // 8ths, accents on the beat
const std::string H16 = "XoxoXoxoXoxoXoxo";  // 16ths
const std::string HQ  = "X...X...X...X...";  // quarters
const std::string BB  = "....X.......X...";  // backbeat on 2 and 4
const std::string HT  = "........X.......";  // half-time snare on 3
const std::string K16 = "XxxxXxxxXxxxXxxx";  // double bass 16ths
const std::string BLK = "X.x.x.x.x.x.x.x.";  // blast: kick on the 8ths
const std::string BLS = ".x.x.x.x.x.x.x.x";  // blast: snare on the 16th offbeats

using TV = TimeVoice;

PatternTemplate P (std::string name, std::string kick, std::string snare, std::string time,
                   TV tv = TV::HatClosed, std::string toms = {})
{
    PatternTemplate p;
    p.name = std::move (name);
    p.bars = (int) kick.size() / 16;
    p.kick = std::move (kick);
    p.snare = std::move (snare);
    p.time = std::move (time);
    p.timeVoice = tv;
    p.toms = std::move (toms);
    return p;
}

// Steady patterns never thin out their kicks (blasts, double bass)
PatternTemplate S (std::string name, std::string kick, std::string snare, std::string time,
                   TV tv = TV::HatClosed, std::string toms = {})
{
    auto p = P (std::move (name), std::move (kick), std::move (snare), std::move (time), tv, std::move (toms));
    p.steady = true;
    return p;
}

Drummer D (std::string name, std::string description, const std::function<void (Drummer&)>& traits,
           std::vector<PatternTemplate> signature)
{
    Drummer d;
    d.name = std::move (name);
    d.description = std::move (description);
    traits (d);
    d.patterns = std::move (signature);
    return d;
}

Style makeStyle (std::string name, std::vector<PatternTemplate> shared, std::vector<Drummer> drummers)
{
    Style s;
    s.name = std::move (name);
    s.sharedPatternCount = (int) shared.size();
    for (auto& d : drummers)
    {
        std::vector<PatternTemplate> all = shared;
        all.insert (all.end(), d.patterns.begin(), d.patterns.end());
        d.patterns = std::move (all);
    }
    s.drummers = std::move (drummers);
    return s;
}

std::vector<Style> buildLibrary()
{
    std::vector<Style> lib;

    // ======================================================================= Straight Rock
    lib.push_back (makeStyle ("Straight Rock",
        {
            P ("Basic Rock",       "X.......X.x...+.", "....X..o....X..o", H8),
            P ("Driving 8ths",     "X.x...+.X.x...+.", BB, H8),
            P ("Anthem (2 bars)",  "X.......X.x.....X.x.....X.x...x.", BB + BB, H8 + H8),
            P ("Sixteenths",       "X.....x.X.....+.", "....X..o....X...", H16),
            P ("Push Beat",        "X.....x...x...+.", BB, H8),
            P ("Ride Chorus",      "X.x.....X.x...+.", BB, H8, TV::Ride),
            P ("Floor Tom Verse",  "X.......X.......", BB, H8, TV::FloorTom),
            P ("Open Hat Lift",    "X.......X.x.....", BB, "X.x.X.x.X.x.X.O."),
        },
        {
            D ("Mason", "Solid and steady. Stays on the hats, plays it straight, simple fills.",
               [] (Drummer& d) {
                   d.ghostiness = 0.15f; d.tightness = 0.85f; d.snareLate = 0.005f; d.accent = 0.55f;
                   d.dynamicsBias = -0.05f; d.busyKick = 0.0f; d.openHat = 0.05f; d.hatFoot = 0.4f;
                   d.crashHappy = 0.25f; d.toms = 0.5f; d.rolls = 0.5f; d.unison = 0.1f; d.kickInFills = 0.4f;
               },
               {
                   P ("Steady Four",            "X...X...X...X...", BB, H8),
                   P ("Back to Basics",         "X.......X.......", BB, H8),
                   P ("Big Room Ride",          "X.....x.X.......", BB, "b.x.b.x.b.x.b.x.", TV::Ride),
                   P ("Two-Bar Steady",         "X.......X.x.....X.......X.x...x.", BB + BB, H8 + H8),
                   P ("Arena Backbeat (2 bars)","X.......X.x.....X.......X.x..x..", BB + "....X.......X..o", H8 + "X.x.X.x.X.x.X.O."),
                   P ("Classic Quarter Pocket", "X.....x.X.....x.", "....X..o....X..o", HQ),
                   P ("Half-Time Stadium",      "X..x....x...x...", HT, H8, TV::Ride),
                   P ("Pre-Chorus Tom Build",   "X...X...X...X...", "....X.......X.x.", "", TV::None, "f.f.f.f.F.f.F.F."),
               }),
            D ("Ruby", "Punchy and bright. Hits hard, opens the hats when it gets loud, loves tom fills.",
               [] (Drummer& d) {
                   d.ghostiness = 0.4f; d.tightness = 0.7f; d.snareLate = -0.003f; d.accent = 0.9f;
                   d.dynamicsBias = 0.1f; d.busyKick = 0.25f; d.openHat = 0.35f; d.loudTime = LoudTime::OpenHats;
                   d.hatFoot = 0.6f; d.crashHappy = 0.55f; d.toms = 0.95f; d.rolls = 0.25f; d.unison = 0.45f;
                   d.kickInFills = 0.6f;
               },
               {
                   P ("Tom Accent Groove",          "X.....x.X.x.....", BB, H8, TV::HatClosed, "..............F."),
                   P ("Four on the Floor",          "X...X...X...X...", BB, "X.O.X.O.X.O.X.O."),
                   P ("Accented 8ths",              "X.x...x.X.x.....", "....X.......X..x", H8),
                   P ("Syncopated Hits",            "X..X..X.....X...", BB, "X..X..X.X.x.X.x."),
                   P ("Chorus Open Drive (2 bars)", "X.x...+.X.x.....X.x...+.X..x..x.", BB + "....X.......X.x.", H8 + H8, TV::HatOpen),
                   P ("Floor Tom Punch",            "X.....x.X.x.....", "....X.......X..o", "", TV::None, "F..f..f.F..h..m."),
                   P ("High-Energy Ride Bell",      "X.x...x.X.x...x.", BB, "b.x.b.x.b.x.b.x.", TV::Ride),
                   P ("Crash Accent Push (2 bars)", "X..x..X.X.......X..x..X.X..x..x.", BB + BB, HQ + HQ, TV::Crash),
               }),
            D ("Cole", "Busy and funky. Ghost notes, 16th hats, kick doubles, rides the cymbal when loud.",
               [] (Drummer& d) {
                   d.ghostiness = 0.9f; d.tightness = 0.6f; d.snareLate = 0.008f; d.hatLate = 0.004f; d.swing = 0.15f;
                   d.accent = 0.7f; d.busyKick = 0.5f; d.kickDoubles = 0.5f; d.hat16 = 0.6f; d.openHat = 0.15f;
                   d.loudTime = LoudTime::Ride; d.hatFoot = 0.7f; d.crashHappy = 0.4f;
                   d.toms = 0.5f; d.rolls = 0.7f; d.triplets = 0.3f; d.kickInFills = 0.7f;
               },
               {
                   P ("Ghosted Groove",            "X.....x.X..x..x.", "..o.X..o.o..X.o.", H16),
                   P ("Linear Rock",               "X..x....x.x....x", "....X.o..o..X...", H8),
                   P ("Busy Ride",                 "X.x..x..X.x..x..", "....X..o....X..o", H8, TV::Ride),
                   P ("Kick Doubles",              "Xx......Xx.x....", BB, H8),
                   P ("Funk Rock Pocket (2 bars)", "X..x....x.x.....X..x...x..x..x..", "..o.X..o.o..X.o...o.X..o.o..X..o", H16 + H16),
                   P ("Syncopated Bell Ride",      "X....x..X.x..x..", "..o.X..o....X.o.", "b.x.x.b.b.x.x.b.", TV::Ride),
                   P ("Snare Ghost Shuffle",       "X.....x...x...x.", ".o.oX.o..o.oX.oo", H8),
                   P ("Double-Kick Bounce (2 bars)","Xx....x.Xx......Xx....x.Xx.x..x.", "....X..o....X..o....X..o....X.o.", H8 + "X.x.X.x.X.x.X.O."),
               }),
        }));

    // ======================================================================= Grunge
    lib.push_back (makeStyle ("Grunge",
        {
            P ("Heavy Wash",       "X.x.....X.x...+.", BB, H8, TV::HatOpen),
            P ("Grind",            "X.....x.X.x.....", BB, "X.x.X.O.X.x.X.O."),
            P ("Quiet Verse",      "X.......X.+.....", "....c.......c...", "x.o.x.o.x.o.x.o."),
            P ("Crash Chorus",     "X.x...+.X.x...+.", BB, HQ, TV::Crash),
            P ("Sludge",           "X.........x...+.", HT, H8, TV::Ride),
            P ("Floor Tom Stomp",  "X.x.....X.x.....", BB, H8, TV::FloorTom),
            P ("Tom Groove",       "X.....X...X.....", BB, "", TV::None, "F..m..f.F..m..h."),
            P ("Two-Bar Drag",     "X.x.....X.x.....X.x.....X...x.x.", BB + "....X.......X..o", H8 + "X.x.X.x.X.x.X.O."),
        },
        {
            D ("Wade", "Heavy and loose. Lazy swing, lays back on the snare, crash wash when loud, huge tom fills.",
               [] (Drummer& d) {
                   d.ghostiness = 0.3f; d.tightness = 0.35f; d.kickLate = 0.006f; d.snareLate = 0.02f; d.hatLate = 0.01f;
                   d.swing = 0.25f; d.accent = 0.9f; d.dynamicsBias = 0.1f; d.busyKick = 0.2f; d.openHat = 0.5f;
                   d.loudTime = LoudTime::Crash; d.hatFoot = 0.6f; d.crashHappy = 0.8f;
                   d.toms = 1.0f; d.rolls = 0.3f; d.unison = 0.5f; d.kickRoll = 0.2f; d.kickInFills = 0.8f;
               },
               {
                   P ("Swamp Stomp",             "X.....X.X.......", BB, H8, TV::HatOpen),
                   P ("Floor Tom Thunder",       "X.......X.x.....", BB, "", TV::None, "F.f.F.f.F.f.F.f."),
                   P ("Lazy Half-Time",          "X.......x.......", HT, H8, TV::Ride),
                   P ("Crash 8ths Wash",         "X.x...x.X.x...x.", BB, H8, TV::Crash),
                   P ("Seattle Stomp (2 bars)",  "X.x.....X..x....X.x.....X..x..x.", "....X.......X..o....X.......X.x.", H8 + H8, TV::HatOpen),
                   P ("Tribal Sludge",           "X..x....x...x...", HT, "", TV::None, "F.f.m.f.F.f.m.F."),
                   P ("Heavy Crash Half-Time",   "X.....x...x...x.", HT, HQ, TV::Crash),
                   P ("Dragging Ride (2 bars)",  "X.......X..x....X.....x.X..x..x.", "....X..o....X.......X..o....X..o", H8 + "X.x.X.x.X.x.b.x.", TV::Ride),
               }),
            D ("Nina", "Driving and washy. Straight 8th kicks, open hats, keeps it simple and hits hard.",
               [] (Drummer& d) {
                   d.ghostiness = 0.15f; d.tightness = 0.55f; d.snareLate = 0.01f; d.hatLate = 0.004f;
                   d.accent = 0.7f; d.dynamicsBias = 0.05f; d.busyKick = 0.1f; d.kickDoubles = 0.1f; d.openHat = 0.4f;
                   d.loudTime = LoudTime::OpenHats; d.hatFoot = 0.4f; d.crashHappy = 0.9f;
                   d.toms = 0.6f; d.rolls = 0.5f; d.unison = 0.3f; d.kickInFills = 0.5f;
               },
               {
                   P ("Driving Wash",            "X.x.X.x.X.x.X.x.", BB, H8, TV::HatOpen),
                   P ("Punk Drive",              "X...X...X...X...", "..X...X...X...X.", H8, TV::HatOpen),
                   P ("Simple Thump",            "X.......X.......", BB, H8, TV::HatOpen),
                   P ("Tom Drive",               "X.x.....X.x.....", BB, "", TV::None, "..h...m...h...f."),
                   P ("Garage Wash (2 bars)",    "X.x...x.X.x.....X.x...x.X...x.x.", BB + "....X.......X.x.", H8 + H8, TV::HatOpen),
                   P ("Noise Rock Crash",        "X.x.X...X.x.X...", BB, HQ, TV::Crash),
                   P ("Snare-Heavy Breakdown",   "X...X...X.x.X...", "....X..x....X.x.", H8, TV::HatOpen),
                   P ("Four-Floor Build",        "X.......X.x.....", "....X.......X...", "", TV::None, "F.f.F.f.F.f.F.F."),
               }),
        }));

    // ======================================================================= Pop-Punk
    lib.push_back (makeStyle ("Pop-Punk",
        {
            P ("Driving 8ths",       "X.x...x.X.x...x.", BB, H8),
            P ("Skank",              "X...X...X...X...", "..X...X...X...X.", HQ, TV::Ride),
            P ("Verse 16ths",        "X.....x...x.....", "....X.......X..o", H16),
            P ("Crash Chorus",       "X.x...x.X.x...x.", BB, HQ, TV::Crash),
            P ("Snare Build",        "X...X...X...X...", "x.x.x.x.x.x.x.x.", "", TV::None),
            P ("Half-Time Breakdown","X.x.......x.....", HT, "b.x.b.x.b.x.b.x.", TV::Ride),
            P ("Offbeat Kick",       "X..x..x...x..x..", BB, H8),
            P ("Two-Bar Push",       "X.x...x.X.x...x.X.x...x.X...x.x.", BB + BB, H8 + H8),
        },
        {
            D ("Jett", "Fast and tight. Pushes ahead of the beat, rides when loud, fast snare fills.",
               [] (Drummer& d) {
                   d.ghostiness = 0.2f; d.tightness = 0.92f; d.kickLate = -0.004f; d.snareLate = -0.006f;
                   d.accent = 0.6f; d.busyKick = 0.4f; d.kickDoubles = 0.3f; d.hat16 = 0.1f;
                   d.loudTime = LoudTime::Ride; d.hatFoot = 0.5f; d.crashHappy = 0.7f;
                   d.toms = 0.6f; d.rolls = 0.6f; d.unison = 0.2f; d.blast = 0.25f; d.kickInFills = 0.6f;
               },
               {
                   P ("Crash Skank",               "X...X...X...X...", "..X...X...X...X.", HQ, TV::Crash),
                   P ("Kick 8ths Push",            "X.x.X.x.X.x.X.x.", BB, H8),
                   P ("Tight Verse",               "X.....x.X.....x.", BB, "x.x.x.x.x.x.x.x."),
                   P ("Gallop Kick",               "X.xxX...X.xxX...", BB, H8),
                   P ("Skate Punk Drive (2 bars)", "X.x...x.X.x...x.X.x...x.X..x..x.", BB + "....X.......X.x.", H8 + H8, TV::HatOpen),
                   P ("Double-Time Skank (2 bars)","X...X...X...X...X...X...X.x.X...", "..X...X...X...X...X...X...X..XX.", HQ + HQ, TV::Ride),
                   P ("Chorus Crash Anthem",       "X.x...x.X.x.x...", BB, HQ, TV::Crash),
                   P ("Pre-Chorus Gallop",         "X.xxX.x.X.xxX.x.", "....X.......X.x.", H8, TV::HatOpen),
               }),
            D ("Kai", "Busy and flashy. Snare drags, 16th hats, flams and long snare rolls.",
               [] (Drummer& d) {
                   d.ghostiness = 0.55f; d.tightness = 0.8f; d.accent = 0.7f; d.busyKick = 0.6f; d.kickDoubles = 0.4f;
                   d.hat16 = 0.4f; d.openHat = 0.2f; d.hatFoot = 0.6f; d.crashHappy = 0.6f;
                   d.toms = 0.5f; d.rolls = 1.0f; d.triplets = 0.4f; d.kickInFills = 0.7f;
               },
               {
                   P ("Snare Drag Groove",        "X.....x.X.x.....", "...oX..o...oX.o.", H8),
                   P ("Ghosty 16ths",             "X..x..x...x.....", "..o.X.o..o..X.oo", H16),
                   P ("Two-Step Roll",            "X.x...x.X.x...x.", "....X.......X.xx", H8),
                   P ("Tom Verse",                "X.......X.x.....", BB, "", TV::None, "..h...h...m...f."),
                   P ("Pop-Punk Verse (2 bars)",  "X..x..x...x.....X..x..x.X..x..x.", "..o.X..o....X.oo..o.X..o....X.x.", H16 + H16),
                   P ("Tom-Driven Verse (2 bars)","X.....x.X.......X.....x.X.x.....", BB + "....X.......X..o", "", TV::None, "h.m.f.h.h.m.f.F."),
                   P ("Ride Bell Chorus",         "X.x...x.X..x..x.", "....X..o....X..o", "b.x.b.x.b.x.b.x.", TV::Ride),
                   P ("Half-Time Pop Breakdown",  "X..x....x..x..x.", "........X..o..oo", H8, TV::HatOpen),
               }),
        }));

    // ======================================================================= Alt Rock
    lib.push_back (makeStyle ("Alt Rock",
        {
            P ("Disco Chorus",      "X...X...X...X...", BB, "X.O.X.O.X.O.X.O."),
            P ("Syncopated 16ths",  "X..x..x...x...+.", "....X..o....X...", H16),
            P ("Stop-Start Verse",  "X.......+.x.....", BB, "X.x.x.x.X.x.x.x."),
            P ("Floor Tom Verse",   "X.....x.X.......", "....c.......c...", H8, TV::FloorTom),
            P ("Half-Time Anthem",  "X.....x...x.....", HT, HQ, TV::Crash),
            P ("Linear Groove",     "X..x....x..x....", "....X.o.....X.o.", H8),
            P ("Ride Push",         "X.x...x...x.....", BB, H8, TV::Ride),
            P ("Two-Bar Answer",    "X.....x...x.....X.....x.X.x.+...", BB + BB, H8 + "X.x.X.x.X.x.X.O."),
        },
        {
            D ("Tess", "Precise and syncopated. Tasteful ghost notes, 16th hats, a little swing, linear fills.",
               [] (Drummer& d) {
                   d.ghostiness = 0.75f; d.tightness = 0.88f; d.snareLate = 0.003f; d.swing = 0.1f; d.accent = 0.75f;
                   d.busyKick = 0.4f; d.kickDoubles = 0.3f; d.hat16 = 0.5f; d.openHat = 0.2f; d.hatFoot = 0.6f;
                   d.crashHappy = 0.45f; d.toms = 0.5f; d.rolls = 0.5f; d.triplets = 0.35f; d.kickInFills = 0.5f;
               },
               {
                   P ("Off-Grid Kick",            "X..x..x...x..x..", BB, H16),
                   P ("Ghost Pocket",             "X.....x...x..x..", "..o.X..o.o..X...", H8),
                   P ("Disco Ride Bell",          "X...X...X...X...", BB, "x.b.x.b.x.b.x.b.", TV::Ride),
                   P ("Broken Hats",              "X......x..x.....", BB, "X.xxX.x.X.xxX.x."),
                   P ("Indie Disco (2 bars)",     "X...X...X...X...X...X...X..xX...", "....X..o....X.......X..o....X..o", "X.O.X.O.X.O.X.O.X.O.X.O.X.O.X.O."),
                   P ("Broken 16th Pocket",       "X..x....x...x...", "..o.X.o..o..X..o", "X.x.XoxoX.x.Xoxo"),
                   P ("Cross-Stick Syncopation",  "X..x..x...x.....", "....c..o....c..o", H16),
                   P ("Ride Syncopation (2 bars)","X.....x...x..x..X..x....x.x.....", "....X..o....X.......X..o....X.o.", "X.x.b.x.X.x.b.x.X.x.b.x.X.x.b.O.", TV::Ride),
               }),
            D ("Leo", "Big and dynamic. Huge accents, crash wash when loud, tom-heavy builds and unison hits.",
               [] (Drummer& d) {
                   d.ghostiness = 0.4f; d.tightness = 0.6f; d.snareLate = 0.008f; d.hatLate = 0.003f; d.accent = 1.0f;
                   d.dynamicsBias = 0.1f; d.busyKick = 0.3f; d.openHat = 0.3f; d.loudTime = LoudTime::Crash;
                   d.hatFoot = 0.5f; d.crashHappy = 0.7f; d.toms = 0.9f; d.rolls = 0.4f; d.unison = 0.6f;
                   d.kickRoll = 0.3f; d.kickInFills = 0.7f;
               },
               {
                   P ("Tribal Toms",                   "X.....X...X.....", BB, "", TV::None, "F..h..m.F..h..m."),
                   P ("Big Accent",                    "X.x.....X.x.....", BB, HQ, TV::Crash),
                   P ("Anthem Floor",                  "X...X...X...X...", BB, H8, TV::FloorTom),
                   P ("Snare Build 8ths",              "X...X...X...X...", "x.x.x.x.x.x.x.x.", "", TV::None),
                   P ("Stadium Tom Anthem (2 bars)",   "X.x...X.X.......X.x...X.X.x.....", BB + "....X.......X.x.", "", TV::None, "F.f.m.f.F.f.h.F."),
                   P ("Explosive Crash Chorus (2 bars)","X.x...+.X.x.....X.x...+.X..x..x.", BB + "....X.......X.x.", HQ + HQ, TV::Crash),
                   P ("Half-Time Giant",               "X..x....X...x.x.", HT, HQ, TV::Crash),
                   P ("Ride Bell Stomp",               "X...X...X.x.X...", BB, "b.x.b.x.b.x.b.x.", TV::Ride),
               }),
        }));

    // ======================================================================= Rock Ballad
    lib.push_back (makeStyle ("Rock Ballad",
        {
            P ("Power Ballad",      "X.......X.x.....", BB, H8),
            P ("Cross-Stick Verse", "X.......+.x.....", "....c.......c...", "x.o.x.o.x.o.x.o."),
            P ("Sixteenth Hats",    "X.......X.+.....", BB, H16),
            P ("Ride Chorus",       "X.....x.X.x.....", BB, H8, TV::Ride),
            P ("Half-Time Lift",    "X.........x.....", HT, H8),
            P ("Floor Tom Build",   "X.......X.......", BB, H8, TV::FloorTom),
        },
        {
            D ("Graham", "Laid back and smooth. Swung and behind the beat, rides when loud, rolling tom fills.",
               [] (Drummer& d) {
                   d.ghostiness = 0.3f; d.tightness = 0.6f; d.kickLate = 0.004f; d.snareLate = 0.015f; d.hatLate = 0.006f;
                   d.swing = 0.3f; d.accent = 0.6f; d.busyKick = 0.0f; d.loudTime = LoudTime::Ride; d.hatFoot = 0.5f;
                   d.crashHappy = 0.5f; d.toms = 0.8f; d.rolls = 0.3f; d.triplets = 0.35f; d.kickInFills = 0.4f;
               },
               {
                   P ("Slow Burn",               "X.........x.....", BB, "x.o.x.o.x.o.x.o."),
                   P ("Ride Swell",              "X.......X.......", BB, "b.x.x.x.b.x.x.x.", TV::Ride),
                   P ("Cross-Stick 16ths",       "X.......+.x.....", "....c.......c...", H16),
                   P ("Half-Time Big",           "X.........x...+.", HT, HQ, TV::Crash),
                   P ("Slow Chorus Swell (2 bars)","X.......X.x.....X.....x.X.x..x..", BB + "....X..o....X..o", H8 + "X.x.X.x.X.x.b.x.", TV::Ride),
                   P ("Brushy Hat Pocket",       "X.......+.x.....", "....X..o....X...", "x.o.x.o.x.o.x.O."),
                   P ("Ballad Tom Bridge",       "X.......X.x.....", HT, "", TV::None, "f.f.m.f.F.f.m.h."),
                   P ("Big Outro Wash (2 bars)", "X.x.....X.x.....X.x...x.X.x..x..", BB + "....X.......X.x.", HQ + HQ, TV::Crash),
               }),
            D ("Holly", "Gentle touch. Plays softer, cross-stick and ghost notes, builds with snare rolls.",
               [] (Drummer& d) {
                   d.ghostiness = 0.55f; d.tightness = 0.78f; d.snareLate = 0.006f; d.accent = 0.7f; d.dynamicsBias = -0.1f;
                   d.busyKick = 0.1f; d.hat16 = 0.2f; d.loudTime = LoudTime::OpenHats; d.hatFoot = 0.6f;
                   d.crashHappy = 0.35f; d.toms = 0.4f; d.rolls = 0.95f; d.kickInFills = 0.3f;
               },
               {
                   P ("Soft Cross-Stick",        "X.......X.......", "....c..o....c..o", "x.o.x.o.x.o.x.o."),
                   P ("Rolling Snare",           "X.......X.x.....", "....X......oX.oo", H8),
                   P ("Ride Verse",              "X.....x.X.......", "....c.......c...", H8, TV::Ride),
                   P ("Gentle 16ths",            "X.......X.+.....", BB, H16),
                   P ("Whisper Verse (2 bars)",  "X.......X.......X.......+.x.....", "....c..o....c.......c..o....c..o", H16 + H16),
                   P ("Open Hat Chorus Lift",    "X.......X.x.....", "....X..o....X..o", "X.x.X.x.X.x.X.O."),
                   P ("Snare Pulse Build",       "X...X...X...X...", "x.o.X.o.x.o.X.oo", H8, TV::Ride),
                   P ("Half-Time Ghost Ballad",  "X.........x..x..", "..o.....X..o..oo", H8),
               }),
        }));

    // ======================================================================= Black Metal
    lib.push_back (makeStyle ("Black Metal",
        {
            S ("Blast Beat",          BLK, BLS, "X.x.x.x.x.x.x.x.", TV::Ride),
            S ("Hammer Blast",        "X.x.X.x.X.x.X.x.", "x.x.x.x.x.x.x.x.", "X.x.X.x.X.x.X.x.", TV::Crash),
            P ("Skank Beat",          "X...X...X...X...", "..X...X...X...X.", H8, TV::Ride),
            S ("Double Bass 16ths",   K16, BB, HQ, TV::Crash),
            S ("Gallop",              "X.xxX.xxX.xxX.xx", BB, H8, TV::Ride),
            P ("Doom Half-Time",      "X.........x.....", HT, HQ, TV::Crash),
        },
        {
            D ("Haldor", "Old-school (early-90s Norway/Sweden). Raw, slightly loose blasts, skank and d-beats, "
                         "crash-heavy, snare-roll fills.",
               [] (Drummer& d) {
                   d.ghostiness = 0.1f; d.tightness = 0.45f; d.snareLate = 0.004f; d.accent = 0.6f;
                   d.busyKick = 0.2f; d.loudTime = LoudTime::Crash; d.hatFoot = 0.2f; d.crashHappy = 0.9f;
                   d.toms = 0.5f; d.rolls = 0.9f; d.unison = 0.3f; d.blast = 0.6f; d.kickInFills = 0.3f;
               },
               {
                   P ("Thrash Skank (crash)","X...X...X...X...", "..X...X...X...X.", HQ, TV::Crash),
                   P ("D-Beat",              "X.x...x.X.x...x.", BB, H8, TV::Ride),
                   P ("Raw Punk Beat",       "X.x.X.x.X.x.X.x.", BB, H8, TV::HatOpen),
                   S ("Hi-Hat Blast",        BLK, BLS, "X.x.x.x.x.x.x.x."),
                   S ("Melodic Double Bass", K16, BB, H8, TV::Ride),
                   P ("Cold Half-Time",      "X.x.......x.....", HT, H8, TV::Ride),
                   S ("Blast / Skank (2 bars)",    BLK + "X...X...X...X...", BLS + "..X...X...X...X.",
                      "X.x.x.x.x.x.x.x.X...X...X...X...", TV::Ride),
                   P ("Raw D-Beat Assault (2 bars)","X..x..x.X..x..x.X..x..x.X.x.x.x.", BB + "....X.......X.x.", H8 + HQ, TV::Crash),
                   S ("Skeletal Blast (ride)",     BLK, BLS, "X.x.X.x.X.x.X.x.", TV::Ride),
                   P ("Frostbitten Doom",          "X.......x...x...", HT, HQ, TV::Crash),
               }),
            D ("Mira", "Modern (atmospheric / melodic). Very tight, ride-bell accents, rolling double bass, "
                       "tom runs with kicks under them.",
               [] (Drummer& d) {
                   d.ghostiness = 0.5f; d.tightness = 0.93f; d.accent = 0.85f; d.busyKick = 0.6f; d.kickDoubles = 0.5f;
                   d.loudTime = LoudTime::Ride; d.hatFoot = 0.8f; d.crashHappy = 0.6f;
                   d.toms = 0.9f; d.rolls = 0.4f; d.triplets = 0.6f; d.kickRoll = 0.9f; d.blast = 0.4f; d.kickInFills = 0.9f;
               },
               {
                   S ("Hypnotic Blast (bell)", BLK, BLS, "b.x.b.x.b.x.b.x.", TV::Ride),
                   S ("Rolling Double Bass",   K16, "....X..o....X..o", "b...b...b...b...", TV::Ride),
                   S ("Fast Ride Groove",      "X.xxX.x.X.xxX.x.", BB, "b.x.b.x.b.x.b.x.", TV::Ride),
                   S ("Bomb Blast",            K16, "x.x.x.x.x.x.x.x.", "X.x.X.x.X.x.X.x.", TV::Crash),
                   S ("Tom Trance",            K16, BB, "", TV::None, "..h...m...h...f."),
                   S ("Half-Time Epic",        "X.x.x.x.x.x.x.x.", HT, HQ, TV::Crash),
                   P ("Skank Bell",                 "X...X...X...X...", "..X...X...X...X.", "b.x.b.x.b.x.b.x.", TV::Ride),
                   S ("Atmospheric Blast (2 bars)", BLK + K16, BLS + BB, "b.x.b.x.b.x.b.x.b...b...b...b...", TV::Ride),
                   S ("Gallop Bell Chorus",         "X.xxX.xxX.xxX.xx", BB, "b.x.b.x.b.x.b.x.", TV::Ride),
                   S ("Melodic Tom Breakdown",      K16, HT, "", TV::None, "h...m...f...F.f."),
               }),
        }));

    return lib;
}
} // namespace

const std::vector<Style>& library()
{
    static const std::vector<Style> lib = buildLibrary();
    return lib;
}

const Style& getStyle (int styleIndex)
{
    const auto& lib = library();
    return lib[(size_t) std::clamp (styleIndex, 0, (int) lib.size() - 1)];
}

const Drummer& getDrummer (int styleIndex, int drummerIndex)
{
    const auto& s = getStyle (styleIndex);
    return s.drummers[(size_t) std::clamp (drummerIndex, 0, (int) s.drummers.size() - 1)];
}

const PatternTemplate& getPattern (int styleIndex, int drummerIndex, int patternIndex)
{
    const auto& d = getDrummer (styleIndex, drummerIndex);
    return d.patterns[(size_t) std::clamp (patternIndex, 0, (int) d.patterns.size() - 1)];
}

void patternToSequencer (int styleIndex, int drummerIndex, int patternIndex,
                         unsigned short& kickMask, unsigned short& snareMask)
{
    const auto& p = getPattern (styleIndex, drummerIndex, patternIndex);
    kickMask = 0;
    snareMask = 0;
    for (int i = 0; i < 16; ++i)
    {
        const char k = i < (int) p.kick.size() ? p.kick[(size_t) i] : '.';
        const char s = i < (int) p.snare.size() ? p.snare[(size_t) i] : '.';
        if (k == 'X' || k == 'x')
            kickMask |= (unsigned short) (1u << i);
        if (s == 'X' || s == 'x' || s == 'c')
            snareMask |= (unsigned short) (1u << i);
    }
}

std::string validateLibrary()
{
    std::string problems;
    for (const auto& s : library())
    {
        if (s.drummers.empty())
            problems += s.name + ": needs drummers\n";

        for (const auto& d : s.drummers)
        {
            if ((int) d.patterns.size() <= s.sharedPatternCount)
                problems += s.name + " / " + d.name + ": needs signature patterns\n";

            for (const auto& p : d.patterns)
            {
                const size_t len = (size_t) p.bars * 16;
                auto check = [&] (const std::string& lane, const char* laneName)
                {
                    if (! lane.empty() && lane.size() != len)
                        problems += s.name + " / " + d.name + " / " + p.name + ": " + laneName + " lane has "
                                  + std::to_string (lane.size()) + " steps, expected " + std::to_string (len) + "\n";
                };
                if (p.bars < 1 || p.bars > 2 || p.kick.size() % 16 != 0)
                    problems += s.name + " / " + p.name + ": bad bar count\n";
                check (p.kick, "kick");
                check (p.snare, "snare");
                check (p.time, "time");
                if (! p.toms.empty() && p.toms.size() != 16)
                    problems += s.name + " / " + p.name + ": toms lane must be 16 steps\n";
            }
        }
    }
    return problems;
}

} // namespace rd
