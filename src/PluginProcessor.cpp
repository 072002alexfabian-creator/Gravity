#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../engine/dsp.h"
#include <cmath>

using namespace gravity;

// ----------------------------------------------------------------- hilo de trabajo
class GravityProcessor::Worker : public juce::Thread {
public:
    explicit Worker(GravityProcessor& p) : juce::Thread("Gravity worker"), owner(p) {}
    void run() override {
        while (!threadShouldExit()) {
            wait(-1);
            if (threadShouldExit()) break;
            if (owner.jobLoad.exchange(false)) {
                juce::File f;
                { const juce::ScopedLock sl(owner.lock); f = owner.pendingFile; }
                owner.doLoad(f);
            }
            if (owner.jobClone.exchange(false)) owner.doClone();
            if (owner.jobRender.exchange(false)) owner.doRender();
        }
    }
private:
    GravityProcessor& owner;
};

GravityProcessor::GravityProcessor()
    : AudioProcessor(BusesProperties().withOutput("Out", juce::AudioChannelSet::stereo(), true)) {
    exportDir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("Gravity");
    exportDir.createDirectory();
    worker = std::make_unique<Worker>(*this);
    worker->startThread(juce::Thread::Priority::low);
}

GravityProcessor::~GravityProcessor() {
    cancelFlag = true;
    worker->signalThreadShouldExit();
    worker->notify();
    worker->stopThread(4000);
}

bool GravityProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void GravityProcessor::prepareToPlay(double sr, int) { hostSr = sr; for (auto& v : voices) v.on = false; }

// ----------------------------------------------------------------- audio (latencia 0, sin reservas de memoria)
void GravityProcessor::processBlock(juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals nd;
    buf.clear();
    std::shared_ptr<const PlayBuf> pb;
    {
        const juce::ScopedTryLock tl(lock);
        if (tl.isLocked()) pb = playBuf;
    }
    const int n = buf.getNumSamples();
    auto startVoice = [&](int note, float vel) -> int {
        if (!pb) return -1;
        int idx = -1;
        for (int i = 0; i < kVoices; ++i) if (!voices[i].on) { idx = i; break; }
        if (idx < 0) idx = 0;  // roba la mas vieja (la primera)
        Voice& v = voices[idx];
        v.on = true; v.pos = 0; v.gain = vel; v.note = note;
        const bool bass = soundType.load() == (int)SoundType::Bass;
        const double ratio = bass ? std::pow(2.0, (note - 60) / 12.0) : 1.0;  // bateria: sin cambio de tono
        v.inc = ratio * pb->sr / hostSr;
        return idx;
    };
    auto stopAll = [&]() { for (auto& v : voices) v.on = false; };

    int req = previewReq.exchange(0);
    if (req == 1) { stopAll(); startVoice(60, 1.f); }
    else if (req == 2) stopAll();

    int pos = 0;
    auto renderTo = [&](int upto) {
        if (!pb || pb->l.empty()) { pos = upto; return; }
        const int len = (int)pb->l.size();
        float* L = buf.getWritePointer(0);
        float* R = buf.getNumChannels() > 1 ? buf.getWritePointer(1) : nullptr;
        for (auto& v : voices) {
            if (!v.on) continue;
            for (int i = pos; i < upto; ++i) {
                const int i0 = (int)v.pos;
                if (i0 >= len - 1) { v.on = false; break; }
                const float fr = (float)(v.pos - i0);
                const float a = pb->l[(size_t)i0] + fr * (pb->l[(size_t)i0 + 1] - pb->l[(size_t)i0]);
                const float b = pb->r[(size_t)i0] + fr * (pb->r[(size_t)i0 + 1] - pb->r[(size_t)i0]);
                L[i] += a * v.gain;
                if (R) R[i] += b * v.gain;
                v.pos += v.inc;
            }
        }
        pos = upto;
    };
    for (const auto meta : midi) {
        const auto m = meta.getMessage();
        const int at = std::min(n, std::max(0, meta.samplePosition));
        if (m.isNoteOn()) { renderTo(at); startVoice(m.getNoteNumber(), m.getFloatVelocity()); }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { renderTo(at); stopAll(); }
    }
    renderTo(n);
    // el estado "reproduciendo" de la vista se calcula en el editor con un temporizador
    bool any = false;
    for (auto& v : voices) any = any || v.on;
    playingFlag.store(any);
}

