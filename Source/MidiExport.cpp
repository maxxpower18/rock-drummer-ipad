#include "MidiExport.h"

#include "engine/Generator.h"

namespace MidiExport
{
namespace
{
constexpr int kChannel = 10;
} // namespace

juce::MidiMessageSequence renderPart (const rd::PartSettings& part, int bars, const rd::NoteMap& noteMap,
                                      int velMin, int velMax, int ticksPerQuarter,
                                      int timeSigNum, int timeSigDen)
{
    juce::MidiMessageSequence seq;
    std::vector<rd::Hit> hits;
    const int num = juce::jmax (1, timeSigNum);
    const int den = juce::jmax (1, timeSigDen);
    const double barLength = (double) num * 4.0 / (double) den;
    const double noteLength = ticksPerQuarter / 8.0; // a 32nd note: drums ignore the length

    for (int b = 0; b < bars; ++b)
    {
        rd::BarRequest req;
        req.part = &part;
        req.barInPart = b;
        req.absoluteBar = b;
        req.barLength = barLength;
        rd::generateBar (req, hits);

        for (const auto& h : hits)
        {
            const int note = juce::jlimit (0, 127, noteMap[(size_t) h.voice]);
            const double tick = (b * barLength + h.beat) * ticksPerQuarter;
            const auto vel = (juce::uint8) rd::toMidiVelocity (h.velocity, velMin, velMax);
            seq.addEvent (juce::MidiMessage::noteOn (kChannel, note, vel), tick);
            seq.addEvent (juce::MidiMessage::noteOff (kChannel, note), tick + noteLength);
        }
    }

    seq.sort();
    seq.updateMatchedPairs();
    return seq;
}

bool writePart (const juce::File& file, const juce::String& trackName, const rd::PartSettings& part, int bars,
                const rd::NoteMap& noteMap, int velMin, int velMax,
                int timeSigNum, int timeSigDen)
{
    constexpr int ppq = 960;
    const int num = juce::jmax (1, timeSigNum);
    const int den = juce::jmax (1, timeSigDen);
    const double barLength = (double) num * 4.0 / (double) den;

    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::textMetaEvent (3, trackName), 0.0); // track name
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (num, den), 0.0);
    track.addSequence (renderPart (part, bars, noteMap, velMin, velMax, ppq, num, den), 0.0);
    const double endTick = bars * barLength * ppq;
    track.addEvent (juce::MidiMessage::endOfTrack(), endTick);
    track.updateMatchedPairs();

    juce::MidiFile midi;
    midi.setTicksPerQuarterNote (ppq);
    midi.addTrack (track);

    file.getParentDirectory().createDirectory();
    file.deleteFile();
    juce::FileOutputStream out (file);
    if (! out.openedOk())
        return false;
    const bool ok = midi.writeTo (out, 1);
    out.flush();
    return ok;
}
} // namespace MidiExport
