#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Capa 3 (brillo y ancho): una voz aparte que se suma al bajo. Apagada no toca nada.
namespace bob
{
// 0 = seno, 0.5 = triangulo, 1 = sierra. t va de 0 a 1
inline float layerShape (double t, float wave, double dt)
{
    const float sine = (float) std::sin (6.283185307179586 * t);
    float tri = (float) (4.0 * std::abs (t - std::floor (t + 0.75) + 0.25) - 1.0);
    float saw = (float) (2.0 * t - 1.0);
    if (dt > 0)     // suaviza el salto de la sierra para que no chille
    {
        if (t < dt)            { const double x = t / dt;         saw -= (float) (x + x - x * x - 1.0); }
        else if (t > 1.0 - dt) { const double x = (t - 1.0) / dt; saw -= (float) (x * x + x + x + 1.0); }
    }
    return wave < 0.5f ? sine + (tri - sine) * wave * 2.0f : tri + (saw - tri) * (wave - 0.5f) * 2.0f;
}

struct Layer
{
    struct Controls { float volume, wave, width; int octave; float attack, decay, sustain, release, glide; };

    void prepare (double r)
    {
        rate = r; held = 0; env = gain = 0; stage = 0; freq = target = 0;
        low = {}; high1 = {}; high2 = {};
        const double start[4] = { 0.0, 0.5, 0.25, 0.75 };
        for (int i = 0; i < 4; ++i) phase[(size_t) i] = start[i];
    }
    void noteOn (int note, float velocity)
    {
        remove (note);
        if (held == (int) stack.size()) remove (stack[0]);
        if (env < 0.01f) { const double start[4] = { 0.0, 0.5, 0.25, 0.75 }; for (int i = 0; i < 4; ++i) phase[(size_t) i] = start[i]; }   // arranque parejo
        const bool legato = held > 0;
        stack[(size_t) held++] = note;
        target = hz (note);
        if (! legato || freq <= 0) { if (freq <= 0) freq = target; vel = 0.5f + 0.5f * velocity; stage = 1; }
    }
    void cut (int note, float velocity)
    {
        held = 0;
        if (env < 0.01f) { next = -1; choke = 0; stage = 0; noteOn (note, velocity); return; }
        next = note; nextVel = velocity;
        if (choke == 0) choke = (int) (rate * 0.003);
    }
    void noteOff (int note)
    {
        if (note == next) { next = -1; stage = 3; }
        const int before = held;
        remove (note);
        if (held > 0) target = hz (stack[(size_t) held - 1]);
        else if (before > 0) stage = 3;
    }
    void allOff() { held = 0; stage = 3; next = -1; choke = 0; }

    // suma la capa en l y r
    void render (float* l, float* r, int n, const Controls& c)
    {
        if (c.volume <= 0 && gain < 1.0e-5f)
        {
            gain = 0; env = 0; choke = 0; waveNow = c.wave; widthNow = c.width;
            if (next >= 0) { const int note = next; next = -1; noteOn (note, nextVel); }
            return;
        }
        const float up = 1.0f / (float) (std::max (0.001f, c.attack) * rate);
        const float down = coef (c.decay * 0.3f), off = coef (std::max (0.01f, c.release) * 0.25f);
        const float slide = coef (c.glide * 0.3f + 0.001f), smooth = coef (0.01f);
        const float hp = coef (1.0f / (6.2831853f * 110.0f)), lp = coef (1.0f / (6.2831853f * 7000.0f));
        const double octave = std::pow (2.0, c.octave);
        double ratio[4];                                   // voces 0 y 1 a la izquierda, 2 y 3 a la derecha
        const double cents[4] = { -4.0, 9.0, 4.0, -9.0 };
        const float knob = coef (0.015f);                  // ONDA y ANCHO cambian suave, sin chasquidos

        for (int s = 0; s < n; ++s)
        {
            if (stage == 1)      { env += up; if (env >= 1.0f) { env = 1.0f; stage = 2; } }
            else if (stage == 2) env = c.sustain + (env - c.sustain) * down;
            else                 env *= off;
            if (choke > 0)
            {
                env *= 0.96f;
                if (--choke == 0 && next >= 0) { const int note = next; next = -1; stage = 0; noteOn (note, nextVel); }
            }
            gain = c.volume + (gain - c.volume) * smooth;
            waveNow = c.wave + (waveNow - c.wave) * knob;
            widthNow = c.width + (widthNow - c.width) * knob;
            for (int i = 0; i < 4; ++i) ratio[i] = std::exp2 (cents[i] * widthNow / 1200.0);
            freq = target + (freq - target) * slide;

            float v[4];
            for (int i = 0; i < 4; ++i)
            {
                const double dt = std::min (0.45, freq * octave * ratio[i] / rate);
                auto& p = phase[(size_t) i];
                p += dt; if (p >= 1.0) p -= 1.0;
                v[i] = layerShape (p, waveNow, dt);
            }
            // sin ancho los dos lados son identicos
            const float middle = (v[0] + v[1] + v[2] + v[3]) * 0.25f;
            float side[2] = { middle + ((v[0] + v[1]) * 0.5f - middle) * widthNow,
                              middle + ((v[2] + v[3]) * 0.5f - middle) * widthNow };
            for (int ch = 0; ch < 2; ++ch)
            {
                float x = side[ch];
                auto& a = high1[(size_t) ch]; auto& b = high2[(size_t) ch]; auto& d = low[(size_t) ch];
                a = x + (a - x) * hp; x -= a;              // quita graves: no ensucia el sub
                b = x + (b - x) * hp; x -= b;
                d = x + (d - x) * lp;
                (ch == 0 ? l : r)[s] += d * env * vel * gain * 2.4f;
            }
        }
    }

private:
    static double hz (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }
    float coef (float seconds) const { return (float) std::exp (-1.0 / (std::max (0.0005f, seconds) * rate)); }
    void remove (int note)
    {
        int w = 0;
        for (int i = 0; i < held; ++i)
            if (stack[(size_t) i] != note) stack[(size_t) w++] = stack[(size_t) i];
        held = w;
    }

    double rate = 44100, freq = 0, target = 0;
    std::array<double, 4> phase {};
    std::array<float, 2> low {}, high1 {}, high2 {};
    std::array<int, 16> stack {};
    int held = 0, stage = 0;
    float env = 0, gain = 0, vel = 1, nextVel = 1, waveNow = 0, widthNow = 0;
    int next = -1, choke = 0;
};
}
