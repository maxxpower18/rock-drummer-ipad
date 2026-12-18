#include "Engine.h"

#include <algorithm>
#include <cmath>

namespace rd
{

Engine::Engine()
{
    noteMap = defaultNoteMap();
    pending.reserve (256);
    for (auto& c : cache)
        c.hits.reserve (256);
}

void Engine::prepare (double newSampleRate)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    noteLengthSamples = (long long) (0.04 * sampleRate); // 40 ms drum notes
    reset();
}

void Engine::reset()
{
    activePart = -1;
    hasPendingDownbeat = false;
    pendingDownbeatBar = 0;
    fillHeld = false;
    for (auto& f : fills)
        f.valid = false;
    for (auto& c : cache)
        c.valid = false;
    pending.clear();
    wasPlaying = false;
    uiPlayingPart.store (-1);
    uiFillHeld.store (false);
}

void Engine::setParts (const std::array<PartSettings, kNumParts>& newParts, uint32_t version)
{
    parts = newParts;
    partsVersion = version;
}

void Engine::setNoteMap (const NoteMap& map)
{
    noteMap = map;
}

void Engine::setVelocityRange (int minVelocity, int maxVelocity)
{
    velMin = std::clamp (minVelocity, 1, 127);
    velMax = std::clamp (maxVelocity, velMin, 127);
}

void Engine::setAudition (bool enabled, int part)
{
    audition = enabled;
    auditionPart = std::clamp (part, 0, kNumParts - 1);
}

long long Engine::barAt (double ppq) const
{
    return (long long) std::floor ((ppq - barOrigin) / barLength + 1.0e-9);
}

double Engine::snap16 (double beat) const
{
    return std::round (beat * 4.0) / 4.0;
}

// ---------------------------------------------------------------------------

void Engine::process (const HostInfo& h, int numSamples, std::vector<InEvent>& in, std::vector<OutEvent>& outEvents)
{
    outEvents.clear();
    out = &outEvents;
    host = h;

    // Note-offs before note-ons at the same sample, so back-to-back clips work
    std::stable_sort (in.begin(), in.end(), [] (const InEvent& a, const InEvent& b)
    {
        if (a.sample != b.sample)
            return a.sample < b.sample;
        return ! a.noteOn && b.noteOn;
    });

    if (! host.playing || host.bpm <= 0.0)
    {
        if (wasPlaying)
        {
            flushAllNotes (0);
            activePart = -1;
            hasPendingDownbeat = false;
            fillHeld = false;
            for (auto& f : fills)
                f.valid = false;
        }
        wasPlaying = false;

        // Let other notes through (preserving their MIDI channel)
        for (const auto& e : in)
            if (! (e.note >= kFirstPartNote && e.note < kFirstPartNote + kNumParts) && e.note != kFillNote)
                outEvents.push_back ({ e.sample, e.note, e.noteOn ? std::max (1, e.velocity) : 0, e.channel });

        uiPlayingPart.store (-1);
        uiFillHeld.store (false);
        out = nullptr;
        return;
    }

    beatsPerSample = host.bpm / 60.0 / sampleRate;
    const int num = std::max (1, host.timeSigNumerator);
    const int den = std::max (1, host.timeSigDenominator);
    barLength = (double) num * 4.0 / (double) den;
    barOrigin = host.hasBarStart ? std::fmod (host.barStartPpq, barLength) : 0.0;
    if (barOrigin < 0.0)
        barOrigin += barLength;

    // Jump (loop, relocate): stop ringing notes and forget clip fills
    if (wasPlaying && std::abs (host.ppq - expectedPpq) > 0.01)
    {
        flushAllNotes (0);
        hasPendingDownbeat = false;
        for (auto& f : fills)
            f.valid = false;
        fillHeld = false;
    }

    // If transport just started (or jumped) microscopically past a bar line due to PPQ drift,
    // allow beat-1 hits for that bar to fire at sample 0 instead of being dropped.
    const long long currentBar = barAt (host.ppq);
    if (! wasPlaying || std::abs (host.ppq - expectedPpq) > 0.01)
    {
        const double barStart = barStartPpq (currentBar);
        if (host.ppq > barStart && (host.ppq - barStart) < 0.005)
        {
            hasPendingDownbeat = true;
            pendingDownbeatBar = currentBar;
        }
    }

    // Forget clip fills that are behind us
    for (auto& f : fills)
        if (f.valid && f.bar < currentBar - 1)
            f.valid = false;

    pendingEnding.valid = false;
    int cursor = 0;
    for (const auto& e : in)
    {
        const int s = std::clamp (e.sample, 0, std::max (0, numSamples - 1));
        if (pendingEnding.valid && s != pendingEnding.sample)
            fireEnding();
        renderRange (cursor, s);
        cursor = s;
        handleEvent (e);
    }
    if (pendingEnding.valid)
        fireEnding();
    renderRange (cursor, numSamples);

    // Note-offs that fall inside this block (O(1) swap-and-pop removal)
    for (size_t i = 0; i < pending.size();)
    {
        if (pending[i].samplesLeft < numSamples)
        {
            outEvents.push_back ({ (int) std::max (0LL, pending[i].samplesLeft), pending[i].note, 0, 0 });
            pending[i] = pending.back();
            pending.pop_back();
        }
        else
        {
            pending[i].samplesLeft -= numSamples;
            ++i;
        }
    }

    expectedPpq = host.ppq + numSamples * beatsPerSample;
    wasPlaying = true;

    const int playing = activePart >= 0 ? activePart : (audition ? auditionPart : -1);
    uiPlayingPart.store (playing);
    uiFillHeld.store (fillHeld);
    out = nullptr;
}

