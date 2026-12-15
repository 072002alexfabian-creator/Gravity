#pragma once
#include "Dsp.h"

namespace bob
{
struct FxParams     // mismo orden que la tabla fxSpecs de Plugin.cpp
{
    float hyperOn, rate, detune, voices, hyperMix;
    float dimOn, size, dimMix;
    float eqOn, f1, q1, g1, f2, q2, g2;
    float distOn, type, drive, distMix, fmode, ftype, ffreq, fq;
    float width, shape1, shape2, kickOn, clickType;
};
constexpr int numFx = (int) (sizeof (FxParams) / sizeof (float));

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    // forma: 0 = repisa (shelf), 1 = campana, 2 = corte. high = banda derecha
    void set (int shape, bool high, float freq, float q, float db, float sr)
    {
        if (shape == 1) { peak (freq, q, db, sr); return; }
        const float w = 2.0f * pi * std::min (freq, sr * 0.45f) / sr, c = std::cos (w);
        const float al = std::sin (w) / (2.0f * std::min (q, shape == 0 ? 1.2f : 8.0f));
        float n0, n1, n2, d0, d1, d2;
        if (shape == 2)
        {
            const float k = high ? 1.0f - c : 1.0f + c;       // banda derecha: pasa graves
            n0 = k * 0.5f; n1 = high ? k : -k; n2 = n0;
            d0 = 1.0f + al; d1 = -2.0f * c; d2 = 1.0f - al;
        }
        else
        {
            const float A = std::pow (10.0f, db / 40.0f), r = 2.0f * std::sqrt (A) * al;
            const float s = high ? -1.0f : 1.0f;
            n0 = A * ((A + 1) - s * (A - 1) * c + r);  n1 = s * 2 * A * ((A - 1) - s * (A + 1) * c);
            n2 = A * ((A + 1) - s * (A - 1) * c - r);  d0 = (A + 1) + s * (A - 1) * c + r;
            d1 = -s * 2 * ((A - 1) + s * (A + 1) * c); d2 = (A + 1) + s * (A - 1) * c - r;
        }
        b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0;
    }
    void peak (float freq, float q, float db, float sr)
    {
        const float A = std::pow (10.0f, db / 40.0f), w = 2.0f * pi * std::min (freq, sr * 0.45f) / sr;
        const float al = std::sin (w) / (2.0f * q), c = std::cos (w), a0 = 1.0f + al / A;
        b0 = (1.0f + al * A) / a0; b1 = -2.0f * c / a0; b2 = (1.0f - al * A) / a0;
        a1 = b1; a2 = (1.0f - al / A) / a0;
    }
    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    float magnitudeDb (float freq, float sr) const
    {
        const float w = 2.0f * pi * freq / sr;
        const float nr = b0 + b1 * std::cos (w) + b2 * std::cos (2 * w), ni = b1 * std::sin (w) + b2 * std::sin (2 * w);
        const float dr = 1 + a1 * std::cos (w) + a2 * std::cos (2 * w),  di = a1 * std::sin (w) + a2 * std::sin (2 * w);
        return 10.0f * std::log10 ((nr * nr + ni * ni) / (dr * dr + di * di));
    }
};

// forma de cada distorsion: Tubo, Cinta, Suave, Dura, Pliegue
inline float distort (float x, int type, float drive)
{
    const float d = x * (1.0f + drive * 11.0f);
    switch (type)
    {
        case 0:  return std::tanh (d + 0.3f) - std::tanh (0.3f);
        case 1:  return d / std::sqrt (1.0f + d * d);
        case 2:  return std::tanh (d);
        case 3:  return std::clamp (d, -0.8f, 0.8f);
        default: return std::sin (d * 1.3f);
    }
}

class Fx
{
public:
    void reset() { prepare (sr); }      // mismo tamano: no pide memoria

    void prepare (double rate)
    {
        sr = (float) rate;
        for (auto& b : buffer) b.assign ((size_t) (sr * 0.06f) + 4, 0.0f);
        write = 0; lfo = 0; wideLfo = 0; filter = {}; wetHp = {}; eq = {}; widthHp = {}; widthHp2 = {};
    }

