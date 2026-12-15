#include "AiDrums.h"
#include <algorithm>
#include <cmath>
#include <thread>

#if GRAVITY_HAS_AI
#include <onnxruntime_c_api.h>
#endif

namespace AiDrums {

#if !GRAVITY_HAS_AI

bool runtimeAvailable() { return false; }
bool separate(const gravity::AudioBuf&, gravity::AudioBuf&, const std::function<bool(float)>&, juce::String& err) {
    err = "esta version no incluye el runtime de IA";
    return false;
}

#else

namespace {

const char* kModelUrl = "https://huggingface.co/StemSplitio/htdemucs-ft-drums-onnx/resolve/main/htdemucs_ft_drums.onnx";
const char* kModelName = "htdemucs_ft_drums.onnx";
constexpr int kSeg = 343980;           // muestras por segmento (7.8 s a 44.1 kHz)
constexpr juce::int64 kModelMinBytes = 250LL * 1024 * 1024;   // un archivo mas chico esta incompleto

juce::File pluginDir() {
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
}
juce::File userModelDir() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Gravity").getChildFile("models");
}
juce::File findModel() {
    const juce::File c[2] = {pluginDir().getChildFile(kModelName), userModelDir().getChildFile(kModelName)};
    for (const auto& f : c) if (f.existsAsFile() && f.getSize() > kModelMinBytes) return f;
    return {};
}
juce::File runtimeDll() { return pluginDir().getChildFile("onnxruntime.dll"); }

bool downloadModel(const std::function<bool(float)>& progress, juce::File& result, juce::String& err) {
    const auto dir = userModelDir();
    if (!dir.createDirectory().wasOk()) { err = "no pude crear la carpeta de modelos"; return false; }
    const auto tmp = dir.getChildFile(juce::String(kModelName) + ".part");
    tmp.deleteFile();
    juce::URL url{juce::String(kModelUrl)};
    auto in = url.createInputStream(juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                                        .withConnectionTimeoutMs(20000)
                                        .withNumRedirectsToFollow(8));
    if (!in) { err = "no pude conectar para descargar el modelo"; return false; }
    const juce::int64 total = in->getTotalLength() > 0 ? in->getTotalLength() : 316LL * 1024 * 1024;
    {
        juce::FileOutputStream out(tmp);
        if (!out.openedOk()) { err = "no pude escribir el modelo"; return false; }
        std::vector<char> buf(1 << 20);
        juce::int64 got = 0;
        while (!in->isExhausted()) {
            const int n = in->read(buf.data(), (int)buf.size());
            if (n < 0) { err = "se corto la descarga del modelo"; return false; }
            if (n == 0) break;
            out.write(buf.data(), (size_t)n);
            got += n;
            if (!progress((float)std::min(1.0, (double)got / (double)total))) { err = "cancelado"; out.flush(); tmp.deleteFile(); return false; }
        }
        out.flush();
    }
    if (tmp.getSize() < kModelMinBytes) { tmp.deleteFile(); err = "descarga del modelo incompleta"; return false; }
    const auto dst = dir.getChildFile(kModelName);
    dst.deleteFile();
    if (!tmp.moveFileTo(dst)) { err = "no pude guardar el modelo"; return false; }
    result = dst;
    return true;
}

// Carga dinamica de onnxruntime.dll por ruta completa (no depende de ninguna copia del sistema).
struct Ort {
    juce::DynamicLibrary lib;
    const OrtApi* api = nullptr;
    bool load(juce::String& err) {
        if (api) return true;
        if (!lib.open(runtimeDll().getFullPathName())) { err = "no pude cargar onnxruntime.dll"; return false; }
        using Fn = const OrtApiBase*(ORT_API_CALL*)();
        auto fn = (Fn)lib.getFunction("OrtGetApiBase");
        if (!fn) { err = "onnxruntime.dll no es valida"; return false; }
        api = fn()->GetApi(ORT_API_VERSION);
        if (!api) { err = "version de onnxruntime incompatible"; return false; }
        return true;
    }
};

}  // namespace

bool runtimeAvailable() { return runtimeDll().existsAsFile(); }

