// Gravity engine - reconstruccion limpia del bombo (one-shot "profesional").
// El bombo es, en esencia, un seno cuyo tono baja rapido y cuya amplitud decae. Se miden esos parametros del
// golpe extraido (solo cuenta lo que se correlaciona con el modelo, asi que melodias y ruido de fondo no entran)
// y se vuelve a sintetizar limpio. El click inicial se conserva de la grabacion original.
#include "gravity_engine.h"
#include "dsp.h"
#include <algorithm>
#include <cmath>

namespace gravity {

namespace {
struct KP { double fe, fs, tp, ta, ph; };

inline double kickPhase(const KP& p, double t) {
    return 2.0 * dsp::kPi * (p.fe * t + (p.fs - p.fe) * p.tp * (1.0 - std::exp(-t / p.tp))) + p.ph;
}
inline double kickAmp(const KP& p, double t) { return std::min(1.0, t / 0.0015) * std::exp(-t / p.ta); }

double ncc(const std::vector<float>& a, const std::vector<double>& b) {
    double ab = 0, aa = 0, bb = 0;
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) { ab += (double)a[i] * b[i]; aa += (double)a[i] * a[i]; bb += b[i] * b[i]; }
    return ab / (std::sqrt(aa * bb) + 1e-12);
}
}  // namespace

