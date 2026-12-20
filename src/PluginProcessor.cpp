#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../engine/dsp.h"
#include <cmath>
#include "AiDrums.h"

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
void GravityProcessor::setType(int t) {
    t = std::min(3, std::max(0, t));
    bool extracted;
    {
        const juce::ScopedLock sl(lock);
        extracted = view.extracted;
        if (extracted && t != activeType) {
            slotIdx[activeType] = view.candIdx;
            cands = slotCands[t];
            view.candIdx = std::min(slotIdx[t], std::max(0, (int)cands.size() - 1));
        }
        activeType = t;
        soundType = t;
    }
    if (extracted) { jobRender = true; worker->notify(); }
    else publish();
}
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
        for (auto& c : slotCands) c.clear();
        playBuf.reset();
        view.aiActive = useAi.load();
        view.aiAvailable = AiDrums::runtimeAvailable();
    }
    for (auto& m : synthCache) m.clear();
    for (auto& m : bleedCache) m.clear();
    for (auto& m : midiCache) m.clear();
    fullIn.reset(); drumsFull.reset(); drumsSong.reset();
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
    if (AiDrums::runtimeAvailable()) fullIn = std::make_shared<AudioBuf>(std::move(in));   // solo se guarda si la IA puede usarse (ahorra memoria)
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

// ----------------------------------------------------------------- extraer los drums (4 sonidos de una vez)
const gravity::SongMidi* GravityProcessor::midiFor(int type, int idx) {
    auto& mc = midiCache[type];
    auto it = mc.find(idx);
    if (it == mc.end()) {
        gravity::CloneResult c;
        {
            const juce::ScopedLock sl(lock);
            if (idx < 0 || idx >= (int)slotCands[type].size()) return nullptr;
            c = slotCands[type][(size_t)idx];
        }
        gravity::SongMidi tmp;
        const gravity::Song& src = drumsSong ? *drumsSong : *song;
        const bool ok = gravity::songMidi(src, c, (gravity::SoundType)type, tmp);
        it = mc.emplace(idx, std::make_pair(ok, std::move(tmp))).first;
    }
    return it->second.first ? &it->second.second : nullptr;
}