// ----------------------------------------------------------------- acciones
void GravityProcessor::loadSong(const juce::File& f) {
    { const juce::ScopedLock sl(lock); pendingFile = f; }
    cancelFlag = false;
    jobLoad = true;
    worker->notify();
}
void GravityProcessor::startClone() {
    cancelFlag = false;
    jobClone = true;
    worker->notify();
}
void GravityProcessor::setType(int t) { soundType = t; }
void GravityProcessor::setUseOriginal(bool o) {
    useOriginal = o;
    jobRender = true;
    worker->notify();
}
void GravityProcessor::triggerPreview(bool on) { previewReq = on ? 1 : 2; }

void GravityProcessor::selectCandidate(int idx) {
    {
        const juce::ScopedLock sl(lock);
        if (cands.empty()) return;
        idx = ((idx % (int)cands.size()) + (int)cands.size()) % (int)cands.size();
        view.candIdx = idx;
    }
    jobRender = true;
    worker->notify();
}
GravityProcessor::Params GravityProcessor::getParams() const { const juce::ScopedLock sl(lock); return params; }
void GravityProcessor::setParams(const Params& p) {
    { const juce::ScopedLock sl(lock); params = p; }
    jobRender = true;
    worker->notify();
}
std::vector<EqBand> GravityProcessor::getEq() const { const juce::ScopedLock sl(lock); return eq; }
void GravityProcessor::setEq(const std::vector<EqBand>& e) {
    { const juce::ScopedLock sl(lock); eq = e; }
    jobRender = true;
    worker->notify();
}
GravityProcessor::View GravityProcessor::getView() const {
    const juce::ScopedLock sl(lock);
    View v = view;
    v.playing = playingFlag.load();
    return v;
}
juce::File GravityProcessor::getWavFile() const { const juce::ScopedLock sl(lock); return wavFile; }
juce::File GravityProcessor::getMidiFile() const { const juce::ScopedLock sl(lock); return midiFile; }

void GravityProcessor::publish() {
    if (!onViewChanged) return;
    juce::MessageManager::callAsync([this, alive = std::weak_ptr<int>(lifeToken)]() {
        if (alive.lock() && onViewChanged) onViewChanged();
    });
}
void GravityProcessor::setStatus(Status s, const juce::String& msg) {
    {
        const juce::ScopedLock sl(lock);
        view.status = s;
        view.message = msg;
        if (s != Status::Analyzing && s != Status::Cloning) view.progress = 0.f;
    }
    publish();
}
bool GravityProcessor::progressCb(Status, float v) {
    {
        const juce::ScopedLock sl(lock);
        view.progress = v;
    }
    publish();
    return !cancelFlag.load() && !worker->threadShouldExit();
}

