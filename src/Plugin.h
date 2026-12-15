#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include "Presets.h"
#include "Fx.h"
#include "ClassicFx.h"
#include "Genre.h"
#include "Layer.h"

class BobBass : public juce::AudioProcessor
{
public:
    BobBass();
    void prepareToPlay (double rate, int) override { engine.prepare (rate); fx.prepare (rate); master.prepare (rate);
                                             classicEngine.prepare (rate); classicFx.prepare (rate); layer.prepare (rate); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "New Bass"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
    int getNumPrograms() override { return bob::numPresets; }
    int getCurrentProgram() override { return juce::jmax (0, program.load()); }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int i) override { return bob::presets[i].name; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // los presets son archivos .xml en Documentos/New Bass/Presets; se pueden mover y borrar
    static juce::File dataFolder();                        // favoritos y ajustes
    static juce::File presetRoot();
    static juce::File presetFile (const juce::String& id) { return presetRoot().getChildFile (id + ".xml"); }
    static juce::StringArray presetList();                 // "Carpeta/Nombre", en orden
    static juce::String factoryId (int index);
    void installPresets (bool restore);                    // escribe los originales que falten
    bool saveUserPreset (const juce::String& name);        // en "Mis presets"
    bool loadUserPreset (const juce::String& id);
    void loadFactory (int index) { program = -1; setCurrentProgram (index); }
    juce::String displayName() const { return userName.fromLastOccurrenceOf ("/", false, false); }
    static juce::StringArray readList (const juce::String& file);
    static void setInList (const juce::String& file, const juce::String& name, bool in);
    juce::String userName;                      // preset actual: "Carpeta/Nombre"

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keys;
    std::atomic<float> level { 0 };
    std::atomic<bool> solo { false }, soloSub { false };   // escuchar solo la capa / solo el sub
    std::atomic<int> program { 0 }, lastNote { -1 }, theme { 0 }, zoom { 100 };

private:
    void resetFx();
    void applyPreset (int index);
    std::vector<std::pair<juce::String, float>> presetValues (int index) const;
    void setValue (const char* id, float value);
    void applyState (const juce::ValueTree& state);
    // los presets creados antes del sonido nuevo suenan con el motor de entonces
    static bool isClassic (const juce::ValueTree& state, const juce::String& id);
    bob::Layer layer;                                    // capa 3
    std::vector<float> layerLeft, layerRight, deepBuffer;
    float deepNow = 0, baseNow = 1, lowNow = 0, lowB[3] = {}, lowA[2] = {}, lowZ[2][2][2] = {};
    std::atomic<float>* layerRaw[9] = {};
    std::atomic<float>* bassLowRaw = nullptr;
    bobc::Engine classicEngine;
    bobc::Fx classicFx;
    std::atomic<float>* classicMode = nullptr;
    bool wasClassic = true;
    bob::Master master;
    std::vector<float> subBuffer;
    bob::Engine engine;
    bob::Fx fx;
    std::atomic<float>* gainDb = nullptr;
    float lastGain = 1.0f;
    std::array<std::atomic<float>*, bob::numFx> fxRaw {};
    std::array<std::atomic<float>*, 22> raw {};
};