void GravityProcessor::doClone() {
    if (!song) { setStatus(Status::Error, "Primero suelta una cancion sobre la onda."); return; }
    setStatus(Status::Cloning);
    const bool wantAi = useAi.load() && AiDrums::runtimeAvailable();
    float base = 0.f;                                   // la IA ocupa la primera parte de la barra
    juce::String aiNote;
    bool aiOk = false;
    if (useAi.load() && !AiDrums::runtimeAvailable())
        aiNote = juce::String::fromUTF8("IA activada pero falta onnxruntime.dll junto al plugin: se usó el método clásico (puede quedar música de fondo en los golpes). ");
    if (wantAi) {
        if (!drumsFull && !drumsSong) {
            // la IA solo trabaja sobre el tramo analizado (maximo 60 s): es lo que hace falta para clonar y evita esperas largas
            if (!fullIn) { aiNote = juce::String::fromUTF8("Para usar la IA vuelve a soltar la canción. "); }
            const double sr = fullIn ? (double)fullIn->sr : 44100.0;
            const double segStart = std::max(0.0, song->regionStart);
            const long a = (long)(segStart * sr);
            const long len = fullIn ? std::min<long>((long)fullIn->size() - a, (long)(std::min(song->mix.seconds(), 60.0) * sr)) : 0;
            auto out = std::make_unique<AudioBuf>();
            juce::String err;
            {
                const juce::ScopedLock sl(lock);
                view.message = juce::String::fromUTF8("Aislando los drums con IA…");
            }
            publish();
            bool ok = false;
            if (len > (long)(4 * sr)) {
                AudioBuf seg;
                seg.sr = fullIn->sr;
                seg.l.assign(fullIn->l.begin() + a, fullIn->l.begin() + a + len);
                seg.r.assign(fullIn->r.begin() + a, fullIn->r.begin() + a + len);
                ok = AiDrums::separate(seg, *out, [this](float v) { return progressCb(Status::Cloning, 0.55f * v); }, err);
            } else err = "tramo muy corto";
            if (cancelFlag.load()) { setStatus(Status::Ready, juce::String::fromUTF8("Cancelado.")); return; }
            if (ok) { drumsFull = std::move(out); drumsSegStart = segStart; drumsSong.reset(); }
            else aiNote = juce::String::fromUTF8("IA no disponible (") + err + juce::String::fromUTF8("): se usó el método clásico. ");
        }
        if (drumsFull && !drumsSong) {
            auto ds = std::make_shared<Song>();
            if (makeDrumsSong(*song, *drumsFull, drumsSegStart, *ds, [this](float v) { return progressCb(Status::Cloning, 0.55f + 0.05f * v); })) drumsSong = ds;
            else aiNote = juce::String::fromUTF8("No pude usar la bateria aislada por IA: método clásico. ");
        }
        if (drumsSong) drumsFull.reset();   // la bateria aislada ya vive dentro de drumsSong: se libera la copia
        aiOk = drumsSong != nullptr;
        base = aiOk ? 0.6f : 0.f;
    }
    const Song& work = aiOk ? *drumsSong : *song;
    const Quality q = qualityMax ? Quality::Max : Quality::Fast;
    std::vector<CloneResult> res[4];
    int okCount = 0;
    juce::String firstMsg;
    for (int t = 0; t < 4; ++t) {
        const float lo = base + (1.f - base) * (float)t / 4.f, span = (1.f - base) / 4.f;
        res[t] = cloneCandidates(work, (SoundType)t, q, 10, [this, lo, span](float v) { return progressCb(Status::Cloning, lo + span * v); });
        if (cancelFlag.load()) { setStatus(Status::Ready, juce::String::fromUTF8("Cancelado.")); return; }
        if (!res[t].empty() && res[t][0].ok) ++okCount;
        else if (firstMsg.isEmpty() && !res[t].empty()) firstMsg = juce::String::fromUTF8(res[t][0].message.c_str());
        if (res[t].size() > 10) res[t].resize(10);
    }
    if (okCount == 0) { setStatus(Status::Ready, firstMsg.isEmpty() ? juce::String("No se pudo extraer los drums.") : firstMsg); return; }
    writeReport(res[soundType.load()], aiOk);
    int active;
    {
        const juce::ScopedLock sl(lock);
        for (int t = 0; t < 4; ++t) {
            slotCands[t].clear();
            if (!res[t].empty() && res[t][0].ok) slotCands[t] = std::move(res[t]);
            slotIdx[t] = 0;
        }
        active = soundType.load();
        if (slotCands[active].empty()) for (int t = 0; t < 4; ++t) if (!slotCands[t].empty()) { active = t; break; }
        activeType = active;
        soundType = active;
        cands = slotCands[active];
        view.candIdx = 0;
        view.extracted = true;
        view.aiUsed = aiOk;
    }
    for (auto& m : synthCache) m.clear();
    for (auto& m : bleedCache) m.clear();
    for (auto& m : midiCache) m.clear();
    if (!useAi.load()) fullIn.reset();   // memoria: la cancion completa solo se conserva si la IA puede volver a usarse
    int hits[4] = {0, 0, 0, 0};
    for (int t = 0; t < 4; ++t) {
        const auto* sm = midiFor(t, 0);
        hits[t] = sm ? sm->hits : 0;
    }
    {
        const juce::ScopedLock sl(lock);
        for (int t = 0; t < 4; ++t) view.typeHits[t] = hits[t];
        view.message = aiNote;
        aiMsg = aiNote;
    }
    doRender();
}

