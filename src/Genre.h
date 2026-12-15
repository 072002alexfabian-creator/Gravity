#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace bob
{
// en este orden se agrupan en la lista
inline const char* const genres[] = { "CITY POP", "J-POP", "POP", "EDM", "HOUSE", "RNB", "DUBSTEP", "DNB", "NEUROFUNK", "JUNGLE" };
constexpr int numGenres = 10;

inline int genreIndex (const juce::String& genre)
{
    for (int i = 0; i < numGenres; ++i) if (genre == genres[i]) return i;
    return numGenres;
}

// por palabras del nombre; vacio si no dice nada
inline juce::String genreFromName (const juce::String& name)
{
    const auto n = name.toLowerCase().removeCharacters (" -_.");
    const std::pair<const char*, const char*> words[] = {
        {"citypop","CITY POP"}, {"jpop","J-POP"}, {"kpop","POP"}, {"neuro","NEUROFUNK"}, {"jungle","JUNGLE"},
        {"dubstep","DUBSTEP"}, {"wobble","DUBSTEP"}, {"dnb","DNB"}, {"d&b","DNB"}, {"drumandbass","DNB"}, {"reese","DNB"},
        {"rnb","RNB"}, {"r&b","RNB"}, {"trap","RNB"}, {"house","HOUSE"}, {"deep","HOUSE"}, {"edm","EDM"}, {"electro","EDM"},
        {"moog","CITY POP"}, {"pop","POP"} };
    for (const auto& w : words)
        if (n.contains (w.first)) return w.second;
    return {};
}

// por como suena: lee las perillas guardadas en el preset
inline juce::String genreFromSound (const juce::XmlElement& xml)
{
    auto value = [&xml] (const char* id, double fallback)
    {
        for (auto* e : xml.getChildIterator())
            if (e->getStringAttribute ("id") == id) return e->getDoubleAttribute ("value", fallback);
        return fallback;
    };
    const double sustain = value ("sustain", 0.6), cutoff = value ("cutoff", 800);
    if (value ("wobble", 0) > 0.05) return "DUBSTEP";
    if (value ("unison", 1) >= 2 && value ("detune", 0) >= 14 && sustain > 0.55)          // reese
        return value ("reso", 0.2) > 0.45 ? "NEUROFUNK" : "DNB";
    if (sustain < 0.15) return value ("punch", 0) > 0.55 ? "POP" : "EDM";                // pluck
    if (value ("chorus", 0) > 0.28 && value ("unison", 1) >= 2) return "J-POP";
    if (sustain > 0.5 && cutoff < 650) return value ("attack", 0.001) > 0.02 || value ("release", 0.1) > 0.15 ? "RNB" : "HOUSE";
    const double wave = value ("wave", 0.3);
    if (wave > 0.35 && wave < 0.8 && value ("envamt", 1) > 1.5) return "CITY POP";
    return "POP";
}

// el genero guardado manda; si no hay, el nombre; si no, el sonido
inline juce::String genreOfPreset (const juce::File& file)
{
    const auto xml = juce::parseXML (file);
    if (xml == nullptr) return "POP";
    const auto saved = xml->getStringAttribute ("genre");
    if (genreIndex (saved) < numGenres) return saved;
    const auto named = genreFromName (file.getFileNameWithoutExtension());
    return named.isNotEmpty() ? named : genreFromSound (*xml);
}

inline void setPresetGenre (const juce::File& file, const juce::String& genre)
{
    if (auto xml = juce::parseXML (file))
    {
        xml->setAttribute ("genre", genre);
        xml->writeTo (file);
    }
}
}