// ----------------------------------------------------------------- cargar y analizar
void GravityProcessor::doLoad(const juce::File& f) {
    setStatus(Status::Analyzing);
    {
        const juce::ScopedLock sl(lock);
        view = View();
        view.status = Status::Analyzing;
        view.songName = f.getFileName();
        cands.clear();
        playBuf.reset();
    }
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();  // WAV, AIFF, FLAC, OGG y MP3 (JUCE_USE_MP3AUDIOFORMAT=1)
    std::unique_ptr<juce::AudioFormatReader> rd(fm.createReaderFor(f));
    if (!rd) { setStatus(Status::Error, "No pude leer ese archivo. Usa MP3, FLAC o WAV."); return; }
    const double srcSr = rd->sampleRate;
    const juce::int64 maxLen = (juce::int64)(srcSr * 60.0 * 12.0);  // maximo 12 minutos
    const int len = (int)std::min<juce::int64>(rd->lengthInSamples, maxLen);
    if (len < (int)(srcSr * 4)) { setStatus(Status::Error, "La cancion es demasiado corta (minimo 4 s)."); return; }
    juce::AudioBuffer<float> tmp((int)std::max<unsigned>(2u, rd->numChannels), len);
    tmp.clear();
    if (!rd->read(&tmp, 0, len, 0, true, true)) { setStatus(Status::Error, "Error al decodificar el archivo."); return; }
    if (rd->numChannels < 2) tmp.copyFrom(1, 0, tmp, 0, 0, len);
    std::vector<float> l(tmp.getReadPointer(0), tmp.getReadPointer(0) + len);
    std::vector<float> r(tmp.getReadPointer(1), tmp.getReadPointer(1) + len);
    AudioBuf in;
    in.sr = 44100;
    if (std::abs(srcSr - 44100.0) > 1.0) { in.l = dsp::resample(l, srcSr, 44100.0); in.r = dsp::resample(r, srcSr, 44100.0); }
    else { in.l = std::move(l); in.r = std::move(r); }

    auto s = std::make_shared<Song>();
    std::string err;
    const bool ok = analyzeSong(in, qualityMax ? Quality::Max : Quality::Fast, *s, [this](float v) { return progressCb(Status::Analyzing, v); }, err);
    if (!ok) { setStatus(Status::Error, err.empty() ? "Analisis cancelado." : juce::String::fromUTF8(err.c_str())); return; }
    song = s;
    {
        const juce::ScopedLock sl(lock);
        view.bpm = s->info.bpm;
        view.keyText = juce::String::fromUTF8(keyName(s->info).c_str());
        view.regionSeconds = s->mix.seconds();
        view.gridOffset = s->info.gridOffset;
        view.barPhase = s->info.barPhase;
        const int cols = 300;
        view.songPeaks.assign(cols, 0.f);
        const size_t N = s->mix.size();
        float mx = 1e-6f;
        for (int c = 0; c < cols; ++c) {
            const size_t a = N * (size_t)c / cols, b = N * (size_t)(c + 1) / cols;
            float p = 0.f;
            for (size_t i = a; i < b; ++i) p = std::max(p, std::fabs(0.5f * (s->mix.l[i] + s->mix.r[i])));
            view.songPeaks[(size_t)c] = p;
            mx = std::max(mx, p);
        }
        for (auto& p : view.songPeaks) p /= mx;
    }
    setStatus(Status::Ready);
}

// ----------------------------------------------------------------- clonar
void GravityProcessor::doClone() {
    if (!song) { setStatus(Status::Error, "Primero suelta una cancion sobre la onda."); return; }
    setStatus(Status::Cloning);
    auto res = cloneCandidates(*song, (SoundType)soundType.load(), qualityMax ? Quality::Max : Quality::Fast, 50,
                               [this](float v) { return progressCb(Status::Cloning, v); });
    if (res.empty() || !res[0].ok) {
        setStatus(Status::Ready, res.empty() ? juce::String("No se pudo clonar.") : juce::String::fromUTF8(res[0].message.c_str()));
        return;
    }
    writeReport(res);
    {
        const juce::ScopedLock sl(lock);
        cands = std::move(res);
        view.candIdx = 0;
        synthCache.clear();
        midiCache.clear();
    }
    doRender();
}

// Informe de diagnostico (texto corto en Documentos): permite ver que encontro el motor en una cancion real.
void GravityProcessor::writeReport(const std::vector<gravity::CloneResult>& res) {
    static const char* names[] = {"KICK", "SNARE", "CLAP", "HIHAT", "BAJO"};
    juce::String name, key;
    double bpm;
    {
        const juce::ScopedLock sl(lock);
        name = view.songName; key = view.keyText; bpm = view.bpm;
    }
    juce::String r;
    r << "GRAVITY reporte v1\n";
    r << "cancion: " << name << " | bpm " << juce::String(bpm, 2) << " | escala " << key << "\n";
    r << "tipo: " << names[soundType.load()] << " | candidatos: " << (int)res.size() << "\n";
    r << "bandas dB: 30-60,60-120,120-250,250-500,500-1k,1k-2k,2k-4k,4k-12k | env dB cada 10 ms\n";
    for (size_t k = 0; k < res.size() && k < 12; ++k) {
        const auto& c = res[k];
        std::vector<float> b, e;
        gravity::shotProfile(c.shot, b, e);
        r << "#" << (int)(k + 1) << (c.single ? " real" : " prom") << " t=" << juce::String(c.timeSec, 1) << "s dur=" << (int)std::lround(c.shot.seconds() * 1000.0)
          << "ms golpes " << c.hitsUsed << "/" << c.hitsFound << " bandas";
        for (float v : b) r << " " << (int)std::lround(v);
        r << " env";
        for (float v : e) r << " " << (int)std::lround(v);
        r << " pasos";
        for (const auto& n : c.pattern) r << " " << n.step;
        r << "\n";
    }
    juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Gravity_reporte.txt").replaceWithText(r);
}

