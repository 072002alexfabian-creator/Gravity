#include "Plugin.h"
#include <BinaryData.h>

namespace
{
struct Spec { const char* id; const char* name; float lo, hi, skewMid; };
// mismo orden que bob::Params
const Spec specs[22] = {
    {"punch","Punch",0,1,0}, {"grosor","Grosor",0,1,0}, {"wave","Onda",0,1,0},
    {"lp","LP",60,18000,1200}, {"hp","HP",20,1000,120}, {"chorus","Chorus",0,1,0},
    {"unison","Unison",1,8,0}, {"detune","Desafinado",0,50,0}, {"sub","Sub",0,1,0},
    {"cutoff","Filtro",60,8000,700}, {"reso","Resonancia",0,0.9f,0}, {"envamt","Env filtro",0,5,0},
    {"decay","Decay",0.02f,2,0.3f}, {"sustain","Sustain",0,1,0}, {"release","Release",0.01f,2,0.2f},
    {"glide","Glide",0,0.3f,0}, {"attack","Attack",0.001f,2,0.15f}, {"oct","Octava",-3,3,0}, {"level","Nivel",0.2f,1,0}, {"bounce","Noise",0,1,0}, {"wobble","Wobble",0,1,0}, {"moog","Moog",0,1,0}
};

struct FxSpec { const char* id; const char* name; float lo, hi, mid, def; const char* choices; };
// mismo orden que bob::FxParams
const FxSpec fxSpecs[bob::numFx] = {
    {"hyperOn","Hyper",0,1,0,0,nullptr}, {"rate","Hyper Rate",0,1,0,0.4f,nullptr}, {"hdetune","Hyper Detune",0,1,0,0.35f,nullptr},
    {"voices","Hyper Unison",1,7,0,4,nullptr}, {"hmix","Hyper Mix",0,1,0,0.5f,nullptr},
    {"dimOn","Dimension",0,1,0,0,nullptr}, {"size","Dimension Size",0,1,0,0.5f,nullptr}, {"dmix","Dimension Mix",0,1,0,0.4f,nullptr},
    {"eqOn","EQ",0,1,0,0,nullptr},
    {"f1","EQ Freq 1",30,2000,200,120,nullptr}, {"q1","EQ Q 1",0.3f,8,1,0.7f,nullptr}, {"g1","EQ Gain 1",-18,18,0,0,nullptr},
    {"f2","EQ Freq 2",300,16000,3000,3000,nullptr}, {"q2","EQ Q 2",0.3f,8,1,0.7f,nullptr}, {"g2","EQ Gain 2",-18,18,0,0,nullptr},
    {"distOn","Distorsion",0,1,0,0,nullptr}, {"type","Tipo",0,4,0,0,"Tube,Tape,Soft,Hard,Fold"},
    {"drive","Drive",0,1,0,0.35f,nullptr}, {"distmix","Dist Mix",0,1,0,1,nullptr},
    {"fmode","Filtro",0,2,0,0,"Off,Pre,Post"}, {"ftype","Tipo filtro",0,2,0,0,"LP,BP,HP"},
    {"ffreq","Dist Freq",40,12000,700,330,nullptr}, {"fq","Dist Q",0.3f,8,1.5f,1.9f,nullptr},
    {"width","Wider",0,1,0,0,nullptr},
    {"shape1","EQ Forma 1",0,2,0,1,"Shelf,Bell,Cut"}, {"shape2","EQ Forma 2",0,2,0,1,"Shelf,Bell,Cut"},
    {"kickOn","Click y Stereo",0,1,0,1,nullptr},
    {"clickType","Tipo de click",0,4,0,0,"EDM,Pop,RnB,DnB,House"}
};

struct LayerSpec { const char* id; const char* name; float lo, hi, def; };
const LayerSpec layerSpecs[9] = { {"layerOn","Capa 3",0,1,0}, {"lwave","Capa 3 Onda",0,1,0}, {"loct","Capa 3 Octava",-1,3,0},
                                  {"lwidth","Capa 3 Ancho",0,1,0}, {"lvol","Capa 3 Volumen",0,1,0},
                                  {"lsub","Mas Sub",0,1,0}, {"subOn","Sub",0,1,0}, {"slo","Sub Minimo Hz",20,240,30}, {"shi","Sub Maximo Hz",20,240,60} };

float presetValue (int preset, int i)
{
    return reinterpret_cast<const float*> (&bob::presets[preset].p)[i];
}

juce::AudioParameterFloatAttributes shortText()
{
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return std::abs (v) >= 100.0f ? juce::String (juce::roundToInt (v)) : juce::String (v, 2); });
}

juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int i = 0; i < 22; ++i)
    {
        juce::NormalisableRange<float> r (specs[i].lo, specs[i].hi, juce::String (specs[i].id) == "oct" ? 1.0f : 0.0f);
        if (specs[i].skewMid > 0) r.setSkewForCentre (specs[i].skewMid);
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { specs[i].id, 1 },
                                                            specs[i].name, r, presetValue (0, i), shortText()));
    }
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "classic", 1 }, "Motor clasico", true));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "gain", 1 }, "Gain",
                                                        juce::NormalisableRange<float> (-24.0f, 6.0f), 0.0f, shortText()));
    for (const auto& f : fxSpecs)
    {
        const juce::ParameterID id { f.id, 1 };
        if (f.choices != nullptr)
            l.add (std::make_unique<juce::AudioParameterChoice> (id, f.name,
                       juce::StringArray::fromTokens (f.choices, ",", ""), (int) f.def));
        else if (juce::String (f.id).endsWith ("On"))
            l.add (std::make_unique<juce::AudioParameterBool> (id, f.name, f.def > 0.5f));
        else
        {
            juce::NormalisableRange<float> r (f.lo, f.hi, juce::String (f.id) == "voices" ? 1.0f : 0.0f);
            if (f.mid > 0) r.setSkewForCentre (f.mid);
            l.add (std::make_unique<juce::AudioParameterFloat> (id, f.name, r, f.def, shortText()));
        }
    }
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "layerOn", 1 }, "Capa 3", false));
    for (int i = 1; i < 9; ++i)
    {
        const auto& s = layerSpecs[i];
        if (i == 6) { l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { s.id, 1 }, s.name, false)); continue; }
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { s.id, 1 }, s.name,
                   juce::NormalisableRange<float> (s.lo, s.hi, (i == 2 || i >= 7) ? 1.0f : 0.0f), s.def, shortText()));
    }
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "bassLow", 1 }, "Bajo Grave",
               juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, shortText()));
    return l;
}
}

BobBass::BobBass()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BOB", layout())
{
    for (int i = 0; i < 22; ++i) raw[(size_t) i] = apvts.getRawParameterValue (specs[i].id);
    gainDb = apvts.getRawParameterValue ("gain");
    classicMode = apvts.getRawParameterValue ("classic");
    for (int i = 0; i < bob::numFx; ++i) fxRaw[(size_t) i] = apvts.getRawParameterValue (fxSpecs[i].id);
    for (int i = 0; i < 9; ++i) layerRaw[i] = apvts.getRawParameterValue (layerSpecs[i].id);
    bassLowRaw = apvts.getRawParameterValue ("bassLow");
    applyPreset (0);
    userName = factoryId (0);
    installPresets (false);
}

void BobBass::setValue (const char* id, float value)
{
    auto* p = apvts.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (value));
}

std::vector<std::pair<juce::String, float>> BobBass::presetValues (int index) const
{
    std::vector<std::pair<juce::String, float>> v;
    for (int i = 0; i < 22; ++i) v.push_back ({ specs[i].id, presetValue (index, i) });
    v.push_back ({ "gain", bob::presets[index].layer.gain });
    v.push_back ({ "classic", 1.0f });
    for (const auto& spec : fxSpecs)
    {
        auto* p = apvts.getParameter (spec.id);
        v.push_back ({ spec.id, p->convertFrom0to1 (p->getDefaultValue()) });
    }
    auto put = [&v] (const char* id, float value) { for (auto& e : v) if (e.first == id) e.second = value; };
    const auto& f = bob::presets[index].fx;
    if (f.hyper > 0) { put ("hyperOn", 1); put ("hmix", f.hyper); }
    if (f.dim > 0)   { put ("dimOn", 1);   put ("dmix", f.dim); }
    if (f.drive > 0) { put ("distOn", 1);  put ("drive", f.drive); put ("type", (float) f.type); put ("distmix", 0.5f); }
    if (std::abs (f.low) + std::abs (f.high) > 0) { put ("eqOn", 1); put ("f1", 45.0f); put ("g1", f.low); put ("g2", f.high); }
    put ("width", f.width);
    put ("clickType", (float) f.click);
    const auto& layer3 = bob::presets[index].layer;       // los originales la llevan apagada
    const float values[9] = { layer3.volume > 0 ? 1.0f : 0.0f, layer3.wave, layer3.oct, layer3.width, layer3.volume, layer3.sub,
                              layer3.sub > 0 ? 1.0f : 0.0f, 30.0f, 60.0f };
    for (int i = 0; i < 9; ++i) v.push_back ({ layerSpecs[i].id, values[i] });
    v.push_back ({ "bassLow", 0.0f });
    return v;
}

void BobBass::applyPreset (int index)
{
    for (const auto& e : presetValues (index)) setValue (e.first.toRawUTF8(), e.second);
}

juce::File BobBass::dataFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("NewBass");
}

juce::File BobBass::presetRoot()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("New Bass").getChildFile ("Presets");
}

juce::String BobBass::factoryId (int index)
{
    const juce::String name (bob::presets[index].name);
    return name.upToFirstOccurrenceOf (" - ", false, false) + "/" + name;
}

void BobBass::installPresets (bool restore)
{
    const auto marker = dataFolder().getChildFile ("carpeta_presets.txt");
    const bool firstTime = ! marker.existsAsFile();
    // cuantos originales ya se escribieron alguna vez ("ok" = los 35 de antes)
    const int known = firstTime ? 0 : marker.loadFileAsString().trim() == "ok" ? 35 : marker.loadFileAsString().getIntValue();
    const bool complete = restore || firstTime || ! presetRoot().isDirectory();
    if (! complete && known >= bob::numPresets) return;   // respeta lo que el usuario movio o borro

    const auto existing = presetList();
    for (int i = complete ? 0 : known; i < bob::numPresets; ++i)
    {
        const juce::String name (bob::presets[i].name);
        bool there = false;                          // tambien si lo movio a otra carpeta
        for (const auto& id : existing)
            there = there || id.fromLastOccurrenceOf ("/", false, false) == name || id == name;
        const auto file = presetFile (factoryId (i));
        if (there || file.getParentDirectory().createDirectory().failed()) continue;
        juce::XmlElement xml (apvts.state.getType().toString());
        xml.setAttribute ("genre", bob::presets[i].genre);
        for (const auto& e : presetValues (i))
        {
            auto* child = xml.createNewChildElement ("PARAM");
            child->setAttribute ("id", e.first);
            child->setAttribute ("value", e.second);
        }
        xml.writeTo (file);
    }
    const auto mine = presetRoot().getChildFile ("Mis presets");
    if (mine.createDirectory().failed()) return;
    if (firstTime)                       // los que guardo con la version anterior
        for (const auto& old : dataFolder().getChildFile ("Presets").findChildFiles (juce::File::findFiles, false, "*.xml"))
            if (! mine.getChildFile (old.getFileName()).exists())
                old.copyFileTo (mine.getChildFile (old.getFileName()));
    if (dataFolder().createDirectory().wasOk()) marker.replaceWithText (juce::String (bob::numPresets));
}

juce::StringArray BobBass::presetList()
{
    auto rank = [] (const juce::String& id)
    {
        const char* folders[] = { "Deep", "Tube", "Pluck", "Electro", "Reese" };
        const auto folder = id.upToLastOccurrenceOf ("/", false, false);
        for (int i = 0; i < 5; ++i) if (folder == folders[i]) return i;
        return folder == "Mis presets" ? 6 : 5;
    };
    auto order = [] (const juce::String& id)
    {
        const auto name = id.fromLastOccurrenceOf ("/", false, false);
        for (int i = 0; i < bob::numPresets; ++i) if (name == bob::presets[i].name) return i;
        return bob::numPresets;
    };
    const auto root = presetRoot();
    std::vector<juce::String> ids;
    for (const auto& f : root.findChildFiles (juce::File::findFiles, true, "*.xml"))
        ids.push_back (f.getRelativePathFrom (root).replaceCharacter ('\\', '/').upToLastOccurrenceOf (".", false, false));
    std::sort (ids.begin(), ids.end(), [&] (const juce::String& a, const juce::String& b)
    {
        if (rank (a) != rank (b)) return rank (a) < rank (b);
        const auto fa = a.upToLastOccurrenceOf ("/", false, false), fb = b.upToLastOccurrenceOf ("/", false, false);
        if (fa != fb) return fa.compareNatural (fb) < 0;
        if (order (a) != order (b)) return order (a) < order (b);
        return a.compareNatural (b) < 0;
    });
    juce::StringArray result;
    for (const auto& id : ids) result.add (id);
    return result;
}

juce::StringArray BobBass::readList (const juce::String& file)
{
    juce::StringArray lines;
    dataFolder().getChildFile (file).readLines (lines);
    lines.removeEmptyStrings();
    return lines;
}

void BobBass::setInList (const juce::String& file, const juce::String& name, bool in)
{
    auto lines = readList (file);
    lines.removeString (name);
    if (in) lines.add (name);
    const auto target = dataFolder().getChildFile (file);
    target.getParentDirectory().createDirectory();
    target.replaceWithText (lines.joinIntoString ("\n"));
}

// preset o proyecto guardado; las versiones viejas usaban octavas
bool BobBass::isClassic (const juce::ValueTree& state, const juce::String& id)
{
    bool newSound = false;
    for (const auto& child : state)
    {
        const auto param = child.getProperty ("id").toString();
        if (param == "classic") return (float) child.getProperty ("value", 1.0f) > 0.5f;
        newSound = newSound || param == "wobble";
    }
    const auto name = id.fromLastOccurrenceOf ("/", false, false);
    for (const auto& preset : bob::presets)
        if (name == preset.name) return true;            // los 35 originales
    return ! newSound;                                   // guardado con una version anterior
}

void BobBass::applyState (const juce::ValueTree& state)
{
    bool hasSubOn = false;
    for (const auto& child : state)
        if (child.getProperty ("id").toString() == "subOn") hasSubOn = true;
    for (const auto& child : state)
    {
        if (! child.hasProperty ("value")) continue;     // sin valor = el de siempre
        auto id = child.getProperty ("id").toString();
        float value = (float) child.getProperty ("value");
        if (id == "cents") { id = "oct"; value = std::round (value / 1200.0f); }
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    }
    if (! hasSubOn && layerRaw[5] != nullptr)
    {
        auto* sub = apvts.getParameter ("subOn");
        sub->setValueNotifyingHost (apvts.getRawParameterValue ("lsub")->load() > 0.0f ? 1.0f : 0.0f);
    }
}

void BobBass::resetFx()
{
    for (const auto& s : layerSpecs)                      // un preset sin capa la deja apagada
    {
        auto* p = apvts.getParameter (s.id);
        p->setValueNotifyingHost (p->getDefaultValue());
    }
    apvts.getParameter ("bassLow")->setValueNotifyingHost (0.0f);
    for (const auto& f : fxSpecs)
    {
        auto* p = apvts.getParameter (f.id);
        p->setValueNotifyingHost (p->getDefaultValue());
    }
}

void BobBass::setCurrentProgram (int index)
{
    index = juce::jlimit (0, bob::numPresets - 1, index);
    if (index == program.load()) return;   // no pisar los ajustes del usuario
    program = index;
    userName = factoryId (index);
    applyPreset (index);
}

bool BobBass::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    const auto id = "Mis presets/" + clean;
    const auto target = presetFile (id);
    if (clean.isEmpty() || target.getParentDirectory().createDirectory().failed()) return false;
    auto xml = apvts.copyState().createXml();
    if (xml == nullptr) return false;
    // genero: el que ya tenia, el que diga el nombre, o el del preset del que partio
    auto genre = userName == id && target.existsAsFile() ? bob::genreOfPreset (target) : bob::genreFromName (clean);
    if (genre.isEmpty())
        genre = presetFile (userName).existsAsFile() ? bob::genreOfPreset (presetFile (userName)) : juce::String ("POP");
    xml->setAttribute ("genre", genre);
    if (! xml->writeTo (target)) return false;
    userName = id;
    return true;
}

bool BobBass::loadUserPreset (const juce::String& name)
{
    auto xml = juce::parseXML (presetFile (name));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType().toString())) return false;
    const auto state = juce::ValueTree::fromXml (*xml);
    resetFx();
    setValue ("wobble", 0.0f);
    setValue ("moog", 0.0f);
    applyState (state);
    const bool classic = isClassic (state, name);
    setValue ("classic", classic ? 1.0f : 0.0f);
    // los originales escritos por la version anterior llevaban +2 dB
    if (classic && ! state.getChildWithProperty ("id", "classic").isValid()
        && state.getChildWithProperty ("id", "wobble").isValid())
        setValue ("gain", 0.0f);
    userName = name;
    return true;
}

void BobBass::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    keys.processNextMidiBuffer (midi, 0, n, true);
    buffer.clear();

    bob::Params p;
    auto* values = reinterpret_cast<float*> (&p);
    for (int i = 0; i < 22; ++i) values[i] = raw[(size_t) i]->load();

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    bob::FxParams e;
    auto* fxValues = reinterpret_cast<float*> (&e);
    for (int i = 0; i < bob::numFx; ++i) fxValues[i] = fxRaw[(size_t) i]->load();
    if (e.kickOn < 0.5f) { p.bounce = 0.0f; e.width = 0.0f; }     // comparar con y sin

    p.clickType = e.clickType;
    if ((int) subBuffer.size() < n) subBuffer.resize ((size_t) n);

    const bool classic = classicMode->load() > 0.5f;
    bobc::Params cp;
    bobc::FxParams ce;
    static_assert (sizeof (bobc::Params) <= sizeof (bob::Params) && sizeof (bobc::FxParams) <= sizeof (bob::FxParams));
    std::memcpy (&cp, &p, sizeof (float) * 20);          // mismos controles, en el mismo orden
    cp.clickType = p.clickType;
    std::memcpy (&ce, &e, sizeof (ce));
    if (classic != wasClassic)
    {
        if (classic) { classicEngine.reset(); classicFx.reset(); }
        else         { engine.reset(); fx.reset(); }
        wasClassic = classic;
    }
    const bool soloL = solo.load(), soloS = soloSub.load();
    const bool layerHeard = layerRaw[0]->load() > 0.5f && ! (soloS && ! soloL);
    engine.deepLo = classicEngine.deepLo = layerRaw[7]->load();
    engine.deepHi = classicEngine.deepHi = layerRaw[8]->load();
    bob::Layer::Controls lc { layerHeard ? layerRaw[4]->load() : 0.0f, layerRaw[1]->load(), layerRaw[3]->load(),
                              juce::roundToInt (layerRaw[2]->load()) + juce::roundToInt (p.oct),
                              p.attack, p.decay, p.sustain, p.release, p.glide };
    if ((int) layerLeft.size() < n) { layerLeft.resize ((size_t) n); layerRight.resize ((size_t) n); }
    std::fill (layerLeft.begin(), layerLeft.end(), 0.0f);
    std::fill (layerRight.begin(), layerRight.end(), 0.0f);
    if ((int) deepBuffer.size() < n) deepBuffer.resize ((size_t) n);
    std::fill (deepBuffer.begin(), deepBuffer.end(), 0.0f);
    auto draw = [&] (int from, int count)
    {
        layer.render (layerLeft.data() + from, layerRight.data() + from, count, lc);
        engine.deepOut = deepBuffer.data() + from;
        classicEngine.deepOut = deepBuffer.data() + from;
        if (classic) classicEngine.render (l + from, r + from, count, cp);
        else         engine.render (l + from, r + from, subBuffer.data() + from, count, p);
    };

    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (pos, n, meta.samplePosition);
        draw (pos, at - pos);
        pos = at;
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            const int note = m.getNoteNumber();
            const float v = m.getFloatVelocity();
            if (p.glide < 0.005f)   // CUT SELF incluido; con glide las notas se deslizan
            { engine.cut (note, v); classicEngine.cut (note, v); layer.cut (note, v); }
            else                { engine.noteOn (note, v); classicEngine.noteOn (note, v); layer.noteOn (note, v); }
            lastNote = note;
        }
        else if (m.isNoteOff()) { engine.noteOff (m.getNoteNumber()); layer.noteOff (m.getNoteNumber()); classicEngine.noteOff (m.getNoteNumber()); }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { engine.allOff(); layer.allOff(); classicEngine.allOff(); }
    }
    draw (pos, n - pos);

    if (classic) classicFx.process (l, r, n, ce);
    else
    {
        fx.process (l, r, n, e);
        master.process (l, r, subBuffer.data(), n, p.hp, p.lp);
    }
    {   // MAS SUB y SOLO; el bajo conserva su volumen y el sub se suma debajo
        float deepTarget = layerRaw[6]->load() > 0.5f && ! (soloL && ! soloS) ? layerRaw[5]->load() : 0.0f;
        deepTarget *= 1.0f + 0.3f * deepTarget;                 // la parte alta de la perilla sube un poco mas: al 100% el pico llega casi a 0 dB
        if (p.hp > 25.0f) deepTarget /= 1.0f + std::pow (p.hp / 40.0f, 4.0f);     // el HP tambien lo cierra
        const float baseTarget = (soloL || soloS) ? 0.0f : 1.0f;
        const double rate = juce::jmax (8000.0, getSampleRate());
        const float smooth = (float) (1.0 - std::exp (-1.0 / (0.01 * rate)));
        const float lowTarget = (soloL || soloS) ? 0.0f : bassLowRaw->load();
        {   // filtro de 2 polos a 100 Hz (Butterworth) para separar el grave del bajo
            const double w = 2.0 * 3.14159265358979 * 85.0 / rate, cw = std::cos (w), al = std::sin (w) / 1.41421356;
            const double a0 = 1.0 + al;
            lowB[0] = (float) ((1.0 - cw) * 0.5 / a0); lowB[1] = (float) ((1.0 - cw) / a0); lowB[2] = lowB[0];
            lowA[0] = (float) (-2.0 * cw / a0); lowA[1] = (float) ((1.0 - al) / a0);
        }
        if (deepTarget > 0 || lowTarget > 0 || lowNow > 1.0e-5f || deepNow > 1.0e-5f || baseTarget < 1.0f || baseNow < 0.9999f)
        {
            float* out[2] = { l, r };
            for (int i = 0; i < n; ++i)
            {
                deepNow += (deepTarget - deepNow) * smooth;
                baseNow += (baseTarget - baseNow) * smooth;
                lowNow += (lowTarget - lowNow) * smooth;
                const float sub = deepBuffer[(size_t) i] * deepNow * 0.78f;       // al 100%: pico ~ -2.5 dB, sin freno: manda la perilla
                for (int c = 0; c < 2; ++c)
                {
                    float x = out[c][i];
                    if (lowNow > 1.0e-5f)                          // BAJO GRAVE: baja solo el grave del bajo (< 100 Hz), hasta -12 dB
                    {
                        float lp = x;
                        for (int st = 0; st < 2; ++st)             // dos etapas: corta firme y no toca lo de 150 Hz para arriba
                        {
                            auto& z = lowZ[c][st];
                            const float in = lp;
                            lp = lowB[0] * in + z[0];
                            z[0] = lowB[1] * in - lowA[0] * lp + z[1];
                            z[1] = lowB[2] * in - lowA[1] * lp;
                        }
                        x -= lp * lowNow * 0.75f;
                    }
                    out[c][i] = x * baseNow + sub;
                }
            }
        }
        else { deepNow = 0; baseNow = 1; lowNow = 0; for (auto& a : lowZ) for (auto& b : a) b[0] = b[1] = 0; }
    }
    buffer.addFrom (0, 0, layerLeft.data(), n);
    buffer.addFrom (1, 0, layerRight.data(), n);
    const float gain = juce::Decibels::decibelsToGain (gainDb->load());
    buffer.applyGainRamp (0, n, lastGain, gain);      // sin chasquidos al moverla
    lastGain = gain;
    for (int c = 0; c < 2; ++c)                       // nunca pasa de 0 dB
    {
        auto* out = buffer.getWritePointer (c);
        for (int i = 0; i < n; ++i) out[i] = bob::softLimit (out[i]);
    }
    level = juce::jmax (level.load(), buffer.getMagnitude (0, n));
}