    void process (float* left, float* right, int n, const FxParams& p)
    {
        const bool hyper = p.hyperOn > 0.5f, dim = p.dimOn > 0.5f, eqOn = p.eqOn > 0.5f, dist = p.distOn > 0.5f;
        if (! (hyper || dim || eqOn || dist || p.width > 0.001f)) return;

        for (auto& ch : eq) { ch[0].set ((int) std::lround (p.shape1), false, p.f1, p.q1, p.g1, sr);
                              ch[1].set ((int) std::lround (p.shape2), true,  p.f2, p.q2, p.g2, sr); }
        const int type = (int) std::lround (p.type), fmode = (int) std::lround (p.fmode), ftype = (int) std::lround (p.ftype);
        const int voices = std::clamp ((int) std::lround (p.voices), 1, 7);
        const float g  = std::tan (pi * std::min (p.ffreq, sr * 0.45f) / sr), k = 1.0f / std::max (0.3f, p.fq);
        const float gw = std::tan (pi * 150.0f / sr);
        const float comp = 1.0f / (1.0f + p.drive * 0.6f);
        const float ms = 0.001f * sr;

        for (int s = 0; s < n; ++s)
        {
            float io[2] = { left[s], right[s] };

            if (dist)
                for (int c = 0; c < 2; ++c)
                {
                    float x = io[c];
                    if (fmode == 1) x = multimode (filter[(size_t) c], x, g, k, ftype);
                    float y = distort (x, type, p.drive) * comp;
                    if (fmode == 2) y = multimode (filter[(size_t) c], y, g, k, ftype);
                    io[c] += (y - io[c]) * p.distMix;
                }

            buffer[0][write] = io[0];
            buffer[1][write] = io[1];
            lfo += (0.05f + p.rate * p.rate * 6.0f) / sr; if (lfo >= 1.0f) lfo -= 1.0f;

            float wet[2] = { 0, 0 };
            if (hyper)
            {
                for (int v = 0; v < voices; ++v)
                {
                    const float phase = lfo + (float) v / (float) voices;
                    const float t = 6.0f + 2.3f * (float) v + p.detune * 4.0f * std::sin (2.0f * pi * phase);
                    wet[v % 2] += read (buffer[v % 2], t * ms);
                }
                if (voices == 1) wet[1] = wet[0];
                const float norm = p.hyperMix / std::sqrt (std::max (1.0f, (float) voices * 0.5f));
                wet[0] *= norm; wet[1] *= norm;
            }
            if (dim)
            {
                const float t = (4.0f + p.size * 22.0f) * ms, m = std::sin (2.0f * pi * lfo) * 0.6f * ms;
                const float a = read (buffer[0], t + m), b = read (buffer[1], t * 1.37f - m);
                wet[0] += (a - b) * p.dimMix * 0.7f;
                wet[1] += (b - a) * p.dimMix * 0.7f;
            }
            for (int c = 0; c < 2; ++c)
            {
                io[c] += wet[c] - wetHp[(size_t) c].low (wet[c], gw);   // graves en mono
                if (eqOn) io[c] = eq[(size_t) c][1].process (eq[(size_t) c][0].process (io[c]));
            }
            // STEREO para bajo: chorus solo en los armonicos (desde ~250 Hz). El sub y el
            // golpe quedan en el centro.
            buffer[2][write] = 0.5f * (io[0] + io[1]);
            if (p.width > 0.001f)
            {
                wideLfo += 0.7f / sr; if (wideLfo >= 1.0f) wideLfo -= 1.0f;
                const float a = read (buffer[2], (7.3f + 1.8f * std::sin (2.0f * pi * wideLfo)) * ms);
                const float b = read (buffer[2], (15.1f + 2.6f * std::sin (2.0f * pi * (wideLfo + 0.33f))) * ms);
                float side = a - 0.7f * b, body = 0.35f * (a + b);
                side -= widthHp.low (side, gw * 1.7f);
                side -= widthHp2.low (side, gw * 1.7f);
                body -= bodyHp.low (body, gw * 1.7f);
                io[0] += (side + body) * p.width;
                io[1] += (body - side) * p.width;
            }
            write = (write + 1) % buffer[0].size();
            left[s]  = softLimit (io[0]);
            right[s] = softLimit (io[1]);
        }
    }

private:
    static float multimode (Svf& f, float x, float g, float k, int type)
    {
        const float hp = (x - (k + g) * f.a - f.b) / (1.0f + g * (g + k));
        const float v1 = g * hp, bp = v1 + f.a; f.a = bp + v1;
        const float v2 = g * bp, lp = v2 + f.b; f.b = lp + v2;
        return type == 0 ? lp : type == 1 ? bp * k : hp;
    }
    float read (const std::vector<float>& d, float samples) const
    {
        float pos = (float) write - samples;
        if (pos < 0) pos += (float) d.size();
        const size_t i = (size_t) pos % d.size();
        const float f = pos - std::floor (pos);
        return d[i] + (d[(i + 1) % d.size()] - d[i]) * f;
    }

    float sr = 44100, lfo = 0, wideLfo = 0;
    size_t write = 0;
    std::array<std::vector<float>, 3> buffer;
    OnePole widthHp, widthHp2, bodyHp;
    std::array<Svf, 2> filter {};
    std::array<OnePole, 2> wetHp {};
    std::array<std::array<Biquad, 2>, 2> eq {};
};
}
