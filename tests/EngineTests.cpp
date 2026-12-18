// Engine tests. No JUCE needed: builds as a plain console program.
// Run with "--print" to see drum grids of a few patterns.

#include "../Source/engine/Engine.h"
#include "../Source/engine/Generator.h"
#include "../Source/engine/Library.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace rd;

static int failures = 0;
#define CHECK(cond, msg)                                                         \
    do {                                                                         \
        if (! (cond)) {                                                          \
            ++failures;                                                          \
            std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, std::string (msg).c_str()); \
        }                                                                        \
    } while (0)

// ---------------------------------------------------------------------------
static std::vector<Hit> bar (const PartSettings& p, int barInPart, const ManualFill* fThis = nullptr,
                             const ManualFill* fPrev = nullptr, double barLen = 4.0)
{
    BarRequest r;
    r.part = &p;
    r.barInPart = barInPart;
    r.absoluteBar = barInPart + 10;
    r.barLength = barLen;
    r.fillThisBar = fThis;
    r.fillPreviousBar = fPrev;
    std::vector<Hit> hits;
    generateBar (r, hits);
    return hits;
}

static int countVoice (const std::vector<Hit>& hits, int voice, double from = 0, double to = 1e9)
{
    int n = 0;
    for (auto& h : hits)
        if (h.voice == voice && h.beat >= from - 0.05 && h.beat < to)
            ++n;
    return n;
}

static void printGrid (const char* title, const std::vector<Hit>& hits)
{
    std::printf ("\n%s\n", title);
    std::printf ("              1...2...3...4...\n");
    for (int v = 0; v < NumVoices; ++v)
    {
        std::string row (16, '.');
        bool any = false;
        for (auto& h : hits)
        {
            if (h.voice != v)
                continue;
            int step = (int) std::lround (h.beat * 4.0);
            if (step < 0 || step > 15)
                continue;
            char c = h.velocity > 0.8f ? 'X' : (h.velocity > 0.45f ? 'x' : 'o');
            row[(size_t) step] = c;
            any = true;
        }
        if (any)
            std::printf ("%-13s %s\n", voiceName (v), row.c_str());
    }
}

// ---------------------------------------------------------------------------
static void testLibrary()
{
    const std::string problems = validateLibrary();
    CHECK (problems.empty(), "library problems:\n" + problems);
    CHECK (library().size() >= 5, "expected at least 5 styles");
}

static void testAllCombinations()
{
    int combos = 0;
    for (int s = 0; s < (int) library().size(); ++s)
        for (int d = 0; d < (int) library()[(size_t) s].drummers.size(); ++d)
            for (int pt = 0; pt < (int) library()[(size_t) s].drummers[(size_t) d].patterns.size(); ++pt)
                for (int tm = 0; tm < (int) TimeMode::Count; ++tm)
                    for (int fe = 0; fe < (int) Feel::Count; ++fe)
                    {
                        PartSettings p;
                        p.style = s; p.drummer = d; p.pattern = pt;
                        p.timeMode = (TimeMode) tm; p.feel = (Feel) fe;
                        p.complexity = (float) ((combos * 37) % 100) / 100.0f;
                        p.humanize = (float) ((combos * 53) % 100) / 100.0f;
                        p.dynamics = (float) ((combos * 71) % 100) / 100.0f;
                        p.fillEvery = (FillEvery) (combos % (int) FillEvery::Count);
                        p.fillStart = (FillStart) (combos % (int) FillStart::Count);
                        p.fillIntensity = (float) ((combos * 13) % 100) / 100.0f;
                        p.fillComplexity = (float) ((combos * 29) % 100) / 100.0f;
                        p.seqEnabled = (combos % 7) == 0;
                        p.seed = (uint32_t) (combos % 5) + 1;
                        for (double barLen : { 4.0, 3.0 })
                            for (int b = 0; b < 9; ++b)
                            {
                                auto hits = bar (p, b, nullptr, nullptr, barLen);
                                auto again = bar (p, b, nullptr, nullptr, barLen);
                                CHECK (hits.size() == again.size(), "not deterministic");
                                double last = -1;
                                for (size_t i = 0; i < hits.size(); ++i)
                                {
                                    const auto& h = hits[i];
                                    CHECK (h.beat >= 0 && h.beat < barLen, "hit outside bar");
                                    CHECK (h.beat >= last, "hits not sorted");
                                    CHECK (h.velocity > 0 && h.velocity <= 1, "bad velocity");
                                    CHECK (h.voice >= 0 && h.voice < NumVoices, "bad voice");
                                    CHECK (! std::isnan (h.beat), "nan");
                                    if (i < again.size())
                                        CHECK (h.beat == again[i].beat && h.voice == again[i].voice, "not deterministic");
                                    last = h.beat;
                                }
                                if (barLen == 4.0)
                                    CHECK (! hits.empty(), "empty bar");
                            }
                        ++combos;
                    }
    std::printf ("checked %d setting combinations\n", combos);
}

