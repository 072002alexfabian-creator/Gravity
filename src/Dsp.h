#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace bob
{
constexpr float pi = 3.14159265358979f;

struct Params
{
    float punch, grosor, wave, lp, hp, chorus;                       // controles visibles
    float unison, detune, sub, cutoff, reso, envAmt, decay, sustain, release, glide, attack;  // del preset
    float oct = 0;       // octavas: -3..3
    float level = 1;     // menos de 1 = mas limpio (no satura la salida)
    float bounce = 0;    // TRANSIENT: click y golpe de kick al empezar la nota
    float wobble = 0;    // LFO del filtro (0 = sin wobble)
    float moog = 0;      // 0 = normal, 1 = filtro tipo Moog (24 dB, con empuje)
    float clickType = 0; // EDM, Pop, RnB, DnB, House
};

inline float polyBlep (float t, float dt)
{
    if (t < dt)        { t /= dt;           return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

inline float pulse (float p, float dt, float width)
{
    float v = p < width ? 1.0f : -1.0f;
    v += polyBlep (p, dt);
    float q = p - width; if (q < 0) q += 1.0f;
    v -= polyBlep (q, dt);
    return v - (2.0f * width - 1.0f);
}

// 0 = seno, 0.25 = triangular, 0.5 = sierra, 0.75 = cuadrada, 1 = pulso
inline float shape (int i, float p, float dt)
{
    switch (i)
    {
        case 0:  return std::sin (2.0f * pi * p);
        case 1:  return p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
        case 2:  return 2.0f * p - 1.0f - polyBlep (p, dt);
        case 3:  return 0.8f * pulse (p, dt, 0.5f);
        default: return 0.8f * pulse (p, dt, 0.2f);
    }
}

inline float morph (float wave, float p, float dt)
{
    const float x = std::clamp (wave, 0.0f, 1.0f) * 4.0f;
    const int i = std::min (3, (int) x);
    const float f = x - (float) i;
    return shape (i, p, dt) * (1.0f - f) + shape (i + 1, p, dt) * f;
}

// Filtro de estado variable (estable al modularlo)
struct Svf
{
    float a = 0, b = 0;
    float process (float in, float g, float k, bool high)
    {
        const float hpOut = (in - (k + g) * a - b) / (1.0f + g * (g + k));
        const float v1 = g * hpOut, bp = v1 + a;  a = bp + v1;
        const float v2 = g * bp,    lpOut = v2 + b; b = lpOut + v2;
        return high ? hpOut : lpOut;
    }
};

struct OnePole
{
    float s = 0;
    float low (float in, float g)
    {
        const float v = (in - s) * g / (1.0f + g), out = v + s;
        s = out + v;
        return out;
    }
};

// Ataque de ruido tipo kick, uno por estilo
struct Click { float hz, sweep, sweepT, toneT, tone, noise, noiseT, noiseHz, semis, semiT; };
inline const Click clicks[5] = {
    { 2000, 2200, .0015f, .006f, .55f, .35f, .004f, 5000, 30, .018f },   // EDM
    { 1300,  900, .002f,  .008f, .45f, .30f, .006f, 3000, 18, .024f },   // Pop
    {  650,  500, .003f,  .014f, .55f, .22f, .010f, 1800, 12, .035f },   // RnB
    { 3400, 2500, .001f,  .004f, .35f, .75f, .006f, 8000, 36, .009f },   // DnB
    { 1500, 1500, .002f,  .010f, .50f, .45f, .012f, 4000, 24, .030f } }; // House

// transparente hasta 0.8; por encima redondea para no pasar de 1
inline float softLimit (float x)
{
    const float a = std::abs (x);
    return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) * 5.0f), x);
}

// Salida: junta el sub limpio y aplica HP y LP de 24 dB/oct a TODO el sonido
class Master
{
public:
    void prepare (double rate) { sr = (float) rate; hpF = {}; lpF = {}; fh = fl = -1; }

    void process (float* left, float* right, const float* sub, int n, float hp, float lp)
    {
        if (fh < 0) { fh = hp; fl = lp; }
        const float smooth = 1.0f - std::exp (-1.0f / (0.01f * sr));
        for (int s = 0; s < n; ++s)
        {
            fh += (hp - fh) * smooth;  fl += (lp - fl) * smooth;
            const float gh = coeff (fh), gl = coeff (fl);
            float* out[2] = { left + s, right + s };
            for (size_t c = 0; c < 2; ++c)
            {
                float x = (*out[c] + sub[s]) * 0.52f;
                x = hpF[c][1].process (hpF[c][0].process (x, gh, 1.848f, true), gh, 0.765f, true);
                x = lpF[c][1].process (lpF[c][0].process (x, gl, 1.848f, false), gl, 0.765f, false);
                *out[c] = softLimit (x);
            }
        }
    }

private:
    float coeff (float f) const { return std::tan (pi * std::clamp (f, 10.0f, sr * 0.45f) / sr); }
    float sr = 44100, fh = -1, fl = -1;
    std::array<std::array<Svf, 2>, 2> hpF {}, lpF {};
};

