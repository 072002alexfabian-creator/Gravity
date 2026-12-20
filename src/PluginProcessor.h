// Gravity - procesador del plugin (JUCE 8). Toda la logica de audio pesada vive en engine/ (C++ puro).
#pragma once
#include <atomic>
#include <map>
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "../engine/gravity_engine.h"

class GravityProcessor : public juce::AudioProcessor {
public:
    enum class Status { Idle, Analyzing, Ready, Cloning, Done, Error };

    // Copia de lo que la interfaz necesita para dibujar (se lee bajo bloqueo).
    struct View {
        Status status = Status::Idle;
        float progress = 0.f;
        juce::String songName, message, keyText;
        double bpm = 0;
        std::vector<float> songPeaks;             // 300 columnas, 0..1
        double regionSeconds = 0, gridOffset = 0;
        int barPhase = 0;
        std::vector<float> shotPeaks;             // 180 columnas con signo (-1..1), una linea tipo dibujo
        std::vector<gravity::Note> pattern;
        std::vector<gravity::Note> fullNotes;      // MIDI de toda la cancion (vacio si no hay)
        int fullBars = 0;
        int bars = 1, rootMidi = -1;
        int candCount = 0, candIdx = 0;
        int typeHits[4] = {0, 0, 0, 0};            // golpes de cada sonido en toda la cancion (0 = aun sin extraer)
        bool extracted = false;                    // los 4 sonidos ya estan listos
        bool aiUsed = false;                       // la bateria se aislo con IA
        bool aiActive = false;                      // opcion IA activada
        bool aiAvailable = false;                  // hay runtime de IA en esta compilacion
        float confidence = 0.f;
        juce::String wavName, midiName;
        bool hasShot = false;
        bool playing = false;
        bool single = false, synthApplied = false;   // golpe real suelto / bombo reconstruido
        double timeSec = -1, shotMs = 0;
    };

    GravityProcessor();
    ~GravityProcessor() override;

    // ---- AudioProcessor
    const juce::String getName() const override { return "Gravity"; }
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // ---- acciones de la interfaz (hilo de mensajes)
    void loadSong(const juce::File& f);
    void startClone();
    void cancelWork() { cancelFlag = true; }
    void selectCandidate(int idx);
    void triggerPreview(bool on);
    void setType(int t);                   // cambia de sonido al instante si ya estan extraidos
    void setQualityMax(bool m) { qualityMax = m; }
    bool isQualityMax() const { return qualityMax; }
    void setUseAi(bool a) { useAi = a; { const juce::ScopedLock sl(lock); view.aiActive = a; } publish(); }
    bool getUseAi() const { return useAi; }
    void setUseOriginal(bool o);
    bool getUseOriginal() const { return useOriginal; }
    int getType() const { return soundType; }
    bool isDark() const { return dark; }
    void setDark(bool d) { dark = d; }
    juce::File getWavFile() const;
    juce::File getMidiFile() const;

    // parametros del one-shot (0..1 salvo EQ). Cada cambio re-renderiza en el hilo de trabajo.
    struct Params { float clean = 0.f, pan = 0.5f, attack = 0.f, fadeIn = 0.f, fadeOut = 0.12f, tune = 0.f, synth = 0.f, cents = 0.f; gravity::LowEndParams low; };   // tune en semitonos (-12..12)
    Params getParams() const;
    void setParams(const Params& p);
    std::vector<gravity::EqBand> getEq() const;
    void setEq(const std::vector<gravity::EqBand>& e);

    View getView() const;
    std::function<void()> onViewChanged;  // se llama en el hilo de mensajes

private:
    struct PlayBuf { std::vector<float> l, r; double sr = 44100; };
    struct Voice { bool on = false; double pos = 0; double inc = 1; float gain = 1; int note = 60; };

    class Worker;
    friend class Worker;
    std::unique_ptr<Worker> worker;

    // trabajos
    void doLoad(const juce::File& f);
    void doClone();
    void doRender();
    void publish();                       // avisa a la interfaz
    bool progressCb(Status s, float v);
    void setStatus(Status s, const juce::String& msg = {});
    void writeReport(const std::vector<gravity::CloneResult>& res, bool ai);
    void fillShotPeaks(const gravity::AudioBuf& b);
    void writeExports();
    void writeDiagnostic(const gravity::AudioBuf& shot, const char* typeName, const juce::String& file);

    mutable juce::CriticalSection lock;
    View view;
    std::shared_ptr<gravity::Song> song;                 // solo lo toca el hilo de trabajo
    std::vector<gravity::CloneResult> cands;             // candidatos del sonido activo (bajo lock)
    std::vector<gravity::CloneResult> slotCands[4];      // candidatos de cada sonido (bajo lock)
    int slotIdx[4] = {0, 0, 0, 0};
    juce::String aiMsg;                                  // aviso sobre la IA (hilo de trabajo)
    int activeType = 0;                                  // sonido cuyos candidatos estan en 'cands' (bajo lock)
    std::shared_ptr<gravity::AudioBuf> fullIn;           // cancion completa a 44.1 kHz (hilo de trabajo)
    std::shared_ptr<gravity::AudioBuf> drumsFull;        // bateria aislada por IA (hilo de trabajo)
    std::shared_ptr<gravity::Song> drumsSong;
    double drumsSegStart = 0;
    std::shared_ptr<const PlayBuf> playBuf;              // bajo lock
    gravity::AudioBuf renderedShot;
    Params params;
    std::vector<gravity::EqBand> eq;

    std::atomic<int> soundType{0};
    std::atomic<bool> qualityMax{true}, dark{false}, cancelFlag{false}, useOriginal{true}, useAi{true};   // por defecto se usa el sonido REAL de la cancion (el sintetico suena a otra bateria)   // la IA es opcional (descarga 316 MB y es lenta en CPU)
    std::map<int, gravity::AudioBuf> bleedCache[4];      // golpe limpiado por la etapa 2 (vacio = no se pudo)
    std::map<int, gravity::AudioBuf> synthCache[4];      // por sonido y candidato (hilo de trabajo)
    std::map<int, std::pair<bool, gravity::SongMidi>> midiCache[4];   // MIDI de toda la cancion por sonido y candidato (hilo de trabajo)
    const gravity::SongMidi* midiFor(int type, int idx);   // calcula o recupera (hilo de trabajo)
    std::atomic<bool> jobLoad{false}, jobClone{false}, jobRender{false};
    juce::File pendingFile;
    juce::File exportDir, wavFile, midiFile;

    // audio (hilo de audio)
    static constexpr int kVoices = 8;
    Voice voices[kVoices];
    double hostSr = 44100;
    std::atomic<bool> playingFlag{false};
    std::shared_ptr<int> lifeToken = std::make_shared<int>(0);
    std::atomic<int> previewReq{0};   // 0 nada, 1 disparar, 2 parar
    int previewVoice = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GravityProcessor)
};