static void testGrooveBasics()
{
    PartSettings p; // Straight Rock / Mason / Basic Rock
    p.complexity = 0.0f;
    p.humanize = 0.0f;
    p.fillEvery = FillEvery::Off;
    p.crashOnStart = false;

    auto hits = bar (p, 1);
    CHECK (countVoice (hits, Snare, 0.9, 1.1) == 1, "snare on beat 2");
    CHECK (countVoice (hits, Snare, 2.9, 3.1) == 1, "snare on beat 4");
    CHECK (countVoice (hits, Kick, -0.1, 0.1) == 1, "kick on beat 1");
    CHECK (countVoice (hits, HatClosed) == 8, "8 hats");

    p.feel = Feel::Half;
    hits = bar (p, 0);
    CHECK (countVoice (hits, Snare, 1.9, 2.1) == 1, "half-time snare on 3");
    CHECK (countVoice (hits, Snare, 0.9, 1.1) == 0, "half-time: no snare on 2");

    p.feel = Feel::Double;
    hits = bar (p, 0);
    CHECK (countVoice (hits, Snare) == 4, "double-time: 4 snares");

    p.feel = Feel::Normal;
    p.backbeat = Backbeat::CrossStick;
    hits = bar (p, 0);
    CHECK (countVoice (hits, CrossStick) == 2 && countVoice (hits, Snare) == 0, "cross-stick backbeat");

    p.backbeat = Backbeat::Snare;
    p.timeMode = TimeMode::Ride8;
    hits = bar (p, 0);
    CHECK (countVoice (hits, Ride) == 8 && countVoice (hits, HatClosed) == 0, "ride mode");

    // Floor-tom pattern plays the floor tom when the hat setting is "as written"
    PartSettings ft;
    ft.pattern = 6; // Straight Rock / Floor Tom Verse
    ft.humanize = 0.0f;
    ft.crashOnStart = false;
    CHECK (library()[0].drummers[0].patterns[6].name == "Floor Tom Verse", "pattern index");
    hits = bar (ft, 1);
    CHECK (countVoice (hits, TomFloor) == 8, "floor tom verse plays floor tom");

    // Tom groove keeps its toms in half-time too
    PartSettings tg;
    tg.style = 1;
    tg.pattern = 6; // Grunge / Tom Groove
    tg.feel = Feel::Half;
    tg.fillEvery = FillEvery::Off;
    CHECK (library()[1].drummers[0].patterns[6].name == "Tom Groove", "pattern index");
    hits = bar (tg, 1);
    CHECK (countVoice (hits, TomMid) + countVoice (hits, TomHigh) >= 2, "tom groove toms in half-time");

    p.timeMode = TimeMode::Auto;
    p.seqEnabled = true;
    p.seqKick = 0x1111; // every beat
    p.seqSnare = 0x0000;
    hits = bar (p, 0);
    CHECK (countVoice (hits, Kick) == 4 && countVoice (hits, Snare) == 0, "sequencer replaces kick/snare");
}

static std::string barKey (const std::vector<Hit>& hits)
{
    std::string k;
    for (auto& h : hits)
        k += std::to_string (h.voice) + "@" + std::to_string ((int) std::lround (h.beat * 4.0)) + " ";
    return k;
}