class Engine
{
public:
    static constexpr int maxUnison = 8;

    void prepare (double rate)
    {
        sr = (float) rate;
        deepKUp = 1.0f - std::exp (-1.0f / (0.0004f * sr));
        deepK = 1.0f - std::exp (-1.0f / (0.0015f * sr));      // sub: entrada y salida de unos 1.5 ms
        delayL.assign ((size_t) (sr * 0.02f) + 4, 0.0f);
        delayR = delayL;
        reset();
    }

    void reset()
    {
        held = 0; gate = false; amp = fenv = penv = click = 0; stage = 0;
        freq = target = 55.0f;
        for (int i = 0; i < maxUnison; ++i) phase[(size_t) i] = 0.17f * (float) i;
        for (int i = 0; i < 4; ++i) widePhase[(size_t) i] = 0.23f + 0.19f * (float) i;
        subPhase = 0; deepPhase = 0; deepEnv = 0; wobPhase = 0; noiseLo = {}; noiseHi = {}; ladder = {}; ladder2 = {}; lows = {}; bbdL = {}; bbdR = {}; wetHpL = {}; wetHpR = {};
        std::fill (delayL.begin(), delayL.end(), 0.0f);
        std::fill (delayR.begin(), delayR.end(), 0.0f);
    }

    void noteOn (int note, float velocity)
    {
        remove (note);
        age = 0; clickPhase = 0;
        const bool legato = held > 0;
        if (held == (int) stack.size()) remove (stack[0]);
        stack[(size_t) held++] = note;
        target = hz (note);
        gate = true;
        vel = 0.6f + 0.4f * velocity;
        if (! legato || glideTime < 0.005f)
        {
            freq = target;
            stage = 1; fenv = penv = click = 1.0f;
            if (amp < 0.01f) { subPhase = 0; deepPhase = 0.25f; }     // el sub arranca siempre igual
        }
    }

    // CUT SELF: la nota nueva corta a la anterior (3 ms para que no haga clic)
    void cut (int note, float velocity)
    {
        held = 0;
        if (amp < 0.01f) { next = -1; choke = 0; noteOn (note, velocity); return; }
        next = note; nextVel = velocity;
        if (choke == 0) choke = (int) (sr * 0.003f);
    }
    float deepLo = 30.0f, deepHi = 60.0f;      // rango donde se crea el MAS SUB
    float* deepOut = nullptr;          // MAS SUB: seno limpio de 30-60 Hz, sigue a la nota

    void noteOff (int note)
    {
        if (note == next) { next = -1; gate = false; stage = 0; }
        remove (note);
        if (held > 0) target = hz (stack[(size_t) held - 1]);
        else { gate = false; stage = 0; }
    }

    void allOff() { held = 0; gate = false; stage = 0; next = -1; choke = 0; }