bool separate(const gravity::AudioBuf& in, gravity::AudioBuf& drums, const std::function<bool(float)>& progress, juce::String& err) {
    if (in.size() < 4096 || in.sr != 44100) { err = "audio no valido para la IA"; return false; }
    juce::File model = findModel();
    // descarga: ocupa el primer 30 % de la barra de la IA
    if (!model.existsAsFile()) {
        if (!downloadModel([&](float v) { return progress(0.30f * v); }, model, err)) return false;
    }
    static Ort ort;                       // se carga una sola vez por proceso
    if (!ort.load(err)) return false;
    const OrtApi* api = ort.api;
    OrtEnv* env = nullptr;
    OrtSessionOptions* opts = nullptr;
    OrtSession* sess = nullptr;
    OrtMemoryInfo* mem = nullptr;
    bool ok = false;
    auto chk = [&](OrtStatus* s) {
        if (!s) return true;
        err = juce::String::fromUTF8(api->GetErrorMessage(s));
        api->ReleaseStatus(s);
        return false;
    };
    do {
        if (!chk(api->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "Gravity", &env))) break;
        if (!chk(api->CreateSessionOptions(&opts))) break;
        const int hc = (int)std::thread::hardware_concurrency();
        if (!chk(api->SetIntraOpNumThreads(opts, std::max(1, std::min(4, hc / 2))))) break;
        if (!chk(api->SetSessionGraphOptimizationLevel(opts, ORT_ENABLE_ALL))) break;
#ifdef _WIN32
        if (!chk(api->CreateSession(env, model.getFullPathName().toWideCharPointer(), opts, &sess))) break;
#else
        if (!chk(api->CreateSession(env, model.getFullPathName().toRawUTF8(), opts, &sess))) break;
#endif
        if (!chk(api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &mem))) break;

        const long N = (long)in.size();
        const int overlap = kSeg / 4;
        const int stride = kSeg - overlap;
        std::vector<float> accL((size_t)N, 0.f), accR((size_t)N, 0.f), wsum((size_t)N, 0.f);
        std::vector<float> win((size_t)kSeg, 1.f);
        for (int i = 0; i < overlap; ++i) {
            const float w = (float)(i + 1) / (float)overlap;
            win[(size_t)i] = w;
            win[(size_t)(kSeg - 1 - i)] = w;
        }
        std::vector<float> inBuf((size_t)2 * kSeg);
        const int64_t shape[3] = {1, 2, kSeg};
        const char* inNames[1] = {"mix"};
        const char* outNames[1] = {"stems"};
        const int nChunks = (int)std::max<long>(1, (N + stride - 1) / stride);
        bool cancelled = false, failed = false;
        for (int ch = 0; ch < nChunks; ++ch) {
            const long a = (long)ch * stride;
            const long n = std::min<long>(kSeg, N - a);
            if (n <= 0) break;
            std::fill(inBuf.begin(), inBuf.end(), 0.f);
            for (long i = 0; i < n; ++i) {
                inBuf[(size_t)i] = in.l[(size_t)(a + i)];
                inBuf[(size_t)kSeg + (size_t)i] = in.r[(size_t)(a + i)];
            }
            OrtValue* inVal = nullptr;
            OrtValue* outVal = nullptr;
            if (!chk(api->CreateTensorWithDataAsOrtValue(mem, inBuf.data(), inBuf.size() * sizeof(float), shape, 3, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &inVal))) { failed = true; break; }
            const bool run = chk(api->Run(sess, nullptr, inNames, &inVal, 1, outNames, 1, &outVal));
            api->ReleaseValue(inVal);
            if (!run) { failed = true; break; }
            float* data = nullptr;
            bool good = chk(api->GetTensorMutableData(outVal, (void**)&data)) && data != nullptr;
            if (good) {
                OrtTensorTypeAndShapeInfo* info = nullptr;
                size_t cnt = 0;
                if (chk(api->GetTensorTypeAndShape(outVal, &info))) {
                    api->GetTensorShapeElementCount(info, &cnt);
                    api->ReleaseTensorTypeAndShapeInfo(info);
                }
                if (cnt < (size_t)2 * kSeg) { err = "salida inesperada del modelo"; good = false; }
            }
            if (good) {
                // stems[0] = drums: primero el canal izquierdo y luego el derecho, kSeg muestras cada uno
                for (long i = 0; i < n; ++i) {
                    const float w = win[(size_t)i];
                    accL[(size_t)(a + i)] += data[i] * w;
                    accR[(size_t)(a + i)] += data[(size_t)kSeg + (size_t)i] * w;
                    wsum[(size_t)(a + i)] += w;
                }
            }
            api->ReleaseValue(outVal);
            if (!good) { failed = true; break; }
            if (!progress(0.30f + 0.70f * (float)(ch + 1) / (float)nChunks)) { cancelled = true; break; }
        }
        if (cancelled) { err = "cancelado"; break; }
        if (failed) break;
        drums.sr = 44100;
        drums.l.resize((size_t)N);
        drums.r.resize((size_t)N);
        for (long i = 0; i < N; ++i) {
            const float w = std::max(wsum[(size_t)i], 1e-8f);
            drums.l[(size_t)i] = accL[(size_t)i] / w;
            drums.r[(size_t)i] = accR[(size_t)i] / w;
        }
        ok = true;
    } while (false);
    if (mem) api->ReleaseMemoryInfo(mem);
    if (sess) api->ReleaseSession(sess);
    if (opts) api->ReleaseSessionOptions(opts);
    if (env) api->ReleaseEnv(env);
    return ok;
}

#endif

}  // namespace AiDrums