void Engine::handleEvent (const InEvent& e)
{
    const double t = host.ppq + e.sample * beatsPerSample;

    // Part selection notes (C-2 .. D#-1)
    if (e.note >= kFirstPartNote && e.note < kFirstPartNote + kNumParts)
    {
        const int part = e.note - kFirstPartNote;
        if (e.noteOn && e.velocity > 0)
        {
            pendingEnding.valid = false; // the next clip starts right away: no ending
            activePart = part;
            // Snap to the nearest bar line if the clip starts very close to one
            const double rel = (t - barOrigin) / barLength;
            const long long nearest = (long long) std::llround (rel);
            const bool snappedToBarStart = std::abs (rel - (double) nearest) * barLength < 0.1;
            partStartBar = snappedToBarStart ? nearest : barAt (t);
            // If the clip note landed just slightly after the bar line (e.g. 1 sample late or PPQ drift),
            // catch beat-1 hits at this sample instead of silently dropping the downbeat.
            if (snappedToBarStart && t > barStartPpq (nearest) && (t - barStartPpq (nearest)) < 0.05)
            {
                hasPendingDownbeat = true;
                pendingDownbeatBar = nearest;
            }
        }
        else if (part == activePart)
        {
            if (parts[(size_t) part].endingHit)
                pendingEnding = { true, e.sample, part };
            activePart = -1;
            hasPendingDownbeat = false;
            fillHeld = false;
        }
        return;
    }

    // Fill note (C0): fill while held, velocity = intensity
    if (e.note == kFillNote)
    {
        if (e.noteOn && e.velocity > 0)
        {
            long long bar = barAt (t);
            double start = snap16 (t - barStartPpq (bar));
            if (start >= barLength - 0.124)
            {
                bar += 1;
                start = 0.0;
            }
            ManualFill f;
            f.valid = true;
            f.bar = bar;
            f.start = std::max (0.0, start);
            f.end = barLength;
            f.intensity = std::clamp ((float) e.velocity / 127.0f, 0.05f, 1.0f);
            storeFill (f);
            fillHeld = true;
            heldFillIntensity = f.intensity;
            fillCurrentBar = bar;
        }
        else if (fillHeld)
        {
            fillHeld = false;
            if (auto* f = findFillMutable (fillCurrentBar))
            {
                const double rel = t - barStartPpq (fillCurrentBar);
                if (rel < barLength - 1.0e-6)
                    f->end = std::min (barLength, std::max (f->start + 0.25, snap16 (rel)));
            }
        }
        return;
    }

    // Anything else passes straight through to the drum track (preserving original channel)
    out->push_back ({ e.sample, e.note, e.noteOn ? std::max (1, e.velocity) : 0, e.channel });
}

void Engine::renderRange (int s0, int s1)
{
    if (s1 <= s0)
        return;

    int part = activePart;
    long long partStart = partStartBar;
    if (part < 0)
    {
        if (! audition)
            return;
        part = auditionPart;
        partStart = 0;
    }

    const double t0 = host.ppq + s0 * beatsPerSample;
    const double t1 = host.ppq + s1 * beatsPerSample;
    const long long b0 = barAt (t0);
    const long long b1 = (long long) std::floor ((t1 - barOrigin) / barLength - 1.0e-9); // last bar that starts before t1

    for (long long b = b0; b <= b1; ++b)
    {
        if (b < partStart)
            continue;

        // A held fill note keeps filling into the following bars
        if (fillHeld && b > fillCurrentBar)
        {
            ManualFill f;
            f.valid = true;
            f.bar = b;
            f.start = 0.0;
            f.end = barLength;
            f.intensity = heldFillIntensity;
            storeFill (f);
            fillCurrentBar = b;
        }

        const auto& hits = hitsForBar (part, b, partStart);
        const double barStart = barStartPpq (b);
        const bool catchDownbeat = hasPendingDownbeat && b == pendingDownbeatBar;
        for (const auto& hit : hits)
        {
            const double at = barStart + hit.beat;
            if (catchDownbeat && at < t0 && at >= barStart - 1.0e-6 && (t0 - at) < 0.05)
            {
                emitNote (s0, hit.voice, hit.velocity);
                continue;
            }
            if (at < t0 || at >= t1)
                continue;
            const int sample = std::clamp (s0 + (int) std::llround ((at - t0) / beatsPerSample), s0, s1 - 1);
            emitNote (sample, hit.voice, hit.velocity);
        }
        if (catchDownbeat)
            hasPendingDownbeat = false;
    }
}