void BobBass::getStateInformation (juce::MemoryBlock& data)
{
    auto state = apvts.copyState();
    state.setProperty ("program", program.load(), nullptr);
    state.setProperty ("theme", theme.load(), nullptr);
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("user", userName, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, data);
}

void BobBass::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (! state.hasType (apvts.state.getType())) return;
        program = juce::jlimit (0, bob::numPresets - 1, (int) state.getProperty ("program", 0));
        theme = juce::jlimit (0, 7, (int) state.getProperty ("theme", 0));
        zoom = juce::jlimit (50, 100, (int) state.getProperty ("zoom", 100));
        userName = state.getProperty ("user", "").toString();
        if (userName.isEmpty())               userName = factoryId (program.load());
        else if (! userName.containsChar ('/')) userName = "Mis presets/" + userName;
        const bool classic = isClassic (state, userName);
        apvts.replaceState (state);
        applyState (state);
        setValue ("classic", classic ? 1.0f : 0.0f);
    }
}

//==============================================================================
namespace
{
struct Theme { const char* name; juce::uint32 bg, panel, ink, accent, accent2; };
const Theme themes[] = {
    { "PLOMO",  0xff666b73, 0xff4b5058, 0xfff6f4ee, 0xffffd166, 0xffff8f6b },
    { "NEGRO",  0xff222224, 0xff161618, 0xffeeebe3, 0xff3f9bff, 0xff3ddc5a },
    { "CUADROS", 0xfffaf4d0, 0xfffffbe6, 0xff2b1d12, 0xffc85a00, 0xff2f6fb0 },
    { "MARINO",  0xff0d203a, 0xff081528, 0xfffaf4d0, 0xfff6cf80, 0xffff8a70 },
    { "ROBLE",   0xffdcb98a, 0xffeed6ae, 0xff3a2210, 0xffa8501a, 0xff2f6f8f },
    { "NOGAL",   0xff8a4c17, 0xff5e300c, 0xfffbe9c6, 0xffffc857, 0xffff8f5a },
    { "LIMA CLARO", 0xfff0f0ea, 0xffffffff, 0xff17181a, 0xff8fbf00, 0xff17181a },
    { "LIMA NEGRO", 0xff17181a, 0xff25272b, 0xfff0f0ea, 0xffccff00, 0xffa8d400 } };
constexpr int numThemes = (int) (sizeof (themes) / sizeof (themes[0]));

juce::Typeface::Ptr dinFace()
{
    static auto face = juce::Typeface::createSystemTypefaceFor (BinaryData::DDINCondensedBold_ttf,
                                                                (size_t) BinaryData::DDINCondensedBold_ttfSize);
    return face;
}

juce::Font din (float height) { return juce::Font (juce::FontOptions (dinFace()).withHeight (height)); }

// Texto mas grueso: rellena la letra y ademas repasa su contorno
void thick (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, juce::Justification just)
{
    const auto font = g.getCurrentFont();
    juce::GlyphArrangement glyphs;
    glyphs.addFittedText (font, text, r.getX(), r.getY(), r.getWidth(), r.getHeight(), just, 1);
    juce::Path p;
    glyphs.createPath (p);
    g.fillPath (p);
    g.strokePath (p, juce::PathStrokeType (font.getHeight() * 0.045f, juce::PathStrokeType::curved));
}

void thick (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r, juce::Justification just)
{
    thick (g, text, r.toFloat(), just);
}

void thick (juce::Graphics& g, const juce::String& text, int x, int y, int w, int h, juce::Justification just)
{
    thick (g, text, juce::Rectangle<int> (x, y, w, h).toFloat(), just);
}

// Trazo "a mano": linea partida en tramos con un temblor fijo (no cambia al redibujar)
void sketch (juce::Graphics& g, std::initializer_list<juce::Point<float>> pts, float width = 1.8f, bool close = false)
{
    std::vector<juce::Point<float>> v (pts);
    if (close && ! v.empty()) v.push_back (v.front());
    juce::Random rnd ((juce::int64) (v.front().x * 31 + v.front().y * 977 + (float) v.size()));
    auto jit = [&rnd] { return rnd.nextFloat() * 1.8f - 0.9f; };
    for (int pass = 0; pass < 2; ++pass)
    {
        juce::Path path;
        path.startNewSubPath (v[0].translated (jit(), jit()));
        for (size_t i = 1; i < v.size(); ++i)
        {
            const int parts = juce::jmax (1, (int) (v[i].getDistanceFrom (v[i - 1]) / 18.0f));
            for (int k = 1; k <= parts; ++k)
                path.lineTo ((v[i - 1] + (v[i] - v[i - 1]) * ((float) k / (float) parts)).translated (jit(), jit()));
        }
        g.strokePath (path, juce::PathStrokeType (pass == 0 ? width : width * 0.45f));
    }
}

void sketchBox (juce::Graphics& g, juce::Rectangle<float> r, float width = 1.8f)
{
    sketch (g, { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft() }, width, true);
}

void sketchOval (juce::Graphics& g, float cx, float cy, float rx, float ry, float width = 1.6f)
{
    juce::Random rnd ((juce::int64) (cx * 13 + cy * 7 + rx));
    juce::Path p;
    for (int i = 0; i <= 34; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / 32.0f, j = rnd.nextFloat() * 1.6f - 0.8f;
        const juce::Point<float> q (cx + (rx + j) * std::cos (a), cy + (ry + j) * std::sin (a));
        if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
    }
    g.strokePath (p, juce::PathStrokeType (width));
}

// un color distinto para cada una de las 12 notas
juce::Colour noteColour (int note) { return juce::Colour::fromHSV ((float) ((note * 7) % 12) / 12.0f, 0.72f, 0.98f, 1.0f); }

// Contorno irregular, como papel rasgado a mano
juce::Path tornPath (juce::Rectangle<float> r, float inset, float rough, juce::Random& rnd)
{
    const auto in = r.reduced (inset);
    const juce::Point<float> c[5] = { in.getTopLeft(), in.getTopRight(), in.getBottomRight(),
                                      in.getBottomLeft(), in.getTopLeft() };
    juce::Path p;
    p.startNewSubPath (c[0]);
    for (int side = 0; side < 4; ++side)
    {
        const int parts = juce::jmax (2, (int) (c[side].getDistanceFrom (c[side + 1]) / 7.0f));
        for (int i = 1; i <= parts; ++i)
        {
            auto q = c[side] + (c[side + 1] - c[side]) * ((float) i / (float) parts);
            const float k = (rnd.nextFloat() - 0.5f) * rough * (rnd.nextInt (9) == 0 ? 2.2f : 1.0f);
            p.lineTo (side % 2 == 0 ? q.translated (0, k) : q.translated (k, 0));
        }
    }
    p.closeSubPath();
    return p;
}

// Marco de papel rasgado: borde exterior recto y borde interior irregular
void tornFrame (juce::Graphics& g, juce::Rectangle<float> r, float thick, juce::Colour paper)
{
    juce::Random rnd ((juce::int64) (r.getWidth() * 7 + r.getHeight()));
    auto ring = [&] (float inset, float rough, juce::Colour colour)
    {
        juce::Path p = tornPath (r, inset, rough, rnd);
        p.addRectangle (r);
        p.setUsingNonZeroWinding (false);
        g.setColour (colour);
        g.fillPath (p);
    };
    ring (thick + 2.5f, 4.0f, juce::Colours::black.withAlpha (0.28f));          // sombra
    ring (thick + 0.8f, 3.5f, paper.interpolatedWith (juce::Colours::white, 0.7f)); // fibra
    ring (thick - 1.2f, 3.5f, paper);
}

// Cielo estrellado; con tiempo > 0 las estrellas titilan
void starfield (juce::Graphics& g, float w, float h, int count, float time)
{
    juce::Random rnd (99);
    for (int i = 0; i < count; ++i)
    {
        const float x = rnd.nextFloat() * w, y = rnd.nextFloat() * h, phase = rnd.nextFloat() * 6.28f;
        const float size = 0.8f + 1.8f * std::pow (rnd.nextFloat(), 3.0f);
        const float glow = 0.55f + 0.4f * std::sin (time + phase);
        const juce::uint32 tone = i % 11 == 0 ? 0xffffd9a0 : i % 7 == 0 ? 0xffa8c8ff : 0xffffffff;
        g.setColour (juce::Colour (tone).withAlpha (juce::jlimit (0.1f, 1.0f, glow)));
        g.fillEllipse (x, y, size, size);
        if (size > 2.2f)
        {
            g.drawLine (x - 3, y + size / 2, x + size + 3, y + size / 2, 0.6f);
            g.drawLine (x + size / 2, y - 3, x + size / 2, y + size + 3, 0.6f);
        }
    }
}

// Letras infladas tipo burbuja de agua, con brillo y gotitas
void bubbleText (juce::Graphics& g, const juce::String& text, float x, float baseY, float height, juce::Colour colour)
{
    const auto font = din (height);
    float at = x;
    for (int i = 0; i < text.length(); ++i)
    {
        const auto ch = juce::String::charToString (text[i]);
        if (ch == " ") { at += height * 0.28f; continue; }
        juce::GlyphArrangement glyph;
        glyph.addLineOfText (font, ch, 0.0f, 0.0f);
        juce::Path p;
        glyph.createPath (p);
        const auto b = p.getBounds();
        const float width = b.getWidth() * 1.18f;
        p.applyTransform (juce::AffineTransform::translation (-b.getCentreX(), -b.getCentreY())
                              .scaled (1.18f, 1.0f)
                              .rotated (i % 2 == 0 ? -0.08f : 0.08f)
                              .translated (at + width * 0.5f, baseY + (i % 2 == 0 ? -1.0f : 1.0f)));
        auto round = [] (float t) { return juce::PathStrokeType (t, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };
        g.setColour (colour.darker (1.3f));
        g.strokePath (p, round (height * 0.22f));
        g.setColour (colour);
        g.strokePath (p, round (height * 0.07f));
        const auto box = p.getBounds();
        g.setGradientFill (juce::ColourGradient (colour.brighter (0.5f), 0, box.getY(), colour, 0, box.getBottom(), false));
        g.fillPath (p);
        g.setColour (juce::Colours::white.withAlpha (0.95f));
        g.fillEllipse (box.getX() + 0.5f, box.getY() + 0.5f, height * 0.13f, height * 0.09f);
        at += width + height * 0.13f;
    }
    g.setColour (colour);                                 // salpicaduras
    g.fillEllipse (at + 2, baseY - height * 0.40f, 5, 7);
    g.fillEllipse (at + 8, baseY - height * 0.12f, 4, 4);
    g.fillEllipse (at + 1, baseY + height * 0.18f, 3, 3);
    g.setColour (juce::Colours::white);
    g.fillEllipse (at + 3, baseY - height * 0.37f, 1.8f, 1.8f);
}

// Letras negras con borde blanco
void outlined (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, float height, juce::Justification just)
{
    juce::GlyphArrangement glyphs;
    glyphs.addFittedText (din (height), text, r.getX(), r.getY(), r.getWidth(), r.getHeight(), just, 1);
    juce::Path p;
    glyphs.createPath (p);
    g.setColour (juce::Colours::white);
    g.strokePath (p, juce::PathStrokeType (height * 0.24f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (juce::Colour (0xff0b0b0f));
    g.fillPath (p);
    g.strokePath (p, juce::PathStrokeType (height * 0.035f));
}

// un color por genero: CITY POP azul, J-POP amarillo, POP verde, EDM celeste, HOUSE naranja,
// RNB rosado, DUBSTEP morado, DNB rojo, NEUROFUNK plata, JUNGLE marron, MIO lima
// solo rojo, azul, amarillo y verde (el naranja queda para favoritos)
const juce::uint32 genreColours[] = { 0xff2f8cff, 0xffffd21f, 0xff22d64a, 0xff2f8cff, 0xffff3038, 0xffffd21f,
                                      0xff22d64a, 0xffff3038, 0xff2f8cff, 0xff22d64a, 0xffffd21f };
// Un robotito distinto por genero: blanco con delineado negro; naranja = favorito
void genreBot (juce::Graphics& g, float cx, float cy, int kind, bool favourite)
{
    const juce::Colour body (favourite ? 0xffff8a1f : 0xffffffff), line (0xff0b0b0f);
    auto shape = [&] (const juce::Path& p)
    {
        g.setColour (body); g.fillPath (p);
        g.setColour (line); g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
    };
    auto box = [&] (float x, float y, float w, float h, float corner) { juce::Path p; p.addRoundedRectangle (x, y, w, h, corner); shape (p); };
    auto oval = [&] (float x, float y, float w, float h) { juce::Path p; p.addEllipse (x, y, w, h); shape (p); };
    auto stick = [&] (float x1, float y1, float x2, float y2)
    {
        g.setColour (line); g.drawLine (x1, y1, x2, y2, 5.0f);
        g.setColour (body); g.drawLine (x1, y1, x2, y2, 2.0f);
    };
    auto dot = [&] (float x, float y, float w, float h, juce::Colour c) { g.setColour (c); g.fillEllipse (x, y, w, h); };

    // accesorios detras de la cabeza
    if (kind == 1) for (float s : { -1.0f, 1.0f })                      // orejas de gato
    {
        juce::Path ear; ear.addTriangle (cx + s * 14, cy - 3, cx + s * 12, cy - 18, cx + s * 3, cy - 9);
        shape (ear);
    }
    if (kind == 7 || kind == 8) for (float s : { -1.0f, 1.0f }) stick (cx + s * 7, cy - 9, cx + s * 16, cy - 17);  // cuernos
    if (kind == 3 || kind == 2 || kind == 10) { stick (cx, cy - 9, cx, cy - 15); oval (cx - 3.5f, cy - 19, 7, 7); }
    if (kind == 6 || kind == 9) for (float s : { -1.0f, 0.0f, 1.0f }) stick (cx + s * 7, cy - 9, cx + s * 10, cy - 17);  // pelos
    box (cx - 8, cy + 11, 16, 7, 2);                                     // cuello
    box (cx - 15, cy - 12, 30, 24, 1.5f);
    auto square = [&] (float x, float y, float w, float h, juce::Colour c) { g.setColour (c); g.fillRect (x, y, w, h); };
    if (kind == 0)                                                       // lentes de sol
    {
        g.setColour (line); g.fillRoundedRectangle (cx - 12, cy - 5, 11, 7, 3); g.fillRoundedRectangle (cx + 1, cy - 5, 11, 7, 3);
        g.drawLine (cx - 2, cy - 3, cx + 2, cy - 3, 2.0f);
    }
    else if (kind == 8 || kind == 9) { square (cx - 8, cy - 7, 16, 11, line); square (cx - 3, cy - 4, 6, 5, body); }   // un ojo
    else { square (cx - 10, cy - 6, 8, 8, line); square (cx + 2, cy - 6, 8, 8, line); square (cx - 8, cy - 4, 3, 3, body); square (cx + 4, cy - 4, 3, 3, body); }
    g.setColour (line); g.fillRect (cx - 6, cy + 5, 12.0f, kind == 3 || kind == 6 ? 5.0f : 2.8f);
    if (kind == 4 || kind == 5 || kind == 2)                             // audifonos
    {
        juce::Path band; band.addCentredArc (cx, cy - 1, 16, 14, 0, -1.4f, 1.4f, true);
        g.setColour (line); g.strokePath (band, juce::PathStrokeType (2.6f));
        box (cx - 19, cy - 6, 7, 12, 3); box (cx + 12, cy - 6, 7, 12, 3);
    }
}

inline float now() { return (float) (juce::Time::getMillisecondCounter() % 1000000) * 0.001f; }

// 0 estrella, 1 planeta, 2 cohete, 3 platillo, 4 cometa, 5 nota musical
void toy (juce::Graphics& g, int kind, float x, float y, float r, juce::Colour colour, float e, juce::Colour line)
{
    const float t = now() * 3.0f + x * 0.05f;
    y += std::sin (t) * (2.0f + 4.0f * e);
    r *= 1.0f + 0.25f * e;
    if (kind == 0)
    {
        juce::Path p;
        p.addStar ({ x, y }, 5, r * 0.45f, r * (1.0f + 0.15f * std::sin (t * 2)), std::sin (t * 0.5f) * 0.4f);
        g.setColour (colour); g.fillPath (p);
        g.setColour (line);   g.strokePath (p, juce::PathStrokeType (1.3f));
    }
    else if (kind == 1)
    {
        g.setColour (colour); g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
        g.setColour (line);   g.drawEllipse (x - r, y - r, 2 * r, 2 * r, 1.4f);
        juce::Path ring; ring.addEllipse (-r * 1.7f, -r * 0.4f, r * 3.4f, r * 0.8f);
        g.strokePath (ring, juce::PathStrokeType (1.4f), juce::AffineTransform::rotation (-0.35f).translated (x, y));
    }
    else if (kind == 2)
    {
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::rotation (0.5f + 0.15f * std::sin (t), x, y));
        juce::Path flame; flame.addTriangle (x - r * 0.4f, y + r, x + r * 0.4f, y + r, x, y + r * (1.7f + e + 0.3f * std::sin (t * 7)));
        g.setColour (juce::Colour (0xffffd21f)); g.fillPath (flame);
        juce::Path fins; fins.addTriangle (x - r, y + r, x, y - r * 0.2f, x + r, y + r);
        g.setColour (colour); g.fillPath (fins);
        juce::Path body; body.addEllipse (x - r * 0.55f, y - r * 1.4f, r * 1.1f, r * 2.5f);
        g.setColour (juce::Colours::white); g.fillPath (body);
        g.setColour (line); g.strokePath (body, juce::PathStrokeType (1.4f));
        g.setColour (colour); g.fillEllipse (x - r * 0.28f, y - r * 0.55f, r * 0.56f, r * 0.56f);
    }
    else if (kind == 3)
    {
        x += std::sin (t * 0.7f) * 5.0f;
        g.setColour (juce::Colour (0xffbfe9ff)); g.fillEllipse (x - r * 0.55f, y - r * 0.8f, r * 1.1f, r);
        g.setColour (colour); g.fillEllipse (x - r * 1.4f, y - r * 0.25f, r * 2.8f, r * 0.85f);
        g.setColour (line);   g.drawEllipse (x - r * 1.4f, y - r * 0.25f, r * 2.8f, r * 0.85f, 1.3f);
        g.setColour (juce::Colours::white);
        for (int i = -1; i <= 1; ++i) g.fillEllipse (x + (float) i * r * 0.7f - 1.5f, y + 0.02f * r, 3, 3);
    }
    else if (kind == 4)
    {
        g.setColour (colour.withAlpha (0.8f));
        for (int i = -1; i <= 1; ++i)
            g.drawLine (x - r * (2.6f + 1.5f * e), y + r * 0.9f + (float) i * 4, x - 2, y + (float) i * 2, 1.8f);
        g.fillEllipse (x - r * 0.6f, y - r * 0.6f, r * 1.2f, r * 1.2f);
    }
    else
    {
        g.setColour (colour);
        g.fillEllipse (x - r, y + r * 0.4f, r * 1.1f, r * 0.8f);
        g.drawLine (x + r * 0.05f, y + r * 0.8f, x + r * 0.05f, y - r, 2.4f);
        g.drawLine (x + r * 0.05f, y - r, x + r * 0.9f, y - r * 0.4f, 2.8f);
    }
}

const juce::uint32 funColours[] = { 0xffffd21f, 0xff3ddc5a, 0xff3f9bff, 0xffff3b3b, 0xffffffff };

float bubbleWidth (const juce::String& text, float height)
{
    float w = 0;
    for (int i = 0; i < text.length(); ++i)
    {
        if (text[i] == ' ') { w += height * 0.28f; continue; }
        juce::GlyphArrangement glyph;
        glyph.addLineOfText (din (height), juce::String::charToString (text[i]), 0.0f, 0.0f);
        juce::Path p; glyph.createPath (p);
        w += p.getBounds().getWidth() * 1.18f + height * 0.13f;
    }
    return w;
}

// lupa con carita que se balancea
void magnifier (juce::Graphics& g, float cx, float cy, juce::Colour line)
{
    const float t = now() * 3.0f;
    juce::Graphics::ScopedSaveState save (g);
    g.addTransform (juce::AffineTransform::rotation (0.22f * std::sin (t), cx, cy)
                        .translated (0, 1.5f * std::sin (t * 1.7f)));
    g.setColour (juce::Colour (0xff0b0b0f)); g.drawLine (cx + 8, cy + 8, cx + 19, cy + 19, 10.0f);
    g.setColour (juce::Colour (0xffff3b3b)); g.drawLine (cx + 9, cy + 9, cx + 18, cy + 18, 6.0f);
    g.setColour (juce::Colour (0xffbfe9ff)); g.fillEllipse (cx - 15, cy - 15, 28, 28);
    g.setColour (juce::Colour (0xff0b0b0f)); g.drawEllipse (cx - 15, cy - 15, 28, 28, 6.0f);
    g.setColour (juce::Colour (0xffffd21f)); g.drawEllipse (cx - 15, cy - 15, 28, 28, 3.0f);
    g.setColour (juce::Colour (0xff0b0b0f));
    const float blink = std::fmod (now(), 2.6f) < 0.15f ? 1.5f : 6.0f;
    g.fillEllipse (cx - 8, cy - 6, 4, blink); g.fillEllipse (cx + 2, cy - 6, 4, blink);
    juce::Path smile; smile.addCentredArc (cx - 1, cy + 1, 6, 5, 0, 1.9f, 4.4f, true);
    g.strokePath (smile, juce::PathStrokeType (1.8f));
    g.setColour (juce::Colours::white); g.fillEllipse (cx - 11, cy - 11, 5, 4);
    juce::ignoreUnused (line);
}

inline bool isWood (const char* name) { const juce::String n (name); return n == "ROBLE" || n == "NOGAL"; }
inline bool isLime (const char* name) { return juce::String (name).startsWith ("LIMA"); }

// vetas de madera: lineas finas y onduladas, mas claras y mas oscuras que el fondo
inline void woodGrain (juce::Graphics& g, float w, float h, bool dark)
{
    juce::Random rnd (11);
    for (int i = 0; i < 260; ++i)
    {
        const float y0 = rnd.nextFloat() * h, len = 120.0f + rnd.nextFloat() * 520.0f, x0 = rnd.nextFloat() * (w + 200.0f) - 200.0f;
        const float wob = 0.8f + rnd.nextFloat() * 2.6f, ph = rnd.nextFloat() * 6.28f, fr = 0.006f + rnd.nextFloat() * 0.012f;
        const bool light = rnd.nextBool();
        g.setColour ((light ? juce::Colours::white : juce::Colours::black).withAlpha ((light ? 0.05f : 0.10f) + rnd.nextFloat() * (dark ? 0.10f : 0.08f)));
        juce::Path p;
        for (float x = 0; x <= len; x += 6.0f)
        {
            const float y = y0 + wob * std::sin (x * fr + ph) + 0.4f * std::sin (x * 0.07f + ph);
            if (x == 0) p.startNewSubPath (x0 + x, y); else p.lineTo (x0 + x, y);
        }
        g.strokePath (p, juce::PathStrokeType (0.6f + rnd.nextFloat() * 1.4f));
    }
}

class Look : public juce::LookAndFeel_V4
{
public:
    Theme t = themes[0];

    static juce::Colour tintOf (const juce::Component& c, juce::Colour fallback)
    {
        const auto v = c.getProperties()["tint"];
        return v.isVoid() ? fallback : juce::Colour ((juce::uint32) (juce::int64) v);
    }
    int note = -1;                 // ultima nota tocada
    juce::Colour paper() const
    {
        if (note >= 0) return noteColour (note);
        const juce::String n (t.name);
        return juce::Colour (n == "PLOMO" ? 0xffffd22e : n == "NEGRO" ? 0xfff08aa0
                             : n == "CUADROS" ? 0xfff29a2e : n == "ROBLE" ? 0xffc27a32 : n.startsWith ("LIMA") ? 0xffccff00 : 0xfff6cf80);
    }

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override { return dinFace(); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return din (20.0f); }
    juce::Font getPopupMenuFont() override { return din (19.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return din (19.0f); }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        if (b.getComponentID() == "pill")
        {
            g.setColour (b.getToggleState() ? juce::Colour (0xff0b0b0f) : juce::Colour (t.ink));
            g.setFont (din (19.0f));
            thick (g, b.getButtonText(), b.getLocalBounds().toFloat(), juce::Justification::centred);
            return;
        }
        if (b.getComponentID() == "fx")
        {
            const float lift = b.getButtonText() == "<<" ? 1.5f : -2.0f;
            g.setColour (juce::Colour (t.ink));
            if (b.getButtonText() == "<<")          // abierto: un punto cuadrado
                g.fillRect (juce::Rectangle<float> (15, 15).withCentre (b.getLocalBounds().toFloat().getCentre().translated (-1, lift)));
            else
            {
                g.setFont (din (b.getButtonText() == "CAPA" ? 23.0f : 32.0f));
                thick (g, b.getButtonText(), b.getLocalBounds().toFloat().withTrimmedRight (2).translated (0, lift), juce::Justification::centred);
            }
            return;
        }
        if (b.getComponentID() == "preset")
        {
            outlined (g, b.getButtonText(), b.getLocalBounds().toFloat().reduced (8, 1), 23.0f, juce::Justification::centred);
            return;
        }
        g.setColour (juce::Colour (t.ink));
        g.setFont (din (19.0f));
        thick (g, b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }

    void drawLabel (juce::Graphics& g, juce::Label& label) override   // nombre del preset
    {
        if (label.isBeingEdited()) return;
        g.setColour (label.findColour (juce::Label::textColourId));
        g.setFont (label.getFont());
        thick (g, label.getText(), label.getLocalBounds().reduced (4, 0), label.getJustificationType());
    }

    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label& label) override
    {
        return juce::LookAndFeel_V4::getOptionsForComboBoxPopupMenu (box, label)
                   .withParentComponent (box.getParentComponent());
    }

    void apply (const Theme& theme)
    {
        t = theme;
        const juce::Colour ink (t.ink), panel (t.panel), accent (t.accent);
        setColour (juce::ComboBox::textColourId, ink);
        setColour (juce::ComboBox::arrowColourId, accent);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, ink);
        setColour (juce::PopupMenu::headerTextColourId, accent);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
        setColour (juce::PopupMenu::highlightedTextColourId, panel);
        setColour (juce::TextButton::textColourOffId, ink);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        if (b.getComponentID() == "fx")
        {
            const float depth = down || b.getButtonText() == "<<" ? 1.5f : 5.0f;      // abierto = hundido
            const auto base = b.getLocalBounds().toFloat().reduced (2).withTrimmedBottom (5).withTrimmedRight (2);
            const juce::Colour face = juce::Colour (t.panel).brighter (over ? 0.25f : 0.1f);
            g.setColour (juce::Colours::black.withAlpha (0.4f));
            g.fillRoundedRectangle (base.translated (3, 6), 5);
            g.setColour (juce::Colour (t.accent).darker (0.6f));
            g.fillRoundedRectangle (base.translated (1.5f, 5), 5);
            const auto top = base.translated (0, 5 - depth);
            g.setGradientFill (juce::ColourGradient (face.brighter (0.35f), 0, top.getY(), face, 0, top.getBottom(), false));
            g.fillRoundedRectangle (top, 5);
            g.setColour (juce::Colour (t.ink));
            g.drawRoundedRectangle (top, 5, 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.45f));
            g.fillRoundedRectangle (top.getX() + 5, top.getY() + 3, top.getWidth() * 0.45f, 3, 1.5f);
            return;
        }
        if (b.getComponentID() == "pill")        // interruptor: lleno de color cuando esta prendido
        {
            const auto box = b.getLocalBounds().toFloat().reduced (2);
            g.setColour (b.getToggleState() ? tintOf (b, juce::Colour (t.accent)) : juce::Colour (t.panel).brighter (over ? 0.2f : 0.05f));
            g.fillRoundedRectangle (box, 7);
            g.setColour (tintOf (b, juce::Colour (t.accent)));
            g.drawRoundedRectangle (box, 7, 2.0f);
            return;
        }
        const auto r = b.getLocalBounds().toFloat().reduced (2);
        g.setColour (juce::Colour (t.panel).brighter (down ? 0.2f : over ? 0.1f : 0.0f));
        g.fillRect (r);
        g.setColour (juce::Colour (t.ink));
        sketchBox (g, r, 1.4f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (2);
        g.setColour (juce::Colour (t.panel)); g.fillRect (r);
        g.setColour (juce::Colour (t.ink));   sketchBox (g, r, 1.4f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId));
        const float x = (float) w - 18, y = (float) h * 0.5f;
        sketch (g, { { x - 6, y - 3 }, { x, y + 4 }, { x + 6, y - 3 } }, 2.2f);
    }

    // Casilla de numero: se arrastra arriba o abajo
    void drawNumberBox (juce::Graphics& g, juce::Slider& s)
    {
        const auto r = s.getLocalBounds().toFloat().reduced (2);
        g.setColour (juce::Colour (0xff08090b)); g.fillRect (r);
        g.setColour (juce::Colour (t.ink));      sketchBox (g, r, 1.5f);
        const int v = juce::roundToInt (s.getValue());
        g.setColour (juce::Colour (0xfff6f4ee));
        g.setFont (din (24.0f));
        thick (g, (s.getName().endsWith ("oct") && v > 0 ? "+" : "") + juce::String (v),
               r.withTrimmedRight (12.0f), juce::Justification::centred);
        g.setColour (tintOf (s, juce::Colour (t.accent)));
        const float ax = r.getRight() - 9, cy = r.getCentreY();
        sketch (g, { { ax - 4, cy - 4 }, { ax, cy - 9 }, { ax + 4, cy - 4 } }, 1.8f);
        sketch (g, { { ax - 4, cy + 4 }, { ax, cy + 9 }, { ax + 4, cy + 4 } }, 1.8f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        const bool on = b.getToggleState();
        const auto colour = tintOf (b, juce::Colour (t.accent));
        const auto face = on ? colour : juce::Colour (0xff6c6c76);
        const float depth = on ? 2.0f : 5.0f;                 // encendido = hundido
        auto r = b.getLocalBounds().toFloat().reduced (3).withTrimmedBottom (3).withTrimmedRight (1);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (3, 7), 5);
        g.setColour (face.darker (1.1f));
        g.fillRoundedRectangle (r.translated (0, 5), 5);      // canto del boton
        const auto top = r.translated (0, 5 - depth);
        g.setGradientFill (juce::ColourGradient (face.brighter (0.7f), top.getX(), top.getY(),
                                                 face.darker (0.25f), top.getRight(), top.getBottom(), false));
        g.fillRoundedRectangle (top, 5);
        g.setColour (juce::Colours::white.withAlpha (0.7f));
        g.fillRoundedRectangle (top.getX() + 3, top.getY() + 2.5f, top.getWidth() * 0.5f, 3.0f, 1.5f);
        g.setColour (on ? juce::Colour (0xff14141a) : juce::Colour (0xffe8e8ee));
        const auto c = top.getCentre().translated (0, 1);
        juce::Path ring;
        ring.addCentredArc (c.x, c.y, 5.5f, 5.5f, 0.0f, 0.7f, juce::MathConstants<float>::twoPi - 0.7f, true);
        g.strokePath (ring, juce::PathStrokeType (2.0f));
        g.drawLine (c.x, c.y - 7.5f, c.x, c.y - 1.0f, 2.2f);
    }

    // Perilla negra brillante con escala. El tamano decide si lleva numeros.
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider& s) override
    {
        if (s.getComponentID() == "box") { drawNumberBox (g, s); return; }
        const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre();
        const float R = 0.5f * (float) juce::jmin (w, h);
        const juce::Colour ink (t.ink), accent = tintOf (s, juce::Colour (t.accent));
        const bool numbers = R > 50;
        const float tickR = R * (numbers ? 0.74f : 0.90f);
        for (int i = 0; i <= 40; ++i)
        {
            const float f = (float) i / 40.0f, a = start + f * (end - start);
            const bool major = i % (numbers ? 4 : 8) == 0;
            if (f <= pos + 0.001f)
            {
                g.setColour (accent.withAlpha (0.3f));      // marca encendida con brillo
                g.drawLine ({ c.getPointOnCircumference (tickR - (major ? R * 0.09f : R * 0.04f), a),
                              c.getPointOnCircumference (tickR + R * 0.04f, a) }, major ? 5.0f : 3.2f);
            }
            g.setColour (f <= pos + 0.001f ? accent : ink.withAlpha (0.55f));
            g.drawLine ({ c.getPointOnCircumference (tickR - (major ? R * 0.09f : R * 0.04f), a),
                          c.getPointOnCircumference (tickR + R * 0.04f, a) }, major ? 2.4f : 1.2f);
        }
        if (numbers)
        {
            g.setColour (ink);
            g.setFont (din (R * 0.23f));
            for (int i = s.getName() == "wave" ? 11 : 0; i <= 10; i += 2)
            {
                const auto q = c.getPointOnCircumference (R * 0.89f, start + (float) i / 10.0f * (end - start));
                thick (g, juce::String (i), juce::Rectangle<float> (26, 18).withCentre (q), juce::Justification::centred);
            }
        }
        const float k = R * (numbers ? 0.55f : 0.68f);
        {   // neon: aureola del color de la perilla, crece al subirla
            const float strength = 0.16f + 0.5f * pos;
            juce::ColourGradient halo (accent.withAlpha (strength), c.x, c.y, accent.withAlpha (0.0f), c.x + R * 1.12f, c.y, true);
            halo.addColour (0.55, accent.withAlpha (strength * 0.75f));
            g.setGradientFill (halo);
            g.fillEllipse (c.x - R * 1.12f, c.y - R * 1.12f, R * 2.24f, R * 2.24f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (c.x - k * 1.04f, c.y - k * 0.9f, 2.08f * k, 2.08f * k);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6a6a70), c.x - k * 0.6f, c.y - k,
                                                 juce::Colour (0xff020203), c.x + k * 0.3f, c.y + k * 0.6f, false));
        g.fillEllipse (c.x - k, c.y - k, 2 * k, 2 * k);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b2b30), c.x, c.y - k * 0.8f,
                                                 juce::Colour (0xff08080a), c.x, c.y + k * 0.8f, false));
        g.fillEllipse (c.x - k * 0.82f, c.y - k * 0.82f, 1.64f * k, 1.64f * k);
        g.setColour (juce::Colours::white.withAlpha (0.22f));      // brillo
        g.fillEllipse (c.x - k * 0.55f, c.y - k * 0.7f, k * 0.7f, k * 0.32f);
        const float a = start + pos * (end - start);
        g.setColour (accent.withAlpha (0.45f));      // brillo de la rayita
        g.drawLine ({ c.getPointOnCircumference (k * 0.2f, a), c.getPointOnCircumference (k * 0.95f, a) },
                    juce::jmax (5.0f, R * 0.12f));
        g.setColour (juce::Colour (0xfff5eccb).interpolatedWith (accent, 0.35f));
        g.drawLine ({ c.getPointOnCircumference (k * 0.2f, a), c.getPointOnCircumference (k * 0.95f, a) },
                    juce::jmax (2.2f, R * 0.055f));
        g.setColour (ink.withAlpha (0.8f));
        sketchOval (g, c.x, c.y, k + 3, k + 3, 1.1f);
    }
};