static void testVariationsAndDrummers()
{
    // Every variation must sound different from the pattern as written (in a 4-bar phrase)
    for (int s = 0; s < (int) library().size(); ++s)
    {
        PartSettings p;
        p.style = s;
        p.humanize = 0.0f;
        p.fillEvery = FillEvery::Off;
        p.crashOnStart = false;
        for (int pt = 0; pt < (int) library()[(size_t) s].drummers[0].patterns.size(); ++pt)
        {
            p.pattern = pt;
            p.seed = 1;
            std::string written;
            for (int b = 0; b < 4; ++b)
                written += barKey (bar (p, b)) + "|";
            int same = 0;
            for (uint32_t v = 2; v <= 9; ++v)
            {
                p.seed = v;
                std::string var;
                for (int b = 0; b < 4; ++b)
                    var += barKey (bar (p, b)) + "|";
                same += var == written;
            }
            CHECK (same <= 1, library()[(size_t) s].name + " pattern " + std::to_string (pt) + ": variations sound the same ("
                              + std::to_string (same) + " of 8)");
        }
    }

    // Blasts keep every kick whatever the variation
    PartSettings bm;
    bm.style = 5;
    bm.pattern = 0;
    bm.fillEvery = FillEvery::Off;
    bm.crashOnStart = false;
    bm.complexity = 0.0f;
    CHECK (library()[5].name == "Black Metal", "black metal style index");
    for (uint32_t v = 1; v <= 6; ++v)
    {
        bm.seed = v;
        auto hits = bar (bm, 1);
        CHECK (countVoice (hits, Kick) == 8, "blast keeps 8 kicks (variation " + std::to_string (v) + ")");
        CHECK (countVoice (hits, Snare) == 8, "blast keeps 8 snares");
    }

    // Two drummers of a style playing the same pattern should not be identical
    for (int s = 0; s < (int) library().size(); ++s)
    {
        PartSettings a;
        a.style = s;
        a.dynamics = 0.85f;
        a.complexity = 0.6f;
        a.fillEvery = FillEvery::Bars2;
        PartSettings b = a;
        b.drummer = 1;
        std::string ka, kb;
        for (int i = 0; i < 4; ++i)
        {
            ka += barKey (bar (a, i));
            kb += barKey (bar (b, i));
        }
        CHECK (ka != kb, library()[(size_t) s].name + ": drummers play identically");
    }

    // Loud Parts: Ruby opens the hats, Mason stays on closed hats
    PartSettings loud;
    loud.dynamics = 0.9f;
    loud.fillEvery = FillEvery::Off;
    loud.crashOnStart = false;
    loud.drummer = 1;
    CHECK (countVoice (bar (loud, 1), HatOpen) >= 6, "Ruby opens the hats when loud");
    loud.drummer = 0;
    CHECK (countVoice (bar (loud, 1), HatClosed) >= 6, "Mason stays on closed hats");
}

static void testKitPieces()
{
    PartSettings p;
    p.fillEvery = FillEvery::Bars2;
    p.fillIntensity = 0.9f;

    p.pieces = PieceHats; // hats-only intro
    for (int b = 0; b < 4; ++b)
        for (auto& h : bar (p, b))
            CHECK (pieceForVoice (h.voice) == PieceHats, "hats only plays only hats");

    p.pieces = (uint8_t) (0x1F & ~PieceCymbals);
    p.timeMode = TimeMode::CrashQuarters;
    for (int b = 0; b < 4; ++b)
        CHECK (countVoice (bar (p, b), Crash) == 0 && countVoice (bar (p, b), Ride) == 0, "no cymbals");

    // Toms off: fills move to the snare, nothing on the toms
    p = PartSettings();
    p.fillEvery = FillEvery::Bars2;
    p.fillStart = FillStart::Beat3;
    p.fillIntensity = 0.9f;
    p.pieces = (uint8_t) (0x1F & ~PieceToms);
    int snareInFill = 0;
    for (int b = 1; b < 16; b += 2)
    {
        auto hits = bar (p, b);
        CHECK (countVoice (hits, TomHigh) + countVoice (hits, TomMid) + countVoice (hits, TomFloor) == 0, "no toms");
        snareInFill += countVoice (hits, Snare, 2.0);
    }
    CHECK (snareInFill > 8, "fills still happen on the snare");

    CHECK (toMidiVelocity (0.0f, 40, 120) == 40 && toMidiVelocity (1.0f, 40, 120) == 120, "velocity range");
    CHECK (toMidiVelocity (0.5f, 1, 127) == 64, "velocity middle");
}

