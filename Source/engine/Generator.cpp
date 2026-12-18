#include "Generator.h"

#include "Library.h"
#include "Rng.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace rd
{

namespace
{
enum Kind : unsigned char { kGroove, kGhost, kTime, kFill, kGrace, kCrash };

struct Raw
{
    double pos;
    int voice;
    float base; // 0..1 before dynamics / accents / humanize
    Kind kind;
};

// Fixed-capacity stack buffer: zero real-time audio-thread heap allocations
struct RawList
{
    static constexpr size_t kMax = 384;
    std::array<Raw, kMax> items {};
    size_t count = 0;

    void clear() { count = 0; }
    size_t size() const { return count; }
    bool empty() const { return count == 0; }
    Raw* begin() { return items.data(); }
    Raw* end() { return items.data() + count; }
    const Raw* begin() const { return items.data(); }
    const Raw* end() const { return items.data() + count; }
    Raw& operator[] (size_t i) { return items[i]; }
    const Raw& operator[] (size_t i) const { return items[i]; }
    void push_back (const Raw& r)
    {
        if (count < kMax)
            items[count++] = r;
    }
};

constexpr float kAccentVel = 1.0f;
constexpr float kNormalVel = 0.78f;
constexpr float kGhostVel = 0.30f;
constexpr float kExtraVel = 0.70f;
constexpr float kSoftVel = 0.55f;

float clamp01 (float v) { return std::min (1.0f, std::max (0.0f, v)); }

// Gentle soft-ceiling above 0.92 so slamming hits still breathe between ~117 and 127
// instead of brickwalling into identical flat 127s.
float softCeiling (float v)
{
    if (v <= 0.92f)
        return v;
    const float excess = v - 0.92f;
    return 0.92f + 0.08f * (excess / (excess + 0.08f));
}

bool isHandDrum (int voice)
{
    return voice == Snare || voice == TomHigh || voice == TomMid || voice == TomFloor;
}

bool near (double a, double b) { return std::abs (a - b) < 1.0e-6; }

char laneAt (const std::string& lane, int bars, int templateBar, int step)
{
    if (lane.empty() || bars <= 0)
        return '.';
    const size_t idx = (size_t) (((templateBar % bars) + bars) % bars * 16 + step);
    return idx < lane.size() ? lane[idx] : '.';
}

bool hasHit (const RawList& raws, double pos, int voice)
{
    for (const auto& r : raws)
        if (r.voice == voice && near (r.pos, pos))
            return true;
    return false;
}

Raw* findHit (RawList& raws, double pos, int voice)
{
    for (auto& r : raws)
        if (r.voice == voice && near (r.pos, pos))
            return &r;
    return nullptr;
}

template <typename Pred>
void removeWhere (RawList& raws, Pred pred)
{
    auto* newEnd = std::remove_if (raws.begin(), raws.end(), pred);
    raws.count = (size_t) (newEnd - raws.begin());
}

float lateFor (const Drummer& d, int voice)
{
    switch (voice)
    {
        case Kick:       return d.kickLate;
        case Snare:
        case CrossStick: return d.snareLate;
        case HatClosed:
        case HatOpen:
        case HatPedal:
        case Ride:
        case RideBell:   return d.hatLate;
        default:         return 0.0f;
    }
}

bool isBackbeat (const RawList& raws, double pos)
{
    for (const auto& r : raws)
        if ((r.voice == Snare || r.voice == CrossStick) && r.kind == kGroove && near (r.pos, pos))
            return true;
    return false;
}

// ---------------------------------------------------------------------------
// Variations: "Variation 1" is the pattern as written. Every other number picks
// a few groove edits and the bars they apply to, so each variation is audible.
// ---------------------------------------------------------------------------
enum class VarOp { KickAdd, KickMove, KickDrop, OpenHat, GhostDrag, AccentShift, SnarePickup, BellAccents, Count };

void applyVariation (RawList& raws, const PartSettings& p, const PatternTemplate& pt, int barInPart,
                     double barLen, int timeVoiceMain)
{
    if (p.seed <= 1)
        return;

    const bool steady = pt.steady;
    const bool lockKickSnare = p.seqEnabled;

    // Does the groove have kicks off the beat (something to move or drop)?
    bool offbeatKicks = false;
    for (int i = 0; i < 16 * pt.bars; ++i)
    {
        const char c = p.seqEnabled ? (((p.seqKick >> (i % 16)) & 1) ? 'x' : '.') : pt.kick[(size_t) i];
        if ((c == 'x' || c == 'X') && (i % 4) != 0)
            offbeatKicks = true;
    }
    const bool hasTimeLane = timeVoiceMain >= 0;

    Rng v (hashCombine ((uint64_t) p.seed * 7919u, (uint64_t) (p.style * 1009 + p.drummer * 101 + p.pattern)));

    int order[(int) VarOp::Count];
    for (int i = 0; i < (int) VarOp::Count; ++i)
        order[i] = i;
    for (int i = (int) VarOp::Count - 1; i > 0; --i)
        std::swap (order[i], order[v.range (i + 1)]);

    const int numOps = 2 + v.range (2) + (p.complexity > 0.5f ? 1 : 0);
    int applied = 0;

    for (int oi = 0; oi < (int) VarOp::Count && applied < numOps; ++oi)
    {
        const auto op = (VarOp) order[oi];
        // Which bars: 0 = every bar, 1 = bars 2 & 4, 2 = bar 4 only, 3 = bars 1 & 3
        const int mask = v.range (4);
        const int paramA = v.range (1000);
        const int paramB = v.range (1000);

        // Ops that need a certain sound are skipped (without counting) when it isn't there
        if (op == VarOp::OpenHat && timeVoiceMain != HatClosed) continue;
        if (op == VarOp::BellAccents && timeVoiceMain != Ride) continue;
        if ((op == VarOp::KickMove || op == VarOp::KickDrop) && ! offbeatKicks) continue;
        if (op == VarOp::AccentShift && ! hasTimeLane) continue;
        if (steady && (op == VarOp::KickAdd || op == VarOp::KickMove || op == VarOp::KickDrop || op == VarOp::GhostDrag))
            continue; // blasts and double bass stay intact
        if (lockKickSnare && (op == VarOp::KickAdd || op == VarOp::KickMove || op == VarOp::KickDrop
                              || op == VarOp::GhostDrag || op == VarOp::SnarePickup))
            continue; // user's custom kick & snare sequencer stays locked
        ++applied;

        bool on = false;
        switch (mask)
        {
            case 0: on = true; break;
            case 1: on = (barInPart % 2) == 1; break;
            case 2: on = (barInPart % 4) == 3; break;
            default: on = (barInPart % 2) == 0; break;
        }
        if (! on)
            continue;

        switch (op)
        {
            case VarOp::KickAdd:
            {
                static const int candidates[] = { 6, 7, 9, 11, 14, 15, 3, 13 };
                for (int i = 0; i < 8; ++i)
                {
                    const double pos = candidates[(paramA + i) % 8] * 0.25;
                    if (pos < barLen && ! hasHit (raws, pos, Kick) && ! isBackbeat (raws, pos))
                    {
                        raws.push_back ({ pos, Kick, kExtraVel, kGroove });
                        break;
                    }
                }
                break;
            }
            case VarOp::KickMove:
            case VarOp::KickDrop:
            {
                int offbeat[16];
                int n = 0;
                for (int i = 0; i < (int) raws.size() && n < 16; ++i)
                {
                    const auto& r = raws[(size_t) i];
                    if (r.voice == Kick && r.kind == kGroove && std::abs (r.pos - std::round (r.pos)) > 1.0e-6)
                        offbeat[n++] = i;
                }
                if (n == 0)
                    break;
                auto& k = raws[(size_t) offbeat[paramA % n]];
                if (op == VarOp::KickDrop)
                {
                    k.voice = -1; // removed below
                }
                else
                {
                    const double shift = (paramB % 2 == 0) ? 0.25 : -0.25;
                    const double np = k.pos + shift;
                    if (np > 0.0 && np < barLen && ! hasHit (raws, np, Kick) && ! isBackbeat (raws, np))
                        k.pos = np;
                }
                removeWhere (raws, [] (const Raw& r) { return r.voice < 0; });
                break;
            }
            case VarOp::OpenHat:
            {
                const double pos = (paramA % 2 == 0) ? barLen - 0.5 : 1.5;
                if (auto* h = findHit (raws, pos, HatClosed))
                {
                    h->voice = HatOpen;
                    h->base = 0.85f;
                }
                break;
            }
            case VarOp::GhostDrag:
            {
                // Ghost notes just before the backbeats
                for (double pos : { 0.75, 2.75 })
                    if ((paramA % 3 != 0 || pos < 1.0) && pos < barLen && ! hasHit (raws, pos, Snare))
                        raws.push_back ({ pos, Snare, kGhostVel, kGhost });
                if (paramB % 2 == 0 && 3.25 < barLen && ! hasHit (raws, 3.25, Snare))
                    raws.push_back ({ 3.25, Snare, kGhostVel, kGhost });
                break;
            }
            case VarOp::AccentShift:
            {
                // Accent the "ands" instead of the beats on the time lane
                for (auto& r : raws)
                {
                    if (r.kind != kTime || r.voice == HatPedal)
                        continue;
                    const double frac = r.pos - std::floor (r.pos + 1.0e-9);
                    if (frac < 1.0e-6)
                        r.base = std::min (r.base, kNormalVel - 0.1f);
                    else if (near (frac, 0.5))
                        r.base = kAccentVel;
                }
                break;
            }
            case VarOp::SnarePickup:
            {
                const double pos = (paramA % 2 == 0) ? barLen - 0.25 : barLen - 0.5;
                if (pos > 0.0 && ! hasHit (raws, pos, Snare))
                    raws.push_back ({ pos, Snare, kNormalVel, kGroove });
                break;
            }
            case VarOp::BellAccents:
            {
                for (auto& r : raws)
                    if (r.voice == Ride && r.kind == kTime && near (r.pos, std::round (r.pos)))
                        r.voice = RideBell;
                break;
            }
            case VarOp::Count:
                break;
        }
    }
}

// ---------------------------------------------------------------------------
// Fills
// ---------------------------------------------------------------------------
enum class FillShape { TomsDown, SnareBuild, TomsOnly, Linear, Triplets, Unison, KickRoll, Blast };

FillShape pickShape (const Drummer& d, float intensity, float complexity, Rng& rng)
{
    const float w[] = {
        0.35f + d.toms * 0.6f,                          // TomsDown
        0.2f + d.rolls * 0.5f * (1.2f - complexity),    // SnareBuild
        0.1f + d.toms * 0.3f,                           // TomsOnly
        complexity * complexity * 0.8f,                 // Linear
        d.triplets * (0.3f + complexity),               // Triplets
        d.unison * (0.3f + intensity),                  // Unison
        d.kickRoll * (0.4f + intensity),                // KickRoll
        d.blast * (0.3f + intensity),                   // Blast
    };
    float total = 0.0f;
    for (float x : w)
        total += x;
    float pick = rng.uniform() * total;
    for (int i = 0; i < 8; ++i)
        if ((pick -= w[i]) < 0.0f)
            return (FillShape) i;
    return FillShape::TomsDown;
}

void addFillNote (RawList& raws, double t, int voice, float v, float complexity, double start,
                  const Drummer& d, float intensity, Rng& rng, bool allowKickUnder = true)
{
    const bool onBeat = near (t, std::round (t));
    raws.push_back ({ t, voice, clamp01 (v), kFill });

    if (complexity > 0.5f && onBeat && voice != Kick && t - 0.035 >= start
        && rng.chance ((complexity - 0.5f) * 1.2f))
        raws.push_back ({ t - 0.035, voice, v * 0.45f, kGrace }); // flam

    if (allowKickUnder && onBeat && voice != Kick && rng.chance (d.kickInFills * (0.35f + 0.65f * intensity)))
        raws.push_back ({ t, Kick, v * 0.9f, kFill });
}

void generateFill (RawList& raws, double start, double end, float intensity, float complexity,
                   const Drummer& d, Rng& rng)
{
    const double len = end - start;
    if (len < 0.24)
        return;

    intensity = clamp01 (intensity);
    complexity = clamp01 (complexity);

    // Short pickup (half a beat or less): one or two notes
    if (len <= 0.5 + 1.0e-6)
    {
        raws.push_back ({ start, Snare, 0.85f + 0.15f * intensity, kFill });
        if (intensity > 0.45f)
            raws.push_back ({ start + 0.25, rng.chance (d.toms) ? TomFloor : Snare, 0.8f + 0.2f * intensity, kFill });
        if (rng.chance (d.kickInFills))
            raws.push_back ({ start, Kick, 0.85f, kFill });
        return;
    }

    const FillShape shape = pickShape (d, intensity, complexity, rng);
    auto crescendo = [intensity] (float f) { return 0.55f + 0.2f * intensity + f * (0.27f - 0.02f * intensity); };

    // ---- Triplet rolls
    if (shape == FillShape::Triplets)
    {
        const double sub = intensity >= 0.5f ? 1.0 / 6.0 : 1.0 / 3.0;
        const double t0 = std::ceil (start * 2.0 - 1.0e-6) / 2.0;
        const int n = (int) std::floor ((end - t0) / sub + 1.0e-6);
        static const int voices[4] = { Snare, TomHigh, TomMid, TomFloor };
        for (int k = 0; k < n; ++k)
        {
            const double t = t0 + k * sub;
            const float f = (float) k / (float) n;
            const int voice = voices[std::min (3, (int) (f * 4.0f))];
            float v = crescendo (f);
            if (k % 3 == 0) v += 0.08f;
            addFillNote (raws, t, voice, v, complexity * 0.5f, start, d, intensity, rng);
        }
        return;
    }

    // ---- Unison hits: kick + alternating Crash 1/2 on the beats, snare + floor tom on the "ands"
    if (shape == FillShape::Unison)
    {
        const double t0 = std::ceil (start * 2.0 - 1.0e-6) / 2.0;
        int crashToggle = 0;
        for (double t = t0; t < end - 1.0e-6; t += 0.5)
        {
            const bool onBeat = near (t, std::round (t));
            const float v = 0.8f + 0.2f * intensity;
            if (onBeat)
            {
                raws.push_back ({ t, (crashToggle++ & 1) == 0 ? Crash : Crash2, v * 0.90f, kFill });
                raws.push_back ({ t, Kick, v, kFill });
            }
            else
            {
                raws.push_back ({ t, Snare, v, kFill });
                if (intensity > 0.5f)
                    raws.push_back ({ t, TomFloor, v * 0.95f, kFill });
            }
            if (complexity > 0.5f && ! onBeat && t + 0.25 < end && rng.chance (complexity - 0.3f))
                raws.push_back ({ t + 0.25, Snare, v * 0.7f, kFill });
        }
        return;
    }

    // ---- Blast fill: 16ths, kick on the 8ths, snare on the offbeat 16ths
    if (shape == FillShape::Blast)
    {
        const double t0 = std::ceil (start * 4.0 - 1.0e-6) / 4.0;
        const int n = (int) std::floor ((end - t0) / 0.25 + 1.0e-6);
        for (int k = 0; k < n; ++k)
        {
            const double t = t0 + k * 0.25;
            const float f = (float) k / (float) n;
            const float v = crescendo (f);
            const bool even = near (t * 2.0, std::round (t * 2.0));
            if (even)
            {
                raws.push_back ({ t, Kick, v, kFill });
                if (near (t, std::round (t)))
                    raws.push_back ({ t, (k % 8 == 0) ? Crash : Crash2, v * 0.88f, kFill });
            }
            else
            {
                raws.push_back ({ t, k == n - 1 && rng.chance (0.5f) ? TomFloor : Snare, v, kFill });
            }
        }
        return;
    }

    // ---- Note-by-note shapes
    const double sub = intensity < 0.35f ? 0.5 : 0.25;
    const double t0 = std::ceil (start / sub - 1.0e-6) * sub;
    const int n = (int) std::floor ((end - t0) / sub + 1.0e-6);
    if (n <= 0)
        return;

    int segVoices[4] = { Snare, TomHigh, TomMid, TomFloor };
    int segs = 4;
    if (len < 2.0) { segVoices[1] = TomHigh; segVoices[2] = TomFloor; segs = len < 1.0 ? 2 : 3; }
    if (segs == 2) segVoices[1] = TomFloor;

    static const int linearPatterns[4][4] = {
        { Snare, Kick, TomHigh, Kick },
        { Snare, Snare, Kick, TomFloor },
        { TomHigh, TomHigh, Kick, Snare },
        { Snare, Kick, Snare, TomMid },
    };
    int linearBeat = -1000;
    int linearPattern = 0;

    for (int k = 0; k < n; ++k)
    {
        const double t = t0 + k * sub;
        const float f = (float) k / (float) n;
        const bool onBeat = near (t, std::round (t));
        const bool on8th = near (t * 2.0, std::round (t * 2.0));

        // Kick rolls: a kick under every 16th
        if (shape == FillShape::KickRoll)
            raws.push_back ({ t, Kick, 0.65f + 0.2f * intensity, kFill });

        // Thin out at lower intensity (never the first or last note)
        if (shape != FillShape::KickRoll && k > 0 && k < n - 1 && ! onBeat)
        {
            if (rng.chance ((1.0f - intensity) * 0.5f))
            {
                if (complexity > 0.4f && rng.chance (complexity * 0.4f))
                    raws.push_back ({ t, Snare, kGhostVel, kGhost });
                continue;
            }
        }

        int voice = Snare;
        switch (shape)
        {
            case FillShape::TomsDown:
            case FillShape::KickRoll:
            {
                const int seg = std::min (segs - 1, (int) (f * (float) segs));
                voice = segVoices[seg];
                if (shape == FillShape::TomsDown && complexity > 0.5f && (k % 2) == 1 && seg > 0
                    && rng.chance (complexity - 0.3f))
                    voice = Snare; // snare / tom alternation
                break;
            }
            case FillShape::SnareBuild:
                voice = Snare;
                if (k == n - 1 && rng.chance (0.35f))
                    voice = TomFloor;
                break;
            case FillShape::TomsOnly:
            {
                const int seg = std::min (2, (int) (f * 3.0f));
                voice = seg == 0 ? TomHigh : (seg == 1 ? TomMid : TomFloor);
                break;
            }
            case FillShape::Linear:
            {
                const int beatIndex = (int) std::floor (t + 1.0e-6);
                if (beatIndex != linearBeat)
                {
                    linearBeat = beatIndex;
                    linearPattern = rng.range (4);
                }
                const int idx = ((int) std::round ((t - std::floor (t + 1.0e-6)) / 0.25)) & 3;
                voice = linearPatterns[linearPattern][idx];
                break;
            }
            default:
                break;
        }

        float v = crescendo (f);
        if (onBeat) v += 0.08f;
        else if (! on8th) v -= 0.06f;
        addFillNote (raws, t, voice, v, complexity, start, d, intensity, rng, shape != FillShape::KickRoll);

        // 32nd-note doubles on the snare at high intensity
        if (sub == 0.25 && intensity > 0.75f && complexity > 0.4f && voice == Snare && ! onBeat
            && t + 0.125 < end && rng.chance ((intensity - 0.75f) * 2.0f * complexity))
            raws.push_back ({ t + 0.125, Snare, v * 0.8f, kFill });
    }
}
} // namespace

// ---------------------------------------------------------------------------

bool autoFillInBar (const PartSettings& p, int barInPart)
{
    if (barInPart < 0)
        return false;
    const int n = barInPart + 1;
    switch (p.fillEvery)
    {
        case FillEvery::Off:     return false;
        case FillEvery::Bars2:   return n % 2 == 0;
        case FillEvery::Bars4:   return n % 4 == 0;
        case FillEvery::Bars8:   return n % 8 == 0;
        case FillEvery::PartEnd: return p.lengthBars > 0 && n % p.lengthBars == 0;
        case FillEvery::Count:   break;
    }
    return false;
}

double fillStartBeat (FillStart start, double barLength)
{
    double beat = 0.0;
    switch (start)
    {
        case FillStart::AndOf4: beat = barLength - 0.5; break;
        case FillStart::Beat4:  beat = barLength - 1.0; break;
        case FillStart::Beat3:  beat = barLength - 2.0; break;
        case FillStart::Beat2:  beat = barLength - 3.0; break;
        case FillStart::Beat1:  beat = 0.0; break;
        case FillStart::Count:  break;
    }
    return std::max (0.0, beat);
}

void generateBar (const BarRequest& r, std::vector<Hit>& out)
{
    out.clear();
    if (r.part == nullptr)
        return;

    const PartSettings& p = *r.part;
    const Drummer& d = getDrummer (p.style, p.drummer);
    const PatternTemplate& pt = getPattern (p.style, p.drummer, p.pattern);
    const double barLen = r.barLength > 0.0 ? r.barLength : 4.0;
    const float complexity = clamp01 (p.complexity);
    const float userDyn = clamp01 (p.dynamics);
    // Keep headroom above 85% so drummers with positive dynamicsBias don't flatline early
    const float dynamics = clamp01 (userDyn + d.dynamicsBias * (1.0f - 0.65f * userDyn));
    const float push = clamp01 ((dynamics - 0.75f) / 0.25f); // extra rock slam above 75%

    const uint64_t base = hashCombine (p.seed, (uint64_t) (p.style * 10007 + p.pattern * 101 + p.drummer));
    Rng phrase (hashCombine (base, (uint64_t) (r.barInPart % 4) + 1));      // repeats every 4 bars
    Rng barRng (hashCombine (base, (uint64_t) r.barInPart + 1000));          // differs every bar of the Part
    Rng hum (hashCombine (base, (uint64_t) (r.absoluteBar + 1000003)));      // humanize

    RawList raws;

    // ---------------------------------------------------------------- kick + snare
    const int stepsInBar = std::max (1, (int) std::llround (barLen * 4.0));
    struct Src { int templateBar; int step; double pos; };
    Src srcs[64];
    int nSrc = 0;
    switch (p.feel)
    {
        case Feel::Half:
        {
            const int half = r.barInPart & 1;
            const int tbar = r.barInPart / 2;
            for (int i = 0; i * 0.5 < barLen - 1.0e-9 && nSrc < 64; ++i)
            {
                const int rawStep = half * 8 + i;
                srcs[nSrc++] = { tbar + (rawStep / 16), rawStep % 16, i * 0.5 };
            }
            break;
        }
        case Feel::Double:
        {
            // Keep all 16 steps at 32nd-note spacing so offbeat blasts, gallops, and ghosts stay intact
            const int totalDouble = std::min (64, (int) std::ceil (barLen / 0.125 - 1.0e-9));
            for (int idx = 0; idx < totalDouble; ++idx)
                srcs[nSrc++] = { r.barInPart * 2 + (idx / 16), idx % 16, idx * 0.125 };
            break;
        }
        case Feel::Normal:
        case Feel::Count:
        {
            const int totalNormal = std::min (64, stepsInBar);
            for (int s = 0; s < totalNormal; ++s)
                srcs[nSrc++] = { r.barInPart + (s / 16), s % 16, s * 0.25 };
            break;
        }
    }

    const float kickExtraChance = clamp01 (complexity * 0.9f + d.busyKick * 0.4f - 0.1f);
    const float ghostChance = std::min (0.95f, complexity * (0.3f + d.ghostiness * 0.9f));
    const int backbeatVoice = p.backbeat == Backbeat::CrossStick ? CrossStick : Snare;

    for (int i = 0; i < nSrc; ++i)
    {
        const auto& s = srcs[i];
        if (s.pos >= barLen - 1.0e-9)
            continue;

        char k, sn;
        if (p.seqEnabled)
        {
            k = ((p.seqKick >> s.step) & 1) ? (s.step % 4 == 0 ? 'X' : 'x') : '.';
            sn = ((p.seqSnare >> s.step) & 1) ? 'X' : '.';
        }
        else
        {
            k = laneAt (pt.kick, pt.bars, s.templateBar, s.step);
            sn = laneAt (pt.snare, pt.bars, s.templateBar, s.step);
        }

        switch (k)
        {
            case 'X': raws.push_back ({ s.pos, Kick, kAccentVel, kGroove }); break;
            case 'x':
                if (! pt.steady && complexity < 0.2f && s.step % 4 != 0 && phrase.chance ((0.2f - complexity) * 4.0f))
                    break;
                raws.push_back ({ s.pos, Kick, kNormalVel, kGroove });
                break;
            case '+':
                if (phrase.chance (kickExtraChance))
                    raws.push_back ({ s.pos, Kick, kExtraVel, kGroove });
                break;
            default: break;
        }

        switch (sn)
        {
            case 'X': raws.push_back ({ s.pos, backbeatVoice, kAccentVel, kGroove }); break;
            case 'x': raws.push_back ({ s.pos, pt.steady ? Snare : backbeatVoice, kNormalVel, kGroove }); break;
            case 'c': raws.push_back ({ s.pos, CrossStick, kNormalVel, kGroove }); break;
            case 'o':
                if (phrase.chance (ghostChance))
                    raws.push_back ({ s.pos, Snare, kGhostVel, kGhost });
                break;
            default: break;
        }
    }

    // Drummer habit: 16th kick double into beat 3 (skip when user locked custom sequencer)
    if (! p.seqEnabled && ! pt.steady && p.feel == Feel::Normal && hasHit (raws, 2.0, Kick) && ! hasHit (raws, 1.75, Kick)
        && phrase.chance (d.kickDoubles * (0.3f + complexity * 0.7f)))
        raws.push_back ({ 1.75, Kick, kExtraVel, kGroove });

    // Extra ghost notes at high complexity (normal feel only, on the e / a)
    if (! p.seqEnabled && complexity > 0.55f && p.feel == Feel::Normal && ! pt.steady)
    {
        for (int step = 1; step < stepsInBar; step += 2)
        {
            const double pos = step * 0.25;
            if (pos >= barLen || hasHit (raws, pos, Snare) || hasHit (raws, pos, Kick))
                continue;
            if (phrase.chance ((complexity - 0.55f) * d.ghostiness * 0.6f))
                raws.push_back ({ pos, Snare, kGhostVel * 0.9f, kGhost });
        }
    }

    // ---------------------------------------------------------------- time lane
    int timeVoiceMain = HatClosed;
    bool timeIsHat = true;

    auto addTime = [&] (double pos, int voice, float vel)
    {
        if (pos < barLen - 1.0e-9)
            raws.push_back ({ pos, voice, vel, kTime });
    };

    if (p.timeMode == TimeMode::Auto)
    {
        switch (pt.timeVoice)
        {
            case TimeVoice::HatClosed: timeVoiceMain = HatClosed; break;
            case TimeVoice::HatOpen:   timeVoiceMain = HatOpen; break;
            case TimeVoice::Ride:      timeVoiceMain = Ride; timeIsHat = false; break;
            case TimeVoice::Crash:     timeVoiceMain = Crash; timeIsHat = false; break;
            case TimeVoice::FloorTom:  timeVoiceMain = TomFloor; timeIsHat = false; break;
            case TimeVoice::None:      timeVoiceMain = -1; timeIsHat = false; break;
        }

        // Drummer habit: what they move to when the Part is loud
        bool crashOnBeatsOnly = false;
        if (timeVoiceMain == HatClosed && dynamics > 0.75f)
        {
            switch (d.loudTime)
            {
                case LoudTime::OpenHats: timeVoiceMain = HatOpen; break;
                case LoudTime::Ride:     timeVoiceMain = Ride; timeIsHat = false; break;
                case LoudTime::Crash:    timeVoiceMain = Crash; timeIsHat = false; crashOnBeatsOnly = true; break;
                case LoudTime::Stay:     break;
            }
        }

        if (timeVoiceMain >= 0)
        {
            for (int step = 0; step < stepsInBar; ++step)
            {
                const char c = laneAt (pt.time, pt.bars, r.barInPart + (step / 16), step % 16);
                const double pos = step * 0.25;
                if (crashOnBeatsOnly && step % 4 != 0)
                    continue;
                int voice = timeVoiceMain;
                // In crash-riding grooves, accent bar-1 downbeat on Crash 1 and ride the warmer Crash 2 on the rest
                if (timeVoiceMain == Crash)
                    voice = (step == 0 && (r.barInPart % 2 == 0)) ? Crash : Crash2;
                float vel = 0.0f;
                switch (c)
                {
                    case 'X': vel = kAccentVel; break;
                    case 'x': vel = kNormalVel; break;
                    case 'o': vel = kSoftVel; break;
                    case 'O': vel = 0.85f; voice = (timeVoiceMain == HatClosed ? HatOpen : timeVoiceMain); break;
                    case 'b': vel = 0.85f; voice = (timeVoiceMain == Ride ? RideBell : timeVoiceMain); break;
                    case 'c': vel = 0.88f; voice = Crash2; break;
                    default: break;
                }
                if (vel > 0.0f)
                    addTime (pos, voice, vel);
            }
        }
    }
    else
    {
        const int liftStep = std::max (0, stepsInBar - 2);
        for (int step = 0; step < stepsInBar; ++step)
        {
            const double pos = step * 0.25;
            const bool quarter = step % 4 == 0;
            const bool eighth = step % 2 == 0;
            switch (p.timeMode)
            {
                case TimeMode::HatClosed8:   if (eighth) addTime (pos, HatClosed, quarter ? kAccentVel : kNormalVel); break;
                case TimeMode::HatClosed16:  addTime (pos, HatClosed, quarter ? kAccentVel : (eighth ? kNormalVel : kSoftVel)); break;
                case TimeMode::HatQuarters:  if (quarter) addTime (pos, HatClosed, kAccentVel); break;
                case TimeMode::HatOpen8:     if (eighth) addTime (pos, HatOpen, quarter ? kAccentVel : kNormalVel); break;
                case TimeMode::HatLift8:     if (eighth) addTime (pos, step == liftStep ? HatOpen : HatClosed, quarter ? kAccentVel : kNormalVel); break;
                case TimeMode::Ride8:        if (eighth) addTime (pos, Ride, quarter ? kAccentVel : kNormalVel); break;
                case TimeMode::RideQuarters: if (quarter) addTime (pos, Ride, kAccentVel); break;
                case TimeMode::CrashQuarters:
                    if (quarter)
                        addTime (pos, (step == 0 && (r.barInPart % 2 == 0)) ? Crash : Crash2,
                                 step == 0 ? kAccentVel : kNormalVel);
                    break;
                case TimeMode::FloorTom8:    if (eighth) addTime (pos, TomFloor, quarter ? kAccentVel : kNormalVel); break;
                case TimeMode::Auto:
                case TimeMode::Count:        break;
            }
        }
        switch (p.timeMode)
        {
            case TimeMode::Ride8:
            case TimeMode::RideQuarters:  timeVoiceMain = Ride; timeIsHat = false; break;
            case TimeMode::CrashQuarters: timeVoiceMain = Crash; timeIsHat = false; break;
            case TimeMode::FloorTom8:     timeVoiceMain = TomFloor; timeIsHat = false; break;
            case TimeMode::HatOpen8:      timeVoiceMain = HatOpen; break;
            default:                      timeVoiceMain = HatClosed; break;
        }
    }

    if (timeIsHat && timeVoiceMain == HatClosed)
    {
        bool has16ths = false;
        for (const auto& x : raws)
            if (x.kind == kTime && x.voice == HatClosed && ! near (x.pos * 2.0, std::round (x.pos * 2.0)))
                has16ths = true;

        // Drummer habit: fill in the 16ths on the hats
        if (! has16ths && phrase.chance (d.hat16 * (0.5f + complexity)))
        {
            for (int step = 1; step < stepsInBar; step += 2)
                if (step * 0.25 < barLen && hasHit (raws, (step - 1) * 0.25, HatClosed))
                    raws.push_back ({ step * 0.25, HatClosed, kSoftVel * 0.85f, kTime });
        }
        // Hi-hat 16th ornaments at high complexity
        else if (complexity > 0.6f)
        {
            for (int step = 3; step < stepsInBar; step += 4)
                if (step * 0.25 < barLen && ! hasHit (raws, step * 0.25, HatClosed) && phrase.chance ((complexity - 0.6f) * 0.5f))
                    raws.push_back ({ step * 0.25, HatClosed, kSoftVel * 0.8f, kTime });
        }

        // Drummer habit: open the hat on the "and" of the last beat
        if (phrase.chance (d.openHat * (0.4f + complexity * 0.6f)))
            if (auto* h = findHit (raws, barLen - 0.5, HatClosed))
            {
                h->voice = HatOpen;
                h->base = 0.85f;
            }
    }

    // Hi-hat foot on 2, 4, ... when the hands are on ride / crash / toms
    if (! timeIsHat && phrase.chance (d.hatFoot))
        for (double pos = 1.0; pos < barLen - 1.0e-9; pos += 2.0)
            raws.push_back ({ pos, HatPedal, kSoftVel, kTime });

    // Template tom lane (tom grooves)
    if (! pt.toms.empty())
    {
        for (int step = 0; step < stepsInBar && step * 0.25 < barLen - 1.0e-9; ++step)
        {
            const char c = pt.toms[(size_t) (step % (int) pt.toms.size())];
            int voice = -1;
            switch (c)
            {
                case 'h': case 'H': voice = TomHigh; break;
                case 'm': case 'M': voice = TomMid; break;
                case 'f': case 'F': voice = TomFloor; break;
                default: break;
            }
            if (voice >= 0)
                raws.push_back ({ step * 0.25, voice, (c >= 'A' && c <= 'Z') ? kAccentVel : kNormalVel, kTime });
        }
    }

    // ---------------------------------------------------------------- variation
    applyVariation (raws, p, pt, r.barInPart, barLen, timeVoiceMain);

    // ---------------------------------------------------------------- fills
    double fillStart = -1.0;
    double fillEnd = barLen;
    float fillIntensity = p.fillIntensity;

    if (r.fillThisBar != nullptr && r.fillThisBar->valid)
    {
        fillStart = std::max (0.0, r.fillThisBar->start);
        fillEnd = std::min (barLen, r.fillThisBar->end);
        fillIntensity = r.fillThisBar->intensity;
    }
    else if (autoFillInBar (p, r.barInPart))
    {
        fillStart = fillStartBeat (p.fillStart, barLen);
        const bool partEnd = p.lengthBars > 0 && (r.barInPart + 1) % p.lengthBars == 0;
        if (partEnd && p.fillEvery != FillEvery::PartEnd)
        {
            // Bigger fill at the end of the Part
            fillStart = std::max (0.0, fillStart - 1.0);
            fillIntensity = std::min (1.0f, fillIntensity + 0.2f);
        }
    }

    // ---------------------------------------------------------------- crashes
    bool previousFill = false;
    if (r.fillPreviousBar != nullptr && r.fillPreviousBar->valid)
        previousFill = r.fillPreviousBar->end >= barLen - 1.0 - 1.0e-6; // fill ran into the bar line
    else if (r.barInPart > 0 && autoFillInBar (p, r.barInPart - 1))
        previousFill = true;

    const bool partStartCrash = (r.barInPart == 0 && p.crashOnStart);
    const bool postFillCrash = (previousFill && p.crashAfterFill);
    bool phraseCrash = false;
    if (! partStartCrash && ! postFillCrash && r.barInPart > 0 && r.barInPart % 4 == 0)
        phraseCrash = barRng.chance (d.crashHappy * 0.35f * dynamics);

    bool crash = partStartCrash || postFillCrash || phraseCrash;
    if (fillStart >= 0.0 && fillStart < 1.0e-6)
        crash = false; // a fill starts right on the downbeat

    if (crash)
    {
        removeWhere (raws, [] (const Raw& x) { return x.pos < 1.0e-6 && x.kind == kTime && x.voice != HatPedal; });

        // Use Crash 1 on Part start & first post-fill landing, and bring in Crash 2 (right crash)
        // on subtle phrase punctuation crashes and big 8-bar turnaround landings (right after floor-tom fills).
        int crashVoice = Crash;
        float crashBase = kAccentVel;
        if (phraseCrash)
        {
            crashVoice = ((r.barInPart / 4) % 2 == 1) ? Crash2 : Crash;
            crashBase = 0.78f; // softer musical phrase punctuation
        }
        else if (postFillCrash && ! partStartCrash && r.barInPart >= 8 && ((r.barInPart / 4) % 2 == 0))
        {
            crashVoice = Crash2;
        }

        raws.push_back ({ 0.0, crashVoice, crashBase, kCrash });
        if (! hasHit (raws, 0.0, Kick))
            raws.push_back ({ 0.0, Kick, kAccentVel, kGroove });
    }

    const float humanize = clamp01 (p.humanize);

    if (fillStart >= 0.0 && fillEnd > fillStart)
    {
        removeWhere (raws, [&] (const Raw& x)
        {
            return x.kind != kCrash && x.pos >= fillStart - 1.0e-9 && x.pos < fillEnd - 1.0e-9;
        });

        // Physical hand transition: when humanize is active, occasionally lift the stick off
        // the hat/ride on the final 16th/8th right before a tom/heavy fill starts.
        if (humanize > 0.05f && fillStart >= 0.5 && fillIntensity > 0.4f && barRng.chance (0.45f + 0.35f * humanize))
        {
            removeWhere (raws, [&] (const Raw& x)
            {
                return x.kind == kTime && x.voice != HatPedal
                    && x.pos >= fillStart - 0.26 && x.pos < fillStart - 1.0e-6;
            });
        }

        generateFill (raws, fillStart, fillEnd, fillIntensity, p.fillComplexity, d, barRng);
    }

    // ---------------------------------------------------------------- finalize
    const double jitterSd = humanize * 0.012 * (1.6 - d.tightness);
    const double swingAmount = d.swing * 0.08 * (0.4 + humanize);

    // Kit pieces switched off for this Part. Fills swap toms for snare when toms are off.
    const uint8_t pieces = p.pieces;
    for (auto& x : raws)
    {
        if ((pieces & PieceToms) == 0 && (x.kind == kFill || x.kind == kGrace)
            && (x.voice == TomHigh || x.voice == TomMid || x.voice == TomFloor) && (pieces & PieceSnare) != 0)
            x.voice = Snare;
    }
    removeWhere (raws, [pieces] (const Raw& x) { return (pieces & pieceForVoice (x.voice)) == 0; });

    // Sort by musical grid position before computing human dynamics so consecutive fast-hit
    // phrasing (kick doubles, hand alternation in fills/rolls) is accurate.
    std::stable_sort (raws.begin(), raws.end(), [] (const Raw& a, const Raw& b) { return a.pos < b.pos; });

    // Shared beat-level micro-pocket across the bar (smooth correlated walk so simultaneous limbs
    // like Kick + Hat stay locked together like a real studio take instead of randomly flamming).
    double stepPocket[65] {};
    if (humanize > 0.0f)
    {
        const double pocketStep = humanize * 0.0055 * (1.5 - d.tightness);
        double cur = hum.gauss() * pocketStep * 0.5;
        for (int s = 0; s < 65; ++s)
        {
            cur = cur * 0.62 + hum.gauss() * pocketStep * 0.65;
            cur = std::clamp (cur, -0.014, 0.014);
            stepPocket[s] = cur;
        }
    }

    // Per-kit-piece human dynamic curves (kick & snare sit firmly on top; open hats stay controlled so they never wash out the chorus)
    const float kickDyn      = 0.50f + 0.52f * std::pow (dynamics, 0.70f) + 0.05f * push;
    const float snareDyn     = 0.52f + 0.50f * std::pow (dynamics, 0.72f) + 0.05f * push;
    const float crossDyn     = 0.38f + 0.46f * std::pow (dynamics, 0.85f);
    const float hatDyn       = 0.30f + 0.42f * std::pow (dynamics, 0.85f);
    const float openDyn      = 0.28f + 0.34f * std::pow (dynamics, 0.85f);
    const float rideDyn      = 0.34f + 0.44f * std::pow (dynamics, 0.85f);
    const float bellDyn      = 0.42f + 0.44f * std::pow (dynamics, 0.85f);
    const float crashTimeDyn = 0.38f + 0.42f * std::pow (dynamics, 0.85f);
    const float crashHitDyn  = 0.48f + 0.39f * std::pow (dynamics, 0.80f) + 0.03f * push;
    const float tomTimeDyn   = 0.42f + 0.50f * std::pow (dynamics, 0.80f);
    const float fillDyn      = 0.48f + 0.52f * std::pow (dynamics, 0.75f) + 0.05f * push;

    // Subtle 4-bar phrase energy arc (kept gentle so snare never drops across a velocity sample layer)
    static const float kPhraseArc[4] = { 0.010f, -0.005f, 0.004f, 0.012f };
    const float phraseBoost = kPhraseArc[r.barInPart & 3];

    double lastHandPos = -10.0;
    int handParity = 0; // 0 = strong hand (R), 1 = weak hand (L)

    out.reserve (raws.size());
    for (size_t idx = 0; idx < raws.size(); ++idx)
    {
        const auto& x = raws[idx];
        const bool onBeat = near (x.pos, std::round (x.pos));
        float v = 0.75f;
        float velJitterScale = 0.052f;

        if (x.kind == kGhost)
        {
            // Ghost notes stay genuinely tucked underneath the backbeat at every dynamic level
            v = x.base * (0.72f + 0.42f * dynamics);
            velJitterScale = 0.055f;
        }
        else if (x.kind == kGrace)
        {
            v = x.base * fillDyn;
            velJitterScale = 0.05f;
        }
        else if (x.kind == kCrash)
        {
            // Phrase crashes (base ~0.78) sit softer; primary Part-start / post-fill crashes open warmly (~94..114)
            const float crashScale = x.base >= 0.95f ? 1.0f : 0.84f;
            v = crashHitDyn * crashScale + phraseBoost * 0.5f;
            velJitterScale = 0.038f;
        }
        else if (x.kind == kFill)
        {
            const float rel = 0.84f + (x.base - 0.78f) * (0.55f + 0.45f * d.accent);
            v = fillDyn * rel + phraseBoost;
            if (x.voice == Crash || x.voice == Crash2)
                v = std::min (v, crashHitDyn * 1.02f);

            // Natural R/L alternating hand feel on consecutive fast snare/tom hits
            if (isHandDrum (x.voice))
            {
                if (x.pos - lastHandPos <= 0.27 && x.pos - lastHandPos > 0.01)
                    handParity ^= 1;
                else
                    handParity = 0;
                lastHandPos = x.pos;
                v += (handParity == 0) ? 0.022f : -0.042f;
            }
            velJitterScale = 0.045f;
        }
        else if (x.kind == kGroove && x.voice == Kick)
        {
            // Keep secondary/extra kicks weighty so rock grooves stay punchy (not weak)
            const float rel = 0.89f + (x.base - 0.78f) * (0.36f + 0.16f * d.accent) + 0.04f * push;
            v = kickDyn * rel + phraseBoost;

            // Beat 1 downbeat anchor
            if (x.pos < 0.05)
                v += 0.025f;

            // Human heel-toe / slide contour on fast 16th kick doubles
            if (! onBeat)
            {
                bool leadsIntoKick = false;
                bool followsKick = false;
                for (size_t j = idx + 1; j < raws.size() && raws[j].pos - x.pos <= 0.27; ++j)
                    if (raws[j].voice == Kick && raws[j].pos - x.pos > 0.01)
                        leadsIntoKick = true;
                for (size_t j = idx; j-- > 0 && x.pos - raws[j].pos <= 0.27;)
                    if (raws[j].voice == Kick && x.pos - raws[j].pos > 0.01)
                        followsKick = true;

                if (leadsIntoKick)
                    v *= 0.88f; // lighter pickup stroke into the landing beat
                else if (followsKick)
                    v *= 0.91f; // slight rebound drop on trailing double
            }
            velJitterScale = 0.022f; // rock-solid studio kick consistency
        }
        else if (x.kind == kGroove && x.voice == Snare)
        {
            const bool accentHit = x.base >= 0.95f;
            const float rel = accentHit ? 1.0f : (0.89f + 0.06f * push);
            v = snareDyn * rel + phraseBoost * 0.5f;

            // Subtle human backbeat lean on beat 4 without dropping beat 2 into a softer sample layer
            if (accentHit && near (x.pos, 3.0))
                v += 0.008f;

            // Rapid snare blasts/pickups get subtle R/L hand variation
            if (! accentHit)
            {
                if (x.pos - lastHandPos <= 0.27 && x.pos - lastHandPos > 0.01)
                    handParity ^= 1;
                else
                    handParity = 0;
                lastHandPos = x.pos;
                v += (handParity == 0) ? 0.014f : -0.024f;
            }
            // Tight studio backbeat consistency (~+-2..3 MIDI velocity) so every snare cracks in the same zone
            velJitterScale = accentHit ? 0.016f : 0.026f;
        }
        else if (x.kind == kGroove && x.voice == CrossStick)
        {
            const float rel = 0.86f + (x.base - 0.78f) * (0.45f + 0.35f * d.accent);
            v = crossDyn * rel;
            velJitterScale = 0.045f;
        }
        else
        {
            // Time lane: strong Moeller accent shaping and lower ceiling than kick/snare
            float voiceDyn = hatDyn;
            switch (x.voice)
            {
                case HatOpen:  voiceDyn = openDyn; break;
                case HatPedal: voiceDyn = 0.28f + 0.30f * dynamics; break;
                case Ride:     voiceDyn = rideDyn; break;
                case RideBell: voiceDyn = bellDyn; break;
                case Crash:
                case Crash2:   voiceDyn = crashTimeDyn; break;
                case TomHigh:
                case TomMid:
                case TomFloor: voiceDyn = tomTimeDyn; break;
                default:       voiceDyn = hatDyn; break;
            }

            if (x.voice == HatPedal)
            {
                v = voiceDyn;
            }
            else if (x.voice == Crash || x.voice == Crash2)
            {
                // Realistic crash-riding wash: beat 1 opens, beats 2-4 & 8th upstrokes sit softer so it breathes
                float wash = 0.82f;
                if (x.pos < 0.05)
                    wash = 1.04f;
                else if (onBeat && near (std::fmod (x.pos, 2.0), 0.0))
                    wash = 0.90f;
                else if (! onBeat)
                    wash = 0.68f;
                v = voiceDyn * wash + phraseBoost * 0.4f;
            }
            else
            {
                const float rel = 0.74f + (x.base - 0.78f) * (0.72f + 0.62f * d.accent);
                v = voiceDyn * std::max (0.32f, rel) + phraseBoost * 0.5f;
                // A single momentary open-hat lift on a closed-hat groove gets a touch more presence
                // than continuous chorus open-hat wash so lifts still read clearly.
                if (x.voice == HatOpen && timeVoiceMain == HatClosed)
                    v *= 1.12f;
                // Slight natural wrist lift on hats/ride when landing with the snare backbeat
                if ((x.voice == HatClosed || x.voice == Ride) && isBackbeat (raws, x.pos))
                    v += 0.020f;
                // Two-handed 16th hat shading: soften the 16th right before a snare backbeat as the left hand lifts
                if (x.voice == HatClosed && ! onBeat && isBackbeat (raws, x.pos + 0.25))
                    v *= 0.88f;
            }
            velJitterScale = (x.voice == HatOpen) ? 0.035f : 0.045f;
        }

        v = softCeiling (v);
        v += hum.gauss() * humanize * velJitterScale;
        v = std::min (1.0f, std::max (0.03f, v));

        double t = x.pos;
        if (x.kind != kGrace)
        {
            const int stepIdx = std::clamp ((int) std::llround (x.pos * 4.0), 0, 64);
            const double sharedPocket = stepPocket[stepIdx];
            const double limbScale = (x.voice == Kick || x.voice == Snare || x.voice == Crash || x.voice == Crash2) ? 0.42 : 0.62;
            const double late = lateFor (d, x.voice) * (x.kind == kFill ? 0.5 : 1.0);

            // Subtle forward rush during building fills (typical live drummer excitement into the downbeat)
            double fillPush = 0.0;
            if (x.kind == kFill && fillStart >= 0.0 && fillEnd > fillStart)
            {
                const double prog = std::clamp ((x.pos - fillStart) / (fillEnd - fillStart), 0.0, 1.0);
                fillPush = -humanize * 0.004 * prog;
            }

            t += sharedPocket + late + fillPush + hum.gauss() * jitterSd * limbScale;

            // Swing the "e" and "a" 16ths (not inside fills, which have their own rhythm)
            const double sixteenth = x.pos * 4.0;
            if (x.kind != kFill && near (sixteenth, std::round (sixteenth)) && ((long long) std::llround (sixteenth)) % 2 == 1)
                t += swingAmount;
        }
        if (t < 0.0)
            t = (humanize > 0.0f) ? std::min (0.004, -t * 0.35) : 0.0;
        t = std::min (barLen - 0.001, t);

        out.push_back ({ t, x.voice, v });
    }

    std::stable_sort (out.begin(), out.end(), [] (const Hit& a, const Hit& b) { return a.beat < b.beat; });
}

} // namespace rd