    void render (float* left, float* right, float* subOut, int n, const Params& p)
    {
        glideTime = p.glide;
        const int voices = std::clamp ((int) std::lround (p.unison), 1, maxUnison);
        const float glide = p.glide < 0.005f ? 1.0f : 1.0f - std::exp (-1.0f / (p.glide * sr));
        const float aUp   = 1.0f - std::exp (-1.0f / (std::max (0.0015f, p.attack * 0.35f) * sr));
        // de la sierra hacia la derecha se suman 4 voces desafinadas (tipo unison)
        const float wide  = std::clamp ((p.wave - 0.3f) / 0.7f, 0.0f, 1.0f) * (1.0f - 0.85f * p.moog);
        const float push  = 1.0f + 2.0f * p.moog;
        const float cents[4] = { -24.0f, -11.0f, 13.0f, 26.0f };
        float wideRatio[4];
        for (int v = 0; v < 4; ++v) wideRatio[v] = std::pow (2.0f, cents[v] * (0.4f + 0.6f * wide) / 1200.0f);
        const float wideNorm = 1.0f / std::sqrt (1.0f + 2.0f * wide * wide);
        const float aDec  = 1.0f - std::exp (-1.0f / (std::max (0.02f, p.decay) * sr));
        const float aRel  = 1.0f - std::exp (-1.0f / (std::max (0.01f, p.release) * sr));
        const float pDec  = std::exp (-1.0f / (0.022f * sr));
        const float cDec  = std::exp (-1.0f / (0.004f * sr));
        const float fDec  = std::exp (-1.0f / (std::max (0.02f, p.decay * 0.7f) * sr));
        const float tune  = std::pow (2.0f, std::round (p.oct));
        const Click& k    = clicks[std::clamp ((int) std::lround (p.clickType), 0, 4)];
        const float gNoise = coeff (k.noiseHz), gNoiseLow = coeff (k.noiseHz * 0.2f);
        const float gShelf = coeff (160.0f), gBbd = coeff (8500.0f), gWet = coeff (180.0f);
        const float drive = 1.0f + 2.2f * p.grosor;
        const float rate  = 0.513f + 0.35f * p.chorus;   // Juno: I = 0.513 Hz, II = 0.863 Hz

        float ratio[maxUnison], norm = 1.0f / std::sqrt ((float) voices);
        for (int v = 0; v < voices; ++v)
        {
            const float spread = voices == 1 ? 0.0f : 2.0f * (float) v / (float) (voices - 1) - 1.0f;
            ratio[v] = std::pow (2.0f, spread * p.detune / 1200.0f);
        }

        for (int s = 0; s < n; ++s)
        {
            freq += (target - freq) * glide;

            if (stage == 1)      { amp += (1.05f - amp) * aUp; if (amp >= 1.0f) stage = 2; }
            else if (stage == 2) amp += (p.sustain - amp) * aDec;
            else                 amp += (0.0f - amp) * aRel;
            if (choke > 0)
            {
                amp *= 0.96f;
                if (--choke == 0 && next >= 0) { const int note = next; next = -1; noteOn (note, nextVel); }
            }

            // TRANSIENT, parte 1: caida de tono muy corta, el "cuerpo" del kick
            float semis = 0, tick = 0;
            if (p.bounce > 0.0f && age < sr * 0.25f)
            {
                const float t = age / sr;
                semis = k.semis * p.bounce * p.bounce * std::exp (-t / k.semiT);
                // parte 2: el "tic" del mazo (tono + ruido filtrado)
                clickPhase += (k.hz + k.sweep * std::exp (-t / k.sweepT)) / sr;
                if (clickPhase >= 1.0f) clickPhase -= 1.0f;
                seed = seed * 1664525u + 1013904223u;
                float noise = noiseLo.low ((float) (seed >> 9) / 4194304.0f - 1.0f, gNoise);
                noise -= noiseHi.low (noise, gNoiseLow);
                const float attack = std::min (1.0f, t / 0.0004f);
                tick = p.bounce * attack * (k.tone * std::sin (2.0f * pi * clickPhase) * std::exp (-t / k.toneT)
                                            + 1.6f * k.noise * noise * std::exp (-t / k.noiseT));
                age += 1.0f;
            }
            const float f = freq * tune * (1.0f + p.punch * 3.0f * penv)
                            * (semis > 0.001f ? std::pow (2.0f, semis / 12.0f) : 1.0f);
            float osc = 0;
            for (int v = 0; v < voices; ++v)
            {
                const float dt = std::min (0.45f, f * ratio[v] / sr);
                auto& ph = phase[(size_t) v];
                osc += morph (p.wave, ph, dt);
                ph += dt; if (ph >= 1.0f) ph -= 1.0f;
            }
            for (int v = 0; v < 4; ++v)
            {
                const float dt = std::min (0.45f, f * wideRatio[v] / sr);
                auto& ph = widePhase[(size_t) v];
                osc += morph (p.wave, ph, dt) * wide * (float) std::sqrt ((float) voices) * 0.75f;
                ph += dt; if (ph >= 1.0f) ph -= 1.0f;
            }
            // sub: siempre entre 31 y 62 Hz, sea cual sea la nota
            float low = f;
            while (low >= 62.0f) low *= 0.5f;
            while (low > 1.0f && low < 31.0f) low *= 2.0f;
            {
                const float base = freq * tune;
                float r = 1.0f;
                const float hiHz = std::max (deepHi, deepLo + 1.0f);
                while (base * r >= hiHz) r *= 0.5f;
                while (base * r > 0.0f && base * r < hiHz * 0.5f) r *= 2.0f;
                // si la octava cae bajo el rango, usa la octava mas cercana al rango
                if (base * r > 0.0f && base * r < deepLo && std::log (deepLo / (base * r)) > std::log (base * r * 2.0f / hiHz)) r *= 2.0f;
                deepPhase += f * r / sr;
                if (deepPhase >= 1.0f) deepPhase -= std::floor (deepPhase);
                const float deepWant = stage == 1 ? std::min (1.0f, amp * 3.0f) : amp;      // al empezar la nota el sub llega a su fuerza 3 veces mas rapido: suena junto con el golpe
                deepEnv += (deepWant - deepEnv) * (deepWant > deepEnv ? deepKUp : deepK);   // sin clics: entrada de 0.4 ms, salida de 1.5 ms
                if (deepOut != nullptr) deepOut[s] = std::sin (2.0f * pi * deepPhase) * deepEnv * vel;
            }
            subPhase += low / sr;
            if (subPhase >= 1.0f) subPhase -= 1.0f;

            wobPhase += p.wobble * 10.0f / sr; if (wobPhase >= 1.0f) wobPhase -= 1.0f;
            const float wob = p.wobble > 0.0f ? 2.2f * std::sin (2.0f * pi * wobPhase) : 0.0f;
            const float cut = p.cutoff * std::pow (2.0f, (p.envAmt + 1.5f * p.punch) * fenv + wob);
            float in = osc * norm * wideNorm;
            if (p.moog > 0.0f) in += (std::tanh (push * in) / std::tanh (push) - in) * p.moog;
            const float gCut = coeff (cut);
            float x = ladder.process (in, gCut, 2.0f - 1.8f * p.reso, false);
            if (p.moog > 0.0f) x += (ladder2.process (x, gCut, 1.5f, false) * (1.0f + 0.6f * p.reso) - x) * p.moog;
            x += click * p.punch * 0.5f * std::sin (2.0f * pi * phase[0] * 6.0f);
            x *= amp * vel * (1.0f + 0.9f * p.punch * penv);
            penv *= pDec; click *= cDec; fenv *= fDec;

            // Grosor: realce de graves + saturacion suave tipo cinta
            x += lows.low (x, gShelf) * p.grosor * 0.8f;
            const float sat = (std::tanh (drive * x + 0.12f) - std::tanh (0.12f)) / std::tanh (drive);
            x += (sat - x) * (0.6f * p.grosor);

            subOut[s] = std::sin (2.0f * pi * subPhase) * p.sub * 1.2f * amp * vel;   // limpio
            x += tick * vel;

            // Chorus: retardo BBD con LFO triangular invertido en cada lado
            lfo += rate / sr; if (lfo >= 1.0f) lfo -= 1.0f;
            const float tri = lfo < 0.5f ? 4.0f * lfo - 1.0f : 3.0f - 4.0f * lfo;
            delayL[write] = delayR[write] = x - tick * vel;
            float wl = bbdL.low (read (delayL, (3.5f + 1.85f * tri) * 0.001f * sr), gBbd);
            float wr = bbdR.low (read (delayR, (3.5f - 1.85f * tri) * 0.001f * sr), gBbd);
            wl -= wetHpL.low (wl, gWet);   // los graves quedan en mono
            wr -= wetHpR.low (wr, gWet);
            write = (write + 1) % delayL.size();

            const float m = p.chorus * 0.8f;
            const float clean = 0.8f * (1.0f + 0.5f * (1.0f - p.level));
            left[s]  = std::tanh ((x + wl * m) * 0.9f * p.level) * clean;
            right[s] = std::tanh ((x + wr * m) * 0.9f * p.level) * clean;
        }
    }

private:
    float deepPhase = 0, nextVel = 1, deepEnv = 0, deepK = 0.004f, deepKUp = 0.05f;
    int next = -1, choke = 0;
    static float hz (int note) { return 440.0f * std::pow (2.0f, (float) (note - 69) / 12.0f); }
    float coeff (float f) const { return std::tan (pi * std::clamp (f, 10.0f, sr * 0.45f) / sr); }

    float read (const std::vector<float>& d, float samples) const
    {
        float pos = (float) write - samples;
        if (pos < 0) pos += (float) d.size();
        const size_t i = (size_t) pos % d.size();
        const float f = pos - std::floor (pos);
        return d[i] + (d[(i + 1) % d.size()] - d[i]) * f;
    }

    void remove (int note)
    {
        int w = 0;
        for (int i = 0; i < held; ++i)
            if (stack[(size_t) i] != note) stack[(size_t) w++] = stack[(size_t) i];
        held = w;
    }

    float sr = 44100, freq = 55, target = 55, vel = 1, amp = 0, fenv = 0, penv = 0, click = 0;
    float subPhase = 0, wobPhase = 0, lfo = 0, glideTime = 0, age = 1.0e9f, clickPhase = 0;
    unsigned int seed = 1;
    int stage = 0, held = 0;
    bool gate = false;
    size_t write = 0;
    std::array<int, 16> stack {};
    std::array<float, maxUnison> phase {};
    std::array<float, 4> widePhase {};
    Svf ladder, ladder2;
    OnePole noiseLo, noiseHi, lows, bbdL, bbdR, wetHpL, wetHpR;
    std::vector<float> delayL, delayR;
};
}