static void testHumanDynamics()
{
    PartSettings p; // Straight Rock / Mason / Basic Rock
    p.complexity = 0.6f;
    p.humanize = 0.0f;
    p.fillEvery = FillEvery::Off;
    p.crashOnStart = false;

    auto avgVoice = [] (const std::vector<Hit>& hits, int voice, float minVel = 0.0f)
    {
        float sum = 0.0f;
        int n = 0;
        for (const auto& h : hits)
            if (h.voice == voice && h.velocity >= minVel)
            {
                sum += h.velocity;
                ++n;
            }
        return n > 0 ? sum / (float) n : 0.0f;
    };

    p.dynamics = 0.30f;
    auto softBar = bar (p, 1);
    p.dynamics = 0.85f;
    auto loudBar = bar (p, 1);
    p.dynamics = 1.00f;
    auto slamBar = bar (p, 1);

    const float kickSoft = avgVoice (softBar, Kick);
    const float kickLoud = avgVoice (loudBar, Kick);
    const float kickSlam = avgVoice (slamBar, Kick);
    const float snareLoud = avgVoice (loudBar, Snare, 0.5f);
    const float snareSlam = avgVoice (slamBar, Snare, 0.5f);
    const float hatLoud = avgVoice (loudBar, HatClosed);

    CHECK (kickLoud > kickSoft + 0.15f, "kick responds strongly to dynamics");
    CHECK (kickSlam > kickLoud, "dynamics past 85% still pushes kick harder");
    CHECK (snareSlam >= snareLoud, "dynamics past 85% keeps pushing snare");
    CHECK (kickLoud >= 0.85f, "kick is punchy at 85% dynamics");
    CHECK (snareLoud >= 0.90f, "snare backbeat is punchy at 85% dynamics");
    CHECK (snareLoud > hatLoud + 0.20f, "snare sits clearly above closed hats");
    CHECK (kickLoud > hatLoud + 0.15f, "kick sits clearly above closed hats");

    // Ghost notes stay genuinely quiet even at 100% dynamics
    for (const auto& h : slamBar)
        if (h.voice == Snare && ! (std::abs (h.beat - 1.0) < 0.05 || std::abs (h.beat - 3.0) < 0.05))
            CHECK (h.velocity < 0.42f, "snare ghost notes stay quiet");

    // Backbeat snare velocity stays consistent across bars (never drops into weak velocity layers)
    {
        PartSettings sc;
        sc.dynamics = 0.65f;
        sc.humanize = 0.6f;
        sc.fillEvery = FillEvery::Off;
        sc.crashOnStart = false;
        float lo = 1.0f, hi = 0.0f;
        for (int b = 0; b < 8; ++b)
            for (const auto& h : bar (sc, b))
                if (h.voice == Snare && (std::abs (h.beat - 1.0) < 0.08 || std::abs (h.beat - 3.0) < 0.08))
                {
                    lo = std::min (lo, h.velocity);
                    hi = std::max (hi, h.velocity);
                }
        CHECK (hi - lo <= 0.08f, "backbeat snare velocity stays tightly consistent across bars");
    }

    // Chorus open hi-hats stay controlled well underneath the snare backbeat
    {
        PartSettings ch;
        ch.dynamics = 0.85f;
        ch.timeMode = TimeMode::HatOpen8;
        ch.humanize = 0.0f;
        ch.fillEvery = FillEvery::Off;
        ch.crashOnStart = false;
        auto cb = bar (ch, 1);
        const float chSnare = avgVoice (cb, Snare, 0.5f);
        const float chOpenHat = avgVoice (cb, HatOpen);
        CHECK (chOpenHat <= 0.62f, "chorus open hi-hats stay controlled");
        CHECK (chSnare - chOpenHat >= 0.30f, "chorus snare sits well above open hi-hats");
    }
}

