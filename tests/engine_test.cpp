// Prueba del motor con una cancion sintetica de contenido conocido.
// Compilar: g++ -O2 -std=c++17 engine/*.cpp tests/engine_test.cpp -o engine_test
#include <string>
#include <iterator>
#include <fstream>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

#include "../engine/gravity_engine.h"

using namespace gravity;

static const int SR = 44100;
static uint32_t rngState = 12345;
static float noise() {
    rngState = rngState * 1664525u + 1013904223u;
    return ((rngState >> 8) & 0xFFFF) / 32768.0f - 1.0f;
}

static std::vector<float> synthKick() {
    const int n = (int)(0.45 * SR);
    std::vector<float> o(n);
    double ph = 0;
    for (int i = 0; i < n; ++i) {
        const double t = (double)i / SR;
        const double f = 48.0 + 110.0 * std::exp(-t / 0.035);
        ph += 2 * M_PI * f / SR;
        o[i] = (float)(std::sin(ph) * std::exp(-t / 0.14));
        if (i < 90) o[i] += 0.5f * noise() * (1.f - i / 90.f);
    }
    return o;
}
static std::vector<float> synthSnare() {
    const int n = (int)(0.30 * SR);
    std::vector<float> o(n);
    float prev = 0;
    for (int i = 0; i < n; ++i) {
        const double t = (double)i / SR;
        const float nz = noise();
        const float hp = nz - prev * 0.6f;  // algo de paso alto
        prev = nz;
        o[i] = (float)(0.8 * hp * std::exp(-t / 0.07) + 0.6 * std::sin(2 * M_PI * 190 * t) * std::exp(-t / 0.05));
    }
    return o;
}
static std::vector<float> synthClap() {
    const int n = (int)(0.30 * SR);
    std::vector<float> o(n, 0.f);
    float y1 = 0, y2 = 0;
    std::vector<float> nz(n);
    // pasa banda ~1.3 kHz (resonador de 2 polos)
    const double w = 2 * M_PI * 1300 / SR, r = 0.93;
    const float a1 = (float)(2 * r * std::cos(w)), a2 = (float)(-r * r);
    for (int i = 0; i < n; ++i) {
        const float x = noise();
        const float y = 0.25f * x + a1 * y1 + a2 * y2;
        y2 = y1; y1 = y;
        nz[i] = y;
    }
    const int off[4] = {0, (int)(0.011 * SR), (int)(0.022 * SR), (int)(0.034 * SR)};
    for (int b = 0; b < 4; ++b)
        for (int i = 0; i < n - off[b]; ++i) {
            const double t = (double)i / SR;
            const double env = (b < 3) ? std::exp(-t / 0.006) : std::exp(-t / 0.06);
            o[i + off[b]] += (float)(nz[i] * env * 0.6);
        }
    return o;
}
static std::vector<float> synthHat() {
    const int n = (int)(0.10 * SR);
    std::vector<float> o(n);
    float p1 = 0, p2 = 0;
    for (int i = 0; i < n; ++i) {
        const double t = (double)i / SR;
        const float x = noise();
        const float hp = x - 2 * p1 + p2;  // paso alto fuerte (derivada segunda)
        p2 = p1; p1 = x;
        o[i] = (float)(0.35 * hp * std::exp(-t / 0.018));
    }
    return o;
}
static std::vector<float> synthBass(double f, double dur) {
    const int n = (int)(dur * SR);
    std::vector<float> o(n);
    for (int i = 0; i < n; ++i) {
        const double t = (double)i / SR;
        double v = 0;
        for (int h = 1; h <= 6; ++h) v += std::sin(2 * M_PI * f * h * t) / h;
        const double env = std::min(1.0, t / 0.004) * std::exp(-t / (dur * 0.9)) * (i > n - 600 ? (n - i) / 600.0 : 1.0);
        o[i] = (float)(0.55 * v * env);
    }
    return o;
}

static void addAt(std::vector<float>& L, std::vector<float>& R, const std::vector<float>& s, long pos, float g, float pan = 0.f) {
    for (size_t i = 0; i < s.size(); ++i) {
        const long p = pos + (long)i;
        if (p < 0 || p >= (long)L.size()) continue;
        L[(size_t)p] += s[i] * g * (1.f - 0.5f * std::max(0.f, pan));
        R[(size_t)p] += s[i] * g * (1.f + 0.5f * std::min(0.f, pan));
    }
}