// Pantalla central: anillo de puntos que late con el golpe del sonido
class Screen : public juce::Component
{
public:
    Screen (BobBass& p, Look& l) : proc (p), look (l) {}

    float energy() const { return juce::jlimit (0.0f, 1.0f, smooth + kick); }

    void tick()
    {
        const float now = juce::jmin (1.0f, proc.level.exchange (0.0f) * 1.4f);
        const float punch = proc.apvts.getRawParameterValue ("punch")->load();
        const float hit = juce::jmax (0.0f, now - smooth);
        smooth += (now - smooth) * (now > smooth ? 0.7f : 0.15f);
        kick = juce::jmax (kick * 0.82f, hit * (0.5f + punch));
        spin += 0.01f + 0.03f * smooth;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff08090b));
        g.fillRoundedRectangle (area, 14);
        g.setColour (juce::Colour (0xffeeebe3));
        tornFrame (g, area, 7.0f, look.paper());

        const auto c = area.getCentre();
        const float punch = proc.apvts.getRawParameterValue ("punch")->load();
        const float max = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 6;
        const float base = max * juce::jmin (0.72f, 0.36f + 0.18f * smooth + 0.3f * kick);
        const juce::Colour white (0xfff2f2f2), accent (look.t.accent);

        g.setColour (white);
        g.drawEllipse (c.x - base, c.y - base, 2 * base, 2 * base, 2.0f + 3.0f * smooth);

        for (int i = 0; i < 72; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 72.0f;
            const float wob = std::abs (std::sin (a * 5 + spin * 3) * std::sin (a * 3 - spin * 2));
            const int dots = 1 + (int) ((max - base) / 5.0f * wob * juce::jmin (1.0f, smooth + kick * (1 + punch)));
            for (int d = 0; d < dots; ++d)
            {
                const float r = base + 6 + (float) d * 5;
                if (r > max) break;
                const auto p = c.getPointOnCircumference (r, a);
                const float s = 2.8f - 1.6f * (float) d / (float) juce::jmax (1, dots);
                g.setColour ((d > 3 ? accent : white).withAlpha (0.9f - 0.5f * (float) d / (float) dots));
                g.fillEllipse (p.x - s / 2, p.y - s / 2, s, s);
            }
        }
    }

private:
    BobBass& proc;
    Look& look;
    float smooth = 0, kick = 0, spin = 0;
};

class Keys : public juce::MidiKeyboardComponent
{
public:
    using juce::MidiKeyboardComponent::MidiKeyboardComponent;

    void drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool down, bool over,
                        juce::Colour line, juce::Colour text) override
    {
        juce::MidiKeyboardComponent::drawWhiteNote (note, g, area, false, over && ! down, line, text);
        if (down) { g.setColour (noteColour (note).withAlpha (0.85f)); g.fillRect (area.reduced (1.0f, 0.0f)); }
    }

    void drawBlackNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool down, bool over,
                        juce::Colour fill) override
    {
        juce::MidiKeyboardComponent::drawBlackNote (note, g, area, false, over && ! down, fill);
        if (down) { g.setColour (noteColour (note)); g.fillRect (area.reduced (1.5f, 1.0f)); }
    }
};

// Numero corto bajo cada perilla; con doble clic se escribe el valor
class Readout : public juce::Label
{
public:
    enum Kind { percent, ten, hertz, decibel };

    void connect (juce::Slider& s, Kind k, bool boxed = false)
    {
        slider = &s; kind = k; frame = boxed;
        setEditable (false, true, false);
        setJustificationType (juce::Justification::centred);
        onTextChange = [this]
        {
            const auto t = getText().toLowerCase().replaceCharacter (',', '.');
            if (t.containsAnyOf ("0123456789"))
            {
                double v = t.retainCharacters ("0123456789.-").getDoubleValue();
                if (kind == percent)    v = slider->proportionOfLengthToValue (juce::jlimit (0.0, 1.0, v / 100.0));
                else if (kind == ten)   v = v / 10.0;
                else if (kind == hertz && t.containsChar ('k')) v *= 1000.0;
                slider->setValue (v, juce::sendNotificationSync);
            }
            refresh();
        };
        refresh();
    }

    void refresh()
    {
        if (slider == nullptr || isBeingEdited()) return;
        const double v = slider->getValue();
        juce::String text;
        if (kind == percent)      text = juce::String (juce::roundToInt (slider->valueToProportionOfLength (v) * 100.0)) + "%";
        else if (kind == ten)     text = juce::String (v * 10.0, 1);
        else if (kind == decibel) text = juce::String (juce::roundToInt (v)) + " dB";
        else if (v < 1000.0)      text = juce::String (juce::roundToInt (v)) + " Hz";
        else                      text = juce::String (juce::roundToInt (v / 100.0) / 10.0) + " kHz";
        setText (text, juce::dontSendNotification);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! frame) return;
        g.setColour (findColour (juce::Label::textColourId).withAlpha (0.8f));
        sketchBox (g, getLocalBounds().toFloat().reduced (1), 1.2f);
    }

private:
    juce::Slider* slider = nullptr;
    Kind kind = percent;
    bool frame = false;
};