static void testFillsAndCrashes()
{
    PartSettings p;
    p.humanize = 0.0f;
    p.fillEvery = FillEvery::Bars4;
    p.fillStart = FillStart::Beat4;
    p.fillIntensity = 0.8f;
    p.lengthBars = 8;

    auto b0 = bar (p, 0);
    CHECK (countVoice (b0, Crash, 0, 0.05) == 1, "crash at Part start");

    auto b3 = bar (p, 3);
    CHECK (countVoice (b3, HatClosed, 3.0) == 0, "no hats during the fill");
    int fillNotes = 0;
    for (auto& h : b3)
        if (h.beat >= 2.95 && (h.voice == Snare || h.voice == TomHigh || h.voice == TomMid || h.voice == TomFloor))
            ++fillNotes;
    CHECK (fillNotes >= 3, "fill has notes on beat 4");

    auto b4 = bar (p, 4);
    CHECK (countVoice (b4, Crash, 0, 0.05) == 1, "crash after fill");

    auto b7 = bar (p, 7); // end of Part: bigger fill starting on beat 3
    int early = 0;
    for (auto& h : b7)
        if (h.beat >= 1.95 && h.beat < 3.0 && (h.voice == Snare || h.voice >= TomHigh))
            ++early;
    CHECK (early >= 2, "end-of-Part fill starts earlier");

    p.fillEvery = FillEvery::Off;
    auto b3off = bar (p, 3);
    CHECK (countVoice (b3off, HatClosed, 3.0) > 0, "fills off keeps time going");

    // Manual fill from a clip: beat 3 to the bar line
    ManualFill mf;
    mf.valid = true; mf.bar = 12; mf.start = 2.0; mf.end = 4.0; mf.intensity = 1.0f;
    auto bm = bar (p, 2, &mf);
    CHECK (countVoice (bm, HatClosed, 2.0) == 0, "manual fill replaces hats");
    auto after = bar (p, 3, nullptr, &mf);
    CHECK (countVoice (after, Crash, 0, 0.05) == 1, "crash after manual fill");
}

// ---------------------------------------------------------------------------
// Engine simulation

struct Note { long long sample; int note; int vel; };

static std::vector<Note> runEngine (int blockSize, bool withFillNote, bool audition = false, double bpm = 120.0)
{
    const double sr = 48000.0;
    Engine engine;
    engine.prepare (sr);

    std::array<PartSettings, kNumParts> parts {};
    parts[1].fillEvery = FillEvery::Bars4;
    parts[1].humanize = 0.5f;
    parts[2].style = 1;
    parts[2].pattern = 3;
    parts[2].timeMode = TimeMode::HatOpen8;
    engine.setParts (parts, 1);
    engine.setAudition (audition, 2);

    const double samplesPerBeat = sr * 60.0 / bpm;
    const long long barSamples = (long long) std::llround (samplesPerBeat * 4.0);

    // Clip events: Part 2 (note 1) for bars 0-3, Part 3 (note 2) for bars 4-5, silence after
    std::vector<std::pair<long long, Engine::InEvent>> clip;
    if (! audition)
    {
        clip.push_back ({ 0, { 0, 1, 100, true } });
        clip.push_back ({ 4 * barSamples, { 0, 1, 0, false } });
        clip.push_back ({ 4 * barSamples, { 0, 2, 100, true } });
        clip.push_back ({ 6 * barSamples, { 0, 2, 0, false } });
    }
    if (withFillNote)
    {
        clip.push_back ({ barSamples + 2 * (long long) samplesPerBeat, { 0, kFillNote, 127, true } });
        clip.push_back ({ 2 * barSamples, { 0, kFillNote, 0, false } });
    }
    clip.push_back ({ 7 * barSamples + 100, { 0, 60, 90, true } }); // pass-through

    std::vector<Note> result;
    std::vector<Engine::InEvent> in;
    std::vector<Engine::OutEvent> out;
    const long long total = 8 * barSamples;

    for (long long pos = 0; pos < total; pos += blockSize)
    {
        in.clear();
        for (auto& c : clip)
            if (c.first >= pos && c.first < pos + blockSize)
            {
                auto e = c.second;
                e.sample = (int) (c.first - pos);
                in.push_back (e);
            }

        Engine::HostInfo h;
        h.playing = true;
        h.bpm = bpm;
        h.ppq = (double) pos / samplesPerBeat;
        h.hasBarStart = true;
        h.barStartPpq = std::floor (h.ppq / 4.0) * 4.0;
        engine.process (h, blockSize, in, out);
        for (auto& o : out)
        {
            CHECK (o.sample >= 0 && o.sample < blockSize, "event outside block");
            result.push_back ({ pos + o.sample, o.note, o.velocity });
        }
    }
    return result;
}