// Informe de diagnostico (texto corto en Documentos): permite ver que encontro el motor en una cancion real.
void GravityProcessor::writeReport(const std::vector<gravity::CloneResult>& res, bool ai) {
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
    r << "tipo: " << names[soundType.load()] << " | candidatos: " << (int)res.size() << " | drums por IA: " << (ai ? "si" : "no") << "\n";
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
    int type, candIndex;
    {
        const juce::ScopedLock sl(lock);
        if (cands.empty()) return;
        type = activeType;
        candIndex = std::min<int>(view.candIdx, (int)cands.size() - 1);
        c = cands[(size_t)candIndex];
        p = params;
        e = eq;
    }
    // se reconstruye limpio (sin melodia ni ruido de fondo) salvo que se pida el original
    AudioBuf base = c.shot;
    juce::String bleedNote;
    {   // etapa 2 (opcional): limpieza neuronal del golpe. Si no hay modelo se avisa, no se finge
        if (AiDrums::deBleedAvailable()) {
            auto bit = bleedCache[type].find(candIndex);
            if (bit == bleedCache[type].end()) {
                AudioBuf cl = c.shot;
                juce::String e2;
                const bool ok = AiDrums::deBleed(cl, e2);
                if (!ok) bleedNote = juce::String::fromUTF8("Limpieza neuronal falló (") + e2 + juce::String::fromUTF8("). ");
                bit = bleedCache[type].emplace(candIndex, ok ? std::move(cl) : AudioBuf()).first;
            }
            if (!bit->second.empty()) base = bit->second;
        } else {
            bleedNote = juce::String::fromUTF8("Sin modelo de limpieza neuronal (gravity_debleed.onnx): no se aplicó. ");
        }
    }
    bool synthOk = false;
    if (p.synth > 0.001f) {   // SYNTH MIX: mezcla del golpe real con su version sintetica
        auto it = synthCache[type].find(candIndex);
        if (it == synthCache[type].end()) {
            AudioBuf s2;
            const auto st = (gravity::SoundType)type;
            bool ok = false;
            if (st == gravity::SoundType::Kick) ok = gravity::resynthKick(c.shot, s2);
            else if (st == gravity::SoundType::Bass) ok = c.rootMidi > 0 && gravity::resynthBass(c.shot, 440.0 * std::pow(2.0, (c.rootMidi - 69) / 12.0), s2);
            else ok = gravity::resynthNoise(c.shot, s2, st);
            it = synthCache[type].emplace(candIndex, ok ? std::move(s2) : AudioBuf()).first;
        }
        if (!it->second.empty()) {
            const AudioBuf& sy = it->second;
            const size_t N = std::max(base.size(), sy.size());
            AudioBuf mixd;
            mixd.sr = base.sr;
            mixd.l.assign(N, 0.f); mixd.r.assign(N, 0.f);
            const float w = std::min(1.f, p.synth);
            // la parte real se atenua con la mezcla y la sintetica entra con la misma energia aproximada
            float eR = 1e-9f, eS = 1e-9f;
            for (size_t i = 0; i < base.size(); ++i) eR += base.l[i] * base.l[i];
            for (size_t i = 0; i < sy.size(); ++i) eS += sy.l[i] * sy.l[i];
            const float gS = std::sqrt(eR / eS);
            for (size_t i = 0; i < N; ++i) {
                const float rl = i < base.size() ? base.l[i] : 0.f, rr = i < base.size() ? base.r[i] : 0.f;
                const float sl = i < sy.size() ? sy.l[i] * gS : 0.f, sr2 = i < sy.size() ? sy.r[i] * gS : 0.f;
                mixd.l[i] = rl * (1.f - w) + sl * w;
                mixd.r[i] = rr * (1.f - w) + sr2 * w;
            }
            base = std::move(mixd);
            synthOk = true;
        }
    }
    // afinacion (TUNE): +-12 semitonos, subir el tono acorta el golpe
    if (std::fabs(p.tune) > 0.001f || std::fabs(p.cents) > 0.001f) {
        const double r = std::pow(2.0, ((double)p.tune + (double)p.cents / 100.0) / 12.0);
        base.l = dsp::resample(base.l, base.sr * r, (double)base.sr);
        base.r = dsp::resample(base.r, base.sr * r, (double)base.sr);
    }
    // MIDI de toda la cancion para el candidato elegido (se guarda: no se repite al mover perillas)
    gravity::SongMidi sm;
    bool haveMidi = false;
    if (const auto* mp = midiFor(type, candIndex)) { sm = *mp; haveMidi = true; }
    ShotParams sp;
    sp.clean = p.clean; sp.pan = p.pan; sp.attack = p.attack; sp.fadeIn = p.fadeIn; sp.fadeOut = p.fadeOut;
    sp.eq = e;
    sp.soundType = type;
    sp.low = p.low;
    if (p.low.clip > 0.001f) sp.normDb = p.low.ceilingDb;   // Ceiling enlazado con el techo de la normalizacion final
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
        view.message = aiMsg + bleedNote;
        if (haveMidi) view.message = view.message + juce::String::fromUTF8("MIDI de la canción: ") + juce::String(sm.hits) + juce::String::fromUTF8(" golpes en ") + juce::String(sm.bars) + " compases";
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

// Diagnostico del golpe exportado: 5 metricas en Documentos\Gravity_diagnostico.txt (se agrega una linea por exportacion)
void GravityProcessor::writeDiagnostic(const AudioBuf& shot, const char* typeName, const juce::String& file) {
    const auto d = gravity::diagnoseShot(shot);
    bool aiRan, aiAvail, bleedAvail;
    juce::String msg;
    {
        const juce::ScopedLock sl(lock);
        aiRan = view.aiUsed;
        msg = view.message;
    }
    aiAvail = AiDrums::runtimeAvailable();
    bleedAvail = AiDrums::deBleedAvailable();
    auto f1 = [](double v) { return juce::String(v, 1); };
    juce::String r;
    r << juce::Time::getCurrentTime().toString(true, true) << " | " << typeName << " | " << file << "\n";
    r << "  1) separacion ONNX: runtime " << (aiAvail ? "presente" : "AUSENTE") << ", drums por IA en esta cancion: " << (aiRan ? "SI (corrio)" : "NO (se uso el metodo clasico sobre la mezcla)")
      << ", limpieza etapa 2: " << (bleedAvail ? "modelo presente" : "sin modelo") << "\n";
    r << "  2) duracion: " << f1(d.durMs) << " ms\n";
    r << "  3) pico: " << f1(d.peakDb) << " dBFS | muestras >=1.0: " << (juce::int64)d.overOne << " | NaN/Inf: " << (juce::int64)d.nonFinite << "\n";
    r << "  4) RMS graves 20-120 Hz: " << f1(d.rmsLowDb) << " dB | medios 300-3000 Hz: " << f1(d.rmsMidDb) << " dB | graves-medios: " << f1(d.rmsLowDb - d.rmsMidDb) << " dB\n";
    r << "  5) primera muestra: " << juce::String((double)d.first, 5) << (d.startsAtZero ? " (en cero)" : " (FUERA DE CERO: posible clic)")
      << " | ultima: " << juce::String((double)d.last, 5) << (d.endsAtZero ? " (en cero)" : " (FUERA DE CERO: posible clic)") << "\n";
    r << "  aviso: " << msg << "\n";
    auto log = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Gravity_diagnostico.txt");
    log.appendText(r);
}

void GravityProcessor::writeExports() {
    static const char* names[] = {"KICK", "SNARE", "CLAP", "HIHAT", "BAJO"};
    AudioBuf out;
    std::vector<Note> pat;
    int bars, type, idxOf[4];
    double bpm;
    bool extracted;
    {
        const juce::ScopedLock sl(lock);
        out = renderedShot;
        pat = view.pattern;
        bars = view.bars;
        bpm = view.bpm;
        type = activeType;
        extracted = view.extracted;
        for (int t = 0; t < 4; ++t) idxOf[t] = (t == activeType) ? view.candIdx : slotIdx[t];
    }
    const juce::String base = safeName("Gravity_" + juce::String(names[type]) + "_" + juce::String((int)std::lround(bpm)) + "bpm");
    const auto wav = exportDir.getChildFile(base + ".wav");
    writeWav24(wav.getFullPathName().toStdString(), out);
    // MIDI de toda la cancion con los 4 sonidos (una pista y un canal por sonido)
    juce::File mid;
    std::vector<gravity::MidiTrack> tracks;
    int maxBars = 1;
    if (extracted) {
        for (int t = 0; t < 4; ++t) {
            const auto* sm = midiFor(t, idxOf[t]);
            if (!sm || sm->notes.empty()) continue;
            gravity::MidiTrack tr;
            tr.name = names[t];
            tr.channel = t;
            tr.notes = sm->notes;
            for (auto& n : tr.notes) n.pitch = 60;
            maxBars = std::max(maxBars, sm->bars);
            tracks.push_back(std::move(tr));
        }
    }
    if (!tracks.empty()) {
        mid = exportDir.getChildFile(safeName("Gravity_DRUMS_" + juce::String((int)std::lround(bpm)) + "bpm") + "_cancion.mid");
        gravity::writeMidiMulti(mid.getFullPathName().toStdString(), tracks, maxBars, bpm);
    } else {
        mid = exportDir.getChildFile(base + ".mid");
        writeMidi(mid.getFullPathName().toStdString(), pat, bars, bpm, base.toStdString());
    }
    writeDiagnostic(out, names[type], wav.getFileName());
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
    xml.setAttribute("fadeIn", p.fadeIn); xml.setAttribute("fadeOut", p.fadeOut); xml.setAttribute("tune", p.tune); xml.setAttribute("synth", p.synth); xml.setAttribute("cents", p.cents);
    xml.setAttribute("subFreq", p.low.subFreq); xml.setAttribute("subDecay", p.low.subDecayMs); xml.setAttribute("subMix", p.low.subMix); xml.setAttribute("wtPos", p.low.wtPos);
    xml.setAttribute("phaseAuto", p.low.phaseAuto); xml.setAttribute("boostOn", p.low.boostOn); xml.setAttribute("boostGain", p.low.boostGainDb); xml.setAttribute("boostQ", p.low.boostQ);
    xml.setAttribute("clip", p.low.clip); xml.setAttribute("ceil", p.low.ceilingDb); xml.setAttribute("drumMode", p.low.drumMode);
    xml.setAttribute("ai", useAi.load());
    for (auto& b : getEq()) {
        auto* x = xml.createNewChildElement("Band");
        x->setAttribute("t", b.type); x->setAttribute("f", b.freq); x->setAttribute("g", b.gainDb); x->setAttribute("q", b.q);
    }
    copyXmlToBinary(xml, dest);
}
void GravityProcessor::setStateInformation(const void* data, int size) {
    auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName("GravityState")) return;
    soundType = std::min(3, std::max(0, xml->getIntAttribute("type", 0)));
    activeType = soundType.load();
    useAi = xml->getBoolAttribute("ai", true);
    dark = xml->getBoolAttribute("dark", false);
    qualityMax = xml->getBoolAttribute("hq", true);
    useOriginal = xml->getBoolAttribute("orig", true);
    Params p;
    p.clean = (float)xml->getDoubleAttribute("clean", 0); p.pan = (float)xml->getDoubleAttribute("pan", 0.5);
    p.attack = (float)xml->getDoubleAttribute("attack", 0); p.fadeIn = (float)xml->getDoubleAttribute("fadeIn", 0);
    p.fadeOut = (float)xml->getDoubleAttribute("fadeOut", 0.12);
    p.tune = (float)xml->getDoubleAttribute("tune", 0.0); p.synth = (float)xml->getDoubleAttribute("synth", 0.0); p.cents = (float)xml->getDoubleAttribute("cents", 0.0);
    p.low.subFreq = (float)xml->getDoubleAttribute("subFreq", 48.0); p.low.subDecayMs = (float)xml->getDoubleAttribute("subDecay", 320.0);
    p.low.subMix = (float)xml->getDoubleAttribute("subMix", 0.0); p.low.wtPos = (float)xml->getDoubleAttribute("wtPos", 0.0);
    p.low.phaseAuto = xml->getBoolAttribute("phaseAuto", true); p.low.boostOn = xml->getBoolAttribute("boostOn", false);
    p.low.boostGainDb = (float)xml->getDoubleAttribute("boostGain", 3.5); p.low.boostQ = (float)xml->getDoubleAttribute("boostQ", 1.2);
    p.low.clip = (float)xml->getDoubleAttribute("clip", 0.0); p.low.ceilingDb = (float)xml->getDoubleAttribute("ceil", -0.3);
    p.low.drumMode = xml->getBoolAttribute("drumMode", true);
    std::vector<EqBand> e;
    for (auto* x : xml->getChildWithTagNameIterator("Band"))
        if (e.size() < 8) e.push_back({x->getIntAttribute("t"), (float)x->getDoubleAttribute("f", 1000), (float)x->getDoubleAttribute("g"), (float)x->getDoubleAttribute("q", 1)});
    { const juce::ScopedLock sl(lock); params = p; eq = e; }
}

juce::AudioProcessorEditor* GravityProcessor::createEditor() { return new GravityEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GravityProcessor(); }