void GravityProcessor::fillShotPeaks(const AudioBuf& b) {
    const int cols = 180;
    std::vector<float> pk((size_t)cols, 0.f);
    const size_t N = b.size();
    float mx = 1e-6f;
    for (int c = 0; c < cols; ++c) {
        const size_t a = N * (size_t)c / cols, e = std::max(a + 1, N * (size_t)(c + 1) / cols);
        float best = 0.f;
        for (size_t i = a; i < e && i < N; ++i) {
            const float v = 0.5f * (b.l[i] + b.r[i]);
            if (std::fabs(v) > std::fabs(best)) best = v;
        }
        pk[(size_t)c] = best;
        mx = std::max(mx, std::fabs(best));
    }
    for (auto& v : pk) v /= mx;
    view.shotPeaks = std::move(pk);
}

void GravityProcessor::doRender() {
    CloneResult c;
    Params p;
    std::vector<EqBand> e;
    {
        const juce::ScopedLock sl(lock);
        if (cands.empty()) return;
        c = cands[(size_t)std::min<int>(view.candIdx, (int)cands.size() - 1)];
        p = params;
        e = eq;
    }
    // se reconstruye limpio (sin melodia ni ruido de fondo) salvo que se pida el original
    AudioBuf base = c.shot;
    bool synthOk = false;
    if (!useOriginal) {
        int idx;
        { const juce::ScopedLock sl(lock); idx = view.candIdx; }
        auto it = synthCache.find(idx);
        if (it == synthCache.end()) {
            AudioBuf s2;
            const auto st = (gravity::SoundType)soundType.load();
            bool ok = false;
            if (st == gravity::SoundType::Kick) ok = gravity::resynthKick(c.shot, s2);
            else if (st == gravity::SoundType::Bass) ok = c.rootMidi > 0 && gravity::resynthBass(c.shot, 440.0 * std::pow(2.0, (c.rootMidi - 69) / 12.0), s2);
            else ok = gravity::resynthNoise(c.shot, s2, st);
            it = synthCache.emplace(idx, ok ? std::move(s2) : AudioBuf()).first;
        }
        if (!it->second.empty()) { base = it->second; synthOk = true; }
    }
    // MIDI de toda la cancion para el candidato elegido (se guarda: no se repite al mover perillas)
    gravity::SongMidi sm;
    bool haveMidi = false;
    {
        int idx;
        { const juce::ScopedLock sl(lock); idx = view.candIdx; }
        const auto stt = (gravity::SoundType)soundType.load();
        auto mit = midiCache.find(idx);
        if (mit == midiCache.end()) {
            gravity::SongMidi tmp;
            const bool ok = song && stt != gravity::SoundType::Bass && gravity::songMidi(*song, c, stt, tmp);
            mit = midiCache.emplace(idx, std::make_pair(ok, std::move(tmp))).first;
        }
        haveMidi = mit->second.first;
        if (haveMidi) sm = mit->second.second;
    }
    ShotParams sp;
    sp.clean = p.clean; sp.pan = p.pan; sp.attack = p.attack; sp.fadeIn = p.fadeIn; sp.fadeOut = p.fadeOut;
    sp.eq = e;
    AudioBuf out = renderShot(base, sp);
    auto pb = std::make_shared<PlayBuf>();
    pb->l = out.l; pb->r = out.r; pb->sr = out.sr;
    {
        const juce::ScopedLock sl(lock);
        playBuf = pb;
        renderedShot = out;
        view.pattern = (haveMidi && !sm.loop.empty()) ? sm.loop : c.pattern;
        view.bars = (haveMidi && !sm.loop.empty()) ? sm.loopBars : c.bars;
        view.fullNotes = haveMidi ? sm.notes : std::vector<gravity::Note>();
        view.fullBars = haveMidi ? sm.bars : 0;
        view.rootMidi = c.rootMidi;
        view.candCount = (int)cands.size();
        view.confidence = c.confidence;
        view.hasShot = true;
        view.single = c.single;
        view.timeSec = c.timeSec;
        view.synthApplied = synthOk;
        view.shotMs = 1000.0 * (double)out.size() / out.sr;
        view.message = juce::String::fromUTF8(c.message.c_str());
        if (haveMidi) view.message = juce::String::fromUTF8("MIDI de la canción completa: ") + juce::String(sm.hits) + juce::String::fromUTF8(" golpes en ") + juce::String(sm.bars) + " compases";
        view.status = Status::Done;
        view.progress = 0.f;
        fillShotPeaks(out);
    }
    writeExports();
    publish();
}

