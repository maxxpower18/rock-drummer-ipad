// Named kit map presets, saved as small XML files in
// %APPDATA%\Rock Drummer\Kit Maps (shared by every project).
#pragma once

#include "engine/DrumTypes.h"

#include <juce_core/juce_core.h>

namespace KitPresets
{
juce::File folder();
juce::StringArray list();                       // preset names, sorted
bool save (const juce::String& name, const rd::NoteMap& map, int velMin, int velMax);
bool load (const juce::String& name, rd::NoteMap& map, int& velMin, int& velMax);
bool saveToFile (const juce::File& file, const juce::String& name, const rd::NoteMap& map, int velMin, int velMax);
bool loadFromFile (const juce::File& file, juce::String& outName, rd::NoteMap& map, int& velMin, int& velMax);
bool loadFromXmlString (const juce::String& xmlText, const juce::String& fallbackName, juce::String& outName, rd::NoteMap& map, int& velMin, int& velMax);
bool remove (const juce::String& name);
bool exists (const juce::String& name);
} // namespace KitPresets