// Dibujito de forma de filtro: repisa, campana o corte
class ShapeButton : public juce::Button
{
public:
    ShapeButton() : juce::Button ("forma") {}
    int shape = 0;
    bool high = false, lit = false;
    juce::Colour colour;

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        if (lit || over) { g.setColour (colour.withAlpha (lit ? 0.28f : 0.12f)); g.fillRoundedRectangle (r.reduced (1), 4); }
        const float w = r.getWidth(), m = r.getCentreY();
        auto x = [&] (float f) { return high ? w - f * w : f * w; };
        g.setColour (lit ? colour : juce::Colour (0xff8a8a94));
        juce::Path p;
        if (shape == 0)      { p.startNewSubPath (x (.1f), m - 6); p.lineTo (x (.4f), m - 6); p.lineTo (x (.65f), m + 3); p.lineTo (x (.9f), m + 3); }
        else if (shape == 1) { p.startNewSubPath (x (.1f), m + 4); p.lineTo (x (.32f), m + 4); p.lineTo (x (.5f), m - 7); p.lineTo (x (.68f), m + 4); p.lineTo (x (.9f), m + 4); }
        else                 { p.startNewSubPath (x (.15f), m + 7); p.quadraticTo (x (.22f), m - 5, x (.5f), m - 5); p.lineTo (x (.9f), m - 5); }
        g.strokePath (p, juce::PathStrokeType (2.2f));
    }
};

class FxPage : public juce::Component
{
public:
    FxPage (BobBass& p, Look& l, juce::Component& popupParent) : proc (p), look (l)
    {
        setOpaque (true);
        const char* powerIds[4] = { "hyperOn", "dimOn", "eqOn", "distOn" };
        const juce::Point<int> powerAt[4] = { { 14, 12 }, { 316, 12 }, { 14, 137 }, { 14, 262 } };
        for (int i = 0; i < 4; ++i)
        {
            addAndMakeVisible (power[(size_t) i]);
            power[(size_t) i].setBounds (powerAt[i].x, powerAt[i].y, 30, 30);
            buttons.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, powerIds[i], power[(size_t) i]));
        }
        knob ("rate", "RATE", 18, 40, popupParent);       knob ("hdetune", "DETUNE", 88, 40, popupParent);
        knob ("voices", "UNISON", 162, 48, popupParent, true);
        knob ("hmix", "MIX", 230, 40, popupParent);
        knob ("size", "SIZE", 336, 40, popupParent);      knob ("dmix", "MIX", 424, 40, popupParent);
        knob ("bounce", "NOISE", 524, 40, popupParent);  knob ("width", "WIDER", 668, 40, popupParent);
        combo ("clickType", { 590, 50, 76, 28 });
        knob ("f1", "FREQ", 60, 160, popupParent);        knob ("q1", "Q", 138, 160, popupParent);
        knob ("g1", "GAIN", 216, 160, popupParent);       knob ("f2", "FREQ", 510, 160, popupParent);
        knob ("q2", "Q", 588, 160, popupParent);          knob ("g2", "GAIN", 666, 160, popupParent);
        for (int i = 0; i < 6; ++i)
        {
            auto& b = shapes[(size_t) i];
            b.shape = i % 3; b.high = i >= 3;
            b.setBounds (i < 3 ? 303 : 465, 145 + (i % 3) * 29, 28, 26);
            b.onClick = [this, i]
            {
                auto* param = proc.apvts.getParameter (i < 3 ? "shape1" : "shape2");
                param->beginChangeGesture();
                param->setValueNotifyingHost (param->convertTo0to1 ((float) (i % 3)));
                param->endChangeGesture();
                repaint();
            };
            addAndMakeVisible (b);
        }
        kickPower.setBounds (734, 10, 30, 30);
        addAndMakeVisible (kickPower);
        kickAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "kickOn", kickPower);
        combo ("type", { 20, 312, 140, 30 });
        knob ("drive", "DRIVE", 182, 286, popupParent);   knob ("distmix", "MIX", 262, 286, popupParent);
        combo ("fmode", { 348, 296, 82, 28 });            combo ("ftype", { 348, 334, 82, 28 });
        knob ("ffreq", "FREQ", 446, 286, popupParent);    knob ("fq", "Q", 524, 286, popupParent);
    }

    void paint (juce::Graphics& g) override
    {
        const juce::Colour ink (look.t.ink);
        g.fillAll (juce::Colour (look.t.bg).darker (0.15f));
        juce::Random grain (11);                      // misma textura que la pantalla principal
        for (int i = 0; i < 1800; ++i)
        {
            g.setColour ((i % 2 ? ink : juce::Colours::black).withAlpha (0.07f));
            g.fillRect (grain.nextFloat() * 776, grain.nextFloat() * 376, 1.6f, 1.6f);
        }
        g.setColour (ink);
        const juce::Rectangle<float> cards[5] = { { 4, 4, 292, 121 }, { 304, 4, 194, 121 },
                                                  { 4, 129, 768, 117 }, { 4, 254, 768, 117 }, { 506, 4, 266, 121 } };
        for (int i = 0; i < 5; ++i)
        {
            g.setColour (sectionColour (i));      // solo delineado, sin relleno
            sketchBox (g, cards[i], 2.4f);
        }

        if (! isLight())
            starfield (g, 776, 376, 260, (float) juce::Time::getMillisecondCounter() * 0.003f);
        auto title = [&] (int section, const char* text, float x, float y)
        {
            bubbleText (g, text, x, y, section == 1 ? 25.0f : section == 4 ? 23.0f : 29.0f, sectionColour (section));
        };
        title (0, "HYPER", 52, 27); title (1, "DIMENSION", 353, 27); title (2, "EQ", 52, 152);
        title (3, "DISTORTION", 52, 277); title (4, "CLICK + STEREO", 517, 27);

        drawCritters (g);

        g.setColour (ink);
        g.setFont (din (17.0f));
        for (const auto& k : labels)
            thick (g, k.second, k.first, juce::Justification::centred);

        // curva del EQ
        const juce::Rectangle<float> eqBox (300, 141, 196, 92);
        screenBox (g, eqBox);
        bob::Biquad a, b;
        a.set (juce::roundToInt (value ("shape1")), false, value ("f1"), value ("q1"), value ("g1"), 48000);
        b.set (juce::roundToInt (value ("shape2")), true,  value ("f2"), value ("q2"), value ("g2"), 48000);
        for (int i = 0; i < 6; ++i)
        {
            auto& s = shapes[(size_t) i];
            s.lit = juce::roundToInt (value (i < 3 ? "shape1" : "shape2")) == i % 3;
            s.colour = bandColour (i < 3 ? 0 : 1);
            s.repaint();
        }
        // cada banda con su color y la suma en azul
        for (int line = 0; line < 3; ++line)
        {
            juce::Path curve;
            for (int i = 0; i <= 120; ++i)
            {
                const float f = 20.0f * std::pow (1000.0f, (float) i / 120.0f);
                const float da = a.magnitudeDb (f, 48000), db = b.magnitudeDb (f, 48000);
                const float v = line == 0 ? da : line == 1 ? db : da + db;
                const float x = eqBox.getX() + 34 + (float) i / 120.0f * (eqBox.getWidth() - 68);
                const float y = eqBox.getCentreY() - juce::jlimit (-24.0f, 24.0f, v) / 24.0f * 40.0f;
                if (i == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
            }
            g.setColour (line == 2 ? juce::Colour (0xff4aa8ff) : bandColour (line));
            g.strokePath (curve, juce::PathStrokeType (line == 2 ? 2.8f : 1.8f));
        }

        // forma de la distorsion
        const juce::Rectangle<float> distBox (650, 266, 110, 92);
        screenBox (g, distBox);
        const int type = juce::roundToInt (value ("type"));
        juce::Path shapeLine;              // la onda corre y crece con el sonido
        const float run = (float) (juce::Time::getMillisecondCounter() % 100000) * (0.004f + 0.004f * energy);
        const float level = 0.8f + 0.2f * energy;
        for (int i = 0; i <= 100; ++i)
        {
            const float in = std::sin ((float) i / 100.0f * 2.0f * juce::MathConstants<float>::twoPi - run);
            const float out = juce::jlimit (-1.0f, 1.0f, bob::distort (in, type, value ("drive")));
            const float x = distBox.getX() + 5 + (float) i / 100.0f * (distBox.getWidth() - 10);
            const float y = distBox.getCentreY() - out * 38.0f * level;
            if (i == 0) shapeLine.startNewSubPath (x, y); else shapeLine.lineTo (x, y);
        }
        g.setColour (sectionColour (3)); g.strokePath (shapeLine, juce::PathStrokeType (2.4f));
    }

    void setEnergy (float e) { energy = e; }

    // cada efecto con su color; mas oscuro en el tema claro para que se lea
    void colourControls()
    {
        for (int i = 0; i < 4; ++i)
            power[(size_t) i].getProperties().set ("tint", (juce::int64) sectionColour (i).getARGB());
        for (auto* s : sliders)
            s->getProperties().set ("tint", (juce::int64) sectionColour (sectionAt (s->getPosition())).getARGB());
        for (auto* s : sliders)        // banda 1 verde, banda 2 roja
            if (s->getName() == "f1" || s->getName() == "q1" || s->getName() == "g1")
                s->getProperties().set ("tint", (juce::int64) bandColour (0).getARGB());
            else if (s->getName() == "f2" || s->getName() == "q2" || s->getName() == "g2")
                s->getProperties().set ("tint", (juce::int64) bandColour (1).getARGB());
        for (auto* c : combos)
        {
            const auto colour = sectionColour (c->getX() > 500 ? 4 : 3);
            c->setColour (juce::ComboBox::arrowColourId, colour);
        }
        for (auto* r : readouts)
            r->setColour (juce::Label::textColourId, juce::Colour (look.t.ink));
        kickPower.getProperties().set ("tint", (juce::int64) sectionColour (4).getARGB());
        repaint();
    }

private:
    // cohete: avanza y alarga la llama cuanto mas efecto hay
    void rocket (juce::Graphics& g, float x0, float x1, float y, float amount, juce::Colour colour)
    {
        const juce::Colour ink (look.t.ink);
        const float t = (float) juce::Time::getMillisecondCounter() * 0.012f;
        const float x = x0 + (x1 - x0) * amount;
        y += std::sin (t * 0.5f) * 2.5f * (amount + energy * 0.5f);
        if (amount > 0.01f)
        {
            const float flame = 6.0f + 26.0f * amount + 4.0f * std::sin (t * 2.3f);
            g.setColour (juce::Colour (0xffff8a3c));
            sketch (g, { { x, y - 5 }, { x - flame, y }, { x, y + 5 } }, 2.2f);
            g.setColour (juce::Colour (0xffffd166));
            sketch (g, { { x, y - 2 }, { x - flame * 0.55f, y }, { x, y + 2 } }, 2.0f);
        }
        g.setColour (colour);
        sketch (g, { { x, y - 8 }, { x + 22, y - 8 }, { x + 34, y }, { x + 22, y + 8 }, { x, y + 8 } }, 2.0f, true);
        sketch (g, { { x + 2, y - 8 }, { x - 4, y - 13 }, { x + 10, y - 8 } }, 1.8f);
        sketch (g, { { x + 2, y + 8 }, { x - 4, y + 13 }, { x + 10, y + 8 } }, 1.8f);
        g.setColour (ink);
        sketchOval (g, x + 17, y, 4, 4, 1.8f);
    }

    // robotito: levanta los brazos, abre los ojos y salta segun la cantidad
    void robot (juce::Graphics& g, float x, float y, float amount, juce::Colour colour)
    {
        const juce::Colour ink (look.t.ink);
        const float t = (float) juce::Time::getMillisecondCounter() * 0.011f;
        const float move = t * 0.6f + x * 0.07f;
        y -= std::abs (std::sin (move)) * (3.0f + 5.0f * amount * (0.4f + energy));
        x += std::sin (move) * 2.5f;
        const bool blink = (juce::Time::getMillisecondCounter() + (juce::uint32) x * 37) % 2600 < 130;
        const float arm = 14.0f * juce::jmax (amount, 0.5f + 0.5f * std::sin (move * 2.0f)),
                    eye = blink ? 0.7f : 1.8f + 2.0f * amount;
        g.setColour (ink);
        sketch (g, { { x, y - 9 }, { x + 3 * amount, y - 14 } }, 1.6f);
        sketchBox (g, { x - 10, y - 9, 20, 14 }, 1.8f);
        sketchBox (g, { x - 7, y + 6, 14, 8 }, 1.6f);
        sketch (g, { { x - 7, y + 8 }, { x - 14, y + 9 - arm }, { x - 17, y + 8 - arm } }, 2.0f);
        sketch (g, { { x + 7, y + 8 }, { x + 14, y + 9 - arm }, { x + 17, y + 8 - arm } }, 2.0f);
        sketch (g, { { x - 4, y + 14 }, { x - 5, y + 18 } }, 2.4f);
        sketch (g, { { x + 4, y + 14 }, { x + 5, y + 18 } }, 2.4f);
        g.setColour (colour);
        g.fillEllipse (x - 5 - eye, y - 3 - eye, eye * 2, eye * 2);
        g.fillEllipse (x + 5 - eye, y - 3 - eye, eye * 2, eye * 2);
    }

    static float clock() { return (float) juce::Time::getMillisecondCounter() * 0.004f; }

    void planet (juce::Graphics& g, float x, float y, float r, juce::Colour colour, float amount)
    {
        r *= 1.0f + 0.25f * amount * energy;
        g.setGradientFill (juce::ColourGradient (colour.brighter (0.8f), x - r, y - r, colour.darker (0.8f), x + r, y + r, true));
        g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
        juce::Path ring;
        ring.addEllipse (-r * 1.8f, -r * 0.45f, r * 3.6f, r * 0.9f);
        g.setColour (juce::Colour (look.t.ink));
        g.strokePath (ring, juce::PathStrokeType (1.6f), juce::AffineTransform::rotation (-0.35f + 0.1f * std::sin (clock())).translated (x, y));
    }

    void twinkle (juce::Graphics& g, float x, float y, float r, juce::Colour colour, float amount)
    {
        r *= 0.85f + 0.25f * std::sin (clock() * 2.0f + x) + 0.5f * amount;
        juce::Path p;
        p.addStar ({ x, y }, 4, r * 0.3f, r * 1.3f);
        g.setColour (colour);
        g.fillPath (p);
        g.setColour (juce::Colours::white);
        g.fillEllipse (x - 1.2f, y - 1.2f, 2.4f, 2.4f);
    }

    void ufo (juce::Graphics& g, float x, float y, float amount, juce::Colour colour)
    {
        x += std::sin (clock()) * (2.0f + 9.0f * amount);
        y += std::cos (clock() * 1.7f) * 2.0f;
        g.setColour (colour.withAlpha (0.12f + 0.3f * amount));      // rayo de luz
        juce::Path beam;
        beam.addTriangle (x, y, x - 13, y + 18, x + 13, y + 18);
        g.fillPath (beam);
        g.setColour (juce::Colour (0xffbfe9ff));
        g.fillEllipse (x - 9, y - 11, 18, 15);
        g.setColour (colour);
        g.fillEllipse (x - 21, y - 4, 42, 12);
        g.setColour (juce::Colour (look.t.ink));
        g.drawEllipse (x - 21, y - 4, 42, 12, 1.6f);
        for (int i = -1; i <= 1; ++i)
        {
            g.setColour (((int) (clock() * 2.0f) + i) % 2 == 0 ? juce::Colours::white : juce::Colour (0xff20202a));
            g.fillEllipse (x + (float) i * 11.0f - 2, y, 4, 4);
        }
    }

    // marciano con antenas: la boca crece con el efecto
    void alien (juce::Graphics& g, float x, float y, float amount, juce::Colour colour)
    {
        const float move = clock() * 1.8f + x;
        y -= std::abs (std::sin (move)) * (4.0f + 6.0f * amount * (0.4f + energy));
        x += std::sin (move) * 3.0f;
        const juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::rotation (0.14f * std::sin (move), x, y));
        g.setColour (colour);                                        // bracitos que saludan
        for (float side : { -1.0f, 1.0f })
        {
            const float hy = y + 2 - 12.0f * std::sin (move * 2.0f + side * 1.6f);
            g.drawLine (x + side * 14, y + 2, x + side * 25, hy, 3.0f);
            g.fillEllipse (x + side * 25 - 3, hy - 3, 6, 6);
        }
        g.setColour (juce::Colour (look.t.ink));
        sketch (g, { { x - 6, y - 12 }, { x - 11, y - 23 } }, 1.8f);
        sketch (g, { { x + 6, y - 12 }, { x + 11, y - 23 } }, 1.8f);
        g.setColour (colour);
        g.fillEllipse (x - 14, y - 26, 6, 6); g.fillEllipse (x + 8, y - 26, 6, 6);
        g.fillEllipse (x - 17, y - 15, 34, 30);
        g.setColour (juce::Colours::white);
        g.fillEllipse (x - 10, y - 9, 9, 10); g.fillEllipse (x + 1, y - 9, 9, 10);
        g.setColour (juce::Colour (0xff14141a));
        g.fillEllipse (x - 7, y - 6, 4, 5); g.fillEllipse (x + 3, y - 6, 4, 5);
        g.fillEllipse (x - 5, y + 5, 10, 2.5f + 6.0f * amount);
        g.setColour (colour);
        sketch (g, { { x - 8, y + 15 }, { x - 11, y + 23 } }, 2.6f);
        sketch (g, { { x + 8, y + 15 }, { x + 11, y + 23 } }, 2.6f);
    }

    void comet (juce::Graphics& g, float x, float y, float amount, juce::Colour colour)
    {
        for (int i = 0; i < 3; ++i)
        {
            g.setColour (colour.withAlpha (0.8f - 0.2f * (float) i));
            const float d = (float) (i - 1) * 4.0f;
            sketch (g, { { x - 28.0f - 18.0f * amount, y + d + 6 }, { x - 4, y + d * 0.5f } }, 1.8f);
        }
        juce::Path head;
        head.addStar ({ x, y }, 5, 4.0f, 9.0f, clock() * (0.3f + amount));
        g.setColour (colour);
        g.fillPath (head);
    }

    void moon (juce::Graphics& g, float x, float y, juce::Colour colour)
    {
        juce::Path p;
        p.startNewSubPath (x + 3, y - 11);
        p.cubicTo (x - 15, y - 10, x - 15, y + 12, x + 5, y + 11);
        p.cubicTo (x - 4, y + 5, x - 5, y - 5, x + 3, y - 11);
        g.setColour (colour);
        g.fillPath (p);
    }

    void drawCritters (juce::Graphics& g)
    {
        const bool kick = value ("kickOn") > 0.5f;
        rocket (g, 152, 244, 24, value ("hyperOn") * value ("hmix"), sectionColour (0));
        const float eqAmount = value ("eqOn") * juce::jlimit (0.0f, 1.0f, (std::abs (value ("g1")) + std::abs (value ("g2"))) / 18.0f);
        robot  (g, 190, 144, eqAmount, sectionColour (2));
        robot  (g, 232, 144, eqAmount, sectionColour (2));
        const float dist = value ("distOn") * value ("drive");
        const float hyper = value ("hyperOn") * value ("hmix");
        const float dim = value ("dimOn") * value ("dmix");
        const float boom = kick ? value ("bounce") : 0.0f;

        ufo    (g, 262, 272, dist, sectionColour (3));
        planet (g, 372, 270, 9, sectionColour (0), dist);
        comet  (g, 470, 268, dist, sectionColour (4));
        moon   (g, 548, 271, sectionColour (2));
        alien  (g, 614, 322, dist, sectionColour (1));
        comet  (g, 112, 356, dist, sectionColour (0));

        planet (g, 32, 208, 12, sectionColour (4), eqAmount);
        twinkle (g, 285, 158, 7, sectionColour (0), eqAmount);
        twinkle (g, 284, 230, 5, sectionColour (3), eqAmount);
        ufo    (g, 748, 178, eqAmount, sectionColour (1));
        twinkle (g, 744, 224, 6, sectionColour (4), eqAmount);
        planet (g, 436, 152, 8, sectionColour (3), eqAmount);
        twinkle (g, 586, 152, 6, sectionColour (1), eqAmount);
        moon   (g, 660, 153, sectionColour (0));

        twinkle (g, 148, 62, 6, sectionColour (3), hyper);
        twinkle (g, 282, 106, 6, sectionColour (1), hyper);
        planet (g, 406, 62, 8, sectionColour (2), dim);
        twinkle (g, 318, 106, 5, sectionColour (0), dim);
        alien  (g, 750, 74, boom, sectionColour (4));
        const float wide = kick ? value ("width") : 0.0f;      // flechas que se abren con STEREO
        g.setColour (sectionColour (4));
        const float cx = 694, cy = 89, d = 10.0f + 14.0f * wide;
        if (wide > 0.01f)
            for (float s : { -1.0f, 1.0f })
                sketch (g, { { cx + s * (d - 6), cy - 7 }, { cx + s * d, cy }, { cx + s * (d - 6), cy + 7 } }, 2.2f);
    }

    float energy = 0;
    std::array<ShapeButton, 6> shapes;
    juce::ToggleButton kickPower;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> kickAttach;

    bool isLight() const { return juce::Colour (look.t.bg).getBrightness() > 0.8f; }
    static int sectionAt (juce::Point<int> p) { return p.y >= 250 ? 3 : p.y >= 126 ? 2 : p.x >= 500 ? 4 : p.x >= 300 ? 1 : 0; }

    juce::Colour bandColour (int i) const
    {
        return juce::Colour (i == 0 ? (isLight() ? 0xff1f8a3a : 0xff4ae06a) : (isLight() ? 0xffc62a2a : 0xffff5a5a));
    }

    juce::Colour sectionColour (int i) const
    {
        const juce::uint32 bright[5] = { 0xffffd000, 0xff00d5ff, 0xff4ae06a, 0xffff2626, 0xffff7a00 };
        const juce::uint32 dark[5]   = { 0xffc98200, 0xff007fb0, 0xff1f8a3a, 0xffc4000c, 0xffd65000 };
        return juce::Colour (isLight() ? dark[i] : bright[i]);
    }

    float value (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }

    void screenBox (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xff08090b)); g.fillRect (r);
        g.setColour (juce::Colour (look.t.ink)); sketchBox (g, r, 1.4f);
    }

    void knob (const char* id, const char* text, int x, int y, juce::Component& popupParent, bool box = false)
    {
        auto* s = sliders.add (new juce::Slider());
        s->setName (id);
        s->setSliderStyle (juce::Slider::RotaryVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        if (box) { s->setComponentID ("box"); s->setMouseDragSensitivity (100); }
        addAndMakeVisible (s);
        attach.add (new juce::AudioProcessorValueTreeState::SliderAttachment (proc.apvts, id, *s));
        juce::ignoreUnused (popupParent);
        if (box) s->setBounds (x, y + 8, 50, 36); else s->setBounds (x, y, 52, 52);
        labels.push_back ({ juce::Rectangle<int> (x - 14, y + 51, box ? 78 : 80, 18), text });

        Readout* number = nullptr;
        if (! box)
        {
            const juce::String name (id);
            number = readouts.add (new Readout());
            number->connect (*s, name == "f1" || name == "f2" || name == "ffreq" ? Readout::hertz
                               : name == "g1" || name == "g2" ? Readout::decibel : Readout::percent);
            number->setFont (din (15.0f));
            number->setBounds (x - 10, y + 68, 72, 17);
            addAndMakeVisible (number);
        }
        s->onValueChange = [this, number] { if (number != nullptr) number->refresh(); repaint(); };
    }

    void combo (const char* id, juce::Rectangle<int> bounds)
    {
        auto* c = combos.add (new juce::ComboBox());
        c->addItemList (proc.apvts.getParameter (id)->getAllValueStrings(), 1);
        c->setBounds (bounds);
        addAndMakeVisible (c);
        comboAttach.add (new juce::AudioProcessorValueTreeState::ComboBoxAttachment (proc.apvts, id, *c));
        c->onChange = [this] { repaint(); };
    }

    BobBass& proc;
    Look& look;
    std::array<juce::ToggleButton, 4> power;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttons;
    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::ComboBox> combos;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAttach;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> labels;
    juce::OwnedArray<Readout> readouts;
};