static std::vector<Note> onsOnly (const std::vector<Note>& v)
{
    std::vector<Note> r;
    for (auto& n : v)
        if (n.vel > 0)
            r.push_back (n);
    std::stable_sort (r.begin(), r.end(), [] (const Note& a, const Note& b)
                      { return a.sample != b.sample ? a.sample < b.sample : a.note < b.note; });
    return r;
}

static void testEngine()
{
    const double sr = 48000.0;
    const long long barSamples = (long long) std::llround (sr * 2.0); // 120 bpm, 4/4 = 2 s

    auto a = runEngine (512, false);
    auto b = runEngine (64, false);
    auto c = runEngine (2048, false);
    auto oa = onsOnly (a), ob = onsOnly (b), oc = onsOnly (c);
    CHECK (oa.size() > 50, "engine produced notes");
    CHECK (oa.size() == ob.size() && oa.size() == oc.size(), "block size changes note count");
    bool same = oa.size() == ob.size();
    for (size_t i = 0; same && i < oa.size(); ++i)
        same = oa[i].note == ob[i].note && std::llabs (oa[i].sample - ob[i].sample) <= 1;
    CHECK (same, "block size changes timing");

    // Every note-on gets a note-off
    std::map<int, int> balance;
    for (auto& n : a)
        balance[n.note] += n.vel > 0 ? 1 : -1;
    for (auto& kv : balance)
        CHECK (kv.second == 0 || kv.first == 60, "unbalanced note " + std::to_string (kv.first));

    // Nothing plays after the last clip ends (bar 6), except the pass-through note
    for (auto& n : oa)
        if (n.sample >= 6 * barSamples + 10)
            CHECK (n.note == 60, "note after clips ended: " + std::to_string (n.note));

    // Ending hit when the last clip ends (bar 6), but not between back-to-back clips (bar 4)
    int endingCrash = 0, switchCrash = 0;
    for (auto& n : oa)
    {
        if (n.note == 49 && n.sample >= 6 * barSamples && n.sample < 6 * barSamples + 10)
            ++endingCrash;
        if (n.note == 49 && n.sample >= 4 * barSamples && n.sample < 4 * barSamples + 2000)
            ++switchCrash;
    }
    CHECK (endingCrash == 1, "ending crash when the last clip ends");
    CHECK (switchCrash == 1, "only the new Part's crash between back-to-back clips");

    bool pass = false;
    for (auto& n : oa)
        pass |= (n.note == 60 && n.sample == 7 * barSamples + 100);
    CHECK (pass, "pass-through note");

    // Part 3 uses open hats (46), Part 2 closed (42)
    int closedInP3 = 0, openInP3 = 0;
    for (auto& n : oa)
        if (n.sample >= 4 * barSamples + 2000 && n.sample < 6 * barSamples)
        {
            closedInP3 += n.note == 42;
            openInP3 += n.note == 46;
        }
    CHECK (openInP3 >= 8 && closedInP3 == 0, "Part 3 switches to open hats");

    // Fill note in bar 2 (beats 3-4): no hats there, crash at bar 3 (index 2)
    auto f = onsOnly (runEngine (512, true));
    int hatsInFill = 0, crashAtBar = 0;
    for (auto& n : f)
    {
        if (n.sample >= barSamples + barSamples / 2 && n.sample < 2 * barSamples && n.note == 42)
            ++hatsInFill;
        if (n.sample >= 2 * barSamples && n.sample < 2 * barSamples + 2000 && n.note == 49)
            ++crashAtBar;
    }
    CHECK (hatsInFill == 0, "fill note stops the hats");
    CHECK (crashAtBar == 1, "crash after the fill note");

    // Audition plays without clips
    auto au = onsOnly (runEngine (512, false, true));
    CHECK (au.size() > 50, "audition plays");
}

