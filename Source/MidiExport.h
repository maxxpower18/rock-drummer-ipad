// Renders a Part to a standard MIDI file (for "Drag to MIDI").
#pragma once

#include "engine/DrumTypes.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace MidiExport
{
// Builds the drum notes of `bars` bars of the Part (4/4), as the drummer would play
// them from the start of a clip: crash at the start, fills, the end-of-Part fill.
juce::MidiMessageSequence renderPart (const rd::PartSettings& part, int bars, const rd::NoteMap& noteMap,
                                      int velMin, int velMax, int ticksPerQuarter);

// Writes the Part to `file` as a type-1 MIDI file. Returns true on success.
bool writePart (const juce::File& file, const juce::String& trackName, const rd::PartSettings& part, int bars,
                const rd::NoteMap& noteMap, int velMin, int velMax);
} // namespace MidiExport