// Copia un preset de New Bass a "Mis presets", sin pisar otro
bool importPreset (const juce::File& file)
{
    auto xml = juce::parseXML (file);
    if (! file.hasFileExtension ("xml") || xml == nullptr || ! xml->hasTagName ("BOB")) return false;
    const auto mine = BobBass::presetRoot().getChildFile ("Mis presets");
    if (file.isAChildOf (BobBass::presetRoot())) return true;     // ya esta en la carpeta: no duplicar
    if (mine.createDirectory().failed()) return false;
    const auto target = mine.getNonexistentChildFile (file.getFileNameWithoutExtension(), ".xml");
    if (! file.copyFileTo (target)) return false;
    bob::setPresetGenre (target, bob::genreOfPreset (target));
    return true;
}

// Capa 3: onda que corre, cuatro controles de colores, robots, cohetes y naves
// Lista de sonidos de CAPA: como la de presets del bajo (buscar, borrar, cambiar nombre, restaurar originales)
class CapaList : public juce::Component, private juce::ListBoxModel
{
public:
    std::function<void (const juce::File&, bool)> onPick;     // archivo, cerrar la lista
    std::function<void()> onRestore, onClose, onChanged;

    CapaList (Look& l) : look (l)
    {
        search.setTextToShowWhenEmpty ("Search", juce::Colours::grey);
        search.onTextChange = [this] { if (! renaming.exists()) refresh(); };
        search.onReturnKey = [this] { if (renaming.exists()) finishRename(); };
        search.onEscapeKey = [this] { renaming = juce::File(); search.clear(); search.setTextToShowWhenEmpty ("Search", juce::Colours::grey); refresh(); };
        addAndMakeVisible (search);
        list.setModel (this);
        list.setRowHeight (30);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (list);
        for (auto* b : { &folderButton, &restoreButton, &closeButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }
        folderButton.onClick  = [this] { folder.createDirectory(); folder.revealToUser(); };
        restoreButton.onClick = [this] { if (onRestore) onRestore(); };
        closeButton.onClick   = [this] { if (onClose) onClose(); };
        setWantsKeyboardFocus (false);
    }

    void setFolder (const juce::File& f) { folder = f; reload(); }
    void reload()
    {
        all = folder.findChildFiles (juce::File::findFiles, false, "*.xml");
        all.sort();
        refresh();
    }
    const juce::Array<juce::File>& files() const { return all; }
    void setCurrent (const juce::File& f) { current = f; list.repaint(); }

    void resized() override
    {
        search.setBounds (14, 12, getWidth() - 28, 30);
        list.setBounds (14, 50, getWidth() - 28, getHeight() - 106);
        const int w = (getWidth() - 28 - 16) / 3;
        folderButton.setBounds (14, getHeight() - 46, w, 32);
        restoreButton.setBounds (14 + w + 8, getHeight() - 46, w, 32);
        closeButton.setBounds (14 + 2 * (w + 8), getHeight() - 46, w, 32);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (look.t.bg).darker (0.25f));
        g.setColour (juce::Colour (look.t.accent));
        sketchBox (g, getLocalBounds().toFloat().reduced (3), 2.4f);
        if (shown.isEmpty())
        {
            g.setFont (din (20.0f));
            g.setColour (juce::Colour (look.t.ink));
            g.drawFittedText ("No hay sonidos. Toca RESTAURAR ORIGINALES.", list.getBounds(), juce::Justification::centred, 2);
        }
    }

private:
    void refresh()
    {
        shown.clear();
        const auto q = search.getText().trim();
        for (const auto& f : all)
            if (q.isEmpty() || f.getFileNameWithoutExtension().containsIgnoreCase (q)) shown.add (f);
        list.updateContent();
        list.repaint();
        repaint();
    }
    void finishRename()
    {
        const auto name = juce::File::createLegalFileName (search.getText().trim());
        const auto target = renaming.getSiblingFile (name + ".xml");
        if (name.isNotEmpty() && ! target.exists()) renaming.moveFileTo (target);
        renaming = juce::File();
        search.clear();
        search.setTextToShowWhenEmpty ("Search", juce::Colours::grey);
        reload();
        if (onChanged) onChanged();
    }

    int getNumRows() override { return shown.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, shown.size())) return;
        const bool isCurrent = shown[row] == current;
        if (selected || isCurrent)
        {
            g.setColour (juce::Colour (look.t.accent).withAlpha (isCurrent ? 0.35f : 0.2f));
            g.fillRoundedRectangle (2.0f, 1.0f, (float) w - 4, (float) h - 2, 5.0f);
        }
        g.setFont (din (21.0f));
        g.setColour (juce::Colour (look.t.ink));
        g.drawText (shown[row].getFileNameWithoutExtension(), 12, 0, w - 24, h, juce::Justification::centredLeft);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! juce::isPositiveAndBelow (row, shown.size())) return;
        const auto file = shown[row];
        if (! e.mods.isPopupMenu()) { if (onPick) onPick (file, false); return; }
        juce::PopupMenu menu;
        menu.addItem (1, "Borrar");
        menu.addItem (2, "Cambiar nombre");
        menu.addSeparator();
        menu.addItem (3, "Restaurar sonidos originales");
        menu.showMenuAsync (juce::PopupMenu::Options(), [this, file] (int r)
        {
            if (r == 1) { file.deleteFile(); reload(); if (onChanged) onChanged(); }
            if (r == 2)
            {
                renaming = file;
                search.setText (file.getFileNameWithoutExtension(), false);
                search.setTextToShowWhenEmpty ("Nuevo nombre y Enter", juce::Colours::grey);
                search.grabKeyboardFocus();
                search.selectAll();
            }
            if (r == 3 && onRestore) onRestore();
        });
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
    {
        if (juce::isPositiveAndBelow (row, shown.size()) && onPick) onPick (shown[row], true);
    }

    Look& look;
    juce::TextEditor search;
    juce::ListBox list;
    juce::TextButton folderButton { "ABRIR CARPETA" }, restoreButton { "RESTAURAR ORIGINALES" }, closeButton { "CERRAR" };
    juce::File folder, current, renaming;
    juce::Array<juce::File> all, shown;
};