static void testDeepReviewFixes()
{
    // 1. Double-time keeps all 16th steps (Black Metal blast beat must NOT lose its snares)
    {
        PartSettings bm;
        bm.style = 5;
        bm.pattern = 0; // Blast Beat (snares on odd 16th steps)
        bm.feel = Feel::Double;
        bm.fillEvery = FillEvery::Off;
        bm.crashOnStart = false;
        auto hits = bar (bm, 1);
        CHECK (countVoice (hits, Snare) == 16, "double-time blast beat keeps all 16 snares");
        CHECK (countVoice (hits, Kick) == 16, "double-time blast beat keeps all 16 kicks");
    }

    // 2. "Use my kick & snare" sequencer stays strictly locked even at high complexity + Variation > 1
    {
        PartSettings seq;
        seq.style = 0;
        seq.drummer = 2; // Cole: high ghostiness + kickDoubles
        seq.complexity = 1.0f;
        seq.seed = 4;    // Variation 4
        seq.fillEvery = FillEvery::Off;
        seq.crashOnStart = false;
        seq.seqEnabled = true;
        seq.seqKick = 0x0101;  // beats 1 and 3 only
        seq.seqSnare = 0x1010; // beats 2 and 4 only
        for (int b = 0; b < 4; ++b)
        {
            auto hits = bar (seq, b);
            CHECK (countVoice (hits, Kick) == 2, "sequencer kick stays locked under variations/complexity");
            CHECK (countVoice (hits, Snare) == 2, "sequencer snare stays locked under variations/complexity");
        }
    }

    // 3. Odd meters (> 4/4, e.g. 5/4) generate hits into beat 5 instead of silence
    {
        PartSettings odd;
        odd.fillEvery = FillEvery::Off;
        odd.crashOnStart = false;
        odd.humanize = 0.0f;
        auto hits = bar (odd, 1, nullptr, nullptr, 5.0);
        CHECK (countVoice (hits, HatClosed, 4.0, 5.0) >= 2, "5/4 has hi-hats in beat 5");
        CHECK (countVoice (hits, Kick, 4.0, 5.0) >= 1, "5/4 has kick in beat 5");
    }

    // 4. Beat-1 downbeat catch-up when a clip starts slightly after the bar line (e.g. 2 samples late)
    {
        Engine engine;
        engine.prepare (48000.0);
        std::array<PartSettings, kNumParts> parts {};
        parts[0].crashOnStart = true;
        parts[0].humanize = 0.0f;
        engine.setParts (parts, 1);

        Engine::HostInfo h;
        h.playing = true;
        h.bpm = 120.0;
        h.ppq = 0.0;
        h.hasBarStart = true;
        h.barStartPpq = 0.0;

        // Clip starts at sample 2 (2 samples past ppq 0.0)
        std::vector<Engine::InEvent> in { { 2, kFirstPartNote, 100, true, 1 } };
        std::vector<Engine::OutEvent> out;
        engine.process (h, 512, in, out);

        bool gotKick = false, gotCrash = false;
        for (const auto& o : out)
            if (o.velocity > 0 && o.sample <= 4)
            {
                if (o.note == 36) gotKick = true;
                if (o.note == 49) gotCrash = true;
            }
        CHECK (gotKick && gotCrash, "late-by-2-samples clip start still catches beat-1 kick and crash");
    }

    // 5. Same-pitch deduplication + pass-through MIDI channel preservation
    {
        Engine engine;
        engine.prepare (48000.0);
        std::array<PartSettings, kNumParts> parts {};
        parts[0].crashOnStart = true;
        parts[0].humanize = 0.0f;
        engine.setParts (parts, 1);

        // Map Crash and Kick to the exact same MIDI note (36)
        auto map = defaultNoteMap();
        map[Crash] = 36;
        engine.setNoteMap (map);

        Engine::HostInfo h;
        h.playing = true;
        h.bpm = 120.0;
        h.ppq = 0.0;
        h.hasBarStart = true;
        h.barStartPpq = 0.0;

        std::vector<Engine::InEvent> in {
            { 0, kFirstPartNote, 100, true, 1 },
            { 50, 64, 95, true, 3 }, // pass-through note on MIDI channel 3
        };
        std::vector<Engine::OutEvent> out;
        engine.process (h, 512, in, out);

        int note36OnsAt0 = 0;
        bool passThroughCh3 = false;
        for (const auto& o : out)
        {
            if (o.note == 36 && o.sample == 0 && o.velocity > 0)
                ++note36OnsAt0;
            if (o.note == 64 && o.sample == 50 && o.velocity == 95 && o.channel == 3)
                passThroughCh3 = true;
        }
        CHECK (note36OnsAt0 == 1, "simultaneous same-pitch drum hits are deduplicated");
        CHECK (passThroughCh3, "pass-through notes preserve their original MIDI channel");
    }

    // 6. Crash 2 usage + realistic crash-riding wash contour
    {
        PartSettings cr;
        cr.timeMode = TimeMode::CrashQuarters;
        cr.dynamics = 0.85f;
        cr.humanize = 0.0f;
        cr.fillEvery = FillEvery::Off;
        cr.crashOnStart = false;
        auto b0 = bar (cr, 0);
        CHECK (countVoice (b0, Crash) >= 1 && countVoice (b0, Crash2) >= 2,
               "crash-riding uses Crash 1 on bar-1 accent and Crash 2 for riding wash");

        float beat1Vel = 0.0f, beat2Vel = 0.0f;
        for (const auto& h : b0)
        {
            if (h.beat < 0.05 && (h.voice == Crash || h.voice == Crash2)) beat1Vel = h.velocity;
            if (std::abs (h.beat - 1.0) < 0.05 && (h.voice == Crash || h.voice == Crash2)) beat2Vel = h.velocity;
        }
        CHECK (beat1Vel > beat2Vel + 0.08f, "crash riding accents beat 1 over beats 2-4");
        CHECK (beat2Vel < 0.82f, "crash riding wash stays smooth and non-piercing");

        // Big 8-bar turnaround post-fill crash lands on Crash 2
        PartSettings pf;
        pf.fillEvery = FillEvery::Bars4;
        pf.crashAfterFill = true;
        pf.humanize = 0.0f;
        auto b8 = bar (pf, 8);
        CHECK (countVoice (b8, Crash2, 0, 0.05) == 1, "bar-8 post-fill turnaround lands on Crash 2");
    }

    // 7. Correlated pocket humanization: Kick + Hat on beat 3 stay tightly coupled even at high humanize
    {
        PartSettings p;
        p.style = 0; p.drummer = 0; p.pattern = 0; // Mason (kickLate=0, hatLate=0)
        p.humanize = 0.8f;
        p.fillEvery = FillEvery::Off;
        p.crashOnStart = false;
        double maxSpread = 0.0;
        for (int b = 1; b < 12; ++b)
        {
            auto hits = bar (p, b);
            double kickT = -1.0, hatT = -1.0;
            for (const auto& h : hits)
            {
                if (std::abs (h.beat - 2.0) < 0.08)
                {
                    if (h.voice == Kick) kickT = h.beat;
                    if (h.voice == HatClosed) hatT = h.beat;
                }
            }
            if (kickT >= 0.0 && hatT >= 0.0)
                maxSpread = std::max (maxSpread, std::abs (kickT - hatT));
        }
        CHECK (maxSpread < 0.025, "coupled pocket prevents sloppy kick/hat flamming");
    }

    // 8. Every drummer has expanded unique signature patterns (>= 8 signature patterns each)
    for (const auto& s : library())
        for (const auto& d : s.drummers)
            CHECK ((int) d.patterns.size() - s.sharedPatternCount >= 8,
                   s.name + " / " + d.name + ": expected at least 8 signature patterns");
}