static juce::String safeName(const juce::String& s) {
    juce::String o;
    for (auto ch : s) o += (juce::CharacterFunctions::isLetterOrDigit(ch) || ch == '-' || ch == '_') ? juce::String::charToString(ch) : juce::String("_");
    return o;
}

void GravityProcessor::writeExports() {
    static const char* names[] = {"KICK", "SNARE", "CLAP", "HIHAT", "BAJO"};
    AudioBuf out;
    std::vector<Note> pat, fullPat;
    int bars, fullBars;
    double bpm;
    juce::String key, base;
    int root;
    {
        const juce::ScopedLock sl(lock);
        out = renderedShot;
        pat = view.pattern;
        bars = view.bars;
        fullPat = view.fullNotes;
        fullBars = view.fullBars;
        bpm = view.bpm;
        key = view.keyText;
        root = view.rootMidi;
    }
    const int t = soundType.load();
    base = "Gravity_" + juce::String(names[t]) + "_" + juce::String((int)std::lround(bpm)) + "bpm";
    if (t == (int)SoundType::Bass && root >= 0) base += "_" + juce::String(noteName(root).c_str());
    base = safeName(base);
    const auto wav = exportDir.getChildFile(base + ".wav");
    const auto mid = exportDir.getChildFile(base + (fullPat.empty() ? "" : "_cancion") + ".mid");
    writeWav24(wav.getFullPathName().toStdString(), out);
    if (!fullPat.empty()) writeMidi(mid.getFullPathName().toStdString(), fullPat, fullBars, bpm, base.toStdString());
    else writeMidi(mid.getFullPathName().toStdString(), pat, bars, bpm, base.toStdString());
    {
        const juce::ScopedLock sl(lock);
        wavFile = wav;
        midiFile = mid;
        view.wavName = wav.getFileName();
        view.midiName = mid.getFileName();
    }
}

// ----------------------------------------------------------------- estado
void GravityProcessor::getStateInformation(juce::MemoryBlock& dest) {
    juce::XmlElement xml("GravityState");
    const auto p = getParams();
    xml.setAttribute("type", soundType.load());
    xml.setAttribute("dark", dark.load());
    xml.setAttribute("hq", qualityMax.load());
    xml.setAttribute("orig", useOriginal.load());
    xml.setAttribute("clean", p.clean); xml.setAttribute("pan", p.pan); xml.setAttribute("attack", p.attack);
    xml.setAttribute("fadeIn", p.fadeIn); xml.setAttribute("fadeOut", p.fadeOut);
    for (auto& b : getEq()) {
        auto* x = xml.createNewChildElement("Band");
        x->setAttribute("t", b.type); x->setAttribute("f", b.freq); x->setAttribute("g", b.gainDb); x->setAttribute("q", b.q);
    }
    copyXmlToBinary(xml, dest);
}
void GravityProcessor::setStateInformation(const void* data, int size) {
    auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("GravityState")) return;
    soundType = xml->getIntAttribute("type", 4);
    dark = xml->getBoolAttribute("dark", false);
    qualityMax = xml->getBoolAttribute("hq", true);
    useOriginal = xml->getBoolAttribute("orig", false);
    Params p;
    p.clean = (float)xml->getDoubleAttribute("clean", 0); p.pan = (float)xml->getDoubleAttribute("pan", 0.5);
    p.attack = (float)xml->getDoubleAttribute("attack", 0); p.fadeIn = (float)xml->getDoubleAttribute("fadeIn", 0);
    p.fadeOut = (float)xml->getDoubleAttribute("fadeOut", 0.12);
    std::vector<EqBand> e;
    for (auto* x : xml->getChildWithTagNameIterator("Band"))
        if (e.size() < 8) e.push_back({x->getIntAttribute("t"), (float)x->getDoubleAttribute("f", 1000), (float)x->getDoubleAttribute("g"), (float)x->getDoubleAttribute("q", 1)});
    { const juce::ScopedLock sl(lock); params = p; eq = e; }
}

juce::AudioProcessorEditor* GravityProcessor::createEditor() { return new GravityEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GravityProcessor(); }