class CapaPage : public juce::Component
{
public:
    CapaPage (BobBass& p, Look& l) : proc (p), look (l), list (l)
    {
        setOpaque (true);
        power.setBounds (44, 28, 30, 30);
        powerSub.setBounds (44, 208, 30, 30);
        addAndMakeVisible (power);
        addAndMakeVisible (powerSub);
        powerAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "layerOn", power);
        powerSubAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "subOn", powerSub);
        const char* ids[6] = { "lwave", "loct", "lwidth", "lvol", "lsub", "bassLow" };
        const juce::Rectangle<int> at[6] = { { 296, 62, 68, 68 }, { 400, 76, 60, 46 }, { 506, 62, 68, 68 },
                                             { 616, 62, 68, 68 }, { 116, 244, 62, 62 }, { 318, 246, 46, 46 } };
        for (int i = 0; i < 6; ++i)
        {
            auto& s = sliders[(size_t) i];
            s.setName (ids[i]);
            s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            if (i == 1) { s.setComponentID ("box"); s.setMouseDragSensitivity (100); }
            s.setBounds (at[i]);
            s.onValueChange = [this] { for (auto& r : readouts) r.refresh(); repaint(); };
            addAndMakeVisible (s);
            attach[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, ids[i], s);
        }
        const juce::Rectangle<int> readAt[3] = { { 510, 156, 60, 20 }, { 620, 156, 60, 20 }, { 190, 272, 100, 34 } };
        for (int i = 0; i < 3; ++i)
        {
            auto& r = readouts[(size_t) i];
            r.connect (sliders[(size_t) (i + 2)], Readout::percent);
            r.setBounds (readAt[i]);
            addAndMakeVisible (r);
        }
        readouts[2].setVisible (false);                       // el porcentaje del sub se dibuja grande
        readouts[3].connect (sliders[5], Readout::percent);
        readouts[3].setBounds (312, 303, 58, 16);
        addAndMakeVisible (readouts[3]);

        installIdeas (false);
        list.setFolder (ideasFolder());
        list.onPick = [this] (const juce::File& f, bool close) { loadIdea (f); if (close) list.setVisible (false); };
        list.onRestore = [this] { installIdeas (true); list.reload(); };
        list.onClose = [this] { list.setVisible (false); };
        list.onChanged = [this] { if (! current.exists()) { current = juce::File(); } };
        list.setBounds (34, 20, 706, 302);
        addChildComponent (list);

        for (auto* b : { &prevButton, &nextButton })
        {
            b->setWantsKeyboardFocus (false);
            b->setComponentID ("small");
            addAndMakeVisible (*b);
        }
        prevButton.setBounds (452, 28, 26, 30);
        nameButton.setBounds (480, 28, 130, 30);
        nextButton.setBounds (612, 28, 26, 30);
        nameButton.setWantsKeyboardFocus (false);
        addAndMakeVisible (nameButton);
        prevButton.onClick = [this] { step (-1); };
        nextButton.onClick = [this] { step (1); };
        nameButton.onClick = [this] { showMenu(); };

        saveIdea.setBounds (644, 28, 86, 30);
        saveIdea.setWantsKeyboardFocus (false);
        saveIdea.onClick = [this] { if (nameBox.isVisible()) storeIdea(); else askName (true); };
        addAndMakeVisible (saveIdea);
        nameBox.setBounds (452, 28, 186, 30);
        nameBox.setTextToShowWhenEmpty ("Nombre y Enter", juce::Colours::grey);
        nameBox.onReturnKey = [this] { storeIdea(); };
        nameBox.onEscapeKey = [this] { askName (false); };
        addChildComponent (nameBox);

        for (auto* b : { &soloButton, &soloSubButton })
        {
            b->setClickingTogglesState (true);
            b->setComponentID ("pill");
            b->setWantsKeyboardFocus (false);
            b->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }
        soloButton.setBounds (70, 156, 178, 24);
        soloSubButton.setBounds (140, 206, 92, 22);
        soloButton.onClick    = [this] { proc.solo = soloButton.getToggleState(); };
        soloSubButton.onClick = [this] { proc.soloSub = soloSubButton.getToggleState(); };
        colourControls();
    }

    // ---- sonidos de CAPA: archivos .xml en la carpeta "Capas", junto a la de presets
    static juce::File ideasFolder() { return BobBass::presetRoot().getSiblingFile ("Capas"); }

    // ids en orden: onda, octava, ancho, volumen, mas sub, capa encendida, sub encendido, rango minimo, rango maximo
    static constexpr int numIds = 9;
    static const char* const* allIds()
    {
        static const char* const ids[numIds] = { "lwave", "loct", "lwidth", "lvol", "lsub", "layerOn", "subOn", "slo", "shi" };
        return ids;
    }

    static void writeIdea (const juce::File& file, const float* v)
    {
        juce::XmlElement xml ("CAPA");
        for (int k = 0; k < numIds; ++k) xml.setAttribute (allIds()[k], (double) v[k]);
        xml.writeTo (file);
    }

    // onda, octava, ancho, volumen, mas sub, rango minimo, rango maximo
    static void installIdeas (bool restore)
    {
        struct Idea { const char* name; float wave, oct, width, vol, sub, lo, hi; };
        static const Idea ideas[] = {
            { "Default - todo en cero",       0.0f, 0, 0.00f, 0.00f, 0.00f, 30, 60 },
            { "Sub - Puro 30-50",             0.0f, 0, 0.00f, 0.00f, 0.85f, 30, 50 },
            { "Sub - Pecho profundo",         0.0f, 0, 0.00f, 0.00f, 1.00f, 28, 45 },
            { "Sub - Suave 40-60",            0.0f, 0, 0.00f, 0.00f, 0.60f, 40, 60 },
            { "Sub y cuerpo - Suave",         0.0f, 1, 0.30f, 0.45f, 0.60f, 30, 60 },
            { "Sub y cuerpo - Pecho total",   0.7f, 0, 0.60f, 0.50f, 0.90f, 30, 55 },
            { "Cuerpo - Triangulo calido",    0.5f, 1, 0.40f, 0.50f, 0.00f, 30, 60 },
            { "Ancho - House",                1.0f, 1, 0.80f, 0.50f, 0.40f, 30, 60 },
            { "Ancho - Gigante",              1.0f, 1, 1.00f, 0.60f, 0.30f, 30, 60 },
            { "Brillo - Pluck",               0.5f, 2, 0.70f, 0.60f, 0.00f, 30, 60 },
            { "Brillo - Aire arriba",         1.0f, 2, 0.90f, 0.40f, 0.00f, 30, 60 },
            { "Reese - Ancho y sub",          1.0f, 1, 1.00f, 0.70f, 0.45f, 30, 60 } };
        const auto folder = ideasFolder();
        const auto marker = folder.getChildFile ("_originales.txt");
        if (! restore && marker.existsAsFile()) return;
        if (folder.createDirectory().failed()) return;
        for (const auto& i : ideas)
        {
            const float v[numIds] = { i.wave, i.oct, i.width, i.vol, i.sub, i.vol > 0 ? 1.0f : 0.0f, i.sub > 0 ? 1.0f : 0.0f, i.lo, i.hi };
            writeIdea (folder.getChildFile (juce::File::createLegalFileName (i.name) + ".xml"), v);
        }
        marker.replaceWithText ("ok");
    }

    void loadIdea (const juce::File& file)
    {
        const auto xml = juce::parseXML (file);
        if (xml == nullptr) return;
        float v[numIds] = {};
        for (int k = 0; k < 6; ++k) v[k] = (float) xml->getDoubleAttribute (allIds()[k]);
        v[6] = (float) xml->getDoubleAttribute ("subOn", v[4] > 0 ? 1.0 : 0.0);
        v[7] = (float) xml->getDoubleAttribute ("slo", 30.0);
        v[8] = (float) xml->getDoubleAttribute ("shi", 60.0);
        for (int k = 0; k < numIds; ++k) setParam (allIds()[k], v[k]);
        current = file;
        list.setCurrent (file);
    }

    // menu desplegable: lista de sonidos + borrar, cambiar nombre, restaurar originales, abrir carpeta
    void showMenu()
    {
        list.reload();
        const auto& all = list.files();
        juce::PopupMenu menu;
        for (int i = 0; i < all.size(); ++i)
            menu.addItem (100 + i, all[i].getFileNameWithoutExtension(), true, all[i] == current);
        if (all.isEmpty()) menu.addItem (1, "(no hay sonidos)", false);
        menu.addSeparator();
        const bool has = current.existsAsFile();
        menu.addItem (2, "Cambiar nombre del sonido actual", has);
        menu.addItem (3, "Borrar sonido actual", has);
        menu.addSeparator();
        menu.addItem (4, "Restaurar sonidos originales");
        menu.addItem (5, "Abrir carpeta");
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (nameButton).withMinimumWidth (nameButton.getWidth()),
                            [this, all] (int r)
        {
            if (r >= 100 && r - 100 < all.size()) loadIdea (all[r - 100]);
            else if (r == 2) { renamingIdea = true; askName (true); nameBox.setText (current.getFileNameWithoutExtension(), false); nameBox.selectAll(); }
            else if (r == 3) { current.deleteFile(); current = juce::File(); list.reload(); list.setCurrent (juce::File()); setEnergy (energy); }
            else if (r == 4) { installIdeas (true); list.reload(); }
            else if (r == 5) { ideasFolder().createDirectory(); ideasFolder().revealToUser(); }
        });
    }

    void step (int dir)
    {
        list.reload();
        const auto& all = list.files();
        if (all.isEmpty()) return;
        int i = all.indexOf (current);
        i = i < 0 ? (dir > 0 ? 0 : all.size() - 1) : (i + dir + all.size()) % all.size();
        loadIdea (all[i]);
    }

    void setParam (const char* id, float v)
    {
        auto* param = proc.apvts.getParameter (id);
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (v));
        param->endChangeGesture();
    }

    void askName (bool on)
    {
        if (! on) renamingIdea = false;
        nameBox.setVisible (on);
        for (auto* c : { (juce::Component*) &prevButton, (juce::Component*) &nameButton, (juce::Component*) &nextButton })
            c->setVisible (! on);
        saveIdea.setButtonText (on ? "OK" : "GUARDAR");
        if (on) { nameBox.clear(); nameBox.toFront (true); nameBox.grabKeyboardFocus(); }
    }

    void storeIdea()
    {
        const auto name = juce::File::createLegalFileName (nameBox.getText().trim());
        const bool wasRename = renamingIdea;
        askName (false);
        if (name.isEmpty() || ideasFolder().createDirectory().failed()) return;
        if (wasRename && current.existsAsFile())      // cambiar nombre: no toca los valores
        {
            const auto target = current.getSiblingFile (name + ".xml");
            if (! target.exists() && current.moveFileTo (target)) current = target;
            list.reload(); list.setCurrent (current); setEnergy (energy);
            return;
        }
        float v[numIds];
        for (int k = 0; k < numIds; ++k) v[k] = value (allIds()[k]);
        const auto file = ideasFolder().getChildFile (name + ".xml");
        writeIdea (file, v);
        current = file;
        list.reload();
        list.setCurrent (file);
    }

    void setEnergy (float e)
    {
        energy = e;
        const bool a = value ("layerOn") > 0.5f, s = value ("subOn") > 0.5f;      // lo apagado se ve opaco
        for (int i = 0; i < 4; ++i) sliders[(size_t) i].setAlpha (a ? 1.0f : 0.45f);
        readouts[0].setAlpha (a ? 1.0f : 0.45f); readouts[1].setAlpha (a ? 1.0f : 0.45f);
        soloButton.setAlpha (a ? 1.0f : 0.55f);
        sliders[4].setAlpha (s ? 1.0f : 0.55f);
        sliders[5].setAlpha (s ? 1.0f : 0.55f);
        readouts[3].setAlpha (s ? 1.0f : 0.55f);
        soloSubButton.setAlpha (s ? 1.0f : 0.55f);
        nameButton.setButtonText (current.existsAsFile() ? current.getFileNameWithoutExtension() : juce::String ("ELIGE UN SONIDO"));
    }

    void colourControls()
    {
        for (int i = 0; i < 6; ++i)
            sliders[(size_t) i].getProperties().set ("tint", (juce::int64) colour (i == 4 ? 4 : i == 5 ? 2 : i).getARGB());
        soloButton.getProperties().set ("tint", (juce::int64) colour (1).getARGB());
        soloSubButton.getProperties().set ("tint", (juce::int64) colour (0).getARGB());
        power.getProperties().set ("tint", (juce::int64) colour (1).getARGB());
        powerSub.getProperties().set ("tint", (juce::int64) green().getARGB());
        for (auto& r : readouts)
            r.setColour (juce::Label::textColourId, juce::Colour (look.t.ink));
        repaint();
    }

    // barra del rango (20 a 240 Hz, escala logaritmica): minimo = nave, maximo = cohete
    juce::Rectangle<float> bar() const { return { 470.0f, 262.0f, 244.0f, 24.0f }; }
    float xOf (float hz) const { return bar().getX() + std::log (hz / 20.0f) / std::log (12.0f) * bar().getWidth(); }
    float hzOf (float x) const { return 20.0f * std::exp ((x - bar().getX()) / bar().getWidth() * std::log (12.0f)); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (list.isVisible() || ! juce::Rectangle<float> (380, 236, 350, 60).contains (e.position)) return;
        const float lo = value ("slo"), hi = value ("shi");
        dragging = std::abs (e.position.x - xOf (lo)) <= std::abs (e.position.x - xOf (hi)) ? 0 : 1;
        if (xOf (lo) == xOf (hi)) dragging = e.position.x < xOf (lo) ? 0 : 1;
        for (auto* id : { "slo", "shi" }) proc.apvts.getParameter (id)->beginChangeGesture();
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging < 0) return;
        const float hz = std::round (hzOf (e.position.x));
        if (dragging == 0) setRaw ("slo", juce::jlimit (20.0f, value ("shi") - 5.0f, hz));
        else               setRaw ("shi", juce::jlimit (value ("slo") + 5.0f, 240.0f, hz));
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging < 0) return;
        dragging = -1;
        for (auto* id : { "slo", "shi" }) proc.apvts.getParameter (id)->endChangeGesture();
    }

    void paint (juce::Graphics& g) override
    {
        const juce::Colour ink (look.t.ink), black (0xff0b0b0f);
        const float t = (float) (juce::Time::getMillisecondCounter() % 1000000) * 0.001f;
        const bool layerOn = value ("layerOn") > 0.5f, subOn = value ("subOn") > 0.5f;
        g.fillAll (juce::Colour (look.t.bg).darker (0.15f));
        if (isWood (look.t.name)) woodGrain (g, 776.0f, 376.0f, juce::String (look.t.name) == "NOGAL");
        else if (! isLight() && ! isLime (look.t.name))
            starfield (g, 776, 376, 260, t * 3.0f);
        g.setColour (colour (5));
        sketchBox (g, { 34, 20, 706, 174 }, 2.6f);
        g.setColour (colour (0));
        sketchBox (g, { 34, 200, 706, 122 }, 2.6f);

        auto title = [&] (const juce::String& text, float x, float baseline)
        {
            for (int i = 0; i < text.length(); ++i)
            {
                const auto letter = text.substring (i, i + 1);
                if (letter == " ") { x += 7.0f; continue; }
                juce::GlyphArrangement glyph;
                glyph.addLineOfText (din (26.0f), letter, x, baseline + 2.5f * std::sin (t * 4.0f + (float) i * 0.6f));
                juce::Path outline;
                glyph.createPath (outline);
                g.setColour (black);
                g.strokePath (outline, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (colour (i % 6));
                g.fillPath (outline);
                x += glyph.getBoundingBox (0, -1, true).getWidth() + 2.0f;
            }
        };
        title ("CAPA 3  -  BRILLO Y ANCHO", 88.0f, 52.0f);
        title ("SUB", 84.0f, 232.0f);

        // pantalla de la onda de la capa
        const juce::Rectangle<float> wave (48, 66, 222, 84);
        g.setColour (juce::Colour (0xff08090b)); g.fillRect (wave);
        g.setColour (ink); sketchBox (g, wave, 1.6f);
        const float shape = value ("lwave"), size = 20.0f + 12.0f * energy;
        juce::Path line;
        for (int i = 0; i <= 206; ++i)
        {
            const double ph = (double) i / 70.0 + (double) t * (0.7 + 0.8 * energy);
            const float y = wave.getCentreY() - bob::layerShape (ph - std::floor (ph), shape, 0.0) * size;
            if (i == 0) line.startNewSubPath (56.0f, y); else line.lineTo (56.0f + (float) i, y);
        }
        g.setColour (colour (5).withAlpha (layerOn ? 1.0f : 0.4f));
        g.strokePath (line, juce::PathStrokeType (3.0f));

        const char* names[4] = { "ONDA", "OCT", "ANCHO", "VOLUMEN" };
        const int centres[4] = { 330, 430, 540, 650 };
        g.setFont (din (22.0f));
        for (int i = 0; i < 4; ++i)
        {
            g.setColour (colour (i).withAlpha (layerOn ? 1.0f : 0.5f));
            thick (g, names[i], juce::Rectangle<int> (centres[i] - 46, 132, 92, 24), juce::Justification::centred);
        }
        g.setFont (din (18.0f));
        g.setColour (ink.withAlpha (layerOn ? 1.0f : 0.5f));
        thick (g, shape < 0.25f ? "SINE" : shape < 0.75f ? "TRIANGLE" : "SAW",
               juce::Rectangle<int> (285, 155, 90, 20), juce::Justification::centred);

        // SUB: perilla grande con brillo que crece con el valor
        {
            const float amount = value ("lsub");
            const juce::Point<float> c (147.0f, 275.0f);
            const float glow = (subOn ? 1.0f : 0.35f) * (0.18f + 0.5f * amount + 0.25f * energy);
            juce::ColourGradient halo (colour (4).withAlpha (glow), c.x, c.y, colour (4).withAlpha (0.0f), c.x + 44, c.y, true);
            g.setGradientFill (halo);
            g.fillEllipse (c.x - 44, c.y - 44, 88, 88);
        }
        g.setFont (din (18.0f));
        g.setColour (colour (4).withAlpha (subOn ? 1.0f : 0.55f));
        thick (g, juce::String::fromUTF8 ("M\xc3\x81S SUB"), juce::Rectangle<int> (186, 250, 118, 22), juce::Justification::centredLeft);
        g.setFont (din (26.0f));
        g.setColour (ink.withAlpha (subOn ? 1.0f : 0.55f));
        thick (g, juce::String (juce::roundToInt (value ("lsub") * 100.0f)) + "%", juce::Rectangle<int> (186, 272, 118, 30), juce::Justification::centredLeft);
        g.setFont (din (22.0f));
        g.setColour (colour (1).withAlpha (subOn ? 1.0f : 0.5f));
        thick (g, "RANGO", juce::Rectangle<int> (392, 250, 76, 24), juce::Justification::centredLeft);
        g.setFont (din (16.0f));
        g.setColour (ink.withAlpha (subOn ? 1.0f : 0.5f));
        thick (g, "(Hz)", juce::Rectangle<int> (392, 272, 76, 18), juce::Justification::centredLeft);
        g.setFont (din (13.0f));
        g.setColour (colour (2).withAlpha (subOn ? 1.0f : 0.5f));
        thick (g, "BAJO GRAVE", juce::Rectangle<int> (298, 291, 86, 14), juce::Justification::centred);

        const float lo = value ("slo"), hi = value ("shi"), xa = xOf (lo), xb = xOf (hi);
        const auto b = bar();
        const float fade = subOn ? 1.0f : 0.45f;
        g.setColour (juce::Colour (0xff08090b)); g.fillRoundedRectangle (b, 6.0f);
        {
            juce::ColourGradient grad (colour (0).withAlpha (0.55f * fade), xa, 0, colour (5).withAlpha (0.55f * fade), xb, 0, false);
            g.setGradientFill (grad);
            g.fillRect (juce::Rectangle<float> (xa, b.getY() + 3, xb - xa, b.getHeight() - 6));
        }
        {   // una onda corre dentro del rango y crece con el sonido
            juce::Path sine;
            const float amp = 4.0f + 3.0f * energy;
            for (float x = xa; x <= xb; x += 1.0f)
            {
                const float y = b.getCentreY() + amp * std::sin ((x - xa) / juce::jmax (1.0f, xb - xa) * 12.5f - t * (3.0f + 3.0f * energy));
                if (x == xa) sine.startNewSubPath (x, y); else sine.lineTo (x, y);
            }
            g.setColour (ink.withAlpha (fade));
            g.strokePath (sine, juce::PathStrokeType (2.2f));
        }
        g.setColour (ink); g.drawRoundedRectangle (b, 6.0f, 1.8f);
        g.setFont (din (14.0f));
        for (int hz : { 20, 40, 60, 80, 120, 240 })
        {
            const float x = xOf ((float) hz);
            g.setColour (ink);
            g.drawLine (x, b.getBottom() + 1, x, b.getBottom() + 5, 1.0f);
            thick (g, juce::String (hz), juce::Rectangle<int> ((int) x - 18, (int) b.getBottom() + 4, 36, 14), juce::Justification::centred);
        }
        g.setFont (din (15.0f));
        g.setColour (colour (0)); thick (g, "MIN " + juce::String ((int) lo), juce::Rectangle<int> ((int) xa - 34, 304, 68, 16), juce::Justification::centred);
        g.setColour (colour (5)); thick (g, "MAX " + juce::String ((int) hi), juce::Rectangle<int> ((int) xb - 34, 304, 68, 16), juce::Justification::centred);
        {   // la nave marca el minimo y el cohete el maximo; se mecen un poquito
            const float bobA = 2.0f * std::sin (t * 2.5f), bobB = 2.0f * std::sin (t * 2.5f + 2.0f);
            toy (g, 3, xa, 250.0f + bobA, 10.0f, colour (0), energy, black);
            juce::Graphics::ScopedSaveState save (g);
            const float cy = 249.0f + bobB;
            juce::Path body;
            body.startNewSubPath (xb, cy - 15); body.lineTo (xb + 6, cy - 3); body.lineTo (xb + 6, cy + 8);
            body.lineTo (xb - 6, cy + 8); body.lineTo (xb - 6, cy - 3); body.closeSubPath();
            juce::Path flame;
            const float len = 5.0f + 4.0f * std::abs (std::sin (t * 9.0f));
            flame.addTriangle (xb - 4, cy + 8, xb + 4, cy + 8, xb, cy + 8 + len);
            g.setColour (colour (2)); g.fillPath (flame);
            juce::Path fins;
            fins.addTriangle (xb - 6, cy + 1, xb - 11, cy + 10, xb - 6, cy + 8);
            fins.addTriangle (xb + 6, cy + 1, xb + 11, cy + 10, xb + 6, cy + 8);
            g.setColour (colour (5)); g.fillPath (fins);
            g.setColour (juce::Colour (0xfff6f4ee)); g.fillPath (body);
            g.setColour (black); g.strokePath (body, juce::PathStrokeType (1.5f));
            g.setColour (colour (0)); g.fillEllipse (xb - 3, cy - 8, 6, 6);
        }

        // ayuda: que hace lo que esta debajo del mouse
        const std::pair<juce::Component*, const char*> help[] = {
            { &power,        "CAPA: prende o apaga la capa. Es como un segundo m\xc3\xbasico que toca tu misma nota." },
            { &sliders[0],   "ONDA: el timbre. Izquierda suave como una flauta, derecha filosa como un zumbido." },
            { &sliders[1],   "OCT: qu\xc3\xa9 tan agudo toca la capa. 0 = tu misma nota, +1 = una m\xc3\xa1s aguda. Arrastra arriba o abajo." },
            { &sliders[2],   "ANCHO: abre el sonido hacia los lados, como separar dos parlantes." },
            { &sliders[3],   "VOLUMEN: cu\xc3\xa1nta capa se suma a tu bajo. En cero no se escucha." },
            { &powerSub,     "SUB: prende o apaga el retumbo grave. Es independiente de la capa." },
            { &sliders[4],   "M\xc3\x81S SUB: crea un grave limpio que se siente en el pecho. Manda esta perilla: no baja tu bajo." },
            { &sliders[5],   "BAJO GRAVE: baja solo lo muy grave de tu bajo (debajo de 100 Hz) para dejarle sitio al sub. En cero no cambia nada." },
            { &nameButton,   "SONIDOS: menu de sonidos de CAPA: elegir, cambiar nombre, borrar y restaurar originales." },
            { &prevButton,   "Pasa al sonido anterior de la lista." },
            { &nextButton,   "Pasa al sonido siguiente de la lista." },
            { &saveIdea,     "GUARDAR: guarda como est\xc3\xa1n tus perillas. Aparece en la lista de sonidos." },
            { &soloButton,   "SOLO CAPA: calla tu bajo y el sub un momento para o\xc3\xadr solo la capa." },
            { &soloSubButton, "SOLO SUB: calla tu bajo y la capa un momento para o\xc3\xadr solo el sub." } };
        juce::String tip;
        for (const auto& h : help)
            if (h.first->isMouseOver (true)) tip = juce::String::fromUTF8 (h.second);
        if (tip.isEmpty() && isMouseOver() && juce::Rectangle<int> (290, 232, 440, 88).contains (getMouseXYRelative()))
            tip = juce::String::fromUTF8 ("RANGO: entre qu\xc3\xa9 graves se crea el sub. Arrastra la nave (m\xc3\xadnimo) y el cohete (m\xc3\xa1ximo).");
        if (proc.solo.load() && ! proc.soloSub.load() && (! layerOn || value ("lvol") <= 0))
            tip = juce::String::fromUTF8 ("SOLO CAPA est\xc3\xa1 en silencio: enciende CAPA y sube VOLUMEN.");
        if (proc.soloSub.load() && ! proc.solo.load() && (! subOn || value ("lsub") <= 0))
            tip = juce::String::fromUTF8 ("SOLO SUB est\xc3\xa1 en silencio: enciende SUB y sube M\xc3\x81S SUB.");
        g.setFont (din (18.0f));
        g.setColour (tip.isEmpty() ? colour (1) : ink);
        g.drawFittedText (tip.isEmpty() ? juce::String ("Pon el mouse sobre una perilla o boton y aqui te explico que hace.") : tip,
                          juce::Rectangle<int> (140, 326, 496, 34), juce::Justification::centred, 2);
        if (proc.userName != lastPreset)
        {
            lastPreset = proc.userName;
            current = juce::File();
            list.setCurrent (juce::File());
        }
        soloButton.setToggleState (proc.solo.load(), juce::dontSendNotification);
        soloSubButton.setToggleState (proc.soloSub.load(), juce::dontSendNotification);

        // naves, cohetes y cometas que cruzan; mas rapidos cuando suena
        const float speed = 1.0f + 1.5f * energy;
        travel += (t - lastTime > 0 && t - lastTime < 0.5f ? t - lastTime : 0.0f) * speed;
        lastTime = t;
        auto fly = [&] (int kind, float y, float r, int tint, float pace, float offset, bool leftwards)
        {
            float at = std::fmod (travel * pace + offset, 860.0f) - 40.0f;
            if (leftwards) at = 776.0f - at;
            juce::Graphics::ScopedSaveState save (g);
            if (kind == 2)     // el cohete apunta hacia donde va
                g.addTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi * (leftwards ? -0.8f : 0.8f), at, y));
            toy (g, kind, at, y, r, colour (tint), energy, black);
        };
        {   // nave grande con rayo
            float at = 776.0f - (std::fmod (travel * 40.0f + 300.0f, 860.0f) - 40.0f);
            juce::Path beam;
            beam.addTriangle (at - 3, 15, at + 3, 15, at + (float) std::sin (t * 3.0) * 4 + 0, 36);
            beam.addTriangle (at - 3, 15, at + 3, 15, at + 12, 36);
            g.setColour (colour (1).withAlpha (0.16f)); g.fillPath (beam);
            toy (g, 3, at, 9.0f, 11.0f, colour (2), energy, black);
        }
        fly (3, 9.0f, 9.0f, 0, 60.0f, 100.0f, false);
        fly (2, 364.0f, 10.0f, 2, 85.0f, 0.0f, false);
        fly (4, 366.0f, 9.0f, 1, 120.0f, 600.0f, true);
        fly (2, 364.0f, 9.0f, 4, 70.0f, 420.0f, true);
        toy (g, 1, 758.0f, 40.0f, 9.0f, colour (2), energy, black);
        toy (g, 0, 17.0f, 56.0f, 6.0f, colour (1), energy, black);
        toy (g, 0, 756.0f, 150.0f, 5.0f, colour (3), energy, black);
        toy (g, 1, 18.0f, 240.0f, 8.0f, colour (4), energy, black);

        // marcianitos que saltan en los bordes
        alien (g, 17.0f, 118.0f, 10.0f, colour (0), 0.0f);
        alien (g, 17.0f, 186.0f, 9.0f, green(), 1.3f);
        alien (g, 758.0f, 106.0f, 10.0f, colour (5), 2.1f);
        alien (g, 758.0f, 196.0f, 9.0f, colour (1), 3.4f);
        alien (g, 760.0f, 290.0f, 10.0f, colour (0), 4.4f);
        alien (g, 440.0f, 306.0f, 8.0f, green(), 5.5f);

        robot (g, 76.0f, 348.0f, colour (0), 0.0f);
        robot (g, 700.0f, 348.0f, colour (5), 1.9f);
        robot (g, 250.0f, 366.0f, colour (2), 3.0f, 0.4f);
        robot (g, 530.0f, 366.0f, colour (4), 4.6f, 0.4f);
    }

private:
    bool isLight() const { return juce::Colour (look.t.bg).getBrightness() > 0.8f; }
    juce::Colour green() const { return juce::Colour (isLight() ? 0xff1a9a4a : 0xff46dc78); }
    juce::Colour colour (int i) const
    {
        // celeste, amarillo, naranja, rojo, morado, rosado
        const juce::uint32 bright[6] = { 0xff40c8ff, 0xffffd21f, 0xffff8c28, 0xffff4646, 0xffaa6eff, 0xffff69b4 };
        juce::uint32 dark[6]   = { 0xff007fb0, 0xffb98200, 0xffd65000, 0xffc4000c, 0xff6a2fc0, 0xffc4307a };
        if (juce::String (look.t.name) == "LIMA CLARO") { dark[1] = 0xff5f7a00; dark[2] = 0xffc24a00; }
        if (juce::String (look.t.name) == "ROBLE") { dark[1] = 0xff7a4d00; dark[2] = 0xffb03a00; dark[0] = 0xff005f88; }
        return juce::Colour (isLight() ? dark[i] : bright[i]);
    }
    float value (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    void setRaw (const char* id, float v)
    {
        auto* param = proc.apvts.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (v));
    }

    // marcianito: cabeza redonda, antenas, ojos grandes; salta mas con el sonido
    void alien (juce::Graphics& g, float cx, float cy, float r, juce::Colour body, float phase)
    {
        const juce::Colour black (0xff0b0b0f), white (0xfff6f4ee);
        const float t = (float) (juce::Time::getMillisecondCounter() % 1000000) * 0.006f + phase;
        cy -= std::abs (std::sin (t)) * (2.0f + 6.0f * energy);
        const float sway = std::sin (t * 1.3f) * r * 0.35f;
        for (float side : { -1.0f, 1.0f })
        {
            const float ax = cx + side * r * 0.55f + sway * side, ay = cy - r * 1.75f;
            g.setColour (black); g.drawLine (cx + side * r * 0.35f, cy - r * 0.8f, ax, ay, 1.6f);
            g.setColour (colour (1)); g.fillEllipse (ax - r * 0.22f, ay - r * 0.22f, r * 0.44f, r * 0.44f);
            const float hy = cy + r * 0.6f - r * 0.9f * std::abs (std::sin (t * 2.0f + (side > 0 ? 1.5f : 0.0f)));    // bracitos que saludan
            g.setColour (black); g.drawLine (cx + side * r * 0.85f, cy + r * 0.45f, cx + side * r * 1.5f, hy, 2.4f);
            g.setColour (body); g.drawLine (cx + side * r * 0.85f, cy + r * 0.45f, cx + side * r * 1.5f, hy, 1.4f);
        }
        const juce::Rectangle<float> head (cx - r, cy - r * 0.9f, r * 2.0f, r * 1.8f);
        g.setColour (body); g.fillEllipse (head);
        g.setColour (black); g.drawEllipse (head, 1.5f);
        const bool blink = ((juce::Time::getMillisecondCounter() + (juce::uint32) (phase * 900)) % 2900) < 120;
        for (float side : { -1.0f, 1.0f })
        {
            const float ex = cx + side * r * 0.42f, ey = cy - r * 0.15f, er = r * 0.34f;
            if (blink) { g.setColour (black); g.drawLine (ex - er, ey, ex + er, ey, 1.4f); continue; }
            g.setColour (white); g.fillEllipse (ex - er, ey - er, er * 2, er * 2);
            g.setColour (black); g.drawEllipse (ex - er, ey - er, er * 2, er * 2, 1.0f);
            g.fillEllipse (ex - er * 0.45f + std::sin (t) * er * 0.3f, ey - er * 0.45f, er * 0.9f, er * 0.9f);
        }
        juce::Path smile;
        smile.addCentredArc (cx, cy + r * 0.15f, r * 0.4f, r * (0.2f + 0.25f * energy), 0.0f, juce::MathConstants<float>::pi * 0.75f, juce::MathConstants<float>::pi * 1.25f, true);
        g.setColour (black); g.strokePath (smile, juce::PathStrokeType (1.4f));
    }

    void robot (juce::Graphics& g, float cx, float cy, juce::Colour body, float phase, float size = 0.6f)
    {
        const juce::Colour white (0xfff6f4ee), black (0xff0b0b0f);
        const juce::uint32 now = juce::Time::getMillisecondCounter();
        const float t = (float) (now % 1000000) * 0.007f + phase;
        const juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::scale (size, size, cx, cy));
        cy -= std::abs (std::sin (t)) * (4.0f + 5.0f * energy);
        cx += std::sin (t * 0.5f) * 8.0f;
        const float tip = cx + 6.0f * std::sin (t + 1.0f);
        g.setColour (white); g.drawLine (cx, cy - 18, tip, cy - 31, 2.4f);
        g.setColour (colour (1)); g.fillEllipse (tip - 5, cy - 38, 10, 10);
        for (float side : { -1.0f, 1.0f })
        {
            const float hx = cx + side * 31, hy = cy + 22 - 22.0f * std::sin (t + (side < 0 ? 0.0f : 3.14f));
            const float fx = cx + side * 7;
            g.setColour (white);
            g.drawLine (cx + side * 12, cy + 22, hx, hy, 4.0f);
            g.drawLine (fx, cy + 34, fx + side * 4.0f * juce::jmax (0.0f, std::sin (t + side)), cy + 45, 4.0f);
            g.setColour (body); g.fillEllipse (hx - 4, hy - 4, 8, 8);
        }
        g.setColour (white); g.fillRoundedRectangle (cx - 20, cy - 18, 40, 32, 3);
        g.setColour (black); g.drawRoundedRectangle (cx - 20, cy - 18, 40, 32, 3, 2);
        const bool blink = (now + (juce::uint32) (phase * 700)) % 2500 < 130;
        for (float x : { -11.0f, 3.0f }) g.fillRect (cx + x, cy - (blink ? 5.0f : 9.0f), 8.0f, blink ? 1.5f : 8.0f);
        g.fillRect (cx - 8, cy + 3, 16.0f, 2.0f + 6.0f * juce::jmax (energy, 0.5f * std::abs (std::sin (t * 2))));
        g.setColour (body); g.fillRoundedRectangle (cx - 12, cy + 17, 24, 18, 3);
        g.setColour (black); g.drawRoundedRectangle (cx - 12, cy + 17, 24, 18, 3, 2);
    }

    BobBass& proc;
    Look& look;
    CapaList list;
    juce::File current;
    bool renamingIdea = false;
    float energy = 0, travel = 0, lastTime = 0;
    int dragging = -1;
    juce::ToggleButton power, powerSub;
    std::array<juce::Slider, 6> sliders;
    juce::TextButton prevButton { "<" }, nextButton { ">" }, nameButton { "ELIGE UN SONIDO" };
    juce::TextButton saveIdea { "GUARDAR" };
    juce::TextEditor nameBox;
    juce::TextButton soloButton { "SOLO CAPA" }, soloSubButton { "SOLO SUB" };
    juce::String lastPreset;
    std::array<Readout, 4> readouts;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAttach, powerSubAttach;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 6> attach;
};