int main (int argc, char** argv)
{
    testLibrary();
    testAllCombinations();
    testGrooveBasics();
    testFillsAndCrashes();
    testKitPieces();
    testHumanDynamics();
    testVariationsAndDrummers();
    testEngine();
    testDeepReviewFixes();

    if (argc > 1 && std::strcmp (argv[1], "--print") == 0)
    {
        PartSettings p;
        p.humanize = 0.0f;
        p.complexity = 0.6f;
        for (int s = 0; s < (int) library().size(); ++s)
        {
            p.style = s;
            p.pattern = 0;
            p.drummer = 0;
            std::string t = library()[(size_t) s].name + " / " + library()[(size_t) s].drummers[0].patterns[0].name + " (bar 2)";
            printGrid (t.c_str(), bar (p, 1));
        }
        p.style = 0;
        p.fillIntensity = 0.9f;
        p.fillComplexity = 0.7f;
        printGrid ("Straight Rock bar 4 (fill)", bar (p, 3));
        printGrid ("Straight Rock bar 8 (end-of-Part fill)", bar (p, 7));
        p.feel = Feel::Half;
        printGrid ("Half-time bar 1", bar (p, 0));
    }

    if (failures == 0)
        std::printf ("All engine tests passed.\n");
    else
        std::printf ("%d check(s) failed.\n", failures);
    return failures == 0 ? 0 : 1;
}