const std::vector<Hit>& Engine::hitsForBar (int part, long long bar, long long partStart)
{
    const ManualFill* fThis = findFill (bar);
    const ManualFill* fPrev = findFill (bar - 1);
    const ManualFill none;

    auto sameFill = [] (const ManualFill& a, const ManualFill& b)
    {
        return a.valid == b.valid && (! a.valid || (a.bar == b.bar && a.start == b.start && a.end == b.end && a.intensity == b.intensity));
    };

    for (auto& c : cache)
    {
        if (c.valid && c.part == part && c.bar == bar && c.partStart == partStart && c.version == partsVersion
            && c.barLength == barLength && sameFill (c.fillThis, fThis ? *fThis : none)
            && sameFill (c.fillPrev, fPrev ? *fPrev : none))
            return c.hits;
    }

    auto& c = cache[(size_t) cacheNext];
    cacheNext = (cacheNext + 1) % (int) cache.size();

    c.valid = true;
    c.part = part;
    c.bar = bar;
    c.partStart = partStart;
    c.version = partsVersion;
    c.barLength = barLength;
    c.fillThis = fThis ? *fThis : none;
    c.fillPrev = fPrev ? *fPrev : none;

    BarRequest req;
    req.part = &parts[(size_t) part];
    req.barInPart = (int) std::min<long long> (bar - partStart, 1 << 20);
    req.absoluteBar = bar;
    req.barLength = barLength;
    req.fillThisBar = fThis;
    req.fillPreviousBar = fPrev;
    generateBar (req, c.hits);
    return c.hits;
}

void Engine::emitNote (int sample, int voice, float velocity)
{
    if (voice < 0 || voice >= NumVoices)
        return;
    const int note = std::clamp (noteMap[(size_t) voice], 0, 127);
    const int vel = toMidiVelocity (velocity, velMin, velMax);

    // Deduplicate simultaneous drum hits on the same MIDI note & sample (keep the louder hit)
    for (size_t i = out->size(); i-- > 0;)
    {
        auto& prev = (*out)[i];
        if (prev.sample == sample && prev.note == note && prev.channel == 0 && prev.velocity > 0)
        {
            prev.velocity = std::max (prev.velocity, vel);
            return;
        }
    }

    // Re-trigger: end the previous note on this pitch first (O(1) swap-and-pop)
    for (size_t i = 0; i < pending.size(); ++i)
    {
        if (pending[i].note == note)
        {
            out->push_back ({ sample, note, 0, 0 });
            pending[i] = pending.back();
            pending.pop_back();
            break;
        }
    }

    out->push_back ({ sample, note, vel, 0 });
    pending.push_back ({ sample + noteLengthSamples, note });
}

void Engine::fireEnding()
{
    const auto ending = pendingEnding;
    pendingEnding.valid = false;
    if (! ending.valid || activePart >= 0)
        return;

    // Not at the end of a loop: Live ends and restarts the clip there
    const double t = host.ppq + ending.sample * beatsPerSample;
    if (host.looping && std::abs (t - host.loopEndPpq) < 0.05)
        return;

    const auto& p = parts[(size_t) ending.part];
    const float dyn = std::clamp (p.dynamics, 0.0f, 1.0f);
    const float crashVel = 0.52f + 0.37f * std::pow (dyn, 0.80f); // resonant studio crash (~106-114 at high dyn)
    const float kickVel  = 0.62f + 0.36f * std::pow (dyn, 0.75f);
    if ((p.pieces & PieceCymbals) != 0)
        emitNote (ending.sample, Crash, crashVel);
    if ((p.pieces & PieceKick) != 0)
        emitNote (ending.sample, Kick, kickVel);
}

void Engine::flushAllNotes (int sample)
{
    if (out != nullptr)
        for (const auto& p : pending)
            out->push_back ({ sample, p.note, 0, 0 });
    pending.clear();
}

const ManualFill* Engine::findFill (long long bar) const
{
    for (const auto& f : fills)
        if (f.valid && f.bar == bar)
            return &f;
    return nullptr;
}

ManualFill* Engine::findFillMutable (long long bar)
{
    for (auto& f : fills)
        if (f.valid && f.bar == bar)
            return &f;
    return nullptr;
}

void Engine::storeFill (const ManualFill& f)
{
    if (auto* existing = findFillMutable (f.bar))
    {
        *existing = f;
        return;
    }
    fills[(size_t) fillWriteIndex] = f;
    fillWriteIndex = (fillWriteIndex + 1) % (int) fills.size();
}

} // namespace rd