class Browser : public juce::Component, private juce::ListBoxModel, private juce::KeyListener, public juce::FileDragAndDropTarget
{
public:
    std::function<void()> onSaveCurrent, onClose, onChange, onPlayFocus;
    std::function<void (int)> onStep;
    std::function<float()> level;

    Browser (BobBass& p, Look& l) : proc (p), look (l)
    {
        setOpaque (true);
        search.setTextToShowWhenEmpty ("Search", juce::Colours::grey);
        search.onTextChange = [this] { filter(); };
        search.onEscapeKey = [this] { if (onClose) onClose(); };
        list.setModel (this);
        list.addKeyListener (this);
        search.addKeyListener (this);
        list.setRowHeight (42);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        add.onClick = [this] { chooseFiles(); };
        save.onClick = [this] { if (onSaveCurrent) onSaveCurrent(); };
        close.onClick = [this] { if (onClose) onClose(); };
        folder.onClick = [] { BobBass::presetRoot().startAsProcess(); };
        for (auto* c : std::initializer_list<juce::Component*> { &search, &list, &add, &save, &folder, &close })
            addAndMakeVisible (c);
    }

    ~Browser() override { list.setModel (nullptr); }

    // lleva la lista hasta el preset que esta sonando
    void showCurrent()
    {
        for (int row = 0; row < rows.size(); ++row)
            if (ids[rows[row]] == proc.userName)
            {
                list.selectRow (row);
                list.scrollToEnsureRowIsOnscreen (row);
            }
        list.repaint();
    }

    void open()
    {
        message = juce::String();
        search.setText ({}, false);
        applyColours();
        reload();
        setVisible (true);
        toFront (false);
        showCurrent();
        if (onPlayFocus) onPlayFocus();
    }

    void reload()
    {
        ids = BobBass::presetList();
        fileGenres.clear();
        for (const auto& id : ids)
            fileGenres.add (bob::genreOfPreset (BobBass::presetFile (id)));
        favourites = BobBass::readList ("favoritos.txt");
        filter();
    }

    // si cambiaron los archivos en la carpeta, la lista se actualiza sola
    void refreshIfChanged() { if (BobBass::presetList() != ids) { reload(); if (onChange) onChange(); } }

    void applyColours()
    {
        const juce::Colour ink (look.t.ink), panel (look.t.panel), accent (look.t.accent);
        search.setColour (juce::TextEditor::backgroundColourId, panel);
        search.setColour (juce::TextEditor::textColourId, ink);
        search.setColour (juce::TextEditor::outlineColourId, ink.withAlpha (0.6f));
        search.setColour (juce::TextEditor::focusedOutlineColourId, accent);
        search.setFont (din (22.0f));
        search.applyFontToAllText (din (22.0f));
        search.applyColourToAllText (ink);
        repaint();
    }

    void resized() override
    {
        search.setBounds (60, 10, 652, 36);
        close.setBounds (720, 12, 44, 32);
        list.setBounds (12, 56, 752, 262);
        add.setBounds (12, 328, 196, 36);
        save.setBounds (214, 328, 250, 36);
        folder.setBounds (470, 328, 176, 36);
    }

    void paint (juce::Graphics& g) override
    {
        const juce::Colour ink (look.t.ink);
        g.fillAll (juce::Colour (look.t.bg).darker (0.2f));
        g.setColour (ink);
        sketchBox (g, { 8, 52, 760, 270 }, 1.8f);
        magnifier (g, 30, 26, ink);
        const float e = level ? level() : 0.0f;
        {   // fondo divertido en el hueco de la lista
            juce::Graphics::ScopedSaveState clip (g);
            g.reduceClipRegion (12, 56, 752, 262);
            if (juce::String (look.t.name) != "CUADROS" && ! isWood (look.t.name) && ! isLime (look.t.name)) starfield (g, 776, 320, 120, now() * 3.0f);
            const float spots[][4] = { {318,92,9,0}, {402,120,13,1}, {476,84,12,2}, {352,178,13,3}, {448,200,8,4}, {496,156,8,5},
                                       {310,250,12,1}, {394,268,14,2}, {474,262,10,0}, {330,134,6,0}, {420,70,7,5}, {430,150,6,0},
                                       {462,300,12,3}, {300,300,7,4} };
            int i = 0;
            for (const auto& p : spots)
            {
                toy (g, (int) p[3], p[0], p[1], p[2], juce::Colour (funColours[i % 5]), e, juce::Colour (0xff0b0b0f));
                ++i;
            }
        }
        g.setFont (din (17.0f));
        thick (g, message.isNotEmpty() ? message
                                       : juce::String (rows.size()) + " presets",
               650, 326, 126, 40, juce::Justification::centred);
    }

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        juce::Array<juce::File> list_;
        for (const auto& f : files) list_.add (juce::File (f));
        import (list_);
    }

    void import (const juce::Array<juce::File>& files)
    {
        int added = 0, other = 0;
        for (const auto& f : files)
            if (importPreset (f)) ++added; else ++other;
        message = other == 0 ? "Agregados: " + juce::String (added) : "No sirven: " + juce::String (other);
        search.setText ({}, false);
        reload();
        if (onChange) onChange();
    }

private:
    int getNumRows() override { return rows.size(); }

    juce::String nameOf (int id) const { return ids[id].fromLastOccurrenceOf ("/", false, false); }

    void filter()
    {
        rows.clear();
        const auto words = juce::StringArray::fromTokens (search.getText(), " ", "");
        for (int id = 0; id < ids.size(); ++id)
        {
            const auto text = ids[id] + " " + genreOf (id) + (favourites.contains (nameOf (id)) ? " favorito" : "");
            bool ok = true;
            for (const auto& w : words)
                ok = ok && (w.isEmpty() || text.containsIgnoreCase (w));
            if (ok) rows.add (id);
        }
        list.updateContent();
        list.repaint();
        repaint();
    }

    juce::String genreOf (int id) const { return fileGenres[id]; }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (! juce::isPositiveAndBelow (row, rows.size())) return;
        const int id = rows[row];
        const bool current = proc.userName == ids[id];
        const juce::Colour accent (look.t.accent);
        if (current)
        {
            g.setColour (accent.withAlpha (0.45f)); g.fillRoundedRectangle (2, 2, (float) w - 4, (float) h - 4, 8);
            g.setColour (accent); g.drawRoundedRectangle (2, 2, (float) w - 4, (float) h - 4, 8, 2);
        }
        const int genre = bob::genreIndex (genreOf (id));
        outlined (g, nameOf (id), { 16, 0, (float) w - 260, (float) h }, 26.0f, juce::Justification::centredLeft);
        bubbleText (g, genreOf (id), (float) w - 212, (float) h * 0.5f, 23.0f, juce::Colour (genreColours[genre]));
        {   // el robot baila con el sonido
            juce::Graphics::ScopedSaveState save (g);
            const float e = 0.3f + 0.7f * (level ? level() : 0.0f) * (current ? 1.0f : 0.55f);
            const float x = (float) w - 36, y = (float) h * 0.5f, beat = now() * 14.0f + (float) row;
            g.addTransform (juce::AffineTransform::rotation (0.25f * e * std::sin (beat), x, y)
                                .translated (0, -5.0f * e * std::abs (std::sin (beat))));
            genreBot (g, x, y, genre, favourites.contains (nameOf (id)));
        }
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! juce::isPositiveAndBelow (row, rows.size())) return;
        const int id = rows[row];
        if (e.mods.isPopupMenu()) { showMenu (id); return; }
        if (e.x > list.getVisibleRowWidth() - 60)          // clic en el robot: favorito
        {
            const bool fav = ! favourites.contains (nameOf (id));
            BobBass::setInList ("favoritos.txt", nameOf (id), fav);
            favourites = BobBass::readList ("favoritos.txt");
            list.repaint();
            return;
        }
        choose (id);
        if (onPlayFocus) onPlayFocus();           // listo para tocar
    }

    // doble clic (o Enter): elegir y volver a la pantalla principal
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent& e) override
    {
        if (e.x <= list.getVisibleRowWidth() - 60) returnKeyPressed (row);
    }

    void returnKeyPressed (int row) override
    {
        if (! juce::isPositiveAndBelow (row, rows.size())) return;
        choose (rows[row]);
        if (onClose) onClose();
        if (onPlayFocus) onPlayFocus();
    }

    void choose (int id)
    {
        if (proc.userName != ids[id]) proc.loadUserPreset (ids[id]);   // no pisar ajustes
        list.repaint();
        if (onChange) onChange();
    }

    bool keyPressed (const juce::KeyPress& key, juce::Component*) override     // flechas arriba y abajo
    {
        const int d = key.isKeyCode (juce::KeyPress::upKey) ? -1 : key.isKeyCode (juce::KeyPress::downKey) ? 1 : 0;
        if (d == 0 || ! onStep) return false;
        onStep (d);
        return true;
    }
    using juce::Component::keyPressed;

    void deleteKeyPressed (int row) override
    {
        if (juce::isPositiveAndBelow (row, rows.size())) remove (rows[row]);
    }

    void showMenu (int id)
    {
        juce::PopupMenu menu;
        menu.setLookAndFeel (&look);
        menu.addItem (1, "Borrar preset (Delete)");
        juce::PopupMenu list_;
        for (int i = 0; i < bob::numGenres; ++i)
            list_.addItem (100 + i, bob::genres[i], true, genreOf (id) == bob::genres[i]);
        menu.addSubMenu ("Cambiar genero", list_);
        menu.addItem (2, "Restaurar presets originales");
        const auto chosen = ids[id];
        juce::Component::SafePointer<Browser> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withParentComponent (getParentComponent()).withMousePosition(),
                            [safe, chosen] (int choice)
        {
            if (safe == nullptr || choice == 0) return;
            if (choice == 2) safe->proc.installPresets (true);
            else if (choice >= 100) bob::setPresetGenre (BobBass::presetFile (chosen), bob::genres[choice - 100]);
            else if (safe->ids.contains (chosen)) safe->remove (safe->ids.indexOf (chosen));
            safe->reload();
            if (safe->onChange) safe->onChange();
        });
    }

public:
    // el archivo va a la papelera
    void remove (int id)
    {
        const auto name = nameOf (id);
        const auto file = BobBass::presetFile (ids[id]);
        if (! file.moveToTrash()) file.deleteFile();
        BobBass::setInList ("favoritos.txt", name, false);
        message = "Borrado";
        reload();
        if (onChange) onChange();
    }

private:
    void chooseFiles()
    {
        chooser = std::make_unique<juce::FileChooser> ("Agregar presets de New Bass", BobBass::presetRoot(), "*.xml");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& c) { if (! c.getResults().isEmpty()) import (c.getResults()); });
    }

    BobBass& proc;
    Look& look;
    juce::TextEditor search;
    juce::ListBox list;
    juce::TextButton add { "+ AGREGAR PRESET" }, save { "GUARDAR SONIDO ACTUAL" }, folder { "ABRIR CARPETA" }, close { "X" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::StringArray ids, fileGenres, favourites;
    juce::Array<int> rows;
    juce::String message;
};

// Contenido fijo de 800 x 500; la ventana lo escala al 100% o 50%
class Panel : public juce::Component
{
public:
    Panel (BobBass& p, std::function<void()> resizeWindow)
        : proc (p), onResize (std::move (resizeWindow)), screen (p, look),
          fxPage (p, look, *this),
          capaPage (p, look),
          browser (p, look),
          keyboard (p.keys, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setLookAndFeel (&look);
        const char* ids[14] = { "punch", "wave", "grosor", "lp", "hp", "chorus",
                                "sub", "attack", "decay", "sustain", "release", "unison", "oct", "gain" };
        for (int i = 0; i < 14; ++i)
        {
            auto& s = knobs[(size_t) i];
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            s.setName (ids[i]);
            if (i == 11 || i == 12)
            {
                s.setComponentID ("box");
                s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
                s.setMouseDragSensitivity (110);
                s.setPopupDisplayEnabled (false, false, nullptr);
            }
            s.onValueChange = [this] { for (auto& r : readouts) r.refresh(); repaint(); };
            addAndMakeVisible (s);
            attach[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, ids[i], s);
        }

        // numeros: punch, grosor, filtros y todas las perillas pequenas
        const int knobOf[11] = { 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 13 };
        for (int i = 0; i < 11; ++i)
        {
            auto& r = readouts[(size_t) i];
            r.connect (knobs[(size_t) knobOf[i]], i < 2 ? Readout::ten : i < 4 ? Readout::hertz
                                                   : i == 10 ? Readout::decibel : Readout::percent, i < 4);
            addAndMakeVisible (r);
        }
        saveOk.onClick = [this] { nameBox.onReturnKey(); };
        addChildComponent (saveOk);
        presets.setComponentID ("preset");
        fxButton.setComponentID ("fx");
        capaButton.setComponentID ("fx");

        presets.onClick = [this] { if (browser.isVisible()) browser.setVisible (false); else openBrowser(); };
        browser.onClose = [this] { browser.setVisible (false); };
        browser.onChange = [this] { showSelected(); };
        browser.onSaveCurrent = [this] { askName(); };
        browser.onStep = [this] (int d) { step (d); };
        browser.onPlayFocus = [this] { grabPlayFocus(); };
        browser.level = [this] { return screen.energy(); };
        setWantsKeyboardFocus (true);
        keyboard.setKeyPressBaseOctave (3);      // letras A S D F... tocan en la zona de bajo
        for (auto* c : std::initializer_list<juce::Button*> { &prev, &next, &fxButton, &capaButton, &themeButton, &sizeButton, &presets })
        {
            c->setWantsKeyboardFocus (false);
            c->setMouseClickGrabsKeyboardFocus (false);
        }
        addChildComponent (browser);
        saveButton.onClick = [this] { askName(); };
        nameBox.setTextToShowWhenEmpty ("Nombre y pulsa Enter", juce::Colours::grey);
        nameBox.setInputRestrictions (40);
        nameBox.onReturnKey = [this]
        {
            if (proc.saveUserPreset (nameBox.getText()))
            {
                nameBox.setVisible (false);
                saveOk.setVisible (false);
                browser.reload();
                showSelected();
            }
        };
        nameBox.onEscapeKey = [this] { nameBox.setVisible (false); saveOk.setVisible (false); };
        addChildComponent (nameBox);
        prev.onClick = [this] { step (-1); grabPlayFocus(); };
        next.onClick = [this] { step (1); grabPlayFocus(); };
        themeButton.onClick = [this] { proc.theme = (proc.theme + 1) % numThemes; refresh(); };
        sizeButton.onClick  = [this] { showSizes(); };
        keyboard.setAvailableRange (24, 72);
        keyboard.setKeyWidth (800.0f / 29.0f);
        keyboard.setScrollButtonsVisible (false);

        for (auto* c : std::initializer_list<juce::Component*> { &screen, &presets, &prev, &next, &saveButton, &themeButton, &sizeButton, &keyboard })
            addAndMakeVisible (c);
        addAndMakeVisible (fxButton);
        fxButton.onClick = [this]
        {
            fxPage.setVisible (! fxPage.isVisible());
            fxButton.setButtonText (fxPage.isVisible() ? "<<" : "FX");
            if (fxPage.isVisible()) { browser.setVisible (false); closeCapa(); fxPage.toFront (false); }
        };
        addChildComponent (fxPage);
        addAndMakeVisible (capaButton);
        capaButton.onClick = [this]
        {
            capaPage.setVisible (! capaPage.isVisible());
            capaButton.setButtonText (capaPage.isVisible() ? "<<" : "CAPA");
            if (! capaPage.isVisible()) proc.solo = false; proc.soloSub = false;
            if (capaPage.isVisible()) { browser.setVisible (false); closeFx(); capaPage.toFront (false); }
        };
        addChildComponent (capaPage);
        setSize (800, 500);
        refresh();
    }

    ~Panel() override { setLookAndFeel (nullptr); }

    void grabPlayFocus() { if (keyboard.isShowing()) keyboard.grabKeyboardFocus(); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const int d = key.isKeyCode (juce::KeyPress::upKey) || key.isKeyCode (juce::KeyPress::leftKey) ? -1
                    : key.isKeyCode (juce::KeyPress::downKey) || key.isKeyCode (juce::KeyPress::rightKey) ? 1 : 0;
        if (d == 0) return false;
        step (d);
        grabPlayFocus();
        return true;
    }

    void tick()
    {
        screen.tick();
        if (browser.isVisible())
        {
            if (++folderCheck >= 30) { folderCheck = 0; browser.refreshIfChanged(); }
            browser.repaint();
        }
        if (fxPage.isVisible()) { fxPage.setEnergy (screen.energy()); fxPage.repaint(); }
        if (capaPage.isVisible()) { capaPage.setEnergy (screen.energy()); capaPage.repaint(); }
        int note = proc.lastNote.load();
        if (note >= 0 && ! proc.keys.isNoteOnForChannels (0xffff, note))
            note = -1;
        if (look.note != note)
        {
            look.note = note;
            repaint();
        }
        for (auto r : { juce::Rectangle<int> (196, 126, 92, 140), juce::Rectangle<int> (512, 126, 92, 142),
                        juce::Rectangle<int> (556, 318, 138, 122) })
            repaint (r);
        for (const auto& p : mainToys)
            repaint ((int) p[0] - 34, (int) p[1] - 34, 68, 68);
        showSelected();
    }

    void refresh()
    {
        look.apply (themes[proc.theme]);
        fxPage.colourControls();
        capaPage.colourControls();
        for (auto& r : readouts)
            r.setColour (juce::Label::textColourId, juce::Colour (look.t.ink));
        browser.applyColours();
        themeButton.setButtonText (themes[proc.theme].name);
        sizeButton.setButtonText (juce::String (proc.zoom.load()) + "%");
        showSelected();
        nameBox.setColour (juce::TextEditor::backgroundColourId, juce::Colour (look.t.panel));
        nameBox.setColour (juce::TextEditor::textColourId, juce::Colour (look.t.ink));
        nameBox.setColour (juce::TextEditor::outlineColourId, juce::Colour (look.t.accent));
        nameBox.setFont (din (20.0f));
        sendLookAndFeelChange();
        repaint();
    }

    void resized() override
    {
        prev.setBounds (296, 16, 28, 30);
        presets.setBounds (326, 16, 195, 30);
        nameBox.setBounds (326, 16, 128, 30);
        saveOk.setBounds (456, 16, 65, 30);
        next.setBounds (523, 16, 30, 30);
        saveButton.setBounds (557, 16, 60, 30);
        themeButton.setBounds (622, 16, 86, 30);
        sizeButton.setBounds (720, 16, 62, 30);
        screen.setBounds (270, 60, 260, 186);
        knobs[0].setBounds (58, 148, 156, 156);     // punch
        knobs[1].setBounds (340, 252, 120, 120);    // onda
        knobs[2].setBounds (586, 148, 156, 156);    // grosor
        knobs[3].setBounds (694, 336, 72, 72);       // LP (izquierda)
        knobs[4].setBounds (34, 336, 72, 72);      // HP (derecha)
        knobs[5].setBounds (496, 344, 62, 62);      // chorus
        knobs[6].setBounds (24, 58, 52, 52);        // sub
        for (int i = 0; i < 4; ++i)                  // ADSR
            knobs[(size_t) (7 + i)].setBounds (134 + i * 44, 358, 40, 40);
        knobs[11].setBounds (280, 288, 48, 36);      // unison
        knobs[12].setBounds (472, 288, 48, 36);      // octava
        knobs[13].setBounds (728, 58, 52, 52);       // gain
        fxButton.setBounds (174, 8, 56, 45);
        fxPage.setBounds (12, 58, 776, 376);
        capaButton.setBounds (232, 8, 62, 45);
        capaPage.setBounds (12, 58, 776, 376);
        browser.setBounds (12, 58, 776, 376);
        readouts[0].setBounds (105, 308, 62, 22);     // punch
        readouts[1].setBounds (633, 308, 62, 22);     // grosor
        readouts[2].setBounds (695, 406, 70, 22);     // LP
        readouts[3].setBounds (35, 406, 70, 22);      // HP
        readouts[4].setBounds (497, 419, 60, 14);     // chorus
        readouts[5].setBounds (24, 123, 52, 15);      // sub
        for (int i = 0; i < 4; ++i)
            readouts[(size_t) (6 + i)].setBounds (132 + i * 44, 414, 44, 15);
        readouts[10].setBounds (726, 123, 56, 15);    // gain
        for (int i = 0; i < 11; ++i)
            readouts[(size_t) i].setFont (din (i < 4 ? 19.0f : 15.0f));
        keyboard.setBounds (0, 440, 800, 60);
    }

