#include "KitPresets.h"

namespace KitPresets
{
namespace
{
const char* const kExtension = ".rdkit";

juce::File fileFor (const juce::String& name)
{
    return folder().getChildFile (juce::File::createLegalFileName (name.trim()) + kExtension);
}
} // namespace

juce::File folder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Rock Drummer")
        .getChildFile ("Kit Maps");
}

juce::StringArray list()
{
    juce::StringArray names;
    for (const auto& f : folder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + kExtension))
    {
        if (auto xml = juce::XmlDocument::parse (f))
            names.add (xml->getStringAttribute ("name", f.getFileNameWithoutExtension()));
    }
    names.sortNatural();
    return names;
}

bool exists (const juce::String& name)
{
    return fileFor (name).existsAsFile();
}

bool saveToFile (const juce::File& file, const juce::String& name, const rd::NoteMap& map, int velMin, int velMax)
{
    const auto trimmed = name.trim().isNotEmpty() ? name.trim() : file.getFileNameWithoutExtension();
    if (trimmed.isEmpty())
        return false;
    file.getParentDirectory().createDirectory();

    juce::XmlElement xml ("RockDrummerKit");
    xml.setAttribute ("name", trimmed);
    xml.setAttribute ("velMin", velMin);
    xml.setAttribute ("velMax", velMax);
    for (int v = 0; v < rd::NumVoices; ++v)
    {
        auto* e = xml.createNewChildElement ("Drum");
        e->setAttribute ("voice", rd::voiceName (v));
        e->setAttribute ("index", v);
        e->setAttribute ("note", map[(size_t) v]);
    }
    return xml.writeTo (file);
}

bool loadFromXmlString (const juce::String& xmlText, const juce::String& fallbackName,
                        juce::String& outName, rd::NoteMap& map, int& velMin, int& velMax)
{
    auto xml = juce::XmlDocument::parse (xmlText);
    if (xml == nullptr || ! xml->hasTagName ("RockDrummerKit"))
        return false;

    rd::NoteMap m = rd::defaultNoteMap();
    for (auto* e : xml->getChildWithTagNameIterator ("Drum"))
    {
        const int v = e->getIntAttribute ("index", -1);
        if (v >= 0 && v < rd::NumVoices)
            m[(size_t) v] = juce::jlimit (0, 127, e->getIntAttribute ("note", m[(size_t) v]));
    }
    outName = xml->getStringAttribute ("name", fallbackName).trim();
    if (outName.isEmpty())
        outName = fallbackName;
    map = m;
    velMin = juce::jlimit (1, 127, xml->getIntAttribute ("velMin", 1));
    velMax = juce::jlimit (velMin, 127, xml->getIntAttribute ("velMax", 127));
    return true;
}

bool loadFromFile (const juce::File& file, juce::String& outName, rd::NoteMap& map, int& velMin, int& velMax)
{
    return loadFromXmlString (file.loadFileAsString(), file.getFileNameWithoutExtension(), outName, map, velMin, velMax);
}

bool save (const juce::String& name, const rd::NoteMap& map, int velMin, int velMax)
{
    if (name.trim().isEmpty())
        return false;
    if (! folder().createDirectory())
        return false;

    return saveToFile (fileFor (name), name, map, velMin, velMax);
}

bool load (const juce::String& name, rd::NoteMap& map, int& velMin, int& velMax)
{
    juce::String ignoredName;
    return loadFromFile (fileFor (name), ignoredName, map, velMin, velMax);
}

bool remove (const juce::String& name)
{
    return fileFor (name).deleteFile();
}

} // namespace KitPresets