static double bestCorr(const std::vector<float>& a, const std::vector<float>& b, int len, int maxLag, int* lagOut = nullptr) {
    double best = -1;
    for (int lag = -maxLag; lag <= maxLag; ++lag) {
        double ab = 0, aa = 0, bb = 0;
        for (int i = 0; i < len; ++i) {
            const long j = i + lag;
            if (j < 0 || j >= (long)b.size() || i >= (int)a.size()) continue;
            ab += (double)a[i] * b[j]; aa += (double)a[i] * a[i]; bb += (double)b[j] * b[j];
        }
        const double c = ab / (std::sqrt(aa * bb) + 1e-12);
        if (c > best) { best = c; if (lagOut) *lagOut = lag; }
    }
    return best;
}

int main(int argc, char** argv) {
    {   // MIDI multipista: cabecera SMF formato 1, 3 pistas (conductor + 2 sonidos)
        std::vector<gravity::MidiTrack> tr(2);
        tr[0].name = "KICK"; tr[0].channel = 0; tr[0].notes = {{0, 1, 60, 100}, {8, 1, 60, 90}};
        tr[1].name = "SNARE"; tr[1].channel = 1; tr[1].notes = {{4, 1, 60, 110}};
        const std::string path = "/tmp/gravity_multi_test.mid";
        const bool ok = gravity::writeMidiMulti(path, tr, 1, 120.0);
        std::ifstream f(path, std::ios::binary);
        std::vector<unsigned char> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        const bool hdr = b.size() > 14 && b[0] == 'M' && b[1] == 'T' && b[2] == 'h' && b[3] == 'd' && b[9] == 1 && b[11] == 3;
        int trks = 0, ons1 = 0;
        for (size_t i = 0; i + 3 < b.size(); ++i) if (b[i] == 'M' && b[i+1] == 'T' && b[i+2] == 'r' && b[i+3] == 'k') ++trks;
        for (size_t i = 0; i + 2 < b.size(); ++i) if (b[i] == 0x91 && b[i+1] == 60) ++ons1;
        std::printf("[midi multipista] escrito=%d cabecera=%d pistas=%d notas canal2=%d -> %s\n", ok, hdr, trks, ons1, (ok && hdr && trks == 3 && ons1 == 1) ? "OK" : "FALLA");
    }
    const double BPM = 128.0;
    const int bars = 16;
    const double stepSec = 60.0 / BPM / 4.0;
    const long total = (long)(bars * 16 * stepSec * SR) + SR;
    std::vector<float> L(total, 0.f), R(total, 0.f);

    const auto kick = synthKick(), snare = synthSnare(), clap = synthClap(), hat = synthHat();
    const double fF = 46.25, fA = 55.0, fE = 41.2;
    struct BN { int step; double f; double dur; };
    const BN bass[] = {{3, fF, 0.22}, {6, fA, 0.22}, {8, fF, 0.33}, {11, fE, 0.22}, {14, fF, 0.22}};
    const std::set<int> cSteps = {10}, hSteps = {2, 6, 10, 14};
    const bool noPad = argc > 1 && std::string(argv[1]) == "nopad";
    for (int b = 0; b < bars; ++b)
        for (int s = 0; s < 16; ++s) {
            const long pos = (long)std::lround((b * 16 + s) * stepSec * SR);
            {   // bombo: 0 y 8 siempre; 6 en compases pares, 14 en impares
                const bool k = (s == 0 || s == 8) || (b % 2 == 0 && s == 6) || (b % 2 == 1 && s == 14);
                if (k) addAt(L, R, kick, pos, 0.9f);
            }
            if (s == 4 || s == 12) addAt(L, R, snare, pos, 0.6f);
            if (cSteps.count(s)) addAt(L, R, clap, pos, 0.7f, 0.2f);
            if (hSteps.count(s)) addAt(L, R, hat, pos, 0.5f);
            if (b % 4 == 0 && s == 0) addAt(L, R, synthBass(fF, 0.33), pos, 0.6f);      // nota extra cada 4 compases
            for (auto& n : bass)
                if (n.step == s) addAt(L, R, synthBass(n.f, n.dur), pos, 0.6f);
        }
    if (!noPad) {  // acorde F#m
        for (long i = 0; i < total; ++i) {
            const double t = (double)i / SR;
            const float v = 0.05f * (float)(std::sin(2 * M_PI * 185.0 * t) + std::sin(2 * M_PI * 220.0 * t) + std::sin(2 * M_PI * 277.2 * t));
            L[(size_t)i] += v; R[(size_t)i] += v;
        }
    }
    if (!noPad) {  // melodia que se repite igual cada compas (caso dificil: el apilado no la cancela)
        const double nf[4] = {370.0, 440.0, 330.0, 392.0};
        for (int b = 0; b < bars; ++b)
            for (int q = 0; q < 4; ++q) {
                const long pos = (long)std::lround((b * 16 + q * 4) * stepSec * SR);
                const long n = (long)(4 * stepSec * SR * 0.95);
                for (long i = 0; i < n && pos + i < total; ++i) {
                    const double tt = (double)i / SR;
                    const double env = std::min(1.0, tt / 0.01) * (i > n - 800 ? (n - i) / 800.0 : 1.0);
                    const float v = 0.10f * (float)((std::sin(2 * M_PI * nf[q] * tt) + 0.4 * std::sin(2 * M_PI * 2 * nf[q] * tt)) * env);
                    L[(size_t)(pos + i)] += v; R[(size_t)(pos + i)] += v;
                }
            }
    }
    float pk = 0;
    for (long i = 0; i < total; ++i) pk = std::max(pk, std::max(std::fabs(L[i]), std::fabs(R[i])));
    for (long i = 0; i < total; ++i) { L[i] *= 0.8f / pk; R[i] *= 0.8f / pk; }

    AudioBuf song;
    song.sr = SR; song.l = L; song.r = R;
    const int rep = getenv("REPEAT") ? std::max(1, atoi(getenv("REPEAT"))) : 1;   // cancion larga: el analisis cubre solo una region
    if (rep > 1) {
        const size_t one = (size_t)(bars * 16 * stepSec * SR);
        song.l.clear(); song.r.clear();
        for (int k = 0; k < rep; ++k) {
            song.l.insert(song.l.end(), L.begin(), L.begin() + one);
            song.r.insert(song.r.end(), R.begin(), R.begin() + one);
        }
    }

    if (getenv("MP3")) {   // calidad baja real: pasa la cancion por un mp3 de 96 kbps
        if (system("mkdir -p /tmp/gravity_test") != 0) return 2;
        writeWav24("/tmp/gravity_test/fix.wav", song);
        if (system("ffmpeg -y -loglevel error -i /tmp/gravity_test/fix.wav -b:a 96k /tmp/gravity_test/fix.mp3 && ffmpeg -y -loglevel error -i /tmp/gravity_test/fix.mp3 -ar 44100 -c:a pcm_s16le /tmp/gravity_test/fix_dec.wav") != 0) return 2;
        AudioBuf dec;
        if (!readWav("/tmp/gravity_test/fix_dec.wav", dec)) return 2;
        song = dec;
        std::printf("** version mp3 96 kbps **\n");
    }
    const auto t0 = std::chrono::steady_clock::now();
    Song S;
    std::string err;
    if (!analyzeSong(song, rep > 1 ? Quality::Fast : Quality::Max, S, nullptr, err)) { std::printf("FALLO analyzeSong: %s\n", err.c_str()); return 1; }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("Analisis: %.2f s para %.1f s de audio\n", secs, song.seconds());
    std::printf("Tempo: %.2f BPM (real %.1f) conf %.2f | grid %.4f s barPhase %d | tonalidad %s (real F# MENOR) corr %.2f\n",
                S.info.bpm, BPM, S.info.tempoConfidence, S.info.gridOffset, S.info.barPhase, keyName(S.info).c_str(), S.info.keyConfidence);

    struct Case { const char* name; SoundType t; const std::vector<float>* truth; std::set<int> steps; };
    std::vector<float> bassTruth = synthBass(fF, 0.33);
    // posiciones esperadas en un patron de 2 compases (32 semicorcheas)
    auto two = [](std::set<int> one, int odd = 0) {
        std::set<int> o;
        for (int p : one) { o.insert(p); if (!odd) o.insert(p + 16); }
        return o;
    };
    Case cases[] = {{"KICK", SoundType::Kick, &kick, std::set<int>{0, 6, 8, 16, 24, 30}}, {"SNARE", SoundType::Snare, &snare, two({4, 12})},
                    {"CLAP", SoundType::Clap, &clap, two(cSteps)}, {"HIHAT", SoundType::HiHat, &hat, two(hSteps)},
                    {"BAJO", SoundType::Bass, &bassTruth, two({3, 6, 8, 11, 14})}};
    if (system("mkdir -p /tmp/gravity_test") != 0) return 2;
    for (auto& c : cases) { AudioBuf tb; tb.sr = SR; tb.l = *c.truth; tb.r = *c.truth; writeWav24(std::string("/tmp/gravity_test/TRUTH_") + c.name + ".wav", tb); }
    int fails = 0;
    for (auto& c : cases) {
        const auto t1 = std::chrono::steady_clock::now();
        auto cands = cloneCandidates(S, c.t, Quality::Max, 50);
        const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
        std::printf("%-6s (%.2fs, %zu candidatos)\n", c.name, dt, cands.size());
        int bestRank = -1;
        size_t bestCorrIdx = 0; double bestCorrVal = -2;
        for (size_t k = 0; k < cands.size(); ++k) {
            const CloneResult& r = cands[k];
            if (!r.ok) { std::printf("   #%zu FALLO: %s\n", k + 1, r.message.c_str()); continue; }
            const auto m = r.shot.mono();
            int lag = 0;
            const int len = (int)std::min<size_t>(c.truth->size(), (size_t)(0.15 * SR));
            const double corr = bestCorr(*c.truth, m, len, (int)(0.004 * SR), &lag);
            double resDb = 0;
            {   // limpieza: energia del residuo (one-shot - original ajustado) sobre la duracion del original
                const int ln = (int)std::min<size_t>(c.truth->size(), m.size());
                double ab = 0, bb = 0;
                for (int i = 0; i < ln; ++i) {
                    const long j = i + lag;
                    if (j < 0 || j >= (long)m.size()) continue;
                    ab += (double)(*c.truth)[i] * m[(size_t)j]; bb += (double)(*c.truth)[i] * (*c.truth)[i];
                }
                const double g = ab / (bb + 1e-12);
                double rs = 0, sg = 0;
                for (int i = 0; i < (int)c.truth->size(); ++i) {
                    const long j = i + lag;
                    const double y = (j >= 0 && j < (long)m.size()) ? m[(size_t)j] : 0.0;
                    const double d = y - g * (*c.truth)[i];
                    rs += d * d; sg += g * g * (double)(*c.truth)[i] * (*c.truth)[i];
                }
                resDb = 10.0 * std::log10(rs / (sg + 1e-12) + 1e-12);
            }
            std::set<int> got;
            for (auto& n : r.pattern) got.insert(n.step);
            if (getenv("PATDBG")) { std::printf("      pasos:"); for (int g : got) std::printf(" %d", g); std::printf("\n"); }
            const int P = 16 * r.bars;
            double bestJ = 0;
            for (int sh = 0; sh < P; sh += 4) {  // el inicio de compas puede estar corrido uno o mas pulsos
                std::set<int> e;
                for (int p : c.steps) e.insert(((p - sh) % P + P) % P);
                int inter = 0;
                for (int g : got) inter += (int)e.count(g);
                bestJ = std::max(bestJ, (double)inter / (double)(got.size() + e.size() - inter));
            }
            std::printf("   #%zu corr=%.3f resid=%.1fdB | golpes %d usados %d | conf %.2f | %.0f ms | patron %d cmp similitud %.2f%s%s\n", k + 1, corr, resDb,
                        r.hitsFound, r.hitsUsed, r.confidence, 1000.0 * r.shot.size() / SR, r.bars, bestJ,
                        c.t == SoundType::Bass ? (" | raiz " + noteName(r.rootMidi)).c_str() : "", r.message.empty() ? "" : (" | " + r.message).c_str());
            if (corr > bestCorrVal) { bestCorrVal = corr; bestCorrIdx = k; }
            if (corr >= 0.8 && bestJ >= 0.8 && bestRank < 0) bestRank = (int)k + 1;
            writeWav24(std::string("/tmp/gravity_test/") + c.name + "_c" + std::to_string(k + 1) + ".wav", r.shot);
            {
                AudioBuf syn;
                const auto ts = std::chrono::steady_clock::now();
                const bool ok = c.t == SoundType::Kick ? resynthKick(r.shot, syn)
                              : c.t == SoundType::Bass ? resynthBass(r.shot, 440.0 * std::pow(2.0, (r.rootMidi - 69) / 12.0), syn)
                                                       : resynthNoise(r.shot, syn, c.t);
                const double dts = std::chrono::duration<double>(std::chrono::steady_clock::now() - ts).count();
                std::printf("      resintesis: %s (%.2fs, %.0f ms)\n", ok ? "ok" : "rechazada", dts, 1000.0 * syn.size() / SR);
                if (ok) writeWav24(std::string("/tmp/gravity_test/") + c.name + "_c" + std::to_string(k + 1) + "_syn.wav", syn);
            }
            { ShotParams q; q.clean = 1.0f; q.fadeOut = 0.f; q.normalize = true; writeWav24(std::string("/tmp/gravity_test/") + c.name + "_c" + std::to_string(k + 1) + "_clean.wav", renderShot(r.shot, q)); }
            if (k == 0) {
                writeWav24(std::string("/tmp/gravity_test/") + c.name + ".wav", r.shot);
                writeMidi(std::string("/tmp/gravity_test/") + c.name + ".mid", r.pattern, r.bars, S.info.bpm, c.name);
                ShotParams sp; sp.clean = 0.4f; sp.attack = 0.3f; sp.pan = 0.3f; sp.fadeIn = 0.01f; sp.fadeOut = 0.2f;
                sp.eq.push_back({3, 40.f, 0.f, 0.7f}); sp.eq.push_back({0, 2500.f, -3.f, 1.f});
                AudioBuf rs = renderShot(r.shot, sp);
                bool bad = false;
                for (float v : rs.l) if (!std::isfinite(v)) bad = true;
                for (float v : rs.r) if (!std::isfinite(v)) bad = true;
                if (bad) { std::printf("   render con NaN!\n"); ++fails; }
                writeWav24(std::string("/tmp/gravity_test/") + c.name + "_render.wav", rs);
            }
        }
        if (c.t != SoundType::Bass && !cands.empty()) {   // MIDI de toda la cancion contra la verdad
            const size_t bi = bestRank > 0 ? (size_t)bestRank - 1 : bestCorrIdx;
            SongMidi sm;
            const auto tm0 = std::chrono::steady_clock::now();
            const bool okm = songMidi(S, cands[bi], c.t, sm);
            const double dtm = std::chrono::duration<double>(std::chrono::steady_clock::now() - tm0).count();
            std::set<int> truth;
            for (int b = 0; b < bars * rep; ++b)
                for (int s = 0; s < 16; ++s) {
                    bool on = false;
                    if (c.t == SoundType::Kick) on = (s == 0 || s == 8) || (b % 2 == 0 && s == 6) || (b % 2 == 1 && s == 14);
                    else if (c.t == SoundType::Snare) on = (s == 4 || s == 12);
                    else if (c.t == SoundType::Clap) on = cSteps.count(s) > 0;
                    else on = hSteps.count(s) > 0;
                    if (on) truth.insert(b * 16 + s);
                }
            std::set<int> got;
            for (auto& n : sm.notes) got.insert(n.step);
            double bestF = 0; int bestSh = 0; int bi2 = 0, bg2 = 0;
            for (int sh = -32; sh <= 32; sh += 4) {
                int inter = 0;
                for (int g : got) inter += (int)truth.count(g + sh);
                const double pr = got.empty() ? 0 : (double)inter / got.size(), rc = (double)inter / truth.size();
                const double f = pr + rc > 0 ? 2 * pr * rc / (pr + rc) : 0;
                if (f > bestF) { bestF = f; bestSh = sh; bi2 = inter; bg2 = (int)got.size(); }
            }
            if (getenv("PATDBG")) { std::printf("      midi pasos:"); for (int g : got) std::printf(" %d", g); std::printf("\n"); }
            {
                std::set<int> lp;
                for (auto& n : sm.loop) lp.insert(n.step);
                const int PP = 16 * sm.loopBars;
                double bj = 0;
                for (int sh = 0; sh < PP; sh += 4) {
                    std::set<int> ex;
                    for (int p2 : c.steps) ex.insert(((p2 - sh) % PP + PP) % PP);
                    int in2 = 0;
                    for (int g : lp) in2 += (int)ex.count(g);
                    bj = std::max(bj, (double)in2 / (double)(lp.size() + ex.size() - in2));
                }
                std::printf("   patron de bucle desde el MIDI completo: %d cmp, similitud %.2f\n", sm.loopBars, bj);
                if (bj < 0.8) ++fails;
            }
            std::printf("   MIDI cancion completa: %s | %.2fs | %d golpes (verdad %zu) | aciertos %d | F1 %.2f (corrimiento %d pasos)\n", okm ? "ok" : "FALLO", dtm, bg2, truth.size(), bi2, bestF, bestSh);
            if (!okm || bestF < 0.9) ++fails;
        }
        if (bestRank < 0) { std::printf("   -> NINGUN candidato correcto\n"); ++fails; }
        else std::printf("   -> candidato correcto: #%d\n", bestRank);
    }
    AudioBuf back;
    std::printf("WAV roundtrip: %s\n", readWav("/tmp/gravity_test/KICK.wav", back) ? "ok" : "FALLO");
    std::printf(fails ? "RESULTADO: %d problema(s)\n" : "RESULTADO: todo correcto\n", fails);
    return fails ? 1 : 0;
}