bool resynthKick(const AudioBuf& in, AudioBuf& out) {
    const int sr = in.sr;
    const long n = (long)in.size();
    if (n < (long)(0.08 * sr)) return false;
    std::vector<float> mono = in.mono();
    std::vector<float> lp = mono;
    dsp::filterZeroPhase(lp, dsp::Biquad::design(dsp::Biquad::LowPass, sr, 380, 0, 0.707));

    // ---- busqueda gruesa sobre una version diezmada (x8) de los primeros 0.25 s
    const int D = 8;
    const long T = std::min<long>(n, (long)(0.25 * sr));
    std::vector<float> target;
    for (long i = 0; i + D <= T; i += D) {
        double s = 0;
        for (int k = 0; k < D; ++k) s += lp[(size_t)(i + k)];
        target.push_back((float)(s / D));
    }
    // el pico del golpe se toma como origen: el modelo empieza en el primer cruce fuerte
    KP best{50, 120, 0.02, 0.12, 0};
    double bestC = -2;
    std::vector<double> model(target.size());
    for (double fe = 34; fe <= 90; fe += 4)
        for (double add : {15.0, 35.0, 65.0, 105.0, 160.0, 230.0})
            for (double tp : {0.006, 0.010, 0.016, 0.025, 0.040, 0.065})
                for (double ta : {0.05, 0.08, 0.12, 0.18, 0.28})
                    for (int pi = 0; pi < 8; ++pi) {
                        KP p{fe, fe + add, tp, ta, pi * dsp::kPi / 4.0};
                        for (size_t i = 0; i < model.size(); ++i) {
                            const double t = (double)(i * D + D / 2) / sr;
                            model[i] = kickAmp(p, t) * std::sin(kickPhase(p, t));
                        }
                        const double c = ncc(target, model);
                        if (c > bestC) { bestC = c; best = p; }
                    }
    // ---- afinado a resolucion completa (busqueda local)
    std::vector<float> full(lp.begin(), lp.begin() + (size_t)T);
    std::vector<double> m2((size_t)T);
    auto score = [&](const KP& p) {
        for (long i = 0; i < T; ++i) { const double t = (double)i / sr; m2[(size_t)i] = kickAmp(p, t) * std::sin(kickPhase(p, t)); }
        return ncc(full, m2);
    };
    double cur = score(best);
    double st[5] = {2.0, 12.0, 0.004, 0.03, 0.25};
    for (int it = 0; it < 6; ++it) {
        for (int d = 0; d < 5; ++d)
            for (int sgn : {-1, 1}) {
                KP q = best;
                double* f[5] = {&q.fe, &q.fs, &q.tp, &q.ta, &q.ph};
                *f[d] += sgn * st[d];
                q.fe = std::max(25.0, std::min(110.0, q.fe));
                q.fs = std::max(q.fe + 5, std::min(400.0, q.fs));
                q.tp = std::max(0.002, std::min(0.12, q.tp));
                q.ta = std::max(0.03, std::min(0.6, q.ta));
                const double c = score(q);
                if (c > cur) { cur = c; best = q; }
            }
        for (double& s : st) s *= 0.6;
    }
    if (cur < 0.55) return false;  // el golpe no se parece a un bombo con barrido: se deja el original

    // ---- sintesis completa + distorsion suave segun los armonicos del original
    const long L = n;
    std::vector<float> syn((size_t)L);
    std::vector<float> lp700 = mono;
    dsp::filterZeroPhase(lp700, dsp::Biquad::design(dsp::Biquad::LowPass, sr, 700, 0, 0.707));
    std::vector<float> base((size_t)L);
    for (long i = 0; i < L; ++i) {
        const double t = (double)i / sr;
        base[(size_t)i] = (float)(kickAmp(best, t) * std::sin(kickPhase(best, t)));
    }
    double bestDrive = 0, bestErr = 1e30;
    for (double drive : {0.0, 0.8, 1.6, 2.4, 3.2, 4.4}) {
        std::vector<float> y((size_t)T);
        for (long i = 0; i < T; ++i) y[(size_t)i] = drive > 0 ? (float)(std::tanh(drive * base[(size_t)i]) / std::tanh(drive)) : base[(size_t)i];
        double ab = 0, aa = 0;
        for (long i = 0; i < T; ++i) { ab += (double)lp700[(size_t)i] * y[(size_t)i]; aa += (double)y[(size_t)i] * y[(size_t)i]; }
        const double g = ab / (aa + 1e-12);
        double err = 0;
        for (long i = 0; i < T; ++i) { const double d = lp700[(size_t)i] - g * y[(size_t)i]; err += d * d; }
        if (err < bestErr) { bestErr = err; bestDrive = drive; }
    }
    for (long i = 0; i < L; ++i) syn[(size_t)i] = bestDrive > 0 ? (float)(std::tanh(bestDrive * base[(size_t)i]) / std::tanh(bestDrive)) : base[(size_t)i];
    {   // ganancia de ajuste con el original (banda grave)
        double ab = 0, aa = 0;
        for (long i = 0; i < T; ++i) { ab += (double)lp[(size_t)i] * syn[(size_t)i]; aa += (double)syn[(size_t)i] * syn[(size_t)i]; }
        const double g = std::fabs(ab / (aa + 1e-12));
        for (auto& v : syn) v = (float)(v * g);
    }
    // click: parte aguda de los primeros 6 ms de la grabacion
    std::vector<float> hp = mono;
    dsp::filterZeroPhase(hp, dsp::Biquad::design(dsp::Biquad::HighPass, sr, 900, 0, 0.707));
    const long C = (long)(0.006 * sr);
    for (long i = 0; i < C && i < L; ++i) syn[(size_t)i] += hp[(size_t)i] * (float)(0.5 + 0.5 * std::cos(dsp::kPi * (double)i / C));
    // longitud: hasta que la envolvente cae 55 dB
    long end = L;
    {
        const float thr = (float)(0.95 * std::pow(10.0, -55.0 / 20.0));
        for (long i = L - 1; i > 0; --i) {
            const double t = (double)i / sr;
            if (kickAmp(best, t) > thr) { end = i; break; }
        }
        end = std::max<long>((long)(0.12 * sr), std::min(end + (long)(0.01 * sr), L));
    }
    const long fo = std::min(end / 3, (long)(0.02 * sr));
    for (long i = 0; i < fo; ++i) syn[(size_t)(end - fo + i)] *= (float)(0.5 + 0.5 * std::cos(dsp::kPi * (double)i / fo));
    float pk = 1e-9f;
    for (long i = 0; i < end; ++i) pk = std::max(pk, std::fabs(syn[(size_t)i]));
    out.sr = sr;
    out.l.assign((size_t)end, 0.f);
    for (long i = 0; i < end; ++i) out.l[(size_t)i] = syn[(size_t)i] * (0.9f / pk);
    out.r = out.l;  // el bombo va al centro
    return true;
}

}  // namespace gravity