    void paint (juce::Graphics& g) override
    {
        const juce::Colour bg (look.t.bg), ink (look.t.ink), accent (look.t.accent), accent2 (look.t.accent2);
        g.setGradientFill (juce::ColourGradient (bg.brighter (0.06f), 0, 0, bg.darker (0.25f), 0, 440, false));
        g.fillAll();

        if (juce::String (look.t.name) == "CUADROS")
        {
            g.fillAll (bg);
            g.setColour (juce::Colour (0x66f2b23e));
            for (int x = 6; x < 800; x += 28) g.fillRect (x, 0, 12, 440);
            for (int y = 6; y < 440; y += 28) g.fillRect (0, y, 800, 12);
        }

        if (juce::String (look.t.name) == "NEGRO")
            starfield (g, 800, 440, 230, 1.0f);

        if (isWood (look.t.name)) woodGrain (g, 800.0f, 440.0f, juce::String (look.t.name) == "NOGAL");
        juce::Random grain (7);                       // textura de pizarra
        for (int i = 0; i < (isWood (look.t.name) || isLime (look.t.name) ? 0 : 2600); ++i)
        {
            g.setColour ((i % 2 ? ink : juce::Colours::black).withAlpha (0.07f));
            g.fillRect (grain.nextFloat() * 800, grain.nextFloat() * 440, 1.6f, 1.6f);
        }

        g.setColour (ink.withAlpha (0.85f));
        sketch (g, { { 14, 54 }, { 786, 54 } });

        const bool fun = juce::String (look.t.name) == "PLOMO" || juce::String (look.t.name) == "NEGRO";
        const juce::Colour yellow (funColours[0]), green (funColours[1]), blue (funColours[2]), red (funColours[3]);
        drawDoodles (g, ink, fun ? green : accent, fun ? blue : accent2,
                     fun ? yellow : accent2, fun ? red : ink);
        const float e = screen.energy();
        if (fun)
        {
            int i = 0;
            for (const auto& p : mainToys)
            {
                toy (g, (int) p[3], p[0], p[1], p[2], juce::Colour (funColours[i % 5]), e, juce::Colour (0xff0b0b0f));
                ++i;
            }
        }
        const juce::Colour body (look.t.panel);
        auto dance = [&] (float cx, float feet, float phase, auto&& draw)
        {
            juce::Graphics::ScopedSaveState save (g);
            const float t = (float) (juce::Time::getMillisecondCounter() % 1000000) * 0.007f + phase;
            const float hop = std::abs (std::sin (t)) * (2.5f + 7.0f * e);
            g.addTransform (juce::AffineTransform::rotation (std::sin (t) * (0.07f + 0.08f * e), cx, feet).translated (0, -hop));
            // los brazos suben y bajan aunque no haya sonido
            draw (juce::jlimit (0.0f, 1.0f, e + 0.35f * (0.5f + 0.5f * std::sin (t * 2.0f))));
        };
        dance (242.0f, 252.0f, 0.0f, [&] (float m) { drawAntennaBot (g, 242.0f, 160.0f - 3.0f * e, m, ink, body, fun ? green : accent); });
        dance (558.0f, 255.0f, 2.1f, [&] (float m) { drawBoxBot     (g, 558.0f, 160.0f - 3.0f * e, m, ink, body, fun ? blue : accent2); });
        dance (612.0f, 427.0f, 4.2f, [&] (float m) { drawBassBot    (g, 612.0f, 348.0f - 2.0f * e, m, ink, body, fun ? red : accent); });

        {   // titulo con letras burbuja, un color por tema
            const juce::String name (look.t.name);
            const juce::Colour colour (name == "PLOMO" ? 0xffffd21f : name == "NEGRO" ? 0xff3ddc5a
                                       : name == "CUADROS" ? 0xffff3b3b : name == "ROBLE" ? 0xff9a3a0c : name == "NOGAL" ? 0xffffc857 : name.startsWith ("LIMA") ? 0xffccff00 : 0xff29d3ff);
            juce::Graphics::ScopedSaveState save (g);
            const float scale = juce::jmin (1.0f, 134.0f / bubbleWidth ("NEW BASS", 40.0f));
            g.addTransform (juce::AffineTransform::scale (scale, 1.0f, 27.0f, 0.0f));
            bubbleText (g, "NEW BASS", 27.0f, 31.0f, 40.0f, colour);
        }

        auto label = [&] (const juce::String& text, int x, int y, int w, float size)
        {
            g.setFont (din (size));
            g.setColour (ink);
            thick (g, text, x, y, w, (int) size + 2, juce::Justification::centred);
        };
        {
            const juce::Rectangle<float> sheet (0, 0, 800, 440);
            juce::Random rnd (21);
            const auto edge = tornPath (sheet, 5.5f, 5.0f, rnd);
            juce::Path outside = edge;
            outside.addRectangle (sheet);
            outside.setUsingNonZeroWinding (false);
            g.setColour (juce::Colour (0xff121214));
            g.fillPath (outside);
            g.setColour (juce::Colour (0xfff7f2e4));
            g.strokePath (edge, juce::PathStrokeType (2.2f));
        }

        label ("PUNCH", 60, 122, 152, 30);
        label ("GROSOR", 588, 122, 152, 30);
                label ("HP", 13, 362, 24, 22);      
        label ("LP", 763, 362, 24, 22);    
        label ("SUB", 24, 108, 52, 17);
        label ("GAIN", 728, 108, 52, 17);
        label ("UNISON", 270, 325, 68, 17);
        label ("OCT", 466, 325, 60, 17);
        const char* adsr[4] = { "A", "D", "S", "R" };
        for (int i = 0; i < 4; ++i) label (adsr[i], 134 + i * 44, 397, 40, 17);
        label ("CHORUS", 487, 401, 80, 18);
        g.setColour (accent);
        sketch (g, { { 104, 154 - 2 }, { 168, 154 - 4 } }, 2.0f);
        sketch (g, { { 628, 154 - 4 }, { 702, 154 - 2 } }, 2.0f);

        // Dibujo de la onda actual, debajo de la perilla del medio
        const float wave = (float) knobs[1].getValue();
        const juce::Rectangle<float> box (352, 366, 96, 38);
        g.setColour (juce::Colour (0xff08090b));
        g.fillRect (box.expanded (8, 5));
        g.setColour (juce::Colour (0xffeeebe3));
        sketchBox (g, box.expanded (8, 5), 1.5f);
        juce::Path path;
        for (int i = 0; i <= 192; ++i)
        {
            const float ph = std::fmod ((float) i / 96.0f, 1.0f);
            const float v = bob::morph (wave, ph, 0.0001f);
            const float x = box.getX() + box.getWidth() * (float) i / 192.0f;
            const float y = box.getCentreY() - v * box.getHeight() * 0.36f;
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        g.setColour (accent);
        g.strokePath (path, juce::PathStrokeType (2.0f));
    }

private:
    static void drawDoodles (juce::Graphics& g, juce::Colour ink, juce::Colour accent, juce::Colour accent2,
                             juce::Colour bolt, juce::Colour extra)
    {
        // dos valvulas de vacio (izquierda)
        for (float x : { 96.0f, 140.0f })
        {
            g.setColour (ink);
            sketch (g, { { x, 104 }, { x, 76 }, { x + 5, 66 }, { x + 17, 62 }, { x + 29, 66 }, { x + 34, 76 }, { x + 34, 104 } });
            sketchBox (g, { x - 3, 104, 40, 9 });
            for (float px : { 6.0f, 17.0f, 28.0f }) sketch (g, { { x + px, 113 }, { x + px, 119 } });
            sketch (g, { { x + 10, 104 }, { x + 10, 84 }, { x + 24, 84 }, { x + 24, 104 } }, 1.1f);
            g.setColour (accent2);
            sketch (g, { { x + 10, 84 }, { x + 14, 76 }, { x + 17, 84 }, { x + 21, 76 }, { x + 24, 84 } }, 1.6f);
        }
        g.setColour (ink);
        sketch (g, { { 174, 108 }, { 178, 108 }, { 182, 96 }, { 200, 112 }, { 226, 104 }, { 256, 104 } }, 1.4f); // cable
        sketchBox (g, { 190, 62, 60, 20 }, 1.2f);
        g.setFont (din (16.0f)); thick (g, "TUBE", 190, 62, 60, 20, juce::Justification::centred);

        // altavoz con ondas (derecha)
        g.saveState();
        g.addTransform (juce::AffineTransform::translation (-28.0f, 0.0f));
        sketchBox (g, { 656, 62, 62, 60 });
        sketchOval (g, 687, 98, 19, 19); sketchOval (g, 687, 98, 8, 8); sketchOval (g, 687, 71, 6, 6);
        g.setColour (accent);
        for (float d : { 0.0f, 10.0f, 20.0f })
        {
            sketch (g, { { 728 + d, 80 }, { 734 + d, 92 }, { 728 + d, 104 } }, 1.8f);
            sketch (g, { { 646 - d, 80 }, { 640 - d, 92 }, { 646 - d, 104 } }, 1.8f);
        }

        g.restoreState();

        // rayo, estrellas y notas
        auto star = [&g] (float x, float y, float r)
        {
            sketch (g, { { x - r, y }, { x + r, y } }, 1.4f);
            sketch (g, { { x, y - r }, { x, y + r } }, 1.4f);
        };
        g.setColour (bolt);
        sketch (g, { { 246, 270 }, { 232, 296 }, { 244, 296 }, { 230, 326 }, { 260, 288 }, { 247, 288 }, { 258, 270 } }, 2.0f, true);
        star (86, 66, 5); star (568, 76, 6); star (772, 140, 5); star (326, 268, 4);
        g.setColour (extra);
        sketchOval (g, 547, 289, 8, 6, 2.4f); sketch (g, { { 555, 289 }, { 555, 258 }, { 568, 268 } }, 2.4f);
        star (36, 134, 4); star (764, 230, 7); star (214, 290, 4);
        g.setColour (ink);

        // cuerda de bajo vibrando
        juce::Path string;
        for (int i = 0; i <= 120; ++i)
        {
            const float x = 130.0f + (float) i * 1.5f;
            const float y = 346.0f + 8.0f * std::sin ((float) i * 0.4f) * std::sin ((float) i / 120.0f * juce::MathConstants<float>::pi);
            if (i == 0) string.startNewSubPath (x, y); else string.lineTo (x, y);
        }
        g.strokePath (string, juce::PathStrokeType (1.5f));
        sketch (g, { { 130, 336 }, { 130, 356 } }, 3.0f); sketch (g, { { 310, 336 }, { 310, 356 } }, 3.0f);
        g.setFont (din (16.0f)); thick (g, "SINE  /  TRIANGLE  /  SAW", 310, 412, 180, 18, juce::Justification::centred);
    }

    // adornos animados de PLOMO y NEGRO: x, y, tamano, tipo
    static constexpr float mainToys[7][4] = { {36,176,9,1}, {38,300,10,2}, {766,190,10,3},
                                              {763,300,9,1}, {324,348,8,5}, {478,354,8,0}, {214,238,7,0} };

    static void part (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, juce::Colour ink, float corner = 4)
    {
        g.setColour (fill); g.fillRoundedRectangle (r, corner);
        g.setColour (ink);  g.drawRoundedRectangle (r, corner, 2.0f);
    }

    static void eye (juce::Graphics& g, float x, float y, float r, float e, juce::Colour glow)
    {
        g.setColour (juce::Colour (0xff08090b)); g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
        const bool blink = (juce::Time::getMillisecondCounter() + (juce::uint32) x) % 2800 < 130;   // parpadeo
        const float p = blink ? r * 0.08f : r * (0.35f + 0.5f * e);
        g.setColour (glow);                      g.fillEllipse (x - p, y - p, 2 * p, 2 * p);
    }

    // robot redondo: la antena brilla y los brazos suben con el golpe
    static void drawAntennaBot (juce::Graphics& g, float cx, float y, float e,
                                juce::Colour ink, juce::Colour body, juce::Colour glow)
    {
        g.setColour (ink);  sketch (g, { { cx, y + 12 }, { cx, y + 2 } });
        g.setColour (glow); g.fillEllipse (cx - 4 - 2 * e, y - 6 - 2 * e, 8 + 4 * e, 8 + 4 * e);
        part (g, { cx - 24, y + 22, 6, 14 }, body, ink, 2);
        part (g, { cx + 18, y + 22, 6, 14 }, body, ink, 2);
        part (g, { cx - 19, y + 12, 38, 32 }, body, ink, 11);
        eye (g, cx - 8, y + 27, 6.5f, e, glow); eye (g, cx + 8, y + 27, 6.5f, e, glow);
        part (g, { cx - 13, y + 48, 26, 28 }, body, ink, 7);
        sketchOval (g, cx, y + 62, 6, 6);
        sketch (g, { { cx - 13, y + 54 }, { cx - 23, y + 62 - 18 * e }, { cx - 20, y + 72 - 30 * e } }, 2.6f);
        sketch (g, { { cx + 13, y + 54 }, { cx + 23, y + 62 - 18 * e }, { cx + 20, y + 72 - 30 * e } }, 2.6f);
        for (float dx : { -7.0f, 7.0f })
        {
            sketch (g, { { cx + dx, y + 76 }, { cx + dx, y + 86 } }, 3.0f);
            part (g, { cx + dx - 6, y + 86, 12, 6 }, body, ink, 3);
        }
    }

    // robot cuadrado: la boca es un vumetro
    static void drawBoxBot (juce::Graphics& g, float cx, float y, float e,
                            juce::Colour ink, juce::Colour body, juce::Colour glow)
    {
        g.setColour (ink);  sketch (g, { { cx - 8, y + 8 }, { cx - 14, y - 3 } });
        sketch (g, { { cx + 8, y + 8 }, { cx + 14, y - 3 } });
        sketchOval (g, cx - 15, y - 5, 2.5f, 2.5f); sketchOval (g, cx + 15, y - 5, 2.5f, 2.5f);
        part (g, { cx - 20, y + 8, 40, 36 }, body, ink, 3);
        eye (g, cx - 9, y + 20, 5.5f, e, glow); eye (g, cx + 9, y + 20, 5.5f, e, glow);
        for (int i = 0; i < 6; ++i)
        {
            const float h = 2.0f + 8.0f * e * std::abs (std::sin ((float) i * 1.9f + 1.0f));
            g.setColour (ink); g.fillRect (cx - 15 + (float) i * 5.2f, y + 37 - h * 0.5f, 3.4f, h);
        }
        part (g, { cx - 17, y + 48, 34, 30 }, body, ink, 5);
        g.setColour (ink);
        for (int i = 0; i < 3; ++i) sketch (g, { { cx - 9, y + 56 + (float) i * 7 }, { cx + 9, y + 56 + (float) i * 7 } }, 1.4f);
        sketch (g, { { cx - 17, y + 54 }, { cx - 24, y + 68 }, { cx - 21, y + 75 } }, 2.4f);
        sketch (g, { { cx + 17, y + 54 }, { cx + 24, y + 68 }, { cx + 21, y + 75 } }, 2.4f);
        for (float dx : { -9.0f, 9.0f })
        {
            sketch (g, { { cx + dx - 4, y + 78 }, { cx + dx - 4, y + 90 } }, 1.6f);
            sketch (g, { { cx + dx + 4, y + 78 }, { cx + dx + 4, y + 90 } }, 1.6f);
            sketch (g, { { cx + dx - 4, y + 84 }, { cx + dx + 4, y + 84 } }, 1.4f);
            part (g, { cx + dx - 7, y + 90, 14, 5 }, body, ink, 2);
        }
    }

    // robot bajista
    static void drawBassBot (juce::Graphics& g, float cx, float y, float e,
                             juce::Colour ink, juce::Colour body, juce::Colour glow)
    {
        g.setColour (ink); sketch (g, { { cx, y + 6 }, { cx + 6 * e, y - 6 } });
        sketchOval (g, cx + 6 * e, y - 9, 3, 3);
        part (g, { cx - 22, y + 6, 44, 30 }, body, ink, 8);
        part (g, { cx - 29, y + 13, 7, 15 }, body, ink, 3);       // audifonos
        part (g, { cx + 22, y + 13, 7, 15 }, body, ink, 3);
        g.setColour (ink); sketch (g, { { cx - 26, y + 13 }, { cx - 18, y + 3 }, { cx + 18, y + 3 }, { cx + 26, y + 13 } }, 2.4f);
        eye (g, cx - 9, y + 19, 5.5f, e, glow); eye (g, cx + 9, y + 19, 5.5f, e, glow);
        g.setColour (ink); sketch (g, { { cx - 8, y + 30 }, { cx, y + 32 + 3 * e }, { cx + 8, y + 30 } }, 1.8f);
        part (g, { cx - 16, y + 39, 32, 28 }, body, ink, 6);
        sketch (g, { { cx - 8, y + 67 }, { cx - 11, y + 78 }, { cx - 18, y + 79 } }, 3.0f);
        sketch (g, { { cx + 8, y + 67 }, { cx + 11, y + 78 }, { cx + 18, y + 79 } }, 3.0f);
        part (g, { cx - 24, y + 49, 27, 19 }, glow, ink, 9);       // bajo
        sketch (g, { { cx - 12, y + 57 }, { cx + 36, y + 36 } }, 4.0f);
        part (g, { cx + 33, y + 29, 11, 10 }, glow, ink, 3);
        g.setColour (ink);
        sketch (g, { { cx - 16, y + 45 }, { cx - 22, y + 56 }, { cx - 12, y + 59 + 4 * e } }, 2.4f);
        sketch (g, { { cx + 16, y + 45 }, { cx + 24, y + 50 }, { cx + 20, y + 43 } }, 2.4f);
    }

    void showSelected()
    {
        const auto name = proc.displayName();
        if (presets.getButtonText() != name) presets.setButtonText (name);
    }

    void closeFx()   { fxPage.setVisible (false);   fxButton.setButtonText ("FX"); }
    void closeCapa() { capaPage.setVisible (false); capaButton.setButtonText ("CAPA"); proc.solo = false; proc.soloSub = false; }

    void openBrowser()
    {
        closeFx();
        closeCapa();
        browser.open();
    }

    void askName()
    {
        if (nameBox.isVisible()) { nameBox.onEscapeKey(); return; }
        // nombre ya puesto: se puede guardar con un clic, sin teclear
        auto name = proc.userName.startsWith ("Mis presets/") ? proc.displayName() : juce::String();
        for (int i = 1; name.isEmpty(); ++i)
            if (! BobBass::presetFile ("Mis presets/Mi preset " + juce::String (i)).exists()) name = "Mi preset " + juce::String (i);
        saveOk.setVisible (true);
        saveOk.toFront (false);
        nameBox.setText (name, false);
        nameBox.setVisible (true);
        nameBox.toFront (true);
        nameBox.grabKeyboardFocus();
        nameBox.selectAll();
    }

    void showSizes()
    {
        juce::PopupMenu menu;
        menu.setLookAndFeel (&look);
        for (int z = 50; z <= 100; z += 10)
            menu.addItem (z, juce::String (z) + "%", true, z == proc.zoom.load());
        juce::Component::SafePointer<Panel> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (sizeButton).withParentComponent (this), [safe] (int z)
        {
            if (safe == nullptr || z == 0) return;
            safe->proc.zoom = z;
            safe->refresh();
            safe->onResize();
        });
    }

    void step (int d)
    {
        const auto list_ = BobBass::presetList();
        if (list_.isEmpty()) return;
        const int now = list_.indexOf (proc.userName), total = list_.size();
        const int to = now < 0 ? (d > 0 ? 0 : total - 1) : (now + d + total) % total;
        proc.loadUserPreset (list_[to]);
        showSelected();
        if (browser.isVisible()) browser.showCurrent();
    }

    BobBass& proc;
    std::function<void()> onResize;
    Look look;
    Screen screen;
    FxPage fxPage;
    CapaPage capaPage;
    Browser browser;
    juce::TextButton fxButton { "FX" }, capaButton { "CAPA" };
    std::array<juce::Slider, 14> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 14> attach;
    juce::TextButton presets;
    juce::TextButton prev { "<" }, next { ">" }, themeButton, sizeButton, saveButton { "SAVE" };
    juce::TextEditor nameBox;
    juce::TextButton saveOk { "GUARDAR" };
    std::array<Readout, 11> readouts;
    int folderCheck = 0;
    Keys keyboard;
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (BobBass& p) : AudioProcessorEditor (p), proc (p), panel (p, [this] { fit(); })
    {
        addAndMakeVisible (panel);
        fit();
        startTimerHz (30);
    }
    ~Editor() override { proc.solo = false; proc.soloSub = false; }        // sin ventana no hay como apagarlo

private:
    void fit()
    {
        const float s = (float) proc.zoom.load() / 100.0f;
        panel.setTransform (juce::AffineTransform::scale (s));
        setSize (juce::roundToInt (800 * s), juce::roundToInt (500 * s));
    }
    void timerCallback() override { panel.tick(); }

    BobBass& proc;
    Panel panel;
};
}

juce::AudioProcessorEditor* BobBass::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BobBass(); }
